// solaris_service tests — the tables (L1) and the REAL service driven through text lines with a
// fake decoder and WAV writer (L2) (R-SVC-1…3, R-MIX-2/3/4/7/8/9/10, R-CLIP-2/3, R-RENDER-1…3,
// R-API-1). Nothing reaches past `dispatchText`: what a test can do, the CLI and the UI can do.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "ApiDoc.h"
#include "AppModelCodec.h"
#include "Command.h"
#include "Event.h"
#include "device/Device.h"
#include "Compile.h"
#include "FaderLaw.h"
#include "Format.h"
#include "KeyCombo.h"
#include "Keymap.h"
#include "Notation.h"
#include "SolarisService.h"
#include "TrimIn.h"
#include "util/SampleText.h"
#include "Surface.h"
#include "meter/Meters.h"
#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <thread>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <cstdlib>
#include <map>
#include <new>
#include <set>
#include <sstream>
#include <string>
#include <tuple>

using namespace arstro::solaris;
namespace fs = std::filesystem;

// A counting allocator: off except inside the window a test opens, and counting only threads other than
// the test's own — the player's audio thread (R-PLAY-2: it never allocates).
static std::atomic<long> gThreadAllocs{0};
static std::atomic<bool> gCountThreads{false};
static std::thread::id gMainThread;
void *operator new(size_t n)
{
    if (gCountThreads.load(std::memory_order_relaxed) && std::this_thread::get_id() != gMainThread)
        gThreadAllocs.fetch_add(1, std::memory_order_relaxed);
    if (void *p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void *p) noexcept { std::free(p); }
void operator delete(void *p, size_t) noexcept { std::free(p); }

namespace
{
    int passed = 0;
    void pass(const char *name)
    {
        std::printf("[PASS] %s\n", name);
        ++passed;
    }
    bool contains(const std::string &s, const std::string &part) { return s.find(part) != std::string::npos; }
    // a creating command's FIRST line is its id (R-SVC-8: `made:` follows with whatever else it made)
    std::string firstLine(const std::string &s) { return s.substr(0, s.find('\n')); }

    std::string scratch()
    {
        const char *t = std::getenv("SOLARIS_TEST_DIR");
        fs::path d = t ? fs::path(t) : fs::temp_directory_path() / "solaris_service_tests";
        fs::create_directories(d);
        return d.string();
    }

    // The fake host: any path decodes to half a second of a 1 kHz sine at 0.5, except one that
    // says "missing"; written WAVs are kept in memory.
    // A clock device that keeps what it is given: frames land in `sink`, counted in `frames`
    // (read the sink only after `transport stop` has joined the player).
    struct Capture
    {
        std::vector<float> sink;
        std::atomic<long long> frames{0};
    };
    /** R-DEV-1/2/4: a device paced in REAL time on its own crystal — `ppm` off the nominal rate — that reports
     *  `latency` plus what it holds, and blocks a write while it holds more than two blocks. Every block it is given is
     *  kept with WHEN it will be heard, so a test can say when any frame it played was heard. */
    struct Paced
    {
        double ppm = 0, latency = 0;
        std::shared_ptr<std::atomic<bool>> dead; // R-DEV-12: true: it takes no sound (its driver keeps the time)
        std::string fails;             // non-empty: it will not open, saying this
        int ch = 0, rate = 0, block = 0;
        bool opened = false, started = false;
        double next = 0;               // seconds (steady): when the next frame given will start to be heard, less `latency`
        long long frames = 0, xruns = 0;
        std::vector<float> sink;       // what it played, interleaved by `ch`
        std::vector<std::pair<long long, double>> blocks; // (its first frame, when that frame is heard)
        double heardAt(long long k) const
        {
            for (size_t b = blocks.size(); b-- > 0;)
                if (blocks[b].first <= k) return blocks[b].second + (double)(k - blocks[b].first) / (rate * (1 + ppm * 1e-6));
            return -1;
        }
    };
    double steadyNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
    struct FakeOut : IAudioOut
    {
        std::shared_ptr<Capture> cap;
        const double *lat = nullptr;   // the latency it reports (R-REC-1's loopback sets one)
        std::shared_ptr<std::map<std::string, Paced>> devices; // R-DEV-1: devices paced in real time, by id
        Paced *paced = nullptr;
        std::atomic<long long> runDry{0}; // its underruns — read from any thread, as the seam says
        bool open(const std::string &dev, int rate, int ch, int block, std::string &err) override
        {
            if (devices && devices->count(dev))
            {
                paced = &(*devices)[dev];
                if (!paced->fails.empty()) { err = paced->fails; return false; }
                paced->opened = true;
                paced->ch = ch;
                paced->rate = rate;
                paced->block = block;
            }
            return true;
        }
        bool stalled() const override { return paced && paced->dead && *paced->dead; }
        bool write(const float *x, int n) override
        {
            if (paced)
            {
                Paced &p = *paced;
                if (p.dead && *p.dead) { std::this_thread::sleep_for(std::chrono::duration<double>((double)n / p.rate)); return false; }
                const double trueRate = p.rate * (1 + p.ppm * 1e-6), hold = 2.0 * p.block / trueRate;
                const double now = steadyNow();
                if (p.next < now) { if (p.started) { ++p.xruns; runDry.fetch_add(1); } p.next = now; } // it ran dry: an underrun
                while (p.next - steadyNow() > hold) std::this_thread::sleep_for(std::chrono::microseconds(100));
                p.blocks.emplace_back(p.frames, p.next + p.latency);
                p.sink.insert(p.sink.end(), x, x + (size_t)n * p.ch);
                p.frames += n;
                p.next += n / trueRate;
                p.started = true;
                return true;
            }
            cap->sink.insert(cap->sink.end(), x, x + 2 * n);
            cap->frames.fetch_add(n);
            std::this_thread::sleep_for(std::chrono::microseconds(300)); // a fast, but not runaway, device
            return true;
        }
        double latency() override
        {
            if (paced) return paced->latency + std::max(0.0, paced->next - steadyNow());
            return lat ? *lat : 0.0;
        }
        long long xruns() const override { return paced ? runDry.load() : -1; }
    };
    /** R-REC-1: a capture device. "loop": a cable from the clock device back into it — frame j read is the frame the
     *  output was given (out + in latency) × rate frames before, both counted from when it began (the one audio thread
     *  reads and writes in lock-step). "tone": a 1 kHz sine at 0.5. */
    /** R-DEV-1/2: a capture paced in REAL time on its own crystal (`ppm`): a 1 kHz tone at 0.5, landing a block at a
     *  time into a ring the reader takes from; it says what it holds and when its last block landed (`held`). */
    struct PacedIn
    {
        double ppm = 0, latency = 0;
        int block = 256;
    };
    struct FakeIn : IAudioIn
    {
        std::shared_ptr<std::map<std::string, PacedIn>> pacedIns; // R-DEV-1: by device
        const PacedIn *paced = nullptr;
        bool onCard = false; // R-DEV-13: another input of the card that is the clock
        bool onClock() const override { return onCard; }
        double t0 = 0;               // steady seconds when it opened
        long long consumed = 0;      // frames read
        long long landed(double now) const // frames landed by `now`: whole blocks
        {
            const double trueRate = rate * (1 + paced->ppm * 1e-6);
            return (long long)std::floor((now - t0) * trueRate / paced->block) * paced->block;
        }
        bool held(long long &frames, long long &lastNs, int &lastFrames) const override
        {
            if (!paced) return false;
            const double now = steadyNow(), trueRate = rate * (1 + paced->ppm * 1e-6);
            const long long l = landed(now);
            if (l <= 0) return false;
            frames = l - consumed;
            lastNs = (long long)std::llround((t0 + (double)l / trueRate) * 1e9);
            lastFrames = paced->block;
            return true;
        }
        std::shared_ptr<Capture> cap;
        std::string mode = "loop", *device = nullptr;
        bool fails = false; // R-DEV-9: a PipeWire capture that links nowhere
        double inLat = 0, outLat = 0;
        long long delay = 0, start = -1, got = 0, period = 0; // period: "steps" — a level per pass of this many frames
        int ch = 2, rate = 48000;
        bool open(const std::string &dev, int r, int channels, int, std::string &err) override
        {
            if (fails) { err = "PipeWire: the stream linked to no input within 2 s"; return false; }
            ch = channels;
            rate = r;
            onCard = dev == "card-in.input2";
            if (pacedIns && pacedIns->count(dev)) { paced = &pacedIns->at(dev); t0 = steadyNow(); }
            delay = std::llround((outLat + inLat) * r);
            if (device) *device = dev;
            return true;
        }
        int read(float *x, int n) override
        {
            if (paced) // its own crystal: what has landed, then silence
            {
                const double trueRate = rate * (1 + paced->ppm * 1e-6);
                const long long have = landed(steadyNow()) - consumed;
                const int k = (int)std::max(0LL, std::min<long long>(n, have));
                for (int i = 0; i < n; ++i)
                {
                    const float v = i < k ? (float)(0.5 * std::sin(2 * M_PI * 1000.0 * (double)(consumed + i) / trueRate)) : 0.0f;
                    for (int c = 0; c < ch; ++c) x[(size_t)i * ch + c] = v;
                }
                consumed += k;
                return k;
            }
            if (start < 0) start = cap->frames.load(); // the output frame being written as it began
            for (int i = 0; i < n; ++i)
            {
                float l = 0, r = 0;
                const long long j = start + got + i - delay;
                if (mode == "tone") l = r = (float)(0.5 * std::sin(2 * M_PI * 1000.0 * (double)(got + i) / rate));
                else if (mode == "steps" && period > 0) // R-REC-2: 0.1 the first pass HEARD, 0.2 the next … (a pass is `period`)
                    l = r = 0.1f * (float)(1 + std::max(0LL, (got + i - delay) / period));
                else if (j >= 0 && (size_t)(2 * j + 1) < cap->sink.size()) { l = cap->sink[(size_t)(2 * j)]; r = cap->sink[(size_t)(2 * j + 1)]; }
                x[(size_t)i * ch] = l;
                if (ch > 1) x[(size_t)i * ch + 1] = r;
            }
            got += n;
            return n;
        }
        double latency() override
        {
            if (paced) return paced->latency + (double)std::max(0LL, landed(steadyNow()) - consumed) / rate; // its device's, and its ring
            return inLat;
        }
    };
    /** R-DEV-9: a PipeWire stream that opens and has had three underruns — or one that links nowhere. */
    struct PipewireOut : FakeOut
    {
        bool fails = false;
        bool open(const std::string &, int, int, int, std::string &err) override
        {
            if (fails) err = "PipeWire: the stream linked to no output within 2 s";
            return !fails;
        }
        long long xruns() const override { return 3; }
    };

    /** R-MIDI-2: a keyboard the test plays: `open` hands the sink over; the test calls it as the host's thread would. */
    struct FakeMidi : IMidiIn
    {
        std::shared_ptr<std::function<void(const MidiEvent &)>> sink, surface; // R-CTRL-2: the surface's port its own
        std::vector<std::string> on;
        bool isSurface = false;
        bool open(const std::vector<std::string> &ports, std::function<void(const MidiEvent &)> s, std::string &) override
        {
            isSurface = ports.size() == 1 && ports[0] == "X-Touch";
            *(isSurface ? surface : sink) = std::move(s);
            on = ports.empty() ? std::vector<std::string>{"Keys", "Pads"} : ports;
            return true;
        }
        void close() override { *(isSurface ? surface : sink) = nullptr; }
        std::vector<std::string> listening() const override { return on; }
    };
    /** R-CTRL-2: the surface's output — every byte it was sent. */
    struct FakeMidiOut : IMidiOut
    {
        std::shared_ptr<std::vector<uint8_t>> sent;
        bool open(const std::string &port, std::string &err) override
        {
            if (port != "X-Touch") { err = "no MIDI port `" + port + "` takes output"; return false; }
            return true;
        }
        void send(const std::vector<uint8_t> &b) override { sent->insert(sent->end(), b.begin(), b.end()); }
        void close() override {}
    };

    // R-VST-6: other makers' plugins, played "elsewhere" — here in process, through the same seam. Sweet Pad sounds a
    // sine per held note at 0.4 × Level (p1, 0.5); Air Verb passes its input × 2·Gain (p7, 0.5: unity), `latency`
    // samples late and saying so. One named by `crash` fails its next block of sound (offline, "it crashed (test)"); its state is
    // its values as text; every state set is kept.
    struct PluginWorld
    {
        int started = 0, latency = 0;
        std::vector<std::string> scannedFolders; // R-VST-12: where the last scan was told to look
        std::string crash;                 // a class id
        bool liveOnMain = false;           // a block with a live budget processed on the service's thread (a warm-up would)
        bool noEmptyBlock = false;         // D-33: like Serum through yabridge, it never answers a block of no frames
        // N26: its editor — the title it was opened with; no display; what it will say on its own; what it was sent
        std::string editorTitle;
        bool noDisplay = false;
        std::vector<PluginEvent> say;
        std::vector<std::pair<uint32_t, double>> received;
        std::vector<std::string> statesSet;
    };
    class FakePlugin : public IPluginInstance
    {
    public:
        FakePlugin(std::shared_ptr<PluginWorld> w, const std::string &uid, double rate) : w(std::move(w)), uid(uid), rate(rate)
        {
            inst = uid == "0123456789ABCDEF0123456789ABCDEF";
            ps = inst ? std::vector<PluginParamInfo>{{1, "Level", "", 0.5, 0}, {2, "Tone", "%", 0.25, 0}}
                      : std::vector<PluginParamInfo>{{7, "Gain", "dB", 0.5, 0}};
            for (const auto &p : ps) values[p.id] = p.def;
            lat = inst ? 0 : this->w->latency;
            for (auto &r : ring) r.assign((size_t)lat + 1, 0.0f);
        }
        bool isInstrument() const override { return inst; }
        int latency() const override { return lat; }
        const std::vector<PluginParamInfo> &params() const override { return ps; }
        bool process(const float *const *in, float *const *out, int frames, bool reset, const PluginNote *notes, int nNotes,
                     const PluginChange *changes, int nChanges, double budget) override
        {
            if (frames > 0 && budget < 1.0 && std::this_thread::get_id() == gMainThread) w->liveOnMain = true;
            if (dead) return false;
            if (w->noEmptyBlock && frames == 0) { dead = true; return false; } // the wait runs out: offline
            if (w->crash == uid && frames > 0) { dead = true; return false; } // at a block: after its engine was built
            if (reset) held.clear();
            for (int k = 0; k < nChanges; ++k)
            {
                values[changes[k].id] = changes[k].value;
                if (frames > 0) w->received.emplace_back(changes[k].id, changes[k].value);
            }
            for (int k = 0; k < nNotes; ++k)
                if (notes[k].on) held[notes[k].pitch] = 0.0;
                else held.erase(notes[k].pitch);
            for (int i = 0; i < frames; ++i)
            {
                if (inst)
                {
                    double v = 0;
                    for (auto &h : held)
                    {
                        v += std::sin(h.second);
                        h.second += 2 * M_PI * 440.0 * std::pow(2.0, (h.first - 69) / 12.0) / rate;
                    }
                    out[0][i] = out[1][i] = (float)(0.4 * values[1] * v);
                    continue;
                }
                for (int c = 0; c < 2; ++c)
                {
                    ring[c][(size_t)at] = in[c][i];
                    out[c][i] = (float)(2.0 * values[7]) * ring[c][(size_t)((at + 1) % (lat + 1))]; // `lat` late
                }
                at = (at + 1) % (lat + 1);
            }
            return true;
        }
        bool offline() const override { return dead; }
        std::string why() const override { return dead ? "it crashed (test)" : std::string(); }
        bool openEditor(const std::string &title, std::string &err) override
        {
            if (w->noDisplay) { err = "there is no display to open it on"; return false; }
            w->editorTitle = title;
            editor = true;
            return true;
        }
        bool closeEditor(std::string &) override { editor = false; return true; }
        bool editorOpen() const override { return editor && !dead; }
        void takeEvents(std::vector<PluginEvent> &out) override
        {
            if (!editor) return; // only the one whose editor is open speaks
            for (const auto &e : w->say)
            {
                if (e.kind == PluginEvent::Perform) values[e.id] = e.value; // its editor set it
                if (e.kind == PluginEvent::EditorClosed) editor = false;
                out.push_back(e);
            }
            w->say.clear();
        }
        bool getState(std::string &s, std::string &) override
        {
            s.clear();
            for (const auto &v : values) s += std::to_string(v.first) + ":" + canonicalNumber(v.second) + ",";
            return true;
        }
        bool setState(const std::string &s, std::string &) override
        {
            w->statesSet.push_back(s);
            std::stringstream ss(s);
            std::string kv;
            while (std::getline(ss, kv, ','))
                if (kv.find(':') != std::string::npos) values[(uint32_t)std::stoul(kv)] = std::stod(kv.substr(kv.find(':') + 1));
            return true;
        }

    private:
        std::shared_ptr<PluginWorld> w;
        std::string uid;
        double rate;
        bool inst = false, dead = false, editor = false;
        int lat = 0, at = 0;
        std::vector<PluginParamInfo> ps;
        std::map<uint32_t, double> values;
        std::map<int, double> held;  // pitch → phase
        std::vector<float> ring[2];
    };

    struct Fake
    {
        std::string settings, recents; // "" = not persisted
        std::shared_ptr<PluginWorld> plugins = std::make_shared<PluginWorld>();
        std::shared_ptr<Capture> capture = std::make_shared<Capture>();
        std::shared_ptr<std::map<std::string, Paced>> devices = std::make_shared<std::map<std::string, Paced>>(); // R-DEV-1
        std::shared_ptr<std::map<std::string, PacedIn>> pacedIns = std::make_shared<std::map<std::string, PacedIn>>();
        bool canPlay = true;
        std::string pipewire;          // R-DEV-9: "" this host has no PipeWire driver, "ok" it opens, "fail" it links nowhere
        double outLatency = 0, inLatency = 0; // R-REC-1: what the clock device and the capture report
        long long inPeriod = 0;                // R-REC-2: "steps" — a pass's frames
        bool canRecord = true;
        std::string inMode = "loop", inDevice; // R-REC-1: the capture's sound; the device it was opened on
        std::shared_ptr<std::function<void(const MidiEvent &)>> midi = std::make_shared<std::function<void(const MidiEvent &)>>();
        void key(uint8_t status, uint8_t d1, uint8_t d2) const { keyFrom(0, status, d1, d2); }
        /** R-MIDI-4: from the device at that place (0 Keys, 1 Pads). */
        void keyFrom(uint8_t source, uint8_t status, uint8_t d1, uint8_t d2) const { if (*midi) (*midi)(MidiEvent{status, d1, d2, source}); }
        // R-CTRL-2: a surface on port "X-Touch" (listed only when a test asks), what it sends us and what we send it
        bool withSurface = false;
        std::shared_ptr<std::function<void(const MidiEvent &)>> surfaceIn = std::make_shared<std::function<void(const MidiEvent &)>>();
        std::shared_ptr<std::vector<uint8_t>> surfaceOut = std::make_shared<std::vector<uint8_t>>();
        void surfaceKey(uint8_t status, uint8_t d1, uint8_t d2) const { if (*surfaceIn) (*surfaceIn)(MidiEvent{status, d1, d2}); }
        std::map<std::string, std::vector<std::vector<float>>> written;
        std::map<std::string, int> bits, rates, kbps;
        std::map<std::string, std::string> formats;   // R-EXPORT-1: what each file was written as
        struct Muxed { std::string video; double startAt = 0; size_t frames = 0; int rate = 0; };
        std::map<std::string, Muxed> muxed;           // R-VIDEO-1: each picture written, and where its first frame went
        SolarisService::Host host()
        {
            SolarisService::Host h;
            h.decodeAudio = [this](const std::string &path, int rate, engine::Pcm &out, std::string &err) {
                if (contains(path, "missing")) { err = "no such file"; return false; }
                if (written.count(path)) // R-REC-2: a file this host wrote (a recording) is what it wrote
                {
                    const auto &ch = written[path];
                    out.channels = 2;
                    out.frames = (long long)ch[0].size();
                    out.samples.resize((size_t)out.frames * 2);
                    for (long long i = 0; i < out.frames; ++i)
                    {
                        out.samples[(size_t)i * 2] = ch[0][(size_t)i];
                        out.samples[(size_t)i * 2 + 1] = ch.size() > 1 ? ch[1][(size_t)i] : ch[0][(size_t)i];
                    }
                    return true;
                }
                out.channels = 2;
                out.frames = rate / 2;
                out.samples.resize((size_t)out.frames * 2);
                for (long long i = 0; i < out.frames; ++i)
                    out.samples[(size_t)i * 2] = out.samples[(size_t)i * 2 + 1] = (float)(0.5 * std::sin(2 * M_PI * 1000.0 * i / rate));
                return true;
            };
            h.writeWav = [this](const std::string &path, const std::vector<std::vector<float>> &ch, int rate, int b, std::string &) {
                written[path] = ch;
                bits[path] = b;
                rates[path] = rate;
                formats[path] = "wav";
                return true;
            };
            h.writeAudio = [this](const std::string &path, const std::vector<std::vector<float>> &ch, int rate, const std::string &f, int b,
                                  int k, std::string &) {
                written[path] = ch;
                bits[path] = b;
                rates[path] = rate;
                kbps[path] = k;
                formats[path] = f;
                return true;
            };
            // R-VIDEO-1: a picture is any .mp4/.mov/.mkv not named "gone" — ten seconds, 1280×720 at 25 frames a second
            h.probeVideo = [](const std::string &path, VideoInfo &vi, std::string &err) {
                const bool pic = contains(path, ".mp4") || contains(path, ".mov") || contains(path, ".mkv");
                if (!pic || contains(path, "gone")) { err = pic ? "no such file" : "it has no picture"; return false; }
                vi.duration = 10.0;
                vi.width = 1280;
                vi.height = 720;
                vi.fps = 25.0;
                return true;
            };
            h.muxVideo = [this](const std::string &video, double startAt, const std::vector<std::vector<float>> &mix, int rate, const std::string &out,
                                std::string &) {
                muxed[out] = Muxed{video, startAt, mix[0].size(), rate};
                written[out] = mix;
                return true;
            };
            h.listDir = [](const std::string &path, std::vector<BrowserEntry> &out, std::string &err) {
                if (contains(path, "nowhere")) { err = "no such folder"; return false; }
                out = {BrowserEntry{"kick.wav", path + "/kick.wav", "audio"}, BrowserEntry{"Loops", path + "/Loops", "dir"},
                       BrowserEntry{"notes.txt", path + "/notes.txt", "other"}, BrowserEntry{"a.slp", path + "/a.slp", "song"}};
                return true;
            };
            h.listDevices = [](std::vector<DeviceInfo> &out, std::string &) {
                out = {DeviceInfo{"card_a", "Speakers", "out", 2, 48000}, DeviceInfo{"card_b", "Headphones", "out", 2, 44100},
                       DeviceInfo{"mic", "Mic", "in", 1, 48000}};
                return true;
            };
            h.settingsPath = settings;
            h.recentsPath = recents;
            h.presetsPath = scratch() + "/presets/user";       // R-PRESET-1: never the machine's own folders
            h.factoryPresetsPath = scratch() + "/presets/factory";
            h.templatesPath = scratch() + "/templates/user";   // R-PRESET-2: likewise
            h.factoryTemplatesPath = scratch() + "/templates/factory";
            h.libraryPath = scratch() + "/library";                 // R-PRESET-3: likewise
            h.pluginsPath = scratch() + "/plugins";                 // R-VST-6: likewise — and a scan that finds two, one bundle broken
            h.defaultPluginFolders = [] { return std::vector<std::string>{"/home/me/.vst3", "/usr/lib/vst3"}; }; // R-VST-12
            h.scanPlugins = [w = plugins](const std::vector<std::string> &folders, std::vector<PluginModel> &out, std::vector<std::string> &problems, std::string &) {
                w->scannedFolders = folders;
                out = {PluginModel{"0123456789ABCDEF0123456789ABCDEF", "Sweet Pad", "Acme", "instrument", "/vst3/Sweet.vst3"},
                       PluginModel{"FEDCBA9876543210FEDCBA9876543210", "Air Verb", "Acme", "effect", "/vst3/Air.vst3"}};
                problems = {"Broken.vst3: the plugin crashed while being read (Aborted)"};
                return true;
            };
            h.loadPlugin = [w = plugins](const std::string &bundle, const std::string &uid, double rate, int, std::string &err) -> std::unique_ptr<IPluginInstance> {
                if (contains(bundle, "Gone")) { err = bundle + " is not a module directory."; return nullptr; }
                ++w->started;
                return std::make_unique<FakePlugin>(w, uid, rate);
            };
            if (canPlay)
                h.audioOut = [this] {
                    auto o = std::make_unique<FakeOut>();
                    o->cap = capture;
                    o->lat = &outLatency;
                    o->devices = devices;
                    return std::unique_ptr<IAudioOut>(std::move(o));
                };
            if (canRecord)
                h.audioIn = [this] {
                    auto i = std::make_unique<FakeIn>();
                    i->cap = capture;
                    i->mode = inMode;
                    i->inLat = inLatency;
                    i->outLat = outLatency;
                    i->period = inPeriod;
                    i->device = &inDevice;
                    i->pacedIns = pacedIns;
                    return std::unique_ptr<IAudioIn>(std::move(i));
                };
            h.audioInFor = [this](const std::string &driver) -> std::unique_ptr<IAudioIn> { // R-DEV-9: a capture through PipeWire
                if (driver != "pipewire" || pipewire.empty() || !canRecord) return nullptr;
                auto i = std::make_unique<FakeIn>();
                i->cap = capture;
                i->mode = inMode;
                i->device = &inDevice;
                i->fails = pipewire == "fail";
                return i;
            };
            h.listMidiInputs = [this](std::vector<MidiPort> &out, std::string &) {
                out = {MidiPort{"Keys", "Keys"}, MidiPort{"Pads", "Pads"}};
                if (withSurface) out.push_back(MidiPort{"X-Touch", "X-Touch"});
                return true;
            };
            h.midiIn = [this] {
                auto m = std::make_unique<FakeMidi>();
                m->sink = midi;
                m->surface = surfaceIn;
                return std::unique_ptr<IMidiIn>(std::move(m));
            };
            h.midiOut = [this] {
                auto m = std::make_unique<FakeMidiOut>();
                m->sent = surfaceOut;
                return std::unique_ptr<IMidiOut>(std::move(m));
            };
            h.audioOutFor = [this](const std::string &driver) -> std::unique_ptr<IAudioOut> {
                if (driver != "pipewire" || pipewire.empty()) return nullptr;
                auto o = std::make_unique<PipewireOut>();
                o->cap = capture;
                o->fails = pipewire == "fail";
                return o;
            };
            return h;
        }
    };

    struct Run
    {
        Fake fake;
        SolarisService svc;
        std::vector<std::string> events;
        Run() : Run(std::string(), std::string()) {}
        Run(const std::string &settings, const std::string &recents) : fake{settings, recents}, svc(fake.host())
        {
            svc.subscribe([this](const Event &e) { events.push_back(formatEvent(e)); });
        }
        std::string ok(const std::string &line)
        {
            std::string err;
            if (!svc.dispatchText(line, err)) std::printf("    refused `%s`: %s\n", line.c_str(), err.c_str());
            assert(err.empty());
            return svc.output();
        }
        std::string no(const std::string &line)
        {
            std::string err;
            const bool okay = svc.dispatchText(line, err);
            if (okay) std::printf("    accepted `%s` (expected a refusal)\n", line.c_str());
            assert(!okay && !err.empty());
            return err;
        }
        std::string text() const { return serializeProject(*svc.project()); }
        const StripModel *strip(const std::string &id) const
        {
            for (const auto &s : svc.model().strips)
                if (s.id == id) return &s;
            return nullptr;
        }
        const ClipModel *clip(const std::string &id) const
        {
            for (const auto &c : svc.model().clips)
                if (c.id == id) return &c;
            return nullptr;
        }
    };

    std::string freshSong(const std::string &name)
    {
        const std::string p = scratch() + "/" + name + ".slp";
        fs::remove(p);
        return p;
    }
}

// ── L1: the tables ───────────────────────────────────────────────────────────────────────────

static void test_grammar_table_parses_and_rejects()
{
    std::set<std::string> verbs;
    for (const auto &s : commandSpecs())
    {
        assert(verbs.insert(s.verb).second);                         // one row per verb
        assert(!s.summary.empty() && s.requirement.rfind("R-", 0) == 0);
    }
    std::string err;
    Command c = parseCommand("clip add --src \"my kick.wav\" --at=4 --lane ln_1", err);
    assert(err.empty() && c.kind == Command::Kind::ClipAdd && c.flag("src") == "my kick.wav" && c.flag("at") == "4");
    assert(formatCommand(c) == "clip add --src \"my kick.wav\" --at 4 --lane ln_1");
    c = parseCommand("send add ch_2 --to ch_1 --pre", err);
    assert(err.empty() && c.has("pre") && c.arg(0) == "ch_2");
    c = parseCommand("set ch_2.gain=-3 dv_1.filter.cutoff=800", err);
    assert(err.empty() && c.fields.size() == 2 && c.fields[1].first == "dv_1.filter.cutoff");
    parseCommand("strp add", err);
    assert(contains(err, "unknown command") && contains(err, "strip add"));
    parseCommand("clip add --sorce a.wav", err);
    assert(contains(err, "does not take --sorce") && contains(err, "--src"));
    parseCommand("send add ch_2 --pre=1", err);
    assert(contains(err, "is a switch"));
    parseCommand("clip add --src", err);
    assert(contains(err, "needs a value"));
    parseCommand("route", err);
    assert(contains(err, "too few arguments"));
    parseCommand("set gain", err);
    assert(contains(err, "expected <address>=<value>"));
    c = parseCommand("   # a comment", err);
    assert(err.empty() && c.kind == Command::Kind::None);
    pass("the grammar is a table: each verb once; unknown verbs and flags refused with the nearest (R-SVC-3)");
}

static void test_event_and_model_tables()
{
    std::set<std::string> names;
    for (const auto &e : eventSpecs()) assert(names.insert(e.name).second);
    Event e(Event::Kind::ParamsChanged);
    e.with("address", "ch_2.gain").with("value", "-3.0");
    assert(formatEvent(e) == "[evt] params.changed address=ch_2.gain value=-3.0");
    std::set<std::string> paths;
    for (const auto &f : appModelFields()) assert(paths.insert(f.path).second);
    pass("event names unique; an event formats as its log line");
}

// R-AGENT-1/2: the conversation is the service's; the process is a host's — here a fake one.
namespace
{
    struct FakeAgent : arstro::cosmo::IAssistant
    {
        std::vector<arstro::cosmo::AssistOutput> queued;
        arstro::cosmo::AssistLaunch launched;
        std::vector<std::string> *heard = nullptr;
        bool start(const arstro::cosmo::AssistLaunch &l, std::string &) override
        {
            launched = l;
            queued.push_back({arstro::cosmo::AssistOutput::Kind::Ready, "Fake Agent"});
            return true;
        }
        bool send(const std::string &text, std::string &) override
        {
            if (heard) heard->push_back(text);
            queued.push_back({arstro::cosmo::AssistOutput::Kind::Tool, "solaris_run clip add --instrument drumfactory"});
            queued.push_back({arstro::cosmo::AssistOutput::Kind::Text, "Added a drum clip."});
            queued.push_back({arstro::cosmo::AssistOutput::Kind::Done, ""});
            return true;
        }
        void stop() override {}
        void poll(std::vector<arstro::cosmo::AssistOutput> &out) override { out.insert(out.end(), queued.begin(), queued.end()); queued.clear(); }
        std::string name() const override { return "Fake Agent"; }
    };
}

static void test_the_users_agent_is_a_conversation_the_service_keeps()
{
    Run r;
    // no runner: refused, and it says where one is
    assert(r.no("assist start").find("the window can") != std::string::npos);
    assert(r.svc.model().assist.state == "off");

    std::vector<std::string> heard;
    arstro::cosmo::AssistLaunch seen;
    r.svc.setAssistantFactory([&] {
        auto a = std::make_unique<FakeAgent>();
        a->heard = &heard;
        return std::unique_ptr<arstro::cosmo::IAssistant>(std::move(a));
    });
    r.ok("settings set agent=acp:demo agentAllowAll=on");
    assert(r.svc.model().settings.agent == "acp:demo");
    r.no("settings set agentAllowAll=maybe");
    r.ok("project new " + freshSong("agent"));
    r.events.clear();
    r.ok("assist send make a beat please"); // starts the agent first
    r.svc.pump();
    r.svc.pump();
    const auto &a = r.svc.model().assist;
    assert(a.state == "ready" && a.agent == "Fake Agent");
    assert(heard.size() == 1 && heard[0] == "make a beat please");
    assert(a.messages.size() >= 3);
    assert(a.messages[0].role == "user" && a.messages[0].text == "make a beat please");
    bool tool = false, reply = false;
    for (const auto &m : a.messages)
    {
        tool = tool || (m.role == "tool" && m.text.find("clip add") != std::string::npos);
        reply = reply || (m.role == "agent" && m.text == "Added a drum clip.");
    }
    assert(tool && reply);
    bool sawState = false, sawMsg = false;
    for (const auto &e : r.events)
    {
        sawState = sawState || e.rfind("[evt] assist.state state=ready agent=", 0) == 0;
        sawMsg = sawMsg || e == "[evt] assist.message role=agent text=\"Added a drum clip.\"";
    }
    assert(sawState && sawMsg);
    // the conversation is not the song: it survives a model rebuild, is absent from a stable dump, and is no edit
    r.ok("set ch_1.gain=-3");
    assert(r.svc.model().assist.messages.size() == a.messages.size());
    assert(r.ok("state print --json --stable").find("\"assist\"") == std::string::npos);
    assert(r.ok("state print --json").find("\"assist\"") != std::string::npos);
    r.ok("assist stop");
    assert(r.svc.model().assist.state == "off");
    r.ok("assist stop"); // nothing to stop is not a refusal
    pass("the user's agent: refused with no runner; send starts it; tool calls and the reply are messages and events; settings carry the agent; not in a stable dump (R-AGENT-1/2)");
}

// ── L2: the real service ─────────────────────────────────────────────────────────────────────

static void test_a_new_song_has_its_mixers_and_round_trips()
{
    Run r;
    const std::string path = freshSong("new");
    r.ok("project new " + path + " --bpm 128 --name \"Night Drive\"");
    const AppModel &m = r.svc.model();
    assert(m.screen == "project" && m.projectName == "Night Drive" && m.bpm == 128.0 && !m.dirty);
    assert(m.mixers.size() == 2 && m.mixers[0].name == "Sources" && m.mixers[1].name == "Buses");
    assert(m.mixers[1].strips == std::vector<std::string>{"ch_1"} && r.strip("ch_1")->name == "Main" && r.strip("ch_1")->out == "master");
    assert(r.no("project new " + path) == path + " already exists — open it, or choose another name");
    const std::string before = r.text();
    r.ok("project close");
    assert(r.svc.model().screen == "home" && !r.svc.project());
    r.ok("project open " + path);
    assert(r.text() == before);
    assert(r.no("strip add --kind synth") == "--kind must be audio, instrument, bus or vca"); // R-MIX-19 added vca
    assert(contains(r.no("project new " + freshSong("x") + " --bpm 5"), "--bpm"));
    pass("project new: Sources, Buses with Main → master; saved, closed, reopened byte-identical");
}

static void test_every_sample_file_gets_its_own_strip()
{
    Run r;
    r.ok("project new " + freshSong("samples"));
    assert(r.ok("clip add --src kick.wav --at 0") == "ac_1\nmade: strip=ch_2 lane=ln_1\n");
    const StripModel *kick = r.strip("ch_2");
    assert(kick && kick->name == "kick" && kick->kind == "audio" && kick->mixer == "mx_1" && kick->out == "ch_1"); // Sources → Main
    assert(r.clip("ac_1")->lane == "ln_1" && r.svc.model().lanes[0].name == "kick");
    r.ok("clip add --src hat.wav --at 1");
    assert(r.strip("ch_3") && r.strip("ch_3")->name == "hat");          // a new file: a new strip
    r.ok("clip add --src kick.wav --at 4 --lane ln_2");
    assert(r.clip("ac_3")->track == "ch_2" && r.svc.model().strips.size() == 3); // the same file: the same strip
    assert(r.strip("ch_2")->clipCount == 2 && r.strip("ch_2")->fromLanes == std::vector<std::string>({"ln_1", "ln_2"}));
    assert(r.strip("ch_1")->fromStrips == std::vector<std::string>({"ch_2", "ch_3"}));        // fed by (R-MIX-8)
    assert(std::fabs(r.clip("ac_1")->length - 0.5 * 120 / 60) < 1e-9);                       // half a second at 120 bpm = 1 beat
    assert(contains(r.no("clip add --src missing.wav"), "cannot read missing.wav"));
    assert(contains(r.no("clip add --strip ch_2"), "notes need an instrument strip"));
    assert(r.no("clip add --at 3") == "clip add needs --src <file> (audio), --strip <instrument strip>, --lane <an instrument's track> or --instrument <type> (notes)");
    pass("every sample file gets its own strip on Sources → Main; the same file reuses it; fed-by is computed (R-MIX-2/3/8)");
}

static void test_an_instrument_drop_is_one_command_and_a_refusal_says_nothing_changed()
{
    Run r;
    r.ok("project new " + freshSong("instdrop"));
    r.events.clear();
    assert(r.ok("clip add --instrument drumfactory --at 2 --length 4") ==                  // what dropping "Drum Factory" sends
           "ac_1\nmade: strip=ch_2 device=dv_1 pattern=pt_1 lane=ln_1\n");          // R-SVC-8: everything made is said
    const StripModel *d = r.strip("ch_2");
    assert(d && d->kind == "instrument" && d->name == "Drum Factory" && d->mixer == "mx_1" && d->out == "ch_1");
    assert(d->devices.size() == 1 && d->devices[0].type == "drumfactory");
    const ClipModel *c = r.clip("ac_1");
    assert(c && c->track == "ch_2" && c->kind == "note" && c->at == 2.0 && c->length == 4.0 && c->lane == "ln_1");
    // …and each made node is announced (R-SVC-8)
    assert(r.events.size() == 5 && contains(r.events[0], "what=strip.added node=ch_2") && contains(r.events[1], "what=device.added node=dv_1") &&
           contains(r.events[2], "what=pattern.added node=pt_1") && contains(r.events[3], "what=lane.added node=ln_1") &&
           contains(r.events[4], "what=clip.added node=ac_1"));

    const std::string before = r.text();
    r.events.clear();
    assert(contains(r.no("clip add --instrument flute"), "`flute` is not an instrument (instruments: pulsar drumfactory"));
    assert(contains(r.no("clip add --instrument pulsar --strip ch_2"), "without --src or --strip"));
    assert(contains(r.no("clip add --instrument pulsar --length -1"), "--length"));   // the strip was made, then the clip refused
    assert(r.text() == before && r.events.size() == 3);                                // three rejections, no change
    r.ok("clip add --src kick.wav");
    r.events.clear();
    assert(contains(r.no("clip add --src snare.wav --in -1"), "--in"));              // likewise: a new strip, then a refusal
    for (const auto &e : r.events) assert(!contains(e, "project.changed"));            // nothing said it changed…
    assert(r.svc.model().strips.size() == 3);                                           // …and nothing did
    // a strip's colour is its own or comes from its id, so one deleted recolours nobody else
    const int kick = r.strip("ch_3")->colour;
    assert(kick >= 0 && r.strip("ch_2")->colour != kick);
    r.ok("strip delete ch_2 --with-clips");
    assert(r.strip("ch_3")->colour == kick);
    pass("clip add --instrument: a new instrument strip and an empty note clip in ONE command; a refused edit emits no change (R-BROWSE-3)");
}

static void test_a_relative_src_is_found_in_the_songs_folder()
{
    Run r;
    const std::string dir = scratch() + "/relsong";
    fs::remove_all(dir);
    fs::create_directories(dir + "/samples");
    std::ofstream(dir + "/samples/snare.wav") << "x";                   // the fake decoder reads any path that exists or not
    r.ok("project new " + dir + "/song.slp");
    r.ok("clip add --src " + dir + "/samples/snare.wav");
    assert(r.clip("ac_1")->src == "samples/snare.wav");                 // stored relative to the song
    r.ok("clip add --src samples/snare.wav --at 4");                    // what the browser's Song tab hands back
    assert(r.clip("ac_2")->track == r.clip("ac_1")->track);            // the SAME file: the same strip
    assert(r.svc.model().strips.size() == 2 && r.svc.model().deviceTypes.size() == arstro::DeviceRegistry::types().size() && r.svc.model().deviceTypes[0].kind == "instrument");
    pass("a relative src names a file in the song's folder first — the Song tab re-places a sound with one `clip add`");
}

static void test_note_move_and_quantize_edit_the_pattern()
{
    Run r;
    r.ok("project new " + freshSong("roll"));
    r.ok("clip add --instrument drumfactory --at 0 --length 4");                     // ch_2, pt_1
    r.ok("note add pt_1 --pitch 36 --at 0");
    r.ok("note add pt_1 --pitch 38 --at 1 --length 0.5 --vel 90");
    // one gesture, one line: move in time and pitch, resize, re-velocity
    r.ok("note move pt_1 --pitch 38 --at 1 --to-pitch 40 --to-at 1.5");
    r.ok("note move pt_1 --pitch 40 --at 1.5 --length 1 --vel 120");
    const auto &n = r.svc.model().patterns[0].notes;
    assert(n.size() == 2 && n[1].pitch == 40 && n[1].at == 1.5 && n[1].length == 1.0 && n[1].vel == 120);
    assert(contains(r.no("note move pt_1 --pitch 40 --at 1.5 --to-pitch 36 --to-at 0"), "a note is already at 36"));
    assert(contains(r.no("note move pt_1 --pitch 41 --at 1.5 --length 2"), "no note 41"));
    assert(contains(r.no("note move pt_1 --pitch 40 --at 1.5"), "needs --to-pitch, --to-at, --length, --vel and/or --chance"));
    // quantize: onto the grid; swing pushes every second step late; notes landing together merge
    r.ok("note add pt_1 --pitch 42 --at 0.27");
    r.ok("note add pt_1 --pitch 42 --at 0.49");
    r.ok("note add pt_1 --pitch 42 --at 0.51 --vel 127");
    r.ok("pattern quantize pt_1 --grid 0.25 --swing 0.5");
    std::vector<double> hats;
    int loud = 0;
    for (const auto &x : r.svc.model().patterns[0].notes)
        if (x.pitch == 42) { hats.push_back(x.at); loud = std::max(loud, x.vel); }
    // 0.27 → step 1 (odd, +0.125) = 0.375; 0.49 and 0.51 → step 2 (even) = 0.5, merged, the louder kept
    assert(hats == std::vector<double>({0.375, 0.5}) && loud == 127);
    assert(contains(r.no("pattern quantize pt_1 --swing 0.9"), "--swing must be 0 to 0.75"));
    // what a piano roll needs: the pattern's strip and instrument
    const auto &m = r.svc.model();
    const auto &pm = m.patterns[0];
    assert(pm.strip == "ch_2" && pm.instrument == "drumfactory");
    pass("note move: one line moves, resizes, re-velocities, refused onto a note; pattern quantize with swing merges collisions; the pattern names its strip and instrument (R-ROLL-2/4)");
}

static void test_strip_relink_moves_every_clip_in_one_edit()
{
    Run r;
    r.ok("project new " + freshSong("relink"));
    r.ok("clip add --instrument pulsar --at 0 --length 4");                 // ch_2
    r.ok("clip duplicate " + r.svc.model().clips[0].id);                    // a second clip, linked
    r.ok("strip add --kind instrument --instrument pulsar --name Lead");     // ch_3: the new line
    r.ok("strip add --kind bus --name Verb");                               // ch_4
    r.ok("strip add --kind audio --name Vox");                              // ch_5
    assert(r.ok("strip relink ch_2 --to ch_3") == "2\n");
    for (const auto &c : r.svc.model().clips) assert(c.track == "ch_3");
    assert(r.svc.model().patterns[0].strip == "ch_3");
    assert(contains(r.no("strip relink ch_3 --to ch_4"), "a bus plays no clips"));
    assert(contains(r.no("strip relink ch_3 --to ch_5"), "need an instrument strip"));
    assert(contains(r.no("strip relink ch_2 --to ch_3"), "has no clips to move"));
    assert(contains(r.no("strip relink ch_3 --to ch_3"), "already play through"));
    assert(contains(r.no("strip relink ch_3 --to ch_9"), "no strip `ch_9`"));
    assert(contains(r.no("strip relink ch_3"), "needs --to"));
    // ONE edit: one undo puts every clip back
    assert(r.ok("undo") == "strip relink ch_2\n");
    for (const auto &c : r.svc.model().clips) assert(c.track == "ch_2");
    pass("strip relink: every clip of a strip to another line in one edit (one undo); refused onto a bus, across kinds, onto itself, with nothing to move (R-MIX-14)");
}

static void test_a_sidechain_key_goes_forward_to_a_strip()
{
    // R-MIX-15: a key's routing rules, audited and saved — no built-in device listens to a key since R-INST-16
    // (the compressor went with the other effects), so a key is said to duck nothing
    Run r;
    const std::string song = freshSong("sidechain");
    r.ok("project new " + song + " --bpm 120");
    r.ok("clip add --instrument drumfactory --at 0 --length 8");                       // ch_2: the kick, first in order
    r.ok("clip add --src tone.wav --at 0 --length 8");                           // ch_3: the "bass"
    // a key goes forward in processing order, to a strip — never back, never to the master
    assert(contains(r.no("send add ch_3 --to ch_2 --sidechain"), "a sidechain key can only go to a strip LATER in processing order"));
    assert(contains(r.no("send add ch_2 --to master --sidechain"), "must go to a strip"));
    assert(r.ok("send add ch_2 --to ch_3 --sidechain --pre") == "sd_1\n");
    assert(contains(r.ok("audit"), "sidechain sd_1 keys ch_3, where no device listens to a key"));
    for (const auto &st : r.svc.model().strips)
        if (st.id == "ch_2") assert(st.sends[0].sidechain && std::find(st.keyTargets.begin(), st.keyTargets.end(), "ch_3") != st.keyTargets.end());
    r.ok("project save");
    std::ifstream in(song);
    std::stringstream ss;
    ss << in.rdbuf();
    assert(contains(ss.str(), "#asend id=sd_1 from=ch_2 to=ch_3 gain=0.0 pre=true sidechain=true"));
    assert(r.ok("get sd_1.sidechain") == "true\n");
    assert(contains(r.no("send add ch_3 --to ch_2"), "ch_3 (tone, on Sources) send sd_2 → ch_2 (Drum Factory, on Sources): a strip can only feed a strip LATER in processing order"));
    pass("sidechain: a key goes forward to a strip, never back nor to the master; audited as ducking nothing (no device listens); saved (R-MIX-15)");
}

static void test_undo_and_redo_every_edit()
{
    Run r;
    const std::string song = freshSong("undo");
    r.ok("project new " + song);
    const std::string empty = r.text();
    r.ok("clip add --instrument drumfactory --at 0 --length 4");                        // step 1
    const std::string withDrums = r.text();
    for (const char *g : {"-1", "-2", "-3"}) r.ok(std::string("set ch_2.gain=") + g); // a fader dragged: ONE step
    const std::string dragged = r.text();
    r.ok("set ch_2.pan=0.5");                                                       // step 3
    const auto &m = r.svc.model();
    assert(m.undoDepth == 3 && m.undoLabel == "set ch_2.pan" && m.redoDepth == 0);
    r.events.clear();
    assert(r.ok("undo") == "set ch_2.pan\n" && r.text() == dragged);
    assert(r.events.size() == 1 && contains(r.events[0], "what=undo node=\"set ch_2.pan\""));
    assert(r.ok("undo") == "set ch_2.gain\n" && r.text() == withDrums);           // the whole drag, in one
    assert(r.ok("redo") == "set ch_2.gain\n" && r.text() == dragged);
    r.ok("undo");
    assert(r.ok("undo") == "clip add\n" && r.text() == empty);
    assert(contains(r.no("undo"), "nothing to undo"));
    assert(r.ok("redo") == "clip add\n" && r.text() == withDrums && r.svc.model().redoDepth == 2);
    // a new edit is a new node: nothing below it to redo (the undone steps stay a branch — R-HIST-1)
    r.ok("lane add Extra");
    assert(r.svc.model().redoDepth == 0 && contains(r.no("redo"), "nothing to redo"));
    // not edits: a machine setting, the transport, a save
    const int depth = r.svc.model().undoDepth;
    r.ok("settings set bufferSize=256");
    r.ok("transport seek 4");
    r.ok("project save");
    assert(r.svc.model().undoDepth == depth);
    // automation is undone like anything else
    r.ok("auto create ch_2.gain");
    r.ok("undo");
    assert(r.svc.model().automations.empty() && r.svc.model().bindings.empty());
    // another song: its own history
    r.ok("project open " + song);
    assert(r.svc.model().undoDepth == 0 && contains(r.no("undo"), "nothing to undo"));
    pass("undo / redo: every edit, byte-exact; a dragged fader is one step; nothing to redo below a new edit; settings, transport and save are not edits (R-EDM-1)");
}

// R-HIST-1/2: the history is a tree — an edit after an undo starts a branch and the old future stays; `history` prints
// it, `history jump <id>` goes anywhere in it, redo takes the newest branch; 200 nodes, the oldest off-path first
static void test_history_is_a_tree()
{
    Run r;
    const std::string song = freshSong("tree");
    r.ok("project new " + song);
    const std::string empty = r.text();
    r.ok("clip add --instrument drumfactory --at 0 --length 4");                        // node 1
    const std::string a = r.text();
    r.ok("set ch_2.gain=-3");                                                       // node 2
    const std::string b = r.text();
    r.ok("undo");                                                                   // back at 1 …
    r.ok("set ch_2.pan=0.5");                                                       // … node 3: a branch — 2 stays
    const std::string c = r.text();
    {
        const auto &m = r.svc.model();
        assert(m.history.size() == 4 && m.historyCurrent == 3 && m.history[0].label == "New song" && m.history[0].parent == -1);
        assert(m.history[2].parent == 1 && m.history[3].parent == 1 && m.history[2].label == "set ch_2.gain");
    }
    // the old future is still there: one line goes to it; a jump is no node, and the song is unsaved
    r.ok("project save");
    r.events.clear();
    assert(r.ok("history jump 2") == "set ch_2.gain\n" && r.text() == b && r.svc.model().historyCurrent == 2);
    assert(r.events.size() == 1 && contains(r.events[0], "what=history.jump node=\"set ch_2.gain\""));
    assert(r.svc.model().history.size() == 4 && r.svc.model().dirty);
    // undo goes up; redo goes down the NEWEST branch
    assert(r.ok("undo") == "set ch_2.gain\n" && r.text() == a);
    assert(r.svc.model().redoLabel == "set ch_2.pan" && r.ok("redo") == "set ch_2.pan\n" && r.text() == c);
    // the tree, printed and as JSON
    const std::string h = r.ok("history");
    assert(contains(h, "  0\t-\tNew song\n") && contains(h, "  2\t1\tset ch_2.gain\n") && contains(h, "* 3\t1\tset ch_2.pan\n"));
    assert(contains(r.ok("history --json"), "\"id\": 3,\n    \"parent\": 1,\n    \"label\": \"set ch_2.pan\",\n    \"current\": true"));
    // refused, naming why
    assert(contains(r.no("history jump 9"), "no history node `9`") && contains(r.no("history jump x"), "no history node"));
    // the root is the song as it was made
    r.ok("history jump 0");
    assert(r.text() == empty && contains(r.no("undo"), "nothing to undo") && r.svc.model().redoDepth == 2);
    // a dragged fader is still ONE node
    r.ok("history jump 1");
    for (const char *g : {"-1", "-2", "-3"}) r.ok(std::string("set ch_2.gain=") + g);
    assert(r.svc.model().history.size() == 5 && r.svc.model().historyCurrent == 4);
    // at most 200 nodes: the oldest leaves off the path go first (the branches 2 and 3), then the path's own root
    for (int i = 0; i < 230; ++i) r.ok(i % 2 ? std::string("set ch_2.pan=") + (i % 4 < 2 ? "0.1" : "0.2") : std::string("set ch_2.gain=") + (i % 4 < 2 ? "-1" : "-2"));
    {
        const auto &m = r.svc.model();
        assert(m.history.size() == 200);
        int roots = 0;
        for (const auto &n : m.history)
        {
            assert(n.id != 2 && n.id != 3);
            if (n.parent < 0) ++roots;
        }
        assert(roots == 1 && m.undoDepth == 199);
    }
    // another song: its own tree, rooted at it
    r.ok("project save");
    r.ok("project open " + song);
    assert(r.svc.model().history.size() == 1 && r.svc.model().history[0].label == "Opened" && r.svc.model().historyCurrent == 0);
    r.ok("project close");
    assert(r.svc.model().history.empty() && r.svc.model().historyCurrent == -1);
    pass("The history is a tree (R-HIST-1/2): an edit after an undo branches and the old future stays; `history jump` goes anywhere (no node itself); redo takes the newest branch; a drag is one node; 200 nodes, the oldest off-path first; a song opened is its own root");
}

static void test_formulas_bind_numbers_and_refuse_what_cannot_be_read()
{
    Run r;
    r.ok("project new " + freshSong("formulas"));
    r.ok("clip add --instrument pulsar --at 0 --length 8");             // ch_2, its synth dv_1, pt_1
    // automation FROM a property: one command, named after its owner and parameter, ranged as it, bound to it
    assert(firstLine(r.ok("auto create dv_1.filter.cutoff")) == "au_1");
    {
        const auto &m = r.svc.model();
        assert(m.automations.size() == 1);
        const auto &a = m.automations[0];
        assert(a.name == "Pulsar \xC2\xB7 Cutoff" && a.unit == "Hz" && a.min == 20.0 && a.max == 20000.0 && a.from == "dv_1.filter.cutoff");
        assert(a.points.size() == 2 && a.points[0].at == 0.0 && a.points[1].at >= 8.0 && a.points[0].value == a.points[1].value);
        assert(a.usedBy == std::vector<std::string>{"dv_1.filter.cutoff"});
        assert(m.bindings.size() == 1 && m.bindings[0].formula == "=au_1" && m.bindings[0].ok);
        const auto &dv = r.strip("ch_2")->devices[0];
        bool bound = false;
        for (const auto &pm : dv.params) bound |= pm.name == "filter.cutoff" && pm.formula == "=au_1";
        assert(bound && dv.lastChanged == "filter.cutoff");
    }
    assert(r.ok("get dv_1.filter.cutoff") == "=au_1\n");                   // `get` prints what decides it
    // a formula with spaces, the clock, a link
    r.ok("set ch_2.pan=\"=0.25 * sin(beat * pi)\"");
    assert(r.ok("get ch_2.pan") == "=0.25 * sin(beat * pi)\n" && r.strip("ch_2")->panFormula == "=0.25 * sin(beat * pi)");
    assert(contains(r.no("set project.masterGain==ch_2.gain - 3"), "a formula with spaces is quoted"));
    r.ok("set project.masterGain=\"=ch_2.gain - 3\"");
    // what cannot be read is refused, naming it — and a refused line changes nothing and says nothing
    const std::string before = r.text();
    r.events.clear();
    assert(contains(r.no("set ch_2.gain==au_9"), "reads `au_9`, which is no automation"));
    assert(contains(r.no("set ch_2.gain==1+"), "the formula ends"));
    assert(contains(r.no("set ch_2.gain==foo(1)"), "unknown function `foo`"));
    assert(contains(r.no("set ch_2.gain==min(1)"), "`min` takes 2 values"));
    assert(contains(r.no("set dv_1.osc1.wave==1"), "is a choice"));
    assert(contains(r.no("set ch_2.mute==1"), "not a number a formula can drive"));
    assert(contains(r.no("set ch_2.gain==project.masterGain"), "a loop of links (")); // masterGain already reads ch_2.gain
    assert(r.text() == before);
    for (const auto &e : r.events) assert(!contains(e, "params.changed") && !contains(e, "project.changed"));
    // a plain number clears the formula and sets the value; `bind clear` keeps the value
    r.ok("set ch_2.pan=0.3");
    assert(r.strip("ch_2")->panFormula.empty() && r.strip("ch_2")->pan == 0.3 && r.ok("get ch_2.pan") == "0.3\n");
    r.ok("bind clear project.masterGain");
    assert(r.svc.model().masterGainFormula.empty() && contains(r.no("bind clear project.masterGain"), "has no formula"));
    // points: added sorted, moved, shaped; a value outside the range is REFUSED naming it (R-SVC-8: never clamped
    // in silence); refusals name the beat
    assert(contains(r.no("auto point add au_1 --at 4 --value 99999 --shape smooth"), "--value for au_1 must be between 20.0 and 20000.0 Hz, got 99999.0"));
    assert(r.svc.model().automations[0].points.size() == 2);
    r.ok("auto point add au_1 --at 4 --value 20000 --shape smooth");
    assert(r.svc.model().automations[0].points.size() == 3 && r.svc.model().automations[0].points[1].value == 20000.0);
    assert(contains(r.no("auto point move au_1 --at 4 --value 5"), "must be between 20.0 and 20000.0 Hz"));
    assert(contains(r.no("auto point move au_1 --at 3 --value 1"), "no point at beat 3.0"));
    r.ok("auto point move au_1 --at 4 --to 2 --value 400");
    r.ok("auto point shape au_1 --at 2 --shape hold");
    assert(contains(r.no("auto point shape au_1 --at 2 --shape bounce"), "linear, hold, smooth or bezier"));
    const auto &pts = r.svc.model().automations[0].points;
    assert(pts[1].at == 2.0 && pts[1].value == 400.0 && pts[1].shape == "hold");
    // eval: the value at a beat, and why
    const std::string ex = r.ok("eval dv_1.filter.cutoff --at 3 --explain");
    assert(contains(ex, "dv_1.filter.cutoff = 400.0 Hz at beat 3.0") && contains(ex, "au_1 = 400.0") && contains(ex, "automation \""));
    // an automation read by a formula is not deleted out from under it
    assert(contains(r.no("auto delete au_1"), "read by dv_1.filter.cutoff"));
    // deleting what a formula drives takes the formula with it
    r.ok("strip delete ch_2 --with-clips");
    assert(r.svc.model().bindings.empty() && r.svc.model().automations[0].usedBy.empty());
    r.ok("auto delete au_1");
    assert(r.svc.model().automations.empty());
    pass("formulas: auto create names, ranges and binds; links, the clock, quoting; unreadable formulas and loops refused; numbers clear; eval explains (R-AUTO-1…5, 8)");
}

static void test_a_formula_reads_a_strips_level()
{
    // R-AUTO-15 (user request 2026-12-04: "expose all param so that i can link a band amplitude [to] a side chain using
    // formula of solaris"): `<strip>.level` in a formula — here a Prism band's gain on a tone, ducked 12 dB while a
    // synth on ANOTHER strip sounds and back at 0 dB once it has died away; measured from the rendered stem
    Run r;
    const std::string dir = scratch();
    const std::string song = freshSong("level");
    r.ok("project new " + song + " --bpm 120");
    r.ok("clip add --src tone.wav --at 0 --length 8");            // ch_2: a 1 kHz sine at 0.5 for 8 beats — what is ducked
    r.ok("clip add --instrument pulsar --at 0 --length 4");       // ch_3, dv_1, pt_1: the "kick" — a note two beats long, once
    r.ok("notes add pt_1 \"A2@0:2\"");
    r.ok("device add ch_2 --type prism");                         // dv_2: a bell at the tone's 1 kHz
    r.ok("set dv_2.band1.on=1 dv_2.band1.freq=1000 dv_2.band1.q=1");
    // a level is read, never set; a strip that is not there is named
    assert(contains(r.no("set dv_2.band1.gain==0-12*ch_9.level"), "ch_9"));
    assert(contains(r.no("set ch_3.level=0.5"), "level"));
    r.ok("set dv_2.band1.gain==0-12*min(1,ch_3.level*1000)");
    bool reads = false;
    for (const auto &b : r.svc.model().bindings)
        if (b.address == "dv_2.band1.gain")
            for (const auto &x : b.reads) reads |= x == "ch_3.level";
    assert(reads);
    assert(contains(r.ok("eval dv_2.band1.gain --explain"), "the level of ch_3")); // a shell hears nothing: it says so, and reads 0
    const std::string out = dir + "/level.wav";
    r.ok("render --out " + out + " --stems ch_2 --bits 32f");
    const std::vector<float> L = r.fake.written[dir + "/level.ch_2.wav"][0];
    auto dbAround = [&](long long s) {
        double sum = 0;
        for (long long i = s - 1200; i < s + 1200; ++i) sum += (double)L[(size_t)i] * L[(size_t)i];
        return 20.0 * std::log10(std::sqrt(sum / 2400.0) / (0.5 / std::sqrt(2.0)));
    };
    const double b1 = dbAround(24000), b7 = dbAround(168000);
    std::printf("    the tone through the band: %.3f dB while the synth sounds (beat 1), %.3f dB after it (beat 7)\n", b1, b7);
    assert(std::fabs(b1 + 12.0) < 0.3 && std::fabs(b7) < 0.1);
    // the same bytes again (R-RENDER-1): the level is the render's own, not a clock's
    r.ok("render --out " + out + " --stems ch_2 --bits 32f");
    assert(r.fake.written[dir + "/level.ch_2.wav"][0] == L);
    // saved and opened: the formula is kept
    r.ok("project save");
    r.ok("project open " + song);
    assert(contains(r.ok("get dv_2.band1.gain"), "ch_3.level"));
    pass("a formula reads a strip's level (R-AUTO-15): a Prism band on a tone ducked 12 dB while another strip's synth sounds and back at 0 dB after it; an unknown strip named, a level never set; explained; the same bytes twice; kept in the file");
}

static void test_an_automated_gain_renders_its_curve()
{
    Run r;
    const std::string dir = scratch();
    const std::string song = freshSong("autorender");
    r.ok("project new " + song + " --bpm 120");
    r.ok("clip add --src tone.wav --at 0 --length 8");                 // a 1 kHz sine at 0.5, looped for 8 beats
    r.ok("auto create ch_2.gain");
    r.ok("auto point move au_1 --at 0 --value 0");
    r.ok("auto point add au_1 --at 8 --value -20");
    const std::string out = dir + "/auto.wav";
    r.ok("render --out " + out);
    const auto &L = r.fake.written[out][0];
    auto dbAround = [&](long long s) {
        double sum = 0;
        for (long long i = s - 1200; i < s + 1200; ++i) sum += (double)L[(size_t)i] * L[(size_t)i];
        return 20.0 * std::log10(std::sqrt(sum / 2400.0) / (0.5 / std::sqrt(2.0)));
    };
    const double b2 = dbAround(48000), b6 = dbAround(144000);
    if (std::fabs(b2 + 5.0) > 0.1 || std::fabs(b6 + 15.0) > 0.1) std::printf("    beat 2: %.3f dB, beat 6: %.3f dB\n", b2, b6);
    assert(std::fabs(b2 + 5.0) < 0.1 && std::fabs(b6 + 15.0) < 0.1);   // the curve, measured (R-AUTO-7)
    // the file keeps it, and a hand-edited formula that cannot be read is INERT, said in the model and the audit
    r.ok("project save");
    std::ifstream in(song);
    std::stringstream ss;
    ss << in.rdbuf();
    assert(contains(ss.str(), "#aauto id=au_1") && contains(ss.str(), "#point at=8.0 value=-20.0") && contains(ss.str(), "#abind address=ch_2.gain formula=\"=au_1\""));
    // a hand-edited formula that cannot be read opens, plays its own value, and says why — in the model and the audit
    std::string text = ss.str();
    text.replace(text.find("formula=\"=au_1\""), std::string("formula=\"=au_1\"").size(), "formula=\"=au_1 * nope\"");
    { std::ofstream(song) << text; }
    r.ok("project open " + song);
    const auto &bm = r.svc.model().bindings;
    assert(bm.size() == 1 && !bm[0].ok && contains(bm[0].problem, "reads `nope`"));
    const std::string audit = r.ok("audit");
    assert(contains(audit, "binding ch_2.gain: formula") && contains(audit, "inert: its own value plays"));
    assert(!contains(audit, "automation au_1"));                       // a formula names it, even an inert one
    r.ok("auto add --name Spare");
    assert(contains(r.ok("audit"), "automation au_2 (Spare) moves nothing — no formula reads it"));
    pass("an automated gain renders its curve: −5 dB at beat 2, −15 dB at beat 6 of a 0 → −20 dB ramp, within 0.1 dB; saved as #aauto/#abind; an unreadable formula is inert and audited");
}

// R-AUTO-14: automation CLIPS — an automation is to its clips what a pattern is to its note clips. MEASURED: a clip
// longer than its automation repeats it (eval every beat, the render what eval says, the dip heard); a copy plays the
// same curve, linked; between clips the value the one before ended on, before the first its rest; a later clip cuts an
// earlier; Make unique gives a clip its own curve that still drives what the first drives
static void test_automation_clips_place_and_repeat_an_automation()
{
    Run r;
    const std::string dir = scratch(), song = freshSong("autoclips");
    r.ok("project new " + song + " --bpm 120");
    r.ok("clip add --src tone.wav --at 0 --length 16");                 // ch_2: a 1 kHz sine at 0.5, looped
    const std::string made = r.ok("auto create ch_2.gain");
    assert(firstLine(made) == "au_1" && contains(made, "made: lane=") && contains(made, " clip="));
    std::string clip, lane;
    for (const auto &c : r.svc.model().clips)
        if (c.kind == "automation") { clip = c.id; lane = c.lane; }
    {
        const auto &a = r.svc.model().automations[0];
        assert(a.length == 16.0 && a.rest == 0.0 && a.clips == 1 && a.loop == 16.0 && a.at == 0.0);
        const ClipModel *c = r.clip(clip);
        assert(c && c->automation == "au_1" && c->at == 0.0 && c->length == 16.0 && c->track.empty() && c->linked == 1);
        bool track = false;
        for (const auto &l : r.svc.model().lanes) track = track || (l.id == lane && l.automation == "au_1" && !l.ownName);
        assert(track);
    }
    auto ev = [&](double beat) {
        const std::string e = r.ok("eval ch_2.gain --at " + canonicalNumber(beat));
        return std::atof(e.substr(e.find(" = ") + 3).c_str());
    };
    // a one-beat dip: the automation a beat long — the point at its old end kept, silent, and said
    assert(contains(r.ok("set au_1.length=1"), "warning: au_1's points at 16.0 are past its length — kept, silent"));
    r.ok("auto point move au_1 --at 0 --value -18");
    r.ok("auto point shape au_1 --at 0 --shape smooth");
    r.ok("auto point add au_1 --at 0.5 --value 0");
    assert(r.clip(clip)->length == 1.0);                                // its length 0: it follows the automation's
    r.ok("set " + clip + ".length=8");                                  // longer: it repeats it (R-CLIP-7)
    assert(ev(0) == -18.0 && ev(0.5) == 0.0 && ev(0.75) == 0.0 && ev(0.25) < -1.0 && ev(0.25) > -17.0);
    for (double b : {0.05, 0.25, 0.4})
        for (int k : {1, 3, 7}) assert(std::fabs(ev(b + k) - ev(b)) < 1e-9); // every beat the same
    assert(ev(8.05) == 0.0 && ev(15.05) == 0.0);                        // after it: where it ended (a whole cycle: its end)
    // rendered: what eval says, the dip heard on every beat of the clip
    const std::string out = dir + "/autoclips.wav";
    r.ok("render --out " + out + " --to 16");
    const auto &L = r.fake.written[out][0];
    auto dbAround = [&](double beat) {
        const long long s = std::llround(beat * 24000);
        double sum = 0;
        for (long long i = s - 240; i < s + 240; ++i) sum += (double)L[(size_t)i] * L[(size_t)i]; // ten periods of 1 kHz
        return 20.0 * std::log10(std::sqrt(sum / 480.0) / (0.5 / std::sqrt(2.0)));
    };
    for (double b : {1.05, 2.25, 3.4, 4.75, 6.05, 7.25, 9.05, 12.25})
    {
        if (std::fabs(dbAround(b) - ev(b)) >= 0.15) std::printf("    beat %.2f: rendered %.3f dB, eval %.3f dB\n", b, dbAround(b), ev(b));
        assert(std::fabs(dbAround(b) - ev(b)) < 0.15);
    }
    assert(dbAround(6.05) < dbAround(6.75) - 15.0 && std::fabs(dbAround(9.05)) < 0.15); // the pump, heard; after the clip, not
    // a copy, where it is put — linked: one curve
    r.ok("set " + clip + ".length=4");
    const std::string copy = firstLine(r.ok("clip duplicate " + clip + " --at 8"));
    assert(r.clip(copy)->automation == "au_1" && r.clip(copy)->lane == lane && r.clip(copy)->linked == 2 && r.svc.model().automations[0].clips == 2);
    assert(ev(8.05) == ev(0.05) && ev(10.25) == ev(0.25) && ev(5.05) == 0.0 && ev(12.05) == 0.0);
    r.ok("auto point move au_1 --at 0 --value -12");
    assert(ev(0) == -12.0 && ev(8.0) == -12.0 && ev(11.0) == -12.0); // edit one curve: every clip of it
    // before its first clip, its rest — the property's value when it was made; set, it rests there
    r.ok("clip move " + clip + " --at 2");
    assert(ev(0.05) == 0.0 && ev(1.5) == 0.0 && ev(2.0) == -12.0);
    r.ok("set au_1.rest=-6");
    assert(ev(0.05) == -6.0 && r.ok("get au_1.rest") == "-6.0\n");
    assert(contains(r.no("set au_1.rest=50"), "au_1.rest is in its range"));
    // a later clip cuts an earlier one — and Make unique gives one its own curve, still driving ch_2.gain
    const std::string over = firstLine(r.ok("clip duplicate " + clip + " --at 3.5"));
    assert(r.ok("clip unique " + over) == "au_2\n");
    {
        const auto &m = r.svc.model();
        const AutomationModel *u = nullptr;
        for (const auto &a : m.automations)
            if (a.id == "au_2") u = &a;
        assert(u && u->of == "au_1" && u->name == m.automations[0].name + " 2" && u->length == 1.0 && u->usedBy.size() == 1 && r.clip(over)->automation == "au_2");
    }
    r.ok("auto point move au_2 --at 0 --value -30");
    assert(ev(2.05) == ev(10.05) && ev(3.0) == -12.0);                 // the first: before the copy starts
    assert(ev(3.5) == -30.0 && ev(4.5) == -30.0 && ev(6.5) == -30.0);   // the copy from where it begins (to 7.5)
    assert(ev(7.6) == 0.0);                                             // after it: where it ended
    assert(contains(r.no("set ch_2.pan==au_2"), "au_2, a copy of au_1's curve — read au_1"));
    // its curve's place in the song: time edits move its clips as clips; its points never move
    r.ok("time insert --at 0 --length 4");
    assert(r.clip(clip)->at == 6.0 && r.clip(copy)->at == 12.0 && r.svc.model().automations[0].points[0].at == 0.0);
    r.ok("undo");
    // refused, naming why
    assert(contains(r.no("auto create ch_2.gain --pump"), "--pump"));
    assert(contains(r.no("set au_1.loop=1"), "au_1.loop is gone (R-AUTO-12 withdrawn)"));
    assert(contains(r.no("set au_1.at=4"), "clip add --auto au_1"));
    assert(contains(r.no("set au_1.length=0"), "beats > 0"));
    assert(contains(r.no("set " + clip + ".gain=-3"), "an automation clip — its fields are name, at and length"));
    assert(contains(r.no("clip move " + clip + " --strip ch_2"), "plays through no strip"));
    assert(contains(r.no("clip split " + clip + " --at 3"), "is an automation clip"));
    assert(contains(r.no("clip add --auto au_9 --at 0"), "no automation `au_9`"));
    assert(contains(r.no("clip add --auto au_1 --src tone.wav"), "not with --src"));
    const std::string inst = firstLine(r.ok("clip add --instrument pulsar --at 0 --length 4"));
    const std::string instLane = r.clip(inst)->lane;
    assert(contains(r.no("clip move " + clip + " --lane " + instLane), "an instrument: its notes go there"));
    assert(contains(r.no("clip move " + inst + " --lane " + lane), "an automation: its clips go there"));
    assert(contains(r.no("clip duplicate " + clip + " --lane " + instLane), "an instrument"));
    // on a plain lane any automation's clip may sit (lanes are organisation, law 5)
    const std::string plain = firstLine(r.ok("lane add Plain"));
    r.ok("clip move " + copy + " --lane " + plain);
    assert(r.clip(copy)->lane == plain && ev(8.05) == ev(2.05));
    // `clip add --auto` places one on its track; the .slp keeps it all, and reads it back
    const std::string third = firstLine(r.ok("clip add --auto au_1 --at 20 --length 2"));
    assert(r.clip(third)->lane == lane && r.clip(third)->length == 2.0);
    r.ok("project save");
    std::string text;
    {
        std::ifstream f(song);
        text.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }
    assert(contains(text, "\nautoclips  = on\n") && contains(text, "#aclip id=" + third + " auto=au_1 lane=" + lane + " at=20.0 length=2.0") &&
           contains(text, "auto=au_1 order=") && contains(text, "of=au_1 length=1.0") && contains(text, "length=1.0 rest=-6.0"));
    const std::string before = r.text();
    r.ok("project open " + song);
    assert(r.text() == before); // a fixed point: read back as written
    // deleting it takes its copy, its clips and its track
    r.ok("auto delete au_1 --unbind");
    assert(r.svc.model().automations.empty());
    for (const auto &c : r.svc.model().clips) assert(c.kind != "automation");
    for (const auto &l : r.svc.model().lanes) assert(l.automation.empty());
    pass("automation clips (R-AUTO-14): `auto create` makes the automation, its track and a clip following its length; a clip longer repeats it — eval every beat, the render what eval says (the dip heard, > 15 dB); a copy is linked; between clips where the one before ended, before the first its rest; a later clip cuts an earlier; Make unique a curve of its own that still drives the first's property; time edits move clips, never points; refusals; the .slp keeps it all; delete takes copies, clips and track");
}

// R-AUTO-14: a song saved before automation clips plays as it did — its automations become clips at 0 (as long as their
// points reach, in whole bars), an R-AUTO-12 loop a clip over its span of an automation as long as its cycle, resting
// where a cycle ends
static void test_a_song_from_before_automation_clips_plays_as_it_did()
{
    Run r;
    const std::string song = freshSong("autoold");
    r.ok("project new " + song + " --bpm 120");
    r.ok("clip add --src tone.wav --at 0 --length 16");
    r.ok("project save");
    std::string text;
    {
        std::ifstream f(song);
        text.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }
    text.erase(text.find("autoclips  = on\n"), std::string("autoclips  = on\n").size());
    text += "\n#aauto id=au_1 name=Pump unit=dB min=-120.0 max=12.0 from=ch_2.gain loop=1.0 at=4.0 length=8.0\n"
            "  #point at=0.0 value=-18.0 shape=smooth\n  #point at=0.5 value=0.0\n"
            "#aauto id=au_2 name=Sweep unit=dB min=-120.0 max=12.0 from=ch_2.pan\n"
            "  #point at=0.0 value=0.0\n  #point at=10.0 value=-10.0\n"
            "#abind address=ch_2.gain formula=\"=au_1\"\n";
    { std::ofstream(song) << text; }
    const std::string opened = r.ok("project open " + song);
    const auto &m = r.svc.model();
    assert(m.automations.size() == 2 && m.automations[0].length == 1.0 && m.automations[0].rest == 0.0);
    assert(m.automations[1].length == 12.0 && m.automations[1].rest == 0.0); // its points reach 10: three bars
    std::string loopClip;
    for (const auto &c : m.clips)
        if (c.automation == "au_1") loopClip = c.id;
    assert(!loopClip.empty() && r.clip(loopClip)->at == 4.0 && r.clip(loopClip)->length == 8.0);
    auto ev = [&](double beat) {
        const std::string e = r.ok("eval ch_2.gain --at " + canonicalNumber(beat));
        return std::atof(e.substr(e.find(" = ") + 3).c_str());
    };
    // as R-AUTO-12 played it: before the span and after it where a cycle ends (0 dB); in it, the dip every beat
    assert(ev(0.05) == 0.0 && ev(3.05) == 0.0 && ev(4.0) == -18.0 && ev(11.0) == -18.0 && ev(12.05) == 0.0);
    assert(std::fabs(ev(4.25) - ev(9.25)) < 1e-9);
    r.ok("set ch_2.pan==au_2/10");
    const std::string e = r.ok("eval ch_2.pan --at 5");
    assert(contains(e, "ch_2.pan = -0.5"));                             // the sweep, as drawn in the song's beats
    (void)opened;
    pass("a song from before automation clips (R-AUTO-14): a loop becomes an automation as long as its cycle and a clip over its span, resting where a cycle ends — eval as before; a curve a clip at 0 as long as its points reach, in whole bars");
}

static void test_a_bezier_gain_renders_what_eval_says_and_the_formula_says()
{
    // R-AUTO-10: a bezier automation, shaped by one line per handle gesture, MEASURED: the rendered
    // level at several beats, `eval` there, and After Effects' cubic solved independently agree.
    Run r;
    const std::string dir = scratch();
    r.ok("project new " + freshSong("bezier") + " --bpm 120");
    r.ok("clip add --src tone.wav --at 0 --length 8");                  // a 1 kHz sine at 0.5, looped
    r.ok("auto create ch_2.gain");                                     // au_1: 0 dB at 0 and at the song's end (16)
    r.ok("auto point move au_1 --at 0 --value -24");
    r.ok("auto point shape au_1 --at 0 --shape bezier --speed-out 0 --influence-out 80");
    r.ok("auto point add au_1 --at 8 --value 0 --shape bezier");      // flat handles: speed 0, influence 33.333
    r.ok("auto point shape au_1 --at 8 --speed-in 1.5 --influence-in 70"); // a bezier point keeps the flags not given
    {
        const auto &pts = r.svc.model().automations[0].points;
        assert(pts.size() == 3 && pts[0].shape == "bezier" && pts[0].speedOut == 0.0 && pts[0].inflOut == 80.0 && pts[0].inflIn == 33.333);
        assert(pts[1].shape == "bezier" && pts[1].speedIn == 1.5 && pts[1].inflIn == 70.0 && pts[1].speedOut == 0.0 && pts[1].inflOut == 33.333);
    }
    // the formula: P0 (0, −24), P1 (0.8·8, −24), P2 (8 − 0.7·8, 0 − 1.5·0.7·8), P3 (8, 0); time solved by Newton
    auto formula = [](double beat) {
        const double x0 = 0, x1 = 6.4, x2 = 8 - 5.6, x3 = 8, y0 = -24, y1 = -24, y2 = 0 - 1.5 * 5.6, y3 = 0;
        auto bez = [](double a, double b, double c, double d, double u) {
            const double m = 1 - u;
            return m * m * m * a + 3 * m * m * u * b + 3 * m * u * u * c + u * u * u * d;
        };
        double u = beat / 8.0;
        for (int i = 0; i < 80; ++i)
        {
            const double m = 1 - u, dx = 3 * m * m * (x1 - x0) + 6 * m * u * (x2 - x1) + 3 * u * u * (x3 - x2);
            u = std::clamp(u - (bez(x0, x1, x2, x3, u) - beat) / std::max(dx, 1e-6), 0.0, 1.0);
        }
        return bez(y0, y1, y2, y3, u);
    };
    const std::string out = dir + "/bezier.wav";
    r.ok("render --out " + out + " --to 8");
    const auto &L = r.fake.written[out][0];
    auto dbAround = [&](long long s) {
        double sum = 0;
        for (long long i = s - 240; i < s + 240; ++i) sum += (double)L[(size_t)i] * L[(size_t)i]; // ten periods of 1 kHz
        return 20.0 * std::log10(std::sqrt(sum / 480.0) / (0.5 / std::sqrt(2.0)));
    };
    double worst = 0;
    bool bends = false;
    for (double beat : {1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0})
    {
        const std::string e = r.ok("eval ch_2.gain --at " + canonicalNumber(beat));
        const double said = std::atof(e.substr(e.find(" = ") + 3).c_str());
        const double heard = dbAround(std::llround(beat * 24000)), want = formula(beat);
        if (std::fabs(said - want) > 1e-6 || std::fabs(heard - want) > 0.05)
            std::printf("    beat %.0f: eval %.6f dB, rendered %.4f dB, the formula %.6f dB\n", beat, said, heard, want);
        assert(std::fabs(said - want) < 1e-6);                         // eval IS the formula
        assert(std::fabs(heard - want) < 0.05);                        // and what renders
        worst = std::max(worst, std::fabs(heard - want));
        bends |= std::fabs(want - (-24.0 + 3.0 * beat)) > 1.0;         // not the straight line
    }
    assert(bends);
    // the model's value at the playhead is the same evaluator's, there
    r.ok("transport seek 2");
    const std::string e2 = r.ok("eval ch_2.gain --at 2");
    assert(std::fabs(r.svc.model().automations[0].now - std::atof(e2.substr(e2.find(" = ") + 3).c_str())) < 1e-9); // eval's, printed
    assert(std::fabs(r.svc.model().automations[0].now - formula(2.0)) < 1e-9);
    assert(contains(r.ok("state print --json"), "\"now\":") && !contains(r.ok("state print --json --stable"), "\"now\":"));
    // … and follows the transport while playing
    r.ok("transport play --from 1");
    r.ok("wait 0.3");
    const double pos = r.svc.model().transport.position, now = r.svc.model().automations[0].now;
    assert(pos > 1.0 && std::fabs(now - formula(pos)) < 1e-3);
    r.ok("transport stop");
    // refusals name what is wrong — and change nothing
    const std::string before = r.text();
    assert(contains(r.no("auto point shape au_1 --at 16 --speed-in 2"), "shape a BEZIER point's handles; the point at beat 16.0 is linear"));
    assert(contains(r.no("auto point shape au_1 --at 0 --shape hold --speed-out 1"), "is hold"));
    assert(contains(r.no("auto point shape au_1 --at 0 --influence-out 0"), "0 < x ≤ 100 %, not `0`"));
    assert(contains(r.no("auto point shape au_1 --at 0 --influence-in 150"), "--influence-in is how far"));
    assert(contains(r.no("auto point shape au_1 --at 0 --speed-out fast"), "--speed-out must be a number"));
    assert(contains(r.no("auto point shape au_1 --at 0"), "needs --shape"));
    assert(contains(r.no("auto point shape au_1 --at 3 --shape bezier"), "no point at beat 3.0"));
    assert(contains(r.no("auto point shape au_1 --at 0 --speed 2"), "speed-in"));  // an unknown flag names the nearest
    assert(r.text() == before);
    // the file keeps it, Interstellar's spelling, and reads back the same curve
    assert(contains(r.text(), "#point at=0.0 value=-24.0 shape=bezier speedIn=0.0 inflIn=33.333 speedOut=0.0 inflOut=80.0"));
    // a point made linear again drops its handles — in the song as in the file
    r.ok("auto point shape au_1 --at 8 --shape linear");
    assert(r.svc.model().automations[0].points[1].speedIn == 0.0 && r.svc.model().automations[0].points[1].inflIn == 33.333);
    assert(!contains(r.text(), "speedIn=1.5"));
    pass("a bezier gain: rendered level, eval and After Effects' cubic agree at beats 1…7 (eval to 1e-6 dB, the render within 0.05 dB); "
         "now follows the playhead; handle refusals named (R-AUTO-10, R-AUTO-11)");
    std::printf("    worst rendered error %.4f dB\n", worst);
}

static void test_routing_only_goes_forward_and_refusals_change_nothing()
{
    Run r;
    r.ok("project new " + freshSong("routes"));
    r.ok("clip add --src kick.wav");
    const std::string before = r.text();
    const std::string err = r.no("route ch_1 --to ch_2");               // Main (Buses) → kick (Sources)
    assert(contains(err, "ch_1 (Main, on Buses) output → ch_2 (kick, on Sources)") && contains(err, "R-MIX-4"));
    assert(r.text() == before);                                       // all-or-nothing
    assert(contains(r.no("send add ch_1 --to ch_2"), "R-MIX-4"));
    assert(contains(r.no("mixer move mx_2 --to 0"), "R-MIX-4"));      // Buses before Sources would turn every route back
    assert(r.text() == before);
    assert(contains(r.no("mixer delete mx_1"), "still holds ch_2"));
    r.ok("mixer add Stems");
    r.ok("strip add --kind bus --name Drums --mixer mx_3");
    assert(r.strip("ch_3")->out == "master");                         // nothing later than Stems: master
    r.ok("mixer move mx_3 --to 1");                                   // Sources, Stems, Buses
    r.ok("route ch_3 --to ch_1");                                     // Stems → Buses: forward
    r.ok("route ch_2 --to ch_3");
    assert(r.strip("ch_2")->out == "ch_3" && r.svc.model().mixers[1].name == "Stems");
    r.ok("route ch_2 --to prt_1");                                    // straight to a port
    r.ok("route ch_2 --to master");
    assert(r.strip("ch_2")->out == "master");
    // what a matrix or a picker may offer — the same rule, published (Sources, Stems, Buses)
    assert(r.strip("ch_2")->targets == std::vector<std::string>({"ch_3", "ch_1", "master", "prt_1"}));
    assert(r.strip("ch_3")->targets == std::vector<std::string>({"ch_1", "master", "prt_1"}));
    assert(r.strip("ch_1")->targets == std::vector<std::string>({"master", "prt_1"}));
    const std::vector<std::string> offered = r.strip("ch_2")->targets;                 // a copy: each command rebuilds the model
    for (const auto &t : offered) r.ok("route ch_2 --to " + t);                       // every one offered is taken
    pass("routing only goes forward — route, send, mixer move — and a refused command changes nothing; `targets` offers exactly that (R-MIX-4)");
}

static void test_set_and_get_through_the_registry()
{
    Run r;
    r.ok("project new " + freshSong("params"));
    assert(r.ok("strip add --kind instrument --instrument pulsar --name Lead") == "ch_2\nmade: device=dv_1 lane=ln_1\n");
    const StripModel *lead = r.strip("ch_2");
    assert(lead->devices.size() == 1 && lead->devices[0].type == "pulsar" && lead->devices[0].instrument);
    r.events.clear();
    r.ok("set dv_1.filter.cutoff=800 dv_1.osc1.wave=sine ch_2.gain=-6");
    assert(r.events.size() == 3 && r.events[0] == "[evt] params.changed address=dv_1.filter.cutoff value=800.0");
    assert(r.events[1] == "[evt] params.changed address=dv_1.osc1.wave value=sine");
    assert(r.ok("get dv_1.filter.cutoff") == "800.0\n" && r.ok("get dv_1.osc1.wave") == "sine\n");
    assert(r.ok("get dv_1.filter.res") == "0.0\n");                    // not stored = the registry default
    // R-SVC-8: out of the registry's range is REFUSED naming the range — as a strip's gain is — and nothing changes
    assert(r.no("set dv_1.filter.cutoff=99999") == "dv_1.filter.cutoff must be between 20.0 and 20000.0 Hz, got 99999");
    assert(r.ok("get dv_1.filter.cutoff") == "800.0\n");
    assert(contains(r.no("set dv_1.filter.cutof=1"), "no field `filter.cutof` (did you mean: filter.cutoff?)"));
    assert(contains(r.no("set dv_1.osc1.wave=saww"), "one of: saw, pulse, triangle, sine"));
    assert(contains(r.no("set ch_2.gian=1"), "did you mean: gain?"));
    assert(contains(r.no("set ch_2.gain=40"), "between -120.0 and 12.0"));
    assert(contains(r.no("set ch_9.gain=1"), "no node `ch_9`"));
    // a line is atomic: the second address fails, so the first does not land and nothing is announced
    r.events.clear();
    r.no("set ch_2.gain=-1 ch_2.pan=7");
    assert(r.ok("get ch_2.gain") == "-6.0\n");
    for (const auto &e : r.events) assert(!contains(e, "params.changed"));
    assert(contains(r.svc.model().lastError, "pan must be between"));
    assert(contains(r.no("get ch_2.nothing"), "no field `nothing`"));
    assert(contains(r.no("device add ch_2 --type drumfactory"), "ONE instrument"));
    assert(contains(r.no("device remove dv_1"), "keeps its instrument"));
    assert(contains(r.no("device add ch_2 --type no-such-device"), "no device type `no-such-device`"));
    assert(contains(r.no("device add ch_2 --type reverb"), "no device type `reverb`")); // R-INST-16: the effects are gone
    pass("set/get read every device parameter from the DSP registry: out of range refused, choices by name, typos refused, lines atomic (R-DSP-2/3, R-SVC-3)");
}

static void test_patterns_are_shared_by_their_clips()
{
    Run r;
    r.ok("project new " + freshSong("patterns"));
    r.ok("strip add --kind instrument --instrument drumfactory --name Drums");
    assert(r.ok("clip add --strip ch_2 --at 0 --length 16") == "ac_1\nmade: pattern=pt_1\n");
    assert(r.clip("ac_1")->pattern == "pt_1" && r.clip("ac_1")->length == 16.0);
    r.ok("clip duplicate ac_1");
    assert(r.clip("ac_2")->at == 16.0 && r.clip("ac_2")->pattern == "pt_1" && r.clip("ac_2")->linked == 2);
    r.ok("note add pt_1 --pitch 36 --at 0");
    r.ok("note add pt_1 --pitch 42 --at 0.5 --vel 70");
    r.ok("note add pt_1 --pitch 36 --at 0 --vel 90");                 // the same note again replaces, not stacks
    assert(r.svc.model().patterns[0].notes.size() == 2 && r.svc.model().patterns[0].notes[0].vel == 90);
    r.ok("clip unique ac_2");
    assert(r.clip("ac_2")->pattern == "pt_2" && r.clip("ac_1")->linked == 1);
    r.ok("note delete pt_2 --pitch 42 --at 0.5");
    assert(r.svc.model().patterns[0].notes.size() == 2 && r.svc.model().patterns[1].notes.size() == 1);
    assert(contains(r.no("note delete pt_2 --pitch 42 --at 0.5"), "no note 42"));
    assert(contains(r.no("clip unique ac_9"), "no clip"));
    pass("a duplicated note clip plays the same pattern (linked); `clip unique` gives it its own (R-CLIP-2/3)");
}

static void test_solo_mute_matrix_and_audit()
{
    Run r;
    r.ok("project new " + freshSong("mix"));
    r.ok("clip add --src kick.wav");                                   // ch_2 → Main
    r.ok("clip add --src hat.wav");                                    // ch_3 → Main
    r.ok("strip add --kind bus --name Verb");                          // ch_4 on Buses, placed BEFORE Main → Main
    r.ok("send add ch_3 --to ch_4 --gain -6 --pre");
    r.ok("set ch_2.solo=true");
    const AppModel &m = r.svc.model();
    auto audible = [&](const std::string &id) { return r.strip(id)->audible; };
    assert(audible("ch_2") && audible("ch_1") && !audible("ch_3") && !audible("ch_4")); // the solo's path stays alive
    r.ok("set ch_2.solo=false ch_3.solo=true");
    assert(audible("ch_3") && audible("ch_1") && audible("ch_4") && !audible("ch_2"));   // its send's return too
    r.ok("set ch_3.solo=false ch_2.mute=true");
    assert(!audible("ch_2") && audible("ch_3"));
    // R-MIX-9: every route has a cell — a key to a strip on its own mixer too; the columns are published once
    r.ok("send add ch_2 --to ch_3 --sidechain --gain -3");
    const std::vector<std::string> cols = {"ch_3", "ch_4", "ch_1", "master", "prt_1"};
    assert(m.matrix.columns == cols);
    const std::string mx = r.ok("matrix print");
    assert(contains(mx, "strip\tch_3\tch_4\tch_1\tmaster\tprt_1\n"));
    assert(contains(mx, "ch_2\t-3.0key\t\t●\t\t\n"));                 // its key to ch_3, on Sources like it
    assert(contains(mx, "ch_3\t\t-6.0pre\t●\t\t\n"));
    assert(contains(mx, "ch_4\t\t\t●\t\t\n"));                       // the new bus feeds Main
    const std::string js = r.ok("matrix print --json");
    assert(contains(js, "\"ch_4\": \"-6.0pre\"") && contains(js, "\"ch_3\": \"-3.0key\""));
    const std::string a = r.ok("audit");
    assert(contains(a, "silent: clip ac_1 plays through ch_2 (kick), which is muted"));
    assert(contains(a, "single input: bus ch_4 (Verb) is fed by one strip only"));
    assert(m.audit.size() >= 2);
    r.ok("strip add --kind audio --name Empty");
    assert(contains(r.ok("audit"), "unused: ch_5 (Empty) has no clips"));
    pass("solo keeps the soloed path audible; mute silences; the matrix and the audit read the mix (R-MIX-7/9/10)");
}

static void test_render_writes_the_mix_deterministically()
{
    Run r;
    const std::string dir = scratch();
    r.ok("project new " + freshSong("render") + " --bpm 120");
    r.ok("strip add --kind instrument --instrument drumfactory --name Drums");
    r.ok("clip add --strip ch_2 --at 1 --length 4");                   // one bar of kicks from beat 1
    r.ok("note add pt_1 --pitch 36 --at 0");
    r.ok("note add pt_1 --pitch 36 --at 2");
    r.ok("set pt_1.length=4");
    r.events.clear();
    const std::string out = dir + "/mix.wav";
    r.ok("render --out " + out + " --stems ch_2,ch_1 --ports");
    assert(r.fake.written.count(out) && r.fake.written.count(dir + "/mix.ch_2.wav") && r.fake.written.count(dir + "/mix.Main.wav"));
    assert(r.fake.bits[out] == 24);
    const auto &L = r.fake.written[out][0];
    // beat 1 at 120 bpm = 24000 samples: silence before, the kick from there
    float before = 0, after = 0;
    for (int i = 0; i < 24000; ++i) before = std::max(before, std::fabs(L[i]));
    for (int i = 24000; i < 26400; ++i) after = std::max(after, std::fabs(L[i]));
    assert(before == 0.0f && after > 0.05f);
    // the tail ran past the end (beat 5 = 120000) and then stopped, under the 10 s cap
    assert(L.size() > 120000 && L.size() < 120000 + 480000);
    assert(contains(r.events.back(), "[evt] render.finished out=" + out));
    // the same song renders the same samples; --to is exact
    r.ok("render --out " + dir + "/again.wav");
    assert(r.fake.written[dir + "/again.wav"] == r.fake.written[out]);
    r.ok("render --out " + dir + "/bar.wav --from 1 --to 3 --bits 32f");
    assert(r.fake.written[dir + "/bar.wav"][0].size() == 48000 && r.fake.bits[dir + "/bar.wav"] == 32);
    assert(contains(r.no("render --out x.wav --stems ch_9"), "no strip"));
    assert(r.no("render") == "render needs --out <file>");
    // a slow echo comes back after a silence: the file waits for it, and still ends where the sound does (R-RENDER-3)
    r.ok("device add ch_2 --type aether");
    r.ok("set dv_2.gate.on=0 dv_2.tune.on=0 dv_2.deess.on=0 dv_2.eq.on=0 dv_2.comp.on=0 dv_2.warm.on=0 dv_2.chorus.on=0 dv_2.delay.on=1 dv_2.delay.send=1 "
         "dv_2.delay.sync=0 dv_2.delay.time=2000 dv_2.delay.duck=0 dv_2.delay.lowcut=20 dv_2.delay.pingpong=0");
    r.ok("render --out " + dir + "/echo.wav");
    const auto &E = r.fake.written[dir + "/echo.wav"][0];
    auto loudest = [&](size_t a, size_t b) { float m = 0; for (size_t i = a; i < std::min(b, E.size()); ++i) m = std::max(m, std::fabs(E[i])); return m; };
    const float second = loudest(72480 + 2 * 96000, 72480 + 2 * 96000 + 4800); // the kick on beat 3, two echoes on: past the end
    assert(second > 0.01f && loudest(E.size() - 9600, E.size()) > 3e-5f);
    pass("render: the mixdown, stems and ports; silent before the first note, the tail to −90 dBFS and over a slow echo's silences, byte-identical twice (R-RENDER-1…3)");
}

static void test_the_dump_and_the_document()
{
    Run r;
    r.ok("project new " + freshSong("dump") + " --name Song");
    r.ok("clip add --src kick.wav");
    r.ok("strip add --kind instrument --instrument pulsar");
    r.ok("clip add --strip ch_3");
    r.ok("note add pt_1 --pitch 60 --at 0");
    r.ok("send add ch_2 --to prt_1");
    const std::string stable = r.ok("state print --json --stable"), full = r.ok("state print --json");
    assert(!contains(stable, "\"revision\"") && contains(full, "\"revision\""));
    // every key the codec writes is a field the API document lists (the drift test of R-API-1)
    std::set<std::string> listed;
    for (const auto &f : appModelFields())
    {
        const auto dot = f.path.rfind('.');
        std::string last = dot == std::string::npos ? f.path : f.path.substr(dot + 1);
        if (last.size() > 2 && last.compare(last.size() - 2, 2, "[]") == 0) last.resize(last.size() - 2);
        listed.insert(last);
    }
    std::istringstream in(full);
    std::string line;
    while (std::getline(in, line))
    {
        const auto q = line.find('"');
        const auto c = line.find("\": ");
        if (q == std::string::npos || c == std::string::npos || c < q) continue;
        const std::string key = line.substr(q + 1, c - q - 1);
        if (!listed.count(key)) std::printf("    `%s` is written but not documented\n", key.c_str());
        assert(listed.count(key));
    }
    // two runs of the same lines give the same stable dump
    Run r2;
    r2.ok("project new " + freshSong("dump2") + " --name Song");
    r2.ok("clip add --src kick.wav");
    r2.ok("strip add --kind instrument --instrument pulsar");
    r2.ok("clip add --strip ch_3");
    r2.ok("note add pt_1 --pitch 60 --at 0");
    r2.ok("send add ch_2 --to prt_1");
    std::string s2 = r2.ok("state print --json --stable");
    const auto strip = [](const std::string &s) { // the two songs' FILE PATHS differ (and so their recents); nothing else may
        std::istringstream in(s);
        std::string line, out;
        while (std::getline(in, line))
            if (!contains(line, "\"projectPath\"") && !contains(line, "\"path\"")) out += line + "\n";
        return out;
    };
    assert(strip(stable) == strip(s2));
    const std::string json = r.ok("api --json"), md = r.ok("api --md");
    for (const auto &s : commandSpecs()) assert(contains(json, "\"verb\": \"" + s.verb + "\"") && contains(md, s.verb));
    for (const char *t : {"pulsar", "drumfactory"})
        assert(contains(json, std::string("\"type\": \"") + t + "\"") && contains(md, std::string("### `") + t + "`"));
    assert(contains(md, "| `filter.cutoff` | 20.0 … 20000.0 Hz | 20000.0 Hz |"));
    assert(r.ok("state print") == "screen project · Song · 120.0 bpm · 2 mixers · 3 strips · 2 lanes · 2 clips · unsaved\n");
    pass("state print --stable is deterministic and every key is documented; api lists every verb and every DSP parameter (R-API-1)");
}

// R-SET-4: every shortcut is an action whose keys are this machine's settings — read in any spelling, kept in one,
// refused when another action of the same keyboard has the combo, published with the defaults, and saved
static void test_keys_are_settings()
{
    // the combo, spelt one way: the window spells a press with it, the service a setting
    std::string c, err;
    assert(parseCombo("shift+ctrl+z", c, err) && c == "Ctrl+Shift+Z");
    assert(parseCombo(" alt + f12 ", c, err) && c == "Alt+F12");
    assert(parseCombo("Ctrl+,", c, err) && c == "Ctrl+Comma" && comboText(188, true, false, false) == c);
    assert(comboText('A', false, false, false) == "A" && comboText(7, false, false, false).empty()); // no such key
    assert(!parseCombo("Ctrl", c, err) && contains(err, "names no key"));
    assert(!parseCombo("Ctrl+Foo", c, err) && contains(err, "no key `Foo`"));
    assert(!parseCombo("Meta+A", c, err) && contains(err, "not Ctrl, Alt or Shift"));
    assert(keyCodeOf("F13") == 0 && keyCodeOf("pgdn") == 34 && keyCodeOf("space") == 32);
    std::vector<std::string> cs;
    assert(parseCombos("Ctrl+Y,ctrl+y, Ctrl+Shift+Z", cs, err) && cs == (std::vector<std::string>{"Ctrl+Y", "Ctrl+Shift+Z"}));
    assert(parseCombos("none", cs, err) && cs.empty() && combosText(cs) == "none");
    assert(!parseCombos("Ctrl+Z,,F5", cs, err) && contains(err, "an empty combo"));

    const std::string settings = scratch() + "/keys-settings.txt", recents = scratch() + "/keys-recents";
    fs::remove(settings);
    {
        Run r(settings, recents);
        const auto keyOf = [&](const std::string &id) -> const KeyActionModel & {
            for (const auto &k : r.svc.model().settings.keys)
                if (k.id == id) return k;
            assert(!"no such action");
            return r.svc.model().settings.keys[0];
        };
        // every action is published with its keys and its defaults, in the sheet's order
        assert(r.svc.model().settings.keys.size() == keyActions().size() && r.svc.model().settings.keys[0].id == "transport.play");
        assert(keyOf("transport.play").keys == std::vector<std::string>{"Space"} && keyOf("transport.stopHere").keys == std::vector<std::string>{"Ctrl+Space"});
        assert((keyOf("song.redo").keys == std::vector<std::string>{"Ctrl+Shift+Z", "Ctrl+Y"}) && keyOf("roll.octaveUp").area == "Piano roll");
        // R-FAM-8: the family's keys are actions like any other — New, Open, Save As
        assert(keyOf("song.new").keys == std::vector<std::string>{"Ctrl+N"} && keyOf("song.open").keys == std::vector<std::string>{"Ctrl+O"} &&
               keyOf("song.saveAs").keys == std::vector<std::string>{"Ctrl+Shift+S"} && keyOf("song.saveAs").area == "Song");
        for (const auto &a : r.svc.model().settings.keys) // no two actions of one keyboard share a default combo
            for (const auto &b : r.svc.model().settings.keys)
                if (a.id < b.id && keyGroup(a.area) == keyGroup(b.area))
                    for (const auto &k : a.defaults) assert(std::find(b.defaults.begin(), b.defaults.end(), k) == b.defaults.end());
        assert(contains(r.no("settings set key.song.save=Ctrl+N"), "(key.song.new)"));
        // set: any spelling in, the canonical one kept; the event names the action
        r.events.clear();
        r.ok("settings set key.transport.play=\"shift+ctrl+p, F5\"");
        assert((keyOf("transport.play").keys == std::vector<std::string>{"Ctrl+Shift+P", "F5"}) && keyOf("transport.play").defaults == std::vector<std::string>{"Space"});
        assert(r.events.size() == 1 && contains(r.events[0], "settings.changed what=key.transport.play"));
        assert(contains(r.ok("settings print"), "key.transport.play = Ctrl+Shift+P, F5"));
        // refused, naming why — and nothing changes
        assert(contains(r.no("settings set key.transport.plya=F6"), "did you mean: key.transport.play?"));
        assert(contains(r.no("settings set key.song.save=Ctrl+Nope"), "no key `Nope`"));
        assert(contains(r.no("settings set key.song.save=Ctrl+D"), "Ctrl+D is already \"Duplicate the clip\" (key.lanes.duplicate)"));
        assert(contains(r.no("settings set key.lanes.delete=F5"), "(key.transport.play)"));     // the song's areas are one keyboard
        assert(contains(r.no("settings set key.roll.copy=Ctrl+V"), "(key.roll.paste)"));          // the roll's is one too
        assert(keyOf("song.save").keys == std::vector<std::string>{"Ctrl+S"} && keyOf("lanes.delete").keys.size() == 2);
        // the roll's keys may be the song's (they shadow them while a roll has the keys); one line may swap two
        r.ok("settings set key.roll.selectAll=Ctrl+S");
        r.ok("settings set key.lanes.duplicate=none key.song.save=Ctrl+D");
        assert(keyOf("song.save").keys == std::vector<std::string>{"Ctrl+D"} && keyOf("lanes.duplicate").keys.empty());
        // default: back to the defaults, and no line in the file for it
        r.ok("settings set key.roll.selectAll=default key.song.save=Ctrl+S");
        assert(keyOf("roll.selectAll").keys == std::vector<std::string>{"Ctrl+A"});
        assert(!contains(r.ok("settings print"), "key.roll.selectAll") && !contains(r.ok("settings print"), "key.song.save"));
        assert(contains(r.ok("settings print --json"), "\"lanes.duplicate=none\""));
    }
    // the machine's keys survive the process; a hand-edited line that does not read is the defaults
    Run again(settings, recents);
    for (const auto &k : again.svc.model().settings.keys)
    {
        if (k.id == "transport.play") assert((k.keys == std::vector<std::string>{"Ctrl+Shift+P", "F5"}));
        if (k.id == "lanes.duplicate") assert(k.keys.empty());
    }
    const Settings hand = Settings::parse("key.song.save = Ctrl+Nope\nkey.song.undo = F9\n");
    assert(keysOf(*keyAction("song.save"), hand.keys) == std::vector<std::string>{"Ctrl+S"});
    assert(keysOf(*keyAction("song.undo"), hand.keys) == std::vector<std::string>{"F9"});
    pass("Hotkeys are settings (R-SET-4): every action published with its keys and defaults; key.<action> takes any spelling, keeps one, refuses a key another action of its keyboard has, none / default; saved");
}

// R-SAFE-1/2: an unsaved song is written beside itself — on the clock, and at once after a removal; a save or a close
// drops it; a session that died leaves it, the next open offers it, `project recover` restores it
static void test_autosave_and_recovery()
{
    const std::string settings = scratch() + "/as-settings.txt", recents = scratch() + "/as-recents";
    fs::remove(settings);
    fs::remove(recents);
    const std::string song = freshSong("autosave"), as = song + ".autosave";
    fs::remove(as);
    auto slurp = [](const std::string &path) {
        std::ifstream f(path);
        return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    };
    {
        Run r(settings, recents);
        r.ok("settings set autosave=1");
        r.ok("project new " + song + " --bpm 120");
        r.ok("clip add --instrument drumfactory --at 0 --length 4");          // an edit, not yet a second after opening
        assert(!fs::exists(as));
        r.events.clear();
        r.ok("wait 1.2");                                                // the clock: written beside it
        assert(fs::exists(as) && contains(slurp(as), "#aclip") && !contains(slurp(song), "#aclip"));
        bool said = false;
        for (const auto &e : r.events) said |= contains(e, "project.autosaved path=" + as);
        assert(said && !fs::exists(as + ".tmp"));                       // atomic: the temporary file is gone
        // a removal is written at once, not on the clock
        r.ok("clip add --instrument pulsar --at 4 --length 4");
        const std::string made = r.svc.model().clips.back().id;
        r.ok("wait 1.2");
        assert(contains(slurp(as), "id=" + made));
        r.ok("clip delete " + made);
        assert(!contains(slurp(as), "id=" + made));
        // a save drops it
        r.ok("project save");
        assert(!fs::exists(as));
        // edits after the save, then the session dies: no save, no close
        r.ok("set ch_2.gain=-6");
        r.ok("wait 1.2");
        assert(fs::exists(as) && contains(slurp(as), "gain=-6"));
    }
    {
        Run again(settings, recents);
        assert(!again.svc.model().recents.empty() && again.svc.model().recents[0].recovery); // Home's card says so
        const std::string out = again.ok("project open " + song);
        assert(contains(out, "recovery: " + as) && again.svc.model().recovery == song && again.svc.model().recoveryAge >= 0.0);
        assert(again.svc.model().strips[0].gain == 0.0 || again.svc.model().strips[1].gain == 0.0); // the SAVED song is what opened
        again.ok("project recover " + song);
        bool recovered = false;
        for (const auto &s : again.svc.model().strips) recovered |= s.id == "ch_2" && s.gain == -6.0;
        assert(recovered && again.svc.model().dirty && again.svc.model().recovery.empty() && again.svc.model().history[0].label == "Recovered");
        again.ok("project save");
        assert(!fs::exists(as) && contains(slurp(song), "gain=-6"));
        // refused, naming why
        assert(contains(again.no("project recover " + song), "no autosave for"));
        assert(contains(again.no("project discard-recovery " + song), "no autosave for"));
        // an unsaved edit, the session dies again; this time the saved one is kept
        again.ok("set ch_2.gain=-3");
        again.ok("wait 1.2");
        assert(fs::exists(as));
    }
    {
        Run third(settings, recents);
        assert(contains(third.ok("project open " + song), "recovery: "));
        third.ok("project discard-recovery " + song);
        assert(!fs::exists(as) && third.svc.model().recovery.empty());
        // closing is choosing: an unsaved edit's autosave goes with the close
        third.ok("set ch_2.gain=-1");
        third.ok("wait 1.2");
        assert(fs::exists(as));
        third.ok("project close");
        assert(!fs::exists(as));
        // off: nothing written
        third.ok("settings set autosave=off");
        third.ok("project open " + song);
        third.ok("set ch_2.gain=-2");
        third.ok("clip delete ac_1");
        third.ok("wait 1.2");
        assert(!fs::exists(as));
        assert(contains(third.no("settings set autosave=0"), "seconds from 1 to 3600, or off"));
    }
    pass("Autosave and recovery (R-SAFE-1/2): written beside an unsaved song on the clock and at once after a removal, atomically; a save or a close drops it; a dead session leaves it — Home marks the card, `project open` offers it, `project recover` restores it unsaved, `discard-recovery` drops it; off writes nothing");
}

static void test_the_machine_settings_folders_devices_and_recents()
{
    const std::string settings = scratch() + "/settings.txt", recents = scratch() + "/recents";
    fs::remove(settings);
    fs::remove(recents);
    {
        Run r(settings, recents);
        r.ok("settings set sampleRate=44100 bufferSize=512 output=card_a port.Phones=card_b:0");
        assert(r.svc.model().settings.sampleRate == 44100 && r.svc.model().settings.latencyMs == 11.6);
        assert(r.svc.model().settings.ports == std::vector<std::string>{"Phones=card_b:0"});
        assert(contains(r.no("settings set sampleRat=1"), "did you mean: sampleRate?"));
        assert(contains(r.no("settings set bufferSize=7"), "32 … 8192"));
        assert(contains(r.no("settings set port.Main=card_a"), "<device>:<first channel>"));
        r.ok("settings set showIds=on");                                  // R-UI-11: an agent can turn the ids on too
        assert(r.svc.model().settings.showIds && contains(r.ok("settings print"), "showIds = on"));
        assert(contains(r.no("settings set showIds=yes"), "showIds is on or off"));
        r.ok("folder add /music/Samples");
        r.ok("folder add /music/Loops");
        r.ok("folder move /music/Loops --to 0");
        assert((r.svc.model().settings.folders == std::vector<std::string>{"/music/Loops", "/music/Samples"}));
        assert(contains(r.no("folder add /nowhere"), "cannot list /nowhere"));
        assert(contains(r.no("folder add /music/Loops"), "already a sample folder"));
        r.ok("folder remove /music/Loops");
        assert(r.ok("browse /music/Samples") == "dir\tLoops\nsong\ta.slp\naudio\tkick.wav\nother\tnotes.txt\n");
        assert(r.svc.model().browser.entries[0].kind == "dir");          // folders first
        assert(contains(r.ok("devices list"), "out\tcard_b\t2 ch · 44100 Hz\tHeadphones"));
        assert(r.svc.model().devices.size() == 3);
        // a new song starts at the machine's rate; it lands on Home's recent list
        const std::string a = freshSong("recent_a"), b = freshSong("recent_b");
        r.ok("project new " + a + " --name First");
        assert(r.svc.model().sampleRate == 44100);
        r.ok("project new " + b + " --name Second");
        r.ok("project close");
        const auto &cards = r.svc.model().recents;
        assert(cards.size() == 2 && cards[0].name == "Second" && cards[1].name == "First" && cards[0].strips == 1);
    }
    // the machine's side survives the process: a second service reads the same files
    Run again(settings, recents);
    assert(again.svc.model().settings.output == "card_a" && again.svc.model().settings.folders == std::vector<std::string>{"/music/Samples"});
    assert(again.svc.model().settings.showIds);
    assert(again.svc.model().recents.size() == 2);
    again.ok("recents remove " + again.svc.model().recents[0].path);
    assert(again.svc.model().recents.size() == 1 && again.svc.model().recents[0].name == "First");
    fs::remove(again.svc.model().recents[0].path);
    Run third(settings, recents);
    assert(third.svc.model().recents[0].missing);                         // a deleted song is shown as missing
    {
        // a song opened by a RELATIVE path is remembered by its absolute one: a window started elsewhere finds it
        const fs::path was = fs::current_path();
        fs::current_path(scratch());
        fs::remove("relative_song.slp");
        third.ok("project new relative_song.slp --name Rel");
        third.ok("project close");
        fs::current_path(was);
        const std::string abs = (fs::path(scratch()) / "relative_song.slp").lexically_normal().string();
        assert(third.svc.model().recents[0].path == abs && !third.svc.model().recents[0].missing);
        third.ok("recents remove " + abs);
    }
    pass("the machine: settings, sample folders, browse, devices, recents (by absolute path) — saved, and read back by a second process (R-SET, R-HOME-1, R-BROWSE-1)");
}

namespace
{
    void waitFrames(Run &r, long long n)
    {
        for (int i = 0; i < 2000 && r.fake.capture->frames.load() < n; ++i) r.ok("wait 0.005");
        assert(r.fake.capture->frames.load() >= n);
    }
    float peakOf(const std::vector<float> &v, size_t from, size_t to)
    {
        float p = 0;
        for (size_t i = from; i < to && i < v.size(); ++i) p = std::max(p, std::fabs(v[i]));
        return p;
    }
}

static void test_live_playback_is_the_offline_render()
{
    Run r;
    r.ok("project new " + freshSong("live") + " --bpm 120");
    r.ok("strip add --kind instrument --instrument drumfactory");
    r.ok("clip add --strip ch_2 --length 8");
    r.ok("note add pt_1 --pitch 36 --at 0");
    r.ok("note add pt_1 --pitch 42 --at 0.5");
    r.ok("note add pt_1 --pitch 38 --at 1");
    r.ok("strip add --kind instrument --instrument pulsar");
    r.ok("clip add --strip ch_3 --length 8");
    r.ok("note add pt_2 --pitch 48 --at 0 --length 2");
    r.ok("strip add --kind bus --name Verb");
    r.ok("send add ch_3 --to ch_4 --gain -6");
    r.events.clear();
    r.ok("transport play");
    assert(r.svc.model().transport.playing && contains(r.events.back(), "[evt] transport.changed playing=1 position=0.0 loop=off"));
    waitFrames(r, 96000 + 4800); // 4 beats, and a tenth of a second more: the position is what is HEARD, a latency behind
    r.ok("transport stop");
    assert(!r.svc.model().transport.playing && r.svc.model().transport.position >= 4.0); // 4 beats heard
    r.ok("render --out " + scratch() + "/live.wav --ports --to 4 --bits 32f"); // the mix as mixed, undithered (R-EXPORT-1)
    const auto &port = r.fake.written[scratch() + "/live.Main.wav"];
    const auto &live = r.fake.capture->sink;
    // R-MIX-17: Pulsar's voice lags its notes by its half-band (15 samples); the render trims that from its start, live
    // plays it as it is heard — the same samples, that much later (a drum-only song: none)
    const size_t lag = (size_t)arstro::DeviceRegistry::create("pulsar")->latency();
    assert(lag == 15);
    for (size_t i = 0; i < lag; ++i) assert(std::fabs(live[2 * i]) < 1e-4f); // before: the warm-up's whisper, no note
    for (size_t i = 0; i + lag < 96000; ++i)
    {
        const size_t j = i + lag;
        if (live[2 * j] != port[0][i] || live[2 * j + 1] != port[1][i]) std::printf("    frame %zu: live %g offline %g\n", i, live[2 * j], port[0][i]);
        assert(live[2 * j] == port[0][i] && live[2 * j + 1] == port[1][i]);
    }
    assert(peakOf(live, 0, 2 * 96000) > 0.05f);
    pass("live playback on the clock device is the offline render, sample for sample, over 4 beats — later by the song's latency, which a render trims (R-PLAY-1, R-MIX-17)");
}

static void test_a_clip_is_trimmed_from_its_start()
{
    // R-CLIP-12 (user request 2026-12-04: "automation, clip, midi … should be able to shrink from left side not just from
    // right side"): `clip trim --start` moves where a clip begins, its end kept and what is heard where it was — measured:
    // the song rendered over what is left is the same samples before and after, for an audio clip, a note clip and an
    // automation clip; earlier goes back into the file, round the pattern, round the shape; ONE edit; refusals
    Run r;
    r.ok("project new " + freshSong("trim") + " --bpm 120");
    const std::string dir = scratch() + "/";
    // a file of twelve beats to trim into: the song's own render of a sine run (the fake decoder plays back what it wrote)
    r.ok("clip add --instrument pulsar --at 0 --length 12");          // ch_2, dv_1, ac_1, pt_1
    r.ok("notes add pt_1 \"C4@0:0.9 E4@1:0.9 G4@2:0.9 B4@3:0.9\"");
    r.ok("set dv_1.amp.release=10 dv_1.osc1.wave=sine");
    r.ok("render --out " + dir + "trim-source.wav --to 12 --bits 32f");
    r.ok("clip delete ac_1");
    const std::string audio = firstLine(r.ok("clip add --src " + dir + "trim-source.wav --at 2")); // twelve beats from beat 2
    const std::string notes = firstLine(r.ok("clip add --strip ch_2 --pattern pt_1 --at 0 --length 12")); // the notes again
    r.ok("auto create " + r.clip(audio)->track + ".gain");                                      // an automation clip over the audio's gain
    std::string au;
    for (const auto &c : r.svc.model().clips)
        if (c.kind == "automation") au = c.id;
    r.ok("set au_1.length=4");
    r.ok("auto point move au_1 --at 0 --value -12");
    r.ok("auto point add au_1 --at 2 --value 0");
    r.ok("set " + au + ".length=12");
    auto render = [&](const std::string &name) {
        r.ok("render --out " + dir + name + ".wav --from 5 --to 12 --bits 32f");
        return r.fake.written[dir + name + ".wav"];
    };
    const auto before = render("trim-before");
    const int depth = r.svc.model().undoDepth;
    r.ok("clip trim " + audio + " --start 5");                                   // audio: 3 beats later into its file
    r.ok("clip trim " + notes + " --start 4.5");                                 // notes: into its pattern
    r.ok("clip trim " + au + " --start 3");                             // automation: into its shape
    assert(r.svc.model().undoDepth == depth + 3);
    assert(r.clip(audio)->at == 5.0 && std::fabs(r.clip(audio)->in - 1.5) < 1e-9);                      // 3 beats at 120 = 1.5 s
    assert(r.clip(notes)->at == 4.5 && r.clip(notes)->offset == 0.5 && r.clip(notes)->length == 7.5);
    assert(r.clip(au)->at == 3.0 && r.clip(au)->offset == 3.0 && r.clip(au)->length == 9.0);
    const auto after = render("trim-after");
    assert(before.size() == 2 && after.size() == 2 && before[0].size() == after[0].size() && before[0].size() > 1000);
    double most = 0, loud = 0;
    for (int ch = 0; ch < 2; ++ch)
        for (size_t i = 0; i < before[(size_t)ch].size(); ++i)
        {
            most = std::max(most, (double)std::fabs(before[(size_t)ch][i] - after[(size_t)ch][i]));
            loud = std::max(loud, (double)std::fabs(before[(size_t)ch][i]));
        }
    assert(loud > 0.05 && most < 1e-6);
    // earlier again: the note clip round its pattern (4 beats), the automation round its shape; the audio back into its file
    r.ok("clip trim " + notes + " --start 1");
    assert(r.clip(notes)->at == 1.0 && r.clip(notes)->offset == 1.0 && r.clip(notes)->length == 11.0);
    r.ok("clip trim " + au + " --start 0.5");
    assert(r.clip(au)->offset == 0.5);
    r.ok("clip trim " + audio + " --start 3");
    assert(std::fabs(r.clip(audio)->in - 0.5) < 1e-9);
    assert(contains(r.no("clip trim " + audio + " --start 1"), "it can start no earlier than 2.0"));   // the file begins there
    assert(contains(r.no("clip trim " + audio + " --start 14"), "'s end (14.0)"));
    assert(contains(r.no("clip trim " + audio + " --start -1"), "beats ≥ 0"));
    r.ok("set " + audio + ".loop=true");
    assert(contains(r.no("clip trim " + audio + " --start 4"), "loops"));
    // the file keeps an automation clip's offset, and opens to the same song
    r.ok("project save");
    assert(contains(r.text(), "offset=0.5"));
    pass("`clip trim --start` (R-CLIP-12): an audio, a note and an automation clip begun later render the same samples over what is left; earlier reads back into the file, round the pattern and the shape; refusals; one edit each");
}

static void test_a_drum_is_asked_for_by_name()
{
    // R-INST-17: Drum Factory's own drums from a shell — `device recipes [kind]` lists them, `device draw --recipe`
    // makes one the device's sound (rendered here, kept beside the song, tuned to its root), ONE edit
    Run r;
    r.ok("project new " + freshSong("recipe") + " --bpm 120");
    r.ok("clip add --instrument drumfactory --at 0 --length 4"); // ch_2, dv_1
    r.ok("clip add --instrument pulsar --at 0 --length 4");      // ch_3, dv_2
    const std::string snares = r.ok("device recipes snare");
    assert(contains(snares, "Snare: Trap Snare\n") && !contains(snares, "Kick:"));
    const std::string all = r.ok("device recipes");
    assert(std::count(all.begin(), all.end(), '\n') >= 150 && contains(all, "Kick: ") && contains(all, "Hat: ") && contains(all, "808: "));
    assert(contains(r.no("device recipes zither"), "no drums of kind `zither` (kinds: Kick 808 Snare"));
    const int depth = r.svc.model().undoDepth;
    const std::string kept = r.ok("device draw dv_1 --recipe \"trap snare\""); // (a name whatever its case)
    assert(contains(kept, "-dv_1-drawn-1.wav") && r.svc.model().undoDepth == depth + 1);
    assert(contains(r.ok("get dv_1.sample"), "-dv_1-drawn-1.wav"));
    bool wrote = false;
    for (const auto &w : r.fake.written)
        if (contains(w.first, "-dv_1-drawn-1.wav")) wrote = !w.second.empty() && w.second[0].size() > 2000; // a snare: a fraction of a second of sound
    assert(wrote);
    assert(contains(r.no("device draw dv_1 --recipe \"Trap Snar\""), "did you mean: Trap Snare?"));
    assert(contains(r.no("device draw dv_2 --recipe \"Trap Snare\""), "plays no drawn sound"));
    assert(contains(r.no("device draw dv_1 --recipe \"Trap Snare\" --data AAAA"), "--recipe or --data, not both"));
    r.ok("undo");
    assert(!contains(r.ok("get dv_1.sample"), "drawn"));
    pass("a drum by name (R-INST-17): `device recipes` lists Drum Factory's 150-odd drums by kind; `device draw --recipe` renders one into a file beside the song and makes it the device's sound in ONE edit; a near name is offered, a synth refused");
}

static void test_an_instrument_is_duplicated()
{
    // R-LANE-7: `strip duplicate` — the strip, its rack with every value, its sends, a track under the first one's;
    // --with-clips its clips too (linked); refusals; one undo
    Run r;
    r.ok("project new " + freshSong("dupinst") + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 4");      // ch_2, dv_1, ac_1, pt_1
    r.ok("clip add --instrument drumfactory --at 0 --length 4"); // ch_3, dv_2, ac_2
    r.ok("strip add --kind bus --name Verb");                    // ch_4
    r.ok("send add ch_2 --to ch_4 --gain -9");
    r.ok("set dv_1.filter.cutoff=700 dv_1.osc1.wave=pulse dv_1.delay.on=on ch_2.gain=-5 ch_2.pan=0.25");
    const auto lanesBefore = r.svc.model().lanes.size();
    std::string firstLane;
    for (const auto &l : r.svc.model().lanes)
        if (l.strip == "ch_2") firstLane = l.id;
    assert(!firstLane.empty());
    const int depth = r.svc.model().undoDepth;
    const std::string id = r.ok("strip duplicate ch_2");
    assert(contains(id, "ch_5"));
    const auto &m = r.svc.model();
    const arstro::solaris::StripModel *made = nullptr;
    for (const auto &s : m.strips)
        if (s.id == "ch_5") made = &s;
    assert(made && made->kind == "instrument" && made->name == "Pulsar 2" && made->gain == -5.0 && made->pan == 0.25 && m.undoDepth == depth + 1);
    // its rack: a device of its own, every value the first one's
    assert(made->devices.size() == 1 && made->devices[0].id == "dv_3" && made->devices[0].type == "pulsar");
    assert(r.ok("get dv_3.filter.cutoff") == "700.0\n" && r.ok("get dv_3.osc1.wave") == "pulse\n" && r.ok("get dv_3.delay.on") == "on\n");
    // its send; its track right under the first one's; no clips
    int order1 = -1, order2 = -1;
    made = nullptr; // (the model was refreshed by the lines above: found again)
    for (const auto &s : m.strips)
        if (s.id == "ch_5") made = &s;
    assert(made && made->sends.size() == 1 && made->sends[0].to == "ch_4" && made->sends[0].gain == -9.0);
    for (const auto &l : m.lanes)
    {
        if (l.id == firstLane) order1 = l.order;
        if (l.strip == "ch_5") order2 = l.order;
    }
    assert(m.lanes.size() == lanesBefore + 1 && order2 == order1 + 1 && m.clips.size() == 2);
    for (const auto &a : m.lanes)
        for (const auto &b : m.lanes) assert(a.id == b.id || a.order != b.order); // every lane still its own place
    r.ok("set dv_3.filter.cutoff=5000");                         // … its values its own from here
    assert(r.ok("get dv_1.filter.cutoff") == "700.0\n");
    r.ok("undo");                                                // (the cutoff)
    r.ok("undo");                                                // the duplicate: gone whole
    assert(r.svc.model().strips.size() == 4 && r.svc.model().lanes.size() == lanesBefore && contains(r.no("get dv_3.filter.cutoff"), "dv_3"));
    // --with-clips: its clips too, on the new track, playing the SAME pattern (linked, R-CLIP-3)
    r.ok("strip duplicate ch_2 --with-clips --name Lead");
    const arstro::solaris::ClipModel *copy = nullptr, *first = nullptr;
    for (const auto &c : r.svc.model().clips)
    {
        if (c.track == "ch_5") copy = &c;
        if (c.id == "ac_1") first = &c;
    }
    std::string newLane;
    for (const auto &l : r.svc.model().lanes)
        if (l.strip == "ch_5") newLane = l.id;
    assert(copy && first && copy->pattern == first->pattern && copy->at == first->at && copy->lane == newLane && r.svc.model().clips.size() == 3);
    for (const auto &s : r.svc.model().strips)
        if (s.id == "ch_5") assert(s.name == "Lead");
    // refusals
    assert(contains(r.no("strip duplicate ch_4"), "is a bus strip"));
    assert(contains(r.no("strip duplicate ch_99"), "no strip `ch_99`"));
    // the song with it is a valid file: saved, opened, the same
    r.ok("project save");
    pass("`strip duplicate` (R-LANE-7): a second instrument — the strip, a rack of its own with every value, its sends, a track under the first one's; --with-clips its clips on it, linked; a bus refused; one undo");
}

static void test_a_note_edit_while_playing_keeps_what_sounds()
{
    // R-PLAY-4 (user request 2026-12-03: "when add a note during playing, don't mute the playing, just don't play the
    // note sound"): the same song played twice — once left alone, once edited as it plays
    auto song = [](Run &r, const char *name) {
        r.ok("project new " + freshSong(name) + " --bpm 120");
        r.ok("strip add --kind instrument --instrument pulsar");
        r.ok("clip add --strip ch_2 --length 16");
        r.ok("note add pt_1 --pitch 48 --at 0 --length 12"); // one long note: an engine replaced would cut it
        r.ok("set dv_1.reverb.on=on");
        r.ok("transport play");
    };
    Run a, b;
    song(a, "noteswap-a");
    waitFrames(a, 5 * 24000);
    a.ok("transport stop");
    song(b, "noteswap-b");
    waitFrames(b, 24000);          // a beat in …
    b.ok("note add pt_1 --pitch 72 --at 3 --length 0.5");   // … a note ahead of the position,
    b.ok("note add pt_1 --pitch 60 --at 0.5 --length 8");   // … and one AROUND it: not struck now
    assert(b.svc.noteSwaps() == 2);
    waitFrames(b, 5 * 24000);
    b.ok("transport stop");        // (the capture is read once its thread is done)
    const auto &plain = a.fake.capture->sink, &edited = b.fake.capture->sink;
    assert(plain.size() >= 2 * 5 * 24000 && edited.size() >= 2 * 5 * 24000);
    // until the new note's start the two are the same samples: the long note rang through both edits, the note placed
    // around the position made no sound
    const size_t three = 3 * 24000;
    for (size_t i = 0; i < 2 * three; ++i)
    {
        if (plain[i] != edited[i]) std::printf("    sample %zu: plain %g edited %g\n", i, plain[i], edited[i]);
        assert(plain[i] == edited[i]);
    }
    assert(peakOf(plain, 2 * 24000, 2 * three) > 0.01f);
    // … and the note ahead is heard when its start comes
    double diff = 0;
    for (size_t i = 2 * (three + 2400); i < 2 * (three + 12000); ++i) diff = std::max(diff, (double)std::fabs(plain[i] - edited[i]));
    assert(diff > 0.01);

    // a note removed while it sounds is let go: its release, then silence (no reverb here: its tail would ring on)
    Run c;
    c.ok("project new " + freshSong("noteswap-c") + " --bpm 120");
    c.ok("strip add --kind instrument --instrument pulsar");
    c.ok("clip add --strip ch_2 --length 16");
    c.ok("note add pt_1 --pitch 48 --at 0 --length 12");
    c.ok("transport play");
    waitFrames(c, 24000);
    c.ok("note delete pt_1 --pitch 48 --at 0");
    assert(c.svc.noteSwaps() == 1);
    const long long gone = c.fake.capture->frames.load();
    waitFrames(c, gone + 2 * 24000);
    // undo is such an edit too (the note is back, and not struck); one that changes the graph still replaces the engine
    c.ok("undo");
    assert(c.svc.noteSwaps() == 2);
    c.ok("set pt_1.length=8");
    assert(c.svc.noteSwaps() == 3);
    c.ok("clip move ac_1 --at 1");
    c.ok("strip add --kind bus");
    assert(c.svc.noteSwaps() == 3 && c.svc.model().transport.playing);
    c.ok("transport stop");
    const auto &let = c.fake.capture->sink;
    assert(peakOf(let, 0, 2 * 24000) > 0.01f);
    assert(peakOf(let, 2 * (size_t)(gone + 36000), 2 * (size_t)(gone + 48000)) < 1e-3f);
    pass("a note added, removed or undone while playing reaches the engine as notes only: what sounds rings on sample for sample, a note placed around the position is not struck, a note ahead is heard at its start, a note removed is let go; a graph edit still replaces the engine (R-PLAY-4)");
}

static void test_the_metronome_clicks_live_and_never_in_a_render()
{
    Run r;
    const std::string dir = scratch();
    r.ok("project new " + freshSong("click") + " --bpm 120");       // an empty song: every sound is the click
    r.ok("settings set metronome=on metronomeLevel=0");
    r.ok("transport play");
    waitFrames(r, 4 * 24000 + 4800);
    r.ok("transport stop");
    const auto &live = r.fake.capture->sink;
    // a click on every beat (24 000 frames at 120 bpm), starting on its exact sample
    for (int k = 0; k <= 4; ++k)
    {
        const size_t at = (size_t)k * 24000;
        const float on = peakOf(live, 2 * at, 2 * (at + 2400));
        const float before = k == 0 ? 0.0f : peakOf(live, 2 * (at - 48), 2 * at);
        if (!(on > 0.05f && before < 0.1f * on)) std::printf("    beat %d: click %.4f, just before %.4f\n", k, on, before);
        assert(on > 0.05f && before < 0.1f * on);
    }
    // the bar's first is another pad: beat 0 (cowbell) is not beat 1 (rim)
    float diff = 0;
    for (size_t i = 0; i < 2400; ++i) diff = std::max(diff, std::fabs(live[2 * i] - live[2 * (24000 + i)]));
    assert(diff > 0.05f);
    // off while playing: heard at once — the next beats are silent
    const size_t mark = live.size() / 2;
    r.ok("transport play");
    r.ok("settings set metronome=off");
    waitFrames(r, (long long)mark + 3 * 24000);
    r.ok("transport stop");
    assert(peakOf(r.fake.capture->sink, 2 * (mark + 24000), 2 * (mark + 3 * 24000)) == 0.0f);
    // never in a render: on or off, the same bytes (here: silence)
    r.ok("settings set metronome=on");
    r.ok("render --out " + dir + "/on.wav --to 4");
    r.ok("settings set metronome=off");
    r.ok("render --out " + dir + "/off.wav --to 4");
    assert(r.fake.written[dir + "/on.wav"] == r.fake.written[dir + "/off.wav"]);
    assert(peakOf(r.fake.written[dir + "/on.wav"][0], 0, 96000) == 0.0f);
    pass("metronome: a click on every beat's exact sample while playing, the bar's first another pad, off at once; never in a render (R-TIME-4, R-EDM-2)");
}

static void test_the_metronome_follows_the_tempo_map()
{
    // R-TEMPO-1: 120 bpm, then 60 from beat 2 — playing, a click on each beat where the map puts it (0, 0.5, 1, 2, 3 s),
    // none where 120's grid would have put beat 3; stopped, the time bar's beat and tempo through the map
    Run r;
    r.ok("project new " + freshSong("clickmap") + " --bpm 120");
    r.ok("tempo add --at 2 --bpm 60");
    r.ok("settings set metronome=on metronomeLevel=0");
    r.ok("transport play");
    waitFrames(r, 144000 + 4800);
    r.ok("transport stop");
    const auto &live = r.fake.capture->sink;
    for (size_t at : {(size_t)0, (size_t)24000, (size_t)48000, (size_t)96000, (size_t)144000})
    {
        const float on = peakOf(live, 2 * at, 2 * (at + 2400)), before = at == 0 ? 0.0f : peakOf(live, 2 * (at - 48), 2 * at);
        if (!(on > 0.05f && before < 0.1f * on)) std::printf("    at %zu: click %.4f, just before %.4f\n", at, on, before);
        assert(on > 0.05f && before < 0.1f * on);
    }
    assert(peakOf(live, 2 * 72000, 2 * (72000 + 2400)) == 0.0f); // 120's beat 3: nothing there now
    const double pos = r.svc.model().transport.position;
    assert(pos > 3.0 && std::fabs(r.svc.model().transport.tempo - 60.0) < 1e-9);
    // played from beat 3: it starts on that beat's sample — its click at once, the next a second on
    const size_t mark = live.size() / 2;
    r.ok("transport play --from 3");
    waitFrames(r, (long long)mark + 48000 + 4800);
    r.ok("transport stop");
    const auto &again = r.fake.capture->sink;
    const float first = peakOf(again, 2 * mark, 2 * (mark + 2400)), next = peakOf(again, 2 * (mark + 48000), 2 * (mark + 48000 + 2400));
    std::printf("    from beat 3: %.3f at once, %.3f a second on, %.4f between\n", first, next, peakOf(again, 2 * (mark + 12000), 2 * (mark + 36000)));
    assert(first > 0.05f && next > 0.05f && peakOf(again, 2 * (mark + 12000), 2 * (mark + 36000)) == 0.0f);
    pass("the metronome follows the tempo map (R-TEMPO-1): a click where the map puts each beat — none on the old grid; the time bar's beat and tempo through it; played from beat 3, its sample");
}

static void test_audition_plays_a_sample_outside_the_song()
{
    Run r;
    r.ok("project new " + freshSong("audition") + " --bpm 120");
    r.ok("settings set auditionLevel=-6");
    r.events.clear();
    // the browser's preview: heard now, outside the song (R-EDM-9) — not an edit
    r.ok("audition kick.wav");
    assert(r.svc.model().audition.playing && contains(r.events.back(), "[evt] audition.changed") && contains(r.events.back(), "playing=1"));
    assert(!r.svc.model().dirty);                                    // not an edit: the song stays saved
    waitFrames(r, 24000);                                             // the fake decoder: half a second at 48 kHz
    const auto &live = r.fake.capture->sink;
    const double g = std::pow(10.0, -6.0 / 20.0);
    bool exact = true;
    for (int i = 0; i < 24000; ++i)
    {
        const float x = (float)(0.5 * std::sin(2 * M_PI * 1000.0 * i / 48000));
        exact &= live[(size_t)(2 * i)] == (float)(g * x) && live[(size_t)(2 * i + 1)] == (float)(g * x);
    }
    assert(exact);
    // to its end it stops itself: said in the model and the stream
    r.ok("wait 0.05");
    assert(!r.svc.model().audition.playing && r.svc.model().audition.progress == 1.0);
    bool ended = false;
    for (const auto &e : r.events) ended |= contains(e, "[evt] audition.changed") && contains(e, "playing=0");
    assert(ended);
    // refusals name why; stop with nothing playing is fine
    assert(contains(r.no("audition missing.wav"), "cannot read missing.wav"));
    r.ok("audition stop");
    pass("audition: a sample heard now through the device at the audition level, sample for sample, outside the song (not an edit); it stops itself at its end, said (R-EDM-9)");
}

namespace
{
    // the preview's thread writes until a second of quiet, then closes: wait until the sink stops growing
    void waitQuiet(Run &r)
    {
        long long last = -1;
        for (int stable = 0, k = 0; stable < 4 && k < 400; ++k)
        {
            r.ok("wait 0.02");
            const long long now = r.fake.capture->frames.load();
            stable = now == last ? stable + 1 : 0;
            last = now;
        }
    }
}

static void test_a_note_preview_is_the_strip_heard_outside_the_song()
{
    Run r;
    r.ok("project new " + freshSong("preview") + " --bpm 120");
    r.ok("strip add --kind instrument --instrument pulsar");          // ch_2, its Pulsar dv_1
    r.ok("set dv_1.osc1.wave=sine dv_1.osc2.level=0 dv_1.filter.cutoff=20000 dv_1.amp.attack=0 dv_1.amp.release=20 dv_1.voice.phase=reset dv_1.voice.drift=0");
    r.ok("set ch_2.gain=-3 ch_2.pan=0.25");                          // its fader and pan are part of its sound
    const int depth = r.svc.model().undoDepth;
    r.events.clear();
    r.ok("note preview ch_2 A4 --length 0.5 --vel 90");
    assert(contains(r.events.back(), "[evt] note.previewed strip=ch_2 pitch=69"));
    waitQuiet(r);
    assert(r.svc.model().undoDepth == depth);                          // not an edit
    std::vector<float> heard = r.fake.capture->sink;
    // the strip in the song, rendered: the same note on the same strip — the preview IS that sound
    r.ok("clip add --strip ch_2 --length 1");
    r.ok("note add pt_1 --pitch 69 --at 0 --length 0.5 --vel 90");
    r.ok("render --out " + scratch() + "/preview.wav --ports --to 1");
    const auto &port = r.fake.written[scratch() + "/preview.Main.wav"];
    float worst = 0.0f;
    const size_t lag = (size_t)arstro::DeviceRegistry::create("pulsar")->latency(); // heard as played; a render trims it (R-MIX-17)
    for (size_t i = 0; i + lag < 24000; ++i)
        worst = std::max({worst, std::fabs(heard[2 * (i + lag)] - port[0][i]), std::fabs(heard[2 * (i + lag) + 1] - port[1][i])});
    assert(worst < 1e-6f && peakOf(heard, 0, 2 * 12000) > 0.05f);
    // it ends: silence after its note and its release, then the stream closes
    assert(peakOf(heard, 2 * 14400, heard.size()) < 1e-4f);
    // a preview started while one rings takes over with a fade — never a jump the sine itself cannot make
    r.fake.capture->sink.clear();
    r.ok("set dv_1.amp.release=2000");                                // the first note would ring on
    r.ok("note preview ch_2 60 --length 2");
    r.ok("wait 0.01");
    r.ok("note preview ch_2 67 --length 0.25");
    waitQuiet(r);
    const auto &both = r.fake.capture->sink;
    float step = 0.0f, peak = 0.0f;
    for (size_t i = 2; i + 1 < both.size(); i += 2)
    {
        step = std::max(step, std::fabs(both[i] - both[i - 2]));
        peak = std::max(peak, std::fabs(both[i]));
    }
    if (!(peak > 0.05f && step < 0.08f * peak)) std::printf("    peak %g step %g\n", peak, step);
    assert(peak > 0.05f && step < 0.08f * peak);                       // a sine at 392 Hz moves ≤ 0.051·peak a sample
    // refusals name why; none is an edit
    assert(contains(r.no("note preview ch_1 60"), "plays no notes"));
    assert(contains(r.no("note preview ch_9 60"), "no strip 'ch_9'"));
    assert(contains(r.no("note preview ch_2 128"), "0–127"));
    assert(contains(r.no("note preview ch_2 60 --vel 0"), "--vel"));
    pass("`note preview`: a note through the strip's chain — its instrument, fader and pan — is the strip's sound in the song sample for sample, outside it (not an edit); it ends after its tail; a second takes over with a fade, no jump (R-ROLL-7)");
}

static void test_notes_move_and_delete_a_selection_as_one_edit()
{
    Run r;
    r.ok("project new " + freshSong("selection") + " --bpm 120");
    r.ok("pattern new --name Fig --length 4");
    r.ok("notes add pt_1 \"C4@0:2 E4@0.25:1.75 G4@0.5 C5@0.75 E5@1\"");
    const int depth = r.svc.model().undoDepth;
    // the upper three moved a beat later and up a fifth: ONE edit, the rest untouched
    r.ok("notes move pt_1 \"G4@0.5 C5@0.75 E5@1\" --by 1 --semi 7");
    // the notes as they are NOW: a reference held across a command dangles (each refresh rebuilds the model)
    auto notesNow = [&]() -> const std::vector<NoteModel> & { return r.svc.model().patterns[0].notes; };
    auto has = [&](int pitch, double at) {
        for (const auto &x : notesNow())
            if (x.pitch == pitch && std::fabs(x.at - at) < 1e-9) return true;
        return false;
    };
    assert(notesNow().size() == 5 && has(60, 0) && has(64, 0.25) && has(74, 1.5) && has(79, 1.75) && has(83, 2.0) && !has(67, 0.5));
    assert(r.svc.model().undoDepth == depth + 1);
    r.ok("undo");
    assert(has(67, 0.5) && has(72, 0.75) && has(76, 1.0));
    // refused whole, naming the first: no such note; onto a note not moved; out of range; before beat 0
    assert(contains(r.no("notes move pt_1 \"G4@0.5 A4@3\" --by 1"), "`A4@3`: pt_1 has no note there"));
    assert(contains(r.no("notes move pt_1 \"G4@0.5\" --by -0.5 --semi -7"), "would land on 60@0, which is not moved"));
    assert(contains(r.no("notes move pt_1 \"E5@1\" --semi 60"), "outside 0–127"));
    assert(contains(r.no("notes move pt_1 \"C4@0\" --by -1"), "before beat 0"));
    assert(has(67, 0.5) && notesNow().size() == 5);                             // nothing moved
    // a selection moved onto its own old places is fine (a chord moved up together)
    r.ok("notes move pt_1 \"C4@0 E4@0.25\" --semi 4");
    assert(has(64, 0) && has(68, 0.25));
    // deleted as one edit
    const int d2 = r.svc.model().undoDepth;
    r.ok("notes delete pt_1 \"G4@0.5 C5@0.75\"");
    assert(notesNow().size() == 3 && !has(67, 0.5) && !has(72, 0.75) && r.svc.model().undoDepth == d2 + 1);
    assert(contains(r.no("notes delete pt_1 \"G4@0.5\""), "has no note there"));
    pass("`notes move` / `notes delete`: a selection moved (beats and semitones) or removed as ONE edit; refused whole naming the first — no note, onto a note not moved, out of range, before 0 (R-ROLL-8)");
}

static void test_a_pattern_grows_to_hold_its_notes()
{
    Run r;
    r.ok("project new " + freshSong("grow") + " --bpm 120");
    r.ok("strip add --kind instrument --instrument pulsar");
    r.ok("clip add --strip ch_2 --length 4");                       // ac_1 plays pt_1 whole (4 beats)
    r.ok("clip add --strip ch_2 --pattern pt_1 --at 8 --length 2");  // ac_2: cut shorter
    r.ok("clip add --strip ch_2 --pattern pt_1 --at 16 --length 12"); // ac_3: looping on past it
    auto pt = [&]() { return r.svc.model().patterns[0]; };
    auto clipLen = [&](const std::string &id) {
        for (const auto &c : r.svc.model().clips)
            if (c.id == id) return c.length;
        return -1.0;
    };
    const int depth = r.svc.model().undoDepth;
    // a note written past the end: the pattern grows to the end of the bar that holds it, in the same edit
    assert(contains(r.ok("note add pt_1 --pitch 60 --at 5 --length 0.5"), "pt_1 grew to 8 beats to hold its notes; ac_1 with it"));
    assert(pt().length == 8.0 && clipLen("ac_1") == 8.0 && clipLen("ac_2") == 2.0 && clipLen("ac_3") == 12.0);
    assert(r.svc.model().undoDepth == depth + 1);
    r.ok("undo");                                                       // one step back takes both
    assert(pt().length == 4.0 && clipLen("ac_1") == 4.0 && pt().notes.empty());
    // a note within the end changes nothing; one resized past it grows it; one moved past it, and a selection
    r.ok("note add pt_1 --pitch 60 --at 3");
    assert(pt().length == 4.0);
    assert(contains(r.ok("note move pt_1 --pitch 60 --at 3 --length 2"), "grew to 8 beats"));
    assert(pt().length == 8.0 && clipLen("ac_1") == 8.0);
    r.ok("notes add pt_1 \"E4@0 G4@1\"");
    assert(contains(r.ok("notes move pt_1 \"E4@0 G4@1\" --by 9"), "grew to 12 beats"));
    assert(pt().length == 12.0 && clipLen("ac_1") == 12.0);
    // the end set back by hand stays (R-ROLL-5); the audit names what it leaves outside
    r.ok("set pt_1.length=4");
    assert(pt().length == 4.0 && contains(r.ok("audit"), "past its end: pt_1"));
    pass("A pattern grows to hold its notes (R-ROLL-9): added, resized or moved past the end, it reaches the end of that bar in the same edit (one undo); a clip that played it whole grows with it, one cut shorter or looping on stays; set back by hand it stays, and the audit names what is outside");
}

static void test_edits_while_playing_are_heard()
{
    Run r;
    r.ok("project new " + freshSong("liveedit") + " --bpm 120");
    r.ok("transport play");                                     // an empty song: silence…
    waitFrames(r, 12000);
    r.ok("clip add --src tone.wav --length 64");                // …a STRUCTURAL edit: a new engine swapped in
    const long long added = r.fake.capture->frames.load();
    waitFrames(r, added + 24000);
    r.ok("set ch_2.gain=-120");                                 // a LIVE edit: a message, the next block
    const long long muted = r.fake.capture->frames.load();
    waitFrames(r, muted + 24000);
    r.ok("transport stop");
    const auto &v = r.fake.capture->sink;
    assert(peakOf(v, 0, 2 * 11000) == 0.0f);                    // before the clip existed
    assert(peakOf(v, 2 * (added + 4096), 2 * (added + 12000)) > 0.3f);  // the tone, after the swap
    assert(peakOf(v, 2 * (muted + 4096), 2 * (muted + 24000)) < 1e-5f); // gone after −120 dB
    assert(contains(r.no("transport play --from -1"), "--from"));
    Run cannot;
    cannot.fake.canPlay = false;
    SolarisService mute(cannot.fake.host());
    std::string err;
    mute.dispatchText("project new " + freshSong("noout"), err);
    assert(!mute.dispatchText("transport play", err) && err == "this build cannot play audio (no output stream)");
    pass("while playing: a clip added is heard (an engine swap); a gain change is heard at the next block (R-PLAY-1)");
}

static void test_meters_measure_what_plays()
{
    // R-METER-1, R-METER-2: a 1 kHz sine at 0.5 in both channels reads −6.02 LUFS (BS.1770-4: a full-scale sine in
    // both is 0), −6.02 dBTP, correlation 1, its 1/6-octave band at −6 dB; RMS 0.354; held 0.5
    Run r;
    r.ok("project new " + freshSong("meters") + " --bpm 120");
    for (int k = 0; k < 16; ++k) r.ok("clip add --src tone.wav --at " + std::to_string(k) + " --length 1"); // 8 s: a beat is the tone's half second
    r.fake.capture->sink.reserve(2 * 2000000);
    r.ok("transport play");
    waitFrames(r, 96000);
    const LoudnessModel &l = r.svc.model().loudness;
    const TransportModel &t = r.svc.model().transport;
    if (std::fabs(l.integrated + 6.02) > 0.2 || std::fabs(l.truePeak + 6.02) > 0.2)
        std::printf("    momentary %.3f short %.3f integrated %.3f true peak %.3f corr %.3f band34 %.3f\n", l.momentary, l.shortTerm,
                    l.integrated, l.truePeak, l.correlation, l.spectrum.size() > 34 ? l.spectrum[34] : 0.0);
    assert(std::fabs(l.momentary + 6.02) < 0.2 && std::fabs(l.shortTerm + 6.02) < 0.3 && std::fabs(l.integrated + 6.02) < 0.2);
    assert(std::fabs(l.truePeak + 6.02) < 0.2 && l.correlation > 0.99);
    assert(l.spectrum.size() == 61 && std::fabs(l.spectrum[34] + 6.02) < 1.5 && l.spectrum[22] < l.spectrum[34] - 20.0);
    const StripModel *ch = r.strip("ch_2");
    assert(std::fabs(ch->rms[0] - 0.3536f) < 0.02f && std::fabs(ch->rms[1] - 0.3536f) < 0.02f && ch->rms[0] < ch->peak[0]);
    assert(std::fabs(ch->hold[0] - 0.5f) < 0.01f && !ch->clip);
    assert(std::fabs(t.masterRms[0] - 0.3536f) < 0.02f && std::fabs(t.masterHold[1] - 0.5f) < 0.01f && !t.masterClip);
    // over full scale: the clip lights latch, on the strip and the master
    r.ok("set ch_2.gain=12");
    waitFrames(r, r.fake.capture->frames.load() + 24000);
    assert(r.strip("ch_2")->clip && t.masterClip && r.strip("ch_2")->hold[0] > 1.0f);
    // a meters clear while playing: the audio thread takes it without allocating
    gThreadAllocs = 0;
    gCountThreads = true;
    r.ok("set ch_2.gain=0");
    r.ok("meters clear");
    waitFrames(r, r.fake.capture->frames.load() + 24000);
    gCountThreads = false;
    const long allocs = gThreadAllocs.load();
    if (allocs) std::printf("    %ld allocations on the audio thread\n", allocs);
    assert(allocs == 0);
    assert(!r.strip("ch_2")->clip && !t.masterClip && r.strip("ch_2")->hold[0] < 0.51f);
    assert(std::fabs(l.integrated + 6.02) < 0.3 && std::fabs(l.truePeak + 6.02) < 0.2); // started again: −6 since the clear, not the +6 before it
    assert(std::any_of(r.events.begin(), r.events.end(), [](const std::string &e) { return contains(e, "meters.cleared"); }));
    // a latch outlives a stop; the bars fall to nothing
    r.ok("set ch_2.gain=12");
    waitFrames(r, r.fake.capture->frames.load() + 24000);
    r.ok("transport stop");
    assert(r.strip("ch_2")->clip && t.masterClip && r.strip("ch_2")->peak[0] == 0.0f && r.strip("ch_2")->rms[0] == 0.0f);
    assert(std::fabs(l.integrated) < 20.0);                     // the loudness is kept after a stop, to be read
    r.ok("set ch_2.gain=0");                                     // an edit refreshes the model: still lit
    assert(r.strip("ch_2")->clip && r.svc.model().transport.masterClip);
    r.ok("meters clear");
    assert(!r.strip("ch_2")->clip && !r.svc.model().transport.masterClip && r.svc.model().loudness.integrated == -144.0);
    pass("the meters (R-METER-1, R-METER-2): a −6 dBFS sine reads −6.02 LUFS momentary, short-term and integrated, −6.02 dBTP, "
         "correlation 1, its 1/6-octave band; RMS 0.354 and a held 0.5 on the strip and the master; over full scale the clip "
         "lights latch through a stop and an edit; `meters clear` puts them out and starts the loudness again, with no allocation");
}

static void test_held_peak_holds_then_falls()
{
    // R-METER-2: one second of tone, then silence — held 1.5 s after the last peak, then falling 20 dB a second
    Run r;
    r.ok("project new " + freshSong("hold") + " --bpm 120");
    r.ok("clip add --src tone.wav --at 0 --length 1");
    r.ok("clip add --src tone.wav --at 1 --length 1");
    r.fake.capture->sink.reserve(2 * 2000000);
    r.ok("transport play");
    waitFrames(r, 48000 * 17 / 10);                              // 1.7 s: the tone ended 0.7 s ago
    const StripModel *ch = r.strip("ch_2");
    const float held = ch->hold[0], rms = ch->rms[0];
    assert(ch->peak[0] == 0.0f && held > 0.49f && rms < 0.25f); // the bar has fallen; the held line has not
    waitFrames(r, 48000 * 37 / 10);                              // 3.7 s: a second past the hold, falling
    ch = r.strip("ch_2");
    if (ch->hold[0] > 0.2f) std::printf("    held %.4f at 3.7 s\n", ch->hold[0]);
    assert(ch->hold[0] < 0.2f && ch->hold[0] > 0.0f);
    r.ok("transport stop");
    pass("a held peak stays 1.5 s after the last peak, then falls 20 dB a second; the RMS falls with the sound (R-METER-2)");
}

static void test_render_measure()
{
    // R-METER-1: a render's mixdown measured, one line
    Run r;
    r.ok("project new " + freshSong("measure") + " --bpm 120");
    for (int k = 0; k < 8; ++k) r.ok("clip add --src tone.wav --at " + std::to_string(k) + " --length 1");
    const std::string out = r.ok("render --out " + scratch() + "/measure.wav --to 8 --measure");
    const size_t at = out.find("measure ");
    assert(at != std::string::npos);
    double integrated = 0, mMax = 0, sMax = 0, tp = 0, corr = 0;
    const int got = std::sscanf(out.c_str() + at, "measure integrated=%lf momentaryMax=%lf shortTermMax=%lf truePeak=%lf correlationMin=%lf",
                                &integrated, &mMax, &sMax, &tp, &corr);
    if (got != 5) std::printf("    %s", out.c_str() + at);
    assert(got == 5);
    assert(std::fabs(integrated + 6.0) < 0.15 && std::fabs(mMax + 6.0) < 0.15 && std::fabs(sMax + 6.0) < 0.15);
    assert(std::fabs(tp + 6.0) < 0.15 && corr > 0.99);
    assert(!contains(r.ok("render --out " + scratch() + "/plain.wav --to 8"), "measure"));
    pass("render --measure prints the mixdown's integrated loudness, its most momentary and short-term, its true peak and its lowest correlation (R-METER-1)");
}

static void test_a_usb_interface_is_played_directly()
{
    // R-DEV-11: `driver=alsa` plays the card itself; a host that prefers an interface uses the one that is plugged in
    // though its driver is one it has not ("web"); not there: the sound server, said once; plugged and pulled is followed
    std::string card, opened;
    auto sinks = std::make_shared<Capture>();
    auto make = [&](bool prefer) {
        SolarisService::Host h;
        const auto pulse = [sinks] { auto o = std::make_unique<FakeOut>(); o->cap = sinks; return o; };
        h.audioOut = [pulse] { return std::unique_ptr<IAudioOut>(pulse()); };
        struct Direct : FakeOut
        {
            std::string *card, *opened;
            bool open(const std::string &dev, int r, int ch, int b, std::string &err) override
            {
                if (card->empty()) { err = "no USB audio interface is plugged in"; return false; }
                *opened = dev + "@" + std::to_string(b);
                return FakeOut::open(dev, r, ch, b, err);
            }
        };
        h.audioOutFor = [&, sinks](const std::string &d) -> std::unique_ptr<IAudioOut> {
            if (d != "alsa") return nullptr;
            auto o = std::make_unique<Direct>();
            o->cap = sinks;
            o->card = &card;
            o->opened = &opened;
            return o;
        };
        h.usbInterface = [&] { return card; };
        h.preferInterface = prefer;
        return h;
    };
    for (const bool prefer : {true, false})
    {
        card = opened = "";
        SolarisService svc(make(prefer));
        std::vector<std::string> infos;
        svc.subscribe([&](const Event &e) { if (e.kind == Event::Kind::Info) infos.push_back(formatEvent(e)); });
        std::string err;
        auto ok = [&](const std::string &l) { const bool did = svc.dispatchText(l, err); if (!did) std::printf("    %s: %s\n", l.c_str(), err.c_str()); assert(did); };
        auto told = [&](const std::string &part) { return std::count_if(infos.begin(), infos.end(), [&](const std::string &s) { return contains(s, part); }); };
        ok(prefer ? "settings set driver=web" : "settings set driver=alsa");
        ok("project new " + freshSong(prefer ? "usb-web" : "usb-alsa"));
        for (int i = 0; i < 2; ++i) { ok("transport play"); assert(svc.model().transport.driver == "pulse"); ok("transport stop"); }
        assert(told("no USB audio interface is plugged in") == (prefer ? 0 : 1)); // asked for: said, once
        svc.pump();
        card = "EVO4";
        const auto until = [&](const std::function<bool()> &f) { for (int i = 0; i < 500 && !f(); ++i) { svc.pump(); std::this_thread::sleep_for(std::chrono::milliseconds(10)); } return f(); };
        assert(until([&] { return told("EVO4 is plugged in") == 1; }));
        ok("transport play");
        assert(svc.model().transport.driver == "alsa" && opened == "@256");
        card = ""; // pulled out while it plays
        assert(until([&] { return told("EVO4 was unplugged") == 1; }));
        assert(svc.model().transport.driver.empty() && !svc.model().transport.playing);
        ok("transport play");
        assert(svc.model().transport.driver == "pulse");
        ok("transport stop");
        card = "EVO4";
        ok("settings set driver=pulse"); // asked for the sound server: it is the sound server
        ok("transport play");
        assert(svc.model().transport.driver == "pulse");
        ok("transport stop");
    }
    pass("a sound card itself (R-DEV-11): driver=alsa, or a host that prefers a plugged-in USB interface; not there, the sound server, said once; plugged in it is used, pulled out the song stops");
}

static void test_the_driver_and_its_fallback()
{
    // R-DEV-9: `settings set driver=pipewire|pulse`, saved; PipeWire when asked and it opens — its xruns published
    // (R-DEV-5); PulseAudio when it will not open or the build has none, said once; the transport says which
    const std::string dir = scratch();
    const std::string settings = dir + "/driver.settings";
    std::error_code ec;
    fs::remove(settings, ec);
    Run r(settings, "");
    assert(r.svc.model().settings.driver == "pulse");
    r.ok("settings set driver=pipewire");
    assert(r.svc.model().settings.driver == "pipewire");
    assert(contains(r.no("settings set driver=asio"), "pulse, pipewire, alsa or web"));
    {
        Run again(settings, "");
        assert(again.svc.model().settings.driver == "pipewire"); // a second process reads it back
    }
    r.ok("project new " + freshSong("driver") + " --bpm 120");
    auto said = [&](const std::string &part) {
        return std::any_of(r.events.begin(), r.events.end(), [&](const std::string &e) { return contains(e, part); });
    };
    // this host has no PipeWire driver: PulseAudio, and why
    r.events.clear();
    r.ok("transport play");
    assert(r.svc.model().transport.driver == "pulse" && said("this build has no PipeWire driver — playing through PulseAudio"));
    assert(r.svc.model().transport.xruns == -1);                       // Pulse's simple API cannot count them
    r.ok("transport stop");
    assert(r.svc.model().transport.driver.empty());
    // a PipeWire that links nowhere: PulseAudio, its reason said (the driver set again: tried again)
    r.fake.pipewire = "fail";
    r.ok("settings set driver=pipewire");
    r.events.clear();
    r.ok("transport play");
    assert(r.svc.model().transport.driver == "pulse" && said("linked to no output within 2 s — playing through PulseAudio"));
    r.ok("transport stop");
    // said once: not tried again (a preview would wait each time) — until the driver is set again
    r.fake.pipewire = "ok";
    r.events.clear();
    r.ok("transport play");
    assert(r.svc.model().transport.driver == "pulse" && !said("playing through PulseAudio"));
    r.ok("transport stop");
    r.ok("settings set driver=pipewire");
    // one that opens: played through it, its underruns in the model
    r.events.clear();
    r.ok("transport play");
    r.ok("wait 0.02");
    assert(r.svc.model().transport.driver == "pipewire" && r.svc.model().transport.xruns == 3 && !said("playing through PulseAudio"));
    r.ok("transport stop");
    // asked for Pulse, PipeWire is not tried
    r.ok("settings set driver=pulse");
    r.ok("transport play");
    assert(r.svc.model().transport.driver == "pulse");
    r.ok("transport stop");
    pass("the driver (R-DEV-9): `settings set driver=pipewire|pulse`, saved; PipeWire when asked and it opens, its xruns in the "
         "model (R-DEV-5); PulseAudio when it links nowhere or the build has none, said once with why, tried again when set again; "
         "the transport says which");
}

static void test_a_keyboard_plays_the_armed_strip()
{
    // R-MIDI-2: `strip arm` — what the keyboard plays sounds through that strip at once: through an input monitor
    // (the song's mix without its clips) while stopped, through the song while it plays; the pedal holds; not an edit
    Run r;
    r.ok("project new " + freshSong("keys") + " --bpm 120");
    r.ok("strip add --kind instrument --instrument pulsar");      // ch_2: nothing to play but the keyboard
    r.ok("clip add --src tone.wav --at 0 --length 1");            // an audio line: armed for its INPUT (R-REC-1) — it has none
    const auto &cap = *r.fake.capture;
    r.fake.capture->sink.reserve(2 * 4000000);                    // the fake device keeps what it is given: no allocation
    const int depth = r.svc.model().undoDepth;
    assert(contains(r.no("strip arm ch_3"), "has no input"));
    assert(contains(r.no("strip arm ch_9"), "no strip"));
    r.events.clear();
    r.ok("strip arm ch_2");
    assert(r.svc.model().armed == "ch_2" && contains(r.events.back(), "strip.armed strip=ch_2"));
    assert(r.svc.model().undoDepth == depth && !contains(r.text(), "armed"));  // the session's, never the song's
    assert(contains(r.ok("midi devices"), "Keys  (listening)") && r.svc.model().midiDevices.size() == 2);
    // stopped: the monitor runs, silent until a key is struck
    waitFrames(r, cap.frames.load() + 9600);
    const size_t quiet = cap.frames.load();
    assert(peakOf(cap.sink, 0, 2 * quiet) == 0.0f);
    gThreadAllocs = 0;
    gCountThreads = true;                                         // from here the audio thread must not allocate
    r.fake.key(0x90, 69, 110);                                    // A4 struck
    waitFrames(r, quiet + 12000);
    const size_t struck = quiet;
    assert(peakOf(cap.sink, 2 * struck, 2 * (struck + 12000)) > 0.05f);
    r.fake.key(0x80, 69, 0);                                      // let go: it dies away
    const size_t off = cap.frames.load();
    waitFrames(r, off + 72000);
    assert(peakOf(cap.sink, 2 * (off + 48000), 2 * (off + 72000)) < 1e-3f);
    // the pedal: let go under it, the note rings on; up, it dies away
    r.fake.key(0xB0, 64, 127);
    r.fake.key(0x90, 72, 110);
    r.fake.key(0x80, 72, 0);
    const size_t held = cap.frames.load();
    waitFrames(r, held + 48000);
    assert(peakOf(cap.sink, 2 * (held + 36000), 2 * (held + 48000)) > 0.01f);
    r.fake.key(0xB0, 64, 0);
    const size_t up = cap.frames.load();
    waitFrames(r, up + 72000);
    assert(peakOf(cap.sink, 2 * (up + 48000), 2 * (up + 72000)) < 1e-3f);
    gCountThreads = false;
    const long allocs = gThreadAllocs.load();
    if (allocs) std::printf("    %ld allocations on the audio thread\n", allocs);
    assert(allocs == 0);
    // playing: the song's player takes the keyboard (the monitor stops), the note sounds through the song (from beat 4:
    // past the tone clip, so what sounds is the key)
    r.ok("transport play --from 4");
    waitFrames(r, cap.frames.load() + 4800);
    const size_t before = cap.frames.load();
    assert(peakOf(cap.sink, 2 * (before - 2400), 2 * before) == 0.0f);   // silent until struck
    r.fake.key(0x90, 60, 110);
    const size_t played = cap.frames.load();
    waitFrames(r, played + 12000);
    assert(peakOf(cap.sink, 2 * played, 2 * (played + 12000)) > 0.05f);
    r.fake.key(0x80, 60, 0);
    r.ok("transport stop");
    // disarmed: the monitor goes; struck now, nothing sounds
    r.ok("strip arm none");
    assert(r.svc.model().armed.empty() && contains(r.events.back(), "strip.armed strip="));
    r.ok("wait 0.01");
    assert(r.svc.model().midiMessages == 8);                      // every message the keyboard sent, counted
    pass("a MIDI keyboard (R-MIDI-2): `strip arm` an instrument strip — struck, it sounds at once through the input monitor "
         "while stopped and through the song while playing, no allocation on the audio thread; let go, it dies away; the "
         "pedal holds it; not an edit; audio lines and unknown strips refused; `midi devices` says what it listens to");
}

static void test_record_the_keyboard_into_a_clip()
{
    // R-MIDI-2: `transport record` — a count-in (the click, the song waiting; a key struck during it dropped), the take
    // landed at the stop as a clip on the armed strip's track from the bar it began in, each note where it was heard on
    // the input-quantize grid; one undo takes it; --overdub adds into the clip under the start
    Run r;
    r.ok("project new " + freshSong("record") + " --bpm 120");
    r.ok("strip add --kind instrument --instrument pulsar");          // ch_2
    r.fake.capture->sink.reserve(2 * 4000000);
    const auto &cap = *r.fake.capture;
    assert(contains(r.no("transport record"), "arm a strip first"));
    r.ok("strip arm ch_2");
    r.ok("settings set recordQuantize=1/4");
    const int depth = r.svc.model().undoDepth;
    r.ok("transport record --from 4 --count-in 1");                   // a bar of click, then the song from beat 4
    const long long f0 = cap.frames.load();
    assert(r.svc.model().transport.recording);
    assert(contains(r.no("transport record"), "already recording") && contains(r.no("transport seek 2"), "recording"));
    assert(contains(r.no("transport play"), "recording"));
    auto at = [&](double beat) { return f0 + (long long)(beat * 24000); };  // the count-in is beats 0 … 4: heard as the bar before
    waitFrames(r, at(1.0));
    assert(r.svc.model().transport.countingIn);
    r.fake.key(0x90, 72, 90);                                         // struck during the count-in: not in the take
    r.fake.key(0x80, 72, 0);
    waitFrames(r, at(4.2));
    assert(!r.svc.model().transport.countingIn);
    assert(peakOf(cap.sink, 2 * (size_t)f0, 2 * (size_t)at(1.0)) > 0.05f); // the click counted it in, the metronome off
    waitFrames(r, at(5.0));
    r.fake.key(0x90, 60, 100);
    waitFrames(r, at(5.5));
    r.fake.key(0x80, 60, 0);
    waitFrames(r, at(6.0));
    r.fake.key(0x90, 64, 80);
    waitFrames(r, at(6.5));
    r.fake.key(0x80, 64, 0);
    waitFrames(r, at(7.0));
    assert(r.svc.model().transport.recorded == 2);
    r.events.clear();
    const std::string landed = r.ok("transport stop");
    const auto &m = r.svc.model();
    assert(!m.transport.recording && m.undoDepth == depth + 1 && m.undoLabel == "Record");
    const ClipModel *take = nullptr;
    for (const auto &c : m.clips)
        if (c.track == "ch_2") take = &c;
    assert(take && firstLine(landed) == take->id && take->at == 4.0 && take->length == 4.0);
    assert(std::any_of(r.events.begin(), r.events.end(), [&](const std::string &e) { return contains(e, "record.finished clip=" + take->id + " notes=2"); }));
    const PatternModel *pt = nullptr;
    for (const auto &x : m.patterns)
        if (x.id == take->pattern) pt = &x;
    assert(pt && pt->notes.size() == 2);
    assert(pt->notes[0].pitch == 60 && pt->notes[0].at == 1.0 && pt->notes[0].vel == 100);   // beat 5 → 1 into the bar
    assert(pt->notes[1].pitch == 64 && pt->notes[1].at == 2.0 && pt->notes[1].vel == 80);
    // half a beat held — stamped where the audio thread drained each key, so a busy machine (ctest -j) moves it a little
    assert(pt->notes[0].length > 0.25 && pt->notes[0].length < 1.0);
    // one undo takes the take; redo brings it back
    r.ok("undo");
    assert(r.svc.model().clips.empty());
    r.ok("redo");
    assert(r.svc.model().clips.size() == 1);
    // --overdub: into the clip under the start, no new clip
    r.ok("transport record --from 4 --overdub");
    const long long f1 = cap.frames.load();
    waitFrames(r, f1 + 3 * 24000);
    r.fake.key(0x90, 67, 70);                                         // beat 7 → 3 into the bar
    waitFrames(r, f1 + (long long)(3.5 * 24000));
    r.fake.key(0x80, 67, 0);
    waitFrames(r, f1 + 4 * 24000);
    r.ok("transport stop");
    assert(r.svc.model().clips.size() == 1);
    for (const auto &x : r.svc.model().patterns)
        if (x.id == take->pattern)
            assert(x.notes.size() == 3 && x.notes[2].pitch == 67 && x.notes[2].at == 3.0);
    // nothing played: nothing lands
    r.events.clear();
    r.ok("transport record --from 8");
    waitFrames(r, cap.frames.load() + 24000);
    assert(contains(r.ok("transport stop"), "nothing was played") && r.svc.model().clips.size() == 1);
    assert(contains(r.no("settings set recordQuantize=1/5"), "1/16"));
    pass("record (R-MIDI-2): a count-in bar clicks with the song waiting (a key struck during it dropped); the take lands at "
         "the stop as a clip from the bar it began in, notes where they were heard on the 1/4 grid, velocities kept; one "
         "undo (\"Record\"); --overdub adds into the clip under the start; nothing played lands nothing; refusals");
}

namespace
{
    /** The frequency of x over [a, b): positive-going zero crossings, interpolated. */
    double zeroHz(const std::vector<float> &x, size_t a, size_t b)
    {
        double first = -1, last = -1;
        int n = 0;
        for (size_t i = a + 1; i < b && i < x.size(); ++i)
            if (x[i - 1] < 0.0f && x[i] >= 0.0f)
            {
                const double t = (double)(i - 1) + x[i - 1] / (x[i - 1] - x[i]);
                if (first < 0) first = t;
                else ++n;
                last = t;
            }
        return n > 0 ? n * 48000.0 / (last - first) : 0.0;
    }
    void sineSynth(Run &r, const std::string &dv)
    {
        r.ok("set " + dv + ".osc1.wave=sine " + dv + ".osc2.level=0 " + dv + ".filter.cutoff=20000 " + dv + ".filter.env=0 " + dv +
             ".filter.keytrack=0 " + dv + ".amp.attack=0 " + dv + ".amp.sustain=1");
    }
}

static void test_expression_lanes_play_the_wheels()
{
    // R-MIDI-3: a pattern's lanes — the pitch wheel heard as pitch (a ramp, then held), at rest after its clip, a seek
    // landing bent; `mod` is `cc1`; kept in the .slp; refusals name the way
    Run r;
    const std::string song = freshSong("expr");
    r.ok("project new " + song + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 4");          // ch_2 dv_1, ac_1 pt_1
    sineSynth(r, "dv_1");
    r.ok("note add pt_1 --pitch 69 --at 0 --length 4");
    r.ok("expr add pt_1 --lane bend --at 0 --value 0");
    r.ok("expr add pt_1 --lane bend --at 2 --value 1");             // two semitones up over two beats (the default range)
    r.ok("clip add --strip ch_2 --at 4 --length 4");                 // ac_2, pt_2: the same note, no lane
    r.ok("note add pt_2 --pitch 69 --at 0 --length 4");
    const auto *pt = [&]() -> const PatternModel * { for (const auto &x : r.svc.model().patterns) if (x.id == "pt_1") return &x; return nullptr; }();
    assert(pt && pt->expr.size() == 2 && pt->expr[1].lane == "bend" && pt->expr[1].at == 2.0 && pt->expr[1].value == 1.0);
    const std::string out = scratch() + "/expr.wav";
    r.ok("render --out " + out + " --to 8 --bits 32f");
    const auto &L = r.fake.written[out][0];
    const double start = zeroHz(L, 480, 2400), mid = zeroHz(L, 24000 - 1200, 24000 + 1200), held = zeroHz(L, 3 * 24000, 4 * 24000 - 480);
    const double after = zeroHz(L, 5 * 24000, 7 * 24000);
    if (std::fabs(held - 493.88) > 1.0) std::printf("    start %.2f mid %.2f held %.2f after %.2f Hz\n", start, mid, held, after);
    assert(std::fabs(start - 440.0) < 2.0);                          // at rest
    assert(std::fabs(mid - 440.0 * std::pow(2.0, 1.0 / 12.0)) < 2.0); // half way up the ramp: a semitone
    assert(std::fabs(held - 440.0 * std::pow(2.0, 2.0 / 12.0)) < 1.0); // held after its last point
    assert(std::fabs(after - 440.0) < 1.0);                          // the next clip: at rest again
    // a seek into the bent part: it plays bent from the first sample (a seek silences a note begun before it, so an
    // E5 struck at beat 3 is what sounds — two semitones up, F#5)
    r.ok("note add pt_1 --pitch 76 --at 3 --length 1");
    const std::string from3 = scratch() + "/expr3.wav";
    r.ok("render --out " + from3 + " --from 3 --to 4 --bits 32f");
    const double seeked = zeroHz(r.fake.written[from3][0], 240, 12000);
    if (std::fabs(seeked - 739.99) > 1.5) std::printf("    after the seek %.2f Hz\n", seeked);
    assert(std::fabs(seeked - 739.99) < 1.5);
    // `mod` is cc1; values in range; a lane we know
    r.ok("expr add pt_1 --lane mod --at 1 --value 0.5");
    bool cc1 = false;
    for (const auto &x : r.svc.model().patterns[0].expr) cc1 |= x.lane == "cc1" && x.value == 0.5;
    assert(cc1);
    assert(contains(r.no("expr add pt_1 --lane bend --at 1 --value 1.5"), "--value for bend is -1"));
    assert(contains(r.no("expr add pt_1 --lane mod --at 1 --value -0.1"), "--value for cc1 is 0"));
    assert(contains(r.no("expr add pt_1 --lane pan --at 1 --value 0"), "bend, mod or cc0 … cc127"));
    assert(contains(r.no("expr delete pt_1 --lane bend --at 3"), "no bend point at 3"));
    assert(contains(r.no("expr add pt_9 --lane bend --at 1 --value 0"), "no pattern"));
    r.ok("expr add pt_1 --lane cc74 --at 0 --value 0.25");           // any controller: kept, exported, not played
    // the .slp keeps them, sorted by lane then beat
    r.ok("project save");
    std::ifstream f(song);
    std::stringstream ss;
    ss << f.rdbuf();
    assert(contains(ss.str(), "#expr lane=bend at=2.0 value=1") && contains(ss.str(), "#expr lane=cc1 at=1.0 value=0.5") &&
           contains(ss.str(), "#expr lane=cc74 at=0.0 value=0.25"));
    Run again;
    again.ok("project open " + song);
    size_t points = 0;
    for (const auto &x : again.svc.model().patterns)
        if (x.id == "pt_1") points = x.expr.size();
    assert(points == 4);
    r.ok("expr delete pt_1 --lane cc74 --at 0");
    r.ok("expr clear pt_1 --lane cc1");
    r.ok("undo");                                                     // an edit like any: undone
    r.ok("expr clear pt_1");
    assert(r.svc.model().patterns[0].expr.empty());
    pass("expression lanes (R-MIDI-3): a bend lane heard as pitch — at rest, half way up the ramp a semitone, held two after its "
         "last point, the next clip at rest, a seek landing bent; `mod` is cc1; any controller kept; in the .slp; refusals; undoable");
}

// R-ROLL-13: the roll's Alt+wheel as lines — `notes set --vel-by / --chance-by` move each note's own value, kept in
// range; `expr set` places many points of one lane at once — each ONE edit, refused whole naming the first
static void test_notes_and_lane_points_moved_by_the_wheel()
{
    Run r;
    r.ok("project new " + freshSong("wheel") + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 4");          // pt_1
    r.ok("notes add pt_1 \"C4@0:1:120 E4@1:1:60:0.5 G4@2:1:3:0.98\"");
    auto note = [&](int pitch, double at) -> NoteModel {
        for (const auto &p : r.svc.model().patterns)
            if (p.id == "pt_1")
                for (const auto &n : p.notes)
                    if (n.pitch == pitch && std::fabs(n.at - at) < 1e-9) return n;
        return NoteModel{-1};
    };
    auto points = [&](const std::string &lane) {
        std::vector<std::pair<double, double>> v;
        for (const auto &p : r.svc.model().patterns)
            if (p.id == "pt_1")
                for (const auto &x : p.expr)
                    if (x.lane == lane) v.push_back({x.at, x.value});
        return v;
    };
    const int depth = r.svc.model().undoDepth;
    // each its own, moved — and kept within range (120 + 12 → 127; 3 − 12 → 1)
    assert(r.ok("notes set pt_1 \"60@0 64@1\" --vel-by 12") == "2 notes set\n");
    assert(note(60, 0).vel == 127 && note(64, 1).vel == 72 && note(67, 2).vel == 3 && r.svc.model().undoDepth == depth + 1);
    r.ok("notes set pt_1 \"67@2\" --vel-by -12");
    assert(note(67, 2).vel == 1);
    r.ok("notes set pt_1 \"64@1 67@2\" --chance-by 0.05");
    assert(note(64, 1).chance == 0.55 && note(67, 2).chance == 1.0 && note(60, 0).chance == 1.0);
    r.ok("notes set pt_1 \"64@1\" --chance-by -1");
    assert(note(64, 1).chance == 0.0);
    assert(contains(r.no("notes set pt_1 \"60@0\" --vel 90 --vel-by 3"), "give one of them"));
    assert(contains(r.no("notes set pt_1 \"60@0\" --chance 0.5 --chance-by 0.1"), "give one of them"));
    assert(contains(r.no("notes set pt_1 \"60@0\" --vel-by 2.5"), "--vel-by is a whole number"));
    assert(contains(r.no("notes set pt_1 \"60@0\" --chance-by 2"), "--chance-by is −1 … 1"));
    assert(contains(r.no("notes set pt_1 \"60@0 61@9\" --vel-by 1"), "61@9") && note(60, 0).vel == 127);
    // many points of a lane, ONE edit: added, or moved where one is
    r.ok("expr add pt_1 --lane bend --at 1 --value 0.2");
    const int d2 = r.svc.model().undoDepth;
    assert(r.ok("expr set pt_1 \"0:0 1:0.4 2.5:-0.3\" --lane bend") == "3 points\n" && r.svc.model().undoDepth == d2 + 1);
    assert((points("bend") == std::vector<std::pair<double, double>>{{0, 0}, {1, 0.4}, {2.5, -0.3}}));
    r.ok("expr set pt_1 \"3:0.6\" --lane mod");
    assert((points("cc1") == std::vector<std::pair<double, double>>{{3, 0.6}}));
    // a point past the end grows the pattern to that bar's end (R-ROLL-9)
    r.ok("expr set pt_1 \"5:0.5\" --lane mod");
    for (const auto &p : r.svc.model().patterns)
        if (p.id == "pt_1") assert(p.length == 8.0);
    // refused whole, naming the first
    assert(contains(r.no("expr set pt_1 \"0:0.1 1.5\" --lane bend"), "`1.5` is not <beat>:<value>"));
    assert(contains(r.no("expr set pt_1 \"0:0.1 1:-2\" --lane bend"), "`1:-2`: bend is -1.0 … 1.0"));
    assert(contains(r.no("expr set pt_1 \"0:0.1 0:0.2\" --lane bend"), "is named twice"));
    assert(contains(r.no("expr set pt_1 \"-1:0\" --lane bend"), "a beat is ≥ 0"));
    assert(contains(r.no("expr set pt_1 \"0:0.5\" --lane wobble"), "--lane is bend, mod or cc0"));
    assert(contains(r.no("expr set pt_1 \"0:0.5\""), "lane"));
    assert(points("bend")[0].second == 0.0); // nothing landed
    assert(r.ok("undo") == "expr set pt_1 5:0.5\n");
    pass("the wheel's lines (R-ROLL-13): notes set --vel-by / --chance-by move each note's own, kept in range; expr set places a lane's points at once, growing the pattern; each ONE edit; refused whole, naming the first");
}

static void test_expression_lanes_go_through_midi_files()
{
    // R-MIDI-3: exported as pitch-bend and controller messages (a ramp stepped every 1/32 beat), read back as lanes
    Run r;
    r.ok("project new " + freshSong("exprmidi") + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 4");
    r.ok("note add pt_1 --pitch 60 --at 0 --length 4");
    r.ok("expr add pt_1 --lane bend --at 0 --value -0.5");
    r.ok("expr add pt_1 --lane bend --at 1 --value 0.5");
    r.ok("expr add pt_1 --lane mod --at 2 --value 1");
    const std::string mid = scratch() + "/expr.mid";
    r.ok("pattern export pt_1 " + mid);
    const std::string got = firstLine(r.ok("pattern import " + mid));
    const PatternModel *pt = nullptr;
    for (const auto &x : r.svc.model().patterns)
        if (x.id == got) pt = &x;
    assert(pt);
    std::vector<ExprPoint> lanes;
    for (const auto &x : pt->expr) lanes.push_back(ExprPoint{x.lane, x.at, x.value, {}});
    const double atHalf = exprAt(lanes, "bend", 0.5), atOne = exprAt(lanes, "bend", 1.5), mod = exprAt(lanes, "cc1", 3.0);
    if (std::fabs(atHalf) > 0.01 || std::fabs(atOne - 0.5) > 0.01) std::printf("    bend %.4f / %.4f, mod %.4f\n", atHalf, atOne, mod);
    assert(std::fabs(atHalf) < 0.01 && std::fabs(atOne - 0.5) < 0.01 && std::fabs(mod - 1.0) < 1e-9);
    assert(std::fabs(exprAt(lanes, "bend", 0.0) + 0.5) < 0.001);
    pass("expression lanes through a MIDI file (R-MIDI-3): bend and the mod wheel exported as their messages (a ramp stepped), imported as lanes — the same curve to 1 %");
}

static void test_the_keyboards_wheels_play_and_record()
{
    // R-MIDI-3: the keyboard's own wheels — into the armed strip at once, and into a take's lanes
    Run r;
    r.ok("project new " + freshSong("wheels") + " --bpm 120");
    r.ok("strip add --kind instrument --instrument pulsar");            // ch_2 dv_1
    sineSynth(r, "dv_1");
    r.fake.capture->sink.reserve(2 * 4000000);
    const auto &cap = *r.fake.capture;
    r.ok("strip arm ch_2");
    r.fake.key(0x90, 69, 100);
    r.fake.key(0xE0, 0x00, 0x7F);                                    // the wheel nearly full up: 16256 → +0.984
    const size_t bent = cap.frames.load();
    waitFrames(r, bent + 24000);
    std::vector<float> left;
    for (size_t i = 2 * (bent + 4800); i + 1 < 2 * (bent + 24000) && i < cap.sink.size(); i += 2) left.push_back(cap.sink[i]);
    const double heard = zeroHz(left, 0, left.size());
    if (std::fabs(heard - 440.0 * std::pow(2.0, 2.0 * 0.984375 / 12.0)) > 2.0) std::printf("    heard %.2f Hz\n", heard);
    assert(std::fabs(heard - 440.0 * std::pow(2.0, 2.0 * 0.984375 / 12.0)) < 2.0);
    r.fake.key(0x80, 69, 0);
    r.fake.key(0xE0, 0x00, 0x40);                                    // back to the centre
    // recorded: a take whose bend lane follows the wheel
    r.ok("transport record --from 4");
    const long long f0 = cap.frames.load();
    waitFrames(r, f0 + 24000);
    r.fake.key(0x90, 64, 100);
    r.fake.key(0xE0, 0x00, 0x60);                                    // +0.5
    waitFrames(r, f0 + 48000);
    r.fake.key(0xE0, 0x00, 0x40);                                    // the centre
    r.fake.key(0xB0, 1, 127);                                        // the mod wheel up
    waitFrames(r, f0 + 72000);
    r.fake.key(0x80, 64, 0);
    waitFrames(r, f0 + 84000);
    r.ok("transport stop");
    const PatternModel *take = nullptr;
    for (const auto &x : r.svc.model().patterns) take = &x;
    assert(take);
    bool up = false, centre = false, mod = false;
    for (const auto &x : take->expr)
    {
        up |= x.lane == "bend" && x.value == 0.5 && x.at > 0.9 && x.at < 1.6;
        centre |= x.lane == "bend" && x.value == 0.0 && x.at > 1.9;
        mod |= x.lane == "cc1" && x.value == 1.0;
    }
    if (!(up && centre && mod)) for (const auto &x : take->expr) std::printf("    %s @ %.3f = %.3f\n", x.lane.c_str(), x.at, x.value);
    assert(up && centre && mod && take->notes.size() == 1);
    pass("the keyboard's wheels (R-MIDI-3): the pitch wheel bends the armed strip at once; in a take, the bend and the mod wheel land as its lanes where they moved");
}

namespace
{
    const PatternModel *patternIn(const Run &r, const std::string &id)
    {
        for (const auto &x : r.svc.model().patterns)
            if (x.id == id) return &x;
        return nullptr;
    }
    // a pattern's notes as `pattern print` writes them, for comparing whole states
    std::string notesText(Run &r, const std::string &pt)
    {
        const std::string all = r.ok("pattern print " + pt);
        return all.substr(all.find('\n') + 1);
    }
}

static void test_markers_name_places_and_sections()
{
    // R-ARR-1: a marker a named place, with a length a section; a point's section runs to the next marker (else the
    // song's end); `transport seek|loop <mk>` reach them; edits sorted by time, undoable; refusals name the way
    Run r;
    r.ok("project new " + freshSong("markers") + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 40");         // the song ends at 40
    assert(r.ok("marker add Intro --at 0") == "mk_1\n");
    assert(r.ok("marker add Outro --at 32") == "mk_2\n");
    assert(r.ok("marker add Chorus --at 16 --length 8 --note \"big one\"") == "mk_3\n");
    {
        const auto &mk = r.svc.model().markers;
        assert(mk.size() == 3 && mk[0].id == "mk_1" && mk[1].id == "mk_3" && mk[2].id == "mk_2"); // by time
        assert(mk[0].end == 16.0 && mk[1].end == 24.0 && mk[2].end == 40.0 && mk[1].note == "big one" && mk[1].length == 8.0);
    }
    assert(contains(r.text(), "#amarker id=mk_3 name=Chorus at=16.0 length=8.0 note=\"big one\""));
    assert(contains(r.ok("ls"), "marker mk_3 \"Chorus\" @16 .. 24 (a section)") && contains(r.ok("ls"), "marker mk_2 \"Outro\" @32 .. 40\n"));
    // seek and loop by marker
    r.ok("transport seek mk_3");
    assert(r.svc.model().transport.position == 16.0);
    r.ok("transport loop mk_1");
    assert(r.svc.model().transport.loopFrom == 0.0 && r.svc.model().transport.loopTo == 16.0);
    r.ok("transport loop mk_3");
    assert(r.svc.model().transport.loopFrom == 16.0 && r.svc.model().transport.loopTo == 24.0);
    r.ok("transport loop off");
    // moved: still by time, and a point's section follows its neighbour
    r.ok("marker move mk_2 --at 20");
    r.ok("marker move mk_3 --length 0");                           // a point again: to the next marker
    {
        const auto &mk = r.svc.model().markers;
        assert(mk[1].id == "mk_3" && mk[1].end == 20.0 && mk[2].id == "mk_2" && mk[2].at == 20.0 && mk[2].end == 40.0);
    }
    r.ok("marker rename mk_2 Bridge --note \"the turn\"");
    assert(r.svc.model().markers[2].name == "Bridge" && r.svc.model().markers[2].note == "the turn");
    r.ok("marker delete mk_1");
    assert(r.svc.model().markers.size() == 2 && r.svc.model().markers[0].id == "mk_3");
    r.ok("undo");
    assert(r.svc.model().markers.size() == 3);
    // refusals
    assert(contains(r.no("marker add Verse"), "--at"));
    assert(contains(r.no("marker add Verse --at -2"), "--at is a number of beats"));
    const std::string none = r.no("marker move mk_9 --at 1");
    assert(contains(none, "no marker `mk_9`") && contains(none, "mk_3 (Chorus)"));
    assert(contains(r.no("marker move mk_3"), "needs --at and/or --length"));
    assert(contains(r.no("transport seek mk_9"), "or a marker"));
    assert(r.ok("marker add End --at 40") == "mk_4\n");             // at the song's end: no section to loop
    assert(contains(r.no("transport loop mk_4"), "section is empty"));
    pass("markers (R-ARR-1): added, by time, a section by length or to the next marker or the song's end; seek and loop by marker; moved, renamed, deleted, undone; .slp and ls; refusals name the way");
}

static void test_time_insert_and_delete_move_the_whole_song()
{
    // R-ARR-2: ONE edit across the song — clips, automation points, markers and the loop; a clip across an edge is said
    // (insert) or, unless what it plays repeats, refused (delete), before anything moves
    Run r;
    r.ok("project new " + freshSong("time") + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 4");          // ac_1 0 … 4 (ch_2, pt_1)
    r.ok("clip add --strip ch_2 --pattern pt_1 --at 8 --length 4");  // ac_2 8 … 12
    r.ok("clip add --strip ch_2 --pattern pt_1 --at 2 --length 8");  // ac_3 2 … 10: across 4 and 8
    r.ok("auto create ch_2.gain");                                   // au_1, its clip ac_4 at 0 (R-AUTO-14)
    for (const char *pt : {"0 --value -6", "6 --value 0", "12 --value -3"}) r.ok(std::string("auto point add au_1 --at ") + pt);
    r.ok("marker add A --at 0");
    r.ok("marker add B --at 6 --length 4");
    r.ok("marker add C --at 12");
    r.ok("transport loop 5 9");
    auto clip = [&](const std::string &id) { return r.clip(id); };
    assert(clip("ac_4") && clip("ac_4")->kind == "automation" && clip("ac_4")->at == 0.0 && clip("ac_4")->length == 16.0); // four bars at least
    auto points = [&] {
        std::vector<double> v;
        for (const auto &x : r.svc.model().automations[0].points) v.push_back(x.at);
        return v;
    };
    auto marker = [&](const std::string &id) -> const MarkerModel & {
        for (const auto &m : r.svc.model().markers)
            if (m.id == id) return m;
        assert(false);
        return r.svc.model().markers[0];
    };
    const std::string before = r.text();
    const std::vector<double> was = points(); // R-AUTO-14: an automation's points are its own beats — they never move
    // insert a bar at 4: what is at or after it moves; a section, the loop that holds it grows; ac_3 crosses it — said
    const std::string opened = r.ok("time insert --at 4 --length 4");
    assert(contains(opened, "opened 4.0 beats at 4.0") && contains(opened, "ac_3 crosses beat 4.0 — it stays") && contains(opened, "ac_4 crosses beat 4.0"));
    assert(clip("ac_1")->at == 0.0 && clip("ac_2")->at == 12.0 && clip("ac_3")->at == 2.0 && clip("ac_3")->length == 8.0);
    assert(points() == was && clip("ac_4")->at == 0.0);                 // its clip crossed the point: it stays, as a clip does
    assert(marker("mk_1").at == 0.0 && marker("mk_2").at == 10.0 && marker("mk_2").length == 4.0 && marker("mk_3").at == 16.0);
    assert(r.svc.model().transport.loopFrom == 9.0 && r.svc.model().transport.loopTo == 13.0);
    r.ok("undo");                                                    // ONE step back — the loop is the session's and stays
    assert(r.text() == before && r.svc.model().transport.loopFrom == 9.0);
    r.ok("transport loop 5 9");
    // delete 4 … 8: a plain audio clip across an edge is refused, naming it, and nothing moves
    const std::string audio = firstLine(r.ok("clip add --src kick.wav --at 3.5")); // half a second: 3.5 … 4.5, not looping
    const std::string refused = r.no("time delete --from 4 --to 8");
    assert(contains(refused, audio + " crosses an edge of 4.0 … 8.0") && contains(refused, "nothing changed") && clip("ac_2")->at == 8.0);
    r.ok("clip delete " + audio);
    const std::string inside = firstLine(r.ok("clip add --strip ch_2 --pattern pt_1 --at 5 --length 2")); // wholly inside: it goes
    const std::string took = r.ok("time delete --from 4 --to 8");
    assert(contains(took, "took out 4.0 beats at 4.0") && contains(took, "1 clip gone"));
    assert(!clip(inside) && clip("ac_1")->at == 0.0 && clip("ac_2")->at == 4.0);
    assert(clip("ac_3")->at == 2.0 && clip("ac_3")->length == 4.0);  // a note clip across --from: shortened by the overlap
    assert(clip("ac_4")->at == 0.0 && clip("ac_4")->length == 12.0 && points() == was); // an automation clip the same; its points stay
    assert(marker("mk_2").at == 4.0 && marker("mk_2").length == 2.0 && marker("mk_3").at == 8.0); // B's head was in the span
    assert(r.svc.model().transport.loopFrom == 4.0 && r.svc.model().transport.loopTo == 5.0);
    // refusals name the way
    assert(contains(r.no("time insert --at 4"), "--length"));
    assert(contains(r.no("time insert --at 4 --length 0"), "more than 0"));
    assert(contains(r.no("time delete --from 8 --to 4"), "--to must be after --from"));
    pass("time edits (R-ARR-2): insert moves what is after and grows what holds it, a crossing clip said; delete takes out what is inside and moves what follows, a looping clip shortened (an automation clip too — its points never move, R-AUTO-14), a plain one across an edge refused before anything moves; ONE undo; the loop the session's");
}

static void test_lane_groups_gather_fold_and_move_together()
{
    // R-ARR-3: lanes gathered into a named group (side by side at the first one's place), folded as the song's, the
    // group moved whole, a lane joining or leaving by where it lands; clips moved together; ungrouped; refusals
    Run r;
    r.ok("project new " + freshSong("groups") + " --bpm 120");
    const std::string a = firstLine(r.ok("lane add A")), b = firstLine(r.ok("lane add B")), c = firstLine(r.ok("lane add C")), d = firstLine(r.ok("lane add D"));
    auto order = [&] {
        std::vector<std::string> v;
        std::vector<LaneModel> ls = r.svc.model().lanes;
        std::stable_sort(ls.begin(), ls.end(), [](const LaneModel &x, const LaneModel &y) { return x.order < y.order; });
        for (const auto &l : ls)
            if (l.id == a || l.id == b || l.id == c || l.id == d) v.push_back(l.id);
        return v;
    };
    auto groupOf = [&](const std::string &ln) {
        for (const auto &l : r.svc.model().lanes)
            if (l.id == ln) return l.group;
        return std::string("?");
    };
    assert(r.ok("lane group " + a + " " + c + " --name Drums") == "lg_1\n");
    assert((order() == std::vector<std::string>{a, c, b, d}) && groupOf(a) == "lg_1" && groupOf(c) == "lg_1" && groupOf(b).empty());
    assert(r.svc.model().groups.size() == 1 && r.svc.model().groups[0].name == "Drums" && (r.svc.model().groups[0].lanes == std::vector<std::string>{a, c}));
    assert(contains(r.text(), "#alanegroup id=lg_1 name=Drums\n") && contains(r.text(), "group=lg_1"));
    assert(contains(r.ok("ls"), "group lg_1 \"Drums\"\nlane " + a));
    // folded: the song's
    r.ok("set lg_1.folded=on");
    assert(r.svc.model().groups[0].folded && r.ok("get lg_1.folded") == "on\n" && contains(r.text(), "folded=on"));
    // the group moved whole; a lane landing inside its run joins it, one leaving its run leaves it
    r.ok("lane move lg_1 --to 2");
    assert((order() == std::vector<std::string>{b, d, a, c}));
    r.ok("lane move " + b + " --to 2");                             // between a and c
    assert((order() == std::vector<std::string>{d, a, b, c}) && groupOf(b) == "lg_1");
    r.ok("lane move " + a + " --to 0");                             // out of the run
    assert((order() == std::vector<std::string>{a, d, b, c}) && groupOf(a).empty() && (r.svc.model().groups[0].lanes == std::vector<std::string>{b, c}));
    // its clips moved together: ONE edit
    r.ok("clip add --instrument pulsar --at 0 --length 4 --lane " + b);
    const std::string c1 = r.svc.model().clips.back().id;
    r.ok("clip add --strip " + r.svc.model().clips.back().track + " --at 8 --length 4 --lane " + c);
    const std::string c2 = r.svc.model().clips.back().id;
    const int depth = r.svc.model().undoDepth;
    assert(r.ok("clips move \"" + c1 + " " + c2 + "\" --by 2") == "2 clips moved\n");
    assert(r.clip(c1)->at == 2.0 && r.clip(c2)->at == 10.0 && r.svc.model().undoDepth == depth + 1);
    assert(contains(r.no("clips move \"" + c1 + "\" --by -5"), "would start before beat 0"));
    assert(contains(r.no("clips move \"" + c1 + " ac_99\" --by 1"), "no clip `ac_99`") && r.clip(c1)->at == 2.0);
    // ungrouped: the lanes stay; undone: back
    r.ok("lane ungroup lg_1");
    assert(r.svc.model().groups.empty() && groupOf(b).empty() && (order() == std::vector<std::string>{a, d, b, c}));
    r.ok("undo");
    assert(r.svc.model().groups.size() == 1 && groupOf(b) == "lg_1");
    // a lane's .group: joins (gathered with it), leaves (placed after its run)
    r.ok("set " + a + ".group=lg_1");
    assert(groupOf(a) == "lg_1" && r.ok("get " + a + ".group") == "lg_1\n" && r.svc.model().groups[0].lanes.size() == 3);
    r.ok("set " + a + ".group=none");
    assert(groupOf(a).empty() && r.svc.model().groups[0].lanes.size() == 2 && (order() == std::vector<std::string>{b, c, a, d})); // joining gathered the group at a; leaving, a is right after its run
    assert(contains(r.no("set " + a + ".group=lg_9"), "no lane group `lg_9`"));
    // a group left with no lane goes
    r.ok("lane group " + d + " --name Solo");
    r.ok("lane delete " + d);
    assert(r.svc.model().groups.size() == 1 && r.svc.model().groups[0].id == "lg_1" && !contains(r.text(), "Solo")); // gone from the song too
    // refusals
    assert(contains(r.no("lane group ln_99"), "no lane `ln_99`"));
    assert(contains(r.no("set lg_1.folded=maybe"), "on or off"));
    assert(contains(r.no("set lg_1.colour=3"), "a lane group"));
    assert(contains(r.no("lane ungroup lg_9"), "no lane group `lg_9`"));
    // a hand-written song with a group scattered: gathered on open, and said
    const std::string hand = scratch() + "/scattered.slp";
    {
        std::ofstream f(hand);
        f << "arstro-project = 1\napp = solaris\nid = prj\nname = Scattered\nbpm = 120\n#amixer id=mx_1 name=Sources order=0\n"
             "#alanegroup id=lg_1 name=G\n#alane id=ln_1 name=A group=lg_1 order=0\n#alane id=ln_2 name=B order=1\n#alane id=ln_3 name=C group=lg_1 order=2\n";
    }
    r.events.clear();
    r.ok("project open " + hand);
    bool said = false;
    for (const auto &e : r.events) said |= contains(e, "lane groups gathered");
    std::vector<LaneModel> ls = r.svc.model().lanes;
    std::stable_sort(ls.begin(), ls.end(), [](const LaneModel &x, const LaneModel &y) { return x.order < y.order; });
    assert(said && ls.size() == 3 && ls[0].id == "ln_1" && ls[1].id == "ln_3" && ls[2].id == "ln_2");
    pass("lane groups (R-ARR-3): gathered at the first lane's place, folded as the song's, moved whole, a lane joining or leaving by where it lands; clips moved together as one edit; ungrouped and undone; an empty group goes; a scattered song gathered on open; refusals");
}

namespace
{
    // the first sample louder than `level` (−1: none) — where a burst begins
    long long onset(const std::vector<float> &x, float level, size_t from = 0)
    {
        for (size_t i = from; i < x.size(); ++i)
            if (std::fabs(x[i]) > level) return (long long)i;
        return -1;
    }
}

static void test_record_audio_lands_where_it_was_played()
{
    // R-REC-1: a cable from the output back into the input — the capture hears the clock device (out + in latency)
    // late, as the two report. A burst the song plays at beat 2, recorded from beat 0, is at beat 2 of the take to the
    // sample — the same sample the offline render puts it on. Punched 1 … 3, the clip starts at 1 and the burst is a beat
    // into it. One undo each; refusals name the way.
    Run r;
    r.fake.outLatency = 0.02; // 960 frames heard late …
    r.fake.inLatency = 0.01;  // … and 480 more before the input has it
    const std::string song = freshSong("recaudio");
    r.ok("project new " + song + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 8");         // ch_2 dv_1 pt_1
    sineSynth(r, "dv_1");
    r.ok("set dv_1.amp.release=5");
    r.ok("note add pt_1 --pitch 69 --at 2 --length 0.25");
    assert(r.ok("port add Mic --dir in") == "prt_2\n");
    const std::string vox = firstLine(r.ok("strip add --kind audio --name Vox"));
    r.ok("set " + vox + ".monitor=off");                            // a cable back would feed itself
    const int depth = r.svc.model().undoDepth;
    r.ok("strip arm " + vox + " --input Mic");                       // the input set: an edit; the arming: not
    assert(r.svc.model().armed == vox && r.svc.model().undoDepth == depth + 1);
    assert(r.ok("get " + vox + ".input") == "prt_2\n" && contains(r.text(), "input=prt_2 monitor=off"));
    // where the offline render puts the burst
    const std::string ref = scratch() + "/recaudio-ref.wav";
    r.ok("render --out " + ref + " --to 4 --bits 32f");
    const long long want = onset(r.fake.written[ref][0], 0.01f);
    assert(want >= 2 * 24000 && want < 2 * 24000 + 48);
    // recorded from 0: the take's burst on that very sample
    const long long f0 = r.fake.capture->frames.load();
    r.ok("transport record --from 0 --count-in 0");
    assert(r.svc.model().transport.recording);
    waitFrames(r, f0 + 5 * 24000);
    const std::string landed = r.ok("transport stop");
    const std::string folder = song.substr(0, song.find_last_of('/'));
    const std::string take = folder + "/Recordings/Vox 1.wav";
    assert(r.fake.written.count(take) && r.fake.bits[take] == 32);
    const auto &tk = r.fake.written[take];
    const long long got = onset(tk[0], 0.01f);
    if (got != want) std::printf("    burst: render %lld, take %lld\n", want, got);
    assert(got == want);
    const std::string clip = firstLine(landed);
    assert(contains(landed, "into Recordings/Vox 1.wav") && r.clip(clip) && r.clip(clip)->at == 0.0 && r.clip(clip)->track == vox);
    assert(r.clip(clip)->src == "Recordings/Vox 1.wav" && contains(r.text(), "src=\"Recordings/Vox 1.wav\"")); // beside the song, kept relative to it
    assert(r.svc.model().undoDepth == depth + 2 && r.svc.model().undoLabel == "Record");
    // punched 1 … 3: the clip starts at 1, two beats long, the burst a beat into it (the first take muted: what it plays
    // would come back down the cable too — the input is taken before the strip, so the take still hears the song)
    r.ok("set " + vox + ".mute=true");
    r.ok("transport punch 1 3");
    assert(r.svc.model().transport.punchFrom == 1.0 && r.svc.model().transport.punchTo == 3.0);
    const long long f1 = r.fake.capture->frames.load();
    r.ok("transport record --from 0 --count-in 0");
    waitFrames(r, f1 + 5 * 24000);
    const std::string punched = r.ok("transport stop");
    const std::string take2 = folder + "/Recordings/Vox 2.wav";
    assert(r.fake.written.count(take2) && r.fake.written[take2][0].size() == 2 * 24000);
    assert(onset(r.fake.written[take2][0], 0.01f) == want - 24000 && r.clip(firstLine(punched))->at == 1.0);
    r.ok("undo");                                                  // ONE step takes the take
    assert(!r.clip(firstLine(punched)) && r.clip(clip));
    r.ok("transport punch off");
    // refusals
    assert(contains(r.no("strip arm " + vox + " --input Main"), "is an output port"));
    const std::string bare = firstLine(r.ok("strip add --kind audio --name Bare"));
    assert(contains(r.no("strip arm " + bare), "has no input") && contains(r.no("strip arm " + bare), "prt_2"));
    assert(contains(r.no("strip arm ch_2 --input Mic"), "--input is an audio line's"));
    assert(contains(r.no("transport record --overdub"), "--overdub is the keyboard's"));
    assert(contains(r.no("transport punch 3 1"), "to > from"));
    assert(contains(r.no("set " + vox + ".monitor=loud"), "auto, on or off"));
    assert(contains(r.no("port add Mic --dir in"), "already called `Mic`"));
    pass("audio recording (R-REC-1): through a cable back, the take's burst on the render's very sample (out + in latency taken out); written beside the song, 32-bit, a clip where it began, one undo; punched 1…3 the clip starts at 1; refusals name the way");
}

static void test_an_armed_audio_line_is_monitored_as_set()
{
    // R-REC-1: monitoring — `auto` heard while stopped; `off` never; switching it heard at once; no capture, refused
    Run r;
    r.fake.inMode = "tone";
    r.ok("project new " + freshSong("monitor") + " --bpm 120");
    r.ok("port add Guitar --dir in --channels 1");
    r.ok("settings set port.Guitar=usb_in:0");
    const std::string g = firstLine(r.ok("strip add --kind audio --name Gtr"));
    const long long f0 = r.fake.capture->frames.load();
    r.ok("strip arm " + g + " --input Guitar");                      // auto, stopped: the monitor plays its input
    waitFrames(r, f0 + 24000);
    assert(r.fake.inDevice == "usb_in");                            // on the device the machine gives the port
    const size_t heardFrom = r.fake.capture->sink.size();
    waitFrames(r, (long long)heardFrom / 2 + 12000);
    float peak = 0;
    for (size_t i = heardFrom; i < r.fake.capture->sink.size(); ++i) peak = std::max(peak, std::fabs(r.fake.capture->sink[i]));
    assert(peak > 0.2f);                                             // the tone, through the strip
    r.ok("set " + g + ".monitor=off");                               // at once: the monitor stops
    const long long f1 = r.fake.capture->frames.load();
    r.ok("wait 0.05");
    assert(r.fake.capture->frames.load() == f1);                     // nothing plays
    // auto, playing the song back: the input is NOT heard (only while stopped or recording)
    r.ok("set " + g + ".monitor=auto");
    r.ok("transport play --from 0");
    const size_t playFrom = r.fake.capture->sink.size() + 2 * 4096;
    waitFrames(r, (long long)playFrom / 2 + 24000);
    float during = 0;
    for (size_t i = playFrom; i < r.fake.capture->sink.size(); ++i) during = std::max(during, std::fabs(r.fake.capture->sink[i]));
    r.ok("transport stop");
    assert(during < 1e-4f);
    r.ok("strip arm none");
    // R-DEV-9: the driver set to PipeWire and its capture linking nowhere — said once, recorded through PulseAudio
    r.fake.pipewire = "fail";
    r.ok("settings set driver=pipewire");
    r.events.clear();
    r.ok("strip arm " + g);
    bool said = false;
    for (const auto &e : r.events) said |= contains(e, "recording through PulseAudio: PipeWire: the stream linked to no input");
    assert(said && r.svc.model().armed == g);
    r.ok("strip arm none");
    r.ok("settings set driver=pulse");
    Run none;
    none.fake.canRecord = false;
    SolarisService deaf(none.fake.host()); // a host with no capture
    std::string err;
    assert(deaf.dispatchText("project new " + freshSong("nocapture") + " --bpm 120", err));
    assert(deaf.dispatchText("port add In --dir in", err));
    assert(deaf.dispatchText("strip add --kind audio --name A", err));
    const std::string a = deaf.output().substr(0, deaf.output().find('\n'));
    assert(!deaf.dispatchText("strip arm " + a + " --input In", err) && contains(err, "cannot record audio"));
    pass("monitoring (R-REC-1): auto heard while stopped, on the device the settings give the port; off stops it at once; a build with no capture refuses to arm an audio line");
}

static void test_an_input_line_an_output_and_one_key_to_record()
{
    // R-REC-3: `input add` — a port, an audio line that records it and a lane of its name, ONE undo; --device tells the
    // machine. R-REC-4: `transport record` with nothing armed arms the first input line; the take lands on the line's
    // own lane; begun while the song plays it starts where the song is. R-DEV-10: `output add`, the ports' devices in
    // the model. R-MIX-24: the line deleted takes its lane and its port.
    Run r;
    const std::string song = freshSong("inputline");
    r.ok("project new " + song + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 8"); // ch_2 dv_1 pt_1 ln_1
    r.ok("note add pt_1 --pitch 69 --at 1 --length 0.25");
    auto port = [&](const std::string &id) -> const PortModel * {
        for (const auto &po : r.svc.model().ports)
            if (po.id == id) return &po;
        return nullptr;
    };
    auto lane = [&](const std::string &id) -> const LaneModel * {
        for (const auto &l : r.svc.model().lanes)
            if (l.id == id) return &l;
        return nullptr;
    };
    auto strip = [&](const std::string &id) -> const StripModel * {
        for (const auto &x : r.svc.model().strips)
            if (x.id == id) return &x;
        return nullptr;
    };
    bool key = false;
    for (const auto &k : r.svc.model().settings.keys) key |= k.id == "transport.record";
    assert(key);                                             // R-REC-4: the action the R key is bound to
    const int depth = r.svc.model().undoDepth;
    const std::string made = r.ok("input add");
    const std::string in = firstLine(made);
    // R-REC-6 (user, 2026-12-21: "when add input to a channel, it should have sound to the line immediately"): added,
    // it is armed and monitored, and the input monitor is already reading its device — no Record needed
    assert(r.svc.model().armed == in && strip(in)->monitor == "on");
    {
        const long long f0 = r.fake.capture ? r.fake.capture->frames.load() : -1;
        r.ok("wait 0.05");
        assert(r.fake.capture && r.fake.capture->frames.load() > f0 && f0 >= 0);
    }
    assert(contains(made, "made: port prt_2, lane ln_2") && r.svc.model().undoDepth == depth + 1);
    assert(strip(in) && strip(in)->kind == "audio" && strip(in)->name == "Audio In" && strip(in)->input == "prt_2");
    assert(port("prt_2") && port("prt_2")->dir == "in" && port("prt_2")->channels == 2 && port("prt_2")->name == "Audio In");
    assert(port("prt_2")->device.empty() && port("prt_2")->deviceLabel == "System default"); // R-DEV-10: the default input
    assert(lane("ln_2") && lane("ln_2")->name == "Audio In" && lane("ln_2")->strip == in); // its TRACK (R-REC-3)
    r.ok("undo");                                            // ONE step takes all three
    assert(!strip(in) && !port("prt_2") && !lane("ln_2"));
    r.ok("redo");
    assert(strip(in) && port("prt_2") && lane("ln_2"));
    // R-LANE-9: renamed from its track, the line is renamed — the mixer and the track say the same
    r.ok("set ln_2.name=Vocal");
    assert(strip(in)->name == "Vocal" && lane("ln_2")->name == "Vocal" && !lane("ln_2")->ownName);
    r.ok("set " + in + ".name=\"Audio In\"");
    assert(lane("ln_2")->name == "Audio In");
    assert(contains(r.no("set ln_2.name="), "empty"));
    assert(contains(r.no("clip add --lane ln_2 --at 0"), "an audio line"));  // notes need an instrument's track
    // a second one: the next name; --device is the machine's, --mono one channel
    const std::string mic = firstLine(r.ok("input add --device usb_mic --mono"));
    assert(strip(mic)->name == "Audio In 2" && port(strip(mic)->input)->channels == 1 && port(strip(mic)->input)->device == "usb_mic");
    assert(r.svc.model().settings.ports.size() == 1 && r.svc.model().settings.ports[0] == "Audio In 2=usb_mic:0");
    r.ok("settings set \"port.Audio In 2=\"");               // back to the default: the model says so
    assert(port(strip(mic)->input)->device.empty() && r.svc.model().settings.ports.empty());
    assert(contains(r.no("input add --from ch_2"), "from"));
    // R-REC-4: nothing armed — record arms the first input line, and the take lands on ITS lane. The take is the
    // input BEFORE the line's effects and fader: an effect and −60 dB on it change nothing in the file
    r.ok("set " + in + ".monitor=off");
    r.ok("device add " + in + " --type venturi");
    r.ok("set " + in + ".gain=-60");
    r.fake.inMode = "tone";                                  // the input: a 1 kHz sine at 0.5
    // R-REC-6: the line added last is the armed one, and a new line is monitored ("on") — heard at once
    assert(r.svc.model().armed == mic && strip(mic)->monitor == "on");
    r.ok("strip arm none");
    assert(r.svc.model().armed.empty());
    r.ok("transport record --from 0 --count-in 0");
    assert(r.svc.model().armed == in && r.svc.model().transport.recording);
    waitFrames(r, r.fake.capture->frames.load() + 2 * 24000);
    const std::string landed = r.ok("transport stop");
    const std::string c1 = firstLine(landed);
    assert(contains(landed, "into Recordings/Audio In 1.wav") && r.clip(c1) && r.clip(c1)->track == in && r.clip(c1)->lane == "ln_2");
    assert(lane("ln_2") && r.svc.model().lanes.size() == 3); // no lane was made for it
    {
        // pre-effect: what the fake capture gave, sample for sample (its first frames, as written)
        const std::string folder = song.substr(0, song.find_last_of('/'));
        const auto &tk = r.fake.written[folder + "/Recordings/Audio In 1.wav"];
        float peak = 0.0f;
        for (float v : tk[0]) peak = std::max(peak, std::fabs(v));
        std::printf("    the take's peak through an effect and -60 dB: %.4f\n", peak);
        assert(peak > 0.49f && peak < 0.51f); // as it came in — −60 dB would leave 0.0005
    }
    r.ok("set " + in + ".gain=0");
    // begun while the song plays: from where the song is, no bars counted in
    r.ok("settings set countIn=2");
    r.ok("transport play --from 0");
    for (int i = 0; i < 400 && r.svc.model().transport.position < 1.0; ++i) r.ok("wait 0.005");
    assert(r.svc.model().transport.position >= 1.0);
    r.ok("transport record");
    assert(r.svc.model().transport.recording && r.svc.model().transport.playing);
    const long long f2 = r.fake.capture->frames.load();
    waitFrames(r, f2 + 2 * 24000);
    const std::string c2 = firstLine(r.ok("transport stop"));
    assert(r.clip(c2) && r.clip(c2)->at >= 1.0 && r.clip(c2)->lane == "ln_2" && r.clip(c2)->track == in);
    r.ok("settings set countIn=0");
    // --strip: the line the user chose is armed and recorded; an instrument with no input of its own is the keyboard's
    r.ok("strip arm none");
    r.ok("transport record --strip " + mic + " --from 0 --count-in 0");
    assert(r.svc.model().armed == mic && r.svc.model().transport.recording);
    waitFrames(r, r.fake.capture->frames.load() + 24000);
    const std::string c3 = firstLine(r.ok("transport stop"));
    assert(r.clip(c3) && r.clip(c3)->track == mic && lane(r.clip(c3)->lane) && r.clip(c3)->lane != "ln_2");
    for (const auto &l : r.svc.model().lanes) if (l.id == r.clip(c3)->lane) assert(l.strip == mic);
    assert(contains(r.no("transport record --strip ch_99"), "no strip"));
    r.ok("strip arm none");
    // R-DEV-10: an output — alone, fed by a strip on a device, fed by the master too
    assert(firstLine(r.ok("output add")) == "prt_4" && port("prt_4")->name == "Out" && port("prt_4")->dir == "out");
    const std::string ph = firstLine(r.ok("output add --name Phones --device usb_interface --from ch_2"));
    assert(strip("ch_2")->out == ph && port(ph)->device == "usb_interface" && port(ph)->name == "Phones");
    const std::string cue = firstLine(r.ok("output add --name Phones --from master"));
    assert(port(cue)->name == "Phones 2" && r.svc.model().masterOut.size() == 2 && r.svc.model().masterOut[1] == cue);
    assert(contains(r.no("output add --from ch_99"), "no strip `ch_99`"));
    r.ok("undo");
    assert(!port(cue) && r.svc.model().masterOut.size() == 1);
    // R-MIX-24 / R-REC-3: the line deleted — its clips, its lane and its port with it; one undo brings all back
    r.ok("strip arm none");
    r.ok("strip delete " + in + " --with-clips");
    assert(!strip(in) && !lane("ln_2") && !port("prt_2") && !r.clip(c1) && !r.clip(c2));
    r.ok("undo");
    assert(strip(in) && lane("ln_2") && port("prt_2") && r.clip(c1) && r.clip(c1)->lane == "ln_2");
    pass("an input line (R-REC-3): `input add` = port + audio line + lane, one undo, --device the machine's; record with nothing armed arms it and the take lands on its lane, begun while playing from where the song is (R-REC-4); `output add` alone / from a strip / from the master, the ports' devices in the model (R-DEV-10); deleted, its lane and port go (R-MIX-24)");
}

static void test_a_looped_recording_makes_takes_and_a_comp_chooses()
{
    // R-REC-2: recording while the song loops 4 … 6 — the capture's level rises 0.1 each pass as it is HEARD (out + in
    // latency), so each take must be one level throughout: 0.1, 0.2, 0.3; the fourth pass, under half, is dropped. The
    // clip spans the loop; the last take plays where the comp does not say; `clip comp` puts take 1 over 4.5 … 5,
    // crossfaded 5 ms at each seam; one undo; refusals
    Run r;
    r.fake.outLatency = 0.02;
    r.fake.inLatency = 0.01;
    r.fake.inMode = "steps";
    r.fake.inPeriod = 2 * 24000;                                    // a pass: two beats at 120 bpm
    const std::string song = freshSong("takes");
    r.ok("project new " + song + " --bpm 120");
    r.ok("port add Mic --dir in");
    const std::string vox = firstLine(r.ok("strip add --kind audio --name Vox"));
    r.ok("set " + vox + ".monitor=off");
    r.ok("strip arm " + vox + " --input Mic");
    r.ok("transport loop 4 6");
    const long long f0 = r.fake.capture->frames.load();
    r.ok("transport record --from 4 --count-in 0");
    waitFrames(r, f0 + (long long)(3.4 * 2 * 24000));               // three passes and a bit
    const std::string said = r.ok("transport stop");
    assert(contains(said, "recorded 3 takes of 1.0 s"));
    const std::string clip = firstLine(said);
    const ClipModel *c = r.clip(clip);
    const std::string folder = song.substr(0, song.find_last_of('/'));
    assert(c && c->at == 4.0 && c->length == 2.0 && c->takes.size() == 3 && c->comp.empty() && c->takes[2] == "Recordings/Vox 3.wav");
    assert(c->src == "Recordings/Vox 3.wav");                       // the clip plays the last take, beside the song
    for (int k = 1; k <= 3; ++k)
    {
        const auto &w = r.fake.written[folder + "/Recordings/Vox " + std::to_string(k) + ".wav"][0];
        float lo = 1, hi = 0;
        for (float v : w) { lo = std::min(lo, v); hi = std::max(hi, v); }
        if (std::fabs(lo - 0.1f * k) > 1e-6f || std::fabs(hi - 0.1f * k) > 1e-6f) std::printf("    take %d: %.4f … %.4f\n", k, lo, hi);
        assert(w.size() == 2 * 24000 && std::fabs(lo - 0.1f * k) < 1e-6f && std::fabs(hi - 0.1f * k) < 1e-6f); // one pass, as heard
    }
    assert(contains(r.text(), "  #take src=\"Recordings/Vox 1.wav\"\n"));
    // the comp: take 1 over 4.5 … 5 — elsewhere the last; crossfaded 5 ms at each seam
    const int depth = r.svc.model().undoDepth;
    r.ok("clip comp " + clip + " --take 1 --from 4.5 --to 5");
    assert(r.clip(clip)->comp.size() == 1 && r.svc.model().undoDepth == depth + 1 && contains(r.text(), "#comp take=1 from=4.5 to=5.0"));
    r.ok("transport loop off");
    const std::string out = scratch() + "/takes.wav";
    r.ok("render --out " + out + " --from 4 --to 6 --bits 32f");
    const auto &L = r.fake.written[out][0];
    auto at = [&](double beat) { return L[(size_t)std::llround((beat - 4.0) * 24000)]; };
    assert(std::fabs(at(4.25) - 0.3f) < 1e-4f && std::fabs(at(4.75) - 0.1f) < 1e-4f && std::fabs(at(5.5) - 0.3f) < 1e-4f);
    const float seam = at(5.0);                                     // half way through the crossfade
    assert(seam > 0.15f && seam < 0.25f);
    assert(std::fabs(L[(size_t)(24000 + 260)] - 0.3f) < 1e-4f && std::fabs(L[(size_t)(24000 - 260)] - 0.1f) < 1e-4f); // 5 ms either side: done
    // a range over part of another: the rest of it stays
    r.ok("clip comp " + clip + " --take 2 --from 4.75 --to 5.5");
    const auto comp = r.clip(clip)->comp;
    assert(comp.size() == 2 && comp[0].take == 1 && comp[0].to == 4.75 && comp[1].take == 2 && comp[1].from == 4.75 && comp[1].to == 5.5);
    r.ok("undo");
    r.ok("undo");
    assert(r.clip(clip)->comp.empty());
    // refusals
    assert(contains(r.no("clip comp " + clip + " --take 4"), "--take is 1 … 3"));
    assert(contains(r.no("clip comp " + clip + " --take 1 --from 7 --to 8"), "the range is empty"));
    r.ok("clip add --src kick.wav --at 0");
    assert(contains(r.no("clip comp " + r.svc.model().clips.back().id + " --take 1"), "has no takes"));
    pass("takes (R-REC-2): a looped recording — each pass a take, one level throughout as HEARD (the latency taken out, the turn's tail the pass before's), a short last pass dropped; the clip spans the loop, the last take by default; a comp range plays its take, crossfaded 5 ms; a range over part of another keeps the rest; undo; refusals");
}

namespace
{
    // R-EDIT-1: a file the fake host hands back — two tones, so where a sample came from in it can be told
    std::string toneFile(Run &r, const std::string &name, long long frames)
    {
        const std::string path = scratch() + "/" + name + ".wav";
        std::vector<std::vector<float>> ch(2, std::vector<float>((size_t)frames));
        for (long long i = 0; i < frames; ++i)
            ch[0][(size_t)i] = ch[1][(size_t)i] = (float)(0.4 * std::sin(2 * M_PI * 440.0 * i / 48000) + 0.2 * std::sin(2 * M_PI * 1234.5 * i / 48000));
        r.fake.written[path] = ch;
        return path;
    }
    std::vector<float> heardL(Run &r, const std::string &name, double from, double to)
    {
        const std::string out = scratch() + "/" + name + ".wav";
        r.ok("render --out " + out + " --from " + std::to_string(from) + " --to " + std::to_string(to) + " --bits 32f");
        return r.fake.written[out][0];
    }
    double worstDiff(const std::vector<float> &a, const std::vector<float> &b)
    {
        double d = a.size() == b.size() ? 0.0 : 1e9;
        for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) d = std::max(d, (double)std::fabs(a[i] - b[i]));
        return d;
    }
    // a slice's pieces: the first line, then what `made:` names (R-SVC-8), in order
    std::vector<std::string> piecesOf(const std::string &said)
    {
        std::vector<std::string> out{firstLine(said)};
        const auto at = said.find("clip=");
        if (at == std::string::npos) return out;
        std::string cur;
        for (size_t i = at + 5; i < said.size() && said[i] != ' ' && said[i] != '\n'; ++i)
            if (said[i] == ',') { out.push_back(cur); cur.clear(); }
            else cur += said[i];
        if (!cur.empty()) out.push_back(cur);
        return out;
    }
}

static void test_a_clip_is_split_and_plays_the_same()
{
    // R-EDIT-1: `clip split` — two halves playing what the one did, to the sample (the gain both's, the fade in the
    // first's, the fade out the second's); a reversed clip played from its span's end, its first half that end; a
    // looping clip cut only where a repetition begins; one edit; refusals
    Run r;
    r.ok("project new " + freshSong("split") + " --bpm 120");
    const std::string src = toneFile(r, "split-src", 96000);       // 2 s: 4 beats
    const std::string ac = firstLine(r.ok("clip add --src " + src + " --at 1"));
    r.ok("set " + ac + ".gain=-3 " + ac + ".fadeIn=0.25 " + ac + ".fadeOut=0.5");
    const auto whole = heardL(r, "split-whole", 0, 6);
    const int depth = r.svc.model().undoDepth;
    const std::string second = firstLine(r.ok("clip split " + ac + " --at 2.5"));
    assert(r.svc.model().undoDepth == depth + 1 && r.svc.model().clips.size() == 2);
    {
        const ClipModel *a = r.clip(ac), *b = r.clip(second);
        assert(a && b && a->at == 1 && a->length == 1.5 && a->in == 0 && a->out == 0.75 && a->fadeIn == 0.25 && a->fadeOut == 0);
        assert(b->at == 2.5 && b->length == 2.5 && b->in == 0.75 && b->out == 2 && b->fadeIn == 0 && b->fadeOut == 0.5 && b->gain == -3);
        assert(b->lane == a->lane && b->track == a->track);
    }
    assert(heardL(r, "split-halves", 0, 6) == whole);              // to the sample
    r.ok("undo");
    assert(r.svc.model().clips.size() == 1 && r.clip(ac)->out == 2);
    // reversed: the span from its end; split, its first half is that end
    r.ok("set " + ac + ".fadeIn=0 " + ac + ".fadeOut=0 " + ac + ".gain=0 " + ac + ".reverse=true");
    assert(contains(r.text(), "reverse=true") && r.clip(ac)->reverse && r.ok("get " + ac + ".reverse") == "true\n");
    const auto back = heardL(r, "split-back", 1, 5);
    const auto file = r.fake.written[src][0];
    for (size_t i = 0; i < 96000; i += 997) assert(std::fabs(back[i] - file[95999 - i]) < 1e-6f);
    const std::string half = firstLine(r.ok("clip split " + ac + " --at 2"));
    assert(r.clip(ac)->in == 1.5 && r.clip(ac)->out == 2 && r.clip(half)->in == 0 && r.clip(half)->out == 1.5 && r.clip(half)->reverse);
    assert(heardL(r, "split-back2", 1, 5) == back);
    // looping: cut only where a repetition begins
    const std::string loop = firstLine(r.ok("clip add --src " + src + " --at 8 --length 12")); // repeats every 4 beats
    const auto looped = heardL(r, "split-loop", 8, 20);
    const std::string said = r.no("clip split " + loop + " --at 10");
    assert(contains(said, "loops every 4.0 beats") && contains(said, ": 12.0"));
    const std::string rest = firstLine(r.ok("clip split " + loop + " --at 12"));
    assert(r.clip(loop)->length == 4 && r.clip(rest)->at == 12 && r.clip(rest)->length == 8 && r.clip(rest)->loop);
    assert(heardL(r, "split-loop2", 8, 20) == looped);
    // refusals
    assert(contains(r.no("clip split " + ac + " --at 0.5"), "must fall inside"));
    assert(contains(r.no("clip split " + ac + " --at 2"), "must fall inside")); // its end
    assert(contains(r.no("clip split ac_99 --at 1"), "no clip"));
    const std::string notes = firstLine(r.ok("clip add --instrument pulsar --at 0 --length 4"));
    assert(contains(r.no("clip split " + notes + " --at 1"), "is a note clip"));
    assert(contains(r.no("set " + notes + ".reverse=true"), "is a note clip"));
    pass("split (R-EDIT-1): two halves play what the one did, to the sample — the gain both's, the fade in the first's, the fade out the second's; one edit; reversed, the span from its end and its first half that end; a loop cut only where a repetition begins, the refusal naming it; outside, a note clip refused");
}

static void test_overlapping_clips_on_a_lane_crossfade()
{
    // R-EDIT-1: two clips of one strip on one lane overlapping — the earlier fades out and the later in across the
    // overlap (linear: a level both carry stays that level through it); the heard fades published, the clips' own
    // untouched; on another lane, or one wholly inside another, they mix
    Run r;
    r.ok("project new " + freshSong("xfade") + " --bpm 120");
    const std::string path = scratch() + "/xfade-dc.wav";
    r.fake.written[path] = std::vector<std::vector<float>>(2, std::vector<float>(48000, 0.5f)); // 1 s, 2 beats, of 0.5
    const std::string a = firstLine(r.ok("clip add --src " + path + " --at 0"));
    const std::string b = firstLine(r.ok("clip add --src " + path + " --at 1.5"));
    assert(r.clip(b)->track == r.clip(a)->track && r.clip(b)->lane == r.clip(a)->lane);
    assert(r.clip(a)->fadeOutHeard == 0.5 && r.clip(b)->fadeInHeard == 0.5 && r.clip(a)->fadeInHeard == 0 && r.clip(b)->fadeOutHeard == 0);
    assert(r.clip(a)->fadeOut == 0 && r.clip(b)->fadeIn == 0 && !contains(r.text(), "fadeIn"));
    const auto L = heardL(r, "xfade", 0, 3.5);
    for (double beat : {0.5, 1.501, 1.6, 1.75, 1.9, 1.999, 2.5, 3.0})
    {
        const float v = L[(size_t)std::llround(beat * 24000)];
        if (std::fabs(v - 0.5f) > 1e-4f) std::printf("    at %.3f: %.5f\n", beat, v);
        assert(std::fabs(v - 0.5f) < 1e-4f);
    }
    // its own fade longer than the overlap: its own
    r.ok("set " + b + ".fadeIn=1");
    assert(r.clip(b)->fadeInHeard == 1);
    r.ok("undo");
    // on another lane: they mix
    r.ok("clip move " + b + " --lane none");
    assert(r.clip(a)->fadeOutHeard == 0 && r.clip(b)->fadeInHeard == 0);
    assert(std::fabs(heardL(r, "xfade2", 0, 3.5)[(size_t)(1.75 * 24000)] - 1.0f) < 1e-4f);
    r.ok("undo");
    // one inside another: they mix
    const std::string c = firstLine(r.ok("clip add --src " + path + " --at 0.5 --strip " + r.clip(a)->track));
    r.ok("set " + c + ".out=0.25");                                 // 0.5 … 1.0, inside a
    assert(r.clip(c)->lane == r.clip(a)->lane && r.clip(c)->fadeInHeard == 0 && r.clip(c)->fadeOutHeard == 0 && r.clip(a)->fadeOutHeard == 0.5);
    assert(std::fabs(heardL(r, "xfade3", 0, 3.5)[(size_t)(0.75 * 24000)] - 1.0f) < 1e-4f);
    pass("crossfades (R-EDIT-1): overlapping clips on a lane fade across the overlap — a level both carry holds through it; the heard fades published, the clips' own kept; a longer fade of its own stays; another lane, or one inside another, mixes");
}

static void test_consolidate_renders_clips_into_one()
{
    // R-EDIT-1: two clips of one strip — the second reversed, quieter, faded — joined into ONE clip of a file beside the
    // song: what they played, raw, the gap silent; the strip's fader, pan and device still after it, so the song sounds
    // as it did; one edit; refusals
    Run r;
    const std::string song = freshSong("bounce");
    r.ok("project new " + song + " --bpm 120");
    const std::string src = toneFile(r, "bounce-src", 48000);      // 1 s: 2 beats
    const std::string a = firstLine(r.ok("clip add --src " + src + " --at 1"));
    const std::string b = firstLine(r.ok("clip add --src " + src + " --at 4"));
    const std::string ch = r.clip(a)->track;
    r.ok("set " + b + ".reverse=true " + b + ".gain=-6 " + b + ".fadeOut=0.5 " + ch + ".gain=-4 " + ch + ".pan=0.3");
    const auto before = heardL(r, "bounce-before", 0, 7);
    const int depth = r.svc.model().undoDepth;
    const std::string one = firstLine(r.ok("clip consolidate " + a + " " + b));
    assert(r.svc.model().undoDepth == depth + 1);
    const std::string file = song.substr(0, song.find_last_of('/')) + "/Bounces/bounce-src 1.wav";
    assert(r.fake.written.count(file) && r.fake.bits[file] == 32);
    const auto raw = r.fake.written[file];
    const auto tone = r.fake.written[src][0];
    const ClipModel *c = r.clip(one);
    assert(c && r.svc.model().clips.size() == 1 && c->at == 1 && c->length == 5 && c->track == ch && c->src == "Bounces/bounce-src 1.wav");
    assert(raw[0].size() == 5 * 24000 && raw[0][1000] == tone[1000] && raw[1][1000] == tone[1000]); // raw: no fader, pan
    assert(raw[0][60000] == 0.0f);                                  // the gap
    const float rev = raw[0][72000 + 1000], want = (float)(tone[47999 - 1000] * std::pow(10.0, -6.0 / 20.0));
    assert(std::fabs(rev - want) < 1e-6f);                          // the second: reversed, at its gain
    const double diff = worstDiff(heardL(r, "bounce-after", 0, 7), before);
    std::printf("    the song after: worst difference %.2e\n", diff);
    assert(diff < 1e-5);
    r.ok("undo");
    assert(r.svc.model().clips.size() == 2 && r.clip(a) && r.clip(b));
    // refusals
    const std::string notes = firstLine(r.ok("clip add --instrument pulsar --at 0 --length 4"));
    assert(contains(r.no("clip consolidate " + a + " " + notes), "is a note clip"));
    const std::string other = firstLine(r.ok("clip add --src " + toneFile(r, "bounce-other", 4800) + " --at 0"));
    assert(contains(r.no("clip consolidate " + a + " " + other), "consolidate joins clips of one strip"));
    assert(contains(r.no("clip consolidate ac_99"), "no clip"));
    pass("consolidate (R-EDIT-1): clips of one strip into ONE clip of a 32-bit file beside the song — what they played, raw (gain, fade, reverse in it; the strip's fader and pan not), the gap silent; the song sounds as it did; one edit; a note clip, two strips refused");
}

// ── R-ASSIST-1: the analysis tools ──────────────────────────────────────────────────────────────

namespace
{
    // a tone of `midi` from `t0` to `t1` seconds into `x` (48 kHz), a 5 ms attack, decaying by `decay` seconds
    void addTone(std::vector<float> &x, int midi, double t0, double t1, double amp, double decay = 1e9)
    {
        const double f = 440.0 * std::pow(2.0, (midi - 69) / 12.0);
        for (long long i = (long long)(t0 * 48000); i < (long long)(t1 * 48000) && i < (long long)x.size(); ++i)
        {
            const double t = (i - t0 * 48000) / 48000;
            x[(size_t)i] += (float)(amp * std::min(1.0, t / 0.005) * std::exp(-t / decay) * std::sin(2 * M_PI * f * t));
        }
    }
    std::string monoFile(Run &r, const std::string &name, const std::vector<float> &x)
    {
        const std::string path = scratch() + "/" + name + ".wav";
        r.fake.written[path] = std::vector<std::vector<float>>(2, x);
        return path;
    }
    std::vector<const LaneModel *> lanesInOrder(const Run &r)
    {
        std::vector<const LaneModel *> out;
        for (const auto &l : r.svc.model().lanes) out.push_back(&l);
        std::stable_sort(out.begin(), out.end(), [](const LaneModel *a, const LaneModel *b) { return a->order < b->order; });
        return out;
    }
    std::string madeOf(const std::string &said, const std::string &kind)
    {
        const auto at = said.find(" " + kind + "=");
        if (at == std::string::npos) return "";
        const auto from = at + kind.size() + 2;
        return said.substr(from, said.find_first_of(" \n", from) - from);
    }
}

static void test_separate_splits_a_clip_in_two()
{
    // R-ASSIST-1: a held tone with a click every quarter second — separated into two clips at its place, on two new
    // lanes right under its own, each on a strip of its own named after it; the files beside the song (32-bit), the
    // tone in the harmonic, the clicks in the percussive, the two summing back to what the clip played; the song sounds
    // as it did; ONE edit; refusals
    Run r;
    const std::string song = freshSong("separate");
    r.ok("project new " + song + " --bpm 120");
    const long long n = 2 * 48000;
    std::vector<float> held((size_t)n, 0.0f), hits((size_t)n, 0.0f);
    for (long long i = 0; i < n; ++i) held[(size_t)i] = (float)(0.3 * std::sin(2 * M_PI * 440.0 * i / 48000));
    for (long long at = 6000; at < n; at += 12000)
        for (int j = 0; j < 96; ++j) hits[(size_t)(at + j)] += (float)(0.8 * std::exp(-j / 12.0) * (j % 2 ? -1.0 : 1.0));
    std::vector<float> both((size_t)n);
    for (long long i = 0; i < n; ++i) both[(size_t)i] = held[(size_t)i] + hits[(size_t)i];
    const std::string a = firstLine(r.ok("clip add --src " + monoFile(r, "groove", both) + " --at 2"));
    const std::string other = firstLine(r.ok("clip add --src " + toneFile(r, "separate-other", 48000) + " --at 0"));
    const std::string own = r.clip(a)->lane, otherLane = r.clip(other)->lane, ownStrip = r.clip(a)->track;
    assert(own != otherLane);
    const auto before = heardL(r, "separate-before", 0, 6);
    const int depth = r.svc.model().undoDepth;
    const std::string said = r.ok("clip separate " + a);
    assert(r.svc.model().undoDepth == depth + 1);
    const std::string h = firstLine(said), p = madeOf(said, "clip");
    assert(!p.empty() && contains(said, " strip=") && contains(said, " lane="));
    const std::string dir = song.substr(0, song.find_last_of('/')) + "/Separated/";
    const std::string hf = dir + "groove harmonic 1.wav", pf = dir + "groove percussive 1.wav";
    assert(r.fake.written.count(hf) && r.fake.written.count(pf) && r.fake.bits[hf] == 32 && r.fake.bits[pf] == 32);
    const auto &H = r.fake.written[hf], &P = r.fake.written[pf];
    assert(H.size() == 2 && H[0].size() == (size_t)n && P[0].size() == (size_t)n);
    double sumErr = 0, hErr = 0, pErr = 0, eh = 0, ep = 0;
    for (long long i = 0; i < n; ++i)
    {
        sumErr = std::max(sumErr, (double)std::fabs(H[0][(size_t)i] + P[0][(size_t)i] - both[(size_t)i]));
        hErr += std::pow((double)H[0][(size_t)i] - held[(size_t)i], 2.0);
        pErr += std::pow((double)P[0][(size_t)i] - hits[(size_t)i], 2.0);
        eh += (double)held[(size_t)i] * held[(size_t)i];
        ep += (double)hits[(size_t)i] * hits[(size_t)i];
    }
    std::printf("    separated: the halves sum back to %.1e; harmonic off by %.1f dB, percussive by %.1f dB\n", sumErr, 10 * std::log10(hErr / eh), 10 * std::log10(pErr / ep));
    assert(sumErr < 1e-4 && hErr / eh < 0.05 && pErr / ep < 0.25);
    // the song: the clip gone, two at its place on new lanes right under its own, each on its own strip
    assert(!r.clip(a) && r.clip(h) && r.clip(p) && r.svc.model().clips.size() == 3);
    const ClipModel *hc = r.clip(h), *pc = r.clip(p);
    assert(hc->at == 2 && pc->at == 2 && hc->length == 4 && pc->length == 4);
    assert(hc->src == "Separated/groove harmonic 1.wav" && pc->src == "Separated/groove percussive 1.wav");
    assert(hc->track != pc->track && hc->track != ownStrip && pc->track != ownStrip);
    assert(r.strip(hc->track)->name == "groove harmonic" && r.strip(pc->track)->name == "groove percussive");
    const auto lanes = lanesInOrder(r);
    std::vector<std::string> ids;
    for (const auto *l : lanes) ids.push_back(l->id);
    const auto at = std::find(ids.begin(), ids.end(), own);
    assert(at != ids.end() && at + 3 < ids.end() + 1 && *(at + 1) == hc->lane && *(at + 2) == pc->lane && *(at + 3) == otherLane);
    assert(lanes[(size_t)(at - ids.begin()) + 1]->name == "groove harmonic");
    const double diff = worstDiff(heardL(r, "separate-after", 0, 6), before);
    std::printf("    the song after: worst difference %.2e\n", diff);
    assert(diff < 1e-4);
    r.ok("undo");
    assert(r.clip(a) && !r.clip(h) && !r.clip(p) && r.svc.model().clips.size() == 2);
    // refusals
    const std::string notes = firstLine(r.ok("clip add --instrument pulsar --at 0 --length 4"));
    assert(contains(r.no("clip separate " + notes), "is a note clip"));
    assert(contains(r.no("clip separate ac_99"), "no clip"));
    assert(contains(r.no("clip separate"), "clip separate"));
    pass("separate (R-ASSIST-1): a clip's sound split by the DSP library — the tone harmonic, the clicks percussive, summing back to the clip; two 32-bit files in Separated/, two clips at its place on new lanes under its own, each its own strip named after it; the song sounds as it did; one edit, undone whole; a note clip refused");
}

static void test_to_midi_transcribes_a_melody()
{
    // R-ASSIST-1: a melody (A4, C5 struck twice, E5 softer) at beat 4, the tempo halving at beat 5 — a new instrument
    // track right under its lane with a pattern "<name> notes" of its four notes, in beats THROUGH THE MAP; --instrument;
    // ONE edit; silence and a note clip refused
    Run r;
    r.ok("project new " + freshSong("tomidi") + " --bpm 120");
    std::vector<float> x((size_t)(2.4 * 48000), 0.0f);
    addTone(x, 69, 0.10, 0.55, 0.5, 0.4);
    addTone(x, 72, 0.60, 1.10, 0.5, 0.15);
    addTone(x, 72, 1.10, 1.55, 0.5, 0.15);
    addTone(x, 76, 1.60, 2.10, 0.15, 0.4);
    const std::string a = firstLine(r.ok("clip add --src " + monoFile(r, "tune", x) + " --at 4"));
    r.ok("tempo add --at 5 --bpm 60");
    const std::string own = r.clip(a)->lane;
    const int depth = r.svc.model().undoDepth;
    const std::string said = r.ok("clip to-midi " + a);
    assert(r.svc.model().undoDepth == depth + 1 && r.clip(a)); // the audio stays
    const ClipModel *m = r.clip(firstLine(said));
    assert(m && m->at == 4 && !m->pattern.empty());
    const StripModel *s = r.strip(m->track);
    assert(s && s->kind == "instrument");
    auto patternOf = [&](const ClipModel *cm) -> const PatternModel * {
        for (const auto &q : r.svc.model().patterns)
            if (q.id == cm->pattern) return &q;
        return nullptr;
    };
    const PatternModel *pt = patternOf(m);
    assert(pt && pt->name == "tune notes" && pt->notes.size() == 4 && pt->instrument == "pulsar");
    // seconds in the clip → beats: 120 bpm to beat 5 (half a second), then 60 — a beat a second
    auto beatOf = [](double sec) { return sec < 0.5 ? sec * 2 : 1 + (sec - 0.5); };
    const int want[4] = {69, 72, 72, 76};
    const double starts[4] = {0.10, 0.60, 1.10, 1.60};
    for (int i = 0; i < 4; ++i)
    {
        const auto &nt = pt->notes[(size_t)i];
        std::printf("    note %d at %.4f beats (want %.4f) length %.4f velocity %d\n", nt.pitch, nt.at, beatOf(starts[i]), nt.length, nt.vel);
        assert(nt.pitch == want[i] && std::fabs(nt.at - beatOf(starts[i])) < 0.011);
    }
    assert(pt->notes[3].vel < pt->notes[0].vel && pt->notes[0].length > 0.5 && pt->notes[0].length < 0.95);
    const auto lanes = lanesInOrder(r);
    for (size_t i = 0; i + 1 < lanes.size(); ++i)
        if (lanes[i]->id == own) assert(lanes[i + 1]->id == m->lane && lanes[i + 1]->strip == m->track);
    r.ok("undo");
    assert(r.svc.model().clips.size() == 1 && r.svc.model().patterns.empty());
    // another instrument; an unknown one refused by name
    const ClipModel *k = r.clip(firstLine(r.ok("clip to-midi " + a + " --instrument drumfactory")));
    assert(k && patternOf(k)->instrument == "drumfactory");
    r.ok("undo");
    assert(contains(r.no("clip to-midi " + a + " --instrument pulsr"), "pulsar"));
    // nothing to hear; a note clip
    const std::string quiet = firstLine(r.ok("clip add --src " + monoFile(r, "quiet", std::vector<float>(48000, 0.0f)) + " --at 0 --lane new"));
    assert(contains(r.no("clip to-midi " + quiet), "no note heard"));
    const std::string notes = firstLine(r.ok("clip add --instrument pulsar --at 0 --length 4"));
    assert(contains(r.no("clip to-midi " + notes), "is a note clip"));
    pass("to-midi (R-ASSIST-1): a melody into a pattern \"<name> notes\" on a new instrument track under its lane — four notes, their pitches, their starts in beats through the tempo map, the softer one softer; --instrument; one edit; silence and a note clip refused");
}

static void test_chords_detect_and_clear()
{
    // R-ASSIST-1: C Am F G a second each at beat 4 (120 bpm: two beats each), a held G after — the song's chords from
    // the whole mix; from one clip, replacing what was in its span and cutting what crosses its edges; in the song file
    // and the model; time edits move them; clear; refusals
    Run r;
    const std::string song = freshSong("chords");
    r.ok("project new " + song + " --bpm 120");
    std::vector<float> prog((size_t)(4 * 48000), 0.0f), held((size_t)(2 * 48000), 0.0f), cee((size_t)(0.5 * 48000), 0.0f);
    const int triads[4][3] = {{60, 64, 67}, {57, 60, 64}, {53, 57, 60}, {55, 59, 62}};
    for (int k = 0; k < 4; ++k)
        for (int m : triads[k]) addTone(prog, m, k, k + 1.0, 0.2);
    for (int m : triads[3]) addTone(held, m, 0, 2.0, 0.2);
    for (int m : triads[0]) addTone(cee, m, 0, 0.5, 0.2);
    const std::string a = firstLine(r.ok("clip add --src " + monoFile(r, "prog", prog) + " --at 4"));
    const std::string g = firstLine(r.ok("clip add --src " + monoFile(r, "heldg", held) + " --at 12"));
    auto chords = [&] {
        std::string s;
        for (const auto &c : r.svc.model().songChords)
        {
            char b[96];
            std::snprintf(b, sizeof b, "%s%s@%g+%g", s.empty() ? "" : " ", c.name.c_str(), c.at, c.length);
            s += b;
        }
        return s;
    };
    // the whole song
    const int depth = r.svc.model().undoDepth;
    r.events.clear();
    const std::string said = r.ok("chords detect");
    std::printf("    the song: %s\n", chords().c_str());
    assert(chords() == "C@4+2 Am@6+2 F@8+2 G@10+6");
    assert(r.svc.model().undoDepth == depth + 1);
    assert(contains(said, "4 chords in the song, beats 0.0 … 16.0: C Am F G") && contains(said, "made: chord="));
    assert(std::count_if(r.events.begin(), r.events.end(), [](const std::string &e) { return contains(e, "what=chord.added"); }) == 4);
    assert(contains(r.events.back(), "chords.detected n=4 from=0.0 to=16.0"));
    assert(contains(r.text(), "#achord id=cd_1 name=C at=4.0 length=2.0"));
    const std::string gId = r.svc.model().songChords[3].id;
    // one clip: its span replaced; a chord across its edges keeps what lies outside — before it its own, after a new one
    const std::string c = firstLine(r.ok("clip add --src " + monoFile(r, "cee", cee) + " --at 13 --lane new"));
    r.ok("chords detect " + c);
    std::printf("    after %s: %s\n", c.c_str(), chords().c_str());
    assert(chords() == "C@4+2 Am@6+2 F@8+2 G@10+3 C@13+1 G@14+2");
    assert(r.svc.model().songChords[3].id == gId && r.svc.model().songChords[5].id != gId);
    // saved and read back
    r.ok("project save");
    Run back;
    back.ok("project open " + song);
    assert(back.svc.model().songChords.size() == 6 && back.svc.model().songChords[4].name == "C");
    // the time edits move them as sections: one across an insert grows; a delete moves what follows, takes out what it
    // holds, cuts what crosses it
    r.ok("time insert --at 11 --length 2");
    assert(chords() == "C@4+2 Am@6+2 F@8+2 G@10+5 C@15+1 G@16+2");
    r.ok("undo");
    for (const auto &id : {a, g, c}) r.ok("clip delete " + id); // (a clip across a delete's edge refuses it)
    r.ok("time delete --from 9 --to 13.5");
    assert(chords() == "C@4+2 Am@6+2 F@8+1 C@9+0.5 G@9.5+2");
    for (int i = 0; i < 4; ++i) r.ok("undo");
    assert(chords() == "C@4+2 Am@6+2 F@8+2 G@10+3 C@13+1 G@14+2" && r.svc.model().clips.size() == 3);
    // clear
    r.ok("chords clear");
    assert(r.svc.model().songChords.empty() && !contains(r.text(), "#achord"));
    assert(contains(r.no("chords clear"), "no chords"));
    // refusals: nothing heard where nothing was; a note clip; no clip
    const std::string quiet = firstLine(r.ok("clip add --src " + monoFile(r, "silent", std::vector<float>(48000, 0.0f)) + " --at 20 --lane new"));
    assert(contains(r.no("chords detect " + quiet), "no chord heard"));
    const std::string notes = firstLine(r.ok("clip add --instrument pulsar --at 0 --length 4"));
    assert(contains(r.no("chords detect " + notes), "is a note clip"));
    assert(contains(r.no("chords detect ac_99"), "no clip"));
    pass("chords (R-ASSIST-1): the song's chords from its mix, beat by beat — C Am F G, a held G merged; from one clip, its span replaced and a chord across its edges cut, a new id after; chord.added each, then chords.detected; #achord in the song, read back; time insert/delete move them; clear; refusals");
}

static void test_slice_cuts_a_clip()
{
    // R-EDIT-1: a drum loop — hits at beats 0, 1, 2, 2.5, 3 of 4 — sliced every beat (clips playing what it did),
    // where its hits begin (the DSP library's onsets; reversed, where each swell does) —
    // reversed, its slices reversed in its order; one edit each; refusals
    Run r;
    r.ok("project new " + freshSong("slice") + " --bpm 120");
    const std::string path = scratch() + "/slice-drums.wav";
    std::vector<std::vector<float>> drums(2, std::vector<float>(96000, 0.0f));
    for (double beat : {0.0, 1.0, 2.0, 2.5, 3.0})
        for (long long i = 0; i < 9000; ++i)
        {
            const size_t at = (size_t)std::llround(beat * 24000) + (size_t)i;
            drums[0][at] = drums[1][at] = (float)(0.8 * std::exp(-i / 2000.0) * std::sin(2 * M_PI * 180.0 * i / 48000));
        }
    r.fake.written[path] = drums;
    const std::string ac = firstLine(r.ok("clip add --src " + path + " --at 4"));
    const auto whole = heardL(r, "slice-whole", 4, 8);
    const int depth = r.svc.model().undoDepth;
    // every beat
    auto made = piecesOf(r.ok("clip slice " + ac + " --every 1"));
    assert(made.size() == 4 && made[0] == ac && r.svc.model().undoDepth == depth + 1);
    for (int k = 0; k < 4; ++k) assert(r.clip(made[(size_t)k])->at == 4 + k && r.clip(made[(size_t)k])->length == 1);
    assert(heardL(r, "slice-every", 4, 8) == whole);
    r.ok("undo");
    assert(r.svc.model().clips.size() == 1);
    // where a hit begins — not at its start
    made = piecesOf(r.ok("clip slice " + ac + " --transients"));
    std::string ats;
    for (const auto &id : made) ats += " " + canonicalBeats(r.clip(id)->at);
    std::printf("    cut at%s\n", ats.c_str());
    assert(made.size() == 5);
    const double want[] = {4, 5, 6, 6.5, 7};
    for (size_t k = 0; k < 5; ++k) assert(std::fabs(r.clip(made[k])->at - want[k]) < 0.01);
    assert(worstDiff(heardL(r, "slice-hits", 4, 8), whole) < 1e-6);
    r.ok("undo");
    r.ok("set " + ac + ".reverse=true");
    // reversed, each hit is a swell: cut where it begins — the clip's order, not the file's
    made = piecesOf(r.ok("clip slice " + ac + " --transients"));
    const double swells[] = {4, 4.625, 5.125, 5.625, 6.625, 7.625};
    assert(made.size() == 6);
    for (size_t k = 0; k < 6; ++k) assert(std::fabs(r.clip(made[k])->at - swells[k]) < 0.01);
    r.ok("undo");
    // refusals
    assert(contains(r.no("clip slice " + ac + " --every 1 --transients"), "one of"));
    assert(contains(r.no("clip slice " + ac), "one of"));
    assert(contains(r.no("clip slice " + ac + " --every 1 --kit"), "does not take --kit")); // R-INST-16: the Sampler is gone
    assert(contains(r.no("clip slice " + ac + " --every 1 --sensitivity 0.5"), "--sensitivity goes with --transients"));
    assert(contains(r.no("clip slice " + ac + " --every 4"), "is not shorter than"));
    const std::string loop = firstLine(r.ok("clip add --src " + path + " --at 20 --length 8"));
    assert(contains(r.no("clip slice " + loop + " --every 1"), "loops"));
    pass("slice (R-EDIT-1): every beat — clips playing what it did; at its hits (the DSP onsets) — cuts within a hundredth of a beat, reversed where each swell begins; one edit each; refusals (a kit no longer: the Sampler is gone)");
}

namespace
{
    // R-WARP-1: a groove the fake host hands back — a kick on every beat, a snare on 2 and 4, a hat every eighth
    std::string grooveFile(Run &r, const std::string &name, double bpm, int beats)
    {
        const double fs = 48000.0, spb = 60.0 / bpm * fs;
        const long long n = (long long)std::llround(beats * spb);
        std::vector<float> x((size_t)n, 0.0f);
        unsigned seed = 5;
        auto noise = [&] { seed = seed * 1664525u + 1013904223u; return (float)(seed >> 8) / 16777216.0f - 0.5f; };
        auto hit = [&](double at, int kind) {
            const long long a = (long long)std::llround(at);
            for (long long i = 0; i < 12000 && a + i < n; ++i)
            {
                double v = 0;
                if (kind == 0) v = 0.8 * std::exp(-i / 3000.0) * std::sin(2 * M_PI * (60.0 + 80.0 * std::exp(-i / 400.0)) * i / fs);
                else if (kind == 1) v = 0.5 * std::exp(-i / 1500.0) * noise();
                else if (i < 2400) v = 0.15 * std::exp(-i / 300.0) * noise();
                x[(size_t)(a + i)] += (float)v;
            }
        };
        for (int b = 0; b < beats; ++b)
        {
            hit(b * spb, 0);
            if (b % 2 == 1) hit(b * spb, 1);
            hit(b * spb, 2);
            hit((b + 0.5) * spb, 2);
        }
        const std::string path = scratch() + "/" + name + ".wav";
        r.fake.written[path] = {x, x};
        return path;
    }
    std::string sineFile(Run &r, const std::string &name, double hz, long long frames)
    {
        std::vector<float> x((size_t)frames);
        for (long long i = 0; i < frames; ++i) x[(size_t)i] = (float)(0.5 * std::sin(2 * M_PI * hz * i / 48000.0));
        const std::string path = scratch() + "/" + name + ".wav";
        r.fake.written[path] = {x, x};
        return path;
    }
    double hzOf(const std::vector<float> &x, size_t from, size_t to)
    {
        double first = -1, last = -1;
        int count = 0;
        for (size_t i = std::max<size_t>(1, from); i < to && i < x.size(); ++i)
            if (x[i - 1] < 0.0f && x[i] >= 0.0f)
            {
                const double t = (double)(i - 1) + x[i - 1] / (x[i - 1] - x[i]);
                if (first < 0) first = t;
                last = t;
                ++count;
            }
        return count > 1 ? (count - 1) * 48000.0 / (last - first) : 0.0;
    }
    double rmsIn(const std::vector<float> &x, size_t from, size_t to)
    {
        double e = 0;
        for (size_t i = from; i < to && i < x.size(); ++i) e += (double)x[i] * x[i];
        return std::sqrt(e / (double)std::max<size_t>(1, to - from));
    }
}

static void test_a_warped_clip_follows_the_tempo()
{
    // R-WARP-1: a groove dropped warped — its tempo heard on import (100, to the thousandth), its 8 beats its own; a
    // sine told its tempo and warped plays its 2 beats in the song's time, 440 Hz kept; pitched an octave, 880 Hz, as
    // long; the song slowed, it lasts its beats still; the .slp; pure; a warped split at its own beats; refusals
    Run r;
    r.ok("project new " + freshSong("warp") + " --bpm 120");
    const std::string g = firstLine(r.ok("clip add --src " + grooveFile(r, "warp-groove", 100.0, 8) + " --at 0 --warp"));
    std::printf("    the groove heard at %.3f bpm\n", r.clip(g)->bpm);
    assert(r.clip(g)->warp && std::fabs(r.clip(g)->bpm - 100.0) < 1e-3 && std::fabs(r.clip(g)->length - 8.0) < 1e-6);
    const std::string s = firstLine(r.ok("clip add --src " + sineFile(r, "warp-sine", 440.0, 96000) + " --at 16")); // 2 s: 4 beats at 120
    assert(r.clip(s)->length == 4 && !r.clip(s)->warp);
    r.ok("set " + s + ".bpm=60 " + s + ".warp=true");                // its own 60: 2 beats — played in 1 s
    assert(r.clip(s)->length == 2 && r.clip(s)->bpm == 60);
    auto heard = [&](const std::string &name, double from, double to) {
        const std::string out = scratch() + "/" + name + ".wav";
        r.ok("render --out " + out + " --from " + std::to_string(from) + " --to " + std::to_string(to) + " --bits 32f");
        return r.fake.written[out][0];
    };
    auto L = heard("warp-fast", 16, 19);
    double hz = hzOf(L, 4800, 43200);
    std::printf("    warped: %.3f Hz, %.3f in its second, %.5f after it\n", hz, rmsIn(L, 4800, 43200), rmsIn(L, 50400, 72000));
    assert(std::fabs(hz / 440.0 - 1.0) < 0.003 && std::fabs(rmsIn(L, 4800, 43200) - 0.3536) < 0.02 && rmsIn(L, 50400, 72000) < 1e-3);
    // an octave up: 880 Hz, as long
    r.ok("set " + s + ".pitch=12");
    L = heard("warp-octave", 16, 19);
    hz = hzOf(L, 4800, 43200);
    std::printf("    pitched: %.3f Hz\n", hz);
    assert(std::fabs(hz / 880.0 - 1.0) < 0.003 && rmsIn(L, 4800, 43200) > 0.3 && rmsIn(L, 50400, 72000) < 1e-3);
    assert(heard("warp-again", 16, 19) == L);                           // pure
    assert(contains(r.text(), "warp=true bpm=60.0 pitch=12.0") && r.ok("get " + s + ".bpm") == "60.0\n");
    // the song at 60: its two beats last two seconds
    r.ok("set project.bpm=60");
    assert(r.clip(s)->length == 2);
    L = heard("warp-slow", 16, 19);
    std::printf("    the song at 60: %.3f in its two seconds, %.5f after\n", rmsIn(L, 9600, 86400), rmsIn(L, 100800, 144000));
    assert(rmsIn(L, 9600, 86400) > 0.3 && rmsIn(L, 100800, 144000) < 1e-3 && std::fabs(hzOf(L, 9600, 86400) / 880.0 - 1.0) < 0.003);
    r.ok("set project.bpm=120");
    // cut at its own beat: a second of its file each
    const std::string half = firstLine(r.ok("clip split " + s + " --at 17"));
    assert(r.clip(s)->out == 1.0 && r.clip(half)->in == 1.0 && r.clip(half)->warp && r.clip(half)->bpm == 60 && r.clip(half)->length == 1);
    r.ok("undo");
    // refusals
    const std::string plain = firstLine(r.ok("clip add --src " + sineFile(r, "warp-plain", 330.0, 48000) + " --at 24"));
    assert(contains(r.no("set " + plain + ".warp=true"), "no tempo heard in " + plain));
    assert(contains(r.no("clip add --src " + scratch() + "/warp-plain.wav --at 30 --warp"), "no tempo heard"));
    assert(contains(r.no("set " + plain + ".pitch=30"), "pitch (semitones)"));
    assert(contains(r.no("set " + plain + ".bpm=5"), "bpm"));
    assert(contains(r.no("clip add --instrument pulsar --at 0 --warp"), "--warp is for an audio clip"));
    const std::string notes = firstLine(r.ok("clip add --instrument pulsar --at 0 --length 4"));
    assert(contains(r.no("set " + notes + ".warp=true"), "is a note clip"));
    pass("warp (R-WARP-1): a groove dropped warped is heard at 100 bpm, its 8 beats its own; a sine warped plays its 2 beats in the song's second at 440 Hz, an octave up at 880 as long, pure; the song slowed, its beats last; .slp; split at its own beat; refusals");
}

static void test_a_tempo_map_moves_time()
{
    // R-TEMPO-1: a click file at beats 2, 6 and 8; 120 bpm until beat 4, then 60 — each lands where the map puts its
    // beat; a glide back to 120 by beat 8 — where its closed form puts 6 and 8; the tempo where the time bar is; the
    // MIDI file's tempo changes; a warped clip across the change, 440 Hz on both sides; a time insert carries the change;
    // the .slp; refusals
    Run r;
    r.ok("project new " + freshSong("tempo") + " --bpm 120");
    std::vector<float> click(24000, 0.0f);
    for (int i = 0; i < 480; ++i) click[(size_t)i] = (float)(0.8 * std::sin(2 * M_PI * 1000.0 * i / 48000.0));
    const std::string path = scratch() + "/tempo-click.wav";
    r.fake.written[path] = {click, click};
    for (const char *at : {"2", "6", "8"}) r.ok("clip add --src " + path + " --at " + at);
    const std::string tp = firstLine(r.ok("tempo add --at 4 --bpm 60"));
    assert(contains(r.text(), "#atempo id=" + tp + " at=4.0 bpm=60.0"));
    auto onsets = [&](const std::string &name) {
        const std::string out = scratch() + "/" + name + ".wav";
        r.ok("render --out " + out + " --from 0 --to 12 --bits 32f");
        const auto &L = r.fake.written[out][0];
        std::vector<long long> at;
        for (size_t i = 0; i < L.size(); ++i)
            if (std::fabs(L[i]) > 0.05f && (at.empty() || (long long)i > at.back() + 4800)) at.push_back((long long)i);
        return at;
    };
    auto near = [](long long a, long long b) { return std::llabs(a - b - 1) <= 1; }; // the burst's first sample is a zero: found one after
    auto got = onsets("tempo-step");
    std::printf("    120 then 60 from beat 4: %lld %lld %lld\n", got.size() > 0 ? got[0] : -1, got.size() > 1 ? got[1] : -1, got.size() > 2 ? got[2] : -1);
    assert(got.size() == 3 && near(got[0], 48000) && near(got[1], 192000) && near(got[2], 288000));
    // a glide from 60 at 4 to 120 at 8: k = 15 bpm a beat, s(b) = 96000 + 48000·(60/15)·ln(bpm(b)/60)
    const std::string tp2 = firstLine(r.ok("tempo add --at 8 --bpm 120 --ramp"));
    got = onsets("tempo-glide");
    const long long six = std::llround(96000 + 48000.0 * 4.0 * std::log(90.0 / 60.0)), eight = std::llround(96000 + 48000.0 * 4.0 * std::log(2.0));
    std::printf("    gliding: beat 6 at %lld (%lld), beat 8 at %lld (%lld)\n", got.size() > 1 ? got[1] : -1, six, got.size() > 2 ? got[2] : -1, eight);
    assert(got.size() == 3 && near(got[0], 48000) && near(got[1], six) && near(got[2], eight));
    // the model: each change and where it is heard; the tempo where the time bar is
    r.ok("transport seek 6");
    const auto &m = r.svc.model();
    assert(m.tempos.size() == 2 && m.tempos[0].id == tp && m.tempos[1].ramp && std::fabs(m.tempos[1].seconds - (2.0 + 4.0 * std::log(2.0))) < 1e-9);
    assert(std::fabs(r.svc.model().transport.tempo - 90.0) < 1e-9);
    // the MIDI file: 120 at 0, then the glide's steps, then 120 at beat 8
    const std::string mid = scratch() + "/tempo.mid";
    const std::string nc = firstLine(r.ok("clip add --instrument pulsar --at 0 --length 4"));
    r.ok("notes add " + r.clip(nc)->pattern + " C4@0");
    r.ok("project export-midi " + mid);
    r.ok("undo");
    r.ok("undo");
    std::string bytes;
    {
        std::ifstream f(mid, std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        bytes = ss.str();
    }
    std::vector<double> bpms;
    for (size_t i = 0; i + 5 < bytes.size(); ++i)
        if ((unsigned char)bytes[i] == 0xFF && bytes[i + 1] == 0x51 && bytes[i + 2] == 0x03)
        {
            const unsigned long us = ((unsigned long)(unsigned char)bytes[i + 3] << 16) | ((unsigned long)(unsigned char)bytes[i + 4] << 8) | (unsigned char)bytes[i + 5];
            bpms.push_back(60000000.0 / (double)us);
        }
    std::printf("    the MIDI file's tempos: %zu, first %.1f, at 4 %.1f, last %.1f\n", bpms.size(), bpms.front(), bpms.size() > 1 ? bpms[1] : 0.0, bpms.back());
    assert(bpms.size() == 1 + 1 + 16 + 1 && std::fabs(bpms[0] - 120) < 0.01 && std::fabs(bpms[1] - 60) < 0.01 && std::fabs(bpms.back() - 120) < 0.01);
    // a warped clip across the change (the glide gone): its own 2 beats from 3 — half a second at 120, a second at 60
    r.ok("tempo delete " + tp2);
    const std::string w = firstLine(r.ok("clip add --src " + sineFile(r, "tempo-sine", 440.0, 48000) + " --at 3"));
    r.ok("set " + w + ".bpm=120 " + w + ".warp=true");
    r.ok("set " + r.clip(r.svc.model().clips[0].id)->track + ".mute=true");
    const std::string out = scratch() + "/tempo-warp.wav";
    r.ok("render --out " + out + " --from 0 --to 8 --bits 32f");
    const auto &W = r.fake.written[out][0];
    const double fa = hzOf(W, 72000 + 2400, 96000 - 2400), fb = hzOf(W, 96000 + 4800, 144000 - 4800);
    std::printf("    warped across it: %.3f Hz then %.3f Hz; %.4f after\n", fa, fb, rmsIn(W, 146400, 190000));
    assert(std::fabs(fa / 440.0 - 1.0) < 0.003 && std::fabs(fb / 440.0 - 1.0) < 0.003 && rmsIn(W, 146400, 190000) < 1e-3 && rmsIn(W, 100000, 140000) > 0.3);
    // a time insert before it carries it
    r.ok("time insert --at 1 --length 2");
    assert(r.svc.project()->tempo(tp)->at == 6.0);
    r.ok("undo");
    // refusals
    assert(contains(r.no("tempo add --at 0 --bpm 90"), "the tempo at beat 0 is the song's"));
    assert(contains(r.no("tempo add --at 4 --bpm 90"), "already changes the tempo at 4.0"));
    assert(contains(r.no("tempo add --at 5 --bpm 5"), "--bpm is 20 … 999"));
    assert(contains(r.no("tempo move tp_99 --bpm 90"), "no tempo change"));
    assert(contains(r.no("auto create project.bpm"), "tempo add"));
    pass("a tempo map (R-TEMPO-1): clips land where the map puts their beats — a step and a glide to the sample of its closed form; the tempo at the time bar; the MIDI file's changes (a glide in sixteenths); a warped clip across a change keeps 440 Hz; a time insert carries the change; the .slp; refusals");
}

namespace
{
    void writeText(const std::string &path, const std::string &text)
    {
        fs::create_directories(fs::path(path).parent_path());
        std::ofstream f(path, std::ios::binary);
        f << text;
    }
    std::string readText(const std::string &path)
    {
        std::ifstream f(path, std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        return ss.str();
    }
}

static void test_presets_are_saved_loaded_and_dropped()
{
    // R-PRESET-1: a Pulsar's values saved as a preset of the user's (the machine's: no edit), loaded back over others —
    // every value to its default first, ONE edit; a factory preset loaded; a drop with a preset is one line; the user's
    // of a name before the factory's; listed and deleted (a factory's refused); refusals — a missing one naming those
    // there are, a preset of another type, an unknown value (nothing changed), a name with a slash, saving over one
    fs::remove_all(scratch() + "/presets");
    writeText(scratch() + "/presets/factory/pulsar/Warm.slpreset", "arstro-preset = 1\ntype = pulsar\nname = Warm\nosc1.wave = saw\nfilter.cutoff = 1800.0\n");
    writeText(scratch() + "/presets/factory/drumfactory/Hall.slpreset", "arstro-preset = 1\ntype = drumfactory\nfade.length = 120.0\n");
    Run r;
    r.ok("project new " + freshSong("presets") + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 4");           // ch_2, dv_1
    r.ok("set dv_1.filter.cutoff=500 dv_1.amp.attack=30");
    const int depth = r.svc.model().undoDepth;
    const bool dirty = r.svc.model().dirty;
    assert(r.ok("preset save dv_1 \"My Pad\"") == "saved pulsar preset \"My Pad\"\n");
    const std::string mine = readText(scratch() + "/presets/user/pulsar/My Pad.slpreset");
    assert(contains(mine, "type = pulsar\n") && contains(mine, "filter.cutoff = 500.0\n") && contains(mine, "amp.attack = 30.0\n"));
    assert(r.svc.model().undoDepth == depth && r.svc.model().dirty == dirty); // the machine's, not the song's
    auto has = [&](const std::string &type, const std::string &name, bool factory) {
        for (const auto &x : r.svc.model().presets)
            if (x.type == type && x.name == name && x.factory == factory) return true;
        return false;
    };
    assert(has("pulsar", "My Pad", false) && has("pulsar", "Warm", true) && has("drumfactory", "Hall", true));
    // loaded over other values: the preset's, the rest at their defaults — ONE edit
    r.ok("set dv_1.filter.cutoff=2000 dv_1.volume=-3");
    const int before = r.svc.model().undoDepth;
    r.ok("preset load dv_1 \"My Pad\"");
    assert(r.svc.model().undoDepth == before + 1);
    assert(r.ok("get dv_1.filter.cutoff") == "500.0\n" && r.ok("get dv_1.amp.attack") == "30.0\n" && r.ok("get dv_1.volume") != "-3.0\n");
    r.ok("undo");
    assert(r.ok("get dv_1.filter.cutoff") == "2000.0\n");
    // the factory's
    r.ok("preset load dv_1 Warm");
    assert(r.ok("get dv_1.osc1.wave") == "saw\n" && r.ok("get dv_1.filter.cutoff") == "1800.0\n" && r.ok("get dv_1.amp.attack") != "30.0\n");
    // a drop with a preset: one line
    const std::string ac = firstLine(r.ok("clip add --instrument pulsar --at 8 --length 4 --preset Warm"));
    const std::string dv2 = r.svc.project()->rack(r.clip(ac)->track)->devices[0].id;
    assert(r.ok("get " + dv2 + ".filter.cutoff") == "1800.0\n");
    const std::string kit = firstLine(r.ok("clip add --instrument drumfactory --at 16 --length 4 --preset Hall"));
    const std::string fx = r.svc.project()->rack(r.clip(kit)->track)->devices[0].id;
    assert(r.ok("get " + fx + ".fade.length") == "120.0\n");
    // yours of a name before the factory's; listed; deleted — a factory's refused
    r.ok("set dv_1.filter.cutoff=777");
    r.ok("preset save dv_1 Warm");
    assert(has("pulsar", "Warm", false) && !has("pulsar", "Warm", true));
    r.ok("preset load " + dv2 + " Warm");
    assert(r.ok("get " + dv2 + ".filter.cutoff") == "777.0\n");
    const std::string list = r.ok("preset list pulsar");
    assert(contains(list, "pulsar: My Pad\n") && contains(list, "pulsar: Warm\n") && !contains(list, "drumfactory"));
    r.ok("preset delete pulsar Warm");
    assert(has("pulsar", "Warm", true) && !has("pulsar", "Warm", false));
    assert(contains(r.no("preset delete pulsar Warm"), "is a factory preset"));
    // refusals
    assert(contains(r.no("preset save dv_1 \"My Pad\""), "--replace"));
    r.ok("preset save dv_1 \"My Pad\" --replace");
    assert(contains(r.no("preset load dv_1 Nope"), "no pulsar preset `Nope` — the pulsar's: \"Init\" \"My Pad\" \"Warm\""));
    // R-PRESET-4: every type's built-in default, first — loaded, every value back to the registry's; never overwritten or deleted
    assert(has("pulsar", "Init", true) && has("drumfactory", "Init", true));
    for (const auto &x : r.svc.model().presets)
        if (x.name == "Init") assert(x.category == "Init");
    r.ok("set dv_1.filter.cutoff=900");
    r.ok("preset load dv_1 Init");
    assert(r.ok("get dv_1.filter.cutoff") == "20000.0\n" && r.svc.project()->rack("ch_2")->devices[0].params.empty());
    assert(contains(r.no("preset save dv_1 Init"), "is the default — it cannot be overwritten"));
    assert(contains(r.no("preset save dv_1 Init --replace"), "is the default"));
    assert(contains(r.no("preset delete pulsar Init"), "is the default — it cannot be deleted"));
    assert(contains(r.no("preset load dv_1 Hall"), "no pulsar preset `Hall`"));
    writeText(scratch() + "/presets/user/pulsar/Odd.slpreset", "arstro-preset = 1\ntype = drumfactory\nfade.length = 50.0\n");
    assert(contains(r.no("preset load dv_1 Odd"), "is a drumfactory preset"));
    writeText(scratch() + "/presets/user/pulsar/Bad.slpreset", "arstro-preset = 1\ntype = pulsar\nfilter.cutoff = 300.0\nfilter.cutof = 3\n");
    const std::string cut = r.ok("get dv_1.filter.cutoff");
    assert(contains(r.no("preset load dv_1 Bad"), "preset `Bad`") && r.ok("get dv_1.filter.cutoff") == cut); // all or nothing
    assert(contains(r.no("preset save dv_1 a/b"), "no slash"));
    assert(contains(r.no("clip add --src " + scratch() + "/x.wav --preset Warm"), "--preset goes with --instrument"));
    pass("presets (R-PRESET-1): saved as the user's (no edit, no unsaved mark); loaded over other values — the rest to their defaults, ONE edit, undone; a factory's; dropped with a clip or a device in one line; the user's of a name first; listed; deleted, a factory's refused; refusals — missing (naming those there are), another type, an unknown value (nothing changed), a slash, writing over one");
}

static void test_the_shipped_presets_load()
{
    // R-PRESET-1: every factory preset shipped with the app (apps/solaris/presets) loads onto a device of its type —
    // each of its values one `set` would take
    const fs::path shipped = fs::path(__FILE__).parent_path().parent_path().parent_path() / "presets";
    fs::remove_all(scratch() + "/presets");
    fs::create_directories(scratch() + "/presets/factory");
    fs::copy(shipped, scratch() + "/presets/factory", fs::copy_options::recursive);
    Run r;
    r.ok("project new " + freshSong("shipped") + " --bpm 120");
    const std::string audio = firstLine(r.ok("strip add --kind audio --name Bus"));
    int n = 0;
    const auto presets = r.svc.model().presets; // a copy: each command below rebuilds the model it lives in
    for (const auto &x : presets)
    {
        assert(x.factory);
        const arstro::DeviceType *t = arstro::DeviceRegistry::find(x.type);
        assert(t);
        std::string dv;
        if (t->kind == arstro::DeviceKind::Instrument)
        {
            const std::string ac = firstLine(r.ok("clip add --instrument " + x.type + " --at 0 --length 4"));
            dv = r.svc.project()->rack(r.clip(ac)->track)->devices[0].id;
        }
        else dv = firstLine(r.ok("device add " + audio + " --type " + x.type));
        r.ok("preset load " + dv + " \"" + x.name + "\"");
        ++n;
    }
    std::printf("    %d shipped presets loaded\n", n);
    assert(n >= 140);
    // P-PRESET-2 (user request 2026-12-03): Pulsar's are filed by what they are — at least twenty in each
    std::map<std::string, int> filed;
    for (const auto &x : r.svc.model().presets)
        if (x.type == "pulsar" && x.name != "Init") ++filed[x.category];
    for (const char *c : {"Bass", "Lead", "Pad", "Pluck", "Keys", "Chords", "FX", "Bell", "Dubstep"}) // (Bell, Dubstep: the wavetable presets, 2026-12-08)
    {
        if (filed[c] < 20) std::printf("    %s: %d\n", c, filed[c]);
        assert(filed[c] >= 20);
    }
    assert(filed.size() == 9);
    pass("the shipped presets (R-PRESET-1): every one loads onto a device of its type; Pulsar's in nine feature folders, twenty or more each");
}

static void test_templates_start_songs()
{
    // R-PRESET-2: the open song kept as a template (the machine's: no edit) — its files made absolute, its markers and tempo
    // with it; a song started from it takes its own name and id and the template's tempo unless told; the factory's
    // shipped ones start songs; the user's of a name first; listed, deleted (a factory's refused); refusals
    const fs::path shipped = fs::path(__FILE__).parent_path().parent_path().parent_path() / "templates";
    fs::remove_all(scratch() + "/templates");
    fs::create_directories(scratch() + "/templates/factory");
    fs::copy(shipped, scratch() + "/templates/factory", fs::copy_options::recursive);
    fs::remove_all(scratch() + "/tplA");
    fs::create_directories(scratch() + "/tplA");
    const std::string kick = scratch() + "/tplA/kick.wav";
    Run r;
    r.fake.written[kick] = {std::vector<float>(4800, 0.25f), std::vector<float>(4800, 0.25f)};
    r.ok("project new " + scratch() + "/tplA/a.slp --bpm 99");
    r.ok("clip add --src " + kick + " --at 0");
    r.ok("marker add Verse --at 4");
    r.ok("tempo add --at 8 --bpm 140");
    assert(contains(r.text(), "src=kick.wav"));                      // the song keeps it relative to itself
    const int depth = r.svc.model().undoDepth;
    assert(r.ok("template save Mine") == "saved template \"Mine\"\n" && r.svc.model().undoDepth == depth);
    std::string kept;
    {
        std::ifstream f(scratch() + "/templates/user/Mine.slp");
        std::stringstream ss;
        ss << f.rdbuf();
        kept = ss.str();
    }
    assert(contains(kept, "src=\"" + kick + "\"") || contains(kept, "src=" + kick));
    assert(contains(kept, "#amarker") && contains(kept, "#atempo") && contains(kept, "bpm        = 99.0"));
    auto has = [&](const std::string &name, bool factory) {
        for (const auto &x : r.svc.model().templates)
            if (x.name == name && x.factory == factory) return true;
        return false;
    };
    assert(has("Mine", false) && has("Beat", true) && has("Piano Ballad", true));
    // a song from it: its own name and id, the template's tempo, the sample named wherever it is
    const std::string b = freshSong("from-mine");
    r.ok("project new " + b + " --template Mine");
    assert(r.svc.model().projectName == "from-mine" && r.svc.model().bpm == 99.0 && r.svc.model().markers.size() == 1 && r.svc.model().tempos.size() == 1);
    assert(r.svc.model().clips.size() == 1 && r.svc.model().clips[0].src == kick && contains(r.text(), "id         = prj_from_mine"));
    const std::string c = freshSong("from-mine-fast");
    r.ok("project new " + c + " --template Mine --bpm 120");
    assert(r.svc.model().bpm == 120.0);
    // the factory's: a beat's strips and its tempo
    const std::string d = freshSong("from-beat");
    r.ok("project new " + d + " --template Beat");
    std::set<std::string> names;
    for (const auto &st : r.svc.model().strips) names.insert(st.name);
    assert(names.count("Drums") && names.count("Bass") && names.count("Pad") && r.svc.model().bpm == 124.0);
    // the user's of a name first; listed; deleted, a factory's refused
    r.ok("set project.bpm=100");
    r.ok("template save Beat");
    assert(has("Beat", false) && !has("Beat", true));
    r.ok("project new " + freshSong("from-my-beat") + " --template Beat");
    assert(r.svc.model().bpm == 100.0);                              // the user's, not the factory's 124
    assert(contains(r.ok("template list"), "Beat\n") && contains(r.ok("template list"), "Piano Ballad  (factory)\n"));
    r.ok("template delete Beat");
    assert(has("Beat", true) && !has("Beat", false));
    assert(contains(r.no("template delete Beat"), "is a factory template"));
    // refusals
    assert(contains(r.no("project new " + freshSong("nope") + " --template Nope"), "no template `Nope` — there are:"));
    assert(contains(r.no("template save Mine"), "--replace"));
    assert(contains(r.no("template save a/b"), "no slash"));
    pass("templates (R-PRESET-2): the open song kept (no edit) — its files absolute, markers and tempo with it; a song from it named and id'd its own, the template's tempo unless told, its sample named absolutely; the factory's start songs; the user's of a name first; listed, deleted, a factory's refused; refusals");
}

static void test_the_sample_library_tags_and_finds()
{
    // R-PRESET-3: tags and favourites kept in the machine's library (on Home, no song: not an edit), in lower case; a
    // search by name through the sample folders and their sub-folders, by tag, and the library's own files wherever
    // they are; the favourites; untagged and unfavoured; refusals
    fs::remove(scratch() + "/library");
    Run r;
    const std::string kick = scratch() + "/kick.wav", far = "/elsewhere/Drums/snare 2.wav";
    r.ok("folder add " + scratch());
    assert(r.ok("sample tag " + kick + " Punchy") == kick + "\tpunchy\n");
    r.ok("sample tag " + kick + " drums");
    r.ok("sample tag \"" + far + "\" drums");
    r.ok("sample favourite \"" + far + "\"");
    std::string kept;
    {
        std::ifstream f(scratch() + "/library");
        std::stringstream ss;
        ss << f.rdbuf();
        kept = ss.str();
    }
    assert(contains(kept, kick + "\tdrums,punchy\n") && contains(kept, far + "\tdrums,favourite\n"));
    const auto &lib = r.svc.model().library;
    assert(lib.size() == 2 && lib[0].path == far && lib[0].favourite && lib[0].tags == std::vector<std::string>{"drums"} && lib[1].tags.size() == 2);
    // by name through the folders (the fake folder holds kick.wav and Loops/ at every level): the first found is the top's
    std::string out = r.ok("browse --search KIC");
    assert(contains(out, "audio\t" + kick + "\n") && !contains(out, "notes.txt") && r.svc.model().browser.search == "KIC");
    // by tag: the library's own, wherever it is
    out = r.ok("browse --search dru");
    assert(contains(out, far) && contains(out, kick));
    out = r.ok("browse --search pun");
    assert(contains(out, kick) && !contains(out, far));
    // the favourites
    out = r.ok("browse --favourites");
    assert(out == "audio\t" + far + "\n" && r.svc.model().browser.search == "favourites" && r.svc.model().browser.entries.size() == 1);
    // untagged, unfavoured: gone from the library when nothing is left
    r.ok("sample untag " + kick + " punchy");
    r.ok("sample untag " + kick + " drums");
    r.ok("sample favourite \"" + far + "\" off");
    assert(r.svc.model().library.size() == 1 && !r.svc.model().library[0].favourite);
    bool said = false;
    for (const auto &e : r.events) said |= contains(e, "library.changed") && contains(e, far);
    assert(said);
    // a plain folder listing clears the search
    r.ok("browse " + scratch());
    assert(r.svc.model().browser.search.empty());
    // refusals
    assert(contains(r.no("sample tag " + kick + " \"two words\""), "letters, digits or dashes"));
    assert(contains(r.no("sample favourite " + kick + " maybe"), "on|off"));
    assert(contains(r.no("browse"), "--search"));
    assert(contains(r.no("browse --search x --favourites"), "not both"));
    pass("the sample library (R-PRESET-3): tags and favourites kept in lower case on Home (not an edit), said; search by name through the folders, by tag, the library's own wherever they are; the favourites; untagged and unfavoured; a folder listing clears the search; refusals");
}

static void test_plugins_are_scanned_and_listed()
{
    // R-VST-6: `plugins scan` — what the host found, each a line, and each bundle it could not read; the list the machine's
    // (kept, read back by the next service, on Home: not an edit); `plugins list`; said
    fs::remove(scratch() + "/plugins");
    {
        Run r;
        const std::string out = r.ok("plugins scan");
        assert(contains(out, "0123456789ABCDEF0123456789ABCDEF\tinstrument\tSweet Pad (Acme)\n") && contains(out, "\teffect\tAir Verb (Acme)\n"));
        assert(contains(out, "problem: Broken.vst3: the plugin crashed while being read (Aborted)\n"));
        assert(r.svc.model().plugins.size() == 2 && r.svc.model().plugins[0].name == "Air Verb" && r.svc.model().plugins[1].kind == "instrument");
        bool said = false;
        for (const auto &e : r.events) said |= contains(e, "plugins.changed") && contains(e, "count=2") && contains(e, "problems=1");
        assert(said);
    }
    Run again; // the machine's list, read back
    assert(again.svc.model().plugins.size() == 2 && again.svc.model().plugins[1].path == "/vst3/Sweet.vst3");
    assert(contains(again.ok("plugins list"), "Sweet Pad (Acme)"));
    pass("plugins (R-VST-6): a scan's finds and its problems said, the list the machine's — kept and read back; `plugins list`");
}

static void test_plugin_folders_are_the_users_to_edit()
{
    // R-VST-12: the folders a scan looks in — the host's until edited; one added, one removed, each ONE line, kept with
    // the machine's settings (read back by the next service, the list even when empty); the scan told exactly those;
    // the refusals; the model says them and the last scan's problems
    const std::string settings = scratch() + "/pf-settings.txt", recents = scratch() + "/pf-recents";
    fs::remove(settings);
    {
        Run r(settings, recents);
        assert(r.ok("plugins folders") == "/home/me/.vst3\n/usr/lib/vst3\n");
        assert(r.svc.model().settings.pluginFoldersDefault && r.svc.model().settings.pluginFolders.size() == 2);
        r.ok("plugins scan");
        assert(r.fake.plugins->scannedFolders == (std::vector<std::string>{"/home/me/.vst3", "/usr/lib/vst3"}));
        assert(r.svc.model().pluginProblems.size() == 1 && contains(r.svc.model().pluginProblems[0], "Broken.vst3"));
        r.ok("plugins folder add \"/opt/My Plugins\"");
        r.ok("plugins folder remove /usr/lib/vst3");
        assert(contains(r.no("plugins folder add /home/me/.vst3"), "already a plugin folder"));
        assert(contains(r.no("plugins folder remove /usr/lib/vst3"), "not a plugin folder"));
        assert(contains(r.no("plugins folder add /nowhere/x"), "cannot list /nowhere/x"));
        assert(!r.svc.model().settings.pluginFoldersDefault);
        assert(r.svc.model().settings.pluginFolders == (std::vector<std::string>{"/home/me/.vst3", "/opt/My Plugins"}));
        bool said = false;
        for (const auto &e : r.events) said |= contains(e, "settings.changed") && contains(e, "what=pluginFolders");
        assert(said);
        r.ok("plugins scan");
        assert(r.fake.plugins->scannedFolders == (std::vector<std::string>{"/home/me/.vst3", "/opt/My Plugins"}));
    }
    {
        Run again(settings, recents); // kept
        assert(again.ok("plugins folders") == "/home/me/.vst3\n/opt/My Plugins\n");
        again.ok("plugins folder remove /home/me/.vst3");
        again.ok("plugins folder remove \"/opt/My Plugins\"");
    }
    Run empty(settings, recents); // an emptied list stays empty — never the defaults back
    assert(empty.ok("plugins folders").empty() && !empty.svc.model().settings.pluginFoldersDefault);
    pass("plugin folders (R-VST-12): the host's until edited; add and remove each one line, kept (even empty); the scan looks there");
}

static void test_a_plugin_plays_in_a_song()
{
    // R-VST-6: another maker's plugin in a song — an instrument strip made of one (and the refusals around it), its
    // parameters p<id> set, read, bound; a render on its own instance; an effect plugin replacing its input, its latency
    // compensated; one that crashes taken offline (said once, in the model, an instrument silent, an effect dry) and
    // reloaded; its state saved with the song and given back; a bundle that is not there offline, the song still open
    Run r;
    const std::string dir = scratch();
    PluginWorld &w = *r.fake.plugins;
    r.ok("plugins scan");
    const std::string song = freshSong("plugin");
    r.ok("project new " + song + " --bpm 120");
    assert(contains(r.no("clip add --plugin \"Sweet Pda\" --at 0"), "did you mean: Sweet Pad"));
    assert(contains(r.no("device add ch_1 --plugin \"Sweet Pad\""), "is an instrument — make it an instrument strip"));
    assert(contains(r.no("strip add --kind instrument --plugin \"Air Verb\""), "is an effect — put it in a rack"));
    assert(contains(r.no("device add ch_1 --plugin \"Air Verb\" --type reverb"), "not both"));
    assert(contains(r.no("strip add --kind bus --plugin \"Sweet Pad\""), "--plugin is for --kind instrument"));
    assert(w.started == 0);
    const std::string made = r.ok("clip add --plugin \"sweet pad\" --at 0 --length 4"); // by name, any case
    assert(contains(made, "made: strip=ch_2 device=dv_1 pattern=pt_1"));
    r.ok("notes add pt_1 \"A4@0:2\"");
    const StripModel *s = r.strip("ch_2");
    assert(s && s->name == "Sweet Pad" && s->devices.size() == 1);
    {
        const DeviceModel &d = s->devices[0];
        assert(d.type == "vst3" && d.plugin == "0123456789ABCDEF0123456789ABCDEF" && d.label == "Sweet Pad" && d.instrument && !d.offline && d.why.empty());
        assert(d.params.size() == 2 && d.params[0].name == "p1" && d.params[0].label == "Level" && d.params[0].value == 0.5 && d.params[0].max == 1.0);
    }
    assert(contains(r.text(), "#aeffect id=dv_1 type=vst3 plugin=0123456789ABCDEF0123456789ABCDEF name=\"Sweet Pad\" kind=instrument bundle=/vst3/Sweet.vst3"));
    assert(w.started == 1); // the live one, made when the model first asked
    auto render = [&](const std::string &name) {
        const std::string out = dir + "/" + name + ".wav";
        r.ok("render --out " + out + " --to 4 --bits 32f");
        return r.fake.written[out][0];
    };
    auto rms = [](const std::vector<float> &x, size_t a, size_t b) {
        double sum = 0;
        for (size_t i = a; i < b && i < x.size(); ++i) sum += (double)x[i] * x[i];
        return std::sqrt(sum / (double)(b - a));
    };
    const auto half = render("pl-half");
    assert(w.started == 2); // a render plays its own
    const double a = rms(half, 0, 48000);
    assert(std::fabs(a - 0.2 / std::sqrt(2.0)) < 0.002 && rms(half, 50000, 96000) < 1e-6); // 0.4 × 0.5, the note's two beats
    r.ok("set dv_1.p1=0.25");
    assert(r.ok("get dv_1.p1") == "0.25\n" && r.ok("get dv_1.p2") == "0.25\n"); // set, and the plugin's default
    assert(contains(r.no("set dv_1.p1=1.5"), "dv_1.p1 must be between 0.0 and 1.0"));
    assert(contains(r.no("set dv_1.p9=0.5"), "p1"));
    assert(std::fabs(rms(render("pl-quarter"), 0, 48000) / a - 0.5) < 0.01);
    // D-33: a render's instance is given the song's values before it plays — in a block it answers. One that never
    // answers a block of no frames (Serum through yabridge) went offline there, and every render with a value set was silent
    w.noEmptyBlock = true;
    assert(std::fabs(rms(render("pl-quarter-bridged"), 0, 48000) / a - 0.5) < 0.01);
    w.noEmptyBlock = false;
    r.ok("set dv_1.p1=\"=0\"");                                     // a formula drives it (R-AUTO-1): by name, at build
    assert(rms(render("pl-bound"), 0, 48000) == 0.0);
    r.ok("bind clear dv_1.p1");
    // an effect plugin replaces its input — at Gain 0.5 unity — and its latency is compensated: the same render
    w.latency = 64;
    r.ok("device add ch_2 --plugin \"Air Verb\"");                  // dv_2
    assert(r.strip("ch_2")->devices.size() == 2 && !r.strip("ch_2")->devices[1].instrument);
    const auto plain = render("pl-plain");
    bool same = plain.size() == half.size();
    for (size_t i = 0; same && i < plain.size(); ++i) same = std::fabs(plain[i] * 2 - half[i]) < 1e-6f; // Level 0.25 now: half
    assert(same);
    r.ok("set dv_2.p7=1");                                             // × 2
    assert(std::fabs(rms(render("pl-loud"), 0, 48000) / rms(plain, 0, 48000) - 2.0) < 0.01);
    // crashed in a render: its file says so — the effect passes dry, the instrument is silent
    w.crash = "FEDCBA9876543210FEDCBA9876543210";
    r.events.clear();
    const auto dry = render("pl-dry");
    float apart = dry.size() == plain.size() ? 0.0f : 1.0f;
    for (size_t i = 0; i < dry.size() && i < plain.size(); ++i) apart = std::max(apart, std::fabs(dry[i] - plain[i]));
    assert(apart < 1e-6f); // sample for sample: from its first block, and its latency kept (the engine compensated it)
    bool said = false;
    for (const auto &e : r.events) said |= contains(e, "render: dv_2 (Air Verb) was offline — it crashed (test); its input passes dry");
    assert(said);
    // … and live: playing, it goes offline — said once, the model shows why; `device reload` starts it again
    r.ok("transport play --from 0");
    waitFrames(r, 9600);
    r.ok("wait 0.05");
    r.ok("transport stop");
    int told = 0;
    for (const auto &e : r.events) told += contains(e, "plugin.offline") && contains(e, "device=dv_2") && contains(e, "it crashed (test)");
    assert(told == 1 && !w.liveOnMain); // only the audio thread plays a live instance: an engine is never warmed through one
    assert(r.strip("ch_2")->devices[1].offline && r.strip("ch_2")->devices[1].why == "it crashed (test)");
    assert(contains(r.ok("audit"), "offline: dv_2 (Air Verb) — it crashed (test) (device reload dv_2)"));
    assert(contains(r.no("device reload dv_9"), "no device"));
    w.crash.clear();
    const bool dirty = r.svc.model().dirty;
    assert(r.ok("device reload dv_2") == "playing\n" && !r.strip("ch_2")->devices[1].offline);
    assert(r.svc.model().dirty == dirty); // not an edit
    assert(contains(r.no("device reload ch_2"), "no device") && contains(r.no("preset save dv_2 Mine"), "its presets are its own"));
    // its state is the song's when it is saved — and given back when it is opened
    r.ok("project save");
    const std::string text = r.text();
    assert(contains(text, "p1=0.25 state=1:0.25,2:0.25,\n") && contains(text, "p7=1.0 state=7:1.0,\n")); // the reloaded one too
    w.statesSet.clear();
    r.ok("project close");
    r.ok("project open " + song);
    assert(r.strip("ch_2")->devices[0].params[0].value == 0.25);
    assert(std::find(w.statesSet.begin(), w.statesSet.end(), "1:0.25,2:0.25,") != w.statesSet.end());
    // a bundle that is not on this machine: the song opens, the device offline, said
    r.ok("project close");
    {
        std::string t = text;
        t.replace(t.find("/vst3/Air.vst3"), 14, "/vst3/Gone.vst3");
        std::ofstream(song, std::ios::binary) << t;
    }
    r.events.clear();
    r.ok("project open " + song);
    const DeviceModel &gone = r.strip("ch_2")->devices[1];
    assert(gone.offline && contains(gone.why, "Gone.vst3 is not a module directory") && gone.label == "Air Verb");
    told = 0;
    for (const auto &e : r.events) told += contains(e, "plugin.offline") && contains(e, "device=dv_2");
    assert(told == 1 && std::fabs(rms(render("pl-gone"), 0, 48000) / a - 0.5) < 0.01); // dry: what the instrument plays
    pass("a plugin in a song (R-VST-6): an instrument strip of one, refused where it does not belong; p<id> set, read, bound; a render's own instance; an effect replaces its input, its latency compensated; crashed — dry or silent, said once, in the model and the audit, reloaded; its state saved and given back; a missing bundle offline, the song open");
}

static void test_a_plugins_own_editor()
{
    // R-VST-6 (N26): `device editor` opens a plugin's own editor (titled by the plugin and its strip; not an edit) and
    // closes it; what it turns becomes `set <dv>.p<id>` — consecutive ones one undo step — landing once no command runs,
    // and never sent back to the plugin; a preset of its own moves the values the song sets; its window's own close is
    // said; refusals — no such device, a registry device, offline, no display
    Run r;
    PluginWorld &w = *r.fake.plugins;
    r.ok("plugins scan");
    r.ok("project new " + freshSong("editor") + " --bpm 120");
    r.ok("clip add --plugin \"Sweet Pad\" --at 0 --length 4");         // ch_2, dv_1
    r.ok("notes add pt_1 \"A4@0:4\"");
    r.ok("device add ch_2 --plugin \"Air Verb\"");                    // dv_2
    r.ok("project save");
    auto storedOf = [&](const std::string &dv) {
        for (const auto &rk : r.svc.project()->racks)
            for (const auto &d : rk.devices)
                if (d.id == dv) return d.params;
        return Fields();
    };
    const bool dirty = r.svc.model().dirty;
    r.events.clear();
    assert(r.ok("device editor dv_2") == "open\n");
    assert(w.editorTitle == "Air Verb — Sweet Pad" && r.strip("ch_2")->devices[1].editor && !r.strip("ch_2")->devices[0].editor);
    assert(r.svc.model().dirty == dirty); // not an edit
    bool said = false;
    for (const auto &e : r.events) said |= contains(e, "plugin.editor device=dv_2 open=1");
    assert(said);
    // turned in its editor, while playing: the song takes the last value once the running command (a wait) ends —
    // one step for the whole drag — and the plugin is not sent it back
    r.fake.capture->frames = 0; // counted from this play (D-19)
    r.ok("transport play --from 0");
    waitFrames(r, 4800);
    w.received.clear();
    w.say = {PluginEvent{PluginEvent::Perform, 7, 0.6, {}}, PluginEvent{PluginEvent::Perform, 7, 0.7, {}}};
    r.ok("wait 0.03");                                                   // gathered inside the wait …
    assert(storedOf("dv_2").empty());                                     // … not yet landed
    assert(r.ok("get dv_2.p7") == "0.7\n");                             // landed first, before the next command
    w.say = {PluginEvent{PluginEvent::Perform, 7, 0.75, {}}};
    r.svc.pump();                                                         // the window's timer: no command running —
    assert(storedOf("dv_2").size() == 1 && storedOf("dv_2")[0].second == "0.75"); // landed at once
    assert(r.ok("get dv_2.p7") == "0.75\n");
    r.ok("wait 0.05");
    r.ok("transport stop");
    bool echoed = false;
    for (const auto &x : w.received) echoed |= x.first == 7;
    assert(!echoed);
    r.ok("undo");                                                         // the drag was ONE step
    assert(storedOf("dv_2").empty());
    r.ok("redo");
    // a preset of its own: the values the song sets follow, the others stay its state's
    w.say = {PluginEvent{PluginEvent::Values, 0, 0.0, {{7, 0.25}}}};
    r.ok("wait 0.02");
    assert(r.ok("get dv_2.p7") == "0.25\n");
    // its window's own close: said, the model shows it
    r.events.clear();
    w.say = {PluginEvent{PluginEvent::EditorClosed, 0, 0.0, {}}};
    r.ok("wait 0.02");
    assert(!r.strip("ch_2")->devices[1].editor);
    said = false;
    for (const auto &e : r.events) said |= contains(e, "plugin.editor device=dv_2 open=0");
    assert(said);
    assert(r.ok("device editor dv_1") == "open\n" && r.ok("device editor dv_1 --close") == "closed\n" && !r.strip("ch_2")->devices[0].editor);
    // refusals
    assert(contains(r.no("device editor dv_9"), "no device"));
    w.noDisplay = true;
    assert(contains(r.no("device editor dv_1"), "there is no display to open it on"));
    w.noDisplay = false;
    w.crash = "0123456789ABCDEF0123456789ABCDEF";
    r.fake.capture->frames = 0; // counted from this play: the plugin has run a block, so crashed (D-19)
    r.ok("transport play --from 0");
    waitFrames(r, 4800);
    r.ok("transport stop");
    assert(contains(r.no("device editor dv_1"), "dv_1 is offline: it crashed (test) — `device reload dv_1` first"));
    w.crash.clear();
    pass("a plugin's own editor (R-VST-6, N26): opened titled by plugin and strip, not an edit, said; what it turns lands as set p<id> once no command runs — a drag one step, never echoed; its own preset moves the set values; its window's close said; refused for no device, offline, no display");
}

static void test_midi_learn_and_the_transport_keys()
{
    // R-CTRL-1: a MIDI control bound to a number (`map add`; the machine's, not an edit) moves it over its travel — a gain
    // by the fader law, a device's parameter by its taper — the last of a sweep landing, the sweep one undo step; on its
    // channel only when it names one; `map learn` binds the next control moved (its value not taken), --cancel; `map
    // remove`; MIDI Machine Control plays and stops; refusals; a mapping the song lacks inert, said by audit; kept
    const std::string settings = scratch() + "/map-settings.txt";
    fs::remove(settings);
    {
        Run r(settings, std::string());
        r.ok("project new " + freshSong("learn") + " --bpm 120");
        r.ok("clip add --instrument pulsar --at 0 --length 4");               // ch_2, dv_1
        r.ok("project save");
        assert(r.ok("map add 74 ch_2.gain") == "74\tch_2.gain\n");
        assert(!r.svc.model().dirty);                                         // the machine's, not an edit
        {
            std::ifstream f(settings);
            std::stringstream ss;
            ss << f.rdbuf();
            assert(contains(ss.str(), "map.74 = ch_2.gain\n"));
        }
        assert(r.svc.model().settings.mappings.size() == 1 && r.svc.model().settings.mappings[0].cc == "74" && !r.svc.model().settings.mappings[0].inert);
        // moved: the fader law, the top +6 dB; a sweep — its last value lands, ONE undo step
        r.fake.key(0xB0, 74, 127);
        r.ok("wait 0.02");
        assert(r.ok("get ch_2.gain") == "6.0\n");
        for (int v : {100, 64, 32})
        {
            r.fake.key(0xB0, 74, (uint8_t)v);
            r.ok("wait 0.02");
        }
        assert(std::fabs(std::stod(r.ok("get ch_2.gain")) - faderDb(32 / 127.0)) < 1e-9);
        r.ok("undo");
        assert(r.ok("get ch_2.gain") == "0.0\n");
        // on its channel only, when it names one
        r.ok("map add 2/10 ch_2.pan");
        r.fake.key(0xB0, 10, 127);                                             // channel 1: not this one
        r.ok("wait 0.02");
        assert(r.ok("get ch_2.pan") == "0.0\n");
        r.fake.key(0xB1, 10, 0);
        r.ok("wait 0.02");
        assert(r.ok("get ch_2.pan") == "-1.0\n");
        // a device's parameter by its taper — as its knob turns
        r.ok("map add 21 dv_1.filter.cutoff");
        const arstro::DeviceType *t = arstro::DeviceRegistry::find("pulsar");
        const arstro::ParamSpec &cut = t->params[(size_t)t->paramIndex("filter.cutoff")];
        r.fake.key(0xB0, 21, 64);
        r.ok("wait 0.02");
        assert(std::fabs(std::stod(r.ok("get dv_1.filter.cutoff")) - arstro::valueFromNormalized(cut, 64 / 127.0)) < 1e-6);
        r.fake.key(0xB0, 21, 127);
        r.ok("wait 0.02");
        assert(std::fabs(std::stod(r.ok("get dv_1.filter.cutoff")) - cut.max) < 1e-9);
        // learned: the next control moved, on its channel; its value not taken
        assert(contains(r.ok("map learn dv_1.filter.res"), "move a MIDI control for dv_1.filter.res"));
        assert(r.svc.model().mapLearning == "dv_1.filter.res");
        const std::string res0 = r.ok("get dv_1.filter.res");
        r.events.clear();
        r.fake.key(0xB2, 30, 99);
        r.ok("wait 0.02");
        assert(r.svc.model().mapLearning.empty() && contains(r.ok("map list"), "3/30\tdv_1.filter.res\n"));
        bool said = false;
        for (const auto &e : r.events) said |= contains(e, "map.learned cc=3/30 address=dv_1.filter.res");
        assert(said && r.ok("get dv_1.filter.res") == res0);
        r.fake.key(0xB2, 30, 127);
        r.ok("wait 0.02");
        assert(r.ok("get dv_1.filter.res") != res0);
        r.ok("map learn ch_2.pan");
        assert(r.ok("map learn --cancel") == "not waiting\n" && r.svc.model().mapLearning.empty());
        r.ok("map remove 2/10");
        r.fake.key(0xB1, 10, 127);
        r.ok("wait 0.02");
        assert(r.ok("get ch_2.pan") == "-1.0\n");
        // MIDI Machine Control: play, stop
        r.fake.key(0xF0, 0x02, 0x7F);
        r.ok("wait 0.02");
        r.ok("wait 0.05");                                                     // landed first thing in this one
        assert(r.svc.model().transport.playing);
        r.fake.key(0xF0, 0x01, 0x7F);
        r.ok("wait 0.02");
        r.ok("wait 0.02");
        assert(!r.svc.model().transport.playing);
        // refusals
        assert(contains(r.no("map add 128 ch_2.gain"), "is not a MIDI control"));
        assert(contains(r.no("map add 17/1 ch_2.gain"), "is not a MIDI control"));
        r.no("map add 5 ch_2.name");
        r.no("map add 5 ch_9.gain");
        assert(contains(r.no("map remove 99"), "no mapping for 99"));
        assert(contains(r.no("map learn"), "map learn <address>"));
        // another song: what it lacks is inert, and said
        r.ok("project new " + freshSong("learn2") + " --bpm 120");
        bool inert = false;
        for (const auto &m : r.svc.model().settings.mappings) inert |= m.cc == "74" && m.inert;
        assert(inert && contains(r.ok("audit"), "inert mapping: MIDI control 74 moves ch_2.gain, which this song does not have"));
    }
    Run again(settings, std::string());                                      // the machine's: read back
    assert(again.svc.model().settings.mappings.size() == 3);
    pass("MIDI learn (R-CTRL-1): a control moves its number — the fader law, a parameter's taper — the sweep's last landing, one undo step; on its channel when named; learned (its value not taken), cancelled, removed; MMC plays and stops; refusals; inert in a song without it, said; the machine's, kept");
}

static void test_the_surface_codecs()
{
    // R-CTRL-2: Mackie Control and HUI as tables — messages in, events out; a state in, the bytes that show it out (only
    // what changed; a touched fader left alone); HUI's ping
    auto ev = [](SurfaceCodec &c, uint8_t a, uint8_t b, uint8_t d) {
        SurfaceEvent e;
        return c.decode(MidiEvent{a, b, d}, e) ? e : SurfaceEvent{};
    };
    auto has = [](const std::vector<uint8_t> &v, std::vector<uint8_t> n) { return std::search(v.begin(), v.end(), n.begin(), n.end()) != v.end(); };
    auto mcu = makeSurfaceCodec("mcu");
    assert(mcu && !makeSurfaceCodec("xyz"));
    SurfaceEvent e = ev(*mcu, 0xE2, 0x7F, 0x7F);
    assert(e.kind == SurfaceEvent::Fader && e.strip == 2 && e.value == 1.0);
    e = ev(*mcu, 0xE8, 0x00, 0x40);
    assert(e.kind == SurfaceEvent::Master && std::fabs(e.value - 8192.0 / 16383.0) < 1e-12);
    e = ev(*mcu, 0xB0, 0x13, 0x05);
    assert(e.kind == SurfaceEvent::Pot && e.strip == 3 && e.value == 5.0);
    assert(ev(*mcu, 0xB0, 0x13, 0x43).value == -3.0);
    assert(ev(*mcu, 0x90, 0x10, 0x7F).kind == SurfaceEvent::Mute && ev(*mcu, 0x90, 0x09, 0x7F).kind == SurfaceEvent::Solo && ev(*mcu, 0x90, 0x09, 0x7F).strip == 1);
    assert(ev(*mcu, 0x90, 0x02, 0x7F).kind == SurfaceEvent::Arm && ev(*mcu, 0x90, 0x1A, 0x7F).kind == SurfaceEvent::Select);
    assert(ev(*mcu, 0x90, 0x10, 0x00).kind == SurfaceEvent::None); // let go: nothing
    assert(ev(*mcu, 0x90, 0x5E, 0x7F).kind == SurfaceEvent::Play && ev(*mcu, 0x90, 0x5D, 0x7F).kind == SurfaceEvent::Stop && ev(*mcu, 0x90, 0x5F, 0x7F).kind == SurfaceEvent::Record);
    assert(ev(*mcu, 0x90, 0x5B, 0x7F).kind == SurfaceEvent::Rewind && ev(*mcu, 0x90, 0x5C, 0x7F).kind == SurfaceEvent::Forward);
    assert(ev(*mcu, 0x90, 0x2F, 0x7F).kind == SurfaceEvent::BankRight && ev(*mcu, 0x90, 0x30, 0x7F).kind == SurfaceEvent::ChannelLeft);
    assert(ev(*mcu, 0x90, 0x68, 0x7F).kind == SurfaceEvent::Touch && ev(*mcu, 0x90, 0x68, 0x00).kind == SurfaceEvent::Release && ev(*mcu, 0x90, 0x70, 0x7F).strip == 8);
    SurfaceState was, now;
    now.strips[0] = SurfaceStrip{true, 0.5, 0.0, true, false, false, "Kick drum"};
    now.master = 1.0;
    std::array<bool, kSurfaceStrips + 1> none{};
    std::vector<uint8_t> out;
    mcu->encode(was, now, true, none, out);
    assert(has(out, {0xE0, 0x00, 0x40}) && has(out, {0x90, 0x10, 0x7F}) && has(out, {0xB0, 0x30, 0x16}) && has(out, {0xE8, 0x7F, 0x7F}));
    assert(has(out, {0xE1, 0x00, 0x00}) && has(out, {0xB0, 0x31, 0x00}));                           // an empty slot: down, dark
    assert(has(out, {0xF0, 0x00, 0x00, 0x66, 0x14, 0x12, 0x00, 'K', 'i', 'c', 'k', ' ', 'd', ' '}));  // six characters and a gap
    out.clear();
    mcu->encode(now, now, false, none, out);
    assert(out.empty()); // nothing changed: nothing sent
    SurfaceState lit = now;
    lit.strips[0].mute = false;
    mcu->encode(now, lit, false, none, out);
    assert((out == std::vector<uint8_t>{0x90, 0x10, 0x00}));
    out.clear();
    lit.strips[0].fader = 0.75;
    auto touched = none;
    touched[0] = true;
    mcu->encode(now, lit, false, touched, out);
    assert(!has(out, {0xE0}));                                                                      // the hand's
    // HUI
    auto hui = makeSurfaceCodec("hui");
    SurfaceEvent h;
    assert(!hui->decode(MidiEvent{0xB0, 0x00, 0x40}, h));                                          // the high half waits for the low
    e = ev(*hui, 0xB0, 0x20, 0x00);
    assert(e.kind == SurfaceEvent::Fader && e.strip == 0 && std::fabs(e.value - 8192.0 / 16383.0) < 1e-12);
    ev(*hui, 0xB0, 0x0F, 0x02);
    assert(ev(*hui, 0xB0, 0x2F, 0x42).kind == SurfaceEvent::Mute);
    ev(*hui, 0xB0, 0x0F, 0x02);
    assert(ev(*hui, 0xB0, 0x2F, 0x40).kind == SurfaceEvent::Touch && ev(*hui, 0xB0, 0x2F, 0x00).kind == SurfaceEvent::Release);
    ev(*hui, 0xB0, 0x0F, 0x0E);
    assert(ev(*hui, 0xB0, 0x2F, 0x44).kind == SurfaceEvent::Play);
    ev(*hui, 0xB0, 0x0F, 0x0A);
    assert(ev(*hui, 0xB0, 0x2F, 0x43).kind == SurfaceEvent::BankRight);
    assert(ev(*hui, 0xB0, 0x41, 0x42).value == 2.0 && ev(*hui, 0xB0, 0x41, 0x02).value == -2.0 && ev(*hui, 0x90, 0x00, 0x7F).kind == SurfaceEvent::Ping);
    out.clear();
    hui->encode(was, now, true, none, out);
    assert(has(out, {0xB0, 0x00, 0x40, 0xB0, 0x20, 0x00}) && has(out, {0xB0, 0x0C, 0x00, 0xB0, 0x2C, 0x42}));
    assert(has(out, {0xF0, 0x00, 0x00, 0x66, 0x05, 0x00, 0x10, 0x00, 'K', 'i', 'c', 'k', 0xF7}));
    out.clear();
    hui->keepAlive(out);
    assert((out == std::vector<uint8_t>{0x90, 0x00, 0x00}));
    assert(ringPosition(-1.0) == 1 && ringPosition(0.0) == 6 && ringPosition(1.0) == 11);
    pass("surface codecs (R-CTRL-2): Mackie Control and HUI decoded — faders 14-bit, pots relative, buttons pressed, touch, transport, bank — and encoded as a diff: faders, lights, rings, names; nothing when nothing changed; a touched fader left alone; HUI's ping");
}

static void test_a_control_surface()
{
    // R-CTRL-2: a surface on its own port (the keyboard deaf to it): it connects and shows everything; its fader moves a
    // gain by the fader law, its pot a pan, its buttons mute and the transport; the song's changes move it back —
    // not a fader a hand is on, until let go; another bank; none disconnects; HUI pings; refusals
    Run r;
    r.fake.withSurface = true;
    r.ok("project new " + freshSong("surface") + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 4");
    r.ok("clip add --src kick.wav --at 0");
    const auto &strips = r.svc.model().strips;
    const std::string a = strips[0].id, b = strips[1].id;
    r.events.clear();
    r.ok("settings set surface=mcu surfacePort=X-Touch");
    r.ok("wait 0.02");
    assert(r.svc.model().surface.connected && r.svc.model().settings.surface == "mcu" && r.svc.model().surface.why.empty());
    bool said = false;
    for (const auto &e : r.events) said |= contains(e, "surface.changed protocol=mcu connected=1 bank=0");
    assert(said);
    auto &out = *r.fake.surfaceOut;
    auto has = [&](std::vector<uint8_t> n) { return std::search(out.begin(), out.end(), n.begin(), n.end()) != out.end(); };
    assert(has({0xF0, 0x00, 0x00, 0x66, 0x14, 0x12, 0x00}));                                      // it shows everything
    out.clear();
    r.ok("wait 0.03");
    assert(out.empty());                                                                           // … and then only what changes
    // the keyboard is deaf to the surface's port
    r.ok("strip arm " + a);
    assert(contains(r.ok("midi devices"), "Keys  (listening)") && !contains(r.ok("midi devices"), "X-Touch  (listening)"));
    r.ok("strip arm none");
    // its fader: the fader law (the top is +6 dB); its pot: a pan; its mute — and they show at once (every command ends
    // with a pump)
    out.clear();
    r.fake.surfaceKey(0xE0, 0x7F, 0x7F);
    r.fake.surfaceKey(0xB1, 0x10, 0x00);                                                           // (a pot on channel 2: Mackie's are on 1)
    r.fake.surfaceKey(0xB0, 0x11, 0x05);                                                           // strip 2's pot, five steps clockwise
    r.fake.surfaceKey(0x90, 0x10, 0x7F);                                                           // strip 1's mute
    r.ok("wait 0.02");
    assert(r.ok("get " + a + ".gain") == "6.0\n" && r.ok("get " + b + ".pan") == "0.1\n" && r.ok("get " + a + ".mute") == "true\n");
    assert(has({0x90, 0x10, 0x7F}) && has({0xB0, 0x31, 0x17}));                                   // its light, its ring
    // the song moves it back
    out.clear();
    r.ok("set " + b + ".gain=-6");
    const int v = (int)std::lround(faderPos(-6.0) * 16383.0);
    assert(has({0xE1, (uint8_t)(v & 0x7F), (uint8_t)(v >> 7)}));
    // not a fader a hand is on — until it is let go
    r.fake.surfaceKey(0x90, 0x69, 0x7F);
    r.ok("wait 0.02");
    out.clear();
    r.ok("set " + b + ".gain=-12");
    r.ok("wait 0.02");
    assert(!has({0xE1}));
    r.fake.surfaceKey(0x90, 0x69, 0x00);
    r.ok("wait 0.02");
    const int w = (int)std::lround(faderPos(-12.0) * 16383.0);
    assert(has({0xE1, (uint8_t)(w & 0x7F), (uint8_t)(w >> 7)}));
    // the transport keys, and the play light
    out.clear();
    r.fake.surfaceKey(0x90, 0x5E, 0x7F);
    r.ok("wait 0.02");
    r.ok("wait 0.05");
    assert(r.svc.model().transport.playing && has({0x90, 0x5E, 0x7F}));
    r.fake.surfaceKey(0x90, 0x5D, 0x7F);
    r.ok("wait 0.02");
    r.ok("wait 0.02");
    assert(!r.svc.model().transport.playing);
    // another bank: one channel on — its first strip is the song's second
    r.events.clear();
    r.fake.surfaceKey(0x90, 0x31, 0x7F);
    r.ok("wait 0.02");
    assert(r.svc.model().surface.bank == 1);
    r.fake.surfaceKey(0xE0, 0x00, 0x00);                                                           // strip 1 is now `b`: to the bottom
    r.ok("wait 0.02");
    assert(r.ok("get " + b + ".gain") == "-120.0\n");
    said = false;
    for (const auto &e : r.events) said |= contains(e, "surface.changed protocol=mcu connected=1 bank=1");
    assert(said);
    // none: disconnected, said; the keyboard hears every port again
    r.events.clear();
    r.ok("settings set surface=none");
    r.ok("wait 0.02");
    assert(!r.svc.model().surface.connected);
    said = false;
    for (const auto &e : r.events) said |= contains(e, "surface.changed protocol=none connected=0");
    assert(said);
    // HUI: its fader pair; its ping
    r.ok("set " + a + ".gain=0");
    out.clear();
    r.ok("settings set surface=hui");
    r.ok("wait 0.02");
    r.fake.surfaceKey(0xB0, 0x00, 0x7F);
    r.fake.surfaceKey(0xB0, 0x20, 0x7F);
    r.ok("wait 0.02");
    r.ok("wait 0.02");
    assert(r.svc.model().surface.connected && r.ok("get " + a + ".gain") == "6.0\n" && has({0x90, 0x00, 0x00}));
    // refusals, and a port that is not there
    assert(contains(r.no("settings set surface=xyz"), "surface is none, mcu (Mackie Control) or hui"));
    r.ok("settings set surface=mcu surfacePort=Nowhere");
    r.ok("wait 0.02");
    assert(!r.svc.model().surface.connected && contains(r.svc.model().surface.why, "Nowhere"));
    r.ok("settings set surface=none surfacePort=");
    pass("a control surface (R-CTRL-2): on its own port, the keyboard deaf to it; connected it shows everything; its fader (the fader law), pot and mute move the song; the song moves it back — not a touched fader until let go; the transport keys and light; another bank; none disconnects; HUI's fader pair and ping; refusals; a missing port said");
}

static void test_the_cpu_meter()
{
    // R-PERF-1: while playing, the audio thread's load is published — finite, a fraction of a block for this small song,
    // its worst block held — and each strip's share: a synth playing a chord costs more than an empty bus; stopped, 0;
    // a render is never timed (its bytes the same either way: R-RENDER-1)
    Run r;
    r.ok("project new " + freshSong("cpu") + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 16");
    r.ok("notes add pt_1 \"C4@0:16 E4@0:16 G4@0:16 C5@0:16 E5@0:16\"");
    const std::string synth = r.svc.model().clips.back().track;
    const std::string bus = firstLine(r.ok("strip add --kind bus --name Empty"));
    assert(r.svc.model().transport.cpu == 0.0f);
    r.ok("render --out " + scratch() + "/cpu-a.wav --to 2 --bits 32f");
    r.ok("transport play --from 0");
    waitFrames(r, 48000);
    r.ok("wait 0.05");
    const TransportModel &t = r.svc.model().transport;
    std::printf("    load %.4f, worst %.4f\n", t.cpu, t.cpuPeak);
    assert(t.cpu > 0.0f && t.cpu < 10.0f && t.cpuPeak > 0.0f && std::isfinite(t.cpuPeak));
    float sc = -1, bc = -1;
    for (const auto &s : r.svc.model().strips)
    {
        if (s.id == synth) sc = s.cpu;
        if (s.id == bus) bc = s.cpu;
    }
    std::printf("    the synth %.5f, the empty bus %.5f\n", sc, bc);
    assert(sc > 0.0f && sc <= t.cpu * 1.2f + 1e-3f && bc >= 0.0f && sc > bc); // a strip's time is part of the block's
    r.ok("transport stop");
    assert(r.svc.model().transport.cpu == 0.0f && r.svc.model().transport.cpuPeak == 0.0f);
    for (const auto &s : r.svc.model().strips) assert(s.cpu == 0.0f);
    r.ok("render --out " + scratch() + "/cpu-b.wav --to 2 --bits 32f");
    assert(r.fake.written[scratch() + "/cpu-a.wav"] == r.fake.written[scratch() + "/cpu-b.wav"]);
    pass("the CPU meter (R-PERF-1): playing, the load published — finite, its worst block held — and each strip's share (a chord's synth more than an empty bus); stopped, 0; a render untimed, its bytes the same");
}

static void test_the_engine_on_several_threads()
{
    // R-PERF-2: `settings set threads` — a render on one thread and on four, byte-identical; live playback on four is
    // that render (as one thread's is, DR-PLAY-1); auto and refusals
    Run r;
    r.ok("project new " + freshSong("threads") + " --bpm 120");
    for (const char *inst : {"pulsar", "drumfactory", "pulsar", "drumfactory", "pulsar"})
    {
        const std::string ac = firstLine(r.ok(std::string("clip add --instrument ") + inst + " --at 0 --length 8"));
        const std::string pt = r.clip(ac)->pattern;
        r.ok("notes add " + pt + " \"C3@0:2 G3@1:1:90 E4@2:3 C5@4:2:70 A3@6:1\"");
    }
    r.ok("strip add --kind bus --name Verb");
    const std::string verb = r.svc.model().strips.back().id;
    const auto strips = r.svc.model().strips; // a copy: each command below rebuilds the model it lives in (D-15)
    for (const auto &s : strips)
        if (s.kind == "instrument") r.ok("send add " + s.id + " --to " + verb + " --gain -6");
    const std::string dir = scratch();
    auto render = [&](const std::string &threads) {
        r.ok("settings set threads=" + threads);
        const std::string out = dir + "/threads-" + threads + ".wav";
        r.ok("render --out " + out + " --to 8 --bits 32f");
        return r.fake.written[out];
    };
    const auto one = render("1"), four = render("4");
    float peak = 0;
    for (float v : one[0]) peak = std::max(peak, std::fabs(v));
    assert(peak > 0.05f && one == four);
    // live, four threads: what the device hears is the render, frame for frame
    r.ok("settings set threads=4");
    r.fake.capture->sink.clear();
    r.fake.capture->frames = 0;
    r.ok("transport play --from 0");
    waitFrames(r, 96000);
    r.ok("transport stop");
    r.ok("render --out " + dir + "/threads-ports.wav --to 8 --bits 32f --ports");
    const auto &port = r.fake.written[dir + "/threads-ports.Main.wav"];
    const auto &live = r.fake.capture->sink;
    const size_t lag = (size_t)arstro::DeviceRegistry::create("pulsar")->latency(); // heard as played; a render trims it (R-MIX-17)
    bool same = port.size() == 2 && live.size() >= 2 * (90000 + lag);
    for (size_t i = 0; same && i < 90000; ++i) same = live[2 * (i + lag)] == port[0][i] && live[2 * (i + lag) + 1] == port[1][i];
    assert(same);
    r.ok("settings set threads=auto");
    assert(r.svc.model().settings.threads == "auto");
    assert(contains(r.no("settings set threads=0"), "threads is auto or 1 … 16"));
    assert(contains(r.no("settings set threads=17"), "threads is auto or 1 … 16"));
    assert(contains(r.no("settings set threads=two"), "threads is auto or 1 … 16"));
    pass("the engine on several threads (R-PERF-2): a render on one thread and on four, byte-identical; live on four is that render, frame for frame; auto; refusals");
}

namespace
{
    long long gSimNs = 0;
    long long simNow() { return gSimNs; }
    struct SimOut : IAudioOut
    {
        std::vector<float> *got = nullptr;
        bool open(const std::string &, int, int, int, std::string &) override { return true; }
        bool write(const float *x, int n) override { got->insert(got->end(), x, x + n); return true; }
        double latency() override { return 0.0; }
    };
}

static void test_a_video_lane()
{
    // R-VIDEO-1: one picture a song — set (probed; a file that is no picture refused), its offset an address, the model
    // saying where the picture is at the heard position (through the tempo map, moving while playing), the .slp, undo,
    // remove; render --video: the mix muxed beside it, its first frame where the offset and --from put it; refusals
    Run r;
    const std::string song = freshSong("video");
    r.ok("project new " + song + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 16");
    assert(r.svc.model().video.id.empty() && r.svc.model().video.time == -1);
    assert(contains(r.no("video remove"), "the song has no video"));
    const std::string dir = scratch() + "/";                  // the song's folder: a file there is named by its name
    assert(contains(r.no("video set " + dir + "song.wav"), "as a video: it has no picture"));
    assert(contains(r.no("video set " + dir + "picture.mp4 --offset 99999"), "--offset is seconds"));
    assert(!contains(r.text(), "#avideo"));
    r.events.clear();
    const std::string vd = firstLine(r.ok("video set " + dir + "picture.mp4 --offset 2"));
    assert(vd == "vd_1" && contains(r.text(), "#avideo id=vd_1 src=picture.mp4 offset=2.0"));
    assert(contains(r.events.back(), "video.set") && contains(r.events.back(), "vd_1"));
    const VideoModel *v = &r.svc.model().video;
    assert(v->id == "vd_1" && v->src == "picture.mp4" && v->offset == 2.0 && v->duration == 10.0 && v->width == 1280 && v->height == 720 &&
           v->fps == 25.0 && !v->offline);
    // where it lies on the song's beats (120 bpm: 2 s is beat 4, its ten seconds end on 24), and the file the host opens
    assert(v->at == 4.0 && v->end == 24.0 && fs::path(v->path) == fs::path(dir + "picture.mp4"));
    // where the picture is: the time bar at 0 is before it (it starts 2 s in); beat 8 at 120 bpm is 4 s — 2 s into it
    assert(v->time == -1);
    r.ok("transport seek 8");
    assert(std::fabs(r.svc.model().video.time - 2.0) < 1e-9);
    // through the tempo map: 60 bpm from beat 4 — beat 8 is 2 s + 4 s = 6 s, 4 s into the picture
    r.ok("tempo add --at 4 --bpm 60");
    r.ok("transport seek 8");
    assert(std::fabs(r.svc.model().video.time - 4.0) < 1e-9);
    assert(std::fabs(r.svc.model().video.at - 4.0) < 1e-9 && std::fabs(r.svc.model().video.end - 14.0) < 1e-9); // 2 s + 10 s at a beat a second
    r.ok("transport seek 40"); // 2 + 36 s: past its ten seconds
    assert(r.svc.model().video.time == -1);
    r.ok("undo"); // the tempo change
    // the offset is an address; out of range refused
    r.ok("set vd_1.offset=-1.5");
    assert(r.svc.model().video.offset == -1.5 && firstLine(r.ok("get vd_1.offset")) == "-1.5");
    assert(r.svc.model().video.at == -3.0 && r.svc.model().video.end == 17.0); // begun before the song: at beat 0's tempo
    assert(contains(r.no("set vd_1.offset=40000"), "offset (s) must be between -36000.0 and 36000.0"));
    assert(contains(r.no("set vd_1.speed=2"), "`vd_1` (a video) has no field `speed` (it has: offset, at)"));
    // `at`: a beat, moved through the tempo map (the lane's drag) — 120 bpm: beat 6 is 3 s; before the song, beat 0's tempo
    r.ok("set vd_1.at=6");
    assert(r.svc.model().video.offset == 3.0 && r.svc.model().video.at == 6.0 && firstLine(r.ok("get vd_1.at")) == "6.0");
    {
        const auto &th = r.svc.model().video.thumbs; // a point a second: 11 over its ten seconds, from beat 6
        assert(th.size() == 11 && th[0].beat == 6.0 && th[0].time == 0.0 && th[10].beat == 26.0 && th[10].time == 10.0);
    }
    r.ok("set vd_1.at=-2");
    assert(r.svc.model().video.offset == -1.0);
    assert(contains(r.no("set vd_1.at=100000"), "offset (s) must be between"));
    r.ok("set vd_1.offset=-1.5");
    // another picture in its place keeps its id and offset; a second node is refused by the file
    r.ok("video set " + dir + "other.mov");
    assert(r.svc.model().video.id == "vd_1" && r.svc.model().video.src == "other.mov" && r.svc.model().video.offset == -1.5);
    r.ok("undo");
    assert(r.svc.model().video.src == "picture.mp4");
    // playing: the picture's time moves with the playhead, frame by frame
    r.ok("set vd_1.offset=0");
    r.ok("transport seek 0");
    r.ok("transport play");
    waitFrames(r, 48000 + 4800);
    const double t1 = r.svc.model().video.time;
    waitFrames(r, 96000 + 4800);
    const double t2 = r.svc.model().video.time;
    // and as the window keeps it: pumped each frame, no command between — the picture's time is the heard position's
    const long long f0 = r.fake.capture->frames.load();
    for (int i = 0; i < 400 && r.fake.capture->frames.load() < f0 + 9600; ++i)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        r.svc.pump();
    }
    const double t3 = r.svc.model().video.time, heard = r.svc.model().transport.position;
    r.ok("transport stop");
    std::printf("    the picture while playing: %.3f s, then %.3f s; pumped, %.3f s at beat %.3f\n", t1, t2, t3, heard);
    assert(t1 > 0.9 && t2 > t1 + 0.9 && t3 > t2 + 0.1 && std::fabs(t3 - heard * 0.5) < 1e-9);
    // render --video: the mix beside the picture; its first frame `offset` seconds in, less where the render starts
    r.ok("set vd_1.offset=2");
    const std::string out = scratch() + "/video-out.mp4";
    r.ok("render --out " + out + " --video --to 16");
    assert(r.fake.muxed.count(out) && contains(r.fake.muxed[out].video, "picture.mp4") && r.fake.muxed[out].startAt == 2.0 &&
           r.fake.muxed[out].rate == 48000 && r.fake.muxed[out].frames == 384000);
    r.ok("render --out " + scratch() + "/video-cut.mkv --video --from 8 --to 16"); // from 4 s: the picture began 2 s before
    assert(r.fake.muxed[scratch() + "/video-cut.mkv"].startAt == -2.0);
    assert(contains(r.no("render --out " + scratch() + "/video.wav --video"), "--video writes a picture: .mp4, .mov or .mkv"));
    assert(contains(r.no("render --out " + out + " --video --stems all"), "not with --stems"));
    assert(contains(r.no("render --out " + out + " --video --bits 16"), "not with --bits"));
    // a picture the host cannot read: the song still opens, the picture offline
    r.ok("project save");
    {
        std::string t = r.text();
        const size_t at = t.find("src=picture.mp4");
        t.replace(at, 15, "src=gone.mp4");
        std::ofstream(song) << t;
        Run q;
        q.ok("project open " + song);
        assert(q.svc.model().video.id == "vd_1" && q.svc.model().video.offline && q.svc.model().video.duration == 0);
    }
    // remove: no picture, and render --video refused
    r.ok("video remove");
    assert(r.svc.model().video.id.empty() && !contains(r.text(), "#avideo"));
    assert(contains(r.no("render --out " + out + " --video"), "the song has no video"));
    r.ok("undo");
    assert(r.svc.model().video.id == "vd_1");
    pass("a video lane: one picture a song, probed by the host, its offset an address; the model says where it is through the tempo map, moving while playing; render --video muxes the mix beside it at its offset (R-VIDEO-1)");
}

static void test_a_song_shared_through_a_folder()
{
    // R-COLLAB-1 (Round 19, part 2): two windows on one file. Nothing unsaved here: the other's save reloads it (not
    // unsaved, undoable); nothing changed: nothing happens; edits on both: merged as ONE edit; a save over a file changed
    // since read refused; a node changed both ways asked — the save refused, a newer change waiting, answered by --take;
    // the same new id on both sides renumbered here; the file looked at once a second by `pump`; a file that does not
    // read yet waited for and said; the save atomic
    const std::string song = freshSong("shared");
    Run a;
    a.ok("project new " + song + " --bpm 120");
    a.ok("clip add --instrument pulsar --at 0 --length 4"); // ch_2
    a.ok("project save");
    Run b;
    b.ok("project open " + song);
    // 1. nothing unsaved here: the other's save — the song becomes the file's, said, not unsaved, one undo away
    b.ok("set ch_2.gain=-6");
    b.ok("project save");
    a.events.clear();
    std::string out = a.ok("project sync");
    std::printf("    a: %s", out.c_str());
    assert(contains(out, "Reloaded — shared.slp changed on disk") && a.strip("ch_2")->gain == -6.0 && !a.svc.model().dirty);
    assert(a.svc.model().sync.count == 1 && contains(a.svc.model().sync.said, "Reloaded"));
    bool said = false;
    for (const auto &e : a.events) said = said || contains(e, "[evt] project.synced how=reloaded theirs=0 mine=0 conflicts=0 renamed=0");
    assert(said);
    a.ok("undo"); // one step away: the song before it, unsaved
    assert(a.strip("ch_2")->gain == 0.0 && a.svc.model().dirty);
    a.ok("redo");
    // 2. nothing changed: nothing happens — no step, no count
    const std::string hist = a.ok("history");
    assert(contains(a.ok("project sync"), "the file is as this window last read or wrote it") && a.ok("history") == hist && a.svc.model().sync.count == 1);
    // 3. edits on both sides: merged, ONE edit — mine kept, theirs arrived; undone, mine alone again
    a.ok("set ch_2.pan=0.5");
    b.ok("set project.bpm=132");
    b.ok("strip add --kind bus --name Verb"); // theirs: ch_3
    b.ok("project save");
    out = a.ok("project sync");
    std::printf("    a: %s", out.c_str());
    assert(contains(out, "Merged the changes to shared.slp") && a.svc.model().sync.conflicts.empty() && a.svc.model().dirty);
    assert(a.strip("ch_2")->pan == 0.5 && a.strip("ch_2")->gain == -6.0 && a.strip("ch_3") && a.strip("ch_3")->name == "Verb");
    assert(a.svc.project()->header.bpm == 132.0);
    a.ok("undo");
    assert(!a.strip("ch_3") && a.strip("ch_2")->pan == 0.5);
    a.ok("redo");
    // 4. a save over a file changed since read: refused; synced first, then saved — and the other follows
    b.ok("set ch_3.gain=-2");
    b.ok("project save");
    assert(contains(a.no("project save"), "changed on disk since this window read it — `project sync` merges it first"));
    a.ok("project sync");
    a.ok("project save");
    assert(!fs::exists(song + ".saving")); // written beside, renamed over
    assert(contains(b.ok("project sync"), "Reloaded") && b.strip("ch_2")->pan == 0.5 && b.strip("ch_3")->gain == -2.0);
    // 5. a node changed both ways: kept as mine, asked; the save refused; a newer change waits; answered
    a.ok("set ch_2.gain=-3");
    b.ok("set ch_2.gain=-9");
    b.ok("project save");
    out = a.ok("project sync");
    std::printf("    a: %s", out.c_str());
    assert(contains(out, "1 to answer") && contains(out, "asked ch_2: strip Pulsar — both changed") && a.strip("ch_2")->gain == -3.0);
    {
        const auto &k = a.svc.model().sync.conflicts;
        assert(k.size() == 1 && k[0].node == "ch_2" && k[0].how == "both changed" && contains(k[0].mine, "gain=-3.0") && contains(k[0].theirs, "gain=-9.0"));
    }
    assert(contains(a.no("project save"), "1 conflict from the file still asked"));
    b.ok("set ch_3.pan=-0.25");
    b.ok("project save");
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    a.svc.pump(); // the window's look: it waits, and says so
    assert(a.svc.model().sync.waiting && a.strip("ch_3")->pan != -0.25);
    assert(contains(a.no("project sync"), "answer the 1 asked first (ch_2)") && a.svc.model().sync.waiting);
    assert(contains(a.no("project sync --take banana"), "--take is theirs or mine"));
    assert(contains(a.no("project sync --take theirs ch_9"), "`ch_9` is not asked (asked: ch_2)"));
    assert(contains(a.no("project sync ch_2"), "name a node with --take"));
    a.ok("project sync --take theirs ch_2");
    assert(a.strip("ch_2")->gain == -9.0 && a.svc.model().sync.conflicts.empty());
    assert(contains(a.no("project sync --take mine"), "nothing to answer"));
    a.ok("project sync"); // the change that waited
    assert(a.strip("ch_3")->pan == -0.25 && !a.svc.model().sync.waiting);
    a.ok("project save");
    b.ok("project sync");
    // 6. the same new id on both sides: theirs keeps it, mine is renumbered — with what names it
    a.ok("strip add --kind bus --name Delay");  // ch_4 here
    a.ok("send add ch_2 --to ch_4");             // naming it
    b.ok("strip add --kind bus --name Chorus"); // ch_4 there
    b.ok("project save");
    out = a.ok("project sync");
    std::printf("    a: %s", out.c_str());
    assert(contains(out, "renumbered ch_4 → ch_5 (both sides added ch_4)") && a.strip("ch_4")->name == "Chorus" && a.strip("ch_5")->name == "Delay");
    assert(contains(serializeProject(*a.svc.project()), "to=ch_5"));
    a.ok("project save");
    b.ok("project sync");
    // 7. the window's way: the file looked at once a second by pump — no command
    b.ok("set ch_2.pan=-0.5");
    b.ok("project save");
    const int count = a.svc.model().sync.count;
    a.svc.pump(); // looked at less than a second ago: not yet
    assert(a.svc.model().sync.count == count);
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    a.svc.pump();
    assert(a.svc.model().sync.count == count + 1 && a.strip("ch_2")->pan == -0.5 && !a.svc.model().dirty);
    // 8. a file that does not read as a song yet: waited for (looked at three times), said once, then followed
    {
        std::ofstream(song) << "arstro-project = 1\n<<<<<<< HEAD\n";
    }
    assert(contains(a.no("project sync"), "does not read as a song yet"));
    for (int i = 0; i < 3; ++i)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1100));
        a.svc.pump();
    }
    assert(a.svc.model().sync.unreadable && a.strip("ch_2")->pan == -0.5);
    assert(contains(b.ok("project save"), "did not read as a song")); // nothing in it to merge: written whole
    a.ok("project sync");
    assert(!a.svc.model().sync.unreadable);
    // the version open here stays open through a sync
    a.ok("version new Alt --open");
    a.ok("project save");
    b.ok("project sync");
    b.ok("set ch_2.gain=-1");
    b.ok("project save");
    a.ok("project sync");
    assert(a.svc.model().version != "main" && !a.svc.model().version.empty());
    pass("a song shared through a folder (R-COLLAB-1): the other's save reloads it (not unsaved, undoable); nothing changed, nothing done; edits on both merged as ONE edit; a save over a changed file refused; a node changed both ways asked — the save refused, a newer change waiting, --take answering; the same new id renumbered here with its sends; pump looks once a second; a file not yet a song waited for; the save atomic");
}

static void test_the_ui_scale_and_contrast_are_settings()
{
    // R-ACCESS-1 (Round 20, part 1): the UI scale on cosmo's steps and high contrast — the machine's settings, in the
    // model, printed, kept in the settings file and read back; another scale refused, never rounded
    const std::string settings = scratch() + "/access-settings.txt";
    fs::remove(settings);
    {
        Run r(settings, std::string());
        assert(r.svc.model().settings.uiScale == 100 && !r.svc.model().settings.highContrast);
        r.ok("settings set uiScale=150 highContrast=on");
        assert(r.svc.model().settings.uiScale == 150 && r.svc.model().settings.highContrast);
        assert(contains(r.no("settings set uiScale=110"), "uiScale is 75, 90, 100, 125, 150, 175 or 200"));
        assert(contains(r.no("settings set highContrast=yes"), "highContrast is on or off"));
        assert(contains(r.no("settings set uiScal=125"), "did you mean: uiScale?"));
        assert(r.svc.model().settings.uiScale == 150);
        const std::string printed = r.ok("settings print");
        assert(contains(printed, "uiScale = 150\n") && contains(printed, "highContrast = on\n"));
    }
    Run again(settings, std::string()); // another process: read back
    assert(again.svc.model().settings.uiScale == 150 && again.svc.model().settings.highContrast);
    pass("the UI scale and high contrast are settings (R-ACCESS-1): on cosmo's steps (another refused, never rounded), on or off; in the model, printed, kept and read back");
}

static void test_the_language_is_a_setting()
{
    // R-ACCESS-2 (Round 21, part 1): the window's language — the machine's setting, auto by default; the model lists
    // every language the window can draw in (its code, its name in itself); a code Solaris lacks refused naming the
    // nearest; printed, kept in the settings file and read back
    const std::string settings = scratch() + "/language-settings.txt";
    fs::remove(settings);
    {
        Run r(settings, std::string());
        const auto &ls = r.svc.model().settings.languages;
        assert(r.svc.model().settings.language == "auto");
        assert(ls.size() == 3 && ls[0].code == "en" && ls[0].name == "English" && ls[1].code == "vi" &&
               ls[1].name == "Ti\xE1\xBA\xBFng Vi\xE1\xBB\x87t" && ls[2].code == "en-XA");
        r.ok("settings set language=vi");
        assert(r.svc.model().settings.language == "vi");
        assert(contains(r.no("settings set language=klingon"), "no language `klingon` (languages: auto, en, vi, en-XA)"));
        assert(contains(r.no("settings set language=vie"), "did you mean: vi?")); // ISO 639-2's code
        assert(contains(r.no("settings set langauge=vi"), "did you mean: language?"));
        assert(r.svc.model().settings.language == "vi");
        assert(contains(r.ok("settings print"), "language = vi\n"));
        r.ok("settings set language=en-XA");
        r.ok("settings set language=auto");
        assert(r.svc.model().settings.language == "auto");
        r.ok("settings set language=vi");
    }
    {
        std::ofstream(settings, std::ios::app) << "language = klingon\n"; // a file naming one Solaris lacks: the last good one stands
    }
    Run again(settings, std::string()); // another process: read back
    assert(again.svc.model().settings.language == "vi" && again.svc.model().settings.languages.size() == 3);
    pass("the language is a setting (R-ACCESS-2): auto by default; the languages listed in themselves; one Solaris lacks refused naming the nearest; printed, kept and read back");
}

static void test_a_follower_alone()
{
    // R-DEV-2/4, Follower in SIMULATED time (its clock injected, its device a plain list): a clock 200 ppm slow and a
    // device block unlike the clock's, the follower started at that drift (as a second play is) — an impulse comes out
    // exactly `target` frames after the clock made it (within a frame); the clock stalling starves it — silence, counted,
    // primed again, and back on time; its device stalling fills the ring — pushes dropped, counted, and it is emptied
    // and primed again: on time at once (not drained over a minute)
    std::vector<float> got;
    auto o = std::make_unique<SimOut>();
    o->got = &got;
    Follower::Config c;
    c.device = "sim";
    c.rate = 48000;
    c.channels = 1;
    c.block = 128;
    c.target = 1040;
    c.startPpm = 200.0; // the truth below: the device 200 ppm fast against the clock
    Follower f(std::move(o), c);
    f.now = simNow;
    assert(f.state().driftPpm == 200.0);
    const double fc = 48000.0 * (1 - 200e-6), ff = 48000.0;
    const int bc = 256;
    long long made = 0;
    double tPush = 0, tPull = 0;
    std::vector<std::pair<long long, double>> impulses; // (clock frame, when made — the continuous clock's)
    std::vector<double> pulledAt;                        // when each device block was pulled
    std::vector<float> block((size_t)bc);
    auto run = [&](double until, bool clockStalls, bool deviceStalls) {
        while (std::min(tPush, tPull) < until)
        {
            if (tPush <= tPull)
            {
                if (!clockStalls)
                {
                    for (int i = 0; i < bc; ++i, ++made)
                    {
                        block[(size_t)i] = made % 9600 == 4800 ? 1.0f : 0.0f; // an impulse every 0.2 s
                        if (block[(size_t)i] != 0.0f) impulses.emplace_back(made, tPush + i / fc);
                    }
                    gSimNs = (long long)std::llround(tPush * 1e9);
                    f.push(block.data(), bc);
                }
                tPush += bc / fc;
            }
            else
            {
                if (!deviceStalls)
                {
                    gSimNs = (long long)std::llround(tPull * 1e9);
                    pulledAt.push_back(tPull);
                    f.pullOnce();
                }
                tPull += c.block / ff;
            }
        }
    };
    auto lateness = [&](double from, double to) { // each impulse in [from, to): how late it came out, frames past target
        double worst = 0;
        int seen = 0;
        for (const auto &im : impulses)
        {
            if (im.second < from || im.second >= to) continue;
            // where it came out: the device's loudest frame near when it should have (target frames later)
            const double want = im.second + c.target / ff;
            long long best = -1;
            for (size_t b = 0; b < pulledAt.size(); ++b)
                if (std::fabs(pulledAt[b] - want) < 0.01)
                    for (int j = 0; j < c.block; ++j)
                    {
                        const long long k = (long long)b * c.block + j;
                        if (k < (long long)got.size() && (best < 0 || got[(size_t)k] > got[(size_t)best])) best = k;
                    }
            if (best < 0 || best + 1 >= (long long)got.size() || got[(size_t)best] < 0.5f) return 1e9; // not there
            // the peak between frames (a parabola through the loudest three): the resampler places an impulse anywhere
            const double a = got[(size_t)best - 1], m = got[(size_t)best], b = got[(size_t)best + 1];
            const double at = pulledAt[(size_t)(best / c.block)] + (best % c.block + 0.5 * (a - b) / (a - 2 * m + b)) / ff;
            worst = std::max(worst, std::fabs(at - want) * ff);
            ++seen;
        }
        return seen ? worst : 1e9;
    };
    run(3.0, false, false);
    const double onTime = lateness(0.5, 2.8);
    // the clock stalls 60 ms: it starves, is silent, primes again and comes back on time
    run(3.06, true, false);
    run(6.0, false, false);
    const double afterStall = lateness(3.5, 5.8);
    const long long starved = f.state().starved;
    // its device stalls 300 ms (the ring holds about 170 ms): pushes dropped; then it plays on
    run(6.3, false, true);
    const long long dropped = f.state().dropped;
    run(9.0, false, false);
    const double afterDrop = lateness(7.0, 8.8);
    std::printf("    a follower alone: impulses out %.2f frames from the target's delay; after the clock stalled (%lld blocks starved) %.2f; after its device stalled (%lld pushes dropped) %.2f\n",
                onTime, starved, afterStall, dropped, afterDrop);
    assert(onTime <= 1.0 && afterStall <= 1.0 && afterDrop <= 1.0); // a frame: 21 µs
    assert(starved > 0 && dropped > 0);
    pass("a follower alone (R-DEV-2/4): in simulated time its sound comes out exactly its target after the clock made it (within a frame), whatever their blocks and a 200 ppm drift; a stalled clock starves it — silent, primed again, on time; a stalled device drops pushes, counted, and it is on time again at once");
}

static void test_a_port_on_another_device_follows_the_clock()
{
#ifdef __SANITIZE_THREAD__
    constexpr bool kRealTime = false; // ThreadSanitizer runs every thread several times slower: no device keeps pace
#else
    constexpr bool kRealTime = true;
#endif
    // R-DEV-1/2/4/5: Main on the clock (10 ms of latency), Phones on card-b (its crystal 300 ppm fast, 4 ms), Cue on
    // card-c (it will not open) — every device paced in REAL time. One sound — an impulse at 0.25 s, then 1 kHz — to
    // all three: card-c is said and silent, the song plays on; card-b plays it continuously (no gap, no click, its
    // level), and the impulse is HEARD on both at the same moment (within 1 ms); the devices published while playing
    Run r;
    (*r.fake.devices)[""] = Paced{0.0, 0.010};
    (*r.fake.devices)["card-b"] = Paced{300.0, 0.004};
    (*r.fake.devices)["card-c"].fails = "no such device";
    const std::string song = freshSong("devices"), dir = scratch(), file = dir + "/impulse.wav";
    std::vector<float> x(96000, 0.0f);
    x[12000] = 1.0f;
    for (size_t i = 24000; i < x.size(); ++i) x[i] = (float)(0.5 * std::sin(2 * M_PI * 1000.0 * (double)i / 48000.0));
    r.fake.written[file] = {x, x};
    r.ok("project new " + song + " --bpm 120");
    const std::string ch = r.clip(firstLine(r.ok("clip add --src " + file + " --at 0")))->track;
    r.ok("port add Phones --dir out");
    r.ok("port add Cue --dir out");
    r.ok("send add " + ch + " --to prt_2");
    r.ok("send add " + ch + " --to prt_3");
    r.ok("settings set port.Phones=card-b:0 port.Cue=card-c:0");
    r.events.clear();
    r.ok("transport play");
    r.ok("wait 1.0");
    {
        const auto devs = r.svc.model().transport.devices; // a copy: the next command rebuilds the model
        assert(devs.size() == 3 && devs[0].role == "clock" && devs[0].id.empty());
        const AudioDeviceModel *b = nullptr, *c = nullptr;
        for (const auto &d : devs)
        {
            if (d.id == "card-b") b = &d;
            if (d.id == "card-c") c = &d;
        }
        assert(b && b->role == "follower" && b->problem.empty());
        assert(!kRealTime || (b->starved == 0 && b->dropped == 0 && b->xruns == 0));
        assert(c && c->role == "follower" && c->problem == "no such device");
        std::printf("    clock %.1f ms, card-b %.1f ms (%+.2f ppm so far)\n", devs[0].latencyMs, b->latencyMs, b->driftPpm);
        assert(!kRealTime || std::fabs(b->latencyMs - devs[0].latencyMs) < 12.0); // the same moment, but for what each device holds now
    }
    bool said = false;
    for (const auto &e : r.events) said = said || contains(e, "the device card-c did not open (no such device) — its ports are silent");
    assert(said);
    r.ok("wait 1.3");
    r.ok("transport stop");
    assert(r.svc.model().transport.devices.empty());
    const Paced &clock = (*r.fake.devices)[""], &b = (*r.fake.devices)["card-b"];
    assert(!(*r.fake.devices)["card-c"].opened && b.ch == 2 && clock.frames > 48000 && b.frames > 48000);
    // the impulse — the loudest frame — on each: when it was heard (card-b's through the resampler, its peak placed)
    auto peakOf = [](const Paced &p) {
        long long at = 0;
        for (long long k = 0; k < p.frames; ++k)
            if (std::fabs(p.sink[(size_t)(k * p.ch)]) > std::fabs(p.sink[(size_t)(at * p.ch)])) at = k;
        const double a = p.sink[(size_t)((at - 1) * p.ch)], m = p.sink[(size_t)(at * p.ch)], c = p.sink[(size_t)((at + 1) * p.ch)];
        assert(m > 0.5f && at > 0); // the impulse itself, not a quiet frame
        const double frac = 0.5 * (a - c) / (a - 2 * m + c);
        return std::make_pair(at, p.heardAt(at) + frac / 48000.0);
    };
    const auto pc = peakOf(clock), pb = peakOf(b);
    std::printf("    the impulse heard at %.3f ms on the clock, %.3f ms on card-b: %.3f ms apart\n", 0.0, (pb.second - pc.second) * 1e3,
                std::fabs(pb.second - pc.second) * 1e3);
    assert(!kRealTime || std::fabs(pb.second - pc.second) < 1e-3);
    // card-b's 1 kHz, a second of it: no gap or click (no step past the sine's own slope), at its level
    double steepest = 0.0, e = 0.0;
    const long long from = pb.first + 24000, to = from + 48000;
    assert(to < b.frames);
    for (long long k = from; k < to; ++k)
    {
        const double v = b.sink[(size_t)(k * 2)];
        steepest = std::max(steepest, std::fabs(v - b.sink[(size_t)((k - 1) * 2)]));
        e += v * v;
    }
    const double level = 20 * std::log10(std::sqrt(e / 48000.0) / (0.5 / std::sqrt(2.0)));
    std::printf("    card-b's 1 kHz: its steepest step %.4f (the sine's own %.4f), its level %+.3f dB\n", steepest, 0.5 * 2 * M_PI * 1000.0 / 48000.0, level);
    assert(!kRealTime || (steepest < 0.5 * 2 * M_PI * 1000.0 / 48000.0 * 1.02 && std::fabs(level) < 0.05));
    // played again, the clock now the SLOWER path (40 ms): nothing on the clock is delayed — the follower's target
    // carries the difference — and the impulse still heard together; card-b starts from the drift it was left at
    double was = 0.0;
    for (auto &kv : *r.fake.devices)
    {
        kv.second.sink.clear();
        kv.second.blocks.clear();
        kv.second.frames = 0;
        kv.second.started = false;
        kv.second.next = 0;
    }
    (*r.fake.devices)[""].latency = 0.040;
    {
        r.ok("transport play --from 0");
        const auto devs = r.svc.model().transport.devices;
        for (const auto &d : devs) if (d.id == "card-b") was = d.driftPpm;
    }
    r.ok("wait 0.8");
    r.ok("transport stop");
    const auto qc = peakOf((*r.fake.devices)[""]), qb = peakOf((*r.fake.devices)["card-b"]);
    std::printf("    the clock slower: %.3f ms apart; card-b started at %+.2f ppm\n", std::fabs(qb.second - qc.second) * 1e3, was);
    assert(!kRealTime || std::fabs(qb.second - qc.second) < 1e-3);
    assert(was != 0.0); // the drift it was left at, not 0
    pass("a port on another device (R-DEV-1/2/4/5): a follower held to the clock in real time — its sound continuous and at its level, the impulse heard on both at the same moment (within 1 ms) whichever path is slower; a device that will not open said and silent, the song playing on; the devices published while playing; a follower's drift kept for the next play");
}

namespace
{
    /** R-DEV-2: a capture in SIMULATED time — blocks land when the test says; it says what it holds (`held`). */
    struct SimIn : IAudioIn
    {
        std::vector<float> stream;            // every frame it captured
        std::vector<long long> landedAt;      // each block's landing (ns)
        int block = 256;
        long long consumed = 0;
        bool open(const std::string &, int, int, int, std::string &) override { return true; }
        bool held(long long &frames, long long &lastNs, int &lastFrames) const override
        {
            if (landedAt.empty()) return false;
            frames = (long long)stream.size() - consumed;
            lastNs = landedAt.back();
            lastFrames = block;
            return true;
        }
        int read(float *x, int n) override
        {
            const int k = (int)std::max(0LL, std::min<long long>(n, (long long)stream.size() - consumed));
            for (int i = 0; i < n; ++i) x[i] = i < k ? stream[(size_t)(consumed + i)] : 0.0f;
            consumed += k;
            return k;
        }
        double latency() override { return (double)((long long)stream.size() - consumed) / 48000.0; }
    };
}

static void test_an_input_on_the_clocks_device_drops_its_backlog()
{
    // R-REC-5 (user, 2026-12-21: "why the delay is too much"): a capture began before the clock read it — 9600 frames
    // (200 ms) already wait. Read as it is, an impulse landing now would be read 9600 frames late, for ever. Through
    // TrimIn the backlog is dropped at the first read: the impulse is read within two blocks of landing; and in step
    // (a block lands, a block is read; even two landing at once) nothing more is ever skipped
    const int block = 256;
    auto owned = std::make_unique<SimIn>();
    SimIn *in = owned.get();
    in->block = block;
    in->stream.assign(9600, 0.0f);
    in->landedAt.push_back(0);
    TrimIn t(std::move(owned), 1, block);
    std::vector<float> buf((size_t)block);
    long long landedAtRead = -1, reads = 0, impulseAt = -1;
    auto land = [&](bool hit) {
        for (int i = 0; i < block; ++i) in->stream.push_back(hit && i == 0 ? 1.0f : 0.0f);
        if (hit) impulseAt = reads;
        in->landedAt.push_back(1);
    };
    for (int k = 0; k < 40; ++k)
    {
        if (k == 9 || k == 20) land(false); // two blocks at once now and then: still in step
        land(k == 5);
        t.read(buf.data(), block);
        for (float v : buf)
            if (v == 1.0f) landedAtRead = reads;
        ++reads;
        if (k == 0) assert(t.skipped() == 9600 - block); // one block of cushion left beside the one read
    }
    assert(impulseAt == 5 && landedAtRead >= 5 && landedAtRead <= 7);  // heard within two blocks, not 37 later
    assert(t.skipped() == 9600 - block);                               // nothing skipped once in step
    long long frames = 0, ns = 0;
    int last = 0;
    assert(t.held(frames, ns, last) && frames <= 3 * block);
    // a capture that cannot say what it holds is read as it is
    struct Blind : IAudioIn
    {
        int reads = 0;
        bool open(const std::string &, int, int, int, std::string &) override { return true; }
        int read(float *, int n) override { ++reads; return n; }
        double latency() override { return 0.0; }
    };
    auto blind = std::make_unique<Blind>();
    Blind *b = blind.get();
    TrimIn u(std::move(blind), 1, block);
    u.read(buf.data(), block);
    assert(b->reads == 1 && u.skipped() == 0);
    pass("an input on the clock's own device (R-REC-5): what landed before the first read is dropped — a sound is read within two blocks of landing, not the backlog later; in step nothing is skipped; a capture that cannot say what it holds is read as it is");
}

static void test_an_input_held_alone()
{
    // R-DEV-2/4, DriftIn in SIMULATED time: a capture 200 ppm fast landing 256-frame blocks, the clock reading 128 at a
    // time, started at that drift — an impulse is read exactly `target` frames after it landed (within a frame); its
    // device stalling starves it (silence, counted, primed again, on time); the clock stalling leaves it far ahead
    // (emptied, primed again, on time)
    auto owned = std::make_unique<SimIn>();
    SimIn *in = owned.get();
    const double target = 1040.0, fin = 48000.0 * (1 + 200e-6), fc = 48000.0;
    DriftIn d(std::move(owned), "sim-in", 48000, 1, 128, target, 200.0);
    d.now = simNow;
    assert(d.state().driftPpm == 200.0);
    double tLand = 0, tRead = 0;
    std::vector<std::pair<double, int>> impulses; // when each impulse's frame is due by the continuous clock (s), and nothing else
    std::vector<float> out;
    std::vector<double> readAt;
    std::vector<float> buf(128);
    auto run = [&](double until, bool deviceStalls, bool clockStalls) {
        while (std::min(tLand, tRead) < until)
        {
            if (tLand <= tRead)
            {
                if (!deviceStalls)
                {
                    for (int i = 0; i < in->block; ++i)
                    {
                        const long long k = (long long)in->stream.size();
                        const bool hit = k % 9600 == 4800;
                        in->stream.push_back(hit ? 1.0f : 0.0f);
                        if (hit) impulses.emplace_back(tLand + i / fin, 0); // landed with its block, at its place in it
                    }
                    in->landedAt.push_back((long long)std::llround(tLand * 1e9));
                }
                tLand += in->block / fin;
            }
            else
            {
                if (!clockStalls)
                {
                    gSimNs = (long long)std::llround(tRead * 1e9);
                    d.read(buf.data(), 128);
                    out.insert(out.end(), buf.begin(), buf.end());
                    readAt.push_back(tRead);
                }
                tRead += 128 / fc;
            }
        }
    };
    auto lateness = [&](double from, double to) {
        double worst = 0;
        int seen = 0;
        for (const auto &im : impulses)
        {
            if (im.first < from || im.first >= to) continue;
            const double want = im.first + target / fc;
            long long best = -1;
            for (size_t b = 0; b < readAt.size(); ++b)
                if (std::fabs(readAt[b] - want) < 0.01)
                    for (int j = 0; j < 128; ++j)
                    {
                        const long long k = (long long)b * 128 + j;
                        if (best < 0 || out[(size_t)k] > out[(size_t)best]) best = k;
                    }
            if (best < 1 || best + 1 >= (long long)out.size() || out[(size_t)best] < 0.5f) return 1e9;
            const double a = out[(size_t)best - 1], m = out[(size_t)best], b = out[(size_t)best + 1];
            const double at = readAt[(size_t)(best / 128)] + (best % 128 + 0.5 * (a - b) / (a - 2 * m + b)) / fc;
            worst = std::max(worst, std::fabs(at - want) * fc);
            ++seen;
        }
        return seen ? worst : 1e9;
    };
    run(3.0, false, false);
    const double onTime = lateness(0.5, 2.8);
    run(3.06, true, false); // its device stalls 60 ms
    run(6.0, false, false);
    const double afterStall = lateness(3.5, 5.8);
    const long long starved = d.state().starved;
    run(6.3, false, true);  // the clock stalls 300 ms
    run(9.0, false, false);
    const double afterClock = lateness(7.0, 8.8);
    std::printf("    an input alone: read %.2f frames from its target's delay; after its device stalled (%lld blocks starved) %.2f; after the clock stalled %.2f\n",
                onTime, starved, afterStall, afterClock);
    assert(onTime <= 1.0 && afterStall <= 1.0 && afterClock <= 1.0 && starved > 0);
    pass("an input held alone (R-DEV-2/4): in simulated time what it captures is read exactly its target after it landed (within a frame), its drift as started; a stalled device starves it — silent, primed again, on time; a stalled clock — emptied, primed again, on time");
}

static void test_an_input_on_another_device_follows_the_clock()
{
    // R-DEV-1/2/4: the guitar's input on card-in (its crystal 500 ppm fast, 3 ms), the clock paced in real time too —
    // the armed line monitors it: what reaches the clock is its tone, continuous (no gap, no click) and at its level;
    // the input published while playing, its latency its device's and its target's; the default input untouched
    Run r;
    (*r.fake.devices)[""] = Paced{0.0, 0.010};
    (*r.fake.pacedIns)["card-in"] = PacedIn{500.0, 0.003, 256};
    r.ok("project new " + freshSong("input-device") + " --bpm 120");
    const std::string ch = firstLine(r.ok("strip add --kind audio --name Guitar"));
    r.ok("port add Guitar --dir in --channels 1");
    r.ok("set " + ch + ".input=prt_2 " + ch + ".monitor=on");
    r.ok("settings set port.Guitar=card-in:0");
    r.ok("strip arm " + ch);
    r.ok("transport play");
    r.ok("wait 1.0");
    {
        const auto devs = r.svc.model().transport.devices;
        const AudioDeviceModel *in = nullptr;
        for (const auto &d : devs)
            if (d.role == "input") in = &d;
        assert(in && in->id == "card-in" && in->starved == 0 && in->driftPpm > 0.0); // its crystal fast, and read so
        std::printf("    the input on card-in: %.1f ms, %+.2f ppm so far\n", in->latencyMs, in->driftPpm);
        assert(in->latencyMs > 3.0 + 21.0 && in->latencyMs < 3.0 + 21.7 + 12.0); // its device's, the target's (and its ring's turn)
    }
    r.ok("wait 0.6");
    r.ok("transport stop");
    const Paced &clock = (*r.fake.devices)[""];
    const long long from = 24000, to = from + 48000;
    assert(clock.frames > to);
    double steepest = 0.0, e = 0.0;
    for (long long k = from; k < to; ++k)
    {
        const double v = clock.sink[(size_t)(k * 2)];
        steepest = std::max(steepest, std::fabs(v - clock.sink[(size_t)((k - 1) * 2)]));
        e += v * v;
    }
    const double level = 20 * std::log10(std::sqrt(e / 48000.0) / (0.5 / std::sqrt(2.0)));
    std::printf("    the guitar on the clock: its steepest step %.4f (the sine's own %.4f), its level %+.3f dB\n", steepest, 0.5 * 2 * M_PI * 1000.0 / 48000.0, level);
#ifndef __SANITIZE_THREAD__
    assert(steepest < 0.5 * 2 * M_PI * 1000.0 / 48000.0 * 1.02 && std::fabs(level) < 0.05);
#endif
    // the input chosen beside the clock in Settings shares its crystal: read as it is, not held
    r.ok("settings set input=card-in");
    r.ok("transport play --from 0");
    bool held = false;
    for (const auto &dv : r.svc.model().transport.devices) held = held || dv.role == "input";
    r.ok("transport stop");
    assert(!held);
    // R-DEV-13: and so is another input of the card that is the clock, though a device of its own name
    (*r.fake.pacedIns)["card-in.input2"] = PacedIn{0.0, 0.003, 256};
    r.ok("settings set port.Guitar=card-in.input2:0");
    r.ok("transport play --from 0");
    assert(r.fake.inDevice == "card-in.input2");
    for (const auto &dv : r.svc.model().transport.devices) held = held || dv.role == "input";
    r.ok("transport stop");
    assert(!held);
    pass("an input on another device (R-DEV-1/2/4): held to the clock in real time — the monitored tone continuous and at its level, the input published with its latency and drift; the input chosen beside the clock read as it is");
}

// R-FX-18 (REQ-device-12): a shaper on a strip follows the SONG's beat — rendered from beat 2.25 (half an eighth into
// one), its square is open at once and closes on the next eighth, as it would rendered from the start; every eighth
// after on the grid
// R-FX-19: a vowel filter on a synth's strip, its vowel automated A (0) for a bar, then I (2) — a sustained saw's
// spectrum moves as a voice's does: by A, 770 Hz over 2310 Hz; by I, 2310 Hz over 770 Hz
// R-INST-12: the DSP library's guitar is an instrument here as its registry says — one line to drop it, its note
// plucked at its pitch, its palm mute an address, the pattern's bend lane bending it
// R-INST-15: Drum Factory — the DSP library's; a sound drawn elsewhere given by ONE line, kept beside the song, played
// in tune from its root, undone as one; and refused, naming why, where it cannot be.
static void test_drum_factory_takes_a_drawn_sound_in_one_line()
{
    Run r;
    r.ok("project new " + freshSong("drawn") + " --bpm 120");
    r.ok("clip add --instrument drumfactory --at 0 --length 4");          // ch_2 dv_1, pt_1
    r.ok("clip add --instrument pulsar --at 0 --length 4");                // ch_3 dv_2
    std::vector<float> mono;
    double rate = 0.0;
    assert(r.svc.deviceSample("dv_1", mono, rate) && mono.size() == 43200 && rate == 48000.0); // its own first kick
    std::vector<float> sine(24000);
    for (size_t i = 0; i < sine.size(); ++i) sine[i] = (float)(0.8 * std::sin(2 * M_PI * 110.0 * i / 48000.0));
    const std::string data = arstro::encodePcm16(sine);
    assert(contains(r.no("device draw dv_2 --data " + data), "plays no drawn sound"));
    assert(contains(r.no("device draw dv_1 --data abc$"), "--data must be the sound"));
    assert(contains(r.no("device draw dv_1 --data " + data + " --rate 10"), "--rate must be"));
    assert(contains(r.no("device draw dv_9 --data " + data), "no device"));
    r.ok("device draw dv_1 --data " + data + " --root 45");
    assert(contains(r.svc.output(), "-dv_1-drawn-1.wav") && r.ok("get dv_1.root") == "45.0\n");
    assert(contains(r.ok("get dv_1.sample"), "-dv_1-drawn-1.wav"));
    // played from its root: A2 is the drawing, A3 an octave up
    r.ok("notes add pt_1 \"A2@0:1:127 A3@1:1:127\"");
    const std::string out = scratch() + "/drawn.wav";
    r.ok("render --out " + out + " --to 2 --bits 32f");
    const auto y = r.fake.written[out][0];
    auto pitch = [&](int a, int b) {
        double first = -1, last = -1;
        int n = 0;
        for (int i = a + 1; i < b; ++i)
            if (y[(size_t)i - 1] < 0 && y[(size_t)i] >= 0) { const double t = (i - 1) + y[(size_t)i - 1] / (y[(size_t)i - 1] - y[(size_t)i]); if (first < 0) first = t; last = t; ++n; }
        return n > 1 ? 48000.0 * (n - 1) / (last - first) : 0.0;
    };
    std::printf("    drawn at 110 Hz, root A2: beat 1 %.3f Hz, beat 2 (A3) %.3f Hz\n", pitch(2000, 20000), pitch(26000, 44000));
    assert(std::fabs(pitch(2000, 20000) - 110.0) < 0.05 && std::fabs(pitch(26000, 44000) - 220.0) < 0.1);
    // the next drawing is a new file — the one a past state names is never overwritten — and one undo is the whole draw
    r.ok("device draw dv_1 --data " + data + " --root 40");
    assert(contains(r.svc.output(), "-dv_1-drawn-2.wav") || contains(r.svc.output(), "-dv_1-drawn-1.wav")); // the fake writer makes no file
    r.ok("undo");
    assert(r.ok("get dv_1.root") == "45.0\n");
    pass("Drum Factory (R-INST-15): its own sound read; a drawn one given by ONE `device draw` line, kept beside the song, played in tune from its root (110 / 220 Hz); one undo; refused naming why for another device, bad data, a bad rate, no device");
}

static void test_every_instrument_drops_as_one_line_and_sounds()
{
    // R-INST-7…11, law 1: every instrument the DSP library's registry describes is one here with no code of its own —
    // dropped as ONE line, a note in its pattern (a kit's first named key), a render that sounds; one that takes a
    // sound given one first
    const std::string dir = scratch(), cycle = dir + "/any-sound.wav";
    std::vector<float> tone(24000);
    for (size_t i = 0; i < tone.size(); ++i) tone[i] = (float)(0.6 * std::sin(2 * M_PI * 220.0 * (double)i / 48000.0));
    int played = 0;
    for (const auto &t : arstro::DeviceRegistry::types())
    {
        if (t.kind != arstro::DeviceKind::Instrument) continue;
        Run r;
        r.fake.written[cycle] = {tone, tone};
        r.ok("project new " + freshSong("every-" + t.name) + " --bpm 120");
        r.ok("clip add --instrument " + t.name + " --at 0 --length 4");
        if (t.takesSample) r.ok("set dv_1.sample=" + cycle);
        const int key = t.noteNames.empty() ? 60 : t.noteNames.front().first;
        r.ok("notes add pt_1 \"" + std::to_string(key) + "@0:1\"");
        const std::string out = dir + "/every-" + t.name + ".wav";
        r.ok("render --out " + out + " --to 4 --bits 32f");
        float peak = 0;
        for (float x : r.fake.written[out][0]) peak = std::max(peak, std::fabs(x));
        std::printf("    %-10s %s: peak %.3f\n", t.name.c_str(), t.label.c_str(), peak);
        assert(peak > 0.01f);
        ++played;
    }
    assert(played >= 3); // however many the catalog offers (R-INST-16's limit is withdrawn): Pulsar, Drum Factory, Grand, …
    pass("every instrument (R-INST-7…11, law 1): each the DSP library's registry describes drops as one line and sounds, with no code here");
}

static void test_a_vca_moves_its_members()
{
    // R-MIX-19 (Round 13, part 1): a VCA — a strip of kind vca with no sound — adds its dB to the strips that follow
    // it, mutes and solos them; each shown sample-exact against the same thing done on the member itself
    const std::string dir = scratch(), song = freshSong("vca");
    Run r;
    r.ok("project new " + song + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 4");                 // ch_2
    r.ok("notes add pt_1 \"C4@0:2 E4@2:2\"");
    r.ok("clip add --instrument pulsar --at 0 --length 4");                 // ch_3
    r.ok("notes add pt_2 \"G3@0:4\"");
    assert(r.ok("strip add --kind vca --name Synths") == "ch_4\n");
    int k = 0;
    auto render = [&]() {
        const std::string out = dir + "/vca-" + std::to_string(k++) + ".wav";
        r.ok("render --out " + out + " --to 4 --bits 32f");
        return r.fake.written[out];
    };
    auto same = [](const std::vector<std::vector<float>> &a, const std::vector<std::vector<float>> &b) {
        double worst = 0, peak = 0;
        for (size_t c = 0; c < a.size() && c < b.size(); ++c)
            for (size_t i = 0; i < a[c].size() && i < b[c].size(); ++i)
            {
                worst = std::max(worst, (double)std::fabs(a[c][i] - b[c][i]));
                peak = std::max(peak, (double)std::fabs(a[c][i]));
            }
        return a.size() == b.size() && !a.empty() && a[0].size() == b[0].size() && peak > 0.01 && worst < 1e-6;
    };
    const auto plain = render();
    // ch_2 follows the VCA at −6 dB: as ch_2 at −6 itself
    r.ok("set ch_2.vca=Synths ch_4.gain=-6");
    assert(r.ok("get ch_2.vca") == "ch_4\n" && r.ok("get ch_3.vca") == "none\n");
    const auto viaVca = render();
    r.ok("set ch_2.vca=none ch_2.gain=-6");
    assert(same(viaVca, render()));
    // its mute mutes it; its solo solos it — as the member's own would
    r.ok("set ch_2.gain=0 ch_2.vca=ch_4 ch_4.gain=0 ch_4.mute=true");
    const auto vcaMuted = render();
    r.ok("set ch_4.mute=false ch_2.mute=true");
    assert(same(vcaMuted, render()));
    r.ok("set ch_2.mute=false ch_4.solo=true");
    const auto vcaSoloed = render();
    r.ok("set ch_4.solo=false ch_2.solo=true");
    assert(same(vcaSoloed, render()));
    r.ok("set ch_2.solo=false");
    assert(same(plain, render()));                                         // at 0 dB, unmuted: no change at all
    // a member whose gain is a formula: the VCA's dB after it — as the two summed, set plainly
    r.ok("set ch_2.gain=\"=-3\" ch_4.gain=-6");
    const auto bound = render();
    r.ok("set ch_2.gain=-9 ch_2.vca=none");
    assert(same(bound, render()));
    r.ok("set ch_2.vca=ch_4 ch_2.gain=0");
    // the .slp: the VCA its own line, the member says whom it follows
    r.ok("project save");
    std::ifstream f(song);
    std::stringstream ss;
    ss << f.rdbuf();
    assert(contains(ss.str(), "kind=vca") && contains(ss.str(), "vca=ch_4"));
    r.ok("project open " + song);
    assert(r.ok("get ch_2.vca") == "ch_4\n" && r.ok("get ch_4.gain") == "-6.0\n");
    // what a VCA has not, refused naming why
    assert(contains(r.no("strip add --kind vca --out master"), "a VCA carries no sound — it has no output"));
    r.ok("plugins scan");                                                   // an effect to try: another maker's (R-INST-16: ours are gone)
    assert(contains(r.no("device add ch_4 --plugin \"Air Verb\""), "ch_4 is a VCA — it carries no sound, so it holds no device"));
    assert(contains(r.no("send add ch_4 --to master"), "a VCA — it carries no sound"));
    assert(contains(r.no("route ch_2 --to ch_4"), "a VCA — it carries no sound: it moves its members' faders"));
    for (const auto &st : r.svc.model().strips) // nor does any picker offer one, nor does it offer anywhere
        assert(std::find(st.targets.begin(), st.targets.end(), "ch_4") == st.targets.end() && (st.id != "ch_4" || st.targets.empty()));
    assert(contains(r.no("set ch_4.pan=0.5"), "ch_4 is a VCA — it carries no sound: it has a gain, a mute and a solo"));
    assert(contains(r.no("set ch_2.vca=ch_3"), "ch_3 is a instrument strip, not a VCA") || contains(r.no("set ch_2.vca=ch_3"), "not a VCA"));
    assert(contains(r.no("set ch_4.vca=ch_4"), "a VCA follows no VCA"));
    assert(contains(r.no("set ch_4.gain=\"=-3\""), "a VCA's gain is a value for now"));
    assert(contains(r.no("auto create ch_4.gain"), "a VCA's gain is not automated yet"));
    assert(contains(r.no("strip freeze ch_4"), "nothing to freeze or bounce") && contains(r.no("strip bounce ch_4"), "nothing to freeze or bounce"));
    assert(contains(r.no("clip add --strip ch_4 --at 0 --length 1"), "ch_4"));
    // live: a member's OWN fader moved while playing carries its VCA's dB too (it once sent its own gain alone) —
    // heard as loud as the same settings rendered
    r.ok("set ch_3.mute=true ch_2.gain=-6 ch_4.gain=-20");
    r.ok("set dv_1.osc1.wave=sine dv_1.voice.phase=reset dv_1.voice.drift=0"); // a steady sound: a peak is a level
    r.ok("notes add pt_1 \"C3@0:4\"");
    r.fake.capture->frames = 0;
    r.ok("transport play --from 0");
    waitFrames(r, 24000);
    r.ok("set ch_2.gain=0");
    const long long mark = r.fake.capture->frames.load();
    waitFrames(r, mark + 24000);
    r.ok("transport stop");
    const float heard = peakOf(r.fake.capture->sink, 2 * (size_t)(mark + 4800), 2 * (size_t)47000); // before beat 2: E4 begins there
    const auto offline = render();
    const float should = peakOf(offline[0], 24000 + 4800, 48000);
    std::printf("    a member's fader moved live under a −20 dB VCA: heard %.4f, rendered %.4f\n", heard, should);
    assert(should > 0.001f && std::fabs(20.0 * std::log10(heard / should)) < 1.5);
    r.ok("set ch_3.mute=false ch_2.gain=0 ch_4.gain=-6");
    // the VCA deleted: its members their own again, one edit
    r.ok("strip delete ch_4");
    assert(r.ok("get ch_2.vca") == "none\n");
    r.ok("undo");
    assert(r.ok("get ch_2.vca") == "ch_4\n");
    pass("a VCA (R-MIX-19): its dB added to its members (as set on the member, sample-exact — a formula member too), its mute and solo theirs; the .slp; refusals for what it has not; deleted, its members their own (one undo)");
}

static void test_a_vca_moves_its_members_live()
{
    // R-MIX-19 (Round 13, part 2): while playing, the VCA's fader moves its members at once — no engine rebuilt
    // (transport.swaps stays); its mute too; a member whose gain is a formula has its offset in the engine's bind, so
    // then the move rebuilds (swaps counts it). The model: whom a strip follows, the dB that adds, whom a VCA moves
    const std::string dir = scratch();
    Run r;
    r.ok("project new " + freshSong("vca-live") + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 8");                 // ch_2: a held note
    r.ok("notes add pt_1 \"C3@0:8\"");
    r.ok("clip add --instrument pulsar --at 0 --length 8");                 // ch_3, muted throughout
    r.ok("notes add pt_2 \"G3@0:8\"");
    r.ok("strip add --kind vca --name Synths");                            // ch_4
    r.ok("set ch_2.vca=ch_4 ch_4.gain=-20 ch_3.mute=true");
    for (const auto &st : r.svc.model().strips)
    {
        if (st.id == "ch_2") assert(st.vca == "ch_4" && st.vcaGain == -20.0);
        if (st.id == "ch_3") assert(st.vca.empty() && st.vcaGain == 0.0);
        if (st.id == "ch_4") assert(st.kind == "vca" && st.members == std::vector<std::string>{"ch_2"});
    }
    auto swaps = [&] { r.ok("wait 0.02"); return r.svc.model().transport.swaps; };
    r.fake.capture->frames = 0;
    r.ok("transport play --from 0");
    waitFrames(r, 24000);
    assert(swaps() == 0);
    r.ok("set ch_4.gain=0");                                               // the VCA's fader: its member moves
    long long mark = r.fake.capture->frames.load();
    waitFrames(r, mark + 24000);
    const float heard = peakOf(r.fake.capture->sink, 2 * (size_t)(mark + 4800), 2 * (size_t)(mark + 24000));
    assert(swaps() == 0);                                                  // carried live: no engine rebuilt
    r.ok("set ch_4.mute=true");                                            // its mute: its member silent, live
    mark = r.fake.capture->frames.load();
    waitFrames(r, mark + 12000);
    const float muted = peakOf(r.fake.capture->sink, 2 * (size_t)(mark + 4800), 2 * (size_t)(mark + 12000));
    assert(swaps() == 0);
    r.ok("set ch_4.mute=false");
    r.ok("set ch_2.gain=\"=-3\"");                                         // a formula: compiled (a rebuild)
    const int before = swaps();
    r.ok("set ch_4.gain=-6");                                              // its offset is the engine's bind: rebuilt
    const int after = swaps();
    r.ok("transport stop");
    r.ok("set ch_2.gain=0 ch_4.gain=0 ch_4.mute=false");
    const std::string out = dir + "/vca-live.wav";
    r.ok("render --out " + out + " --to 2 --bits 32f");
    const float should = peakOf(r.fake.written[out][0], 24000 + 4800, 48000);
    std::printf("    the VCA to 0 dB live: heard %.4f (rendered %.4f), no rebuild; muted %.2g; a bound member: %d → %d rebuilds\n", heard, should, muted, before, after);
    assert(should > 0.001f && std::fabs(20.0 * std::log10(heard / should)) < 1.5 && muted < 1e-4f && after == before + 1);
    pass("a VCA live (R-MIX-19): its fader moves its member at once with no engine rebuilt (transport.swaps), its mute too; a bound member's offset rebuilds; the model says whom a strip follows, the dB it adds, whom a VCA moves");
}

static void test_per_strip_tools()
{
    // R-MIX-20 (Round 14, part 1): a strip's phase and width — after its rack, before its fader — each against its
    // formula, sample-exact; solo-safe on a bus; the mono check the listener's, never the render's
    const std::string dir = scratch();
    Run r;
    r.ok("project new " + freshSong("tools") + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 4");                 // ch_2
    r.ok("notes add pt_1 \"C4@0:2 E4@2:2\"");
    r.ok("set dv_1.reverb.on=on");                                          // Pulsar's own reverb: L and R apart
    int k = 0;
    auto render = [&]() {
        const std::string out = dir + "/tools-" + std::to_string(k++) + ".wav";
        r.ok("render --out " + out + " --to 4 --bits 32f");
        return r.fake.written[out];
    };
    const auto plain = render();
    // phase: the same sound, negated
    r.ok("set ch_2.phase=on");
    assert(r.ok("get ch_2.phase") == "on\n");
    const auto inverted = render();
    r.ok("set ch_2.phase=off");
    // width 0: one channel; 200: the side doubled, the mid kept
    r.ok("set ch_2.width=0");
    const auto mono = render();
    r.ok("set ch_2.width=200");
    const auto wide = render();
    r.ok("set ch_2.width=100");
    assert(plain == render());                                              // back at its defaults: untouched, to the bit
    double neg = 0, lr = 0, side = 0, mid = 0, apart = 0;
    for (size_t i = 0; i < plain[0].size(); ++i)
    {
        const double L = plain[0][i], R = plain[1][i];
        neg = std::max(neg, std::fabs(inverted[0][i] + L) + std::fabs(inverted[1][i] + R));
        lr = std::max(lr, (double)std::fabs(mono[0][i] - mono[1][i]));
        side = std::max(side, std::fabs((wide[0][i] - wide[1][i]) - 2.0 * (L - R)));
        mid = std::max(mid, std::fabs((wide[0][i] + wide[1][i]) - (L + R)));
        apart = std::max(apart, std::fabs(L - R));
    }
    std::printf("    phase off by %.2g; width 0: L − R %.2g; width 200: side off by %.2g, mid by %.2g (L and R %.3f apart)\n", neg, lr, side, mid, apart);
    assert(apart > 0.01 && neg < 1e-6 && lr < 1e-6 && side < 1e-6 && mid < 1e-6);
    // solo-safe: a bus's own; a solo leaves it audible; refused on a line that is not a bus
    r.ok("strip add --kind bus --name Verb");                               // ch_3
    r.ok("strip add --kind audio --name Empty");                            // ch_4
    r.ok("set ch_4.solo=true");
    auto audible = [&](const std::string &id) {
        for (const auto &st : r.svc.model().strips)
            if (st.id == id) return st.audible;
        return false;
    };
    assert(!audible("ch_3"));
    r.ok("set ch_3.soloSafe=true");
    assert(audible("ch_3") && r.ok("get ch_3.soloSafe") == "true\n");
    r.ok("set ch_4.solo=false");
    assert(contains(r.no("set ch_2.soloSafe=true"), "solo-safe is a bus's"));
    assert(contains(r.no("set ch_2.width=250"), "width (%)"));
    assert(contains(r.no("set ch_2.phase=maybe"), "phase is on or off"));
    // the mono check: the speakers folded; the render never
    r.ok("set ch_2.pan=-1 ch_2.width=100");
    r.ok("transport mono on");
    assert(r.svc.model().transport.mono);
    r.fake.capture->frames = 0;
    r.ok("transport play --from 0");
    waitFrames(r, 48000);
    r.ok("transport stop");
    const auto &sink = r.fake.capture->sink;
    double foldOff = 0, heard = 0;
    for (size_t i = 0; i + 1 < sink.size(); i += 2)
    {
        foldOff = std::max(foldOff, (double)std::fabs(sink[i] - sink[i + 1]));
        heard = std::max(heard, (double)std::fabs(sink[i]));
    }
    const auto rendered = render();
    double rightInRender = 0;
    for (float v : rendered[1]) rightInRender = std::max(rightInRender, (double)std::fabs(v));
    assert(r.svc.model().transport.mono);                                   // a stop keeps the listener's choice
    r.ok("transport mono off");
    std::printf("    mono check: the speakers' L − R %.2g (heard %.3f); the render's right, hard left: %.2g\n", foldOff, heard, rightInRender);
    assert(heard > 0.01 && foldOff == 0.0 && rightInRender < 1e-6);
    pass("per-strip tools (R-MIX-20): phase the sound negated, width 0 one channel, 200 the side doubled — sample-exact, untouched at their defaults; solo-safe a bus's; the mono check the speakers', never the render's");
}

static void test_versions_of_a_song()
{
    // R-VER-1…4 (Round 15, part 2): a version made and opened in one line; an edit on it stored as what it changes, main
    // untouched; every version renders by name, whichever is open; opened while playing, it is heard; opening is a step
    // of the history, not an unsaved change; the file opens on main; freeze refuses an edit; thaw, revert, rebase,
    // delete; the names checked; the model says it all
    const std::string dir = scratch(), song = freshSong("versions");
    Run r;
    r.ok("project new " + song + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 8");                 // ch_2, ac_1
    r.ok("notes add pt_1 \"C3@0:8 G3@0:8\"");
    r.ok("project save");
    int k = 0;
    auto render = [&](const std::string &extra) {
        const std::string out = dir + "/versions-" + std::to_string(k++) + ".wav";
        r.ok("render --out " + out + " --to 4 --bits 32f" + extra);
        return r.fake.written[out];
    };
    auto peak = [](const std::vector<std::vector<float>> &x) { return peakOf(x[0], 0, x[0].size()); };
    const auto mainSound = render("");
    assert(r.ok("version new Instrumental --open") == "vr_1\n");
    assert(r.svc.model().version == "vr_1" && r.svc.model().versions.size() == 1 && r.svc.model().versions[0].base == "main");
    r.ok("set ch_2.mute=true");
    assert(r.ok("version diff Instrumental") == "#vset node=ch_2 mute=true\n" && r.svc.model().versions[0].changes == 1);
    const auto instrumental = render("");                                   // the open one
    const auto mainByName = render(" --version main");
    r.ok("version open main");
    assert(r.svc.model().version == "main" && !r.strip("ch_2")->mute);
    assert(render(" --version Instrumental") == instrumental && mainByName == mainSound);
    std::printf("    main's peak %.3f; Instrumental's %.3f\n", peak(mainSound), peak(instrumental));
    assert(peak(mainSound) > 0.01 && peak(instrumental) == 0.0);

    // main moves on: the version inherits the gain live and keeps its own mute
    r.ok("set ch_2.gain=-6");
    r.ok("version open vr_1");
    assert(r.strip("ch_2")->mute && r.strip("ch_2")->gain == -6.0);
    // opening is a step of the history — undo goes back to main — and not an unsaved change
    r.ok("undo");
    assert(r.svc.model().version == "main");
    r.ok("redo");
    assert(r.svc.model().version == "vr_1");
    r.ok("project save");
    r.ok("version open main");
    assert(!r.svc.model().dirty);
    {
        Run q; // the file: main first, as it was; the song opens on main
        q.ok("project open " + song);
        assert(q.svc.model().version == "main" && !q.strip("ch_2")->mute && q.strip("ch_2")->gain == -6.0);
        assert(q.svc.model().versions.size() == 1 && q.svc.model().versions[0].name == "Instrumental");
    }

    // opened while playing: heard — the engine rebuilt to the version, silent a block on
    r.fake.capture->frames = 0;
    r.ok("transport play --from 0");
    waitFrames(r, 24000);
    const auto &sink = r.fake.capture->sink;
    assert(peakOf(sink, 2 * 12000, 2 * 24000) > 0.01);
    r.ok("version open Instrumental");
    const long long mark = r.fake.capture->frames.load();
    waitFrames(r, mark + 24000);
    const float after = peakOf(sink, 2 * (size_t)(mark + 12000), 2 * (size_t)(mark + 24000));
    r.ok("transport stop");
    std::printf("    opened while playing: %.3g a quarter-second on\n", after);
    assert(after == 0.0f);

    // frozen: read-only, and main's later work does not reach it; thawed, it does; revert drops the mute
    r.ok("version freeze Instrumental");
    r.ok("version open main");
    r.ok("set ch_2.gain=-12");
    r.ok("version open Instrumental");
    assert(r.strip("ch_2")->gain == -6.0 && r.svc.model().versions[0].frozen);
    const std::string why = r.no("set ch_2.pan=0.5");
    assert(contains(why, "version Instrumental is frozen") && contains(why, "version thaw vr_1"));
    assert(contains(r.no("transport record"), "is frozen"));
    r.ok("set vr_1.name=Instr");                                            // the version itself: not a change of it
    r.ok("set vr_1.name=Instrumental");
    r.ok("version thaw Instrumental");
    assert(r.strip("ch_2")->gain == -12.0 && r.strip("ch_2")->mute);
    r.ok("revert ch_2.mute");
    assert(!r.strip("ch_2")->mute && r.ok("version diff vr_1") == "no changes — Instrumental is its base as it is\n");
    assert(contains(r.no("revert ch_2.mute"), "no override on `ch_2.mute`"));

    // dangling: the version moves a clip main then deletes — named, kept, pruned by rebase
    r.ok("set ac_1.at=2");
    r.ok("version open main");
    r.ok("clip delete ac_1");
    assert(r.svc.model().versions[0].dangling == 1 && contains(r.ok("version list"), "1 dangling"));
    assert(r.ok("version rebase vr_1 --dry-run") == "dangling: #vset node=ac_1 at=2.0\n" && r.svc.model().versions[0].dangling == 1);
    r.ok("version rebase vr_1");
    assert(r.svc.model().versions[0].dangling == 0);

    // a version of a version; the tree; names; delete refused while one is based on it
    assert(r.ok("version new Radio --base Instrumental") == "vr_2\n" && r.svc.model().version == "main");
    const std::string tree = r.ok("version list");
    assert(contains(tree, "main  ← open\n") && contains(tree, "\n  vr_1 Instrumental · ") && contains(tree, "\n    vr_2 Radio · 0 changes"));
    assert(contains(r.no("version delete Instrumental"), "the base of Radio"));
    assert(contains(r.no("version new Radio"), "already a version `Radio`"));
    assert(contains(r.no("version new main"), "`main` is the song itself"));
    assert(contains(r.no("set vr_2.name=Instrumental"), "two versions are called `Instrumental`"));
    assert(contains(r.no("set vr_2.colour=3"), "its field is `name`"));
    r.ok("set vr_2.name=\"Radio edit\"");
    assert(r.svc.model().versions[1].name == "Radio edit");
    assert(contains(r.no("version open Nope"), "no version `Nope`") && contains(r.no("revert ch_2.mute"), "main is the song itself"));
    assert(contains(r.no("render --out " + dir + "/x.wav --version Nope"), "no version `Nope`"));
    r.ok("version delete vr_2");
    r.ok("version delete Instrumental");
    assert(r.svc.model().versions.empty());
    pass("versions through the service (R-VER-1…4): made and opened in one line, an edit stored as ONE change; each renders by name whichever is open; opened while playing, heard; opening a history step, not an unsaved change; the file opens on main; frozen refuses; thaw, revert, rebase, delete; names checked");
}

static void test_collect_and_relink()
{
    // R-COLLECT-1 (Round 16, part 1): what the song names — main and every version, a drum's sound too — listed;
    // collected into Samples/ as ONE edit (two files of one name kept apart, a drum's sound, a version's own
    // clip, a missing file named and left); a dry run changes nothing and leaves the song saved (D-23); relinked by a
    // folder search, by a file, one clip; missing[] says what is gone; Collect and Save is one line
    const std::string root = scratch() + "/collect";
    std::error_code ec;
    fs::remove_all(root, ec);
    for (const char *d : {"/song", "/lib/a", "/lib/b", "/lib/Keys/samples", "/found/deep"}) fs::create_directories(root + d);
    auto put = [](const std::string &path, const std::string &bytes) { std::ofstream(path, std::ios::binary) << bytes; };
    auto slurp = [](const std::string &path) {
        std::ifstream f(path, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    };
    put(root + "/lib/a/kick.wav", "KICK-A");
    put(root + "/lib/b/kick.wav", "KICK-B");
    put(root + "/lib/snare.wav", "SNARE");
    put(root + "/lib/hat.wav", "HAT");
    put(root + "/lib/Keys/drum.wav", "DRUM");
    put(root + "/found/deep/hat.wav", "HAT, FOUND");
    fs::create_directories(root + "/song/Samples");
    put(root + "/song/Samples/kick.wav", "SOMEONE ELSE'S KICK");            // in the way: never written over
    const std::string song = root + "/song/Collect.slp";
    Run r;
    r.ok("project new " + song + " --bpm 120");
    r.ok("clip add --instrument drumfactory --at 0 --length 4");            // ch_2, dv_1: a drum with its sound
    r.ok("set dv_1.sample=" + root + "/lib/Keys/drum.wav");
    r.ok("clip add --src " + root + "/lib/a/kick.wav --at 0");              // ac_2
    r.ok("clip add --src " + root + "/lib/b/kick.wav --at 4");              // ac_3: another file of that name
    r.ok("version new Alt --open");
    r.ok("clip add --src " + root + "/lib/snare.wav --at 8");               // Alt's own: ac_4
    r.ok("version open main");
    r.ok("clip add --src " + root + "/lib/hat.wav --at 12");                // ac_5 — then the file goes
    fs::remove(root + "/lib/hat.wav");
    r.ok("project save");
    const std::string files = r.ok("project files");
    std::printf("%s", files.c_str());
    assert(contains(files, root + "/lib/a/kick.wav  \xC2\xB7 outside  \xC2\xB7 ac_2") && contains(files, "drum.wav  \xC2\xB7 outside  \xC2\xB7 dv_1"));
    assert(contains(files, "snare.wav  \xC2\xB7 outside  \xC2\xB7 vr_1:ac_4") && contains(files, "hat.wav  \xC2\xB7 missing  \xC2\xB7 ac_5"));
    assert(r.ok("project files --missing") == root + "/lib/hat.wav  \xC2\xB7 missing  \xC2\xB7 ac_5\n");
    const auto &missing = r.svc.model().missing;
    assert(missing.size() == 1 && missing[0].path == root + "/lib/hat.wav" && missing[0].users == std::vector<std::string>{"ac_5"});

    // a dry run: says it, copies nothing, changes nothing — the song stays saved; a rebase's dry run too (D-23)
    const std::string dry = r.ok("project collect --dry-run");
    assert(contains(dry, "would collect 4 files into Samples/:") && !fs::exists(root + "/song/Samples/kick 2.wav") && !r.svc.model().dirty);
    r.ok("version rebase Alt --dry-run");
    assert(!r.svc.model().dirty && r.ok("history").find("rebase") == std::string::npos);

    const std::string out = r.ok("project collect");
    std::printf("%s", out.c_str());
    assert(contains(out, "collected 4 files into Samples/:") && contains(out, "\xE2\x86\x92 Samples/kick 2.wav") && contains(out, "\xE2\x86\x92 Samples/kick 3.wav"));
    assert(contains(out, "drum.wav \xE2\x86\x92 Samples/drum.wav"));
    assert(contains(out, "missing \xE2\x80\x94 relink them") && contains(out, "hat.wav \xE2\x80\x94 ac_5"));
    assert(slurp(root + "/song/Samples/kick.wav") == "SOMEONE ELSE'S KICK");
    assert(slurp(root + "/song/Samples/kick 2.wav") == "KICK-A" && slurp(root + "/song/Samples/kick 3.wav") == "KICK-B");
    assert(slurp(root + "/song/Samples/drum.wav") == "DRUM" && slurp(root + "/song/Samples/snare.wav") == "SNARE");
    const Project *p = r.svc.project();
    assert(p->clip("ac_2")->src == "Samples/kick 2.wav" && p->clip("ac_3")->src == "Samples/kick 3.wav" && p->rack("ch_2")->devices[0].sample == "Samples/drum.wav");
    r.ok("version open Alt");
    assert(r.svc.project()->clip("ac_4")->src == "Samples/snare.wav" && r.svc.project()->clip("ac_2")->src == "Samples/kick 2.wav");
    r.ok("version open main");
    assert(contains(r.ok("project collect"), "nothing to collect")); // again: all in the folder
    r.ok("undo");                                                     // the empty collect
    r.ok("undo");                                                     // opening main
    r.ok("undo");                                                     // opening Alt
    r.ok("undo");                                                     // the collect: one step, the copies stay
    assert(r.svc.project()->clip("ac_2")->src == root + "/lib/a/kick.wav" && fs::exists(root + "/song/Samples/kick 2.wav"));
    r.ok("redo");
    assert(r.svc.project()->clip("ac_2")->src == "Samples/kick 2.wav");

    // relink: a folder searched for what is missing; a file pointed elsewhere, across versions; one clip
    const std::string found = r.ok("project relink --folder " + root + "/found");
    assert(contains(found, "relinked 1 of 1 missing file:") && r.svc.model().missing.empty());
    assert(r.svc.project()->clip("ac_5")->src == root + "/found/deep/hat.wav"); // outside the folder: absolute, as ever
    r.ok("project relink Samples/snare.wav --to " + root + "/lib/snare.wav");
    r.ok("version open Alt");
    assert(r.svc.project()->clip("ac_4")->src == root + "/lib/snare.wav");
    r.ok("clip relink ac_2 " + root + "/lib/b/kick.wav");                // the open version's change
    assert(contains(r.ok("version diff Alt"), "#vset node=ac_2 src=" + root + "/lib/b/kick.wav"));
    r.ok("version open main");
    assert(r.svc.project()->clip("ac_2")->src == "Samples/kick 2.wav");
    assert(contains(r.no("project relink nothing.wav --to " + root + "/lib/snare.wav"), "names no file nothing.wav"));
    assert(contains(r.no("project relink \"Samples/kick 2.wav\" --to " + root + "/nowhere.wav"), "cannot read"));
    assert(contains(r.no("clip relink ac_2 " + root + "/nowhere.wav"), "cannot read"));
    assert(contains(r.no("clip relink ac_2 " + root + "/lib/snare.wav --take 1"), "has 0 takes"));
    assert(contains(r.no("clip relink ac_1 " + root + "/lib/snare.wav"), "plays notes"));
    assert(contains(r.no("project relink"), "--folder <dir>"));

    // Collect and Save: ONE line — collected, and saved
    r.ok("clip add --src " + root + "/lib/snare.wav --at 16");
    assert(r.svc.model().dirty);
    assert(contains(r.ok("project collect --save"), "Samples/snare.wav \xE2\x80\x94 already there")); // the same bytes: reused
    assert(!r.svc.model().dirty && contains(slurp(song), "src=Samples/snare.wav"));
    pass("collect and relink (R-COLLECT-1): every file named, every version's too, listed; collected into Samples/ as ONE edit — two kick.wav kept apart and a stranger's left alone, the same bytes reused, a drum's sound, a version's own clip, the missing named; a dry run changes nothing (D-23); relinked by a folder, a file, a clip; missing[]; Collect and Save one line");
}

static void test_the_session_grid()
{
    // R-LAUNCH-1 (Round 17, part 1): scenes and slots — made, named, placed, moved, deleted, each ONE edit; a slot of a
    // pattern, of a clip's pattern, of a file; its loop's length resolved in the model; refusals naming why; a strip's
    // slots go with it; a pattern a slot plays is not deleted from under it; launchQuantize; on a version, its own
    Run r;
    r.ok("project new " + freshSong("session") + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 4");                 // ch_2, pt_1, ac_1
    r.ok("pattern new --name Fill --length 2");                            // pt_2
    r.ok("clip add --src " + scratch() + "/loop.wav --at 0");              // ch_3 (audio), ac_2
    r.ok("strip add --kind bus --name Verb");                              // ch_4
    assert(r.ok("scene add Verse") == "sc_1\n" && r.ok("scene add Drop") == "sc_2\n" && r.ok("scene add Intro --at 0") == "sc_3\n");
    const auto &m = r.svc.model();
    assert(m.scenes.size() == 3 && m.scenes[0].name == "Intro" && m.scenes[1].name == "Verse" && m.scenes[2].order == 2);
    assert(r.ok("slot add sc_1 ch_2 --pattern pt_1") == "sl_1\n");
    assert(r.ok("slot add sc_2 ch_2 --pattern pt_2 --length 8") == "sl_2\n");
    assert(r.ok("slot add sc_1 ch_3 --clip ac_2") == "sl_3\n");
    assert(r.ok("slot add sc_2 ch_3 --src " + scratch() + "/loop.wav") == "sl_4\n");
    assert(m.slots.size() == 4 && m.slots[0].id == "sl_1" && m.slots[0].length == 4.0); // the pattern's, not set
    const SlotModel *fill = nullptr;
    for (const auto &x : m.slots)
        if (x.id == "sl_2") fill = &x;
    assert(fill && fill->length == 8.0 && fill->scene == "sc_2" && fill->pattern == "pt_2");
    assert(contains(r.no("slot add sc_1 ch_2 --pattern pt_2"), "a cell holds one"));
    assert(contains(r.no("slot add sc_3 ch_4 --pattern pt_1"), "ch_4 is a bus strip"));
    assert(contains(r.no("slot add sc_3 ch_3 --pattern pt_1"), "plays notes, but ch_3 is an audio strip"));
    assert(contains(r.no("slot add sc_3 ch_2 --pattern pt_1 --src x.wav"), "ONE thing"));
    assert(contains(r.no("slot add sc_9 ch_2 --pattern pt_1"), "no scene sc_9"));
    assert(contains(r.no("slot add sc_3 ch_2 --pattern pt_1 --length 0"), "above 0"));
    r.ok("set sc_2.name=\"The Drop\" sl_1.length=2 sl_1.gain=-6 sl_1.name=Hook");
    assert(r.ok("get sl_1.length") == "2.0\n" && r.ok("get sc_2.name") == "The Drop\n" && m.slots[0].name == "Hook" && m.slots[0].gain == -6.0);
    assert(contains(r.no("set sl_1.colour=2"), "colour") && contains(r.no("set sl_1.length=-1"), "length"));
    r.ok("scene move sc_2 --to 0");
    assert(m.scenes[0].id == "sc_2" && m.scenes[1].id == "sc_3");
    // what the grid plays is held: a pattern a slot plays is not deleted; a strip's slots go with it; a scene's too
    assert(contains(r.no("pattern delete pt_2"), "sl_2"));
    r.ok("clip delete ac_2");
    assert(contains(r.no("strip delete ch_3"), "2 slot(s) of the session grid play through ch_3"));
    r.ok("strip delete ch_3 --with-clips");
    assert(m.slots.size() == 2);
    r.ok("scene delete sc_2");
    assert(m.scenes.size() == 2 && m.slots.size() == 1 && m.slots[0].id == "sl_1");
    r.ok("undo");
    assert(m.scenes.size() == 3 && m.slots.size() == 2); // ONE edit
    // where a launch lands: a bar by default
    assert(r.ok("get project.launchQuantize") == "bar\n" && m.launchQuantize == "bar");
    r.ok("set project.launchQuantize=beat");
    assert(m.launchQuantize == "beat" && contains(r.text(), "launchQuantize = beat"));
    assert(contains(r.no("set project.launchQuantize=sometimes"), "bar, beat or none"));
    // a version's slot is its own node
    r.ok("version new Live --open");
    std::string mine = r.ok("slot add sc_3 ch_2 --pattern pt_2");
    mine.pop_back();
    assert(contains(r.ok("version diff Live"), "#aslot id=" + mine + " scene=sc_3 strip=ch_2 pattern=pt_2"));
    pass("the session grid (R-LAUNCH-1): scenes and slots made, named, placed, moved, deleted as ONE edit each; a slot of a pattern, a clip, a file, its loop resolved; refusals by name; a strip's slots go with it; a played pattern held; launchQuantize; a version's own slot");
}

static void test_launching_is_heard()
{
    // R-LAUNCH-1 (Round 17, part 2): a launch lands on the next bar the engine has not rendered — the strip plays its
    // slot, looped, instead of the arrangement; a stop silences it, `launch back` returns it; a scene launches its
    // slots; launched while stopped, the transport starts and it plays at once; the model says what lands and when, and
    // how far through its loop it is; not an edit; never in a render; an engine swap carries it on
    Run r;
    const std::string dir = scratch();
    r.ok("project new " + freshSong("launch") + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 32");                // ch_2, pt_1: the arrangement plays A2 each beat
    r.ok("set pt_1.length=1");
    r.ok("notes add pt_1 \"A2@0:0.5\"");                                   // (a note held across a return is not restarted, as after a seek)
    r.ok("set dv_1.amp.release=10");                                       // a short release: a switch is sharp to measure
    r.ok("pattern new --name Lead --length 1");                            // pt_2: the slot plays F#5
    r.ok("notes add pt_2 \"F#5@0:0.5\"");
    r.ok("scene add Verse");
    r.ok("slot add sc_1 ch_2 --pattern pt_2");                             // sl_1
    r.ok("project save");
    auto tone = [&](size_t from, double hz) { // the speakers' left channel, 0.2 s from frame `from`
        const auto &sink = r.fake.capture->sink;
        double re = 0, im = 0;
        for (size_t i = 0; i < 9600; ++i)
        {
            const double a = 2 * M_PI * hz * (double)i / 48000.0, x = sink[2 * (from + i)];
            re += x * std::cos(a);
            im += x * std::sin(a);
        }
        return std::sqrt(re * re + im * im) / 4800.0;
    };
    r.fake.capture->frames = 0;
    r.ok("transport play --from 0");
    waitFrames(r, 24000);
    assert(r.ok("launch sl_1") == "launched on beat 4.0\n");            // the next bar after what is rendered
    const auto &tr = r.svc.model().transport;
    assert(tr.launched.size() == 1 && tr.launched[0].strip == "ch_2" && !tr.launched[0].session && tr.launched[0].next == "sl_1" &&
           tr.launched[0].at == 4.0);
    waitFrames(r, 96000 + 48000 + 9600);                                    // past beat 4 (sample 96000), and heard
    r.ok("wait 0.05");
    assert(tr.launched[0].session && tr.launched[0].slot == "sl_1" && tr.launched[0].next.empty());
    assert(tr.launched[0].progress >= 0.0 && tr.launched[0].progress < 1.0);
    const double armBefore = tone(48000, 110.0), slotBefore = tone(48000, 740.0), armAfter = tone(96000 + 2400, 110.0),
                 slotAfter = tone(96000 + 2400, 740.0);
    std::printf("    before the bar: A2 %.3f, F#5 %.3f; after: A2 %.3f, F#5 %.3f\n", armBefore, slotBefore, armAfter, slotAfter);
    assert(armBefore > 0.02 && slotBefore < 0.005 && slotAfter > 0.02 && armAfter < 0.005);
    assert(!r.svc.model().dirty);                                           // live: not an edit
    // an edit that rebuilds the engine: the slot plays on through the swap
    const int swaps = tr.swaps;
    r.ok("strip add --kind bus --name Swap");                               // a new strip: the graph rebuilt
    const size_t beatAfter = (size_t)(r.fake.capture->frames.load() / 24000 + 2) * 24000; // a beat's start, after the swap
    waitFrames(r, (long long)beatAfter + 24000);
    r.ok("wait 0.05");
    std::printf("    swaps %d → %d, launched %s, F#5 after the swap %.3f\n", swaps, tr.swaps, tr.launched.empty() ? "-" : tr.launched[0].slot.c_str(),
                tone(beatAfter + 1200, 740.0));
    assert(tr.swaps > swaps && tr.launched[0].slot == "sl_1" && tone(beatAfter + 1200, 740.0) > 0.02); // its note on each beat, still
    // a stop: silent from its bar; back: the arrangement from its bar
    const std::string stop = r.ok("launch stop ch_2");
    double stopBeat = 0;
    std::sscanf(stop.c_str(), "stopping on beat %lf", &stopBeat);
    assert(stopBeat > 4.0 && std::fmod(stopBeat, 4.0) == 0.0);
    const size_t stopAt = (size_t)(stopBeat * 24000);
    waitFrames(r, (long long)stopAt + 24000);
    r.ok("wait 0.05");
    assert(tr.launched[0].session && tr.launched[0].slot.empty());
    std::printf("    stopped: F#5 %.4f, A2 %.4f\n", tone(stopAt + 4800, 740.0), tone(stopAt + 4800, 110.0));
    assert(tone(stopAt + 4800, 740.0) < 0.005 && tone(stopAt + 4800, 110.0) < 0.005);
    const std::string back = r.ok("launch back");
    double backBeat = 0;
    std::sscanf(back.c_str(), "back to the arrangement on beat %lf", &backBeat);
    const size_t backAt = (size_t)(backBeat * 24000);
    waitFrames(r, (long long)backAt + 24000);
    r.ok("wait 0.05");
    assert(tr.launched.empty() && tone(backAt + 2400, 110.0) > 0.02);
    // a render is the arrangement: the launch was live
    const std::string out = dir + "/launch-render.wav";
    r.ok("render --out " + out + " --from 4 --to 5 --bits 32f");
    r.ok("transport stop");
    assert(r.svc.model().transport.launched.empty()); // a stop ends the session
    {
        const auto &L = r.fake.written[out][0];
        double re = 0, im = 0;
        for (size_t i = 0; i < 9600; ++i)
        {
            const double a = 2 * M_PI * 740.0 * (double)i / 48000.0;
            re += L[i + 2400] * std::cos(a);
            im += L[i + 2400] * std::sin(a);
        }
        assert(std::sqrt(re * re + im * im) / 4800.0 < 0.005);
    }
    // a scene, launched while stopped: the transport starts and it plays at once
    r.ok("transport seek 8");
    assert(r.ok("launch sc_1") == "launched on beat 8.0\n" && r.svc.model().transport.playing);
    assert(r.svc.model().transport.launched.size() == 1);
    r.ok("transport stop");
    assert(r.svc.model().transport.launched.empty()); // a stop ends the session: the next play is the arrangement
    assert(contains(r.no("launch stop all"), "nothing is playing") && contains(r.no("launch sl_9"), "no slot or scene sl_9"));
    pass("launching is heard (R-LAUNCH-1): on the next bar the engine has not rendered the strip plays its slot, not the arrangement; through an engine swap; a stop silences it, back returns it, each on its bar; the model says what lands and when; not an edit; never in a render; a scene launched while stopped starts the transport");
}

static void test_launches_are_recorded_into_the_arrangement()
{
    // R-LAUNCH-1 (Round 17, part 3): recording with nothing armed records the session — at the stop what each strip
    // played lands as clips on its lane and its own clips under that span give way (cut, a note clip's tail starting into
    // its pattern), as ONE edit; the song then renders exactly what the speakers got; a slot shorter than its pattern lands
    // a clip a loop; refused with nothing armed and no grid
    Run r;
    const std::string dir = scratch();
    r.ok("project new " + freshSong("launch-rec") + " --bpm 120");
    assert(contains(r.no("transport record"), "launch slots of the session grid"));
    r.ok("clip add --instrument pulsar --at 0 --length 32");                // ch_2, pt_1, ac_1: A2 A2 C3, every 3 beats
    r.ok("set pt_1.length=3 dv_1.amp.release=10");
    r.ok("notes add pt_1 \"A2@0:0.5 A2@1:0.5 C3@2:0.5\"");                 // (8 is not a multiple of 3: the tail starts on C3)
    r.ok("pattern new --name Lead --length 1");                            // pt_2: F#5
    r.ok("notes add pt_2 \"F#5@0:0.5\"");
    r.ok("pattern new --name Riff --length 2");                            // pt_3: C5 then E5 — a slot plays its first beat
    r.ok("notes add pt_3 \"C5@0:0.5 E5@1:0.5\"");
    r.ok("scene add Verse");
    r.ok("slot add sc_1 ch_2 --pattern pt_2");                             // sl_1: its pattern's loop
    r.ok("scene add Riff");
    r.ok("slot add sc_2 ch_2 --pattern pt_3 --length 1");                  // sl_2: shorter than its pattern
    r.fake.capture->frames = 0;
    r.ok("transport record --count-in 0");
    waitFrames(r, 24000);
    assert(r.ok("launch sl_1") == "launched on beat 4.0\n");
    waitFrames(r, 5 * 24000);
    assert(r.ok("launch back") == "back to the arrangement on beat 8.0\n");
    waitFrames(r, 9 * 24000 + 4800);
    r.ok("transport stop");
    const Project *p = r.svc.project();
    // the arrangement gave way: A2 to beat 4, again from 8 (into its pattern by 8); F#5's clip between
    const Clip *head = p->clip("ac_1");
    assert(head && head->at == 0.0 && head->length == 4.0);
    const Clip *tail = nullptr, *lead = nullptr;
    for (const auto &c : p->clips)
    {
        if (c.pattern == "pt_1" && c.at == 8.0) tail = &c;
        if (c.pattern == "pt_2") lead = &c;
    }
    assert(tail && tail->offset == 8.0 && tail->length == 24.0 && lead && lead->at == 4.0 && lead->length == 4.0 && lead->offset == 0.0);
    assert(lead->lane == head->lane && contains(r.text(), "offset=8"));    // 8 beats into a 3-beat pattern: its C3 first
    // the song now renders what the speakers got — sample for sample
    const std::string out = dir + "/launch-rec.wav";
    r.ok("render --out " + out + " --to 9 --bits 32f");
    const auto &L = r.fake.written[out][0];
    const auto &sink = r.fake.capture->sink;
    double worst = 0, heard = 0;
    const size_t lag = (size_t)arstro::DeviceRegistry::create("pulsar")->latency(); // heard as played; a render trims it (R-MIX-17)
    for (size_t i = 0; i < 9 * 24000; ++i)
    {
        worst = std::max(worst, (double)std::fabs(L[i] - sink[2 * (i + lag)]));
        heard = std::max(heard, (double)std::fabs(sink[2 * (i + lag)]));
    }
    std::printf("    rendered vs heard over 9 beats: largest difference %.3g (of %.3f)\n", worst, heard);
    assert(heard > 0.05 && worst < 1e-6);
    // ONE edit: one undo takes the recording back whole
    r.ok("undo");
    assert(r.svc.project()->clips.size() == 1 && r.svc.project()->clip("ac_1")->length == 32.0);
    // a slot shorter than its pattern lands a clip a loop, each the pattern's first beat
    r.fake.capture->frames = 0;
    r.ok("transport record --count-in 0 --from 0");
    waitFrames(r, 24000);
    assert(r.ok("launch sl_2") == "launched on beat 4.0\n");
    waitFrames(r, 6 * 24000 + 12000);                                       // three loops: beats 4, 5, 6, and into 7
    r.ok("transport stop");
    int riffs = 0;
    for (const auto &c : r.svc.project()->clips)
        if (c.pattern == "pt_3") { ++riffs; assert(c.length <= 1.0 && c.offset == 0.0); }
    std::printf("    a 1-beat slot of a 2-beat pattern: %d clips\n", riffs);
    assert(riffs >= 3);
    pass("launches recorded (R-LAUNCH-1): nothing armed records the session — the span lands as a clip, the arrangement under it cut (its tail into its pattern), ONE edit; the song renders exactly what the speakers got; a slot shorter than its pattern lands a clip a loop; refused with nothing to record");
}

static void test_per_strip_tools_live()
{
    // R-MIX-20 (Round 14, part 2): while playing, a strip's width and phase move with no engine rebuilt — the width
    // ramped across a block, the polarity crossing through silence across one (no click); solo-safe too. The model
    // says each
    Run r;
    r.ok("project new " + freshSong("tools-live") + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 8");                 // ch_2: held, through its own reverb
    r.ok("notes add pt_1 \"C3@0:8 G3@0:8\"");
    r.ok("set dv_1.reverb.on=on");
    r.ok("strip add --kind bus --name Verb");                               // ch_3
    auto swaps = [&] { r.ok("wait 0.02"); return r.svc.model().transport.swaps; };
    r.fake.capture->frames = 0;
    r.ok("transport play --from 0");
    waitFrames(r, 24000);
    assert(swaps() == 0);
    r.ok("set ch_2.width=0");
    long long mark = r.fake.capture->frames.load();
    waitFrames(r, mark + 12000);
    const auto &sink = r.fake.capture->sink;
    double lr = 0;
    for (size_t i = 2 * (size_t)(mark + 4800); i + 1 < 2 * (size_t)(mark + 12000) && i + 1 < sink.size(); i += 2)
        lr = std::max(lr, (double)std::fabs(sink[i] - sink[i + 1]));
    assert(swaps() == 0);
    r.ok("set ch_2.width=100");
    waitFrames(r, r.fake.capture->frames.load() + 4800);
    // the polarity flipped: no step past what the sound itself takes
    const long long before = r.fake.capture->frames.load();
    r.ok("set ch_2.phase=on");
    waitFrames(r, before + 12000);
    double ownStep = 0, flipStep = 0;
    for (size_t i = 2 * (size_t)(before - 9600) + 2; i < 2 * (size_t)before; i += 2) ownStep = std::max(ownStep, (double)std::fabs(sink[i] - sink[i - 2]));
    for (size_t i = 2 * (size_t)before + 2; i < 2 * (size_t)(before + 12000) && i < sink.size(); i += 2) flipStep = std::max(flipStep, (double)std::fabs(sink[i] - sink[i - 2]));
    assert(swaps() == 0);
    r.ok("set ch_3.soloSafe=true");
    assert(swaps() == 0);
    r.ok("transport stop");
    for (const auto &st : r.svc.model().strips)
    {
        if (st.id == "ch_2") assert(st.phase && st.width == 100.0 && !st.soloSafe);
        if (st.id == "ch_3") assert(st.soloSafe);
    }
    std::printf("    live: width 0 → L − R %.2g; a polarity flip's largest step %.4f (the sound's own %.4f); no rebuild\n", lr, flipStep, ownStep);
    assert(lr == 0.0 && ownStep > 0.001 && flipStep < 1.5 * ownStep);
    pass("per-strip tools live (R-MIX-20): width and phase moved while playing with no rebuild — width 0 one channel exactly, a polarity flip with no click; solo-safe too; the model says each");
}

static void test_freeze_and_bounce()
{
    // R-PERF-3: a strip's own sound frozen beside the song and played instead — the song sounds as it did (to float
    // precision), its fader, pan and send live, its devices idle (an edit there unheard until unfrozen, said by audit);
    // unfreeze, undone; refusals (fed, not frozen, frozen twice); bounce — the same sound as a clip on a new strip
    Run r;
    const std::string song = freshSong("freeze"), dir = scratch();
    r.ok("project new " + song + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 4");
    r.ok("notes add pt_1 \"C4@0:2 E4@1:2 G4@2:2\"");
    const std::string ch = r.clip("ac_1")->track;
    r.ok("clip add --instrument pulsar --at 0 --length 4"); // another strip's clip: no warning of it
    r.ok("set dv_1.chorus.on=on");               // Pulsar's rack; its voice's latency: the file is trimmed to start on time
    r.ok("set " + ch + ".gain=-6 " + ch + ".pan=0.3");
    const std::string verb = firstLine(r.ok("strip add --kind bus --name Verb"));
    r.ok("send add " + ch + " --to " + verb + " --gain -9");
    assert(contains(r.no("strip freeze " + verb), "is fed by"));
    assert(contains(r.no("strip freeze ch_99"), "no strip"));
    assert(contains(r.no("strip unfreeze " + ch), "is not frozen"));
    auto render = [&](const std::string &name) {
        const std::string out = dir + "/" + name + ".wav";
        r.events.clear();
        r.ok("render --out " + out + " --to 6 --bits 32f");
        for (const auto &e : r.events) assert(!contains(e, "cannot be read"));
        return r.fake.written[out];
    };
    auto apart = [](const std::vector<std::vector<float>> &a, const std::vector<std::vector<float>> &b) {
        float worst = a.size() == b.size() && a[0].size() == b[0].size() ? 0.0f : 1e9f;
        for (size_t c = 0; worst < 1e9f && c < a.size(); ++c)
            for (size_t i = 0; i < a[c].size(); ++i) worst = std::max(worst, std::fabs(a[c][i] - b[c][i]));
        return worst;
    };
    const auto before = render("fz-before");
    float peak = 0;
    for (float v : before[0]) peak = std::max(peak, std::fabs(v));
    assert(peak > 0.05f);
    const std::string said = r.ok("strip freeze " + ch);
    const std::string file = "Frozen/Pulsar " + ch + ".wav";
    assert(said == ch + " frozen into " + file + "\n" && r.strip(ch)->frozen == file && contains(r.text(), "frozen=\"" + file + "\""));
    assert(r.fake.written.count(dir + "/" + file) && r.fake.written[dir + "/" + file][0].size() > 96000); // the song and its tail
    const auto frozen = render("fz-frozen");
    std::printf("    frozen against its own work: %.3g apart\n", apart(before, frozen));
    assert(apart(before, frozen) < 1e-6f);                       // the song sounds as it did; fader, pan, send live
    assert(contains(r.no("strip freeze " + ch), "frozen already"));
    // its devices idle: an edit there is kept, not heard — and said
    r.ok("set dv_1.volume=-30");
    assert(apart(render("fz-edited"), frozen) == 0.0f && contains(r.ok("audit"), "frozen: " + ch));
    r.ok("set " + ch + ".gain=-12");                              // its fader is live
    assert(apart(render("fz-fader"), frozen) > 0.01f);
    r.ok("set " + ch + ".gain=-6");
    // unfrozen: its own work again — the edit heard; undone: frozen again
    r.ok("strip unfreeze " + ch);
    assert(r.strip(ch)->frozen.empty() && apart(render("fz-unfrozen"), frozen) > 0.01f);
    const auto unfrozen = render("fz-unfrozen2");
    r.ok("undo");
    assert(r.strip(ch)->frozen == file && apart(render("fz-undone"), frozen) == 0.0f);
    // frozen again: the file rewritten and heard anew (never the decode of the one it replaced)
    r.ok("strip unfreeze " + ch);
    r.ok("strip freeze " + ch);
    assert(apart(render("fz-refrozen"), unfrozen) < 1e-6f);
    r.ok("strip unfreeze " + ch);
    // bounce: its own sound as a clip at beat 0 on a NEW strip; the strip itself untouched
    const size_t strips = r.svc.model().strips.size();
    const std::string out = r.ok("strip bounce " + ch);
    assert(contains(out, "made: strip=") && r.svc.model().strips.size() == strips + 1 && r.strip(ch)->frozen.empty());
    const ClipModel *bc = r.clip(firstLine(out));
    assert(bc && bc->src == "Bounces/Pulsar 1.wav" && bc->at == 0.0 && bc->track != ch);
    assert(r.fake.written.count(dir + "/Bounces/Pulsar 1.wav"));
    // a frozen file that cannot be read: the song opens, the strip is silent, and the render says why
    r.ok("strip freeze " + ch);
    r.ok("project save");
    std::string text;
    {
        std::ifstream in(song);
        std::stringstream ss;
        ss << in.rdbuf();
        text = ss.str();
    }
    const std::string key = "frozen=\"" + file + "\"";
    assert(contains(text, key));
    text.replace(text.find(key), key.size(), "frozen=\"Frozen/missing.wav\"");
    { std::ofstream(song) << text; }
    r.ok("project open " + song);
    r.events.clear();
    r.ok("render --out " + dir + "/fz-missing.wav --to 6 --bits 32f");
    bool warned = false;
    for (const auto &e : r.events) warned = warned || contains(e, "strip " + ch + " is frozen, but its file Frozen/missing.wav cannot be read");
    assert(warned);
    pass("freeze and bounce (R-PERF-3): a strip's own sound frozen beside the song and played instead — the song as it was (float precision), its fader, pan and send live, its devices idle (an edit unheard, said); unfreeze, undo and a refreeze heard anew; refusals; bounce onto a new strip, the strip untouched");
}

static void test_scale_lock_places_and_moves_notes_on_the_scale()
{
    // R-ROLL-11: a pattern locked to a scale — placed notes on its nearest pitch (a tie down: a major chord on any degree
    // is that degree's own triad), moved notes on to its next pitch the way they went; a move in time keeps a pitch
    Run r;
    r.ok("project new " + freshSong("scale") + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 4");          // ch_2 dv_1 ac_1 pt_1
    r.ok("note add pt_1 --pitch C#4 --at 3");                       // written before the lock: it stays
    assert(r.ok("pattern scale pt_1 C major") == "C major: C D E F G A B\n");
    assert(r.ok("pattern scale pt_1 Bb dorian") == "A# dorian: A# C C# D# F G G#\n");
    r.ok("pattern scale pt_1 C major");
    const PatternModel *pt = patternIn(r, "pt_1");
    assert(pt && pt->scale == "C major" && pt->scaleMask == 0xAB5);
    assert(contains(r.text(), "scale=\"C major\""));
    r.ok("note add pt_1 --pitch 61 --at 0");                        // C#4 → C4 (a tie goes down)
    r.ok("note add pt_1 --pitch 66 --at 0.5");                      // F#4 → F4
    assert(contains(r.ok("note add pt_1 --chord A --octave 4 --at 1"), "A: A4 C5 E5")); // A C# E → A minor, in the key
    r.ok("notes add pt_1 \"D#4@2 G#4@2.5\"");                     // → D4, G4
    std::string t = notesText(r, "pt_1");
    for (const char *want : {"C4@0:", "F4@0.5:", "A4@1:", "C5@1:", "E5@1:", "D4@2:", "G4@2.5:", "C#4@3:"}) assert(contains(t, want));
    assert(!contains(t, "C#5@1") && !contains(t, "D#4") && !contains(t, "G#4"));
    // moved: up from E goes to F, up from F to G (not F#); down from C to B
    r.ok("note move pt_1 --pitch E5 --at 1 --to-pitch F5");
    r.ok("notes move pt_1 \"F4@0.5\" --semi 1");                  // F4 → G4
    r.ok("notes move pt_1 \"C4@0\" --semi -1");                   // C4 → B3
    r.ok("notes move pt_1 \"C#4@3\" --by 0.5");                   // in time only: an off-scale note keeps its pitch
    t = notesText(r, "pt_1");
    for (const char *want : {"F5@1:", "G4@0.5:", "B3@0:", "C#4@3.5:"}) assert(contains(t, want));
    // two moved onto one pitch: refused whole (F#4 and F4 both up a step land on G4)
    r.ok("notes add pt_1 F4@3.75");
    r.ok("pattern scale pt_1 off");
    r.ok("notes add pt_1 F#4@3.75");
    r.ok("pattern scale pt_1 C major");
    assert(contains(r.no("notes move pt_1 \"F4@3.75 F#4@3.75\" --semi 1"), "with another moved there"));
    // refusals name the way; off unlocks; undo brings the lock back
    assert(contains(r.no("pattern scale pt_1 H major"), "`H` is not a key"));
    assert(contains(r.no("pattern scale pt_1 C bebop"), "`bebop` is not a scale") );
    assert(contains(r.no("pattern scale pt_1 C"), "a key and a name"));
    assert(r.ok("pattern scale pt_1 off") == "pt_1: no scale\n" && patternIn(r, "pt_1")->scaleMask == 0);
    r.ok("note add pt_1 --pitch 61 --at 3.25");                     // unlocked: C#4 stays C#4
    assert(contains(notesText(r, "pt_1"), "C#4@3.25:"));
    r.ok("undo");
    r.ok("undo");
    assert(patternIn(r, "pt_1")->scale == "C major");
    pass("scale lock (R-ROLL-11): placed notes on the nearest pitch, a tie down (a stamped A major is A minor in C); moved notes on to the next the way they went; a move in time keeps a pitch; two landing on one refused; key and scale refused by name; off; undone");
}

static void test_note_chance_is_rolled_per_pass_and_the_render_stays_pure()
{
    // R-ROLL-11: a note's chance rolled per clip and per pass by a hash — the same bytes twice, about its odds heard,
    // two clips of one pattern apart, the song's MIDI file what the render plays; set by a token, a selection, one note
    Run r;
    r.ok("project new " + freshSong("chance") + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 32");         // ch_2 dv_1 ac_1 pt_1: a 4-beat pattern, 8 passes
    sineSynth(r, "dv_1");
    r.ok("set dv_1.amp.release=5");
    r.ok("notes add pt_1 \"A4@0:0.25:100:0.5 A4@1:0.25:100:0.5 A4@2:0.25:100:0.5 A4@3:0.25:100:0.5\"");
    const PatternModel *pt = patternIn(r, "pt_1");
    assert(pt && pt->notes.size() == 4 && pt->notes[0].chance == 0.5);
    assert(contains(r.text(), "vel=100 chance=0.5") && contains(r.ok("pattern print pt_1"), "A4@0:0.25:100:0.5"));
    auto heard = [&](const std::string &name, double from, int beats) {
        const std::string out = scratch() + "/" + name + ".wav";
        r.ok("render --out " + out + " --from " + std::to_string(from) + " --to " + std::to_string(from + beats) + " --bits 32f");
        const auto &L = r.fake.written[out][0];
        std::string got;
        for (int b = 0; b < beats; ++b)
        {
            double e = 0;
            for (size_t i = (size_t)b * 24000 + 480; i < (size_t)b * 24000 + 4800 && i < L.size(); ++i) e += (double)L[i] * L[i];
            got += e > 1.0 ? 'x' : '.';
        }
        return got;
    };
    const std::string once = heard("chance1", 0, 32), twice = heard("chance2", 0, 32);
    const auto hits = std::count(once.begin(), once.end(), 'x');
    std::printf("    heard %s (%ld of 32)\n", once.c_str(), (long)hits);
    assert(once == twice && hits >= 8 && hits <= 24);               // pure; about half
    // a second clip of the same pattern: its own draws
    r.ok("clip add --strip ch_2 --pattern pt_1 --at 32 --length 32"); // ac_2
    const std::string second = heard("chance3", 32, 32);
    assert(second != once);
    // the song's MIDI file: exactly the notes the render played
    const std::string mid = scratch() + "/chance.mid";
    r.ok("project export-midi " + mid);
    const std::string got = firstLine(r.ok("pattern import " + mid));
    const auto played = std::count(once.begin(), once.end(), 'x') + std::count(second.begin(), second.end(), 'x');
    assert(patternIn(r, got) && (long)patternIn(r, got)->notes.size() == (long)played);
    // set: a selection, one note; 1 always, 0 never; refusals
    r.ok("notes set pt_1 \"A4@0 A4@1 A4@2 A4@3\" --chance 1");
    assert(heard("chance4", 0, 8) == "xxxxxxxx");
    r.ok("note move pt_1 --pitch A4 --at 0 --chance 0");
    assert(heard("chance5", 0, 8) == ".xxx.xxx" && patternIn(r, "pt_1")->notes[0].chance == 0.0);
    assert(contains(r.no("notes set pt_1 \"A4@0\" --chance 2"), "--chance is the odds"));
    assert(contains(r.no("notes set pt_1 \"A4@0.5\" --vel 90"), "has no note there"));
    assert(contains(r.no("notes set pt_1 \"A4@0\""), "needs --vel, --chance and/or --length"));
    assert(contains(r.no("notes add pt_1 \"A4@0:0.25:100:1.5\""), "the chance `1.5` must be 0 to 1"));
    pass("note chance (R-ROLL-11): rolled per clip and pass by a hash — the same render twice, near its odds, a second clip apart, the MIDI file what the render plays; set by a token, notes set, note move; 1 always, 0 never; refusals");
}

static void test_the_note_tools_humanise_groove_legato_arpeggiate()
{
    // R-ROLL-11: each tool ONE edit, on every note or the ones named; seeded where it draws, so the same line on the same
    // notes writes the same notes
    Run r;
    r.ok("project new " + freshSong("tools") + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 4");          // pt_1
    r.ok("notes add pt_1 \"C4@0 D4@0.5 E4@1 F4@1.5 G4@2 A4@2.5 B4@3 C5@3.5\" --vel 80");
    const std::string straight = notesText(r, "pt_1");
    // humanise: seeded, bounded, reproducible; --notes keeps the rest
    const std::string said = r.ok("pattern humanise pt_1 --timing 0.05 --vel 10 --seed 7");
    assert(said == "8 notes humanised (seed 7)\n");
    const std::string loose = notesText(r, "pt_1");
    assert(loose != straight);
    for (const auto &n : patternIn(r, "pt_1")->notes)
    {
        const double grid = std::round(n.at * 2) / 2;
        assert(std::fabs(n.at - grid) <= 0.05 + 1e-9 && n.vel >= 70 && n.vel <= 90);
    }
    r.ok("undo");
    assert(notesText(r, "pt_1") == straight);
    r.ok("pattern humanise pt_1 --timing 0.05 --vel 10 --seed 7");
    assert(notesText(r, "pt_1") == loose);                         // the same line, the same notes
    r.ok("undo");
    const std::string byDefault = r.ok("pattern humanise pt_1");     // a seed of the notes, printed — and it reproduces
    const std::string seed = byDefault.substr(byDefault.find("seed ") + 5, byDefault.find(')') - byDefault.find("seed ") - 5);
    const std::string loose2 = notesText(r, "pt_1");
    r.ok("undo");
    r.ok("pattern humanise pt_1 --seed " + seed);
    assert(notesText(r, "pt_1") == loose2);
    r.ok("undo");
    r.ok("pattern humanise pt_1 --timing 0.05 --seed 3 --notes \"C4@0 D4@0.5\"");
    const std::string some = notesText(r, "pt_1");
    assert(contains(some, "E4@1:") && contains(some, "C5@3.5:") && contains(some, ":80  #")); // the rest untouched
    r.ok("undo");
    // a groove: the hip-hop template on sixteenths — each step's offset and accent; half strength half way
    r.ok("pattern clear pt_1");
    r.ok("notes add pt_1 \"C4@0 C4@0.25 C4@0.5 C4@0.75\" --vel 100");
    r.ok("pattern quantize pt_1 --groove hip-hop");
    {
        const auto &n = patternIn(r, "pt_1")->notes;
        assert(n.size() == 4);
        const double at[4] = {0, 0.25 + 0.2 * 0.25, 0.5 + 0.05 * 0.25, 0.75 + 0.25 * 0.25};
        const int vel[4] = {100, 70, 85, 65};
        for (int i = 0; i < 4; ++i) assert(std::fabs(n[i].at - toTick(at[i])) < 1e-9 && n[i].vel == vel[i]);
    }
    r.ok("undo");
    r.ok("pattern quantize pt_1 --groove hip-hop --strength 0.5");
    assert(std::fabs(patternIn(r, "pt_1")->notes[1].at - toTick(0.25 + 0.1 * 0.25)) < 1e-9 && patternIn(r, "pt_1")->notes[1].vel == 85);
    r.ok("undo");
    assert(contains(r.no("pattern quantize pt_1 --groove bebop"), "no groove `bebop` (mpc-54"));
    assert(contains(r.no("pattern quantize pt_1 --groove shuffle --swing 0.3"), "carries its own grid and swing"));
    assert(contains(r.no("pattern quantize pt_1 --strength 2"), "--strength"));
    // legato: each to the next start, a chord together, the last to the pattern's end; an overlap shortened
    r.ok("pattern clear pt_1");
    r.ok("notes add pt_1 \"C4@0:0.25 E4@1:3 G4@1:0.5 B4@3:0.25\"");
    assert(r.ok("pattern legato pt_1") == "4 notes legato\n");
    assert(notesText(r, "pt_1") == "C4@0:1:100  # 60\nE4@1:2:100  # 64\nG4@1:2:100  # 67\nB4@3:1:100  # 71\n");
    r.ok("undo");
    r.ok("pattern legato pt_1 --notes \"C4@0 B4@3\"");               // the next start among them: C4 runs to beat 3
    assert(contains(notesText(r, "pt_1"), "C4@0:3:100") && contains(notesText(r, "pt_1"), "E4@1:3:100"));
    r.ok("undo");
    // arpeggiate: a held C major triad, eighths
    r.ok("pattern clear pt_1");
    r.ok("notes add pt_1 \"C4@0:2:90 E4@0:2:80 G4@0:2:70\"");
    assert(r.ok("pattern arpeggiate pt_1 --rate 0.5") == "3 notes → 4 steps (up)\n");
    assert(notesText(r, "pt_1") == "C4@0:0.5:90  # 60\nE4@0.5:0.5:80  # 64\nG4@1:0.5:70  # 67\nC4@1.5:0.5:90  # 60\n");
    r.ok("undo");
    r.ok("pattern arpeggiate pt_1 --rate 0.25 --mode updown --octaves 2 --gate 0.5");
    std::string seq;
    for (const auto &n : patternIn(r, "pt_1")->notes) seq += std::to_string(n.pitch) + " ";
    assert(seq == "60 64 67 72 76 79 76 72 ");                        // up two octaves and back, the turns once
    assert(patternIn(r, "pt_1")->notes[0].length == 0.125);
    r.ok("undo");
    r.ok("pattern arpeggiate pt_1 --mode down --rate 1");
    assert(notesText(r, "pt_1") == "G4@0:1:70  # 67\nE4@1:1:80  # 64\n");
    r.ok("undo");
    r.ok("pattern arpeggiate pt_1 --mode random --seed 5 --rate 0.25");
    const std::string rnd = notesText(r, "pt_1");
    r.ok("undo");
    r.ok("pattern arpeggiate pt_1 --mode random --seed 5 --rate 0.25");
    assert(notesText(r, "pt_1") == rnd);
    r.ok("undo");
    // after a rest the arpeggio starts again from the first
    r.ok("notes add pt_1 \"C4@3:1 E4@3:1\"");
    r.ok("pattern arpeggiate pt_1 --rate 0.5");
    assert(contains(notesText(r, "pt_1"), "C4@3:0.5") && contains(notesText(r, "pt_1"), "E4@3.5:0.5"));
    r.ok("undo");
    assert(contains(r.no("pattern arpeggiate pt_1 --mode sideways"), "--mode is up, down, updown or random"));
    assert(contains(r.no("pattern arpeggiate pt_1 --octaves 5"), "--octaves is 1 to 4"));
    assert(contains(r.no("pattern arpeggiate pt_1 --rate 8"), "--rate is a step"));
    assert(contains(r.no("pattern arpeggiate pt_1 --notes \"D4@0\""), "has no note there"));
    r.ok("pattern clear pt_1");
    assert(contains(r.no("pattern arpeggiate pt_1"), "no notes to arpeggiate"));
    pass("the note tools (R-ROLL-11): humanise seeded, bounded, reproduced by its printed seed, --notes alone; a groove's offsets and accents, at half strength half way; legato to the next start, a chord together, the last to the end; arpeggiate up, updown over octaves (turns once), down, seeded random, again after a rest; refusals");
}

static void test_loop_and_seek()
{
    Run r;
    r.ok("project new " + freshSong("loop") + " --bpm 120");
    r.ok("strip add --kind instrument --instrument drumfactory");
    r.ok("clip add --strip ch_2 --length 8");
    r.ok("note add pt_1 --pitch 36 --at 0");                    // one kick at beat 0 of a 4-beat pattern
    r.ok("set dv_1.fade.start=0 dv_1.fade.length=200");         // the 808 faded short: gone before the next beat
    r.ok("transport loop 0 1");                                 // loop the first beat: a kick every beat
    r.ok("transport play");
    waitFrames(r, 4 * 24000 + 1000);
    r.ok("transport stop");
    const auto &v = r.fake.capture->sink;
    for (int k = 1; k <= 3; ++k)
    {
        const size_t at = (size_t)k * 24000;
        assert(peakOf(v, 2 * at, 2 * (at + 480)) > 10.0f * peakOf(v, 2 * (at - 2400), 2 * at)); // the kick again, each beat
    }
    r.ok("transport loop off");
    assert(r.svc.model().transport.loopTo == 0.0);
    r.ok("transport seek 6");
    assert(r.svc.model().transport.position == 6.0);
    assert(contains(r.no("transport loop 3 2"), "to > from"));
    pass("loop repeats its span while playing; seek moves the transport (R-TIME-4)");
}

static void test_stop_returns_to_the_cue_or_stays()
{
    Run r;
    r.ok("project new " + freshSong("cue") + " --bpm 120");
    r.ok("strip add --kind instrument --instrument drumfactory");
    r.ok("clip add --strip ch_2 --length 16");
    const auto &t = r.svc.model().transport;
    // the time bar put at beat 6: the cue
    r.ok("transport seek 6");
    assert(t.cue == 6.0 && t.position == 6.0);
    r.ok("transport play");
    waitFrames(r, r.fake.capture->frames.load() + 48000); // the helper waits for a total: wait from now                                       // a second: two beats on
    r.ok("transport stop --return");                            // back where it was put (R-TIME-7)
    assert(!t.playing && t.position == 6.0 && t.cue == 6.0);
    // stop where it is (R-TIME-8): the next play starts there — but that place is temporary: the cue stays where the
    // time bar was put, so the next stop with the return goes back THERE, not to where the plain stop left it
    r.ok("transport play");
    waitFrames(r, r.fake.capture->frames.load() + 48000); // the helper waits for a total: wait from now
    r.ok("transport stop");
    const double here = t.position;
    assert(here > 7.0 && t.cue == 6.0);
    r.ok("transport play");
    // (the position is what is HEARD — the device's latency behind the start for a moment: a tenth of a beat's room)
    assert(r.svc.model().transport.cue == 6.0 && r.svc.model().transport.position > here - 0.1);
    waitFrames(r, r.fake.capture->frames.load() + 24000);
    r.ok("transport stop --return");
    assert(r.svc.model().transport.position == 6.0 && r.svc.model().transport.cue == 6.0);
    // a play that says where it begins puts the time bar there
    r.ok("transport play --from 3");
    assert(r.svc.model().transport.cue == 3.0);
    r.ok("transport stop --return");
    assert(r.svc.model().transport.position == 3.0);
    // a seek while playing is the time bar put there too
    r.ok("transport play");
    r.ok("transport seek 2");
    waitFrames(r, r.fake.capture->frames.load() + 24000);
    r.ok("transport stop --return");
    assert(r.svc.model().transport.position == 2.0);
    // the roll's play begins at its clip: stopped with the return, the clip's start
    r.ok("clip add --strip ch_2 --pattern pt_1 --at 20 --length 4");
    r.ok("transport play --clip ac_2");
    waitFrames(r, r.fake.capture->frames.load() + 24000);
    r.ok("transport stop --return");
    assert(r.svc.model().transport.position == 20.0 && r.svc.model().transport.cue == 20.0);
    // a new song starts its cue at 0
    r.ok("project new " + freshSong("cue2") + " --bpm 120");
    assert(r.svc.model().transport.cue == 0.0);
    pass("The cue (R-TIME-7/8, amended): `transport stop --return` puts the time bar back where it was put — a seek, --from, a roll's clip; a plain stop stays where heard, the next play starts there, and the cue stays put");
}

static void test_a_clip_plays_looped_and_gives_the_songs_loop_back()
{
    Run r;
    r.ok("project new " + freshSong("cliploop") + " --bpm 120");
    r.ok("strip add --kind instrument --instrument drumfactory");
    r.ok("clip add --strip ch_2 --at 8 --length 2");             // ac_1: beats 8 … 10
    r.ok("note add pt_1 --pitch 36 --at 0");                    // a kick on the clip's first beat
    r.ok("set dv_1.fade.start=0 dv_1.fade.length=200");         // the 808 faded short: gone before the next beat
    r.ok("transport loop 0 4");                                 // the song's own loop
    r.ok("transport play --clip ac_1 --loop");
    const auto &t = r.svc.model().transport;
    assert(t.loopClip == "ac_1" && t.playClip == "ac_1" && t.loopFrom == 8.0 && t.loopTo == 10.0);
    waitFrames(r, 3 * 48000 + 1000);                            // three loops of one second
    const auto &v = r.fake.capture->sink;
    for (int k = 0; k < 3; ++k)
    {
        const size_t at = (size_t)k * 48000;
        assert(peakOf(v, 2 * at, 2 * (at + 480)) > 10.0f * peakOf(v, 2 * (at + 12000), 2 * (at + 24000))); // the kick, each loop
    }
    r.ok("clip move ac_1 --at 12");                             // edited while it loops: the loop follows
    assert(r.svc.model().transport.loopFrom == 12.0 && r.svc.model().transport.loopTo == 14.0);
    r.ok("transport stop");
    assert(r.svc.model().transport.loopClip.empty());
    assert(r.svc.model().transport.loopFrom == 0.0 && r.svc.model().transport.loopTo == 4.0); // the song's, back
    r.ok("transport play --clip ac_1 --loop");
    r.ok("transport play");                                     // the song's play: the song's loop
    assert(r.svc.model().transport.loopClip.empty() && r.svc.model().transport.loopTo == 4.0);
    r.ok("transport play --clip ac_1 --loop");
    r.ok("transport loop 2 3");                                 // a loop set by hand wins, and stays
    r.ok("transport stop");
    assert(r.svc.model().transport.loopFrom == 2.0 && r.svc.model().transport.loopTo == 3.0);
    r.ok("transport play --clip ac_1 --loop");
    r.ok("clip delete ac_1");                                   // gone: the song's loop again
    assert(r.svc.model().transport.loopClip.empty() && r.svc.model().transport.loopTo == 3.0);
    r.ok("transport stop");
    assert(contains(r.no("transport play --clip ac_9"), "no clip 'ac_9'"));
    // R-ROLL-6 amended ("don't auto loop the midi"): without --loop the clip is where the play BEGINS — the kick once,
    // the song going on past the clip's end; the song's own loop (0 … 3, which the clip is outside) waits, and returns
    r.ok("clip add --strip ch_2 --pattern pt_1 --at 8 --length 2");
    const std::string again = r.svc.model().clips.back().id;
    r.ok("transport play --clip " + again);
    assert(t.playClip == again && t.loopClip.empty() && t.loopFrom == 0.0 && t.loopTo == 0.0 && t.cue == 8.0);
    const long long from = r.fake.capture->frames.load();
    waitFrames(r, from + 3 * 48000);
    assert(r.svc.model().transport.position > 10.0); // past the clip's end: no loop took it back
    r.ok("transport stop --return");
    assert(t.playClip.empty() && t.position == 8.0 && t.loopFrom == 2.0 && t.loopTo == 3.0);
    assert(contains(r.no("transport play --loop"), "--loop is --clip's"));
    pass("`transport play --clip --loop` loops the clip's span, follows its edits, and gives the song's loop back; without --loop the play begins at the clip and goes on past it (R-ROLL-6)");
}

namespace
{
    const BindingModel *binding(const Run &r, const std::string &address)
    {
        for (const auto &b : r.svc.model().bindings)
            if (b.address == address) return &b;
        return nullptr;
    }
}

static void test_a_bound_value_is_published_live()
{
    // R-MIX-16: bindings[].live is the value at the HEARD position — the engine's own while playing,
    // `eval`'s at the transport when stopped — and the audio thread copies it without allocating
    Run r;
    r.ok("project new " + freshSong("livebind") + " --bpm 120");
    r.ok("clip add --src tone.wav --at 0 --length 16");                // ch_2
    r.ok("auto create ch_2.gain");                                     // au_1: 0 dB at beats 0 and 16
    r.ok("auto point move au_1 --at 16 --value -32");                  // a ramp: −2 dB a beat
    r.ok("set project.masterGain=\"=ch_2.gain / 2\"");                 // a link reads the evaluated value: −1 dB a beat
    r.ok("strip add --kind instrument --instrument pulsar");            // ch_3, dv_1: a device parameter formula too
    r.ok("clip add --strip ch_3 --length 16");
    r.ok("note add pt_1 --pitch 48 --at 0 --length 16");
    r.ok("set dv_1.filter.cutoff=\"=1000 + 500 * sin(beat)\"");
    // stopped: eval's answer at the transport
    r.ok("transport seek 6");
    assert(binding(r, "ch_2.gain")->live == -12.0 && binding(r, "project.masterGain")->live == -6.0);
    assert(contains(r.ok("eval ch_2.gain --at 6"), "ch_2.gain = " + canonicalNumber(binding(r, "ch_2.gain")->live) + " dB"));
    r.ok("transport seek 0");
    assert(binding(r, "ch_2.gain")->live == 0.0);
    // playing: it follows the curve the engine evaluates, block by block (the fake device has no latency)
    r.fake.capture->sink.reserve(2 * 2000000); // the fake device keeps what it is given: within capacity it allocates nothing
    r.ok("transport play");
    waitFrames(r, 24000);
    gThreadAllocs = 0;
    gCountThreads = true;                                              // from here the audio thread must not allocate
    double last = 1.0;
    int seen = 0;
    for (long long beat = 2; beat <= 12; beat += 2)
    {
        waitFrames(r, beat * 24000);
        const double pos = r.svc.model().transport.position, g = binding(r, "ch_2.gain")->live, m = binding(r, "project.masterGain")->live;
        const double cut = binding(r, "dv_1.filter.cutoff")->live;
        if (std::fabs(g + 2.0 * pos) > 0.1 || std::fabs(m - g / 2.0) > 1e-9)
            std::printf("    beat %.4f: gain live %.4f (curve %.4f), master %.4f\n", pos, g, -2.0 * pos, m);
        assert(std::fabs(g + 2.0 * pos) < 0.1 && std::fabs(m - g / 2.0) < 1e-9);    // within a block of the curve; the link follows it
        assert(std::fabs(cut - (1000.0 + 500.0 * std::sin(pos))) < 25.0);
        assert(g < last);                                                          // it MOVES
        last = g;
        ++seen;
    }
    gCountThreads = false;
    const long allocs = gThreadAllocs.load();
    r.ok("transport stop");
    if (allocs) std::printf("    %ld allocations on the audio thread\n", allocs);
    assert(seen == 6 && allocs == 0);
    // stopped again: eval's answer where it stopped
    const double pos = r.svc.model().transport.position;
    if (!(pos >= 11.9 && std::fabs(binding(r, "ch_2.gain")->live + 2.0 * pos) < 1e-3)) std::printf("    stopped at %.6f: live %.6f\n", pos, binding(r, "ch_2.gain")->live);
    assert(pos >= 11.9 && std::fabs(binding(r, "ch_2.gain")->live + 2.0 * pos) < 1e-3);
    // a structural edit while playing swaps the engine: the values come from the new one, never the old one's order
    r.ok("transport play --from 4");
    r.ok("set ch_3.pan=\"=-0.5\"");                                       // a new binding: a new engine, a new bind order
    waitFrames(r, r.fake.capture->frames.load() + 24000);
    assert(binding(r, "ch_3.pan")->live == -0.5 && std::fabs(binding(r, "ch_2.gain")->live + 2.0 * r.svc.model().transport.position) < 0.1);
    r.ok("transport stop");
    // not in the stable dump: it moves with the transport
    assert(!contains(r.ok("state print --json --stable"), "\"live\"") && contains(r.ok("state print --json"), "\"live\""));
    pass("bindings[].live: eval's value at the transport when stopped; while playing the engine's, block by block, following a ramp, a link and a device formula; copied without allocating on the audio thread (R-MIX-16, R-PLAY-2)");
}

static void test_a_refusal_is_an_event_and_lands_in_lastError()
{
    Run r;
    r.events.clear();
    assert(r.no("strip add") == "no song is open (project new <path.slp> or project open <path.slp>)");
    assert(r.events.size() == 1 && contains(r.events[0], "[evt] command.rejected line=\"strip add\""));
    assert(r.svc.model().lastError == "no song is open (project new <path.slp> or project open <path.slp>)");
    r.no("flurb");
    assert(contains(r.svc.model().lastError, "unknown command: flurb"));
    pass("a refusal is a command.rejected event AND lastError — inspectable by a front end that was not listening");
}


// ── R-SVC-8: composition at an agent's size ─────────────────────────────────────────────────

static void test_the_notation_tables()
{
    int m = -1;
    std::string err;
    assert(parsePitchName("C4", m, err) && m == 60);
    assert(parsePitchName("F#3", m, err) && m == 54);
    assert(parsePitchName("Bb2", m, err) && m == 46);
    assert(parsePitchName("c-1", m, err) && m == 0);
    assert(parsePitchName("G9", m, err) && m == 127);
    assert(parsePitchName("eb4", m, err) && m == 63);
    assert(!parsePitchName("G#9", m, err) && contains(err, "128, outside MIDI's 0–127"));
    assert(!parsePitchName("H4", m, err) && !parsePitchName("C", m, err) && !parsePitchName("kick", m, err));
    assert(pitchName(61) == "C#4" && pitchName(0) == "C-1" && pitchName(127) == "G9");
    std::vector<int> ch;
    assert(chordPitches("Cm7", 4, 0, ch, err) && ch == std::vector<int>({60, 63, 67, 70}));
    assert(chordPitches("Cm7", 4, 1, ch, err) && ch == std::vector<int>({63, 67, 70, 72}));     // first inversion
    assert(chordPitches("F#", 3, 0, ch, err) && ch == std::vector<int>({54, 58, 61}));
    assert(chordPitches("Bbmaj7", 3, 0, ch, err) && ch == std::vector<int>({58, 62, 65, 69}));
    assert(chordPitches("Gsus4", 4, 0, ch, err) && ch == std::vector<int>({67, 72, 74}));
    assert(!chordPitches("Cxyz", 4, 0, ch, err) && contains(err, "unknown chord `Cxyz`") && contains(err, "m7") && contains(err, "sus4"));
    assert(!chordPitches("C", 4, 3, ch, err) && contains(err, "--inversion for C is 0 to 2"));
    assert(!chordPitches("C9", 9, 0, ch, err) && contains(err, "outside 0–127"));
    NoteToken t;
    assert(parseNoteToken("C4@0:0.5:90", t, err) && t.pitch == "C4" && t.at == 0 && t.length == 0.5 && t.vel == 90 && t.hasLength && t.hasVel);
    assert(parseNoteToken("E4@2::70", t, err) && t.at == 2 && !t.hasLength && t.vel == 70);
    assert(parseNoteToken("kick@1.5", t, err) && t.pitch == "kick" && !t.hasLength && !t.hasVel);
    assert(!parseNoteToken("C4", t, err) && contains(err, "<pitch>@<beat>"));
    assert(!parseNoteToken("C4@x", t, err) && contains(err, "the beat `x`"));
    assert(!parseNoteToken("C4@0:0:90", t, err) && contains(err, "the length `0`"));
    assert(!parseNoteToken("C4@0:1:128", t, err) && contains(err, "the velocity `128`"));
    std::vector<int> st;
    assert(parseSteps("x...X..-| x", st, err) && st == std::vector<int>({1, 0, 0, 0, 2, 0, 0, 0, 1}));
    assert(!parseSteps("x..o", st, err) && contains(err, "`o`"));
    // a `#` that starts a word ends the line; one inside a word is a sharp
    Command c = parseCommand("note add pt_1 --pitch F#3 --at 0   # the root", err);
    assert(err.empty() && c.flag("pitch") == "F#3" && c.args.size() == 1);
    c = parseCommand("strip add --kind bus --name \"Bus #1\" # a bus", err);
    assert(err.empty() && c.flag("name") == "Bus #1");
    pass("the notation: C4 = 60, F#3, Bb2, c-1; chords with inversions; <pitch>@<beat>:<len>:<vel>; step rows; a trailing # comment (R-SVC-8)");
}

static void test_comment_lines_print_nothing()
{
    Run r;
    r.ok("project new " + freshSong("comments"));
    assert(r.ok("strip add --kind bus --name Verb   # a return") == "ch_2\n");
    // the audit's bug: a comment line kept the LAST output, and the CLI printed the id again
    assert(r.ok("# a comment").empty());
    assert(r.ok("").empty());
    assert(r.ok("   ").empty());
    r.ok("set ch_2.gain=-3 # quieter");
    assert(r.ok("get ch_2.gain") == "-3.0\n");
    pass("a comment or a blank line prints nothing (it reprinted the line before it); `#` may end a line (R-SVC-8)");
}

static void test_everything_made_is_said()
{
    Run r;
    r.ok("project new " + freshSong("made"));
    // every node a command made is in its output AND announced by its own event
    auto check = [&](const std::string &line, const std::string &expected) {
        r.events.clear();
        const std::string out = r.ok(line);
        if (out != expected) std::printf("    `%s` printed `%s`\n", line.c_str(), out.c_str());
        assert(out == expected);
        std::vector<std::string> ids = {firstLine(out)};
        const auto made = out.find("made:");
        if (made != std::string::npos)
        {
            std::istringstream in(out.substr(made + 5));
            std::string kv;
            while (in >> kv)
            {
                std::string list = kv.substr(kv.find('=') + 1), id;
                std::istringstream items(list);
                while (std::getline(items, id, ',')) ids.push_back(id);
            }
        }
        for (const auto &id : ids)
        {
            bool said = false;
            for (const auto &e : r.events) said |= contains(e, "project.changed") && contains(e, ".added node=" + id);
            if (!said) std::printf("    %s was made by `%s` but not announced\n", id.c_str(), line.c_str());
            assert(said);
        }
    };
    check("strip add --kind instrument --instrument pulsar --name Bass", "ch_2\nmade: device=dv_1 lane=ln_1\n");
    check("clip add --strip ch_2 --at 0 --length 8", "ac_1\nmade: pattern=pt_1\n");
    check("clip add --instrument drumfactory --at 0", "ac_2\nmade: strip=ch_3 device=dv_2 pattern=pt_2 lane=ln_2\n");
    check("clip add --src kick.wav --at 0", "ac_3\nmade: strip=ch_4 lane=ln_3\n");
    check("clip add --src kick.wav --at 4", "ac_4\n");                       // the same file: its strip, its lane — nothing else made
    check("clip add --strip ch_2 --pattern pt_1 --at 8", "ac_5\n");
    check("clip duplicate ac_5 --count 3", "ac_6\nmade: clip=ac_7,ac_8\n");
    check("pattern duplicate pt_1", "pt_3\n");
    check("lane add Spare", "ln_4\n");
    check("auto create dv_1.filter.cutoff", "au_1\nmade: lane=ln_5 clip=ac_9\n"); // R-AUTO-14: its track and its clip
    check("send add ch_2 --to ch_1", "sd_1\n");
    pass("everything made is said: the id first (as before), then `made: strip=… device=… pattern=… lane=…`; each one announced by its own event (R-SVC-8)");
}

static void test_notes_in_bulk_and_by_name()
{
    Run r;
    r.ok("project new " + freshSong("bulk"));
    r.ok("clip add --instrument pulsar --at 0 --length 8");                     // ch_2, pt_1
    r.ok("clip add --instrument drumfactory --at 0 --length 8");                     // ch_3, pt_2
    const std::string before = r.text();
    const int depth = r.svc.model().undoDepth;
    // ONE line, one edit: names, numbers, defaults, per-note length and velocity
    assert(r.ok("notes add pt_1 \"C2@0:0.5 Eb2@1:0.5:90 48@2 G2@3::70\" Bb1@3.5 --length 0.25 --vel 110") == "5 notes\n");
    {
        const auto &n = r.svc.model().patterns[0].notes;
        assert(n.size() == 5);
        assert(n[0].pitch == 36 && n[0].at == 0 && n[0].length == 0.5 && n[0].vel == 110);
        assert(n[1].pitch == 39 && n[1].vel == 90);
        assert(n[2].pitch == 48 && n[2].length == 0.25 && n[2].vel == 110);
        assert(n[3].pitch == 43 && n[3].length == 0.25 && n[3].vel == 70);
        assert(n[4].pitch == 34 && n[4].at == 3.5);
    }
    assert(r.svc.model().undoDepth == depth + 1);                               // ONE undo step…
    assert(r.ok("undo") == "notes add pt_1 C2@0:0.5 Eb2@1:0.5:90 48@2 G2@3::70 Bb1@3.5\n");   // …that takes the whole line back
    assert(r.text() == before);
    r.ok("redo");
    // no instrument offered is a kit (R-INST-16): a pad's name is no pitch, on a drum too
    assert(contains(r.no("notes add pt_2 \"Kick@0\""), "`Kick` is not a pitch"));
    // a bad token is refused BY NAME, and nothing of the line lands (no event either)
    const std::string mid = r.text();
    r.events.clear();
    assert(r.no("notes add pt_1 \"C4@0 D4@1 X9@2\"") ==
           "note 3 `X9@2`: `X9` is not a pitch (a number 0–127, or a name: C4 = 60, F#3, Bb2); pt_1 plays through no kit, so a pad name does not apply — nothing was added");
    assert(contains(r.no("notes add pt_1 C4@0 D4@x"), "note 2 `D4@x`: `D4@x`: the beat `x` is not a number"));
    assert(contains(r.no("notes add pt_1 kick@0"), "`kick` is not a pitch"));     // a synth has no pads
    assert(contains(r.no("notes add pt_9 C4@0"), "no pattern `pt_9`"));
    assert(r.text() == mid);
    for (const auto &e : r.events) assert(!contains(e, "project.changed"));
    // a pitch by name everywhere: note add / delete / move
    r.ok("note add pt_1 --pitch F#4 --at 2 --length 1");
    r.ok("note move pt_1 --pitch F#4 --at 2 --to-pitch G4");
    assert(contains(r.no("note delete pt_1 --pitch F#4 --at 2"), "no note 66"));
    r.ok("note delete pt_1 --pitch G4 --at 2");
    assert(contains(r.no("note add pt_1 --pitch 128 --at 0"), "0–127"));
    // chords: one line, one edit
    const size_t had = r.svc.model().patterns[0].notes.size();
    // written past the 4-beat end: the pattern grows to the bar that holds it, in the same edit (R-ROLL-9 — this
    // used to be a warning, R-SVC-8 amended)
    const double was = r.svc.model().patterns[0].length;
    assert(was == 4.0);
    assert(r.ok("note add pt_1 --chord Cm7 --at 4 --length 4 --octave 3 --vel 80").rfind("Cm7: C3 D#3 G3 A#3\npt_1 grew to 8 beats to hold its notes", 0) == 0);
    assert(r.svc.model().patterns[0].notes.size() == had + 4 && r.svc.model().patterns[0].length == 8.0);
    assert(r.ok("undo") == "note add pt_1\n" && r.svc.model().patterns[0].notes.size() == had && r.svc.model().patterns[0].length == 4.0);
    r.ok("note add pt_1 --chord F --at 0 --length 4 --inversion 2");            // F4 A4 C5, its two lowest raised: C5 F5 A5
    std::set<int> f;
    for (const auto &x : r.svc.model().patterns[0].notes)
        if (x.length == 4.0) f.insert(x.pitch);
    assert(f == std::set<int>({72, 77, 81}));
    assert(contains(r.no("note add pt_1 --chord Cm13 --at 0"), "unknown chord `Cm13`: after the root comes one of (major), m, 5, dim, aug"));
    assert(contains(r.no("note add pt_1 --chord C --pitch 60 --at 0"), "without --pitch"));
    assert(contains(r.no("note add pt_1 --pitch 60 --at 0 --inversion 1"), "shape a --chord"));
    pass("notes add: many notes by name in ONE edit (one undo), a bad token refused by name with nothing landed; pitch names in note add/delete/move; chords with --octave/--inversion (R-SVC-8)");
}

static void test_steps_and_pattern_edits()
{
    Run r;
    r.ok("project new " + freshSong("steps"));
    r.ok("clip add --instrument drumfactory --at 0 --length 16");                     // ch_2, pt_1
    assert(r.ok("pattern steps pt_1 --pitch 36 \"x...x...x...x...\"") == "4 notes\n");
    assert(r.ok("pattern steps pt_1 --pitch 42 \"..x. ..x. ..x. ..X.\" --vel 70") == "4 notes\n");
    auto at = [&](int pitch) {
        std::vector<std::pair<double, int>> v;
        for (const auto &n : r.svc.model().patterns[0].notes)
            if (n.pitch == pitch) v.emplace_back(n.at, n.vel);
        return v;
    };
    assert(at(36) == (std::vector<std::pair<double, int>>{{0, 100}, {1, 100}, {2, 100}, {3, 100}}));
    assert(at(42) == (std::vector<std::pair<double, int>>{{0.5, 70}, {1.5, 70}, {2.5, 70}, {3.5, 127}})); // X = an accent
    // the row REPLACES that pitch in its span — and only that pitch, only that span
    r.ok("pattern steps pt_1 --pitch 36 \"x.x.\" --step 0.5");                 // beats 0 … 2
    assert(at(36) == (std::vector<std::pair<double, int>>{{0, 100}, {1, 100}, {2, 100}, {3, 100}}));
    r.ok("pattern steps pt_1 --pitch 36 \"X..x\" --step 0.5 --at 2");            // beats 2 … 4
    assert(at(36) == (std::vector<std::pair<double, int>>{{0, 100}, {1, 100}, {2, 127}, {3.5, 100}}) && at(42).size() == 4);
    for (const auto &n : r.svc.model().patterns[0].notes)
        if (n.pitch == 36 && n.at == 3.5) assert(n.length == 0.5);               // a note lasts a step
    assert(contains(r.no("pattern steps pt_1 --pitch 36 \"x..y\""), "`y`"));
    assert(contains(r.no("pattern steps pt_1 \"x...\""), "needs --pitch"));
    assert(contains(r.no("pattern steps pt_1 --pitch 36 \"x...\" --step 0"), "--step must be more than 0"));
    // duplicate: a NEW pattern, the same notes
    assert(r.ok("pattern duplicate pt_1") == "pt_2\n");
    assert(r.svc.model().patterns[1].name == "Drum Factory copy" && r.svc.model().patterns[1].notes.size() == r.svc.model().patterns[0].notes.size());
    // transpose, refused whole when a note would leave 0–127
    r.ok("pattern transpose pt_2 --semi 12");
    assert(r.svc.model().patterns[1].notes[0].pitch == 48);
    r.ok("note add pt_2 --pitch G9 --at 1");
    const std::string before = r.text();
    assert(contains(r.no("pattern transpose pt_2 --semi 1"), "G9 (127) at beat 1 would be 128, outside 0–127 — nothing moved"));
    assert(r.text() == before);
    // clear one pitch, then all
    assert(r.ok("pattern clear pt_2 --pitch G9") == "1 note removed\n");
    assert(r.ok("pattern clear pt_2") == "8 notes removed\n" && r.svc.model().patterns[1].notes.empty());
    // the audit: an empty pattern, an unused one, notes past the end — a note written past the end grows the
    // pattern (R-ROLL-9), so the end is set back over it by hand, as a song saved before could have it
    assert(contains(r.ok("note add pt_1 --pitch 36 --at 6"), "pt_1 grew to 8 beats"));
    r.ok("set pt_1.length=4");
    const std::string a = r.ok("audit");
    assert(contains(a, "empty pattern: pt_2 (Drum Factory copy) has no notes"));
    assert(contains(a, "unused pattern: pt_2 (Drum Factory copy) — no clip plays it"));
    assert(contains(a, "past its end: pt_1 (Drum Factory) has 1 note(s) starting at or after beat 4.0"));
    // delete: refused while a clip plays it, naming the clips
    r.ok("clip duplicate ac_1");
    assert(r.no("pattern delete pt_1") == "pt_1 is played by ac_1, ac_2 — delete those clips (or `clip unique` them) first");
    r.ok("pattern delete pt_2");
    assert(r.svc.model().patterns.size() == 1);
    assert(contains(r.no("pattern delete pt_2"), "no pattern `pt_2`"));
    pass("pattern steps: x/X/. rows that replace their pitch's span; pattern duplicate/transpose/clear/delete (refused while played); the audit names empty, unused and past-the-end patterns (R-SVC-8)");
}

static void test_a_clip_joins_its_strips_lane()
{
    Run r;
    r.ok("project new " + freshSong("lanes"));
    r.ok("clip add --instrument pulsar --at 0 --length 4");                    // ch_2 on a new lane ln_1
    r.ok("clip add --strip ch_2 --at 4 --length 4");                          // no --lane: ch_2's lane, not a new one
    r.ok("clip add --src kick.wav --at 0");                                   // a new strip: a new lane ln_2
    r.ok("clip add --src kick.wav --at 2");                                   // its strip has clips: ln_2
    assert(r.clip("ac_2")->lane == "ln_1" && r.clip("ac_3")->lane == "ln_2" && r.clip("ac_4")->lane == "ln_2");
    assert(r.svc.model().lanes.size() == 2);
    assert(r.ok("clip add --strip ch_2 --at 8 --lane new") == "ac_5\nmade: pattern=pt_3 lane=ln_3\n");   // asked for
    r.ok("clip add --strip ch_2 --at 12");                                    // the newest clip's lane now
    assert(r.clip("ac_6")->lane == "ln_3");
    assert(contains(r.no("clip add --strip ch_2 --lane ln_9"), "no lane `ln_9` (or `new`)"));
    // N copies, end to end
    assert(firstLine(r.ok("clip duplicate ac_1 --count 3")) == "ac_7");
    assert(r.clip("ac_7")->at == 4.0 && r.clip("ac_8")->at == 8.0 && r.clip("ac_9")->at == 12.0 && r.clip("ac_9")->pattern == "pt_1");
    r.ok("clip duplicate ac_1 --count 2 --at 32");
    assert(r.clip("ac_10")->at == 32.0 && r.clip("ac_11")->at == 36.0);
    assert(r.ok("undo") == "clip duplicate ac_1\n" && !r.clip("ac_10") && !r.clip("ac_11"));                 // one edit
    assert(contains(r.no("clip duplicate ac_1 --count 0"), "--count must be a whole number from 1 to 256"));
    pass("a clip with no --lane joins its strip's lane (a new lane only for a strip with none; --lane new asks); clip duplicate --count N, end to end, one edit (R-SVC-8)");
}

static void test_an_instruments_groups_are_titled()
{
    // R-UI-12: the model carries the registry's group titles (REQ-device-10), so a face can draw sections
    Run r;
    r.ok("project new " + freshSong("groups"));
    r.ok("clip add --instrument pulsar --at 0");                              // dv_1
    const auto &d = r.svc.model().strips[0].devices;
    auto title = [&](const DeviceModel &dm, const std::string &prefix) {
        for (const auto &g : dm.groups)
            if (g.prefix == prefix) return g.label;
        return std::string("-");
    };
    assert(d[0].type == "pulsar" && title(d[0], "osc1") == "Oscillator 1" && title(d[0], "fenv") == "Filter Envelope" && title(d[0], "") == "Output" &&
           title(d[0], "reverb") == "Reverb");
    assert(contains(r.ok("state print --json"), "\"label\": \"Filter Envelope\""));
    pass("an instrument's parameter groups arrive titled by the registry (Oscillator 1 … Output, its rack's Reverb) (R-UI-12)");
}

// R-CLIP-9: a copy can go to another lane in the same line — the move's rule: onto an instrument's track a MIDI copy
// plays through that instrument (the pattern still shared), an audio copy is refused there; a plain lane keeps it
static void test_a_clip_copied_onto_another_lane()
{
    Run r;
    r.ok("project new " + freshSong("copylane"));
    r.ok("clip add --instrument drumfactory --at 0 --length 4");                   // ac_1 on ch_2's track ln_1
    r.ok("clip add --instrument pulsar --at 0 --length 4");                   // ac_2 on ch_3's track ln_2
    r.ok("lane add Extra");                                                   // ln_3: a plain lane
    r.ok("clip add --src kick.wav --at 0 --lane ln_3");                     // ac_3: audio
    // a MIDI clip copied onto the synth's track: it plays through the synth, the drum pattern still linked
    const std::string out = r.ok("clip duplicate ac_1 --at 8 --lane ln_2");
    assert(firstLine(out) == "ac_4" && contains(out, "it plays through ch_3"));
    assert(r.clip("ac_4")->lane == "ln_2" && r.clip("ac_4")->track == "ch_3" && r.clip("ac_4")->pattern == r.clip("ac_1")->pattern);
    assert(r.clip("ac_4")->at == 8.0 && r.clip("ac_1")->lane == "ln_1" && r.clip("ac_1")->linked == 2);
    // onto a plain lane: organisation only — it keeps its instrument
    r.ok("clip duplicate ac_1 --at 4 --lane ln_3");
    assert(r.clip("ac_5")->lane == "ln_3" && r.clip("ac_5")->track == "ch_2");
    // audio onto an instrument's track: refused, as a move is; a lane that is not there, named
    assert(contains(r.no("clip duplicate ac_3 --at 8 --lane ln_1"), "ac_3 is audio — ln_1 is the track of ch_2"));
    assert(contains(r.no("clip duplicate ac_3 --lane ln_9"), "no lane `ln_9`"));
    r.ok("clip duplicate ac_3 --at 8 --lane ln_3");
    assert(r.clip("ac_6")->lane == "ln_3" && r.clip("ac_6")->src == r.clip("ac_3")->src);
    // ONE edit: one undo takes the copy back
    assert(r.ok("undo") == "clip duplicate ac_3\n" && !r.clip("ac_6"));
    pass("clip duplicate --lane (R-CLIP-9): a MIDI copy onto another track plays through it, linked; a plain lane keeps its instrument; audio onto a track refused; one edit");
}

// R-CLIP-11: a selection of clips — MIDI, audio, automation — copied and removed in ONE line, one undo step; the copies
// linked and following the clips (or --by beats), each on its own lane; refused whole, naming the first
static void test_a_selection_of_clips_is_copied_and_deleted_in_one_edit()
{
    Run r;
    r.ok("project new " + freshSong("selection"));
    const std::string m = firstLine(r.ok("clip add --instrument pulsar --at 0 --length 4"));      // on ch_2's track
    const std::string ln = firstLine(r.ok("lane add Extra"));
    const std::string a = firstLine(r.ok("clip add --src kick.wav --at 2 --length 2 --lane " + ln)); // audio on a plain lane
    r.ok("auto create ch_2.gain");
    std::string u;
    for (const auto &c : r.svc.model().clips)
        if (c.kind == "automation") u = c.id;
    assert(!u.empty() && m != a && a != u);
    r.ok("set " + u + ".length=6");
    r.ok("clip move " + u + " --at 1");
    auto count = [&](const std::string &what) {
        int n = 0;
        for (const auto &e : r.events) n += contains(e, "project.changed") && contains(e, "what=" + what);
        return n;
    };
    // copied: after the clips (their span: 0 … 7), each on its own lane, linked; ONE edit
    const size_t clips = r.svc.model().clips.size();
    const int depth = r.svc.model().undoDepth;
    r.events.clear();
    const std::string out = r.ok("clips duplicate \"" + m + " " + a + " " + u + "\"");
    std::vector<std::string> copies;
    for (const auto &w : tokenize(firstLine(out))) copies.push_back(w);
    assert(copies.size() == 3 && r.svc.model().clips.size() == clips + 3 && r.svc.model().undoDepth == depth + 1 && count("clip.added") == 3);
    const ClipModel *cm = r.clip(copies[0]), *ca = r.clip(copies[1]), *cu = r.clip(copies[2]);
    assert(cm && ca && cu);
    assert(cm->at == 7.0 && cm->pattern == r.clip(m)->pattern && cm->lane == r.clip(m)->lane && cm->track == r.clip(m)->track && r.clip(m)->linked == 2);
    assert(ca->at == 9.0 && ca->src == r.clip(a)->src && ca->lane == ln && ca->length == 2.0);
    assert(cu->at == 8.0 && cu->automation == r.clip(u)->automation && cu->lane == r.clip(u)->lane && cu->length == 6.0 && r.clip(u)->linked == 2);
    assert(r.ok("undo") == "clips duplicate " + m + " " + a + " " + u + "\n" && !r.clip(copies[0]) && !r.clip(copies[2]) &&
           r.svc.model().clips.size() == clips);
    // --by: where they go (Shift-drag, Ctrl+V); a clip named twice is one clip
    const std::string two = firstLine(r.ok("clips duplicate \"" + a + " " + m + " " + a + "\" --by 8"));
    assert(tokenize(two).size() == 2 && r.clip(tokenize(two)[0])->at == 10.0 && r.clip(tokenize(two)[1])->at == 8.0);
    // refused whole, naming the first: a clip not the song's, a copy before beat 0, a --by that is not beats
    r.events.clear();
    const size_t before = r.svc.model().clips.size();
    assert(contains(r.no("clips duplicate \"" + m + " ac_99\""), "no clip `ac_99` — nothing copied"));
    assert(contains(r.no("clips duplicate \"" + a + " " + m + "\" --by -1"), m + "'s copy would start before beat 0"));
    assert(contains(r.no("clips duplicate \"" + m + "\" --by soon"), "--by is a number of beats"));
    assert(r.svc.model().clips.size() == before && count("clip.added") == 0);
    // deleted: every one, ONE edit; refused whole when one is not the song's
    assert(contains(r.no("clips delete \"" + m + " " + a + " ac_99\""), "no clip `ac_99` — nothing deleted") && r.clip(m) && r.clip(a));
    const int d2 = r.svc.model().undoDepth;
    r.events.clear();
    assert(r.ok("clips delete \"" + m + " " + a + " " + u + " " + m + "\"") == "3 clips deleted\n");
    assert(!r.clip(m) && !r.clip(a) && !r.clip(u) && r.svc.model().undoDepth == d2 + 1 && count("clip.deleted") == 3);
    assert(r.svc.model().automations.size() == 1); // its automation stays — its other clips still play it
    r.ok("undo");
    assert(r.clip(m) && r.clip(a) && r.clip(u) && r.clip(u)->at == 1.0);
    pass("clips duplicate / clips delete (R-CLIP-11): a selection of MIDI, audio and automation clips copied after itself or --by, linked, on their lanes, and removed — each ONE edit; refused whole, naming the first");
}

// R-MIDI-1: Standard MIDI Files — a pattern exported and imported back is the same notes to the tick; a file made
// elsewhere (running status, note-on velocity 0, 96 ticks a beat, named tracks; SMPTE time through its tempo) reads
// as its beats; a dropped .mid is one line — a clip on a track or a new instrument; the song exports as it plays
static void test_midi_files()
{
    Run r;
    const std::string dir = scratch();
    r.ok("project new " + freshSong("midi") + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 4");
    const std::string pt = r.svc.model().clips[0].pattern;
    r.ok("notes add " + pt + " \"C4@0:1:90 E4@0.5:0.25:70 G4@1.3333:0.6667:100 C5@3.75:0.25:127\"");
    auto notesOf = [&](const std::string &id) {
        for (const auto &x : r.svc.model().patterns)
            if (x.id == id) return x.notes;
        return std::vector<NoteModel>{};
    };
    // exported, imported: the same notes to the tick
    const std::string mid = dir + "/pattern.mid";
    r.ok("pattern export " + pt + " " + mid);
    {
        std::ifstream f(mid, std::ios::binary);
        char head[4] = {};
        f.read(head, 4);
        assert(std::string(head, 4) == "MThd");
    }
    const std::string back = firstLine(r.ok("pattern import " + mid));
    const auto a = notesOf(pt), b = notesOf(back);
    assert(a.size() == 4 && a.size() == b.size());
    for (size_t i = 0; i < a.size(); ++i)
    {
        assert(a[i].pitch == b[i].pitch && a[i].at == b[i].at && a[i].length == b[i].length && a[i].vel == b[i].vel);
    }
    // a file made elsewhere: format 1, 96 ticks a beat, two named tracks, running status, a note-on of velocity 0 as its off
    auto vlq = [](std::string &o, unsigned v) {
        std::string t(1, (char)(v & 0x7F));
        while (v >>= 7) t.insert(t.begin(), (char)((v & 0x7F) | 0x80));
        o += t;
    };
    auto be = [](std::string &o, unsigned long v, int n) { for (int i = n - 1; i >= 0; --i) o += (char)((v >> (8 * i)) & 0xFF); };
    auto track = [&](const std::string &name, const std::string &events) {
        std::string body;
        vlq(body, 0); body += "\xFF\x03"; vlq(body, (unsigned)name.size()); body += name;
        body += events;
        vlq(body, 0); body += std::string("\xFF\x2F\x00", 3);
        std::string chunk = "MTrk";
        be(chunk, body.size(), 4);
        return chunk + body;
    };
    auto header = [&](int format, int tracks, unsigned division) {
        std::string h = "MThd";
        be(h, 6, 4); be(h, (unsigned long)format, 2); be(h, (unsigned long)tracks, 2); be(h, division, 2);
        return h;
    };
    std::string bass, lead;
    // bass: C2 at beat 0 for a beat (an 0x80 off), then F2 at beat 1 — running status, its off a note-on of velocity 0
    vlq(bass, 0); bass += "\x90\x24\x64"; vlq(bass, 96); bass += std::string("\x80\x24\x00", 3);
    vlq(bass, 0); bass += "\x90\x29\x50"; vlq(bass, 48); bass += std::string("\x29\x00", 2);
    vlq(bass, 96); bass += "\x90\x2B\x40"; vlq(bass, 48); bass += std::string("\x80\x2B\x00", 3); // G2 later: F2 must END at its velocity-0 on
    vlq(lead, 192); lead += "\x91\x48\x7F"; vlq(lead, 24); lead += std::string("\x48\x00", 2);
    const std::string made = dir + "/made.mid";
    std::ofstream(made, std::ios::binary) << header(1, 2, 96) + track("Bass", bass) + track("Lead", lead);
    const std::string out = r.ok("pattern import " + made);
    const std::string pBass = firstLine(out);
    const std::string pLead = out.substr(out.find("pattern=") + 8, out.find('\n', out.find("pattern=")) - out.find("pattern=") - 8);
    {
        const auto nb = notesOf(pBass), nl = notesOf(pLead);
        assert(nb.size() == 3 && nb[0].pitch == 36 && nb[0].at == 0.0 && nb[0].length == 1.0 && nb[0].vel == 100);
        assert(nb[2].pitch == 43 && nb[2].at == 2.5 && nb[2].length == 0.5);
        assert(nb[1].pitch == 41 && nb[1].at == 1.0 && nb[1].length == 0.5 && nb[1].vel == 80);
        assert(nl.size() == 1 && nl[0].pitch == 72 && nl[0].at == 2.0 && nl[0].length == 0.25);
        for (const auto &x : r.svc.model().patterns)
            if (x.id == pBass) assert(x.name == "Bass" && x.length == 4.0);
    }
    // SMPTE time: 25 frames of 40 ticks a second, 120 bpm — a note at tick 1000 (one second) is beat 2
    std::string smpte;
    vlq(smpte, 0); smpte += std::string("\xFF\x51\x03\x07\xA1\x20", 6); // 500 000 µs a quarter
    vlq(smpte, 1000); smpte += "\x90\x3C\x64"; vlq(smpte, 250); smpte += std::string("\x80\x3C\x00", 3);
    const std::string sm = dir + "/smpte.mid";
    std::ofstream(sm, std::ios::binary) << header(0, 1, 0xE728) + track("Time", smpte); // −25 fps, 40 ticks a frame
    const auto ns = notesOf(firstLine(r.ok("pattern import " + sm)));
    assert(ns.size() == 1 && ns[0].at == 2.0 && ns[0].length == 0.5);
    // dropped on a track: ONE line — the tracks merged into one pattern, a clip of it there
    const std::string ln = r.svc.model().clips[0].lane;
    r.events.clear();
    const std::string dropped = r.ok("pattern import " + made + " --lane " + ln + " --at 8");
    const std::string merged = firstLine(dropped);
    assert(notesOf(merged).size() == 4 && contains(dropped, "made: clip="));
    bool onTrack = false;
    for (const auto &cl : r.svc.model().clips) onTrack |= cl.pattern == merged && cl.lane == ln && cl.at == 8.0 && cl.track == r.svc.model().clips[0].track;
    assert(onTrack);
    assert(contains(r.ok("undo"), "pattern import"));                    // one edit: the pattern and the clip together
    // on empty space: a new instrument of it
    const std::string drums = r.ok("pattern import " + made + " --track 1 --instrument drumfactory --at 4");
    assert(contains(drums, " clip=") && contains(drums, "made: strip="));
    // the song, as it plays: a 4-beat pattern on an 8-beat clip at beat 8 is its notes twice, from beat 8
    r.ok("clip add --strip " + r.svc.model().clips[0].track + " --pattern " + pt + " --at 8 --length 8");
    const std::string song = dir + "/song.mid";
    r.ok("project export-midi " + song);
    const auto sn = notesOf(firstLine(r.ok("pattern import " + song + " --track 1")));
    int fromEight = 0;
    for (const auto &x : sn) fromEight += x.at >= 8.0 && x.at < 16.0;
    assert(fromEight == 8 && sn.size() == 12);                          // 4 at beat 0 + 8 from the long clip
    // refused, naming why
    std::ofstream(dir + "/not.mid") << "hello";
    assert(contains(r.no("pattern import " + dir + "/not.mid"), "not a MIDI file"));
    assert(contains(r.no("pattern import " + made + " --track 3"), "--track is one of the file's 2 tracks"));
    assert(contains(r.no("pattern import " + dir + "/nowhere.mid"), "cannot read"));
    assert(contains(r.no("pattern export pt_99 " + song), "no pattern `pt_99`"));
    pass("MIDI files (R-MIDI-1): a pattern exported and imported back is the same notes to the tick; a file made elsewhere — running status, velocity-0 offs, 96 ticks a beat, named tracks, SMPTE time through its tempo — reads as its beats; a .mid dropped on a track is one line (merged, a clip), on space a new instrument; the song exports as it plays");
}

static void test_an_output_that_takes_no_sound_is_said()
{
    // D-37, R-DEV-12: the song goes on without it, it is said once, a stop stops, and it plays when it is back
    Run r;
    Paced p;
    p.dead = std::make_shared<std::atomic<bool>>(false);
    const auto dead = p.dead;
    (*r.fake.devices)[""] = p;
    r.ok("project new " + freshSong("silent-output"));
    r.ok("clip add --instrument pulsar --at 0 --length 16");
    r.ok("transport play");
    r.ok("wait 0.2");
    assert(r.svc.model().transport.silent.empty());
    r.events.clear();
    *dead = true;
    r.ok("wait 0.3");
    const double at = r.svc.model().transport.position;
    r.ok("wait 0.3");
    assert(r.svc.model().transport.silent == "default" && r.svc.model().transport.position > at);
    int said = 0;
    for (const auto &e : r.events) said += contains(e, "takes no sound");
    assert(said == 1);
    *dead = false;
    r.ok("wait 0.2");
    assert(r.svc.model().transport.silent.empty());
    *dead = true;
    r.ok("wait 0.2");
    const double t0 = steadyNow();
    r.ok("transport stop");
    assert(steadyNow() - t0 < 0.5 && !r.svc.model().transport.playing);
    pass("an output that takes no sound is said once, the song goes on, a stop stops (D-37, R-DEV-12)");
}

static void test_an_instrument_line_has_its_track()
{
    // D-36, R-LANE-3: an instrument added with no clip has a row in the lanes at once, as an input line has
    Run r;
    r.ok("project new " + freshSong("instrument-track"));
    const auto lanes = [&] { return r.svc.model().lanes.size(); };
    const int depth = r.svc.model().undoDepth;
    assert(r.ok("strip add --kind instrument --instrument grand --name Piano") == "ch_2\nmade: device=dv_1 lane=ln_1\n");
    assert(lanes() == 1 && r.svc.model().lanes[0].strip == "ch_2" && r.svc.model().lanes[0].name == "Piano" && !r.svc.model().lanes[0].ownName);
    assert(r.svc.model().undoDepth == depth + 1);                          // one gesture, one step
    r.ok("undo");
    assert(lanes() == 0 && r.svc.model().strips.size() == 1);
    r.ok("redo");
    r.ok("clip add --strip ch_2 --at 0 --length 4");                       // its first clip lands on it
    assert(lanes() == 1 && r.clip("ac_1")->lane == "ln_1");
    r.ok("clip add --instrument grand --at 0 --length 4");                 // a drop still makes ONE lane, wherever it is told to go
    assert(lanes() == 2);
    r.ok("clip add --instrument grand --at 0 --length 4 --lane new");
    assert(lanes() == 3);
    r.ok("strip add --kind bus");
    r.ok("strip add --kind vca");
    r.ok("strip add --kind audio");
    r.no("strip add --kind instrument --instrument nosuch");
    assert(lanes() == 3);
    pass("an instrument line has its track, made with it (D-36, R-LANE-3)");
}

static void test_instrument_tracks()
{
    // R-LANE-3: a lane may be an instrument's TRACK — what is put on it plays through it
    Run r;
    r.ok("project new " + freshSong("tracks"));
    auto lane = [&](const std::string &id) -> const LaneModel * {
        for (const auto &l : r.svc.model().lanes)
            if (l.id == id) return &l;
        return nullptr;
    };
    // an instrument's first clip makes its track, which shows the strip's name — and follows a rename (D-2)
    assert(r.ok("clip add --instrument pulsar --at 0 --length 4") == "ac_1\nmade: strip=ch_2 device=dv_1 pattern=pt_1 lane=ln_1\n");
    assert(lane("ln_1")->strip == "ch_2" && !lane("ln_1")->ownName && lane("ln_1")->name == "Pulsar");
    r.ok("set ch_2.name=Bass");
    assert(lane("ln_1")->name == "Bass");
    r.ok("clip add --instrument pulsar --at 0 --length 4");                 // ch_3, ln_2
    r.ok("set ch_3.name=Pad");
    assert(lane("ln_2")->strip == "ch_3");
    // put on a track: --strip implied; a pattern placed there plays through it
    assert(r.ok("clip add --lane ln_2 --at 8") == "ac_3\nmade: pattern=pt_3\n");
    assert(r.clip("ac_3")->track == "ch_3" && r.clip("ac_3")->lane == "ln_2");
    r.ok("clip add --pattern pt_1 --lane ln_2 --at 12");
    assert(r.clip("ac_4")->track == "ch_3" && r.clip("ac_4")->pattern == "pt_1");
    // moved onto another track: re-routed in the same command, and said; ONE undo takes both back
    const int depth = r.svc.model().undoDepth;
    assert(r.ok("clip move ac_1 --lane ln_2 --at 4") == "ac_1 plays through ch_3 (Pad)\n");
    assert(r.clip("ac_1")->track == "ch_3" && r.clip("ac_1")->lane == "ln_2" && r.clip("ac_1")->at == 4.0);
    assert(r.svc.model().undoDepth == depth + 1);
    r.ok("undo");
    assert(r.clip("ac_1")->track == "ch_2" && r.clip("ac_1")->lane == "ln_1" && r.clip("ac_1")->at == 0.0);
    r.ok("redo");
    // told to play through another instrument, it goes to that one's track
    assert(r.ok("clip move ac_1 --strip ch_2") == "ac_1 plays through ch_2 (Bass)\n");
    assert(r.clip("ac_1")->lane == "ln_1");
    // audio is refused on a track; a new instrument asks for its own
    assert(contains(r.no("clip add --src kick.wav --lane ln_1"), "ln_1 is the track of ch_2 (Bass), an instrument — an audio clip needs a lane of its own"));
    r.ok("clip add --src kick.wav --at 0");                                 // ch_4, its own plain lane ln_3
    assert(lane("ln_3")->strip.empty() && lane("ln_3")->name == "kick");
    assert(contains(r.no("clip move ac_5 --lane ln_1"), "ac_5 is audio — ln_1 is the track of ch_2 (Bass), an instrument"));
    assert(contains(r.no("clip add --instrument drumfactory --lane ln_1"), "a new instrument gets its own track: give --lane new"));
    assert(contains(r.no("clip add --strip ch_2 --lane ln_2"), "a clip on it plays through ch_3; leave out --strip"));
    assert(contains(r.no("clip move ac_1 --lane ln_2 --strip ch_2"), "give --lane or --strip, not both"));
    // a plain lane is organisation only, as before
    r.ok("lane add Ideas");                                                 // ln_4
    assert(r.ok("clip move ac_1 --lane ln_4").empty() && r.clip("ac_1")->track == "ch_2");
    // a lane made a track, and plain again (keeping the name it showed)
    assert(r.ok("lane add --strip ch_2") == "ln_5\n" && lane("ln_5")->name == "Bass" && lane("ln_5")->strip == "ch_2");
    assert(contains(r.no("set ln_3.strip=ch_2"), "ln_3 holds ac_5, which is audio"));
    {
        const std::string why = r.no("set ln_4.strip=ch_4");
        std::printf("    ln_4 → ch_4: %s\n", why.c_str());
        assert(contains(why, "a track belongs to an instrument or an audio line") || contains(why, "ln_4 holds ac_1")); // R-REC-3 amends R-LANE-3
    }
    assert(contains(r.no("set ln_4.strip=ch_9"), "no strip `ch_9`"));
    r.ok("set ln_4.strip=ch_2");
    assert(lane("ln_4")->strip == "ch_2" && lane("ln_4")->name == "Ideas" && lane("ln_4")->ownName);
    r.ok("set ln_5.strip=none");
    assert(lane("ln_5")->strip.empty() && lane("ln_5")->name == "Bass" && r.ok("get ln_5.strip") == "none\n");
    // relinked, its tracks go with its clips; deleted, its tracks go with it
    r.ok("clip add --instrument pulsar --at 0");                              // ch_5, ln_6
    r.ok("strip relink ch_3 --to ch_5");
    assert(lane("ln_2")->strip == "ch_5" && lane("ln_2")->name == "Pad");
    {
        // R-MIX-24 (AMENDS R-LANE-3; the user, 2026-12-21: "when delete an instrument, it still there"): a deleted
        // instrument takes its tracks and the patterns only it played with it — nothing of it is left on screen
        std::string pt;
        for (const auto &c : r.svc.model().clips)
            if (c.track == "ch_5" && !c.pattern.empty()) pt = c.pattern;
        assert(!pt.empty() && contains(r.ok("ls"), "pattern " + pt + " "));
        r.ok("strip delete ch_5 --with-clips");
        assert(!lane("ln_2") && !lane("ln_6") && !contains(r.ok("ls"), "pattern " + pt + " ") && !contains(r.ok("ls"), "ch_5"));
        r.ok("undo");
        assert(lane("ln_2") && lane("ln_2")->strip == "ch_5" && lane("ln_6") && contains(r.ok("ls"), "pattern " + pt + " "));
        r.ok("redo");
        assert(!lane("ln_2") && !lane("ln_6"));
    }
    // ls says which lanes are tracks; the file keeps them
    assert(contains(r.ok("ls"), "lane ln_1 \"Bass\" · track of ch_2\n"));
    r.ok("project save");
    {
        std::ifstream f(scratch() + "/tracks.slp");
        std::stringstream ss;
        ss << f.rdbuf();
        assert(contains(ss.str(), "tracks     = on\n") && contains(ss.str(), "#alane id=ln_1 name=\"\" track=ch_2 order=0"));
    }
    pass("instrument tracks: an instrument's lane is its track, named by it; a clip put or moved there plays through it, in one edit and said; audio refused there; lane add --strip, <lane>.strip; relink and delete carry them (R-LANE-3)");
}

static void test_a_song_from_before_tracks_adopts_them()
{
    // R-LANE-3: no `tracks` line — a lane whose clips all play through one instrument becomes its track; one
    // still carrying the name it was made with shows its strip's name; a lane of audio or of two instruments stays plain
    const std::string path = freshSong("before-tracks");
    {
        std::ofstream f(path);
        f << "arstro-project = 1\napp = solaris\nid = prj_old\nname = Old\nbpm = 120.0\n"
             "#amixer id=mx_1 name=Sources order=0\n#amixer id=mx_2 name=Buses order=1\n"
             "#atrack id=ch_1 name=Main kind=bus mixer=mx_2 order=0 gain=0.0 pan=0.0\n"
             "#atrack id=ch_2 name=Bass kind=instrument mixer=mx_1 order=0 gain=0.0 pan=0.0 out=ch_1\n"
             "#atrack id=ch_3 name=Lead kind=instrument mixer=mx_1 order=1 gain=0.0 pan=0.0 out=ch_1\n"
             "#atrack id=ch_4 name=kick kind=audio mixer=mx_1 order=2 gain=0.0 pan=0.0 out=ch_1\n"
             "#arack track=ch_2\n  #aeffect id=dv_1 type=pulsar\n#arack track=ch_3\n  #aeffect id=dv_2 type=pulsar\n"
             "#alane id=ln_1 name=\"Pulsar\" order=0\n#alane id=ln_2 name=Hooks order=1\n#alane id=ln_3 name=Mixed order=2\n"
             "#alane id=ln_4 name=Drums order=3\n#alane id=ln_5 name=Empty order=4\n"
             "#apattern id=pt_1 name=A length=4.0\n"
             "#aclip id=ac_1 track=ch_2 lane=ln_1 pattern=pt_1 at=0.0\n#aclip id=ac_2 track=ch_2 lane=ln_1 pattern=pt_1 at=4.0\n"
             "#aclip id=ac_3 track=ch_3 lane=ln_2 pattern=pt_1 at=0.0\n"
             "#aclip id=ac_4 track=ch_2 lane=ln_3 pattern=pt_1 at=0.0\n#aclip id=ac_5 track=ch_3 lane=ln_3 pattern=pt_1 at=4.0\n"
             "#aclip id=ac_6 track=ch_4 lane=ln_4 src=kick.wav in=0.0 out=0.5 at=0.0\n";
    }
    Run r;
    r.events.clear();
    r.ok("project open " + path);
    auto lane = [&](const std::string &id) -> const LaneModel * {
        for (const auto &l : r.svc.model().lanes)
            if (l.id == id) return &l;
        return nullptr;
    };
    assert(lane("ln_1")->strip == "ch_2" && lane("ln_1")->name == "Bass" && !lane("ln_1")->ownName); // made as "Pulsar": now its strip's
    assert(lane("ln_2")->strip == "ch_3" && lane("ln_2")->name == "Hooks" && lane("ln_2")->ownName); // a name of its own: kept
    assert(lane("ln_3")->strip.empty() && lane("ln_4")->strip.empty() && lane("ln_5")->strip.empty());
    int said = 0;
    for (const auto &e : r.events) said += contains(e, "became the track of") ? 1 : 0;
    assert(said == 2);
    assert(!r.svc.model().dirty);                                            // opening is not an edit
    pass("a song from before tracks: its one-instrument lanes become tracks on opening, said; a lane still named as it was made shows its strip's name; audio, mixed and empty lanes stay plain (R-LANE-3)");
}

static void test_reading_a_song_back()
{
    Run r;
    const std::string song = freshSong("readback");
    r.ok("project new " + song + " --name \"Read Back\" --bpm 100");
    r.ok("clip add --instrument pulsar --at 0 --length 8");                    // ch_2, dv_1, pt_1, ln_1
    r.ok("notes add pt_1 \"C4@0:1 E4@1\"");
    r.ok("set dv_1.filter.cutoff=800 dv_1.osc1.wave=sine ch_2.gain=-6");
    r.ok("strip add --kind bus --name Verb");                                 // ch_3
    r.ok("send add ch_2 --to ch_3 --gain -12");
    r.ok("project save");
    const int undo = r.svc.model().undoDepth;
    const std::string ls = r.ok("ls");
    assert(contains(ls, "song \"Read Back\" · 100.0 bpm · 4/4 · 8 beats\n"));
    assert(contains(ls, "mixer mx_1 \"Sources\"\n  ch_2 \"Pulsar\" instrument [pulsar dv_1] → ch_1 · gain -6.0 · sd_1 → ch_3 -12.0 dB\n"));
    // R-MIX-4 amended (C6): a bus made on Buses is placed before Main and feeds it
    assert(contains(ls, "mixer mx_2 \"Buses\"\n  ch_3 \"Verb\" bus → ch_1\n  ch_1 \"Main\" bus → master\n"));
    assert(contains(ls, "lane ln_1 \"Pulsar\" · track of ch_2\n  ac_1 @0 len 8 pt_1 via ch_2\n")); // R-LANE-3
    assert(contains(ls, "pattern pt_1 \"Pulsar\" 4 beats · 2 notes · 1 clip\n"));
    const std::string dv = r.ok("show dv_1");
    assert(contains(dv, "dv_1 pulsar (Pulsar) on ch_2\n"));
    assert(contains(dv, "  filter.cutoff 800.0 Hz  (default 20000.0)\n") && contains(dv, "  osc1.wave sine  (default saw)\n"));
    assert(!contains(dv, "filter.res"));                                      // a default is not shown
    assert(contains(r.ok("show ch_2"), "  gain -6.0 dB\n") && contains(r.ok("show ac_1"), "  pattern pt_1\n"));
    assert(contains(r.ok("show project"), "  bpm 100.0\n"));
    assert(r.no("show dv_9") == "no node `dv_9` (did you mean: dv_1?)");
    assert(r.ok("pattern print pt_1") == "# pt_1 \"Pulsar\" · 4 beats · 2 notes · played by ac_1\nC4@0:1:100  # 60\nE4@1:0.25:100  # 64\n");
    const std::string compact = r.ok("state print --json --compact");
    assert(std::count(compact.begin(), compact.end(), '\n') == 1);            // one line
    assert(!contains(compact, "deviceTypes") && !contains(compact, "\"label\"") && !contains(compact, "\"min\"") && !contains(compact, "recents"));
    assert(contains(compact, "\"params\":[\"osc1.wave=sine\",\"filter.cutoff=800.0\"]") && contains(compact, "\"notes\":[\"C4@0:1:100\",\"E4@1:0.25:100\"]"));
    assert(compact.size() * 4 < r.ok("state print --json").size());            // a quarter of the full dump, or less
    // reading is not editing: still saved, no undo step
    assert(!r.svc.model().dirty && r.svc.model().undoDepth == undo);
    assert(r.no("set dv_1.filter.cutoff=10") == "dv_1.filter.cutoff must be between 20.0 and 20000.0 Hz, got 10");
    assert(r.no("set dv_1.osc1.octave=1.5") == "dv_1.osc1.octave takes whole numbers, got 1.5");
    assert(contains(r.no("set dv_1.osc1.wave=11"), "one of: saw, pulse, triangle, sine, basic"));
    r.ok("set dv_1.osc1.wave=2");                                             // a choice by its index still reads
    assert(r.ok("get dv_1.osc1.wave") == "triangle\n");
    Run home;
    assert(contains(home.no("ls"), "no song is open"));
    pass("ls / show / pattern print / state print --json --compact read a song back (ids, names, non-default values with units) without editing it; out-of-range values refused (R-SVC-8)");
}

static void test_latency_is_compensated_and_a_render_starts_on_the_beat()
{
    // R-MIX-17. Pulsar's voice is 15 samples late inside (its half-band, REQ-analog-1); an audio strip beside it is
    // delayed to meet it, so the mix is their sum to the bit; the render starts on beat 0 (the lag trimmed), each stem
    // from beat 0; live, what the device hears is the render, `outputLatency` later
    Run r;
    const std::string dir = scratch();
    r.ok("project new " + freshSong("latency") + " --bpm 120");
    r.ok("clip add --src a.wav --at 0");                               // ch_2 → Main: no latency of its own
    r.ok("clip add --instrument pulsar --at 0 --length 2");            // ch_3, dv_1 → Main: 15 samples late inside
    r.ok("set dv_1.osc1.wave=sine dv_1.amp.attack=0 dv_1.voice.phase=reset dv_1.voice.drift=0 ch_2.gain=-12 ch_3.gain=-12");
    r.ok("notes add pt_1 \"A4@0:1\"");
    const size_t lag = (size_t)arstro::DeviceRegistry::create("pulsar")->latency();
    assert(lag == 15);
    const std::string out = dir + "/latency.wav";
    r.ok("render --out " + out + " --stems ch_2,ch_3 --ports --bits 32f"); // undithered: files compared to the bit
    const auto &mix = r.fake.written[out][0], &a = r.fake.written[dir + "/latency.ch_2.wav"][0], &p = r.fake.written[dir + "/latency.ch_3.wav"][0];
    const auto &port = r.fake.written[dir + "/latency.Main.wav"];
    auto onset = [](const std::vector<float> &x) {
        for (size_t i = 0; i < x.size(); ++i)
            if (std::fabs(x[i]) > 1e-4f) return (long long)i;
        return -1LL;
    };
    std::printf("    onsets: the audio strip %lld, Pulsar's %lld\n", onset(a), onset(p));
    assert(onset(a) >= 0 && onset(a) < 48 && std::llabs(onset(p) - onset(a)) <= 1); // each on beat 0: the lag trimmed (untrimmed: 15 later)
    bool summed = mix.size() == a.size() && mix.size() == p.size();
    for (size_t i = 0; summed && i < mix.size(); ++i)
    {
        summed = std::fabs(mix[i] - (a[i] + p[i])) < 1e-6f; // the engine sums in double; the stems are floats
        if (!summed) std::printf("    frame %zu: mix %.9g, audio %.9g + Pulsar %.9g = %.9g\n", i, mix[i], a[i], p[i], a[i] + p[i]);
    }
    if (mix.size() != a.size() || mix.size() != p.size()) std::printf("    sizes: mix %zu audio %zu Pulsar %zu\n", mix.size(), a.size(), p.size());
    assert(summed);                     // they meet at Main: the mix is their sum (a misaligned one is 1e-3 off)
    r.ok("render --out " + dir + "/exact.wav --from 1 --to 3");        // --to is exact, latency or not
    assert(r.fake.written[dir + "/exact.wav"][0].size() == 48000);
    // live: the render, `lag` frames later
    r.fake.capture->sink.clear();
    r.fake.capture->frames = 0;
    r.ok("transport play --from 0");
    waitFrames(r, 48000);
    r.ok("transport stop");
    const auto &live = r.fake.capture->sink;
    bool late = live.size() >= 2 * (40000 + lag);
    for (size_t i = 0; late && i < 40000; ++i) late = live[2 * (i + lag)] == port[0][i] && live[2 * (i + lag) + 1] == port[1][i];
    assert(late);
    pass("latency compensated (R-MIX-17): Pulsar's 15 samples — an audio strip delayed to meet it (the mix their sum, to float rounding); the render and each stem start on beat 0; live is the render, 15 frames later");
}

static void test_a_sound_becomes_a_devices_wavetable_kept_in_the_song()
{
    // R-INST-18 (REQ-pulsar-13…15): `device table` — a sound's note found and cut into cycles, a table file taken as it
    // is, the cycles IN the song (no file after), one edit; a song from before Pulsar's oscillators were tables migrated
    Run r;
    const std::string song = freshSong("table"), d = scratch() + "/table";
    auto slurp = [](const std::string &path) {
        std::ifstream f(path);
        return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    };
    r.ok("project new " + song + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 4");
    r.ok("note add pt_1 --pitch 57 --at 0 --length 2");
    auto device = [](const SolarisService &svc, const std::string &id) -> const DeviceModel * {
        for (const auto &st : svc.model().strips)
            for (const auto &dv : st.devices)
                if (dv.id == id) return &dv;
        return nullptr;
    };
    assert(device(r.svc, "dv_1")->tables.size() == 2 && device(r.svc, "dv_1")->tables[0].name == "osc1" && device(r.svc, "dv_1")->tables[0].frames == 0);
    // refused, each saying why — and nothing moved
    const int undo = r.svc.model().undoDepth;
    assert(contains(r.no("device table dv_1 osc3 --src tone.wav"), "its tables: osc1, osc2"));
    assert(contains(r.no("device table dv_1 osc1"), "--src <file> or --clear"));
    assert(contains(r.no("device table dv_1 osc1 --src missing.wav"), "cannot read"));
    std::vector<float> noise(24000);
    uint32_t seed = 12345u;
    for (auto &x : noise) { seed = seed * 1664525u + 1013904223u; x = (float)((seed >> 8) / 8388608.0 - 1.0) * 0.5f; }
    r.fake.written[d + "-noise.wav"] = {noise};
    assert(contains(r.no("device table dv_1 osc1 --src " + d + "-noise.wav"), "no clear note"));
    assert(r.svc.model().undoDepth == undo && device(r.svc, "dv_1")->tables[0].frames == 0);
    // a note (the fake decoder's half second of a 1 kHz sine): found, cut at it, the wave is `user` — ONE edit
    const std::string said = r.ok("device table dv_1 osc1 --src tone.wav");
    std::printf("    %s", said.c_str());
    assert(contains(said, "osc1: 256 frames, note B5 (1000.0 Hz)"));
    assert(r.svc.model().undoDepth == undo + 1 && r.ok("get dv_1.osc1.wave") == "user\n");
    {
        const auto &tb = device(r.svc, "dv_1")->tables[0];
        assert(tb.frames == 256 && tb.label == "tone" && std::fabs(tb.hz - 1000.0) < 0.5 && tb.meshFrames == 32 && tb.meshPoints == 128);
        assert(tb.mesh && tb.mesh->size() == 32u * 128u && device(r.svc, "dv_1")->tables[1].frames == 0);
        double peak = 0;
        for (float v : *tb.mesh) peak = std::max(peak, (double)std::fabs(v));
        assert(peak > 0.9 && peak <= 1.0); // scaled to a peak of 1
    }
    // a file that IS a table (three 2048-point frames): taken as it is
    std::vector<float> serum(3 * 2048);
    for (int k = 0; k < 3; ++k)
        for (int n = 0; n < 2048; ++n) serum[(size_t)k * 2048 + n] = (float)(0.8 * std::sin(2 * M_PI * (k + 1) * n / 2048.0));
    r.fake.written[d + "-serum.wav"] = {serum};
    assert(contains(r.ok("device table dv_1 osc2 --src " + d + "-serum.wav"), "osc2: 3 frames, a table already"));
    r.ok("set dv_1.osc2.level=0.6 dv_1.osc2.position=1");
    // it is the song's: saved as text, and a service that never saw the files plays the same
    r.ok("project save");
    r.ok("render --out " + d + "-a.wav");
    const std::string text = slurp(song);
    assert(contains(text, "table.osc1.name=tone") && contains(text, "table.osc1.hz=") && contains(text, " table.osc2=") && !contains(text, "sample=") && !contains(text, "serum.wav"));
    {
        Run q;
        q.ok("project open " + song);
        assert(device(q.svc, "dv_1")->tables[0].frames == 256 && device(q.svc, "dv_1")->tables[1].frames == 3 && !q.svc.model().dirty);
        q.ok("render --out " + d + "-b.wav");
        assert(q.fake.written[d + "-b.wav"] == r.fake.written[d + "-a.wav"]); // (its fake has no serum file: a re-read would be a sine)
    }
    // the table is what is heard: taken away, the render differs; undo brings it back
    r.ok("device table dv_1 osc1 --clear");
    assert(device(r.svc, "dv_1")->tables[0].frames == 0);
    r.ok("render --out " + d + "-c.wav");
    assert(r.fake.written[d + "-c.wav"] != r.fake.written[d + "-a.wav"]);
    r.ok("undo");
    assert(device(r.svc, "dv_1")->tables[0].frames == 256);
    // a preset carries it: saved, loaded onto another Pulsar
    r.ok("preset save dv_1 \"Table Test\" --replace");
    r.ok("clip add --instrument pulsar --at 0 --length 4");
    r.ok("preset load dv_2 \"Table Test\"");
    assert(device(r.svc, "dv_2")->tables[0].frames == 256 && device(r.svc, "dv_2")->tables[1].frames == 3 && r.ok("get dv_2.osc1.wave") == "user\n");
    // a device that holds no table says so
    r.ok("clip add --instrument drumfactory --at 0 --length 4");
    assert(contains(r.no("device table dv_3 osc1 --src tone.wav"), "holds no wavetable"));
    // REQ-pulsar-13: a song written while Pulsar had a wavetable layer — the layer is an oscillator, its file its table
    {
        Run o;
        const std::string old = freshSong("table-old");
        o.ok("project new " + old + " --bpm 120");
        o.ok("clip add --instrument pulsar --at 0 --length 4");
        o.ok("project save");
        std::string t = slurp(old);
        const auto at = t.find("type=pulsar");
        assert(at != std::string::npos);
        t.insert(at + 11, " sample=" + d + "-serum.wav osc1.level=0.0 wt.on=on wt.table=sample wt.position=0.4 wt.cutoff=900.0 mod1.source=\"lfo 1\" mod1.dest=wt.position");
        std::ofstream(old) << t;
        Run m;
        m.fake.written[d + "-serum.wav"] = {serum};
        const std::string opened = m.ok("project open " + old);
        std::printf("%s", opened.c_str());
        assert(contains(opened, "migrated: dv_1 (Pulsar): the wavetable layer is now oscillator 2"));
        assert(contains(opened, "the layer was the only source: its filter (cutoff 900.0 Hz) is now the main filter"));
        assert(contains(opened, "is now its table, kept in the song (osc2: 3 frames, a table already)"));
        assert(m.svc.model().dirty); // rewritten: the user's to save
        assert(m.ok("get dv_1.osc2.wave") == "user\n" && m.ok("get dv_1.osc2.position") == "0.4\n" && m.ok("get dv_1.filter.cutoff") == "900.0\n");
        assert(m.ok("get dv_1.mod1.dest") == "osc2.position\n" && device(m.svc, "dv_1")->tables[1].frames == 3 && device(m.svc, "dv_1")->sample.empty());
        m.ok("project save");
        const std::string after = slurp(old);
        assert(!contains(after, "wt.") && !contains(after, "sample=") && contains(after, " table.osc2="));
        Run again;
        assert(!contains(again.ok("project open " + old), "migrated:") && !again.svc.model().dirty); // once
    }
    std::puts("[PASS] a sound becomes a device's wavetable (R-INST-18): its note found and cut into cycles, a table file as it is, a sound with no note refused; kept IN the song and a preset — the same render with the files gone; one edit, undone; a song from before Pulsar's oscillators were tables migrated at open, said, once");
}

static void test_a_parameter_takes_the_players_name()
{
    // R-INST-19: `device label` — a name of the player's own for a parameter (a Pulsar macro), the device's: in the
    // song, the model and a preset; refused for no such parameter or too long; no name takes it away; one undo step
    Run r;
    const std::string song = freshSong("label");
    r.ok("project new " + song + " --bpm 120");
    r.ok("clip add --instrument pulsar --at 0 --length 4");
    auto labels = [](const SolarisService &svc) {
        for (const auto &st : svc.model().strips)
            for (const auto &dv : st.devices)
                if (dv.id == "dv_1") return dv.labels;
        return std::vector<std::pair<std::string, std::string>>();
    };
    assert(labels(r.svc).empty());
    const int undo = r.svc.model().undoDepth;
    assert(contains(r.no("device label dv_1 macro.99 X"), "has no parameter `macro.99`"));
    assert(contains(r.no("device label dv_1 macro.1 \"a name that is far too long to fit\""), "at most 24 characters"));
    assert(contains(r.no("device label dv_9 macro.1 X"), "no device"));
    r.ok("device label dv_1 macro.1 \"Big Brightness\"");
    r.ok("device label dv_1 macro.2 Motion");
    assert(r.svc.model().undoDepth == undo + 2 && labels(r.svc).size() == 2 && labels(r.svc)[0].first == "macro.1" && labels(r.svc)[0].second == "Big Brightness");
    r.ok("device label dv_1 macro.1 Bright");                       // named again: the one name
    assert(labels(r.svc).size() == 2);
    r.ok("project save");
    {
        Run q;
        q.ok("project open " + song);
        const auto l = labels(q.svc);
        assert(l.size() == 2 && ((l[0].first == "macro.1" && l[0].second == "Bright") || (l[1].first == "macro.1" && l[1].second == "Bright")));
    }
    r.ok("preset save dv_1 \"Label Test\" --replace");
    r.ok("device label dv_1 macro.2");                              // no name: taken away
    assert(labels(r.svc).size() == 1 && r.ok("get dv_1.macro.2") == "0.0\n"); // the parameter itself is as it was
    r.ok("undo");
    assert(labels(r.svc).size() == 2);
    r.ok("preset load dv_1 Init");
    assert(labels(r.svc).empty());
    r.ok("preset load dv_1 \"Label Test\"");
    assert(labels(r.svc).size() == 2);
    std::puts("[PASS] a parameter takes the player's name (R-INST-19): `device label` — kept in the song, the model and a preset; no such parameter and a name too long refused; no name takes it away; undone");
}

static void test_delivery_formats()
{
    // R-EXPORT-1: the format by the extension (or --format), the song rendered AT --rate, integer depths dithered onto
    // their grid, lossy ones at --kbps, --normalize to a loudness held under a true-peak ceiling; refusals name the way
    Run r;
    r.ok("project new " + freshSong("export") + " --bpm 120");
    for (int k = 0; k < 4; ++k) r.ok("clip add --src tone.wav --at " + std::to_string(k) + " --length 1"); // 2 s of a 1 kHz sine at 0.5
    const std::string d = scratch() + "/export";
    auto &f = r.fake;
    r.ok("render --out " + d + ".flac --to 4");
    assert(f.formats[d + ".flac"] == "flac" && f.bits[d + ".flac"] == 24 && f.rates[d + ".flac"] == 48000);
    r.ok("render --out " + d + ".mp3 --to 4");
    assert(f.formats[d + ".mp3"] == "mp3" && f.kbps[d + ".mp3"] == 320);
    r.ok("render --out " + d + ".ogg --to 4 --kbps 160");
    assert(f.formats[d + ".ogg"] == "ogg" && f.kbps[d + ".ogg"] == 160);
    r.ok("render --out " + d + ".opus --to 4");
    assert(f.formats[d + ".opus"] == "opus" && f.rates[d + ".opus"] == 48000 && f.kbps[d + ".opus"] == 192);
    r.ok("render --out " + d + ".bin --format ogg --to 4");
    assert(f.formats[d + ".bin"] == "ogg");
    // the song AT 44.1 kHz: 2 s are 88200 frames, and the tone is still 1 kHz (its file decoded at that rate)
    r.ok("render --out " + d + "44.wav --to 4 --rate 44100");
    const auto &w44 = f.written[d + "44.wav"][0];
    assert(f.rates[d + "44.wav"] == 44100 && w44.size() == 88200);
    int ups = 0;
    for (size_t i = 1; i < 44100; ++i) ups += w44[i - 1] < 0.0f && w44[i] >= 0.0f;
    assert(ups >= 998 && ups <= 1001);
    // 16 bits: on the grid, dithered (not every sample the plain rounding), and the same bytes twice
    r.ok("render --out " + d + "16.wav --to 4 --bits 16");
    const auto a16 = f.written[d + "16.wav"];
    r.ok("render --out " + d + "f32.wav --to 4 --bits 32f");
    const auto &raw = f.written[d + "f32.wav"][0];
    bool grid = true;
    int moved = 0;
    for (size_t i = 0; i < a16[0].size(); ++i)
    {
        const double k = (double)a16[0][i] * 32768.0;
        grid &= k == std::floor(k);
        moved += a16[0][i] != (float)(std::round((double)raw[i] * 32768.0) / 32768.0);
    }
    assert(grid && f.bits[d + "16.wav"] == 16 && moved > 1000);
    r.ok("render --out " + d + "16.wav --to 4 --bits 16");
    assert(f.written[d + "16.wav"] == a16);
    assert(raw.size() == a16[0].size());
    // --normalize: every file alike to the loudness — the line says what it did, the meter agrees
    const std::string said = r.ok("render --out " + d + "n.wav --to 4 --bits 32f --normalize -20 --stems ch_1");
    const std::string stem = d + "n.ch_1.wav";
    assert(contains(said, "normalize integrated=-20.0 gain=-14.0") && !contains(said, "held"));
    arstro::LoudnessMeter lm(2);
    const auto &n = f.written[d + "n.wav"];
    lm.process(n[0].data(), n[1].data(), (int)n[0].size());
    assert(std::fabs(lm.integrated() + 20.0) < 0.05);
    assert(f.written.count(stem) && std::fabs(f.written[stem][0][1000] - n[0][1000]) < 1e-6f); // Main's stem: the mix, scaled alike
    // held by the ceiling: −1 LUFS would put a sine's peak over −1 dBTP; it stops where the peak meets it
    const std::string held = r.ok("render --out " + d + "h.wav --to 4 --bits 32f --normalize -1 --ceiling -2");
    assert(contains(held, "truePeak=-2.0 held=ceiling"));
    arstro::TruePeakMeter tp(2);
    const auto &h = f.written[d + "h.wav"];
    tp.process(h[0].data(), h[1].data(), (int)h[0].size());
    assert(tp.peakDb() <= -2.0 + 1e-3 && tp.peakDb() > -2.1);
    // refusals, each naming the way
    assert(contains(r.no("render --out " + d + ".aiff"), ".wav, .flac, .mp3, .ogg or .opus"));
    assert(contains(r.no("render --out " + d + ".mp3 --bits 16"), "no bit depth"));
    assert(contains(r.no("render --out " + d + ".flac --bits 32f"), "16 or 24 for flac"));
    assert(contains(r.no("render --out " + d + ".wav --kbps 128"), "--kbps is for mp3, ogg and opus"));
    assert(contains(r.no("render --out " + d + ".mp3 --kbps 400"), "32 … 320"));
    assert(contains(r.no("render --out " + d + ".opus --rate 44100"), "48 kHz"));
    assert(contains(r.no("render --out " + d + ".mp3 --rate 96000"), "up to 48 kHz"));
    assert(contains(r.no("render --out " + d + ".wav --ceiling -1"), "goes with --normalize"));
    assert(contains(r.no("render --out " + d + ".wav --normalize 3"), "−60 … 0"));
    assert(contains(r.no("render --out " + d + ".wav --format aiff"), "wav, flac, mp3, ogg or opus"));
    pass("delivery formats (R-EXPORT-1): FLAC / MP3 / Ogg / Opus by the extension or --format; the song rendered AT 44.1 kHz "
         "(88200 frames for 2 s, the tone still 1 kHz); 16 bits on the grid, dithered, the same bytes twice; --normalize gains "
         "every file alike to −20 LUFS (the meter agrees), held at a −2 dBTP ceiling; refusals name the way");
}

static void test_forward_is_processing_order_and_moves_renumber()
{
    // R-MIX-4 amended: forward = LATER IN PROCESSING ORDER (mixer order, then strip order) for routes and sends
    Run r;
    r.ok("project new " + freshSong("forward"));
    auto onBuses = [&] { return r.svc.model().mixers[1].strips; };
    r.ok("strip add --kind bus --name Verb");                           // ch_2, made on Buses, beside Main
    assert(r.strip("ch_2")->out == "ch_1");                             // its default output is Main…
    assert(onBuses() == std::vector<std::string>({"ch_2", "ch_1"}));    // …so it is placed BEFORE Main
    r.ok("strip add --kind bus --name Delay");
    assert(r.strip("ch_3")->out == "ch_1" && onBuses() == std::vector<std::string>({"ch_2", "ch_3", "ch_1"}));
    assert(r.strip("ch_2")->targets == std::vector<std::string>({"ch_3", "ch_1", "master", "prt_1"})); // later on its own mixer
    r.ok("route ch_2 --to ch_3");                                       // same mixer, later: forward
    r.ok("send add ch_2 --to ch_1 --gain -6");
    const std::string before = r.text();
    assert(contains(r.no("route ch_3 --to ch_2"), "ch_3 (Delay, on Buses) output → ch_2 (Verb, on Buses): a strip can only feed a strip LATER in processing order"));
    assert(contains(r.no("strip move ch_1 --order 0"), "R-MIX-4"));    // Main first would turn both routes back
    assert(contains(r.no("strip move ch_3 --order 0"), "R-MIX-4"));    // ch_2 → ch_3 would point back
    assert(r.text() == before);
    // a new source still feeds Main, the bus LEAVING Buses — not the first one on it
    r.ok("clip add --src kick.wav");                                    // ch_4 on Sources
    assert(r.strip("ch_4")->out == "ch_1");
    // strip move renumbers, as mixer move does: --order 0 is first, never a tie
    r.ok("clip add --src hat.wav");                                     // ch_5
    r.ok("clip add --src snare.wav");                                   // ch_6
    r.ok("strip move ch_6 --order 0");
    assert(r.svc.model().mixers[0].strips == std::vector<std::string>({"ch_6", "ch_4", "ch_5"}));
    assert(r.strip("ch_6")->order == 0 && r.strip("ch_4")->order == 1 && r.strip("ch_5")->order == 2);
    assert(contains(r.no("strip move ch_6 --order 3"), "from 0 to 2"));
    r.ok("strip move ch_4 --mixer mx_2 --order 0");                     // onto Buses, first: its route to Main stays forward
    assert(onBuses() == std::vector<std::string>({"ch_4", "ch_2", "ch_3", "ch_1"}));
    assert(r.svc.model().mixers[0].strips == std::vector<std::string>({"ch_6", "ch_5"}) && r.strip("ch_5")->order == 1);
    assert(contains(r.no("strip move ch_5 --mixer mx_2"), "R-MIX-4")); // at the END of Buses it would feed Main backward
    pass("forward is processing order (R-MIX-4 amended): a bus made on Buses goes before Main and feeds it; same-mixer routes forward, backward ones refused naming both ends; a reorder that would point one back is refused; strip move renumbers");
}

static void test_lanes_are_reordered()
{
    Run r;
    r.ok("project new " + freshSong("lanes"));
    r.ok("lane add A");
    r.ok("lane add B");
    r.ok("lane add C");                                                 // ln_1 … ln_3
    r.ok("lane move ln_3 --to 0");
    auto ids = [&] {
        std::vector<std::string> v;
        for (const auto &l : r.svc.model().lanes) v.push_back(l.id + ":" + std::to_string(l.order));
        return v;
    };
    assert(ids() == std::vector<std::string>({"ln_3:0", "ln_1:1", "ln_2:2"}));
    r.ok("lane move ln_3 --to 2");
    assert(ids() == std::vector<std::string>({"ln_1:0", "ln_2:1", "ln_3:2"}));
    assert(contains(r.no("lane move ln_1 --to 3"), "from 0 to 2"));
    assert(contains(r.no("lane move ln_9 --to 0"), "no lane"));
    assert(contains(r.no("lane move ln_1"), "--to"));
    r.ok("undo");
    assert(ids() == std::vector<std::string>({"ln_3:0", "ln_1:1", "ln_2:2"}));
    pass("lane move reorders the lanes — renumbered, refused out of range, undone (R-LANE-1)");
}


// ── R-MIDI-4/5/6, R-CTRL-3: named ports, fixed instruments, live lines, macros ───────────────────

static void test_the_midi_router()
{
    // pure: the table and the audio thread's half, note by note
    auto route = [](const char *n, std::vector<std::string> from, int tr, int lo, int hi) {
        MidiRoute r;
        r.name = n; r.from = std::move(from); r.transpose = tr; r.low = lo; r.high = hi;
        return r;
    };
    std::vector<MidiRoute> routes = {route("midi1", {"Keys"}, 12, 0, 127), route("midi10", {"midi1", "Pads"}, -5, 60, 80)};
    assert(midiFeeds(routes, "midi10", "Keys") && midiFeeds(routes, "midi10", "Pads") && !midiFeeds(routes, "midi1", "Pads"));
    assert(midiArrivesAt(routes, "midi10", "Keys", 50, 1) == 62 && midiArrivesAt(routes, "midi1", "Pads", 50, 1) == -1);
    routes[0].from.push_back("midi10");
    assert(midiCircle(routes, "midi1") == "midi1 -> midi10 -> midi1");
    routes[0].from.pop_back();
    assert(midiCircle(routes, "midi1").empty());

    struct N { int strip, pitch, vel; bool operator==(const N &o) const { return strip == o.strip && pitch == o.pitch && vel == o.vel; } };
    std::vector<N> got;
    std::vector<std::pair<int, double>> turned;
    auto note = [&](int s, int p, int v) { got.push_back({s, p, v}); };
    auto control = [&](int s, int, double v) { turned.push_back({s, v}); };
    MidiRouter router;
    auto table = [&](int strip) { // strip 0 fixed to midi10, strip 1 armed
        MidiTable t;
        compileMidi(routes, {"Keys", "Pads"}, {MidiFixed{100, strip, "midi10"}, MidiFixed{101, strip + 1, ""}}, t);
        t.armed = 1;
        t.armedFree = true;
        t.keyboard[0] = t.keyboard[1] = true;
        return t;
    };
    auto send = [&](uint8_t st, uint8_t d1, uint8_t d2, uint8_t src) { got.clear(); router.handle(MidiEvent{st, d1, d2, src}, note, control); };
    router.publish(table(0));
    router.begin(note);
    send(0x90, 50, 100, 0);                                       // Keys 50 → midi1 62 → in 60…80 → 57, the fixed one only
    assert((got == std::vector<N>{{0, 57, 100}}));
    send(0x90, 20, 90, 0);                                        // 32: outside the range → the armed one, as pressed
    assert((got == std::vector<N>{{1, 20, 90}}));
    // the transpose changed and the engine renumbered while both are held: each off ends the note its key began
    routes[1].transpose = 7;
    got.clear();
    router.publish(table(4));
    router.begin(note);
    assert(got.empty());
    send(0x80, 50, 0, 0);
    assert((got == std::vector<N>{{4, 57, 0}}));
    send(0x90, 20, 0, 0);                                         // an on of velocity 0 is an off
    assert((got == std::vector<N>{{5, 20, 0}}));
    send(0x90, 50, 100, 0);
    assert((got == std::vector<N>{{4, 69, 100}}));
    // the same note from another device: it ends when the last key goes; the pedal holds it then
    send(0x90, 62, 80, 1);                                        // Pads 62 → 69
    assert((got == std::vector<N>{{4, 69, 0}, {4, 69, 80}}));
    send(0x80, 50, 0, 0);
    assert(got.empty());
    send(0xB0, 64, 127, 1);
    send(0x80, 62, 0, 1);
    assert(got.empty());
    send(0xB0, 64, 0, 1);
    assert((got == std::vector<N>{{4, 69, 0}}));
    send(0xE0, 0x7F, 0x7F, 0);                                     // a wheel reaches both, once each
    assert(turned.size() == 2 && turned[0].first == 4 && turned[1].first == 5 && turned[0].second > 0.99);
    // the instrument no longer played: what it held ends; a trigger's key is silent; panic ends all
    send(0x90, 50, 100, 0);
    MidiTable only;
    compileMidi(routes, {"Keys", "Pads"}, {MidiFixed{101, 3, ""}}, only);
    only.armed = 0;
    only.armedFree = true;
    only.keyboard[0] = true;
    only.quietNotes[0].set(40);
    got.clear();
    router.publish(only);
    router.begin(note);
    assert((got == std::vector<N>{{4, 69, 0}}));
    send(0x90, 40, 100, 0);
    assert(got.empty());
    send(0x90, 41, 100, 1);                                       // Pads is not one of the keyboards
    assert(got.empty());
    send(0x90, 41, 100, 0);
    got.clear();
    router.panic();
    router.begin(note);
    assert((got == std::vector<N>{{3, 41, 0}}));
    send(0x80, 41, 0, 0);
    assert(got.empty());
    pass("the MIDI router (R-MIDI-4/5): a chain's ranges and transposes in order; a fixed instrument takes its keys, the armed one the rest; an off ends the note its key began whatever changed; shared notes, the pedal, a trigger's silence, panic");
}

static void test_named_midi_ports()
{
    Run r;
    r.ok("project new " + freshSong("midiports") + " --bpm 120");
    assert(r.ok("midi add midi1 --from Keys --transpose +2") == "midi1\n");
    r.ok("midi add midi10 --from midi1,Pads --low C3 --high 72");
    const auto &ports = r.svc.model().settings.midiPorts;
    assert(ports.size() == 2 && ports[0].transpose == 2 && ports[1].from.size() == 2 && ports[1].low == 48 && ports[1].high == 72);
    assert(contains(r.ok("midi ports"), "midi10\tmidi1, Pads\tkeys C3…C5"));
    const Settings back = Settings::parse(r.ok("settings print"));
    assert(back.midiPorts.size() == 2 && back.midiPorts[1].from == std::vector<std::string>({"midi1", "Pads"}) && back.midiPorts[1].low == 48 && back.midiPorts[0].transpose == 2);
    // refusals change nothing
    assert(contains(r.no("midi set midi1 --from midi10"), "from itself: midi1 -> midi10 -> midi1"));
    assert(contains(r.no("midi add midi1"), "already") && contains(r.no("midi add \"a b\""), "letters, digits") && contains(r.no("midi set nope --on off"), "there are: midi1, midi10"));
    assert(contains(r.no("midi set midi10 --low 80 --high 40"), "above the highest") && contains(r.no("midi set midi1 --channel 17"), "1 … 16"));
    assert(r.svc.model().settings.midiPorts[1].low == 48 && r.svc.model().settings.midiPorts[0].from == std::vector<std::string>{"Keys"});
    // live: a step, a set; never in the settings
    r.ok("midi transpose midi1 +1");
    r.ok("midi transpose midi1 +1");
    r.ok("midi transpose midi1 -3");
    assert(r.svc.model().settings.midiPorts[0].shift == -1 && r.svc.model().settings.midiPorts[0].transpose == 2);
    assert(!contains(r.ok("settings print"), "shift") && contains(r.events.back(), "midi.shifted port=midi1 shift=-1"));
    r.ok("midi transpose midi1 0");
    // the range from two keys, as they arrive: midi1 adds two on the way to midi10
    r.ok("midi learn midi10");
    assert(r.svc.model().midiLearning == "midi10");
    r.fake.key(0x90, 70, 100);
    r.fake.key(0x80, 70, 0);
    r.fake.key(0x90, 50, 100);
    r.svc.pump();
    assert(r.svc.model().midiLearning.empty() && r.svc.model().settings.midiPorts[1].low == 52 && r.svc.model().settings.midiPorts[1].high == 72);
    // called something else, the ports it feeds follow; removed, they lose it
    r.ok("midi set midi1 --name left");
    assert(r.svc.model().settings.midiPorts[1].from[0] == "left");
    r.ok("midi remove left");
    assert(r.svc.model().settings.midiPorts.size() == 1 && r.svc.model().settings.midiPorts[0].from == std::vector<std::string>{"Pads"});
    assert(r.svc.model().undoDepth == 0);                          // the machine's: never an edit
    pass("named MIDI ports (R-MIDI-4): added, chained, filtered, kept in the settings; a circle, a bad range, a taken name refused; the live transpose the session's; a range learnt from two keys as they arrive; renamed and removed, their followers follow");
}

/** The level of what was heard from frame `a` to `b`. */
static double rmsOf(const std::vector<float> &x, size_t a, size_t b)
{
    double s = 0;
    for (size_t i = 2 * a; i < 2 * b; ++i) s += (double)x[i] * x[i];
    return std::sqrt(s / (double)(2 * (b - a)));
}

static void test_an_instrument_fixed_to_a_port()
{
    // R-MIDI-5/6: fixed instruments sound with nothing armed, two at once, whatever is armed; a value set reaches the
    // running monitor with no restart
    Run r;
    auto host = r.fake.host();
    host.liveLines = true;                                        // a window
    SolarisService svc(host);
    std::string err;
    auto ok = [&](const std::string &l) { if (!svc.dispatchText(l, err)) std::printf("    `%s`: %s\n", l.c_str(), err.c_str()); assert(err.empty()); return svc.output(); };
    auto wait = [&](long long n) { for (int i = 0; i < 4000 && r.fake.capture->frames.load() < n; ++i) ok("wait 0.005"); assert(r.fake.capture->frames.load() >= n); };
    const auto &cap = *r.fake.capture;
    r.fake.capture->sink.reserve(2 * 8000000);
    ok("project new " + freshSong("pinned") + " --bpm 120");
    ok("strip add --kind instrument --instrument pulsar");         // ch_2
    ok("strip add --kind instrument --instrument pulsar");         // ch_3
    assert(cap.frames.load() == 0);                                // nothing live: nothing plays
    ok("set ch_2.midi=midi10");                                    // named before this machine defines it: kept, and said
    assert(contains(serializeProject(*svc.project()), "midi=\"midi10\"") || contains(serializeProject(*svc.project()), "midi=midi10"));
    assert(contains(svc.model().strips[1].midiProblem, "no MIDI port named midi10") || contains(svc.model().strips[0].midiProblem, "no MIDI port named midi10"));
    assert(cap.frames.load() == 0);
    ok("midi add midi10 --from Keys --high 59");                   // now it plays, nothing armed
    ok("midi add midi2 --from Keys --low 60");
    ok("set ch_3.midi=midi2");
    wait(cap.frames.load() + 9600);
    const size_t a = cap.frames.load();
    assert(peakOf(cap.sink, 0, 2 * a) == 0.0f);
    gThreadAllocs = 0;
    gCountThreads = true;
    r.fake.key(0x90, 45, 110);
    wait((long long)a + 14400);
    assert(peakOf(cap.sink, 2 * a, 2 * (a + 14400)) > 0.02f);
    // the lower one muted while both are held: only the upper is heard, and the stream never stopped
    r.fake.key(0x90, 72, 110);
    const size_t frames = cap.frames.load();
    ok("set ch_2.mute=true");
    ok("strip arm ch_3");
    ok("strip arm ch_2");                                          // arming touches no fixed line
    assert(cap.frames.load() >= (long long)frames);
    wait((long long)frames + 14400);
    const size_t b = cap.frames.load();
    assert(rmsOf(cap.sink, b - 4800, b) > 0.005);
    ok("set ch_3.mute=true");
    wait((long long)b + 9600);
    const size_t c = cap.frames.load();
    assert(peakOf(cap.sink, 2 * (c - 2400), 2 * c) < 1e-4f);
    gCountThreads = false;
    if (gThreadAllocs.load()) std::printf("    %ld allocations on the audio thread\n", gThreadAllocs.load());
    assert(gThreadAllocs.load() == 0);
    err.clear();
    ok("strip add --kind audio --name A");
    assert(!svc.dispatchText("set ch_4.midi=midi10", err) && contains(err, "plays no notes"));
    assert(!svc.dispatchText("set ch_2.midi=\"micro KEY\"", err) && contains(err, "name the device first"));
    err.clear();
    ok("set ch_2.midi=none");
    ok("set ch_3.midi=none");
    ok("strip arm none");
    ok("wait 0.02");
    const long long still = cap.frames.load();
    ok("wait 0.05");
    assert(cap.frames.load() == still);                            // no line live: the monitor is gone
    pass("instruments fixed to named MIDI ports (R-MIDI-5): kept by name before the machine has it, two play at once split by range with nothing armed; mutes and arming reach the running monitor without a gap or an allocation; loosed, it stops");
}

static void test_macro_knobs()
{
    // R-CTRL-4: a knob of the song's, linked to numbers by formulas, turned by a control of a named port
    Run r;
    r.ok("project new " + freshSong("knobs") + " --bpm 120");
    r.ok("strip add --kind instrument --instrument pulsar");       // ch_2, dv_1
    r.ok("midi add midi10 --from Pads");
    r.ok("set dv_1.filter.cutoff=1000");
    const auto knob = [&](size_t i) -> const KnobModel & { return r.svc.model().knobs[i]; };
    const auto at = [&](const std::string &a) { return binding(r, a)->live; };
    // made from a number: its name, and the KNOB goes to where the number is — nothing moves
    assert(firstLine(r.ok("knob add --link dv_1.filter.cutoff")) == "kn_1" && knob(0).name == "Cutoff");
    assert(knob(0).destinations.size() == 1 && knob(0).destinations[0].curve == "glide" && knob(0).destinations[0].label == "Cutoff" && contains(knob(0).destinations[0].owner, "Pulsar"));
    assert(std::fabs(at("dv_1.filter.cutoff") - 1000.0) < 0.1);
    const double lo = knob(0).destinations[0].from, hi = knob(0).destinations[0].to;
    r.ok("set kn_1.value=0");
    assert(std::fabs(at("dv_1.filter.cutoff") - lo) < 1e-6);
    r.ok("set kn_1.value=0.5");                                    // half way is the ratio's middle, not the difference's
    assert(std::fabs(at("dv_1.filter.cutoff") - std::sqrt(lo * hi)) < 0.01 * std::sqrt(lo * hi));
    // a second one follows the knob; a range either way round; a gain from silence to where it stands, in loudness
    r.ok("set ch_2.gain=-6");
    r.ok("knob link kn_1 ch_2.gain");
    assert(knob(0).value == 0.5 && knob(0).destinations.size() == 2 && knob(0).destinations[1].curve == "fade" && knob(0).destinations[1].from == -120.0 && knob(0).destinations[1].to == -6.0);
    assert(std::fabs(at("ch_2.gain") + 12.02) < 0.01);             // half the amplitude
    r.ok("knob link kn_1 ch_2.pan --from 1 --to -1");
    assert(at("ch_2.pan") == 0.0);
    r.ok("set kn_1.value=1");
    assert(at("ch_2.pan") == -1.0 && std::fabs(at("ch_2.gain") + 6.0) < 1e-6);
    r.ok("knob link kn_1 ch_2.pan --to 0");                        // again: its range changed, the end not given kept
    assert(knob(0).destinations[2].from == 1.0 && knob(0).destinations[2].to == 0.0 && at("ch_2.pan") == 0.0);
    assert(contains(r.ok("get ch_2.pan"), "=lerp(1.0, 0.0, kn_1.value)") && contains(r.ok("eval ch_2.pan --explain"), "a macro knob"));
    // a formula of the user's own is a destination too
    r.ok("set project.masterGain=\"=0 - 6 * kn_1.value\"");
    assert(knob(0).destinations.size() == 4 && knob(0).destinations[3].curve.empty() && at("project.masterGain") == -6.0);
    assert(contains(r.ok("knob list"), "ch_2.pan\t") && contains(r.ok("knob list"), "1.0 … 0.0"));
    // the song keeps it all
    assert(contains(r.text(), "#aknob id=kn_1 name=Cutoff value=1"));
    Project again;
    std::string err;
    assert(parseProject(r.text(), again, err) && again.knobs.size() == 1 && serializeProject(again) == r.text());
    // refused, changing nothing
    assert(contains(r.no("set kn_1.value=1.2"), "0 … 1") && contains(r.no("knob link kn_9 ch_2.pan"), "no macro knob") && contains(r.no("knob link kn_1 dv_1.filter.nope"), "no parameter"));
    assert(contains(r.no("set kn_1.value=\"=ch_2.pan\""), "loop") && contains(r.no("knob set kn_1 --cc 200"), "0 … 127") && contains(r.no("knob unlink kn_1 ch_1.pan"), "does not move"));
    r.ok("strip add --kind audio --name Other");                   // ch_3
    r.ok("auto create ch_3.pan");
    assert(contains(r.no("knob link kn_1 ch_3.pan"), "driven by =au_1"));
    assert(contains(r.no("knob delete kn_1"), "project.masterGain"));
    // captured: the next control moved; then it turns the knob — from that port's devices only
    r.ok("knob learn kn_1");
    assert(r.svc.model().knobLearning == "kn_1");
    r.fake.keyFrom(1, 0xB0, 21, 10);                               // a knob's small move is enough
    r.svc.pump();
    assert(r.svc.model().knobLearning.empty() && knob(0).control == "midi10 · CC 21" && knob(0).value == 1.0); // its value not taken
    r.fake.keyFrom(0, 0xB0, 21, 0);
    r.svc.pump();
    assert(knob(0).value == 1.0);
    for (int v : {100, 80, 64}) r.fake.keyFrom(1, 0xB0, 21, (uint8_t)v);
    r.svc.pump();
    assert(std::fabs(knob(0).value - 64.0 / 127.0) < 1e-5 && std::fabs(at("ch_2.pan") - (1.0 - 64.0 / 127.0)) < 1e-4);
    // let go: it stays where the knob had it; the knob deleted, the rest too
    const double pan = at("ch_2.pan"), cut = at("dv_1.filter.cutoff");
    r.ok("knob unlink kn_1 ch_2.pan");
    assert(knob(0).destinations.size() == 3 && std::fabs(std::stod(r.ok("get ch_2.pan")) - pan) < 1e-5);
    r.ok("knob delete kn_1 --unbind");
    assert(r.svc.model().knobs.empty() && std::fabs(std::stod(r.ok("get dv_1.filter.cutoff")) - cut) < 0.01 * cut);
    r.ok("undo");
    assert(knob(0).destinations.size() == 3);
    // a knob automated: the automation has it, the control does not
    r.ok("auto create kn_1.value");
    r.fake.keyFrom(1, 0xB0, 21, 127);
    r.svc.pump();
    assert(knob(0).formula == "=au_2");
    // a port this machine lacks: kept, and said
    r.ok("midi remove midi10");
    assert(contains(knob(0).problem, "no MIDI port named midi10"));
    pass("macro knobs (R-CTRL-4): made from a number at that number's place; destinations listed with their range — glide, fade, straight, either way round, a formula of one's own; learnt from a named port's control and turned by it; let go where they stand; refusals change nothing");
}

static void test_a_knob_turned_live()
{
    // R-CTRL-4: turned while a note is held — stopped with the instrument live, then playing: heard, no engine rebuilt, no
    // sample lost, nothing allocated on the audio thread
    Run r;
    auto host = r.fake.host();
    host.liveLines = true;
    SolarisService svc(host);
    std::string err;
    auto ok = [&](const std::string &l) { if (!svc.dispatchText(l, err)) std::printf("    `%s`: %s\n", l.c_str(), err.c_str()); assert(err.empty()); return svc.output(); };
    const auto &cap = *r.fake.capture;
    auto wait = [&](long long n) { for (int i = 0; i < 6000 && cap.frames.load() < n; ++i) ok("wait 0.005"); assert(cap.frames.load() >= n); };
    auto level = [&] { const size_t n = (size_t)cap.frames.load(); return rmsOf(cap.sink, n - 4800, n); };
    r.fake.capture->sink.reserve(2 * 12000000);
    ok("project new " + freshSong("knoblive") + " --bpm 120");
    ok("strip add --kind instrument --instrument pulsar");          // ch_2
    ok("midi add midi1 --from Keys");
    ok("set ch_2.midi=midi1");
    ok("knob add Level --port midi1 --cc 20");
    ok("knob link kn_1 ch_2.gain --from -60 --to 0");               // the knob to the top: 0 dB
    ok("strip add --kind instrument --instrument pulsar");          // ch_3: an automated one, which the stopped song does not play
    ok("auto create ch_3.pan");
    assert(svc.model().knobs[0].value == 1.0);
    r.fake.key(0x90, 57, 110);
    wait(cap.frames.load() + 24000);
    const double full = level();
    assert(full > 0.005);
    gThreadAllocs = 0;
    gCountThreads = true;
    const long long before = cap.frames.load();
    for (int v = 126; v >= 64; --v) { r.fake.key(0xB0, 20, (uint8_t)v); ok("wait 0.001"); }
    assert(cap.frames.load() >= before);                             // the same stream: a restart begins another
    wait(cap.frames.load() + 14400);
    const double half = level();                                    // the note is still held
    std::printf("    stopped: %.4f at the top, %.4f at the middle (%.2f dB)\n", full, half, 20.0 * std::log10(half / full));
    assert(std::fabs(20.0 * std::log10(half / full) + 6.0) < 1.5);
    r.fake.key(0xB0, 20, 0);
    wait(cap.frames.load() + 14400);
    assert(level() < 0.01 * full);
    gCountThreads = false;
    assert(gThreadAllocs.load() == 0);
    r.fake.key(0x80, 57, 0);
    // playing
    ok("clip add --strip ch_2 --length 32");
    ok("note add pt_1 --pitch 45 --at 0 --length 32");
    ok("set kn_1.value=1");
    ok("transport play");
    wait(cap.frames.load() + 24000);
    const int swaps = svc.model().transport.swaps;
    const double loud = level();
    gThreadAllocs = 0;
    gCountThreads = true;
    r.fake.key(0xB0, 20, 64);
    wait(cap.frames.load() + 14400);
    const double mid = level();
    gCountThreads = false;
    std::printf("    playing: %.2f dB at the middle, %d engines built, %ld allocations\n", 20.0 * std::log10(mid / loud), svc.model().transport.swaps - swaps, gThreadAllocs.load());
    assert(svc.model().transport.swaps == swaps && gThreadAllocs.load() == 0);
    assert(std::fabs(20.0 * std::log10(mid / loud) + 6.0) < 1.5);
    for (const auto &b : svc.model().bindings)
        if (b.address == "ch_2.gain") assert(std::fabs(b.live + 5.93) < 0.1); // what it moves says where it is
    ok("transport stop");
    pass("a macro knob turned live (R-CTRL-4): a held note follows it with the song stopped and with it playing, by the level it should; no engine built, no stream restarted, nothing allocated on the audio thread");
}

static void test_live_pins()
{
    // R-LIVE-4/5: which lines the Live screen shows, and which numbers — the song's pins, or those chosen for a line
    Run r;
    r.ok("project new " + freshSong("pins") + " --bpm 120");
    r.ok("strip add --kind instrument --instrument pulsar");       // ch_2, dv_1
    r.ok("strip add --kind instrument --instrument pulsar --name Pad"); // ch_3, dv_2
    r.ok("strip add --kind audio --name Voice");                   // ch_4: no input yet
    r.ok("device add ch_2 --type entangle");                         // dv_3
    const auto &m = r.svc.model();
    const auto row = [&](const std::string &ch) { std::vector<const PinModel *> v; for (const auto &x : m.pins) if (x.strip == ch) v.push_back(&x); return v; };
    assert((m.liveLines == std::vector<std::string>{"ch_2", "ch_3"}));
    r.ok("port add Mic --dir in");                                 // prt_2
    r.ok("set ch_4.input=prt_2");
    assert(m.liveLines.size() == 3 && m.liveLines[2] == "ch_4");
    // nothing pinned, nothing moved: the devices' first numbers, the volume last — an effect's said with its name
    assert(row("ch_2").size() == 3 && row("ch_2")[0]->address.rfind("dv_1.", 0) == 0 && row("ch_2")[1]->address.rfind("dv_3.", 0) == 0);
    assert(row("ch_2")[1]->label.rfind("Entangle", 0) == 0 && row("ch_2")[2]->label == "Volume" && row("ch_2")[0]->automatic && row("ch_2")[0]->id.empty());
    // what its macros and its knobs move comes first
    r.ok("macro add Chorus --do \"set dv_1.filter.cutoff=2000; set dv_3.decay=2 ch_3.mute=off\"");
    r.ok("knob add --link dv_1.filter.res");
    assert(row("ch_2").size() == 4 && row("ch_2")[0]->address == "dv_1.filter.cutoff" && row("ch_2")[0]->logScale && row("ch_2")[0]->unit == "Hz");
    assert(row("ch_2")[1]->address == "dv_3.decay" && row("ch_2")[2]->address == "dv_1.filter.res" && row("ch_2")[3]->address == "ch_2.gain");
    // pinned: those alone, in that order; the sound's own text is what it was but for the pins; one undo step
    assert(r.ok("pin add dv_3.decay ch_2.pan dv_1.filter.cutoff") == "pn_1\npn_2\npn_3\n");
    assert(row("ch_2").size() == 3 && row("ch_2")[0]->id == "pn_1" && row("ch_2")[1]->address == "ch_2.pan" && !row("ch_2")[0]->automatic);
    assert(contains(r.text(), "#apin id=pn_1 address=dv_3.decay"));
    Project again;
    std::string err;
    assert(parseProject(r.text(), again, err) && again.pins.size() == 3 && serializeProject(again) == r.text());
    const std::string kept = r.text();
    assert(contains(r.no("pin add dv_3.decay"), "pinned already") && contains(r.no("pin add ch_2.gain project.masterGain"), "on no line") && contains(r.no("pin add kn_1.value"), "on no line"));
    assert(contains(r.no("pin add dv_1.filter.nope"), "no parameter") && contains(r.no("pin delete ch_2.gain"), "not pinned"));
    assert(r.text() == kept);
    assert(contains(r.ok("pin list"), "pn_2\tch_2.pan\tPan") && contains(r.ok("pin list"), "auto\tch_3.gain"));
    r.ok("undo");
    assert(row("ch_2").size() == 4 && row("ch_2")[0]->automatic);
    r.ok("redo");
    r.ok("pin delete ch_2.pan");
    r.ok("device remove dv_3");                                    // its pin goes with it
    assert(row("ch_2").size() == 1 && row("ch_2")[0]->address == "dv_1.filter.cutoff");
    // the scene in force: the last macro with no second press that set something
    r.ok("macro add Verse --do \"set dv_1.filter.cutoff=500\"");
    r.ok("macro add Pad --do \"set ch_3.mute=on\" --again \"set ch_3.mute=off\"");
    r.ok("macro run mc_2"); r.ok("macro run mc_3");
    assert(!m.macros[0].current && m.macros[1].current && !m.macros[2].current && m.macros[2].engaged);
    pass("live lines and their pinned numbers (R-LIVE-4/5): instruments and input lines; with none pinned, what macros and knobs move, first numbers, volume; pinned in order, kept in the song, undone as one, gone with the device; refusals change nothing; the scene in force");
}

static void test_stopped_lines_are_metered()
{
    // R-LIVE-6: the song never plays in an acoustic show — the levels, the load, the delay, the loudness are the live lines'
    Run r;
    auto host = r.fake.host();
    host.liveLines = true;
    SolarisService svc(host);
    std::string err;
    auto ok = [&](const std::string &l) { if (!svc.dispatchText(l, err)) std::printf("    `%s`: %s\n", l.c_str(), err.c_str()); assert(err.empty()); };
    const auto &cap = *r.fake.capture;
    auto wait = [&](long long n) { for (int i = 0; i < 6000 && cap.frames.load() < n; ++i) ok("wait 0.005"); assert(cap.frames.load() >= n); };
    r.fake.capture->sink.reserve(2 * 12000000);
    ok("project new " + freshSong("livemeters") + " --bpm 120");
    ok("strip add --kind instrument --instrument pulsar");          // ch_2
    ok("midi add midi1 --from Keys");
    ok("set ch_2.midi=midi1");
    const auto &m = svc.model();
    const auto strip = [&]() -> const StripModel & { for (const auto &s : m.strips) if (s.id == "ch_2") return s; std::abort(); };
    wait(cap.frames.load() + 4800);
    assert(!m.transport.playing && m.transport.monitoring && strip().peak[0] < 1e-6f && m.transport.latencyMs >= 0.0);
    const long long got = m.settings.midiPorts[0].messages;
    r.fake.key(0x90, 57, 110);
    wait(cap.frames.load() + 60000);
    svc.pump();
    std::printf("    a held note, the song stopped: strip %.3f, master %.3f, %.1f LUFS, cpu %.3f\n", strip().rms[0], m.transport.masterRms[0], m.loudness.live, m.transport.cpu);
    assert(strip().rms[0] > 0.005f && strip().peak[0] > 0.0f && m.transport.masterRms[0] > 0.005f && m.loudness.live > -60.0 && m.transport.cpu > 0.0f);
    assert(m.loudness.integrated == -144.0);                         // the song's own: never played
    assert(m.settings.midiPorts[0].messages == got + 1 && m.settings.midiPorts[0].held.size() == 1);
    // nothing live any more: the levels go out
    ok("set ch_2.midi=");
    svc.pump();
    assert(!m.transport.monitoring && strip().rms[0] == 0.0f && m.transport.masterPeak[0] == 0.0f && m.loudness.live == -144.0);
    pass("the lines heard with the song stopped are measured (R-LIVE-6): strip and master levels, load, loudness; the song's own loudness untouched; out when nothing is live; a port counts its messages");
}

static void test_macros()
{
    Run r;
    r.ok("project new " + freshSong("macros") + " --bpm 120");
    r.ok("strip add --kind instrument --instrument pulsar");       // ch_2
    r.ok("midi add midi10 --from Pads");
    assert(firstLine(r.ok("macro add Up --port midi10 --note C2 --do \"midi transpose midi10 +1; set ch_2.gain=-6\"")) == "mc_1");
    assert(contains(r.text(), "#amacro id=mc_1") && r.svc.model().macros[0].trigger == "midi10 · C2" && r.svc.model().macros[0].problem.empty());
    Project again;
    std::string err;
    assert(parseProject(r.text(), again, err) && again.macros.size() == 1 && again.macros[0].script == "midi transpose midi10 +1; set ch_2.gain=-6" && serializeProject(again) == r.text());
    // what a script may not hold
    assert(contains(r.no("macro set mc_1 --do \"render --out x.wav\""), "may only") && contains(r.no("macro set mc_1 --do \"macro run mc_1\""), "may only"));
    assert(contains(r.no("macro set mc_1 --do \"project save\""), "may only") && contains(r.no("macro set mc_1 --do \"set ch_9.gain=0\""), "ch_9"));
    assert(contains(r.no("macro set mc_1 --do \"set ch_2.mute=maybe\""), "true/false") && contains(r.no("macro set mc_1 --do \"set ch_2.gain=loud\""), "loud")); // a value it could never take
    assert(contains(r.no("macro set mc_1 --do \"sett ch_2.gain=0\""), "sett") && contains(r.no("macro set mc_1 --note 3 --cc 4"), "one trigger"));
    assert(r.svc.model().macros[0].script == "midi transpose midi10 +1; set ch_2.gain=-6");
    // fired by its key — from Pads, not from Keys; the transpose it makes does not move its trigger
    r.fake.keyFrom(0, 0x90, 36, 100);
    r.svc.pump();
    assert(r.svc.model().macros[0].runs == 0);
    for (int i = 0; i < 3; ++i) { r.fake.keyFrom(1, 0x90, 36, 100); r.fake.keyFrom(1, 0x80, 36, 0); r.svc.pump(); }
    assert(r.svc.model().macros[0].runs == 3 && r.svc.model().settings.midiPorts[0].shift == 3 && r.ok("get ch_2.gain") == "-6.0\n");
    // captured: the next control used; then as it rises past half, once a press
    r.ok("macro add Loud --do \"set ch_2.gain=0\" --again \"set ch_2.gain=-12\"");
    r.ok("macro learn mc_2");
    assert(r.svc.model().macroLearning == "mc_2");
    r.fake.keyFrom(1, 0xB0, 20, 127);
    r.svc.pump();
    assert(r.svc.model().macroLearning.empty() && r.svc.model().macros[1].trigger == "midi10 · CC 20" && r.svc.model().macros[1].runs == 0);
    r.fake.keyFrom(1, 0xB0, 20, 0);
    r.fake.keyFrom(1, 0xB0, 20, 127);
    r.fake.keyFrom(1, 0xB0, 20, 0);
    r.svc.pump();
    assert(r.ok("get ch_2.gain") == "0.0\n" && r.svc.model().macros[1].engaged);
    for (int v : {10, 50, 70, 90, 127}) r.fake.keyFrom(1, 0xB0, 20, (uint8_t)v); // a fader: once
    r.svc.pump();
    assert(r.ok("get ch_2.gain") == "-12.0\n" && !r.svc.model().macros[1].engaged && r.svc.model().macros[1].runs == 2);
    // recorded by doing it: what was set, and back
    r.ok("macro add Chorus");
    assert(contains(r.no("macro run mc_3"), "does nothing yet"));
    r.ok("macro record mc_3");
    r.ok("set ch_2.gain=-3");
    r.ok("set ch_2.gain=-2");
    r.ok("set ch_2.pan=0.5");
    r.ok("macro record --stop");
    assert(r.svc.model().macros[2].script == "set ch_2.gain=-2.0 ch_2.pan=0.5" && r.svc.model().macros[2].again == "set ch_2.gain=-12.0 ch_2.pan=0.0" && r.svc.model().macros[2].engaged);
    r.ok("macro run mc_3");
    assert(r.ok("get ch_2.gain") == "-12.0\n" && r.ok("get ch_2.pan") == "0.0\n");
    r.ok("macro run mc_3");
    assert(r.ok("get ch_2.gain") == "-2.0\n");
    // a line that no longer works is said, before the show and at the press; the others still run
    r.ok("macro add Both --do \"set ch_2.gain=-9; strip arm ch_2\"");
    r.ok("macro set mc_4 --do \"midi transpose midi10 0; set ch_2.pan=-1\"");
    r.ok("midi remove midi10");
    assert(contains(r.svc.model().macros[3].problem, "no MIDI port named midi10") && contains(r.svc.model().macros[0].problem, "no MIDI port named midi10"));
    assert(contains(r.no("macro run mc_4"), "1 of 2 lines") && r.ok("get ch_2.pan") == "-1.0\n");
    r.ok("macro delete mc_1");
    r.ok("undo");
    assert(r.svc.model().macros.size() == 4);
    pass("macros (R-CTRL-3): a key or control of a named port runs lines of the grammar, a second press the others; captured; recorded by doing, with the way back; a transpose never moves a trigger; files and unknown lines refused; what would fail is said before it is needed");
}

static void test_the_show()
{
    // the user's show, 2026-12-30: a keyboard plays the piano while a voice is sung through Aether; in the chorus one
    // control raises the voice's chorus and harmony and brings the drums in; again, they go. No engine is rebuilt.
    Run r;
    r.fake.inMode = "tone";                                        // the voice: a 1 kHz sine at 0.5
    r.fake.capture->sink.reserve(2 * 8000000);
    const auto &cap = *r.fake.capture;
    r.ok("project new " + freshSong("show") + " --bpm 120");
    r.ok("clip add --instrument drumfactory --at 0 --length 64");  // ch_2 dv_1 pt_1: the drums, muted till the chorus
    for (int i = 0; i < 8; ++i) r.ok("note add pt_1 --pitch 36 --at " + std::to_string(i));
    r.ok("set ch_2.mute=true ch_2.gain=6");
    r.ok("strip add --kind instrument --instrument grand");        // ch_3: the piano
    r.ok("midi add midi1 --from Keys");
    r.ok("set ch_3.midi=midi1");
    const std::string vox = firstLine(r.ok("input add --name Voice"));
    const std::string fx = firstLine(r.ok("device add " + vox + " --type aether"));
    r.ok("set " + fx + ".gate.on=off " + fx + ".tune.on=off " + fx + ".harmony.on=on " + fx + ".chorus.send=0 " + fx + ".harmony.send=0");
    r.ok("midi add pads --from Pads");
    const std::string mc = firstLine(r.ok("macro add Chorus --port pads --cc 20"));
    r.ok("transport play --from 0");
    waitFrames(r, cap.frames.load() + 24000);
    r.ok("strip arm ch_2");                                         // another track selected: neither line cares
    const size_t verse = cap.frames.load();
    waitFrames(r, verse + 24000);
    const double voice = rmsOf(cap.sink, verse, verse + 24000);
    assert(voice > 0.05);                                          // the voice is heard while the song plays, unarmed
    r.fake.keyFrom(0, 0x90, 48, 120);
    const size_t struck = cap.frames.load();
    waitFrames(r, struck + 24000);
    // a tone beside the piano: C3's fundamental, 130.8 Hz
    auto at = [&](double hz, size_t from, size_t n) {
        double c = 0, s = 0;
        for (size_t i = 0; i < n; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos(2 * M_PI * i / n), x = cap.sink[2 * (from + i)] * w;
            c += x * std::cos(2 * M_PI * hz * i / 48000);
            s += x * std::sin(2 * M_PI * hz * i / 48000);
        }
        return 4 * std::sqrt(c * c + s * s) / n;
    };
    const double piano = at(261.6, struck + 4800, 19200), before = at(261.6, struck - 19200, 19200);
    if (!(piano > 20 * before && piano > 0.002)) std::printf("    the piano's second partial: %g before, %g struck\n", before, piano);
    assert(piano > 20 * before && piano > 0.002);
    // the chorus, recorded once by doing it — then one control
    r.ok("macro record " + mc);
    r.ok("set " + fx + ".chorus.send=0.8 " + fx + ".harmony.send=0.9");
    r.ok("set ch_2.mute=false");
    r.ok("macro record --stop");
    r.ok("macro run " + mc);                                        // back to the verse
    assert(r.ok("get ch_2.mute") == "true\n" && r.ok("get " + fx + ".chorus.send") == "0.0\n");
    const int swaps = r.svc.model().transport.swaps;
    for (int turn = 0; turn < 3; ++turn)
    {
        r.fake.keyFrom(1, 0xB0, 20, 127);
        r.fake.keyFrom(1, 0xB0, 20, 0);
        const size_t f = cap.frames.load();
        waitFrames(r, f + 24000);
        const bool chorus = turn % 2 == 0;
        assert(r.ok("get ch_2.mute") == (chorus ? "false\n" : "true\n"));
        assert(r.ok("get " + fx + ".chorus.send") == (chorus ? "0.8\n" : "0.0\n") && r.ok("get " + fx + ".harmony.send") == (chorus ? "0.9\n" : "0.0\n"));
        assert(rmsOf(cap.sink, f + 12000, f + 24000) > 0.5 * voice); // the voice never drops out
    }
    if (r.svc.model().transport.swaps != swaps) std::printf("    %d engine swaps\n", r.svc.model().transport.swaps - swaps);
    assert(r.svc.model().transport.swaps == swaps);                // values only: nothing rebuilt under the hands
    r.ok("transport stop");
    pass("the show: a piano on a fixed port and a voice through Aether live together while the song plays, another track armed; one control raises chorus and harmony and unmutes the drums, again takes them back — no engine rebuilt, the voice never dropping");
}

// --only <part of a name>: those tests; --shard <i>/<n>: every n-th from the i-th (1…n) — parts that run side by side, each
// with a SOLARIS_TEST_DIR of its own. Neither: every test.
int main(int argc, char **argv)
{
    std::string only;
    int shard = 1, shards = 1, at = 0;
    for (int i = 1; i + 1 < argc; i += 2)
    {
        if (std::string(argv[i]) == "--only") only = argv[i + 1];
        else if (std::string(argv[i]) != "--shard" || std::sscanf(argv[i + 1], "%d/%d", &shard, &shards) != 2 || shards < 1) { std::fprintf(stderr, "--only <name> or --shard <i>/<n>\n"); return 2; }
    }
    auto run = [&](const char *name, void (*test)()) {
        if (std::string(name).find(only) != std::string::npos && at++ % shards == shard - 1) test();
    };
    gMainThread = std::this_thread::get_id();
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    run("test_grammar_table_parses_and_rejects", test_grammar_table_parses_and_rejects);
    run("test_event_and_model_tables", test_event_and_model_tables);
    run("test_the_users_agent_is_a_conversation_the_service_keeps", test_the_users_agent_is_a_conversation_the_service_keeps);
    run("test_a_new_song_has_its_mixers_and_round_trips", test_a_new_song_has_its_mixers_and_round_trips);
    run("test_every_sample_file_gets_its_own_strip", test_every_sample_file_gets_its_own_strip);
    run("test_an_instrument_drop_is_one_command_and_a_refusal_says_nothing_changed", test_an_instrument_drop_is_one_command_and_a_refusal_says_nothing_changed);
    run("test_a_relative_src_is_found_in_the_songs_folder", test_a_relative_src_is_found_in_the_songs_folder);
    run("test_note_move_and_quantize_edit_the_pattern", test_note_move_and_quantize_edit_the_pattern);
    run("test_strip_relink_moves_every_clip_in_one_edit", test_strip_relink_moves_every_clip_in_one_edit);
    run("test_undo_and_redo_every_edit", test_undo_and_redo_every_edit);
    run("test_history_is_a_tree", test_history_is_a_tree);
    run("test_formulas_bind_numbers_and_refuse_what_cannot_be_read", test_formulas_bind_numbers_and_refuse_what_cannot_be_read);
    run("test_a_formula_reads_a_strips_level", test_a_formula_reads_a_strips_level);
    run("test_an_automated_gain_renders_its_curve", test_an_automated_gain_renders_its_curve);
    run("test_a_bezier_gain_renders_what_eval_says_and_the_formula_says", test_a_bezier_gain_renders_what_eval_says_and_the_formula_says);
    run("test_automation_clips_place_and_repeat_an_automation", test_automation_clips_place_and_repeat_an_automation);
    run("test_a_song_from_before_automation_clips_plays_as_it_did", test_a_song_from_before_automation_clips_plays_as_it_did);
    run("test_a_sidechain_key_goes_forward_to_a_strip", test_a_sidechain_key_goes_forward_to_a_strip);
    run("test_routing_only_goes_forward_and_refusals_change_nothing", test_routing_only_goes_forward_and_refusals_change_nothing);
    run("test_set_and_get_through_the_registry", test_set_and_get_through_the_registry);
    run("test_patterns_are_shared_by_their_clips", test_patterns_are_shared_by_their_clips);
    run("test_solo_mute_matrix_and_audit", test_solo_mute_matrix_and_audit);
    run("test_render_writes_the_mix_deterministically", test_render_writes_the_mix_deterministically);
    run("test_the_dump_and_the_document", test_the_dump_and_the_document);
    run("test_the_machine_settings_folders_devices_and_recents", test_the_machine_settings_folders_devices_and_recents);
    run("test_autosave_and_recovery", test_autosave_and_recovery);
    run("test_keys_are_settings", test_keys_are_settings);
    run("test_live_playback_is_the_offline_render", test_live_playback_is_the_offline_render);
    run("test_a_clip_is_trimmed_from_its_start", test_a_clip_is_trimmed_from_its_start);
    run("test_a_drum_is_asked_for_by_name", test_a_drum_is_asked_for_by_name);
    run("test_an_instrument_is_duplicated", test_an_instrument_is_duplicated);
    run("test_a_note_edit_while_playing_keeps_what_sounds", test_a_note_edit_while_playing_keeps_what_sounds);
    run("test_the_metronome_clicks_live_and_never_in_a_render", test_the_metronome_clicks_live_and_never_in_a_render);
    run("test_audition_plays_a_sample_outside_the_song", test_audition_plays_a_sample_outside_the_song);
    run("test_a_note_preview_is_the_strip_heard_outside_the_song", test_a_note_preview_is_the_strip_heard_outside_the_song);
    run("test_notes_move_and_delete_a_selection_as_one_edit", test_notes_move_and_delete_a_selection_as_one_edit);
    run("test_a_pattern_grows_to_hold_its_notes", test_a_pattern_grows_to_hold_its_notes);
    run("test_edits_while_playing_are_heard", test_edits_while_playing_are_heard);
    run("test_meters_measure_what_plays", test_meters_measure_what_plays);
    run("test_the_driver_and_its_fallback", test_the_driver_and_its_fallback);
    run("test_a_usb_interface_is_played_directly", test_a_usb_interface_is_played_directly);
    run("test_a_keyboard_plays_the_armed_strip", test_a_keyboard_plays_the_armed_strip);
    run("test_record_the_keyboard_into_a_clip", test_record_the_keyboard_into_a_clip);
    run("test_expression_lanes_play_the_wheels", test_expression_lanes_play_the_wheels);
    run("test_expression_lanes_go_through_midi_files", test_expression_lanes_go_through_midi_files);
    run("test_notes_and_lane_points_moved_by_the_wheel", test_notes_and_lane_points_moved_by_the_wheel);
    run("test_the_keyboards_wheels_play_and_record", test_the_keyboards_wheels_play_and_record);
    run("test_markers_name_places_and_sections", test_markers_name_places_and_sections);
    run("test_time_insert_and_delete_move_the_whole_song", test_time_insert_and_delete_move_the_whole_song);
    run("test_lane_groups_gather_fold_and_move_together", test_lane_groups_gather_fold_and_move_together);
    run("test_record_audio_lands_where_it_was_played", test_record_audio_lands_where_it_was_played);
    run("test_an_armed_audio_line_is_monitored_as_set", test_an_armed_audio_line_is_monitored_as_set);
    run("test_an_input_line_an_output_and_one_key_to_record", test_an_input_line_an_output_and_one_key_to_record);
    run("test_a_looped_recording_makes_takes_and_a_comp_chooses", test_a_looped_recording_makes_takes_and_a_comp_chooses);
    run("test_scale_lock_places_and_moves_notes_on_the_scale", test_scale_lock_places_and_moves_notes_on_the_scale);
    run("test_a_clip_is_split_and_plays_the_same", test_a_clip_is_split_and_plays_the_same);
    run("test_overlapping_clips_on_a_lane_crossfade", test_overlapping_clips_on_a_lane_crossfade);
    run("test_consolidate_renders_clips_into_one", test_consolidate_renders_clips_into_one);
    run("test_separate_splits_a_clip_in_two", test_separate_splits_a_clip_in_two);
    run("test_to_midi_transcribes_a_melody", test_to_midi_transcribes_a_melody);
    run("test_chords_detect_and_clear", test_chords_detect_and_clear);
    run("test_slice_cuts_a_clip", test_slice_cuts_a_clip);
    run("test_a_warped_clip_follows_the_tempo", test_a_warped_clip_follows_the_tempo);
    run("test_a_tempo_map_moves_time", test_a_tempo_map_moves_time);
    run("test_the_metronome_follows_the_tempo_map", test_the_metronome_follows_the_tempo_map);
    run("test_presets_are_saved_loaded_and_dropped", test_presets_are_saved_loaded_and_dropped);
    run("test_the_shipped_presets_load", test_the_shipped_presets_load);
    run("test_templates_start_songs", test_templates_start_songs);
    run("test_the_sample_library_tags_and_finds", test_the_sample_library_tags_and_finds);
    run("test_plugins_are_scanned_and_listed", test_plugins_are_scanned_and_listed);
    run("test_plugin_folders_are_the_users_to_edit", test_plugin_folders_are_the_users_to_edit);
    run("test_a_plugin_plays_in_a_song", test_a_plugin_plays_in_a_song);
    run("test_a_plugins_own_editor", test_a_plugins_own_editor);
    run("test_midi_learn_and_the_transport_keys", test_midi_learn_and_the_transport_keys);
    run("test_the_surface_codecs", test_the_surface_codecs);
    run("test_a_control_surface", test_a_control_surface);
    run("test_the_cpu_meter", test_the_cpu_meter);
    run("test_the_engine_on_several_threads", test_the_engine_on_several_threads);
    run("test_freeze_and_bounce", test_freeze_and_bounce);
    run("test_drum_factory_takes_a_drawn_sound_in_one_line", test_drum_factory_takes_a_drawn_sound_in_one_line);
    run("test_every_instrument_drops_as_one_line_and_sounds", test_every_instrument_drops_as_one_line_and_sounds);
    run("test_a_vca_moves_its_members", test_a_vca_moves_its_members);
    run("test_a_vca_moves_its_members_live", test_a_vca_moves_its_members_live);
    run("test_per_strip_tools", test_per_strip_tools);
    run("test_per_strip_tools_live", test_per_strip_tools_live);
    run("test_versions_of_a_song", test_versions_of_a_song);
    run("test_collect_and_relink", test_collect_and_relink);
    run("test_the_session_grid", test_the_session_grid);
    run("test_launching_is_heard", test_launching_is_heard);
    run("test_launches_are_recorded_into_the_arrangement", test_launches_are_recorded_into_the_arrangement);
    run("test_a_video_lane", test_a_video_lane);
    run("test_a_song_shared_through_a_folder", test_a_song_shared_through_a_folder);
    run("test_the_ui_scale_and_contrast_are_settings", test_the_ui_scale_and_contrast_are_settings);
    run("test_the_language_is_a_setting", test_the_language_is_a_setting);
    run("test_a_follower_alone", test_a_follower_alone);
    run("test_a_port_on_another_device_follows_the_clock", test_a_port_on_another_device_follows_the_clock);
    run("test_an_input_on_the_clocks_device_drops_its_backlog", test_an_input_on_the_clocks_device_drops_its_backlog);
    run("test_an_input_held_alone", test_an_input_held_alone);
    run("test_an_input_on_another_device_follows_the_clock", test_an_input_on_another_device_follows_the_clock);
    run("test_note_chance_is_rolled_per_pass_and_the_render_stays_pure", test_note_chance_is_rolled_per_pass_and_the_render_stays_pure);
    run("test_the_note_tools_humanise_groove_legato_arpeggiate", test_the_note_tools_humanise_groove_legato_arpeggiate);
    run("test_held_peak_holds_then_falls", test_held_peak_holds_then_falls);
    run("test_render_measure", test_render_measure);
    run("test_loop_and_seek", test_loop_and_seek);
    run("test_stop_returns_to_the_cue_or_stays", test_stop_returns_to_the_cue_or_stays);
    run("test_a_clip_plays_looped_and_gives_the_songs_loop_back", test_a_clip_plays_looped_and_gives_the_songs_loop_back);
    run("test_a_bound_value_is_published_live", test_a_bound_value_is_published_live);
    run("test_a_refusal_is_an_event_and_lands_in_lastError", test_a_refusal_is_an_event_and_lands_in_lastError);
    run("test_the_notation_tables", test_the_notation_tables);
    run("test_comment_lines_print_nothing", test_comment_lines_print_nothing);
    run("test_everything_made_is_said", test_everything_made_is_said);
    run("test_notes_in_bulk_and_by_name", test_notes_in_bulk_and_by_name);
    run("test_steps_and_pattern_edits", test_steps_and_pattern_edits);
    run("test_a_clip_joins_its_strips_lane", test_a_clip_joins_its_strips_lane);
    run("test_reading_a_song_back", test_reading_a_song_back);
    run("test_an_instruments_groups_are_titled", test_an_instruments_groups_are_titled);
    run("test_a_clip_copied_onto_another_lane", test_a_clip_copied_onto_another_lane);
    run("test_a_selection_of_clips_is_copied_and_deleted_in_one_edit", test_a_selection_of_clips_is_copied_and_deleted_in_one_edit);
    run("test_midi_files", test_midi_files);
    run("test_instrument_tracks", test_instrument_tracks);
    run("test_an_output_that_takes_no_sound_is_said", test_an_output_that_takes_no_sound_is_said);
    run("test_an_instrument_line_has_its_track", test_an_instrument_line_has_its_track);
    run("test_a_song_from_before_tracks_adopts_them", test_a_song_from_before_tracks_adopts_them);
    run("test_latency_is_compensated_and_a_render_starts_on_the_beat", test_latency_is_compensated_and_a_render_starts_on_the_beat);
    run("test_delivery_formats", test_delivery_formats);
    run("test_a_parameter_takes_the_players_name", test_a_parameter_takes_the_players_name);
    run("test_a_sound_becomes_a_devices_wavetable_kept_in_the_song", test_a_sound_becomes_a_devices_wavetable_kept_in_the_song);
    run("test_forward_is_processing_order_and_moves_renumber", test_forward_is_processing_order_and_moves_renumber);
    run("test_lanes_are_reordered", test_lanes_are_reordered);
    run("test_the_midi_router", test_the_midi_router);
    run("test_named_midi_ports", test_named_midi_ports);
    run("test_an_instrument_fixed_to_a_port", test_an_instrument_fixed_to_a_port);
    run("test_macros", test_macros);
    run("test_macro_knobs", test_macro_knobs);
    run("test_a_knob_turned_live", test_a_knob_turned_live);
    run("test_live_pins", test_live_pins);
    run("test_stopped_lines_are_metered", test_stopped_lines_are_metered);
    run("test_the_show", test_the_show);
    std::printf("\n%d passed, 0 failed\n", passed);
    return 0;
}
