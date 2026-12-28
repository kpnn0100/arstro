/* The real synos-clock in a private runtime directory: its socket, its page, and a kill -9. */
#include "../../svc/tests/Check.h"
#include "clock/Clock.h"
#include "svc/Client.h"
#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>

using namespace arstro;

static pid_t launch(const char *program, const std::string &root)
{
    const pid_t p = ::fork();
    if (p == 0)
    {
        ::execl(program, program, "--root", root.c_str(), (char *)nullptr);
        ::_exit(127);
    }
    return p;
}

int main(int, char **argv)
{
    TempDir dir;
    ::setenv("SYNOS_RUNTIME_DIR", (dir.path + "/run").c_str(), 1);
    pid_t pid = launch(argv[1], dir.path);
    svc::Client c("clock");
    std::vector<std::string> events;
    c.watch([&](const svc::Event &e) { events.push_back(svc::formatRecord(e)); });
    const auto up = [&] {
        for (const double end = nowMs() + 10000; nowMs() < end; ::usleep(20000))
            if (c.run("ping").ok) return true;
        return false;
    };
    CHECK(up());
    clock::Clock page;
    CHECK(page.open());
    CHECK_EQ(page.error(), "");

    CHECK(c.run("set bpm=150").ok);
    CHECK(c.run("play").ok);
    const clock::Now a = page.now();
    CHECK(a.running && a.playing && a.bpm == 150);
    ::usleep(200000);
    const int64_t t = clock::monotonicNs();
    const double beat = page.beatAt(t);
    CHECK(beat > a.beatsTotal + 0.49);
    svc::State s(c.run("state --full").lines);
    CHECK(s.flag("available") && s.flag("playing") && s.number("bpm") == 150);
    CHECK(s.flag("rt_granted") == s.text("rt_reason").empty());
    CHECK(s.number("beats_total") >= beat && s.number("beats_total") < beat + 1);
    std::printf("rt_granted=%s %s\n", s.text("rt_granted").c_str(), s.text("rt_reason").c_str());
    CHECK_EQ(c.run("locate nowhere").error, "position: 'nowhere' is not <bar> or <bar>.<beat>, both from 1");
    c.wait(100);
    const auto saw = [&](const std::string &e) { for (const std::string &x : events) if (x.find(e) == 0) return true; return false; };
    CHECK(saw("transport.changed playing=true bar=1 beat=1 why=play"));
    CHECK(saw("tempo.changed bpm=150 source=internal"));
    CHECK(saw("rejected "));

    // Killed in the middle of a show, and started again: the reader's beat never noticed.
    ::kill(pid, SIGKILL);
    ::waitpid(pid, nullptr, 0);
    const double meant = beat + 0.5 * 150 / 60;
    CHECK(std::fabs(page.beatAt(t + 500000000) - meant) < 1e-9);
    pid = launch(argv[1], dir.path);
    CHECK(up());
    CHECK(page.now().running && page.now().playing);
    CHECK(std::fabs(page.beatAt(t + 500000000) - meant) < 1e-9);
    CHECK_EQ(c.run("get bpm").text(), "bpm=150\n");

    ::kill(pid, SIGTERM);
    int status = 1;
    ::waitpid(pid, &status, 0);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    CHECK(!page.now().running && !page.now().playing);
    CHECK(slurp(dir.path + "/config/synos/clock.conf").find("bpm=150") != std::string::npos);
    return finish();
}
