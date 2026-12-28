#include "Source.h"
#include "Timecode.h"
#include <algorithm>
#include <chrono>
#include <ctime>
#include <thread>

namespace arstro
{
namespace video
{
    uint64_t monotonicNs()
    {
        timespec t{};
        ::clock_gettime(CLOCK_MONOTONIC, &t);
        return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
    }
    double wallSeconds()
    {
        timespec t{};
        ::clock_gettime(CLOCK_REALTIME, &t);
        return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
    }

    static std::string sizeText(int w, int h) { return std::to_string(w) + "x" + std::to_string(h); }
    static std::string joined(const std::vector<std::string> &v)
    {
        std::string o;
        for (const std::string &s : v) o += (o.empty() ? "" : ", ") + s;
        return o;
    }
    static void once(std::vector<std::string> &v, const std::string &s) { if (std::find(v.begin(), v.end(), s) == v.end()) v.push_back(s); }

    bool choose(const SourceInfo &s, const std::string &pixels, const std::string &size, const std::string &rate, Chosen &out, std::string &error)
    {
        if (!s.reason.empty()) { error = "source '" + s.id + "' cannot be used: " + s.reason; return false; }
        if (s.modes.empty()) { error = "source '" + s.id + "' has no format this service can take" + (s.unusable.empty() ? "" : " (it has " + joined(s.unusable) + ")"); return false; }
        std::vector<Mode> left;
        std::vector<std::string> seen;
        for (const Mode &m : s.modes) { once(seen, pixName(m.pix)); if (pixels == "auto" || pixels == pixName(m.pix)) left.push_back(m); }
        if (left.empty()) { error = "pixels: source '" + s.id + "' has no " + pixels + ", it has " + joined(seen); return false; }
        if (size != "auto")
        {
            seen.clear();
            std::vector<Mode> k;
            for (const Mode &m : left) { once(seen, sizeText(m.width, m.height)); if (size == sizeText(m.width, m.height)) k.push_back(m); }
            if (k.empty()) { error = "size: source '" + s.id + "' has no " + size + (pixels == "auto" ? "" : " in " + pixels) + ", it has " + joined(seen); return false; }
            left = k;
        }
        int n = 0, d = 1;
        const auto same = [](const std::pair<int, int> &r, int rn, int rd) { return std::abs((double)r.first / r.second - (double)rn / rd) < 0.006; };
        if (rate != "auto")
        {
            if (!parseRate(rate, n, d)) { error = "rate: '" + rate + "' is not a frame rate"; return false; }
            seen.clear();
            std::vector<Mode> k;
            for (Mode m : left)
            {
                std::vector<std::pair<int, int>> hit;
                for (const auto &r : m.rates) { once(seen, rateText(r.first, r.second)); if (same(r, n, d)) hit.push_back(r); }
                if (!hit.empty()) { m.rates = hit; k.push_back(m); }
            }
            if (k.empty()) { error = "rate: source '" + s.id + "' has no " + rate + (size == "auto" ? "" : " at " + size) + ", it has " + joined(seen); return false; }
            left = k;
        }
        // Auto: the format that costs least to code, the largest size up to 1080p (720p for the pattern), and the
        // fastest rate up to 30, unless what was asked for says otherwise. HDMI has exactly one size.
        static const Pix order[] = {Pix::NV12, Pix::NV16, Pix::YUY2, Pix::UYVY, Pix::NV24, Pix::BGR, Pix::RGB, Pix::NV21, Pix::NV61};
        const int most = s.kind == "pattern" ? 1280 * 720 : 1920 * 1080;
        const auto score = [&](const Mode &m) {
            const int area = m.width * m.height, rank = (int)(std::find(std::begin(order), std::end(order), m.pix) - std::begin(order));
            double fps = 0;
            for (const auto &r : m.rates) fps = std::max(fps, std::min(30.0, (double)r.first / r.second));
            const bool slow = fps < 23;
            return std::make_tuple(slow ? 1 : 0, area > most ? area : -area, rank);
        };
        const Mode &best = *std::min_element(left.begin(), left.end(), [&](const Mode &a, const Mode &b) { return score(a) < score(b); });
        out.pix = best.pix; out.width = best.width; out.height = best.height;
        std::pair<int, int> r = best.rates.empty() ? std::make_pair(30, 1) : best.rates.front();
        if (rate == "auto" && s.kind != "hdmi")
            for (const auto &c : best.rates)
            {
                const double v = (double)c.first / c.second, was = (double)r.first / r.second;
                if (was > 30.01 ? v < was : v <= 30.01 && v > was) r = c;
            }
        out.fpsN = r.first; out.fpsD = r.second;
        return true;
    }

    SourceInfo patternInfo()
    {
        SourceInfo s;
        s.id = "test"; s.name = "Test pattern"; s.kind = "pattern";
        for (const Pix p : {Pix::NV12, Pix::NV16, Pix::NV24, Pix::YUY2, Pix::UYVY, Pix::BGR})
            for (const auto &z : std::vector<std::pair<int, int>>{{3840, 2160}, {1920, 1080}, {1280, 720}, {640, 360}, {320, 180}})
                s.modes.push_back({p, z.first, z.second, {{60, 1}, {60000, 1001}, {50, 1}, {30, 1}, {30000, 1001}, {25, 1}, {24, 1}, {24000, 1001}}});
        return s;
    }
    namespace
    {
        class Pattern : public Source
        {
        public:
            explicit Pattern(const Chosen &c) { layout = std::make_shared<Layout>(tightLayout(c.pix, c.width, c.height)); fpsN = c.fpsN; fpsD = c.fpsD; }
            bool start(std::string &) override { mStart = monotonicNs(); mNext = 0; return true; }
            Grab grab(FramePool &pool, std::shared_ptr<Frame> &out, int, std::string &) override
            {
                const uint64_t due = mStart + mNext * 1000000000ull * (uint64_t)fpsD / (uint64_t)fpsN, now = monotonicNs();
                if (due > now) std::this_thread::sleep_for(std::chrono::nanoseconds(due - now));
                out = pool.take(layout);
                drawPattern(*layout, (uint32_t)mNext, out->data.data());
                out->seq = mNext++;
                out->pts = due;
                out->wall = wallSeconds() - (double)(monotonicNs() - due) / 1e9;
                return Grab::Frame;
            }
            void stop() override {}
        private:
            uint64_t mStart = 0, mNext = 0;
        };
    }
    std::unique_ptr<Source> makePattern(const Chosen &c) { return std::unique_ptr<Source>(new Pattern(c)); }
}
}
