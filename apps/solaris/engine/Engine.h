/*
 *  solaris_engine — Engine: renders a MixGraph, block after block (R-MIX, R-PLAY-1, R-RENDER-1).
 *
 *  Per strip, in index order (= processing order): sum what earlier strips routed and sent to it;
 *  add its audio regions (Interstellar's linear-amplitude fades) or play its instrument (the block
 *  split at every note event, so a note starts on its exact sample — R-DSP-5); run its rack; tap
 *  pre-fader sends; apply fader and balance pan (unity at centre — Interstellar's law, R-MIX-11);
 *  tap post-fader sends; add into its output. Then the master: its rack, its gain, its ports.
 *
 *  It hosts DSP; it implements none (R-DSP-1). Every device comes from `arstro::DeviceRegistry`.
 *
 *  **Deterministic** (R-RENDER-1): the same graph rendered from the same position gives the same
 *  samples however the caller chops the frames. Devices are WARMED with one engine block of
 *  silence when the engine is built, because the DSP library smooths every parameter write over a
 *  block: without the warm-up, the first block of every render would carry a ramp from each
 *  device's default to the project's value.
 *
 *  **Latency compensated** (R-MIX-17, plugin delay compensation). A device reports how late its
 *  output is (`Device::latency()` — the limiter's lookahead); a strip's rack adds its devices'. At
 *  build the engine walks the graph in processing order: every signal arriving at a strip's input
 *  (its own clips or notes, earlier strips' outputs, sends and keys), at the master and at the ports
 *  is DELAYED to the latest of them, so they all meet in time — a delay line per connection, sized
 *  at build, so rendering never allocates. A bypassed device still delays by its latency (the
 *  timing never jumps with a bypass); a key reaching a compressor behind a latent device in its own
 *  rack is delayed by that device too. What comes out — every port and the captured master — is
 *  `outputLatency()` samples behind the song: an offline render trims it, live playback subtracts it
 *  from the heard position. A strip's meters and stem are `stripLatency(i)` behind. The latencies are
 *  read once, at build, with the bindings at time zero applied: a latency an automation moves while
 *  the song plays is compensated at its starting value (a live `set` of it builds a new engine).
 */
#pragma once
#include "MixGraph.h"
#include <memory>
#include <string>
#include <vector>

namespace arstro
{
    class SpectrumTap; // the DSP library's (REQ-prism-6)
}
namespace arstro
{
class Device;
namespace solaris
{
namespace engine
{
    struct Meter
    {
        float peak[2] = {0, 0};      // the last render call
        float rms[2] = {0, 0};
        float maxPeak[2] = {0, 0};   // since the engine was built or `clearPeaks()`
    };

    /** The engine's output: one buffer per port, `channels × frames`, overwritten by `render`. */
    struct PortBuffers
    {
        std::vector<std::vector<std::vector<float>>> ports; // [port][channel][frame]
    };

    /** A fixed stereo delay, sized when the engine is built (R-MIX-17) — rendering never allocates. */
    struct DelayLine
    {
        std::vector<double> l, r;
        int w = 0;
        int length() const { return (int)l.size(); }
        void size(int n)
        {
            l.assign((size_t)(n > 0 ? n : 0), 0.0);
            r.assign((size_t)(n > 0 ? n : 0), 0.0);
            w = 0;
        }
        /** In place: each sample out is the one that went in `length()` samples ago. */
        void step(double &a, double &b)
        {
            const double ya = l[(size_t)w], yb = r[(size_t)w];
            l[(size_t)w] = a;
            r[(size_t)w] = b;
            a = ya;
            b = yb;
            if (++w == (int)l.size()) w = 0;
        }
        void run(double *a, double *b, int n)
        {
            if (l.empty()) return;
            for (int i = 0; i < n; ++i) step(a[i], b[i]);
        }
    };

    /** R-PERF-2: runs `count` independent items — `fn(ctx, i)` for each i, in any order, on any thread — and returns
     *  when all are done. The engine hands it the own work of the strips nothing feeds; the core's pool is one. */
    class IParallel
    {
    public:
        virtual ~IParallel() = default;
        virtual void run(int count, void (*fn)(void *ctx, int i), void *ctx) = 0;
    };

    class Engine
    {
    public:
        static constexpr int kBlock = 128;
        /** R-PERF-1: add up each strip's processing time (ns) in `stripNanos()` — for the player's CPU meter; off in a
         *  render (no deadline). Each `render` starts the sums again. */
        void measureTime(bool on) { mTime = on; }
        /** R-PERF-2: a pool for the strips nothing feeds (null: one thread). The bytes are the same either way. */
        void setParallel(IParallel *p) { mParallel = p; }
        /** … those strips (graph indices), from the last build. */
        const std::vector<int> &freeStrips() const { return mFree; }
        const std::vector<long long> &stripNanos() const { return mStripNs; }
        static constexpr int kControl = kControlSamples; // bindings are evaluated at every multiple of this sample

        /** Build every device. False + `err` on a graph that routes backward or names an unknown
         *  device type (a registry type missing from this build would be a silent part). */
        bool build(const MixGraph &graph, std::string &err);
        const MixGraph &graph() const { return mGraph; }

        long long position() const { return mPos; }
        /** Jump: every instrument goes silent and its state clears; effect tails ring on. */
        void seek(long long sample);
        /** R-PLAY-4: take another set of notes and wheels while playing (`lists` leaves holding the old ones, for
         *  the caller to free off the audio thread). No allocation. Every device keeps its state: a note sounding that the
         *  new lists still hold open rings on to its (new) end; one they no longer hold is let go now; a note they
         *  add around the position is NOT struck — it is heard the next time its start is played. False (nothing done)
         *  when the lists are not this graph's shape. */
        bool swapNotes(NoteLists &lists);

        /** Render `frames` from the current position into `out` and advance. */
        void render(int frames, PortBuffers &out);

        /** Capture these strips' post-fader outputs on every render (stems); [] = none. */
        void captureStrips(const std::vector<int> &strips) { mCapture = strips; }
        /** The k-th captured strip's last render: [2][frames]. */
        const std::vector<std::vector<float>> &captured(size_t k) const { return mCaptured[k]; }
        /** Capture the master bus (after its rack and gain) on every render — the mixdown. */
        void captureMaster(bool on) { mCaptureMaster = on; }
        const std::vector<std::vector<float>> &capturedMaster() const { return mCapturedMaster; }
        /** The master as it leaves (what `capturedMaster` holds), written into the CALLER's buffers at each
         *  render's frame offset — the player's meters read it (R-METER-1). Never allocates; null = none. */
        void tapMaster(float *left, float *right, int capacity) { mTapL = left; mTapR = right; mTapCap = capacity; }

        /** R-MIX-17: samples every port and the captured master lag the song — the most any path
         *  to an output carries; an offline render trims it, live playback subtracts it. */
        int outputLatency() const { return mOutLatency; }
        /** Samples strip `i`'s output (its meters, its stem) lags the song. */
        int stripLatency(int strip) const
        {
            return strip >= 0 && strip < (int)mStripLatency.size() ? mStripLatency[(size_t)strip] : 0;
        }
        /** A device's latency now (strip −1 = the master's rack); 0 when there is no such device. */
        int deviceLatency(int strip, int device) const;
        /** R-UI-29: that device's output spectrum (DSP REQ-prism-6), nullptr when it shows none — a handle that outlives
         *  this engine, read from any thread. */
        std::shared_ptr<const SpectrumTap> deviceTap(int strip, int device) const;

        const std::vector<Meter> &stripMeters() const { return mStripMeters; }
        const Meter &masterMeter() const { return mMasterMeter; }
        void clearPeaks();

        /** Size `out` for blocks up to `maxFrames`, so `render` never allocates (R-PLAY-2). */
        void prepare(PortBuffers &out, int maxFrames) const;

        // ── live edits, from the thread that renders (the player drains them between blocks) ──
        void setStripGain(int strip, double linear);
        void setStripPan(int strip, double pan);
        /** R-CTRL-4: a macro knob nothing drives (bind `bind`, of kind Knob) turned to `value`: the binds that read it follow
         *  from the next control period, gliding there (`kKnobMs`) so a controller's 128 steps are not heard. */
        void setKnob(int bind, double value);
        static constexpr double kKnobMs = 12.0;
        void setStripWidth(int strip, double width);   // R-MIX-20: 0 … 2; the next block ramps to it
        void setStripInvert(int strip, bool invert);   // … the next block crosses through silence to it
        void setStripSilent(int strip, bool silent);
        void setMasterGain(double linear) { mGraph.masterGain = linear; }
        void setDeviceBypass(int strip, int device, bool bypass);  // strip −1 = the master's rack

        /** A device parameter, live (registry name). False when there is no such strip/device/name. */
        bool setDeviceParam(int strip, int device, const std::string &name, double value);
        bool setMasterDeviceParam(int device, const std::string &name, double value);
        /** R-MIDI-2: a note played live into instrument strip `strip` — velocity 0 lets it go — heard from the start
         *  of the next piece rendered. The thread that renders calls it (the player, between blocks); no allocation. */
        void liveNote(int strip, int pitch, int velocity);
        /** R-REC-1: what an AUDIO strip's input hears for the NEXT `render` — `frames` stereo frames, heard through its
         *  chain (its rack, its fader, its meter) as a clip of it is; frames past the render are dropped, and each render
         *  clears it. Copies into buffers sized at build: never allocates. */
        void liveInput(int strip, const float *left, const float *right, int frames);
        static constexpr int kMaxLiveInput = 8192; // frames a render may take of it
        /** R-MIDI-3: a wheel moved live — kind 0 the pitch bend (−1 … +1), 1 the mod wheel (0 … 1) — the same ring. */
        void liveControl(int strip, int kind, double value);
        /** R-LAUNCH-1: from position `at`, strip `strip` plays its slot `slot` (graph index in `Strip::slots`), looped —
         *  `phase` samples into its loop (a launch: 0) — instead of the arrangement; `slot` −1: nothing (stopped). What
         *  sounds on the strip ends there. One pending change a strip: a later one replaces it; one at or before the
         *  position lands at once. The thread that renders calls it; no allocation. */
        void launch(int strip, int slot, long long at, long long phase = 0);
        /** … from `at`, the strip follows the arrangement again. */
        void launchBack(int strip, long long at);
        /** … `launch` by the slot's id ("" stops) — what a message carries (no allocation: compared in place). */
        void launchById(int strip, const char *slotId, long long at, long long phase = 0);
        /** R-LAUNCH-1: the session as `old` plays it, carried into this engine at the same position (a swap — strips
         *  and slots matched by id; what the new graph lacks is dropped). The thread that renders calls it. */
        void adoptSession(const Engine &old);
        /** … what strip `strip` plays now: −2 the arrangement, −1 nothing, else its slot (graph index). */
        int launched(int strip) const;
        /** Every binding's value as last evaluated (R-AUTO-7), in the graph's bind order. */
        const std::vector<double> &bindValues() const { return mBindValues; }
        /** R-FX-17 (Round 12): every reading of every device that measures (its type's `readings`), after the last
         *  render — strips in processing order, each rack in order, then the master's rack. Sized at build. */
        const std::vector<double> &readingValues() const { return mReadingValues; }

        Engine();
        ~Engine();

    private:
        void ownWork(size_t si, long long p0, int n, int off);
        void routeStrip(size_t si, long long p0, int n, PortBuffers &out, int off);
        static void ownWorkOf(void *self, int i);
        IParallel *mParallel = nullptr;        // R-PERF-2
        std::vector<int> mFree;                // … the strips nothing feeds
        std::vector<char> mIsFree;             // … by graph index
        long long mPieceP0 = 0;
        int mPieceN = 0, mPieceOff = 0;
        bool mTime = false;                 // R-PERF-1
        std::vector<long long> mStripNs;    // … each strip's ns this render (sized at build)
        struct StripState;
        void renderPiece(long long p0, int n, PortBuffers &out, int outOffset);
        void route(const Target &t, const double *L, const double *R, int n, double gain, PortBuffers &out, int outOffset,
                   DelayLine *delay = nullptr);
        void routeKey(const Target &t, const double *L, const double *R, int n, double gain, DelayLine *delay = nullptr);
        /** `L·gain` through `delay` into the scratch pair; returns false (nothing done) for no delay. */
        bool delayed(const double *&L, const double *&R, int n, double &gain, DelayLine *delay);
        void compensate(); // R-MIX-17: size every delay line from the devices' latencies (build)
        void meter(Meter &m, const double *L, const double *R, int n);
        void evalBinds(long long sample, bool immediate); // `immediate`: no ramp (build, seek)

        MixGraph mGraph;
        std::vector<std::unique_ptr<StripState>> mStrips;
        std::vector<std::unique_ptr<Device>> mMasterRack;
        std::vector<double> mMasterL, mMasterR;
        std::vector<Meter> mStripMeters;
        std::vector<const Device *> mReadingDevices; // R-FX-17: the devices that measure, in readingValues' order
        std::vector<double> mReadingValues;
        Meter mMasterMeter;
        std::vector<int> mCapture;
        std::vector<std::vector<std::vector<float>>> mCaptured;
        bool mCaptureMaster = false;
        std::vector<std::vector<float>> mCapturedMaster;
        float *mTapL = nullptr, *mTapR = nullptr;          // tapMaster's: the caller's buffers
        int mTapCap = 0;
        long long mPos = 0;
        std::vector<double> mVars, mBindValues, mApplied;   // sized at build: evaluation never allocates
        std::vector<double> mKnobTo;                        // R-CTRL-4: where each Knob bind is going (one per bind)
        double mKnobStep = 1.0;                             // … how much of the way a control period goes
        std::vector<double> mLevelValues;                   // R-AUTO-15: each read strip's level, as the last control period left it
        double mLevelUp = 1.0, mLevelDown = 1.0;            // … its envelope's attack and release, a sample
        bool mMasterBound = false;
        double mMasterA = 1, mMasterB = 1;
        long long mMasterRamp = 0;
        // R-MIX-17: latency compensation, sized at build
        int mOutLatency = 0;
        std::vector<int> mStripLatency;
        std::vector<DelayLine> mMasterBypass;   // per master device: its latency, run while it is bypassed
        DelayLine mMasterDelay;                 // the master up to outputLatency (a strip straight to a port came later)
        std::vector<double> mDlyL, mDlyR, mZero; // scratch for a delayed connection; silence to drain one
    };
}
}
}
