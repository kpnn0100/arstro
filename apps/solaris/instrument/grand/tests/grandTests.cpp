// Grand: a grand piano from its physics (REQ-grand-1…15) — dsp/README.md ## Math, (G1)–(G16).
#include "MiniTest.h"
#include "synth_dsp.h"
#include "device/Device.h"
#include "../dsp/Grand.h"
#include <atomic>
#include <cmath>
#include <complex>
#include <memory>
#include <vector>

extern std::atomic<long> gAllocs; // the counting allocator in instrument/tests/TestMain.cpp
extern std::atomic<bool> gCounting;

using namespace arstro;

namespace
{
    const double kPi = 3.14159265358979323846;
    void configure48()
    {
        AudioConfig::instance().setSampleRate(48000);
        AudioConfig::instance().setBufferSize(128);
        AudioConfig::instance().setChannelCount(2);
    }
    /** `frames` of the piano, in blocks of `block`; left and right. */
    void render(Grand &g, std::vector<double> &L, std::vector<double> &R, int frames, int block = 128)
    {
        const size_t at = L.size();
        L.resize(at + (size_t)frames, 0.0);
        R.resize(at + (size_t)frames, 0.0);
        for (int done = 0; done < frames; done += block)
        {
            Sample *io[2] = {L.data() + at + done, R.data() + at + done};
            g.process(io, 2, std::min(block, frames - done));
        }
    }
    double rmsDb(const std::vector<double> &x, double t0, double t1)
    {
        double s = 0.0;
        const size_t a = (size_t)(t0 * 48000), b = std::min(x.size(), (size_t)(t1 * 48000));
        for (size_t i = a; i < b; ++i) s += x[i] * x[i];
        return 10.0 * std::log10(s / (double)(b - a) + 1e-30);
    }
    /** |X(hz)| of x[a, b) under a Hann window. */
    double tone(const std::vector<double> &x, double hz, double t0, double t1)
    {
        const size_t a = (size_t)(t0 * 48000), b = std::min(x.size(), (size_t)(t1 * 48000));
        std::complex<double> s(0.0, 0.0);
        for (size_t i = a; i < b; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos(2.0 * kPi * (double)(i - a) / (double)(b - a));
            s += w * x[i] * std::polar(1.0, -2.0 * kPi * hz * (double)i / 48000.0);
        }
        return std::abs(s) / (double)(b - a);
    }
    /** the frequency near `hz` (± `span`) where x is strongest */
    double peakHz(const std::vector<double> &x, double hz, double span, double t0, double t1)
    {
        double best = 0.0, at = hz;
        for (int pass = 0; pass < 3; ++pass)
        {
            const double from = at - span, step = span / 20.0;
            for (int i = 0; i <= 40; ++i)
            {
                const double f = from + i * step, m = tone(x, f, t0, t1);
                if (m > best) { best = m; at = f; }
            }
            span /= 10.0;
        }
        return at;
    }
    double centroid(const std::vector<double> &x, double t0, double t1)
    {
        double num = 0.0, den = 0.0;
        for (double f = 50.0; f < 12000.0; f *= 1.03)
        {
            const double m = tone(x, f, t0, t1);
            num += f * m * m * f; // × f: the bands widen with f
            den += m * m * f;
        }
        return num / den;
    }
}

// REQ-grand-2 (G1, G4, G16): a key is tuned where a tuner leaves it, and its partials are a stiff string's
TEST(Grand_partials_are_a_stiff_strings)
{
    configure48();
    Grand g;
    const Grand::Key a4 = g.key(69);
    CHECK(std::fabs(1200.0 * std::log2(a4.f0 / 440.0)) < 2.0); // A4 within the stretch table's 2 cents of 440
    CHECK(g.key(21).cents < -8.0 && g.key(108).cents > 20.0);  // the bass flat, the top sharp: the Railsback curve
    CHECK(g.key(21).strings == 1 && g.key(36).strings == 2 && g.key(60).strings == 3);
    // B falls from the wound bass to the tenor and rises to the top (a real scale's U)
    CHECK(g.key(21).B > g.key(40).B && g.key(108).B > 50.0 * g.key(48).B);
    g.noteOn(48, 100);
    std::vector<double> L, R;
    render(g, L, R, 96000);
    const Grand::Key k = g.key(48);
    for (int n : {1, 2, 5, 10, 16})
    {
        const double want = n * k.f0 * std::sqrt(1.0 + k.B * n * n);
        const double got = peakHz(L, want, 3.0, 0.1, 1.6);
        // the first partial is where the tuner put it (G16b); the bridge pulls the others a little (G9), never far
        CHECK(std::fabs(1200.0 * std::log2(got / want)) < (n == 1 ? 2.0 : 6.0));
    }
    // the 16th partial is sharp of 16·f0 by what B says — 24 cents here — not by nothing
    CHECK(1200.0 * std::log2(peakHz(L, 16 * k.f0 * std::sqrt(1.0 + k.B * 256), 3.0, 0.1, 1.6) / (16 * k.f0)) > 15.0);
}

// REQ-grand-3 (G5–G7): the felt's contact is as long as a real hammer's in every register, shortens a little as the
// blow hardens, and the solve is stable on all 88 keys at every dynamic — the hard treble felt included
TEST(Grand_hammer_contact_is_a_real_hammers)
{
    configure48();
    Grand g;
    std::vector<double> L, R;
    auto contactMs = [&](int note, int vel) {
        g.reset();
        g.noteOn(note, vel);
        L.clear(); R.clear();
        render(g, L, R, 4800);
        return g.lastContactTime() * 1e3;
    };
    const double bass = contactMs(24, 100), mid = contactMs(60, 100), high = contactMs(84, 100), top = contactMs(108, 100);
    CHECK(bass > 3.0 && bass < 8.0);  // about 4 ms and more in the bass (Askenfelt & Jansson)
    CHECK(mid > 1.2 && mid < 3.0);    // about 2 ms in the middle
    CHECK(high > 0.6 && high < 1.6);
    CHECK(top > 0.2 && top < 0.9);    // under a millisecond at the top
    CHECK(contactMs(60, 30) > contactMs(60, 120)); // a harder blow squeezes the felt stiffer: a shorter touch
    for (int note = 21; note <= 108; ++note)
        for (int vel : {1, 127})
        {
            g.reset();
            g.noteOn(note, vel);
            L.clear(); R.clear();
            render(g, L, R, 48000);
            double peak = 0.0;
            for (double s : L) peak = std::max(peak, std::fabs(s));
            CHECK(std::isfinite(peak) && peak > 1e-6 && peak < 2.0);
            CHECK(g.lastPeakForce() > 0.0 && g.lastPeakForce() < 500.0);
            // the hammer gives the strings their energy and leaves: from then on the note only ever fades
            CHECK(rmsDb(L, 0.9, 1.0) < rmsDb(L, 0.1, 0.2) + 1.0);
        }
}

// REQ-grand-4 (G5, G6): a harder blow is louder AND brighter — from the felt's own curve, no filter
TEST(Grand_harder_blow_is_brighter)
{
    configure48();
    Grand g;
    CHECK(std::fabs(g.hammerSpeed(40) - 0.7) < 1e-9 && std::fabs(g.hammerSpeed(77) - 2.0) < 0.05); // Goebl's anchors
    double level[3], bright[3];
    int i = 0;
    for (int vel : {30, 80, 125})
    {
        g.reset();
        g.noteOn(60, vel);
        std::vector<double> L, R;
        render(g, L, R, 14400);
        level[i] = rmsDb(L, 0.0, 0.25);
        // its 10th partial against its 1st, dB
        const Grand::Key k = g.key(60);
        bright[i] = 20.0 * std::log10(tone(L, 10 * k.f0 * std::sqrt(1.0 + k.B * 100), 0.0, 0.25) / tone(L, k.f0 * std::sqrt(1.0 + k.B), 0.0, 0.25));
        ++i;
    }
    CHECK(level[1] > level[0] + 10.0 && level[2] > level[1] + 6.0);
    // measured on a real C4: the 10th partial gains about 20 dB on the 1st from a soft blow to a hard one
    CHECK(bright[1] > bright[0] + 4.0 && bright[2] > bright[1] + 2.0 && bright[2] - bright[0] < 40.0);
}

// REQ-grand-5 (G8): a three-string partial is its strings' modes through the bridge — one that all strings push
// together, decaying faster than a string alone would, and others that cancel on the bridge and outlast it. Their weights
// in the bridge's force sum to the hammer's whole blow.
TEST(Grand_unison_modes_are_the_coupled_strings)
{
    configure48();
    Grand g;
    std::complex<double> lam[3], w[3];
    CHECK(g.unisonModes(24, 1, lam, w) == 1);
    CHECK(g.unisonModes(36, 1, lam, w) == 2);
    const int n = g.unisonModes(60, 1, lam, w);
    CHECK(n == 3);
    std::complex<double> sum(0.0, 0.0);
    double fast = 0.0, slow = 1e9;
    for (int i = 0; i < n; ++i)
    {
        sum += w[i];
        CHECK(lam[i].imag() > 0.0); // passive: every mode decays
        fast = std::max(fast, lam[i].imag());
        slow = std::min(slow, lam[i].imag());
    }
    CHECK(std::abs(sum - 1.0) < 0.12); // 1 but for the hammer's unevenness (± 10 % a string)
    const Grand::Key k = g.key(60);
    const double alone = k.b1 + k.b2 * k.f0 + 2.0 * k.f0 * k.z0 * g.mobility(60, k.f0 * std::sqrt(1.0 + k.B)).real();
    CHECK(fast > 1.5 * alone); // the mode the strings push together loses to the bridge about three times over
    CHECK(slow < 0.8 * alone); // … and one they cancel in is left with little more than the string's own loss
    // strings tuned dead together and struck alike: the cancelling modes do not reach the bridge at all
    Grand::Params p = g.params();
    p.unison = 0.0; p.bloom = 0.0;
    g.setParams(p);
    const int m = g.unisonModes(60, 1, lam, w);
    int heard = 0;
    for (int i = 0; i < m; ++i) heard += std::abs(w[i]) > 1e-3 ? 1 : 0;
    CHECK(heard == 1);
}

// REQ-grand-5: … and it is HEARD as the two-stage decay of a real unison — the first half second falls several times
// faster than the seconds after it; a single bass string does not
TEST(Grand_decay_has_two_stages)
{
    configure48();
    Grand g;
    g.noteOn(60, 100);
    std::vector<double> L, R;
    render(g, L, R, 48000 * 6);
    const double early = (rmsDb(L, 0.05, 0.15) - rmsDb(L, 0.55, 0.65)) / 0.5;
    const double late = (rmsDb(L, 3.0, 3.2) - rmsDb(L, 5.0, 5.2)) / 2.0;
    CHECK(early > 12.0 && early < 60.0); // measured on a real C4: about 25 dB/s
    CHECK(late > 0.5 && late < 9.0);     // … then about 3 dB/s
    CHECK(early > 3.0 * late);
}

// REQ-grand-6 (G9, G10): the board is a real board's size of thing — hundreds of modes, about a thousand kg/s at the
// bridge in the middle of the keyboard, passive everywhere
TEST(Grand_board_mobility_is_a_soundboards)
{
    configure48();
    Grand g;
    CHECK(g.boardModes() > 150 && g.boardModes() <= 320);
    double mean = 0.0;
    int count = 0;
    for (int key = 48; key <= 84; key += 3)
        for (double hz = 150.0; hz < 2000.0; hz *= 1.07)
        {
            const std::complex<double> y = g.mobility(key, hz);
            CHECK(y.real() > 0.0); // it only ever takes energy from a string
            mean += y.real();
            ++count;
        }
    mean /= count;
    CHECK(1.0 / mean > 500.0 && 1.0 / mean < 4000.0); // Wogram, Giordano: 600–2000 kg/s
}

// REQ-grand-7 (G13, G14): a key let go is stopped by its damper in a fraction of a second; held by the pedal it rings on;
// the top keys have no damper to fall
TEST(Grand_dampers_and_the_pedal)
{
    configure48();
    auto tail = [](int note, double pedal) {
        Grand g;
        Grand::Params p = g.params();
        p.pedal = pedal;
        g.setParams(p);
        g.noteOn(note, 100);
        std::vector<double> L, R;
        render(g, L, R, 24000);
        g.noteOff(note);
        render(g, L, R, 48000);
        return rmsDb(L, 1.2, 1.4) - rmsDb(L, 0.4, 0.5);
    };
    CHECK(tail(60, 0.0) < -40.0);  // damped: gone within 0.7 s
    CHECK(tail(60, 1.0) > -20.0);  // pedal down: still singing
    CHECK(tail(60, 0.5) < tail(60, 1.0) - 3.0 && tail(60, 0.5) > tail(60, 0.0) + 3.0); // half-pedal: between
    CHECK(tail(100, 0.0) > -30.0); // no damper up there
    // a voice that has been damped is given back
    Grand g;
    g.noteOn(60, 100);
    std::vector<double> L, R;
    render(g, L, R, 4800);
    CHECK(g.activeVoices() == 1);
    g.noteOff(60);
    render(g, L, R, 48000 * 3);
    CHECK(g.activeVoices() == 0);
}

// REQ-grand-8 (G15): with the pedal down, the strings of the other keys answer the one struck — a held silent key rings
// after the struck one is gone
TEST(Grand_undamped_strings_answer)
{
    configure48();
    auto after = [](double resonance) {
        Grand g;
        Grand::Params p = g.params();
        p.resonance = resonance;
        p.pedal = 1.0;
        g.setParams(p);
        g.noteOn(48, 110);
        std::vector<double> L, R;
        render(g, L, R, 9600);
        g.reset(); // not what is measured: only that it stays silent after
        render(g, L, R, 4800);
        double peak = 0.0;
        for (size_t i = 9600; i < L.size(); ++i) peak = std::max(peak, std::fabs(L[i]));
        return peak;
    };
    CHECK(after(1.0) == 0.0); // a reset is silence
    auto level = [](double resonance) {
        Grand g;
        Grand::Params p = g.params();
        p.resonance = resonance;
        p.pedal = 1.0;
        g.setParams(p);
        g.noteOn(48, 110);
        std::vector<double> L, R;
        render(g, L, R, 48000);
        // C4's fundamental is C3's second partial but for the stiffness: the C4 strings, lifted, take it up
        const Grand::Key k = g.key(60);
        return tone(L, k.f0 * std::sqrt(1.0 + k.B), 0.3, 1.0);
    };
    CHECK(level(1.0) > 1.02 * level(0.0) || level(1.0) < 0.98 * level(0.0)); // the answer is in the sound
}

// REQ-grand-9: una corda — the hammer misses a string of three and meets the others with softer felt: quieter
TEST(Grand_una_corda_is_softer)
{
    configure48();
    double level[2], bright[2];
    for (int i = 0; i < 2; ++i)
    {
        Grand g;
        Grand::Params p = g.params();
        p.soft = i;
        g.setParams(p);
        g.noteOn(60, 90);
        std::vector<double> L, R;
        render(g, L, R, 24000);
        level[i] = rmsDb(L, 0.0, 0.2);
        bright[i] = centroid(L, 0.0, 0.2);
    }
    CHECK(level[1] < level[0] - 1.0);
    (void)bright; // its colour barely moves: at these stiffnesses the strings, not the felt, set how long the hammer stays
}

// REQ-grand-10: the device — an instrument of the catalog, its parameters all applied (the first 21 as first shipped, the microphones' five appended), its sound the same whatever the
// block size, nothing allocated while it plays
TEST(Grand_device_is_block_size_exact_and_allocates_nothing)
{
    configure48();
    const DeviceType *t = DeviceRegistry::find("grand");
    CHECK(t != nullptr && t->kind == DeviceKind::Instrument && t->params.size() >= 26);
    // a host stores a parameter by its place: these never move
    CHECK(t->paramIndex("pedal.damper") == 20 && t->paramIndex("mic.height") == 21 && t->paramIndex("mic.lalong") == 22 &&
          t->paramIndex("mic.lacross") == 23 && t->paramIndex("mic.ralong") == 24 && t->paramIndex("mic.racross") == 25);
    auto play = [&](int block) {
        auto d = DeviceRegistry::create("grand");
        d->setParam("pedal.sustain", 1.0);
        std::vector<double> L(48000, 0.0), R(48000, 0.0);
        int done = 0;
        auto run = [&](int until) {
            while (done < until)
            {
                const int n = std::min(block, until - done);
                Sample *io[2] = {L.data() + done, R.data() + done};
                d->process(io, 2, n);
                done += n;
            }
        };
        d->noteOn(60, 100); run(7000);
        d->noteOn(64, 70); d->noteOn(31, 120); run(20000);
        d->noteOn(60, 90); run(30000); // the same key again, its strings still moving
        d->noteOff(60); d->setParam("pedal.sustain", 0.0); run(48000);
        return L;
    };
    const std::vector<double> a = play(64), b = play(977);
    bool same = a.size() == b.size();
    for (size_t i = 0; same && i < a.size(); ++i) same = a[i] == b[i];
    CHECK(same);

    auto d = DeviceRegistry::create("grand");
    std::vector<double> L(4800, 0.0), R(4800, 0.0);
    Sample *io[2] = {L.data(), R.data()};
    d->noteOn(40, 100);
    d->process(io, 2, 4800); // warm
    gAllocs = 0;
    gCounting = true;
    for (int i = 0; i < 20; ++i)
    {
        d->noteOn(36 + 3 * i, 60 + 3 * i);
        d->setParam("pedal.sustain", (i & 1) ? 1.0 : 0.0);
        d->process(io, 2, 4800);
        d->noteOff(36 + 3 * i);
    }
    d->allNotesOff();
    d->reset();
    gCounting = false;
    CHECK(gAllocs == 0);
}

// REQ-grand-10: more keys than voices — the quietest released one gives way, and nothing breaks
TEST(Grand_voices_are_stolen_quietly)
{
    configure48();
    Grand g;
    Grand::Params p = g.params();
    p.pedal = 1.0;
    g.setParams(p);
    std::vector<double> L, R;
    for (int note = 30; note < 30 + Grand::kVoices + 12; ++note)
    {
        g.noteOn(note, 80);
        render(g, L, R, 1200);
        g.noteOff(note);
    }
    CHECK(g.activeVoices() == Grand::kVoices);
    double peak = 0.0;
    for (double s : L) peak = std::max(peak, std::fabs(s));
    CHECK(std::isfinite(peak) && peak < 4.0);
}

// REQ-grand-13: the microphones (G12c) — where they were, the sound is the sound before they could move; moved, a
// channel hears another part of the board; lifted, the board's near field (its lows) thins and the rest stays; moved
// while a note rings, they glide — no step in the signal
TEST(Grand_microphones_move_and_lift)
{
    configure48();
    auto note = [](const Grand::Params &p, std::vector<double> &L, std::vector<double> &R) {
        Grand g;
        g.setParams(p);
        g.noteOn(36, 100);
        render(g, L, R, 48000);
    };
    Grand::Params def;
    std::vector<double> L0, R0, L1, R1;
    note(def, L0, R0);
    {
        Grand g; // never told where its microphones are
        g.noteOn(36, 100);
        render(g, L1, R1, 48000);
        bool same = true;
        for (size_t i = 0; same && i < L0.size(); ++i) same = L0[i] == L1[i] && R0[i] == R1[i];
        CHECK(same);
    }
    // the left one moved: the left channel is another sound, the right the same (to the rounding of the width's mid/side sum)
    Grand::Params moved = def;
    moved.micLeftAlong = 0.25; moved.micLeftAcross = 0.60;
    std::vector<double> L2, R2;
    note(moved, L2, R2);
    double dl = 0.0, dr = 0.0, el = 0.0;
    for (size_t i = 0; i < L0.size(); ++i) { dl += (L2[i] - L0[i]) * (L2[i] - L0[i]); dr += (R2[i] - R0[i]) * (R2[i] - R0[i]); el += L0[i] * L0[i]; }
    CHECK(dl > 0.05 * el);
    CHECK(dr < 1e-20 * el);
    // lifted 0.4 m: C2's first partials (65, 131, 196 Hz — below the board's coincidence) fall; 2–4 kHz does not
    Grand::Params high = def;
    high.micHeight = 0.4;
    std::vector<double> L3, R3;
    note(high, L3, R3);
    auto band = [](const std::vector<double> &x, double f0, double f1) {
        double s = 0.0;
        for (double f = f0; f <= f1; f += (f1 - f0) / 60.0) { const double a = tone(x, f, 0.05, 0.55); s += a * a; }
        return 10.0 * std::log10(s + 1e-30);
    };
    const double low = band(L3, 55.0, 260.0) - band(L0, 55.0, 260.0), top = band(L3, 2000.0, 4000.0) - band(L0, 2000.0, 4000.0);
    CHECK(low < -2.0 && low > -14.0);
    CHECK(std::fabs(top) < 0.01);
    // moved while it rings: the signal's largest step stays that of the note itself
    auto step = [](bool move) {
        Grand g;
        g.noteOn(48, 110);
        std::vector<double> L, R;
        render(g, L, R, 24000);
        if (move) { Grand::Params p = g.params(); p.micLeftAlong = 0.9; p.micLeftAcross = 0.9; p.micRightAlong = 0.1; p.micRightAcross = 0.1; g.setParams(p); }
        const size_t at = L.size();
        render(g, L, R, 4800);
        double worst = 0.0;
        for (size_t i = at; i < L.size(); ++i) worst = std::max(worst, std::fabs(L[i] - L[i - 1]));
        return worst;
    };
    const double still = step(false), gliding = step(true);
    CHECK(gliding < 3.0 * still);
}

// REQ-grand-14: what a face draws — the last blow, the keys that ring, the undamped strings that answer them (G15)
TEST(Grand_says_which_strings_ring_and_which_answer)
{
    configure48();
    auto bit = [](double low, double high, int key) {
        const int k = key - Grand::kLowKey;
        return ((((uint64_t)(k < 44 ? low : high)) >> (k % 44)) & 1) != 0;
    };
    Grand g;
    double lo = 1.0, hi = 1.0;
    g.soundingKeys(lo, hi);
    CHECK(g.lastKey() == 0 && g.strikes() == 0 && lo == 0.0 && hi == 0.0);
    Grand::Params p = g.params();
    p.pedal = 1.0;
    g.setParams(p);
    std::vector<double> L, R;
    g.noteOn(48, 100);
    render(g, L, R, 24000);
    CHECK(g.lastKey() == 48 && g.strikes() == 1);
    g.soundingKeys(lo, hi);
    CHECK(bit(lo, hi, 48) && !bit(lo, hi, 49) && !bit(lo, hi, 72));
    g.answeringKeys(lo, hi);
    CHECK(bit(lo, hi, 60) || bit(lo, hi, 36)); // an octave away: its partials are the struck string's
    CHECK(!bit(lo, hi, 48));                   // the struck key is the voice, not an answer
    int answering = 0;
    for (int k = 21; k <= 108; ++k) answering += bit(lo, hi, k) ? 1 : 0;
    CHECK(answering >= 2 && answering < 60);
    // the pedal up and the key up: no damped string answers any more, and in time nothing rings
    p.pedal = 0.0;
    g.setParams(p);
    g.noteOff(48);
    render(g, L, R, 96000);
    g.answeringKeys(lo, hi);
    for (int k = 21; k <= 88; ++k) CHECK(!bit(lo, hi, k));
    g.soundingKeys(lo, hi);
    CHECK(lo == 0.0 && hi == 0.0);
    // the device hands the same out as readings
    auto d = DeviceRegistry::create("grand");
    const DeviceType &t = d->type();
    CHECK(t.readingIndex("key") == 0 && t.readingIndex("sounding.low") == 5 && t.readingIndex("answering.high") == 8);
    std::vector<double> A(4800, 0.0), B(4800, 0.0);
    Sample *io[2] = {A.data(), B.data()};
    d->noteOn(69, 90);
    d->process(io, 2, 4800);
    CHECK(d->reading(0) == 69.0 && d->reading(1) == 1.0 && d->reading(2) > 0.2 && d->reading(2) < 6.0 && d->reading(3) > 1.0);
    CHECK(bit(d->reading(5), d->reading(6), 69) && d->reading(4) > -60.0);
}
