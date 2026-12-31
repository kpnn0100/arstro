#include "svc/Log.h"
#include "svc/Paths.h"
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <map>
#include <memory>
#include <mutex>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace arstro
{
namespace svc
{
    namespace
    {
        constexpr size_t kLongest = 8 * 1024;    // one line; the rest of it is cut
        constexpr uint64_t kSlack = 64 * 1024;   // several writers may pass the end of a file together

        std::string stamp()
        {
            const auto now = std::chrono::system_clock::now();
            const std::time_t t = std::chrono::system_clock::to_time_t(now);
            const int ms = (int)(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000);
            std::tm tm{};
            ::localtime_r(&t, &tm);
            char day[32], zone[16], out[64];
            std::strftime(day, sizeof day, "%Y-%m-%dT%H:%M:%S", &tm);
            std::strftime(zone, sizeof zone, "%z", &tm);
            std::snprintf(out, sizeof out, "%s.%03d%s", day, ms, zone);
            return out;
        }
        std::string nameOf(long n)
        {
            char b[40];
            std::snprintf(b, sizeof b, "/synos.%010ld.log", n);
            return b;
        }
        /** The number in `synos.0000000012.log`; -1 for any other file. */
        long numberOf(const std::string &path)
        {
            const size_t slash = path.rfind('/');
            const std::string f = path.substr(slash == std::string::npos ? 0 : slash + 1);
            if (f.size() != 20 || f.compare(0, 6, "synos.") != 0 || f.compare(16, 4, ".log") != 0) return -1;
            for (size_t i = 6; i < 16; ++i)
                if (f[i] < '0' || f[i] > '9') return -1;
            return std::atol(f.c_str() + 6);
        }
        std::string env(const char *name)
        {
            const char *v = std::getenv(name);
            return v ? v : "";
        }
    }

    Log::Log(std::string dir, uint64_t most) : mDir(std::move(dir)), mMost(most)
    {
        const uint64_t part = mMost / kFiles;
        mEach = std::max<uint64_t>(part > 4 * kSlack ? part - kSlack : part, 1);
        std::string error;
        if (makeDirs(mDir, error)) open();
    }
    Log::~Log() { if (mFd >= 0) ::close(mFd); }

    std::vector<std::string> Log::files(const std::string &dir)
    {
        std::vector<std::string> out;
        if (DIR *d = ::opendir(dir.c_str()))
        {
            while (const dirent *e = ::readdir(d))
                if (numberOf(e->d_name) >= 0) out.push_back(dir + "/" + e->d_name);
            ::closedir(d);
        }
        std::sort(out.begin(), out.end());
        return out;
    }

    /** Take the newest file. If it is full, begin the next and remove the oldest. */
    void Log::open()
    {
        const int lock = ::open((mDir + "/lock").c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
        if (lock < 0) return;
        ::flock(lock, LOCK_EX);
        std::vector<std::string> all = files(mDir);
        struct stat st{};
        const bool room = !all.empty() && ::stat(all.back().c_str(), &st) == 0 && (uint64_t)st.st_size < mEach;
        const std::string path = room ? all.back() : mDir + nameOf(all.empty() ? 1 : numberOf(all.back()) + 1);
        const int fd = ::open(path.c_str(), O_CREAT | O_WRONLY | O_APPEND | O_CLOEXEC, 0600);
        if (fd >= 0)
        {
            if (mFd >= 0) ::close(mFd);
            mFd = fd;
            if (!room)
            {
                all.push_back(path);
                for (size_t i = 0; i + kFiles < all.size(); ++i) ::unlink(all[i].c_str());
            }
        }
        ::close(lock);  // and the lock goes with it
    }

    void Log::write(const std::string &source, const std::string &text)
    {
        if (mFd < 0) return;
        const std::string head = stamp() + " " + source + " ";
        for (size_t at = 0; at < text.size();)
        {
            const size_t nl = std::min(text.find('\n', at), text.size());
            std::string line = text.substr(at, std::min(nl - at, kLongest));
            at = nl + 1;
            for (char &c : line)
                if ((unsigned char)c < 32 && c != '\t') c = ' ';
            if (line.find_first_not_of(' ') == std::string::npos) continue;
            struct stat st{};
            // Full, or removed while this program was silent for a long time.
            if (::fstat(mFd, &st) == 0 && ((uint64_t)st.st_size >= mEach || st.st_nlink == 0)) open();
            line = head + line + "\n";
            (void)!::write(mFd, line.data(), line.size());  // one append: lines of two programs never mix
        }
    }

    std::string Log::directory()
    {
        const std::string own = env("SYNOS_LOG_DIR"), state = env("XDG_STATE_HOME"), home = env("HOME");
        if (!own.empty()) return own;
        if (!env("SYNOS_RUNTIME_DIR").empty()) return "";
        if (state.empty() && home.empty()) return "";
        return (state.empty() ? home + "/.local/state" : state) + "/synos/log";
    }

    std::vector<std::string> Log::tail(const std::string &dir, size_t count, const std::string &source)
    {
        // From the newest file backwards, a block at a time: the log may be half a gigabyte.
        std::vector<std::string> back;
        const std::vector<std::string> all = files(dir);
        for (size_t f = all.size(); f-- > 0 && back.size() < count;)
        {
            const int fd = ::open(all[f].c_str(), O_RDONLY | O_CLOEXEC);
            if (fd < 0) continue;
            off_t at = ::lseek(fd, 0, SEEK_END);
            std::string rest;
            const auto take = [&](const std::string &line) {
                if (line.empty() || back.size() >= count) return;
                const size_t a = line.find(' '), b = a == std::string::npos ? a : line.find(' ', a + 1);
                if (source.empty() || (b != std::string::npos && line.compare(a + 1, b - a - 1, source) == 0)) back.push_back(line);
            };
            while (at > 0 && back.size() < count)
            {
                char buf[65536];
                const size_t n = (size_t)std::min<off_t>(at, sizeof buf);
                at -= (off_t)n;
                if (::pread(fd, buf, n, at) != (ssize_t)n) break;
                rest.insert(0, buf, n);
                for (size_t nl; (nl = rest.rfind('\n')) != std::string::npos; rest.resize(nl)) take(rest.substr(nl + 1));
            }
            if (at == 0) take(rest);
            ::close(fd);
        }
        std::reverse(back.begin(), back.end());
        return back;
    }

    std::string maskSecrets(const std::string &line)
    {
        static const std::string key = "password=";
        std::string out;
        size_t at = 0;
        for (size_t k; (k = line.find(key, at)) != std::string::npos;)
        {
            size_t end = k + key.size();
            out += line.substr(at, end - at) + "***";
            if (end < line.size() && line[end] == '"')
            {
                for (++end; end < line.size() && line[end] != '"'; ++end)
                    if (line[end] == '\\') ++end;
                end = std::min(end + 1, line.size());
            }
            else end = std::min(line.find_first_of(" \n", end), line.size());
            at = end;
        }
        return out + line.substr(at);
    }

    // ── this process ─────────────────────────────────────────────────────────────────────────
    namespace
    {
        struct Mine
        {
            std::mutex lock;
            std::unique_ptr<Log> log;
            std::string source;
            struct Storm { std::chrono::steady_clock::time_point since; int count = 0; };
            std::map<std::string, Storm> storms;
        };
        Mine &mine()
        {
            static Mine *m = new Mine;  // never destroyed: a thread may still say something at the end
            return *m;
        }
    }

    void openLog(const std::string &source)
    {
        const std::string dir = Log::directory();
        Mine &m = mine();
        std::lock_guard<std::mutex> g(m.lock);
        if (dir.empty()) return;
        const std::string most = env("SYNOS_LOG_MB");
        const uint64_t mb = most.empty() ? 0 : std::strtoull(most.c_str(), nullptr, 10);
        m.log = std::make_unique<Log>(dir, mb ? std::min<uint64_t>(mb << 20, Log::kMost) : Log::kMost);
        m.source = source;
    }

    bool logging()
    {
        std::lock_guard<std::mutex> g(mine().lock);
        return mine().log != nullptr;
    }

    void note(const std::string &text)
    {
        Mine &m = mine();
        std::lock_guard<std::mutex> g(m.lock);
        if (m.log) m.log->write(m.source, maskSecrets(text));
    }

    void noteOften(const std::string &kind, const std::string &text)
    {
        constexpr int kPerSecond = 10;
        {
            Mine &m = mine();
            std::lock_guard<std::mutex> g(m.lock);
            if (!m.log) return;
            Mine::Storm &s = m.storms[kind];
            const auto now = std::chrono::steady_clock::now();
            if (now - s.since >= std::chrono::seconds(1))
            {
                if (s.count > kPerSecond) m.log->write(m.source, kind + ": " + std::to_string(s.count - kPerSecond) + " more in that second");
                s.since = now;
                s.count = 0;
            }
            if (++s.count > kPerSecond) return;
        }
        note(text);
    }

    void logFrom(int fd, const std::string &source, int echo)
    {
        const std::string dir = Log::directory();
        std::unique_ptr<Log> log;
        if (!dir.empty()) log = std::make_unique<Log>(dir);
        std::string rest;
        char buf[16384];
        for (;;)
        {
            const ssize_t n = ::read(fd, buf, sizeof buf);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            if (echo >= 0) (void)!::write(echo, buf, (size_t)n);
            rest.append(buf, (size_t)n);
            const size_t nl = rest.rfind('\n');
            if (nl == std::string::npos && rest.size() < kLongest) continue;
            const size_t upTo = nl == std::string::npos ? rest.size() : nl + 1;
            if (log) log->write(source, maskSecrets(rest.substr(0, upTo)));
            rest.erase(0, upTo);
        }
        if (log && !rest.empty()) log->write(source, maskSecrets(rest));
    }

    void captureOutput(const std::string &source, bool alsoStdout, const std::string &helper)
    {
        if (Log::directory().empty()) return;
        int p[2];
        if (::pipe(p) != 0) return;
        const pid_t pid = ::fork();
        if (pid < 0) { ::close(p[0]); ::close(p[1]); return; }
        if (pid == 0)
        {
            // It ends when the last writer has gone, not with the signal that ends them.
            for (int s : {SIGTERM, SIGINT, SIGHUP, SIGPIPE}) std::signal(s, SIG_IGN);
            ::dup2(p[0], 0);
            const int null = ::open("/dev/null", O_WRONLY);
            if (null >= 0) ::dup2(null, 1);
            for (int fd = 3, most = (int)std::min(::sysconf(_SC_OPEN_MAX), 4096l); fd < most; ++fd) ::close(fd);
            if (!helper.empty()) ::execl(helper.c_str(), helper.c_str(), "log", "write", source.c_str(), (char *)nullptr);
            logFrom(0, source, 2);
            ::_exit(0);
        }
        ::close(p[0]);
        ::dup2(p[1], 2);
        if (alsoStdout) ::dup2(p[1], 1);
        ::close(p[1]);
    }
}
}
