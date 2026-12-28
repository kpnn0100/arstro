/* The real program over its socket, killed in the middle of things (R-VIDEO-2, R-VIDEO-7).  programTests <synos-video> */
#include "Check.h"
#include "svc/Client.h"
#include <csignal>
#include <sys/wait.h>

struct Program
{
    pid_t pid = -1;
    std::string socket;
    std::vector<std::string> events;
    std::unique_ptr<as::Client> client;
    Program(const std::string &exe, const std::string &root)
    {
        std::filesystem::create_directories(root + "/run");
        socket = root + "/run/video.sock";
        pid = ::fork();
        if (pid == 0) { ::execl(exe.c_str(), exe.c_str(), "--root", root.c_str(), "--socket", socket.c_str(), (char *)nullptr); ::_exit(127); }
        client = std::make_unique<as::Client>("video", socket);
        client->watch([this](const as::Event &e) { events.push_back(as::formatRecord(e)); });
        for (int i = 0; i < 100 && !client->run("get available", 200).ok; ++i) ::usleep(50000);
    }
    ~Program() { end(SIGTERM); }
    int end(int sig)
    {
        if (pid < 0) return 0;
        ::kill(pid, sig);
        int st = 0;
        ::waitpid(pid, &st, 0);
        pid = -1;
        return st;
    }
    std::string ok(const std::string &line)
    {
        const as::Result r = client->run(line, 5000);
        ++gChecks;
        if (!r.ok) { ++gFailed; std::printf("FAIL '%s': %s\n", line.c_str(), r.error.c_str()); }
        return r.text();
    }
    bool event(const std::string &prefix, int ms = 20000)
    {
        const uint64_t end = av::monotonicNs() + (uint64_t)ms * 1000000;
        for (;;)
        {
            for (const auto &e : events) if (e.compare(0, prefix.size(), prefix) == 0) return true;
            if (av::monotonicNs() > end) { std::printf("  no event %s; the last: %s\n", prefix.c_str(), events.empty() ? "none" : events.back().c_str()); return false; }
            client->wait(50);
        }
    }
    void frames(int n) { for (int i = 0; i < 200; ++i) { const std::string t = ok("get frames"); if (std::atoi(t.substr(t.find('=') + 1).c_str()) >= n) return; ::usleep(50000); } }
};
/** Processes started from this test's programs that are still alive. */
static int left(const std::string &mark)
{
    int n = 0;
    std::error_code ec;
    for (const auto &d : std::filesystem::directory_iterator("/proc", ec))
    {
        const std::string pid = d.path().filename();
        if (!isdigit((unsigned char)pid[0]) || std::atoi(pid.c_str()) == ::getpid()) continue;
        if (slurp("/proc/" + pid + "/cmdline").find(mark) != std::string::npos) ++n;
    }
    return n;
}

int main(int argc, char **argv)
{
    WORKER_FIRST();
    if (argc < 2) return 2;
    TempDir dir;
    const std::string exe = argv[1], root = dir.path + "/root";
    script(dir.path + "/slow", "case \"$*\" in *magicyuv*) sleep 3;; esac\nexec ffmpeg \"$@\"\n");
    std::string raw;
    {
        Program p(exe, root);
        p.ok("set size=320x180 rate=60 pixels=NV16 mode=raw audio=test");
        p.ok("record start");
        CHECK(p.event("recording.started"));
        p.frames(30);
        CHECK(!p.client->run("record start").ok);
        // pulled out of the wall while it records
        p.end(SIGKILL);
    }
    for (int i = 0; i < 40 && left(dir.path); ++i) ::usleep(100000);
    CHECK_EQ(left(dir.path), 0);  // no coder outlives the service
    {
        Program p(exe, root);
        CHECK(p.event("take.repaired"));
        CHECK(p.event("variant.removed"));  // and its copy was made and passed
        const std::string t = p.ok("state");
        CHECK(t.find("state=recovered") != std::string::npos && t.find("magicyuv") != std::string::npos);
        ::setenv("SYNOS_FFMPEG", (dir.path + "/slow").c_str(), 1);
    }
    {
        Program p(exe, root);  // its coder is slow
        p.ok("set lossless_when=after");
        p.ok("record start");
        p.frames(20);
        p.ok("record stop");
        CHECK(p.event("job.started"));
        p.end(SIGKILL);
    }
    ::unsetenv("SYNOS_FFMPEG");
    {
        Program p(exe, root);
        CHECK(p.event("job.done"));
        CHECK(p.event("variant.removed"));
        bool second = false;
        for (const auto &e : p.events) second |= e.find("job.started") == 0 && e.find("attempt=2") != std::string::npos;
        CHECK(second);  // an interruption counts
        const int st = p.end(SIGTERM);
        CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0);
    }
    for (int i = 0; i < 40 && left(dir.path); ++i) ::usleep(100000);
    CHECK_EQ(left(dir.path), 0);
    int files = 0;
    for (const auto &f : std::filesystem::recursive_directory_iterator(root + "/takes")) { files += f.path().extension() == ".mkv"; CHECK(f.path().extension() != ".arh" && f.path().extension() != ".part"); }
    CHECK_EQ(files, 2);
    return finish();
}
