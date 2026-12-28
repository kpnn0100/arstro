/* Small services made with svc/, each on its own thread behind its real socket, and the real synos-cc
 * as a child process. The real services are other units' work; what is tested here is the front end. */
#pragma once
#include "ntwb/Json.h"
#include "svc/Client.h"
#include "svc/Paths.h"
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

using namespace arstro::svc;
using Json = arstro::ntwb::Json;

static int gFailed = 0, gChecks = 0;
#define CHECK(cond) do { ++gChecks; if (!(cond)) { ++gFailed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define HAS(all, part) do { ++gChecks; const std::string a_ = (all), p_ = (part); if (a_.find(p_) == std::string::npos) { ++gFailed; \
    std::printf("FAIL %s:%d  '%s' is not in:\n%s\n", __FILE__, __LINE__, p_.c_str(), a_.c_str()); } } while (0)
#define HASNOT(all, part) do { ++gChecks; const std::string a_ = (all), p_ = (part); if (a_.find(p_) != std::string::npos) { ++gFailed; \
    std::printf("FAIL %s:%d  '%s' should not be in:\n%s\n", __FILE__, __LINE__, p_.c_str(), a_.c_str()); } } while (0)

inline int finish() { std::printf("%d checks, %d failed\n", gChecks, gFailed); return gFailed ? 1 : 0; }
inline void sleepMs(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
inline double nowMs() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
inline std::string slurp(const std::string &p) { std::ifstream in(p, std::ios::binary); std::ostringstream o; o << in.rdbuf(); return o.str(); }

/** A private runtime and state directory, set in the environment the child inherits. */
struct Place
{
    std::string dir;
    Place()
    {
        char a[] = "/dev/shm/synos-mcpt-XXXXXX";
        if (!::mkdtemp(a)) { std::perror("mkdtemp"); std::exit(1); }
        dir = a;
        ::setenv("SYNOS_RUNTIME_DIR", (dir + "/run").c_str(), 1);
        ::setenv("XDG_STATE_HOME", (dir + "/state").c_str(), 1);
        std::filesystem::create_directory(dir + "/run");
        ::signal(SIGPIPE, SIG_IGN);
    }
    ~Place() { std::error_code ignored; std::filesystem::remove_all(dir, ignored); }
};

struct Fake
{
    Service svc;
    std::thread thread;
    explicit Fake(const std::string &name) : svc({name, "3.1", "A test."}) {}
    virtual ~Fake() { stop(); }
    void go()
    {
        std::string error;
        if (!svc.listen("", error)) { ++gFailed; std::printf("FAIL fake: %s\n", error.c_str()); return; }
        thread = std::thread([this] { svc.serve(false); svc.finish(); });
    }
    void stop()
    {
        svc.stop();
        if (thread.joinable()) thread.join();
    }
};

struct FakeAudio : Fake
{
    std::atomic<int> changes{0};
    FakeAudio() : Fake("audio")
    {
        svc.setting(integer("quantum").range(16, 2048).def(256));
        svc.setting(text("label").def(""));
        svc.onSet([this](const Args &, std::string &) { ++changes; return true; });
        svc.field(number("level").transient(), [] { return -12.5; });
        svc.event("measured", {text("node"), number("peak").unit("dB")}, "A measurement is ready.");
        svc.query("measure", {text("node")}, "Level of a node.", [this](const Args &a, Reply &r) {
            r.line("node=" + a.text("node") + " rms=-18");
            svc.emit("measured", {{"node", a.text("node")}, {"peak", -3}});
        });
        svc.command("measure reset", {}, "Forget the peaks.", [this](const Args &, Reply &) { ++changes; });
        svc.command("route", {text("from"), text("to")}, "Connect.", [this](const Args &, Reply &) { ++changes; });
        go();
    }
};

/** The shell as it will be on svc/'s words: Live mode, the agent's mark, a picture, apps. */
struct FakeShell : Fake
{
    std::atomic<bool> live{false};
    std::atomic<int> attached{0}, detached{0}, launched{0}, closed{0};
    std::string png;
    explicit FakeShell(std::string picture) : Fake("shell"), png(std::move(picture))
    {
        svc.field(boolean("live"), [this] { return live.load(); });
        svc.list("app", {text("id")}, "Installed.", [] { return std::vector<Pairs>{{{"id", "synos.clock"}}}; });
        svc.command("agent attach", {}, "An agent is here.", [this](const Args &, Reply &) { ++attached; });
        svc.command("agent detach", {}, "It left.", [this](const Args &, Reply &) { ++detached; });
        svc.command("app launch", {text("id")}, "Open.", [this](const Args &, Reply &) { ++launched; });
        svc.command("shot", {text("file")}, "The screen.", [this](const Args &a, Reply &) {
            std::ofstream(a.text("file"), std::ios::binary) << png;
        });
        go();
    }
};

struct FakeVideo : Fake
{
    std::string png, source = "none";
    explicit FakeVideo(std::string picture) : Fake("video"), png(std::move(picture))
    {
        svc.event("frame.failed", {text("path"), text("error")}, "");
        svc.query("frame", {text("out"), choice("source", {"test", "hdmi", "dead"}).key().optional()}, "One frame.", [this](const Args &a, Reply &r) {
            // The real one's grammar, reply and events (video/docs/API.md).
            source = a.text("source");
            r.line("frame path=" + quoteValue(a.text("out")) + " waiting=true");
            if (source == "dead") { svc.emit("frame.failed", {{"path", a.text("out")}, {"error", "no signal on the input"}}); return; }
            // Answered first and written a little later, in two halves, as a real one may do.
            const std::string to = a.text("out");
            if (late.joinable()) late.join();
            late = std::thread([this, to] {
                sleepMs(150);
                std::ofstream f(to, std::ios::binary);
                f << png.substr(0, png.size() / 2) << std::flush;
                sleepMs(100);
                f << png.substr(png.size() / 2);
            });
        });
        go();
    }
    ~FakeVideo() override { stop(); if (late.joinable()) late.join(); }
    std::thread late;
};

/** Run synos-cc to its end. */
struct Ran { int code = -1; std::string out, err; };
inline Ran cc(const std::string &program, const std::vector<std::string> &args, const std::string &errFile)
{
    int p[2];
    if (::pipe(p) != 0) std::exit(1);
    const pid_t pid = ::fork();
    if (pid == 0)
    {
        ::dup2(p[1], 1);
        ::close(p[0]); ::close(p[1]);
        if (!std::freopen(errFile.c_str(), "w", stderr)) ::_exit(126);
        std::vector<char *> v{const_cast<char *>(program.c_str())};
        for (const std::string &a : args) v.push_back(const_cast<char *>(a.c_str()));
        v.push_back(nullptr);
        ::execv(program.c_str(), v.data());
        ::_exit(127);
    }
    ::close(p[1]);
    Ran r;
    char buf[8192];
    for (ssize_t n; (n = ::read(p[0], buf, sizeof buf)) > 0;) r.out.append(buf, (size_t)n);
    ::close(p[0]);
    int status = 0;
    ::waitpid(pid, &status, 0);
    r.code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    r.err = slurp(errFile);
    return r;
}
