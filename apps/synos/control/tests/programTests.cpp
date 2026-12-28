/* The real synos-control and synos-clock together, in a private runtime directory, with fake devices. */
#include "../../svc/tests/Check.h"
#include "clock/Clock.h"
#include "svc/Client.h"
#include <cmath>
#include <csignal>
#include <random>
#include <sys/wait.h>

using namespace arstro;

static pid_t launch(std::vector<std::string> args)
{
    const pid_t p = ::fork();
    if (p != 0) return p;
    std::vector<char *> a;
    for (std::string &s : args) a.push_back(&s[0]);
    a.push_back(nullptr);
    ::execv(a[0], a.data());
    ::_exit(127);
}
static int end(pid_t p)
{
    int status = -1;
    ::kill(p, SIGTERM);
    ::waitpid(p, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
static bool up(svc::Client &c)
{
    for (const double end = nowMs() + 10000; nowMs() < end; ::usleep(20000))
        if (c.run("ping").ok) return true;
    return false;
}

static std::string shell(const std::string &line)
{
    std::string out;
    FILE *f = ::popen((line + " 2>&1").c_str(), "r");
    char b[512];
    while (f && std::fgets(b, sizeof b, f)) out += b;
    if (f) ::pclose(f);
    return out;
}

/** A machine with no sequencer: alsa-lib with an empty configuration cannot open one either. */
static void noSequencer(const std::string &control)
{
    const std::string none = "ALSA_CONFIG_PATH=/dev/null " + control;
    const std::string why = "no ALSA sequencer (/dev/snd/seq): No such file or directory";
    CHECK(shell(none + " --once 'get available'").find("available=false\n") != std::string::npos);
    CHECK(shell(none + " --once 'get reason'").find("reason=\"" + why + "\"\n") != std::string::npos);
    CHECK(shell(none + " --once 'get backend'").find("backend=fake\n") != std::string::npos);
    CHECK(shell(none + " --backend alsa --once 'get backend'").find("backend=none\n") != std::string::npos);
    CHECK(shell(none + " --backend alsa --once 'fake plug a in'").find("error: only with --backend fake; this is the none backend") != std::string::npos);
    CHECK_EQ(shell(control + " --backend jack"), "synos-control: --backend: 'jack' is not one of alsa|fake\n");
    CHECK_EQ(shell(control + " --backend"), "synos-control: --backend: '' is not one of alsa|fake\n");
}

int main(int, char **argv)
{
    TempDir dir;
    ::setenv("SYNOS_RUNTIME_DIR", (dir.path + "/run").c_str(), 1);
    const std::string control = argv[1], clockProgram = argv[2];
    noSequencer(control);
    pid_t pc = launch({control, "--backend", "fake", "--root", dir.path});
    svc::Client c("control"), k("clock");
    CHECK(up(c));
    CHECK_EQ(c.run("get available").text(), "available=true\n");
    for (const char *p : {"keys in", "synth out", "looper both"}) CHECK(c.run(std::string("fake plug ") + p).ok);
    CHECK(c.run("route add keys looper").ok);
    CHECK(c.run("route add looper synth").ok);
    CHECK(c.run("clock out add synth").ok);
    CHECK(c.run("clock in set keys").ok);
    CHECK_EQ(c.run("route add synth keys").error, "from: 'synth' does not give MIDI");

    // Restarted: what was asked for is there again.
    CHECK(end(pc) == 0);
    pc = launch({control, "--root", dir.path, "--backend", "fake"});
    CHECK(up(c));
    svc::State s(c.run("state").lines);
    CHECK(s.rows("routes").size() == 2 && !s.rows("routes")[0].flag("active"));
    CHECK(s.text("clock_out") == "synth" && s.text("clock_in") == "keys");
    for (const char *p : {"keys in", "synth out", "looper both"}) CHECK(c.run(std::string("fake plug ") + p).ok);
    s = svc::State(c.run("state").lines);
    CHECK(s.rows("routes").size() == 2 && s.rows("routes")[0].flag("active") && s.rows("routes")[1].flag("active"));

    // synos-clock was not there. It comes, and is found.
    ::usleep(700000);
    CHECK_EQ(c.run("get clock_running").text(), "clock_running=false\n");
    pid_t pk = launch({clockProgram, "--root", dir.path});
    CHECK(up(k));
    CHECK(k.run("set source=midi").ok);
    ::usleep(700000);
    CHECK_EQ(c.run("get clock_running").text(), "clock_running=true\n");

    // A drum machine at 132 bpm with 1 ms of jitter each way plays into one, and the other follows it.
    std::mt19937 rng(5);
    std::uniform_int_distribution<int64_t> jitter(0, 2000000);
    int64_t meant = clock::monotonicNs() + 5000000;
    clock::Clock page;
    CHECK(page.open());
    double worst = 0;
    int64_t first = 0;
    for (int i = 0; i < 24 * 8; ++i)
    {
        if (i == 24 * 2) { CHECK(c.run("fake play keys start").ok); first = meant + 1000000; }
        const int64_t at = meant + jitter(rng);
        while (clock::monotonicNs() < at) ::usleep(50);
        CHECK(c.run("fake play keys clock at=" + std::to_string(at)).ok);
        meant += (int64_t)(6e10 / 24 / 132);
        if (i > 24 * 3)
        {
            const int64_t t = clock::monotonicNs();
            worst = std::max(worst, std::fabs(page.beatAt(t) - (double)(t - first) * 132 / 6e10) * 6e4 / 132);
        }
    }
    const svc::State now(k.run("state --full").lines);
    std::printf("both programs, 132 bpm with +-1 ms: bpm=%s, midi_bpm=%s, measured jitter %s ms rms, position within %.2f ms\n", now.text("bpm").c_str(),
                now.text("midi_bpm").c_str(), now.text("midi_jitter_ms").c_str(), worst);
    CHECK(std::fabs(now.number("bpm") - 132) <= 0.2);
    CHECK(now.flag("playing") && now.flag("midi_locked"));
    CHECK(now.number("midi_jitter_ms") > 0.4 && now.number("midi_jitter_ms") < 1.5);
    CHECK(worst < 3);
    CHECK_EQ(c.run("get clock_in_reason").text(), "clock_in_reason=\"\"\n");

    // The synth got a start and as many ticks as the tempo says.
    int starts = 0, ticks = 0;
    svc::Record r;
    for (const std::string &l : c.run("fake heard synth last=4096").lines)
    {
        CHECK(svc::parseRecord(l, r));
        if (r.text("type") == "start") { ++starts; ticks = 0; }
        ticks += r.text("type") == "clock" && starts;
    }
    // Only the clock's: a fake looper passes nothing on, so the drum machine's own ticks end there.
    CHECK(starts == 1);
    CHECK(std::abs(ticks - 24 * 6) <= 2);

    // Pulled out and put back while it plays: it is told where the song is.
    CHECK(c.run("fake unplug synth").ok && c.run("fake plug synth out").ok);
    ::usleep(300000);
    const std::string again = c.run("fake heard synth").text();
    CHECK(again.find("type=position value=") != std::string::npos && again.find("type=continue") != std::string::npos);

    CHECK(end(pk) == 0);
    CHECK(end(pc) == 0);
    CHECK_EQ(k.run("ping").ok ? "there" : "gone", "gone");
    return finish();
}
