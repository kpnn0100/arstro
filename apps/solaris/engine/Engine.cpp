#include "generator/Wavetable.h"
#include "Engine.h"
#include "MixLaws.h"
#include <algorithm>
#include <limits>
#include <array>
#include <chrono>
#include <cmath>
#include "base/AudioConfig.h"
#include "device/Device.h"

namespace arstro
{
namespace solaris
{
namespace engine
{
    struct Engine::StripState
    {
        std::vector<std::unique_ptr<Device>> rack; // aligned with the graph's rack
        std::vector<double> inL, inR, outL, outR;
        std::vector<double> keyL, keyR;           // R-MIX-15: what earlier strips keyed it with, this piece
        size_t nextEvent = 0;                     // the first note event at or after the position
        size_t nextControl = 0;                   // R-MIDI-3: the first wheel event at or after it
        double sumSq[2] = {0, 0};
        long long counted = 0;
        double level = 0.0;                       // R-AUTO-15: its output's envelope, for a formula that reads it
        bool followed = false;                    // … kept only when one does
        // bound gain / pan / sends ramp from A to B across one control period starting at `ramp`
        bool gainBound = false, panBound = false;
        double gainA = 1, gainB = 1, panA = 0, panB = 0;
        double widthWas = 1.0;              // R-MIX-20: the width the last block ended at (a change ramps across a block)
        double signWas = 1.0;               // … its polarity likewise (a flip crosses through silence)
        std::vector<double> wL, wR;         // … its width and polarity applied
        long long ramp = 0;
        std::vector<char> sendBound;
        std::vector<double> sendA, sendB, tmpL, tmpR;
        // R-MIX-17: latency compensation — every delay sized at build (`compensate`)
        DelayLine srcDelay;                       // its own clips or notes, up to the latest arrival at its input
        DelayLine outDelay;                       // its main output, up to what else reaches that target
        std::vector<DelayLine> sendDelay;         // each send's and key's, the same way
        std::vector<DelayLine> bypassDelay;       // per device: its latency, run in its place while it is bypassed
        std::vector<DelayLine> keyDelay;          // per keyed device: the latency of the devices before it
        std::vector<double> srcL, srcR, kdL, kdR; // its own sound before its delay; a delayed key
        // R-MIDI-2: notes played live, waiting for the next piece — a fixed ring, one thread
        struct LiveNote { int pitch = 0, velocity = 0; int kind = 0; double value = 0; }; // kind 0 a note, 1 bend, 2 mod
        std::array<LiveNote, 64> live{};
        int liveHead = 0, liveTail = 0;
        // R-REC-1: an audio strip's input for the next render (sized at build; `liveInput` copies, a render clears)
        std::vector<double> liveInL, liveInR;
        int liveInFrames = 0;
        // R-LAUNCH-1: the session — what it plays instead of the arrangement once a launch lands
        bool session = false;     // the arrangement is not heard
        int slot = -1;            // the slot playing (−1 none)
        long long slotBase = 0;   // the position its current loop began at (positions jump; its phase does not)
        size_t slotNext = 0;      // its next note in this loop
        int pendKind = 0;         // 0 none · 1 a launch or a stop (pendSlot) · 2 back to the arrangement
        int pendSlot = -1;
        long long pendAt = 0, pendPhase = 0;
    };

    Engine::Engine() = default;
    Engine::~Engine() = default;

    namespace
    {
        /** REQ-device-12 (R-FX-18): where the song is at the piece's first sample, for a device that follows the beat —
         *  on a steady tempo the beat at sample n is n / samplesPerBeat exactly (whole samples: the same however a render
         *  is cut); under a tempo map the line through the map's beat there */
        Device::Transport transportAt(const Clock &ck, long long p0)
        {
            Device::Transport t;
            t.sample = p0;
            if (ck.map.isConstant())
            {
                t.samplesPerBeat = ck.samplesPerBeat;
                t.beatOffset = 0.0;
                return t;
            }
            const TempoMap::Seg &seg = ck.map.segAtSample((double)p0);
            const double beat = ck.map.beatAt((double)p0);
            t.samplesPerBeat = ck.map.samplesPerBeatAt(beat);
            t.beatOffset = seg.bpm0 == seg.bpm1 ? seg.beat0 - seg.sample0 / t.samplesPerBeat : beat - (double)p0 / t.samplesPerBeat;
            return t;
        }

        std::unique_ptr<Device> makeDevice(const DeviceDesc &d, std::string &err)
        {
            auto dev = d.make ? d.make() : DeviceRegistry::create(d.type);
            if (!dev)
            {
                err = d.make ? "device " + d.id + " could not be made" : "unknown device type `" + d.type + "` (" + d.id + ")";
                return nullptr;
            }
            for (const auto &p : d.params)
                if (!dev->setParam(p.first, p.second) && !d.make) // R-VST-6: a plugin's list is its own
                {
                    err = "device " + d.id + " (" + d.type + ") has no parameter `" + p.first + "`";
                    return nullptr;
                }
            // R-EDM-8: a sampler's sound, handed in here — at build, never on the audio thread (it copies)
            if (d.sample && dev->type().takesSample)
                dev->setSample(d.sample->samples.data(), d.sample->frames, d.sample->channels, AudioConfig::instance().sampleRate());
            // R-INST-18: its wavetables — at build too (each is copied and band-limited there)
            for (const auto &t : d.tables)
                if (t.second) dev->setTable(t.first, t.second->data(), (int)(t.second->size() / Wavetable::kFrameSize));
            // R-INST-9: an instrument's definition and the sounds it names — here too, at build
            if (!d.definition.empty() && dev->type().takesDefinition)
            {
                std::vector<std::string> problems; // said by the compile, which read it first
                dev->setDefinition(d.definition, problems);
                for (const auto &n : d.named)
                    if (n.second) dev->setNamedSample(n.first, n.second->samples.data(), n.second->frames, n.second->channels, AudioConfig::instance().sampleRate());
            }
            return dev;
        }

        // One block of silence through a device, so every parameter ramp the writes above started
        // finishes before time zero (the DSP library smooths each write over a block).
        void warm(Device &d)
        {
            std::vector<Sample> L(Engine::kBlock, 0.0), R(Engine::kBlock, 0.0);
            Sample *io[2] = {L.data(), R.data()};
            d.process(io, 2, Engine::kBlock);
            d.reset();
        }

        bool checkTarget(const Target &t, int from, const MixGraph &g, std::string &err, const std::string &what)
        {
            if (t.kind == Target::Strip && (t.index <= from || t.index >= (int)g.strips.size()))
            {
                err = g.strips[from].id + "'s " + what + " points to strip index " + std::to_string(t.index) +
                      ", which is not LATER in processing order (R-MIX-4)";
                return false;
            }
            if (t.kind == Target::Port && (t.index < 0 || t.index >= (int)g.ports.size()))
            {
                err = g.strips[from].id + "'s " + what + " points to port index " + std::to_string(t.index) + ", which does not exist";
                return false;
            }
            return true;
        }
    }

    bool Engine::build(const MixGraph &graph, std::string &err)
    {
        err.clear();
        for (int i = 0; i < (int)graph.strips.size(); ++i)
        {
            if (!checkTarget(graph.strips[i].out, i, graph, err, "output")) return false;
            for (const auto &s : graph.strips[i].sends)
            {
                if (!checkTarget(s.to, i, graph, err, s.key ? "sidechain key" : "send")) return false;
                if (s.key && s.to.kind != Target::Strip)
                {
                    err = graph.strips[i].id + "'s sidechain key goes to the master or a port — a key goes to a strip";
                    return false;
                }
            }
        }
        for (int p : graph.masterPorts)
            if (p < 0 || p >= (int)graph.ports.size())
            {
                err = "the master feeds port index " + std::to_string(p) + ", which does not exist";
                return false;
            }

        // The DSP library's config is a process singleton (R-NFR-7): set it before any device exists.
        AudioConfig &cfg = AudioConfig::instance();
        if (cfg.sampleRate() != graph.sampleRate) cfg.setSampleRate(graph.sampleRate);
        if (cfg.channelCount() != 2) cfg.setChannelCount(2);
        if (cfg.bufferSize() != kBlock) cfg.setBufferSize(kBlock);

        std::vector<std::unique_ptr<StripState>> strips;
        for (const auto &s : graph.strips)
        {
            auto st = std::make_unique<StripState>();
            for (const auto &d : s.rack)
            {
                auto dev = makeDevice(d, err);
                if (!dev) return false;
                st->rack.push_back(std::move(dev));   // warmed below, once its bindings are applied
            }
            if (s.kind == Strip::Instrument && (st->rack.empty() || !st->rack[0]->isInstrument()))
            {
                err = "instrument strip " + s.id + " has no instrument first in its rack";
                return false;
            }
            st->inL.assign(kBlock, 0.0); st->inR.assign(kBlock, 0.0);
            if (s.kind == Strip::Audio) { st->liveInL.assign(kMaxLiveInput, 0.0); st->liveInR.assign(kMaxLiveInput, 0.0); } // R-REC-1
            st->outL.assign(kBlock, 0.0); st->outR.assign(kBlock, 0.0);
            st->tmpL.assign(kBlock, 0.0); st->tmpR.assign(kBlock, 0.0);
            st->keyL.assign(kBlock, 0.0); st->keyR.assign(kBlock, 0.0);
            st->wL.assign(kBlock, 0.0); st->wR.assign(kBlock, 0.0); // R-MIX-20
            st->widthWas = s.width;
            st->signWas = s.invert ? -1.0 : 1.0;
            st->gainA = st->gainB = s.gain;
            st->panA = st->panB = s.pan;
            st->sendBound.assign(s.sends.size(), 0);
            st->sendA.assign(s.sends.size(), 1.0);
            st->sendB.assign(s.sends.size(), 1.0);
            for (size_t k = 0; k < s.sends.size(); ++k) st->sendA[k] = st->sendB[k] = s.sends[k].gain;
            strips.push_back(std::move(st));
        }
        std::vector<std::unique_ptr<Device>> master;
        for (const auto &d : graph.masterRack)
        {
            auto dev = makeDevice(d, err);
            if (!dev) return false;
            master.push_back(std::move(dev));
        }
        for (const auto &b : graph.binds)
        {
            const bool bad = (b.kind == Bind::StripGain || b.kind == Bind::StripPan || b.kind == Bind::SendGain || b.kind == Bind::DeviceParam)
                                 ? (b.strip < 0 || b.strip >= (int)graph.strips.size())
                                 : false;
            if (bad || (b.kind == Bind::SendGain && (b.index < 0 || b.index >= (int)graph.strips[b.strip].sends.size())) ||
                (b.kind == Bind::DeviceParam && (b.index < 0 || b.index >= (int)strips[b.strip]->rack.size())) ||
                (b.kind == Bind::MasterDeviceParam && (b.index < 0 || b.index >= (int)master.size())))
            {
                err = "a binding points at a strip, send or device the graph does not have";
                return false;
            }
        }

        mGraph = graph;
        mStrips = std::move(strips);
        mMasterRack = std::move(master);
        // R-FX-17 (Round 12): the devices that measure, strips in order then the master — their readings' slots
        mReadingDevices.clear();
        size_t readings = 0;
        for (const auto &st : mStrips)
            for (const auto &d : st->rack)
                if (!d->type().readings.empty()) { mReadingDevices.push_back(d.get()); readings += d->type().readings.size(); }
        for (const auto &d : mMasterRack)
            if (!d->type().readings.empty()) { mReadingDevices.push_back(d.get()); readings += d->type().readings.size(); }
        mReadingValues.assign(readings, 0.0);
        mStripNs.assign(mStrips.size(), 0); // R-PERF-1
        // R-PERF-2: the strips nothing feeds — no route, send or key into them
        {
            std::vector<char> fed(mStrips.size(), 0);
            for (const auto &s : mGraph.strips)
            {
                if (s.out.kind == Target::Strip && s.out.index >= 0 && s.out.index < (int)fed.size()) fed[(size_t)s.out.index] = 1;
                for (const auto &x : s.sends)
                    if (x.to.kind == Target::Strip && x.to.index >= 0 && x.to.index < (int)fed.size()) fed[(size_t)x.to.index] = 1;
            }
            mFree.clear();
            mIsFree.assign(fed.size(), 0);
            for (size_t i = 0; i < fed.size(); ++i)
                if (!fed[i])
                {
                    mFree.push_back((int)i);
                    mIsFree[i] = 1;
                }
        }
        for (auto &b : mGraph.binds) // R-VST-6: a made device's parameter by name (its list is its own); not there: inert
            if ((b.kind == Bind::DeviceParam || b.kind == Bind::MasterDeviceParam) && b.param < 0 && !b.paramName.empty())
            {
                const Device &dev = b.kind == Bind::DeviceParam ? *mStrips[(size_t)b.strip]->rack[(size_t)b.index] : *mMasterRack[(size_t)b.index];
                b.param = dev.type().paramIndex(b.paramName);
            }
        mMasterL.assign(kBlock, 0.0);
        mMasterR.assign(kBlock, 0.0);
        mStripMeters.assign(mGraph.strips.size(), Meter{});
        mMasterMeter = Meter{};
        mCaptured.clear();
        mPos = 0;
        mVars.assign(varSlots(mGraph.curves.size(), mGraph.levels.size(), mGraph.binds.size()), 0.0);
        // R-AUTO-15: the strips a formula listens to keep an envelope of what they put out
        mLevelValues.assign(mGraph.levels.size(), 0.0);
        for (int si : mGraph.levels)
            if (si >= 0 && si < (int)mStrips.size()) mStrips[(size_t)si]->followed = true;
        mLevelUp = 1.0 - std::exp(-1000.0 / (kLevelAttackMs * mGraph.clock.rate));
        mLevelDown = 1.0 - std::exp(-1000.0 / (kLevelReleaseMs * mGraph.clock.rate));
        mBindValues.assign(mGraph.binds.size(), 0.0);
        mApplied.assign(mGraph.binds.size(), std::nan(""));
        mKnobTo.assign(mGraph.binds.size(), 0.0);
        mKnobStep = 1.0 - std::exp(-1000.0 * kControl / (kKnobMs * std::max(1.0, mGraph.clock.rate)));
        for (size_t b = 0; b < mGraph.binds.size(); ++b)
            if (const Bind &k = mGraph.binds[b]; k.kind == Bind::Knob && k.expr.ops.size() == 1) mKnobTo[b] = k.expr.ops[0].num;
        mMasterBound = false;
        mMasterA = mMasterB = mGraph.masterGain;
        for (size_t b = 0; b < mGraph.binds.size(); ++b)
        {
            const Bind &bd = mGraph.binds[b];
            mBindValues[b] = bd.own;
            if (bd.kind == Bind::StripGain) mStrips[bd.strip]->gainBound = true;
            if (bd.kind == Bind::StripPan) mStrips[bd.strip]->panBound = true;
            if (bd.kind == Bind::SendGain) mStrips[bd.strip]->sendBound[bd.index] = 1;
            if (bd.kind == Bind::MasterGain) mMasterBound = true;
        }
        // the values at time zero go in BEFORE the warm-up, so its block of silence finishes their ramps too
        evalBinds(0, true);
        compensate(); // with those values: a bound lookahead is read at its starting value
        for (size_t i = 0; i < mStrips.size(); ++i)
            for (size_t k = 0; k < mStrips[i]->rack.size(); ++k)
                if (!mGraph.strips[i].rack[k].make) warm(*mStrips[i]->rack[k]); // R-VST-6: a made device is not
        for (size_t k = 0; k < mMasterRack.size(); ++k)
            if (!mGraph.masterRack[k].make) warm(*mMasterRack[k]);
        return true;
    }

    void Engine::compensate()
    {
        // R-MIX-17. In processing order (every target is later): a strip's input is aligned to the
        // latest arrival — its own sound (an instrument's latency), earlier strips' outputs, sends and
        // keys; its output is that plus its effects'. Then each connection is delayed by what its
        // target's alignment exceeds it by; the master and every port meet at the latest of all.
        const int ns = (int)mStrips.size();
        std::vector<int> in((size_t)ns, 0), out((size_t)ns, 0), src((size_t)ns, 0);
        int inMaster = 0, atPorts = 0;
        for (int i = 0; i < ns; ++i)
        {
            const Strip &d = mGraph.strips[(size_t)i];
            StripState &st = *mStrips[(size_t)i];
            const size_t firstFx = d.kind == Strip::Instrument && !st.rack.empty() ? 1 : 0;
            src[(size_t)i] = firstFx ? std::max(0, st.rack[0]->latency()) : 0;
            in[(size_t)i] = std::max(in[(size_t)i], src[(size_t)i]);
            int fx = 0;
            st.bypassDelay.assign(st.rack.size(), DelayLine{});
            st.keyDelay.assign(st.rack.size(), DelayLine{});
            for (size_t k = firstFx; k < st.rack.size(); ++k)
            {
                const int lat = std::max(0, st.rack[k]->latency());
                if (st.rack[k]->type().takesKey) st.keyDelay[k].size(fx); // the audio reached it `fx` later than the input
                st.bypassDelay[k].size(lat);
                fx += lat;
            }
            out[(size_t)i] = in[(size_t)i] + fx;
            auto arrive = [&](const Target &t) {
                if (t.kind == Target::Strip) in[(size_t)t.index] = std::max(in[(size_t)t.index], out[(size_t)i]);
                else if (t.kind == Target::Master) inMaster = std::max(inMaster, out[(size_t)i]);
                else if (t.kind == Target::Port) atPorts = std::max(atPorts, out[(size_t)i]);
            };
            arrive(d.out);
            for (const auto &s : d.sends) arrive(s.to);
        }
        int masterFx = 0;
        mMasterBypass.assign(mMasterRack.size(), DelayLine{});
        for (size_t k = 0; k < mMasterRack.size(); ++k)
        {
            const int lat = std::max(0, mMasterRack[k]->latency());
            mMasterBypass[k].size(lat);
            masterFx += lat;
        }
        const int outMaster = inMaster + masterFx;
        mOutLatency = std::max(outMaster, atPorts);
        mMasterDelay.size(mOutLatency - outMaster);
        for (int i = 0; i < ns; ++i)
        {
            const Strip &d = mGraph.strips[(size_t)i];
            StripState &st = *mStrips[(size_t)i];
            auto need = [&](const Target &t) {
                switch (t.kind)
                {
                case Target::Strip: return in[(size_t)t.index] - out[(size_t)i];
                case Target::Master: return inMaster - out[(size_t)i];
                case Target::Port: return mOutLatency - out[(size_t)i];
                default: return 0;
                }
            };
            st.srcDelay.size(in[(size_t)i] - src[(size_t)i]);
            st.outDelay.size(need(d.out));
            st.sendDelay.assign(d.sends.size(), DelayLine{});
            for (size_t k = 0; k < d.sends.size(); ++k) st.sendDelay[k].size(need(d.sends[k].to));
            st.srcL.assign(kBlock, 0.0); st.srcR.assign(kBlock, 0.0);
            st.kdL.assign(kBlock, 0.0); st.kdR.assign(kBlock, 0.0);
        }
        mStripLatency = out;
        mDlyL.assign(kBlock, 0.0);
        mDlyR.assign(kBlock, 0.0);
        mZero.assign(kBlock, 0.0);
    }

    bool Engine::delayed(const double *&L, const double *&R, int n, double &gain, DelayLine *dl)
    {
        if (!dl || dl->length() == 0) return false;
        for (int i = 0; i < n; ++i)
        {
            double a = L[i] * gain, b = R[i] * gain;
            dl->step(a, b);
            mDlyL[(size_t)i] = a;
            mDlyR[(size_t)i] = b;
        }
        L = mDlyL.data();
        R = mDlyR.data();
        gain = 1.0;
        return true;
    }

    void Engine::evalBinds(long long sample, bool immediate)
    {
        if (mGraph.binds.empty()) return;
        for (size_t b = 0; b < mGraph.binds.size(); ++b)
        {
            // R-CTRL-4: a knob on its way — at once where nothing ramps (build, seek)
            Bind &k = mGraph.binds[b];
            if (k.kind != Bind::Knob || k.expr.ops.size() != 1 || k.expr.ops[0].kind != ExprOp::Num) continue;
            double &at = k.expr.ops[0].num;
            if (at == mKnobTo[b]) continue;
            at += (mKnobTo[b] - at) * mKnobStep;
            if (immediate || std::fabs(mKnobTo[b] - at) < 1e-5) at = mKnobTo[b];
        }
        // R-AUTO-15: a level is read as the samples BEFORE this boundary left it — whatever the strips' order, and the same
        // however time is chopped (pieces end on control boundaries)
        for (size_t l = 0; l < mGraph.levels.size(); ++l)
        {
            const int si = mGraph.levels[l];
            mLevelValues[l] = si >= 0 && si < (int)mStrips.size() ? mStrips[(size_t)si]->level : 0.0;
        }
        evaluateBinds(mGraph.clock, mGraph.curves, mGraph.binds, sample, mVars.data(), mBindValues.data(), mLevelValues.data(), mLevelValues.size());
        for (size_t b = 0; b < mGraph.binds.size(); ++b)
        {
            const Bind &bd = mGraph.binds[b];
            const double v = mBindValues[b];
            switch (bd.kind)
            {
            case Bind::StripGain:
            {
                StripState &st = *mStrips[bd.strip];
                const double lin = v <= -119.95 || bd.offset <= -119.95 ? 0.0 : dbToLinear(v + bd.offset); // R-MIX-19: + its VCA's
                st.gainA = immediate ? lin : st.gainB;
                st.gainB = lin;
                st.ramp = sample;
                mGraph.strips[bd.strip].gain = lin;
                break;
            }
            case Bind::StripPan:
            {
                StripState &st = *mStrips[bd.strip];
                st.panA = immediate ? v : st.panB;
                st.panB = v;
                st.ramp = sample;
                mGraph.strips[bd.strip].pan = v;
                break;
            }
            case Bind::SendGain:
            {
                StripState &st = *mStrips[bd.strip];
                const double lin = v <= -119.95 ? 0.0 : dbToLinear(v);
                st.sendA[bd.index] = immediate ? lin : st.sendB[bd.index];
                st.sendB[bd.index] = lin;
                st.ramp = sample;
                mGraph.strips[bd.strip].sends[bd.index].gain = lin;
                break;
            }
            case Bind::MasterGain:
            {
                const double lin = v <= -119.95 ? 0.0 : dbToLinear(v);
                mMasterA = immediate ? lin : mMasterB;
                mMasterB = lin;
                mMasterRamp = sample;
                mGraph.masterGain = lin;
                break;
            }
            case Bind::DeviceParam:
            case Bind::MasterDeviceParam:
                if (v != mApplied[b]) // a device smooths its own writes; only a change is written
                {
                    Device &dev = bd.kind == Bind::DeviceParam ? *mStrips[bd.strip]->rack[bd.index] : *mMasterRack[bd.index];
                    dev.setParam(bd.param, v);
                    mApplied[b] = v;
                }
                break;
            }
        }
    }

    void Engine::launch(int strip, int slot, long long at, long long phase)
    {
        if (strip < 0 || strip >= (int)mStrips.size()) return;
        StripState &st = *mStrips[(size_t)strip];
        st.pendKind = 1;
        st.pendSlot = slot >= 0 && slot < (int)mGraph.strips[(size_t)strip].slots.size() ? slot : -1;
        st.pendAt = at;
        st.pendPhase = std::max(0LL, phase);
    }

    void Engine::launchById(int strip, const char *slotId, long long at, long long phase)
    {
        if (strip < 0 || strip >= (int)mStrips.size()) return;
        int k = -1;
        const auto &slots = mGraph.strips[(size_t)strip].slots;
        for (size_t i = 0; i < slots.size() && slotId && *slotId; ++i)
            if (slots[i].id == slotId) k = (int)i;
        launch(strip, k, at, phase);
    }

    void Engine::launchBack(int strip, long long at)
    {
        if (strip < 0 || strip >= (int)mStrips.size()) return;
        StripState &st = *mStrips[(size_t)strip];
        st.pendKind = 2;
        st.pendSlot = -1;
        st.pendAt = at;
    }

    int Engine::launched(int strip) const
    {
        if (strip < 0 || strip >= (int)mStrips.size()) return -2;
        const StripState &st = *mStrips[(size_t)strip];
        return st.session ? st.slot : -2;
    }

    void Engine::adoptSession(const Engine &old)
    {
        // a swap: the new engine sits where the old one was (the player seeked it there); what each strip played in the
        // session goes on — matched by strip and slot id, its phase kept
        auto phaseOf = [](long long pos, long long base, long long len) { return len > 0 ? ((pos - base) % len + len) % len : 0LL; };
        for (size_t i = 0; i < old.mStrips.size() && i < old.mGraph.strips.size(); ++i)
        {
            const StripState &o = *old.mStrips[i];
            if (!o.session && !o.pendKind) continue;
            const Strip &os = old.mGraph.strips[i];
            for (size_t j = 0; j < mGraph.strips.size(); ++j)
            {
                if (mGraph.strips[j].id != os.id) continue;
                const Strip &ns = mGraph.strips[j];
                StripState &st = *mStrips[j];
                auto slotIn = [&](int k) {
                    if (k < 0 || k >= (int)os.slots.size()) return -1;
                    for (size_t q = 0; q < ns.slots.size(); ++q)
                        if (ns.slots[q].id == os.slots[(size_t)k].id) return (int)q;
                    return -1;
                };
                st.session = o.session;
                st.slot = slotIn(o.slot);
                if (st.slot >= 0)
                {
                    const SlotPlay &sp = ns.slots[(size_t)st.slot];
                    const long long ph = phaseOf(old.mPos, o.slotBase, os.slots[(size_t)o.slot].length) % std::max(1LL, sp.length);
                    st.slotBase = mPos - ph;
                    st.slotNext = (size_t)(std::lower_bound(sp.notes.begin(), sp.notes.end(), ph,
                                                            [](const NoteEvent &e, long long p) { return e.at < p; }) - sp.notes.begin());
                }
                st.pendKind = o.pendKind;
                st.pendSlot = slotIn(o.pendSlot);
                st.pendAt = o.pendAt;
                st.pendPhase = o.pendPhase;
            }
        }
    }

    void Engine::seek(long long sample)
    {
        const long long was = mPos;
        mPos = std::max(0LL, sample);
        for (size_t i = 0; i < mStrips.size(); ++i)
        {
            auto &st = *mStrips[i];
            // R-LAUNCH-1: a slot keeps its own phase through a jump (a song loop does not restart it); a change waiting
            // lands at once, its quantum's place gone with the jump
            if (st.session && st.slot >= 0)
            {
                const SlotPlay &sp = mGraph.strips[i].slots[(size_t)st.slot];
                if (sp.length > 0)
                {
                    const long long ph = ((was - st.slotBase) % sp.length + sp.length) % sp.length;
                    st.slotBase = mPos - ph;
                    st.slotNext = (size_t)(std::lower_bound(sp.notes.begin(), sp.notes.end(), ph,
                                                            [](const NoteEvent &e, long long p) { return e.at < p; }) - sp.notes.begin());
                }
            }
            if (st.pendKind) st.pendAt = mPos;
            const auto &notes = mGraph.strips[i].notes;
            st.nextEvent = (size_t)(std::lower_bound(notes.begin(), notes.end(), mPos,
                                                     [](const NoteEvent &e, long long p) { return e.at < p; }) - notes.begin());
            const auto &wheels = mGraph.strips[i].controls;
            st.nextControl = (size_t)(std::lower_bound(wheels.begin(), wheels.end(), mPos,
                                                       [](const ControlEvent &e, long long p) { return e.at < p; }) - wheels.begin());
            if (mGraph.strips[i].kind == Strip::Instrument && !st.rack.empty())
            {
                st.rack[0]->reset();
                // R-MIDI-3: a jump lands where the wheels stand — the last value of each before it, else at rest
                double bend = 0.0, mod = 0.0;
                bool haveBend = false, haveMod = false;
                for (size_t k = st.nextControl; k-- > 0 && !(haveBend && haveMod);) // the latest of each, backwards
                {
                    if (wheels[k].kind == 0 && !haveBend) { bend = wheels[k].value; haveBend = true; }
                    if (wheels[k].kind != 0 && !haveMod) { mod = wheels[k].value; haveMod = true; }
                }
                st.rack[0]->pitchBend(bend);
                st.rack[0]->modWheel(mod);
            }
        }
        for (auto &st : mStrips) st->level = 0.0; // R-AUTO-15: a jump is heard from silence
        evalBinds(mPos, true); // a jump has no value to ramp from
    }

    bool Engine::swapNotes(NoteLists &lists)
    {
        if (lists.notes.size() != mStrips.size() || lists.controls.size() != mStrips.size()) return false;
        for (size_t i = 0; i < mStrips.size(); ++i)
        {
            auto &st = *mStrips[i];
            auto &d = mGraph.strips[i];
            const bool inst = d.kind == Strip::Instrument && !st.rack.empty();
            // which keys are down, by the events played so far: the old list's, then the new one's
            int was[128] = {0}, now[128] = {0};
            auto held = [](const std::vector<NoteEvent> &notes, size_t upTo, int *keys) {
                for (size_t k = 0; k < upTo && k < notes.size(); ++k)
                {
                    const int n = notes[k].note;
                    if (n < 0 || n > 127) continue;
                    if (notes[k].on) ++keys[n];
                    else if (keys[n] > 0) --keys[n];
                }
            };
            if (inst) held(d.notes, st.nextEvent, was);
            d.notes.swap(lists.notes[i]);
            d.controls.swap(lists.controls[i]);
            st.nextEvent = (size_t)(std::lower_bound(d.notes.begin(), d.notes.end(), mPos, [](const NoteEvent &e, long long p) { return e.at < p; }) - d.notes.begin());
            st.nextControl = (size_t)(std::lower_bound(d.controls.begin(), d.controls.end(), mPos, [](const ControlEvent &e, long long p) { return e.at < p; }) - d.controls.begin());
            if (!inst || st.session) continue; // (the session's strip plays its slot: the arrangement's notes pass unheard)
            held(d.notes, st.nextEvent, now);
            for (int n = 0; n < 128; ++n)
                if (was[n] > 0 && now[n] == 0) st.rack[0]->noteOff(n); // its note is gone, or ended before here: let go
        }
        mGraph.end = lists.end;
        return true;
    }

    void Engine::liveNote(int strip, int pitch, int velocity)
    {
        if (strip < 0 || strip >= (int)mStrips.size() || mGraph.strips[(size_t)strip].kind != Strip::Instrument) return;
        auto &st = *mStrips[(size_t)strip];
        const int next = (st.liveHead + 1) % (int)st.live.size();
        if (next == st.liveTail) return; // 63 waiting already: a flood is dropped, never a stall
        st.live[(size_t)st.liveHead] = StripState::LiveNote{std::clamp(pitch, 0, 127), std::clamp(velocity, 0, 127)};
        st.liveHead = next;
    }

    void Engine::liveInput(int strip, const float *left, const float *right, int frames)
    {
        if (strip < 0 || strip >= (int)mStrips.size() || mGraph.strips[(size_t)strip].kind != Strip::Audio) return;
        auto &st = *mStrips[(size_t)strip];
        const int n = std::clamp(frames, 0, (int)st.liveInL.size());
        for (int i = 0; i < n; ++i) { st.liveInL[(size_t)i] = left[i]; st.liveInR[(size_t)i] = right[i]; }
        st.liveInFrames = n;
    }

    void Engine::liveControl(int strip, int kind, double value)
    {
        if (strip < 0 || strip >= (int)mStrips.size() || mGraph.strips[(size_t)strip].kind != Strip::Instrument) return;
        auto &st = *mStrips[(size_t)strip];
        const int next = (st.liveHead + 1) % (int)st.live.size();
        if (next == st.liveTail) return;
        st.live[(size_t)st.liveHead] = StripState::LiveNote{0, 0, kind == 0 ? 1 : 2, value};
        st.liveHead = next;
    }

    void Engine::clearPeaks()
    {
        for (auto &m : mStripMeters) m.maxPeak[0] = m.maxPeak[1] = 0;
        mMasterMeter.maxPeak[0] = mMasterMeter.maxPeak[1] = 0;
    }

    bool Engine::setDeviceParam(int strip, int device, const std::string &name, double value)
    {
        if (strip < 0 || strip >= (int)mStrips.size()) return false;
        auto &rack = mStrips[strip]->rack;
        if (device < 0 || device >= (int)rack.size()) return false;
        return rack[device]->setParam(name, value);
    }

    int Engine::deviceLatency(int strip, int device) const
    {
        const auto &rack = strip < 0 ? mMasterRack : (strip < (int)mStrips.size() ? mStrips[(size_t)strip]->rack : mMasterRack);
        if (strip >= (int)mStrips.size() || device < 0 || device >= (int)rack.size()) return 0;
        return rack[(size_t)device]->latency();
    }

    std::shared_ptr<const SpectrumTap> Engine::deviceTap(int strip, int device) const
    {
        const auto &rack = strip < 0 ? mMasterRack : (strip < (int)mStrips.size() ? mStrips[(size_t)strip]->rack : mMasterRack);
        if (strip >= (int)mStrips.size() || device < 0 || device >= (int)rack.size()) return nullptr;
        return rack[(size_t)device]->spectrumTap();
    }

    bool Engine::setMasterDeviceParam(int device, const std::string &name, double value)
    {
        if (device < 0 || device >= (int)mMasterRack.size()) return false;
        return mMasterRack[device]->setParam(name, value);
    }

    void Engine::meter(Meter &m, const double *L, const double *R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            m.peak[0] = std::max(m.peak[0], (float)std::fabs(L[i]));
            m.peak[1] = std::max(m.peak[1], (float)std::fabs(R[i]));
        }
        m.maxPeak[0] = std::max(m.maxPeak[0], m.peak[0]);
        m.maxPeak[1] = std::max(m.maxPeak[1], m.peak[1]);
    }

    void Engine::routeKey(const Target &t, const double *L, const double *R, int n, double gain, DelayLine *delay)
    {
        if (t.kind != Target::Strip) return; // refused at build; a key goes to a strip
        delayed(L, R, n, gain, delay);
        auto &st = *mStrips[t.index];
        for (int i = 0; i < n; ++i) { st.keyL[i] += L[i] * gain; st.keyR[i] += R[i] * gain; }
    }

    void Engine::route(const Target &t, const double *L, const double *R, int n, double gain, PortBuffers &out, int off, DelayLine *delay)
    {
        if (t.kind == Target::None) return;
        delayed(L, R, n, gain, delay); // R-MIX-17: it waits for what else reaches the target
        switch (t.kind)
        {
        case Target::Master:
            for (int i = 0; i < n; ++i) { mMasterL[i] += L[i] * gain; mMasterR[i] += R[i] * gain; }
            break;
        case Target::Strip:
        {
            auto &st = *mStrips[t.index];
            for (int i = 0; i < n; ++i) { st.inL[i] += L[i] * gain; st.inR[i] += R[i] * gain; }
            break;
        }
        case Target::Port:
        {
            auto &chans = out.ports[t.index];
            if (chans.size() >= 2)
                for (int i = 0; i < n; ++i) { chans[0][off + i] += (float)(L[i] * gain); chans[1][off + i] += (float)(R[i] * gain); }
            else if (chans.size() == 1)
                for (int i = 0; i < n; ++i) chans[0][off + i] += (float)(0.5 * (L[i] + R[i]) * gain); // (M4) a mono port gets the average
            break;
        }
        case Target::None:
            break;
        }
    }

    void Engine::ownWorkOf(void *self, int i)
    {
        auto *e = static_cast<Engine *>(self);
        e->ownWork((size_t)e->mFree[(size_t)i], e->mPieceP0, e->mPieceN, e->mPieceOff);
    }

    void Engine::ownWork(size_t si, long long p0, int n, int off)
    {
        // a strip's OWN work — its clips or notes, its instrument, its rack — into its input (R-PERF-2: for a strip
        // nothing feeds, any thread, any order)

        // R-PERF-1: this strip's time, when asked (a clock read either side; nothing else changes)
        struct Timed
        {
            bool on;
            long long &sum;
            std::chrono::steady_clock::time_point t0;
            Timed(bool o, long long &s) : on(o), sum(s), t0(o ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point()) {}
            ~Timed() { if (on) sum += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count(); }
        } timed(mTime, mStripNs[si]);
        const Strip &d = mGraph.strips[si];
        StripState &st = *mStrips[si];
        double *L = st.inL.data(), *R = st.inR.data();
        // R-MIX-17: its own sound waits, in its own delay, for the latest arrival at its input
        const bool srcLate = st.srcDelay.length() > 0;
        double *SL = L, *SR = R;
        if (srcLate)
        {
            SL = st.srcL.data();
            SR = st.srcR.data();
            std::fill(SL, SL + n, 0.0);
            std::fill(SR, SR + n, 0.0);
        }

        // R-LAUNCH-1: a change due lands on its sample — the session's slot (or nothing) from there, or the arrangement
        // again; what the instrument holds ends there
        constexpr long long kNever = std::numeric_limits<long long>::max();
        auto land = [&](long long at) {
            if (d.kind == Strip::Instrument && !st.rack.empty()) st.rack[0]->allNotesOff();
            if (st.pendKind == 2) { st.session = false; st.slot = -1; }
            else
            {
                st.session = true;
                st.slot = st.pendSlot;
                st.slotBase = at - st.pendPhase;
                st.slotNext = 0;
                if (st.slot >= 0)
                {
                    const auto &notes = d.slots[(size_t)st.slot].notes;
                    st.slotNext = (size_t)(std::lower_bound(notes.begin(), notes.end(), st.pendPhase,
                                                            [](const NoteEvent &e, long long p) { return e.at < p; }) - notes.begin());
                }
            }
            st.pendKind = 0;
        };
        if (d.kind == Strip::Audio)
        {
            long long a0 = p0;
            for (;;)
            {
                const long long tPend = st.pendKind ? std::max(st.pendAt, p0) : kNever;
                const long long b0 = std::min(p0 + n, tPend);
                if (st.session)
                {
                    // R-LAUNCH-1: the slot, looped from its base — a file shorter than its loop leaves the rest silent
                    if (st.slot >= 0)
                    {
                        const SlotPlay &sp = d.slots[(size_t)st.slot];
                        if (sp.pcm && sp.length > 0)
                            for (long long t = a0; t < b0; ++t)
                            {
                                const long long local = ((t - st.slotBase) % sp.length + sp.length) % sp.length;
                                const long long src = sp.srcOffset + local;
                                if (local >= sp.srcFrames || src < 0 || src >= sp.pcm->frames) continue;
                                SL[t - p0] += sp.gain * sp.pcm->at(src, 0);
                                SR[t - p0] += sp.gain * sp.pcm->at(src, 1);
                            }
                    }
                }
                else
            for (const Region &rg : d.regions)
            {
                if (!rg.pcm || rg.frames <= 0) continue;
                const long long a = std::max(a0, rg.start), b = std::min(b0, rg.start + rg.frames);
                for (long long t = a; t < b; ++t)
                {
                    const long long local = t - rg.start;
                    long long src = local;
                    if (rg.loop && rg.srcFrames > 0) src %= rg.srcFrames;
                    else if (src >= rg.srcFrames) continue;
                    if (rg.reverse) src = rg.srcFrames - 1 - src; // R-EDIT-1: from the span's end
                    src += rg.srcOffset;
                    if (src < 0 || src >= rg.pcm->frames) continue; // outside the file is silence
                    const double g = rg.gain * fadeGain(local, rg.frames, rg.fadeIn, rg.fadeOut);
                    SL[t - p0] += g * rg.pcm->at(src, 0);
                    SR[t - p0] += g * rg.pcm->at(src, 1);
                }
            }
                if (b0 >= p0 + n) break;
                land(tPend);
                a0 = b0;
            }
            // R-REC-1: its input, monitored — `off` is where this piece sits in the render
            for (int i = 0; i < n && off + i < st.liveInFrames; ++i)
            {
                SL[i] += st.liveInL[(size_t)(off + i)];
                SR[i] += st.liveInR[(size_t)(off + i)];
            }
        }
        size_t firstFx = 0;
        if (d.kind == Strip::Instrument && !st.rack.empty())
        {
            firstFx = 1;
            Device &inst = *st.rack[0];
            const bool playing = !d.rack[0].bypass;
            long long cur = p0;
            // R-MIDI-2: what was played live since the last piece, at its start
            while (st.liveTail != st.liveHead)
            {
                const auto &e = st.live[(size_t)st.liveTail];
                if (e.kind == 1) inst.pitchBend(e.value);
                else if (e.kind == 2) inst.modWheel(e.value);
                else if (e.velocity > 0) inst.noteOn(e.pitch, e.velocity);
                else inst.noteOff(e.pitch);
                st.liveTail = (st.liveTail + 1) % (int)st.live.size();
            }
            // (M5) split the block at every note event — and every wheel event (R-MIDI-3) — so each starts on its
            // exact sample; at one sample a wheel before a note, so a note starts bent where its lane says
            // R-LAUNCH-1: and the session — a change due, then the slot's notes from its base, looped; while the strip is
            // the session's the arrangement's notes and wheels pass unheard
            const long long end = p0 + n;
            for (;;)
            {
                const long long tPend = st.pendKind ? std::max(st.pendAt, p0) : kNever;
                if (st.session)
                {
                    const long long upTo = std::min(end, tPend);
                    while (st.nextEvent < d.notes.size() && d.notes[st.nextEvent].at < upTo) ++st.nextEvent;
                    while (st.nextControl < d.controls.size() && d.controls[st.nextControl].at < upTo) ++st.nextControl;
                }
                const SlotPlay *sp = st.session && st.slot >= 0 ? &d.slots[(size_t)st.slot] : nullptr;
                if (sp && sp->length <= 0) sp = nullptr; // a loop of no length plays nothing (it could never advance)
                if (sp && !sp->notes.empty() && st.slotNext >= sp->notes.size()) // its notes ran out: the next loop
                {
                    st.slotBase += sp->length;
                    st.slotNext = 0;
                }
                const long long tSlot = sp && !sp->notes.empty() ? st.slotBase + sp->notes[st.slotNext].at : kNever;
                const long long tNote = !st.session && st.nextEvent < d.notes.size() ? d.notes[st.nextEvent].at : kNever;
                const long long tWheel = !st.session && st.nextControl < d.controls.size() ? d.controls[st.nextControl].at : kNever;
                const long long at = std::min(std::min(tPend, tSlot), std::min(tNote, tWheel));
                if (at >= end) break;
                if (at > cur && playing)
                {
                    Sample *io[2] = {SL + (cur - p0), SR + (cur - p0)};
                    inst.process(io, 2, (int)(at - cur));
                }
                cur = std::max(cur, at);
                if (at == tPend) { land(at); continue; } // first at its sample: a launch's sample is the slot's
                if (at == tWheel && tWheel <= tNote)
                {
                    const ControlEvent &e = d.controls[st.nextControl++];
                    if (e.kind == 0) inst.pitchBend(e.value);
                    else inst.modWheel(e.value);
                    continue;
                }
                const NoteEvent &e = at == tNote ? d.notes[st.nextEvent++] : sp->notes[st.slotNext++];
                if (e.on) inst.noteOn(e.note, e.velocity);
                else inst.noteOff(e.note);
            }
            if (cur < p0 + n && playing)
            {
                Sample *io[2] = {SL + (cur - p0), SR + (cur - p0)};
                inst.process(io, 2, (int)(p0 + n - cur));
            }
        }
        if (srcLate)
            for (int i = 0; i < n; ++i)
            {
                double a = SL[i], b = SR[i];
                st.srcDelay.step(a, b);
                L[i] += a;
                R[i] += b;
            }
        for (size_t k = firstFx; k < st.rack.size(); ++k)
        {
            if (d.rack[k].bypass)
            {
                st.bypassDelay[k].run(L, R, n); // R-MIX-17: bypassed, it still takes its time
                continue;
            }
            Sample *io[2] = {L, R};
            if (st.rack[k]->type().takesKey)
            {
                // R-MIX-15: a compressor's detector hears the strip's key (silence when nothing keys it)
                const Sample *key[2] = {st.keyL.data(), st.keyR.data()};
                if (st.keyDelay[k].length() > 0)
                {
                    // R-MIX-17: the audio reaches it late by the devices before it; so does its key
                    std::copy(st.keyL.begin(), st.keyL.begin() + n, st.kdL.begin());
                    std::copy(st.keyR.begin(), st.keyR.begin() + n, st.kdR.begin());
                    st.keyDelay[k].run(st.kdL.data(), st.kdR.data(), n);
                    key[0] = st.kdL.data();
                    key[1] = st.kdR.data();
                }
                st.rack[k]->setKey(key, 2);
            }
            st.rack[k]->process(io, 2, n);
        }
    }

    void Engine::routeStrip(size_t si, long long p0, int n, PortBuffers &out, int off)
    {
        // R-PERF-1: this strip's time, when asked
        struct Timed
        {
            bool on;
            long long &sum;
            std::chrono::steady_clock::time_point t0;
            Timed(bool o, long long &s) : on(o), sum(s), t0(o ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point()) {}
            ~Timed() { if (on) sum += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count(); }
        } timed(mTime, mStripNs[si]);
        // its fader, pan, sends, keys and output — in processing order, always (R-PERF-2)
        const Strip &d = mGraph.strips[si];
        StripState &st = *mStrips[si];
        double *L = st.inL.data(), *R = st.inR.data();
            bool keys = false;
        for (const auto &s : d.sends) keys |= s.key;
        // R-MIX-17: a delayed connection drains what it holds while nothing more goes in — what was
        // sent before a mute still arrives, in time
        auto drain = [&](const Target &to, bool key, DelayLine &dl) {
            if (dl.length() == 0) return;
            if (key) routeKey(to, mZero.data(), mZero.data(), n, 1.0, &dl);
            else route(to, mZero.data(), mZero.data(), n, 1.0, out, off, &dl);
        };
        if (d.silent && !(keys && d.keyLive))
        {
            // A muted or solo-silenced strip sends nothing anywhere.
            std::fill(st.outL.begin(), st.outL.begin() + n, 0.0);
            std::fill(st.outR.begin(), st.outR.begin() + n, 0.0);
            drain(d.out, false, st.outDelay);
            for (size_t k = 0; k < d.sends.size(); ++k) drain(d.sends[k].to, d.sends[k].key, st.sendDelay[k]);
        }
        else
        {
            // silenced by another's solo, a strip still keys: only its key sends run (R-MIX-15)
            auto runs = [&](size_t k) { return !d.silent || d.sends[k].key; };
            // a bound value ramps from A to B across the control period that began at `ramp` (R-AUTO-7)
            auto rampAt = [&](int i) { return std::min(1.0, std::max(0.0, (double)(p0 + i - st.ramp) / kControl)); };
            auto sendTo = [&](size_t k, const double *sL, const double *sR) {
                const Send &s = d.sends[k];
                DelayLine *dl = &st.sendDelay[k];
                auto deliver = [&](const double *a, const double *b, double g) {
                    if (s.key) routeKey(s.to, a, b, n, g, dl);
                    else route(s.to, a, b, n, g, out, off, dl);
                };
                if (!st.sendBound[k]) { deliver(sL, sR, s.gain); return; }
                for (int i = 0; i < n; ++i)
                {
                    const double g = st.sendA[k] + (st.sendB[k] - st.sendA[k]) * rampAt(i);
                    st.tmpL[i] = sL[i] * g;
                    st.tmpR[i] = sR[i] * g;
                }
                deliver(st.tmpL.data(), st.tmpR.data(), 1.0);
            };
            // R-MIX-20: its width (mid and side; a change ramps across the block) and its polarity — after its rack,
            // before its pre sends and fader; at their defaults nothing is touched
            if (d.invert || d.width != 1.0 || st.widthWas != 1.0 || st.signWas != 1.0)
            {
                const double s0 = st.signWas, s1 = d.invert ? -1.0 : 1.0, w0 = st.widthWas, w1 = d.width;
                for (int i = 0; i < n; ++i)
                {
                    const double f = (double)(i + 1) / n, w = w0 + (w1 - w0) * f, sign = s0 + (s1 - s0) * f;
                    const double m = 0.5 * (L[i] + R[i]), s = 0.5 * (L[i] - R[i]) * w;
                    st.wL[i] = sign * (m + s);
                    st.wR[i] = sign * (m - s);
                }
                st.widthWas = w1;
                st.signWas = s1;
                L = st.wL.data();
                R = st.wR.data();
            }
            for (size_t k = 0; k < d.sends.size(); ++k)
                if (d.sends[k].pre)
                {
                    if (runs(k)) sendTo(k, L, R);
                    else drain(d.sends[k].to, d.sends[k].key, st.sendDelay[k]);
                }
            if (st.gainBound || st.panBound)
            {
                for (int i = 0; i < n; ++i)
                {
                    const double f = rampAt(i);
                    const double g = st.gainBound ? st.gainA + (st.gainB - st.gainA) * f : d.gain;
                    const double pan = st.panBound ? st.panA + (st.panB - st.panA) * f : d.pan;
                    double gl = 1, gr = 1;
                    balancePan(pan, gl, gr);
                    st.outL[i] = L[i] * g * gl;
                    st.outR[i] = R[i] * g * gr;
                }
            }
            else
            {
                double gl = 1, gr = 1;
                balancePan(d.pan, gl, gr);
                for (int i = 0; i < n; ++i)
                {
                    st.outL[i] = L[i] * d.gain * gl;
                    st.outR[i] = R[i] * d.gain * gr;
                }
            }
            for (size_t k = 0; k < d.sends.size(); ++k)
                if (!d.sends[k].pre)
                {
                    if (runs(k)) sendTo(k, st.outL.data(), st.outR.data());
                    else drain(d.sends[k].to, d.sends[k].key, st.sendDelay[k]);
                }
            if (d.silent)
            {
                std::fill(st.outL.begin(), st.outL.begin() + n, 0.0);
                std::fill(st.outR.begin(), st.outR.begin() + n, 0.0);
                drain(d.out, false, st.outDelay);
            }
            else
                route(d.out, st.outL.data(), st.outR.data(), n, 1.0, out, off, &st.outDelay);
        }
        meter(mStripMeters[si], st.outL.data(), st.outR.data(), n);
        if (st.followed) // R-AUTO-15: the louder channel's envelope — up in 2 ms, down in 120
            for (int i = 0; i < n; ++i)
            {
                const double x = std::max(std::fabs(st.outL[i]), std::fabs(st.outR[i]));
                st.level += (x - st.level) * (x > st.level ? mLevelUp : mLevelDown);
            }
        for (int i = 0; i < n; ++i) { st.sumSq[0] += st.outL[i] * st.outL[i]; st.sumSq[1] += st.outR[i] * st.outR[i]; }
        st.counted += n;
        for (size_t k = 0; k < mCapture.size(); ++k)
            if (mCapture[k] == (int)si)
                for (int i = 0; i < n; ++i) { mCaptured[k][0][off + i] = (float)st.outL[i]; mCaptured[k][1][off + i] = (float)st.outR[i]; }
    }

    void Engine::renderPiece(long long p0, int n, PortBuffers &out, int off)
    {
        // R-FX-18 (REQ-device-12): every device told where the song is before the piece — a shaper's wobble on the grid
        {
            const Device::Transport tr = transportAt(mGraph.clock, p0);
            for (auto &st : mStrips)
                for (auto &dv : st->rack) dv->setTransport(tr);
            for (auto &dv : mMasterRack) dv->setTransport(tr);
        }
        for (auto &st : mStrips)
        {
            std::fill(st->inL.begin(), st->inL.begin() + n, 0.0);
            std::fill(st->inR.begin(), st->inR.begin() + n, 0.0);
            std::fill(st->keyL.begin(), st->keyL.begin() + n, 0.0);
            std::fill(st->keyR.begin(), st->keyR.begin() + n, 0.0);
        }
        std::fill(mMasterL.begin(), mMasterL.begin() + n, 0.0);
        std::fill(mMasterR.begin(), mMasterR.begin() + n, 0.0);

        // R-PERF-2: the strips nothing feeds do their own work first — on the pool, in any order: nothing they read is
        // written by another strip. Then, in processing order, every other strip's own work and ALL routing, so each sum
        // is added in the order one thread adds it.
        const bool ahead = mParallel && mFree.size() > 1; // this piece's decision: no mark outlives it
        if (ahead)
        {
            mPieceP0 = p0;
            mPieceN = n;
            mPieceOff = off;
            mParallel->run((int)mFree.size(), &Engine::ownWorkOf, this);
        }
        for (size_t si = 0; si < mStrips.size(); ++si)
        {
            if (!(ahead && mIsFree[si])) ownWork(si, p0, n, off);
            routeStrip(si, p0, n, out, off);
        }

        for (size_t k = 0; k < mMasterRack.size(); ++k)
        {
            if (mGraph.masterRack[k].bypass)
            {
                mMasterBypass[k].run(mMasterL.data(), mMasterR.data(), n);
                continue;
            }
            Sample *io[2] = {mMasterL.data(), mMasterR.data()};
            mMasterRack[k]->process(io, 2, n);
        }
        if (mMasterBound)
            for (int i = 0; i < n; ++i)
            {
                const double f = std::min(1.0, std::max(0.0, (double)(p0 + i - mMasterRamp) / kControl));
                const double g = mMasterA + (mMasterB - mMasterA) * f;
                mMasterL[i] *= g;
                mMasterR[i] *= g;
            }
        else
            for (int i = 0; i < n; ++i) { mMasterL[i] *= mGraph.masterGain; mMasterR[i] *= mGraph.masterGain; }
        mMasterDelay.run(mMasterL.data(), mMasterR.data(), n); // R-MIX-17: up to what reaches a port the latest
        meter(mMasterMeter, mMasterL.data(), mMasterR.data(), n);
        if (mCaptureMaster)
            for (int i = 0; i < n; ++i) { mCapturedMaster[0][off + i] = (float)mMasterL[i]; mCapturedMaster[1][off + i] = (float)mMasterR[i]; }
        if (mTapL && mTapR && off + n <= mTapCap)
            for (int i = 0; i < n; ++i) { mTapL[off + i] = (float)mMasterL[i]; mTapR[off + i] = (float)mMasterR[i]; }
        for (int p : mGraph.masterPorts) route(Target{Target::Port, p}, mMasterL.data(), mMasterR.data(), n, 1.0, out, off);
    }

    void Engine::prepare(PortBuffers &out, int maxFrames) const
    {
        out.ports.resize(mGraph.ports.size());
        for (size_t p = 0; p < mGraph.ports.size(); ++p)
        {
            out.ports[p].resize(std::max(1, mGraph.ports[p].channels));
            for (auto &ch : out.ports[p]) ch.reserve((size_t)std::max(0, maxFrames));
        }
    }

    void Engine::setStripGain(int strip, double linear)
    {
        if (strip >= 0 && strip < (int)mGraph.strips.size()) mGraph.strips[strip].gain = linear;
    }
    void Engine::setStripPan(int strip, double pan)
    {
        if (strip >= 0 && strip < (int)mGraph.strips.size()) mGraph.strips[strip].pan = pan;
    }
    void Engine::setKnob(int bind, double value)
    {
        if (bind >= 0 && bind < (int)mGraph.binds.size() && mGraph.binds[(size_t)bind].kind == Bind::Knob) mKnobTo[(size_t)bind] = value;
    }

    void Engine::setStripWidth(int strip, double width)
    {
        if (strip >= 0 && strip < (int)mGraph.strips.size()) mGraph.strips[strip].width = width;
    }
    void Engine::setStripInvert(int strip, bool invert)
    {
        if (strip >= 0 && strip < (int)mGraph.strips.size()) mGraph.strips[strip].invert = invert;
    }
    void Engine::setStripSilent(int strip, bool silent)
    {
        if (strip >= 0 && strip < (int)mGraph.strips.size()) mGraph.strips[strip].silent = silent;
    }
    void Engine::setDeviceBypass(int strip, int device, bool bypass)
    {
        auto &rack = strip < 0 ? mGraph.masterRack : (strip < (int)mGraph.strips.size() ? mGraph.strips[strip].rack : mGraph.masterRack);
        if (strip >= (int)mGraph.strips.size()) return;
        if (device >= 0 && device < (int)rack.size()) rack[device].bypass = bypass;
    }

    void Engine::render(int frames, PortBuffers &out)
    {
        // No allocation once `prepare` sized the buffers (R-PLAY-2): resize/assign within capacity.
        out.ports.resize(mGraph.ports.size());
        for (size_t p = 0; p < mGraph.ports.size(); ++p)
        {
            out.ports[p].resize(std::max(1, mGraph.ports[p].channels));
            for (auto &ch : out.ports[p]) ch.assign(std::max(0, frames), 0.0f);
        }
        if (!mCapture.empty())
            mCaptured.assign(mCapture.size(), std::vector<std::vector<float>>(2, std::vector<float>(std::max(0, frames), 0.0f)));
        if (mCaptureMaster) mCapturedMaster.assign(2, std::vector<float>(std::max(0, frames), 0.0f));
        for (auto &m : mStripMeters) m = Meter{{0, 0}, {0, 0}, {m.maxPeak[0], m.maxPeak[1]}};
        mMasterMeter = Meter{{0, 0}, {0, 0}, {mMasterMeter.maxPeak[0], mMasterMeter.maxPeak[1]}};
        for (auto &st : mStrips) { st->sumSq[0] = st->sumSq[1] = 0; st->counted = 0; }

        if (mTime) std::fill(mStripNs.begin(), mStripNs.end(), 0LL); // R-PERF-1: this render's sums
        int done = 0;
        const bool bound = !mGraph.binds.empty();
        while (done < frames)
        {
            int n = std::min(kBlock, frames - done);
            if (bound)
            {
                // pieces end on control boundaries, so every boundary is evaluated once, however time is chopped
                const int into = (int)(mPos % kControl);
                if (into == 0) evalBinds(mPos, false);
                n = std::min(n, kControl - into);
            }
            renderPiece(mPos, n, out, done);
            mPos += n;
            done += n;
        }
        for (size_t i = 0; i < mStrips.size(); ++i)
            if (mStrips[i]->counted > 0)
                for (int c = 0; c < 2; ++c)
                    mStripMeters[i].rms[c] = (float)std::sqrt(mStrips[i]->sumSq[c] / mStrips[i]->counted);
        for (auto &st : mStrips) st->liveInFrames = 0; // R-REC-1: an input is for one render
        // R-FX-17: what the devices measured, read once a render (stores into a vector sized at build)
        size_t k = 0;
        for (const Device *d : mReadingDevices)
            for (size_t r = 0; r < d->type().readings.size(); ++r) mReadingValues[k++] = d->reading((int)r);
    }
}
}
}
