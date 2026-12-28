/* Frames per second of the lossless coders on this machine, with the service's own command lines.  bench [WxH] [frames]
 * The picture is the pattern plus sensor-like noise: +-2 on every luma sample. */
#include "Check.h"
int main(int argc, char **argv)
{
    int w = 1920, h = 1080;
    if (argc > 1) std::sscanf(argv[1], "%dx%d", &w, &h);
    const int frames = argc > 2 ? std::atoi(argv[2]) : 200;
    TempDir dir;
    const av::Layout l = av::tightLayout(av::Pix::NV16, w, h);
    std::vector<std::vector<uint8_t>> src;
    for (int i = 0; i < 8; ++i)
    {
        std::vector<uint8_t> raw(l.size), p(av::planarSize("yuv422p", w, h));
        av::drawPattern(l, (uint32_t)i * 16, raw.data());
        const auto n = noise((size_t)w * (size_t)h, (uint32_t)i + 1);
        for (size_t k = 0; k < n.size(); ++k) raw[k] = (uint8_t)std::max(16, std::min(235, raw[k] + n[k] % 5 - 2));
        av::toPlanar(l, raw.data(), "yuv422p", p.data());
        src.push_back(p);
    }
    for (const std::string codec : {"magicyuv", "ffv1"})
    {
        const std::string out = dir.path + "/" + codec + ".mkv";
        av::LosslessPlan plan;
        plan.codec = codec; plan.planar = "yuv422p"; plan.out = out; plan.width = w; plan.height = h; plan.fpsN = 60;
        av::Child c;
        av::SpawnPlan sp;
        sp.in = true;
        std::string e;
        const uint64_t a = av::monotonicNs();
        if (!av::spawn(av::losslessCommand(plan), sp, c, e)) { std::printf("%s\n", e.c_str()); return 1; }
        for (int i = 0; i < frames; ++i) if (!av::writeFull(c.in, src[(size_t)i % 8].data(), src[0].size(), 60000)) return 1;
        ::close(c.in); c.in = -1;
        int code = 0;
        av::waitChild(c.pid, -1, code);
        c.closeAll();
        const uint64_t b = av::monotonicNs();
        const int got = decode(out, "yuv422p", w, h, [](int, const uint8_t *) {});
        const uint64_t d = av::monotonicNs();
        std::printf("%-9s %dx%d 4:2:2: encode %.0f fps, decode %.0f fps, %.2f:1 (%d frames, exit %d)\n", codec.c_str(), w, h, frames * 1e9 / (double)(b - a), got * 1e9 / (double)(d - b),
                    (double)src[0].size() * frames / (double)std::filesystem::file_size(out), got, code);
    }
    return 0;
}
