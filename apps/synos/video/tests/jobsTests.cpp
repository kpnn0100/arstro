/* Raw take -> lossless copy -> compared -> raw removed; and everything that must keep the raw (R-VIDEO-5..8, 22). */
#include "Check.h"
#include <cstring>

using av::Pix;
using Frames = std::vector<std::vector<uint8_t>>;

/** The raw's frames as the copy should hold them, repeats included. */
static Frames expected(const std::string &arh, const std::string &planar)
{
    Frames out;
    av::ArhReader r;
    std::string e;
    CHECK(r.open(arh, false, e));
    av::ArhChunk c;
    bool again = false;
    while (r.nextFrame(c, again))
    {
        std::vector<uint8_t> raw(c.size), p(av::planarSize(planar, r.info().layout.width, r.info().layout.height));
        CHECK(r.read(c, raw.data()));
        av::toPlanar(r.info().layout, raw.data(), planar, p.data());
        out.push_back(p);
    }
    return out;
}
/** Decoded by FFmpeg here, without the service's own check. */
static void sameAsRaw(const std::string &copy, const Frames &want, const std::string &planar, int w, int h)
{
    int wrong = 0;
    const int n = decode(copy, planar, w, h, [&](int i, const uint8_t *b) { if (i >= (int)want.size() || std::memcmp(b, want[(size_t)i].data(), want[(size_t)i].size()) != 0) ++wrong; });
    CHECK_EQ(n, want.size());
    CHECK_EQ(wrong, 0);
}
static void realTools() { ::unsetenv("SYNOS_FFMPEG"); ::unsetenv("SYNOS_VIDEO_IDLE_MS"); }

static void copies(const std::string &dir)
{
    Rig r(dir + "/copies");
    r.ok("set size=320x180 rate=60 mode=raw raw_remove=off");
    for (const std::string codec : {"magicyuv", "ffv1"})
        for (const std::string pix : {"NV12", "NV16", "NV24", "YUY2", "BGR"})
            for (const std::string when : {"during", "after"})
            {
                if (when == "after" && pix != "NV16") continue;
                r.ok("set pixels=" + pix + " lossless=" + codec + " lossless_when=" + when + " audio=" + (pix == "NV16" ? "test" : "off"));
                const auto t = r.record("", 20);
                CHECK(t && r.jobsDone());
                if (!t) return;
                const av::Variant *copy = t->variant(codec), *raw = t->variant("raw");
                CHECK(copy && raw);
                if (!copy || !raw) { std::printf("  %s %s %s: %s\n", codec.c_str(), pix.c_str(), when.c_str(), r.last("job.").c_str()); continue; }
                CHECK_EQ(copy->checked, "yes");
                Pix p;
                av::pixFromName(pix, p);
                const std::string planar = av::planarName(p, codec == "ffv1");
                const Frames want = expected(t->file(*raw), planar);
                CHECK(want.size() >= 20);
                sameAsRaw(t->file(*copy), want, planar, 320, 180);
            }
    // now the raw goes, once the copy passed
    r.ok("set raw_remove=on pixels=NV16 lossless=magicyuv lossless_when=during audio=test");
    for (const std::string codec : {"magicyuv", "ffv1"})
    {
        r.ok("set lossless=" + codec);
        const size_t n = r.count("variant.removed");
        const auto t = r.record("", 20);
        r.event("variant.removed", n + 1);
        CHECK(t && !t->variant("raw") && t->variant(codec) && !std::filesystem::exists(t->dir + "/" + t->name + ".arh") && std::filesystem::exists(t->dir + "/" + t->name + (codec == "ffv1" ? "_FFV1.mkv" : "_MAGICYUV.mkv")));
        // checked before removed
        size_t ok = 0, gone = 0;
        for (size_t i = 0; i < r.events.size(); ++i) { if (r.events[i].find("job.verified") == 0 && r.events[i].find("ok=true") != std::string::npos) ok = i; if (r.events[i].find("variant.removed") == 0) gone = i; }
        CHECK(ok && ok < gone);
        CHECK(!r.svc.run("take convert " + t->name + " to=ffv1").ok);  // there is no raw to make it from
    }
}

/** A coder that quietly changes the picture: only the check can see it. */
static void corrupted(const std::string &dir)
{
    Rig r(dir + "/corrupt");
    script(dir + "/liar", "for a; do shift; [ \"$a\" = \"-c:v\" ] && set -- \"$@\" -vf drawbox=x=100:y=50:w=2:h=1:color=white:t=fill:enable=eq\\(n\\\\,7\\); set -- \"$@\" \"$a\"; done\nexec ffmpeg \"$@\"\n");
    r.ok("set size=320x180 rate=60 pixels=NV16 mode=raw");
    ::setenv("SYNOS_FFMPEG", (dir + "/liar").c_str(), 1);
    const auto t = r.record("", 20);
    CHECK(r.jobsDone());
    realTools();
    CHECK(t != nullptr);
    if (!t) return;
    CHECK(r.last("job.verified").find("ok=false") != std::string::npos);
    CHECK(r.last("job.failed").find("frame 7") != std::string::npos);
    CHECK_EQ(r.count("job.retry"), 2u);
    CHECK_EQ(r.count("variant.removed"), 0u);
    CHECK(t->variant("raw") && std::filesystem::exists(t->file(*t->variant("raw"))));
    CHECK(t->variant("magicyuv") && t->variant("magicyuv")->checked == "failed");
    if (r.last("job.failed").find("frame 7") == std::string::npos) std::printf("  %s\n", r.last("job.failed").c_str());

    // a good copy that rots on the disk afterwards
    r.ok("set raw_remove=off");
    const auto g = r.record("", 20);
    CHECK(r.jobsDone() && g && g->variant("magicyuv")->checked == "yes");
    r.ok("take check " + g->name);
    CHECK(r.jobsDone() && g->variant("raw") && g->variant("magicyuv")->checked == "yes");
    std::string f = slurp(g->file(*g->variant("magicyuv")));
    for (size_t i = 0; i < 64; ++i) f[f.size() / 2 + i] = (char)(f[f.size() / 2 + i] ^ 0x5A);
    spit(g->file(*g->variant("magicyuv")), f);
    r.ok("take check " + g->name + " --remove-raw");
    CHECK(r.jobsDone());
    CHECK_EQ(g->variant("magicyuv")->checked, "failed");
    CHECK(g->variant("raw") && std::filesystem::exists(g->file(*g->variant("raw"))));
    CHECK(r.refused("take remove " + g->name + " variant=raw").find("--force") != std::string::npos);
    // a new copy heals it
    r.ok("take convert " + g->name + " to=magicyuv");
    CHECK(r.jobsDone() && g->variant("magicyuv")->checked == "yes");
    // and a copy with a frame missing at its end does not pass
    std::string out;
    const std::string copy = g->file(*g->variant("magicyuv"));
    CHECK(av::capture({"ffmpeg", "-v", "error", "-nostdin", "-y", "-i", copy, "-c", "copy", "-frames:v", "10", copy + ".mkv"}, 10000, out));
    std::filesystem::rename(copy + ".mkv", copy);
    r.ok("take check " + g->name + " --remove-raw");
    CHECK(r.jobsDone() && g->variant("raw") && g->variant("magicyuv")->checked == "failed");
}

static void failing(const std::string &dir)
{
    Rig r(dir + "/failing");
    r.ok("set size=320x180 rate=60 pixels=NV12 mode=raw");
    script(dir + "/fails", "echo run >> " + dir + "/runs\necho 'no memory for you' >&2\nexit 3\n");
    script(dir + "/crashes", "kill -SEGV $$\n");
    script(dir + "/hangs", "exec sleep 600\n");
    size_t jobs = 0;
    for (const std::string kind : {"fails", "crashes", "hangs"})
    {
        ::setenv("SYNOS_FFMPEG", (dir + "/" + kind).c_str(), 1);
        ::setenv("SYNOS_VIDEO_IDLE_MS", "300", 1);
        const size_t retries = r.count("job.retry");
        const auto t = r.record("", 12);
        CHECK(r.jobsDone());
        realTools();
        ++jobs;
        CHECK_EQ(r.count("job.failed"), jobs);
        CHECK_EQ(r.count("job.retry") - retries, 2u);
        CHECK(t && t->variant("raw") && std::filesystem::exists(t->file(*t->variant("raw"))) && !t->variant("magicyuv"));
        CHECK(!std::filesystem::exists(t->dir + "/" + t->name + "_MAGICYUV.mkv.part"));
        CHECK_EQ(r.get("available"), "true");  // the service did not notice
    }
    CHECK_EQ(slurp(dir + "/runs"), "run\nrun\nrun\n");
    CHECK(r.events.end() != std::find_if(r.events.begin(), r.events.end(), [](const std::string &e) { return e.find("job.failed") == 0 && e.find("no memory for you") != std::string::npos; }));
    // a person asks again, now that it works
    const int id = r.video->jobs().all().back()->id;
    r.ok("job retry " + std::to_string(id));
    CHECK(r.jobsDone());
    CHECK_EQ(r.video->jobs().find(id)->state, "done");
    CHECK(r.until([&] { return !r.video->library().takes().back()->variant("raw"); }));
    r.ok("jobs clear");
    CHECK(r.video->jobs().all().empty());
    CHECK(r.refused("job retry 99").find("id:") == 0);
    CHECK(r.refused("job cancel 99").find("id:") == 0);
}

static void queue(const std::string &dir)
{
    const std::string root = dir + "/queue";
    script(dir + "/slow", "sleep 1\nexec ffmpeg \"$@\"\n");
    std::string name;
    {
        Rig r(root);
        r.ok("set size=320x180 rate=60 pixels=NV12 mode=raw lossless_when=after raw_remove=off audio=test");
        ::setenv("SYNOS_FFMPEG", (dir + "/slow").c_str(), 1);
        const auto t = r.record("", 20);
        CHECK(t != nullptr);
        name = t->name;
        r.event("job.started");
        // what a job works on is left alone
        CHECK(r.refused("take remove " + name).find("a job works on it") != std::string::npos);
        CHECK(r.refused("take rename " + name + " x").find("a job works on it") != std::string::npos);
        CHECK(r.refused("set storage=/dev/shm").find("storage:") == 0);
        // hold: nothing moves
        r.ok("jobs hold true");
        CHECK_EQ(r.get("jobs_held"), "true");
        r.until([] { return false; }, 1600);
        CHECK_EQ(r.count("job.copied"), 0u);
        r.ok("jobs hold false");
        CHECK(r.jobsDone() && t->variant("magicyuv") && t->variant("magicyuv")->checked == "yes");
        // cancel
        r.ok("take convert " + name + " to=ffv1");
        r.event("job.started", 2);
        r.ok("job cancel " + std::to_string(r.video->jobs().all().back()->id));
        r.event("job.cancelled");
        CHECK(!t->variant("ffv1") && !std::filesystem::exists(t->dir + "/" + name + "_FFV1.mkv.part"));
        // no conversion starts while a take is recorded
        r.ok("record start mode=raw");
        r.ok("take convert " + name + " to=h264");
        r.until([] { return false; }, 500);
        CHECK_EQ(r.video->jobs().all().back()->state, "queued");
        r.ok("record stop");
        r.event("job.started", 3);
        // the service ends in the middle
    }
    {
        realTools();
        Rig r(root);
        CHECK(r.jobsDone());
        const auto t = r.video->library().find(name);
        CHECK(t && t->variant("h264_share"));
        if (!t || !t->variant("h264_share")) return;
        CHECK_EQ(r.video->library().takes().size(), 2u);
        CHECK_EQ(r.video->library().takes().back()->variant("magicyuv") != nullptr, true);

        r.ok("take convert " + name + " to=ffv1");
        CHECK(r.jobsDone() && t->variant("ffv1") && t->variant("ffv1")->checked == "yes");
        r.ok("take convert " + name + " to=h265 height=90 bitrate=2");
        CHECK(r.jobsDone() && t->variant("h265_90p"));
        std::vector<uint32_t> seen;
        const auto numbers = [&](const std::string &file, int w, int h) {
            seen.clear();
            const av::Layout l = av::tightLayout(Pix::NV12, w, h);
            CHECK(decode(file, "nv12", w, h, [&](int, const uint8_t *b) { uint32_t n = 0; if (av::readPatternNumber(l, b, n)) seen.push_back(n); }) == (int)t->frames);
        };
        numbers(t->file(*t->variant("h264_share")), 320, 180);
        CHECK_EQ(seen.size(), t->frames);
        for (size_t i = 1; i < seen.size(); ++i) CHECK_EQ(seen[i], seen[i - 1] + 1);
        numbers(t->file(*t->variant("h265_90p")), 160, 90);
        std::string probe;
        CHECK(av::capture({"ffprobe", "-v", "error", "-show_entries", "stream_tags=timecode:stream=codec_type", "-of", "csv", t->file(*t->variant("h264_share"))}, 10000, probe));
        CHECK(probe.find(t->timecode.label()) != std::string::npos && probe.find("audio") != std::string::npos);
        CHECK(r.refused("take convert " + name + " to=h264 height=180").find("height:") == 0);
        CHECK(r.refused("take convert " + name + " to=ffv1").find("checked ffv1 copy already") != std::string::npos);
        CHECK(r.refused("take convert " + name + " to=magicyuv height=90").find("height:") == 0);

        // export
        std::filesystem::create_directories(dir + "/usb");
        r.ok("take export " + name + " " + dir + "/usb variant=ffv1");
        CHECK(r.jobsDone());
        CHECK(slurp(dir + "/usb/" + name + "_FFV1.mkv") == slurp(t->file(*t->variant("ffv1"))));
        CHECK(r.refused("take export " + name + " " + dir + "/usb variant=ffv1").find("already") != std::string::npos);
        CHECK(r.refused("take export " + name + " " + dir + "/nowhere").find("dir:") == 0);
        CHECK(r.refused("take export " + name + " " + dir + "/usb variant=h266").find("variant:") == 0);
        r.freeGb = 0;
        CHECK(r.refused("take export " + name + " " + dir + "/usb variant=raw").find("not enough room") != std::string::npos);
    }
}

int main(int argc, char **argv)
{
    WORKER_FIRST();
    TempDir dir;
    PART(copies);
    PART(corrupted);
    PART(failing);
    PART(queue);
    return finish();
}
