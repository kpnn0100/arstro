/* Playing a take into the preview (R-VIDEO-23…27). The pattern's burned number says which picture is on show. */
#include "Check.h"
#include "synosvideo/Preview.h"
#include <cmath>
#include <fcntl.h>

using av::Pix;

struct Viewer
{
    av::PreviewReader page;
    std::vector<uint8_t> px;
    av::PreviewInfo info;
    explicit Viewer(Rig &r) { CHECK(page.open(r.get("preview_path"))); page.read(px, info); }
    /** The burned number of the newest picture, -1 when there is none new. */
    int64_t look()
    {
        page.wantFrames();
        if (!page.read(px, info)) return -1;
        av::Picture p;
        p.width = info.width; p.height = info.height; p.bgra.assign(px.begin(), px.begin() + (ptrdiff_t)info.width * info.height * 4);
        uint32_t n = 0;
        return av::readPatternNumber(p, n) ? (int64_t)n : -1;
    }
};
/** Wait for a new picture; its burned number. */
static int64_t next(Rig &r, Viewer &v, int ms = 8000)
{
    int64_t n = -1;
    r.until([&] { return (n = v.look()) >= 0; }, ms);
    return n;
}
static const char *const kSmall = "set size=320x180 rate=30 pixels=NV12 audio=test raw_remove=off lossless=magicyuv";

static void files(const std::string &dir)
{
    Rig r(dir + "/files");
    r.ok(kSmall);
    const auto t = r.record("mode=raw", 75);
    CHECK(r.jobsDone());
    r.ok("take convert " + t->name + " to=ffv1");
    r.ok("take convert " + t->name + " to=h264");
    r.ok("take convert " + t->name + " to=h265 height=90");
    CHECK(r.jobsDone());
    const int total = (int)t->frames;
    Viewer v(r);
    CHECK_EQ(r.get("play_state"), "off");
    CHECK(r.refused("play pause").find("no take") == 0);
    CHECK(r.refused("play start " + t->name + " variant=h264_720p").find("variant:") == 0);

    int64_t first = -1;
    for (const std::string kind : {"raw", "magicyuv", "ffv1", "h264_share", "h265_90p"})
    {
        const int was = gFailed;
        if (!t->variant(kind)) { for (const auto &x : t->variants) std::printf("  has %s\n", x.kind.c_str()); CHECK(false); continue; }
        const bool tiny = kind == "h265_90p";  // its burned number cannot be read any more; the page says the number too
        r.events.clear();
        r.ok("play start " + t->name + " variant=" + kind + " --paused");
        CHECK(r.until([&] { v.look(); return r.get("play_state") == "paused"; }));
        CHECK_EQ(r.get("play_variant"), kind);
        CHECK_EQ(r.get("play_take"), t->name);
        CHECK(r.until([&] { return r.get("capturing") == "false"; }));
        const auto shows = [&](int64_t want) {  // the picture on show is this one
            int64_t n = -1;
            const bool ok = r.until([&] {
                v.page.wantFrames();
                r.svc.run("frame play.png");
                const auto fr = r.last("frame.saved");
                (void)v.look();
                n = (int64_t)v.info.captured;
                return n == want;
            }, 8000);
            CHECK(ok);
            if (!ok) std::printf("  %s: %d is on show, want %d\n", kind.c_str(), (int)n, (int)want);
            if (!tiny && first >= 0)
            {
                av::Picture p;
                p.width = v.info.width; p.height = v.info.height; p.bgra = v.px;
                uint32_t b = 0;
                CHECK(av::readPatternNumber(p, b));
                CHECK_EQ((int64_t)b - first, want);
            }
        };
        if (first < 0)
        {
            shows(0);
            av::Picture p;
            p.width = v.info.width; p.height = v.info.height; p.bgra = v.px;
            uint32_t b = 0;
            CHECK(av::readPatternNumber(p, b));
            first = b;
        }
        shows(0);
        // any place, exactly; near ones, back, and past the end
        r.ok("play seek 1.5"); shows(45);
        r.ok("play step 1"); shows(46);
        r.ok("play step -7"); shows(39);
        r.ok("play seek 0.3"); r.ok("play seek 0.9"); r.ok("play seek 1.1"); shows(33);  // the last one counts
        r.ok("play seek 1000"); shows(total - 1);
        CHECK_EQ(r.get("play_state"), "paused");
        r.ok("play seek 0.5"); shows(15);

        // it plays in its own time, every picture in order
        const auto t0 = std::chrono::steady_clock::now();
        r.ok("play resume");
        std::vector<int64_t> seen;
        CHECK(r.until([&] { if (v.look() >= 0 || tiny) { const auto n = (int64_t)v.info.captured; if (seen.empty() || seen.back() != n) seen.push_back(n); } return r.get("play_state") == "ended"; }));
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), want = (total - 15) / 30.0;
        CHECK(s > want - 0.15 && s < want + 0.6);
        CHECK(seen.size() > (size_t)(total - 15) / 2);
        CHECK(std::is_sorted(seen.begin(), seen.end()));
        shows(total - 1);
        CHECK_EQ(r.get("play_note"), "\"\"");
        if (gFailed != was) std::printf("  in %s: %.2f s, wanted %.2f; %zu pictures of %d\n", kind.c_str(), s, want, seen.size(), total - 15);
        // from the start again, and a pause holds it
        r.ok("play resume");
        CHECK(r.until([&] { v.look(); return r.get("play_state") == "playing" && std::atoi(r.get("play_frame").c_str()) > 3; }));
        r.ok("play pause");
        CHECK_EQ(r.get("play_state"), "paused");
        r.until([&] { v.look(); return false; }, 100);
        const std::string at = r.get("play_frame");
        r.until([&] { v.look(); return false; }, 300);
        CHECK_EQ(r.get("play_frame"), at);
        CHECK(std::atoi(at.c_str()) < 40);
    }
    // the source comes back
    r.ok("play stop");
    CHECK(r.last("play.stopped").find("reason=user") != std::string::npos);
    CHECK_EQ(r.get("play_state"), "off");
    CHECK(r.until([&] { v.look(); return r.get("signal") == "true"; }));
    CHECK(next(r, v) >= 0);
}

static void rules(const std::string &dir)
{
    Rig r(dir + "/rules");
    r.ok(kSmall);
    const auto t = r.record("mode=raw", 40);
    CHECK(r.jobsDone());
    Viewer v(r);
    CHECK(r.refused("play start nothing").find("name:") == 0);
    // nobody looks: it stops by itself, and nothing is captured for it
    r.ok("play start " + t->name);
    r.event("play.stopped", 1, 9000);
    CHECK(r.last("play.stopped").find("unwatched") != std::string::npos);
    // a take has the first right: it stops the playing, and cannot be disturbed by it
    r.ok("play start " + t->name + " --paused");
    r.ok("record start mode=raw");
    CHECK(r.last("play.stopped").find("reason=record") != std::string::npos);
    CHECK(r.refused("play start " + t->name).find("not while") == 0);
    r.until([&] { return std::atoi(r.get("frames").c_str()) >= 5; });
    r.ok("record stop");
    r.event("take.saved", r.count("take.saved") + 1);
    CHECK(r.jobsDone());
    // a photo is a take of one picture, and taking one stops the playing too
    r.ok("play start " + t->name + " --paused");
    r.ok("photo");
    CHECK(r.last("play.stopped").find("reason=photo") != std::string::npos);
    r.event("take.saved", r.count("take.saved") + 1);
    const auto photo = r.video->library().takes().back();
    for (const std::string kind : {"raw", "photo"})
    {
        r.ok("play start " + photo->name + " variant=" + kind);
        CHECK(r.until([&] { v.look(); return r.get("play_state") == "paused"; }));
        CHECK_EQ(r.get("play_frames"), "1");
        r.ok("play stop");
    }
    // its file is gone, or no picture at all: a reason, and the source comes back
    r.ok("play start " + t->name + " variant=raw --paused");
    r.ok("take rename " + t->name + " other");
    CHECK(r.last("play.stopped").find("reason=renamed") != std::string::npos);
    spit(t->file(*t->variant("magicyuv")), "this is no film");
    r.ok("play start other variant=magicyuv");
    r.event("play.stopped", r.count("play.stopped") + 1);
    CHECK(r.last("play.stopped").find("Invalid data") != std::string::npos);
    CHECK_EQ(r.get("play_state"), "off");
    std::filesystem::remove(t->file(*t->variant("magicyuv")));
    CHECK(r.refused("play start other variant=magicyuv").find("No such file") != std::string::npos);
    r.ok("play start other --paused");
    r.ok("take remove other");
    CHECK(r.last("play.stopped").find("reason=removed") != std::string::npos);
}

/** The take's own look is on what the source gave; the monitor's drawings are not. */
static void look(const std::string &dir)
{
    Rig r(dir + "/look");
    r.ok(kSmall);
    r.ok("set exposure=-3");
    const auto t = r.record("mode=raw", 10);
    CHECK(r.jobsDone());
    r.ok("set exposure=0 overlay=false_color");
    Viewer v(r);
    const auto mean = [&](const std::string &kind) {
        r.ok("play start " + t->name + " --paused variant=" + kind);
        CHECK(r.until([&] { v.look(); return r.get("play_state") == "paused" && v.info.captured == 0; }));
        r.until([&] { v.look(); return false; }, 100);
        double sum = 0;
        for (size_t i = 0; i < v.px.size(); i += 4) sum += v.px[i] + v.px[i + 1] + v.px[i + 2];
        return sum / (double)v.px.size() * 4 / 3;
    };
    const double dark = mean("raw"), copy = mean("magicyuv");
    CHECK(std::fabs(dark - copy) < 1.5);
    t->look = av::Json();
    const double plain = mean("raw");
    CHECK(dark > 1 && dark < plain * 0.6);
    if (!(dark < plain * 0.6 && std::fabs(dark - copy) < 1.5)) std::printf("  dark %.1f, copy %.1f, plain %.1f\n", dark, copy, plain);
}

/** A decoder that is too slow for every picture: fewer are shown, the time stays right; without that way out it plays slowly. */
static void slow(const std::string &dir)
{
    Rig r(dir + "/slow");
    r.ok(kSmall);
    const auto t = r.record("mode=raw", 130);
    CHECK(r.jobsDone());
    r.ok("take convert " + t->name + " to=h264");
    CHECK(r.jobsDone());
    Viewer v(r);
    // the helper gives about 10 pictures a second (320 x 180 as NV12 are 86400 bytes)
    script(dir + "/slowmpeg", "case \"$*\" in *rawvideo*) ffmpeg \"$@\" | python3 -c '\nimport sys,time\nwhile True:\n  b=sys.stdin.buffer.read(86400)\n  if not b: break\n  sys.stdout.buffer.write(b); sys.stdout.buffer.flush(); time.sleep(0.09)\n';; *) exec ffmpeg \"$@\";; esac\n");
    ::setenv("SYNOS_FFMPEG", (dir + "/slowmpeg").c_str(), 1);
    r.ok("play start " + t->name + " variant=magicyuv");
    CHECK(r.until([&] { v.look(); return r.get("play_state") == "playing"; }));
    const auto t0 = std::chrono::steady_clock::now();
    CHECK(r.until([&] { v.look(); return r.get("play_state") == "ended"; }));
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), want = (double)t->frames / 30;
    CHECK(s > want - 0.4 && s < want + 1.0);
    CHECK(r.get("play_note").find("pictures is shown") != std::string::npos);
    if (!(s < want + 1.0)) std::printf("  %.2f s, wanted %.2f: %s\n", s, want, r.get("play_note").c_str());
    r.ok("play start " + t->name + " variant=h264_share");
    CHECK(r.until([&] { v.look(); return r.get("play_note").find("slower") <= 1; }));
    r.ok("play stop");
    ::unsetenv("SYNOS_FFMPEG");
}

/** The sound that goes to the loudspeakers is the take's, from the place that is played. The output is a file here. */
static void sound(const std::string &dir)
{
    Rig r(dir + "/sound");
    r.ok(kSmall);
    const auto t = r.record("mode=raw", 90);
    CHECK(r.jobsDone());
    // every sample says its own place: n / 8, which three seconds do not wrap
    const std::string raw = t->file(*t->variant("raw")), copy = t->file(*t->variant("magicyuv"));
    {
        av::ArhReader in;
        std::string e;
        CHECK(in.open(raw, false, e));
        av::ArhChunk c;
        const int fd = ::open(raw.c_str(), O_WRONLY);
        std::string pcm;
        for (int64_t n = 0; in.next(c);)
        {
            if (c.video) continue;
            std::vector<int16_t> v(c.size / 2);
            for (size_t i = 0; i + 1 < v.size(); i += 2, ++n) v[i] = v[i + 1] = (int16_t)(n / 8 + 1);
            CHECK(::pwrite(fd, v.data(), c.size, (off_t)c.offset) == (ssize_t)c.size);
            pcm.append((const char *)v.data(), c.size);
        }
        ::close(fd);
        spit(dir + "/pcm", pcm);
        std::string said;
        CHECK(av::capture({"ffmpeg", "-v", "error", "-nostdin", "-y", "-i", copy, "-f", "s16le", "-ar", "48000", "-ac", "2", "-i", dir + "/pcm", "-map", "0:v", "-map", "1:a", "-c", "copy", dir + "/new.mkv"}, 10000, said));
        std::filesystem::rename(dir + "/new.mkv", copy);
    }
    script(dir + "/speaker", "case \"$*\" in *\"-f pulse\"*) echo 'no sound server' >&2; exit 1;; *\"-f alsa default\"*) exec cat >> " + dir + "/heard;; esac\nexec ffmpeg \"$@\"\n");
    ::setenv("SYNOS_FFMPEG", (dir + "/speaker").c_str(), 1);
    r.ok("set play_sound=true");
    Viewer v(r);
    for (const std::string kind : {"raw", "magicyuv"})
    {
        std::filesystem::remove(dir + "/heard");
        r.ok("play start " + t->name + " from=1 variant=" + kind);
        CHECK(r.until([&] { v.look(); return r.get("play_state") == "ended"; }));
        CHECK_EQ(r.get("play_note"), "\"\"");
        r.ok("play stop");
        const std::string pcm = slurp(dir + "/heard");
        std::vector<int16_t> v(pcm.size() / 2);
        std::memcpy(v.data(), pcm.data(), v.size() * 2);
        size_t i = 0;
        while (i < v.size() && v[i] == 0) i += 2;
        CHECK(i < v.size());
        if (i >= v.size()) continue;
        const double begin = (v[i] - 1) * 8 / 48000.0;
        CHECK(begin > 0.99 && begin < 2.0);
        // without a gap or a jump to the end of the take
        size_t loud = 0, jumps = 0;
        for (size_t k = i; k + 2 < v.size() && v[k + 2] != 0; k += 2, ++loud) jumps += v[k + 2] < v[k] || v[k + 2] > v[k] + 1;
        CHECK(loud > 48000 && jumps < 12);
        std::printf("  %s: sound begins at %.2f s and lasts %.2f s, %zu jumps; the picture from 1.00 s lasts %.2f s\n", kind.c_str(), begin, (double)loud / 48000, jumps, t->seconds() - 1);
    }
    // no way out: the picture plays, and the note says why there is no sound
    script(dir + "/speaker", "case \"$*\" in *\"-f pulse\"*|*\"-f alsa default\"*) echo 'no sound server' >&2; exit 1;; esac\nexec ffmpeg \"$@\"\n");
    r.ok("play start " + t->name);
    CHECK(r.until([&] { v.look(); return r.get("play_state") == "ended"; }));
    CHECK(r.get("play_note").find("no sound: no sound server") <= 1);
    ::unsetenv("SYNOS_FFMPEG");
}

int main(int argc, char **argv)
{
    WORKER_FIRST();
    TempDir dir;
    PART(files);
    PART(rules);
    PART(look);
    PART(slow);
    PART(sound);
    return finish();
}
