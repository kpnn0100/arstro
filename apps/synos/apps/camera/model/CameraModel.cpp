#include "CameraModel.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <sstream>

namespace arstro
{
namespace camera
{
    using svc::quoteValue;
    using svc::Record;
    using Kind = Row::Kind;

    static const char *const kVideo = "video";
    static constexpr double kFastMs = 200, kSlowMs = 1000, kListMs = 3000;
    /** The service's derived fields follow a change one turn of its loop later. */
    static constexpr double kSettleMs = 250;
    static constexpr int kShowsAtOnce = 4;
    static constexpr double kErrorMs = 9000, kNewsMs = 3200;

    // ── words ────────────────────────────────────────────────────────────────────────────────
    static std::string format(const char *f, double v)
    {
        char b[64];
        std::snprintf(b, sizeof b, f, v);
        return b;
    }
    static bool startsWith(const std::string &s, const std::string &with) { return s.compare(0, with.size(), with) == 0; }
    static std::string upTo(const std::string &s, const char *mark) { return s.substr(0, s.find(mark)); }
    static std::vector<std::string> split(const std::string &s, char by = ',')
    {
        std::vector<std::string> o;
        std::istringstream in(s);
        for (std::string p; std::getline(in, p, by);) if (!p.empty()) o.push_back(p);
        return o;
    }
    static bool has(const std::vector<std::string> &v, const std::string &s) { return std::find(v.begin(), v.end(), s) != v.end(); }

    std::string bytesText(double b)
    {
        if (b >= 1e9) return format(b >= 1e10 ? "%.0f GB" : "%.1f GB", b / 1e9);
        if (b >= 1e6) return format(b >= 1e7 ? "%.0f MB" : "%.1f MB", b / 1e6);
        return format("%.0f KB", std::ceil(b / 1e3));
    }
    std::string roomText(double s)
    {
        if (s < 120) return format("%.0f s", std::max(0.0, s));
        if (s < 3600) return format("%.0f min", std::floor(s / 60));
        return format("%.1f h", std::floor(s / 360) / 10);
    }
    std::string durationText(double seconds)
    {
        const int s = (int)std::max(0.0, seconds);
        char b[32];
        if (s >= 3600) std::snprintf(b, sizeof b, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
        else std::snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
        return b;
    }
    std::string versionName(const std::string &kind)
    {
        static const std::pair<const char *, const char *> names[] = {{"raw", "RAW"}, {"magicyuv", "MagicYUV"}, {"ffv1", "FFV1"}, {"h264", "H.264"}, {"h265", "H.265"}, {"photo", "PNG"}};
        const std::string base = upTo(kind, "_"), rest = kind.size() > base.size() ? " " + kind.substr(base.size() + 1) : "";
        for (const auto &n : names) if (base == n.first) return n.second + rest;
        return kind;
    }
    std::string sizeText(const std::string &wxh)
    {
        const size_t x = wxh.find('x');
        return x == std::string::npos ? wxh : wxh.substr(0, x) + " \xC3\x97 " + wxh.substr(x + 1);
    }
    static const std::string kDot = " \xC2\xB7 ";

    // ── reading the model ────────────────────────────────────────────────────────────────────
    std::string CameraModel::text(const std::string &key) const
    {
        const auto i = mValues.find(key);
        return i == mValues.end() ? "" : i->second;
    }
    double CameraModel::number(const std::string &key) const { return std::atof(text(key).c_str()); }
    const std::vector<Record> &CameraModel::rows(const std::string &list) const
    {
        static const std::vector<Record> none;
        const auto i = mLists.find(list);
        return i == mLists.end() ? none : i->second;
    }
    const Record *CameraModel::row(const std::string &list, const std::string &key, const std::string &value) const
    {
        for (const Record &r : rows(list)) if (r.text(key) == value) return &r;
        return nullptr;
    }
    std::string CameraModel::sourceName(const std::string &id) const
    {
        const Record *r = row("sources", "id", id);
        return r ? r->text("name") : id;
    }
    std::string CameraModel::shown(const std::string &key, bool *pending) const
    {
        const auto w = mWanted.find(key);
        if (pending) *pending = w != mWanted.end();
        if (w == mWanted.end()) return text(key);
        return w->second.hasNext ? w->second.next : w->second.value;
    }

    // ── the service ──────────────────────────────────────────────────────────────────────────
    void CameraModel::opened(const std::string &)
    {
        mWanted.clear();
        mFiles.clear();
        mModesOf.clear();
        mStateAsked = false;
        mFastOpen = mShowsOpen = 0;
        mPhotoBusy = false;
        mPressed.clear();
        readState(false);
    }
    void CameraModel::missing(const std::string &)
    {
        if (mService == Service::Absent) return;
        mService = Service::Absent;
        mWanted.clear();
        mAskNow = false;
        mPhotoBusy = false;
        mValues["recording"] = mValues["finishing"] = "false";
        changed();
    }
    void CameraModel::takeOverState(const std::vector<std::string> &lines)
    {
        std::map<std::string, std::string> values;
        std::map<std::string, std::vector<Record>> lists;
        for (const std::string &l : lines)
        {
            Record r;
            if (!svc::parseRecord(l, r)) continue;
            if (r.name.empty() || r.name == "setting") for (const auto &f : r.fields) values[f.first] = f.second;
            else lists[r.name].push_back(std::move(r));
        }
        mValues = std::move(values);
        mLists = std::move(lists);
        const bool wasReady = mService == Service::Ready;
        mService = Service::Ready;
        for (const Record &t : rows("takes"))
        {
            Files &f = mFiles[t.text("name")];
            // The list says which versions there are: a file nobody told us about makes ours old.
            std::string mine;
            for (const Record &v : f.variants) mine += (mine.empty() ? "" : ",") + v.text("kind");
            if (f.known && mine != t.text("variants")) f.stale = true;
        }
        // Nothing announces a missing sound, so the state after a take is what tells.
        if (!mSavedTake.empty() && text("audio") != "off" && !text("audio_reason").empty()) say(mSavedTake + " has no sound: " + text("audio_reason"), true);
        mSavedTake.clear();
        // Read again and the same but for its running numbers: nothing to draw (R-CAM-16).
        std::string same;
        static const std::vector<std::string> running{"timecode", "elapsed_s", "frames", "drops", "buffer_percent", "disk_free_gb", "time_left_s", "audio_left", "audio_right"};
        for (const std::string &l : lines) if (!has(running, upTo(l, "="))) same += l + "\n";
        if (wasReady && same == mSame) { ++mTicks; return; }
        mSame = std::move(same);
        changed();
    }
    void CameraModel::event(const std::string &, const svc::Event &e)
    {
        mSame.clear();  // what is shown may now differ from the last state
        const std::string take = e.text("take");
        if (e.name == "setting.changed")
        {
            mValues[e.text("key")] = e.text("value");
            changed();
            readState(true);
            return;
        }
        if (e.name == "job.progress")
        {
            for (Record &j : rows("jobs"))
                if (j.text("id") == e.text("job"))
                    for (auto &f : j.fields)
                    {
                        if (f.first == "progress") f.second = e.text("progress");
                        if (f.first == "state") f.second = e.text("phase") == "check" ? "checking" : "running";
                    }
            changed();
            return;
        }
        if (startsWith(e.name, "play."))  // the page of the player follows at once; what went wrong comes as an error too
        {
            const bool off = e.name == "play.stopped";
            mValues["play_state"] = off ? "off" : e.text("state");
            mValues["play_take"] = off ? "" : take;
            mValues["play_variant"] = off ? "" : e.text("variant");
            mValues["play_note"] = off ? "" : e.text("note");
            if (off) mScrubbing = mSeekOpen = false, mSeekNext = -1;
            changed();
            readState(false);
            return;
        }
        if (e.name == "rejected" || e.name == "setting.ignored" || e.name == "client.dropped" || startsWith(e.name, "frame.")) return;

        if (e.name == "error") say(e.text("message"), true);
        else if (e.name == "recording.failed") say(e.text("error"), true);
        else if (e.name == "recording.stopped" && e.text("reason") != "user") say("The recording of " + take + " ended: " + e.text("reason"), true);
        else if (e.name == "photo.failed") { mPhotoBusy = false; say(e.text("error"), true); }
        else if (e.name == "job.failed") say(take + ": " + e.text("error"), true);
        else if (e.name == "job.verified" && !e.flag("ok")) say(take + ": " + e.text("detail"), true);
        else if (e.name == "disk.tested") say("The disk writes " + format("%.0f", e.number("mb_per_s")) + " MB/s.");
        else if (e.name == "take.saved")
        {
            const bool photo = e.text("kind") == "photo";
            if (photo) mPhotoBusy = false;
            say((photo ? "Photo saved: " : "Take saved: ") + take);
            if (!photo) mSavedTake = take;
        }
        else if (e.name == "job.done" && e.text("op") == "export") say("Exported: " + take + kDot + versionName(e.text("target")));
        else if (e.name == "marker.added") say("Marker at " + e.text("timecode"));

        if (e.name == "recording.started") mValues["recording"] = "true", changed();
        if (e.name == "recording.stopped") mValues["recording"] = "false", mValues["finishing"] = "true", changed();
        if (!take.empty() && mFiles.count(take)) mFiles[take].stale = true;
        if (e.name == "sources.changed") mModesOf.clear();
        readState(true);
    }

    void CameraModel::send(const std::string &line) { mAsks.push_back({kVideo, line}); }

    /** One change at a time for each key; of what comes in between only the last is sent. */
    void CameraModel::set(const std::string &key, const std::string &value, const std::string &also)
    {
        const auto w = mWanted.find(key);
        if (w != mWanted.end()) { w->second.next = value; w->second.hasNext = true; changed(); return; }
        mWanted[key] = {value, "", false};
        send(key == "source" ? "source " + quoteValue(value) : "set " + key + "=" + quoteValue(value) + also);
        changed();
    }

    void CameraModel::reply(const std::string &, const std::string &line, const svc::Result &r)
    {
        if (startsWith(line, "state"))
        {
            mStateAsked = false;
            if (r.ok) takeOverState(r.lines);
            return;
        }
        if (startsWith(line, "get "))
        {
            mFastOpen = std::max(0, mFastOpen - 1);
            Record v;
            if (!r.ok || r.lines.empty() || !svc::parseRecord(r.lines[0], v) || v.fields.empty()) return;
            std::string &now = mValues[v.fields[0].first];
            if (now != v.fields[0].second) { now = v.fields[0].second; ++mTicks; }
            return;
        }
        if (startsWith(line, "source show"))
        {
            mModes.clear();
            for (const std::string &l : r.lines) { Record m; if (svc::parseRecord(l, m)) mModes.push_back(m); }
            changed();
            return;
        }
        if (startsWith(line, "take show "))
        {
            mShowsOpen = std::max(0, mShowsOpen - 1);
            const std::string name = line.substr(10);
            for (auto &f : mFiles)
            {
                if (quoteValue(f.first) != name) continue;
                f.second.asked = false;
                f.second.known = true;
                if (!r.ok) break;  // it has just been removed; the next state says so
                f.second.variants.clear();
                f.second.markers.clear();
                for (const std::string &l : r.lines)
                {
                    Record v;
                    if (!svc::parseRecord(l, v)) continue;
                    if (v.name == "take") f.second.source = v.text("source");
                    if (v.name == "variant") f.second.variants.push_back(v);
                    if (v.name == "marker") f.second.markers.push_back(v);
                }
                changed();
                break;
            }
            return;
        }

        if (startsWith(line, "play seek "))
        {
            mSeekOpen = false;
            if (r.ok && mSeekNext >= 0) { const double to = mSeekNext; mSeekNext = -1; seek(to); }
            return;  // a take that has just ended or was stopped: nothing to say
        }
        if (startsWith(line, "play start ")) { mPlayAsked.clear(); changed(); }

        // what a finger asked for
        if (!r.ok) say(r.error, true);  // the service's words, whole (R-CAM-11)
        else readState(false);
        const std::string verb = startsWith(line, "source ") ? "source" : startsWith(line, "set ") ? line.substr(4, line.find('=') - 4) : "";
        const auto w = mWanted.find(verb);
        if (w != mWanted.end())
        {
            const Wanted was = w->second;
            mWanted.erase(w);
            if (was.hasNext && was.next != was.value) set(verb, was.next);
            readState(true);
            changed();
        }
        if (startsWith(line, "photo") && !r.ok) { mPhotoBusy = false; changed(); }
        if (line == mPressed) { mPressed.clear(); changed(); }
        if (startsWith(line, "lut add ") && r.ok)
            for (const std::string &l : r.lines)
            {
                Record v;
                if (svc::parseRecord(l, v) && v.has("id")) set("lut", v.text("id"));
            }
    }

    void CameraModel::tick(double nowMs)
    {
        mNow = nowMs;
        if (mStrip.serial && nowMs >= mStripUntil) dismiss();
        if (mAgain) { mAgain = false; mAgainAt = nowMs + kSettleMs; }
        if (mAgainAt >= 0 && nowMs >= mAgainAt) { mAgainAt = -1; mStateDue = true; }
        if (mService == Service::Ready && mFront == Front::Gallery && nowMs - mListAt >= kListMs) { mListAt = nowMs; mStateDue = true; }
        if (mService != Service::Ready || mFront == Front::Nothing || mFastOpen > 0) return;
        std::vector<const char *> keys;
        if (recording() && nowMs - mFastAt >= kFastMs)  // the timecode is on the page only with a take
        {
            mFastAt = nowMs;
            keys = {"timecode", "elapsed_s", "drops", "buffer_percent"};
        }
        if (nowMs - mSlowAt >= kSlowMs)
        {
            mSlowAt = nowMs;
            for (const char *k : {"disk_free_gb", "time_left_s"}) keys.push_back(k);
        }
        for (const char *k : keys) { send(std::string("get ") + k); ++mFastOpen; }
    }
    std::vector<feed::Ask> CameraModel::take()
    {
        if (mStateDue && !mStateAsked)
        {
            mStateDue = false;
            mStateAsked = true;
            send("state --full");
        }
        if (mService == Service::Ready)
        {
            if (mModesOf != text("source"))
            {
                mModesOf = text("source");
                send("source show " + quoteValue(mModesOf));
            }
            // The newest first: they are the ones that are looked at.
            const auto &takes = rows("takes");
            for (size_t i = takes.size(); i-- > 0 && mShowsOpen < kShowsAtOnce;)
            {
                Files &f = mFiles[takes[i].text("name")];
                if (f.asked || (f.known && !f.stale)) continue;
                f.asked = true;
                f.stale = false;
                ++mShowsOpen;
                send("take show " + quoteValue(takes[i].text("name")));
            }
        }
        std::vector<feed::Ask> out;
        out.swap(mAsks);
        return out;
    }
    std::vector<std::string> CameraModel::toasts()
    {
        std::vector<std::string> out;
        out.swap(mToasts);
        return out;
    }
    void CameraModel::say(const std::string &text, bool error)
    {
        // The shell's toast is one line and lies over everything: a reason may be longer, and a take may be running.
        if (!error && !recording()) mToasts.push_back(text);
        else if (error || !mStrip.error)  // news does not push a reason away
        {
            mStrip = {text, error, ++mSaid};
            mStripUntil = mNow + (error ? kErrorMs : kNewsMs);
        }
        changed();
    }

    // ── the live page ────────────────────────────────────────────────────────────────────────
    Live CameraModel::live() const
    {
        Live l;
        l.recording = recording();
        l.finishing = flag("finishing");
        l.modeLocked = l.recording || l.finishing;
        l.photoBusy = mPhotoBusy;
        // A take somebody else started shows itself as what it is.
        const Record *running = l.modeLocked ? row("takes", "name", text("take")) : nullptr;
        const std::string mode = running ? running->text("kind") : shown("mode");
        l.mode = mPhoto && !l.modeLocked ? Mode::Photo : mode == "raw" ? Mode::Raw : Mode::Video;
        l.button = l.finishing ? "Writing the take\xE2\x80\xA6" : l.recording ? "Stop recording" : l.mode == Mode::Photo ? "Take photo" : "Record";
        l.buttonEnabled = mService == Service::Ready && !l.finishing && !mPhotoBusy && mPressed.empty() && (l.recording || flag("available"));
        l.source = sourceName(text("source"));
        if (number("width") > 0) l.format = text("width") + " \xC3\x97 " + text("height") + kDot + text("fps") + kDot + text("format");
        l.clock = text("timecode");
        if (l.recording) l.elapsed = durationText(number("elapsed_s"));
        l.dropped = l.recording ? text("drops") : "0";
        if (l.mode != Mode::Photo) l.dataRate = format(number("data_rate_mb") >= 10 ? "%.0f MB/s" : "%.1f MB/s", number("data_rate_mb"));
        l.room = l.mode == Mode::Photo ? format("%.0f GB", number("disk_free_gb")) : roomText(number("time_left_s"));
        const auto &takes = rows("takes");
        for (size_t i = takes.size(); i-- > 0 && l.thumb.empty();) l.thumb = takes[i].text("thumb");
        const bool corrected = number("exposure") != 0 || number("contrast") != 1 || number("saturation") != 1 || number("temperature") != 0 || number("tint") != 0;
        const std::string lut = text("lut");
        if ((!lut.empty() && lut != "none") || corrected)
        {
            const Record *r = row("luts", "id", lut);
            l.look = "Look: " + (r ? upTo(upTo(r->text("name"), " to "), " (") + (corrected ? " + correction" : "") : "correction");
            l.look += kDot + (flag("look_burn") && l.mode != Mode::Raw ? "recorded too" : l.mode == Mode::Raw ? "saved beside the raw" : "viewfinder only");
        }
        if (!flag("available")) l.blocked = text("reason").empty() ? "The source cannot be used." : text("reason");
        else if (flag("capturing") && !flag("signal")) l.blocked = "No signal from " + sourceName(text("source")) + ".";
        l.previewPath = text("preview_path");
        l.overlay = text("overlay");
        const std::string g = mOwn.at("guide");
        l.guide = g == "2.39" ? 2.39 : g == "1.78" ? 16.0 / 9 : g == "1" ? 1.0 : 0.0;
        const auto on = [&](const char *k) { return mOwn.at(k) == "true"; };
        l.safe = on("safe"); l.grid = on("grid"); l.histogram = on("histogram"); l.waveform = on("waveform"); l.sound = on("sound") && text("audio") != "off" && l.mode != Mode::Photo; l.tally = on("tally");
        l.buffer = std::clamp(number("buffer_percent") / 100, 0.0, 1.0);
        return l;
    }

    void CameraModel::setMode(Mode m)
    {
        if (recording() || flag("finishing")) return;
        if (mPhoto != (m == Mode::Photo)) { mPhoto = m == Mode::Photo; changed(); }
        const std::string mode = m == Mode::Raw ? "raw" : "video";
        if (m != Mode::Photo && shown("mode") != mode) set("mode", mode);
    }
    void CameraModel::press()
    {
        const Live l = live();
        if (!l.buttonEnabled) return;
        if (l.recording) mPressed = "record stop";
        else if (l.mode == Mode::Photo) { mPressed = "photo"; mPhotoBusy = true; }
        else mPressed = std::string("record start mode=") + (l.mode == Mode::Raw ? "raw" : "video");
        send(mPressed);
        changed();
    }
    void CameraModel::marker() { if (recording()) send("marker add"); }

    // ── the side panel ───────────────────────────────────────────────────────────────────────
    Row CameraModel::choice(const std::string &id, const std::string &title, std::vector<Option> options, const std::string &sub) const
    {
        Row r;
        r.id = id;
        r.title = title;
        r.sub = sub;
        r.kind = Kind::Choice;
        const auto own = mOwn.find(id);
        r.current = own != mOwn.end() ? own->second : shown(id, &r.pending);
        r.options = std::move(options);
        return r;
    }
    Row CameraModel::slider(const std::string &id, const std::string &title, double lo, double hi, double step, const std::string &unit) const
    {
        Row r;
        r.id = id;
        r.title = title;
        r.kind = Kind::Slider;
        r.number = std::atof(shown(id, &r.pending).c_str());
        r.min = lo; r.max = hi; r.step = step;
        const bool sign = lo < 0;
        r.value = format(sign && r.number != 0 ? (step < 1 ? "%+.1f" : "%+.0f") : step < 0.1 ? "%.2f" : step < 1 ? "%.1f" : "%.0f", r.number) + unit;
        return r;
    }
    Row CameraModel::toggle(const std::string &id, const std::string &title, const std::string &sub) const
    {
        Row r = choice(id, title, {}, sub);
        r.kind = Kind::Switch;
        return r;
    }
    std::string CameraModel::about(Tab t) const
    {
        if (t == Tab::Look) return "Changes the viewfinder. Raw and lossless takes are never altered.";
        if (t == Tab::Monitor) return "Drawn on the viewfinder only.";
        return recording() || flag("finishing") ? "What is dimmed waits until the take has ended." : "Only what this source offers can be chosen.";
    }
    std::vector<Row> CameraModel::panel(Tab t) const
    {
        std::vector<Row> r;
        if (mService != Service::Ready) return r;
        if (t == Tab::Settings) settingsRows(r);
        else if (t == Tab::Look) lookRows(r);
        else monitorRows(r);
        return r;
    }

    void CameraModel::settingsRows(std::vector<Row> &out) const
    {
        const Live l = live();
        const std::string locked = "Not while a take is recorded.";

        // ── the source and its format: only what `source show` says fits together ──
        std::vector<Option> o;
        std::string why;
        for (const Record &s : rows("sources"))
        {
            o.push_back({s.text("id"), s.text("name"), s.flag("available")});
            if (!s.flag("available")) why += (why.empty() ? "" : " ") + s.text("name") + ": " + s.text("reason") + ".";
        }
        Row source = choice("source", "Source", o, l.modeLocked ? locked : why);
        source.kind = Kind::Chips;
        source.enabled = !l.modeLocked;
        out.push_back(source);

        const std::string pixels = shown("pixels"), size = shown("size");
        std::vector<std::string> allPixels, allSizes, allRates;
        for (const Record &m : mModes)
        {
            const std::string p = m.text("pixels"), s = m.text("size");
            if (!has(allPixels, p)) allPixels.push_back(p);
            if (pixels != "auto" && p != pixels) continue;
            if (!has(allSizes, s)) allSizes.push_back(s);
            // With no size chosen, the rates of the size in use.
            if (s != (size == "auto" ? text("width") + "x" + text("height") : size)) continue;
            for (const std::string &f : split(m.text("rates"))) if (!has(allRates, f)) allRates.push_back(f);
        }
        std::stable_sort(allSizes.begin(), allSizes.end(), [](const std::string &a, const std::string &b) {
            const auto area = [](const std::string &s) { return std::atof(s.c_str()) * std::atof(s.c_str() + std::min(s.size(), s.find('x') + 1)); };
            return area(a) > area(b);
        });
        const auto list = [&](const char *id, const char *title, const std::vector<std::string> &values, const std::string &now, bool isSize) {
            std::vector<Option> v{{"auto", "Auto"}};
            for (const std::string &s : values) v.push_back({s, isSize ? sizeText(s) : s});
            Row r = choice(id, title, v);
            r.kind = Kind::Chips;
            r.enabled = !l.modeLocked;
            if (r.current == "auto") r.value = now;
            if (l.modeLocked) r.sub = locked;
            out.push_back(r);
        };
        const bool open = number("width") > 0;
        list("size", "Size", allSizes, open ? text("width") + " \xC3\x97 " + text("height") : "", true);
        list("rate", "Frames / s", allRates, open ? text("fps") : "", false);
        list("pixels", "Pixel format", allPixels, text("format"), false);

        // ── what the mode writes ──
        if (l.mode == Mode::Photo)
        {
            Row r;
            r.id = "stored";
            r.title = "Stored as";
            r.sub = "The picture in full size, and the frame exactly as the source delivered it.";
            r.value = "PNG + .arh";
            out.push_back(r);
        }
        else if (l.mode == Mode::Video)
        {
            const auto any = [&](const char *key, const std::string &v) {
                for (const Record &c : rows("coders")) if (c.text(key) == v && c.flag("available")) return true;
                return false;
            };
            const bool rock = any("engine", "rockchip");
            out.push_back(choice("codec", "Coding", {{"auto", "Auto"}, {"h264", "H.264", any("codec", "h264")}, {"h265", "H.265", any("codec", "h265")}}));
            std::string no;
            for (const Record &c : rows("coders")) if (c.text("engine") == "rockchip" && !c.flag("available")) no = "Video chip: " + c.text("reason") + ".";
            out.push_back(choice("coder", "Made by", {{"auto", "Auto"}, {"rockchip", "Video chip", rock}, {"software", "Processor"}}, no));
            Row b = slider("bitrate", "Bitrate", 1, 400, 1, " Mbit/s");
            b.log = true;
            out.push_back(b);
            out.push_back(choice("container", "File", {{"mov", "MOV"}, {"mkv", "MKV"}, {"mp4", "MP4"}}, "MOV and MKV keep the sound uncompressed."));
        }
        else
        {
            Row r;
            r.id = "stored";
            r.title = "Stored as";
            r.sub = "Each frame exactly as the source delivers it.";
            r.value = text("format") + kDot + ".arh";
            out.push_back(r);
            const auto can = [&](const char *c) { const Record *x = row("coders", "codec", c); return x && x->flag("available"); };
            out.push_back(choice("lossless", "Lossless copy", {{"off", "Off"}, {"magicyuv", "MagicYUV", can("magicyuv")}, {"ffv1", "FFV1", can("ffv1")}},
                                 "MagicYUV is 3 to 4 times faster to make and to play than FFV1, and about 20 % bigger."));
            if (shown("lossless") != "off")
            {
                out.push_back(choice("lossless_when", "Make it", {{"during", "While recording"}, {"after", "Afterwards"}}));
                out.push_back(toggle("raw_remove", "Delete checked raw", "After every frame and sample of the copy is compared."));
            }
            Row w;
            w.id = "buffer";
            w.title = "Write buffer";
            w.sub = "Holds 2 s when the disk stalls.";
            w.kind = Kind::Buffer;
            w.number = l.buffer;
            out.push_back(w);
        }

        // ── sound ──
        if (l.mode != Mode::Photo)
        {
            std::vector<Option> a{{"off", "Off"}};
            for (const Record &s : rows("audio_sources")) a.push_back({s.text("id"), upTo(s.text("name"), " (")});
            Row r = choice("audio", "Sound", a, l.modeLocked && text("audio_reason").empty() ? locked : text("audio_reason"));
            r.kind = Kind::Chips;
            r.enabled = !l.modeLocked;
            out.push_back(r);
            if (shown("audio") != "off")
            {
                Row m;
                m.id = "level";
                m.title = "Level";
                m.kind = Kind::Sound;
                out.push_back(m);
            }
        }

        // ── slate and timecode ──
        const auto field = [&](const char *id, const char *title, const char *hint, int longest, bool digits) {
            Row r;
            r.id = id;
            r.title = title;
            r.kind = Kind::Field;
            r.value = shown(id, &r.pending);
            r.placeholder = hint;
            r.maxLength = longest;
            r.digits = digits;
            out.push_back(r);
        };
        if (l.mode != Mode::Photo)
        {
            field("scene", "Slate: scene", "12A", 16, false);
            field("shot", "Slate: shot", "3", 16, false);
            field("take_number", "Slate: take", "1", 3, true);
            out.push_back(toggle("slate_auto", "Count takes", "The next take gets the next number."));
        }
        out.push_back(choice("timecode_mode", "Timecode", {{"time_of_day", "Time of day"}, {"free_run", "Free run"}}));

        // ── the disk ──
        Row d;
        d.id = "disktest";
        d.title = "Disk";
        d.sub = text("takes_path") + (number("disk_speed_mb") > 0 ? "\nWrites " + format("%.0f", number("disk_speed_mb")) + " MB/s." : "\nIts speed has not been measured.");
        if (!l.dataRate.empty()) d.sub += " This format makes " + l.dataRate + ".";
        if (l.modeLocked) d.sub += "\n" + locked;
        d.kind = Kind::Button;
        d.value = "Measure";
        d.enabled = !l.modeLocked;
        out.push_back(d);
    }

    void CameraModel::lookRows(std::vector<Row> &out) const
    {
        std::vector<Option> o{{"none", "None"}};
        bool builtin = false;
        for (const Record &r : rows("luts"))
        {
            builtin = builtin || r.flag("builtin");
            o.push_back({r.text("id"), r.flag("builtin") ? upTo(r.text("name"), " to ") : r.text("name")});
        }
        o.push_back({"file", "From a file\xE2\x80\xA6", !recording()});
        Row lut = choice("lut", "LUT", o, builtin ? "The built-in ones are approximations." : "");
        lut.kind = Kind::Chips;
        out.push_back(lut);
        out.push_back(slider("exposure", "Exposure", -4, 4, 0.1, " EV"));
        out.push_back(slider("temperature", "Temperature", -100, 100, 1, ""));
        out.push_back(slider("tint", "Tint", -100, 100, 1, ""));
        out.push_back(slider("contrast", "Contrast", 0, 2, 0.01, ""));
        out.push_back(slider("saturation", "Saturation", 0, 2, 0.01, ""));
        out.push_back(choice("look_burn", "Applies to", {{"false", "Viewfinder"}, {"true", "Recording too"}},
                             "\"Recording too\" is for photos and coded files. A raw take and its lossless copy are never altered: the look is saved beside them."));
        Row r;
        r.id = "reset";
        r.title = "Clear the look";
        r.kind = Kind::Button;
        r.value = "Reset";
        out.push_back(r);
    }

    void CameraModel::monitorRows(std::vector<Row> &out) const
    {
        out.push_back(choice("guide", "Frame guide", {{"off", "Off"}, {"2.39", "2.39"}, {"1.78", "16:9"}, {"1", "1:1"}}));
        out.push_back(toggle("safe", "Safe areas", "90 % for action, 80 % for titles."));
        out.push_back(toggle("grid", "Grid", "Thirds."));
        Row o = choice("overlay", "Exposure and focus", {{"off", "Off"}, {"false_color", "False colour"}, {"zebra", "Zebra"}, {"peaking", "Peaking"}},
                       "Drawn on this picture only, never on a take.");
        o.kind = Kind::Chips;
        out.push_back(o);
        if (shown("overlay") == "zebra") out.push_back(slider("zebra_level", "Zebra from", 1, 100, 1, " %"));
        out.push_back(toggle("histogram", "Histogram", "Measured before the look."));
        out.push_back(toggle("waveform", "Waveform", "Brightness from left to right."));
        out.push_back(toggle("sound", "Sound level", shown("audio") == "off" ? "Sound is off: choose one in Settings." : "Peaks, left and right."));
        out.push_back(toggle("tally", "Tally", "A red frame while recording."));
    }

    void CameraModel::pick(const std::string &id, const std::string &value)
    {
        const auto own = mOwn.find(id);
        if (own != mOwn.end())
        {
            if (own->second != value) { own->second = value; changed(); }
            return;
        }
        if (id == "disktest") { send("disk test"); say("Measuring the disk\xE2\x80\xA6"); return; }
        if (id == "reset")
        {
            send("set lut=none exposure=0 contrast=1 saturation=1 temperature=0 tint=0");
            return;
        }
        if (id == "lut" && value == "file")
        {
            app::Context::Question q;
            q.name = "lut";
            q.title = "Add a LUT";
            q.body = "The path of a .cube file. Choosing it by touch comes with the Files app.";
            q.ok = "Add";
            q.asksText = true;
            q.placeholder = "/media/card/look.cube";
            ask(q);
            return;
        }
        if (value == shown(id)) return;
        if (id != "size" && id != "pixels") { set(id, value); return; }

        // A size or a pixel format may not have the chosen rate or size: what no longer fits goes back to auto.
        const std::string pixels = id == "pixels" ? value : shown("pixels"), size = id == "size" ? value : shown("size"), rate = shown("rate");
        bool sizeFits = size == "auto", rateFits = rate == "auto";
        for (const Record &m : mModes)
        {
            if (pixels != "auto" && m.text("pixels") != pixels) continue;
            if (m.text("size") == size) sizeFits = true;
            if ((size == "auto" || m.text("size") == size) && has(split(m.text("rates")), rate)) rateFits = true;
        }
        set(id, value, std::string(sizeFits ? "" : " size=auto") + (rateFits ? "" : " rate=auto"));
    }

    // ── the gallery ──────────────────────────────────────────────────────────────────────────
    static std::string dayName(const std::string &day, const std::string &today)
    {
        static const char *const months[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
        if (day == today) return "Today";
        int y = 0, m = 0, d = 0;
        if (std::sscanf(day.c_str(), "%d-%d-%d", &y, &m, &d) != 3 || m < 1 || m > 12) return day;
        return std::to_string(d) + " " + months[m - 1] + (day.compare(0, 4, today, 0, 4) == 0 ? "" : " " + std::to_string(y));
    }
    static bool active(const std::string &state) { return state == "queued" || state == "running" || state == "checking" || state == "retrying"; }

    static JobLine jobLine(const Record &j)
    {
        JobLine l;
        const std::string op = j.text("op"), state = j.text("state"), error = j.text("error"), target = versionName(j.text("target"));
        const std::string what = op == "copy" ? target + " copy" : op == "check" ? "Check of " + target : op == "export" ? "Export of " + target : op == "repair" ? "Repair" : target;
        l.id = (int)j.number("id");
        l.progress = std::clamp(j.number("progress"), 0.0, 1.0);
        l.running = active(state);
        l.failed = state == "failed" || state == "cancelled";
        const std::string percent = format("%.0f %%", std::floor(l.progress * 100));
        if (state == "queued") l.text = what + kDot + "waits its turn";
        else if (state == "running") l.text = what + kDot + percent;
        else if (state == "checking") l.text = "Comparing every frame, byte for byte" + kDot + percent;
        else if (state == "retrying") l.text = what + kDot + "try " + j.text("attempt") + " of 3 follows" + kDot + error;
        else if (state == "cancelled") l.text = what + kDot + "stopped";
        else l.text = what + " failed" + kDot + error;
        return l;
    }

    Take CameraModel::takeOf(const Record &t) const
    {
        Take v;
        v.name = t.text("name");
        v.note = t.text("note");
        v.thumb = t.text("thumb");
        v.good = t.flag("good");
        v.recording = t.text("state") == "recording";
        const bool photo = t.text("kind") == "photo";
        v.photo = photo;
        const auto f = mFiles.find(v.name);
        const Files *files = f != mFiles.end() && f->second.known ? &f->second : nullptr;

        if (files && !files->source.empty()) v.info = sourceName(files->source) + kDot;
        v.info += t.text("width") + " \xC3\x97 " + t.text("height");
        if (!photo) v.info += kDot + t.text("fps") + kDot + (v.recording ? "being recorded" : durationText(t.number("duration_s")));
        if (t.text("state") == "recovered") v.info += kDot + "repaired after a cut";
        if (t.number("drops") > 0) v.info += kDot + t.text("drops") + " frames dropped";

        for (const std::string &kind : split(t.text("variants")))
        {
            Version n;
            n.kind = kind;
            n.label = versionName(kind);
            if (files) for (const Record &r : files->variants)
                if (r.text("kind") == kind)
                {
                    n.size = r.number("bytes") > 0 ? bytesText(r.number("bytes")) : "";
                    n.checked = r.text("checked") == "yes";
                }
            v.versions.push_back(n);
        }
        // The newest job for each result; an older failure that was done again is history.
        std::map<std::string, const Record *> last;
        for (const Record &j : rows("jobs")) if (j.text("take") == v.name) last[j.text("op") + ">" + j.text("target")] = &j;
        bool busy = false;
        for (const Record &j : rows("jobs"))
            if (j.text("take") == v.name && last[j.text("op") + ">" + j.text("target")] == &j && j.text("state") != "done")
            {
                v.jobs.push_back(jobLine(j));
                busy = busy || active(j.text("state"));
            }
        const std::vector<std::string> kinds = split(t.text("variants"));
        const bool raw = has(kinds, "raw"), copy = has(kinds, "magicyuv") || has(kinds, "ffv1");
        v.canCopy = raw && !copy && !photo && !busy && !v.recording;
        v.canCheck = raw && copy && !busy && !v.recording;

        v.more = "Starts at " + t.text("timecode");
        if (!t.text("scene").empty() || !t.text("shot").empty()) v.more += kDot + "scene " + t.text("scene") + ", shot " + t.text("shot") + ", take " + t.text("number");
        if (files) for (const Record &m : files->markers) v.markers.push_back(m.text("timecode") + (m.text("label").empty() ? "" : " " + m.text("label")));
        v.day = t.text("created").substr(0, 10);
        return v;
    }
    std::vector<Take> CameraModel::gallery() const
    {
        std::string now = today;
        if (now.empty())
        {
            const time_t t = ::time(nullptr);
            tm l{};
            ::localtime_r(&t, &l);
            char b[16];
            std::strftime(b, sizeof b, "%Y-%m-%d", &l);
            now = b;
        }
        std::vector<Take> out;
        const auto &takes = rows("takes");
        for (size_t i = takes.size(); i-- > 0;)
        {
            out.push_back(takeOf(takes[i]));
            out.back().day = dayName(out.back().day, now);
        }
        return out;
    }

    // ── questions ────────────────────────────────────────────────────────────────────────────
    void CameraModel::ask(const app::Context::Question &q)
    {
        if (recording()) return;  // R-CAM-7
        mQuestion = q;
        mAskNow = true;
        changed();
    }
    bool CameraModel::question(app::Context::Question &out)
    {
        if (!mAskNow) return false;
        mAskNow = false;
        if (recording()) return false;  // it began in the meantime
        out = mQuestion;
        return true;
    }

    void CameraModel::act(const std::string &name, const std::string &what, int job)
    {
        if (what == "retry") { send("job retry " + std::to_string(job)); return; }
        if (what == "cancel") { send("job cancel " + std::to_string(job)); return; }
        const Record *t = row("takes", "name", name);
        if (!t) return;
        if (what == "play") { play(name); return; }
        const std::string id = quoteValue(name);
        const std::vector<std::string> kinds = split(t->text("variants"));
        app::Context::Question q;
        q.name = what;
        if (what == "good") send("take note " + id + " good=" + (t->flag("good") ? "false" : "true"));
        else if (what == "copy") send("take convert " + id + " to=" + (text("lossless") == "ffv1" ? "ffv1" : "magicyuv"));
        else if (what == "check") send("take check " + id);
        else if (what == "rename")
        {
            q.title = "Rename the take";
            q.body = "Its files are renamed with it.";
            q.ok = "Rename";
            q.asksText = true;
            q.value = name;
        }
        else if (what == "note")
        {
            q.title = "Note";
            q.body = name;
            q.ok = "Save";
            q.asksText = true;
            q.value = t->text("note");
            q.placeholder = "What is good or wrong in it";
        }
        else if (what == "export")
        {
            q.title = "Export to a folder";
            q.body = "Every version is copied. The folder must exist; choosing it by touch comes with the Files app.";
            q.ok = "Export";
            q.asksText = true;
            q.value = mFolder;
            q.placeholder = "/media/card";
        }
        else if (what == "convert")
        {
            q.title = "Make another version";
            q.body = name;
            mAnswers.clear();
            const auto offer = [&](const std::string &label, const std::string &args) { q.options.push_back(label); mAnswers.push_back(args); };
            const int h = (int)t->number("height"), small = h > 1080 ? 1080 : h / 2;
            offer("H.264", "to=h264");
            if (small >= 64) offer("H.264, " + std::to_string(small) + " rows", "to=h264 height=" + std::to_string(small));
            offer("H.265", "to=h265");
            if (has(kinds, "raw"))
            {
                offer("MagicYUV, lossless", "to=magicyuv");
                offer("FFV1, lossless", "to=ffv1");
            }
        }
        else if (what == "remove")
        {
            mAbout = name;
            if (kinds.size() < 2) { askRemove(""); return; }
            q.title = "Remove from " + name;
            mAnswers.clear();
            q.options.push_back("The whole take");
            mAnswers.push_back("");
            for (const Version &v : takeOf(*t).versions)
            {
                if (q.options.size() == 6) break;
                q.options.push_back("Only " + v.label + (v.size.empty() ? "" : kDot + v.size));
                mAnswers.push_back(v.kind);
            }
        }
        if (q.title.empty()) return;
        mAbout = name;
        ask(q);
    }
    // ── the player ───────────────────────────────────────────────────────────────────────────
    Playing CameraModel::playing() const
    {
        Playing p;
        const std::string state = text("play_state");
        const bool there = !state.empty() && state != "off";
        p.on = mService == Service::Ready && (there || !mPlayAsked.empty()) && !recording();
        if (!p.on) return p;
        p.take = mPlayAsked.empty() ? text("play_take") : mPlayAsked;
        p.state = mPlayAsked.empty() ? state : "loading";
        const std::string kind = text("play_variant");
        p.version = versionName(kind);
        p.note = text("play_note");
        p.frames = (int64_t)number("play_frames");
        p.fps = number("play_fps");
        if (const Record *t = row("takes", "name", p.take))
        {
            p.photo = t->text("kind") == "photo";
            p.choice = split(t->text("variants")).size() > 1;
            if (p.frames <= 0 || !mPlayAsked.empty()) { p.frames = p.photo ? 1 : (int64_t)t->number("frames"); p.fps = t->number("fps"); }
        }
        return p;
    }
    void CameraModel::play(const std::string &take, const std::string &variant, double from, bool paused)
    {
        if (recording() || !mPlayAsked.empty()) return;
        mPlayAsked = take;
        mScrubbing = mSeekOpen = false;
        mSeekNext = -1;
        send("play start " + quoteValue(take) + (variant.empty() ? "" : " variant=" + variant) + (from > 0 ? " from=" + format("%.3f", from) : "") + (paused ? " --paused" : ""));
        changed();
    }
    void CameraModel::playOrPause()
    {
        const Playing p = playing();
        if (!p.on || p.photo) return;
        send(p.runs() ? "play pause" : "play resume");
    }
    void CameraModel::step(int frames) { if (playing().on) send("play step " + std::to_string(frames)); }
    void CameraModel::playStop() { if (playing().on) send("play stop"); }
    void CameraModel::seek(double seconds)
    {
        if (mSeekOpen) { mSeekNext = seconds; return; }
        mSeekOpen = true;
        send("play seek " + format("%.3f", std::max(0.0, seconds)));
    }
    void CameraModel::scrub(Scrub phase, double seconds)
    {
        const Playing p = playing();
        if (!p.on) return;
        if (phase == Scrub::Begin)
        {
            mScrubbing = true;
            mScrubRan = p.runs();
            if (mScrubRan) send("play pause");
        }
        if (!mScrubbing) return;
        seek(seconds);
        if (phase != Scrub::End) return;
        mScrubbing = false;
        if (mScrubRan) send("play resume");
    }
    void CameraModel::askVersion(double seconds)
    {
        const Record *t = row("takes", "name", playing().take);
        if (!t) return;
        app::Context::Question q;
        q.name = "version";
        q.title = "Which version";
        q.body = t->text("name");
        mAnswers.clear();
        for (const Version &v : takeOf(*t).versions)
        {
            if (q.options.size() == 6) break;
            q.options.push_back(v.label + (v.size.empty() ? "" : kDot + v.size));
            mAnswers.push_back(v.kind);
        }
        mAbout = t->text("name");
        mPlayAt = seconds;
        ask(q);
    }
    void CameraModel::askRemove(const std::string &variant)
    {
        mAboutVariant = variant;
        app::Context::Question q;
        q.name = "removing";
        q.title = variant.empty() ? "Remove this take?" : "Remove the " + versionName(variant) + " version?";
        q.body = mAbout + (variant.empty() ? " and every version of it go from the disk." : ": this version goes from the disk, the others stay.") + " This cannot be undone.";
        q.ok = "Remove";
        q.danger = true;
        ask(q);
    }
    void CameraModel::answered(const std::string &name, const std::string &answer)
    {
        if (name == "removing")
        {
            if (answer == "ok") send("take remove " + quoteValue(mAbout) + (mAboutVariant.empty() ? "" : " variant=" + mAboutVariant));
            return;
        }
        const int n = std::atoi(answer.c_str());
        if (n < 1 || (size_t)n > mAnswers.size()) return;  // cancel, refused
        const std::string chosen = mAnswers[(size_t)n - 1];
        if (name == "convert") send("take convert " + quoteValue(mAbout) + " " + chosen);
        if (name == "remove") askRemove(chosen);
        if (name == "version") play(mAbout, chosen, mPlayAt, !playing().runs());
    }
    void CameraModel::answeredText(const std::string &name, const std::string &value)
    {
        const std::string id = quoteValue(mAbout);
        if (name == "rename") { if (value != mAbout) send("take rename " + id + " " + quoteValue(value)); }
        else if (name == "note") send("take note " + id + " text=" + quoteValue(value));
        else if (name == "export") { mFolder = value; send("take export " + id + " " + quoteValue(value)); }
        else if (name == "lut") send("lut add " + quoteValue(value));
    }
}
}
