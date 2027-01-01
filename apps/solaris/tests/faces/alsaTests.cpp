// R-DEV-11: samples as a card has them, with no card. With arguments — `<hw:card | ""> <frames> <seconds> [level] [input]` — a card
// played for real beside its input: silence (or a sine at `level`), its dropouts, delay and the longest a block waited.
#include "AudioAlsa.h"
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <sched.h>

using namespace arstro::solaris_host;

static void samples()
{
    const float in[] = {0.0f, 1.0f, -1.0f, 0.5f, -0.25f, 2.0f, -2.0f, std::numeric_limits<float>::quiet_NaN()};
    const float want[] = {0.0f, 1.0f, -1.0f, 0.5f, -0.25f, 1.0f, -1.0f, 0.0f};
    for (Pcm f : {Pcm::S16, Pcm::S24in3, Pcm::S24in4, Pcm::S32, Pcm::F32})
    {
        unsigned char raw[40];
        std::fill(raw, raw + 40, (unsigned char)0xAB);
        float out[8];
        toPcm(f, in, raw, 8);
        for (int i = 8 * pcmBytes(f); i < 40; ++i) assert(raw[i] == 0xAB); // no byte past the last sample
        fromPcm(f, raw, out, 8);
        for (int i = 0; i < 8; ++i) assert(std::fabs(out[i] - want[i]) < (f == Pcm::S16 ? 1e-4f : 1e-6f));
    }
    // 24 bits in four bytes: a card may leave anything in the top one
    const unsigned char minus[] = {0x00, 0x00, 0xC0, 0x7F};
    float x = 0;
    fromPcm(Pcm::S24in4, minus, &x, 1);
    assert(std::fabs(x + 0.5f) < 1e-6f);
    // one input of four, and a pair that ends past the card's last
    const float four[] = {1, 2, 3, 4, 5, 6, 7, 8};
    float two[4];
    pickChannels(four, 4, 1, two, 1, 2);
    assert(two[0] == 2 && two[1] == 6);
    pickChannels(four, 4, 3, two, 2, 2);
    assert(two[0] == 4 && two[1] == 0 && two[2] == 8 && two[3] == 0);
    std::puts("[PASS] samples to a card and back in five formats: clamped, a NaN silent, no byte past the end (R-DEV-11)");
}

int main(int argc, char **argv)
{
    if (argc < 4)
    {
        samples();
        std::string err;
        AudioOutAlsa none;
        assert(!none.open("hw:NoSuchCard", 48000, 2, 128, err) && err.find("NoSuchCard") != std::string::npos);
        std::puts("[PASS] a card that is not there is refused by name");
        return 0;
    }
    const int block = std::atoi(argv[2]), rate = 48000;
    const double secs = std::atof(argv[3]), level = argc > 4 ? std::atof(argv[4]) : 0.0;
    std::string err;
    AudioOutAlsa out;
    AudioInAlsa in;
    if (!out.open(argv[1], rate, 2, block, err)) { std::printf("output: %s\n", err.c_str()); return 1; }
    const bool hears = in.open(argc > 5 ? argv[5] : argv[1], rate, argc > 5 ? 1 : 2, block, err);
    if (!hears) std::printf("input: %s\n", err.c_str());
    if (hears) assert(in.onClock());
    std::vector<float> b((size_t)block * 2), c((size_t)block * 2);
    double worst = 0, late = 0, heard = 0;
    long long n = 0;
    const auto t0 = std::chrono::steady_clock::now();
    auto last = t0;
    for (; n < (long long)(secs * rate); n += block)
    {
        for (int i = 0; i < block; ++i) b[(size_t)i * 2] = b[(size_t)i * 2 + 1] = (float)(level * std::sin(2 * M_PI * 440.0 * (double)(n + i) / rate));
        if (hears) in.read(c.data(), block);
        for (float x : c) heard = std::max(heard, (double)std::fabs(x));
        if (!out.write(b.data(), block)) { std::puts("the card went away"); return 1; }
        const auto now = std::chrono::steady_clock::now();
        if (n > rate / 2) worst = std::max(worst, std::chrono::duration<double>(now - last).count()), late = std::max(late, out.latency());
        last = now;
    }
    const double took = std::chrono::duration<double>(last - t0).count();
    std::printf("%d frames: %lld dropouts, output delay up to %.1f ms, input %.1f ms (missed %lld, peak %.6f), longest wait %.2f ms (a block is %.2f), %.0f Hz, %s\n",
                block, out.xruns(), late * 1e3, in.latency() * 1e3, in.missed(), heard, worst * 1e3, 1e3 * block / rate, (double)n / took,
                sched_getscheduler(0) == SCHED_OTHER ? "normal priority" : "realtime");
    return 0;
}
