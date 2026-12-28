#include "Coders.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <sstream>
#include <unistd.h>

namespace arstro
{
namespace video
{
    const CoderRow *Coders::find(const std::string &codec, const std::string &engine) const
    {
        for (const CoderRow &r : rows) if (r.codec == codec && r.engine == engine) return &r;
        return nullptr;
    }
    const CoderRow *Coders::pick(const std::string &codec, const std::string &engine, std::string &error) const
    {
        // auto: H.265 is for a hardware coder; libx265 cannot keep up live where libx264 can
        std::vector<std::pair<std::string, std::string>> order;
        for (const std::string &e : engine == "auto" ? std::vector<std::string>{"rockchip", "software"} : std::vector<std::string>{engine})
            for (const std::string &c : codec != "auto" ? std::vector<std::string>{codec} : e == "rockchip" ? std::vector<std::string>{"h265", "h264"} : std::vector<std::string>{"h264", "h265"})
                order.emplace_back(c, e);
        std::string why;
        for (const auto &o : order)
        {
            const CoderRow *r = find(o.first, o.second);
            if (r && r->available) return r;
            if (r) why += (why.empty() ? "" : "; ") + r->name + ": " + r->reason;
        }
        error = "no coder for codec=" + codec + " coder=" + engine + " (" + why + ")";
        return nullptr;
    }

    Coders detectCoders()
    {
        Coders c;
        std::string list;
        std::set<std::string> have;
        c.ffmpeg = capture({tool("ffmpeg"), "-hide_banner", "-encoders"}, 5000, list);
        if (!c.ffmpeg) c.ffmpegReason = "the program ffmpeg is not there or does not run";
        std::istringstream in(list);
        for (std::string line; std::getline(in, line);)
        {
            std::istringstream w(line);
            std::string flags, name;
            if (w >> flags >> name) have.insert(name);
        }
        const auto soft = [&](const char *name, const char *codec, const char *note) {
            const bool ok = have.count(name) != 0;
            c.rows.push_back({name, codec, "software", ok, ok ? "" : c.ffmpeg ? std::string("this ffmpeg was built without ") + name : c.ffmpegReason, note});
        };
        // The Rockchip coders exist only with their kernel device; without it, do not even ask GStreamer
        // (its first run builds a registry, which takes seconds).
        const bool mpp = ::access("/dev/mpp_service", F_OK) == 0;
        const auto rock = [&](const char *name, const char *codec, const char *note) {
            std::string ignored;
            CoderRow r{name, codec, "rockchip", false, "", note};
            if (!mpp) r.reason = "no Rockchip video processor (/dev/mpp_service)";
            else if (::access("/dev/mpp_service", R_OK | W_OK) != 0) r.reason = "no permission for /dev/mpp_service (group video)";
            else if (!capture({tool("gst-inspect-1.0"), "--exists", name}, 10000, ignored)) r.reason = std::string("GStreamer has no ") + name + " (gstreamer-rockchip)";
            else r.available = true;
            c.rows.push_back(r);
        };
        soft("magicyuv", "magicyuv", "lossless; 3-4 times faster than FFV1, about 20 % bigger");
        soft("ffv1", "ffv1", "lossless; smaller and slower");
        rock("mpph265enc", "h265", "NV12 and NV16 in; NV24 is converted first; its rate control breaks at 23.976/29.97/59.94, so it is told the whole rate; its RGB input is broken, so RGB is converted first; plain memory leaks, so a converter writes into its own buffers");
        rock("mpph264enc", "h264", "NV12 and NV16 in; NV24 is converted first; about 15 fps at 4K");
        soft("libx264", "h264", "on the processor");
        soft("libx265", "h265", "on the processor; often too slow while recording");
        return c;
    }

    std::string containerExtension(const std::string &container) { return "." + container; }
    std::string encodeInput(const EncodePlan &p)
    {
        // GStreamer's rawvideoparse gets I420 / Y42B / Y444 / GBR, FFmpeg the same planes by its own names
        return planarName(p.layout.pix, false);
    }
    static std::string rate(int n, int d) { return std::to_string(n) + "/" + std::to_string(d); }
    static std::string size(const Layout &l) { return std::to_string(l.width) + "x" + std::to_string(l.height); }
    static std::string num(double v) { char b[32]; std::snprintf(b, sizeof b, "%ld", std::lround(v)); return b; }

    static Argv gstCommand(const EncodePlan &p)
    {
        const std::string planar = encodeInput(p), gst = planar == "yuv420p" ? "i420" : planar == "yuv422p" ? "y42b" : planar == "yuv444p" ? "y444" : "gbr";
        const bool h265 = p.coder == "mpph265enc";
        const double fps = (double)p.fpsN / p.fpsD, bps = (p.bitrate > 0 ? p.bitrate : 40) * 1e6;
        const std::string whole = std::to_string(std::max(1L, std::lround(fps)));
        const std::string mux = p.container == "mkv" ? "matroskamux" : p.container == "mp4" ? "mp4mux" : "qtmux";
        Argv a = {tool("gst-launch-1.0"), "-q", "-e", "fdsrc", "fd=0", "blocksize=" + std::to_string(planarSize(planar, p.layout.width, p.layout.height)),
                  "!", "rawvideoparse", "format=" + gst, "width=" + std::to_string(p.layout.width), "height=" + std::to_string(p.layout.height), "framerate=" + rate(p.fpsN, p.fpsD),
                  "!", "queue", "max-size-buffers=8", "max-size-bytes=0", "max-size-time=0",
                  // NV12: a real conversion, so the frame lands in the coder's own buffers (plain memory leaks one per frame)
                  "!", "videoconvert", "n-threads=4", "!", "video/x-raw,format=NV12",
                  // its rate control reads 59.94 as something else and gives 15 times the bitrate
                  "!", "capssetter", "caps=video/x-raw,framerate=" + whole + "/1",
                  "!", p.coder, "rc-mode=vbr", "bps=" + num(bps), "bps-max=" + num(bps * 1.5), "bps-min=" + num(bps / 2), "gop=" + whole, "header-mode=each-idr"};
        if (!h265) a.push_back("profile=high");
        a.insert(a.end(), {"!", h265 ? "h265parse" : "h264parse", "!", mux, "name=mux"});
        // the index is rewritten every second, so the file plays after a crash
        if (p.container != "mkv") a.insert(a.end(), {"reserved-max-duration=14400000000000", "reserved-moov-update-period=1000000000"});
        a.insert(a.end(), {"!", "filesink", "location=" + p.out});
        if (p.audio.present)
        {
            a.insert(a.end(), {"fdsrc", "fd=3", "!", "rawaudioparse", "pcm-format=s16le", "sample-rate=" + std::to_string(p.audio.rate), "num-channels=" + std::to_string(p.audio.channels),
                               "!", "queue", "max-size-time=3000000000", "max-size-bytes=0", "max-size-buffers=0", "!", "audioconvert"});
            if (p.container == "mp4") a.insert(a.end(), {"!", "voaacenc", "bitrate=256000", "!", "aacparse"});
            a.insert(a.end(), {"!", "mux."});
        }
        return a;
    }

    Argv encodeCommand(const EncodePlan &p)
    {
        if (p.coder.compare(0, 3, "mpp") == 0) return gstCommand(p);
        Argv a = {tool("ffmpeg"), "-hide_banner", "-nostdin", "-v", "error", "-y"};
        const bool file = !p.input.empty();
        if (file) a.insert(a.end(), {"-i", p.input});
        else a.insert(a.end(), {"-f", "rawvideo", "-pix_fmt", encodeInput(p), "-s", size(p.layout), "-framerate", rate(p.fpsN, p.fpsD), "-i", "pipe:0"});
        const bool sound = p.audio.present && !file;
        if (sound) a.insert(a.end(), {"-f", "s16le", "-ar", std::to_string(p.audio.rate), "-ac", std::to_string(p.audio.channels), "-i", "pipe:3"});
        a.insert(a.end(), {"-map", "0:v:0", "-map", file ? "0:a?" : "1:a?"});
        if (!sound && !file) a.resize(a.size() - 2);

        const bool rgb = file ? p.inputRgb : isRgb(p.layout.pix), full = file ? p.inputFull : p.layout.full, hd = file ? p.input709 : p.layout.bt709;
        const std::string from = std::string("in_color_matrix=") + (hd ? "bt709" : "bt601") + ":in_range=" + (full ? "pc" : "tv");
        const std::string down = p.height && p.height < p.layout.height ? "w=-2:h=" + std::to_string(p.height) + ":" : "";
        const std::string to = "scale=" + down + "out_color_matrix=bt709:out_range=tv";
        std::string vf;
        if (!p.cube.empty()) vf = (rgb ? std::string() : "scale=" + from + ",") + "format=gbrp,lut3d=file='" + p.cube + "':interp=trilinear," + to + ",";
        else if (rgb) vf = to + ",";
        else if (full || !hd || !down.empty()) vf = "scale=" + down + from + ":out_color_matrix=bt709:out_range=tv,";
        vf += "format=yuv420p";
        a.insert(a.end(), {"-vf", vf, "-c:v", p.coder, "-preset", p.live ? (p.coder == "libx265" ? "ultrafast" : "veryfast") : "medium"});
        if (p.bitrate > 0) a.insert(a.end(), {"-b:v", num(p.bitrate * 1e6), "-maxrate", num(p.bitrate * 1.5e6), "-bufsize", num(p.bitrate * 2e6)});
        else a.insert(a.end(), {"-crf", p.live ? "18" : "20"});
        if (p.coder == "libx265") a.insert(a.end(), {"-x265-params", "log-level=error"});
        if (p.container != "mkv" && p.coder == "libx265") a.insert(a.end(), {"-tag:v", "hvc1"});
        a.insert(a.end(), {"-g", std::to_string(std::max(1L, std::lround((double)p.fpsN / p.fpsD))), "-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709", "-color_range", "tv"});
        if (p.container == "mp4") a.insert(a.end(), {"-c:a", "aac", "-b:a", "256k"}); else a.insert(a.end(), {"-c:a", "pcm_s16le"});
        if (!p.timecode.empty()) a.insert(a.end(), {"-timecode", p.timecode});
        // one fragment a second: what was written before a crash plays
        if (p.container != "mkv") a.insert(a.end(), {"-movflags", p.live ? "+frag_keyframe+empty_moov+default_base_moof" : "+faststart"});
        if (file) a.insert(a.end(), {"-progress", "pipe:1"});
        a.insert(a.end(), {"-f", p.container == "mkv" ? "matroska" : p.container, p.out});
        return a;
    }

    Argv losslessCommand(const LosslessPlan &p)
    {
        Argv a = {tool("ffmpeg"), "-hide_banner", "-nostdin", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", p.planar,
                  "-s", std::to_string(p.width) + "x" + std::to_string(p.height), "-framerate", rate(p.fpsN, p.fpsD), "-i", "pipe:0"};
        const std::string pcm = p.audio.format == "S32LE" ? "s32le" : p.audio.format == "F32LE" ? "f32le" : "s16le";
        if (p.audio.present) a.insert(a.end(), {"-f", pcm, "-ar", std::to_string(p.audio.rate), "-ac", std::to_string(p.audio.channels), "-i", "pipe:3", "-map", "0:v", "-map", "1:a", "-c:a", "pcm_" + pcm});
        if (p.codec == "magicyuv") a.insert(a.end(), {"-c:v", "magicyuv", "-pred", "left", "-threads", "0"});
        else a.insert(a.end(), {"-c:v", "ffv1", "-level", "3", "-coder", "rice", "-context", "0", "-g", "1", "-slices", "24", "-slicecrc", "1", "-threads", "0"});
        a.insert(a.end(), {"-pix_fmt", p.planar});
        if (!p.timecode.empty()) a.insert(a.end(), {"-timecode", p.timecode});
        a.insert(a.end(), {"-f", "matroska", p.out});
        return a;
    }
}
}
