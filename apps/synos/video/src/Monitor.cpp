#include "Monitor.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
namespace video
{
    const Band kBands[6] = {{-10, 2.5f, 0x7b2cbf, "black_clipped"}, {2.5f, 10, 0x1e5bff, "near_black"}, {40, 46, 0x2ecc40, "grey"},
                            {52, 58, 0xff7eb6, "skin"}, {92, 98, 0xffdc00, "near_white"}, {98, 200, 0xff2a2a, "white_clipped"}};
    static inline int luma(const uint8_t *p) { return (54 * p[2] + 183 * p[1] + 19 * p[0] + 128) >> 8; }
    static constexpr int kEdge = 24;  // a step this large between neighbours counts as in focus

    void analyze(const Picture &p, double zebraLevel, Analysis &a)
    {
        a = Analysis();
        a.frame = p.seq;
        const int w = p.width, h = p.height;
        if (w < 2 || h < 2) return;
        // every pixel up to 480 wide, then every second, ...: the cost does not grow with the preview
        const int step = std::max(1, w / 480);
        std::vector<uint32_t> hist(256), wave((size_t)kWaveLevels * kWaveColumns);
        uint64_t n = 0, edges = 0, peaks = 0;
        for (int y = 0; y < h; y += step)
        {
            const bool below = y + 1 < h;
            for (int x = 0; x < w; x += step)
            {
                const uint8_t *q = p.at(x, y);
                const int l = luma(q);
                ++hist[(size_t)l];
                ++wave[(size_t)(l * kWaveLevels / 256) * kWaveColumns + (size_t)(x * kWaveColumns / w)];
                ++n;
                const int e = std::max(x + 1 < w ? std::abs(l - luma(q + 4)) : 0, below ? std::abs(l - luma(q + (size_t)w * 4)) : 0);
                edges += (uint64_t)e;
                peaks += e >= kEdge;
            }
        }
        const float pct = 100.f / (float)n;
        double sum = 0;
        uint32_t top = 1, bins[kHistBins] = {};
        for (int l = 0; l < 256; ++l)
        {
            const float level = (float)l * 100 / 255, share = (float)hist[(size_t)l] * pct;
            sum += level * share / 100;
            if (level < 1) a.black += share;
            if (level > 99) a.white += share;
            if (level >= zebraLevel) a.zebra += share;
            for (int b = 0; b < 6; ++b) if (level >= kBands[b].from && level < kBands[b].to) a.bands[b] += share;
            bins[l * kHistBins / 256] += hist[(size_t)l];
        }
        a.mean = (float)sum;
        a.focus = (float)((double)edges / (double)n * 100 / 255);
        a.peaking = (float)peaks * pct;
        for (const uint32_t b : bins) top = std::max(top, b);
        for (int i = 0; i < kHistBins; ++i) a.hist[i] = (uint8_t)(std::sqrt((double)bins[i] / top) * 255 + 0.5);
        top = std::max(1u, *std::max_element(wave.begin(), wave.end()));
        for (size_t i = 0; i < wave.size(); ++i) a.wave[i] = (uint8_t)(std::sqrt((double)wave[i] / top) * 255 + 0.5);
    }

    void drawOverlay(Overlay o, const Picture &signal, double zebraLevel, uint64_t frame, Picture &shown)
    {
        if (o == Overlay::Off || signal.bgra.size() != shown.bgra.size()) return;
        const int w = shown.width, h = shown.height;
        uint32_t band[256];  // colour + 1, or 0
        for (int l = 0; l < 256; ++l)
        {
            band[l] = 0;
            for (const Band &b : kBands) if ((float)l * 100 / 255 >= b.from && (float)l * 100 / 255 < b.to) band[l] = b.rgb + 1;
        }
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const size_t i = ((size_t)y * (size_t)w + (size_t)x) * 4;
                const int l = luma(&signal.bgra[i]);
                uint8_t *q = &shown.bgra[i];
                if (o == Overlay::FalseColor)
                {
                    const uint32_t c = band[l] ? band[l] - 1 : (uint32_t)l * 0x10101u;
                    q[0] = (uint8_t)c; q[1] = (uint8_t)(c >> 8); q[2] = (uint8_t)(c >> 16);
                }
                else if (o == Overlay::Zebra)
                {
                    if ((float)l * 100 / 255 >= zebraLevel && ((x + y + (int)(frame & 7)) & 7) < 3) q[0] = q[1] = q[2] = 0;
                }
                else
                {
                    const int e = std::max(x + 1 < w ? std::abs(l - luma(&signal.bgra[i + 4])) : 0, y + 1 < h ? std::abs(l - luma(&signal.bgra[i + (size_t)w * 4])) : 0);
                    if (e >= kEdge) { q[0] = 40; q[1] = 40; q[2] = 255; }
                }
            }
    }
}
}
