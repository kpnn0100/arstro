/*
 *  synos-shell — L2 tests: the real service, driven by text lines, no display (arstro.rule §4).
 *  Plain asserts in the suite's existing style; no framework.
 */
#include "../core/AppRegistry.h"
#include "../core/Media.h"
#include "../core/ShellService.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace arstro::shell;

static int gFailed = 0, gChecks = 0;
#define CHECK(cond) do { ++gChecks; if (!(cond)) { ++gFailed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

struct Rig
{
    ShellService svc;
    std::vector<std::string> events;
    Rig()
    {
        svc.subscribe([this](const Event &e) { events.push_back(formatEvent(e)); });
        svc.setScanner([] {
            std::vector<AppInfo> a(3);
            a[0].id = "synos.settings"; a[0].name = "Settings"; a[0].exec = "/x/settings"; a[0].system = true;
            a[1].id = "synos.clock"; a[1].name = "Clock"; a[1].exec = "/x/clock";
            a[2].id = "synos.notes"; a[2].name = "Notes"; a[2].exec = "/x/notes";
            return a;
        });
        svc.run("screen 1280 800");
        svc.run("apps rescan");
        events.clear();
    }
    bool saw(const std::string &prefix) const
    {
        for (const std::string &e : events)
            if (e.compare(0, prefix.size(), prefix) == 0) return true;
        return false;
    }
    /** A straight swipe: `steps` samples, `ms` long, then up. */
    void swipe(double x0, double y0, double x1, double y1, double ms, int steps = 12, double holdMs = 0)
    {
        static double t = 1000;
        t += 500;
        char b[128];
        std::snprintf(b, sizeof b, "touch down %g %g %g", x0, y0, t);
        svc.run(b);
        for (int i = 1; i <= steps; ++i)
        {
            const double k = (double)i / steps;
            std::snprintf(b, sizeof b, "touch move %g %g %g", x0 + (x1 - x0) * k, y0 + (y1 - y0) * k, t + ms * k);
            svc.run(b);
        }
        if (holdMs > 0)
        {
            std::snprintf(b, sizeof b, "touch move %g %g %g", x1, y1, t + ms + holdMs);
            svc.run(b);
        }
        std::snprintf(b, sizeof b, "touch up %g %g %g", x1, y1, t + ms + holdMs + 1);
        svc.run(b);
    }
};

static void test_launch_focus_and_lifecycle()
{
    Rig r;
    CHECK(r.svc.run("app launch synos.clock"));
    CHECK(r.saw("task.spawn task=1 app=synos.clock"));
    CHECK(r.saw("nav.changed state=app task=1"));
    CHECK(r.svc.model().tasks[0].state == TaskState::Starting);
    CHECK(r.svc.run("task connected 1"));
    CHECK(r.saw("task.state task=1 state=running"));
    // A second app pauses the first; launching the first again focuses it, it does not respawn.
    r.svc.run("app launch synos.notes");
    r.svc.run("task connected 2");
    CHECK(r.svc.model().task(1)->state == TaskState::Paused);
    r.events.clear();
    CHECK(r.svc.run("app launch synos.clock"));
    CHECK(!r.saw("task.spawn"));
    CHECK(r.svc.model().focusedTask == 1);
    CHECK(r.svc.model().tasks[0].id == 1);  // most recently used first
    CHECK(r.svc.model().task(1)->state == TaskState::Running);
    CHECK(r.svc.model().task(2)->state == TaskState::Paused);
}

static void test_unknown_input_is_rejected_by_name()
{
    Rig r;
    CHECK(!r.svc.run("app launch synos.nope"));
    CHECK(r.svc.model().lastError.find("synos.nope") != std::string::npos);
    CHECK(r.saw("error message="));
    CHECK(!r.svc.run("set brightnes=0.5"));
    CHECK(r.svc.model().lastError.find("brightnes") != std::string::npos);
    CHECK(!r.svc.run("frobnicate"));
    CHECK(!r.svc.run("nav home now"));
    CHECK(!r.svc.run("set brightness=7"));
    CHECK(r.svc.model().settings.at("brightness") == "1");
    // All or nothing: a bad second pair leaves the first unapplied.
    r.events.clear();
    CHECK(!r.svc.run("set volume=0.2 wifi=maybe"));
    CHECK(r.svc.model().settings.at("volume") == "0.6");
    CHECK(!r.saw("setting.changed"));
    CHECK(r.svc.run("set volume=0.2 wifi=off"));
    CHECK(r.svc.model().settings.at("wifi") == "false");
    CHECK(r.saw("setting.changed key=volume value=0.2"));
    CHECK(r.svc.model().lastError.empty());
}

static void test_home_gesture_fast_goes_home_slow_goes_recents()
{
    Rig r;
    r.svc.run("app launch synos.clock");
    r.svc.run("task connected 1");
    r.events.clear();
    // A fast flick from the bottom edge: home.
    r.swipe(640, 795, 640, 560, 110);
    CHECK(r.saw("gesture.begin kind=home"));
    CHECK(r.saw("gesture.end kind=home result=home"));
    CHECK(r.svc.model().nav == NavState::Home);
    CHECK(r.svc.model().task(1)->state == TaskState::Paused);
    // Back into the app, then a slow drag that pauses before lifting: recents.
    r.svc.run("task focus 1");
    r.events.clear();
    r.swipe(640, 795, 640, 600, 500, 12, 200);
    CHECK(r.saw("gesture.end kind=home result=recents"));
    CHECK(r.svc.model().nav == NavState::Recents);
    // From recents a swipe up goes home.
    r.swipe(640, 795, 640, 600, 300);
    CHECK(r.svc.model().nav == NavState::Home);
    // A short nudge is cancelled: nothing changes.
    r.svc.run("task focus 1");
    r.events.clear();
    r.swipe(640, 795, 640, 775, 200, 6, 200);
    CHECK(r.saw("gesture.end kind=home result=cancelled"));
    CHECK(r.svc.model().nav == NavState::App);
}

static void test_a_tap_or_a_sideways_drag_on_the_edge_stays_the_apps()
{
    Rig r;
    r.svc.run("app launch synos.clock");
    r.svc.run("task connected 1");
    r.events.clear();
    r.svc.run("touch down 640 795 10");
    CHECK(!r.svc.lastTouch().consumed);
    r.svc.run("touch up 640 795 60");
    CHECK(!r.svc.lastTouch().consumed);
    CHECK(!r.saw("gesture.begin"));
    r.swipe(300, 795, 700, 790, 200);  // sideways along the bottom edge
    CHECK(!r.saw("gesture.begin"));
    // The claim arrives on the sample that crosses the slop, and only then is the app cancelled.
    r.svc.run("touch down 640 795 2000");
    r.svc.run("touch move 640 790 2010");
    CHECK(!r.svc.lastTouch().claimedNow && !r.svc.lastTouch().consumed);
    r.svc.run("touch move 640 780 2020");
    CHECK(r.svc.lastTouch().claimedNow && r.svc.lastTouch().consumed);
    CHECK(r.svc.model().gesture.kind == GestureKind::Home);
    CHECK(r.svc.model().gesture.dy == -15);
    r.svc.run("touch cancel 640 780 2030");
    CHECK(r.saw("gesture.end kind=home result=cancelled"));
    CHECK(r.svc.model().gesture.kind == GestureKind::None);
}

static void test_back_gesture_and_back_routing()
{
    Rig r;
    r.svc.run("app launch synos.clock");
    r.svc.run("task connected 1");
    r.events.clear();
    r.swipe(4, 400, 120, 404, 180);
    CHECK(r.saw("gesture.begin kind=back"));
    CHECK(r.saw("gesture.end kind=back result=back"));
    CHECK(r.saw("task.back task=1"));           // the app is asked first
    CHECK(r.svc.model().nav == NavState::App);  // and nothing moves until it answers
    CHECK(r.svc.run("task back-unhandled 1"));
    CHECK(r.svc.model().nav == NavState::Home);
    // From the right edge too; a short pull is cancelled.
    r.svc.run("task focus 1");
    r.events.clear();
    r.swipe(1276, 400, 1250, 400, 180);
    CHECK(r.saw("gesture.end kind=back result=cancelled"));
    r.swipe(1276, 400, 1150, 400, 180);
    CHECK(r.saw("task.back task=1"));
    // On the home screen the side edges are not a gesture at all.
    r.svc.run("nav home");
    r.events.clear();
    r.swipe(4, 400, 200, 400, 180);
    CHECK(!r.saw("gesture.begin"));
    // Back closes the shade first, and leaves recents.
    r.svc.run("shade open");
    r.svc.run("nav back");
    CHECK(!r.svc.model().shadeOpen);
    r.svc.run("nav recents");
    r.svc.run("nav back");
    CHECK(r.svc.model().nav == NavState::App);
}

static void test_shade_gestures()
{
    Rig r;
    r.swipe(640, 6, 640, 420, 250);
    CHECK(r.saw("gesture.begin kind=shade-open"));
    CHECK(r.svc.model().shadeOpen);
    // While it is open nothing else can be claimed, and a press in the middle is not a gesture.
    r.events.clear();
    r.swipe(640, 400, 640, 200, 200);
    CHECK(!r.saw("gesture.begin"));
    r.swipe(640, 790, 640, 300, 250);
    CHECK(r.saw("gesture.end kind=shade-close result=shade-closed"));
    CHECK(!r.svc.model().shadeOpen);
    // A small pull that is let go slowly springs back.
    r.events.clear();
    r.swipe(640, 6, 640, 90, 400, 12, 200);
    CHECK(r.saw("gesture.end kind=shade-open result=cancelled"));
    CHECK(!r.svc.model().shadeOpen);
}

static void test_close_and_exit()
{
    Rig r;
    r.svc.run("app launch synos.clock");
    r.svc.run("app launch synos.notes");
    r.svc.run("nav recents");
    r.events.clear();
    CHECK(r.svc.run("app close 2"));
    CHECK(r.saw("task.kill task=2"));
    CHECK(r.saw("task.closed task=2 app=synos.notes"));
    CHECK(r.svc.model().nav == NavState::Recents);  // a card is left, so recents stays
    CHECK(r.svc.model().focusedTask == 1);
    CHECK(r.svc.run("app close 1"));
    CHECK(r.svc.model().nav == NavState::Home);
    CHECK(r.svc.model().tasks.empty());
    // A process that dies on its own is removed without a kill.
    r.svc.run("app launch synos.clock");
    r.events.clear();
    CHECK(r.svc.run("task exited 3"));
    CHECK(!r.saw("task.kill"));
    CHECK(r.svc.model().nav == NavState::Home);
    CHECK(!r.svc.run("app close 99"));
}

static void test_notifications()
{
    Rig r;
    CHECK(r.svc.run("notify post title=\"Build finished\" body=\"cosmo 2.1 is ready\" app=synos.settings"));
    CHECK(r.svc.run("notify post title=Second"));
    CHECK(r.svc.model().notifications.size() == 2);
    CHECK(r.svc.model().notifications[0].title == "Second");  // newest first
    CHECK(r.svc.model().notifications[1].body == "cosmo 2.1 is ready");
    CHECK(!r.svc.run("notify post body=orphan"));
    CHECK(!r.svc.run("notify post title=x colour=red"));
    CHECK(r.svc.run("notify dismiss 1"));
    CHECK(!r.svc.run("notify dismiss 1"));
    CHECK(r.svc.run("notify clear"));
    CHECK(r.svc.model().notifications.empty());
}

static void test_codec_round_trip_and_dump_is_stable()
{
    for (const char *line : {"app launch synos.clock", "app close 3", "apps rescan", "nav home", "nav back",
                             "nav recents", "task focus 2", "task connected 2", "task exited 2",
                             "task back-unhandled 2", "shade open", "shade close", "shade toggle",
                             "set brightness=0.5 device-name=\"My Pi\"", "notify post title=\"a b\" body=c",
                             "notify dismiss 4", "notify clear", "touch down 1 2 3", "touch cancel 4.5 6 7",
                             "screen 800 480", "app launch synos.settings page=audio", "live on", "live off", "lock", "unlock",
                             "agent attach", "agent detach", "toast show text=\"a b\" kind=warning",
                             "dialog ask title=\"Delete it?\" ok=Delete style=danger", "dialog answer 3 ok", "dialog answer 3 2",
                             "card open audio", "transport toggle", "service report service=clock running=true bpm=120",
                             "shade extent 420", "tick 1500", "battery report present=true percent=80 state=charging", "display report \"0:DP-1 2560x1440\"",
                             "keyboard show", "keyboard hide", "keyboard key shift", "keyboard type \"a  b\"", "keyboard layout vi",
                             "hardware key left", "hardware type é", "text focus task=1 kind=email", "text blur 1",
                             "text report task=1 length=4", "text select 0 3"})
    {
        Command c;
        std::string err;
        CHECK(parseCommand(line, c, err));
        CHECK(formatCommand(c) == line);
    }
    // Every kind in the table is covered above: the table and the test cannot drift apart.
    CHECK(commandSpecs().size() == 45);
    Rig a, b;
    for (Rig *r : {&a, &b})
    {
        r->svc.run("app launch synos.clock");
        r->svc.run("set dnd=true");
    }
    // A gesture in flight and extra revisions must not show in the dump.
    b.svc.run("touch down 640 795 10");
    b.svc.run("touch move 640 700 30");
    CHECK(a.svc.dump() == b.svc.dump());
    CHECK(a.svc.dump().find("task 1 app=synos.clock state=starting") != std::string::npos);
}

static void test_manifest()
{
    AppInfo a;
    std::string err;
    CHECK(parseManifest("# c\nid = synos.clock\nname = Clock\nexec = bin/clock\nicon = icon.png\naccent = #FF8800\npermissions = system\n",
                        "/apps/clock", a, err));
    CHECK(a.exec == "/apps/clock/bin/clock" && a.icon == "/apps/clock/icon.png" && a.system);
    CHECK(!parseManifest("id = bad id\nname = x\nexec = y\n", "/d", a, err));
    CHECK(!parseManifest("id = a.b\nname = x\n", "/d", a, err) && err == "missing exec");
    CHECK(!parseManifest("id = a.b\nname = x\nexec = y\ncolour = red\n", "/d", a, err));
    CHECK(err.find("colour") != std::string::npos);
    // The group on Home; a word this shell does not know is not an error, or a newer app could not
    // be installed on an older shell.
    CHECK(a.category == Category::System);
    CHECK(parseManifest("id = a.b\nname = x\nexec = y\ncategory = sound\n", "/d", a, err) && a.category == Category::Sound);
    CHECK(parseManifest("id = a.b\nname = x\nexec = y\ncategory = picture\n", "/d", a, err) && a.category == Category::Picture);
    CHECK(parseManifest("id = a.b\nname = x\nexec = y\ncategory = games\n", "/d", a, err) && a.category == Category::System);
}

// ── Live mode, the lock, toasts, dialogs, agents, services ───────────────────────────────────

struct LiveRig : Rig
{
    double t = 50000;
    LiveRig(bool live = true)
    {
        svc.run("app launch synos.clock");
        svc.run("task connected 1");
        if (live) svc.run("live on");
        events.clear();
    }
    bool touch(const char *phase, double x, double y, double at)
    {
        char b[96];
        std::snprintf(b, sizeof b, "touch %s %g %g %g", phase, x, y, t + at);
        svc.run(b);
        return svc.lastTouch().consumed;
    }
    void tick(double at)
    {
        char b[64];
        std::snprintf(b, sizeof b, "tick %g", t + at);
        svc.run(b);
    }
    bool inApp() const { return svc.model().nav == NavState::App; }
    /** What the screen has shown and what waits, in one string. */
    std::string toasts() const
    {
        std::string s = svc.model().toast.text;
        for (const Toast &q : svc.model().toastQueue) s += "|" + q.text;
        return s;
    }
};

static void test_live_leaving_needs_the_hold()
{
    // Without Live mode the same flick goes home.
    { LiveRig r(false); r.swipe(640, 795, 640, 560, 110); CHECK(!r.inApp()); }

    // A flick and a tap stay, say why, and never reach the app under the finger.
    LiveRig r;
    r.swipe(640, 795, 640, 560, 110);
    CHECK(r.inApp());
    CHECK(r.saw("live.hint reason=swipe"));
    CHECK(r.toasts().find("Hold the bottom bar to leave") != std::string::npos);
    r.events.clear();
    CHECK(r.touch("down", 640, 795, 0));
    CHECK(r.touch("up", 640, 795, 60));
    CHECK(r.inApp() && r.saw("live.hint reason=tap"));

    // 599 ms is not enough and 600 is, with the finger still down and not one more sample from it.
    r.events.clear();
    r.touch("down", 640, 795, 1000);
    CHECK(r.svc.needsTick());
    r.tick(1300);
    CHECK(r.svc.model().gesture.kind == GestureKind::Leave);
    CHECK(r.svc.model().gesture.progress > 0.49 && r.svc.model().gesture.progress < 0.51);
    r.tick(1599);
    CHECK(r.inApp());
    r.tick(1600);
    CHECK(!r.inApp());
    CHECK(r.saw("gesture.end kind=leave result=home"));
    CHECK(!r.saw("live.hint"));
    // The rest of that press belongs to the system: Home is not tapped by the lift.
    CHECK(r.touch("move", 640, 700, 1700));
    CHECK(r.touch("up", 640, 700, 1710));

    // A finger that wanders off cannot complete.
    r.svc.run("task focus 1");
    r.touch("down", 640, 795, 3000);
    r.touch("move", 640, 760, 3100);
    r.tick(4000);
    CHECK(r.inApp());
    r.touch("up", 640, 760, 4100);
    CHECK(r.inApp());

    // Home itself is free: the hold is for leaving an app.
    r.svc.run("nav home");
    r.events.clear();
    r.touch("down", 640, 400, 5000);
    r.touch("up", 640, 400, 5050);
    CHECK(!r.saw("live.hint"));
}

static void test_live_back_asks_the_app_and_then_stays()
{
    LiveRig r;
    r.svc.run("nav back");
    CHECK(r.saw("task.back task=1"));
    r.svc.run("task back-unhandled 1");
    CHECK(r.inApp() && r.saw("live.hint reason=back"));
}

static void test_live_holds_notifications_and_toasts_and_delivers_them()
{
    LiveRig r;
    r.svc.run("notify post title=One");
    r.svc.run("notify post title=Two");
    r.svc.run("toast show text=Saved task=1");
    CHECK(r.svc.model().notifications.empty() && r.svc.model().held.size() == 2);
    CHECK(r.saw("notify.held id=1") && !r.saw("notify.posted") && r.saw("toast.held"));
    CHECK(r.toasts().find("Saved") == std::string::npos);
    r.events.clear();
    r.svc.run("live off");
    CHECK(r.saw("live.changed on=false") && r.saw("notify.posted id=1") && r.saw("notify.posted id=2"));
    CHECK(r.svc.model().held.empty() && r.svc.model().notifications.size() == 2);
    CHECK(r.svc.model().notifications[0].title == "Two");  // the order they came in, newest first
    CHECK(r.toasts().find("Saved") != std::string::npos);
    // Said once: a second `live off` changes nothing.
    r.events.clear();
    CHECK(r.svc.run("live off"));
    CHECK(!r.saw("live.changed"));
    CHECK(!r.svc.run("live maybe"));
}

static void test_toasts_take_turns()
{
    LiveRig r(false);
    CHECK(!r.svc.needsTick());
    r.svc.run("toast show text=first");
    r.svc.run("toast show text=second kind=error");
    r.tick(0);
    CHECK(r.saw("toast.shown id=1") && r.svc.model().toast.text == "first");
    r.tick(kToastShortMs - 1);
    CHECK(r.svc.model().toast.text == "first");
    r.tick(kToastShortMs + 1);  // someone waits, so the first goes early
    CHECK(r.saw("toast.hidden id=1") && r.svc.model().toast.id == 0);
    r.tick(kToastShortMs + kToastGapMs + 2);
    CHECK(r.svc.model().toast.text == "second");
    r.tick(kToastShortMs + kToastGapMs + kToastHoldMs);
    CHECK(r.svc.model().toast.id);  // alone, it stays its whole time
    r.tick(kToastShortMs + kToastGapMs + kToastHoldMs + 3);
    CHECK(!r.svc.model().toast.id && !r.svc.needsTick());
    CHECK(!r.svc.run("toast show kind=info"));
    CHECK(!r.svc.run("toast show text=x kind=loud"));
}

static void test_only_the_app_in_front_may_put_something_over_the_screen()
{
    LiveRig r(false);
    CHECK(r.svc.run("toast show text=hi task=1"));
    CHECK(r.svc.run("dialog ask title=Sure? name=del task=1"));
    CHECK(!r.svc.run("dialog ask title=Again? task=1"));  // one question at a time
    r.events.clear();
    r.svc.run("nav home");  // leaving is an answer
    CHECK(r.saw("dialog.closed id=1 task=1 name=del answer=cancel"));
    CHECK(!r.svc.run("toast show text=hi task=1"));
    CHECK(!r.svc.run("dialog ask title=Sure? task=1"));
    CHECK(r.svc.model().lastError.find("not in front") != std::string::npos);
}

static void test_dialogs()
{
    LiveRig r(false);
    CHECK(!r.svc.run("dialog ask body=x"));
    CHECK(!r.svc.run("dialog ask title=x option=one"));
    CHECK(!r.svc.run("dialog ask title=x colour=red"));
    CHECK(r.svc.run("dialog ask title=\"Main output\" option=USB option=HDMI"));
    CHECK(r.saw("dialog.opened id=1 task=0"));
    // Under a dialog no edge gesture exists.
    r.events.clear();
    r.swipe(640, 795, 640, 560, 110);
    CHECK(r.inApp() && !r.saw("gesture.begin"));
    CHECK(!r.svc.run("dialog answer 1 ok"));  // a choice has no ok
    CHECK(!r.svc.run("dialog answer 1 3"));
    CHECK(!r.svc.run("dialog answer 9 1"));
    CHECK(r.svc.run("dialog answer 1 2"));
    CHECK(r.saw("dialog.closed id=1 task=0 name=\"\" answer=2"));
    // Back is "not now", and it closes the dialog before anything else.
    r.svc.run("dialog ask title=Sure?");
    r.svc.run("nav back");
    CHECK(r.saw("dialog.closed id=2") && r.svc.model().dialogs.empty() && r.inApp());
}

static void test_the_lock_covers_everything()
{
    LiveRig r(false);
    r.svc.run("shade open");
    CHECK(r.svc.run("lock"));
    CHECK(r.saw("lock.changed locked=true"));
    CHECK(!r.svc.model().shadeOpen && r.svc.model().task(1)->state == TaskState::Paused);
    CHECK(!r.svc.run("shade open"));
    r.svc.run("nav back");
    CHECK(r.svc.model().locked);
    // A nudge does not open it, a swipe up does, and so does a tap.
    r.touch("down", 640, 700, 0);
    r.touch("move", 640, 660, 200);
    r.touch("move", 640, 660, 600);
    r.touch("up", 640, 660, 610);
    CHECK(r.svc.model().locked);
    r.swipe(640, 700, 640, 300, 200);
    CHECK(!r.svc.model().locked && r.inApp());
    CHECK(r.saw("gesture.end kind=unlock result=unlocked"));
    CHECK(r.svc.model().task(1)->state == TaskState::Running);
    r.svc.run("lock");
    r.touch("down", 300, 300, 9000);
    CHECK(r.touch("up", 300, 300, 9050));  // and the tap does not fall through
    CHECK(!r.svc.model().locked);
    // A toast waits until somebody can see it.
    r.svc.run("lock");
    r.svc.run("toast show text=later");
    r.tick(10000);
    CHECK(!r.svc.model().toast.id);
    r.svc.run("unlock");
    r.tick(10001);
    CHECK(r.svc.model().toast.text == "later");
}

static void test_agents_are_counted_and_refused_by_name()
{
    LiveRig r(false);
    CHECK(!r.svc.run("agent detach"));
    CHECK(r.svc.run("--origin agent agent attach"));
    CHECK(r.saw("agent.changed count=1") && r.svc.model().agents == 1);
    // Outside Live mode an agent may do what a user may, except press the user's button.
    CHECK(r.svc.run("--origin agent set volume=0.3"));
    r.svc.run("dialog ask title=Sure?");
    CHECK(!r.svc.run("--origin agent dialog answer 1 ok"));
    CHECK(r.svc.model().lastError == "dialog answer refused reason=screen (only the person at the screen may do this)");
    CHECK(!r.svc.allowVerb("tap", Origin::Agent) && r.svc.allowVerb("tap", Origin::User));
    CHECK(!r.svc.run("--origin agent touch down 640 400 10"));
    CHECK(r.svc.model().dialogs.size() == 1);
    r.svc.run("dialog answer 1 cancel");
    CHECK(r.svc.allowVerb("tap", Origin::Agent));

    r.svc.run("live on");
    r.events.clear();
    CHECK(!r.svc.run("--origin agent app launch synos.notes"));
    CHECK(r.svc.model().lastError == "app launch refused reason=live (Live mode is on: an agent may read, not change)");
    CHECK(r.saw("agent.refused command=\"app launch\" reason=live"));
    CHECK(!r.svc.run("--origin agent live off"));  // least of all this one
    CHECK(r.svc.model().live && r.svc.model().tasks.size() == 1);
    CHECK(!r.svc.allowVerb("swipe", Origin::Agent) && !r.svc.allowVerb("quit", Origin::Agent));
    CHECK(r.svc.allowVerb("state", Origin::Agent) && !r.svc.allowVerb("shot", Origin::Agent));
    CHECK(r.svc.run("--origin agent agent detach"));  // it may always leave
    CHECK(r.svc.run("app launch synos.notes"));        // the user is never refused
    CHECK(!r.svc.run("--origin robot nav home"));
    CHECK(r.svc.get("live") == "live=true\n" && r.svc.get("volume") == "volume=0.3\n");
    CHECK(r.svc.get("task").find("task 2 app=synos.notes") == 0 && r.svc.get("tas").empty() && r.svc.get("").empty());
}

static void test_services_cards_and_transport()
{
    LiveRig r(false);
    CHECK(audioCard(r.svc.model()).value == "Not running" && audioCard(r.svc.model()).quiet);
    CHECK(audioStatus(r.svc.model(), false).empty());
    CHECK(!r.svc.run("transport play"));
    CHECK(r.svc.model().lastError == "synos-clock is not running");
    CHECK(r.svc.run("service report service=audio running=true rate=48000 quantum=64 latency_ms=5.3 xruns=2 output=\"USB audio\""));
    CHECK(r.saw("service.changed service=audio running=true"));
    const CardText a = audioCard(r.svc.model());
    CHECK(a.value == "USB audio" && a.detail == "48 kHz \u00b7 64 frames \u00b7 5.3 ms" && a.badge == "2 drop-outs" && a.alert && !a.quiet);
    CHECK(audioStatus(r.svc.model(), false) == "48k \u00b7 64 \u00b7 5.3 ms" && audioStatus(r.svc.model(), true) == "48k \u00b7 64");
    CHECK(dropoutStatus(r.svc.model()) == "2 drop-outs");
    // It runs and has no device: said as its own reason, not as "not running".
    r.svc.run("service report service=video running=true available=false reason=\"no camera\"");
    CHECK(videoCard(r.svc.model()).value == "Not available" && videoCard(r.svc.model()).detail == "no camera");
    r.svc.run("service report service=video running=true available=true recording=true elapsed_s=3725 width=1920 height=1080 fps=59.94");
    CHECK(videoCard(r.svc.model()).badge == "1:02:05" && videoCard(r.svc.model()).alert);
    // The transport asks the clock; the model changes only when the clock says so.
    r.svc.run("service report service=clock running=true bpm=98.5 playing=false signature=3/4");
    CHECK(tempoStatus(r.svc.model()).empty() && clockCard(r.svc.model()).detail == "Stopped \u00b7 3/4");
    r.events.clear();
    CHECK(r.svc.run("transport toggle") && r.saw("service.send service=clock line=play") && !r.svc.model().clock.playing);
    r.svc.run("service report service=clock playing=true bar=2 beat=3");
    CHECK(tempoStatus(r.svc.model()) == "98.5 BPM" && clockCard(r.svc.model()).detail == "Bar 2 \u00b7 beat 3");
    r.svc.run("transport toggle");
    CHECK(r.saw("service.send service=clock line=stop"));
    // Gone: nothing it said is believed any longer, and a bad report changes nothing.
    CHECK(!r.svc.run("service report service=audio rate=fast"));
    CHECK(r.svc.model().audio.rate == 48000);
    CHECK(!r.svc.run("service report service=radio running=true"));
    r.svc.run("service report service=audio running=false");
    CHECK(r.svc.model().audio.rate == 0 && audioCard(r.svc.model()).quiet);
}

static void test_the_battery_the_network_and_a_shown_notification()
{
    LiveRig r(false);
    CHECK(!r.svc.model().battery.present && r.svc.dump().find("battery present=false\n") != std::string::npos);
    CHECK(r.svc.run("battery report present=true percent=16 state=discharging"));
    CHECK(r.saw("battery.changed present=true percent=16 state=discharging") && !r.svc.model().battery.low());
    r.svc.run("battery report present=true percent=15 state=discharging");
    CHECK(r.svc.model().battery.low());
    r.svc.run("battery report present=true percent=15 state=charging");
    CHECK(!r.svc.model().battery.low() && r.svc.model().battery.charging());
    r.events.clear();
    CHECK(r.svc.run("battery report present=true percent=15 state=charging") && r.events.empty());  // the same is no news
    for (const char *bad : {"percent=101", "percent=x", "state=empty", "colour=red", "present=maybe"}) CHECK(!r.svc.run(std::string("battery report present=true ") + bad));
    CHECK(r.svc.model().battery.percent == 15);
    CHECK(r.svc.run("service report service=net running=true wifi=\"my net\" bluetooth=\"A, B\"") && r.svc.model().net.wifi == "my net");
    r.svc.run("service report service=net running=false");
    CHECK(r.svc.model().net.wifi.empty());

    CHECK(r.svc.run("notify post title=\"Keys connected\" body=MIDI show=true"));
    r.svc.run("tick 10");
    CHECK(r.svc.model().notifications.size() == 1 && r.svc.model().toast.text == "Keys connected \u00b7 MIDI");
    r.svc.run("set dnd=true");
    r.svc.run("notify post title=Quiet show=true");
    CHECK(r.svc.model().notifications.size() == 2 && r.svc.model().toastQueue.empty());  // it arrives silently
    CHECK(!r.svc.run("notify post title=x show=loud"));
}

static void test_a_card_opens_the_page_that_shows_it()
{
    LiveRig r(false);
    CHECK(r.svc.run("card open audio"));  // no Patchbay here: Settings, at that page
    CHECK(r.saw("task.spawn task=2 app=synos.settings") && !r.saw("app.page"));
    r.svc.run("task connected 2");        // told as soon as it can hear it, once
    CHECK(r.saw("app.page task=2 app=synos.settings page=audio"));
    r.events.clear();
    r.svc.run("card open clock");
    CHECK(r.saw("app.page task=2 app=synos.settings page=midi") && !r.saw("task.spawn"));
    CHECK(!r.svc.run("card open radio"));
}

static void test_the_beat_is_carried_forward()
{
    BeatAnchor a;
    a.atMs = 1000; a.bar = 4; a.beat = 4; a.quarters = 15.5; a.bpm = 120;
    int bar = 0, beat = 0;
    beatAt(a, 1000, bar, beat);
    CHECK(bar == 4 && beat == 4);
    beatAt(a, 1249, bar, beat);
    CHECK(bar == 4 && beat == 4);
    beatAt(a, 1250, bar, beat);  // half a quarter note at 120 is 250 ms
    CHECK(bar == 5 && beat == 1);
    a = {0, 1, 1, 0, 120, "7/8"};  // eighths: one every 250 ms, seven to the bar
    beatAt(a, 1500, bar, beat);
    CHECK(bar == 1 && beat == 7);
    beatAt(a, 1750, bar, beat);
    CHECK(bar == 2 && beat == 1);
}

static void test_the_panel_closes_from_its_own_handle()
{
    Rig r;
    r.svc.run("shade open");
    r.svc.run("shade extent 420");
    r.swipe(640, 400, 640, 100, 200);  // on the handle of a panel that ends at 420
    CHECK(!r.svc.model().shadeOpen);
}

// R-HOST-9, R-HOST-10: which display, starting at login, and what the host tells about displays.
static void test_the_display_and_autostart_settings()
{
    Rig r;
    CHECK(r.svc.model().settings.at("display") == "auto");
    CHECK(r.svc.model().settings.at("autostart") == "false");
    CHECK(r.svc.run("set display=\"HDMI-A-1\""));
    CHECK(r.svc.model().settings.at("display") == "HDMI-A-1");
    CHECK(r.saw("setting.changed key=display"));
    CHECK(r.svc.run("set display=1 autostart=true"));
    CHECK(r.svc.model().settings.at("autostart") == "true");
    CHECK(!r.svc.run("set display=\"\""));
    CHECK(r.svc.model().lastError.find("display must be") != std::string::npos);
    CHECK(r.svc.model().settings.at("display") == "1");
    // What the host tells is heard like a setting, cannot be set, and is not remembered.
    r.events.clear();
    CHECK(!r.svc.run("set displays=mine"));
    CHECK(r.svc.model().lastError.find("displays is told by the shell") != std::string::npos);
    CHECK(r.svc.run("set autostart=false"));  // leaves an empty lastError behind
    CHECK(r.svc.run("display report \"0:DP-1 2560x1440|1:HDMI-A-1 1920x1080\""));
    CHECK(r.svc.model().settings.at("displays") == "0:DP-1 2560x1440|1:HDMI-A-1 1920x1080");
    CHECK(r.saw("setting.changed key=displays"));
    CHECK(r.svc.settingsText().find("displays") == std::string::npos);
    CHECK(r.svc.settingsText().find("display=") != std::string::npos);
    CHECK(r.svc.settingsText().find("autostart=") != std::string::npos);
}

int main(int argc, char **argv)
{
    // --api-check <dir>: the committed API document must equal what the tables generate.
    if (argc == 3 && std::string(argv[1]) == "--api-check")
    {
        for (const auto &f : {std::make_pair(std::string("api.json"), apiJson()), std::make_pair(std::string("API.md"), apiMarkdown())})
        {
            std::ifstream in(std::string(argv[2]) + "/" + f.first);
            std::stringstream ss;
            ss << in.rdbuf();
            CHECK(in.good() || !ss.str().empty());
            CHECK(ss.str() == f.second);
        }
    }
    else
    {
        test_launch_focus_and_lifecycle();
        test_unknown_input_is_rejected_by_name();
        test_home_gesture_fast_goes_home_slow_goes_recents();
        test_a_tap_or_a_sideways_drag_on_the_edge_stays_the_apps();
        test_back_gesture_and_back_routing();
        test_shade_gestures();
        test_close_and_exit();
        test_notifications();
        test_codec_round_trip_and_dump_is_stable();
        test_manifest();
        test_live_leaving_needs_the_hold();
        test_live_back_asks_the_app_and_then_stays();
        test_live_holds_notifications_and_toasts_and_delivers_them();
        test_toasts_take_turns();
        test_only_the_app_in_front_may_put_something_over_the_screen();
        test_dialogs();
        test_the_lock_covers_everything();
        test_agents_are_counted_and_refused_by_name();
        test_services_cards_and_transport();
        test_the_battery_the_network_and_a_shown_notification();
    test_a_card_opens_the_page_that_shows_it();
        test_the_beat_is_carried_forward();
        test_the_panel_closes_from_its_own_handle();
        test_the_display_and_autostart_settings();
    }
    std::printf("%d checks, %d failed\n", gChecks, gFailed);
    return gFailed ? 1 : 0;
}
