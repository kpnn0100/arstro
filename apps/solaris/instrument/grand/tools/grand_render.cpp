// Grand's calibration renderer (docs/calibration.md): one key (or, note 0, an eight-note chord) struck and held, 24-bit.
// grand_render <note> <velocity> <seconds> <out.wav> [<hold seconds> [<param>=<value> …]]
#include "grand/dsp/Grand.h"
#include "base/AudioConfig.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <chrono>
using namespace arstro;
int main(int argc, char **argv)
{
    AudioConfig::instance().setSampleRate(48000);
    int note = atoi(argv[1]), vel = atoi(argv[2]);
    double secs = atof(argv[3]), hold = argc > 5 ? atof(argv[5]) : secs;
    Grand g;
    Grand::Params p = g.params();
    for (int i = 6; i < argc; ++i)
    {
        std::string a = argv[i]; auto e = a.find('='); std::string k = a.substr(0, e); double v = atof(a.c_str() + e + 1);
#define P(n) if (k == #n) p.n = v;
        P(volumeDb) P(hardness) P(hammerMass) P(felt) P(strike) P(knock) P(unison) P(stretch) P(stiffness) P(sustain) P(damping) P(bloom) P(impedance) P(ring) P(resonance) P(width) P(pedal) P(soft) P(dynamics)
    }
    g.setParams(p);
    int n = (int)(secs * 48000), nh = (int)(hold * 48000);
    std::vector<double> L(n + 4800, 0.0), R(n + 4800, 0.0);
    auto t0 = std::chrono::steady_clock::now();
    int pre = 480; // 10 ms of silence first
    double *io[2] = {L.data() + pre, R.data() + pre};
    if (note > 0) g.noteOn(note, vel);
    else { for (int c : {48, 52, 55, 60, 64, 67, 72, 76}) g.noteOn(c, vel); }
    int done = 0;
    while (done < n)
    {
        int b = std::min(128, n - done);
        if (done < nh && done + b >= nh) { if (note > 0) g.noteOff(note); else g.allNotesOff(); }
        double *q[2] = {io[0] + done, io[1] + done};
        g.process(q, 2, b);
        done += b;
    }
    double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    Grand::Key k = g.key(note > 0 ? note : 60);
    fprintf(stderr, "f0 %.3f B %.2e S %d L %.3f T %.0f Z0 %.2f mh %.2fg K %.2e p %.2f | speed %.2f m/s peakF %.1f N contact %.2f ms | %.1fx RT, voices %d\n", k.f0, k.B, k.strings, k.length, k.tension, k.z0,
            k.hammerMass * 1e3, k.K, k.p, g.lastHammerSpeed(), g.lastPeakForce(), g.lastContactTime() * 1e3, secs / dt, g.activeVoices());
    FILE *f = fopen(argv[4], "wb");
    uint32_t nn = (uint32_t)L.size(), bytes = nn * 6;
    auto u32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); }; auto u16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
    fwrite("RIFF", 1, 4, f); u32(36 + bytes); fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(1); u16(2); u32(48000); u32(48000 * 6); u16(6); u16(24);
    fwrite("data", 1, 4, f); u32(bytes);
    double peak = 0;
    for (uint32_t i = 0; i < nn; ++i)
        for (double s : {L[i], R[i]})
        {
            if (fabs(s) > peak) peak = fabs(s);
            int v = (int)lround(std::max(-1.0, std::min(1.0, s)) * 8388607.0);
            fwrite(&v, 3, 1, f);
        }
    fclose(f);
    fprintf(stderr, "peak %.4f (%.1f dB)\n", peak, 20 * log10(peak + 1e-12));
}
