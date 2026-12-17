/*
 *  Grand by arstro — a grand piano computed from its physics (REQ-grand-1…15; README.md ## Math, (G1)–(G16)).
 *
 *  A key is a felt hammer thrown at one, two or three stiff strings; the strings end on a bridge glued to a wooden
 *  board, and what is heard is the board. Every stage is the equation of that part, in SI units:
 *
 *    hammer   a mass and a felt that stiffens as it is squeezed, F = K·ξ^p with its hysteresis, solved IMPLICITLY
 *             against the string 4 or 8 times a sample while they touch (G5–G7) — so the treble's hard felt is as
 *             stable as the bass's, and a harder blow is brighter because the contact is shorter, not because of a filter
 *    strings  the modes of a stiff string, f_n = n·f0·√(1 + B·n²), each a decaying phasor (G1–G3). A partial of a
 *             two- or three-string note is the EIGENMODES of its strings coupled through the bridge (G8): one that
 *             pushes the bridge together and dies fast (the prompt sound), others that cancel on it and sing on (the
 *             aftersound) — the two-stage decay and the slow beating of a real unison, neither of them dialled in
 *    bridge   the board's own mobility at each partial's frequency sets that partial's decay and pulls its pitch (G9),
 *             so no two partials of a note fade alike — as measured on a real instrument
 *    board    a few hundred bending modes with the density and the loss of a real soundboard, driven where the note's
 *             bridge sits, heard at two points (G10–G12): the body, the knock of the attack, the stereo picture
 *    the rest dampers, the sustain pedal and the strings that answer it, una corda, the stretch of a tuner (G13–G16)
 *
 *  Nothing is sampled and nothing is a recording: the numbers are a concert grand's scale and felt from the literature,
 *  with the decay and inharmonicity laws fitted to measurements of a real grand (docs/calibration.md).
 *
 *  Allocates in its constructor only. One instance is one piano; render and play it from one thread.
 */
#pragma once
#include "base/Sample.h"
#include <array>
#include <complex>
#include <cstdint>
#include <vector>

namespace arstro
{
    class Grand
    {
    public:
        static constexpr int kVoices = 32;        // keys sounding at once (a key struck again reuses its strings)
        static constexpr int kMaxModes = 384;     // phasors of one voice: partials × unison components + contact-only
        static constexpr int kMaxPartials = 160;  // audible partials of one note
        static constexpr int kBuses = 8;          // points along the bridges where notes drive the board
        static constexpr int kLowKey = 21, kHighKey = 108, kKeys = 88;
        static constexpr int kSympPartials = 8;   // partials of each undamped string that answer the bridge

        struct Params
        {
            double volumeDb = 0.0;
            double tuneHz = 440.0;      // A4
            double dynamics = 1.0;      // the velocity curve's steepness
            // hammer
            double hardness = 1.0;      // × the felt's stiffness K
            double hammerMass = 1.0;    // × the hammer's mass
            double felt = 1.0;          // × the felt's hysteresis
            double strike = 1.0;        // × the striking point's distance from the agraffe
            double knock = 1.0;         // the action's knock into the board
            // strings
            double unison = 1.0;        // × the unison strings' mistuning (cents, as tuned: about 0.6)
            double stretch = 1.0;       // × the tuner's stretch
            double stiffness = 1.0;     // × the inharmonicity B
            double sustain = 1.0;       // × the strings' own decay time
            double damping = 1.0;       // × the strings' high-frequency loss
            double bloom = 1.0;         // × the hammer's unevenness and the second polarisation: the aftersound's level
            // board
            double impedance = 1.0;     // × the board's impedance at the bridge (higher: longer, quieter prompt sound)
            double ring = 1.0;          // × the board's own decay time
            double resonance = 1.0;     // the undamped strings' answer
            double width = 1.0;         // stereo: 0 mono … 1 the two listening points
            // pedals
            double pedal = 0.0;         // sustain: 0 up … 1 down (half-pedalling between)
            double soft = 0.0;          // una corda
            double damperTime = 1.0;    // × the time a damper takes to stop its strings
            // microphones (G12c): where on the board each listens — `along` from the keys to the tail, `across` from
            // the bass side to the treble, both 0 … 1 — and how far above it they hang, m
            double micHeight = 0.0;
            double micLeftAlong = 0.55, micLeftAcross = 0.30;
            double micRightAlong = 0.45, micRightAcross = 0.70;
        };

        /** What one key is made of (G4): its strings and its hammer, SI. */
        struct Key
        {
            double f0;        // Hz, as tuned (stretch in)
            double cents;     // the tuner's stretch from equal temperament
            double B;         // inharmonicity
            int strings;      // 1, 2 or 3
            double length;    // m, speaking length
            double tension;   // N, of one string
            double mu;        // kg/m, of one string
            double z0;        // kg/s, of one string: √(T·μ)
            double strike;    // x0 / L
            double hammerMass; // kg
            double K, p;      // the felt: F = K·ξ^p
            double feltTau;   // s, its hysteresis time
            double b1, b2, b3; // the strings' own loss: α = b1 + b2·f + b3·ω²
            bool damper;      // the top keys have none
            double busPos;    // where its bridge point is, 0 … kBuses−1
        };

        Grand();

        void setParams(const Params &p);
        const Params &params() const { return mParams; }
        Key key(int midiNote) const;

        void noteOn(int midiNote, int velocity);
        void noteOff(int midiNote);
        void allNotesOff();     // every key up; the pedal stays
        void reset();           // silent now, every state cleared — allocates nothing
        int activeVoices() const;

        /** ADDS `frames` into `out[0…channels)` (left, right; one channel takes their mean). Allocates nothing. */
        void process(Sample *const *out, int channels, int frames);

        // ── what a test measures ──
        /** The last blow: the felt's peak force (N), how long it touched (s), the hammer's speed (m/s). */
        double lastPeakForce() const { return mLastPeakForce; }
        double lastContactTime() const { return mLastContact; }
        double lastHammerSpeed() const { return mLastSpeed; }
        /** Hammer speed for a MIDI velocity (G5). */
        double hammerSpeed(int velocity) const;
        /** The board's mobility (m/s per N) at `key`'s bridge point at `hz` (G9). */
        std::complex<double> mobility(int midiNote, double hz) const;
        int boardModes() const;
        /** Partial `n`'s unison components for a key as tuned now: complex frequency offsets λ (rad/s; Im = decay rate)
         *  and complex weights (G8). Returns how many. */
        int unisonModes(int midiNote, int n, std::complex<double> *lambda, std::complex<double> *weight) const;

        // ── what a face draws (REQ-grand-14): as of the end of the last process() ──
        int lastKey() const { return mLastKey; }          // the key struck last, 0 before the first
        long strikes() const { return mStrikes; }         // how many blows so far
        double boardLevel() const { return mBoardEnv; }   // the two listening points' peak, summed, linear
        /** One bit a key, bit 0 = A0: `low` keys 21…64, `high` 65…108 — exact in a double (44 bits). */
        void soundingKeys(double &low, double &high) const { low = mSoundLow; high = mSoundHigh; }   // struck and ringing
        void answeringKeys(double &low, double &high) const { low = mAnswerLow; high = mAnswerHigh; } // (G15) in sympathy

    private:
        struct Voice
        {
            int key = -1;
            bool keyDown = false, sounding = false, contact = false;
            int n = 0, nAudio = 0;           // phasors in all, and those heard (the rest live only during contact)
            int os = 4;                      // sub-steps a sample while the hammer touches
            double zr[kMaxModes], zi[kMaxModes];       // the phasors: z ≈ q̇ + iωq of each mode
            double rr[kMaxModes], ri[kMaxModes];       // one sample's rotation e^{(−α+iω)/fs}
            double sr[kMaxModes], si[kMaxModes];       // one sub-step's
            double gr[kMaxModes], gi[kMaxModes];       // what a sub-step's force adds
            double rd[kMaxModes];                      // its share of the string's displacement under the hammer
            double og[kMaxModes];                      // its share of the force on the bridge
            double cStr = 0.0;               // the string's give under the hammer within one sub-step, m/N
            // hammer
            double eta = 0.0, vel = 0.0, mass = 0.01, K = 1e9, p = 2.5, tau = 0.0, uPrev = 0.0;
            double peakForce = 0.0;
            int contactSamples = 0, apartSteps = 0;
            // damper and level
            double damp = 0.0;               // 0 lifted … 1 on the strings
            double damperRate = 0.0, damperSlew = 0.0;
            double env = 0.0;
            int tick = 0;
            long age = 0;
            int bus = 0;
            double busW = 0.0;
            double knockGain = 0.0;
            double thump = 0.0, thumpPhase = 0.0, thumpStep = 0.0;
        };

        void buildTables();
        void buildBoardRates();
        void buildSympathetic();
        void buildMics(bool snap);
        Key keyNominal(int midiNote) const;
        void setupVoice(Voice &v, int midiNote);
        void strike(Voice &v, int velocity);
        double tickVoice(Voice &v, double &knock);
        void contactStep(Voice &v, double &forceSum);
        double damperHold() const; // 0: the pedal holds every damper up … 1: dampers free to fall

        Params mParams;
        double mFs = 48000.0;
        double mGain = 1.0;
        std::array<Voice, kVoices> mVoices;
        long mClock = 0;

        // the board (G10–G12)
        int mBoardN = 0;
        std::vector<double> mBf, mBalpha, mBmass;      // its modes: Hz, Np/s, kg
        std::vector<double> mBzr, mBzi, mBrr, mBri, mBin, mBgain, mBoutL, mBoutR, mBoutM;
        std::vector<double> mBkx, mBky, mBth, mBps, mBrho; // each mode's shape (G11) and what it sends out (G12)
        std::vector<double> mMicL, mMicR;              // where the microphones are going (G12c); mBoutL/R ease there
        int mMicMove = 0;
        std::vector<double> mBphi;                     // [bus][mode], then the knock's row
        std::vector<std::complex<double>> mY;          // [key][partial]: the mobility at its bridge point (G9)
        double mYc = 1e-3;                             // its mean
        double mBoardEnv = 0.0;
        int mBoardQuiet = 0;
        bool mBoardLive = false;

        // the keyboard as tuned
        std::array<double, kKeys> mCents{};            // the stretch (G16)
        std::array<double, kKeys> mVoicing{};          // each key's level evened against its neighbours (G12b)

        // the undamped strings' answer (G15)
        struct Symp
        {
            double zr[kSympPartials], zi[kSympPartials], rr[kSympPartials], ri[kSympPartials], in[kSympPartials], og[kSympPartials];
            int n = 0, bus = 0;
            double busW = 0.0, damp = 1.0, rate = 0.0, energy = 0.0;
            bool live = false, voiced = false;
        };
        std::array<Symp, kKeys> mSymp;
        std::array<bool, kKeys> mKeyDown{};
        bool mSympLive = false;
        int mSympTick = 0;

        double mLastPeakForce = 0.0, mLastContact = 0.0, mLastSpeed = 0.0;
        int mLastKey = 0;
        long mStrikes = 0;
        double mSoundLow = 0.0, mSoundHigh = 0.0, mAnswerLow = 0.0, mAnswerHigh = 0.0;
        double mBus[kBuses + 1]{};
        double mPrevForce = 0.0; // the bridge's force a sample ago: what the undamped strings answer
    };
}
