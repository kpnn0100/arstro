#include "Png.h"
#include "Json.h"
#include <algorithm>
#include <cstring>
#ifdef SYNOS_HAVE_ZLIB
#include <zlib.h>
#endif

namespace arstro
{
namespace video
{
    static uint32_t crcOf(const uint8_t *p, size_t n)
    {
        static const std::vector<uint32_t> t = [] {
            std::vector<uint32_t> v(256);
            for (uint32_t i = 0; i < 256; ++i) { uint32_t c = i; for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; v[i] = c; }
            return v;
        }();
        uint32_t c = ~0u;
        while (n--) c = t[(c ^ *p++) & 255] ^ (c >> 8);
        return ~c;
    }
    static void be32(std::vector<uint8_t> &o, uint32_t v) { for (int s = 24; s >= 0; s -= 8) o.push_back((uint8_t)(v >> s)); }
    static void chunk(std::vector<uint8_t> &o, const char *type, const std::vector<uint8_t> &data)
    {
        be32(o, (uint32_t)data.size());
        const size_t from = o.size();
        o.insert(o.end(), type, type + 4);
        o.insert(o.end(), data.begin(), data.end());
        be32(o, crcOf(&o[from], o.size() - from));
    }
    static std::vector<uint8_t> deflated(const std::vector<uint8_t> &in)
    {
#ifdef SYNOS_HAVE_ZLIB
        std::vector<uint8_t> out(compressBound((uLong)in.size()));
        uLongf n = (uLongf)out.size();
        if (compress2(out.data(), &n, in.data(), (uLong)in.size(), 1) == Z_OK) { out.resize(n); return out; }
#endif
        std::vector<uint8_t> o = {0x78, 0x01};
        uint32_t a = 1, b = 0;
        for (const uint8_t c : in) { a = (a + c) % 65521; b = (b + a) % 65521; }
        for (size_t at = 0; at < in.size() || at == 0;)
        {
            const size_t n = std::min<size_t>(65535, in.size() - at);
            o.push_back(at + n >= in.size());
            for (const size_t v : {n, ~n}) { o.push_back((uint8_t)v); o.push_back((uint8_t)(v >> 8)); }
            o.insert(o.end(), in.begin() + (long)at, in.begin() + (long)(at + n));
            at += std::max<size_t>(n, 1);
        }
        be32(o, b << 16 | a);
        return o;
    }
    std::vector<uint8_t> encodePng(const Picture &p)
    {
        const size_t w = (size_t)p.width, h = (size_t)p.height, row = w * 3 + 1;
        std::vector<uint8_t> raw(row * h);
        for (size_t y = 0; y < h; ++y)
        {
            uint8_t *o = &raw[y * row];
            const uint8_t *in = &p.bgra[y * w * 4];
            *o++ = 1;  // each byte minus the pixel to its left
            uint8_t l[3] = {0, 0, 0};
            for (size_t x = 0; x < w; ++x, in += 4)
                for (int c = 0; c < 3; ++c) { const uint8_t v = in[2 - c]; *o++ = (uint8_t)(v - l[c]); l[c] = v; }
        }
        std::vector<uint8_t> o = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'}, head;
        be32(head, (uint32_t)w);
        be32(head, (uint32_t)h);
        for (const int v : {8, 2, 0, 0, 0}) head.push_back((uint8_t)v);
        chunk(o, "IHDR", head);
        chunk(o, "IDAT", deflated(raw));
        chunk(o, "IEND", {});
        return o;
    }
    bool writePng(const std::string &path, const Picture &p, std::string &error)
    {
        const std::vector<uint8_t> b = encodePng(p);
        return writeFileAtomic(path, std::string(b.begin(), b.end()), error);
    }
}
}
