#include "PulsarEngine.h"
#include "base/AudioConfig.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace arstro
{
namespace pulsar
{
    namespace
    {
        std::string trim(const std::string &s)
        {
            const auto a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
            return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
        }
        const DeviceType &pulsarType()
        {
            // the rate first: the library's configuration is one per process, and a device reads it when it is built
            AudioConfig &cfg = AudioConfig::instance();
            if (cfg.sampleRate() != (Sample)PulsarEngine::kRate) cfg.setSampleRate((Sample)PulsarEngine::kRate);
            cfg.setChannelCount(2);
            return *DeviceRegistry::find("pulsar");
        }
    }

    PulsarEngine::PulsarEngine(double bpm) : mType(&pulsarType()), mBpm(std::clamp(bpm, 40.0, 240.0))
    {
        mDevice = mType->create(*mType);
        for (const auto &p : mType->params) mShadow.push_back(p.clamp(p.def));
        mSamplesPerBeat = kRate * 60.0 / mBpm;
        // Solaris's warm-up: a block of silence finishes the ramps an effect starts on a write, then the reset
        Sample *io[2] = {mL.data(), mR.data()};
        mDevice->process(io, 2, kBlock);
        mDevice->reset();
    }

    double PulsarEngine::value(int i) const { return i >= 0 && i < (int)mShadow.size() ? mShadow[(size_t)i] : 0.0; }

    bool PulsarEngine::push(const Msg &m)
    {
        std::lock_guard<std::mutex> g(mWriters);
        const unsigned h = mHead.load(std::memory_order_relaxed);
        if (h - mTail.load(std::memory_order_acquire) >= (unsigned)kQueue) return false;
        mRing[h % kQueue] = m;
        mHead.store(h + 1, std::memory_order_release);
        return true;
    }

    bool PulsarEngine::set(int i, double v)
    {
        if (i < 0 || i >= (int)mShadow.size()) return false;
        v = mType->params[(size_t)i].clamp(v);
        if (!push({Msg::Param, i, v})) return false;
        mShadow[(size_t)i] = v;
        return true;
    }

    void PulsarEngine::note(int pitch, int velocity) { push({Msg::Note, std::clamp(pitch, 0, 127), (double)std::clamp(velocity, 0, 127)}); }
    void PulsarEngine::bend(double a) { push({Msg::Bend, 0, std::clamp(a, -1.0, 1.0)}); }
    void PulsarEngine::mod(double a) { push({Msg::Mod, 0, std::clamp(a, 0.0, 1.0)}); }
    void PulsarEngine::allNotesOff() { push({Msg::Panic, 0, 0.0}); }

    void PulsarEngine::setTempo(double bpm)
    {
        bpm = std::clamp(bpm, 40.0, 240.0);
        if (push({Msg::Tempo, 0, bpm})) mBpm = bpm;
    }

    bool PulsarEngine::loadPreset(const std::string &text, std::string &name, std::string &err)
    {
        std::vector<double> v;
        for (const auto &p : mType->params) v.push_back(p.clamp(p.def));
        std::string found, type;
        bool header = false;
        // REQ-device-17: a preset written before Pulsar's parameters changed (its wavetable layer) is rewritten first
        std::string migrated;
        if (mType->migrate)
        {
            std::vector<std::pair<std::string, std::string>> fields;
            std::istringstream first(text);
            std::string l;
            while (std::getline(first, l))
            {
                const std::string tl = trim(l);
                const auto eq = tl.find('=');
                if (tl.empty() || tl[0] == ';' || tl[0] == '#' || eq == std::string::npos) continue;
                fields.push_back({trim(tl.substr(0, eq)), trim(tl.substr(eq + 1))});
            }
            if (!mType->migrate(fields).empty())
                for (const auto &f : fields) migrated += f.first + " = " + f.second + "\n";
        }
        std::istringstream in(migrated.empty() ? text : migrated);
        std::string line;
        int n = 0;
        while (std::getline(in, line))
        {
            ++n;
            line = trim(line);
            if (line.empty() || line[0] == ';' || line[0] == '#') continue;
            const auto eq = line.find('=');
            if (eq == std::string::npos) { err = "line " + std::to_string(n) + ": `" + line + "` is not `<name> = <value>`"; return false; }
            const std::string key = trim(line.substr(0, eq)), val = trim(line.substr(eq + 1));
            if (key.rfind("table.", 0) == 0) continue; // a wavetable of its own (REQ-pulsar-15): Solaris's and the plugin's to hold — here `user` plays the basic table
            if (key == "arstro-preset") { header = true; continue; }
            if (key == "type") { type = val; continue; }
            if (key == "name") { found = val; continue; }
            if (key == "sample" || key == "category") continue; // a sampler's sound; the folder a browser files it under (P-UI-6)
            // whose preset it is comes first: a reverb's `mix` is not "a parameter Pulsar lacks", it is another device's
            if (!type.empty() && type != "pulsar" && type != "analog") break;
            const int i = mType->paramIndex(key);
            if (i < 0) { err = "line " + std::to_string(n) + ": Pulsar has no parameter `" + key + "`"; return false; }
            double x = 0.0;
            if (!paramFromText(mType->params[(size_t)i], val, x)) { err = "line " + std::to_string(n) + ": `" + val + "` is not a value of `" + key + "`"; return false; }
            v[(size_t)i] = x;
        }
        if (!header) { err = "not a preset: no `arstro-preset` line"; return false; }
        if (type != "pulsar" && type != "analog") { err = "a preset of `" + type + "`, not of pulsar (or of analog, whose parameters Pulsar carries)"; return false; }
        for (int i = 0; i < (int)v.size(); ++i)
            if (v[(size_t)i] != mShadow[(size_t)i]) set(i, v[(size_t)i]);
        name = found;
        return true;
    }

    std::string PulsarEngine::presetText(const std::string &name) const
    {
        std::string out = "arstro-preset = 1\ntype = pulsar\nname = " + name + "\n";
        for (size_t i = 0; i < mShadow.size(); ++i)
            if (mShadow[i] != mType->params[i].clamp(mType->params[i].def)) // as Solaris: only what was set
                out += mType->params[i].name + " = " + paramToText(mType->params[i], mShadow[i]) + "\n";
        return out;
    }

    void PulsarEngine::apply(const Msg &m)
    {
        switch (m.kind)
        {
        case Msg::Param: mDevice->setParam(m.a, m.v); break;
        case Msg::Note:
            if (m.v >= 1.0) mDevice->noteOn(m.a, (int)m.v);
            else mDevice->noteOff(m.a);
            break;
        case Msg::Bend: mDevice->pitchBend(m.v); break;
        case Msg::Mod: mDevice->modWheel(m.v); break;
        case Msg::Tempo:
            // the beat stays where it is: only its length changes from here on
            mPos = (long long)std::llround((double)mPos / mSamplesPerBeat * (kRate * 60.0 / m.v));
            mSamplesPerBeat = kRate * 60.0 / m.v;
            break;
        case Msg::Panic: mDevice->allNotesOff(); break;
        }
    }

    void PulsarEngine::render(float *out, int frames)
    {
        double peak = mLevel.load(std::memory_order_relaxed);
        for (int done = 0; done < frames;)
        {
            for (unsigned t = mTail.load(std::memory_order_relaxed), h = mHead.load(std::memory_order_acquire); t != h; ++t)
            {
                apply(mRing[t % kQueue]);
                mTail.store(t + 1, std::memory_order_release);
            }
            const int n = std::min((int)kBlock, frames - done);
            std::fill(mL.begin(), mL.begin() + n, 0.0);
            std::fill(mR.begin(), mR.begin() + n, 0.0);
            Sample *io[2] = {mL.data(), mR.data()};
            mDevice->setTransport({mPos, mSamplesPerBeat, 0.0});
            mDevice->process(io, 2, n);
            for (int i = 0; i < n; ++i)
            {
                // the device's own level, never clipped here silently: a sample past full scale is held at it
                const double l = std::clamp((double)mL[(size_t)i], -1.0, 1.0), r = std::clamp((double)mR[(size_t)i], -1.0, 1.0);
                out[2 * (done + i)] = (float)l;
                out[2 * (done + i) + 1] = (float)r;
                peak = std::max(peak * 0.99995, std::max(std::fabs(l), std::fabs(r))); // falls 20 dB in about a second
            }
            mPos += n;
            done += n;
        }
        mLevel.store(peak, std::memory_order_relaxed);
        mVoices.store(mDevice->activeVoices(), std::memory_order_relaxed);
    }
}
}
