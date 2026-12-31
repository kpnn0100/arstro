/*
 *  synos-video — Source: where frames come from (R-VIDEO-11): the test pattern, and V4L2 devices spoken to
 *  directly (ioctl + mmap, no library).
 */
#pragma once
#include "Frame.h"
#include <map>
#include <poll.h>

namespace arstro
{
namespace video
{
    struct Mode
    {
        Pix pix = Pix::NV12;
        int width = 0, height = 0;
        std::vector<std::pair<int, int>> rates;  // n/d frames per second, fastest first
        bool operator==(const Mode &o) const { return pix == o.pix && width == o.width && height == o.height && rates == o.rates; }
    };
    struct SourceInfo
    {
        std::string id, name, kind;      // kind: pattern | camera | hdmi
        std::string node;                // /dev/video0
        std::string microphone;          // alsa:... of the same USB device
        std::string reason;              // why it cannot be used; "" when it can
        std::vector<Mode> modes;
        std::vector<std::string> unusable;  // formats the device has and we cannot take: "MJPG"
    };
    struct Chosen { Pix pix = Pix::NV12; int width = 0, height = 0, fpsN = 30, fpsD = 1; };

    /** Pick a mode. "auto" leaves a choice to us; anything else must exist, or `error` says what does. */
    bool choose(const SourceInfo &s, const std::string &pixels, const std::string &size, const std::string &rate, Chosen &out, std::string &error);

    enum class Grab { Frame, Nothing, Gone };
    class Source
    {
    public:
        virtual ~Source() = default;
        virtual bool start(std::string &error) = 0;
        /** Wait up to `ms` for a frame. Nothing: none came (no signal). Gone: `error` says why. */
        virtual Grab grab(FramePool &pool, std::shared_ptr<Frame> &out, int ms, std::string &error) = 0;
        virtual void stop() = 0;
        /** Known after start(). */
        std::shared_ptr<const Layout> layout;
        int fpsN = 30, fpsD = 1;
    };

    SourceInfo patternInfo();
    std::unique_ptr<Source> makePattern(const Chosen &c);

    /** The system calls, so a test can be the driver. */
    struct V4l2Sys
    {
        virtual ~V4l2Sys() = default;
        virtual int open(const char *path);
        virtual void close(int fd);
        virtual int ioctl(int fd, unsigned long request, void *arg);
        virtual void *mmap(size_t length, int fd, int64_t offset);
        virtual void munmap(void *p, size_t length);
        virtual int poll(pollfd *p, int ms);
    };
    /** Ask one device what it has. Only queries: nothing is configured, nothing streams. */
    SourceInfo probeV4l2(V4l2Sys &sys, const std::string &id, const std::string &node);
    std::unique_ptr<Source> makeV4l2(std::shared_ptr<V4l2Sys> sys, const SourceInfo &info, const Chosen &c);

    /** "video0" ... that are there. `$SYNOS_VIDEO_DEVICES` names another directory (a test's empty one). */
    std::vector<std::string> listV4l2();
    /** Every source: the devices, then the pattern. */
    std::vector<SourceInfo> scanSources(V4l2Sys &sys);

    uint64_t monotonicNs();
    double wallSeconds();
}
}
