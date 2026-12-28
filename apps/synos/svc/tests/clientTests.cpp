#include "Live.h"
using namespace arstro::svc;

static bool until(Client &c, const std::function<bool()> &done, int ms = 3000)
{
    const double end = nowMs() + ms;
    while (!done() && nowMs() < end) { c.poll(); ::usleep(2000); }  // a frame loop
    return done();
}

static void test_nobody_there()
{
    Client c("rig");
    CHECK(!available("rig") && !c.connected());
    const Result r = c.run("ping");
    CHECK(!r.ok && r.error.find("rig: not running") == 0);
    int calls = 0;
    std::string why;
    CHECK(!c.send("ping", [&](const Result &x) { ++calls; why = x.error; }));
    CHECK(calls == 0);  // never from inside send()
    const double t = nowMs();
    for (int i = 0; i < 1000; ++i) c.poll();
    CHECK(nowMs() - t < 500);
    CHECK(calls == 1 && why.find("not running") != std::string::npos && !c.error().empty());
}

static void test_it_comes_back_after_a_restart()
{
    Client c("rig"), blocking("rig");
    std::vector<std::string> seen;
    c.watch([&](const Event &e) { seen.push_back(formatRecord(e)); });
    {
        Live l;
        CHECK(until(c, [&] { return c.connected(); }) && c.connections() == 1 && c.error().empty());
        CHECK(c.run("ping").ok);
        CHECK(blocking.run("set gain=5").ok);
        CHECK(until(c, [&] { return !seen.empty(); }) && seen[0] == "setting.changed key=gain value=5");
    }
    CHECK(until(c, [&] { return !c.connected(); }) && c.error().find("rig: ") == 0);
    CHECK(!blocking.run("ping").ok);
    Live again;
    CHECK(until(c, [&] { return c.connected(); }) && c.connections() == 2);
    CHECK(c.run("ping").ok);  // its `watch` went first
    seen.clear();
    CHECK_EQ(blocking.run("get gain").text(), "gain=0\n");
    CHECK(blocking.run("set gain=7").ok);
    CHECK(until(c, [&] { return !seen.empty(); }) && seen[0] == "setting.changed key=gain value=7");  // watching again by itself
}

static void test_a_restart_between_two_runs_is_not_noticed()
{
    Client c("rig");
    { Live l; CHECK(c.run("ping").ok); }
    Live l;
    CHECK(c.run("ping").ok);
    CHECK(c.connections() == 2);
}

static void test_a_late_reply_belongs_to_its_own_command()
{
    // A service that answers only when told to: drive the Rig by hand.
    Rig rig;
    std::string e;
    CHECK(rig.svc.listen("", e));
    Client c("rig");
    const Result r = c.run("echo first", 50);
    CHECK(!r.ok);
    CHECK_EQ(r.error, "rig: no answer in time; the command may still have run");
    std::string second;
    CHECK(c.send("echo second", [&](const Result &x) { second = x.text(); }));
    for (int i = 0; i < 20 && second.empty(); ++i) { rig.svc.step(5); c.poll(); }
    CHECK_EQ(second, "second\n");
    // The service goes with a command unanswered: that is said, once, and it is not sent again.
    int calls = 0;
    bool ok = true;
    c.send("go 100", [&](const Result &x) { ++calls; ok = x.ok; });
    rig.svc.finish();
    CHECK(until(c, [&] { return calls > 0; }) && calls == 1 && !ok);
    CHECK(rig.runs == 0);
    CHECK_EQ(c.run("a\nb").error, "a command is one line");
}

static void test_callbacks_may_use_the_client()
{
    Live l;
    Client c("rig");
    std::string got;
    c.send("echo 1", [&](const Result &a) {
        got += a.text();
        got += c.run("echo 2").text();
        c.send("echo 3", [&](const Result &b) { got += b.text(); });
    });
    CHECK(until(c, [&] { return got.size() == 6; }));
    CHECK_EQ(got, "1\n2\n3\n");
}

static void test_state_is_read_back()
{
    Live l;
    Client c("rig");
    c.run("set gain=-6 label=\"my mic\"");
    const State s(c.run("state --full").lines);
    CHECK(s.number("rate") == 48000 && s.number("gain") == -6 && !s.flag("mute") && !s.has("nope"));
    CHECK_EQ(s.text("label"), "my mic");
    CHECK(s.rows("device").size() == 2 && s.rows("device")[0].text("name") == "Big Mic");
}

int main()
{
    TempDir dir;
    ::setenv("SYNOS_RUNTIME_DIR", dir.path.c_str(), 1);
    test_nobody_there();
    test_it_comes_back_after_a_restart();
    test_a_restart_between_two_runs_is_not_noticed();
    test_a_late_reply_belongs_to_its_own_command();
    test_callbacks_may_use_the_client();
    test_state_is_read_back();
    return finish();
}
