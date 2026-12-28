#include "Frame.h"
#include <algorithm>
#include <cstring>

namespace arstro
{
namespace video
{
    static const struct { Pix pix; const char *name; } kNames[] = {
        {Pix::NV12, "NV12"}, {Pix::NV21, "NV21"}, {Pix::NV16, "NV16"}, {Pix::NV61, "NV61"}, {Pix::NV24, "NV24"},
        {Pix::YUY2, "YUY2"}, {Pix::UYVY, "UYVY"}, {Pix::BGR, "BGR"}, {Pix::RGB, "RGB"}};
    const char *pixName(Pix p)
    {
        for (const auto &n : kNames) if (n.pix == p) return n.name;
        return "?";
    }
    bool pixFromName(const std::string &name, Pix &out)
    {
        for (const auto &n : kNames) if (name == n.name) { out = n.pix; return true; }
        return false;
    }
    std::vector<std::string> pixNames()
    {
        std::vector<std::string> v;
        for (const auto &n : kNames) v.push_back(n.name);
        return v;
    }

    static bool semiPlanar(Pix p) { return p == Pix::NV12 || p == Pix::NV21 || p == Pix::NV16 || p == Pix::NV61 || p == Pix::NV24; }
    static bool half(Pix p) { return p == Pix::NV12 || p == Pix::NV21; }          // chroma has half the rows
    static bool swapped(Pix p) { return p == Pix::NV21 || p == Pix::NV61; }       // V before U
    static size_t rowBytes(Pix p, int w) { return semiPlanar(p) ? (size_t)w : (size_t)w * (isRgb(p) ? 3u : 2u); }
    static size_t chromaBytes(Pix p, int w) { return p == Pix::NV24 ? (size_t)w * 2 : (size_t)w; }

    Layout tightLayout(Pix p, int width, int height)
    {
        Layout l;
        l.pix = p; l.width = width; l.height = height;
        l.full = isRgb(p);
        l.bt709 = height >= 720 || isRgb(p);
        const size_t w = (size_t)width, h = (size_t)height;
        l.offsets = {0};
        l.strides = {rowBytes(p, width)};
        l.size = l.strides[0] * h;
        if (semiPlanar(p))
        {
            l.offsets.push_back(w * h);
            l.strides.push_back(chromaBytes(p, width));
            l.size += l.strides[1] * (half(p) ? h / 2 : h);
        }
        return l;
    }
    bool sane(const Layout &l)
    {
        const size_t planes = semiPlanar(l.pix) ? 2 : 1;
        if (l.width < 2 || l.height < 2 || l.width > 16384 || l.height > 16384 || (l.width & 1) || (l.height & 1)) return false;
        if (l.offsets.size() < planes || l.strides.size() < planes) return false;
        for (size_t i = 0; i < planes; ++i)
        {
            const size_t row = i ? chromaBytes(l.pix, l.width) : rowBytes(l.pix, l.width);
            const size_t rows = (size_t)(i && half(l.pix) ? l.height / 2 : l.height);
            if (l.strides[i] < row || l.strides[i] > (1u << 20) || l.offsets[i] > l.size || l.offsets[i] + l.strides[i] * (rows - 1) + row > l.size) return false;
        }
        return true;
    }

    std::string planarName(Pix p, bool ffv1)
    {
        if (isRgb(p)) return ffv1 ? "bgr0" : "gbrp";
        return p == Pix::NV24 ? "yuv444p" : half(p) ? "yuv420p" : "yuv422p";
    }
    size_t planarSize(const std::string &planar, int width, int height)
    {
        const size_t n = (size_t)width * (size_t)height;
        return planar == "yuv420p" ? n * 3 / 2 : planar == "yuv422p" ? n * 2 : planar == "bgr0" ? n * 4 : n * 3;
    }

    static void split(const uint8_t *in, uint8_t *a, uint8_t *b, size_t n)
    {
        for (size_t i = 0; i < n; ++i) { a[i] = in[2 * i]; b[i] = in[2 * i + 1]; }
    }
    void toPlanar(const Layout &l, const uint8_t *raw, const std::string &planar, uint8_t *out)
    {
        const size_t w = (size_t)l.width, h = (size_t)l.height;
        const uint8_t *p0 = raw + l.offsets[0];
        if (isRgb(l.pix))
        {
            const int r = l.pix == Pix::BGR ? 2 : 0, b = 2 - r;
            for (size_t y = 0; y < h; ++y)
            {
                const uint8_t *in = p0 + y * l.strides[0];
                if (planar == "bgr0")
                {
                    uint8_t *o = out + y * w * 4;
                    for (size_t x = 0; x < w; ++x) { o[4 * x] = in[3 * x + (size_t)b]; o[4 * x + 1] = in[3 * x + 1]; o[4 * x + 2] = in[3 * x + (size_t)r]; o[4 * x + 3] = 0; }
                    continue;
                }
                uint8_t *g = out + y * w, *bo = g + w * h, *ro = bo + w * h;
                for (size_t x = 0; x < w; ++x) { bo[x] = in[3 * x + (size_t)b]; g[x] = in[3 * x + 1]; ro[x] = in[3 * x + (size_t)r]; }
            }
            return;
        }
        uint8_t *u = out + w * h;
        if (semiPlanar(l.pix))
        {
            const size_t cw = l.pix == Pix::NV24 ? w : w / 2, ch = half(l.pix) ? h / 2 : h;
            uint8_t *v = u + cw * ch;
            for (size_t y = 0; y < h; ++y) std::memcpy(out + y * w, p0 + y * l.strides[0], w);
            const uint8_t *c = raw + l.offsets[1];
            for (size_t y = 0; y < ch; ++y)
                split(c + y * l.strides[1], (swapped(l.pix) ? v : u) + y * cw, (swapped(l.pix) ? u : v) + y * cw, cw);
            return;
        }
        const size_t cw = w / 2;
        uint8_t *v = u + cw * h;
        const size_t yAt = l.pix == Pix::YUY2 ? 0 : 1, cAt = 1 - yAt;
        for (size_t y = 0; y < h; ++y)
        {
            const uint8_t *in = p0 + y * l.strides[0];
            uint8_t *yo = out + y * w, *uo = u + y * cw, *vo = v + y * cw;
            for (size_t x = 0; x < w; ++x) yo[x] = in[2 * x + yAt];
            for (size_t x = 0; x < cw; ++x) { uo[x] = in[4 * x + cAt]; vo[x] = in[4 * x + 2 + cAt]; }
        }
    }

    bool compareRaw(const Layout &l, const uint8_t *raw, const std::string &planar, const uint8_t *dec, Difference &d)
    {
        const size_t w = (size_t)l.width, h = (size_t)l.height;
        std::vector<uint8_t> row(w * 3);
        const auto differs = [&](const uint8_t *want, size_t n, size_t y, const std::function<Difference(size_t)> &where) {
            if (std::memcmp(want, row.data(), n) == 0) return false;
            size_t i = 0;
            while (want[i] == row[i]) ++i;
            d = where(i);
            d.y = (int)y;
            return true;
        };
        if (isRgb(l.pix))
        {
            const bool bgr = l.pix == Pix::BGR;
            for (size_t y = 0; y < h; ++y)
            {
                const uint8_t *g = dec + y * w, *b = g + w * h, *r = b + w * h, *q = dec + y * w * 4;
                for (size_t x = 0; x < w; ++x)
                {
                    const uint8_t cb = planar == "bgr0" ? q[4 * x] : b[x], cg = planar == "bgr0" ? q[4 * x + 1] : g[x], cr = planar == "bgr0" ? q[4 * x + 2] : r[x];
                    row[3 * x] = bgr ? cb : cr; row[3 * x + 1] = cg; row[3 * x + 2] = bgr ? cr : cb;
                }
                if (differs(raw + l.offsets[0] + y * l.strides[0], w * 3, y, [&](size_t i) { return Difference{std::string(1, (bgr ? "BGR" : "RGB")[i % 3]), (int)(i / 3), 0}; })) return false;
            }
            return true;
        }
        const uint8_t *u = dec + w * h;
        if (semiPlanar(l.pix))
        {
            const size_t cw = l.pix == Pix::NV24 ? w : w / 2, ch = half(l.pix) ? h / 2 : h;
            const uint8_t *v = u + cw * ch;
            for (size_t y = 0; y < h; ++y)
            {
                std::memcpy(row.data(), dec + y * w, w);
                if (differs(raw + l.offsets[0] + y * l.strides[0], w, y, [](size_t i) { return Difference{"Y", (int)i, 0}; })) return false;
            }
            const uint8_t *a = swapped(l.pix) ? v : u, *b = swapped(l.pix) ? u : v;
            for (size_t y = 0; y < ch; ++y)
            {
                const uint8_t *ar = a + y * cw, *br = b + y * cw;
                for (size_t x = 0; x < cw; ++x) { row[2 * x] = ar[x]; row[2 * x + 1] = br[x]; }
                if (differs(raw + l.offsets[1] + y * l.strides[1], cw * 2, y,
                            [&](size_t i) { return Difference{(i % 2 == 0) != swapped(l.pix) ? "U" : "V", (int)(i / 2), 0}; })) return false;
            }
            return true;
        }
        const size_t cw = w / 2, yAt = l.pix == Pix::YUY2 ? 0 : 1, cAt = 1 - yAt;
        const uint8_t *v = u + cw * h;
        for (size_t y = 0; y < h; ++y)
        {
            for (size_t x = 0; x < w; ++x) row[2 * x + yAt] = dec[y * w + x];
            for (size_t x = 0; x < cw; ++x) { row[4 * x + cAt] = u[y * cw + x]; row[4 * x + 2 + cAt] = v[y * cw + x]; }
            if (differs(raw + l.offsets[0] + y * l.strides[0], w * 2, y,
                        [&](size_t i) { return Difference{i % 2 == yAt ? "Y" : i % 4 == cAt ? "U" : "V", (int)(i / 2), 0}; })) return false;
        }
        return true;
    }

    std::shared_ptr<Frame> FramePool::take(const std::shared_ptr<const Layout> &l)
    {
        std::unique_ptr<Frame> f;
        {
            std::lock_guard<std::mutex> hold(mLock);
            if (!mFree.empty()) { f = std::move(mFree.back()); mFree.pop_back(); }
        }
        if (!f) f.reset(new Frame);
        f->layout = l;
        f->data.resize(l->size);
        std::weak_ptr<FramePool> home = shared_from_this();
        return std::shared_ptr<Frame>(f.release(), [home](Frame *p) {
            std::unique_ptr<Frame> back(p);
            if (const auto pool = home.lock())
            {
                std::lock_guard<std::mutex> hold(pool->mLock);
                if (pool->mFree.size() < 8) pool->mFree.push_back(std::move(back));
            }
        });
    }

    // ── for a screen ─────────────────────────────────────────────────────────────────────────
    static inline uint8_t clip8(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }
    namespace
    {
        /** YCbCr -> RGB in 16.16. */
        struct Matrix
        {
            int y, yOff, rv, gu, gv, bu;
            explicit Matrix(const Layout &l)
            {
                const double kr = l.bt709 ? 0.2126 : 0.299, kb = l.bt709 ? 0.0722 : 0.114, kg = 1 - kr - kb;
                const double ys = l.full ? 1 : 255.0 / 219, cs = l.full ? 1 : 255.0 / 224;
                const auto fix = [](double v) { return (int)(v * 65536 + (v < 0 ? -0.5 : 0.5)); };
                y = fix(ys); yOff = l.full ? 0 : 16;
                rv = fix(2 * (1 - kr) * cs); bu = fix(2 * (1 - kb) * cs);
                gu = fix(-2 * (1 - kb) * kb / kg * cs); gv = fix(-2 * (1 - kr) * kr / kg * cs);
            }
            void put(uint8_t *o, int yy, int u, int v) const
            {
                const int l = (yy - yOff) * y + 32768;
                u -= 128; v -= 128;
                o[0] = clip8((l + bu * u) >> 16);
                o[1] = clip8((l + gu * u + gv * v) >> 16);
                o[2] = clip8((l + rv * v) >> 16);
                o[3] = 255;
            }
        };
    }
    void pictureSize(int srcW, int srcH, int width, int &w, int &h)
    {
        w = std::max(2, std::min(width, srcW) & ~1);
        h = std::max(2, (int)((int64_t)srcH * w / srcW) & ~1);
        if (w == (srcW & ~1)) h = srcH & ~1;
    }
    void toPicture(const Layout &l, const uint8_t *raw, int width, Picture &out)
    {
        int w = 0, h = 0;
        pictureSize(l.width, l.height, width, w, h);
        out.width = w; out.height = h;
        out.bgra.resize((size_t)w * (size_t)h * 4);
        // two sample points in each direction inside the area one output pixel covers
        std::vector<int> xa((size_t)w), xb((size_t)w);
        for (int x = 0; x < w; ++x)
        {
            xa[(size_t)x] = (int)(((int64_t)x * 4 + 1) * l.width / (4 * w));
            xb[(size_t)x] = (int)(((int64_t)x * 4 + 3) * l.width / (4 * w));
        }
        const Matrix m(l);
        for (int y = 0; y < h; ++y)
        {
            const int ya = (int)(((int64_t)y * 4 + 1) * l.height / (4 * h)), yb = (int)(((int64_t)y * 4 + 3) * l.height / (4 * h));
            const uint8_t *a = raw + l.offsets[0] + (size_t)ya * l.strides[0], *b = raw + l.offsets[0] + (size_t)yb * l.strides[0];
            uint8_t *o = &out.bgra[(size_t)y * (size_t)w * 4];
            if (isRgb(l.pix))
            {
                const int ri = l.pix == Pix::BGR ? 2 : 0;
                for (int x = 0; x < w; ++x, o += 4)
                {
                    const int i = xa[(size_t)x] * 3, j = xb[(size_t)x] * 3;
                    const auto avg = [&](int c) { return (uint8_t)((a[i + c] + a[j + c] + b[i + c] + b[j + c] + 2) >> 2); };
                    o[0] = avg(2 - ri); o[1] = avg(1); o[2] = avg(ri); o[3] = 255;
                }
            }
            else if (semiPlanar(l.pix))
            {
                const uint8_t *c = raw + l.offsets[1] + (size_t)(half(l.pix) ? ya / 2 : ya) * l.strides[1];
                const int ui = swapped(l.pix) ? 1 : 0;
                const bool f444 = l.pix == Pix::NV24;
                for (int x = 0; x < w; ++x, o += 4)
                {
                    const int i = xa[(size_t)x], j = xb[(size_t)x], k = f444 ? i * 2 : i & ~1;
                    m.put(o, (a[i] + a[j] + b[i] + b[j] + 2) >> 2, c[k + ui], c[k + 1 - ui]);
                }
            }
            else
            {
                const int yi = l.pix == Pix::YUY2 ? 0 : 1, ci = 1 - yi;
                for (int x = 0; x < w; ++x, o += 4)
                {
                    const int i = xa[(size_t)x], j = xb[(size_t)x], k = (i & ~1) * 2;
                    m.put(o, (a[2 * i + yi] + a[2 * j + yi] + b[2 * i + yi] + b[2 * j + yi] + 2) >> 2, a[k + ci], a[k + 2 + ci]);
                }
            }
        }
    }

    // ── the test pattern ─────────────────────────────────────────────────────────────────────
    //  40 cells across the top: white, black, 32 bits (highest first), white, black, parity, 3 empty.
    static const int kCells = 40;
    static int cellEdge(int i, int width) { return (int)((int64_t)i * width / kCells) & ~1; }
    static int cellRows(int width) { return std::max(4, width / kCells * 2) & ~1; }
    static bool cellOn(int i, uint32_t n)
    {
        if (i == 0 || i == 34) return true;
        if (i >= 2 && i < 34) return (n >> (33 - i)) & 1;
        if (i == 36) return __builtin_popcount(n) & 1;
        return false;
    }
    void drawPattern(const Layout &l, uint32_t n, uint8_t *raw)
    {
        const int w = l.width, h = l.height;
        const double kr = l.bt709 ? 0.2126 : 0.299, kb = l.bt709 ? 0.0722 : 0.114;
        struct Px { uint8_t c[3]; };                  // Y U V, or the RGB order of the format
        const auto px = [&](int r, int g, int b) {
            Px p;
            if (isRgb(l.pix)) { p.c[l.pix == Pix::BGR ? 2 : 0] = (uint8_t)r; p.c[1] = (uint8_t)g; p.c[l.pix == Pix::BGR ? 0 : 2] = (uint8_t)b; return p; }
            const double y = kr * r + (1 - kr - kb) * g + kb * b;
            const double ys = l.full ? 1 : 219.0 / 255, cs = l.full ? 1 : 224.0 / 255;
            p.c[0] = clip8((int)(y * ys + (l.full ? 0 : 16) + 0.5));
            p.c[1] = clip8((int)((b - y) / (2 * (1 - kb)) * cs + 128.5));
            p.c[2] = clip8((int)((r - y) / (2 * (1 - kr)) * cs + 128.5));
            return p;
        };
        // Four kinds of row; every row of the picture is a copy of one of them.
        std::vector<Px> rows[4];
        for (auto &r : rows) r.resize((size_t)w);
        for (int i = 0; i < kCells; ++i)
        {
            const Px p = cellOn(i, n) ? px(255, 255, 255) : px(0, 0, 0);
            for (int x = cellEdge(i, w), e = i + 1 == kCells ? w : cellEdge(i + 1, w); x < e; ++x) rows[0][(size_t)x] = p;
        }
        static const int bars[8][3] = {{191, 191, 191}, {191, 191, 0}, {0, 191, 191}, {0, 191, 0}, {191, 0, 191}, {191, 0, 0}, {0, 0, 191}, {40, 40, 40}};
        Px barPx[8], ramp[256];
        for (int i = 0; i < 8; ++i) barPx[i] = px(bars[i][0], bars[i][1], bars[i][2]);
        for (int i = 0; i < 256; ++i) ramp[i] = px(i, i, 255 - i);
        const int box = std::max(4, w / 10) & ~1, at = (int)((uint64_t)n * 4 % (uint64_t)(w - box)) & ~1;
        for (int x = 0; x < w; ++x)
        {
            rows[1][(size_t)x] = barPx[x * 8 / w];
            rows[2][(size_t)x] = ramp[((unsigned)(x & ~1) + n * 2) & 255];
            rows[3][(size_t)x] = x >= at && x < at + box ? barPx[5] : barPx[7];
        }
        const int top = cellRows(w);
        const auto kind = [&](int y) { return y < top ? 0 : y < h / 2 ? 1 : y < h * 3 / 4 ? 2 : 3; };
        std::vector<uint8_t> line[4], chroma[4];
        for (int k = 0; k < 4; ++k)
        {
            line[k].resize(rowBytes(l.pix, w));
            const std::vector<Px> &r = rows[k];
            if (isRgb(l.pix)) { for (int x = 0; x < w; ++x) std::memcpy(&line[k][(size_t)x * 3], r[(size_t)x].c, 3); continue; }
            if (semiPlanar(l.pix))
            {
                chroma[k].resize(chromaBytes(l.pix, w));
                const size_t ui = swapped(l.pix) ? 1 : 0, step = l.pix == Pix::NV24 ? 1 : 2;
                for (int x = 0; x < w; ++x) line[k][(size_t)x] = r[(size_t)x].c[0];
                for (size_t x = 0, i = 0; x < (size_t)w; x += step, i += 2) { chroma[k][i + ui] = r[x].c[1]; chroma[k][i + 1 - ui] = r[x].c[2]; }
                continue;
            }
            const size_t yi = l.pix == Pix::YUY2 ? 0 : 1;
            for (size_t x = 0; x < (size_t)w; ++x)
            {
                line[k][2 * x + yi] = r[x].c[0];
                line[k][2 * x + 1 - yi] = r[x & ~(size_t)1].c[x & 1 ? 2 : 1];
            }
        }
        for (int y = 0; y < h; ++y) std::memcpy(raw + l.offsets[0] + (size_t)y * l.strides[0], line[kind(y)].data(), line[0].size());
        if (!semiPlanar(l.pix)) return;
        const int step = half(l.pix) ? 2 : 1;
        for (int y = 0; y < h / step; ++y) std::memcpy(raw + l.offsets[1] + (size_t)y * l.strides[1], chroma[kind(y * step)].data(), chroma[0].size());
    }
    bool readPatternNumber(int width, const std::function<int(int, int)> &luma, uint32_t &n)
    {
        const int y = cellRows(width) / 2;
        const auto on = [&](int i) { return luma((cellEdge(i, width) + cellEdge(i + 1, width)) / 2, y) > 125; };
        n = 0;
        for (int i = 2; i < 34; ++i) n = n << 1 | (on(i) ? 1u : 0u);
        return on(0) && !on(1) && on(34) && !on(35) && on(36) == ((__builtin_popcount(n) & 1) != 0);
    }
    bool readPatternNumber(const Layout &l, const uint8_t *raw, uint32_t &n)
    {
        return readPatternNumber(l.width, [&](int x, int y) {
            const uint8_t *r = raw + l.offsets[0] + (size_t)y * l.strides[0];
            return (int)(isRgb(l.pix) ? r[x * 3 + 1] : semiPlanar(l.pix) ? r[x] : r[x * 2 + (l.pix == Pix::YUY2 ? 0 : 1)]);
        }, n);
    }
    bool readPatternNumber(const Picture &p, uint32_t &n)
    {
        return readPatternNumber(p.width, [&](int x, int y) { return (int)p.at(x, y)[1]; }, n);
    }
}
}
