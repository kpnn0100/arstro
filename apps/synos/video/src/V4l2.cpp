#include "Source.h"
#include "Timecode.h"
#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

namespace arstro
{
namespace video
{
    int V4l2Sys::open(const char *path) { return ::open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC); }
    void V4l2Sys::close(int fd) { ::close(fd); }
    int V4l2Sys::ioctl(int fd, unsigned long request, void *arg)
    {
        int r;
        do r = ::ioctl(fd, request, arg); while (r < 0 && errno == EINTR);
        return r;
    }
    void *V4l2Sys::mmap(size_t length, int fd, int64_t offset) { return ::mmap(nullptr, length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, (off_t)offset); }
    void V4l2Sys::munmap(void *p, size_t length) { ::munmap(p, length); }
    int V4l2Sys::poll(pollfd *p, int ms) { return ::poll(p, 1, ms); }

    static const struct { uint32_t fourcc; Pix pix; } kFormats[] = {
        {V4L2_PIX_FMT_NV12, Pix::NV12}, {V4L2_PIX_FMT_NV21, Pix::NV21}, {V4L2_PIX_FMT_NV16, Pix::NV16}, {V4L2_PIX_FMT_NV61, Pix::NV61},
        {V4L2_PIX_FMT_NV24, Pix::NV24}, {V4L2_PIX_FMT_YUYV, Pix::YUY2}, {V4L2_PIX_FMT_UYVY, Pix::UYVY}, {V4L2_PIX_FMT_BGR24, Pix::BGR}, {V4L2_PIX_FMT_RGB24, Pix::RGB}};
    static std::string fourccText(uint32_t f)
    {
        std::string s;
        for (int i = 0; i < 4; ++i) { const char c = (char)(f >> (8 * i) & 127); if (c > ' ') s += c; }
        return s;
    }
    static std::string sys(const std::string &what) { return what + ": " + std::strerror(errno); }
    /** A device streams for one program at a time; "busy" alone does not say whose turn it is. */
    static std::string refused(const std::string &node, const std::string &what) { return errno == EBUSY ? "another program is using " + node : sys(node + what); }
    /** Why QUERY_DV_TIMINGS found nothing. The source's 5 V tells an empty socket from one that sends no picture. */
    static std::string noSignal(V4l2Sys &s, int fd, int why)
    {
        if (why != ENOLINK) return "the HDMI signal is not stable";
        v4l2_control c{};
        c.id = V4L2_CID_DV_RX_POWER_PRESENT;
        return s.ioctl(fd, VIDIOC_G_CTRL, &c) == 0 && c.value ? "no signal: something is plugged into the HDMI input but sends no picture" : "no signal on the HDMI input";
    }
    static std::pair<int, int> rateOf(double fps) { int n = 30, d = 1; char b[32]; std::snprintf(b, sizeof b, "%.4f", fps); parseRate(b, n, d); return {n, d}; }

    static bool timingsOf(V4l2Sys &s, int fd, v4l2_dv_timings &t, double &fps)
    {
        std::memset(&t, 0, sizeof t);
        if (s.ioctl(fd, VIDIOC_QUERY_DV_TIMINGS, &t) != 0 || !t.bt.width || !t.bt.height) return false;
        const double total = (double)V4L2_DV_BT_FRAME_WIDTH(&t.bt) * V4L2_DV_BT_FRAME_HEIGHT(&t.bt);
        fps = total > 0 && t.bt.pixelclock ? (double)t.bt.pixelclock / total : 60;
        return true;
    }

    /** The ALSA card on the same USB device as this camera. */
    static std::string microphoneOf(const std::string &id)
    {
        char a[PATH_MAX], b[PATH_MAX];
        if (!::realpath(("/sys/class/video4linux/" + id + "/device").c_str(), a)) return "";
        const std::string cam = std::string(a).substr(0, std::string(a).rfind('/'));  // the interface's parent: the USB device
        if (cam.find("/usb") == std::string::npos) return "";
        std::string found;
        if (DIR *d = ::opendir("/sys/class/sound"))
        {
            while (const dirent *e = ::readdir(d))
            {
                const std::string n = e->d_name;
                if (n.compare(0, 4, "card") != 0 || !::realpath(("/sys/class/sound/" + n + "/device").c_str(), b)) continue;
                const std::string card = std::string(b).substr(0, std::string(b).rfind('/'));
                if (card == cam) found = "alsa:hw:" + n.substr(4) + ",0";
            }
            ::closedir(d);
        }
        return found;
    }

    SourceInfo probeV4l2(V4l2Sys &s, const std::string &id, const std::string &node)
    {
        SourceInfo o;
        o.id = id; o.node = node; o.kind = "camera"; o.name = id;
        const int fd = s.open(node.c_str());
        if (fd < 0) { o.reason = sys("cannot open " + node); return o; }
        v4l2_capability cap{};
        if (s.ioctl(fd, VIDIOC_QUERYCAP, &cap) != 0) { o.reason = sys(node + " is not a V4L2 device"); s.close(fd); return o; }
        const uint32_t caps = cap.capabilities & V4L2_CAP_DEVICE_CAPS ? cap.device_caps : cap.capabilities;
        o.name = std::string((const char *)cap.card, strnlen((const char *)cap.card, sizeof cap.card));
        const bool planes = caps & V4L2_CAP_VIDEO_CAPTURE_MPLANE;
        if (!(caps & V4L2_CAP_VIDEO_CAPTURE) && !planes) { o.reason = node + " does not capture pictures"; o.kind = "none"; s.close(fd); return o; }
        if (!(caps & V4L2_CAP_STREAMING)) { o.reason = node + " cannot stream"; s.close(fd); return o; }
        o.microphone = microphoneOf(id);

        v4l2_dv_timings t;
        double fps = 0;
        const bool signal = timingsOf(s, fd, t, fps);
        const int why = errno;
        if (signal || why == ENOLINK || why == ENOLCK || why == ERANGE)
        {
            o.kind = "hdmi";
            if (!signal) o.reason = noSignal(s, fd, why);
        }
        // An HDMI input delivers what its source sends. The Rockchip driver lists every format it knows and then
        // refuses all but that one, so the list is not believed when the driver says which it is.
        uint32_t sent = 0;
        if (signal)
        {
            v4l2_format now{};
            now.type = planes ? V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE : V4L2_BUF_TYPE_VIDEO_CAPTURE;
            if (s.ioctl(fd, VIDIOC_G_FMT, &now) == 0) sent = planes ? now.fmt.pix_mp.pixelformat : now.fmt.pix.pixelformat;
        }
        for (uint32_t i = 0; i < 64; ++i)
        {
            v4l2_fmtdesc f{};
            f.index = i;
            f.type = planes ? V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE : V4L2_BUF_TYPE_VIDEO_CAPTURE;
            if (s.ioctl(fd, VIDIOC_ENUM_FMT, &f) != 0) break;
            if (sent && f.pixelformat != sent) continue;
            const auto *known = std::find_if(std::begin(kFormats), std::end(kFormats), [&](const auto &k) { return k.fourcc == f.pixelformat; });
            if (known == std::end(kFormats)) { o.unusable.push_back(fourccText(f.pixelformat)); continue; }
            if (o.kind == "hdmi")
            {
                if (signal) o.modes.push_back({known->pix, (int)t.bt.width, (int)t.bt.height, {rateOf(fps)}});
                continue;
            }
            const auto add = [&](uint32_t w, uint32_t h) {
                if ((w & 1) || (h & 1) || w < 2 || h < 2) return;
                Mode m{known->pix, (int)w, (int)h, {}};
                for (uint32_t k = 0; k < 64; ++k)
                {
                    v4l2_frmivalenum r{};
                    r.index = k; r.pixel_format = f.pixelformat; r.width = w; r.height = h;
                    if (s.ioctl(fd, VIDIOC_ENUM_FRAMEINTERVALS, &r) != 0) break;
                    const v4l2_fract iv = r.type == V4L2_FRMIVAL_TYPE_DISCRETE ? r.discrete : r.stepwise.min;
                    if (iv.numerator) m.rates.push_back(rateOf((double)iv.denominator / iv.numerator));
                    if (r.type != V4L2_FRMIVAL_TYPE_DISCRETE) break;
                }
                if (m.rates.empty()) m.rates.push_back({30, 1});
                std::sort(m.rates.begin(), m.rates.end(), [](const auto &a, const auto &b) { return (double)a.first / a.second > (double)b.first / b.second; });
                o.modes.push_back(m);
            };
            for (uint32_t k = 0; k < 64; ++k)
            {
                v4l2_frmsizeenum z{};
                z.index = k; z.pixel_format = f.pixelformat;
                if (s.ioctl(fd, VIDIOC_ENUM_FRAMESIZES, &z) != 0) break;
                if (z.type == V4L2_FRMSIZE_TYPE_DISCRETE) { add(z.discrete.width, z.discrete.height); continue; }
                for (const auto &c : std::vector<std::pair<uint32_t, uint32_t>>{{3840, 2160}, {2560, 1440}, {1920, 1080}, {1280, 720}, {640, 480}, {640, 360}})
                    if (c.first >= z.stepwise.min_width && c.first <= z.stepwise.max_width && c.second >= z.stepwise.min_height && c.second <= z.stepwise.max_height) add(c.first, c.second);
                break;
            }
        }
        if (o.reason.empty() && o.modes.empty())
            o.reason = o.unusable.empty() ? "it offers no picture format" : "it offers only compressed or unknown formats";
        s.close(fd);
        return o;
    }

    namespace
    {
        class V4l2Source : public Source
        {
        public:
            V4l2Source(std::shared_ptr<V4l2Sys> s, SourceInfo i, const Chosen &c) : mSys(std::move(s)), mInfo(std::move(i)), mWant(c) { fpsN = c.fpsN; fpsD = c.fpsD; }
            ~V4l2Source() override { stop(); }

            bool start(std::string &error) override
            {
                const auto failed = [&](const std::string &why) { error = why; stop(); return false; };
                mFd = mSys->open(mInfo.node.c_str());
                if (mFd < 0) return failed(sys("cannot open " + mInfo.node));
                v4l2_capability cap{};
                if (mSys->ioctl(mFd, VIDIOC_QUERYCAP, &cap) != 0) return failed(sys(mInfo.node));
                const uint32_t caps = cap.capabilities & V4L2_CAP_DEVICE_CAPS ? cap.device_caps : cap.capabilities;
                mPlanes = caps & V4L2_CAP_VIDEO_CAPTURE_MPLANE;
                mType = mPlanes ? V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE : V4L2_BUF_TYPE_VIDEO_CAPTURE;
                if (mInfo.kind == "hdmi")
                {
                    v4l2_dv_timings t;
                    double fps = 0;
                    if (!timingsOf(*mSys, mFd, t, fps)) return failed(noSignal(*mSys, mFd, errno));
                    if ((int)t.bt.width != mWant.width || (int)t.bt.height != mWant.height) return failed("the HDMI signal is now " + std::to_string(t.bt.width) + "x" + std::to_string(t.bt.height));
                    mSys->ioctl(mFd, VIDIOC_S_DV_TIMINGS, &t);
                }
                uint32_t fourcc = 0;
                for (const auto &k : kFormats) if (k.pix == mWant.pix) fourcc = k.fourcc;
                v4l2_format f{};
                f.type = mType;
                if (mSys->ioctl(mFd, VIDIOC_G_FMT, &f) != 0) { std::memset(&f, 0, sizeof f); f.type = mType; }
                if (mPlanes) { f.fmt.pix_mp.width = (uint32_t)mWant.width; f.fmt.pix_mp.height = (uint32_t)mWant.height; f.fmt.pix_mp.pixelformat = fourcc; f.fmt.pix_mp.field = V4L2_FIELD_NONE; f.fmt.pix_mp.num_planes = 1; f.fmt.pix_mp.plane_fmt[0] = {}; }
                else { f.fmt.pix.width = (uint32_t)mWant.width; f.fmt.pix.height = (uint32_t)mWant.height; f.fmt.pix.pixelformat = fourcc; f.fmt.pix.field = V4L2_FIELD_NONE; f.fmt.pix.bytesperline = 0; f.fmt.pix.sizeimage = 0; }
                if (mSys->ioctl(mFd, VIDIOC_S_FMT, &f) != 0) return failed(refused(mInfo.node, " refuses the format"));
                const uint32_t w = mPlanes ? f.fmt.pix_mp.width : f.fmt.pix.width, h = mPlanes ? f.fmt.pix_mp.height : f.fmt.pix.height, got = mPlanes ? f.fmt.pix_mp.pixelformat : f.fmt.pix.pixelformat;
                if (got != fourcc || (int)w != mWant.width || (int)h != mWant.height)
                    return failed(mInfo.node + " answered with " + fourccText(got) + " " + std::to_string(w) + "x" + std::to_string(h) + " instead of " + pixName(mWant.pix) + " " + std::to_string(mWant.width) + "x" + std::to_string(mWant.height));
                if (mPlanes && f.fmt.pix_mp.num_planes != 1) return failed(mInfo.node + " spreads a frame over several buffers, which is not supported");

                auto l = std::make_shared<Layout>(tightLayout(mWant.pix, mWant.width, mWant.height));
                const size_t stride = mPlanes ? f.fmt.pix_mp.plane_fmt[0].bytesperline : f.fmt.pix.bytesperline;
                if (stride > l->strides[0])
                {
                    // rows are padded: the chroma plane follows with the same padding
                    const size_t chromaRows = l->offsets.size() > 1 ? (l->size - l->offsets[1]) / l->strides[1] : 0;
                    const size_t chromaStride = l->offsets.size() > 1 ? l->strides[1] / l->strides[0] * stride : 0;
                    l->strides[0] = stride;
                    l->size = stride * h;
                    if (l->offsets.size() > 1) { l->offsets[1] = l->size; l->strides[1] = chromaStride; l->size += chromaStride * chromaRows; }
                }
                const uint32_t space = mPlanes ? f.fmt.pix_mp.colorspace : f.fmt.pix.colorspace, quant = mPlanes ? f.fmt.pix_mp.quantization : f.fmt.pix.quantization, ycc = mPlanes ? f.fmt.pix_mp.ycbcr_enc : f.fmt.pix.ycbcr_enc;
                if (!isRgb(l->pix))
                {
                    l->full = quant == V4L2_QUANTIZATION_FULL_RANGE || (quant == V4L2_QUANTIZATION_DEFAULT && space == V4L2_COLORSPACE_JPEG);
                    if (ycc == V4L2_YCBCR_ENC_709 || (ycc == V4L2_YCBCR_ENC_DEFAULT && space == V4L2_COLORSPACE_REC709)) l->bt709 = true;
                    else if (ycc == V4L2_YCBCR_ENC_601 || (ycc == V4L2_YCBCR_ENC_DEFAULT && (space == V4L2_COLORSPACE_SMPTE170M || space == V4L2_COLORSPACE_SRGB || space == V4L2_COLORSPACE_JPEG))) l->bt709 = false;
                }
                layout = l;

                if (mInfo.kind != "hdmi")
                {
                    v4l2_streamparm p{};
                    p.type = mType;
                    if (mSys->ioctl(mFd, VIDIOC_G_PARM, &p) == 0 && (p.parm.capture.capability & V4L2_CAP_TIMEPERFRAME))
                    {
                        p.parm.capture.timeperframe = {(uint32_t)fpsD, (uint32_t)fpsN};
                        if (mSys->ioctl(mFd, VIDIOC_S_PARM, &p) == 0 && p.parm.capture.timeperframe.numerator)
                        {
                            const auto r = rateOf((double)p.parm.capture.timeperframe.denominator / p.parm.capture.timeperframe.numerator);
                            fpsN = r.first; fpsD = r.second;  // what the device will really do
                        }
                    }
                }

                v4l2_requestbuffers rb{};
                rb.count = 6; rb.type = mType; rb.memory = V4L2_MEMORY_MMAP;
                if (mSys->ioctl(mFd, VIDIOC_REQBUFS, &rb) != 0 || rb.count < 2) return failed(refused(mInfo.node, " gives no buffers"));
                for (uint32_t i = 0; i < rb.count; ++i)
                {
                    v4l2_buffer b{};
                    v4l2_plane pl{};
                    prepare(b, pl, i);
                    if (mSys->ioctl(mFd, VIDIOC_QUERYBUF, &b) != 0) return failed(sys(mInfo.node));
                    const size_t len = mPlanes ? pl.length : b.length;
                    void *m = mSys->mmap(len, mFd, mPlanes ? pl.m.mem_offset : b.m.offset);
                    if (m == MAP_FAILED) return failed(sys("cannot map a buffer of " + mInfo.node));
                    mBuffers.push_back({m, len});
                    if (mSys->ioctl(mFd, VIDIOC_QBUF, &b) != 0) return failed(sys(mInfo.node));
                }
                int type = (int)mType;
                if (mSys->ioctl(mFd, VIDIOC_STREAMON, &type) != 0) return failed(refused(mInfo.node, " does not start"));
                mOn = true;
                mGood = monotonicNs();
                return true;
            }
            Grab grab(FramePool &pool, std::shared_ptr<Frame> &out, int ms, std::string &error) override
            {
                pollfd p{mFd, POLLIN, 0};
                const int n = mSys->poll(&p, ms);
                if (n == 0 || (n < 0 && errno == EINTR)) return nothing(error);
                if (n < 0 || (p.revents & POLLNVAL)) { error = sys(mInfo.node); return Grab::Gone; }
                v4l2_buffer b{};
                v4l2_plane pl{};
                prepare(b, pl, 0);
                if (mSys->ioctl(mFd, VIDIOC_DQBUF, &b) != 0)
                {
                    if (errno == EAGAIN) return nothing(error);
                    error = lost();
                    return Grab::Gone;
                }
                const size_t used = mPlanes ? pl.bytesused : b.bytesused;
                const bool good = !(b.flags & V4L2_BUF_FLAG_ERROR) && b.index < mBuffers.size() && layout->size <= mBuffers[b.index].second && (used == 0 || used >= layout->size);
                if (good)
                {
                    out = pool.take(layout);
                    std::memcpy(out->data.data(), mBuffers[b.index].first, layout->size);  // the buffer goes straight back to the driver
                    // the driver counts in 32 bits, and a take may outlive them
                    mSeq += mFirst ? 0 : (uint32_t)(b.sequence - mLast);
                    mFirst = false;
                    mLast = b.sequence;
                    out->seq = mSeq;
                    const uint64_t now = monotonicNs();
                    const bool stamped = (b.flags & V4L2_BUF_FLAG_TIMESTAMP_MASK) == V4L2_BUF_FLAG_TIMESTAMP_MONOTONIC;
                    const uint64_t t = (uint64_t)b.timestamp.tv_sec * 1000000000ull + (uint64_t)b.timestamp.tv_usec * 1000;
                    out->pts = stamped && t && t <= now ? t : now;
                    out->wall = wallSeconds() - (double)(now - out->pts) / 1e9;
                }
                if (mSys->ioctl(mFd, VIDIOC_QBUF, &b) != 0) { error = lost(); return Grab::Gone; }
                if (!good) return nothing(error);
                mGood = monotonicNs();
                return Grab::Frame;
            }
            void stop() override
            {
                if (mFd < 0) return;
                int type = (int)mType;
                if (mOn) mSys->ioctl(mFd, VIDIOC_STREAMOFF, &type);
                mOn = false;
                for (const auto &b : mBuffers) mSys->munmap(b.first, b.second);
                mBuffers.clear();
                mSys->close(mFd);
                mFd = -1;
            }

        private:
            /** The cable may come out between any two calls. */
            std::string lost() const { return errno == ENODEV ? mInfo.name + " was unplugged" : sys(mInfo.node); }
            /** After an interruption the Rockchip HDMI input gives no frame any more, also with the signal back, until it is
             *  opened again. So a long silence ends this source, and whoever wants the picture opens the next (R-VIDEO-11). */
            Grab nothing(std::string &error) const
            {
                if (mInfo.kind != "hdmi" || monotonicNs() - mGood < kSilence) return Grab::Nothing;
                v4l2_dv_timings t;
                double fps = 0;
                error = timingsOf(*mSys, mFd, t, fps) ? "the HDMI signal was interrupted" : noSignal(*mSys, mFd, errno);
                return Grab::Gone;
            }
            static constexpr uint64_t kSilence = 3000000000ull;
            void prepare(v4l2_buffer &b, v4l2_plane &pl, uint32_t index) const
            {
                b.index = index; b.type = mType; b.memory = V4L2_MEMORY_MMAP;
                if (mPlanes) { b.m.planes = &pl; b.length = 1; }
            }
            std::shared_ptr<V4l2Sys> mSys;
            SourceInfo mInfo;
            Chosen mWant;
            int mFd = -1;
            uint32_t mType = V4L2_BUF_TYPE_VIDEO_CAPTURE, mLast = 0;
            uint64_t mSeq = 0, mGood = 0;
            bool mPlanes = false, mOn = false, mFirst = true;
            std::vector<std::pair<void *, size_t>> mBuffers;
        };
    }
    std::unique_ptr<Source> makeV4l2(std::shared_ptr<V4l2Sys> s, const SourceInfo &info, const Chosen &c) { return std::unique_ptr<Source>(new V4l2Source(std::move(s), info, c)); }

    std::vector<std::string> listV4l2()
    {
        const char *dir = std::getenv("SYNOS_VIDEO_DEVICES");
        std::vector<std::string> v;
        if (DIR *d = ::opendir(dir && *dir ? dir : "/sys/class/video4linux"))
        {
            while (const dirent *e = ::readdir(d))
                if (std::strncmp(e->d_name, "video", 5) == 0) v.push_back(e->d_name);
            ::closedir(d);
        }
        std::sort(v.begin(), v.end(), [](const std::string &a, const std::string &b) { return std::atoi(a.c_str() + 5) < std::atoi(b.c_str() + 5); });
        return v;
    }
    std::vector<SourceInfo> scanSources(V4l2Sys &s)
    {
        std::vector<SourceInfo> all;
        for (const std::string &id : listV4l2())
        {
            SourceInfo i = probeV4l2(s, id, "/dev/" + id);
            if (i.kind != "none") all.push_back(std::move(i));  // a metadata or output node is not a source
        }
        all.push_back(patternInfo());
        return all;
    }
}
}
