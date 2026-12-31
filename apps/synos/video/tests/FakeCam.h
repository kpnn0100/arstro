/* A V4L2 driver in memory: a 320x180 YUY2 camera with padded rows, or an HDMI input that may have no signal. */
#pragma once
#include "Source.h"
#include <cerrno>
#include <cstring>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <thread>

struct FakeCam : arstro::video::V4l2Sys
{
    std::atomic<bool> unplugged{false}, hdmi{false}, signal{true}, powered{false}, taken{false}, stuck{false};  // stuck: as the Rockchip HDMI input, no frame after an interruption until it is started again; taken: another program streams from it
    std::atomic<int> opens{0}, streaming{0}, badFrames{0};  // badFrames: this many with the driver's error flag
    static constexpr size_t kStride = 704, kSize = kStride * 180;
    std::vector<uint8_t> memory = std::vector<uint8_t>(kSize * 6);
    uint32_t seq = 0, index = 0;
    static arstro::video::Layout layout()
    {
        auto l = arstro::video::tightLayout(arstro::video::Pix::YUY2, 320, 180);
        l.strides[0] = kStride; l.size = kSize;
        return l;
    }
    int open(const char *) override { ++opens; return 1000; }
    void close(int) override { --opens; }
    void *mmap(size_t, int, int64_t offset) override { return &memory[(size_t)offset]; }
    void munmap(void *, size_t) override {}
    int poll(pollfd *p, int ms) override
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(std::min(ms, 10)));
        if (!signal && hdmi) stuck = true;
        if (!signal || stuck) return 0;
        p->revents = unplugged ? POLLERR : POLLIN;
        return 1;
    }
    int no(int e) { errno = e; return -1; }
    int ioctl(int, unsigned long request, void *arg) override
    {
        if (request == VIDIOC_STREAMOFF) { --streaming; return 0; }
        if (unplugged) return no(ENODEV);
        switch (request)
        {
        case VIDIOC_QUERYCAP:
        {
            auto &c = *(v4l2_capability *)arg;
            std::strcpy((char *)c.card, "Fake cam");
            c.capabilities = V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_STREAMING;
            return 0;
        }
        case VIDIOC_QUERY_DV_TIMINGS:
        {
            if (!hdmi) return no(ENOTTY);
            if (!signal) return no(ENOLINK);
            auto &t = *(v4l2_dv_timings *)arg;
            t.bt.width = 320; t.bt.height = 180; t.bt.pixelclock = 320 * 180 * 50;
            return 0;
        }
        case VIDIOC_G_CTRL:
        {
            auto &c = *(v4l2_control *)arg;
            if (!hdmi || c.id != V4L2_CID_DV_RX_POWER_PRESENT) return no(EINVAL);
            c.value = powered;
            return 0;
        }
        case VIDIOC_ENUM_FMT:
        {
            auto &f = *(v4l2_fmtdesc *)arg;
            if (f.index > 1) return no(EINVAL);
            f.pixelformat = f.index ? V4L2_PIX_FMT_YUYV : V4L2_PIX_FMT_NV12;  // hdmi: listed, but only what is sent is taken
            if (!hdmi) f.pixelformat = f.index ? V4L2_PIX_FMT_MJPEG : V4L2_PIX_FMT_YUYV;
            return 0;
        }
        case VIDIOC_ENUM_FRAMESIZES:
        {
            auto &z = *(v4l2_frmsizeenum *)arg;
            if (z.index) return no(EINVAL);
            z.type = V4L2_FRMSIZE_TYPE_DISCRETE; z.discrete = {320, 180};
            return 0;
        }
        case VIDIOC_ENUM_FRAMEINTERVALS:
        {
            auto &r = *(v4l2_frmivalenum *)arg;
            if (r.index > 1) return no(EINVAL);
            r.type = V4L2_FRMIVAL_TYPE_DISCRETE; r.discrete = {1, r.index ? 60u : 30u};
            return 0;
        }
        case VIDIOC_G_FMT:
            if (!hdmi) return no(ENOTTY);
            ((v4l2_format *)arg)->fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;
            return 0;
        case VIDIOC_S_FMT:
        {
            if (taken) return no(EBUSY);
            auto &f = *(v4l2_format *)arg;
            if (hdmi && f.fmt.pix.pixelformat != V4L2_PIX_FMT_YUYV) return no(EINVAL);
            f.fmt.pix.bytesperline = kStride; f.fmt.pix.sizeimage = kSize; f.fmt.pix.colorspace = V4L2_COLORSPACE_SRGB;
            return 0;
        }
        case VIDIOC_REQBUFS: ((v4l2_requestbuffers *)arg)->count = 6; return 0;
        case VIDIOC_QUERYBUF:
        {
            auto &b = *(v4l2_buffer *)arg;
            b.length = kSize; b.m.offset = (uint32_t)(b.index * kSize);
            return 0;
        }
        case VIDIOC_QBUF: return 0;
        case VIDIOC_DQBUF:
        {
            auto &b = *(v4l2_buffer *)arg;
            b.index = index++ % 6; b.sequence = seq; b.bytesused = kSize; b.flags = 0;
            std::memset(&memory[b.index * kSize], 0xEE, kSize);  // the padding is not picture
            arstro::video::drawPattern(layout(), seq++, &memory[b.index * kSize]);
            if (badFrames > 0) { --badFrames; b.flags |= V4L2_BUF_FLAG_ERROR; }
            return 0;
        }
        case VIDIOC_STREAMON: ++streaming; stuck = false; return 0;
        }
        return no(ENOTTY);
    }
};
