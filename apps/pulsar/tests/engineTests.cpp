// Pulsar's engine (P-ENG-1…4): the DSP library's device played through the queue — measured, with no window.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "PulsarEngine.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

using arstro::pulsar::PulsarEngine;

namespace
{
    int gPassed = 0;
    void pass(const char *what) { std::printf("[PASS] %s\n", what); ++gPassed; }
    double rms(const std::vector<float> &y, size_t fromFrame, size_t frames)
    {
        double e = 0;
        for (size_t i = fromFrame * 2; i < (fromFrame + frames) * 2; ++i) e += (double)y[i] * y[i];
        return std::sqrt(e / (double)(frames * 2));
    }
    std::vector<float> play(PulsarEngine &e, double hold, double total, std::vector<int> notes = {57, 60, 64}, int block = 256)
    {
        const int n = (int)(total * PulsarEngine::kRate), off = (int)(hold * PulsarEngine::kRate);
        std::vector<float> y((size_t)n * 2, 0.0f);
        for (int k : notes) e.note(k, 110);
        int at = 0;
        bool released = false;
        while (at < n)
        {
            int f = std::min(block, n - at);
            if (!released && at + f > off) f = std::max(0, off - at);
            if (f == 0 && !released)
            {
                for (int k : notes) e.note(k, 0);
                released = true;
                continue;
            }
            e.render(y.data() + (size_t)at * 2, f);
            at += f;
        }
        return y;
    }
    std::string readText(const std::string &path)
    {
        std::ifstream in(path, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }

    void test_a_key_sounds_and_the_same_keys_give_the_same_samples()
    {
        PulsarEngine a, b;
        const auto ya = play(a, 0.5, 1.5), yb = play(b, 0.5, 1.5, {57, 60, 64}, 100); // cut differently: the same sound
        size_t differ = 0;
        for (size_t i = 0; i < ya.size(); ++i) differ += ya[i] != yb[i];
        std::printf("    held: %.4f rms; a second after the release: %.6f; %zu samples differ between two block sizes\n", rms(ya, 4800, 14400), rms(ya, 67000, 4000), differ);
        assert(rms(ya, 4800, 14400) > 0.01 && rms(ya, 67000, 4000) < 1e-4 && differ == 0);
        assert(a.level() > 0.0 && a.voices() == 0);
        pass("a key sounds, its release ends it, and the same keys give the same samples however the time is cut (P-ENG-1)");
    }

    void test_a_value_is_the_registrys_and_a_change_is_heard()
    {
        PulsarEngine e;
        const int cut = e.type().paramIndex("filter.cutoff");
        assert(cut >= 0 && e.value(cut) == 20000.0);
        assert(e.set(cut, 1e9) && e.value(cut) == 20000.0);     // clamped as the registry says
        assert(e.set(cut, 200.0) && e.value("filter.cutoff") == 200.0);
        assert(!e.set(-1, 1.0) && !e.set(e.paramCount(), 1.0) && !e.set("no.such", 1.0));
        PulsarEngine open;
        const auto dark = play(e, 0.5, 0.5), bright = play(open, 0.5, 0.5);
        // a low-pass at 200 Hz under a chord from 220 Hz up: most of the sound is gone
        std::printf("    cutoff 200 Hz: %.4f rms; open: %.4f\n", rms(dark, 4800, 14400), rms(bright, 4800, 14400));
        assert(rms(dark, 4800, 14400) < 0.6 * rms(bright, 4800, 14400));
        pass("a value is the registry's — clamped, read back, refused for a name it does not have — and a change is heard (P-ENG-2)");
    }

    void test_the_beat_is_the_engines_tempo()
    {
        // the pump, a quarter note long, all the way down: the level dips just after each beat — at 120 bpm every
        // 24000 samples, at 60 every 48000
        for (double bpm : {120.0, 60.0})
        {
            PulsarEngine e(bpm);
            e.set("pump.on", 1); e.set("pump.depth", 1); e.set("pump.rate", 2); e.set("amp.sustain", 1); e.set("voice.drift", 0);
            const auto y = play(e, 3.0, 3.0, {57});
            const size_t beat = (size_t)(PulsarEngine::kRate * 60.0 / bpm);
            const double ducked = rms(y, 2 * beat + 200, 1200), open = rms(y, 2 * beat - 3000, 1200);
            std::printf("    %.0f bpm: %.4f rms just after beat 3, %.4f just before it\n", bpm, ducked, open);
            assert(ducked < 0.4 * open);
            if (bpm == 60.0) assert(rms(y, 24000 + 200, 1200) > 2.0 * ducked); // … and NOT at 120's beat
        }
        PulsarEngine e;
        e.setTempo(1000.0);
        assert(e.tempo() == 240.0);
        pass("the LFO and the pump follow the engine's tempo: the pump ducks on its beat at 120 and at 60 (P-ENG-3)");
    }

    void test_every_shipped_preset_loads_sounds_and_does_not_clip()
    {
        int n = 0;
        for (const auto &f : std::filesystem::directory_iterator(PULSAR_PRESETS_DIR))
        {
            if (f.path().extension() != ".slpreset") continue;
            PulsarEngine e(150.0);
            std::string name, err;
            const bool ok = e.loadPreset(readText(f.path().string()), name, err);
            if (!ok) std::printf("    %s: %s\n", f.path().filename().string().c_str(), err.c_str());
            assert(ok && name == f.path().stem().string());
            const auto y = play(e, 1.0, 2.0, {45, 57, 60, 64});
            double peak = 0;
            bool finite = true;
            for (float x : y) { finite &= std::isfinite(x); peak = std::max(peak, (double)std::fabs(x)); }
            std::printf("    %-22s peak %6.2f dBFS, %.4f rms held\n", name.c_str(), 20.0 * std::log10(std::max(1e-9, peak)), rms(y, 2400, 40000));
            assert(finite && rms(y, 2400, 40000) > 0.003 && peak < 0.999); // heard, and four keys at once never reach full scale
            // what it reads back as is what it loads as
            PulsarEngine again(150.0);
            std::string n2, e2;
            assert(again.loadPreset(e.presetText(name), n2, e2) && n2 == name);
            for (int i = 0; i < e.paramCount(); ++i) assert(again.value(i) == e.value(i));
            ++n;
        }
        assert(n >= 30);
        pass("every shipped preset loads by the registry's names, is heard, does not clip with four keys down, and reads back as itself (P-ENG-4)");
    }

    void test_a_preset_it_does_not_understand_is_refused_by_name()
    {
        PulsarEngine e;
        std::string name, err;
        e.set("filter.cutoff", 900.0);
        assert(!e.loadPreset("arstro-preset = 1\ntype = pulsar\nfilter.cutoff = 300.0\nfilter.cutof = 3\n", name, err));
        assert(err.find("filter.cutof") != std::string::npos && e.value("filter.cutoff") == 900.0); // nothing changed
        assert(!e.loadPreset("arstro-preset = 1\ntype = pulsar\nosc1.wave = sawtooth\n", name, err) && err.find("sawtooth") != std::string::npos);
        assert(!e.loadPreset("arstro-preset = 1\ntype = reverb\nmix = 0.5\n", name, err) && err.find("reverb") != std::string::npos);
        assert(!e.loadPreset("filter.cutoff = 300.0\n", name, err) && err.find("arstro-preset") != std::string::npos);
        // an analog synth's preset IS a Pulsar preset: its parameters are Pulsar's first; what it does not name is the default
        e.set("reverb.on", 1);
        assert(e.loadPreset("arstro-preset = 1\ntype = analog\nname = Old\nosc1.unison = 7\nfilter.cutoff = 1234.5\n", name, err));
        assert(name == "Old" && e.value("osc1.unison") == 7.0 && e.value("filter.cutoff") == 1234.5 && e.value("reverb.on") == 0.0);
        pass("a preset with a name or a value Pulsar does not have is refused naming it, and nothing changes; an analog synth's preset loads (P-ENG-4)");
    }
}

int main()
{
    test_a_key_sounds_and_the_same_keys_give_the_same_samples();
    test_a_value_is_the_registrys_and_a_change_is_heard();
    test_the_beat_is_the_engines_tempo();
    test_every_shipped_preset_loads_sounds_and_does_not_clip();
    test_a_preset_it_does_not_understand_is_refused_by_name();
    std::printf("\n%d passed, 0 failed\n", gPassed);
    return 0;
}
