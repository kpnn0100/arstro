/* The service on the test pattern and on a fake camera: recording, look, photo, frame, guards, refusals. */
#include "Check.h"
#include "FakeCam.h"
#include <cmath>
#include <cstring>

using av::Pix;
static const char *kSmall = "set size=320x180 rate=60 pixels=NV16 lossless=off";

static void refusals(const std::string &dir)
{
    Rig r(dir + "/refuse");
    const auto no = [&](const std::string &line, const std::string &says) {
        const std::string e = r.refused(line);
        ++gChecks;
        if (e.find(says) == std::string::npos) { ++gFailed; std::printf("FAIL '%s' says '%s', not '%s'\n", line.c_str(), e.c_str(), says.c_str()); }
    };
    no("source video7", "there is no source 'video7'");
    no("source show video7", "id:");
    no("set source=video7", "source:");
    no("format pixels=NV12 size=100x100", "size:");
    no("format rate=61", "rate:");
    no("format rate=quick", "is not a frame rate");
    no("set pixels=P010", "pixels");
    no("set codec=h265 coder=rockchip", "rockchip");
    no("set lossless=prores", "lossless");
    no("set bitrate=9999", "bitrate");
    no("set container=avi", "container");
    no("set preview_width=4000", "preview_width");
    no("set lut=kodak", "lut:");
    no("set lut=cube:none", "there is no LUT 'none'");
    no("set lut=cube:../../x", "lut:");
    no("set exposure=9", "exposure");
    no("set scene=\"a b\"", "scene:");
    no("set shot=12345678901234567", "shot:");
    no("set audio=/dev/snd", "audio:");
    no("set storage=here", "storage:");
    no("set gpio_button=12", "gpio_button:");
    no("set look_burn=on coder=rockchip", "");
    no("record stop", "nothing is being recorded");
    no("record start mode=both", "mode");
    no("marker add", "nothing is being recorded");
    no("slate scene=\"no way\"", "scene:");
    no("slate take=0", "take");
    no("timecode set 25:00:00:00", "start:");
    no("lut add here.cube", "path:");
    no("lut add /none.cube", "path:");
    spit(dir + "/bad.cube", "LUT_3D_SIZE 2\n0 0 0\n");
    no("lut add " + dir + "/bad.cube", "needs 8 rows");
    no("lut remove x", "name:");
    for (const char *c : {"take show x", "take remove x", "take rename x y", "take note x text=a", "take check x", "take convert x to=h264", "take export x /tmp"}) no(c, "there is no take 'x'");
    no("takes csv here.csv", "path:");
    no("job cancel 1", "id:");
    no("jobs hold maybe", "on");
    no("disk test mb=1", "mb");
    no("analyze", "there is no picture");
    no("frame x.jpg", "out:");
    no("frame /etc/x.png", "out:");
    no("frame ../x.png", "out:");
    no("frame x.png source=video7", "source:");
    CHECK_EQ(r.get("available"), "true");
    // state says the same twice
    const std::string a = r.svc.run("state").text();
    CHECK(a.find("coders name=magicyuv") != std::string::npos);
    CHECK_EQ(a, r.svc.run("state").text());
}

static void guards(const std::string &dir)
{
    Rig r(dir + "/guards");
    r.ok(kSmall);
    r.freeGb = 2.9;
    CHECK(r.refused("record start mode=raw").find("2.9 GB free") != std::string::npos);
    r.freeGb = 3.1;
    r.ok("record start mode=raw");
    r.until([&] { return std::atoi(r.get("frames").c_str()) > 10; });
    r.freeGb = 1.4;
    r.event("take.saved");
    CHECK(r.last("recording.stopped").find("reason=disk") != std::string::npos);
    CHECK_EQ(r.count("recording.failed"), 0u);
    const auto t = r.video->library().takes().back();
    av::ArhInfo i;
    std::string e;
    CHECK(av::readArhInfo(t->file(t->variants[0]), i, e) && i.finalized && !i.repaired && i.frames == t->frames);  // cleanly
    CHECK(r.refused("photo").find("only 1.4 GB") != std::string::npos);
    r.freeGb = 100;
    r.ok("disk test mb=16");
    r.event("disk.tested");
    CHECK(std::atof(r.get("disk_speed_mb").c_str()) > 0);
    // a disk that is too slow for 4K60 raw
    r.end();
    spit(dir + "/slow.json", "");
    const std::string state = dir + "/guards";
    std::string found;
    for (const auto &f : std::filesystem::recursive_directory_iterator(state)) if (f.path().filename() == "disk.json") found = f.path();
    CHECK(!found.empty());
    spit(found, "{\"path\":\"" + state + "/takes\",\"mb_per_s\":500}");
    Rig s(state);
    s.ok("set size=3840x2160 rate=60 pixels=NV16");
    CHECK(s.refused("record start mode=raw").find("500 MB/s") != std::string::npos);
    s.ok(kSmall);
    s.record("mode=raw", 5);
}

/** The first frame of a raw take as the pattern draws it: nothing may have touched it. */
static void rawIsPattern(const std::string &file)
{
    av::ArhReader r;
    std::string e;
    CHECK(r.open(file, false, e));
    av::ArhChunk c;
    int n = 0;
    std::vector<uint8_t> got(r.info().layout.size), want(got.size());
    while (r.next(c))
    {
        if (!c.video) continue;
        CHECK(r.read(c, got.data()));
        uint32_t k = 0;
        CHECK(av::readPatternNumber(r.info().layout, got.data(), k));
        av::drawPattern(r.info().layout, k, want.data());
        CHECK(got == want);
        ++n;
    }
    CHECK(n > 0);
}
static double meanLuma(const std::string &file, int w, int h)
{
    uint64_t sum = 0, n = 0;
    decode(file, "gray", w, h, [&](int, const uint8_t *b) { for (int i = 0; i < w * h; ++i) sum += b[i]; n += (uint64_t)(w * h); });
    return n ? (double)sum / (double)n : -1;
}

static void looks(const std::string &dir)
{
    Rig r(dir + "/look");
    r.ok(kSmall);
    r.ok("set lossless=magicyuv raw_remove=off container=mkv codec=h264 exposure=-2");
    const auto file = [&](const char *kind) { const auto t = r.video->library().takes().back(); return t->file(*t->variant(kind)); };
    double mean[2][2];
    for (const int burn : {0, 1})
    {
        r.ok(std::string("set look_burn=") + (burn ? "on" : "off"));
        r.record("mode=raw", 12);
        CHECK(r.jobsDone());
        rawIsPattern(file("raw"));
        const auto t = r.video->library().takes().back();
        CHECK(t->variant("magicyuv") && t->variant("magicyuv")->checked == "yes");
        CHECK_EQ(t->look["exposure"].number(), -2.0);  // noted beside it
        CHECK(r.ok("take show " + t->name).find("exposure=-2") != std::string::npos);
        r.record("mode=video", 12);
        mean[burn][0] = meanLuma(file("h264"), 320, 180);
        r.ok("photo");
        const size_t n = r.count("take.saved");
        r.event("take.saved", n + 1);
        mean[burn][1] = meanLuma(file("photo"), 320, 180);
        rawIsPattern(file("raw"));
    }
    CHECK(mean[0][0] > 60 && mean[1][0] < mean[0][0] * 0.7);
    CHECK(mean[0][1] > 60 && mean[1][1] < mean[0][1] * 0.7);

    // a LUT of the user's own, in the preview and over a restart
    std::string black = "LUT_3D_SIZE 2\n";
    for (int i = 0; i < 8; ++i) black += "0 0 0\n";
    spit(dir + "/night.cube", black);
    r.ok("lut add " + dir + "/night.cube");
    r.ok("set lut=cube:night exposure=0 look_burn=off");
    CHECK(r.refused("lut remove night").find("in use") != std::string::npos);
    r.ok("frame dark.png");
    r.event("frame.saved");
    CHECK_EQ(meanLuma(r.get("frames_path") + "/dark.png", 320, 180), 0.0);
    r.ok("analyze");
    CHECK(r.svc.run("analyze").text().find("mean=0 ") == std::string::npos);  // the signal, not the look
    r.ok("set lut=none");
    r.ok("lut remove night");
}

static void coded(const std::string &dir)
{
    Rig r(dir + "/coded");
    r.ok("set size=320x180 rate=30 pixels=NV12 audio=test bitrate=8");
    r.ok("timecode set 10:00:00:00");
    r.ok("slate scene=12 shot=A take=3");
    for (const std::string container : {"mov", "mkv", "mp4"})
        for (const std::string codec : {"h264", "h265"})
        {
            r.ok("set container=" + container + " codec=" + codec);
            const size_t n = r.count("take.saved");
            r.ok("record start");
            CHECK_EQ(r.get("tally"), "recording");
            r.event("recording.started", r.count("recording.started") + 1);
            r.until([&] { return std::atoi(r.get("frames").c_str()) >= 10; });
            r.ok("marker add \"the kick\"");
            CHECK(r.refused("set rate=50").find("not while a take is recorded") != std::string::npos);
            CHECK(r.refused("record start").find("already") != std::string::npos);
            r.until([&] { return std::atoi(r.get("frames").c_str()) >= 25; });
            r.ok("record stop");
            r.event("take.saved", n + 1);
            const auto t = r.video->library().takes().back();
            const std::string f = t->file(t->variants[0]);
            CHECK_EQ(t->variants[0].kind, codec);
            CHECK(t->name.find("S12_SHA_T") == 0);
            CHECK(t->hasTimecode && t->timecode.label().find("10:00:") == 0);
            CHECK(t->markers.size() == 1 && t->markers[0].frame >= 9 && t->markers[0].frame <= 40);
            const av::Layout l = av::tightLayout(Pix::NV12, 320, 180);
            std::vector<uint32_t> seen;
            CHECK_EQ(decode(f, "nv12", 320, 180, [&](int, const uint8_t *b) { uint32_t k = 0; if (av::readPatternNumber(l, b, k)) seen.push_back(k); }), t->frames);
            CHECK_EQ(seen.size(), t->frames);
            for (size_t i = 1; i < seen.size(); ++i) CHECK_EQ(seen[i], seen[i - 1] + 1);
            std::string probe;
            CHECK(av::capture({"ffprobe", "-v", "error", "-show_entries", "stream=codec_name:stream_tags=timecode:format_tags=timecode", "-of", "csv", f}, 10000, probe));
            CHECK(probe.find(codec == "h264" ? "h264" : "hevc") != std::string::npos && probe.find(container == "mp4" ? "aac" : "pcm_s16le") != std::string::npos);
            CHECK(probe.find(t->timecode.label()) != std::string::npos);
            if (probe.find(t->timecode.label()) == std::string::npos) std::printf("  %s: %s", f.c_str(), probe.c_str());
        }
    CHECK_EQ(r.svc.text("take_number"), "9");  // counted up from 3, six takes
    r.ok("takes csv " + dir + "/list.csv");
    CHECK(slurp(dir + "/list.csv").find("the kick") != std::string::npos);
    const std::string name = r.video->library().takes().back()->name;
    r.ok("take note " + name + " text=\"good one\" good=true scene=13");
    CHECK(r.ok("take show " + name).find("good=true") != std::string::npos);
    r.ok("take rename " + name + " \"The End\"");
    r.ok("take remove \"The End\"");
    CHECK_EQ(r.video->library().takes().size(), 5u);

    // the coder dies in the middle: the take ends with a reason, the service and the next take go on
    script(dir + "/dies", "head -c 500000 >/dev/null\necho 'out of steam' >&2\nexit 9\n");
    ::setenv("SYNOS_FFMPEG", (dir + "/dies").c_str(), 1);
    r.ok("record start");
    r.event("recording.failed");
    ::unsetenv("SYNOS_FFMPEG");
    CHECK(r.last("recording.failed").find("out of steam") != std::string::npos);
    CHECK(r.until([&] { return r.get("recording") == "false" && r.get("finishing") == "false"; }));
    r.record("", 10);
    CHECK_EQ(r.count("recording.failed"), 1u);
}

/** The microphone (a script, as fast as a real one) is pulled out a second into a take: the picture goes on, the sound is filled with silence. */
static void deadSound(const std::string &dir)
{
    Rig r(dir + "/dead");
    script(dir + "/mic", "case \"$*\" in *\"-f alsa\"*) for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do head -c 9600 /dev/zero | tr '\\0' '\\1'; sleep 0.05; done; sleep 1; exit 1;; esac\nexec ffmpeg \"$@\"\n");
    ::setenv("SYNOS_FFMPEG", (dir + "/mic").c_str(), 1);
    r.ok("set size=320x180 rate=30 pixels=NV12 raw_remove=off lossless=magicyuv audio=alsa:null container=mkv");
    for (const std::string mode : {"video", "raw"})
    {
        const auto t = r.record("mode=" + mode, 100);
        CHECK(t && r.jobsDone());
        CHECK_EQ(r.count("recording.failed"), 0u);
        CHECK(!r.get("audio_reason").empty());
        if (mode == "raw") CHECK(t->variant("magicyuv") && t->variant("magicyuv")->checked == "yes");
        std::string pcm;
        CHECK(av::capture({"ffmpeg", "-v", "error", "-nostdin", "-i", t->file(mode == "raw" ? *t->variant("magicyuv") : t->variants[0]), "-map", "0:a", "-f", "s16le", "pipe:1"}, 10000, pcm));
        const double s = (double)pcm.size() / 192000, picture = t->seconds();
        CHECK(s > picture - 1.2 && s < picture + 0.3);
        // silence until the helper is up, then its sound, then silence again
        const size_t from = pcm.find('\1'), to = pcm.rfind('\1');
        CHECK(pcm.size() > 200000 && from < 192000 && to > from + 10000 && to < pcm.size() - 4);
        if (from >= 192000 || to >= pcm.size() - 4) std::printf("  sound from byte %zu to %zu of %zu\n", from, to, pcm.size());
        if (!(s > picture - 1.2)) std::printf("  sound %.2f s, picture %.2f s\n", s, picture);
        r.until([&] { return r.get("capturing") == "false"; }, 9000);  // the next take starts the source again
    }
    ::unsetenv("SYNOS_FFMPEG");
}

static void pictures(const std::string &dir)
{
    Rig r(dir + "/pictures");
    r.ok(kSmall);
    CHECK_EQ(r.get("capturing"), "false");  // nobody asked for a picture yet
    CHECK(r.ok("frame a.png").find("waiting=true") != std::string::npos);
    r.event("frame.saved");
    const std::string frames = r.get("frames_path");
    CHECK_EQ(decode(frames + "/a.png", "bgr24", 320, 180, [](int, const uint8_t *) {}), 1);
    CHECK(r.ok("frame b.png").find("waiting=true") == std::string::npos);
    CHECK(std::filesystem::exists(frames + "/b.png"));
    // other ways out of the folder
    std::filesystem::create_directory_symlink("/dev/shm", dir + "/pictures/run/link");
    CHECK(r.refused("frame " + dir + "/pictures/run/link/x.png").find("out:") == 0);
    CHECK(r.refused("frame " + dir + "/pictures/run/../x.png").find("out:") == 0);
    CHECK(r.refused("frame " + dir + "/pictures/run/none/x.png").find("out:") == 0);
    CHECK(!r.svc.run("frame").ok);
    const std::string a = r.ok("analyze --waveform");
    CHECK(a.find("waveform columns=") != std::string::npos && a.find("histogram bins=") != std::string::npos);
    r.ok("photo");
    CHECK(r.refused("photo").find("still being written") != std::string::npos);
    r.event("take.saved");
    const auto t = r.video->library().takes().back();
    CHECK(t->kind == "photo" && t->variant("photo") && t->variant("raw"));
    rawIsPattern(t->file(*t->variant("raw")));
    CHECK(r.refused("take convert " + t->name + " to=h264").find("is a photo") != std::string::npos);
    CHECK(r.refused("take remove " + t->name + " variant=h264").find("variant:") == 0);

    // the shared page keeps the capture alive by itself, and lets it go
    CHECK(r.until([&] { return r.get("capturing") == "false"; }, 9000));
    av::PreviewReader p;
    CHECK(p.open(r.get("preview_path")) && p.serviceRunning());
    std::vector<uint8_t> px;
    av::PreviewInfo i;
    p.read(px, i);
    p.wantFrames();
    int got = 0;
    r.until([&] { got += p.read(px, i); return got > 10; }, 5000);
    CHECK(got > 10 && i.width == 320 && i.height == 180);
    av::PreviewScopes s;
    CHECK(p.scopes(s) && s.mean > 10 && s.mean < 90);
    CHECK(r.until([&] { return r.get("capturing") == "false"; }, 9000));  // the viewer "crashed"
}

static void camera(const std::string &dir)
{
    std::filesystem::create_directories(dir + "/devs");
    spit(dir + "/devs/video0", "");
    ::setenv("SYNOS_VIDEO_DEVICES", (dir + "/devs").c_str(), 1);
    auto cam = std::make_shared<FakeCam>();
    {
        Rig r(dir + "/camera", [&](av::Hooks &h) { h.v4l2 = cam; });
        const std::string list = r.svc.run("state").text();
        CHECK(list.find("Fake cam") != std::string::npos && list.find("MJPG") != std::string::npos);
        // a picture from the camera while the pattern stays chosen
        r.ok("frame cam.png source=video0");
        r.event("frame.saved", 1);
        CHECK_EQ(r.svc.text("source"), "test");
        CHECK_EQ(cam->streaming.load(), 0); CHECK_EQ(cam->opens.load(), 0);
        r.ok("preview start");
        r.until([&] { return r.get("signal") == "true"; });
        CHECK_EQ(cam->streaming.load(), 0);  // nobody asked for the camera

        r.ok("source video0");
        r.ok("set lossless=magicyuv raw_remove=off");
        CHECK_EQ(r.get("format"), "YUY2");
        const auto t = r.record("mode=raw", 20);
        CHECK(r.jobsDone() && t && t->variant("magicyuv") && t->variant("magicyuv")->checked == "yes");  // rows with padding
        av::ArhInfo i;
        std::string e;
        CHECK(av::readArhInfo(t->file(*t->variant("raw")), i, e) && i.layout.strides[0] == 704);
        // the cable comes out
        r.ok("record start mode=raw");
        r.until([&] { return std::atoi(r.get("frames").c_str()) >= 10; });
        cam->unplugged = true;
        r.event("take.saved", 2);
        CHECK(r.last("recording.stopped").find("unplugged") != std::string::npos);
        CHECK(r.get("reason").find("unplugged") != std::string::npos);
        CHECK(r.video->library().takes().back()->frames >= 10);
        CHECK(r.jobsDone());
    }
    CHECK_EQ(cam->opens.load(), 0); CHECK_EQ(cam->streaming.load(), 0);
    cam->unplugged = false; cam->hdmi = true; cam->signal = false;
    {
        Rig r(dir + "/hdmi", [&](av::Hooks &h) { h.v4l2 = cam; });
        const auto listed = [&](const char *words) { return r.svc.run("state").text().find(words) != std::string::npos; };
        CHECK(listed("no signal on the HDMI input"));
        CHECK(!r.svc.run("set source=video0").ok);
        // the node stays while the signal comes and goes: nobody asks for a scan (R-VIDEO-11)
        cam->powered = true;
        CHECK(r.until([&] { return listed("sends no picture"); }));
        cam->signal = true;
        CHECK(r.until([&] { return !listed("sends no picture"); }));
        r.ok("source video0");
        CHECK(r.until([&] { return r.get("width") == "320"; }));
        CHECK_EQ(r.get("available"), "true");
        cam->signal = false;
        CHECK(r.until([&] { return r.get("available") == "false"; }));
        cam->signal = true;
        CHECK(r.until([&] { return r.get("available") == "true"; }));
        r.ok("frame hdmi.png");
        r.event("frame.saved", 1);
        r.until([&] { return r.get("capturing") == "false"; });
        // The link breaks for a moment while somebody looks: the picture comes back by itself.
        const auto look = [&](const char *want) { return r.until([&] { r.svc.run("preview start"); return r.get("signal") == want; }); };
        CHECK(look("true"));
        cam->signal = false;
        CHECK(look("false"));
        cam->signal = true;
        CHECK(look("true"));
        CHECK_EQ(cam->streaming.load(), 1);
        r.until([&] { return r.get("capturing") == "false"; });
        // another program that streams from it is the reason given, not "no signal"
        cam->taken = true;
        r.svc.run("frame busy.png");
        CHECK(r.until([&] { return r.get("reason").find("another program is using") != std::string::npos; }));
        cam->taken = false;
    }
    ::setenv("SYNOS_VIDEO_DEVICES", (dir + "/none").c_str(), 1);
}

int main(int argc, char **argv)
{
    WORKER_FIRST();
    TempDir dir;
    PART(refusals);
    PART(guards);
    PART(looks);
    PART(coded);
    PART(deadSound);
    PART(pictures);
    PART(camera);
    return finish();
}
