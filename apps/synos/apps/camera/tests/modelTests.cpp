/*
 *  synos.camera — the model against lines the real synos-video wrote (tests/dumps: its test pattern, 640x360, with the
 *  computer's own device names replaced), with no window and no socket: the test is the service.
 *
 *    synos_camera_model_tests <dumps dir>
 */
#include "../model/CameraModel.h"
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
    CHECK_EQ(l.stats[0].value, "25");
    CHECK_EQ(l.stats[2].value, "8.8 MB/s");
    CHECK(l.stats[3].value.find("min") != std::string::npos);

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
    for (const char *id : {"source", "size", "rate", "audio", "disktest"}) CHECK(!b.row(Tab::Settings, id).enabled);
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
    Bench b("state-takes.txt");
    b.now += 5000;
    b.m.tick(b.now);
    bool asked = false;
    for (const feed::Ask &a : b.m.take()) asked = asked || a.line == "get timecode";
    CHECK(asked);
    const unsigned page = b.m.revision(), ticks = b.m.ticks();
    b.m.reply("video", "get timecode", ok({"timecode=11:22:33:04"}));
    CHECK(b.m.revision() == page && b.m.ticks() == ticks + 1);
    CHECK_EQ(b.m.live().clock, "11:22:33:04");
    b.m.front(CameraModel::Front::Nothing);
    CameraModel idle;
    b.settle();
    b.now += 60000;
    b.m.tick(b.now);
    CHECK(b.m.take().empty());  // behind another app nothing is asked for
    b.m.front(CameraModel::Front::Gallery);
    b.m.tick(b.now += 1);
    const auto list = b.m.take();
    CHECK(list.size() == 1 && list[0].line == "state --full");  // a held job has no event
    // The same state again is no change of the page; another one is (R-CAM-16).
    std::vector<std::string> again = dump("state-takes.txt");
    for (std::string &l : again) if (l.compare(0, 9, "timecode=") == 0) l = "timecode=1";
    b.m.reply("video", "state --full", ok(again));
    CHECK(b.m.revision() == page);
    b.m.reply("video", "state --full", ok(dump("state-held.txt")));
    CHECK(b.m.revision() == page + 1 && b.m.jobsHeld());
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
    std::printf("%d checks, %d failed\n", gChecks, gFailed);
    return gFailed ? 1 : 0;
}
