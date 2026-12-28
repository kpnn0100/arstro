#include "Live.h"
#include <algorithm>
#include <atomic>
#include <sys/wait.h>
using namespace arstro::svc;

static void test_the_bytes_on_the_wire()
{
    Live l;
    const int fd = rawConnect(socketPath("rig"));
    CHECK(fd >= 0);
    // Several lines in one write, then the end of the input: all are answered, in order.
    sendRaw(fd, "ping\r\necho ok \"error: x\" \"[evt] y\" \\z plain\nfly\nset gain=3\nset gain=4");
    ::shutdown(fd, SHUT_WR);
    CHECK_EQ(readAll(fd), "pong\nok\n"
                          "\\ok\n\\error: x\n\\[evt] y\n\\\\z\nplain\nok\n"
                          "error: unknown command 'fly' — see help\n"
                          "ok\n");
    ::close(fd);
    Client c("rig");
    CHECK_EQ(c.run("get gain").text(), "gain=3\n");  // the line that was cut off did not run
    struct stat st{};
    CHECK(::stat(socketPath("rig").c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);
}

static void test_events_come_before_the_reply_and_never_inside()
{
    Live l;
    const int fd = rawConnect(socketPath("rig"));
    sendRaw(fd, "watch\nset gain=1 mute=on\nfly\n");
    ::shutdown(fd, SHUT_WR);  // a watcher that says no more keeps its stream
    CHECK_EQ(readAll(fd, 300), "ok\n[evt] setting.changed key=gain value=1\n[evt] setting.changed key=mute value=true\nok\n"
                               "[evt] rejected line=fly message=\"unknown command 'fly' — see help\"\nerror: unknown command 'fly' — see help\n");
    l.rig.svc.post("tick", {{"n", 5}});
    CHECK_EQ(readAll(fd, 300), "[evt] tick n=5\n");
    ::close(fd);
}

static void test_two_clients_and_a_watcher()
{
    Live l;
    Client a("rig"), b("rig"), w("rig");
    std::vector<std::string> seen;
    w.watch([&](const Event &e) { seen.push_back(formatRecord(e)); });
    CHECK(w.run("ping").ok);
    int badA = 0, badB = 0;
    const auto many = [](Client &c, const std::string &who, int &bad) {
        for (int i = 0; i < 200; ++i) bad += c.run("echo " + who + std::to_string(i)).text() != who + std::to_string(i) + "\n";
    };
    std::thread other([&] { many(b, "b", badB); });
    many(a, "a", badA);
    other.join();
    CHECK(badA == 0 && badB == 0);
    CHECK(a.run("set gain=2").ok && b.run("burst 3").ok);
    const double until = nowMs() + 3000;
    while (seen.size() < 4 && nowMs() < until) w.wait(100);
    CHECK(seen == (std::vector<std::string>{"setting.changed key=gain value=2", "tick n=0", "tick n=1", "tick n=2"}));
    const Result doc = a.run("api --json");
    CHECK(doc.ok && doc.text() == apiJson(l.rig.svc.spec()));
}

static void test_a_stalled_watcher_blocks_nobody()
{
    Live l("rig", 64 * 1024);
    const int stalled = rawConnect(socketPath("rig"));
    sendRaw(stalled, "watch\n");
    Client c("rig"), good("rig");
    std::vector<std::string> dropped;
    size_t ticks = 0;
    good.watch([&](const Event &e) { if (e.name == "client.dropped") dropped.push_back(e.text("reason")); else if (e.name == "tick") ++ticks; });
    CHECK(good.run("ping").ok);
    double worst = 0;
    int bad = 0;
    // 50000 events of 14 bytes and more: far over the kernel's buffer and ours together.
    for (int i = 0; i < 100; ++i)
    {
        const double t = nowMs();
        bad += !c.run("burst 500").ok;
        worst = std::max(worst, nowMs() - t);
        while (good.wait(0)) {}
    }
    const double until = nowMs() + 5000;
    while ((dropped.empty() || ticks < 50000) && nowMs() < until) good.wait(50);
    CHECK(bad == 0);
    CHECK(worst < 1000);
    CHECK(dropped.size() == 1 && dropped[0] == "stalled");
    CHECK(ticks == 50000);   // the watcher that reads misses nothing
    std::printf("  slowest command beside a stalled watcher: %.1f ms\n", worst);
    CHECK(!readAll(stalled, 500).empty());
    ::close(stalled);
}

static void test_one_that_asks_and_does_not_read_is_held_back()
{
    Live l("rig", 64 * 1024);
    const int fd = rawConnect(socketPath("rig"));
    std::string ask;
    for (int i = 0; i < 100; ++i) ask += "big 1000\n";  // 10 MB of answers
    sendRaw(fd, ask);
    Client c("rig");
    for (int i = 0; i < 20; ++i) CHECK(c.run("ping").ok);
    ::shutdown(fd, SHUT_WR);
    CHECK(readAll(fd).size() == 100 * (1000 * 100 + 3));  // late, but whole
    ::close(fd);

    const int fd2 = rawConnect(socketPath("rig"));
    sendRaw(fd2, std::string(66 * 1024, 'a'));
    CHECK_EQ(readAll(fd2), "error: the line is longer than 65536 bytes\n");
    ::close(fd2);
    CHECK(c.run("ping").ok);
}

static void test_who_may_listen()
{
    const std::string path = socketPath("rig");
    std::string e;
    {
        // A dead process: it ended without cleaning up.
        const pid_t pid = ::fork();
        if (pid == 0) { Rig r; std::string x; ::_exit(r.svc.listen("", x) ? 0 : 1); }
        int st = 0;
        ::waitpid(pid, &st, 0);
        CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0 && ::access(path.c_str(), F_OK) == 0);
        CHECK(!available("rig"));
        Rig r;
        CHECK(r.svc.listen("", e) && available("rig"));
        Rig second;
        CHECK(!second.svc.listen("", e));
        CHECK_EQ(e, "synos-rig is already running at " + path);
        CHECK(available("rig"));  // and the refusal did not hurt the first
    }
    CHECK(::access(path.c_str(), F_OK) != 0);  // a clean end leaves no socket
    {
        // Someone else's live socket, without our lock.
        sockaddr_un a{};
        a.sun_family = AF_UNIX;
        std::snprintf(a.sun_path, sizeof a.sun_path, "%s", path.c_str());
        const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
        CHECK(::bind(fd, (sockaddr *)&a, sizeof a) == 0 && ::listen(fd, 1) == 0);
        Rig r;
        CHECK(!r.svc.listen("", e) && e.find("already running") != std::string::npos);
        ::close(fd);
        ::unlink(path.c_str());
    }
    { std::ofstream f(path); f << "precious"; }
    Rig r;
    CHECK(!r.svc.listen("", e));
    CHECK_EQ(e, path + " exists and is not a socket");
    CHECK_EQ(slurp(path), "precious");
    ::unlink(path.c_str());

    CHECK(!r.svc.listen("/tmp/" + std::string(120, 'x'), e));
    CHECK(e.find("the socket path is 125 bytes and the limit is 107") == 0);
    CHECK(!r.svc.listen("/nonexistent/x.sock", e) && e.find("No such file") != std::string::npos);
}

static void test_ten_that_start_together()
{
    for (int round = 0; round < 40; ++round)
    {
        // On a dead process's file, where every one of them may decide to replace it.
        sockaddr_un a{};
        a.sun_family = AF_UNIX;
        std::snprintf(a.sun_path, sizeof a.sun_path, "%s", socketPath("rig").c_str());
        const int dead = ::socket(AF_UNIX, SOCK_STREAM, 0);
        CHECK(::bind(dead, (sockaddr *)&a, sizeof a) == 0);
        ::close(dead);
        std::atomic<int> won{0}, here{0};
        const auto meet = [&](int n) { ++here; while (here < n) std::this_thread::yield(); };
        std::vector<std::thread> t;
        for (int i = 0; i < 10; ++i)
            t.emplace_back([&] {
                Rig r;
                std::string e;
                meet(10);
                if (r.svc.listen("", e)) ++won;
                meet(20);
            });
        for (std::thread &x : t) x.join();
        CHECK(won == 1);
    }
}

static void test_the_runtime_dir()
{
    const std::string keep = std::getenv("SYNOS_RUNTIME_DIR"), deep = keep + "/deep/er";
    ::setenv("SYNOS_RUNTIME_DIR", deep.c_str(), 1);
    {
        Rig r;
        std::string e;
        CHECK(r.svc.listen("", e));
        struct stat st{};
        CHECK(::stat(deep.c_str(), &st) == 0 && (st.st_mode & 0777) == 0700);
        CHECK_EQ(r.svc.listeningAt(), deep + "/rig.sock");
    }
    ::unsetenv("SYNOS_RUNTIME_DIR");
    ::setenv("XDG_RUNTIME_DIR", "/run/user/7", 1);
    CHECK_EQ(socketPath("audio"), "/run/user/7/synos/audio.sock");
    ::setenv("XDG_RUNTIME_DIR", "", 1);
    CHECK_EQ(socketPath("audio"), "/tmp/synos-" + std::to_string(::getuid()) + "/audio.sock");
    ::setenv("SYNOS_RUNTIME_DIR", keep.c_str(), 1);
}

int main()
{
    TempDir dir;
    ::setenv("SYNOS_RUNTIME_DIR", dir.path.c_str(), 1);
    test_the_bytes_on_the_wire();
    test_events_come_before_the_reply_and_never_inside();
    test_two_clients_and_a_watcher();
    test_a_stalled_watcher_blocks_nobody();
    test_one_that_asks_and_does_not_read_is_held_back();
    test_who_may_listen();
    test_ten_that_start_together();
    test_the_runtime_dir();
    return finish();
}
