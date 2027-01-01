/*
 *  synos-shell — the text field and the keyboard, tested without a display (R-TEXT, R-KEYB): the editing
 *  rules, every layout, what a finger does, who has the focus and what may be told about it, the kit's
 *  field and scroller, and how all of it moves, measured frame by frame.
 */
#include "../core/ShellService.h"
#include "../host/KeyboardView.h"
#include "../host/Overlays.h"
#include "../kit/Fonts.h"
#include "../kit/TextField.h"
#include "adapter/native/CairoTarget.h"
#ifdef SYNOS_HAVE_SDL
#include "../host/HardwareKeys.h"
#endif
#include <cmath>
#include <cstdio>
#include <set>

using namespace arstro::shell;
namespace text = arstro::text;
namespace kit = arstro::kit;
using artboard::Rect;

static int gFailed = 0, gChecks = 0;
#define CHECK(cond) do { ++gChecks; if (!(cond)) { ++gFailed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)
static bool near(double a, double b, double eps = 0.5) { return std::fabs(a - b) <= eps; }

// ── the text ─────────────────────────────────────────────────────────────────────────────────

static bool press(text::TextEdit &e, const char *key)
{
    bool known = false;
    const bool r = e.key(key, known);
    CHECK(known);
    return r;
}

static void test_the_caret_goes_by_whole_letters()
{
    text::TextEdit e;
    e.insert("aế");                         // composed: one code point, three bytes
    e.insert("e\xCC\x82\xCC\x81" "x");      // the same letter as e + circumflex + acute, then x
    CHECK(e.length() == 6);
    press(e, "left");
    press(e, "backspace");                  // the letter and both its marks
    CHECK(e.text == "aếx" && e.caret == 4);
    press(e, "left");
    CHECK(e.caret == 1);
    press(e, "delete");
    CHECK(e.text == "ax");
    press(e, "home");
    CHECK(!press(e, "backspace") && e.text == "ax");
    press(e, "shift-end");
    CHECK(e.selected());
    e.insert("ß");
    CHECK(e.text == "ß" && !e.selected() && e.caret == 2);
    press(e, "select-all");
    press(e, "backspace");
    CHECK(e.text.empty());
    // Half a character, a line break or a control character never gets in.
    e.insert("a\xE1\xBA" "b\n\tc\x01");
    CHECK(e.text.find('\n') == std::string::npos && e.text.find('\x01') == std::string::npos && e.text.find("\xE1\xBA" "b") == std::string::npos);
    // The caret set from outside lands between letters, not inside one.
    e.set("ếo");
    e.select(1, 2);
    CHECK((e.anchor == 0 || e.anchor == 3) && (e.caret == 0 || e.caret == 3));
}

static void test_each_kind_takes_what_it_can_hold()
{
    text::TextEdit e;
    e.kind = text::Kind::Number;
    CHECK(e.insert("-12") && e.insert(".5") && !e.insert("x") && !e.insert(".") && !e.insert("-"));
    CHECK(e.text == "-12.5");
    e = {};
    e.kind = text::Kind::Email;
    e.insert("ann @synos.vn");
    CHECK(e.text == "ann@synos.vn");
    e = {};
    e.maxLength = 3;
    e.insert("ăâ");
    e.insert("êô");
    CHECK(text::count(e.text) <= 3 && e.text.compare(0, 4, "ăâ") == 0);
}

// ── the layouts ──────────────────────────────────────────────────────────────────────────────

static const double kSizes[][2] = {{1280, 800}, {1024, 600}, {800, 480}, {480, 800}};

static void test_every_layer_fits_every_screen()
{
    for (const auto &z : kSizes)
        for (const KeyLayout &l : keyLayouts())
            for (const text::Kind kind : {text::Kind::Plain, text::Kind::Password, text::Kind::Number, text::Kind::Email, text::Kind::Url, text::Kind::Terminal})
            {
                Keyboard k;
                k.setScreen(z[0], z[1]);
                k.setLayout(l.id);
                k.setField(kind, text::Enter::Search);
                std::vector<KeyAct> none;
                for (const char *layer : {"", "symbols", "more"})
                {
                    if (*layer && kind == text::Kind::Number) break;
                    if (*layer) CHECK(k.press(layer, 0, none));
                    const KeyboardModel &m = k.model();
                    bool enter = false, back = false, hide = false;
                    for (size_t i = 0; i < m.keys.size(); ++i)
                    {
                        const Key &a = m.keys[i];
                        CHECK(a.x >= 0 && a.x + a.w <= z[0] + 0.01 && a.y >= 0 && a.y + a.h <= m.height);
                        // The page's height; and at the narrowest, wide enough for a thumb with its gap.
                        CHECK(a.h == (z[1] <= 520 ? 42.0 : 48.0) && a.w >= 40.0);
                        for (size_t j = i + 1; j < m.keys.size(); ++j)
                        {
                            const Key &b = m.keys[j];
                            CHECK(a.x + a.w <= b.x + 0.01 || b.x + b.w <= a.x + 0.01 || a.y + a.h <= b.y + 0.01 || b.y + b.h <= a.y + 0.01);
                        }
                        enter = enter || (a.role == KeyRole::Enter && a.text == "Search");
                        back = back || a.role == KeyRole::Backspace;
                        hide = hide || a.role == KeyRole::Hide;
                    }
                    CHECK(enter && back && hide);
                }
            }
}

/** As on any keyboard: one width, the second row half a key in, comma and full stop beside the space bar (R-KEYB-11). */
static void test_the_rows_line_up()
{
    for (const auto &z : kSizes)
        for (const KeyLayout &l : keyLayouts())
        {
            Keyboard k;
            k.setScreen(z[0], z[1]);
            k.setLayout(l.id);
            k.setField(text::Kind::Plain, text::Enter::Done);
            std::vector<KeyAct> none;
            const auto at = [&](const std::string &n) { for (const Key &q : k.model().keys) if (n == (q.role == KeyRole::Char ? q.text : roleName(q.role))) return q; return Key{}; };
            const Key q = at("q"), p = at("p"), a = at("a"), z1 = at("z");
            for (const Key &c : k.model().keys) CHECK(c.role != KeyRole::Char || near(c.w, q.w));
            CHECK(near(a.x, q.x + (q.w + keyb::kGap) / 2) && near(z1.x, at("s").x));
            for (const char *left : {"shift", "symbols"}) CHECK(near(at(left).x, q.x));
            for (const char *right : {"backspace", "enter"}) CHECK(near(at(right).x + at(right).w, p.x + p.w));
            const Key comma = at(","), space = at("space"), stop = at(".");
            CHECK(near(comma.x + comma.w + keyb::kGap, space.x) && near(space.x + space.w + keyb::kGap, stop.x) && space.w > 3 * q.w);
            for (const char *layer : {"symbols", "more"}) { CHECK(k.press(layer, 0, none)); CHECK(at(",").w > 0 && at("space").w > 0); }
            k.setField(text::Kind::Url, text::Enter::Go);
            for (const char *n : {"/", ".com", "space", "."}) CHECK(at(n).w > 0);
            k.setField(text::Kind::Email, text::Enter::Next);
            CHECK(at("@").w > 0 && at(".com").w > 0 && at("space").w == 0);
        }
}

static void test_the_vietnamese_table_has_every_letter_once()
{
    const KeyLayout *vi = keyLayout("vi");
    CHECK(vi && !keyLayout("xx"));
    std::set<std::string> all;
    size_t count = 0;
    for (const KeyOthers &o : vi->others)
        for (const char *row : o.rows)
        {
            std::string w;
            for (const char *p = row ? row : ""; ; ++p)
                if (*p == ' ' || !*p) { if (!w.empty()) { all.insert(w); ++count; CHECK(keyb::upper(w) != w); } w.clear(); if (!*p) break; }
                else w += *p;
        }
    // Twelve vowels in six tones, and d with đ.
    CHECK(count == 74 && all.size() == 74);
    for (const char *s : {"đ", "ế", "ữ", "ợ", "ẵ", "ỵ"}) CHECK(all.count(s) == 1);
    CHECK(keyb::upper("ế") == "Ế" && keyb::upper("đ") == "Đ" && keyb::upper("ư") == "Ư");
}

// ── a finger ─────────────────────────────────────────────────────────────────────────────────

struct Rig
{
    ShellService svc;
    std::vector<std::string> events, sent;
    double t = 1000;
    Rig(double w = 1280, double h = 800)
    {
        svc.subscribe([this](const Event &e) { events.push_back(formatEvent(e)); });
        svc.setTextSink([this](int task, const std::string &what, const std::string &data) { sent.push_back(std::to_string(task) + " " + what + " " + data); });
        svc.setScanner([] {
            std::vector<AppInfo> a(2);
            a[0].id = "a.one"; a[0].name = "One"; a[0].exec = "/x";
            a[1].id = "a.two"; a[1].name = "Two"; a[1].exec = "/x";
            return a;
        });
        svc.run("screen " + std::to_string(w) + " " + std::to_string(h));
        svc.run("apps rescan");
        svc.run("app launch a.one");
        svc.run("task connected 1");
        events.clear();
    }
    const KeyboardModel &kb() const { return svc.model().keyboard; }
    bool focus(const char *more = "") { const bool ok = svc.run(std::string("text focus task=1 ") + more); wait(600); return ok; }
    void wait(double ms)
    {
        for (double end = t + ms; t < end;)
        {
            t = std::min(end, t + 8);
            if (svc.needsTick()) svc.run("tick " + std::to_string(t));
        }
    }
    Rect key(const std::string &name) const
    {
        for (const Key &k : kb().keys)
            if ((k.role == KeyRole::Char ? k.text : roleName(k.role)) == name)
                return {k.x, svc.model().screenH - kb().height + k.y, k.w, k.h};
        CHECK(!"no such key");
        return {};
    }
    void touch(const char *phase, double x, double y)
    {
        char b[96];
        std::snprintf(b, sizeof b, "touch %s %g %g %g", phase, x, y, t);
        svc.run(b);
    }
    void down(const std::string &name) { const Rect r = key(name); touch("down", r.x + r.w / 2, r.y + r.h / 2); }
    void up(const std::string &name) { const Rect r = key(name); touch("up", r.x + r.w / 2, r.y + r.h / 2); }
    void tap(const std::string &name)
    {
        const Rect r = key(name);
        touch("down", r.x + r.w / 2, r.y + r.h / 2);
        wait(60);
        touch("up", r.x + r.w / 2, r.y + r.h / 2);
        wait(60);
    }
    std::string typed() const
    {
        std::string s;
        for (const std::string &l : sent)
            if (l.compare(0, 9, "1 insert ") == 0) s += l.substr(9);
        return s;
    }
    size_t count(const std::string &start) const
    {
        size_t n = 0;
        for (const std::string &e : events) n += e.compare(0, start.size(), start) == 0;
        return n;
    }
    bool saw(const std::string &start) const { return count(start) > 0; }
    bool anywhere(const std::string &secret)
    {
        for (const std::string &e : events)
            if (e.find(secret) != std::string::npos) return true;
        return svc.dump(true).find(secret) != std::string::npos || svc.model().lastError.find(secret) != std::string::npos;
    }
};

static void test_tapping_types()
{
    Rig r;
    CHECK(r.kb().phase == KeyboardPhase::Hidden);
    CHECK(r.focus("kind=plain enter=next"));
    CHECK(r.kb().phase == KeyboardPhase::Shown && r.saw("text.focus task=1 dialog=0 kind=plain enter=next") && r.saw("keyboard.shown layer=letters height=252"));
    r.tap("a");
    r.tap("shift");
    CHECK(r.kb().shift == KeyShift::Once);
    r.wait(400);
    r.tap("b");
    CHECK(r.kb().shift == KeyShift::Off);
    r.tap("c");
    r.tap("shift");
    r.tap("shift");
    CHECK(r.kb().shift == KeyShift::Locked);
    r.tap("d");
    r.tap("e");
    CHECK(r.kb().shift == KeyShift::Locked);
    r.tap("shift");
    CHECK(r.kb().shift == KeyShift::Off);
    // Two slow taps are on and off, not a lock.
    r.tap("shift");
    r.wait(500);
    r.tap("shift");
    CHECK(r.kb().shift == KeyShift::Off);
    r.tap("symbols");
    CHECK(r.kb().layer == KeyLayer::Symbols);
    r.tap("7");
    r.tap("more");
    r.tap("₫");
    r.tap("letters");
    r.tap("space");
    CHECK(r.typed() == "aBcDE7₫ ");
    r.tap("enter");
    CHECK(r.sent.back() == "1 key enter");
    // The finger lands on one letter and slides to the next: the next is meant.
    r.sent.clear();
    const Rect q = r.key("q"), w = r.key("w");
    r.touch("down", q.x + q.w / 2, q.y + 20);
    CHECK(r.kb().pressed >= 0 && r.typed().empty());
    r.touch("move", w.x + w.w / 2, w.y + 20);
    r.touch("up", w.x + w.w / 2, w.y + 20);
    CHECK(r.typed() == "w");
    // Between two keys there is no dead place.
    r.touch("down", q.x + q.w + keyb::kGap / 2, q.y + 20);
    r.touch("up", q.x + q.w + keyb::kGap / 2, q.y + 20);
    CHECK(r.typed().size() == 2);
}

static void test_backspace_repeats_faster_and_faster()
{
    Rig r;
    r.focus();
    r.down("backspace");
    CHECK(r.sent.size() == 1 && r.sent[0] == "1 key backspace");  // at the press, not at the lift
    r.wait(keyb::kRepeatDelayMs - 20);
    CHECK(r.sent.size() == 1);
    std::vector<double> at;
    for (size_t had = 1; at.size() < 30;)
    {
        r.wait(8);
        if (r.sent.size() > had) at.push_back(r.t);
        had = r.sent.size();
    }
    CHECK(at[1] - at[0] > 90 && at[29] - at[28] < 60);
    r.up("backspace");
    const size_t n = r.sent.size();
    r.wait(1000);
    CHECK(r.sent.size() == n);
    double before = 1e9;
    for (int i = 0; i < 60; ++i)
    {
        CHECK(keyb::repeatPause(i) <= before && keyb::repeatPause(i) >= keyb::kRepeatLastMs);
        before = keyb::repeatPause(i);
    }
}

static void test_holding_a_letter_opens_its_others()
{
    for (const auto &z : kSizes)
        for (const char *letter : {"a", "e", "i", "o", "u", "y", "d"})
        {
            const KeyOthers *table = nullptr;
            for (const KeyOthers &o : keyLayout("vi")->others)
                if (std::string(o.key) == letter) table = &o;
            CHECK(table);
            // Every one of them can be reached by sliding, on every screen.
            for (size_t row = 0; row < 3 && table->rows[row]; ++row)
            {
                size_t cols = 1;
                for (const char *p = table->rows[row]; *p; ++p) cols += *p == ' ';
                for (size_t col = 0; col < cols; ++col)
                {
                    Rig r(z[0], z[1]);
                    r.svc.run("keyboard layout vi");
                    r.focus();
                    r.down(letter);
                    r.wait(300);
                    CHECK(!r.kb().popup.open);
                    r.wait(150);
                    const KeyPopup &p = r.kb().popup;
                    CHECK(p.open && p.row == 0 && p.col == 0);
                    CHECK(p.x >= 0 && p.x + p.w <= z[0] && p.y >= 0);
                    const Rect k = r.key(letter);
                    const double step = p.mirrored ? -keyb::kCell : keyb::kCell;
                    const double x = k.x + k.w / 2 + step * col, y = k.y + k.h / 2 - keyb::kCell * row;
                    r.touch("move", x, y);
                    CHECK(r.kb().popup.row == (int)row && r.kb().popup.col == (int)col);
                    const std::string want = r.kb().popup.rows[row][col];
                    r.touch("up", x, y);
                    CHECK(!r.kb().popup.open && r.typed() == want);
                }
            }
        }
    Rig r;
    r.svc.run("keyboard layout vi");
    r.focus();
    r.tap("shift");
    r.down("d");
    r.wait(500);
    const Rect k = r.key("d");
    r.touch("move", k.x + k.w / 2 + keyb::kCell, k.y + 20);
    r.touch("up", k.x + k.w / 2 + keyb::kCell, k.y + 20);
    CHECK(r.typed() == "Đ" && r.kb().shift == KeyShift::Off);
    // English has none on d.
    r.svc.run("set keyboard-layout=en");
    r.down("d");
    r.wait(500);
    CHECK(!r.kb().popup.open);
    r.up("d");
}

static void test_fields_and_enter_change_the_keyboard()
{
    Rig r;
    r.focus("kind=number enter=go");
    CHECK(r.kb().layer == KeyLayer::Number && r.svc.dump().find("keyboard.layer=number") != std::string::npos);
    r.tap("7");
    r.tap(".");
    CHECK(r.typed() == "7.");
    r.focus("kind=email enter=search");
    CHECK(r.kb().layer == KeyLayer::Letters);
    r.sent.clear();
    r.tap("@");
    r.tap(".com");
    CHECK(r.typed() == "@.com");
    CHECK(!r.svc.run("set keyboard-layout=fr") && !r.svc.run("keyboard layout fr"));
    r.tap("layout");
    CHECK(r.svc.dump().find("setting keyboard-layout=vi") != std::string::npos && r.saw("setting.changed key=keyboard-layout value=vi"));
    CHECK(r.svc.settingsText().find("keyboard-layout=vi") != std::string::npos);
    // A new shell with the old file.
    Rig again;
    again.svc.run("set keyboard-layout=vi");
    CHECK(again.svc.dump().find("keyboard.layout=vi") != std::string::npos);
}

static void test_by_name_is_the_same_path()
{
    Rig r;
    CHECK(!r.svc.run("keyboard type x") && !r.svc.run("keyboard key a") && !r.svc.run("keyboard show"));
    r.focus();
    CHECK(r.svc.run("keyboard type \"Xin chào  bạn\""));
    CHECK(r.typed() == "Xin chào  bạn");
    r.sent.clear();
    CHECK(r.svc.run("keyboard key shift") && r.svc.run("keyboard key a") && r.svc.run("keyboard key B"));
    CHECK(r.typed() == "AB" && r.kb().shift == KeyShift::Off);
    CHECK(!r.svc.run("keyboard key F13") && r.svc.model().lastError.find("F13") != std::string::npos);
    CHECK(r.svc.run("keyboard key left") && r.sent.back() == "1 key left");
    CHECK(r.svc.run("keyboard key hide") && !r.kb().up() && r.svc.model().field.task == 1);
    CHECK(r.svc.run("keyboard show") && r.kb().up());
    CHECK(r.svc.run("keyboard hide") && !r.kb().up());
}

// ── who has the focus ────────────────────────────────────────────────────────────────────────

static void test_what_takes_the_keyboard_away()
{
    Rig r;
    r.focus();
    // Back: first the keyboard, and the app hears nothing of it.
    r.svc.run("nav back");
    CHECK(r.kb().phase == KeyboardPhase::Leaving && !r.saw("task.back") && r.svc.model().field.task == 1);
    r.wait(400);
    CHECK(r.saw("keyboard.hidden"));
    r.svc.run("nav back");
    CHECK(r.saw("task.back"));
    // A tap on the field that still has the focus.
    r.focus();
    CHECK(r.kb().up());
    r.svc.run("text blur 1");
    CHECK(!r.kb().up() && r.saw("text.blur task=1") && !r.svc.model().field.focused());
    // Going away: the app is told to let go.
    for (const char *line : {"nav home", "nav recents", "app launch a.two", "lock"})
    {
        Rig s;
        s.focus();
        s.svc.run(line);
        CHECK(!s.kb().up() && !s.svc.model().field.focused() && s.sent.back() == "1 blur ");
    }
    // The bottom edge: gone as soon as the gesture is one.
    Rig g;
    g.focus();
    g.touch("down", 640, 795);
    g.t += 16;
    g.touch("move", 640, 700);
    CHECK(!g.kb().up());
    // Its end closes it.
    Rig x;
    x.focus();
    x.svc.run("task exited 1");
    CHECK(!x.kb().up() && !x.svc.model().field.focused());
    // Not in front: refused, and the one that has it keeps it.
    Rig y;
    y.svc.run("app launch a.two");
    CHECK(!y.svc.run("text focus task=1") && !y.kb().up());
}

static void test_a_touch_on_the_keyboard_is_nobody_elses()
{
    Rig r;
    r.focus();
    r.down("g");
    CHECK(r.svc.touchOnKeyboard());
    r.touch("move", 640, 100);  // dragged off it: still the keyboard's
    CHECK(r.svc.touchOnKeyboard());
    r.touch("up", 640, 100);
    CHECK(r.typed().empty());
    r.touch("down", 640, 100);
    CHECK(!r.svc.touchOnKeyboard());
    r.touch("up", 640, 100);
}

static void test_a_password_is_told_to_nobody()
{
    Rig r;
    CHECK(r.focus("kind=password text=hunter2 length=7"));
    CHECK(!r.anywhere("hunter2"));
    CHECK(!r.svc.run("text report task=1 length=8 text=hunter22") && !r.anywhere("hunter2"));
    CHECK(r.svc.run("text report task=1 length=8"));
    CHECK(r.saw("text.changed task=1 dialog=0 length=8") && !r.anywhere("text="));
    r.svc.run("keyboard type hunter2");
    CHECK(r.typed() == "hunter2" && !r.anywhere("hunter2"));
    r.svc.run("hardware type hunter2");
    CHECK(!r.anywhere("hunter2"));
    r.svc.run("keyboard key hunter2");
    CHECK(!r.anywhere("hunter2"));
    r.touch("down", 640, 100);  // the screen again, after real keys
    r.touch("up", 640, 100);
    // In the shell's own dialog, which holds the text itself.
    r.events.clear();
    std::string answer;
    r.svc.subscribe([&](const Event &e) { if (e.name == "dialog.closed") answer = r.svc.answerText(); });
    r.svc.run("dialog ask title=Wi-Fi style=text kind=password name=wifi task=1");
    CHECK(r.svc.model().field.dialog == 1 && r.svc.model().field.task == 0 && r.kb().up());
    r.svc.run("keyboard type s3cret");
    CHECK(!r.anywhere("s3cret") && !r.anywhere("s3c") && r.svc.dump().find("text.length=6") != std::string::npos);
    r.svc.run("keyboard key enter");
    CHECK(answer == "s3cret" && r.svc.answerText().empty() && !r.anywhere("s3cret"));
    CHECK(r.saw("dialog.closed id=1 task=1 name=wifi answer=ok length=6"));
    CHECK(!r.svc.model().field.focused() && !r.kb().up());
}

static void test_a_dialog_asks_for_a_text()
{
    Rig r;
    CHECK(!r.svc.run("dialog ask title=x kind=email") && !r.svc.run("dialog ask title=x style=text option=a option=b"));
    CHECK(!r.svc.run("dialog ask title=x style=text kind=nope"));
    r.focus();
    r.svc.run("dialog ask title=Name style=text value=Ann max=5 enter=search");
    CHECK(r.sent.back() == "1 blur " && r.svc.model().field.value == "Ann");
    CHECK(!r.svc.run("text focus task=1"));  // under a dialog no app takes it
    r.svc.run("keyboard type abcdef");
    CHECK(r.svc.model().dialogs.front().edit.text == "Annab" && r.saw("text.changed task=0 dialog=1 length=5 text=Annab"));
    r.svc.run("text select 0 3");
    r.svc.run("keyboard key X");
    CHECK(r.svc.model().dialogs.front().edit.text == "Xab");
    // Back twice: the keyboard, then the question.
    r.svc.run("nav back");
    CHECK(!r.kb().up() && r.svc.model().dialogs.size() == 1);
    r.svc.run("nav back");
    CHECK(r.saw("dialog.closed id=1 task=0 name=\"\" answer=cancel") && r.svc.model().dialogs.empty());
}

static void test_agents_and_live_mode()
{
    Rig r;
    r.focus();
    CHECK(r.svc.run("--origin agent keyboard type hello") && r.typed() == "hello");
    r.svc.run("dialog ask title=Name style=text");
    r.sent.clear();
    CHECK(!r.svc.run("--origin agent keyboard type x") && r.svc.model().lastError.find("reason=screen") != std::string::npos);
    CHECK(!r.svc.run("--origin agent keyboard key a") && !r.svc.run("--origin agent hardware type x") && !r.svc.run("--origin agent text select 0 0"));
    CHECK(r.svc.model().dialogs.front().edit.text.empty());
    r.svc.run("dialog answer 1 cancel");
    r.svc.run("live on");
    r.focus();
    CHECK(r.kb().up());
    r.tap("a");
    CHECK(r.typed() == "a");  // a person types in Live mode as always
    CHECK(!r.svc.run("--origin agent keyboard type x") && r.svc.model().lastError.find("reason=live") != std::string::npos);
    CHECK(r.typed() == "a");
}

static void test_real_keys_keep_the_keyboard_away()
{
    Rig r;
    r.focus();
    r.svc.run("hardware type é");
    CHECK(r.typed() == "é" && !r.kb().up() && r.kb().hardware);
    r.svc.run("hardware key backspace");
    CHECK(r.sent.back() == "1 key backspace");
    CHECK(!r.svc.run("hardware key volume-up"));
    r.focus("kind=email");  // the next field, by Tab
    CHECK(!r.kb().up());
    // The screen is touched again.
    r.touch("down", 640, 100);
    r.touch("up", 640, 100);
    r.focus("kind=email");
    CHECK(r.kb().up() && !r.kb().hardware);
#ifdef SYNOS_HAVE_SDL
    CHECK(hardwareKey(SDLK_RETURN, SDL_KMOD_NONE) == "enter" && hardwareKey(SDLK_KP_ENTER, SDL_KMOD_NUM) == "enter");
    CHECK(hardwareKey(SDLK_LEFT, SDL_KMOD_LSHIFT) == "shift-left" && hardwareKey(SDLK_A, SDL_KMOD_LCTRL) == "select-all");
    CHECK(hardwareKey(SDLK_A, SDL_KMOD_NONE).empty() && hardwareKey(SDLK_ESCAPE, SDL_KMOD_NONE).empty());
    for (const SDL_Keycode k : {SDLK_RETURN, SDLK_BACKSPACE, SDLK_DELETE, SDLK_LEFT, SDLK_RIGHT, SDLK_HOME, SDLK_END})
        for (const SDL_Keymod m : {(SDL_Keymod)SDL_KMOD_NONE, (SDL_Keymod)SDL_KMOD_LSHIFT})
            CHECK(r.svc.run("hardware key " + hardwareKey(k, m)));  // the service knows every name
#endif
}

// ── the kit ──────────────────────────────────────────────────────────────────────────────────

/** Segments drawn and moved as an app's are, with a finger. */
struct Stage
{
    cairo_surface_t *one = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 400, 400);
    cairo_t *cr = cairo_create(one);
    artboard::CairoTarget target;
    kit::TouchInput rec;
    artboard::Segment &root;
    double t = 1000;
    explicit Stage(artboard::Segment &r) : root(r)
    {
        target.setContext(cr);
        rec.setSink([this](const artboard::Gesture &g) { root.onGesture(g); });
        kit::InputFocus::get() = kit::InputFocus{};
        wait(50);
    }
    ~Stage()
    {
        target.setContext(nullptr);
        cairo_destroy(cr);
        cairo_surface_destroy(one);
        kit::InputFocus::get() = kit::InputFocus{};
    }
    void wait(double ms)
    {
        for (double end = t + ms; t < end;)
        {
            t += 8;
            rec.advance(t);
            root.advance(t);
            root.render(target, artboard::Transform{});
        }
    }
    void touch(artboard::RawPointer::Kind k, double x, double y)
    {
        artboard::RawPointer p{};
        p.touch = true;
        p.timeMs = t;
        p.pos = {x, y};
        p.kind = k;
        rec.feed(p);
        wait(16);
    }
    void tap(double x, double y) { touch(artboard::RawPointer::Kind::Down, x, y); touch(artboard::RawPointer::Kind::Up, x, y); }
};

static void test_the_field()
{
    auto root = std::make_shared<artboard::Segment>();
    auto a = std::make_shared<kit::TextField>(), b = std::make_shared<kit::TextField>();
    root->width.set(400);
    root->height.set(400);
    for (auto &f : {a, b}) { f->width.set(200); root->addChild(f); }
    b->y.set(100);
    a->next = b;
    a->enter = kit::TextField::Enter::Next;
    std::string seen;
    int entered = 0;
    a->onChange = [&](const std::string &s) { seen = s; };
    b->onEnter = [&] { ++entered; };
    Stage s(*root);
    kit::InputFocus &f = kit::InputFocus::get();
    a->setText("abcdef");
    CHECK(seen.empty());  // the app's own change is no news to it
    s.wait(20);
    s.tap(195, 24);
    CHECK(a->focused() && f.field == a.get() && f.asked == 1 && a->edit().caret == 6);
    // The ring eases in.
    CHECK(a->focusAmount() < 0.5);
    s.wait(300);
    CHECK(near(a->focusAmount(), 1.0, 0.001));
    s.tap(195 - 44 - 60, 24);
    CHECK(f.asked == 2);  // each tap asks again: the keyboard may have been sent away
    a->type("X");
    CHECK(seen == a->text() && seen.size() == 7);
    // A finger drawn across selects, and what is typed takes its place.
    s.wait(20);
    s.touch(artboard::RawPointer::Kind::Down, 14, 24);
    s.touch(artboard::RawPointer::Kind::Move, 60, 26);
    s.touch(artboard::RawPointer::Kind::Move, 150, 26);
    s.touch(artboard::RawPointer::Kind::Up, 150, 26);
    CHECK(a->edit().from() == 0 && a->edit().to() == 7);
    a->type("Z");
    CHECK(a->text() == "Z");
    // Longer than the field: the caret stays in sight, at both ends.
    a->type("a long line of text that no field of two hundred can hold");
    s.wait(600);
    CHECK(a->scrolled() > 50 && a->caretX() > 14 && a->caretX() <= 200 - 44);
    a->key("home");
    s.wait(600);
    CHECK(near(a->scrolled(), 0) && near(a->caretX(), 14, 1));
    // The clear button.
    const Rect c = a->clearRect();
    CHECK(c.w >= 44 && c.h >= 48);
    s.tap(c.x + c.w / 2, 24);
    CHECK(a->text().empty() && seen.empty() && a->focused());
    // Next, then Done.
    a->key("enter");
    CHECK(!a->focused() && b->focused() && f.field == b.get() && entered == 0);
    b->key("enter");
    CHECK(!b->focused() && !f.field && entered == 1);
    // A field that is destroyed leaves nothing behind.
    b->focus();
    root->clearChildren();
    b.reset();
    CHECK(!f.field);
    // The caret's beat: no step above the law, and lit at both ends.
    for (double ms = 0; ms < kit::TextField::kBlinkFor + 100; ms += 8)
        CHECK(std::fabs(kit::TextField::caretAlpha(ms + 8) - kit::TextField::caretAlpha(ms)) <= 0.06);
    CHECK(kit::TextField::caretAlpha(0) == 1.0 && kit::TextField::caretAlpha(1e6) == 1.0 && kit::TextField::caretAlpha(550) < 0.01);
}

static void test_a_scroll_runs_on_after_the_finger()
{
    using K = artboard::RawPointer::Kind;
    auto scroll = std::make_shared<kit::TouchScroll>();
    auto page = std::make_shared<artboard::Segment>();
    scroll->width.set(400);
    scroll->height.set(400);
    page->width.set(400);
    page->height.set(4000);
    scroll->setContent(page);
    scroll->setContentHeight(4000);
    Stage s(*scroll);
    // 16 ms a sample: `by` dp each. Returns how far it went after the finger had left.
    const auto drag = [&](double by, double rest) {
        double y = 380;
        s.touch(K::Down, 200, y);
        for (int i = 0; i < 8; ++i) s.touch(K::Move, 200, y -= by);
        s.wait(rest);
        const double left = scroll->offset();
        s.touch(K::Up, 200, y);
        double before = scroll->offset(), step = 1e9;
        for (int i = 0; i < 500; ++i)
        {
            CHECK(!scroll->moving() || kit::Momentum::drawing(s.t));  // the app goes on drawing until it stands
            s.wait(8);
            const double now = scroll->offset() - before;
            CHECK(now >= -1e-9 && now <= step + 1e-9);                 // only ever slower
            step = std::max(now, 1e-9);
            before = scroll->offset();
        }
        CHECK(!scroll->moving());
        return scroll->offset() - left;
    };
    const double slow = drag(3, 0), quick = drag(12, 0);   // 190 and 750 dp/s
    CHECK(slow > 30 && slow < 110);
    CHECK(quick > 200 && quick < 330 && quick > slow * 3);
    CHECK(near(drag(12, 300), 0, 0.01));                   // the finger had stopped: nothing runs on
    // A touch stops it.
    for (int i = 0; i < 1; ++i)
    {
        s.touch(K::Down, 200, 380);
        for (int k = 1; k < 6; ++k) s.touch(K::Move, 200, 380 - k * 14);
        s.touch(K::Up, 200, 310);
        CHECK(scroll->moving());
        s.touch(K::Down, 200, 200);
        const double at = scroll->offset();
        s.wait(200);
        CHECK(near(scroll->offset(), at, 0.01));
        // The system takes the touch away while it drags: no leap.
        for (int k = 1; k < 6; ++k) s.touch(K::Move, 200, 200 - k * 14);
        const double held = scroll->offset();
        s.touch(K::Up, -1e7, -1e7);
        s.wait(500);
        CHECK(near(scroll->offset(), held, 1.0));
    }
}

/** In an app a scroller is never the root: the pages, the panes and the root pass the gestures on to it. */
static void test_a_scroller_inside_a_page_runs_on_too()
{
    using K = artboard::RawPointer::Kind;
    auto root = std::make_shared<artboard::Segment>(), pane = std::make_shared<artboard::Segment>(), page = std::make_shared<artboard::Segment>();
    auto scroll = std::make_shared<kit::TouchScroll>();
    for (const auto &s : std::initializer_list<std::shared_ptr<artboard::Segment>>{root, pane, scroll}) { s->width.set(400); s->height.set(400); }
    page->width.set(400);
    page->height.set(4000);
    scroll->setContent(page);
    scroll->setContentHeight(4000);
    pane->addChild(scroll);
    root->addChild(pane);
    Stage s(*root);
    s.touch(K::Down, 200, 380);
    for (int i = 1; i <= 8; ++i) s.touch(K::Move, 200, 380 - i * 12);
    s.touch(K::Up, 200, 284);
    const double left = scroll->offset();
    CHECK(scroll->moving());
    for (int i = 0; i < 400; ++i) s.wait(8);
    CHECK(scroll->offset() - left > 200 && !scroll->moving());
}

static void test_the_scroller_brings_the_field_above_the_keyboard()
{
    auto scroll = std::make_shared<kit::TouchScroll>();
    auto page = std::make_shared<artboard::Segment>();
    auto f = std::make_shared<kit::TextField>();
    scroll->width.set(400);
    scroll->height.set(400);
    page->width.set(400);
    page->height.set(600);
    f->width.set(300);
    f->y.set(320);
    page->addChild(f);
    scroll->setContent(page);
    scroll->setContentHeight(600);
    Stage s(*scroll);
    f->focus();
    s.wait(600);
    CHECK(near(scroll->offset(), 0));  // in sight already
    CHECK(near(scroll->maxOffset(), 200));
    // The keyboard takes the lower half.
    kit::InputFocus::get().keyboardTop = 200;
    ++kit::InputFocus::get().reveal;
    double before = 0, most = 0;
    for (int i = 0; i < 150; ++i)
    {
        s.wait(8);
        most = std::max(most, std::fabs(scroll->offset() - before));
        before = scroll->offset();
    }
    CHECK(most < 30);  // it travels
    const Rect r = f->screenRect();
    CHECK(r.y >= 0 && r.y + r.h <= 200);
    CHECK(near(scroll->maxOffset(), 400));  // the end of the page can still be reached
    // Gone again: no hole under the page.
    kit::InputFocus::get().keyboardTop = kit::InputFocus::kNone;
    s.wait(1200);
    CHECK(scroll->offset() <= 200.5);
}

// ── how it moves ─────────────────────────────────────────────────────────────────────────────

static void test_the_keyboards_motion_obeys_the_law()
{
    const auto measure = [](pose::KeyboardPose from, bool rising, double length) {
        const pose::KeyboardPose end = pose::keyboard(from, rising, length);
        CHECK(near(end.up, rising, 1e-6) && near(end.alpha, rising, 1e-6));
        pose::KeyboardPose last = from;
        for (double ms = 8; ms <= length; ms += 8)
        {
            const pose::KeyboardPose p = pose::keyboard(from, rising, ms);
            CHECK(std::fabs(p.alpha - last.alpha) <= 0.06);
            CHECK(rising ? p.up >= last.up : p.up <= last.up);   // no overshoot, no way back
            if (p.alpha != last.alpha) CHECK(p.up != last.up);    // it never fades standing still
            last = p;
        }
    };
    measure({0, 0}, true, keyb::kRiseMs);
    measure({1, 1}, false, keyb::kLeaveMs);
    // Turned round on its way: from where it is, not from an end.
    const pose::KeyboardPose half = pose::keyboard({0, 0}, true, 100);
    CHECK(half.up > 0.1 && half.up < 0.9);
    CHECK(near(pose::keyboard(half, false, 0).up, half.up, 1e-9) && near(pose::keyboard(half, false, 0).alpha, half.alpha, 1e-9));
    measure(half, false, keyb::kLeaveMs);
    artboard::setReducedMotion(true);
    CHECK(pose::keyboard({0, 0}, true, 8).up == 1.0 && pose::keyboard({0, 0}, true, 8).alpha < 0.1);
    artboard::setReducedMotion(false);
    for (double ms = 0; ms < 800; ms += 8)
        CHECK(std::fabs(pose::keyBubble(ms + 8, ms + 8 - 300).alpha - pose::keyBubble(ms, ms - 300).alpha) <= 0.06);
}

static void test_the_view_shows_a_press_at_once()
{
    Rig r;
    r.focus();
    KeyboardView v;
    v.y.set(r.svc.model().screenH - r.kb().height);
    double now = 1000;
    v.sync(r.kb(), 1280, now);
    for (int i = 0; i < 60; ++i) { now += 8; v.sync(r.kb(), 1280, now); v.advance(now); }
    CHECK(!v.busy(now) && v.pose(now).up == 1.0 && v.bubbles().empty());
    r.down("g");
    now += 8;
    v.sync(r.kb(), 1280, now);
    v.advance(now);
    CHECK(v.busy(now) && v.bubbles().size() == 1);
    const KeyBubble &b = *v.bubbles()[0];
    const Rect g = r.key("g");
    CHECK(b.text == "g" && b.y.value() + b.height.value() <= g.y && near(b.x.value() + b.width.value() / 2, g.x + g.w / 2));
    // Lifted at once, its letter is still readable.
    r.up("g");
    now += 8;
    v.sync(r.kb(), 1280, now);
    double best = 0;
    for (int i = 0; i < 100; ++i) { now += 8; v.sync(r.kb(), 1280, now); v.advance(now); best = std::max(best, b.pose(now).alpha); }
    CHECK(best > 0.5 && b.pose(now).alpha == 0.0 && !v.busy(now));
    // A press on a key that types nothing has no letter to show.
    r.down("backspace");
    v.sync(r.kb(), 1280, now + 8);
    CHECK(b.out >= 0 && v.bubbles().size() == 1);
}

static void test_a_text_dialog_stands_clear_of_the_keyboard()
{
    cairo_surface_t *one = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
    cairo_t *cr = cairo_create(one);
    artboard::CairoTarget t;
    t.setContext(cr);
    for (const auto &z : kSizes)
    {
        Rig r(z[0], z[1]);
        r.svc.run("dialog ask title=\"Join the network\" style=text kind=password body=\"" + std::string(300, 'w') + " and more words to fill the lines of this question until nothing fits\"");
        DialogView v([](const std::string &) {});
        const Dialog &d = r.svc.model().dialogs.front();
        v.width.set(z[0]);
        v.sync(&d, 1000);
        v.edit(&d, true, 1000);
        v.measure(t);
        v.layout(z[0], z[1], r.kb().height);
        const double top = v.card().y - v.lift(), bottom = v.card().bottom() - v.lift(), room = z[1] - r.kb().height;
        CHECK(top >= 4.0 && bottom <= room);
        CHECK(v.fieldRect().y - v.lift() >= top && v.fieldRect().bottom() - v.lift() < bottom);
    }
    t.setContext(nullptr);
    cairo_destroy(cr);
    cairo_surface_destroy(one);
}

int main()
{
    kit::registerFonts();
    test_the_caret_goes_by_whole_letters();
    test_each_kind_takes_what_it_can_hold();
    test_every_layer_fits_every_screen();
    test_the_rows_line_up();
    test_the_vietnamese_table_has_every_letter_once();
    test_tapping_types();
    test_backspace_repeats_faster_and_faster();
    test_holding_a_letter_opens_its_others();
    test_fields_and_enter_change_the_keyboard();
    test_by_name_is_the_same_path();
    test_what_takes_the_keyboard_away();
    test_a_touch_on_the_keyboard_is_nobody_elses();
    test_a_password_is_told_to_nobody();
    test_a_dialog_asks_for_a_text();
    test_agents_and_live_mode();
    test_real_keys_keep_the_keyboard_away();
    test_the_field();
    test_a_scroll_runs_on_after_the_finger();
    test_a_scroller_inside_a_page_runs_on_too();
    test_the_scroller_brings_the_field_above_the_keyboard();
    test_the_keyboards_motion_obeys_the_law();
    test_the_view_shows_a_press_at_once();
    test_a_text_dialog_stands_clear_of_the_keyboard();
    std::printf("%d checks, %d failed\n", gChecks, gFailed);
    return gFailed ? 1 : 0;
}
