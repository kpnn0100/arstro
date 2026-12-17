// Grand by arstro — README.md ## Math, (G1)–(G16). Every constant here is named there with where it comes from.
#include "Grand.h"
#include "base/AudioConfig.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace arstro
{
    namespace
    {
        using cplx = std::complex<double>;
        const double kPi = 3.14159265358979323846;
        const double kTwoPi = 2.0 * kPi;

        // a number in [0, 1) that belongs to (a, b) — the same piano every time it is built
        double hash01(uint32_t a, uint32_t b)
        {
            uint32_t x = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu;
            x ^= x >> 15; x *= 0x2C1B3C6Du; x ^= x >> 12; x *= 0x297A2D39u; x ^= x >> 15;
            return (double)(x >> 8) / 16777216.0;
        }
        double clamp01(double x) { return x < 0.0 ? 0.0 : (x > 1.0 ? 1.0 : x); }
        double lerpTable(const double (*t)[2], int n, double x)
        {
            if (x <= t[0][0]) return t[0][1];
            for (int i = 1; i < n; ++i)
                if (x <= t[i][0]) return t[i - 1][1] + (t[i][1] - t[i - 1][1]) * (x - t[i - 1][0]) / (t[i][0] - t[i - 1][0]);
            return t[n - 1][1];
        }

        // (G10) the board: its mass, how dense its modes are, how lossy
        const double kBoardMass = 20.0;      // kg: board, ribs and bridges — with the density below, |Z| ≈ 1000 kg/s at C4
        const double kBoardDensity0 = 0.09;  // modes per Hz at the bottom
        const double kBoardDensityHz = 900.0;
        const double kBoardLoss = 0.02;      // loss factor η (Ege & Boutillon: 1–3 %)
        const double kBoardFirstHz = 48.0;
        const double kBoardTopHz = 12000.0;
        const int kBoardMax = 320;
        const double kMeanMobility = 8.0e-4; // m/s per N, mid keyboard (G15)

        // (G16) the tuner's stretch, cents from equal temperament — measured on a real grand (docs/calibration.md)
        const double kStretch[][2] = {{21, -13.0}, {24, -15.0}, {36, -7.0}, {48, -5.0}, {60, -1.0}, {72, 2.0}, {84, 5.0}, {96, 21.0}, {108, 34.0}};
        // (G4) the hammers of a concert grand (Chabassier, Chaigne & Joly 2013), grams
        const double kHammerGrams[][2] = {{21, 12.6}, {27, 12.0}, {36, 10.2}, {53, 9.0}, {73, 7.9}, {91, 6.77}, {108, 5.7}};

        const double kBoardSpan = 1.4;      // m: the board's width, what the modes' shapes are counted across (G12c)
        const double kSoundSpeed = 343.0;   // m/s, in air
        const int kMicGlideTicks = 96;      // a moved microphone arrives in 96 × 16 samples (32 ms at 48 kHz)
        const double kMicGlide = 0.08;      // of the way, each of those steps
        const double kAnswerShown = 0.03;   // an undamped string is shown answering above 3 % of the strongest's energy
        const double kOutputGain = 6.0;     // board velocity sum → full scale (README ## Level)
        const double kSilence = 2.0e-5;      // N on the bridge: below it a voice is over (about −110 dB under a forte)
    }

    // ───────────────────────────────────────── the instrument's tables ─────────────────────────────────────────

    Grand::Grand()
    {
        mFs = AudioConfig::instance().sampleRate();
        if (!(mFs > 8000.0)) mFs = 48000.0;
        for (int k = 0; k < kKeys; ++k) mCents[(size_t)k] = lerpTable(kStretch, 9, (double)(k + kLowKey));
        buildTables();
        buildBoardRates();
        buildSympathetic();
        mGain = kOutputGain;
        reset();
    }

    void Grand::buildTables()
    {
        // (G10) the modes: spaced as a real board's are — on average 1/n(f) apart, Rayleigh-distributed
        mBf.clear(); mBalpha.clear(); mBmass.clear();
        double f = kBoardFirstHz;
        uint32_t i = 0;
        while (f < kBoardTopHz && (int)mBf.size() < kBoardMax)
        {
            mBf.push_back(f);
            const double eta = kBoardLoss * (0.7 + 0.6 * hash01(i, 11)) * (1.0 + f / 8000.0);
            mBalpha.push_back(kPi * f * eta);
            mBmass.push_back(kBoardMass / 4.0);
            const double n = kBoardDensity0 / std::pow(1.0 + f / kBoardDensityHz, 0.9);
            double s = std::sqrt(-4.0 / kPi * std::log(1.0 - 0.999 * hash01(i, 12)));
            s = std::min(2.5, std::max(0.3, s));
            f += s / n;
            ++i;
        }
        const int M = (int)mBf.size();
        // (G11) their shapes where the bridges and the two listening points are: bending waves, k ∝ √f
        const double bu[kBuses] = {0.25, 0.42, 0.18, 0.32, 0.47, 0.62, 0.76, 0.90};
        const double bv[kBuses] = {0.72, 0.80, 0.42, 0.40, 0.36, 0.31, 0.26, 0.20};
        mBphi.assign((size_t)(kBuses + 1) * (size_t)M, 0.0);
        mBoutL.assign((size_t)M, 0.0); mBoutR.assign((size_t)M, 0.0); mBoutM.assign((size_t)M, 0.0);
        mBkx.assign((size_t)M, 0.0); mBky.assign((size_t)M, 0.0); mBth.assign((size_t)M, 0.0); mBps.assign((size_t)M, 0.0);
        mBrho.assign((size_t)M, 0.0);
        for (int m = 0; m < M; ++m)
        {
            const double k = kPi * 1.2 * std::sqrt(mBf[(size_t)m] / kBoardFirstHz);
            const double a = 0.25 + 1.07 * hash01((uint32_t)m, 21);
            const double kx = k * std::cos(a), ky = k * std::sin(a);
            const double th = kPi * hash01((uint32_t)m, 22), ps = kPi * hash01((uint32_t)m, 23);
            auto shape = [&](double u, double v) { return std::sin(kx * u + th) * std::sin(ky * v + ps); };
            for (int p = 0; p < kBuses; ++p) mBphi[(size_t)p * (size_t)M + (size_t)m] = shape(bu[p], bv[p]);
            // the knock comes in at the keybed's edge and shakes the low modes most
            mBphi[(size_t)kBuses * (size_t)M + (size_t)m] = shape(0.5, 0.06) / (1.0 + mBf[(size_t)m] / 1500.0);
            // (G12) what a mode's velocity sends to a listening point: ∝ its acceleration (× f), weak under the board's
            // first modes, falling again where the ribs break the board into strips
            const double fm = mBf[(size_t)m];
            const double rho = (fm / 400.0) / (1.0 + (90.0 / fm) * (90.0 / fm)) / std::pow(1.0 + (fm / 3000.0) * (fm / 3000.0), 2.5);
            mBoutL[(size_t)m] = rho * shape(0.30, 0.55);
            mBoutR[(size_t)m] = rho * shape(0.70, 0.45);
            mBoutM[(size_t)m] = 0.5 * (mBoutL[(size_t)m] + mBoutR[(size_t)m]);
            mBkx[(size_t)m] = kx; mBky[(size_t)m] = ky; mBth[(size_t)m] = th; mBps[(size_t)m] = ps; mBrho[(size_t)m] = rho;
        }
        mMicL = mBoutL; mMicR = mBoutR; mMicMove = 0; // the microphones where the piano was voiced (G12b, below)
        // (G9) the mobility every partial of every key meets at its bridge point
        mY.assign((size_t)kKeys * (size_t)kMaxPartials, cplx(0.0, 0.0));
        for (int k = 0; k < kKeys; ++k)
        {
            const Key key = keyNominal(k + kLowKey);
            for (int n = 1; n <= kMaxPartials; ++n)
            {
                const double hz = key.f0 * n * std::sqrt(1.0 + key.B * n * n);
                if (hz > 20000.0) break;
                mY[(size_t)k * (size_t)kMaxPartials + (size_t)(n - 1)] = mobility(k + kLowKey, hz);
            }
        }
        mYc = kMeanMobility;
        // (G12b) voicing: a board answers some notes more than their neighbours. A technician evens a piano out key by
        // key; here each key's level through the board (its first three partials) is pulled three quarters of the way
        // to the trend of the keys around it.
        double level[kKeys];
        for (int k = 0; k < kKeys; ++k)
        {
            const Key key = keyNominal(k + kLowKey);
            const int b = std::min(kBuses - 2, (int)key.busPos);
            const double w = key.busPos - b;
            const double weights[3] = {1.0, 0.5, 0.3};
            double sum = 0.0;
            for (int n = 1; n <= 3; ++n)
            {
                const double om = kTwoPi * key.f0 * n * std::sqrt(1.0 + key.B * n * n);
                cplx l(0.0, 0.0), r(0.0, 0.0);
                for (int m = 0; m < M; ++m)
                {
                    const double phi = mBphi[(size_t)b * (size_t)M + (size_t)m] * (1.0 - w) + mBphi[(size_t)(b + 1) * (size_t)M + (size_t)m] * w;
                    const double wm = kTwoPi * mBf[(size_t)m];
                    const cplx vel = phi * cplx(0.0, om) / (mBmass[(size_t)m] * cplx(wm * wm - om * om, 2.0 * mBalpha[(size_t)m] * om));
                    l += mBoutL[(size_t)m] * vel;
                    r += mBoutR[(size_t)m] * vel;
                }
                sum += weights[n - 1] * (std::norm(l) + std::norm(r));
            }
            level[k] = 10.0 * std::log10(sum + 1e-30);
        }
        for (int k = 0; k < kKeys; ++k)
        {
            double mean = 0.0;
            int count = 0;
            for (int j = std::max(0, k - 6); j <= std::min(kKeys - 1, k + 6); ++j) { mean += level[j]; ++count; }
            const double db = std::min(10.0, std::max(-10.0, -0.75 * (level[k] - mean / count)));
            mVoicing[(size_t)k] = std::pow(10.0, db / 20.0);
        }
    }

    int Grand::boardModes() const { return (int)mBf.size(); }

    std::complex<double> Grand::mobility(int midiNote, double hz) const
    {
        // (G9) Y(ω) = Σ φ² · iω / (M · (ω_m² − ω² + 2i·α_m·ω))
        const int M = (int)mBf.size();
        const Key key = keyNominal(midiNote);
        const int b = std::min(kBuses - 2, (int)key.busPos);
        const double w = key.busPos - b;
        const double om = kTwoPi * hz;
        cplx y(0.0, 0.0);
        for (int m = 0; m < M; ++m)
        {
            const double phi = mBphi[(size_t)b * (size_t)M + (size_t)m] * (1.0 - w) + mBphi[(size_t)(b + 1) * (size_t)M + (size_t)m] * w;
            const double wm = kTwoPi * mBf[(size_t)m];
            y += phi * phi * cplx(0.0, om) / (mBmass[(size_t)m] * cplx(wm * wm - om * om, 2.0 * mBalpha[(size_t)m] * om));
        }
        return y;
    }

    void Grand::buildBoardRates()
    {
        const int M = (int)mBf.size();
        mBoardN = 0;
        mBrr.assign((size_t)M, 0.0); mBri.assign((size_t)M, 0.0); mBgain.assign((size_t)M, 0.0);
        mBzr.resize((size_t)M, 0.0); mBzi.resize((size_t)M, 0.0); mBin.assign((size_t)M, 0.0);
        for (int m = 0; m < M; ++m)
        {
            if (mBf[(size_t)m] > 0.45 * mFs) break;
            const double a = mBalpha[(size_t)m] / std::max(0.05, mParams.ring);
            const double e = std::exp(-a / mFs), w = kTwoPi * mBf[(size_t)m] / mFs;
            mBrr[(size_t)m] = e * std::cos(w);
            mBri[(size_t)m] = e * std::sin(w);
            mBgain[(size_t)m] = 1.0 / (mFs * mBmass[(size_t)m] * std::max(0.05, mParams.impedance));
            mBoardN = m + 1;
        }
    }

    // ───────────────────────────────────────── a key (G4) ─────────────────────────────────────────

    Grand::Key Grand::keyNominal(int midiNote) const
    {
        const int kk = std::min(kHighKey, std::max(kLowKey, midiNote));
        Key k;
        k.cents = mCents[(size_t)(kk - kLowKey)] * mParams.stretch;
        k.f0 = mParams.tuneHz * std::pow(2.0, (midiNote - 69) / 12.0 + k.cents / 1200.0);
        k.B = (8.3e-4 * std::exp(0.0888 * (kk - 72)) + 2.0e-4 * std::exp(-0.087 * (kk - 21))) * mParams.stiffness;
        k.strings = kk <= 28 ? 1 : (kk <= 40 ? 2 : 3);
        const double lt = 0.052 * std::pow(1.88, (108 - kk) / 12.0);
        k.length = lt / std::cbrt(1.0 + (lt / 2.0) * (lt / 2.0) * (lt / 2.0));
        k.tension = 700.0 + 600.0 * clamp01((47.0 - kk) / 26.0);
        const double fn = 440.0 * std::pow(2.0, (kk - 69) / 12.0); // the string is what it is, however it is tuned
        k.mu = k.tension / (4.0 * k.length * k.length * fn * fn);
        k.z0 = std::sqrt(k.tension * k.mu);
        const double beta = (kk <= 60 ? 0.125 : 0.125 - 0.055 * (kk - 60) / 48.0) * mParams.strike;
        k.strike = std::min(0.4, std::max(0.02, beta));
        k.hammerMass = 1e-3 * lerpTable(kHammerGrams, 7, (double)kk) * mParams.hammerMass;
        k.p = 3.0 + 0.7 * clamp01((kk - 36) / 55.0);
        // the felt's stiffness is given where it works — its force at a compression of 0.5 mm — so p can change alone
        const double fRef = 4.0e8 * std::exp(0.0993 * (kk - 27)) * std::pow(5e-4, 2.3 + 0.7 * clamp01((kk - 36) / 55.0)); // N at 0.5 mm
        k.K = fRef / std::pow(5e-4, k.p) * mParams.hardness * (1.0 - 0.7 * clamp01(mParams.soft));
        const double n = kk - 20;
        k.feltTau = 1e-6 * std::min(300.0, std::max(20.0, 248.0 + 1.83 * n - 0.055 * n * n)) * mParams.felt;
        k.b1 = 0.08 * std::pow(2.0, (kk - 21) / 21.0) / std::max(0.05, mParams.sustain);
        k.b2 = 0.15e-3 * mParams.damping;
        k.b3 = 1.0e-9 * std::pow(2.0, -1.0 * std::max(0, kk - 60) / 12.0) * mParams.damping;
        k.damper = kk <= 88;
        k.busPos = kk <= 46 ? (kk - 21) / 25.0 : 2.0 + 5.0 * (kk - 47) / 61.0;
        return k;
    }

    Grand::Key Grand::key(int midiNote) const { return keyNominal(midiNote); }

    double Grand::hammerSpeed(int velocity) const
    {
        // (G5) Goebl's measurements of a computer-monitored grand: MIDI 40 ≈ 0.7 m/s, 77 ≈ 2 m/s, the ceiling near 7
        const double v = 0.7 * std::exp(0.0285 * mParams.dynamics * (velocity - 40));
        return std::min(7.5, std::max(0.1, v));
    }

    // (G8) partial n of a note of S strings: the eigenmodes of diag(d_j) + ξ·1·1ᵀ, d_j each string's own mistuning and
    // loss, ξ = i·2·f0·Z0·Y the bridge they share. Returns the modes' complex offsets λ and their weights in the force on
    // the bridge when the hammer strikes the strings with the shares e_j.
    int Grand::unisonModes(int midiNote, int n, cplx *lambda, cplx *weight) const
    {
        const Key k = keyNominal(midiNote);
        const int kk = std::min(kHighKey, std::max(kLowKey, midiNote));
        const int S = k.strings;
        const double om = kTwoPi * k.f0 * n * std::sqrt(1.0 + k.B * n * n);
        const double aInt = k.b1 + k.b2 * om / kTwoPi + k.b3 * om * om;
        const cplx Y = (n <= kMaxPartials ? mY[(size_t)(kk - kLowKey) * (size_t)kMaxPartials + (size_t)(n - 1)] : cplx(mYc, 0.0)) / std::max(0.05, mParams.impedance);
        const cplx xi = cplx(0.0, 2.0 * k.f0 * k.z0) * Y;
        cplx d[3];
        double e[3], mean = 0.0, esum = 0.0;
        double cents[3];
        for (int j = 0; j < S; ++j) { cents[j] = 0.6 * mParams.unison * (2.0 * hash01((uint32_t)kk, 100u + (uint32_t)j) - 1.0); mean += cents[j] / S; }
        for (int j = 0; j < S; ++j)
        {
            d[j] = cplx(om * (std::pow(2.0, (cents[j] - mean) / 1200.0) - 1.0), aInt * (1.0 + 0.2 * (hash01((uint32_t)kk, 110u + (uint32_t)j) - 0.5)));
            e[j] = 1.0 + 0.10 * mParams.bloom * (2.0 * hash01((uint32_t)kk, 120u + (uint32_t)j) - 1.0);
        }
        if (S >= 2) e[0] *= 1.0 - clamp01(mParams.soft); // una corda: the hammer misses a string
        for (int j = 0; j < S; ++j) esum += e[j];
        if (S == 1)
        {
            lambda[0] = d[0] + xi;
            weight[0] = cplx(e[0], 0.0);
            return 1;
        }
        // the roots of Π(d_j − λ) + ξ·Σ_j Π_{l≠j}(d_l − λ), by Durand–Kerner
        auto poly = [&](cplx x) {
            cplx prod(1.0, 0.0), sum(0.0, 0.0);
            for (int j = 0; j < S; ++j)
            {
                cplx others(1.0, 0.0);
                for (int l = 0; l < S; ++l)
                    if (l != j) others *= d[l] - x;
                sum += others;
                prod *= d[j] - x;
            }
            return (prod + xi * sum) * ((S & 1) ? -1.0 : 1.0); // monic
        };
        cplx r[3];
        for (int j = 0; j < S; ++j) r[j] = d[j] + xi * (j == 0 ? (double)S : 0.0) + cplx(1e-4 * (j + 1), 1e-4 * (j + 1) * (j + 1));
        for (int it = 0; it < 40; ++it)
        {
            double move = 0.0;
            for (int j = 0; j < S; ++j)
            {
                cplx den(1.0, 0.0);
                for (int l = 0; l < S; ++l)
                    if (l != j) den *= r[j] - r[l];
                if (std::abs(den) < 1e-30) den = cplx(1e-30, 0.0);
                const cplx step = poly(r[j]) / den;
                r[j] -= step;
                move = std::max(move, std::abs(step));
            }
            if (move < 1e-12) break;
        }
        for (int m = 0; m < S; ++m)
        {
            cplx s1(0.0, 0.0), se(0.0, 0.0), s2(0.0, 0.0);
            for (int j = 0; j < S; ++j)
            {
                cplx den = r[m] - d[j];
                if (std::abs(den) < 1e-9) den = cplx(1e-9, 0.0);
                const cplx v = 1.0 / den;
                s1 += v; se += v * e[j]; s2 += v * v;
            }
            if (std::abs(s2) < 1e-30) s2 = cplx(1e-30, 0.0);
            lambda[m] = cplx(r[m].real(), std::max(0.25 * aInt, r[m].imag())); // a passive string cannot grow
            weight[m] = s1 * se / s2 / (double)S;
        }
        (void)esum;
        return S;
    }

    // ───────────────────────────────────────── a voice ─────────────────────────────────────────

    void Grand::setupVoice(Voice &v, int midiNote)
    {
        const Key k = keyNominal(midiNote);
        const int kk = std::min(kHighKey, std::max(kLowKey, midiNote));
        const int S = k.strings;
        v.os = kk < 84 ? 4 : 8;
        const double h = 1.0 / mFs, hs = h / v.os;
        const double modalMass = S * k.mu * k.length / 2.0; // (G2) of the strings the hammer strikes, as one
        const double topAudio = std::min(0.45 * mFs, 16000.0), topContact = 0.45 * mFs * v.os;
        const double width = 0.006 + 0.004 * clamp01((60.0 - kk) / 39.0); // the felt's footprint on the string, m
        int count = 0, nSplit = 0;
        v.cStr = 0.0;
        const double voicing = mVoicing[(size_t)(kk - kLowKey)];
        // how many partials split into their unison's modes: those the ear follows one by one
        for (int n = 1; n <= 24; ++n)
            if (k.f0 * n * std::sqrt(1.0 + k.B * n * n) < 4000.0) nSplit = n;
        auto add = [&](int n, double om, cplx lam, cplx w, bool heard) {
            if (count >= kMaxModes) return;
            const double wn = om + lam.real(), a = lam.imag();
            const double x = n * kPi * width / (2.0 * k.length);
            const double sn = std::sin(n * kPi * k.strike) * (x > 1e-6 ? std::sin(x) / x : 1.0);
            const cplx g = w * hs * std::exp(cplx(-a, wn) * (hs / 2.0)) * (sn / modalMass);
            const int i = count++;
            v.rr[i] = heard ? std::exp(-a * h) * std::cos(wn * h) : 0.0;
            v.ri[i] = heard ? std::exp(-a * h) * std::sin(wn * h) : 0.0;
            v.sr[i] = std::exp(-a * hs) * std::cos(wn * hs);
            v.si[i] = std::exp(-a * hs) * std::sin(wn * hs);
            v.gr[i] = g.real(); v.gi[i] = g.imag();
            v.rd[i] = sn / wn;
            v.og[i] = heard ? voicing * S * k.tension * n * kPi / (k.length * wn) * ((n & 1) ? -1.0 : 1.0) : 0.0;
            v.cStr += v.rd[i] * g.imag();
        };
        // (G16b) a tuner tunes what SOUNDS: the pull of the bridge on the note's first partial is tuned out
        double tuned = 1.0;
        {
            const cplx Y = mY[(size_t)(kk - kLowKey) * (size_t)kMaxPartials] / std::max(0.05, mParams.impedance);
            const double om1 = kTwoPi * k.f0 * std::sqrt(1.0 + k.B);
            tuned = 1.0 - std::min(0.01, std::max(-0.01, S * (cplx(0.0, 2.0 * k.f0 * k.z0) * Y).real() / om1));
        }
        int n = 1;
        for (; n <= kMaxPartials; ++n)
        {
            const double om = tuned * kTwoPi * k.f0 * n * std::sqrt(1.0 + k.B * n * n);
            if (om > kTwoPi * topAudio) break;
            const double aInt = k.b1 + k.b2 * om / kTwoPi + k.b3 * om * om;
            if (n <= nSplit)
            {
                cplx lam[3], w[3];
                const int m = unisonModes(midiNote, n, lam, w);
                for (int j = 0; j < m; ++j) add(n, om, lam[j], w[j], true);
                // (G8b) the other polarisation: struck a little, barely held by the bridge, a shade off in pitch
                const double pol = 0.10 * mParams.bloom;
                if (pol > 0.0)
                {
                    const double off = kTwoPi * (0.12 + 0.3 * hash01((uint32_t)kk, 200u + (uint32_t)n)) * (hash01((uint32_t)kk, 300u + (uint32_t)n) < 0.5 ? -1.0 : 1.0);
                    add(n, om, cplx(off, aInt), std::polar(pol, kTwoPi * hash01((uint32_t)kk, 400u + (uint32_t)n)), true);
                }
            }
            else
            {
                // above: the strings' mistuning is wider than the bridge's pull — each rings alone at its own rate
                const cplx Y = mY[(size_t)(kk - kLowKey) * (size_t)kMaxPartials + (size_t)(n - 1)] / std::max(0.05, mParams.impedance);
                const cplx xi = cplx(0.0, 2.0 * k.f0 * k.z0) * Y;
                add(n, om, cplx(xi.real(), aInt + std::max(0.0, xi.imag())), cplx(S >= 2 ? 1.0 - clamp01(mParams.soft) / S : 1.0, 0.0), true);
            }
        }
        v.nAudio = count;
        // the modes only the hammer feels: too high to hear, but they are the string's give while the felt is on it
        for (; n <= 600 && count < kMaxModes; ++n)
        {
            const double om = kTwoPi * k.f0 * n * std::sqrt(1.0 + k.B * n * n);
            if (om > kTwoPi * topContact) break;
            add(n, om, cplx(0.0, k.b1 + k.b2 * om / kTwoPi + k.b3 * om * om), cplx(1.0, 0.0), false);
        }
        v.n = count;
        v.mass = k.hammerMass; v.K = k.K; v.p = k.p; v.tau = k.feltTau;
        v.bus = std::min(kBuses - 2, (int)k.busPos);
        v.busW = k.busPos - v.bus;
        // (G13) a damper stops its strings in a few tenths of a second, the bass more slowly
        const double t60 = (0.30 - 0.22 * clamp01((kk - 21) / 67.0)) * mParams.damperTime;
        v.damperRate = k.damper ? 6.9078 / std::max(0.01, t60) : 0.0;
        v.damperSlew = 16.0 / (0.03 * mFs); // 30 ms for the felt to settle on the strings
    }

    void Grand::strike(Voice &v, int velocity)
    {
        if (!v.sounding)
        {
            std::memset(v.zr, 0, sizeof v.zr);
            std::memset(v.zi, 0, sizeof v.zi);
            v.env = 0.0; v.tick = 0; v.damp = 0.0;
        }
        else
            for (int i = v.nAudio; i < kMaxModes; ++i) v.zr[i] = v.zi[i] = 0.0;
        double y = 0.0;
        for (int i = 0; i < v.nAudio; ++i) y += v.rd[i] * v.zi[i];
        v.eta = y; // the felt just touching the string as it moves now
        v.vel = hammerSpeed(velocity);
        v.uPrev = 0.0; v.peakForce = 0.0; v.contactSamples = 0; v.apartSteps = 0;
        v.contact = true; v.sounding = true; v.keyDown = true;
        v.damp = 0.0;
        v.age = mClock;
        v.knockGain = 0.05 * mParams.knock;
        // the key reaching its bed: a soft thud a few ms long, as hard as the blow
        v.thump = 1.5 * mParams.knock * std::pow(v.vel, 1.3);
        v.thumpPhase = 0.0;
        v.thumpStep = 1.0 / (0.004 * mFs);
        mLastSpeed = v.vel;
    }

    // (G6, G7) one sub-step of the hammer on the string: rotate the modes, then find the felt's force IMPLICITLY — the
    // one F that agrees with the compression it itself causes
    void Grand::contactStep(Voice &v, double &forceSum)
    {
        const double hs = 1.0 / (mFs * v.os);
        double y = 0.0;
        const int n = v.n;
        for (int i = 0; i < n; ++i)
        {
            const double a = v.sr[i] * v.zr[i] - v.si[i] * v.zi[i];
            const double b = v.sr[i] * v.zi[i] + v.si[i] * v.zr[i];
            v.zr[i] = a; v.zi[i] = b;
            y += v.rd[i] * b;
        }
        const double xiFree = v.eta + v.vel * hs - y;
        const double c = hs * hs / v.mass + v.cStr;
        double F = 0.0, xi = xiFree;
        if (xiFree > 0.0)
        {
            const double k1 = v.K * (1.0 + v.tau / hs), k0 = v.K * v.tau / hs * v.uPrev;
            double lo = 0.0, hi = xiFree;
            xi = xiFree;
            for (int it = 0; it < 30; ++it)
            {
                const double u = std::pow(xi, v.p);
                double f = k1 * u - k0, df = k1 * v.p * (xi > 0.0 ? u / xi : 0.0);
                if (f < 0.0) { f = 0.0; df = 0.0; }
                const double phi = xi + c * f - xiFree;
                if (phi > 0.0) hi = xi; else lo = xi;
                if (std::fabs(phi) < 1e-13) break;
                double next = xi - phi / (1.0 + c * df);
                if (!(next > lo && next < hi)) next = 0.5 * (lo + hi);
                if (std::fabs(next - xi) < 1e-15) { xi = next; break; }
                xi = next;
            }
            const double u = std::pow(std::max(0.0, xi), v.p);
            F = std::max(0.0, k1 * u - k0);
            v.uPrev = u;
        }
        else
            v.uPrev = 0.0;
        v.vel -= F * hs / v.mass;
        v.eta += v.vel * hs;
        if (F > 0.0)
        {
            for (int i = 0; i < n; ++i) { v.zr[i] += v.gr[i] * F; v.zi[i] += v.gi[i] * F; }
            v.apartSteps = 0;
            if (F > v.peakForce) v.peakForce = F;
        }
        else
            ++v.apartSteps;
        forceSum += F;
    }

    double Grand::tickVoice(Voice &v, double &knock)
    {
        double out = 0.0;
        if (v.contact)
        {
            double fs = 0.0;
            for (int s = 0; s < v.os; ++s) contactStep(v, fs);
            knock += v.knockGain * fs / v.os;
            for (int i = 0; i < v.nAudio; ++i) out += v.og[i] * v.zi[i];
            ++v.contactSamples;
            const bool away = v.vel < 0.0 && v.apartSteps > (int)(0.0015 * mFs) * v.os;
            if (away || v.contactSamples > (int)(0.06 * mFs))
            {
                v.contact = false;
                mLastPeakForce = v.peakForce;
                mLastContact = (v.contactSamples - v.apartSteps / v.os) / mFs;
            }
        }
        else
        {
            const int n = v.nAudio;
            for (int i = 0; i < n; ++i)
            {
                const double a = v.rr[i] * v.zr[i] - v.ri[i] * v.zi[i];
                const double b = v.rr[i] * v.zi[i] + v.ri[i] * v.zr[i];
                v.zr[i] = a; v.zi[i] = b;
                out += v.og[i] * b;
            }
        }
        if (v.thump > 0.0)
        {
            knock += v.thump * std::sin(kPi * v.thumpPhase) * std::sin(kPi * v.thumpPhase);
            v.thumpPhase += v.thumpStep;
            if (v.thumpPhase >= 1.0) v.thump = 0.0;
        }
        const double mag = std::fabs(out);
        v.env = mag > v.env ? mag : v.env * 0.9997;
        if ((++v.tick & 15) == 0)
        {
            // (G13) the damper: on the strings when the key is up and the pedal lets it fall
            const double target = v.keyDown ? 0.0 : damperHold();
            if (v.damp < target) v.damp = std::min(target, v.damp + v.damperSlew);
            else if (v.damp > target) v.damp = std::max(target, v.damp - 4.0 * v.damperSlew);
            if (v.damp > 0.0 && v.damperRate > 0.0)
            {
                const double g = std::exp(-v.damperRate * v.damp * v.damp * v.damp * 16.0 / mFs); // half down, the felt only brushes
                for (int i = 0; i < v.nAudio; ++i) { v.zr[i] *= g; v.zi[i] *= g; }
            }
            // a partial that has died is dropped (its phasor would only crawl into denormals): the high ones go first
            if (!v.contact)
                while (v.nAudio > 1 && v.zr[v.nAudio - 1] * v.zr[v.nAudio - 1] + v.zi[v.nAudio - 1] * v.zi[v.nAudio - 1] < 1e-24)
                {
                    --v.nAudio;
                    v.zr[v.nAudio] = v.zi[v.nAudio] = 0.0;
                }
            if (!v.contact && v.env < kSilence)
            {
                v.sounding = false;
                v.thump = 0.0;
            }
        }
        return out;
    }

    // ───────────────────────────────────────── pedals, sympathetic strings ─────────────────────────────────────────

    double Grand::damperHold() const
    {
        // (G14) the pedal lifts every damper: fully on the strings under 0.3, clear of them over 0.7
        const double x = clamp01((0.7 - mParams.pedal) / 0.4);
        return x * x * (3.0 - 2.0 * x);
    }

    void Grand::buildSympathetic()
    {
        // (G15) the first partials of every string, as the bridge would drive them
        for (int k = 0; k < kKeys; ++k)
        {
            Symp &s = mSymp[(size_t)k];
            const Key key = keyNominal(k + kLowKey);
            s.n = 0;
            for (int n = 1; n <= kSympPartials; ++n)
            {
                const double q = std::sqrt(1.0 + key.B * n * n);
                const double om = kTwoPi * key.f0 * n * q;
                if (om > kTwoPi * std::min(5000.0, 0.45 * mFs)) break;
                const double yc = mYc / std::max(0.05, mParams.impedance);
                const double a = key.b1 + key.b2 * om / kTwoPi + key.b3 * om * om + key.strings * 2.0 * key.f0 * key.z0 * yc;
                s.rr[s.n] = std::exp(-a / mFs) * std::cos(om / mFs);
                s.ri[s.n] = std::exp(-a / mFs) * std::sin(om / mFs);
                s.in[s.n] = 4.0 * key.f0 * q * yc / mFs;
                s.og[s.n] = mParams.resonance * key.strings * key.tension * n * kPi / (key.length * om);
                ++s.n;
            }
            s.bus = std::min(kBuses - 2, (int)key.busPos);
            s.busW = key.busPos - s.bus;
            const double t60 = 0.30 - 0.22 * clamp01(k / 67.0);
            s.rate = k + kLowKey <= 88 ? 6.9078 / t60 : 0.0;
        }
    }

    // ───────────────────────────────────────── playing ─────────────────────────────────────────

    void Grand::setParams(const Params &p)
    {
        const Params old = mParams;
        mParams = p;
        mGain = kOutputGain * std::pow(10.0, p.volumeDb / 20.0);
        if (old.micHeight != p.micHeight || old.micLeftAlong != p.micLeftAlong || old.micLeftAcross != p.micLeftAcross ||
            old.micRightAlong != p.micRightAlong || old.micRightAcross != p.micRightAcross)
            buildMics(!mBoardLive); // silent: they are simply there; sounding: they glide (no click)
        if (old.ring != p.ring || old.impedance != p.impedance) buildBoardRates();
        if (old.tuneHz != p.tuneHz || old.stretch != p.stretch || old.stiffness != p.stiffness || old.sustain != p.sustain ||
            old.damping != p.damping || old.impedance != p.impedance || old.resonance != p.resonance)
            buildSympathetic();
    }

    /** (G12c) What each mode sends to each microphone: its shape under the microphone, and — lifted `h` off the
     *  board — what is left of its near field. A bending wave shorter than the sound it makes in air (k_b > k_a, below
     *  the board's coincidence) does not travel: its pressure falls as e^{−γh}, γ = √(k_b² − k_a²), but for the part a
     *  FINITE board radiates all the same, taken as σ = (k_a/k_b)². Above coincidence the wave leaves whole. */
    void Grand::buildMics(bool snap)
    {
        const int M = (int)mBf.size();
        const double h = std::min(0.5, std::max(0.0, mParams.micHeight));
        const double uL = clamp01(mParams.micLeftAcross), vL = clamp01(mParams.micLeftAlong);
        const double uR = clamp01(mParams.micRightAcross), vR = clamp01(mParams.micRightAlong);
        for (int m = 0; m < M; ++m)
        {
            const size_t i = (size_t)m;
            double lift = 1.0;
            if (h > 0.0)
            {
                const double kb = std::sqrt(mBkx[i] * mBkx[i] + mBky[i] * mBky[i]) / kBoardSpan;
                const double ka = kTwoPi * mBf[i] / kSoundSpeed;
                if (kb > ka)
                {
                    const double sigma = (ka / kb) * (ka / kb);
                    lift = sigma + (1.0 - sigma) * std::exp(-std::sqrt(kb * kb - ka * ka) * h);
                }
            }
            mMicL[i] = mBrho[i] * std::sin(mBkx[i] * uL + mBth[i]) * std::sin(mBky[i] * vL + mBps[i]) * lift;
            mMicR[i] = mBrho[i] * std::sin(mBkx[i] * uR + mBth[i]) * std::sin(mBky[i] * vR + mBps[i]) * lift;
        }
        if (snap)
        {
            mBoutL = mMicL; mBoutR = mMicR; mMicMove = 0;
            for (int m = 0; m < M; ++m) mBoutM[(size_t)m] = 0.5 * (mBoutL[(size_t)m] + mBoutR[(size_t)m]);
        }
        else
            mMicMove = kMicGlideTicks;
    }

    void Grand::noteOn(int midiNote, int velocity)
    {
        if (velocity <= 0) { noteOff(midiNote); return; }
        if (midiNote < 0 || midiNote > 127) return;
        Voice *pick = nullptr;
        for (auto &v : mVoices)
            if (v.sounding && v.key == midiNote) { pick = &v; break; } // the same strings, struck again as they move
        if (!pick)
            for (auto &v : mVoices)
                if (!v.sounding) { pick = &v; break; }
        if (!pick)
        {
            // every voice sounds: take the quietest whose key is up, else the quietest
            double best = 1e300;
            for (auto &v : mVoices)
                if (!v.keyDown && !v.contact && v.env < best) { best = v.env; pick = &v; }
            if (!pick)
                for (auto &v : mVoices)
                    if (v.env < best) { best = v.env; pick = &v; }
            pick->sounding = false;
        }
        if (pick->key != midiNote) pick->sounding = false;
        pick->key = midiNote;
        setupVoice(*pick, midiNote);
        strike(*pick, std::min(127, velocity));
        mLastKey = midiNote; ++mStrikes;
        const int kk = midiNote - kLowKey;
        if (kk >= 0 && kk < kKeys) { mKeyDown[(size_t)kk] = true; mSympLive = true; }
        mBoardLive = true;
    }

    void Grand::noteOff(int midiNote)
    {
        for (auto &v : mVoices)
            if (v.key == midiNote) v.keyDown = false;
        const int kk = midiNote - kLowKey;
        if (kk >= 0 && kk < kKeys) mKeyDown[(size_t)kk] = false;
    }

    void Grand::allNotesOff()
    {
        for (auto &v : mVoices) v.keyDown = false;
        mKeyDown.fill(false);
    }

    void Grand::reset()
    {
        for (auto &v : mVoices)
        {
            v.sounding = false; v.contact = false; v.keyDown = false; v.key = -1; v.env = 0.0; v.thump = 0.0;
            std::memset(v.zr, 0, sizeof v.zr);
            std::memset(v.zi, 0, sizeof v.zi);
        }
        std::fill(mBzr.begin(), mBzr.end(), 0.0);
        std::fill(mBzi.begin(), mBzi.end(), 0.0);
        for (auto &s : mSymp)
        {
            std::memset(s.zr, 0, sizeof s.zr);
            std::memset(s.zi, 0, sizeof s.zi);
            s.damp = 1.0; s.energy = 0.0; s.live = false; s.voiced = false;
        }
        mKeyDown.fill(false);
        mBoardEnv = 0.0; mBoardQuiet = 0; mBoardLive = false; mSympLive = false; mSympTick = 0;
        mClock = 0; mPrevForce = 0.0;
        mSoundLow = mSoundHigh = mAnswerLow = mAnswerHigh = 0.0;
        if (mMicMove > 0) { mBoutL = mMicL; mBoutR = mMicR; mMicMove = 0; }
    }

    int Grand::activeVoices() const
    {
        int n = 0;
        for (const auto &v : mVoices) n += v.sounding ? 1 : 0;
        return n;
    }

    void Grand::process(Sample *const *out, int channels, int frames)
    {
        if (channels <= 0 || !mBoardLive)
        {
            mClock += frames;
            mSoundLow = mSoundHigh = mAnswerLow = mAnswerHigh = 0.0;
            return;
        }
        const int M = mBoardN;
        const double width = clamp01(mParams.width);
        for (int f = 0; f < frames; ++f)
        {
            for (int b = 0; b <= kBuses; ++b) mBus[b] = 0.0;
            double total = 0.0, knock = 0.0;
            int sounding = 0;
            for (auto &v : mVoices)
            {
                if (!v.sounding) continue;
                ++sounding;
                const double s = tickVoice(v, knock);
                mBus[v.bus] += s * (1.0 - v.busW);
                mBus[v.bus + 1] += s * v.busW;
                total += s;
            }
            mBus[kBuses] = knock;

            // (G15) the strings no damper holds answer the bridge
            if (mSympLive)
            {
                const bool slow = (++mSympTick & 15) == 0;
                bool any = false;
                if (slow)
                    for (auto &v : mVoices)
                        if (v.key >= kLowKey && v.key <= kHighKey) mSymp[(size_t)(v.key - kLowKey)].voiced = v.sounding;
                for (int k = 0; k < kKeys; ++k)
                {
                    Symp &s = mSymp[(size_t)k];
                    if (slow)
                    {
                        // its damper: off the strings while its key is down, else as far down as the pedal lets it fall
                        const double target = (mKeyDown[(size_t)k] || k + kLowKey > 88) ? 0.0 : damperHold();
                        const bool open = target < 0.999;
                        s.damp += (target - s.damp) * 0.25;
                        if (s.damp > 1e-3 && s.rate > 0.0)
                        {
                            const double g = std::exp(-s.rate * s.damp * s.damp * s.damp * 16.0 / mFs);
                            for (int i = 0; i < s.n; ++i) { s.zr[i] *= g; s.zi[i] *= g; }
                        }
                        double e = 0.0;
                        for (int i = 0; i < s.n; ++i) e += s.zr[i] * s.zr[i] + s.zi[i] * s.zi[i];
                        s.energy = e;
                        s.live = !s.voiced && (open || e > 1e-16);
                        if (!s.live && e > 0.0)
                            for (int i = 0; i < s.n; ++i) s.zr[i] = s.zi[i] = 0.0;
                    }
                    if (!s.live) continue;
                    any = true;
                    const double drive = (1.0 - s.damp) * mPrevForce;
                    double o = 0.0;
                    for (int i = 0; i < s.n; ++i)
                    {
                        const double a = s.rr[i] * s.zr[i] - s.ri[i] * s.zi[i] + s.in[i] * drive;
                        const double b = s.rr[i] * s.zi[i] + s.ri[i] * s.zr[i];
                        s.zr[i] = a; s.zi[i] = b;
                        o += s.og[i] * b;
                    }
                    mBus[s.bus] += o * (1.0 - s.busW);
                    mBus[s.bus + 1] += o * s.busW;
                }
                if (slow && !any && sounding == 0) mSympLive = false;
            }
            mPrevForce = total;

            // (G12c) microphones being moved glide to where they are going, a step every 16 samples
            if (mMicMove > 0 && ((mClock + f) & 15) == 0)
            {
                const bool last = --mMicMove == 0;
                for (int m = 0; m < M; ++m)
                {
                    const size_t i = (size_t)m;
                    mBoutL[i] = last ? mMicL[i] : mBoutL[i] + (mMicL[i] - mBoutL[i]) * kMicGlide;
                    mBoutR[i] = last ? mMicR[i] : mBoutR[i] + (mMicR[i] - mBoutR[i]) * kMicGlide;
                }
            }

            // (G10–G12) the board
            double *in = mBin.data();
            for (int m = 0; m < M; ++m) in[m] = 1e-18; // never exactly at rest: no denormals in a mode that has died
            for (int b = 0; b <= kBuses; ++b)
            {
                const double x = mBus[b];
                if (x == 0.0) continue;
                const double *phi = &mBphi[(size_t)b * mBf.size()];
                for (int m = 0; m < M; ++m) in[m] += phi[m] * x;
            }
            double l = 0.0, r = 0.0;
            double *zr = mBzr.data(), *zi = mBzi.data();
            const double *rr = mBrr.data(), *ri = mBri.data(), *g = mBgain.data(), *oL = mBoutL.data(), *oR = mBoutR.data();
            for (int m = 0; m < M; ++m)
            {
                const double a = rr[m] * zr[m] - ri[m] * zi[m] + g[m] * in[m];
                const double b = rr[m] * zi[m] + ri[m] * zr[m];
                zr[m] = a; zi[m] = b;
                l += oL[m] * a;
                r += oR[m] * a;
            }
            const double mid = 0.5 * (l + r);
            l = (mid + width * (l - mid)) * mGain;
            r = (mid + width * (r - mid)) * mGain;
            if (channels >= 2) { out[0][f] += (Sample)l; out[1][f] += (Sample)r; }
            else out[0][f] += (Sample)(0.5 * (l + r));

            const double mag = std::fabs(l) + std::fabs(r);
            mBoardEnv = mag > mBoardEnv ? mag : mBoardEnv * 0.9995;
            if (sounding == 0 && !mSympLive && mBoardEnv < 1e-9)
            {
                if (++mBoardQuiet > 64)
                {
                    std::fill(mBzr.begin(), mBzr.end(), 0.0);
                    std::fill(mBzi.begin(), mBzi.end(), 0.0);
                    mBoardLive = false; mBoardQuiet = 0;
                    break;
                }
            }
            else
                mBoardQuiet = 0;
        }
        mClock += frames;

        // what a face draws: which keys ring, and which answer them (G15) — a bit a key
        uint64_t sound[2] = {0, 0}, answer[2] = {0, 0};
        for (const auto &v : mVoices)
            if (v.sounding && v.key >= kLowKey && v.key <= kHighKey) sound[(v.key - kLowKey) / 44] |= (uint64_t)1 << ((v.key - kLowKey) % 44);
        if (mSympLive)
        {
            double top = 0.0;
            for (const auto &s : mSymp)
                if (s.live && s.energy > top) top = s.energy;
            if (top > 1e-15)
                for (int k = 0; k < kKeys; ++k)
                    if (mSymp[(size_t)k].live && mSymp[(size_t)k].energy > kAnswerShown * top) answer[k / 44] |= (uint64_t)1 << (k % 44);
        }
        mSoundLow = (double)sound[0]; mSoundHigh = (double)sound[1];
        mAnswerLow = (double)answer[0]; mAnswerHigh = (double)answer[1];
    }
}
