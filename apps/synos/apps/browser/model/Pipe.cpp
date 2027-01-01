#include "Pipe.h"
#include "ntwb/Json.h"
#include <cerrno>
#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <jpeglib.h>
#include <poll.h>
#include <signal.h>
#include <sys/eventfd.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace arstro
{
namespace browser
{
    // ── a picture ────────────────────────────────────────────────────────────────────────────

    static bool fromBase64(const char *s, size_t n, std::vector<uint8_t> &out)
    {
        static const auto table = [] {
            std::vector<int8_t> t(256, -1);
            const char *a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
            for (int i = 0; i < 64; ++i) t[(unsigned char)a[i]] = (int8_t)i;
            return t;
        }();
        while (n && s[n - 1] == '=') --n;
        out.resize(n / 4 * 3 + 3);
        uint8_t *to = out.data();
        uint32_t v = 0;
        int bits = 0, bad = 0;
        for (size_t i = 0; i < n; ++i)
        {
            const int c = table[(unsigned char)s[i]];
            bad |= c;
            v = v << 6 | (uint32_t)(c & 63);
            if ((bits += 6) >= 8) { bits -= 8; *to++ = (uint8_t)(v >> bits); }
        }
        out.resize((size_t)(to - out.data()));
        return bad >= 0;
    }

    struct Trouble { jpeg_error_mgr base; jmp_buf back; };
    static void onTrouble(j_common_ptr c) { longjmp(((Trouble *)c->err)->back, 1); }
    static void quiet(j_common_ptr) {}

    bool decodePicture(const char *base64, size_t n, Picture &out)
    {
        static thread_local std::vector<uint8_t> file;
        if (!fromBase64(base64, n, file) || file.empty()) return false;
        jpeg_decompress_struct d;
        Trouble t;
        d.err = jpeg_std_error(&t.base);
        t.base.error_exit = onTrouble;
        t.base.output_message = quiet;
        if (setjmp(t.back)) { jpeg_destroy_decompress(&d); return false; }
        jpeg_create_decompress(&d);
        jpeg_mem_src(&d, file.data(), (unsigned long)file.size());
        jpeg_read_header(&d, TRUE);
        if (d.image_width > 8192 || d.image_height > 8192) { jpeg_destroy_decompress(&d); return false; }
        d.out_color_space = JCS_EXT_BGRX;  // what Cairo draws from
        jpeg_start_decompress(&d);
        out.width = (int)d.output_width;
        out.height = (int)d.output_height;
        out.pixels.resize((size_t)out.width * (size_t)out.height * 4);
        while (d.output_scanline < d.output_height)
        {
            JSAMPROW row = out.pixels.data() + (size_t)d.output_scanline * (size_t)out.width * 4;
            jpeg_read_scanlines(&d, &row, 1);
        }
        jpeg_finish_decompress(&d);
        jpeg_destroy_decompress(&d);
        return true;
    }

    // ── the process ──────────────────────────────────────────────────────────────────────────

    Pipe::Pipe() { mWake = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC); }
    Pipe::~Pipe()
    {
        stop(1500);
        if (mWake >= 0) ::close(mWake);
    }

    void Pipe::wake()
    {
        const uint64_t one = 1;
        (void)!::write(mWake, &one, sizeof one);
    }

    bool Pipe::start(const std::string &program, const std::vector<std::string> &args)
    {
        stop(1500);
        int to[2], from[2];
        if (pipe2(to, O_CLOEXEC)) return false;
        if (pipe2(from, O_CLOEXEC)) { ::close(to[0]); ::close(to[1]); return false; }
        fcntl(from[0], F_SETPIPE_SZ, 1 << 20);  // a picture in one or two reads
        // Everything the child needs is made before the fork: there are threads here.
        std::vector<char *> argv{const_cast<char *>(program.c_str())}, env;
        for (const std::string &a : args) argv.push_back(const_cast<char *>(a.c_str()));
        argv.push_back(nullptr);
        for (char **e = environ; *e; ++e)  // it has no window, and it need not know about the shell
            if (std::strncmp(*e, "DISPLAY=", 8) && std::strncmp(*e, "WAYLAND_DISPLAY=", 16) && std::strncmp(*e, "SYNOS_", 6)) env.push_back(*e);
        env.push_back(nullptr);
        const int parent = getpid();
        // The engine reads 3 and writes 4. Ours are moved out of the way first.
        const int in = fcntl(to[0], F_DUPFD_CLOEXEC, 10), out = fcntl(from[1], F_DUPFD_CLOEXEC, 10), null = ::open("/dev/null", O_RDWR | O_CLOEXEC);
        const int pid = in < 0 || out < 0 || null < 0 ? -1 : fork();
        if (pid == 0)
        {
            prctl(PR_SET_PDEATHSIG, SIGTERM);  // it never outlives the app
            if (getppid() != parent) _exit(1);
            dup2(null, 0); dup2(null, 1); dup2(null, 2);  // what it says names the pages: nobody keeps it
            dup2(in, 3); dup2(out, 4);
            execve(program.c_str(), argv.data(), env.data());
            _exit(127);
        }
        for (int f : {to[0], from[1], in, out, null}) if (f >= 0) ::close(f);
        if (pid < 0) { ::close(to[1]); ::close(from[0]); return false; }
        mPid = pid;
        mOut = to[1];
        mIn = from[0];
        mQuit = false;
        mHasNew = false;
        mQueue.clear();
        mCame.clear();
        mOver = false;
        mReader = std::thread([this, f = mIn] { readLoop(f); });
        mWriter = std::thread([this, f = mOut] { writeLoop(f); });
        return true;
    }

    void Pipe::stop(int ms)
    {
        if (mPid <= 0) return;
        bool gone = false;
        const auto wait = [&](int n) { for (int i = 0; i < n && !gone; i += 10) { gone = waitpid(mPid, nullptr, WNOHANG) != 0; if (!gone) usleep(10000); } };
        if (!mOver) send("{\"id\":999999999,\"method\":\"Browser.close\"}");
        wait(ms);
        if (!gone) { ::kill(mPid, SIGTERM); wait(500); }
        if (!gone) { ::kill(mPid, SIGKILL); waitpid(mPid, nullptr, 0); }
        {
            std::lock_guard<std::mutex> l(mLock);
            mQuit = true;
        }
        mMore.notify_all();
        mReader.join();
        mWriter.join();
        ::close(mIn);
        ::close(mOut);
        mPid = mIn = mOut = -1;
        mOver = true;
    }

    void Pipe::send(std::string m)
    {
        m.push_back('\0');
        {
            std::lock_guard<std::mutex> l(mLock);
            if (mQuit || mOver) return;
            mQueue.push_back(std::move(m));
        }
        mMore.notify_one();
    }

    void Pipe::writeLoop(int fd)
    {
        // A pipe nobody reads any more is an answer, not a signal that ends the app.
        sigset_t s;
        sigemptyset(&s);
        sigaddset(&s, SIGPIPE);
        pthread_sigmask(SIG_BLOCK, &s, nullptr);
        fcntl(fd, F_SETFL, O_NONBLOCK);
        for (;;)
        {
            std::string m;
            {
                std::unique_lock<std::mutex> l(mLock);
                mMore.wait(l, [&] { return mQuit || !mQueue.empty(); });
                if (mQuit) return;
                m = std::move(mQueue.front());
                mQueue.pop_front();
            }
            for (size_t at = 0; at < m.size();)
            {
                const ssize_t n = ::write(fd, m.data() + at, m.size() - at);
                if (n > 0) { at += (size_t)n; continue; }
                if (n < 0 && errno != EAGAIN && errno != EINTR) return;
                pollfd p{fd, POLLOUT, 0};
                poll(&p, 1, 100);
                std::lock_guard<std::mutex> l(mLock);
                if (mQuit) return;
            }
        }
    }

    void Pipe::readLoop(int fd)
    {
        std::string have;
        std::vector<char> part(1 << 20);
        size_t seen = 0;
        for (;;)
        {
            pollfd p{fd, POLLIN, 0};
            const int r = poll(&p, 1, 200);
            {
                std::lock_guard<std::mutex> l(mLock);
                if (mQuit) break;
            }
            if (r <= 0) continue;
            const ssize_t n = ::read(fd, part.data(), part.size());
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            have.append(part.data(), (size_t)n);
            size_t from = 0;
            for (size_t end; (end = have.find('\0', std::max(seen, from))) != std::string::npos; from = end + 1) arrived(have.substr(from, end - from));
            have.erase(0, from);
            seen = have.size();
            if (have.size() > (64u << 20)) break;  // not something it ever says
        }
        mOver = true;
        wake();
    }

    void Pipe::arrived(const std::string &m)
    {
        static const std::string kFrame = "{\"method\":\"Page.screencastFrame\"", kData = "\"data\":\"";
        if (m.compare(0, kFrame.size(), kFrame) != 0)
        {
            { std::lock_guard<std::mutex> l(mLock); mCame.push_back(m); }
            wake();
            return;
        }
        // The picture is cut out first: the rest is a short line.
        const size_t a = m.find(kData), b = a == std::string::npos ? a : m.find('"', a + kData.size());
        if (b == std::string::npos) return;
        std::string why;
        const ntwb::Json rest = ntwb::Json::parse(m.substr(0, a + kData.size()) + m.substr(b), why);
        mWork.session = rest["sessionId"].asString();
        const bool good = decodePicture(m.data() + a + kData.size(), b - a - kData.size(), mWork);
        ntwb::Json ack = ntwb::Json::object(), p = ntwb::Json::object();
        p.set("sessionId", rest["params"]["sessionId"]);
        ack.set("id", ++mAck);
        ack.set("method", "Page.screencastFrameAck");
        ack.set("params", p);
        ack.set("sessionId", mWork.session);
        send(ack.dump());
        if (!good) return;
        { std::lock_guard<std::mutex> l(mLock); std::swap(mNew, mWork); mHasNew = true; }
        wake();
    }

    std::vector<std::string> Pipe::take()
    {
        uint64_t n;
        (void)!::read(mWake, &n, sizeof n);
        std::lock_guard<std::mutex> l(mLock);
        std::vector<std::string> v;
        v.swap(mCame);
        return v;
    }

    bool Pipe::takePicture(Picture &into)
    {
        std::lock_guard<std::mutex> l(mLock);
        if (!mHasNew) return false;
        std::swap(into, mNew);
        mHasNew = false;
        return true;
    }
}
}
