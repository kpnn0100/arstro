/* The .arh container: exact round trips, every kind of cut, damage, a file that is still growing. */
#include "Check.h"
#include <cstring>
#include <thread>

using av::Pix;

struct Sample
{
    av::Layout layout;
    std::vector<std::vector<uint8_t>> frames, sounds;
    std::vector<uint64_t> ends;  // where each chunk ends in the file
    std::vector<bool> isVideo;
};
/** `n` frames of noise, padded rows, with a sound chunk after each when asked for. */
static Sample write(const std::string &path, int n, bool sound, bool finalize, uint64_t skipAt = 0)
{
    Sample s;
    s.layout = av::tightLayout(Pix::NV16, 32, 16);
    s.layout.strides = {40, 40}; s.layout.offsets = {0, 640}; s.layout.size = 1280;
    av::Json meta = av::Json::object(), a = av::Json::object();
    meta.set("format", "ARH").set("version", 1).set("video", av::arhVideoMeta(s.layout, 30000, 1001));
    a.set("format", "S16LE").set("rate", 48000).set("channels", 2);
    if (sound) meta.set("audio", a); else meta.set("audio", av::Json());
    av::ArhWriter w;
    std::string e;
    CHECK(w.open(path, meta, e));
    uint64_t samples = 0;
    for (int i = 0; i < n; ++i)
    {
        s.frames.push_back(noise(s.layout.size, 1000 + (uint32_t)i));
        // pixels that look like a chunk header must not fool the resync
        if (i % 3 == 1) std::memcpy(&s.frames.back()[200], "VFRM\x00\x05\x00\x00", 8);
        CHECK(w.video(s.frames.back().data(), s.layout.size, (uint64_t)i * 33366666, (uint64_t)i + (skipAt && (uint64_t)i >= skipAt ? 2 : 0), e));
        s.ends.push_back(w.bytes()); s.isVideo.push_back(true);
        if (!sound) continue;
        s.sounds.push_back(noise(400, 5000 + (uint32_t)i));
        CHECK(w.audio(s.sounds.back().data(), 400, (uint64_t)i * 33366666, samples, e));
        samples += 100;
        s.ends.push_back(w.bytes()); s.isVideo.push_back(false);
    }
    if (finalize) { CHECK(w.finalize(e)); CHECK(!w.finalize(e)); }
    return s;
}
/** Every frame and sound chunk of the file, in order. */
static void read(const std::string &path, std::vector<std::vector<uint8_t>> &frames, std::vector<std::vector<uint8_t>> &sounds, av::ArhReader &r)
{
    std::string e;
    CHECK(r.open(path, false, e));
    av::ArhChunk c;
    while (r.next(c))
    {
        std::vector<uint8_t> b(c.size);
        CHECK(r.read(c, b.data()));
        (c.video ? frames : sounds).push_back(b);
    }
}

static void roundTrip(const std::string &dir)
{
    for (const bool sound : {false, true})
    {
        const std::string p = dir + (sound ? "/s.arh" : "/n.arh");
        const Sample s = write(p, 9, sound, true);
        std::vector<std::vector<uint8_t>> f, a;
        av::ArhReader r;
        read(p, f, a, r);
        CHECK(f == s.frames);
        CHECK(a == s.sounds);
        CHECK(r.damaged().empty());
        const av::ArhInfo &i = r.info();
        CHECK(i.finalized && !i.repaired);
        CHECK_EQ(i.frames, 9u);
        CHECK_EQ(i.fpsN, 30000);
        CHECK_EQ(i.audio.present, sound);
        CHECK_EQ(i.audioBytes, sound ? 3600u : 0u);
        CHECK_EQ(i.layout.strides[1], 40u);
        CHECK_EQ(i.duration, 8ull * 33366666 + 33366666);
        CHECK_EQ(r.estimateFrames(), 9u);
        // the index points at the chunk headers
        const std::string all = slurp(p);
        CHECK_EQ(all.substr(i.indexOffset, 4), "INDX");
        uint64_t first = 0;
        std::memcpy(&first, &all[i.indexOffset + 32], 8);
        CHECK_EQ(first, 4096u);
        CHECK_EQ(all.substr(all.size() - 32, 4), "END ");
        av::Json note;
        std::string e;
        CHECK(av::repairArh(p, note, e) && note.isNull());  // nothing to do
        CHECK(slurp(p) == all);
        av::ArhWriter again;
        CHECK(!again.open(p, i.meta, e));  // never over a file that is there
    }
}

/** Cut the file at every byte that matters: repair keeps exactly the complete chunks before the cut. */
static void truncation(const std::string &dir)
{
    const Sample s = write(dir + "/whole.arh", 7, true, false);
    const std::string all = slurp(dir + "/whole.arh");
    CHECK_EQ(all.size(), s.ends.back());
    int cuts = 0;
    std::vector<uint64_t> starts = {4096};
    starts.insert(starts.end(), s.ends.begin(), s.ends.end());
    for (const uint64_t at : starts)
        for (const int d : {-17, -1, 0, 1, 4, 16, 31, 32, 33, 48, 200, 431, 432, 433})
        {
            const int64_t cut = (int64_t)at + d;
            if (cut < 4096 || cut > (int64_t)all.size()) continue;
            ++cuts;
            for (const int tail : {0, 5000})  // a power loss leaves zero-filled blocks behind the last write
            {
                size_t chunks = 0, frames = 0;
                while (chunks < s.ends.size() && s.ends[chunks] <= (uint64_t)cut) frames += s.isVideo[chunks++];
                // The format has no checksum: a last chunk whose header is whole and whose missing bytes became
                // zeros counts as complete, here and in the controller.
                const size_t whole = frames, wholeSounds = chunks - frames;
                const uint64_t head = chunks ? s.ends[chunks - 1] : 4096;
                if (tail && chunks < s.ends.size() && (uint64_t)cut >= head + 8) frames += s.isVideo[chunks++];
                const std::string p = dir + "/cut.arh";
                spit(p, all.substr(0, (size_t)cut) + std::string((size_t)tail, '\0'));
                std::vector<std::vector<uint8_t>> f, a;
                {
                    av::ArhReader r;
                    read(p, f, a, r);  // readable before the repair too
                    CHECK_EQ(f.size(), frames);
                }
                av::Json note;
                std::string e;
                const bool ok = av::repairArh(p, note, e);
                CHECK(ok && !note.isNull());
                CHECK_EQ(note["frames"].integer(), frames);
                CHECK_EQ(note["dropped_bytes"].integer(), cut + tail - (int64_t)(chunks ? s.ends[chunks - 1] : 4096));
                f.clear(); a.clear();
                av::ArhReader r;
                read(p, f, a, r);
                CHECK(r.info().finalized && r.info().repaired && r.damaged().empty());
                CHECK_EQ(r.info().frames, frames);
                CHECK(f.size() >= whole && std::equal(s.frames.begin(), s.frames.begin() + (long)whole, f.begin()));
                CHECK(a.size() >= wholeSounds && std::equal(s.sounds.begin(), s.sounds.begin() + (long)wholeSounds, a.begin()));
            }
        }
    CHECK(cuts > 100);
    // no header: refused, not guessed
    spit(dir + "/cut.arh", all.substr(0, 4000));
    av::Json note;
    std::string e;
    CHECK(!av::repairArh(dir + "/cut.arh", note, e));
}

static void damage(const std::string &dir)
{
    const Sample s = write(dir + "/d0.arh", 8, true, false);
    std::string all = slurp(dir + "/d0.arh");
    // the header of frame 3 and half of the frame overwritten with zeros
    const size_t at = s.ends[5];
    std::memset(&all[at], 0, 700);
    spit(dir + "/d.arh", all);
    std::vector<std::vector<uint8_t>> f, a;
    av::ArhReader r;
    read(dir + "/d.arh", f, a, r);
    CHECK_EQ(f.size(), 7u);
    CHECK_EQ(a.size(), 8u);
    CHECK_EQ(r.damaged().size(), 1u);
    CHECK(f[2] == s.frames[2] && f[3] == s.frames[4]);
    // the lost frame is the one before it again, so a copy keeps its time
    av::ArhReader c;
    std::string e;
    CHECK(c.open(dir + "/d.arh", false, e));
    av::ArhChunk k;
    bool again = false;
    std::string order;
    std::vector<uint8_t> b(1280);
    while (c.nextFrame(k, again)) { CHECK(c.read(k, b.data())); order += again ? 'r' : '.'; if (again) CHECK(b == s.frames[2]); }
    CHECK_EQ(order, "...r....");
    // a gap of two frames in the source's own counter
    write(dir + "/gap.arh", 5, false, true, 3);
    av::ArhReader g;
    CHECK(g.open(dir + "/gap.arh", false, e));
    order.clear();
    while (g.nextFrame(k, again)) order += again ? 'r' : '.';
    CHECK_EQ(order, "...rr..");
}

/** The last frame's header is gone and its pixels look like one that fits exactly: that is not a frame. */
static void lookalike(const std::string &dir)
{
    const Sample s = write(dir + "/l0.arh", 2, false, false);
    std::string all = slurp(dir + "/l0.arh");
    all.replace(s.ends[0], 4, "????");
    spit(dir + "/l.arh", all + std::string(232, 'x'));
    std::vector<std::vector<uint8_t>> f, a;
    av::ArhReader r;
    read(dir + "/l.arh", f, a, r);
    CHECK_EQ(f.size(), 1u);
}

static void following(const std::string &dir)
{
    const std::string p = dir + "/f.arh";
    av::Layout l = av::tightLayout(Pix::NV12, 32, 16);
    av::Json meta = av::Json::object();
    meta.set("format", "ARH").set("version", 1).set("video", av::arhVideoMeta(l, 60, 1)).set("audio", av::Json());
    auto w = std::make_unique<av::ArhWriter>();
    std::string e;
    CHECK(w->open(p, meta, e));
    CHECK(av::arhBeingWritten(p));
    av::Json note;
    CHECK(!av::repairArh(p, note, e));  // somebody writes it
    CHECK(e.find("being written") != std::string::npos);
    std::atomic<int> got{0};
    std::thread t([&] {
        av::ArhReader r;
        std::string why;
        av::ArhChunk c;
        if (r.open(p, true, why)) while (r.next(c)) ++got;
    });
    for (int i = 0; i < 12; ++i) { const auto f = noise(l.size, (uint32_t)i + 1); CHECK(w->video(f.data(), f.size(), (uint64_t)i, (uint64_t)i, e)); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
    // the writer dies without a word: the reader ends by itself and has everything
    w.reset();
    t.join();
    CHECK_EQ(got.load(), 12);
    CHECK(!av::arhBeingWritten(p));
    CHECK(av::repairArh(p, note, e));
}

static void hostile(const std::string &dir)
{
    // headers that describe something impossible are refused, never read past
    write(dir + "/h0.arh", 2, false, true);
    const std::string all = slurp(dir + "/h0.arh");
    const auto with = [&](const std::string &from, const std::string &to) -> std::string {
        std::string h = all;
        const size_t at = h.find(from);
        CHECK(at != std::string::npos && from.size() == to.size());
        h.replace(at, to.size(), to);
        spit(dir + "/h.arh", h);
        av::ArhInfo i;
        std::string e;
        return av::readArhInfo(dir + "/h.arh", i, e) ? "" : e;
    };
    CHECK(with("\"width\":32", "\"width\":98").find("impossible") != std::string::npos);
    CHECK(with("\"NV16\"", "\"P010\"").find("P010") != std::string::npos);
    CHECK(with("[0,640]", "[0,999]").find("impossible") != std::string::npos);
    CHECK(with("ARH1", "ARH9").find("not an ARH") != std::string::npos);
    CHECK(with("\"video\":{", "\"video\"!{").find("damaged") != std::string::npos);
}

// For compat.py: the same frames written here and read there, and the other way round.
static int exchange(const std::string &what, const std::string &path)
{
    if (what == "--write") { write(path, 6, true, true); return gFailed; }
    if (what == "--write-cut") { write(path, 6, true, false); std::filesystem::resize_file(path, std::filesystem::file_size(path) - 700); return gFailed; }
    if (what == "--repair") { av::Json n; std::string e; const bool ok = av::repairArh(path, n, e); std::printf("%s\n", ok ? n.dump().c_str() : e.c_str()); return !ok; }
    std::vector<std::vector<uint8_t>> f, a;
    av::ArhReader r;
    read(path, f, a, r);
    const auto sum = [](const std::vector<std::vector<uint8_t>> &v) { uint32_t c = 0; for (const auto &b : v) for (const uint8_t x : b) c = c * 31 + x; return c; };
    std::printf("frames=%zu sounds=%zu sum=%u,%u finalized=%d repaired=%d count=%llu audio=%llu duration=%llu damaged=%zu\n", f.size(), a.size(), sum(f), sum(a), r.info().finalized, r.info().repaired,
                (unsigned long long)r.info().frames, (unsigned long long)r.info().audioBytes, (unsigned long long)r.info().duration, r.damaged().size());
    return gFailed;
}

int main(int argc, char **argv)
{
    if (argc == 3) return exchange(argv[1], argv[2]);
    TempDir dir;
    roundTrip(dir.path);
    truncation(dir.path);
    damage(dir.path);
    lookalike(dir.path);
    following(dir.path);
    hostile(dir.path);
    return finish();
}
