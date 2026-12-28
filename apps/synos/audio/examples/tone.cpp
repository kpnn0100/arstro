/*
 *  synos-tone — a test tone, the delay through a cable, and a stream that is late on purpose. Also the
 *  example of arstro::audio (R-AUDIO-20).
 */
#include "audio/Stream.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

using namespace arstro;

static volatile std::sig_atomic_t gStop = 0;

static const char *kHelp =
    "synos-tone — a test tone on a node of its own. It is connected to nothing: synos-audio's `link` does that.\n"
    "  --name <n>        the node's name (synos-tone)\n"
    "  --freq <Hz>       20 to 20000 (440)\n"
    "  --level <dB>      -90 to 0 (-24)\n"
    "  --outputs <n>     1 to 8 (2)\n"
    "  --quantum <n>     ask for blocks of n frames (no wish)\n"
    "  --seconds <s>     stop by itself (never)\n"
    "  --ping            send clicks from <name> and time them until they arrive at <name>-in. Connect <name> to an\n"
    "                    output, an input to <name>-in, and a cable between the two. Clicks at --level: mind the speakers\n"
    "  --overload <ms>   waste this long in every tenth block, to see drop-outs being counted\n";

int main(int argc, char **argv)
{
    std::string name = "synos-tone";
    double freq = 440, level = -24, seconds = 0, overload = 0;
    int outputs = 2, quantum = 0;
    bool ping = false;
    const auto wrong = [](const std::string &why) { std::fprintf(stderr, "synos-tone: %s\n%s", why.c_str(), kHelp); return 2; };
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "--help") { std::fputs(kHelp, stdout); return 0; }
        if (a == "--ping") { ping = true; continue; }
        if (a != "--name" && a != "--freq" && a != "--level" && a != "--outputs" && a != "--quantum" && a != "--seconds" && a != "--overload") return wrong("unknown option '" + a + "'");
        if (i + 1 >= argc) return wrong(a + " needs a value");
        const char *v = argv[++i];
        if (a == "--name") { name = v; continue; }
        char *end = nullptr;
        const double x = std::strtod(v, &end);
        const double lo = a == "--freq" ? 20 : a == "--level" ? -90 : a == "--outputs" ? 1 : a == "--quantum" ? 16 : 0;
        const double hi = a == "--freq" ? 20000 : a == "--level" ? 0 : a == "--outputs" ? 8 : a == "--quantum" ? audio::kMaxFrames : a == "--overload" ? 1000 : 1e6;
        if (end == v || *end || !(x >= lo && x <= hi)) return wrong(a + ": '" + v + "' is not a number from " + std::to_string((long)lo) + " to " + std::to_string((long)hi));
        if (a == "--freq") freq = x;
        else if (a == "--level") level = x;
        else if (a == "--outputs") outputs = (int)x;
        else if (a == "--quantum") quantum = (int)x;
        else if (a == "--seconds") seconds = x;
        else overload = x;
    }
    std::signal(SIGINT, [](int) { gStop = 1; });
    std::signal(SIGTERM, [](int) { gStop = 1; });

    const float amplitude = (float)std::pow(10, level / 20);
    double phase = 0;                                  // these two are the callback's own
    unsigned blocks = 0;
    std::atomic<uint64_t> sentAt{0}, heardAt{0};       // frames on the graph's clock, 0 = none
    std::atomic<bool> fire{false};

    audio::Stream out, in;
    std::string error;
    const auto tone = [&](const audio::Block &b) {
        const double step = 2 * M_PI * freq / b.rate;
        for (uint32_t i = 0; i < b.frames; ++i)
        {
            const float v = amplitude * (float)std::sin(phase);
            phase += step;
            if (phase > 2 * M_PI) phase -= 2 * M_PI;
            for (uint32_t c = 0; c < b.outputs; ++c) b.out[c][i] = v;
        }
        if (overload > 0 && ++blocks % 10 == 0)
        {
            // Against every rule of the callback, on purpose. In every block it would never rest, and the
            // kernel kills a real-time thread that has not rested for 2 s (RLIMIT_RTTIME, set by PipeWire).
            const auto until = std::chrono::steady_clock::now() + std::chrono::duration<double, std::milli>(overload);
            while (std::chrono::steady_clock::now() < until) {}
        }
    };
    const auto click = [&](const audio::Block &b) {
        if (!fire.exchange(false)) return;
        for (uint32_t c = 0; c < b.outputs; ++c) b.out[c][0] = amplitude;
        sentAt = b.position;
    };
    const auto listen = [&](const audio::Block &b) {
        if (heardAt.load()) return;
        for (uint32_t i = 0; i < b.frames; ++i)
            if (std::fabs(b.in[0][i]) > amplitude / 10) { heardAt = b.position + i; return; }
    };
    const bool good = ping ? out.open({name, 0, outputs, quantum}, click, error) && in.open({name + "-in", 1, 0, quantum}, listen, error)
                           : out.open({name, 0, outputs, quantum}, tone, error);
    if (!good) { std::fprintf(stderr, "synos-tone: %s\n", error.c_str()); return 1; }

    const auto start = std::chrono::steady_clock::now();
    const auto over = [&] { return gStop || !out.isOpen() || (seconds > 0 && std::chrono::steady_clock::now() - start > std::chrono::duration<double>(seconds)); };
    const auto pause = [](int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); };

    std::vector<double> heard;
    int sent = 0;
    while (!over())
    {
        if (!ping) { pause(50); continue; }
        sentAt = heardAt = 0;
        fire = true;
        for (int i = 0; i < 100 && !heardAt && !over(); ++i) pause(5);
        const uint64_t a = sentAt, b = heardAt;
        if (!a) continue;
        ++sent;
        if (b >= a) heard.push_back((double)(b - a));
        pause(100);
    }
    std::printf("node=%s rate=%u frames=%u blocks=%llu realtime=%s\n", name.c_str(), out.rate(), out.frames(), (unsigned long long)out.blocks(), out.realtime() ? "true" : "false");
    if (ping && heard.empty()) std::printf("measured nothing: %d clicks sent, none arrived at %s-in\n", sent, name.c_str());
    else if (ping)
    {
        std::sort(heard.begin(), heard.end());
        const double ms = 1000.0 / out.rate();
        std::printf("measured heard=%zu of=%d frames=%.0f ms=%.2f min_ms=%.2f max_ms=%.2f\n", heard.size(), sent, heard[heard.size() / 2], heard[heard.size() / 2] * ms, heard.front() * ms, heard.back() * ms);
    }
    if (!out.isOpen()) { std::fprintf(stderr, "synos-tone: %s\n", out.error().c_str()); return 1; }
    return 0;
}
