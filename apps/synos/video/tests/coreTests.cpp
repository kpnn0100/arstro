/* The parts without a service: pixels against FFmpeg's own, looks, timecode, a fake driver, command lines. */
#include "Check.h"
#include "FakeCam.h"
#include "synosvideo/Preview.h"
#include <cmath>

using av::Pix;
static bool near(double a, double b, double by) { return std::fabs(a - b) <= by; }

static void json()
{
    av::Json j;
    std::string e;
    CHECK(av::Json::parse(R"({"big":18446744073709551615,"a":[1,-2.5e3,true,null],"s":"\u00e9\n\"","x":{"unknown":1}})", j, e));
    CHECK_EQ(j.dump(), "{\"big\":18446744073709551615,\"a\":[1,-2500,true,null],\"s\":\"\xc3\xa9\\n\\\"\",\"x\":{\"unknown\":1}}");
    CHECK_EQ(j["s"].text(), "\xc3\xa9\n\"");
    CHECK(j["none"]["deeper"].isNull());
    for (const char *bad : {"", "{", "{\"a\":}", "[1,]", "{\"a\":1}x", "\"\\q\"", "nul"}) CHECK(!av::Json::parse(bad, j, e));
    CHECK(!av::Json::parse(std::string(100000, '['), j, e));  // no stack to eat
}

static void pixels(const std::string &dir)
{
    const struct { Pix p; const char *ff; } all[] = {{Pix::NV12, "nv12"}, {Pix::NV21, "nv21"}, {Pix::NV16, nullptr}, {Pix::NV24, "nv24"}, {Pix::YUY2, "yuyv422"}, {Pix::UYVY, "uyvy422"}, {Pix::BGR, "bgr24"}, {Pix::RGB, "rgb24"}, {Pix::NV61, nullptr}};
    for (const auto &f : all)
    {
        const av::Layout l = av::tightLayout(f.p, 64, 32);
        const auto raw = noise(l.size, 7);
        for (const bool ffv1 : {false, true})
        {
            const std::string planar = av::planarName(f.p, ffv1);
            std::vector<uint8_t> mine(av::planarSize(planar, 64, 32));
            av::toPlanar(l, raw.data(), planar, mine.data());
            av::Difference d;
            CHECK(av::compareRaw(l, raw.data(), planar, mine.data(), d));
            // every single byte counts
            for (size_t i = 0; i < mine.size(); i += 97)
            {
                if (planar == "bgr0" && i % 4 == 3) continue;
                mine[i] ^= 1;
                CHECK(!av::compareRaw(l, raw.data(), planar, mine.data(), d) && !d.plane.empty());
                mine[i] ^= 1;
            }
            if (f.p == Pix::NV16 || f.p == Pix::NV61)  // FFmpeg 4.4 does not read these; they are planes with U and V side by side
            {
                bool good = std::equal(mine.begin(), mine.begin() + 2048, raw.begin());
                for (size_t i = 0; i < 1024; ++i) { const size_t u = f.p == Pix::NV61; good &= mine[2048 + i] == raw[2048 + 2 * i + u] && mine[3072 + i] == raw[2048 + 2 * i + 1 - u]; }
                CHECK(good);
            }
            if (!f.ff) continue;
            spit(dir + "/in.raw", std::string(raw.begin(), raw.end()));
            std::string out;
            CHECK(av::capture({"ffmpeg", "-v", "error", "-nostdin", "-y", "-f", "rawvideo", "-pix_fmt", f.ff, "-s", "64x32", "-i", dir + "/in.raw", "-f", "rawvideo", "-pix_fmt", planar, dir + "/out.raw"}, 10000, out));
            std::string theirs = slurp(dir + "/out.raw");
            CHECK_EQ(theirs.size(), mine.size());
            if (planar == "bgr0") for (size_t i = 3; i < theirs.size(); i += 4) theirs[i] = (char)mine[i];
            const bool same = theirs == std::string(mine.begin(), mine.end());
            if (!same) std::printf("  %s to %s differs from FFmpeg's\n", f.ff, planar.c_str());
            CHECK(same);
        }
        // the burned number survives every layout, and rows with padding
        av::Layout big = av::tightLayout(f.p, 320, 180);
        std::vector<uint8_t> b(big.size);
        for (const uint32_t n : {0u, 1u, 12345u, 0xABCDEFu})
        {
            av::drawPattern(big, n, b.data());
            uint32_t got = 99;
            CHECK(av::readPatternNumber(big, b.data(), got));
            CHECK_EQ(got, n);
            av::Picture p;
            av::toPicture(big, b.data(), 160, p);
            CHECK_EQ(p.width, 160); CHECK_EQ(p.height, 90);
        }
    }
    // known colours: limited range Rec.709 white, black and red
    av::Layout l = av::tightLayout(Pix::NV12, 16, 16);
    l.bt709 = true;
    std::vector<uint8_t> b(l.size);
    const auto colour = [&](uint8_t y, uint8_t u, uint8_t v, int r, int g, int bl) {
        for (size_t i = 0; i < 256; ++i) b[i] = y;
        for (size_t i = 256; i < b.size(); i += 2) { b[i] = u; b[i + 1] = v; }
        av::Picture p;
        av::toPicture(l, b.data(), 16, p);
        const uint8_t *q = p.at(8, 8);
        if (!near(q[2], r, 2)) std::printf("  %d %d %d\n", q[2], q[1], q[0]);
        CHECK(near(q[2], r, 2) && near(q[1], g, 2) && near(q[0], bl, 2) && q[3] == 255);
    };
    colour(235, 128, 128, 255, 255, 255);
    colour(16, 128, 128, 0, 0, 0);
    colour(63, 102, 240, 255, 0, 0);
    l.full = true;
    colour(128, 128, 128, 128, 128, 128);
    // a header that lies about its planes
    l.offsets[1] = l.size;
    CHECK(!av::sane(l));
}

static void timecode()
{
    av::Timecode t;
    std::string e;
    CHECK(av::Timecode::parse("00:00:59;29", 30000, 1001, t, e));
    CHECK_EQ(t.plus(1).label(), "00:01:00;02");  // two labels dropped
    CHECK(av::Timecode::parse("00:09:59;29", 30000, 1001, t, e));
    CHECK_EQ(t.plus(1).label(), "00:10:00;00");  // but not in every tenth minute
    CHECK(!av::Timecode::parse("00:01:00;00", 30000, 1001, t, e) && e.find("does not exist") != std::string::npos);
    CHECK(av::Timecode::parse("00:00:59;59", 60000, 1001, t, e));
    CHECK_EQ(t.plus(1).label(), "00:01:00;04");
    CHECK(av::Timecode::parse("23:59:59:24", 25, 1, t, e));
    CHECK_EQ(t.plus(1).label(), "00:00:00:00");
    CHECK_EQ(t.frames, 86400 * 25 - 1);
    for (const char *bad : {"1:2", "24:00:00:00", "00:60:00:00", "00:00:00:25", "aa:bb:cc:dd", ""}) CHECK(!av::Timecode::parse(bad, 25, 1, t, e));
    t = {0, 24000, 1001};
    CHECK_EQ(t.base(), 24); CHECK(!t.drop());
    int n = 0, d = 0;
    CHECK(av::parseRate("59.94", n, d) && n == 60000 && d == 1001);
    CHECK(av::parseRate("25", n, d) && n == 25 && d == 1);
    CHECK(!av::parseRate("fast", n, d) && !av::parseRate("0", n, d) && !av::parseRate("-5", n, d));
    CHECK(av::Timecode::parse("01:02:03:04", 25, 1, t, e));
    av::Timecode back;
    CHECK(av::Timecode::fromJson(t.json(1000), back));
    CHECK_EQ(back.label(), "01:02:03:04");
}

static void look()
{
    av::Cube c;
    std::string e;
    // red fastest; this one swaps red and blue
    const std::string swap = "TITLE \"t\"\n# note\nLUT_3D_SIZE 2\n0 0 0\n0 0 1\n0 1 0\n0 1 1\n1 0 0\n1 0 1\n1 1 0\n1 1 1\n";
    CHECK(av::parseCube(swap, c, e));
    float in[3] = {0.2f, 0.5f, 0.9f}, out[3];
    c.apply(in, out);
    CHECK(near(out[0], 0.9, 1e-5) && near(out[1], 0.5, 1e-5) && near(out[2], 0.2, 1e-5));
    // trilinear: one corner lit, so the answer is the product of the three weights
    CHECK(av::parseCube("LUT_3D_SIZE 2\n0 0 0\n0 0 0\n0 0 0\n0 0 0\n0 0 0\n0 0 0\n0 0 0\n1 1 1\n", c, e));
    c.apply(in, out);
    CHECK(near(out[0], 0.2 * 0.5 * 0.9, 1e-5));
    for (const char *bad : {"", "LUT_3D_SIZE 2\n0 0 0\n", "LUT_1D_SIZE 4\n", "LUT_3D_SIZE 900\n", "LUT_3D_SIZE 2\n0 0 zero\n"}) { e.clear(); CHECK(!av::parseCube(bad, c, e) && !e.empty()); }

    const auto one = [](const av::LookPlan &p, float r, float g, float b) { av::Look l(p, nullptr); const float i[3] = {r, g, b}; std::array<float, 3> o{}; l.apply(i, o.data()); return o; };
    av::LookPlan p;
    auto o = one(p, 0.1f, 0.5f, 0.8f);
    CHECK(near(o[0], 0.1, 2e-3) && near(o[1], 0.5, 2e-3) && near(o[2], 0.8, 2e-3));  // nothing asked, nothing done
    p.exposure = 1;
    CHECK(near(one(p, 0.4f, 0.4f, 0.4f)[1], 0.4 * std::pow(2, 1 / 2.2), 3e-3));  // a stop is twice the light
    p = {}; p.contrast = 2;
    const double grey = std::pow(0.18, 1 / 2.2);
    CHECK(near(one(p, (float)grey, (float)grey, (float)grey)[0], grey, 3e-3));
    CHECK(near(one(p, 0.6f, 0.6f, 0.6f)[0], (0.6 - grey) * 2 + grey, 3e-3));
    p = {}; p.saturation = 0;
    o = one(p, 1, 0, 0);
    CHECK(near(o[0], 0.2126, 3e-3) && near(o[1], 0.2126, 3e-3) && near(o[2], 0.2126, 3e-3));
    p = {}; p.temperature = 50;
    o = one(p, 0.5f, 0.5f, 0.5f);
    CHECK(o[0] > 0.51 && o[2] < 0.49);
    p = {}; p.tint = 50;
    o = one(p, 0.5f, 0.5f, 0.5f);
    CHECK(o[1] < 0.49 && o[0] > 0.5 && o[2] > 0.5);
    // the published middle greys: S-Log3 41 %, V-Log 42 % of the code range are 18 % light: 0.409 in Rec.709
    p = {}; p.lut = "slog3";
    CHECK(near(one(p, (420 - 64) / 876.f, (420 - 64) / 876.f, (420 - 64) / 876.f)[1], 0.409, 5e-3));
    p.lut = "vlog";
    CHECK(near(one(p, (433 - 64) / 876.f, (433 - 64) / 876.f, (433 - 64) / 876.f)[1], 0.409, 8e-3));
    for (const auto &id : av::builtinLuts()) CHECK(av::builtinLutName(id).find("approximation") != std::string::npos);
    // the whole look as a .cube gives the same picture
    p.saturation = 1.2; p.exposure = 0.3;
    av::Look l(p, nullptr);
    CHECK(av::parseCube(l.cubeText(), c, e));
    const float q[3] = {0.45f, 0.4f, 0.35f};
    float a[3], b[3];
    l.apply(q, a); c.apply(q, b);
    for (int i = 0; i < 3; ++i) CHECK(near(a[i], b[i], 0.01));
}

static void monitor()
{
    av::Picture p;
    p.width = 128; p.height = 40;
    p.bgra.assign(128 * 40 * 4, 255);
    for (int y = 0; y < 40; ++y) for (int x = 0; x < 64; ++x) std::memset(&p.bgra[((size_t)y * 128 + (size_t)x) * 4], 0, 3);
    av::Analysis a;
    av::analyze(p, 95, a);
    CHECK(near(a.mean, 50, 0.1) && near(a.black, 50, 0.1) && near(a.white, 50, 0.1) && near(a.zebra, 50, 0.1));
    CHECK(near(a.bands[0], 50, 0.1) && near(a.bands[5], 50, 0.1));
    CHECK(near(a.peaking, 100.0 / 128, 0.1));  // one column of edges
    CHECK_EQ((int)a.hist[0], 255); CHECK_EQ((int)a.hist[127], 255); CHECK_EQ((int)a.hist[64], 0);
    CHECK_EQ((int)a.wave[0], 255);                                       // black, at the left, in row 0
    CHECK_EQ((int)a.wave[av::kWaveLevels * av::kWaveColumns - 1], 255);  // white, at the right, in the last
    const av::Picture was = p;
    av::drawOverlay(av::Overlay::FalseColor, was, 95, 0, p);
    CHECK_EQ((int)p.at(80, 10)[2], 0xff); CHECK_EQ((int)p.at(80, 10)[1], 0x2a);
    CHECK_EQ((int)p.at(10, 10)[0], 0xbf);
}

static void choosing()
{
    av::SourceInfo s;
    s.id = "cam";
    s.modes = {{Pix::YUY2, 640, 480, {{30, 1}, {15, 1}}}, {Pix::NV12, 1280, 720, {{30, 1}}}};
    av::Chosen c;
    std::string e;
    CHECK(av::choose(s, "auto", "auto", "auto", c, e));
    CHECK(av::choose(s, "YUY2", "auto", "15", c, e) && c.width == 640 && c.fpsN == 15);
    const struct { const char *p, *z, *r, *key, *says; } bad[] = {{"BGR", "auto", "auto", "pixels:", "YUY2"}, {"NV12", "640x480", "auto", "size:", "1280x720"}, {"YUY2", "auto", "60", "rate:", "30"}};
    for (const auto &b : bad) { CHECK(!av::choose(s, b.p, b.z, b.r, c, e)); CHECK(e.find(b.key) == 0 && e.find(b.says) != std::string::npos); }
    s.modes.clear(); s.unusable = {"MJPG"};
    CHECK(!av::choose(s, "auto", "auto", "auto", c, e) && e.find("MJPG") != std::string::npos);
}

static void driver()
{
    auto cam = std::make_shared<FakeCam>();
    const av::SourceInfo i = av::probeV4l2(*cam, "video0", "/dev/video0");
    CHECK_EQ(i.name, "Fake cam"); CHECK_EQ(i.kind, "camera"); CHECK_EQ(i.reason, "");
    CHECK_EQ(i.modes.size(), 1u); CHECK_EQ(i.modes[0].rates.size(), 2u); CHECK_EQ(i.modes[0].rates[0].first, 60);
    CHECK_EQ(i.unusable.size(), 1u);
    CHECK_EQ(cam->opens.load(), 0); CHECK_EQ(cam->streaming.load(), 0);  // it only asked
    av::Chosen c;
    std::string e;
    CHECK(av::choose(i, "auto", "auto", "auto", c, e));
    const auto s = av::makeV4l2(cam, i, c);
    CHECK(s->start(e));
    CHECK_EQ(s->layout->strides[0], 704u); CHECK(!s->layout->bt709);
    const auto pool = std::make_shared<av::FramePool>();
    std::shared_ptr<av::Frame> f;
    uint32_t n = 99;
    CHECK(s->grab(*pool, f, 100, e) == av::Grab::Frame && av::readPatternNumber(*f->layout, f->data.data(), n) && n == 0);
    cam->badFrames = 1;
    CHECK(s->grab(*pool, f, 100, e) == av::Grab::Nothing);
    CHECK(s->grab(*pool, f, 100, e) == av::Grab::Frame && f->seq == 2);  // the bad one is a gap in the count
    cam->seq = 0xFFFFFFFF;
    CHECK(s->grab(*pool, f, 100, e) == av::Grab::Frame);
    const uint64_t before = f->seq;
    CHECK(s->grab(*pool, f, 100, e) == av::Grab::Frame && f->seq == before + 1);  // over the end of 32 bits
    cam->unplugged = true;
    CHECK(s->grab(*pool, f, 100, e) == av::Grab::Gone);
    CHECK(e.find("unplugged") != std::string::npos);
    s->stop();
    CHECK_EQ(cam->opens.load(), 0);
    cam->unplugged = false; cam->hdmi = true; cam->signal = false;
    const av::SourceInfo h = av::probeV4l2(*cam, "video0", "/dev/video0");
    CHECK_EQ(h.kind, "hdmi"); CHECK(h.reason.find("no signal") != std::string::npos);
    cam->signal = true;
    const av::SourceInfo g = av::probeV4l2(*cam, "video0", "/dev/video0");
    CHECK(g.reason.empty() && g.modes.size() == 1 && g.modes[0].rates[0].first == 50);
    CHECK(g.modes[0].pix == av::Pix::YUY2);  // what is sent, not the cheapest of the list
}

static void commands()
{
    const auto text = [](const av::Argv &a) { std::string s = " "; for (const auto &x : a) s += x + " "; return s; };
    const auto has = [](const std::string &s, const std::string &what) { ++gChecks; if (s.find(what) == std::string::npos) { ++gFailed; std::printf("FAIL no '%s' in%s\n", what.c_str(), s.c_str()); } };
    av::EncodePlan p;
    p.layout = av::tightLayout(Pix::NV24, 3840, 2160);
    p.fpsN = 60000; p.fpsD = 1001; p.bitrate = 60; p.out = "/x/a.mov"; p.coder = "mpph265enc"; p.audio.present = true;
    std::string s = text(av::encodeCommand(p));
    for (const char *w : {" -e ", "format=y444", "framerate=60000/1001", "format=NV12", "framerate=60/1", "mpph265enc", "bps=60000000", "gop=60", "reserved-moov-update-period", "fd=3", "location=/x/a.mov"}) has(s, w);
    p.layout.pix = Pix::BGR;
    has(text(av::encodeCommand(p)), "format=gbr");
    p.coder = "libx265"; p.timecode = "01:00:00;00"; p.layout.pix = Pix::NV12;
    s = text(av::encodeCommand(p));
    for (const char *w : {"-pix_fmt yuv420p", "-framerate 60000/1001", "-tag:v hvc1", "-timecode 01:00:00;00", "frag_keyframe", "pcm_s16le", "pipe:3"}) has(s, w);
    p.container = "mp4"; p.live = false;
    s = text(av::encodeCommand(p));
    has(s, "-c:a aac"); has(s, "+faststart");
}

static void preview(const std::string &dir)
{
    const std::string path = dir + "/video.preview";
    av::PreviewReader none;
    CHECK(!none.open(path));
    av::Preview v;
    std::string e;
    CHECK(v.open(path, e));
    v.start({});
    av::PreviewPlan plan;
    plan.width = 160; plan.fps = 60;
    v.set(plan);
    av::PreviewReader r;
    CHECK(r.open(path));
    std::vector<uint8_t> px;
    av::PreviewInfo info;
    CHECK(!r.read(px, info));  // nothing shown yet
    r.wantFrames();
    CHECK(v.viewer() > 0 && v.viewer() <= av::monotonicNs());
    const auto l = std::make_shared<av::Layout>(av::tightLayout(Pix::NV12, 320, 180));
    // a reader in another thread sees whole pictures only
    std::atomic<bool> stop{false};
    std::atomic<int> got{0}, torn{0};
    std::thread t([&] {
        std::vector<uint8_t> b;
        av::PreviewInfo i;
        while (!stop)
            if (r.read(b, i)) { ++got; for (size_t k = 4; k < b.size(); k += 4) if (b[k] != b[0]) { ++torn; break; } }
    });
    for (int i = 0; i < 40; ++i)
    {
        auto f = std::make_shared<av::Frame>();
        f->layout = l; f->data.assign(l->size, 128); std::fill(f->data.begin(), f->data.begin() + 320 * 180, (uint8_t)(20 + i * 5));
        f->seq = (uint64_t)i; f->pts = av::monotonicNs();
        v.frame(f);
        std::this_thread::sleep_for(std::chrono::milliseconds(18));
    }
    stop = true;
    t.join();
    CHECK(got > 20); CHECK_EQ(torn.load(), 0);
    const auto p = v.latest();
    CHECK(p && p->width == 160 && p->height == 90);
    v.stop();
}

static void takes(const std::string &dir)
{
    av::Library l;
    l.load(dir + "/lib");
    std::string e;
    const auto a = l.create("A", e), b = l.create("A", e);
    CHECK(a && b && b->name == "A_2");
    a->kind = "raw"; a->state = "done"; a->frames = 50; a->fpsN = 25; a->width = 320; a->height = 180; a->note = "=cmd, \"x\"";
    a->hasTimecode = true; CHECK(av::Timecode::parse("10:00:00:00", 25, 1, a->timecode, e));
    a->markers = {{25, "kick"}};
    a->put({"raw", ".arh", 10, "", ""});
    spit(a->file(a->variants[0]), "0123456789");
    CHECK(a->save(e)); b->kind = "raw"; b->state = "done"; CHECK(b->save(e));
    const std::string csv = l.csv();
    CHECK(csv.find("A.arh,") != std::string::npos && csv.find("10:00:00:00,10:00:02:00,00:00:02:00") != std::string::npos && csv.find("\"'=cmd, \"\"x\"\"\"") != std::string::npos && csv.find("10:00:01:00 kick") != std::string::npos);
    CHECK(!l.rename(*a, "A_2", e) && e.find("already") != std::string::npos);
    CHECK(l.rename(*a, "Scene 1", e));
    CHECK_EQ(slurp(dir + "/lib/Scene 1/Scene 1.arh"), "0123456789");
    // the power went between the folder's new name and the file's; and a half-written file is left
    std::filesystem::rename(dir + "/lib/Scene 1/Scene 1.arh", dir + "/lib/Scene 1/Old.arh");
    std::filesystem::rename(dir + "/lib/Scene 1", dir + "/lib/New");
    std::filesystem::rename(dir + "/lib/New/Old.arh", dir + "/lib/New/Scene 1.arh");
    spit(dir + "/lib/New/New_MAGICYUV.mkv.part", "half");
    av::Library again;
    again.load(dir + "/lib");
    CHECK(again.find("New") && again.find("New")->markers.size() == 1 && again.find("New")->note == a->note);
    CHECK_EQ(slurp(dir + "/lib/New/New.arh"), "0123456789");
    CHECK(!std::filesystem::exists(dir + "/lib/New/New_MAGICYUV.mkv.part"));
    for (const char *bad : {"", ".x", "a/b", "..", "a\nb"}) CHECK(!av::goodTakeName(bad));
}

static void png(const std::string &dir)
{
    const av::Layout l = av::tightLayout(Pix::BGR, 320, 180);
    std::vector<uint8_t> raw(l.size);
    av::drawPattern(l, 42, raw.data());
    av::Picture p;
    av::toPicture(l, raw.data(), 320, p);
    std::string e;
    CHECK(av::writePng(dir + "/p.png", p, e));
    int n = decode(dir + "/p.png", "bgr24", 320, 180, [&](int, const uint8_t *b) { CHECK(std::equal(raw.begin(), raw.end(), b)); });
    CHECK_EQ(n, 1);
}

int main(int argc, char **argv)
{
    WORKER_FIRST();
    TempDir dir;
    json(); pixels(dir.path); timecode(); look(); monitor(); choosing(); driver(); commands(); preview(dir.path); takes(dir.path); png(dir.path);
    return finish();
}
