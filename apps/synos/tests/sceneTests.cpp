/*
 *  synos-shell — Scene tests: the motion law, MEASURED (arstro.rule.design §1, arstro.rule.animation).
 *
 *  A transition that is correct at rest passes any test that settles and then looks. These step
 *  one frame at a time and assert on the LIVE values: that they differ from their targets
 *  mid-flight, that a finger moves a value exactly, that a card keeps the screen's proportions,
 *  and that a leaving card is still travelling while it fades and is not cut off at partial
 *  opacity.
 */
#include "../core/ShellService.h"
#include "../host/Poses.h"
#include "../host/Scene.h"
#include "../host/Views.h"
#include "../kit/Fonts.h"
#include "adapter/native/CairoTarget.h"
#include <vector>
#include <cmath>
#include <cstdio>

using namespace arstro::shell;
using artboard::Rect;
namespace kit = arstro::kit;

static int gFailed = 0, gChecks = 0;
#define CHECK(cond) do { ++gChecks; if (!(cond)) { ++gFailed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static const double W = 960, H = 540, DT = 1.0 / 120.0;
static const Rect kIcon{398, 392, 60, 60};

struct Rig
{
    ShellService svc;
    Scene scene;
    double t = 5000;
    Rig()
    {
        svc.setScanner([] {
            std::vector<AppInfo> a(3);
            const char *ids[3] = {"a.clock", "a.notes", "a.settings"};
            for (int i = 0; i < 3; ++i) { a[i].id = ids[i]; a[i].name = ids[i]; a[i].exec = "/x"; }
            return a;
        });
        svc.run("screen 960 540");
        svc.run("apps rescan");
        step(10);
    }
    void step(int frames = 1)
    {
        for (int i = 0; i < frames; ++i)
            scene.advance(svc.model(), DT, [](const std::string &, Rect &out) { out = kIcon; return true; });
    }
    void settle() { step(600); }
    const CardPose *pose(int task) const
    {
        for (const CardPose &c : scene.cards())
            if (c.task == task) return &c;
        return nullptr;
    }
    void touch(const char *phase, double x, double y)
    {
        char b[96];
        t += 8;
        std::snprintf(b, sizeof b, "touch %s %g %g %g", phase, x, y, t);
        svc.run(b);
    }
};

static bool near(double a, double b, double eps = 0.5) { return std::fabs(a - b) <= eps; }

static void test_launch_grows_out_of_the_icon_and_is_eased()
{
    Rig r;
    r.svc.run("app launch a.clock");
    r.step(1);
    const CardPose *c = r.pose(1);
    // One frame in: barely there, and still at the icon — not already full screen.
    CHECK(r.scene.presenceOf(1) > 0.0 && r.scene.presenceOf(1) < 0.2);
    CHECK(!c || c->rect.w < 200.0);
    r.step(12);
    c = r.pose(1);
    CHECK(c && c->rect.w > kIcon.w + 20 && c->rect.w < W - 20);  // mid-flight: neither end
    CHECK(c && c->alpha > 0.0);
    const double midW = c ? c->rect.w : 0;
    r.step(1);
    CHECK(r.pose(1) && r.pose(1)->rect.w > midW);                 // and still moving
    r.settle();
    c = r.pose(1);
    CHECK(c && near(c->rect.x, 0) && near(c->rect.y, 0) && near(c->rect.w, W) && near(c->rect.h, H));
    CHECK(c && near(c->alpha, 1.0, 0.01) && near(c->radius, 0.0, 0.1) && c->iconMix < 0.01);
    CHECK(near(r.scene.home(), 0.0, 0.01));
    CHECK(!r.scene.animating());
}

static void test_going_home_fades_while_travelling_and_never_pops()
{
    Rig r;
    r.svc.run("app launch a.clock");
    r.settle();
    r.svc.run("nav home");
    double lastAlpha = 1.0, lastW = W, maxAlphaStep = 0.0;
    bool sawFadingAndMoving = false, endedAtIcon = false;
    for (int i = 0; i < 600; ++i)
    {
        r.step(1);
        const CardPose *c = r.pose(1);
        const double a = c ? c->alpha : 0.0;
        maxAlphaStep = std::max(maxAlphaStep, std::fabs(a - lastAlpha));
        // Rule 3: partly transparent AND still changing size — not "arrive, stop, then fade".
        if (c && a > 0.15 && a < 0.85 && std::fabs(c->rect.w - lastW) > 0.05) sawFadingAndMoving = true;
        if (c && a < 0.1) endedAtIcon = c->rect.w < kIcon.w + 60.0;  // its last visible frames are at the icon
        lastAlpha = a;
        if (c) lastW = c->rect.w;
    }
    CHECK(sawFadingAndMoving);
    CHECK(endedAtIcon);
    CHECK(maxAlphaStep < 0.06);          // no pop: opacity never jumps between two 8 ms frames
    CHECK(r.pose(1) == nullptr);          // and it ends drawn not at all, rather than left at 1%
    CHECK(near(r.scene.home(), 1.0, 0.01));
}

static void test_a_card_in_the_row_always_has_the_screens_proportions()
{
    Rig r;
    r.svc.run("app launch a.clock");
    r.svc.run("app launch a.notes");
    r.settle();
    r.svc.run("nav recents");
    for (int i = 0; i < 300; ++i)
    {
        r.step(1);
        for (const CardPose &c : r.scene.cards())
            CHECK(std::fabs(c.rect.w / c.rect.h - W / H) < 1e-6);  // Rule 1: a container, uniformly scaled
    }
    const CardPose *front = r.pose(2), *older = r.pose(1);
    CHECK(front && near(front->rect.w, W * Scene::kRecentsScale));
    CHECK(front && near(front->rect.x + front->rect.w * 0.5, W * 0.5));  // most recent, centred
    CHECK(older && older->rect.x < front->rect.x);                        // older to the left
    CHECK(front && front->header > 0.99);
}

static void test_a_gesture_moves_values_exactly_and_release_eases()
{
    Rig r;
    r.svc.run("app launch a.clock");
    r.settle();
    r.touch("down", 480, 536);
    r.touch("move", 480, 500);
    r.touch("move", 480, 455);  // 81 dp up
    r.step(1);
    // The finger is the animation: zoom is a pure function of the travel, with no easing lag.
    CHECK(near(r.scene.zoom(), 81.0 / (H * 0.30), 1e-9));
    r.touch("move", 480, 400);
    r.step(1);
    CHECK(near(r.scene.zoom(), 136.0 / (H * 0.30), 1e-9));
    const double held = r.scene.zoom();
    // Hold, then lift: recents. The zoom carries on FROM where the finger left it.
    r.t += 300;
    r.touch("move", 480, 400);
    r.touch("up", 480, 400);
    CHECK(r.svc.model().nav == NavState::Recents);
    r.step(1);
    CHECK(r.scene.zoom() > held && r.scene.zoom() < 1.0);
    r.settle();
    CHECK(near(r.scene.zoom(), 1.0, 0.01));

    // The shade follows the finger the same way.
    r.svc.run("nav home");
    r.settle();
    r.touch("down", 480, 5);
    r.touch("move", 480, 60);
    r.touch("move", 480, 167);
    r.step(1);
    CHECK(near(r.scene.shade(), 162.0 / (H * 0.6), 1e-9));
    r.touch("cancel", 480, 167);
    r.step(1);
    CHECK(r.scene.shade() > 0.0 && r.scene.shade() < 0.5);  // springing back, not snapped shut
    r.settle();
    CHECK(near(r.scene.shade(), 0.0, 0.01));
}

static void test_recents_scroll_tap_and_flick_to_close()
{
    Rig r;
    r.svc.run("app launch a.clock");
    r.svc.run("app launch a.notes");
    r.svc.run("app launch a.settings");
    r.svc.run("nav recents");
    r.settle();
    std::vector<std::string> cmds;
    const Model &m = r.svc.model();
    const double pitch = W * Scene::kRecentsScale + Scene::kRecentsGap;
    // Drag right by exactly one card: the row follows the finger 1:1, then lands on a card.
    r.scene.recentsTouch({TouchSample::Kind::Down, 480, 300, 100}, m, cmds);
    r.scene.recentsTouch({TouchSample::Kind::Move, 480 + pitch * 0.5, 300, 300}, m, cmds);
    r.step(1);
    CHECK(near(r.scene.scroll(), 0.5, 1e-6));
    r.scene.recentsTouch({TouchSample::Kind::Move, 480 + pitch, 302, 700}, m, cmds);
    r.scene.recentsTouch({TouchSample::Kind::Up, 480 + pitch, 302, 1200}, m, cmds);
    r.settle();
    CHECK(near(r.scene.scroll(), 1.0, 0.01));
    CHECK(cmds.empty());
    // Now the second card is centred: a tap on it focuses it.
    r.scene.recentsTouch({TouchSample::Kind::Down, 480, 300, 2000}, m, cmds);
    r.scene.recentsTouch({TouchSample::Kind::Up, 480, 300, 2050}, m, cmds);
    CHECK(cmds.size() == 1 && cmds[0] == "task focus 2");
    cmds.clear();
    // A flick upward closes it — and the card finishes leaving after its task is gone.
    r.scene.recentsTouch({TouchSample::Kind::Down, 480, 300, 3000}, m, cmds);
    r.scene.recentsTouch({TouchSample::Kind::Move, 480, 240, 3030}, m, cmds);
    r.scene.recentsTouch({TouchSample::Kind::Move, 480, 150, 3060}, m, cmds);
    r.step(1);
    const CardPose *c = r.pose(2);
    CHECK(c && c->alpha < 1.0 && c->alpha > 0.3);  // already fading with the distance thrown
    r.scene.recentsTouch({TouchSample::Kind::Up, 480, 150, 3070}, m, cmds);
    CHECK(cmds.size() == 1 && cmds[0] == "app close 2");
    r.svc.run(cmds[0]);
    r.step(1);
    CHECK(r.pose(2) != nullptr);                    // gone from the model, still on screen
    const double y1 = r.pose(2)->rect.y;
    r.step(4);
    CHECK(r.pose(2) && r.pose(2)->rect.y < y1);     // and still travelling upward while it fades
    r.settle();
    CHECK(r.pose(2) == nullptr);
    // A tap on empty space leaves recents.
    cmds.clear();
    r.scene.recentsTouch({TouchSample::Kind::Down, 20, 500, 9000}, m, cmds);
    r.scene.recentsTouch({TouchSample::Kind::Up, 20, 500, 9040}, m, cmds);
    CHECK(cmds.size() == 1 && cmds[0] == "nav back");
}

/** Every frame of a transition: where a card's middle was, and what was seen beside the one that opens. */
static void test_an_open_app_comes_from_its_icon_and_not_along_the_row()
{
    // Three apps are open; the oldest is opened again from Home (its place in the row is two to the left).
    Rig r;
    for (const char *a : {"a.clock", "a.notes", "a.settings"}) r.svc.run(std::string("app launch ") + a);
    r.settle();
    r.svc.run("nav home");
    r.settle();
    r.svc.run("app launch a.clock");
    const double from = kIcon.x + kIcon.w * 0.5, to = W * 0.5;
    double last = 0.0, step = 0.0;
    for (int i = 0; i < 300; ++i)
    {
        r.step(1);
        const CardPose *c = r.pose(1);
        if (c)
        {
            const double mid = c->rect.x + c->rect.w * 0.5;
            CHECK(mid >= std::min(from, to) - 1.0 && mid <= std::max(from, to) + 1.0);  // straight from the icon
            CHECK(c->rect.w > last - 0.01);
            step = std::max(step, last > 0.0 ? c->rect.w - last : 0.0);
            last = c->rect.w;
        }
        CHECK(!r.pose(2) && !r.pose(3));  // nobody else is on the way
    }
    CHECK(near(last, W) && step < W * 0.12);
    // The row has the new order by then: opened last, first.
    r.svc.run("nav recents");
    r.settle();
    CHECK(r.pose(1) && near(r.pose(1)->rect.x + r.pose(1)->rect.w * 0.5, W * 0.5));
    CHECK(r.pose(3) && r.pose(3)->rect.x < r.pose(1)->rect.x);
}

static void test_an_app_opens_over_the_one_in_front()
{
    Rig r;
    r.svc.run("app launch a.clock");
    r.svc.run("app launch a.notes");
    r.settle();
    r.svc.run("app launch a.clock");  // from a notification, say
    double alpha = 0.0;
    for (int i = 0; i < 300; ++i)
    {
        r.step(1);
        const CardPose *top = r.pose(1), *under = r.pose(2);
        if (top) CHECK(near(top->rect.x + top->rect.w * 0.5, W * 0.5));  // it rises, it does not slide in
        if (top) CHECK(top->alpha >= alpha - 1e-9 && top->alpha - alpha < 0.06);
        alpha = top ? top->alpha : 0.0;
        if (alpha < 0.99) CHECK(under && near(under->rect.x, 0) && near(under->alpha, 1.0, 0.01));  // the other holds still
    }
    CHECK(alpha > 0.99 && !r.pose(2));
}

static void test_a_card_tapped_in_the_row_carries_its_neighbours_with_it()
{
    Rig r;
    for (const char *a : {"a.clock", "a.notes", "a.settings"}) r.svc.run(std::string("app launch ") + a);
    r.svc.run("nav recents");
    r.settle();
    // Notes stands one to the left; Settings is in the middle and must leave to the right.
    r.svc.run("task focus 2");
    const auto mid = [](const CardPose *c) { return c->rect.x + c->rect.w * 0.5; };
    double at = mid(r.pose(3));
    for (int i = 0; i < 300; ++i)
    {
        r.step(1);
        const CardPose *c = r.pose(3), *mine = r.pose(2);
        CHECK(mine != nullptr);
        if (c && mine) { CHECK(mid(c) >= at - 0.01 && mid(c) > mid(mine)); at = mid(c); }  // never across the one that opens
    }
    CHECK(near(r.pose(2)->rect.x, 0) && near(r.pose(2)->rect.w, W) && !r.pose(3) && !r.pose(1));
    r.svc.run("nav recents");
    r.settle();
    CHECK(near(r.pose(2)->rect.x + r.pose(2)->rect.w * 0.5, W * 0.5) && r.pose(3) && r.pose(3)->rect.x < r.pose(2)->rect.x);
}

static void test_an_open_that_is_broken_off_still_eases()
{
    Rig r;
    for (const char *a : {"a.clock", "a.notes"}) r.svc.run(std::string("app launch ") + a);
    r.settle();
    r.svc.run("nav home");
    r.step(6);                          // Notes is still flying into its icon
    CHECK(r.pose(2) != nullptr);
    double before = r.pose(2)->alpha;
    r.svc.run("app launch a.clock");
    for (int i = 0; i < 8; ++i)
    {
        r.step(1);
        const double a = r.pose(2) ? r.pose(2)->alpha : 0.0;
        CHECK(a <= before + 1e-9 && before - a < 0.08);  // and goes on into it
        before = a;
    }
    r.svc.run("nav recents");           // before Clock covers the screen
    double was[4] = {};
    for (int id : {1, 2}) was[id] = r.pose(id) ? r.pose(id)->rect.x : -1e9;
    for (int i = 0; i < 300; ++i)
    {
        r.step(1);
        for (int id : {1, 2})
        {
            const double x = r.pose(id) ? r.pose(id)->rect.x : -1e9;
            if (x > -1e8 && was[id] > -1e8 && r.pose(id)->alpha > 0.1) CHECK(std::fabs(x - was[id]) < 90.0);
            was[id] = x;
        }
    }
    CHECK(near(r.pose(1)->rect.x + r.pose(1)->rect.w * 0.5, W * 0.5) && r.pose(2)->rect.x < r.pose(1)->rect.x);
}

static void test_empty_recents_says_so()
{
    Rig r;
    r.svc.run("nav recents");
    r.step(3);
    CHECK(r.scene.emptyRecents() > 0.0 && r.scene.emptyRecents() < 1.0);  // fading in
    r.settle();
    CHECK(near(r.scene.emptyRecents(), 1.0, 0.01));
}

static void test_toast_and_dialog_poses_obey_the_motion_law()
{
    // Every 8 ms of every pose: opacity never jumps, nothing appears or vanishes at once, and what
    // leaves is still travelling for as long as it can be seen.
    for (int which = 0; which < 2; ++which)
        for (double gone : {90.0, 400.0})  // sent away while still arriving, and after
        {
            pose::Pose before;
            for (double ms = 0; ms < 900; ms += 8)
            {
                const double out = ms - gone;
                const pose::Pose p = which ? pose::dialog(ms, out) : pose::toast(ms, out);
                CHECK(std::fabs(p.alpha - before.alpha) <= 0.06);
                const bool moved = p.dy != before.dy || p.scale != before.scale;
                if (out > 8 && p.alpha > 0.0) CHECK(moved);
                CHECK(p.scale >= 0.88 && p.scale <= 1.0);
                before = p;
            }
            CHECK(before.alpha == 0.0);
        }
    CHECK(pose::toast(400, -1).alpha == 1.0 && pose::toast(400, -1).dy == 0.0);
    CHECK(pose::dialog(400, -1).scale == 1.0);
    // Reduced motion: the same fades and no movement at all.
    artboard::setReducedMotion(true);
    for (double ms = 0; ms < 400; ms += 8) CHECK(pose::toast(ms, -1).dy == 0.0 && pose::dialog(ms, -1).scale == 1.0);
    CHECK(pose::lock(0.5, 540).y == 0.0 && pose::lock(0.5, 540).alpha < 1.0);
    artboard::setReducedMotion(false);
}

static void test_the_lock_follows_the_finger_and_eases_in()
{
    Rig r;
    r.svc.run("lock");
    r.step(1);
    CHECK(r.scene.lock() > 0.0 && r.scene.lock() < 0.5);
    r.settle();
    CHECK(near(r.scene.lock(), 1.0, 0.001));
    r.touch("down", 480, 500);
    r.touch("move", 480, 446);  // a tenth of the screen
    r.step(1);
    CHECK(near(r.scene.lock(), 0.9, 0.001));
    r.touch("move", 480, 230);
    r.step(1);
    CHECK(near(r.scene.lock(), 0.5, 0.001));
    r.touch("up", 480, 230);
    CHECK(!r.svc.model().locked);
    r.step(1);
    CHECK(r.scene.lock() > 0.3);  // it goes on from where the finger left it
    double last = r.scene.lock();
    for (int i = 0; i < 200; ++i)
    {
        r.step(1);
        const pose::LockPose a = pose::lock(last, H), b = pose::lock(r.scene.lock(), H);
        CHECK(std::fabs(a.alpha - b.alpha) <= 0.0625);  // 0.06 in 8 ms; a step here is 8.3
        if (b.alpha > 0.01) CHECK(b.y < a.y);
        last = r.scene.lock();
    }
    r.settle();
    CHECK(r.scene.lock() < 0.001 && !r.scene.animating());
}

static void test_the_bar_fills_with_the_hold()
{
    Rig r;
    r.svc.run("app launch a.clock");
    r.svc.run("task connected 1");
    r.svc.run("live on");
    r.settle();
    r.touch("down", 480, 535);
    r.step(1);
    CHECK(r.scene.hold() < 0.02);
    double last = 0;
    for (int ms = 60; ms < 600; ms += 60)
    {
        r.svc.run("tick " + std::to_string((int)r.t + ms));
        r.step(1);
        CHECK(r.scene.hold() > last && r.scene.hold() < 1.0);
        last = r.scene.hold();
    }
    // Let go too early: it drains, it does not blink off.
    r.touch("up", 480, 535);
    r.step(1);
    CHECK(r.scene.hold() > 0.3);
    r.settle();
    CHECK(r.scene.hold() < 0.001);
    CHECK(pose::holdFill(0) == 0.0 && pose::holdFill(1) == 1.0 && pose::holdFill(0.05) < 0.02);
}

static void test_home_has_room_for_every_time_and_date()
{
    kit::registerFonts();
    cairo_surface_t *one = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
    cairo_t *cr = cairo_create(one);
    artboard::CairoTarget t;
    t.setContext(cr);
    const double sizes[][2] = {{1280, 800}, {1024, 600}, {800, 480}, {960, 540}, {480, 800}};
    for (const auto &z : sizes)
    {
        // 00:00 is the widest time of the day; a cut clock is a clock that says nothing.
        const HomeMetrics d(z[0], z[1]);
        const double room = d.stacked ? z[0] - 2 * d.padX : d.clockW;
        CHECK(kit::ellipsize(t, "00:00", room, d.clock, kit::displayFont(), -0.03 * d.clock) == "00:00");
        CHECK(kit::ellipsize(t, "Wednesday, 30 September", room, d.date, kit::font::sans()) == "Wednesday, 30 September");
        // Shortened text is still whole characters: a two-byte one ("°", "é") is never cut in half.
        for (double w = 4; w < 200; w += 3)
        {
            const std::string cut = kit::ellipsize(t, "slows down at 85 \xC2\xB0""C caf\xC3\xA9", w, 14, kit::font::sans());
            bool whole = true;
            for (size_t i = 0; i < cut.size();)
            {
                const unsigned char c = (unsigned char)cut[i];
                const size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
                if (n == 0 || i + n > cut.size()) { whole = false; break; }
                for (size_t k = 1; k < n; ++k) if (((unsigned char)cut[i + k] & 0xC0) != 0x80) whole = false;
                i += n;
            }
            CHECK(whole);
        }
        CHECK(d.cards.right() <= z[0] && d.gridTop < z[1] * 0.6);
    }
    t.setContext(nullptr);
    cairo_destroy(cr);
    cairo_surface_destroy(one);
}

int main()
{
    test_launch_grows_out_of_the_icon_and_is_eased();
    test_going_home_fades_while_travelling_and_never_pops();
    test_a_card_in_the_row_always_has_the_screens_proportions();
    test_a_gesture_moves_values_exactly_and_release_eases();
    test_recents_scroll_tap_and_flick_to_close();
    test_an_open_app_comes_from_its_icon_and_not_along_the_row();
    test_an_app_opens_over_the_one_in_front();
    test_a_card_tapped_in_the_row_carries_its_neighbours_with_it();
    test_an_open_that_is_broken_off_still_eases();
    test_empty_recents_says_so();
    test_toast_and_dialog_poses_obey_the_motion_law();
    test_the_lock_follows_the_finger_and_eases_in();
    test_the_bar_fills_with_the_hold();
    test_home_has_room_for_every_time_and_date();
    std::printf("%d checks, %d failed\n", gChecks, gFailed);
    return gFailed ? 1 : 0;
}
