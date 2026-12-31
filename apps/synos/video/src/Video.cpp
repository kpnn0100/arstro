#include "Video.h"
#include "Gpio.h"
#include "Png.h"
#include "svc/Paths.h"
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <set>
#include <sys/statvfs.h>
#include <unistd.h>

namespace arstro
{
namespace video
{
    using namespace svc;
    static constexpr double kStartGb = 3, kStopGb = 1.5, kDiskMargin = 1.15;
    static constexpr uint64_t kMs = 1000000ull;

    static std::string envOr(const char *k, const std::string &other) { const char *v = std::getenv(k); return v && *v ? v : other; }
    static std::string home() { return envOr("HOME", "/tmp"); }
    static std::string csvOf(const std::vector<std::string> &v) { std::string o; for (const auto &s : v) o += (o.empty() ? "" : ",") + s; return o; }
    static double rounded(double v, int places = 2) { const double k = std::pow(10, places); return std::round(v * k) / k; }
    static std::string dirName(const std::string &p) { const size_t at = p.rfind('/'); return at == std::string::npos ? "." : at == 0 ? "/" : p.substr(0, at); }
    static double freeGbOf(std::string dir)
    {
        struct statvfs s{};
        while (::statvfs(dir.c_str(), &s) != 0 && dir.size() > 1) dir = dirName(dir);  // the folder may not be made yet
        return (double)s.f_bavail * (double)s.f_frsize / 1e9;
    }
    static std::string stamp(double wall, const char *format)
    {
        const std::time_t t = (std::time_t)wall;
        std::tm tm{};
        char b[64];
        std::strftime(b, sizeof b, format, ::localtime_r(&t, &tm));
        return b;
    }

    Video::Video(Service &s, const Options &o, Hooks h)
        : svc(s), mOptions(o), mHooks(std::move(h)), mPreview(std::make_shared<Preview>()), mJobs(s, [this](Job &j, const std::string &what) { jobChanged(j, what); })
    {
        if (!mHooks.freeGb) mHooks.freeGb = freeGbOf;
        mJobs.retryMs = mHooks.retryMs;
        mSources = {patternInfo()};
        mStateDir = o.root.empty() ? envOr("XDG_STATE_HOME", home() + "/.local/state") + "/synos/video" : o.root + "/state/synos/video";
        mLutDir = dirName(o.root.empty() ? settingsPath("video") : settingsPath("video", o.root)) + "/luts";
        declareSettings();
        declareModel();
        declareCommands();
        s.onSet([this](const Args &c, std::string &e) { return change(c, e); });
        s.onStart([this](std::string &e) { return start(e); });
        s.onStop([this] { stop(); });
    }
    Video::~Video() { stop(); }

    // ── the tables ───────────────────────────────────────────────────────────────────────────
    void Video::declareSettings()
    {
        std::vector<std::string> pix = pixNames();
        pix.insert(pix.begin(), "auto");
        svc.setting(text("source").def("test").help("A source id from the list `sources`. The service never picks a camera by itself."));
        svc.setting(choice("pixels", pix).def("auto").help("Pixel format of the source."));
        svc.setting(text("size").def("auto").help("WIDTHxHEIGHT, or auto."));
        svc.setting(text("rate").def("auto").help("Frames per second, e.g. 25 or 59.94, or auto."));
        svc.setting(choice("mode", {"video", "raw"}).def("video").help("What `record start` makes."));
        svc.setting(choice("lossless", {"off", "magicyuv", "ffv1"}).def("magicyuv").help("The lossless copy of a raw take."));
        svc.setting(choice("lossless_when", {"during", "after"}).def("during").help("Made while the take is recorded, or after it."));
        svc.setting(boolean("raw_remove").def(true).help("Remove the raw once its lossless copy was compared with it and is identical."));
        svc.setting(choice("codec", {"auto", "h264", "h265"}).def("auto").help("For mode=video. auto: H.265 on a hardware coder, H.264 on the processor."));
        svc.setting(choice("coder", {"auto", "rockchip", "software"}).def("auto").help("Which coder; see the list `coders`."));
        svc.setting(number("bitrate").unit("Mbit/s").range(1, 400).def(40).help("For mode=video."));
        svc.setting(choice("container", {"mov", "mkv", "mp4"}).def("mov").help("For mode=video. mov and mkv keep the sound as PCM, mp4 as AAC."));
        svc.setting(text("audio").def("off").help("off, test, alsa:<pcm> or pulse:<source>; see the list `audio_sources`."));
        svc.setting(text("storage").def("").help("Folder of the takes; empty means ~/Videos/synos."));
        svc.setting(integer("preview_width").unit("px").range(160, kPreviewMaxWidth).def(960).help("Width of the shared preview; never more than the source's."));
        svc.setting(number("preview_fps").range(1, 60).def(30).help("At most this many preview frames a second."));
        svc.setting(boolean("play_sound").def(true).help("Play the sound of a take with its picture, on the sound server's default output."));
        svc.setting(choice("overlay", {"off", "false_color", "zebra", "peaking"}).def("off").help("Drawn into the shared preview only."));
        svc.setting(number("zebra_level").unit("%").range(1, 100).def(95));
        svc.setting(text("lut").def("none").help("none, slog3, vlog, hlg (approximations) or cube:<name>; see the list `luts`."));
        svc.setting(number("exposure").unit("stops").range(-4, 4).def(0));
        svc.setting(number("contrast").range(0, 2).def(1));
        svc.setting(number("saturation").range(0, 2).def(1));
        svc.setting(number("temperature").range(-100, 100).def(0).help("Positive is warmer."));
        svc.setting(number("tint").range(-100, 100).def(0).help("Positive is more magenta."));
        svc.setting(boolean("look_burn").def(false).help("Put the look into photos and coded files too. A raw take and its lossless copy never change."));
        svc.setting(choice("timecode_mode", {"time_of_day", "free_run"}).def("time_of_day"));
        svc.setting(text("scene").def("").help("Slate: up to 16 letters, digits or -."));
        svc.setting(text("shot").def("").help("Slate: up to 16 letters, digits or -."));
        svc.setting(integer("take_number").range(1, 999).def(1).help("Slate: the number of the next take."));
        svc.setting(boolean("slate_auto").def(true).help("Count take_number up after each take."));
        svc.setting(text("gpio_button").def("").help("Record button, gpiochipN:LINE, or empty."));
        svc.setting(text("gpio_tally").def("").help("Tally lamp, gpiochipN:LINE, or empty."));
    }

    void Video::declareModel()
    {
        svc.field(boolean("available").help("The chosen source can be used."), [this] { return mReason.empty(); });
        svc.field(text("reason").help("Why not."), [this] { return mReason; });
        svc.field(boolean("recording"), [this] { return mRec && !mRec->stopped; });
        svc.field(boolean("finishing").help("A take was stopped and is still being written."), [this] { return mRec && mRec->stopped; });
        svc.field(text("take").help("The take being recorded or finished."), [this] { return mRec ? mRec->take->name : std::string(); });
        svc.field(choice("tally", {"off", "recording", "finishing"}), [this] { return tally(); });
        svc.field(integer("width").unit("px"), [this] { return mChosen.width; });
        svc.field(integer("height").unit("px"), [this] { return mChosen.height; });
        svc.field(number("fps"), [this] { return rounded((double)mChosen.fpsN / mChosen.fpsD, 3); });
        svc.field(text("format").help("The pixel format in use."), [this] { return std::string(pixName(mChosen.pix)); });
        svc.field(boolean("capturing").help("The source is open; it closes 5 s after its last user."), [this] { return mCapture != nullptr; });
        svc.field(boolean("signal").help("Frames are coming."), [this] { return mSignal; });
        svc.field(text("preview_path").help("The shared page of include/synosvideo/Preview.h."), [this] { return mPreviewPath; });
        svc.field(text("frames_path").help("Where `frame` puts a bare name."), [this] { return mFramesDir; });
        svc.field(number("data_rate_mb").unit("MB/s").help("What a recording in the chosen mode writes."), [this] { return rounded(dataRate(), 1); });
        svc.field(number("disk_speed_mb").unit("MB/s").help("From `disk test`; 0 = not measured."), [this] { return rounded(mDiskTested == mTakesDir ? mDiskSpeed : 0, 0); });
        svc.field(text("takes_path"), [this] { return mTakesDir; });
        svc.field(boolean("jobs_held"), [this] { return mJobs.held(); });
        svc.field(text("audio_reason").help("Why the chosen sound source gives nothing."), [this] { return mAudioReason; });
        svc.field(text("gpio_reason").help("Why there is no record button or tally lamp."), [this] { return mGpioReason; });
        svc.field(number("elapsed_s").unit("s").transient(), [this] { return mRec && mRec->begun ? rounded((double)mRec->recorder->position() * mChosen.fpsD / mChosen.fpsN, 1) : 0.0; });
        svc.field(integer("frames").transient().help("Written to the take."), [this] { return mRec ? mRec->recorder->written() : (uint64_t)0; });
        svc.field(integer("drops").transient().help("Frames of the take the disk or the coder was too slow for."), [this] { return mRec ? mRec->recorder->drops() : (uint64_t)0; });
        svc.field(integer("lost").transient().help("Frames the source itself lost since the capture started."), [this] { return mCapture ? mCapture->lost() : (uint64_t)0; });
        svc.field(number("buffer_percent").unit("%").transient().help("Fill of the write buffer."), [this] { return mRec ? rounded(mRec->recorder->fill() * 100, 0) : 0.0; });
        svc.field(number("disk_free_gb").unit("GB").transient(), [this] { return rounded(freeGb(), 1); });
        svc.field(number("time_left_s").unit("s").transient().help("Recording time until the disk guard stops it."), [this] { return std::floor(std::max(0.0, freeGb() - kStopGb) * 1000 / std::max(0.1, dataRate())); });
        svc.field(text("timecode").transient(), [this] { return timecodeAt(monotonicNs(), wallSeconds(), mChosen.fpsN, mChosen.fpsD).label(); });
        svc.field(number("audio_left").unit("dBFS").transient(), [this] { return rounded((double)mPeak[0], 1); });
        svc.field(number("audio_right").unit("dBFS").transient(), [this] { return rounded((double)mPeak[1], 1); });

        svc.field(choice("play_state", {"off", "loading", "playing", "paused", "ended"}).help("off: the preview shows the source. Else it shows a take."), [this] { return playState(); });
        svc.field(text("play_take"), [this] { return mPlayTake; });
        svc.field(text("play_variant").help("Which file of the take."), [this] { return mPlayer ? mPlayer->plan().kind : std::string(); });
        svc.field(integer("play_frames").help("Pictures in it; the last one has the number play_frames - 1."), [this] { return mPlayer ? mPlayer->frames() : (uint64_t)0; });
        svc.field(number("play_fps"), [this] { return mPlayer ? rounded(mPlayer->plan().fps(), 3) : 0.0; });
        svc.field(text("play_note").help("When it does not play as it was recorded: every n-th picture only, slower, no sound; and why."), [this] { return playNote(); });
        svc.field(integer("play_frame").transient().help("The picture on show, from 0."), [this] { return mPlayer ? mPlayer->frame() : (int64_t)0; });
        svc.field(number("play_position_s").unit("s").transient(), [this] { return mPlayer ? rounded((double)mPlayer->frame() / mPlayer->plan().fps(), 3) : 0.0; });

        svc.list("sources", {text("id"), text("name"), choice("kind", {"pattern", "camera", "hdmi"}), boolean("available"), text("reason"), text("pixels"), text("sizes"), text("rates"), text("microphone"), text("unusable")},
                 "What can be captured. `source show` gives the legal combinations.", [this] {
                     std::vector<Pairs> rows;
                     for (const SourceInfo &s : mSources)
                     {
                         std::vector<std::string> px, sz, rt;
                         const auto once = [](std::vector<std::string> &v, const std::string &t) { if (std::find(v.begin(), v.end(), t) == v.end()) v.push_back(t); };
                         for (const Mode &m : s.modes)
                         {
                             once(px, pixName(m.pix));
                             once(sz, std::to_string(m.width) + "x" + std::to_string(m.height));
                             for (const auto &r : m.rates) once(rt, rateText(r.first, r.second));
                         }
                         rows.push_back({{"id", s.id}, {"name", s.name}, {"kind", s.kind}, {"available", s.reason.empty()}, {"reason", s.reason}, {"pixels", csvOf(px)}, {"sizes", csvOf(sz)}, {"rates", csvOf(rt)}, {"microphone", s.microphone}, {"unusable", csvOf(s.unusable)}});
                     }
                     return rows;
                 });
        svc.list("audio_sources", {text("id"), text("name")}, "Values for the key `audio`.", [this] {
            std::vector<Pairs> rows;
            for (const auto &a : mAudioSources) rows.push_back({{"id", a.id}, {"name", a.name}});
            return rows;
        });
        svc.list("coders", {text("name"), choice("codec", {"h264", "h265", "magicyuv", "ffv1"}), choice("engine", {"software", "rockchip"}), boolean("available"), text("reason"), text("note")},
                 "What this machine can code with, and why not.", [this] {
                     std::vector<Pairs> rows;
                     for (const CoderRow &c : mCoders.rows) rows.push_back({{"name", c.name}, {"codec", c.codec}, {"engine", c.engine}, {"available", c.available}, {"reason", c.reason}, {"note", c.note}});
                     return rows;
                 });
        svc.list("luts", {text("id"), text("name"), boolean("builtin")}, "Values for the key `lut`.", [this] {
            std::vector<Pairs> rows;
            for (const std::string &b : builtinLuts()) rows.push_back({{"id", b}, {"name", builtinLutName(b)}, {"builtin", true}});
            std::error_code e;
            std::set<std::string> files;
            for (const auto &f : std::filesystem::directory_iterator(mLutDir, e)) if (f.path().extension() == ".cube") files.insert(f.path().stem().string());
            for (const std::string &f : files) rows.push_back({{"id", "cube:" + f}, {"name", f}, {"builtin", false}});
            return rows;
        });
        svc.list("takes", {text("name"), choice("kind", {"video", "raw", "photo"}), choice("state", {"recording", "done", "recovered"}), text("created"), number("duration_s").unit("s"), integer("frames"),
                           integer("width"), integer("height"), number("fps"), text("timecode"), text("variants"), number("mb").unit("MB"), boolean("checked"), boolean("good"),
                           text("scene"), text("shot"), integer("number"), integer("markers"), integer("drops"), text("note"), text("thumb")},
                 "The takes, oldest first. variants: raw, magicyuv, ffv1, h264, h265, photo, h264_share, ...; checked: a lossless copy was compared with the raw.", [this] {
                     std::vector<Pairs> rows;
                     for (const auto &t : mLibrary.takes())
                     {
                         std::vector<std::string> kinds;
                         bool checked = false;
                         for (const Variant &v : t->variants) { kinds.push_back(v.kind); checked = checked || v.checked == "yes"; }
                         const std::string thumb = t->dir + "/thumb.png";
                         rows.push_back({{"name", t->name}, {"kind", t->kind}, {"state", t->state}, {"created", t->created}, {"duration_s", rounded(t->seconds())}, {"frames", t->frames},
                                         {"width", t->width}, {"height", t->height}, {"fps", rounded((double)t->fpsN / t->fpsD, 3)}, {"timecode", t->hasTimecode ? t->timecode.label() : ""}, {"variants", csvOf(kinds)},
                                         {"mb", rounded((double)t->bytes() / 1e6)}, {"checked", checked}, {"good", t->good}, {"scene", t->scene}, {"shot", t->shot}, {"number", t->number},
                                         {"markers", t->markers.size()}, {"drops", t->drops}, {"note", t->note}, {"thumb", ::access(thumb.c_str(), F_OK) == 0 ? thumb : ""}});
                     }
                     return rows;
                 });
        svc.list("jobs", {integer("id"), choice("op", {"copy", "check", "convert", "export", "repair"}), text("take"), text("target"),
                          choice("state", {"queued", "running", "checking", "retrying", "done", "failed", "cancelled"}), integer("attempt"), text("error"), text("note"),
                          number("progress").transient().help("0..1"), number("fps").transient(), integer("frames").transient(), integer("total").transient()},
                 "Copies, checks and conversions. checking: the copy is made and is being compared.", [this] {
                     std::vector<Pairs> rows;
                     for (const auto &j : mJobs.all())
                         rows.push_back({{"id", j->id}, {"op", j->op}, {"take", j->take}, {"target", j->target}, {"state", j->state}, {"attempt", j->attempt}, {"error", j->error}, {"note", j->note},
                                         {"progress", j->state == "done" ? 1.0 : j->total ? rounded(std::min(1.0, (double)j->frames / (double)j->total), 3) : 0.0}, {"fps", rounded(j->fps, 1)}, {"frames", j->frames}, {"total", j->total}});
                     return rows;
                 });

        const Field take = text("take"), job = integer("job"), error = text("error");
        svc.event("sources.changed", {integer("count")}, "A device came or went, the signal on an HDMI input did, or `sources scan` ran.");
        svc.event("capture.started", {text("source"), integer("width"), integer("height"), number("fps"), text("format")}, "The source was opened.");
        svc.event("capture.stopped", {text("reason")}, "The source was closed; reason is empty when nobody needed it.");
        svc.event("signal", {boolean("present")}, "Frames began to come, or stopped coming.");
        svc.event("recording.started", {take, choice("mode", {"video", "raw"}), text("source"), text("timecode")}, "The first frame is there.");
        svc.event("recording.stopped", {take, text("reason"), integer("drops")}, "No more frames are taken; the rest is still being written. reason: user, disk, or what went wrong.");
        svc.event("recording.failed", {take, error}, "The recording ended by a fault. A take.saved follows when something was kept.");
        svc.event("take.saved", {take, choice("kind", {"video", "raw", "photo"}), integer("frames"), number("mb").unit("MB")}, "A take is complete on the disk.");
        svc.event("take.changed", {take}, "Its note, slate, markers or variants changed.");
        svc.event("take.removed", {take}, "");
        svc.event("take.renamed", {take, text("to")}, "");
        svc.event("take.repaired", {take, integer("frames")}, "A take that was cut off is whole again.");
        svc.event("variant.removed", {take, text("variant"), text("why")}, "One file of a take is gone; why: checked (the raw after its copy passed) or user.");
        svc.event("marker.added", {take, text("timecode"), text("label")}, "");
        svc.event("play.changed", {take, text("variant"), choice("state", {"loading", "playing", "paused", "ended"}), text("note")}, "A take began to play, was paused, went on or came to its end.");
        svc.event("play.stopped", {take, text("reason")}, "The preview shows the source again. reason: user, record, photo, removed, renamed, unwatched, or what went wrong.");
        svc.event("job.started", {job, take, text("op"), text("target"), integer("attempt")}, "");
        svc.event("job.progress", {job, take, choice("phase", {"copy", "check"}), number("progress"), number("fps")}, "At most once a second for each job.");
        svc.event("job.copied", {job, take, text("target"), number("mb").unit("MB")}, "The file is written; a lossless copy is compared next.");
        svc.event("job.verified", {job, take, text("target"), boolean("ok"), text("detail")}, "The copy was compared with the raw.");
        svc.event("job.retry", {job, take, integer("attempt"), number("after").unit("s"), error}, "It failed and runs again.");
        svc.event("job.failed", {job, take, error}, "It failed for good. The raw is kept.");
        svc.event("job.done", {job, take, text("op"), text("target")}, "");
        svc.event("job.cancelled", {job, take}, "");
        svc.event("frame.saved", {text("path"), integer("width"), integer("height"), integer("frame")}, "`frame` wrote its file.");
        svc.event("frame.failed", {text("path"), error}, "");
        svc.event("photo.failed", {error}, "");
        svc.event("disk.tested", {number("mb_per_s").unit("MB/s"), text("path")}, "");
    }

    std::shared_ptr<Take> Video::takeOf(const Args &a, Reply &r) const
    {
        const auto t = mLibrary.find(a.text("name"));
        if (!t) r.fail("name: there is no take '" + a.text("name") + "'");
        return t;
    }
    bool Video::takeBusy(const std::string &n) const { return (mRec && mRec->take->name == n) || mJobs.busy(n); }

    void Video::declareCommands()
    {
        const Field name = text("name").help("A take's name.");
        svc.command("source", {text("id")}, "Choose a source and let the service choose its format.", [this](const Args &a, Reply &r) {
            std::string e;
            if (!svc.set({{"source", a.text("id")}, {"pixels", "auto"}, {"size", "auto"}, {"rate", "auto"}}, e)) r.fail(e);
        });
        svc.query("source show", {text("id").optional()}, "The legal combinations of a source, one line each.", [this](const Args &a, Reply &r) {
            const SourceInfo *s = source(a.has("id") ? a.text("id") : svc.text("source"));
            if (!s) { r.fail("id: there is no source '" + a.text("id") + "'"); return; }
            for (const Mode &m : s->modes)
            {
                std::vector<std::string> rates;
                for (const auto &x : m.rates) rates.push_back(rateText(x.first, x.second));
                r.record("mode", {{"pixels", pixName(m.pix)}, {"size", std::to_string(m.width) + "x" + std::to_string(m.height)}, {"rates", csvOf(rates)}});
            }
        });
        svc.command("sources scan", {}, "Look for devices again.", [this](const Args &, Reply &) { scan(); });
        svc.command("format", {text("pixels").key().optional(), text("size").key().optional(), text("rate").key().optional()}, "Set part of the format; what is left out becomes auto.", [this](const Args &a, Reply &r) {
            std::string e;
            const auto v = [&](const char *k) { return a.has(k) ? a.text(k) : std::string("auto"); };
            if (!svc.set({{"pixels", v("pixels")}, {"size", v("size")}, {"rate", v("rate")}}, e)) r.fail(e);
        });

        svc.command("record start", {choice("mode", {"video", "raw"}).key().optional().help("Default: the key `mode`."), flag("force").help("Also when the disk test says the disk is too slow.")},
                    "Start a take.", [this](const Args &a, Reply &r) { recordStart(a.has("mode") ? a.text("mode") : svc.text("mode"), a.flag("force"), r); });
        svc.command("record stop", {}, "End the take. `take.saved` comes when it is written.", [this](const Args &, Reply &r) {
            if (!mRec || mRec->stopped) { r.fail("nothing is being recorded"); return; }
            recordStop("user");
        });
        svc.command("photo", {}, "Make a take of the next frame: a PNG and the raw frame. `take.saved` comes when it is written.", [this](const Args &, Reply &r) { photo(r); });
        svc.command("marker add", {text("label").optional()}, "Mark this moment of the running take.", [this](const Args &a, Reply &r) {
            if (!mRec || mRec->stopped || !mRec->begun) { r.fail("nothing is being recorded"); return; }
            Take &t = *mRec->take;
            t.markers.push_back({mRec->recorder->position(), a.text("label")});
            saveTake(t);
            const std::string tc = t.timecode.plus(t.markers.back().frame).label();
            r.record("marker", {{"timecode", tc}, {"frame", t.markers.back().frame}});
            svc.emit("marker.added", {{"take", t.name}, {"timecode", tc}, {"label", a.text("label")}});
        });
        svc.command("slate", {text("scene").key().optional(), text("shot").key().optional(), integer("take").key().range(1, 999).optional(), boolean("auto").key().optional()},
                    "Name the next takes, e.g. S12A_SH3_T04_...; scene= shot= empty turns it off.", [this](const Args &a, Reply &r) {
            Pairs p;
            if (a.has("scene")) p.push_back({"scene", a.text("scene")});
            if (a.has("shot")) p.push_back({"shot", a.text("shot")});
            if (a.has("take")) p.push_back({"take_number", a.text("take")});
            if (a.has("auto")) p.push_back({"slate_auto", a.text("auto")});
            std::string e;
            if (!p.empty() && !svc.set(p, e)) { r.fail(e); return; }
            r.line("next=" + takeName());
        });
        svc.command("timecode set", {text("start")}, "Run free from this timecode, from now on; HH:MM:SS:FF at the current rate.", [this](const Args &a, Reply &r) {
            Timecode t;
            std::string e;
            if (!Timecode::parse(a.text("start"), mChosen.fpsN, mChosen.fpsD, t, e)) { r.fail("start: " + e); return; }
            if (!svc.set({{"timecode_mode", "free_run"}}, e)) { r.fail(e); return; }
            mFreeRunLabel = a.text("start");
            mFreeRunNs = monotonicNs();
        });

        svc.command("preview start", {integer("seconds").key().range(1, 3600).def(5)}, "Keep the preview running for this long. An app that reads the shared page does not need it: the page itself says somebody looks.",
                    [this](const Args &a, Reply &) { need((int)a.integer("seconds") * 1000); ensureCapture(); });
        svc.command("preview stop", {}, "Give up what `preview start` asked for. A viewer of the shared page still counts.", [this](const Args &, Reply &) { mNeedUntil = 0; });
        // a query, so an agent that may only look can use it: it changes no setting, and frameOut() lets it write nowhere else
        svc.query("frame", {text("out").help("A .png file under the runtime folder, or a bare name for `frames_path`."), text("source").key().optional().help("Take it from this source; the chosen one does not change.")},
                  "Write the current preview picture, look included, as a PNG. With `waiting=true` the source was not running: `frame.saved` follows.", [this](const Args &a, Reply &r) { frameOut(a.text("out"), a.has("source") ? a.text("source") : svc.text("source"), r); });
        svc.query("analyze", {flag("waveform").help("Also 32 columns of lowest:mean:highest level.")}, "Exposure, focus and sound of the current picture, measured before the look; levels in % of the range.", [this](const Args &a, Reply &r) {
            if ((!live() && !mPlayer) || !mPreview->latest()) { r.fail("there is no picture; send 'preview start' first"); return; }
            analyzeOut(r);
            if (!a.flag("waveform")) return;
            const auto p = mPreview->latest();
            std::string cols;
            for (int c = 0; c < 32; ++c)
            {
                int lo = 255, hi = 0; uint64_t sum = 0, count = 0;
                for (int x = c * p->width / 32; x < (c + 1) * p->width / 32; x += 2)
                    for (int y = 0; y < p->height; y += 2)
                    {
                        const uint8_t *q = p->at(x, y);
                        const int l = (54 * q[2] + 183 * q[1] + 19 * q[0]) >> 8;
                        lo = std::min(lo, l); hi = std::max(hi, l); sum += (uint64_t)l; ++count;
                    }
                const auto pct = [](double v) { return std::to_string((int)std::lround(v * 100 / 255)); };
                cols += (c ? "," : "") + pct(lo) + ":" + pct(count ? (double)sum / (double)count : 0) + ":" + pct(hi);
            }
            r.record("waveform", {{"columns", cols}});
        });
        svc.command("lut add", {text("path").help("Absolute, a .cube file."), text("name").optional()}, "Copy a 3D LUT into the library.", [this](const Args &a, Reply &r) {
            std::string data, e, n = a.has("name") ? a.text("name") : std::filesystem::path(a.text("path")).stem().string();
            Cube c;
            if (!goodTakeName(n)) { r.fail("name: '" + n + "' is not a name of letters, digits, space . _ -"); return; }
            if (a.text("path")[0] != '/') { r.fail("path: it must be absolute"); return; }
            if (fileBytes(a.text("path")) > (64u << 20)) { r.fail("path: too large for a .cube file"); return; }
            if (!readFile(a.text("path"), data)) { r.fail("path: cannot read " + a.text("path")); return; }
            if (!parseCube(data, c, e)) { r.fail("path: " + e); return; }
            if (!makeDirs(mLutDir, e) || !writeFileAtomic(mLutDir + "/" + n + ".cube", data, e)) { r.fail(e); return; }
            r.line("id=" + quoteValue("cube:" + n));
        });
        svc.command("lut remove", {text("name")}, "", [this](const Args &a, Reply &r) {
            if (svc.text("lut") == "cube:" + a.text("name")) { r.fail("name: '" + a.text("name") + "' is in use; 'set lut=none' first"); return; }
            if (!goodTakeName(a.text("name")) || ::unlink((mLutDir + "/" + a.text("name") + ".cube").c_str()) != 0) r.fail("name: there is no LUT '" + a.text("name") + "'");
        });

        svc.query("take show", {name}, "Everything about a take: its files, markers and look.", [this](const Args &a, Reply &r) { if (const auto t = takeOf(a, r)) showTake(*t, r); });
        svc.command("take remove", {name, text("variant").key().optional().help("Only this file."), flag("force").help("Also a raw that has no checked copy.")}, "Remove a take, or one of its files, from the disk.", [this](const Args &a, Reply &r) {
            const auto t = takeOf(a, r);
            if (!t) return;
            if (takeBusy(t->name)) { r.fail("take '" + t->name + "' is being recorded or a job works on it"); return; }
            std::string e;
            if (mPlayer && mPlayTake == t->name && (!a.has("variant") || a.text("variant") == mPlayer->plan().kind)) playStop("removed");
            if (!a.has("variant"))
            {
                const std::string n = t->name;
                if (!mLibrary.remove(n, e)) { r.fail(e); return; }
                svc.emit("take.removed", {{"take", n}});
                return;
            }
            const std::string k = a.text("variant");
            if (!t->variant(k)) { r.fail("variant: take '" + t->name + "' has no '" + k + "'"); return; }
            if (t->variants.size() == 1) { r.fail("variant: '" + k + "' is all the take has; remove the take instead"); return; }
            const bool safe = std::any_of(t->variants.begin(), t->variants.end(), [](const Variant &v) { return v.checked == "yes"; });
            if (k == "raw" && !safe && !a.flag("force")) { r.fail("variant: the raw has no checked lossless copy; add --force to remove it all the same"); return; }
            removeVariant(*t, k, "user");
        });
        svc.command("take rename", {name, text("to")}, "", [this](const Args &a, Reply &r) {
            const auto t = takeOf(a, r);
            if (!t) return;
            const std::string was = t->name, to = a.text("to");
            if (!goodTakeName(to)) { r.fail("to: '" + to + "' is not a name of letters, digits, space . _ -"); return; }
            if (takeBusy(was)) { r.fail("take '" + was + "' is being recorded or a job works on it"); return; }
            std::string e;
            if (mPlayer && mPlayTake == was) playStop("renamed");
            if (!mLibrary.rename(*t, to, e)) { r.fail("to: " + e); return; }
            mJobs.renameTake(was, to);
            svc.emit("take.renamed", {{"take", was}, {"to", to}});
        });
        svc.command("take note", {name, text("text").key().optional(), boolean("good").key().optional(), text("scene").key().optional(), text("shot").key().optional(), integer("number").key().range(0, 999).optional()},
                    "Correct a take's note, good mark or slate.", [this](const Args &a, Reply &r) {
            const auto t = takeOf(a, r);
            if (!t) return;
            if (a.has("text")) t->note = a.text("text");
            if (a.has("good")) t->good = a.flag("good");
            if (a.has("scene")) t->scene = a.text("scene");
            if (a.has("shot")) t->shot = a.text("shot");
            if (a.has("number")) t->number = (int)a.integer("number");
            saveTake(*t);
            svc.emit("take.changed", {{"take", t->name}});
        });
        svc.command("take check", {name, flag("remove-raw").help("Remove the raw when they are identical.")}, "Compare a take's lossless copy with its raw again.", [this](const Args &a, Reply &r) {
            const auto t = takeOf(a, r);
            if (!t) return;
            const Variant *copy = t->variant("magicyuv") ? t->variant("magicyuv") : t->variant("ffv1");
            if (!t->variant("raw") || !copy) { r.fail("take '" + t->name + "' does not have both a raw and a lossless copy"); return; }
            if (takeBusy(t->name)) { r.fail("take '" + t->name + "' is being recorded or a job works on it"); return; }
            Job j;
            j.op = "check"; j.take = t->name; j.target = copy->kind;
            j.args = {{"src", t->file(*t->variant("raw"))}, {"copy", t->file(*copy)}, {"remove", a.flag("remove-raw") ? "true" : "false"}};
            r.line("job=" + std::to_string(mJobs.add(j).id));
        });
        svc.command("take convert", {name, choice("to", {"magicyuv", "ffv1", "h264", "h265"}).key(), integer("height").key().unit("px").range(64, 4320).optional().help("Scale down to this many rows."), number("bitrate").key().unit("Mbit/s").range(0.1, 400).optional().help("Default: constant quality.")},
                    "Make another version of a take, as a job. magicyuv and ffv1 need the raw and are compared with it.", [this](const Args &a, Reply &r) { convert(a, r); });
        svc.command("take export", {name, text("dir").help("An existing folder, absolute."), text("variant").key().optional().help("Default: every file of the take.")}, "Copy a take's files to another folder, as jobs.", [this](const Args &a, Reply &r) { exportTake(a, r); });
        svc.command("takes csv", {text("path").help("Absolute.")}, "Write the list of takes for an editor: one row for each file.", [this](const Args &a, Reply &r) {
            std::string e;
            if (a.text("path")[0] != '/') { r.fail("path: it must be absolute"); return; }
            if (!writeFileAtomic(a.text("path"), mLibrary.csv(), e)) r.fail("path: " + e);
        });

        svc.command("play start", {name, text("variant").key().optional().help("Default: the raw, else the lossless copy, else the coded file."), number("from").key().unit("s").range(0, 864000).def(0), flag("paused").help("Show the picture there and wait.")},
                    "Play a take into the shared preview, with its sound. A photo is shown. The source is closed meanwhile. It stops 5 s after the last viewer went; `preview start` keeps it.", [this](const Args &a, Reply &r) { playStart(a, r); });
        svc.command("play pause", {}, "Hold the picture.", [this](const Args &, Reply &r) { if (Player *p = playing(r)) p->pause(); });
        svc.command("play resume", {}, "Go on; from the start when it had ended.", [this](const Args &, Reply &r) { if (Player *p = playing(r)) p->play(); });
        svc.command("play seek", {number("seconds").unit("s").range(0, 864000)}, "Show the picture at this time and go on as before, playing or paused. Of many in a row only the last one counts.", [this](const Args &a, Reply &r) { if (Player *p = playing(r)) p->seek(std::llround(a.number("seconds") * p->plan().fps())); });
        svc.command("play step", {integer("frames").range(-1000, 1000)}, "Pause and go this many pictures on, or back.", [this](const Args &a, Reply &r) { if (Player *p = playing(r)) { p->pause(); p->seek(std::max<int64_t>(0, p->frame() + a.integer("frames"))); } });
        svc.command("play stop", {}, "Show the source again.", [this](const Args &, Reply &r) { if (playing(r)) playStop("user"); });

        const Field id = integer("id").atLeast(1);
        svc.command("job cancel", {id}, "", [this](const Args &a, Reply &r) { std::string e; if (!mJobs.cancel((int)a.integer("id"), e)) r.fail(e); });
        svc.command("job retry", {id}, "Run a failed or cancelled job again.", [this](const Args &a, Reply &r) {
            std::string e;
            Job *j = mJobs.find((int)a.integer("id"));
            if (j && takeBusy(j->take)) { r.fail("take '" + j->take + "' is being recorded or another job works on it"); return; }
            if (!mJobs.retry((int)a.integer("id"), e)) r.fail(e);
        });
        svc.command("jobs clear", {}, "Forget the finished ones.", [this](const Args &, Reply &) { mJobs.clear(); });
        svc.command("jobs hold", {boolean("on")}, "Freeze every job and start none, for a show; off lets them go on.", [this](const Args &a, Reply &) { mJobs.hold(a.flag("on")); });
        svc.command("disk test", {integer("mb").key().unit("MB").range(16, 4096).def(512)}, "Measure how fast the takes' folder can be written. A raw take the disk cannot keep up with is then refused.", [this](const Args &a, Reply &r) { diskTest((int)a.integer("mb"), r); });
    }

    // ── life ─────────────────────────────────────────────────────────────────────────────────
    bool Video::start(std::string &)
    {
        std::string e;
        mRunning = true;
        if (!makeDirs(mStateDir, e)) svc.fault(e);
        mCoders = detectCoders();
        mAudioSources = listAudio();
        std::string text, why;
        Json d;
        if (readFile(mStateDir + "/disk.json", text) && Json::parse(text, d, why)) { mDiskTested = d["path"].text(); mDiskSpeed = d["mb_per_s"].number(); }

        std::string path = mHooks.previewPath;
        if (path.empty() && !svc.listeningAt().empty()) path = dirName(svc.listeningAt()) + "/video.preview";
        mFramesDir = (path.empty() ? mOptions.root.empty() ? runtimeDir() : mOptions.root + "/run" : dirName(path)) + "/frames";
        if (mPreview->open(path, e)) mPreviewPath = path; else svc.fault(e);
        mPreview->start([this] { if (mTellShown.exchange(false)) svc.post([this] { shown(); }); });

        scan();
        applied();
        mLibrary.load(mTakesDir);
        mJobs.load(mStateDir + "/jobs.json");
        recover();
        svc.every(100, [this] { tick(); });
        return true;
    }
    void Video::stop()
    {
        if (!mRunning) return;
        mRunning = false;
        mPlayer.reset();
        // the take first: it must be whole on the disk whatever happens after
        if (mRec)
        {
            if (!mRec->stopped) recordStop("the service ended");
            if (!mRec->begun) mRec->recorder->begin(nullptr, AudioFormat(), "the service ended before the first frame was written");
            mRec->recorder->join();
            recorded();
        }
        if (mCapture) { mCapture->requestStop(); mCapture->join(); }
        mAudio.stop();
        mCapture.reset();
        mPreview->stop();
        for (auto &t : mTasks) t.wait();
        mTasks.clear();
        mJobs.shutdown();
        if (mButtonFd >= 0) { svc.removeFd(mButtonFd); ::close(mButtonFd); mButtonFd = -1; }
        if (mLampFd >= 0) { setLamp(mLampFd, false); ::close(mLampFd); mLampFd = -1; }
    }
    template <class F> void Video::task(F f) { mTasks.push_back(std::async(std::launch::async, std::move(f))); }

    static LookPlan lookPlan(const std::function<std::string(const std::string &)> &v)
    {
        const auto n = [&](const char *k) { return std::atof(v(k).c_str()); };
        LookPlan p;
        p.lut = v("lut");
        p.exposure = n("exposure"); p.contrast = n("contrast"); p.saturation = n("saturation"); p.temperature = n("temperature"); p.tint = n("tint");
        return p;
    }
    static bool loadCube(const std::string &dir, const std::string &lut, std::shared_ptr<const Cube> &out, std::string &error)
    {
        out.reset();
        if (lut == "none" || !builtinLutName(lut).empty()) return true;
        if (lut.compare(0, 5, "cube:") != 0) { error = "lut: '" + lut + "' is not none, " + csvOf(builtinLuts()) + " or cube:<name>"; return false; }
        const std::string name = lut.substr(5);
        std::string text, why;
        auto c = std::make_shared<Cube>();
        if (!goodTakeName(name) || !readFile(dir + "/" + name + ".cube", text)) { error = "lut: there is no LUT '" + name + "'; add it with 'lut add'"; return false; }
        if (!parseCube(text, *c, why)) { error = "lut: " + name + ": " + why; return false; }
        out = c;
        return true;
    }
    bool Video::buildLook(const std::function<std::string(const std::string &)> &value, std::shared_ptr<const Look> &out, std::string &error) const
    {
        std::shared_ptr<const Cube> cube;
        const LookPlan p = lookPlan(value);
        if (!loadCube(mLutDir, p.lut, cube, error)) return false;
        out = std::make_shared<Look>(p, cube);
        return true;
    }

    bool Video::change(const Args &c, std::string &error)
    {
        const auto v = [&](const std::string &k) { return c.has(k) ? c.text(k) : svc.text(k); };
        const auto any = [&](std::initializer_list<const char *> keys) { return std::any_of(keys.begin(), keys.end(), [&](const char *k) { return c.has(k); }); };
        // rules a file from another day must obey too
        for (const char *k : {"scene", "shot"})
            if (c.has(k))
            {
                const std::string s = c.text(k);
                if (s.size() > 16 || !std::all_of(s.begin(), s.end(), [](char ch) { return isalnum((unsigned char)ch) || ch == '-'; })) { error = std::string(k) + ": '" + s + "' is not up to 16 letters, digits or -"; return false; }
            }
        if (c.has("audio") && !goodAudioName(c.text("audio"), error)) return false;
        if (c.has("storage") && !c.text("storage").empty() && c.text("storage")[0] != '/') { error = "storage: it must be an absolute path"; return false; }
        for (const char *k : {"gpio_button", "gpio_tally"})
        {
            std::string chip; unsigned line;
            if (c.has(k) && !c.text(k).empty() && !goodGpio(c.text(k), chip, line)) { error = std::string(k) + ": '" + c.text(k) + "' is not gpiochipN:LINE"; return false; }
        }
        if (any({"rate"}) && v("rate") != "auto") { int n, d; if (!parseRate(v("rate"), n, d)) { error = "rate: '" + v("rate") + "' is not a frame rate"; return false; } }
        if (!mRunning) return true;  // the settings file: devices are looked at in start()

        if (mRec)
            for (const char *k : {"source", "pixels", "size", "rate", "storage", "audio"})
                if (c.has(k)) { error = std::string(k) + ": not while a take is recorded or finished"; return false; }
        if (any({"source", "pixels", "size", "rate"}))
        {
            const SourceInfo *s = source(v("source"));
            Chosen chosen;
            if (!s)
            {
                std::vector<std::string> ids;
                for (const auto &i : mSources) ids.push_back(i.id);
                error = "source: there is no source '" + v("source") + "', there is " + csvOf(ids);
                return false;
            }
            if (!choose(*s, v("pixels"), v("size"), v("rate"), chosen, error)) return false;
        }
        if (any({"codec", "coder"}) && !(v("codec") == "auto" && v("coder") == "auto") && !mCoders.pick(v("codec"), v("coder"), error)) return false;
        if (c.has("lossless") && v("lossless") != "off")
        {
            const CoderRow *r = mCoders.find(v("lossless"), "software");
            if (r && !r->available) { error = "lossless: " + r->reason; return false; }
        }
        if (any({"look_burn", "coder"}) && v("look_burn") == "true" && v("coder") == "rockchip") { error = "look_burn: the Rockchip coder cannot burn a look in; use coder=software"; return false; }
        if (c.has("storage") && std::any_of(mJobs.all().begin(), mJobs.all().end(), [](const auto &j) { return !j->finished(); })) { error = "storage: not while jobs work in it"; return false; }
        if (any({"lut", "exposure", "contrast", "saturation", "temperature", "tint"}))
        {
            std::shared_ptr<const Look> look;
            if (!buildLook(v, look, error)) return false;
        }
        svc.post([this] { applied(); });
        return true;
    }
    /** Bring everything in line with the settings. Safe to call at any time. */
    void Video::applied()
    {
        if (!mRunning) return;
        std::string e;
        const std::string wanted = svc.text("storage"), dir = !wanted.empty() ? wanted : mOptions.root.empty() ? home() + "/Videos/synos" : mOptions.root + "/takes";
        if (dir != mTakesDir)
        {
            const bool again = !mTakesDir.empty();
            mTakesDir = dir;
            if (again) { mLibrary.load(dir); recover(); }
        }
        const SourceInfo *s = source(svc.text("source"));
        if (!s) mReason = "source '" + svc.text("source") + "' is not there";
        else if (!choose(*s, svc.text("pixels"), svc.text("size"), svc.text("rate"), mChosen, e)) mReason = e;
        else mReason.clear();

        PreviewPlan p;
        p.width = (int)svc.integer("preview_width");
        p.fps = svc.number("preview_fps");
        p.zebra = svc.number("zebra_level");
        const std::string o = svc.text("overlay");
        p.overlay = o == "zebra" ? Overlay::Zebra : o == "peaking" ? Overlay::Peaking : o == "false_color" ? Overlay::FalseColor : Overlay::Off;
        if (!buildLook([this](const std::string &k) { return svc.text(k); }, mLook, e)) { mLook.reset(); svc.fault(e); }
        p.look = mLook;
        if (mPlayer) { p.look = mPlayLook; p.overlay = Overlay::Off; }  // the take as it was seen; the monitor's drawings are the source's
        mPreview->set(p);

        if (mCapture && !mCapture->stopping() && mCaptureKey != captureKey()) mCapture->requestStop();  // it starts again if somebody still wants it
        applyAudio();

        const std::string button = svc.text("gpio_button"), lamp = svc.text("gpio_tally");
        if (mButtonFd >= 0) { svc.removeFd(mButtonFd); ::close(mButtonFd); mButtonFd = -1; }
        if (mLampFd >= 0) { ::close(mLampFd); mLampFd = -1; }
        mGpioReason = button.empty() && lamp.empty() ? "no GPIO line is configured" : "";
        if (!button.empty())
        {
            if (openButton(button, mButtonFd, e))
                svc.addFd(mButtonFd, POLLIN, [this](short) {
                    if (!readPress(mButtonFd)) return;
                    const svc::Result r = svc.run(mRec && !mRec->stopped ? "record stop" : "record start");
                    (void)r;  // a refusal is an event and lastError already
                });
            else mGpioReason = e;
        }
        if (!lamp.empty() && !openLamp(lamp, mLampFd, e)) mGpioReason += (mGpioReason.empty() ? "" : "; ") + e;
        setTally();
    }
    bool Video::live() const
    {
        const uint64_t now = monotonicNs(), last = mCapture ? mCapture->lastFrame() : 0;
        return last && now - std::min(now, last) < 1500 * kMs;
    }
    std::string Video::tally() const { return !mRec ? "off" : mRec->stopped ? "finishing" : "recording"; }
    void Video::setTally() { setLamp(mLampFd, mRec && (!mRec->stopped || (monotonicNs() / (250 * kMs)) % 2)); }

    void Video::tick()
    {
        const uint64_t now = monotonicNs();
        // a viewer of the shared page
        const uint64_t seen = mPreview->viewer();
        if (seen && seen <= now && now - seen < 5000 * kMs) mNeedUntil = std::max(mNeedUntil, seen + 5000 * kMs);
        if (mPlayer && mNeedUntil <= now) playStop("unwatched");
        if (users()) { if (!mCapture && now >= mRetryAt) ensureCapture(); }
        else if (mCapture && !mCapture->stopping()) mCapture->requestStop();

        const bool signal = live();
        if (signal != mSignal) { mSignal = signal; svc.emit("signal", {{"present", signal}}); }
        if (mAudio.running()) { mAudio.takePeak(mPeak); mPreview->soundPeak(mPeak); }

        if (mRec && !mRec->stopped)
        {
            if (freeGb() < kStopGb) recordStop("disk");
            else if (!mRec->begun && now - mRec->startedNs > 6000 * kMs) recordStop(mReason.empty() ? "no picture came" : mReason);
        }
        if (mRec && mRec->stopped) setTally();
        if (!mFrameWaiting.empty() && now > mFrameUntil)
        {
            for (const auto &p : mFrameWaiting) svc.emit("frame.failed", {{"path", p}, {"error", mReason.empty() ? "no picture came" : mReason}});
            mFrameWaiting.clear();
        }
        if (mPhotoTap && now > mPhotoUntil)
        {
            if (mCapture) mCapture->detach(mPhotoTap);
            mPhotoTap.reset();
            svc.emit("photo.failed", {{"error", mReason.empty() ? "no picture came" : mReason}});
        }
        mJobs.setRecording(mRec != nullptr || (mPlayer && mPlayer->state() == PlayState::Playing));  // a conversion would take its time from it
        mJobs.tick();
        mTasks.erase(std::remove_if(mTasks.begin(), mTasks.end(), [](auto &t) { return t.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }), mTasks.end());
        static constexpr int kScanEvery = 20;
        static thread_local int n = 0;
        if (++n % kScanEvery == 0) { if (listV4l2() != mNodes) scan(); else watchHdmi(); }
    }

    // ── sources and capture ──────────────────────────────────────────────────────────────────
    void Video::scan()
    {
        const std::vector<std::string> nodes = listV4l2();
        if (mCapture && svc.text("source") != "test")
        {
            // do not ask a device questions while it streams; keep what is known about it
            const std::string busy = svc.text("source");
            std::vector<SourceInfo> all;
            for (const std::string &id : nodes)
            {
                const SourceInfo *old = source(id);
                SourceInfo i = id == busy && old ? *old : probeV4l2(*mHooks.v4l2, id, "/dev/" + id);
                if (i.kind != "none") all.push_back(std::move(i));
            }
            all.push_back(patternInfo());
            mSources = std::move(all);
        }
        else mSources = scanSources(*mHooks.v4l2);
        mNodes = nodes;
        mAudioSources = listAudio();
        svc.emit("sources.changed", {{"count", mSources.size()}});
        svc.post([this] { applied(); });
    }
    /** An HDMI input keeps its node while its signal comes and goes, so the node list never tells (R-VIDEO-11). */
    void Video::watchHdmi()
    {
        bool changed = false;
        for (SourceInfo &s : mSources)
        {
            if (s.kind != "hdmi" || (mCapture && s.id == svc.text("source"))) continue;  // not while it streams
            SourceInfo fresh = probeV4l2(*mHooks.v4l2, s.id, s.node);
            if (fresh.kind != "hdmi" || (fresh.reason == s.reason && fresh.modes == s.modes)) continue;
            s = std::move(fresh);
            changed = true;
        }
        if (!changed) return;
        svc.emit("sources.changed", {{"count", mSources.size()}});
        svc.post([this] { applied(); });
    }
    const SourceInfo *Video::source(const std::string &id) const
    {
        for (const SourceInfo &s : mSources) if (s.id == id) return &s;
        return nullptr;
    }
    bool Video::users() const { return (mRec && !mRec->stopped) || mPhotoTap || !mFrameWaiting.empty() || (!mPlayer && mNeedUntil > monotonicNs()); }
    void Video::need(int ms) { mNeedUntil = std::max(mNeedUntil, monotonicNs() + (uint64_t)ms * kMs); }
    std::string Video::captureKey() const
    { return svc.text("source") + " " + pixName(mChosen.pix) + " " + std::to_string(mChosen.width) + "x" + std::to_string(mChosen.height) + " " + std::to_string(mChosen.fpsN) + "/" + std::to_string(mChosen.fpsD); }
    /** Now, when the right capture runs; else ensureCapture() does it when it starts one. */
    void Video::attach(const std::shared_ptr<FrameSink> &s) { if (mCapture && !mCapture->stopping() && mCaptureKey == captureKey()) mCapture->attach(s); }

    void Video::ensureCapture()
    {
        if (mCapture || !mRunning || mPlayer) return;
        const SourceInfo *known = source(svc.text("source"));
        if (known && known->kind == "hdmi")  // the signal may be another one than at the last look
        {
            const SourceInfo fresh = probeV4l2(*mHooks.v4l2, known->id, known->node);
            for (SourceInfo &s : mSources) if (s.id == fresh.id) s = fresh;
            known = source(svc.text("source"));
        }
        std::string e;
        if (!known) e = "source '" + svc.text("source") + "' is not there";
        else choose(*known, svc.text("pixels"), svc.text("size"), svc.text("rate"), mChosen, e);
        mReason = e;
        if (!e.empty()) { mRetryAt = monotonicNs() + 2000 * kMs; return; }

        mSource = known->kind == "pattern" ? makePattern(mChosen) : makeV4l2(mHooks.v4l2, *known, mChosen);
        mCaptureKey = captureKey();
        mCapture = std::make_unique<Capture>();
        mCapture->attach(mPreview);
        if (mRec && !mRec->stopped) mCapture->attach(mRec->recorder);
        if (mPhotoTap) mCapture->attach(mPhotoTap);
        const uint64_t id = ++mCaptureId;
        mCaptureStart = monotonicNs();
        mCapture->start(mSource, [this, id](std::string why) { svc.post([this, id, why] { captureEnded(id, why); }); });
        svc.emit("capture.started", {{"source", known->id}, {"width", mChosen.width}, {"height", mChosen.height}, {"fps", rounded((double)mChosen.fpsN / mChosen.fpsD, 3)}, {"format", pixName(mChosen.pix)}});
        applyAudio();
    }
    void Video::captureEnded(uint64_t id, const std::string &error)
    {
        if (id != mCaptureId || !mCapture) return;
        mAudio.stop();  // it calls into the capture
        mCapture->join();
        mCapture.reset();
        applyAudio();
        mSource.reset();
        svc.emit("capture.stopped", {{"reason", error}});
        if (mSignal) { mSignal = false; svc.emit("signal", {{"present", false}}); }
        if (error.empty()) { mRetryAt = 0; return; }
        mReason = error;
        mRetryAt = monotonicNs() + 2000 * kMs;
        if (mRec && !mRec->stopped) recordStop(error);
    }
    void Video::applyAudio()
    {
        static const std::string off = "off";
        const std::string want = svc.text("audio");
        const std::string key = mCapture ? want : off;
        if (mAudio.running() && key == mAudioKey) return;
        mAudio.stop();
        mPeak[0] = mPeak[1] = -120;
        mPreview->soundPeak(mPeak);
        mAudioKey = key;
        mAudioReason.clear();
        if (key == off) return;
        std::string e;
        if (!mAudio.start(want, [c = mCapture.get()](const uint8_t *d, size_t n, uint64_t pts) { c->sound(d, n, pts); },
                          [this, want](std::string why) { svc.post([this, want, why] { if (svc.text("audio") == want) mAudioReason = why.empty() ? "it ended" : why; }); }, e))
            mAudioReason = e;
    }

    // ── recording ────────────────────────────────────────────────────────────────────────────
    double Video::freeGb() const { return mHooks.freeGb(mTakesDir); }
    double Video::dataRate() const
    {
        const double fps = (double)mChosen.fpsN / mChosen.fpsD, sound = svc.text("audio") == "off" ? 0 : 0.192;
        if (mRec ? mRec->raw : svc.text("mode") == "raw") return (double)tightLayout(mChosen.pix, std::max(2, mChosen.width), std::max(2, mChosen.height)).size * fps / 1e6 + sound;
        return svc.number("bitrate") / 8 + sound;
    }
    Timecode Video::timecodeAt(uint64_t pts, double wall, int n, int d) const
    {
        if (svc.text("timecode_mode") == "time_of_day") return Timecode::ofDay(wall, n, d);
        Timecode t;
        std::string ignored;
        if (!Timecode::parse(mFreeRunLabel, n, d, t, ignored)) t = {0, n, d};  // set at another rate
        const double since = pts > mFreeRunNs ? (double)(pts - mFreeRunNs) / 1e9 : 0;
        return t.plus((int64_t)std::floor(since * n / d + 1e-6));
    }
    std::string Video::takeName() const
    {
        const std::string scene = svc.text("scene"), shot = svc.text("shot"), when = stamp(wallSeconds(), "%Y%m%d_%H%M%S");
        if (scene.empty() && shot.empty()) return "REC_" + when;
        char n[16];
        std::snprintf(n, sizeof n, "T%02d_", (int)svc.integer("take_number"));
        return (scene.empty() ? "" : "S" + scene + "_") + (shot.empty() ? "" : "SH" + shot + "_") + n + when;
    }
    Json Video::lookJson() const
    {
        if (!mLook || mLook->plan().plain()) return Json();
        const LookPlan &p = mLook->plan();
        Json j = Json::object();
        j.set("lut", p.lut).set("exposure", p.exposure).set("contrast", p.contrast).set("saturation", p.saturation).set("temperature", p.temperature).set("tint", p.tint).set("burned", svc.flag("look_burn"));
        return j;
    }

    void Video::recordStart(const std::string &mode, bool force, Reply &r)
    {
        applied();  // what a `set` just before asked for
        if (mRec) { r.fail(mRec->stopped ? "the last take is still being written" : "already recording"); return; }
        if (!mReason.empty() && !source(svc.text("source"))) { r.fail(mReason); return; }
        if (const SourceInfo *s = source(svc.text("source"))) if (!s->reason.empty() && s->kind != "hdmi") { r.fail("source '" + s->id + "' cannot be used: " + s->reason); return; }
        const double free = freeGb(), fps = (double)mChosen.fpsN / mChosen.fpsD;
        if (free < kStartGb) { r.fail("the disk has " + Value(rounded(free, 1)).text + " GB free, a take needs at least " + Value(kStartGb).text); return; }
        const bool raw = mode == "raw";
        const double frame = (double)tightLayout(mChosen.pix, mChosen.width, mChosen.height).size;
        std::string e;
        if (raw && !force && mDiskSpeed > 0 && mDiskTested == mTakesDir && mDiskSpeed < frame * fps / 1e6 * kDiskMargin)
        {
            r.fail("the disk writes " + Value(std::round(mDiskSpeed)).text + " MB/s and this raw take needs " + Value(std::ceil(frame * fps / 1e6 * kDiskMargin)).text + " MB/s; choose a smaller format or add --force");
            return;
        }
        if (!raw)
        {
            const CoderRow *c = mCoders.pick(svc.text("codec"), svc.text("coder"), e);
            if (!c) { r.fail(e); return; }
            if (svc.flag("look_burn") && lookJson().isObject() && c->engine == "rockchip") { r.fail("look_burn: the Rockchip coder cannot burn a look in; use coder=software"); return; }
        }
        auto t = mLibrary.create(takeName(), e);
        if (!t) { r.fail(e); return; }
        playStop("record");
        t->kind = raw ? "raw" : "video";
        t->state = "recording";
        t->createdUnix = wallSeconds();
        t->created = stamp(t->createdUnix, "%Y-%m-%dT%H:%M:%S%z");
        t->source = svc.text("source");
        t->width = mChosen.width; t->height = mChosen.height; t->fpsN = mChosen.fpsN; t->fpsD = mChosen.fpsD; t->pixels = pixName(mChosen.pix);
        t->scene = svc.text("scene"); t->shot = svc.text("shot");
        t->number = t->scene.empty() && t->shot.empty() ? 0 : (int)svc.integer("take_number");
        t->look = lookJson();
        if (raw && svc.text("lossless") != "off") t->wantLossless = svc.text("lossless");
        if (!t->save(e)) { std::string ignored; mLibrary.remove(t->name, ignored); r.fail(e); return; }

        // about 2 s of pictures, at least 8 frames, at most 1.5 GB or a quarter of the memory
        const double ram = (double)::sysconf(_SC_PAGESIZE) * (double)::sysconf(_SC_PHYS_PAGES);
        const auto buffer = (size_t)std::max(frame * 8, std::min({frame * fps * 2, 1.5e9, ram / 4}));
        mRec = std::make_unique<Recording>();
        mRec->take = t;
        mRec->raw = raw;
        mRec->startedNs = monotonicNs();
        const std::string id = t->name;
        const auto mine = [this, id] { return mRec && mRec->take->name == id; };
        mRec->recorder = std::make_shared<Recorder>(buffer, [this, mine](FramePtr f) { svc.post([this, mine, f] { if (mine()) firstFrame(f); }); },
                                                    [this, mine] { svc.post([this, mine] { if (mine()) recorded(); }); });
        mJobs.setRecording(true);
        attach(mRec->recorder);
        ensureCapture();
        setTally();
        r.line("take=" + quoteValue(t->name));
    }

    void Video::firstFrame(const FramePtr &f)
    {
        if (mRec->begun) return;
        mRec->begun = true;
        mRec->first = f;
        Take &t = *mRec->take;
        const Layout &l = *f->layout;
        if (mSource) { mChosen.fpsN = mSource->fpsN; mChosen.fpsD = mSource->fpsD; }  // what the driver really gives
        t.fpsN = mChosen.fpsN; t.fpsD = mChosen.fpsD;
        t.full = l.full; t.bt709 = l.bt709;
        t.createdUnix = f->wall;
        t.hasTimecode = true;
        t.timecode = timecodeAt(f->pts, f->wall, t.fpsN, t.fpsD);
        AudioFormat sound;
        sound.present = svc.text("audio") != "off" && mAudio.running();

        std::string e;
        std::unique_ptr<TakeWriter> w;
        Variant v;
        if (mRec->raw)
        {
            v.kind = "raw"; v.suffix = ".arh";
            Json meta = Json::object(), src = Json::object(), slate = Json::object();
            src.set("device", t.source).set("signal", std::to_string(l.width) + "x" + std::to_string(l.height) + "p" + rateText(t.fpsN, t.fpsD));
            slate.set("scene", t.scene).set("shot", t.shot).set("take", t.number);
            meta.set("format", "ARH").set("version", 1).set("created", t.created).set("software", "synos-video 1.0").set("source", src).set("video", arhVideoMeta(l, t.fpsN, t.fpsD));
            if (sound.present) { Json a = Json::object(); a.set("format", sound.format).set("rate", sound.rate).set("channels", sound.channels); meta.set("audio", a); }
            else meta.set("audio", Json());
            meta.set("timecode", t.timecode.json(f->wall)).set("slate", slate);
            if (t.look.isObject()) meta.set("look", t.look);
            auto file = std::make_unique<ArhWriter>();
            if (file->open(t.file(v), meta, e)) w = makeRawWriter(std::move(file));
        }
        else
        {
            const CoderRow *c = mCoders.pick(svc.text("codec"), svc.text("coder"), e);
            EncodePlan p;
            if (c)
            {
                v.kind = c->codec; v.suffix = containerExtension(svc.text("container"));
                p.coder = c->name; p.layout = l; p.fpsN = t.fpsN; p.fpsD = t.fpsD; p.bitrate = svc.number("bitrate"); p.container = svc.text("container");
                p.timecode = t.timecode.label(); p.audio = sound; p.out = t.file(v);
                bool ok = true;
                if (svc.flag("look_burn") && t.look.isObject()) { p.cube = t.dir + "/look.cube"; ok = lookCube(t.look, p.cube, e); }
                Child child;
                SpawnPlan plan;
                plan.in = plan.err = plan.group = true;
                plan.extra = sound.present;
                if (ok && spawn(encodeCommand(p), plan, child, e)) w = makeCoderWriter(child, l, encodeInput(p), t.fpsN, t.fpsD, sound);
            }
        }
        const bool ok = w != nullptr;
        if (ok) t.put(v);
        saveTake(t);
        mRec->recorder->begin(std::move(w), sound, e);
        if (!ok) { recordStop(e); return; }
        svc.emit("recording.started", {{"take", t.name}, {"mode", mRec->raw ? "raw" : "video"}, {"source", t.source}, {"timecode", t.timecode.label()}});
        if (mRec->raw && !t.wantLossless.empty() && svc.text("lossless_when") == "during" && !mRec->stopped) oweLossless(t, true);
    }

    void Video::recordStop(const std::string &reason)
    {
        if (!mRec || mRec->stopped) return;
        mRec->stopped = true;
        mRec->reason = reason;
        if (mCapture) mCapture->detach(mRec->recorder);
        mRec->recorder->finish();
        need(1000);  // a second take usually follows
        svc.emit("recording.stopped", {{"take", mRec->take->name}, {"reason", reason}, {"drops", mRec->recorder->drops()}});
        setTally();
    }

    void Video::recorded()
    {
        const Recorder::Outcome o = mRec->recorder->outcome();
        if (!mRec->stopped) recordStop(o.error.empty() ? "it ended by itself" : o.error);  // the coder or the disk gave up
        mRec->recorder->join();
        const std::unique_ptr<Recording> rec = std::move(mRec);
        if (mCapture) mCapture->detach(rec->recorder);
        mJobs.setRecording(false);
        setTally();
        Take &t = *rec->take;
        const std::string name = t.name, error = !o.error.empty() ? o.error : rec->reason != "user" && rec->reason != "disk" && o.frames == 0 ? rec->reason : "";
        Variant *v = t.variants.empty() ? nullptr : &t.variants.front();
        const uint64_t bytes = v ? fileBytes(t.file(*v)) : 0;
        if (!error.empty()) svc.emit("recording.failed", {{"take", name}, {"error", error}});
        if (o.frames == 0 || bytes == 0)
        {
            std::string ignored;
            if (error.empty()) svc.emit("recording.failed", {{"take", name}, {"error", "it was stopped before the first picture"}});
            for (const auto &j : mJobs.all()) if (j->take == name && !j->finished()) mJobs.cancel(j->id, ignored);
            mLibrary.remove(name, ignored);
            svc.emit("take.removed", {{"take", name}});
            return;
        }
        t.state = "done";
        t.frames = o.frames;
        t.drops = o.drops;
        v->bytes = bytes;
        if (!error.empty()) t.note = "ended by a fault: " + error;
        if (rec->raw) refreshRaw(t);
        saveTake(t);
        svc.emit("take.saved", {{"take", name}, {"kind", t.kind}, {"frames", t.frames}, {"mb", rounded((double)t.bytes() / 1e6)}});
        if (rec->first)
            task([f = rec->first, look = mLook, path = t.dir + "/thumb.png"] {
                Picture p;
                std::string ignored;
                toPicture(*f->layout, f->data.data(), 320, p);
                if (look) look->apply(p);
                writePng(path, p, ignored);
            });
        if (t.number && svc.flag("slate_auto")) { std::string ignored; svc.set({{"take_number", std::min<int64_t>(999, svc.integer("take_number") + 1)}}, ignored); }
        if (rec->raw && mRunning)
        {
            if (!t.wantLossless.empty() && !mJobs.anyFor(name, "copy", t.wantLossless)) oweLossless(t, false);
            maybeDropRaw(t);  // the copy may have been faster than the end of the recording
        }
    }

    // ── photo, frame, numbers ────────────────────────────────────────────────────────────────
    void Video::photo(Reply &r)
    {
        applied();
        if (mPhotoTap || mPhotoBusy) { r.fail("the last photo is still being written"); return; }
        if (!mReason.empty() && !source(svc.text("source"))) { r.fail(mReason); return; }
        if (freeGb() < kStopGb) { r.fail("the disk has only " + Value(rounded(freeGb(), 1)).text + " GB free"); return; }
        playStop("photo");
        mPhotoTap = std::make_shared<OneShot>([this](FramePtr f) { svc.post([this, f] { photoTaken(f); }); });
        mPhotoUntil = monotonicNs() + 6000 * kMs;
        attach(mPhotoTap);
        ensureCapture();
    }
    void Video::photoTaken(const FramePtr &f)
    {
        if (!mPhotoTap) return;
        if (mCapture) mCapture->detach(mPhotoTap);
        mPhotoTap.reset();
        need();
        std::string e;
        std::string base = takeName();
        if (base.compare(0, 4, "REC_") == 0) base.replace(0, 4, "IMG_");
        const auto t = mLibrary.create(base, e);
        if (!t) { svc.emit("photo.failed", {{"error", e}}); return; }
        const Layout &l = *f->layout;
        t->kind = "photo"; t->state = "recording";
        t->createdUnix = f->wall; t->created = stamp(f->wall, "%Y-%m-%dT%H:%M:%S%z");
        t->source = svc.text("source"); t->width = l.width; t->height = l.height; t->fpsN = mChosen.fpsN; t->fpsD = mChosen.fpsD; t->pixels = pixName(l.pix);
        t->full = l.full; t->bt709 = l.bt709; t->frames = 1;
        t->scene = svc.text("scene"); t->shot = svc.text("shot");
        t->hasTimecode = true; t->timecode = timecodeAt(f->pts, f->wall, t->fpsN, t->fpsD);
        t->look = lookJson();
        t->put({"photo", ".png", 0, "", ""});
        t->put({"raw", ".arh", 0, "", ""});
        saveTake(*t);
        mPhotoBusy = true;
        const std::string png = t->file(*t->variant("photo")), arh = t->file(*t->variant("raw")), thumb = t->dir + "/thumb.png", name = t->name;
        Json meta = Json::object(), src = Json::object();
        src.set("device", t->source);
        meta.set("format", "ARH").set("version", 1).set("created", t->created).set("software", "synos-video 1.0").set("source", src).set("video", arhVideoMeta(l, t->fpsN, t->fpsD))
            .set("audio", Json()).set("timecode", t->timecode.json(f->wall)).set("photo", true);
        task([this, f, png, arh, thumb, name, meta, look = mLook, burn = svc.flag("look_burn")] {
            std::string error;
            Picture p, small;
            toPicture(*f->layout, f->data.data(), f->layout->width, p);
            if (burn && look) look->apply(p);
            ArhWriter w;
            const bool ok = writePng(png, p, error) && w.open(arh, meta, error) && w.video(f->data.data(), f->data.size(), 0, 0, error) && w.finalize(error);
            toPicture(*f->layout, f->data.data(), 320, small);
            if (look) look->apply(small);
            std::string ignored;
            if (ok) writePng(thumb, small, ignored);
            svc.post([this, name, ok, error] {
                mPhotoBusy = false;
                const auto t = mLibrary.find(name);
                if (!t) return;
                std::string why;
                if (!ok) { mLibrary.remove(name, why); svc.emit("photo.failed", {{"error", error}}); return; }
                t->state = "done";
                for (Variant &v : t->variants) v.bytes = fileBytes(t->file(v));
                saveTake(*t);
                svc.emit("take.saved", {{"take", name}, {"kind", "photo"}, {"frames", 1}, {"mb", rounded((double)t->bytes() / 1e6)}});
            });
        });
    }

    /** Only under the runtime folder: a query must not be able to touch a take, a setting or anybody's file. */
    bool Video::framePath(const std::string &out, std::string &path, std::string &error) const
    {
        const std::string home = dirName(mFramesDir);
        const auto no = [&](const std::string &why) { error = "out: '" + out + "' " + why; return false; };
        if (out.size() < 5 || out.compare(out.size() - 4, 4, ".png") != 0) return no("does not end in .png");
        std::string e;
        if (!makeDirs(mFramesDir, e)) { error = e; return false; }
        path = out[0] == '/' ? out : mFramesDir + "/" + out;
        // the real folder, with every link and .. followed
        std::error_code ec, ec2;
        const std::string dir = std::filesystem::canonical(dirName(path), ec).string(), allowed = std::filesystem::canonical(home, ec2).string();
        if (out[0] != '/' && out.find('/') != std::string::npos) return no("is neither absolute nor a bare name");
        if (ec || ec2 || (dir != allowed && dir.compare(0, allowed.size() + 1, allowed + "/") != 0)) return no("is not in an existing folder under " + home);
        const std::string takes = std::filesystem::canonical(mTakesDir, ec).string();
        if (!ec && (dir == takes || dir.compare(0, takes.size() + 1, takes + "/") == 0)) return no("is in the folder of the takes");
        path = dir + path.substr(path.rfind('/'));
        return true;
    }
    void Video::frameOut(const std::string &out, const std::string &from, Reply &r)
    {
        std::string path, e;
        if (!framePath(out, path, e)) { r.fail(e); return; }
        const SourceInfo *s = source(from);
        if (!s) { r.fail("source: there is no source '" + from + "'"); return; }
        if (from != svc.text("source")) { otherFrame(*s, path, r); return; }
        if (mPlayer)
        {
            const auto p = mPreview->latest();
            if (!p || mPlayer->state() == PlayState::Loading) { r.fail("the take is not on show yet"); return; }
            if (!writePng(path, *p, e)) { r.fail("out: " + e); return; }
            r.record("frame", {{"path", path}, {"width", p->width}, {"height", p->height}, {"frame", p->seq}, {"waiting", false}});
            svc.emit("frame.saved", {{"path", path}, {"width", p->width}, {"height", p->height}, {"frame", p->seq}});
            return;
        }
        applied();  // what a `set` just before asked for
        need();
        const auto p = mPreview->latest(true);
        const uint64_t now = monotonicNs();
        // `applied` may be on its way, so a picture counts only when it is from the capture that is wanted now
        if (p && live() && mCaptureKey == captureKey() && p->pts > mCaptureStart && now - std::min(now, p->pts) < 1000 * kMs)
        {
            if (!writePng(path, *p, e)) { r.fail("out: " + e); return; }
            r.record("frame", {{"path", path}, {"width", p->width}, {"height", p->height}, {"frame", p->seq}, {"waiting", false}});
            svc.emit("frame.saved", {{"path", path}, {"width", p->width}, {"height", p->height}, {"frame", p->seq}});
            return;
        }
        mFrameWaiting.push_back(path);
        mFrameUntil = now + 6000 * kMs;
        mTellShown = true;
        ensureCapture();
        r.record("frame", {{"path", path}, {"waiting", true}});
    }
    /** One picture of a source that is not the chosen one, in its own thread; nothing else changes. */
    void Video::otherFrame(const SourceInfo &s, const std::string &path, Reply &r)
    {
        Chosen c;
        std::string e;
        if (mOtherFrame) { r.fail("source: a frame of another source is being taken"); return; }
        if (!choose(s, "auto", "auto", "auto", c, e)) { r.fail(e); return; }
        mOtherFrame = true;
        const std::shared_ptr<Source> src = s.kind == "pattern" ? makePattern(c) : makeV4l2(mHooks.v4l2, s, c);
        task([this, src, path, look = mLook, width = (int)svc.integer("preview_width"), skip = s.kind == "camera" ? 10 : 0] {
            std::string error;
            Picture p;
            bool ok = src->start(error);
            if (ok)
            {
                const auto pool = std::make_shared<FramePool>();
                std::shared_ptr<Frame> f;
                const uint64_t end = monotonicNs() + 6000 * kMs;
                for (int n = 0; n <= skip && monotonicNs() < end;)  // a camera needs a moment to find its exposure
                {
                    const Grab g = src->grab(*pool, f, 100, error);
                    if (g == Grab::Gone) { f.reset(); break; }
                    n += g == Grab::Frame;
                }
                src->stop();
                ok = f != nullptr;
                if (ok)
                {
                    toPicture(*f->layout, f->data.data(), width, p);
                    p.seq = f->seq;
                    if (look) look->apply(p);
                    ok = writePng(path, p, error);
                }
                else if (error.empty()) error = "no picture came";
            }
            svc.post([this, ok, error, path, w = p.width, h = p.height, n = p.seq] {
                mOtherFrame = false;
                if (ok) svc.emit("frame.saved", {{"path", path}, {"width", w}, {"height", h}, {"frame", n}});
                else svc.emit("frame.failed", {{"path", path}, {"error", error}});
            });
        });
        r.record("frame", {{"path", path}, {"waiting", true}});
    }
    void Video::shown()
    {
        if (mFrameWaiting.empty()) return;
        const auto p = mPreview->latest(true);
        if (!p || !mCapture || mCaptureKey != captureKey() || p->pts <= mCaptureStart) { mTellShown = true; return; }  // from before
        for (const std::string &path : mFrameWaiting)
        {
            std::string e;
            if (writePng(path, *p, e)) svc.emit("frame.saved", {{"path", path}, {"width", p->width}, {"height", p->height}, {"frame", p->seq}});
            else svc.emit("frame.failed", {{"path", path}, {"error", e}});
        }
        mFrameWaiting.clear();
    }
    void Video::analyzeOut(Reply &r)
    {
        const Analysis a = mPreview->analysis();
        const auto one = [](float v) { return rounded((double)v, 1); };
        r.record("levels", {{"frame", a.frame}, {"mean", one(a.mean)}, {"black", one(a.black)}, {"white", one(a.white)}, {"zebra", one(a.zebra)}, {"zebra_level", svc.number("zebra_level")},
                            {"focus", rounded((double)a.focus)}, {"peaking", one(a.peaking)}, {"audio_left", one(mPeak[0])}, {"audio_right", one(mPeak[1])}});
        Pairs bands;
        for (int i = 0; i < 6; ++i) bands.push_back({kBands[i].name, one(a.bands[i])});
        r.record("false_color", bands);
        std::string h;
        for (int i = 0; i < kHistBins; i += 4) h += (i ? "," : "") + std::to_string(*std::max_element(a.hist + i, a.hist + i + 4));
        r.record("histogram", {{"bins", h}});
    }
    bool Video::lookCube(const Json &j, const std::string &path, std::string &error) const
    {
        std::shared_ptr<const Look> look;
        const auto value = [&](const std::string &k) { return k == "lut" ? j[k].text() : Value(j[k].number()).text; };
        return buildLook(value, look, error) && writeFileAtomic(path, look->cubeText(), error);
    }

    // ── takes and jobs ───────────────────────────────────────────────────────────────────────
    void Video::saveTake(Take &t) { std::string e; if (!t.save(e)) svc.fault(e); }
    void Video::refreshRaw(Take &t)
    {
        const Variant *v = t.variant("raw");
        ArhInfo i;
        std::string e;
        if (!v || !readArhInfo(t.file(*v), i, e)) return;
        t.variant("raw")->bytes = fileBytes(t.file(*v));
        if (i.finalized) t.frames = i.frames;
        if (i.repaired) t.repair = i.meta["repair"];
        t.width = i.layout.width; t.height = i.layout.height; t.fpsN = i.fpsN; t.fpsD = i.fpsD; t.pixels = pixName(i.layout.pix); t.full = i.layout.full; t.bt709 = i.layout.bt709;
        if (Timecode::fromJson(i.meta["timecode"], t.timecode)) t.hasTimecode = true;
    }
    /** Make what a crash left behind whole again. */
    void Video::recover()
    {
        const std::vector<std::shared_ptr<Take>> all = mLibrary.takes();
        for (const auto &t : all)
        {
            if (mRec && mRec->take == t) continue;
            std::string e;
            if (t->state == "recording")
            {
                if (t->variants.empty()) { mLibrary.remove(t->name, e); continue; }  // it ended before a frame was written
                if (t->kind == "raw")
                {
                    if (mJobs.busy(t->name)) continue;                                // its copy repairs it first
                    Job j;
                    j.op = "repair"; j.take = t->name; j.target = "raw"; j.args = {{"src", t->file(*t->variant("raw"))}};
                    if (!mJobs.anyFor(t->name, "repair", "raw")) mJobs.add(j);
                    continue;
                }
                t->state = t->kind == "photo" && t->bytes() == 0 ? "done" : "recovered";
                if (t->kind == "video") t->note = "cut off by a crash; it plays up to its last second";
                saveTake(*t);
            }
            else if (!t->wantLossless.empty() && t->variant("raw") && !mJobs.busy(t->name))
            {
                // given up on: a new job with new attempts at every start would never end
                const bool gaveUp = std::any_of(mJobs.all().begin(), mJobs.all().end(), [&](const auto &j) { return j->take == t->name && j->op == "copy" && j->state == "failed"; });
                if (!gaveUp) oweLossless(*t, false);
                else { t->wantLossless.clear(); saveTake(*t); }
            }
        }
    }
    bool Video::oweLossless(Take &t, bool follow)
    {
        const std::string codec = t.wantLossless;
        const CoderRow *c = mCoders.find(codec, "software");
        if (!c || !c->available) { svc.fault("take '" + t.name + "' gets no lossless copy: " + (c ? c->reason : "no coder " + codec)); return false; }
        const Variant out{codec, codec == "ffv1" ? "_FFV1.mkv" : "_MAGICYUV.mkv", 0, "", ""};
        Job j;
        j.op = "copy"; j.take = t.name; j.target = codec; j.follow = follow; j.check = true;
        j.args = {{"src", t.file(*t.variant("raw"))}, {"out", t.file(out)}, {"codec", codec}, {"remove", svc.flag("raw_remove") ? "true" : "false"}};
        mJobs.add(j);
        return true;
    }
    /** The only place that removes a raw by itself (R-VIDEO-6). */
    void Video::maybeDropRaw(Take &t)
    {
        const Variant *raw = t.variant("raw"), *copy = nullptr;
        for (const char *k : {"magicyuv", "ffv1"}) if (t.variant(k) && t.variant(k)->checked == "yes") copy = t.variant(k);
        if (!raw || !copy || !t.dropRaw || t.kind != "raw" || t.state == "recording" || takeBusy(t.name)) return;
        ArhInfo i;
        std::string e;
        const std::string path = t.file(*raw);
        // the check must have seen the whole, finished file, and the copy must still be what was checked
        if (!readArhInfo(path, i, e) || !i.finalized || arhBeingWritten(path) || t.checkedFrames < i.frames || fileBytes(t.file(*copy)) != copy->bytes || copy->bytes == 0) return;
        t.dropRaw = false;
        removeVariant(t, "raw", "checked");
    }
    void Video::removeVariant(Take &t, const std::string &kind, const std::string &why)
    {
        const std::string path = t.file(*t.variant(kind));
        if (::unlink(path.c_str()) != 0 && errno != ENOENT) { svc.fault("cannot remove " + path + ": " + std::strerror(errno)); return; }
        t.drop(kind);
        saveTake(t);
        svc.emit("variant.removed", {{"take", t.name}, {"variant", kind}, {"why", why}});
    }

    void Video::jobChanged(Job &j, const std::string &what)
    {
        const auto t = mLibrary.find(j.take);
        const Value mb = rounded((double)j.bytes / 1e6);
        if (what == "progress")
        {
            const uint64_t now = monotonicNs();
            if (now - mLastProgress < 1000 * kMs) return;
            mLastProgress = now;
            svc.emit("job.progress", {{"job", j.id}, {"take", j.take}, {"phase", j.state == "checking" ? "check" : "copy"}, {"progress", j.total ? rounded(std::min(1.0, (double)j.frames / (double)j.total), 3) : 0.0}, {"fps", rounded(j.fps, 1)}});
            return;
        }
        if (what == "started") svc.emit("job.started", {{"job", j.id}, {"take", j.take}, {"op", j.op}, {"target", j.target}, {"attempt", j.attempt}});
        else if (what == "retry") svc.emit("job.retry", {{"job", j.id}, {"take", j.take}, {"attempt", j.attempt}, {"after", (double)mHooks.retryMs * (j.attempt - 1) / 1000}, {"error", j.error}});
        else if (what == "copied")
        {
            if (t && j.op != "export")
            {
                Variant v{j.target, j.arg("out").substr(t->dir.size() + 1 + t->name.size()), j.bytes, "", ""};
                t->put(v);
                saveTake(*t);
            }
            svc.emit("job.copied", {{"job", j.id}, {"take", j.take}, {"target", j.target}, {"mb", mb}});
        }
        else if (what == "verified")
        {
            if (t)
            {
                if (Variant *v = t->variant(j.target)) { v->checked = j.checkOk ? "yes" : "failed"; v->detail = j.checkDetail; v->bytes = fileBytes(t->file(*v)); }
                t->checkedFrames = j.checkOk ? j.checkFrames : 0;
                saveTake(*t);
            }
            svc.emit("job.verified", {{"job", j.id}, {"take", j.take}, {"target", j.target}, {"ok", j.checkOk}, {"detail", j.checkDetail}});
        }
        else if (what == "failed" || what == "cancelled")
        {
            if (t && (j.op == "copy" || j.op == "repair")) { t->wantLossless.clear(); if (t->state == "recording" && !(mRec && mRec->take == t)) t->state = "recovered"; saveTake(*t); }
            if (what == "failed") svc.emit("job.failed", {{"job", j.id}, {"take", j.take}, {"error", j.error}});
            else svc.emit("job.cancelled", {{"job", j.id}, {"take", j.take}});
        }
        else if (what == "done")
        {
            svc.emit("job.done", {{"job", j.id}, {"take", j.take}, {"op", j.op}, {"target", j.target}});
            if (!t) return;
            const bool mine = mRec && mRec->take == t;
            if (!mine && t->state == "recording" && t->variant("raw"))  // it was cut off; the worker repaired it
            {
                refreshRaw(*t);
                t->state = "recovered";
                saveTake(*t);
                svc.emit("take.repaired", {{"take", t->name}, {"frames", t->frames}});
            }
            if (j.op == "repair" && t->frames == 0) { std::string e; const std::string n = t->name; if (mLibrary.remove(n, e)) svc.emit("take.removed", {{"take", n}}); return; }
            if (j.op == "repair" && !t->wantLossless.empty() && !t->variant(t->wantLossless)) oweLossless(*t, false);
            if ((j.op == "copy" || j.op == "check") && j.checked && j.checkOk)
            {
                if (t->wantLossless == j.target) t->wantLossless.clear();
                t->dropRaw = j.arg("remove") == "true";
                saveTake(*t);
                maybeDropRaw(*t);
            }
        }
    }

    void Video::convert(const Args &a, Reply &r)
    {
        const auto t = takeOf(a, r);
        if (!t) return;
        const std::string to = a.text("to");
        if (mRec && mRec->take == t) { r.fail("take '" + t->name + "' is being recorded"); return; }
        if (t->kind == "photo") { r.fail("take '" + t->name + "' is a photo"); return; }
        const Variant *raw = t->variant("raw");
        if (to == "magicyuv" || to == "ffv1")
        {
            if (a.has("height") || a.has("bitrate")) { r.fail(std::string(a.has("height") ? "height" : "bitrate") + ": a lossless copy has none"); return; }
            if (!raw) { r.fail("to: a lossless copy is made from the raw, and take '" + t->name + "' has none"); return; }
            if (t->variant(to) && t->variant(to)->checked == "yes") { r.fail("to: take '" + t->name + "' has a checked " + to + " copy already"); return; }
            if (mJobs.busy(t->name)) { r.fail("a job works on take '" + t->name + "'"); return; }
            t->wantLossless = to;
            saveTake(*t);
            if (!oweLossless(*t, false)) r.fail(svc.lastError()); else r.line("job=" + std::to_string(mJobs.all().back()->id));
            return;
        }
        const Variant *src = raw;
        for (const char *k : {"magicyuv", "ffv1", "h265", "h264"}) if (!src) src = t->variant(k);
        if (!src) { r.fail("take '" + t->name + "' has nothing to convert"); return; }
        std::string e;
        const CoderRow *c = mCoders.pick(to, "software", e);
        if (!c) { r.fail("to: " + e); return; }
        const int height = (int)a.integer("height") & ~1;
        if (a.has("height") && height >= t->height) { r.fail("height: the take has only " + std::to_string(t->height) + " rows"); return; }
        std::string up = to;
        for (char &ch : up) ch = (char)toupper(ch);
        const Variant out{to + (height ? "_" + std::to_string(height) + "p" : "_share"), "_" + up + (height ? "_" + std::to_string(height) + "p" : "") + ".mp4", 0, "", ""};
        if (mJobs.anyFor(t->name, "convert", out.kind)) { r.fail("take '" + t->name + "' is being converted to that already"); return; }
        const bool lossy = src->kind == "h264" || src->kind == "h265";
        Job j;
        j.op = "convert"; j.take = t->name; j.target = out.kind;
        j.args = {{"src", t->file(*src)}, {"out", t->file(out)}, {"coder", c->name}, {"height", std::to_string(height)}, {"bitrate", Value(a.number("bitrate")).text}, {"timecode", t->hasTimecode ? t->timecode.label() : ""},
                  {"total", std::to_string(t->frames)}, {"rows", std::to_string(t->height)}, {"fps_n", std::to_string(t->fpsN)}, {"fps_d", std::to_string(t->fpsD)},
                  {"rgb", !lossy && t->pixels.find('N') == std::string::npos && (t->pixels == "BGR" || t->pixels == "RGB") ? "true" : "false"}, {"full", !lossy && t->full ? "true" : "false"}, {"bt709", lossy || t->bt709 ? "true" : "false"}};
        // the look the take was seen through, unless the source has it already
        if (svc.flag("look_burn") && t->look.isObject() && !(lossy && t->look["burned"].flag()))
        {
            if (!lookCube(t->look, t->dir + "/look.cube", e)) { r.fail(e); return; }
            j.args.emplace_back("cube", t->dir + "/look.cube");
        }
        r.line("job=" + std::to_string(mJobs.add(j).id));
    }
    void Video::exportTake(const Args &a, Reply &r)
    {
        const auto t = takeOf(a, r);
        if (!t) return;
        const std::string dir = a.text("dir");
        if (mRec && mRec->take == t) { r.fail("take '" + t->name + "' is being recorded"); return; }
        std::error_code ec;
        if (dir[0] != '/' || !std::filesystem::is_directory(dir, ec)) { r.fail("dir: '" + dir + "' is not an existing folder"); return; }
        if (::access(dir.c_str(), W_OK) != 0) { r.fail("dir: cannot write in '" + dir + "'"); return; }
        if (a.has("variant") && !t->variant(a.text("variant"))) { r.fail("variant: take '" + t->name + "' has no '" + a.text("variant") + "'"); return; }
        std::vector<const Variant *> which;
        uint64_t bytes = 0;
        for (const Variant &v : t->variants) if (!a.has("variant") || v.kind == a.text("variant")) { which.push_back(&v); bytes += v.bytes; }
        for (const Variant *v : which) if (::access((dir + "/" + t->name + v->suffix).c_str(), F_OK) == 0) { r.fail("dir: '" + dir + "' has a file " + t->name + v->suffix + " already"); return; }
        if ((double)bytes / 1e9 > mHooks.freeGb(dir)) { r.fail("dir: not enough room, " + Value(rounded((double)bytes / 1e9, 1)).text + " GB are needed"); return; }
        for (const Variant *v : which)
        {
            Job j;
            j.op = "export"; j.take = t->name; j.target = v->kind; j.args = {{"src", t->file(*v)}, {"out", dir + "/" + t->name + v->suffix}};
            r.line("job=" + std::to_string(mJobs.add(j).id));
        }
    }
    void Video::showTake(const Take &t, Reply &r) const
    {
        r.record("take", {{"name", t.name}, {"kind", t.kind}, {"state", t.state}, {"created", t.created}, {"source", t.source}, {"width", t.width}, {"height", t.height}, {"fps", rounded((double)t.fpsN / t.fpsD, 3)}, {"pixels", t.pixels},
                          {"frames", t.frames}, {"duration_s", rounded(t.seconds())}, {"drops", t.drops}, {"timecode", t.hasTimecode ? t.timecode.label() : ""}, {"scene", t.scene}, {"shot", t.shot}, {"number", t.number}, {"good", t.good}, {"note", t.note}, {"dir", t.dir}});
        for (const Variant &v : t.variants) r.record("variant", {{"kind", v.kind}, {"file", t.file(v)}, {"bytes", v.bytes}, {"checked", v.checked.empty() ? "no" : v.checked}, {"detail", v.detail}});
        for (const Marker &m : t.markers) r.record("marker", {{"timecode", t.hasTimecode ? t.timecode.plus(m.frame).label() : ""}, {"frame", m.frame}, {"label", m.label}});
        if (t.look.isObject())
            r.record("look", {{"lut", t.look["lut"].text()}, {"exposure", t.look["exposure"].number()}, {"contrast", t.look["contrast"].number()}, {"saturation", t.look["saturation"].number()}, {"temperature", t.look["temperature"].number()}, {"tint", t.look["tint"].number()}, {"burned", t.look["burned"].flag()}});
        if (t.repair.isObject()) r.record("repair", {{"frames", t.repair["frames"].integer()}, {"dropped_bytes", t.repair["dropped_bytes"].integer()}});
    }

    // ── playing a take (R-VIDEO-23…27) ───────────────────────────────────────────────────────
    std::string Video::playState() const { return mPlayer ? playStateName(mPlayer->state()) : "off"; }
    std::string Video::playNote() const
    {
        if (!mPlayer) return "";
        std::string n;
        if (mPlayer->step() > 1) n = "1 of " + std::to_string(mPlayer->step()) + " pictures is shown: this machine cannot decode them all in time";
        if (mPlayer->slow()) n = "slower than it was recorded, and silent: this machine cannot decode it in time";
        const std::string s = mPlayer->soundReason();
        if (!s.empty()) n += (n.empty() ? "" : "; ") + ("no sound: " + s);
        return n;
    }
    Player *Video::playing(Reply &r) { if (!mPlayer) r.fail("no take is being played"); return mPlayer.get(); }
    void Video::playStart(const Args &a, Reply &r)
    {
        const auto t = takeOf(a, r);
        if (!t) return;
        if (mRec || mPhotoTap) { r.fail("not while a take is recorded or finished"); return; }
        if (mPhotoBusy && t->kind == "photo" && t->state == "recording") { r.fail("the photo is still being written"); return; }
        const Variant *v = nullptr;
        if (a.has("variant"))
        {
            v = t->variant(a.text("variant"));
            if (!v) { r.fail("variant: take '" + t->name + "' has no '" + a.text("variant") + "'"); return; }
        }
        else
        {
            for (const char *k : {"raw", "magicyuv", "photo", "h264", "h265", "ffv1"}) if (!v) v = t->variant(k);
            if (!v && !t->variants.empty()) v = &t->variants[0];
            if (!v) { r.fail("take '" + t->name + "' has no file"); return; }
        }
        PlayPlan p;
        p.file = t->file(*v);
        if (::access(p.file.c_str(), R_OK) != 0) { r.fail(p.file + ": " + std::strerror(errno)); return; }
        p.kind = v->kind;
        p.width = t->width; p.height = t->height; p.fpsN = t->fpsN; p.fpsD = t->fpsD;
        p.frames = t->kind == "photo" ? 1 : std::max<uint64_t>(1, t->frames);
        p.show = (int)svc.integer("preview_width");
        const bool same = v->kind == "magicyuv" || v->kind == "ffv1";  // the source's own values; what is coded is BT.709, limited
        p.rgb = v->kind == "photo" || (same && (t->pixels == "BGR" || t->pixels == "RGB"));
        p.full = same && t->full;
        p.bt709 = !same || t->bt709;
        p.sound = svc.flag("play_sound") && t->kind != "photo";

        if (mPlayer) mPlayer.reset();
        if (mCapture) { mCapture->detach(mPreview); if (!mCapture->stopping()) mCapture->requestStop(); }
        for (const auto &w : mFrameWaiting) svc.emit("frame.failed", {{"path", w}, {"error", "a take is being played"}});
        mFrameWaiting.clear();
        // as it was seen: what the source gave gets the take's look, a version made from it has in it what it has
        mPlayLook.reset();
        const bool first = v->kind == "raw" || v->kind == "photo" || same || (t->kind == "video" && v == &t->variants[0]);
        const bool burned = t->look["burned"].flag() && !same && v->kind != "raw";
        if (t->look.isObject() && first && !burned)
        {
            std::string ignored;  // its LUT may be gone: then without
            buildLook([&](const std::string &k) { return k == "lut" ? t->look["lut"].text() : Value(t->look[k].number()).text; }, mPlayLook, ignored);
        }
        need();
        const uint64_t id = ++mPlayId;
        mPlayTake = t->name;
        mPlayWas.clear();
        mPlayer = std::make_unique<Player>(p, mPreview, [this, id] { svc.post([this, id] { playChanged(id); }); });
        applied();
        mPlayer->seek(std::llround(a.number("from") * p.fps()));
        if (!a.flag("paused") && p.frames > 1) mPlayer->play();
        playChanged(id);
        r.record("play", {{"take", t->name}, {"variant", p.kind}, {"frames", p.frames}, {"fps", rounded(p.fps(), 3)}});
    }
    void Video::playChanged(uint64_t id)
    {
        if (id != mPlayId || !mPlayer) return;
        const PlayState s = mPlayer->state();
        if (s == PlayState::Failed) { const std::string why = mPlayer->error(); svc.fault("cannot play " + mPlayTake + ": " + why); playStop(why); return; }
        const std::string note = playNote(), now = std::string(playStateName(s)) + " " + note;
        if (now == mPlayWas) return;
        mPlayWas = now;
        svc.emit("play.changed", {{"take", mPlayTake}, {"variant", mPlayer->plan().kind}, {"state", playStateName(s)}, {"note", note}});
    }
    void Video::playStop(const std::string &reason)
    {
        if (!mPlayer) return;
        mPlayer.reset();
        const std::string was = mPlayTake;
        mPlayTake.clear();
        mPlayLook.reset();
        ++mPlayId;
        applied();
        svc.emit("play.stopped", {{"take", was}, {"reason", reason}});
    }

    void Video::diskTest(int mb, Reply &r)
    {
        if (mDiskTesting) { r.fail("a disk test is running"); return; }
        if (mRec) { r.fail("not while a take is recorded or finished"); return; }
        std::string e;
        if (!makeDirs(mTakesDir, e)) { r.fail(e); return; }
        if (freeGb() - mb / 1000.0 < kStopGb) { r.fail("mb: the disk has only " + Value(rounded(freeGb(), 1)).text + " GB free"); return; }
        mDiskTesting = true;
        task([this, mb, dir = mTakesDir] {
            const std::string path = dir + "/.disktest";
            std::vector<uint8_t> b(4u << 20);
            for (size_t i = 0; i < b.size(); ++i) b[i] = (uint8_t)(i * 2654435761u >> 13);  // not what a disk can pack away
            const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
            const uint64_t from = monotonicNs();
            bool ok = fd >= 0;
            const int blocks = std::max(4, mb / 4);
            for (int i = 0; i < blocks && ok; ++i) ok = ::write(fd, b.data(), b.size()) == (ssize_t)b.size();
            ok = ok && ::fdatasync(fd) == 0;  // the disk's speed, not the memory's
            const double s = (double)(monotonicNs() - from) / 1e9;
            const int why = errno;
            if (fd >= 0) ::close(fd);
            ::unlink(path.c_str());
            svc.post([this, ok, why, dir, speed = (double)blocks * (double)b.size() / 1e6 / s] {
                mDiskTesting = false;
                if (!ok) { svc.fault("the disk test failed: " + std::string(std::strerror(why))); return; }
                mDiskSpeed = speed;
                mDiskTested = dir;
                Json j = Json::object();
                j.set("path", dir).set("mb_per_s", speed);
                std::string e;
                if (!writeFileAtomic(mStateDir + "/disk.json", j.dump(true), e)) svc.fault(e);
                svc.emit("disk.tested", {{"mb_per_s", rounded(speed, 0)}, {"path", dir}});
            });
        });
    }
}
}
