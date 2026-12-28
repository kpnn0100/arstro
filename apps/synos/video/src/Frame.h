/*
 *  synos-video — Frame: pixel layouts and the few conversions the service needs (R-VIDEO-1, R-VIDEO-6).
 *
 *  A frame is stored as the source delivered it. toPlanar() re-lays it for a coder without changing
 *  a value; compareRaw() goes the OTHER way, from the decoded planes back to the raw's own bytes, so
 *  the lossless check does not share the code it is checking.
 */
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace arstro
{
namespace video
{
    enum class Pix { NV12, NV21, NV16, NV61, NV24, YUY2, UYVY, BGR, RGB };
    /** The GStreamer names, which the .arh header uses: "NV12", ... */
    const char *pixName(Pix p);
    bool pixFromName(const std::string &name, Pix &out);
    std::vector<std::string> pixNames();
    inline bool isRgb(Pix p) { return p == Pix::BGR || p == Pix::RGB; }

    struct Layout
    {
        Pix pix = Pix::NV12;
        int width = 0, height = 0;
        std::vector<size_t> offsets, strides;
        size_t size = 0;
        bool full = false;    // full range; HDMI and cameras are usually limited (16..235)
        bool bt709 = true;    // else BT.601
        double bytesPerPixel() const { return width && height ? (double)size / width / height : 0; }
    };
    /** No padding between rows. */
    Layout tightLayout(Pix p, int width, int height);
    /** Does every row of every plane lie inside `size`? A damaged header must not make us read outside. */
    bool sane(const Layout &l);

    /** The FFmpeg pixel format a lossless copy of `p` is stored in, "yuv420p", "gbrp", ... `ffv1`: the
     *  FFV1 coder of older FFmpeg takes 8-bit RGB only as bgr0. */
    std::string planarName(Pix p, bool ffv1);
    size_t planarSize(const std::string &planar, int width, int height);
    void toPlanar(const Layout &l, const uint8_t *raw, const std::string &planar, uint8_t *out);
    struct Difference { std::string plane; int x = 0, y = 0; };
    /** Rebuild the raw's bytes from the decoded planes and compare. Row padding is not compared. */
    bool compareRaw(const Layout &l, const uint8_t *raw, const std::string &planar, const uint8_t *decoded, Difference &d);

    struct Frame
    {
        std::shared_ptr<const Layout> layout;
        std::vector<uint8_t> data;
        uint64_t seq = 0;    // the source's own counter: a gap is a frame the source lost
        uint64_t pts = 0;    // CLOCK_MONOTONIC, ns
        double wall = 0;     // seconds since the epoch, for the timecode
    };
    using FramePtr = std::shared_ptr<const Frame>;

    /** Frames of one capture, used again when the last user lets go: 4K60 raw would otherwise fault in
     *  700 MB of fresh pages a second. */
    class FramePool : public std::enable_shared_from_this<FramePool>
    {
    public:
        std::shared_ptr<Frame> take(const std::shared_ptr<const Layout> &l);
    private:
        std::mutex mLock;
        std::vector<std::unique_ptr<Frame>> mFree;
    };

    /** A picture for a screen: B G R A bytes in memory (0xAARRGGBB little endian), A = 255. */
    struct Picture
    {
        int width = 0, height = 0;
        std::vector<uint8_t> bgra;
        uint64_t seq = 0, pts = 0;
        const uint8_t *at(int x, int y) const { return &bgra[((size_t)y * (size_t)width + (size_t)x) * 4]; }
    };
    /** Scale down (never up) to `width` and convert. Up to four source pixels are averaged. */
    void toPicture(const Layout &l, const uint8_t *raw, int width, Picture &out);
    /** The size toPicture() gives. */
    void pictureSize(int srcW, int srcH, int width, int &w, int &h);

    // ── the test pattern (R-VIDEO-11) ────────────────────────────────────────────────────────
    /** Draw frame `n`: colour bars, a moving ramp, a moving box, and `n` burned in at the top. */
    void drawPattern(const Layout &l, uint32_t n, uint8_t *raw);
    /** Read the burned number. False when there is none. `luma(x, y)` is 0..255. */
    bool readPatternNumber(int width, const std::function<int(int, int)> &luma, uint32_t &n);
    bool readPatternNumber(const Layout &l, const uint8_t *raw, uint32_t &n);
    bool readPatternNumber(const Picture &p, uint32_t &n);
}
}
