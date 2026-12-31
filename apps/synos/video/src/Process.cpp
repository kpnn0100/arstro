#include "Process.h"
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <mutex>
#include <poll.h>
#include <sched.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

namespace arstro
{
namespace video
{
    using Clock = std::chrono::steady_clock;
    static void shut(int &fd) { if (fd >= 0) ::close(fd); fd = -1; }
    void Child::closeAll() { shut(in); shut(out); shut(err); shut(extra); }

    bool spawn(const Argv &argv, const SpawnPlan &plan, Child &c, std::string &error)
    {
        static std::once_flag once;
        std::call_once(once, [] { ::signal(SIGPIPE, SIG_IGN); });  // a coder that dies is an error, not our end

        int p[4][2] = {{-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}}, status[2] = {-1, -1};
        const bool want[4] = {plan.in, plan.out, plan.err, plan.extra};
        bool ok = ::pipe2(status, O_CLOEXEC) == 0;
        for (int i = 0; i < 4 && ok; ++i)
            if (want[i])
            {
                ok = ::pipe2(p[i], O_CLOEXEC) == 0;
                if (ok) ::fcntl(p[i][0], F_SETPIPE_SZ, 1 << 20);
            }
        std::vector<char *> args;
        for (const std::string &a : argv) args.push_back(const_cast<char *>(a.c_str()));
        args.push_back(nullptr);
        const pid_t parent = ::getpid();
        const pid_t pid = ok ? ::fork() : -1;
        if (pid == 0)
        {
            // child: nothing here may allocate
            ::prctl(PR_SET_PDEATHSIG, SIGKILL);
            if (::getppid() != parent) ::_exit(127);
            if (plan.group) ::setpgid(0, 0);
            if (plan.nice) ::setpriority(PRIO_PROCESS, 0, plan.nice);
            ::signal(SIGPIPE, SIG_DFL);
            cpu_set_t all;  // not the few cores its parent may be kept on: synos-guard gives it its own
            std::memset(&all, 0xff, sizeof all);
            ::sched_setaffinity(0, sizeof all, &all);
            sigset_t none;
            sigemptyset(&none);
            ::sigprocmask(SIG_SETMASK, &none, nullptr);
            // out of the way of 0..3 first
            int ends[4];
            for (int i = 0; i < 4; ++i)
            {
                const int mine = i == 1 || i == 2 ? p[i][1] : p[i][0];
                ends[i] = want[i] ? ::fcntl(mine, F_DUPFD_CLOEXEC, 10) : -1;
            }
            const int report = ::fcntl(status[1], F_DUPFD_CLOEXEC, 10);
            const int null = ::open("/dev/null", O_RDWR | O_CLOEXEC);
            ::dup2(want[0] ? ends[0] : null, 0);
            ::dup2(want[1] ? ends[1] : null, 1);
            if (want[2]) ::dup2(ends[2], 2);
            if (want[3]) ::dup2(ends[3], 3); else ::close(3);
            ::execvp(args[0], args.data());
            const int why = errno;
            (void)!::write(report, &why, sizeof why);
            ::_exit(127);
        }
        const int why = errno;
        for (int i = 0; i < 4; ++i) shut(i == 1 || i == 2 ? p[i][1] : p[i][0]);
        shut(status[1]);
        int failed = pid < 0 ? why : 0;
        if (pid > 0)
        {
            if (plan.group) ::setpgid(pid, pid);
            ssize_t n;
            while ((n = ::read(status[0], &failed, sizeof failed)) < 0 && errno == EINTR) {}
            if (n != (ssize_t)sizeof failed) failed = 0;
            else ::waitpid(pid, nullptr, 0);
        }
        shut(status[0]);
        c.pid = pid; c.in = p[0][1]; c.out = p[1][0]; c.err = p[2][0]; c.extra = p[3][1];
        if (!failed) return true;
        c.closeAll();
        c.pid = -1;
        error = "cannot start " + argv[0] + ": " + std::strerror(failed);
        return false;
    }

    static int codeOf(int status) { return WIFSIGNALED(status) ? 128 + WTERMSIG(status) : WEXITSTATUS(status); }
    bool waitChild(pid_t pid, int ms, int &code)
    {
        const auto until = Clock::now() + std::chrono::milliseconds(ms);
        for (int nap = 1;; nap = std::min(nap * 2, 20))
        {
            int status = 0;
            const pid_t got = ::waitpid(pid, &status, ms < 0 ? 0 : WNOHANG);
            if (got == pid) { code = codeOf(status); return true; }
            if (got < 0 && errno != EINTR) { code = -1; return true; }
            if (ms >= 0 && Clock::now() >= until) return false;
            if (ms >= 0) ::usleep((useconds_t)nap * 1000);
        }
    }
    void endChild(pid_t pid, bool group)
    {
        if (pid <= 0) return;
        const pid_t to = group ? -pid : pid;
        int code;
        ::kill(to, SIGTERM);
        ::kill(to, SIGCONT);  // one that jobs hold stopped must run to see it
        if (!waitChild(pid, 500, code)) { ::kill(to, SIGKILL); waitChild(pid, -1, code); }
        else if (group) ::kill(to, SIGKILL);  // whatever it left behind
    }
    std::string exitText(int code)
    {
        return code >= 128 ? std::string("killed by signal ") + std::to_string(code - 128) + " (" + ::strsignal(code - 128) + ")" : "exit code " + std::to_string(code);
    }

    static bool ready(int fd, short what, int ms)
    {
        pollfd p{fd, what, 0};
        for (;;)
        {
            const int n = ::poll(&p, 1, ms);
            if (n < 0 && errno == EINTR) continue;
            return n > 0;
        }
    }
    bool writeFull(int fd, const uint8_t *data, size_t n, int idleMs)
    {
        const int flags = ::fcntl(fd, F_GETFL);
        if (!(flags & O_NONBLOCK)) ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
        while (n)
        {
            const ssize_t k = ::write(fd, data, n);
            if (k > 0) { data += k; n -= (size_t)k; continue; }
            if (k < 0 && errno == EINTR) continue;
            if (k < 0 && errno == EAGAIN && ready(fd, POLLOUT, idleMs)) continue;
            return false;
        }
        return true;
    }
    ssize_t readFull(int fd, uint8_t *data, size_t n, int idleMs)
    {
        size_t at = 0;
        while (at < n)
        {
            if (!ready(fd, POLLIN, idleMs)) return -1;
            const ssize_t k = ::read(fd, data + at, n - at);
            if (k < 0 && errno == EINTR) continue;
            if (k < 0) return -1;
            if (k == 0) break;
            at += (size_t)k;
        }
        return (ssize_t)at;
    }

    bool capture(const Argv &argv, int ms, std::string &out)
    {
        Child c;
        std::string error;
        SpawnPlan plan;
        plan.out = true;
        plan.err = true;
        if (!spawn(argv, plan, c, error)) return false;
        ErrorTail tail;
        tail.start(c.err);
        c.err = -1;
        const auto until = Clock::now() + std::chrono::milliseconds(ms);
        char b[65536];
        bool late = false;
        for (;;)
        {
            const int left = (int)std::chrono::duration_cast<std::chrono::milliseconds>(until - Clock::now()).count();
            if (left <= 0 || !ready(c.out, POLLIN, left)) { late = true; break; }
            const ssize_t n = ::read(c.out, b, sizeof b);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            out.append(b, (size_t)n);
        }
        int code = 0;
        if (late || !waitChild(c.pid, 2000, code)) { endChild(c.pid, false); code = -1; }
        c.closeAll();
        return code == 0;
    }

    void ErrorTail::start(int fd)
    {
        mThread = std::thread([this, fd] {
            char b[4096];
            ssize_t n;
            while ((n = ::read(fd, b, sizeof b)) != 0)
            {
                if (n < 0) { if (errno == EINTR) continue; break; }
                mText.append(b, (size_t)n);
                if (mText.size() > 8192) mText.erase(0, mText.size() - 4096);
            }
            ::close(fd);
        });
    }
    std::string ErrorTail::finish()
    {
        if (mThread.joinable()) mThread.join();
        // the last three lines, on one line
        std::string o = mText;
        while (!o.empty() && std::strchr("\r\n ", o.back())) o.pop_back();
        size_t at = o.size();
        for (int i = 0; i < 3 && at != std::string::npos && at > 0; ++i) at = o.rfind('\n', at - 1);
        if (at != std::string::npos && at > 0 && at < o.size()) o.erase(0, at + 1);
        std::string line;
        for (const char ch : o) line += ch == '\n' || ch == '\r' ? ';' : ch;
        return line.size() > 400 ? line.substr(line.size() - 400) : line;
    }

    std::string tool(const std::string &name)
    {
        const char *key = name == "ffmpeg" ? "SYNOS_FFMPEG" : name == "ffprobe" ? "SYNOS_FFPROBE" : name == "gst-launch-1.0" ? "SYNOS_GST_LAUNCH" : name == "gst-inspect-1.0" ? "SYNOS_GST_INSPECT" : "";
        const char *v = *key ? std::getenv(key) : nullptr;
        return v && *v ? v : name;
    }
}
}
