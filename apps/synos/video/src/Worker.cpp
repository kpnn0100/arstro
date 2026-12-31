#include "Worker.h"
#include "Coders.h"
#include "Source.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <map>
#include <sstream>
#include <sys/file.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace arstro
{
namespace video
{
    using svc::Pairs;
    // a coder that takes or gives nothing for a minute hangs; a test does not wait that long
    static const int kIdle = std::getenv("SYNOS_VIDEO_IDLE_MS") ? std::max(100, std::atoi(std::getenv("SYNOS_VIDEO_IDLE_MS"))) : 60000;
    static constexpr int kFlush = 300000;     // after its input ended

    static void say(const std::string &name, const Pairs &fields)
    {
        svc::Record r;
        r.name = name;
        for (const auto &f : fields) r.fields.emplace_back(f.first, f.second.text);
        const std::string line = svc::formatRecord(r) + "\n";
        (void)!::write(1, line.data(), line.size());
    }
    /** Twice a second. */
    class Progress
    {
    public:
        explicit Progress(const char *phase) : mPhase(phase), mStart(monotonicNs()), mLast(mStart) {}
        void at(uint64_t frames, uint64_t total)
        {
            const uint64_t now = monotonicNs();
            if (now - mLast < 500000000ull) return;
            mLast = now;
            say("progress", {{"phase", mPhase}, {"frames", frames}, {"total", std::max(frames, total)}, {"fps", (double)(uint64_t)((double)frames / ((double)(now - mStart) / 1e9) * 10) / 10}});
        }
    private:
        const char *mPhase;
        uint64_t mStart, mLast;
    };

    static bool flushed(const std::string &path)
    {
        const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd < 0) return false;
        const bool ok = ::fsync(fd) == 0;
        ::posix_fadvise(fd, 0, 0, POSIX_FADV_DONTNEED);  // so the check reads the disk, not the cache
        ::close(fd);
        return ok;
    }
    static std::string dirOf(const std::string &p) { const size_t s = p.rfind('/'); return s == std::string::npos ? "." : p.substr(0, s); }
    static uint64_t bytesOf(const std::string &p) { struct stat st{}; return ::stat(p.c_str(), &st) == 0 ? (uint64_t)st.st_size : 0; }
    /** Flushed, given its name, and the name flushed too. */
    static bool settle(const std::string &part, const std::string &out, std::string &error)
    {
        if (!flushed(part) || ::rename(part.c_str(), out.c_str()) != 0) { error = "cannot finish " + out + ": " + std::strerror(errno); return false; }
        flushed(dirOf(out));
        return true;
    }

    // ── frames into a coder ──────────────────────────────────────────────────────────────────
    /** Run `argv`, feed it the raw's frames as `planar` and its sound on descriptor 3. */
    static bool feed(const std::string &raw, bool follow, const Argv &argv, const std::string &planar, bool sound, uint64_t &frames, std::string &error)
    {
        ArhReader r;
        if (!r.open(raw, follow, error)) return false;
        const Layout &l = r.info().layout;
        Child c;
        SpawnPlan plan;
        plan.in = plan.err = true;
        plan.extra = sound;
        if (!spawn(argv, plan, c, error)) return false;
        ErrorTail tail;
        tail.start(c.err);
        c.err = -1;

        ArhReader audio;
        std::thread audioFeed;
        if (sound)
        {
            std::string ignored;
            if (!audio.open(raw, follow, ignored)) { error = ignored; endChild(c.pid, false); c.closeAll(); return false; }
            audioFeed = std::thread([&audio, fd = c.extra] {
                ArhChunk k;
                std::vector<uint8_t> b;
                while (audio.next(k))
                {
                    if (k.video) continue;
                    b.resize(k.size);
                    // it may wait long: the muxer takes sound only as fast as the picture is coded
                    if (!audio.read(k, b.data()) || !writeFull(fd, b.data(), b.size(), 600000)) break;
                }
                ::close(fd);
            });
            c.extra = -1;
        }

        std::vector<uint8_t> in(l.size), out(planarSize(planar, l.width, l.height));
        Progress progress("copy");
        ArhChunk k;
        bool repeated = false, ok = true;
        frames = 0;
        while (ok && r.nextFrame(k, repeated))
        {
            if (!repeated)
            {
                if (!r.read(k, in.data())) { ok = false; error = "cannot read " + raw; break; }
                toPlanar(l, in.data(), planar, out.data());
            }
            ok = writeFull(c.in, out.data(), out.size(), kIdle);
            if (ok) progress.at(++frames, r.estimateFrames());
        }
        ::close(c.in);
        c.in = -1;
        int code = 0;
        const bool stuck = !waitChild(c.pid, ok ? kFlush : 3000, code);
        if (stuck) endChild(c.pid, false);
        audio.stop = true;
        if (audioFeed.joinable()) audioFeed.join();
        c.closeAll();
        const std::string said = tail.finish();
        if (error.empty())
        {
            const std::string name = argv[0].substr(argv[0].rfind('/') + 1);
            if (stuck) error = name + " stopped responding";
            else if (code != 0 || !ok) error = name + " failed: " + (said.empty() ? exitText(code) : said + " (" + exitText(code) + ")");
            else if (frames == 0) error = "the raw has no frames";
        }
        if (!r.damaged().empty())
        {
            uint64_t bytes = 0;
            for (const auto &d : r.damaged()) bytes += d.second - d.first;
            say("note", {{"text", "stepped over " + std::to_string(bytes) + " damaged bytes"}});
        }
        return error.empty();
    }

    static std::string timecodeOf(const ArhInfo &i) { return i.meta["timecode"]["tc"].text(); }

    // ── the lossless check ───────────────────────────────────────────────────────────────────
    static bool probe(const std::string &path, std::map<std::string, std::string> &video, std::map<std::string, std::string> &audio)
    {
        std::string text;
        if (!capture({tool("ffprobe"), "-v", "error", "-show_entries", "stream=codec_type,codec_name,pix_fmt,width,height,sample_rate,channels", "-of", "default=noprint_wrappers=0", path}, 30000, text)) return false;
        std::istringstream in(text);
        std::map<std::string, std::string> s;
        for (std::string line; std::getline(in, line);)
        {
            if (line == "[STREAM]") s.clear();
            else if (line == "[/STREAM]") { auto &to = s["codec_type"] == "video" ? video : audio; if (to.empty()) to = s; }
            else if (line.find('=') != std::string::npos) s[line.substr(0, line.find('='))] = line.substr(line.find('=') + 1);
        }
        return true;
    }
    namespace { struct Decoder {
        Child c;
        ErrorTail tail;
        bool start(const Argv &a, std::string &error)
        {
            SpawnPlan p;
            p.out = p.err = true;
            if (!spawn(a, p, c, error)) return false;
            tail.start(c.err);
            c.err = -1;
            return true;
        }
        ~Decoder() { if (c.pid > 0) endChild(c.pid, false); c.closeAll(); }
        /** Nothing more to read, and it ended well. */
        std::string end()
        {
            uint8_t b;
            const ssize_t n = readFull(c.out, &b, 1, kIdle);
            if (n > 0) return "more";
            int code = 0;
            if (n < 0 || !waitChild(c.pid, 10000, code)) return "the decoder stopped responding";
            c.pid = -1;
            return code == 0 ? "" : "decoding the copy failed: " + tail.finish();
        }
    }; }
    Argv keepFrames()
    {
        static const Argv found = [] {
        // FFmpeg 5.1 renamed the option; 4.4 has only the old one and 7 only the new one
        std::string help;
        capture({tool("ffmpeg"), "-hide_banner", "-h", "long"}, 10000, help);
        return help.find("-fps_mode") != std::string::npos ? Argv{"-fps_mode", "passthrough"} : Argv{"-vsync", "passthrough"};
        }();
        return found;
    }
    Check checkCopy(const std::string &raw, const std::string &copy, const Report &report)
    {
        Check k;
        const auto no = [&](const std::string &why) { k.ok = false; k.detail = why; return k; };
        std::string error;
        ArhReader r;
        if (!r.open(raw, false, error)) return no(error);
        const ArhInfo &i = r.info();
        const Layout &l = i.layout;
        std::map<std::string, std::string> video, audio;
        if (!probe(copy, video, audio)) return no("the copy cannot be read");
        const std::string codec = video["codec_name"], pix = video["pix_fmt"];
        if (codec != "ffv1" && codec != "magicyuv") return no("the copy has no lossless (MagicYUV or FFV1) picture");
        if (pix != planarName(l.pix, false) && pix != planarName(l.pix, true)) return no("the copy is " + pix + " but the raw is " + pixName(l.pix) + ": not a lossless copy of it");
        if (video["width"] != std::to_string(l.width) || video["height"] != std::to_string(l.height)) return no("the copy is " + video["width"] + "x" + video["height"] + ", the raw " + std::to_string(l.width) + "x" + std::to_string(l.height));

        {
            Decoder d;
            Argv a = {tool("ffmpeg"), "-v", "error", "-nostdin", "-threads", "0", "-i", copy, "-map", "0:v:0"};
            for (const std::string &s : keepFrames()) a.push_back(s);
            a.insert(a.end(), {"-f", "rawvideo", "-pix_fmt", pix, "pipe:1"});
            if (!d.start(a, error)) return no(error);
            std::vector<uint8_t> want(l.size), got(planarSize(pix, l.width, l.height));
            ArhChunk c;
            bool repeated = false;
            const uint64_t total = r.estimateFrames();
            while (r.nextFrame(c, repeated))
            {
                const ssize_t n = readFull(d.c.out, got.data(), got.size(), kIdle);
                if (n < 0) return no("the decoder stopped responding");
                if ((size_t)n < got.size())
                {
                    const std::string why = k.frames == 0 ? d.end() : "";
                    return no("the copy ends after " + std::to_string(k.frames) + " frames, the raw has more" + (why.empty() ? "" : " (" + why + ")"));
                }
                if (!repeated && !r.read(c, want.data())) return no("the raw cannot be read");
                Difference diff;
                if (!compareRaw(l, want.data(), pix, got.data(), diff))
                    return no("frame " + std::to_string(k.frames) + " differs (plane " + diff.plane + ", pixel " + std::to_string(diff.x) + ", " + std::to_string(diff.y) + ")");
                ++k.frames;
                if (report) report(k.frames, total);
            }
            const std::string end = d.end();
            if (end == "more") return no("the copy has more frames than the raw (" + std::to_string(k.frames) + ")");
            if (!end.empty()) return no(end);
            if (k.frames == 0) return no("the raw has no frames");
        }
        if (!i.audio.present) { if (!audio.empty()) return no("the copy has sound and the raw has none"); }
        else
        {
            if (audio.empty()) return no("the raw has sound and the copy has none");
            if (audio["sample_rate"] != std::to_string(i.audio.rate) || audio["channels"] != std::to_string(i.audio.channels)) return no("the copy's sound has another rate or channel count");
            const std::string pcm = i.audio.format == "S16LE" ? "s16le" : i.audio.format == "S32LE" ? "s32le" : i.audio.format == "F32LE" ? "f32le" : "";
            if (pcm.empty()) return no("there is no exact check for " + i.audio.format + " sound");
            Decoder d;
            if (!d.start({tool("ffmpeg"), "-v", "error", "-nostdin", "-i", copy, "-map", "0:a:0", "-f", pcm, "pipe:1"}, error)) return no(error);
            ArhReader s;
            if (!s.open(raw, false, error)) return no(error);
            ArhChunk c;
            std::vector<uint8_t> want, got;
            while (s.next(c))
            {
                if (c.video) continue;
                want.resize(c.size);
                got.resize(c.size);
                if (!s.read(c, want.data())) return no("the raw cannot be read");
                const ssize_t n = readFull(d.c.out, got.data(), got.size(), kIdle);
                if (n != (ssize_t)got.size()) return no("the copy's sound ends early, after " + std::to_string(k.audioBytes + (uint64_t)std::max<ssize_t>(0, n)) + " bytes");
                if (want != got) return no("the sound differs at byte " + std::to_string(k.audioBytes + (uint64_t)(std::mismatch(want.begin(), want.end(), got.begin()).first - want.begin())));
                k.audioBytes += c.size;
            }
            const std::string end = d.end();
            if (end == "more") return no("the copy has more sound than the raw");
            if (!end.empty()) return no(end);
        }
        k.ok = true;
        k.detail = std::to_string(k.frames) + " frames" + (k.audioBytes ? " and " + std::to_string(k.audioBytes) + " bytes of sound" : "") + " identical";
        return k;
    }

    // ── the jobs ─────────────────────────────────────────────────────────────────────────────
    static bool mend(const std::string &raw, std::string &error)
    {
        Json note;
        if (!repairArh(raw, note, error)) return false;
        if (!note.isNull()) say("note", {{"text", "repaired: " + std::to_string(note["frames"].integer()) + " frames kept, " + std::to_string(note["dropped_bytes"].integer()) + " bytes cut"}});
        return true;
    }
    static bool runCheck(const std::string &raw, const std::string &copy)
    {
        Progress p("check");
        const Check k = checkCopy(raw, copy, [&](uint64_t f, uint64_t t) { p.at(f, t); });
        say("checked", {{"ok", k.ok}, {"frames", k.frames}, {"audio_bytes", k.audioBytes}, {"detail", k.detail}});
        return k.ok;
    }
    static bool copyJob(const svc::Record &j, std::string &error)
    {
        const std::string raw = j.text("src"), out = j.text("out"), part = out + ".part", codec = j.text("codec");
        const bool follow = j.flag("follow");
        if (!follow && !mend(raw, error)) return false;
        ArhInfo i;
        if (!readArhInfo(raw, i, error)) return false;
        LosslessPlan p;
        p.codec = codec; p.planar = planarName(i.layout.pix, codec == "ffv1"); p.timecode = timecodeOf(i);
        p.width = i.layout.width; p.height = i.layout.height; p.fpsN = i.fpsN; p.fpsD = i.fpsD; p.audio = i.audio; p.out = part;
        uint64_t frames = 0;
        if (!feed(raw, follow, losslessCommand(p), p.planar, p.audio.present, frames, error) || !settle(part, out, error)) { ::unlink(part.c_str()); return false; }
        say("copied", {{"frames", frames}, {"bytes", bytesOf(out)}});
        if (!j.flag("check")) return true;
        // the recorder may have died while we followed it: make the raw whole before it is compared
        if (follow && !mend(raw, error)) return false;
        return runCheck(raw, out);
    }
    static bool convertJob(const svc::Record &j, std::string &error)
    {
        const std::string src = j.text("src"), out = j.text("out"), part = out + ".part";
        EncodePlan p;
        p.coder = j.text("coder");
        p.live = false;
        p.container = out.substr(out.rfind('.') + 1);
        p.height = (int)j.number("height");
        p.cube = j.text("cube");
        p.timecode = j.text("timecode");
        p.bitrate = j.number("bitrate");
        p.out = part;
        uint64_t frames = 0;
        bool ok = false;
        if (src.size() > 4 && src.compare(src.size() - 4, 4, ".arh") == 0)
        {
            if (!mend(src, error)) return false;
            ArhInfo i;
            if (!readArhInfo(src, i, error)) return false;
            p.layout = i.layout; p.fpsN = i.fpsN; p.fpsD = i.fpsD; p.audio = i.audio;
            if (i.audio.present && i.audio.format != "S16LE") p.audio.present = false;
            ok = feed(src, false, encodeCommand(p), encodeInput(p), p.audio.present, frames, error);
        }
        else
        {
            p.input = src;
            p.inputFull = j.flag("full"); p.input709 = j.flag("bt709"); p.inputRgb = j.flag("rgb");
            p.layout.height = (int)j.number("rows");
            p.fpsN = std::max(1, (int)j.number("fps_n", 30)); p.fpsD = std::max(1, (int)j.number("fps_d", 1));
            Child c;
            SpawnPlan plan;
            plan.out = plan.err = true;
            if (!spawn(encodeCommand(p), plan, c, error)) return false;
            ErrorTail tail;
            tail.start(c.err);
            c.err = -1;
            Progress progress("copy");
            std::string line;
            char b[4096];
            for (;;)
            {
                pollfd q{c.out, POLLIN, 0};
                const int n = ::poll(&q, 1, kIdle);
                if (n < 0 && errno == EINTR) continue;
                if (n <= 0) { error = "ffmpeg stopped responding"; break; }
                const ssize_t got = ::read(c.out, b, sizeof b);
                if (got <= 0) break;
                for (ssize_t k = 0; k < got; ++k)
                {
                    if (b[k] != '\n') { line += b[k]; continue; }
                    if (line.compare(0, 6, "frame=") == 0) progress.at(frames = std::strtoull(line.c_str() + 6, nullptr, 10), (uint64_t)j.number("total"));
                    line.clear();
                }
            }
            int code = 0;
            if (!error.empty() || !waitChild(c.pid, kFlush, code)) { endChild(c.pid, false); code = -1; }
            c.closeAll();
            const std::string said = tail.finish();
            if (error.empty() && code != 0) error = "ffmpeg failed: " + (said.empty() ? exitText(code) : said);
            ok = error.empty();
        }
        if (!ok || !settle(part, out, error)) { ::unlink(part.c_str()); return false; }
        say("copied", {{"frames", frames}, {"bytes", bytesOf(out)}});
        return true;
    }
    static bool exportJob(const svc::Record &j, std::string &error)
    {
        const std::string src = j.text("src"), out = j.text("out"), part = out + ".part";
        const int in = ::open(src.c_str(), O_RDONLY | O_CLOEXEC);
        if (in < 0) { error = "cannot read " + src + ": " + std::strerror(errno); return false; }
        const int to = ::open(part.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
        if (to < 0) { error = "cannot write " + part + ": " + std::strerror(errno); ::close(in); return false; }
        std::vector<char> b(4u << 20);
        const uint64_t total = bytesOf(src);
        uint64_t done = 0;
        Progress p("export");
        ssize_t n;
        while ((n = ::read(in, b.data(), b.size())) > 0 && error.empty())
        {
            for (ssize_t at = 0; at < n;)
            {
                const ssize_t k = ::write(to, b.data() + at, (size_t)(n - at));
                if (k < 0 && errno == EINTR) continue;
                if (k <= 0) { error = "cannot write " + part + ": " + std::strerror(k == 0 ? ENOSPC : errno); break; }
                at += k;
            }
            done += (uint64_t)n;
            p.at(done >> 20, total >> 20);
        }
        if (n < 0 && error.empty()) error = "cannot read " + src + ": " + std::strerror(errno);
        ::close(in);
        ::close(to);
        if (error.empty() && done != total) error = src + " changed while it was copied";
        if (!error.empty() || !settle(part, out, error)) { ::unlink(part.c_str()); return false; }
        say("copied", {{"frames", 0}, {"bytes", done}});
        return true;
    }

    bool workerMain(int argc, char **argv, int &code)
    {
        if (argc != 3 || std::strcmp(argv[1], "--worker") != 0) return false;
        code = 1;
        svc::Record j;
        std::string error;
        if (!svc::parseRecord(argv[2], j)) { say("failed", {{"error", "a wrong job"}}); return true; }
        ::syscall(SYS_ioprio_set, 1, 0, (2 << 13) | 7);  // best effort, last in the queue: recordings first
        // One job works in a take's folder at a time, also when the worker of a service that was killed is
        // still going down. The kernel frees the lock at any death.
        const int dir = ::open(dirOf(j.name == "export" ? j.text("src") : j.text("out").empty() ? j.text("src") : j.text("out")).c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        const uint64_t until = monotonicNs() + 10000000000ull;
        bool mine = dir >= 0;
        while (mine && ::flock(dir, LOCK_EX | LOCK_NB) != 0)
        {
            if (monotonicNs() > until) mine = false;
            ::usleep(50000);
        }
        bool ok = false;
        if (!mine) error = dir < 0 ? "the take's folder is gone" : "another job is working on this take";
        else if (j.name == "copy") ok = copyJob(j, error);
        else if (j.name == "check") ok = mend(j.text("src"), error) && runCheck(j.text("src"), j.text("copy"));
        else if (j.name == "convert") ok = convertJob(j, error);
        else if (j.name == "export") ok = exportJob(j, error);
        else if (j.name == "repair") ok = mend(j.text("src"), error);
        else error = "an unknown job '" + j.name + "'";
        if (!ok && !error.empty()) say("failed", {{"error", error}});
        code = ok ? 0 : 1;
        return true;
    }
}
}
