// SolarisService — live sound (R-PLAY-1/2/3, R-TIME-4): the transport, the player thread on the
// clock device, and what an edit does while it plays. A gain, a pan, a mute, a solo, a device
// parameter or bypass, the master gain go to the player as lock-free messages and are heard at
// the next block; anything structural (a clip, a route, a device added) compiles a new engine on
// THIS thread and swaps it in at the same position (DR-PLAY-1).
#include "Compile.h"
#include "Engine.h"
#include "Format.h"
#include "MixLaws.h"
#include "Notation.h"
#include "Player.h"
#include "SolarisService.h"
#include "WorkerPool.h"
#include "device/Device.h"
#include <chrono>
#include <map>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <thread>

namespace arstro
{
namespace solaris
{
    using K = Command::Kind;
    namespace fs = std::filesystem;

    SolarisService::~SolarisService()
    {
        if (mMidiIn) mMidiIn->close(); // its thread first: it pushes into the queue the players drain
        stopSurface();                 // R-CTRL-2: its listener too
        mMonitor.reset();
        stopPlayer();
    }

    SolarisService::SolarisService(const SolarisService &o)
        : mHost(o.mHost), mProject(o.mProject), mOpen(o.mOpen), mPath(o.mPath), mModel(o.mModel), mOutput(o.mOutput),
          mSinks(), mPcm(o.mPcm), mOffline(o.mOffline), mPcmRate(o.mPcmRate), mAudit(o.mAudit),
          mLastRenderPeaks(o.mLastRenderPeaks), mSettings(o.mSettings), mRecents(o.mRecents), mRecentCards(o.mRecentCards),
          mRecentsStale(o.mRecentsStale), mDevices(o.mDevices), mBrowser(o.mBrowser), mPosition(o.mPosition),
          mLoopFrom(o.mLoopFrom), mLoopTo(o.mLoopTo),
          mAssist(mAssistModel, arstro::cosmo::AssistConversation::Hooks()) // a copy (a render's) runs no agent: R-AGENT-1
    {
        mPluginLive = o.mPluginLive; // R-VST-6: the same plugins answer what their parameters are
    }

    void SolarisService::stopPlayer()
    {
        if (!mPlayer) return;
        if (mPlayer->running() && mOpen)
            mPosition = beatOfSample((double)mPlayer->heard()); // R-TEMPO-1: through the map
        mPlayer.reset();
        mLaunch.clear(); // R-LAUNCH-1: a stop ends the session — the next play is the arrangement
        mCpuHeld = 0; // R-PERF-1: the next play's worst block is its own (a stop resets the transport's model itself)
        mLiveStrips.clear();
        mLiveDevices.clear();
        mLiveBinds.clear();
        mLiveReadings.clear();
        mLiveTaps.clear();
    }

    bool SolarisService::buildLive(std::unique_ptr<engine::Engine> &out, std::string &err)
    {
        CompileResult cr = compile(mProject, [this](const std::string &src) { return pcmFor(src); }, [this](const std::string &s, std::string &t, std::string &w) { return textFor(s, t, w); });
        attachPlugins(cr, mProject, PluginUse::Live); // R-VST-6: the connections outlive this engine
        auto eng = std::make_unique<engine::Engine>();
        if (!eng->build(cr.graph, err)) return false;
        mLiveStrips = cr.stripIds;
        mLiveShape = liveShape(mProject);
        for (const auto &s : cr.graph.strips)
            if (!s.slots.empty()) mLiveShape.clear(); // R-LAUNCH-1: a session's cells play patterns too — those are the graph's
        mLiveDevices = cr.devices;
        mLiveBinds = cr.bindAddresses;
        // R-FX-17: which device each reading slot is — the engine's own order (strips in order, each rack, the master)
        mLiveReadings.clear();
        auto measures = [&](const engine::DeviceDesc &d) {
            const DeviceType *t = d.make ? nullptr : DeviceRegistry::find(d.type);
            if (t && !t->readings.empty()) mLiveReadings.emplace_back(d.id, (int)t->readings.size());
        };
        for (const auto &s : cr.graph.strips)
            for (const auto &d : s.rack) measures(d);
        for (const auto &d : cr.graph.masterRack) measures(d);
        mLiveLatency.clear();
        for (const auto &d : cr.devices) mLiveLatency[d.first] = eng->deviceLatency(d.second.first, d.second.second);
        mLiveTaps.clear(); // R-UI-29
        for (const auto &d : cr.devices)
            if (auto tap = eng->deviceTap(d.second.first, d.second.second)) mLiveTaps[d.first] = std::move(tap);
        ++mLiveGen; // its live values are told apart from the engine it replaces
        out = std::move(eng);
        return true;
    }

    std::string SolarisService::liveShape(Project p)
    {
        p.macros.clear();                         // R-CTRL-3
        p.pins.clear();                           // R-LIVE-5
        for (auto &st : p.strips) st.midi.clear(); // R-MIDI-5: the router's
        for (auto &pt : p.patterns)
        {
            pt.notes.clear();
            pt.expr.clear();
            pt.length = 0.0;
            pt.scale.clear(); // (a lock on what is placed: no sound of its own)
        }
        for (auto &cl : p.clips)
            if (cl.isNotes()) cl.length = 0.0;
        return serializeProject(p);
    }

    int SolarisService::latencyOf(const DeviceNode &d)
    {
        // R-VST-6: a plugin's is its own, as it reports it
        if (d.type == "vst3")
        {
            const auto c = livePlugin(d);
            return c->offline() ? 0 : std::max(0, c->inst->latency());
        }
        // R-MIX-17: a probe of the type (made once, on this thread) set to the node's stored values
        const DeviceType *t = DeviceRegistry::find(d.type);
        if (!t) return 0;
        auto &probe = mLatencyProbes[d.type];
        if (!probe) probe = DeviceRegistry::create(d.type);
        for (size_t i = 0; i < t->params.size(); ++i)
        {
            double v = t->params[i].def;
            for (const auto &kv : d.params)
                if (kv.first == t->params[i].name) parseParam(t->params[i], kv.second, v);
            probe->setParam((int)i, v);
        }
        return probe->latency();
    }

    std::unique_ptr<IAudioOut> SolarisService::openOutput(int rate, int block, std::string &driver, std::string &err)
    {
        // R-DEV-9: the setting's driver — PipeWire not there, or linking nowhere, plays through PulseAudio (the fallback),
        // said ONCE so the user knows why the buffer is not what they asked; `settings set driver=pipewire` tries again
        driver.clear();
        mDirect = false;
        // R-DEV-11: the card itself, no sound server between — asked for, or (a host that prefers it) a USB interface
        // that is plugged in. Not there: the sound server, said once for each reason; looked for again at every opening
        const bool usb = mSettings.output.empty() || mSettings.output.find(".usb-") != std::string::npos;
        const bool prefer = mHost.preferInterface && mSettings.driver == "web" && usb && mHost.usbInterface && !mHost.usbInterface().empty();
        if (mSettings.driver == "alsa" || prefer)
        {
            std::string why = "this build has no ALSA driver";
            if (mHost.audioOutFor)
                if (auto out = mHost.audioOutFor("alsa"))
                {
                    why.clear();
                    if (out->open(mSettings.output, rate, 2, block, why)) { driver = "alsa"; mDirect = true; mAlsaSaid.clear(); return out; }
                }
            if (why != mAlsaSaid) emit(Event(Event::Kind::Info).with("text", why + " — playing through PulseAudio"));
            mAlsaSaid = why;
        }
        // R-SVC-7: "web" plays into the pages of an Arstro Remote session that listen — only `solaris-cc ntwb serve`'s
        // host has that output; the window and the CLI have no browser, so they say so once and play through PulseAudio
        if (mSettings.driver == "web" && !mWebDown)
        {
            std::string why = "this host has no browser to play into";
            if (mHost.audioOutFor)
                if (auto out = mHost.audioOutFor("web"))
                {
                    why.clear();
                    if (out->open(mSettings.output, rate, 2, block, why)) { driver = "web"; return out; }
                }
            emit(Event(Event::Kind::Info).with("text", (why.empty() ? std::string("the web output did not open") : why) + " — playing through PulseAudio"));
            mWebDown = true;
        }
        if (mSettings.driver == "pipewire" && !mPipewireDown)
        {
            std::string why = "this build has no PipeWire driver";
            if (mHost.audioOutFor)
                if (auto out = mHost.audioOutFor("pipewire"))
                {
                    why.clear();
                    if (out->open(mSettings.output, rate, 2, block, why)) { driver = "pipewire"; return out; }
                }
            emit(Event(Event::Kind::Info).with("text", (why.empty() ? std::string("PipeWire did not open") : why) + " — playing through PulseAudio"));
            mPipewireDown = true; // not tried again (a preview would wait 2 s each time) until the driver is set again
        }
        auto out = mHost.audioOut ? mHost.audioOut() : nullptr;
        if (!out || !out->open(mSettings.output, rate, 2, block, err))
        {
            if (err.empty()) err = "cannot open the output device";
            return nullptr;
        }
        driver = "pulse";
        return out;
    }

    void SolarisService::watchInterface()
    {
        // R-DEV-11: looked for once a second. Plugged in (seen twice: the system looks at it first), the live lines move
        // to it; pulled out, a song that played through it stops where it is and the live lines go back to the sound server
        if (!mHost.usbInterface || (mSettings.driver != "alsa" && !(mHost.preferInterface && mSettings.driver == "web"))) return;
        const double now = steadySeconds();
        if (now - mInterfaceAt < 1.0) return;
        const bool first = mInterfaceAt == 0.0;
        mInterfaceAt = now;
        const std::string is = mHost.usbInterface();
        if (first) { mInterface = mInterfaceNext = is; return; }
        const bool twice = is == mInterfaceNext;
        mInterfaceNext = is;
        if (is == mInterface || (!is.empty() && !twice)) return;
        const std::string was = mInterface;
        mInterface = is;
        emit(Event(Event::Kind::Info).with("text", is.empty() ? "the audio interface " + was + " was unplugged" : "the audio interface " + is + " is plugged in"));
        if (mPlayer && mPlayer->running())
        {
            if (is.empty() && mModel.transport.driver == "alsa")
            {
                std::string err;
                dispatchText("transport stop", err);
            }
        }
        else if (mMonitor) startMonitor();
    }

    void SolarisService::pump()
    {
        // R-SAFE-1: an unsaved song is written beside itself on the clock, whatever else is happening
        if (mOpen && mModel.dirty && mSettings.autosave > 0 && steadySeconds() - mLastAutosave >= mSettings.autosave) autosave();
        mAssist.pump(); // R-AGENT-1: what the agent said since the last pump, never blocking
        watchInterface(); // R-DEV-11
        // R-DEV-12: an output that takes no sound is said, once; and that it plays again
        const bool dead = mPlayer && mPlayer->running() ? mPlayer->stalled() : mMonitor && mMonitor->stalled();
        if (dead != mOutputDead && (dead || (mPlayer && mPlayer->running()) || mMonitor))
        {
            mOutputDead = dead;
            const std::string name = mSettings.output.empty() ? "the default output" : "the output " + mSettings.output;
            mModel.transport.silent = dead ? (mSettings.output.empty() ? "default" : mSettings.output) : std::string();
            refreshModel();
            emit(Event(Event::Kind::Info).with("text", dead ? name + " takes no sound — choose another one in Settings" : name + " plays again"));
        }
        watchFile(); // R-COLLAB-1: the song's file, looked at once a second — changed by someone else, synced
        if (mPreview) mPreview->collect(); // R-ROLL-7: what its thread is done with, freed here
        mModel.midiMessages = mMidiCount->load(std::memory_order_relaxed); // R-MIDI-2: the keyboard's activity
        if (mMonitor) mMonitor->collect();
        if (mMidiIn && mMidiIn->listening() != mMidiHeard) // R-MIDI-4: a device came or went
        {
            mMidiHeard = mMidiIn->listening();
            mKeysDown.clear(); // its keys are up, or their places have moved
            publishMidi();
            std::vector<MidiPort> ports;
            std::string e;
            if (mHost.listMidiInputs && mHost.listMidiInputs(ports, e)) keepMidiDevices(ports); // … and the list says so
            refreshModel();
        }
        if (mAudition)
        {
            // the preview runs on its own: its progress, and its end when it reaches it
            mModel.audition.progress = mAudition->progress();
            if (mModel.audition.playing && !mAudition->playing())
            {
                mModel.audition.playing = false;
                emit(Event(Event::Kind::AuditionChanged).with("file", mModel.audition.file).with("playing", "0"));
            }
        }
        // R-VST-6 (N26): what the plugins' editors turned becomes the song's — now, unless a command is running; and the
        // MIDI controls that moved, the transport keys pressed (R-CTRL-1)
        gatherPluginEdits();
        controlMidi();
        surfacePump(); // R-CTRL-2
        if (mDepth == 0) applyPendingEdits();
        // R-VST-6: a plugin that stopped playing (its process died, it overran) is said once, and the model shows it
        bool down = false;
        for (auto &kv : mPluginLive)
            if (kv.second->offline() && !kv.second->told)
            {
                kv.second->told = true;
                emit(Event(Event::Kind::PluginOffline).with("device", kv.first).with("why", kv.second->why()));
                down = true;
            }
        if (down) refreshModel();
        if (!mPlayer) { monitorMeters(); return; }
        mPlayer->collect();
        TransportModel &t = mModel.transport;
        t.playing = mPlayer->running();
        t.position = beatOfSample((double)mPlayer->heard()); // R-TEMPO-1: through the map
        tempoAt(t.position, t.tempo, t.tempoId);
        advanceLaunches(t.position); // R-LAUNCH-1: what was due by now has landed
        t.launched = launchedModel(t.position);
        mModel.video.time = videoTime(t.position); // R-VIDEO-1: the picture moves with the playhead
        t.latencyMs = std::round(mPlayer->latency() * 10000.0) / 10.0;
        t.swaps = mLiveGen - mPlayGen;
        // R-METER-2: while a `meters clear` is on its way to the audio thread, its holds, latches and loudness are
        // from before it — the model keeps what the clear set
        const bool fresh = !mPlayer->clearing();
        for (int c = 0; c < 2; ++c)
        {
            t.masterPeak[c] = mPlayer->peak(2 * Player::kMaxStrips + c);
            t.masterRms[c] = mPlayer->rms(2 * Player::kMaxStrips + c);
            if (fresh) t.masterHold[c] = mPlayer->hold(2 * Player::kMaxStrips + c);
        }
        t.xruns = mPlayer->xruns(); // R-DEV-5: what the device says (−1: it cannot count them)
        // R-DEV-5: every device it plays through — the clock, each follower (its drift kept for the next play), each
        // follower that would not open
        t.devices.clear();
        if (t.playing)
        {
            AudioDeviceModel c;
            c.id = mSettings.output;
            c.role = "clock";
            c.latencyMs = t.latencyMs;
            c.xruns = t.xruns;
            t.devices.push_back(c);
            for (const auto &st : mPlayer->followerStates())
            {
                AudioDeviceModel d;
                d.id = st.device;
                d.role = "follower";
                d.latencyMs = std::round(st.latency * 10000.0) / 10.0;
                d.driftPpm = std::round(st.driftPpm * 100.0) / 100.0;
                d.xruns = st.xruns;
                d.starved = st.starved;
                d.dropped = st.dropped;
                t.devices.push_back(d);
                mDriftOf[st.device] = st.driftPpm;
            }
            for (const DriftIn *in : mPlayer->driftInputs()) // an input on another device, held to the clock
            {
                const DriftIn::State st = in->state();
                AudioDeviceModel d;
                d.id = st.device;
                d.role = "input";
                d.latencyMs = std::round(st.latency * 10000.0) / 10.0;
                d.driftPpm = std::round(st.driftPpm * 100.0) / 100.0;
                d.starved = st.starved;
                t.devices.push_back(d);
                mDriftOf[st.device] = st.driftPpm;
            }
            for (const auto &kv : mFollowerDown)
            {
                AudioDeviceModel d;
                d.id = kv.first;
                d.role = "follower";
                d.problem = kv.second;
                t.devices.push_back(d);
            }
        }
        // R-PERF-1: the load, and its worst block — held a second
        t.cpu = mPlayer->cpu();
        {
            const double now = steadySeconds(), worst = mPlayer->takeCpuPeak();
            if (worst >= mCpuHeld || now - mCpuHeldAt > 1.0) { mCpuHeld = worst; mCpuHeldAt = now; }
            t.cpuPeak = (float)mCpuHeld;
        }
        if (fresh && mPlayer->takeClip(Player::kMaxStrips)) mMasterClip = true;
        if (mRecording)
        {
            // R-MIDI-2: what the keyboard played, kept as it comes
            Player::Played pl;
            while (mPlayer->takePlayed(pl))
            {
                mTaken.push_back(pl);
                if (pl.velocity > 0 && beatOfSample((double)pl.at) >= mRecordFrom - 0.5) ++t.recorded; // what will land (not a count-in's)
            }
            t.recording = true;
            t.countingIn = mPlayer->countingIn();
        } // a latch: only `meters clear` puts it out
        t.masterClip = mMasterClip;
        for (size_t i = 0; fresh && i < mLiveStrips.size() && i < (size_t)Player::kMaxStrips; ++i)
            if (mPlayer->takeClip((int)i)) mClipLatch.insert(mLiveStrips[i]);
        for (auto &s : mModel.strips)
        {
            for (size_t i = 0; i < mLiveStrips.size() && i < (size_t)Player::kMaxStrips; ++i)
                if (mLiveStrips[i] == s.id)
                    for (int c = 0; c < 2; ++c)
                    {
                        s.peak[c] = mPlayer->peak((int)(2 * i) + c);
                    s.cpu = c == 0 ? mPlayer->stripCpu((int)i) : s.cpu; // R-PERF-1
                        s.rms[c] = mPlayer->rms((int)(2 * i) + c);
                        if (fresh) s.hold[c] = mPlayer->hold((int)(2 * i) + c);
                    }
            s.clip = mClipLatch.count(s.id) > 0;
        }
        // R-METER-1: the master's loudness, as the player measured it
        if (t.playing && fresh)
        {
            Player::Loudness l;
            mPlayer->loudness(l);
            LoudnessModel &lm = mModel.loudness;
            lm.momentary = l.momentary;
            lm.shortTerm = l.shortTerm;
            lm.integrated = l.integrated;
            lm.truePeak = l.truePeak;
            lm.correlation = l.correlation;
            lm.spectrum.assign(l.spectrum.begin(), l.spectrum.end());
        }
        // R-FX-17: what each device measured, heard now, by the engine that played it
        if (!mLiveReadings.empty() && mPlayer->liveReadings(mLiveGen, mLiveReadingValues))
        {
            std::map<std::string, size_t> at;
            size_t k = 0;
            for (const auto &d : mLiveReadings) { at[d.first] = k; k += (size_t)d.second; }
            auto fill = [&](std::vector<DeviceModel> &ds) {
                for (auto &dm : ds)
                {
                    const auto it = at.find(dm.id);
                    if (it == at.end()) continue;
                    for (size_t r = 0; r < dm.readings.size() && it->second + r < mLiveReadingValues.size(); ++r)
                        dm.readings[r].value = mLiveReadingValues[it->second + r];
                }
            };
            for (auto &s : mModel.strips) fill(s.devices);
            fill(mModel.masterDevices);
        }
        // R-MIX-16: what each formula evaluated to for the block heard now, by the engine that played it
        if (!mLiveBinds.empty() && mPlayer->liveValues(mLiveGen, mLiveValues))
            for (auto &bm : mModel.bindings)
                for (size_t i = 0; i < mLiveBinds.size() && i < mLiveValues.size(); ++i)
                    if (mLiveBinds[i] == bm.address) { bm.live = mLiveValues[i]; break; }
        refreshNow(); // the automations' values follow what is heard (R-AUTO-11)
        if (!t.playing) monitorMeters();
    }

    void SolarisService::monitorMeters()
    {
        // R-LIVE-6: the song stopped, its live lines sound through the monitor (R-MIDI-6) — the levels, the load, the delay
        // and the dropouts are ITS then. The song's own loudness stays as its play left it (R-METER-1).
        TransportModel &t = mModel.transport;
        const bool on = mMonitor && mMonitor->running();
        t.monitoring = on;
        if (!on && !mMonitorMetered) return;
        mMonitorMetered = on;
        const auto read = [&](int k, float *peak, float *rms, float *hold) {
            for (int c = 0; c < 2; ++c)
            {
                peak[c] = on ? mMonitor->peak(2 * k + c) : 0.0f;
                rms[c] = on ? mMonitor->rms(2 * k + c) : 0.0f;
                hold[c] = on ? mMonitor->hold(2 * k + c) : 0.0f;
            }
        };
        read(Player::kMaxStrips, t.masterPeak, t.masterRms, t.masterHold);
        t.cpu = on ? mMonitor->cpu() : 0.0f;
        t.xruns = on ? mMonitor->xruns() : -1;
        t.latencyMs = on ? std::round(mMonitor->latency() * 10000.0) / 10.0 : 0.0;
        for (auto &s : mModel.strips)
        {
            const auto at = std::find(mMonitorStrips.begin(), mMonitorStrips.end(), s.id);
            const int i = (int)(at - mMonitorStrips.begin());
            if (at != mMonitorStrips.end() && i < Player::kMaxStrips) { read(i, s.peak, s.rms, s.hold); s.cpu = on ? mMonitor->stripCpu(i) : 0.0f; }
            else for (int c = 0; c < 2; ++c) s.peak[c] = s.rms[c] = s.hold[c] = 0.0f;
        }
        Player::Loudness l;
        if (on) mMonitor->loudness(l);
        mModel.loudness.live = on ? l.shortTerm : -144.0;
    }

    bool SolarisService::auditionCommand(const Command &c, std::string &err)
    {
        // R-EDM-9: a sample heard now, outside the song — not an edit, never in a render
        const std::string a = c.arg(0);
        if (a == "stop")
        {
            if (mAudition) mAudition->stop();
            const bool was = mModel.audition.playing;
            mModel.audition.playing = false;
            if (was) emit(Event(Event::Kind::AuditionChanged).with("file", mModel.audition.file).with("playing", "0"));
            return true;
        }
        std::string path = a;
        if (!fs::path(path).is_absolute() && !mPath.empty() && fs::exists(resolvePath(path))) path = resolvePath(path);
        auto pcm = pcmFor(path);
        if (!pcm) { err = mHost.decodeAudio ? "cannot read " + a + " as audio" : "this build has no audio decoder"; return false; }
        std::string driver;
        auto out = openOutput(mPcmRate, mSettings.bufferSize, driver, err);
        if (!out) return false;
        if (!mAudition) mAudition = std::make_unique<Auditioner>();
        mAudition->start(std::move(out), pcm, path, engine::dbToLinear(mSettings.auditionLevel), mSettings.bufferSize);
        mModel.audition = AuditionModel{path, true, 0.0};
        emit(Event(Event::Kind::AuditionChanged).with("file", path).with("playing", "1"));
        return true;
    }

    bool SolarisService::previewCommand(const Command &c, std::string &err)
    {
        // R-ROLL-7: one note through one strip's chain, outside the song — not an edit, never in a render.
        // The strip, its rack and a one-note pattern compiled into a graph of their own: the preview IS the
        // strip's sound, by the same compiler and engine as the song's, and the song's engine never knows.
        if (!requireOpen(err)) return false;
        const Strip *s = nullptr;
        for (const auto &x : mProject.strips)
            if (x.id == c.arg(0)) s = &x;
        if (!s) { err = "no strip '" + c.arg(0) + "'"; return false; }
        if (s->kind != "instrument") { err = "strip " + s->id + " (" + s->name + ") plays no notes — an instrument strip does"; return false; }
        const Rack *rk = mProject.rack(s->id);
        int pitch = 60;
        double v = 0;
        std::string nameErr;
        if (parseNumber(c.arg(1), v) && std::isfinite(v))
        {
            if (v != std::floor(v) || v < 0 || v > 127) { err = "a pitch number is a whole number 0–127, got " + c.arg(1); return false; }
            pitch = (int)v;
        }
        else if (!parsePitchName(c.arg(1), pitch, nameErr))
        {
            // the strip's kit's pad, by name
            const DeviceType *t = rk && !rk->devices.empty() ? DeviceRegistry::find(rk->devices.front().type) : nullptr;
            bool found = false;
            if (t)
                for (const auto &nn : t->noteNames)
                    if (padKey(nn.second) == padKey(c.arg(1))) { pitch = nn.first; found = true; }
            if (!found) { err = nameErr; return false; }
        }
        int vel = 100;
        if (c.has("vel"))
        {
            if (!parseNumber(c.flag("vel"), v) || v != std::floor(v) || v < 1 || v > 127) { err = "--vel is a whole number 1–127"; return false; }
            vel = (int)v;
        }
        double length = 0.5;
        if (c.has("length") && (!parseNumber(c.flag("length"), length) || !(length > 0) || length > 64)) { err = "--length is beats, > 0 and ≤ 64"; return false; }
        if (!mHost.audioOut) { err = "this build cannot play audio (no output stream)"; return false; }

        Project p;
        p.header = mProject.header;
        p.header.masterGain = 0.0;               // the strip as it reaches the master, not the master's level
        p.ports = mProject.ports;
        p.mixers = mProject.mixers;
        Strip st = *s;
        st.out.clear();                          // straight to the master: no bus, no send, no key
        st.mute = st.solo = false;
        p.strips.push_back(st);
        if (rk) p.racks.push_back(*rk);          // its instrument and its rack — the master's rack is the song's
        Pattern pt;
        pt.id = "pt_preview";
        pt.length = length;
        Note n;
        n.pitch = pitch;
        n.vel = vel;
        n.length = length;
        pt.notes.push_back(n);
        p.patterns.push_back(pt);
        Clip cl;
        cl.id = "ac_preview";
        cl.track = st.id;
        cl.pattern = pt.id;
        p.clips.push_back(cl);
        // bindings are left out: a formula may read the song's other addresses — the preview is the strip's
        // values as they stand
        CompileResult cr = compile(p, [this](const std::string &src) { return pcmFor(src); }, [this](const std::string &s, std::string &t, std::string &w) { return textFor(s, t, w); });
        attachPlugins(cr, p, PluginUse::Own); // R-VST-6: its own stream, its own instance
        auto voice = std::make_unique<NotePreview::Voice>();
        voice->engine = std::make_unique<engine::Engine>();
        if (!voice->engine->build(cr.graph, err)) return false;
        if (!mPreview) mPreview = std::make_unique<NotePreview>();
        const int block = mPreview->running() ? mPreview->block() : std::max(32, mSettings.bufferSize);
        voice->engine->prepare(voice->out, block);
        const double spb = 60.0 / mProject.header.bpm * mProject.header.sampleRate;
        voice->noteFrames = (long long)std::llround(length * spb) + voice->engine->outputLatency();
        voice->maxFrames = voice->noteFrames + 4LL * mProject.header.sampleRate; // a tail of four seconds at most
        mPreview->hear(std::move(voice));
        if (!mPreview->running())
        {
            std::string driver;
            auto out = openOutput(mProject.header.sampleRate, block, driver, err);
            if (!out) return false;
            mPreview->start(std::move(out), block);
        }
        emit(Event(Event::Kind::NotePreviewed).with("strip", s->id).with("pitch", std::to_string(pitch)));
        return true;
    }

    bool SolarisService::transportCommand(const Command &c, std::string &err)
    {
        if (c.kind == K::Audition) return auditionCommand(c, err);
        if (c.kind == K::NotePreview) return previewCommand(c, err);
        if (c.kind == K::NoteRelease)
        {
            // R-UI-25: a key let go — the preview it holds fades out; nothing held, nothing to do
            if (!requireOpen(err)) return false;
            bool found = false;
            for (const auto &x : mProject.strips) found |= x.id == c.arg(0);
            if (!found) { err = "no strip '" + c.arg(0) + "'"; return false; }
            if (mPreview) mPreview->release();
            return true;
        }
        auto announce = [this]() {
            pump();
            const bool playing = mPlayer && mPlayer->running();
            emit(Event(Event::Kind::TransportChanged).with("playing", playing ? "1" : "0")
                     .with("position", canonicalBeats(playing ? mModel.transport.position : mPosition))
                     .with("loop", mLoopTo > mLoopFrom ? canonicalBeats(mLoopFrom) + "-" + canonicalBeats(mLoopTo) : std::string("off")));
        };
        const double spb = mOpen ? 60.0 / mProject.header.bpm * mProject.header.sampleRate : 1.0;
        double x = 0;
        switch (c.kind)
        {
        case K::Wait:
        {
            if (!parseNumber(c.arg(0), x) || x < 0 || x > 3600) { err = "wait takes seconds, 0 … 3600"; return false; }
            const auto until = std::chrono::steady_clock::now() + std::chrono::duration<double>(x);
            while (std::chrono::steady_clock::now() < until)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                pump();
            }
            pump();
            return true;
        }
        case K::TransportRecord:
        {
            // R-MIDI-2: a play that keeps the armed strip's keyboard — landed at `transport stop`
            if (!requireOpen(err)) return false;
            if (mRecording) { err = "already recording — `transport stop` lands the take"; return false; }
            // R-REC-4: the line asked for is armed (by `strip arm`'s rules) — the track the user chose
            if (c.has("strip") && c.flag("strip") != mArmed)
            {
                Command arm;
                arm.kind = K::StripArm;
                arm.args = {c.flag("strip")};
                if (!inputCommand(arm, err)) return false;
            }
            // R-REC-4: with nothing armed, the song's first input line is armed — one key records
            if (mArmed.empty())
                for (const auto &st : mProject.strips)
                    if (st.kind == "audio" && !st.input.empty())
                    {
                        Command arm;
                        arm.kind = K::StripArm;
                        arm.args = {st.id};
                        if (!inputCommand(arm, err)) return false;
                        break;
                    }
            // R-LAUNCH-1: with nothing armed it records what the session plays — when the song has a grid to launch
            if (mArmed.empty() && mProject.slots.empty()) { err = "arm a strip first: `strip arm <ch>` (or launch slots of the session grid)"; return false; }
            const Strip *armed = mArmed.empty() ? nullptr : mProject.strip(mArmed);
            const bool audio = armed && armed->kind == "audio"; // R-REC-1: its input, not a keyboard
            if (audio && mPath.empty()) { err = "save the song first — a recording is written beside it"; return false; }
            if (audio && c.has("overdub")) { err = "--overdub is the keyboard's: an audio take is a clip of its own"; return false; }
            // R-REC-4: begun while the song plays it records from where the song is — no bars counted in unless asked
            double bars = mPlayer && mPlayer->running() ? 0.0 : mSettings.countIn;
            if (c.has("count-in") && (!parseNumber(c.flag("count-in"), bars) || bars < 0 || bars > 4 || bars != std::floor(bars)))
            {
                err = "--count-in is bars, 0 … 4";
                return false;
            }
            Command play;
            play.kind = K::TransportPlay;
            if (c.has("from")) play.flags = {{"from", c.flag("from")}};
            // R-TEMPO-1: the bars before the start, at the tempo there
            {
                const double beats = bars * std::max(1, std::atoi(mProject.header.sig.c_str()));
                const double from = c.has("from") && parseNumber(c.flag("from"), x) ? x : mPosition;
                mCountInFrames = mProject.tempos.empty() ? (long long)std::llround(beats * spb)
                                                         : (long long)std::llround(beats * tempoMapOf(mProject).samplesPerBeatAt(from));
            }
            if (!transportCommand(play, err)) { mCountInFrames = 0; return false; }
            if (audio)
            {
                const auto in = std::find(mPlayerInputs.begin(), mPlayerInputs.end(), mArmed);
                if (in == mPlayerInputs.end()) { const std::string why = mInputErr; stopPlayer(); err = "cannot record " + mArmed + ": " + why; return false; }
                const int k = (int)(in - mPlayerInputs.begin());
                mPlayer->setHeard(k, (int)(std::find(mLiveStrips.begin(), mLiveStrips.end(), mArmed) - mLiveStrips.begin()), monitorHears(*armed, true, true));
                mPlayer->startTake(k);
            }
            else if (armed) mPlayer->setRecording(true);
            mRecordingAudio = audio;
            mRecording = true;
            mOverdub = c.has("overdub");
            mRecordStrip = mArmed;
            mRecordFrom = mPosition;
            mTaken.clear();
            mSpans.clear(); // R-LAUNCH-1: the session's spans from here (a play starts the session afresh)
            mModel.transport.recording = true;
            mModel.transport.recorded = 0;
            return true;
        }
        case K::TransportPlay:
        {
            if (!requireOpen(err)) return false;
            if (mRecording) { err = "recording — `transport stop` lands the take first"; return false; }
            if (!mHost.audioOut) { err = "this build cannot play audio (no output stream)"; return false; }
            if (c.has("from"))
            {
                if (!parseNumber(c.flag("from"), x) || x < 0) { err = "--from must be beats ≥ 0"; return false; }
                mPosition = toTick(x);
            }
            if (c.has("clip"))
            {
                // R-ROLL-6 (amended 2026-12-03, "don't auto loop the midi"): the roll's play — from the clip's start, the
                // song sounding there and going on past its end; looped over the clip's span only with --loop. Either
                // way the song's own loop waits (a clip outside it would be thrown back into it) and returns at the stop.
                const bool looped = c.has("loop");
                const Clip *cl = nullptr;
                for (const auto &k : mProject.clips)
                    if (k.id == c.flag("clip")) cl = &k;
                if (!cl) { err = "no clip '" + c.flag("clip") + "'"; return false; }
                const double len = clipLengthBeats(mProject, *cl);
                if (len <= 0) { err = "clip '" + cl->id + "' has no length to play"; return false; }
                if (mClipLoop.empty()) { mSongLoopFrom = mLoopFrom; mSongLoopTo = mLoopTo; }
                mClipLoop = cl->id;
                mClipLooped = looped;
                mLoopFrom = looped ? cl->at : 0.0;
                mLoopTo = looped ? cl->at + len : 0.0;
                if (!c.has("from") || mPosition < cl->at || mPosition >= cl->at + len) mPosition = cl->at;
            }
            else if (c.has("loop")) { err = "--loop is --clip's: `transport loop <from> <to>` sets the song's own"; return false; }
            else endClipLoop(); // the song's play: the song's loop
            // R-TIME-7 (amended): a play that SAYS where it begins puts the time bar there; a plain play starts where it
            // stands — after a stop-here that place is temporary, and the cue stays where the user put the time bar
            if (c.has("from") || c.has("clip")) mCue = mPosition;
            mModel.transport.loopFrom = mLoopFrom;
            mModel.transport.loopTo = mLoopTo;
            mModel.transport.loopClip = mClipLooped ? mClipLoop : std::string();
            mModel.transport.playClip = mClipLoop;
            stopPlayer();
            std::unique_ptr<engine::Engine> eng;
            if (!buildLive(eng, err)) return false;
            // R-DEV-3: a port plays where this machine's settings put it — on the clock device, or on another: a
            // FOLLOWER (R-DEV-1), opened beside it and held to it (R-DEV-2)
            std::vector<Player::Route> routes;
            std::map<std::string, std::vector<Player::Route>> followRoutes;
            std::map<std::string, int> followChannels;
            const auto &ports = eng->graph().ports;
            for (size_t i = 0; i < ports.size(); ++i)
            {
                const std::string dev = mSettings.portDevice(ports[i].name);
                int channel = 0;
                for (const auto &p : mSettings.ports)
                    if (p.first == ports[i].name) channel = std::atoi(p.second.substr(p.second.rfind(':') + 1).c_str());
                if (dev.empty() || dev == mSettings.output) { routes.push_back(Player::Route{(int)i, channel}); continue; }
                followRoutes[dev].push_back(Player::Route{(int)i, channel});
                followChannels[dev] = std::max({followChannels[dev], 2, channel + ports[i].channels});
            }
            std::string driver;
            auto out = openOutput(mProject.header.sampleRate, mSettings.bufferSize, driver, err);
            if (!out) return false;
            // R-DEV-1/4: each follower through the clock's driver — one that will not open is silent and said, the song
            // plays on; then every path heard at the same moment: the slowest sets when, the clock delayed to it, each
            // follower's fill target its own delay
            mFollowerDown.clear();
            const int rate = mProject.header.sampleRate, block = mSettings.bufferSize;
            struct Opened
            {
                std::string dev;
                std::unique_ptr<IAudioOut> out;
                double latency;
            };
            std::vector<Opened> opened;
            for (const auto &kv : followRoutes)
            {
                std::unique_ptr<IAudioOut> fo = driver == "pipewire" && mHost.audioOutFor ? mHost.audioOutFor("pipewire") : (mHost.audioOut ? mHost.audioOut() : nullptr);
                std::string why;
                if (!fo || !fo->open(kv.first, rate, followChannels[kv.first], block, why))
                {
                    if (why.empty()) why = "it would not open";
                    mFollowerDown[kv.first] = why;
                    emit(Event(Event::Kind::Info).with("text", "the device " + kv.first + " did not open (" + why + ") — its ports are silent"));
                    continue;
                }
                const double lat = fo->latency();
                opened.push_back(Opened{kv.first, std::move(fo), lat});
            }
            const double clockLat = out->latency(), least = Follower::minTarget(block, block);
            double heardAt = clockLat; // seconds from render: the slowest path's
            for (const auto &o : opened) heardAt = std::max(heardAt, o.latency + least / rate);
            const int clockDelay = (int)std::llround((heardAt - clockLat) * rate);
            mModel.transport.driver = driver; // R-DEV-9: what it plays through
            stopMonitor();                    // R-MIDI-2: one consumer of the keyboard at a time — the song's player now
            mPlayer = std::make_unique<Player>();
            for (auto &o : opened)
            {
                Follower::Config fc;
                fc.device = o.dev;
                fc.rate = rate;
                fc.channels = followChannels[o.dev];
                fc.block = block;
                fc.target = std::max(least, (clockLat + (double)clockDelay / rate - o.latency) * rate);
                if (auto d = mDriftOf.find(o.dev); d != mDriftOf.end()) fc.startPpm = d->second; // locked from the start
                mPlayer->addFollower(std::make_unique<Follower>(std::move(o.out), fc), followRoutes[o.dev]);
            }
            mPlayer->setClockDelay(clockDelay);
            mPlayer->setThreads(WorkerPool::threadsFor(mSettings.threads, mSettings.cpuPercent, true)); // R-PERF-2
            if (mMidiQ) mPlayer->setMidi(mMidiQ.get(), mRouter.get()); // its table: `syncLive`, below
            attachInputs(*mPlayer, mLiveStrips, true); // R-REC-1, R-MIDI-6: every live audio line's input, beside the output
            mPlayer->setCountIn(mCountInFrames); // R-MIDI-2: a recording's count-in, else none
            mCountInFrames = 0;
            mPlayer->setLoop(mLoopTo > mLoopFrom ? (long long)std::llround(sampleOfBeat(mLoopFrom)) : 0,
                             mLoopTo > mLoopFrom ? (long long)std::llround(sampleOfBeat(mLoopTo)) : 0);
            mModel.transport.device = mSettings.output;
            mPlayer->setTempo(spb, std::max(1, std::atoi(mProject.header.sig.c_str())));
            mPlayer->setClick(mSettings.metronome, engine::dbToLinear(mSettings.metronomeLevel));
            mPlayGen = mLiveGen; // transport.swaps counts from here
            mPlayer->setMono(mMono); // R-MIX-20: the listener's mono check, kept across plays
            mPlayer->start(std::move(out), std::move(eng), routes, 2, mSettings.bufferSize, (long long)std::llround(sampleOfBeat(mPosition)), mLiveGen);
            syncLive();
            announce();
            return true;
        }
        case K::MetersClear:
        {
            // R-METER-2: the latches and holds out, the master's true peak and integrated loudness started again
            mClipLatch.clear();
            mMasterClip = false;
            if (mPlayer) mPlayer->clearMeters();
            for (auto &s : mModel.strips) { s.clip = false; s.hold[0] = s.hold[1] = 0; }
            mModel.transport.masterClip = false;
            mModel.transport.masterHold[0] = mModel.transport.masterHold[1] = 0;
            const std::vector<double> bands = mModel.loudness.spectrum;
            mModel.loudness = LoudnessModel();
            mModel.loudness.spectrum = bands; // a 300 ms view: it follows the sound, not the clear
            emit(Event(Event::Kind::MetersCleared));
            return true;
        }
        case K::TransportStop:
        {
            // R-MIDI-2: a recording's last notes, and where it stopped, before the player goes
            long long stoppedAt = 0;
            Player::Take take; // R-REC-1: an audio take — taken once the audio thread has joined, so nothing more comes
            double outLat = 0, inLat = 0;
            long long graphLat = 0;
            if (mRecording && mPlayer)
            {
                Player::Played pl;
                while (mPlayer->takePlayed(pl)) mTaken.push_back(pl);
                stoppedAt = mPlayer->heard();
                advanceLaunches(beatOfSample((double)stoppedAt)); // R-LAUNCH-1: what landed by the stop, heard
                if (mRecordingAudio)
                {
                    outLat = mPlayer->latency();
                    inLat = mPlayer->inputLatency((int)(std::find(mPlayerInputs.begin(), mPlayerInputs.end(), mRecordStrip) - mPlayerInputs.begin()));
                    graphLat = mPlayer->graphLatency();
                    if (mOpen) mPosition = beatOfSample((double)stoppedAt);
                    mPlayer->stop();
                    take = mPlayer->endTake();
                }
            }
            stopPlayer();
            endClipLoop();
            if (c.has("return")) mPosition = mCue; // R-TIME-7: back to where the time bar was put
            for (auto &s : mModel.strips) // R-METER-2: a stopped strip reads nothing — but its clip light stays lit
                for (int ch = 0; ch < 2; ++ch) s.peak[ch] = s.rms[ch] = s.hold[ch] = 0;
            mModel.transport = TransportModel();
            mModel.transport.mono = mMono; // R-MIX-20: the listener's — a stop keeps it
            mModel.transport.masterClip = mMasterClip;
            mModel.transport.position = mPosition;
            mModel.transport.cue = mCue;
            mModel.transport.loopFrom = mLoopFrom;
            mModel.transport.loopTo = mLoopTo;
            if (mRecording)
            {
                const double stopBeat = beatOfSample((double)stoppedAt);
                if (!mRecordStrip.empty() && !(mRecordingAudio ? commitAudioTake(std::move(take), outLat, inLat, graphLat, err) : commitRecording(stoppedAt, err)))
                    return false; // the take: an edit (dispatch restores on failure)
                if (!commitLaunches(stopBeat, err)) return false; // R-LAUNCH-1: and what the session played
            }
            drainMidi();
            syncLive(); // R-MIDI-2/6: the live lines are heard again, through the monitor
            announce();
            return true;
        }
        case K::TransportSeek:
        {
            if (!requireOpen(err)) return false;
            if (mRecording) { err = "recording — `transport stop` lands the take first"; return false; }
            double to = 0;
            if (!markerSpan(c.arg(0), x, to) && (!parseNumber(c.arg(0), x) || x < 0)) { err = "seek takes beats ≥ 0 or a marker (mk_1)"; return false; } // R-ARR-1
            mPosition = toTick(x);
            mCue = mPosition; // R-TIME-7: the time bar, put here
            if (mPlayer && mPlayer->running())
            {
                Player::Live m;
                m.kind = Player::Live::Seek;
                m.sample = (long long)std::llround(sampleOfBeat(mPosition));
                mPlayer->send(m);
                for (auto &kv : mLaunch) // R-LAUNCH-1: a change waiting lands at once after a jump (the engine lands it)
                    if (kv.second.pend) kv.second.at = mPosition;
            }
            announce();
            return true;
        }
        case K::TransportPunch:
        {
            // R-REC-1: what a recording keeps — the session's, as the loop
            if (!requireOpen(err)) return false;
            if (c.arg(0) == "off") mPunchFrom = mPunchTo = 0;
            else
            {
                double a = 0, b = 0;
                if (!parseNumber(c.arg(0), a) || a < 0 || !parseNumber(c.arg(1), b) || b <= a)
                { err = "transport punch <from> <to> (beats, to > from) — or `transport punch off`"; return false; }
                mPunchFrom = toTick(a);
                mPunchTo = toTick(b);
            }
            mModel.transport.punchFrom = mPunchFrom;
            mModel.transport.punchTo = mPunchTo;
            announce();
            return true;
        }
        case K::TransportMono:
        {
            // R-MIX-20: the listener's — folded at the Player's output; a render never hears it
            const std::string v = c.arg(0);
            if (v != "on" && v != "off") { err = "transport mono is on or off, got `" + v + "`"; return false; }
            mMono = v == "on";
            if (mPlayer) mPlayer->setMono(mMono);
            mModel.transport.mono = mMono;
            mOutput = std::string("mono ") + (mMono ? "on" : "off") + "\n";
            return true;
        }
        case K::TransportLoop:
        {
            if (!requireOpen(err)) return false;
            mClipLoop.clear(); // a loop set by hand is the song's: the roll's play gives way to it
            if (c.arg(0) == "off") { mLoopFrom = mLoopTo = 0; }
            else
            {
                double a = 0, b = 0;
                if (markerSpan(c.arg(0), a, b)) // R-ARR-1: a marker's section
                {
                    if (!(b > a)) { err = c.arg(0) + "'s section is empty (it is the last marker, at or past the song's end) — give it a --length"; return false; }
                }
                else if (!parseNumber(c.arg(0), a) || a < 0 || !parseNumber(c.arg(1), b) || b <= a)
                { err = "transport loop <from> <to> (beats, to > from), a marker's section (`transport loop mk_1`) — or `transport loop off`"; return false; }
                mLoopFrom = toTick(a);
                mLoopTo = toTick(b);
            }
            if (mPlayer)
                mPlayer->setLoop(mLoopTo > mLoopFrom ? (long long)std::llround(sampleOfBeat(mLoopFrom)) : 0,
                                 mLoopTo > mLoopFrom ? (long long)std::llround(sampleOfBeat(mLoopTo)) : 0);
            mModel.transport.loopFrom = mLoopFrom;
            mModel.transport.loopTo = mLoopTo;
            mModel.transport.loopClip.clear();
            mModel.transport.playClip.clear();
            announce();
            return true;
        }
        default:
            return false;
        }
    }

    void SolarisService::endClipLoop()
    {
        if (mClipLoop.empty()) return;
        mClipLoop.clear();
        mClipLooped = false;
        mLoopFrom = mSongLoopFrom;
        mLoopTo = mSongLoopTo;
        if (mPlayer)
        {
            mPlayer->setLoop(mLoopTo > mLoopFrom ? (long long)std::llround(sampleOfBeat(mLoopFrom)) : 0,
                             mLoopTo > mLoopFrom ? (long long)std::llround(sampleOfBeat(mLoopTo)) : 0);
        }
    }

    void SolarisService::followClipLoop()
    {
        if (mClipLoop.empty()) return;
        const Clip *cl = nullptr;
        for (const auto &k : mProject.clips)
            if (k.id == mClipLoop) cl = &k;
        const double len = cl ? clipLengthBeats(mProject, *cl) : 0.0;
        if (!cl || len <= 0) { endClipLoop(); return; } // the clip is gone: the song's loop again
        if (!mClipLooped) return;                       // played from, not looped: nothing to follow
        if (cl->at == mLoopFrom && cl->at + len == mLoopTo) return;
        mLoopFrom = cl->at;
        mLoopTo = cl->at + len;
        if (mPlayer)
        {
            mPlayer->setLoop((long long)std::llround(sampleOfBeat(mLoopFrom)), (long long)std::llround(sampleOfBeat(mLoopTo)));
        }
    }

    bool SolarisService::liveMessages(const Command &c, const std::vector<std::string> &strips, const std::map<std::string, std::pair<int, int>> &devices,
                                      const std::map<std::string, int> &latency, const std::vector<std::string> &binds, std::vector<Player::Live> &msgs)
    {
        bool keys = false;
        for (const auto &sd : mProject.sends) keys |= sd.sidechain;
        bool structural = false;
        auto keying = [&](const std::string &id) {
            for (const auto &sd : mProject.sends)
                if (sd.sidechain && sd.from == id) return true;
            return false;
        };
        for (const auto &f : c.fields)
        {
            // a formula this engine plays reads it: its readers move too, so it is compiled — a macro knob is not (R-CTRL-4)
            const Knob *knob = mProject.knob(f.first.substr(0, f.first.find('.')));
            if (structural || knob) continue;
            for (const auto &a : readersOf(f.first)) structural = structural || std::find(binds.begin(), binds.end(), a) != binds.end();
        }
        bool silences = false;
        for (const auto &f : c.fields)
        {
            if (structural) break;
            if (mFromPlugin.count(f.first)) continue; // R-VST-6: it came from the plugin — not sent back
            const auto dot = f.first.find('.');
            const std::string id = f.first.substr(0, dot), field = f.first.substr(dot + 1);
            if (const Knob *k = mProject.knob(id))
            {
                const auto at = std::find(binds.begin(), binds.end(), f.first);
                if (field != "value" || at == binds.end()) continue; // nothing playing follows it
                Player::Live turn;
                turn.kind = Player::Live::Knob;
                turn.device = (int)(at - binds.begin());
                turn.value = k->value;
                msgs.push_back(turn);
                continue;
            }
            Player::Live m;
            int strip = -1;
            for (size_t i = 0; i < strips.size(); ++i)
                if (strips[i] == id) strip = (int)i;
            if (id == "project" && field == "masterGain")
            {
                m.kind = Player::Live::MasterGain;
                m.value = engine::dbToLinear(mProject.header.masterGain);
            }
            else if (strip >= 0 && field == "gain")
            {
                m.kind = Player::Live::StripGain;
                m.strip = strip;
                m.value = engine::dbToLinear(stripGainDb(mProject, *mProject.strip(id))); // R-MIX-19: + its VCA's
            }
            else if (strip >= 0 && field == "pan")
            {
                m.kind = Player::Live::StripPan;
                m.strip = strip;
                m.value = mProject.strip(id)->pan;
            }
            else if (strip >= 0 && field == "width") // R-MIX-20: ramped across a block, no rebuild
            {
                m.kind = Player::Live::StripWidth;
                m.strip = strip;
                m.value = mProject.strip(id)->width / 100.0;
            }
            else if (strip >= 0 && field == "phase") // … through silence across a block
            {
                m.kind = Player::Live::StripInvert;
                m.strip = strip;
                m.value = mProject.strip(id)->phase ? 1 : 0;
            }
            else if (strip >= 0 && field == "mute" && keying(id)) { structural = true; break; } // a muted strip stops keying: compile it (R-MIX-15)
            else if (strip >= 0 && (field == "midi" || field == "monitor")) continue; // R-MIDI-5: the router's and the inputs' (`syncLive`)
            else if (strip >= 0 && (field == "mute" || field == "solo" || field == "soloSafe")) { silences = true; continue; }
            else if (const Strip *vca = mProject.strip(id); vca && vca->kind == "vca" && field == "gain")
            {
                // R-MIX-19: its members move with it — each its own plus the VCA's, as live messages; a member whose
                // gain is a formula has its offset in the engine's bind: compile it
                for (const Strip *o : mProject.stripsInOrder())
                {
                    if (o->vca != id) continue;
                    if (mProject.binding(o->id + ".gain")) { structural = true; break; }
                    for (size_t i = 0; i < strips.size(); ++i)
                        if (strips[i] == o->id)
                        {
                            Player::Live mm;
                            mm.kind = Player::Live::StripGain;
                            mm.strip = (int)i;
                            mm.value = engine::dbToLinear(stripGainDb(mProject, *o));
                            msgs.push_back(mm);
                        }
                }
                if (structural) break;
                continue;
            }
            else if (const Strip *vca = mProject.strip(id); vca && vca->kind == "vca" && field == "mute" && keys) { structural = true; break; }
            else if (const Strip *vca = mProject.strip(id); vca && vca->kind == "vca" && (field == "mute" || field == "solo")) { silences = true; continue; }
            else if (devices.count(id))
            {
                const auto where = devices.at(id);
                m.strip = where.first;
                m.device = where.second;
                const DeviceNode *d = mProject.device(id);
                if (field == "bypass") { m.kind = Player::Live::DeviceBypass; m.value = d->bypass ? 1 : 0; }
                else
                {
                    const DeviceType *t = typeOf(*d); // a plugin's, from its connection (R-VST-6)
                    const int pi = t ? t->paramIndex(field) : -1;
                    if (pi < 0 || field.size() >= sizeof m.name) { structural = true; break; }
                    // R-MIX-17: a value that moves the device's latency (a limiter's lookahead) re-plans the compensation
                    const auto was = latency.find(id);
                    if (was != latency.end() && latencyOf(*d) != was->second) { structural = true; break; }
                    double v = t->params[pi].def;
                    for (const auto &kv : d->params)
                        if (kv.first == field) parseParam(t->params[pi], kv.second, v);
                    m.kind = Player::Live::DeviceParam;
                    m.value = v;
                    std::strncpy(m.name, field.c_str(), sizeof m.name - 1);
                }
            }
            else { structural = true; break; } // a clip's time, a name, a length: compile it
            msgs.push_back(m);
        }
        if (!structural && silences)
        {
            const auto silent = silentStrips(mProject);
            for (size_t i = 0; i < strips.size(); ++i)
            {
                Player::Live m;
                m.kind = Player::Live::StripSilent;
                m.strip = (int)i;
                m.value = silent.count(strips[i]) ? 1 : 0;
                msgs.push_back(m);
            }
        }
        return structural;
    }

    void SolarisService::liveUpdate(const Command &c)
    {
        const bool bindingsTouched = mBindingsTouched;
        mBindingsTouched = false;
        if (!mPlayer || !mPlayer->running()) return;
        // the metronome follows the tempo and the bar (atomics: cheap, whatever the edit was)
        mPlayer->setTempo(60.0 / mProject.header.bpm * mProject.header.sampleRate, std::max(1, std::atoi(mProject.header.sig.c_str())));
        std::vector<Player::Live> msgs;
        bool structural = c.kind != K::Set || bindingsTouched; // a formula or a curve changed: compile it
        if (c.kind == K::MacroAdd || c.kind == K::MacroSet || c.kind == K::MacroDelete || c.kind == K::KnobSet || (c.kind == K::KnobAdd && !c.has("link")) || c.kind == K::PinAdd || c.kind == K::PinDelete) return; // R-CTRL-3: nothing an engine plays
        if (!structural) structural = liveMessages(c, mLiveStrips, mLiveDevices, mLiveLatency, mLiveBinds, msgs);
        if (!structural)
        {
            for (const auto &m : msgs)
                if (!mPlayer->send(m)) { structural = true; break; } // a full queue: let a swap carry it
            if (!structural) return;
        }
        // R-PLAY-4 (user request 2026-12-03: "when add a note during playing, don't mute the playing"): an edit that
        // changed only which notes and wheels play — a note, a lane point, a pattern's or a note clip's length, by a
        // command or by undo — hands the running engine the new lists. Its devices go on: no voice cut, no tail lost.
        if (!mLiveShape.empty() && liveShape(mProject) == mLiveShape)
        {
            CompileResult cr = compile(mProject, [this](const std::string &src) { return pcmFor(src); }, [this](const std::string &s, std::string &t, std::string &w) { return textFor(s, t, w); });
            if (cr.stripIds == mLiveStrips)
            {
                auto lists = std::make_unique<engine::NoteLists>();
                for (auto &s : cr.graph.strips)
                {
                    lists->notes.push_back(std::move(s.notes));
                    lists->controls.push_back(std::move(s.controls));
                }
                lists->end = cr.graph.end;
                Player::Live m;
                m.kind = Player::Live::Notes;
                m.notes = lists.get();
                if (mPlayer->send(m)) { lists.release(); ++mNoteSwaps; return; }
            }
        }
        std::unique_ptr<engine::Engine> eng;
        std::string err;
        if (!buildLive(eng, err))
        {
            emit(Event(Event::Kind::Error).with("why", "the edit landed but cannot be played: " + err));
            return;
        }
        Player::Live m;
        m.kind = Player::Live::Swap;
        m.engine = eng.release();
        m.generation = mLiveGen;
        if (!mPlayer->send(m)) delete m.engine;
    }
}
}
