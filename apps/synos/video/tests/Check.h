/* synos-video tests — plain asserts, as in the rest of the suite, and a service on the test pattern. */
#pragma once
#include "Video.h"
#include "Worker.h"
#include "Png.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unistd.h>

namespace av = arstro::video;
namespace as = arstro::svc;

static int gFailed = 0, gChecks = 0;
#define CHECK(cond) do { ++gChecks; if (!(cond)) { ++gFailed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { ++gChecks; std::ostringstream x_, y_; x_ << (a); y_ << (b); if (x_.str() != y_.str()) { ++gFailed; \
    std::printf("FAIL %s:%d  %s\n  got  '%s'\n  want '%s'\n", __FILE__, __LINE__, #a, x_.str().c_str(), y_.str().c_str()); } } while (0)

/** Everything a test writes, gone at the end. Never outside the memory disk. */
struct TempDir
{
    std::string path;
    TempDir()
    {
        std::setvbuf(stdout, nullptr, _IOLBF, 0);  // a test that is stopped still says how far it came
        char a[] = "/dev/shm/synos-video-t-XXXXXX";
        const char *p = ::mkdtemp(a);
        if (!p) { std::perror("mkdtemp"); std::exit(1); }
        path = p;
        std::filesystem::create_directories(path + "/none");
        ::setenv("SYNOS_VIDEO_DEVICES", (path + "/none").c_str(), 1);  // never this machine's cameras
        ::setenv("SYNOS_RUNTIME_DIR", (path + "/run").c_str(), 1);
    }
    ~TempDir() { std::error_code e; std::filesystem::remove_all(path, e); }
};
inline std::string slurp(const std::string &path) { std::ifstream in(path, std::ios::binary); std::stringstream s; s << in.rdbuf(); return s.str(); }
inline void spit(const std::string &path, const std::string &data) { std::ofstream(path, std::ios::binary) << data; }
inline void script(const std::string &path, const std::string &body) { spit(path, "#!/bin/sh\n" + body); std::filesystem::permissions(path, std::filesystem::perms::owner_all); }

/** Random but the same every time. */
inline std::vector<uint8_t> noise(size_t n, uint32_t seed)
{
    std::vector<uint8_t> v(n);
    for (uint8_t &b : v) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; b = (uint8_t)(seed >> 11); }
    return v;
}

struct Rig
{
    as::Service svc{{"video", "test", ""}};
    std::vector<std::string> events;
    double freeGb = 100;
    std::unique_ptr<av::Video> video;
    explicit Rig(const std::string &root, const std::function<void(av::Hooks &)> &more = {})
    {
        av::Hooks h;
        h.freeGb = [this](const std::string &) { return freeGb; };
        h.retryMs = 50;
        std::filesystem::create_directories(root + "/run");
        h.previewPath = root + "/run/video.preview";
        if (more) more(h);
        as::Options o;
        o.root = root;
        video = std::make_unique<av::Video>(svc, o, h);
        svc.subscribe([this](const as::Event &e) { events.push_back(as::formatRecord(e)); });
        std::string error;
        if (!svc.settingsFile(root + "/video.conf", error)) std::printf("settings: %s\n", error.c_str());
        if (!svc.start(error)) { ++gFailed; std::printf("FAIL start: %s\n", error.c_str()); }
        svc.step(0);
        ok("set play_sound=false");  // a test is never heard
    }
    ~Rig() { end(); }
    void end() { if (video) { svc.finish(); video.reset(); } }

    std::string ok(const std::string &line)
    {
        const as::Result r = svc.run(line);
        ++gChecks;
        if (!r.ok) { ++gFailed; std::printf("FAIL '%s': %s\n", line.c_str(), r.error.c_str()); }
        return r.text();
    }
    std::string refused(const std::string &line)
    {
        const as::Result r = svc.run(line);
        ++gChecks;
        if (r.ok) { ++gFailed; std::printf("FAIL '%s' was accepted\n", line.c_str()); }
        return r.error;
    }
    bool until(const std::function<bool()> &what, int ms = 20000)
    {
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        while (!what()) { if (std::chrono::steady_clock::now() > end) return false; svc.step(10); }
        return true;
    }
    size_t count(const std::string &prefix) const { size_t n = 0; for (const auto &e : events) n += e.compare(0, prefix.size(), prefix) == 0; return n; }
    std::string last(const std::string &prefix) const { for (size_t i = events.size(); i-- > 0;) if (events[i].compare(0, prefix.size(), prefix) == 0) return events[i]; return ""; }
    bool event(const std::string &prefix, size_t n = 1, int ms = 20000)
    {
        const bool got = until([&] { return count(prefix) >= n; }, ms);
        ++gChecks;
        if (!got) { ++gFailed; std::printf("FAIL no event '%s'; the last ones:\n", prefix.c_str()); for (size_t i = events.size() > 12 ? events.size() - 12 : 0; i < events.size(); ++i) std::printf("    %s\n", events[i].c_str()); }
        return got;
    }
    std::string get(const std::string &key) { svc.step(0); const std::string t = svc.run("get " + key).text(); const size_t at = t.find('='); return at == std::string::npos ? t : t.substr(at + 1, t.size() - at - 2); }
    /** The newest take, after its take.saved. */
    std::shared_ptr<av::Take> record(const std::string &args, int frames)
    {
        const size_t n = count("take.saved");
        ok("record start " + args);
        until([&] { return std::atoi(get("frames").c_str()) >= frames; });
        ok("record stop");
        event("take.saved", n + 1);
        return video->library().takes().empty() ? nullptr : video->library().takes().back();
    }
    bool jobsDone(int ms = 60000)
    {
        return until([&] { for (const auto &j : video->jobs().all()) if (!j->finished()) return false; return true; }, ms);
    }
};

/** Decode a coded file to frames of `pix` and give each to `f`. The count, or -1. */
inline int decode(const std::string &file, const std::string &pix, int w, int h, const std::function<void(int, const uint8_t *)> &f)
{
    av::Child c;
    std::string error;
    av::SpawnPlan p;
    p.out = true;
    if (!av::spawn({"ffmpeg", "-v", "error", "-nostdin", "-i", file, "-map", "0:v:0", "-vsync", "passthrough", "-f", "rawvideo", "-pix_fmt", pix, "pipe:1"}, p, c, error)) return -1;
    const size_t n1 = (size_t)w * (size_t)h;
    std::vector<uint8_t> b(pix == "nv12" ? n1 * 3 / 2 : pix == "gray" ? n1 : pix == "bgr24" ? n1 * 3 : av::planarSize(pix, w, h));
    int n = 0;
    while (av::readFull(c.out, b.data(), b.size(), 10000) == (ssize_t)b.size()) f(n++, b.data());
    int code = 0;
    av::waitChild(c.pid, -1, code);
    c.closeAll();
    return code == 0 ? n : -1;
}
inline int finish()
{
    std::printf("%d checks, %d failed\n", gChecks, gFailed);
    return gFailed ? 1 : 0;
}
/** One part of a suite: all of them, or those named on the command line. */
#define PART(f) do { bool on_ = argc < 2; for (int i_ = 1; i_ < argc; ++i_) on_ = on_ || std::string(argv[i_]) == #f; if (on_) { const int was_ = gFailed; f(dir.path); std::printf("%s: %s\n", #f, gFailed == was_ ? "ok" : "FAILED"); } } while (0)
/** A test program is a worker too: a service in it starts /proc/self/exe --worker. */
#define WORKER_FIRST() do { int code_ = 0; if (av::workerMain(argc, argv, code_)) return code_; } while (0)
