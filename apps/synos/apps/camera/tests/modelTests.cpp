/*
 *  synos.camera — the model against lines the real synos-video wrote (tests/dumps: its test pattern, 640x360, with the
 *  computer's own device names replaced), with no window and no socket: the test is the service.
 *
 *    synos_camera_model_tests <dumps dir>
 */
#include "../model/Screen.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>

using namespace arstro;
using namespace arstro::camera;

static int gFailed = 0, gChecks = 0;
#define CHECK(c) do { ++gChecks; if (!(c)) { ++gFailed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_EQ(a, b) do { ++gChecks; const std::string x_ = (a), y_ = (b); if (x_ != y_) { ++gFailed; \
    std::printf("FAIL %s:%d  %s\n  got  '%s'\n  want '%s'\n", __FILE__, __LINE__, #a, x_.c_str(), y_.c_str()); } } while (0)

static std::string gDumps;
static std::vector<std::string> dump(const std::string &name)
{
    std::ifstream in(gDumps + "/" + name);
    std::vector<std::string> out;
    for (std::string l; std::getline(in, l);) if (l != "ok") out.push_back(l);
    if (out.empty()) { std::printf("no dump %s\n", name.c_str()); std::exit(2); }
    return out;
}
static svc::Result ok(std::vector<std::string> lines = {}) { svc::Result r; r.ok = true; r.lines = std::move(lines); return r; }
static svc::Result no(const std::string &why) { svc::Result r; r.error = why; return r; }

static const std::string kRaw = "S12A_SH3_T01_20261228_141630", kPhoto = "IMG_20261228_141630";

struct Bench
{
    CameraModel m;
    double now = 1000;
    std::vector<std::string> state;

    explicit Bench(const std::string &file, std::vector<std::pair<std::string, std::string>> changes = {})
    {
        m.today = "2026-12-28";
        m.front(CameraModel::Front::Live);
        load(file, std::move(changes));
        m.opened("video");
        settle();
    }
    /** The recorded state with some of its lines said differently. */
    void load(const std::string &file, std::vector<std::pair<std::string, std::string>> changes = {})
    {
        state = dump(file);
        for (std::string &l : state)
            for (auto &c : changes)
                if (l.compare(0, c.first.size(), c.first) == 0) l = c.second;
    }
    /** What the app would send; the reads are answered from the dumps, the rest is given back. */
    std::string settle()
    {
        std::string left;
        for (int i = 0; i < 6; ++i)
        {
            m.tick(now += 300);
            for (const feed::Ask &a : m.take())
            {
                const auto is = [&](const char *p) { return a.line.compare(0, std::strlen(p), p) == 0; };
                if (is("state")) m.reply("video", a.line, ok(state));
                else if (is("source show")) m.reply("video", a.line, ok(dump("source-test.txt")));
                else if (is("take show " )) m.reply("video", a.line, a.line == "take show " + kRaw ? ok(dump("take-raw.txt")) : a.line == "take show " + kPhoto ? ok(dump("take-photo.txt")) : no("no such take"));
                else if (is("get ")) m.reply("video", a.line, no("not in this test"));
                else left += (left.empty() ? "" : " | ") + a.line;
            }
        }
        return left;
    }
    void event(const std::string &line)
    {
        svc::Event e;
        svc::parseRecord(line, e);
        m.event("video", e);
    }
    Row row(Tab t, const std::string &id)
    {
        for (const Row &r : m.panel(t)) if (r.id == id) return r;
        return {};
    }
    static std::string words(const Row &r)
    {
        std::string s;
        for (const Option &o : r.options) s += (s.empty() ? "" : ", ") + o.label + (o.enabled ? "" : " (off)");
        return s;
    }
    Take take(const std::string &name)
    {
        for (const Take &t : m.gallery()) if (t.name == name) return t;
        return {};
    }
    std::string asked()  // the question on the screen, in one line
    {
        app::Context::Question q;
        if (!m.question(q)) return "";
        std::string s = q.name + ": " + q.title + " / " + q.body + (q.asksText ? " / text '" + q.value + "'" : "") + (q.danger ? " / danger" : "");
        for (const std::string &o : q.options) s += " / " + o;
        return s;
    }
};

static void live()  // R-CAM-5, R-CAM-6, R-CAM-8
{
    Bench b("state-takes.txt");
    Live l = b.m.live();
    CHECK(l.mode == Mode::Raw && l.buttonEnabled && !l.recording);
    CHECK_EQ(l.button, "Record");
    CHECK_EQ(l.previewPath, "/run/synos/r/video.preview");
    CHECK_EQ(l.look, "");
    CHECK_EQ(l.source, "Test pattern");
    CHECK_EQ(l.format, "640 \xC3\x97 360 \xC2\xB7 25 \xC2\xB7 NV12");
    CHECK_EQ(l.dataRate, "8.8 MB/s");
    CHECK_EQ(l.dropped, "0");
    CHECK(l.room.find("min") != std::string::npos);
    CHECK(l.thumb.find("S12A_SH3_T02") != std::string::npos);  // the newest take's
    // Sound levels show by themselves where there is sound, and can be switched off (R-CAM-8).
    CHECK(l.sound);
    b.m.pick("sound", "false");
    CHECK(!b.m.live().sound);
    b.m.pick("sound", "true");
    CHECK(!Bench("state-takes.txt", {{"setting audio=", "setting audio=off"}}).m.live().sound);

    b.m.press();
    CHECK_EQ(b.settle(), "record start mode=raw");
    CHECK(!b.m.live().buttonEnabled);  // not twice before the answer
    b.m.press();
    CHECK_EQ(b.settle(), "");
    b.m.reply("video", "record start mode=raw", ok());
    b.load("state-recording.txt");
    b.event("recording.started take=" + kRaw + " mode=raw source=test timecode=14:16:30:17");
    b.settle();
    l = b.m.live();
    CHECK(l.recording && l.modeLocked && l.buttonEnabled);
    CHECK_EQ(l.button, "Stop recording");
    CHECK(!l.elapsed.empty() && !l.clock.empty());
    b.m.setMode(Mode::Photo);  // locked
    CHECK(b.m.live().mode == Mode::Raw);
    b.m.marker();
    CHECK_EQ(b.settle(), "marker add");
    b.m.press();
    CHECK_EQ(b.settle(), "record stop");
}
static void modes()
{
    Bench b("state-empty.txt");
    CHECK(b.m.live().mode == Mode::Video);
    b.m.setMode(Mode::Photo);
    CHECK_EQ(b.settle(), "");  // a photo needs no setting
    CHECK_EQ(b.m.live().button, "Take photo");
    CHECK(b.m.live().room.find("GB") != std::string::npos && b.m.live().dataRate.empty() && !b.m.live().sound);
    b.m.press();
    CHECK_EQ(b.settle(), "photo");
    CHECK(b.m.live().photoBusy && !b.m.live().buttonEnabled);
    b.m.reply("video", "photo", ok());
    CHECK(!b.m.live().buttonEnabled);
    b.event("take.saved take=" + kPhoto + " kind=photo frames=1 mb=0.36");
    CHECK(b.m.live().buttonEnabled);
    const auto t = b.m.toasts();
    CHECK(t.size() == 1);
    CHECK_EQ(t.empty() ? "" : t[0], "Photo saved: " + kPhoto);
    b.m.setMode(Mode::Raw);
    CHECK_EQ(b.settle(), "set mode=raw");
}
static void startedBySomebodyElse()  // R-CAM-6
{
    Bench b("state-empty.txt");
    b.m.setMode(Mode::Photo);
    b.load("state-recording.txt");
    b.event("recording.started take=" + kRaw + " mode=raw source=test timecode=1");
    b.settle();
    CHECK(b.m.live().recording && b.m.live().mode == Mode::Raw);
    CHECK_EQ(b.m.live().button, "Stop recording");
}
static void settings()  // R-CAM-8, R-CAM-10
{
    Bench b("state-takes.txt");
    CHECK_EQ(Bench::words(b.row(Tab::Settings, "source")), "USB camera, Test pattern");
    CHECK_EQ(Bench::words(b.row(Tab::Settings, "lossless")), "Off, MagicYUV, FFV1");
    CHECK_EQ(b.row(Tab::Settings, "lossless").current, "magicyuv");
    b.m.pick("lossless", "ffv1");
    CHECK(b.row(Tab::Settings, "lossless").current == "ffv1" && b.row(Tab::Settings, "lossless").pending);
    CHECK_EQ(b.settle(), "set lossless=ffv1");
    b.m.reply("video", "set lossless=ffv1", no("lossless: no"));
    CHECK_EQ(b.row(Tab::Settings, "lossless").current, "magicyuv");  // refused: it goes back
    CHECK_EQ(b.m.strip().text, "lossless: no");

    // Of what comes while an answer is out only the last is sent.
    b.m.pick("exposure", "0.5");
    b.settle();
    b.m.pick("exposure", "0.6");
    b.m.pick("exposure", "0.9");
    CHECK_EQ(b.settle(), "");
    b.m.reply("video", "set exposure=0.5", ok());
    CHECK_EQ(b.settle(), "set exposure=0.9");

    b.m.pick("source", "video0");
    CHECK_EQ(b.settle(), "source video0");  // the only way another source is chosen
    b.m.pick("scene", "");
    CHECK_EQ(b.settle(), "set scene=\"\"");
    b.m.pick("size", "1280x720");  // 25 a second exists at this size
    CHECK_EQ(b.settle(), "set size=1280x720");
}
static void sizeTakesWhatNoLongerFits()
{
    Bench b("state-takes.txt");
    b.m.pick("size", "9999x1");
    CHECK_EQ(b.settle(), "set size=9999x1 size=auto rate=auto");
}
static void lockedWhileRecording()  // R-CAM-7, R-CAM-8
{
    Bench b("state-recording.txt");
    for (const char *id : {"source", "size", "rate", "audio", "disktest"})
    {
        CHECK(!b.row(Tab::Settings, id).enabled);
        CHECK(b.row(Tab::Settings, id).sub.find("Not while a take is recorded.") != std::string::npos);  // locked, and why (R-CAM-26)
    }
    CHECK(b.row(Tab::Settings, "scene").enabled);
    CHECK_EQ(b.m.about(Tab::Settings), "What is dimmed waits until the take has ended.");
    b.m.act(kPhoto, "remove");
    b.m.act(kPhoto, "rename");
    CHECK_EQ(b.asked(), "");
    b.event("marker.added take=" + kRaw + " timecode=14:16:31:21 label=\"\"");
    CHECK(b.m.toasts().empty());
    CHECK_EQ(b.m.strip().text, "Marker at 14:16:31:21");
    CHECK(!b.m.strip().error);
}
static void look()  // R-CAM-8, R-CAM-9
{
    Bench b("state-takes.txt");
    CHECK_EQ(Bench::words(b.row(Tab::Look, "lut")), "None, S-Log3, V-Log, HLG, From a file\xE2\x80\xA6");
    CHECK(b.row(Tab::Look, "look_burn").sub.find("A raw take and its lossless copy are never altered") != std::string::npos);
    b.m.pick("lut", "file");
    CHECK(b.asked().compare(0, 15, "lut: Add a LUT ") == 0);
    b.m.answeredText("lut", "/media/a b.cube");
    CHECK_EQ(b.settle(), "lut add \"/media/a b.cube\"");
    b.m.reply("video", "lut add \"/media/a b.cube\"", ok({"id=\"cube:a b\""}));
    CHECK_EQ(b.settle(), "set lut=\"cube:a b\"");  // what was added is what was wanted
    b.event("setting.changed key=lut value=slog3");
    CHECK(b.m.live().look.find("S-Log3") != std::string::npos && b.m.live().look.find("beside the raw") != std::string::npos);
}
static void monitor()  // R-CAM-8
{
    Bench b("state-takes.txt");
    b.m.pick("guide", "2.39");
    b.m.pick("histogram", "true");
    CHECK_EQ(b.settle(), "");  // the app's own drawing: the service is not asked
    CHECK(b.m.live().guide == 2.39 && b.m.live().histogram);
    CHECK(b.row(Tab::Monitor, "zebra_level").id.empty());
    b.m.pick("overlay", "zebra");
    CHECK_EQ(b.settle(), "set overlay=zebra");
    CHECK_EQ(b.row(Tab::Monitor, "zebra_level").id, "zebra_level");
}
static void words()  // R-CAM-11
{
    Bench b("state-takes.txt");
    const auto refusals = dump("refusals.txt");
    int n = 0;
    for (size_t i = 0; i + 1 < refusals.size(); ++i)
    {
        if (refusals[i][0] != '>' || refusals[i + 1].compare(0, 7, "error: ") != 0) continue;
        const std::string why = refusals[i + 1].substr(7);
        b.m.reply("video", refusals[i].substr(2), no(why));
        CHECK_EQ(b.m.strip().text, why);
        CHECK(b.m.strip().error);
        ++n;
    }
    CHECK(n >= 3);
    b.event("marker.added take=x timecode=1 label=\"\"");
    CHECK(b.m.strip().error);  // news does not push a reason away
    for (int i = 0; i < 40; ++i) b.settle();
    CHECK(b.m.strip().serial == 0);  // and it leaves by itself
    b.event("photo.failed error=\"the disk has 2 GB free, a take needs at least 3\"");
    CHECK_EQ(b.m.strip().text, "the disk has 2 GB free, a take needs at least 3");
}
static void noSound()
{
    const std::string why = "the device is used by another program";
    Bench b("state-takes.txt", {{"audio_reason=", "audio_reason=\"" + why + "\""}});
    CHECK(b.row(Tab::Settings, "audio").sub.find(why) != std::string::npos);
    b.event("take.saved take=T kind=video frames=9 mb=1");
    b.settle();
    CHECK_EQ(b.m.strip().text, "T has no sound: " + why);
}
static void gallery()  // R-CAM-12
{
    Bench b("state-takes.txt");
    const auto g = b.m.gallery();
    CHECK(g.size() == 3 && g.back().name == kPhoto);  // the newest first
    const Take t = b.take(kRaw);
    CHECK_EQ(t.day, "Today");
    CHECK(t.versions.size() == 3);
    if (t.versions.size() == 3)
    {
        CHECK_EQ(t.versions[0].label, "MagicYUV");
        CHECK_EQ(t.versions[0].size, "1.8 MB");
        CHECK(t.versions[0].checked && !t.versions[1].checked);
        CHECK_EQ(t.versions[1].label, "H.264 180p");
    }
    CHECK(t.jobs.empty());  // done is history
    CHECK(t.markers.size() == 1);
    CHECK_EQ(t.markers.empty() ? "" : t.markers[0], "14:16:31:21 the bell");
    CHECK(t.more.find("scene 12A, shot 3, take 1") != std::string::npos);
    b.m.today = "2026-12-30";
    CHECK_EQ(b.take(kRaw).day, "28 December");
}
static void jobs()  // R-CAM-12
{
    Bench b("state-job.txt");
    Take t = b.take(kRaw);
    CHECK(t.jobs.size() == 1 && t.jobs[0].running);
    CHECK_EQ(t.jobs.empty() ? "" : t.jobs[0].text, "MagicYUV copy \xC2\xB7 18 %");
    b.event("job.progress job=1 take=" + kRaw + " phase=check progress=0.5 fps=60");
    t = b.take(kRaw);
    CHECK_EQ(t.jobs.empty() ? "" : t.jobs[0].text, "Comparing every frame, byte for byte \xC2\xB7 50 %");
    CHECK(!t.canCopy && !t.canCheck);

    const std::string job = "jobs id=1 op=copy take=" + kRaw + " target=magicyuv ";
    b.load("state-job.txt", {{"jobs id=1", job + "state=retrying attempt=2 error=\"the disk is full\" note=\"\" progress=0 fps=0 frames=0 total=0"}});
    b.event("job.retry job=1 take=" + kRaw + " attempt=2 after=5 error=\"the disk is full\"");
    b.settle();
    t = b.take(kRaw);
    CHECK_EQ(t.jobs.empty() ? "" : t.jobs[0].text, "MagicYUV copy \xC2\xB7 try 2 of 3 follows \xC2\xB7 the disk is full");
    b.load("state-job.txt", {{"jobs id=1", job + "state=failed attempt=3 error=\"the disk is full\" note=\"\" progress=0 fps=0 frames=0 total=0"}});
    b.event("job.failed job=1 take=" + kRaw + " error=\"the disk is full\"");
    b.settle();
    t = b.take(kRaw);
    CHECK(t.jobs.size() == 1 && t.jobs[0].failed);
    CHECK(b.m.strip().text.find("the disk is full") != std::string::npos);
    b.m.act(kRaw, "retry", 1);
    CHECK_EQ(b.settle(), "job retry 1");

    Bench h("state-held.txt");
    CHECK(h.m.jobsHeld());
    t = h.take(kRaw);
    CHECK_EQ(t.jobs.empty() ? "" : t.jobs[0].text, "H.265 share \xC2\xB7 waits its turn");
    h.m.releaseJobs();
    CHECK_EQ(h.settle(), "jobs hold false");
}
static void actions()  // R-CAM-13
{
    Bench b("state-takes.txt");
    b.m.act(kRaw, "rename");
    CHECK_EQ(b.asked(), "rename: Rename the take / Its files are renamed with it. / text '" + kRaw + "'");
    CHECK_EQ(b.asked(), "");  // once
    b.m.answeredText("rename", "Best one");
    CHECK_EQ(b.settle(), "take rename " + kRaw + " \"Best one\"");
    b.m.act(kRaw, "note");
    b.m.answeredText("note", "good \"light\"");
    CHECK_EQ(b.settle(), "take note " + kRaw + " text=\"good \\\"light\\\"\"");
    b.m.act(kRaw, "good");
    CHECK_EQ(b.settle(), "take note " + kRaw + " good=true");
    b.m.act(kRaw, "convert");
    CHECK_EQ(b.asked(), "convert: Make another version / " + kRaw + " / H.264 / H.264, 180 rows / H.265");
    b.m.answered("convert", "2");
    CHECK_EQ(b.settle(), "take convert " + kRaw + " to=h264 height=180");
    b.m.answered("convert", "cancel");
    CHECK_EQ(b.settle(), "");
    b.m.act(kRaw, "export");
    b.m.answeredText("export", "/media/my card");
    CHECK_EQ(b.settle(), "take export " + kRaw + " \"/media/my card\"");

    // Removing: which one, then sure, and never with --force.
    b.m.act(kPhoto, "remove");
    CHECK(b.asked().find("The whole take / Only PNG") != std::string::npos);
    b.m.answered("remove", "3");
    CHECK(b.settle().empty());
    const std::string sure = b.asked();
    CHECK(sure.find("removing: Remove the RAW version?") == 0 && sure.find("danger") != std::string::npos);
    b.m.answered("removing", "cancel");
    CHECK_EQ(b.settle(), "");
    b.m.answered("removing", "ok");
    CHECK_EQ(b.settle(), "take remove " + kPhoto + " variant=raw");
}
static void comesAndGoes()  // R-CAM-15, R-CAM-4
{
    CameraModel m;
    CHECK(m.service() == CameraModel::Service::Unknown);
    m.missing("video");
    CHECK(m.service() == CameraModel::Service::Absent && m.panel(Tab::Settings).empty());
    Bench b("state-recording.txt");
    b.m.missing("video");
    CHECK(b.m.service() == CameraModel::Service::Absent && !b.m.recording());
    b.m.opened("video");
    b.settle();
    CHECK(b.m.service() == CameraModel::Service::Ready && b.m.recording());
}
static void clockWakesNobody()  // R-CAM-4: a running number is not a change of the page
{
    {
        // With no take the timecode is not on the page, so nobody asks for it.
        Bench quiet("state-takes.txt");
        quiet.m.tick(quiet.now += 5000);
        bool asked = false;
        for (const feed::Ask &a : quiet.m.take()) asked = asked || a.line == "get timecode";
        CHECK(!asked);
    }
    Bench b("state-recording.txt");
    b.now += 5000;
    b.m.tick(b.now);
    bool asked = false;
    for (const feed::Ask &a : b.m.take()) asked = asked || a.line == "get timecode";
    CHECK(asked);
    const unsigned page = b.m.revision(), ticks = b.m.ticks();
    b.m.reply("video", "get timecode", ok({"timecode=11:22:33:04"}));
    CHECK(b.m.revision() == page && b.m.ticks() == ticks + 1);
    CHECK_EQ(b.m.live().clock, "11:22:33:04");
    b.load("state-takes.txt");
    b.event("recording.stopped take=" + kRaw + " reason=user");
    b.settle();
    const unsigned still = b.m.revision();
    b.m.front(CameraModel::Front::Nothing);
    CameraModel idle;
    b.settle();
    b.now += 60000;
    b.m.tick(b.now);
    CHECK(b.m.take().empty());  // behind another app nothing is asked for
    b.m.front(CameraModel::Front::Gallery);
    b.m.tick(b.now += 1);
    int whole = 0;
    for (const feed::Ask &a : b.m.take()) whole += a.line == "state --full";
    CHECK(whole == 1);  // a held job has no event
    {
        // The picture is live behind the gallery, and what stands on it is read there too (R-CAM-26).
        Bench g("state-takes.txt");
        g.m.front(CameraModel::Front::Gallery);
        g.m.tick(g.now += 5000);
        std::string lines;
        for (const feed::Ask &a : g.m.take()) lines += a.line + " | ";
        CHECK(lines.find("state --full") != std::string::npos && lines.find("get time_left_s") != std::string::npos);
    }
    // The same state again is no change of the page; another one is (R-CAM-16).
    std::vector<std::string> again = dump("state-takes.txt");
    for (std::string &l : again) if (l.compare(0, 9, "timecode=") == 0) l = "timecode=1";
    b.m.reply("video", "state --full", ok(again));
    CHECK(b.m.revision() == still);
    b.m.reply("video", "state --full", ok(dump("state-held.txt")));
    CHECK(b.m.revision() == still + 1 && b.m.jobsHeld());
}

// ── the screen as numbers ────────────────────────────────────────────────────────────────────
static const char *const kNames[kParts] = {"source", "take", "room", "look", "monitor", "settings", "fit", "photo", "video", "raw", "record", "gallery", "marker",
                                           "histogram", "waveform", "sound", "lookwords", "legend", "sheet",
                                           "back", "title", "version", "play", "stepback", "stepon", "bar", "note"};
static Screen screen(double w, double h)
{
    Screen s;
    s.w = w; s.h = h; s.top = 28; s.bottom = 20;
    s.source[0] = 300; s.source[1] = 110;  // "USB camera  1920 x 1080 . 29.97 . MJPG"
    s.room[0] = 262; s.room[1] = 184; s.room[2] = 144;
    s.take = 172; s.lookWords = 280; s.marker = 80;
    return s;
}
static bool meet(const artboard::Rect &a, const artboard::Rect &b)
{
    return a.x < b.x + b.w - 0.01 && b.x < a.x + a.w - 0.01 && a.y < b.y + b.h - 0.01 && b.y < a.y + a.h - 0.01;
}
static void everythingHasItsPlace()  // R-CAM-27, in every state there is
{
    int states = 0, bad = 0;
    for (const auto &size : {std::pair<double, double>{800, 480}, {1024, 600}, {1280, 800}})
        for (int sheet = 0; sheet <= kSheets; ++sheet)
            for (int bits = 0; bits < 256; ++bits)
            {
                Screen s = screen(size.first, size.second);
                s.sheet = (Sheet)sheet;
                s.recording = bits & 1; s.finishing = bits & 2; s.clean = bits & 4;
                s.histogram = bits & 8; s.waveform = bits & 16; s.sound = bits & 32; s.look = bits & 64; s.legend = bits & 128;
                if (s.clean && sheet) continue;  // a sheet brings the controls back
                ++states;
                const Layout l = place(s);
                const auto fail = [&](const char *why, int a, int b) {
                    if (++bad < 12) std::printf("  %gx%g sheet %d bits %d: %s: %s %s\n", s.w, s.h, sheet, bits, why, kNames[a], b < 0 ? "" : kNames[b]);
                };
                for (int i = 0; i < kParts; ++i)
                {
                    const Place &a = l.at[i];
                    if (!a.shown) continue;
                    if (a.press && (a.r.w < 56 || a.r.h < 56)) fail("under 56 dp", i, -1);
                    const bool sheetItself = i == (int)Part::Sheet;
                    if (a.r.x < 0 || a.r.y < (sheetItself ? 0 : s.top) || a.r.x + a.r.w > s.w || a.r.y + a.r.h > s.h - (sheetItself ? 0 : s.bottom)) fail("outside", i, -1);
                    if (a.r.w < 1 || a.r.h < 1) fail("no room", i, -1);
                    for (int k = 0; k < i; ++k) if (l.at[k].shown && meet(a.r, l.at[k].r)) fail("over each other", i, k);
                }
                if (!l[Part::Record].shown) fail("no large button", (int)Part::Record, -1);
                if ((s.recording || s.finishing) && (!l[Part::Take].shown || l[Part::Take].r.w < s.take)) fail("the time of the take is cut", (int)Part::Take, -1);
            }
    CHECK(states > 2000);
    CHECK(bad == 0);
}
static void playersPlace()  // R-CAM-29, R-CAM-30: nothing of the live page is there, and the bar has room for a finger
{
    for (const auto &size : {std::pair<double, double>{800, 480}, {480, 800}, {1024, 600}, {1280, 800}})
        for (int bits = 0; bits < 16; ++bits)
        {
            Screen s = screen(size.first, size.second);
            s.player = true;
            s.histogram = s.sound = s.look = true;
            s.sheet = Sheet::None;
            s.title = 260;
            s.photo = bits & 1; s.version = bits & 2 ? 110 : 0; s.note = bits & 4 ? 700 : 0; s.clean = bits & 8;
            const Layout l = place(s);
            for (int i = 0; i < kParts; ++i)
            {
                const Place &a = l.at[i];
                CHECK(!a.shown || (i >= (int)Part::Back && !s.clean));
                if (!a.shown) continue;
                CHECK(!a.press || (a.r.w >= 56 && a.r.h >= 56));
                CHECK(a.r.x >= 0 && a.r.y >= s.top && a.r.x + a.r.w <= s.w && a.r.y + a.r.h <= s.h - s.bottom && a.r.w > 0);
                for (int k = 0; k < i; ++k) CHECK(!l.at[k].shown || !meet(a.r, l.at[k].r));
            }
            CHECK(l[Part::Bar].shown == (!s.photo && !s.clean) && l[Part::Back].shown == !s.clean);
            CHECK(l[Part::Bar].r.w >= 360);
            CHECK(tapOnPicture(s, l, s.w * 0.5, s.h * 0.4) == (s.clean ? Tap::Show : Tap::Hide));
        }
}
/** The player's words to the service, and what comes back. */
static void plays()  // R-CAM-29…33
{
    using S = CameraModel::Scrub;
    Bench b("state-takes.txt");
    CHECK(!b.m.playing().on);
    b.m.playOrPause(); b.m.step(1); b.m.scrub(S::Begin, 1); b.m.playStop(); b.m.hush();
    CHECK_EQ(b.settle(), "");  // nothing is played
    b.m.act(kRaw, "play");
    CHECK(b.m.playing().on && b.m.playing().state == "loading" && b.m.playing().take == kRaw && b.m.playing().frames == 30);  // at once
    b.m.act(kPhoto, "play");  // one at a time
    CHECK_EQ(b.settle(), "play start " + kRaw);
    const auto says = [&](const std::string &line) { svc::Event e; CHECK(svc::parseRecord(line, e)); b.m.event("video", e); };
    says("play.changed take=" + kRaw + " variant=magicyuv state=playing note=\"\"");
    b.state.insert(b.state.end(), {"play_state=playing", "play_take=" + kRaw, "play_variant=magicyuv", "play_frames=30", "play_fps=25"});
    b.m.reply("video", "play start " + kRaw, ok({"play take=" + kRaw}));
    b.settle();
    Playing p = b.m.playing();
    CHECK(p.on && p.runs() && p.version == "MagicYUV" && p.choice && !p.photo && p.frames == 30 && p.fps == 25);
    CHECK_EQ(std::to_string(p.seconds(25)), "1.000000");
    b.m.playOrPause();
    CHECK_EQ(b.settle(), "play pause");
    // A finger on the bar: it is held, of many places only the last is asked for, and it goes on afterwards.
    b.m.scrub(S::Begin, 0.2); b.m.scrub(S::Move, 0.4); b.m.scrub(S::Move, 0.6); b.m.scrub(S::Move, 0.8);
    CHECK_EQ(b.settle(), "play pause | play seek 0.200");
    b.m.reply("video", "play seek 0.200", ok());
    CHECK_EQ(b.settle(), "play seek 0.800");
    b.m.scrub(S::End, 1.0);
    b.m.reply("video", "play seek 0.800", ok());
    CHECK_EQ(b.settle(), "play resume | play seek 1.000");
    b.m.reply("video", "play seek 1.000", no("no take is being played"));
    CHECK(b.m.strip().serial == 0);  // it ended meanwhile: nothing to say
    // Another version goes on at the same place.
    b.m.askVersion(0.4);
    CHECK(b.asked().find("version: Which version") == 0);
    b.m.answered("version", "2");
    CHECK_EQ(b.settle(), "play start " + kRaw + " variant=h264_180p from=0.400");
    b.m.reply("video", "play start x", no("ffmpeg: no such thing"));
    CHECK_EQ(b.m.strip().text, "ffmpeg: no such thing");
    b.m.hush();
    CHECK_EQ(b.settle(), "play pause");
    says("play.changed take=" + kRaw + " variant=magicyuv state=paused note=\"\"");
    b.m.playOrPause();
    CHECK(b.settle().find("play resume") != std::string::npos);
    b.m.playStop();
    b.load("state-takes.txt");
    says("play.stopped take=" + kRaw + " reason=user");
    CHECK(!b.m.playing().on);
}
static void tapHides()  // R-CAM-25
{
    Screen s = screen(800, 480);
    s.recording = s.histogram = s.waveform = s.sound = s.look = s.legend = true;
    s.clean = true;
    Layout l = place(s);
    for (int i = 0; i < kParts; ++i) CHECK(l.at[i].shown == (i == (int)Part::Record || i == (int)Part::Take));
    CHECK(l[Part::Record].press);
    CHECK(tapOnPicture(s, l, 400, 240) == Tap::Show);
    CHECK(tapOnPicture(s, l, 44, 140) == Tap::Show);  // where a button was
    s.clean = false;
    l = place(s);
    CHECK(tapOnPicture(s, l, 400, 240) == Tap::Hide);
    const auto on = [&](Part p) { const artboard::Rect &r = l[p].r; return tapOnPicture(s, l, r.x + r.w * 0.5, r.y + r.h * 0.5); };
    CHECK(!l[Part::Photo].press && on(Part::Photo) == Tap::Nothing);  // locked, and still not the picture
    CHECK(on(Part::Source) == Tap::Nothing && on(Part::Look) == Tap::Nothing);
    s.sheet = Sheet::Look;
    l = place(s);
    CHECK(tapOnPicture(s, l, 500, 240) == Tap::CloseSheet);
    CHECK(tapOnPicture(s, l, 100, 240) == Tap::Nothing);
    CHECK(!l[Part::Look].shown && !l[Part::Source].shown && l[Part::Take].shown && l[Part::Marker].shown);
}
static void wordsGiveWay()  // the top strip: the format is said as long as there is room, the time of the take always
{
    Screen s = screen(1024, 600);
    CHECK(place(s).sourceForm == 0 && place(s).roomForm == 0);
    s = screen(800, 480);
    CHECK(place(s).sourceForm == 0 && place(s).roomForm == 0);
    s.recording = true;
    CHECK(place(s).sourceForm == 0 && place(s).roomForm > 0);
    s.source[0] = 420;
    CHECK(place(s).sourceForm == 1);
}
static void fillOrWhole()  // R-CAM-24
{
    for (const auto &size : {std::pair<double, double>{800, 480}, {1024, 600}, {1280, 800}, {480, 800}})
        for (const auto &pic : {std::pair<double, double>{960, 540}, {640, 480}, {540, 960}})
        {
            const double w = size.first, h = size.second;
            for (double k : {0.0, 0.3, 1.0})
            {
                const artboard::Rect r = pictureRect(w, h, pic.first, pic.second, k);
                CHECK(std::fabs(r.w / pic.first - r.h / pic.second) < 0.6 / std::min(pic.first, pic.second) * 2);  // one scale
                CHECK(std::fabs(r.x * 2 + r.w - w) <= 1 && std::fabs(r.y * 2 + r.h - h) <= 1);                      // in the middle
                if (k == 0.0) CHECK(r.x <= 0 && r.y <= 0 && r.x + r.w >= w && r.y + r.h >= h && (r.w == w || r.h == h));
                if (k == 1.0) CHECK(r.x >= 0 && r.y >= 0 && r.w <= w && r.h <= h && (r.w == w || r.h == h));
            }
        }
    FitChoice f;
    f.mode(Mode::Video);
    CHECK(f.now() == Fit::Fill);
    f.mode(Mode::Raw);
    CHECK(f.now() == Fit::Whole);
    f.toggle();
    f.mode(Mode::Raw);  // said every frame
    CHECK(f.now() == Fit::Fill);
    f.mode(Mode::Video);
    CHECK(f.now() == Fit::Fill);
    f.toggle();
    f.mode(Mode::Raw);
    CHECK(f.now() == Fit::Whole);
    f.toggle();
    f.mode(Mode::Video);
    CHECK(f.now() == Fit::Whole);  // what the person had before Raw
    f.toggle();
    f.mode(Mode::Raw);
    CHECK(f.now() == Fit::Whole);  // the choice made in Raw ended with it
}
static void dotIsALoop()  // R-CAM-6
{
    CHECK(blink(0) == 1.0 && std::fabs(blink(1200) - 1.0) < 1e-9 && std::fabs(blink(600) - 0.25) < 1e-9);
    double most = 0;
    for (double ms = 0; ms < 2400; ms += 8) most = std::max(most, std::fabs(blink(ms + 8) - blink(ms)));
    CHECK(most < 0.06);
}

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    gDumps = argv[1];
    live();
    modes();
    startedBySomebodyElse();
    settings();
    sizeTakesWhatNoLongerFits();
    lockedWhileRecording();
    look();
    monitor();
    words();
    noSound();
    gallery();
    jobs();
    actions();
    comesAndGoes();
    clockWakesNobody();
    everythingHasItsPlace();
    playersPlace();
    plays();
    tapHides();
    wordsGiveWay();
    fillOrWhole();
    dotIsALoop();
    std::printf("%d checks, %d failed\n", gChecks, gFailed);
    return gFailed ? 1 : 0;
}
