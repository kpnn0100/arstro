#include "ClockService.h"
#include "clock/Clock.h"
#include "svc/Paths.h"
#include <condition_variable>
#include <mutex>

namespace arstro
{
namespace clock
{
    using namespace arstro::svc;

    static constexpr int kPriority = 75;               // the accepted thread table
    static constexpr int64_t kBeatNs = 100000000;      // heartbeat

    /** "7/8". The lower number is a note value. */
    static bool parseSignature(const std::string &s, int &num, int &den)
    {
        const size_t slash = s.find('/');
        if (slash == 0 || slash == std::string::npos || slash > 2 || s.size() - slash - 1 > 2 || slash + 1 == s.size()) return false;
        for (size_t i = 0; i < s.size(); ++i)
            if (i != slash && (s[i] < '0' || s[i] > '9')) return false;
        num = std::atoi(s.c_str());
        den = std::atoi(s.c_str() + slash + 1);
        return s[0] != '0' && num >= 1 && num <= 32 && (den == 1 || den == 2 || den == 4 || den == 8 || den == 16) &&
               s.substr(slash + 1) == std::to_string(den);
    }

    static double tenth(double v) { return std::round(v * 10) / 10; }

    ClockService::ClockService(Service &s, const Options &o) : svc(s), mOnce(o.once)
    {
        s.setting(svc::number("bpm").unit("bpm").range(kMinBpm, kMaxBpm).def(120).help("Quarter notes per minute. With source=midi it follows the incoming clock, in steps of 0.1."));
        s.setting(svc::text("signature").def("4/4").help("Beats in a bar (1 to 32) / the note that is one beat (1, 2, 4, 8 or 16)."));
        s.setting(choice("source", {"internal", "midi"}).def("internal").help("Who leads: this service, or the MIDI clock that synos-control hands over."));

        const auto position = [this] { const Timeline &t = timeline(); return t.positionOf(t.beatAt(now())); };
        s.field(boolean("available").help("The shared page is there for other programs to read."), [this] { return mPage.isOpen(); });
        s.field(svc::text("reason").optional().help("Why not."), [this] { return mReason; });
        s.field(boolean("playing"), [this] { return timeline().playing; });
        s.field(integer("bar").transient().help("From 1."), [position] { return position().bar; });
        s.field(integer("beat").transient().help("From 1, in the unit of the signature's lower number."), [position] { return position().beat; });
        s.field(svc::number("beats_total").unit("quarter notes").transient().help("Since the beginning."), [this] { return timeline().beatAt(now()); });
        s.field(svc::text("page").optional().help("The file other programs map (arstro::clock)."), [this] { return mPage.isOpen() ? pagePath() : ""; });
        s.field(boolean("rt_granted").help("The timing thread has real-time scheduling."), [this] { return mRt.granted; });
        s.field(svc::text("rt_reason").optional().help("Why not. Everything works, but a wake-up may be later."), [this] { return mRt.reason; });
        s.field(svc::number("wake_late_us").unit("us").transient().help("The latest wake-up of the timing thread in the last 10 s."), [this] { return (double)(mLate.load() / 100) / 10; });
        s.field(boolean("midi_locked").help("source=midi and the incoming clock is steady enough to follow."), [this] { return mLocked; });
        s.field(svc::number("midi_bpm").unit("bpm").transient().help("The incoming tempo, smoothed; 0 with none."), [this] { return std::round(mMidi.bpm() * 1000) / 1000; });
        s.field(svc::number("midi_jitter_ms").unit("ms").transient().help("How far the incoming ticks lie from an even spacing (RMS), over at most 96 ticks."), [this] { return std::round(mMidi.jitterRmsMs() * 1000) / 1000; });
        s.field(svc::number("midi_jitter_peak_ms").unit("ms").transient().help("The same, the worst tick."), [this] { return std::round(mMidi.jitterPeakMs() * 1000) / 1000; });

        s.event("transport.changed", {boolean("playing"), integer("bar"), integer("beat"), choice("why", {"play", "stop", "locate", "nudge", "midi", "restart"})},
                "It started, stopped or moved.");
        s.event("tempo.changed", {svc::number("bpm").unit("bpm"), choice("source", {"internal", "midi"})}, "The tempo is another one.");
        s.event("midi.locked", {svc::number("bpm").unit("bpm"), svc::number("jitter_ms").unit("ms")}, "The incoming clock is being followed.");
        s.event("midi.lost", {svc::number("bpm").unit("bpm").help("The tempo that goes on.")}, "No incoming clock for half a second.");

        s.command("play", {}, "Start from the current position. Nothing when it plays already.", [this](const Args &, Reply &) {
            if (timeline().playing) return;
            mTransport.play(now());
            mPending = true;
            tell("play");
        });
        s.command("stop", {}, "Stop and stay at this position.", [this](const Args &, Reply &) {
            mArmed = false;
            if (!timeline().playing) return;
            mTransport.stop(now());
            tell("stop");
        });
        s.command("locate", {svc::text("position").help("<bar> or <bar>.<beat>, both from 1.")}, "Go to a bar and beat, playing or not.",
                  [this](const Args &a, Reply &r) { locate(a.text("position"), r); });
        s.command("tap", {integer("at").key().optional().unit("ns").help("When the finger landed, on CLOCK_MONOTONIC. Left out: now.")},
                  "Tap the tempo. It is set from the second tap on; a pause of 3.2 s starts again.", [this](const Args &a, Reply &r) { tap(a, r); });
        s.command("nudge", {svc::number("ms").unit("ms").range(-500, 500).help("Above zero: ahead.")}, "Move the position a little while it plays, to meet something that is not on this clock.",
                  [this](const Args &a, Reply &r) {
                      if (!timeline().playing) { r.fail("nothing is playing; use locate"); return; }
                      const double beats = a.number("ms") * 1e6 * timeline().bpm / 6e10;
                      if (!mTransport.nudge(now(), a.number("ms"))) { r.fail("ms: that is before the beginning"); return; }
                      mRefBeat += beats;  // following MIDI, it stays this far from the sender
                      tell("nudge");
                  });

        s.command("midi tick", {integer("at").unit("ns").help("When it arrived, on CLOCK_MONOTONIC.")}, "One MIDI clock message (24 for each quarter note). synos-control sends these.",
                  [this](const Args &a, Reply &r) { midiTick(a.integer("at"), r); });
        s.command("midi start", {}, "MIDI start: the next tick is the first beat.", [this](const Args &, Reply &r) {
            if (!midiLeads(r)) return;
            mTransport.stop(now());
            mTransport.locate(now(), 1, 1);
            mArmed = mPending = true;
            tell("midi");
        });
        s.command("midi continue", {}, "MIDI continue: the next tick goes on from this position.", [this](const Args &, Reply &r) {
            if (midiLeads(r) && !timeline().playing) mArmed = mPending = true;
        });
        s.command("midi stop", {}, "MIDI stop.", [this](const Args &, Reply &r) {
            if (!midiLeads(r)) return;
            mArmed = false;
            if (!timeline().playing) return;
            const int64_t t = now();
            mTransport.stop(t);
            // Where the sender stands: continue goes on with the tick after the last one.
            if (!mPending) mTransport.moveTo(t, mRefBeat + (double)(mMidi.count() + 1 - mRefIndex) / 24);
            tell("midi");
        });
        s.command("midi position", {integer("sixteenths").range(0, 16383)}, "MIDI song position, in sixteenth notes from the beginning.", [this](const Args &a, Reply &r) {
            if (!midiLeads(r)) return;
            mTransport.locate(now(), 1, 1);
            mTransport.moveTo(now(), (double)a.integer("sixteenths") / 4);
            mPending = true;
            tell("midi");
        });

        s.onSet([this](const Args &c, std::string &error) { return onSet(c, error); });
        s.onStart([this](std::string &) { return start(); });
        s.onStop([this] { stop(); });
    }
    ClockService::~ClockService()
    {
        mStop = true;
        if (mThread.joinable()) mThread.join();
    }

    // ── start and stop ───────────────────────────────────────────────────────────────────────
    bool ClockService::start()
    {
        const int64_t t = now();
        int num = 4, den = 4;
        if (!parseSignature(svc.text("signature"), num, den))  // the settings file was changed by hand
        {
            svc.fault("signature: '" + svc.text("signature") + "' in the settings is not a time signature; using 4/4");
            ownSet({{"signature", "4/4"}});
            num = den = 4;
        }
        mTransport.setSignature(t, num, den);
        mTransport.setTempo(t, svc.number("bpm"));
        mTransport.setMidi(t, svc.text("source") == "midi");

        mRt.reason = "without a page there is no timing thread";
        if (mOnce) { mReason = "a --once run makes no page"; return true; }
        if (!mPage.open(pagePath(), mReason)) { svc.fault(mReason); return true; }

        Timeline left;
        const bool tookOver = mPage.leftBehind(t, left);
        if (tookOver)
        {
            // The last service died a moment ago and the readers are still counting (R-CLOCK-13).
            left.midi = svc.text("source") == "midi";
            mTransport.adopt(left);
            mTransport.setMidi(t, left.midi);
            ownSet({{"bpm", left.bpm}, {"signature", std::to_string(left.numerator) + "/" + std::to_string(left.denominator)}});
        }
        mPage.heartbeat(t);
        mPage.publish(timeline());
        mPage.setRunning(true);
        if (tookOver) tell("restart");

        std::mutex m;
        std::condition_variable ready;
        bool asked = false;
        mThread = std::thread([&, this] {
            {
                const RtGrant g = requestFifo("synos-clock-t", kPriority);
                std::lock_guard<std::mutex> l(m);
                mRt = g;
                asked = true;
                ready.notify_one();
            }
            timing();
        });
        std::unique_lock<std::mutex> l(m);
        ready.wait(l, [&] { return asked; });
        svc.every(100, [this] { checkMidi(); });
        return true;
    }
    void ClockService::stop()
    {
        mStop = true;
        if (mThread.joinable()) mThread.join();
        mTransport.stop(now());
        mPage.publish(timeline());
        mPage.close();
    }
    void ClockService::crash()
    {
        mStop = true;
        if (mThread.joinable()) mThread.join();
        mPage.abandon();
    }

    void ClockService::timing()
    {
        int64_t worst[10] = {}, next = monotonicNs();
        for (int64_t n = 0; !mStop; ++n)
        {
            next += kBeatNs;
            const timespec t{(time_t)(next / 1000000000), (long)(next % 1000000000)};
            while (::clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, nullptr) == EINTR) {}
            const int64_t at = monotonicNs(), late = at - next;
            mPage.heartbeat(at);
            int64_t &slot = worst[n / 10 % 10];  // one for each second
            slot = n % 10 == 0 ? late : std::max(slot, late);
            int64_t most = 0;
            for (int64_t w : worst) most = std::max(most, w);
            mLate = most;
            if (late > kBeatNs) next = at;  // the machine slept: do not run after every missed one
        }
    }

    // ── changes ──────────────────────────────────────────────────────────────────────────────
    void ClockService::tell(const char *why)
    {
        mPage.publish(timeline());
        const Timeline &t = timeline();
        const Timeline::Position p = t.positionOf(t.beatAt(now()));
        svc.emit("transport.changed", {{"playing", t.playing}, {"bar", p.bar}, {"beat", p.beat}, {"why", why}});
    }

    void ClockService::ownSet(const Pairs &p)
    {
        mOwnSet = true;
        std::string error;
        if (!svc.set(p, error)) svc.fault(error);
        mOwnSet = false;
    }

    bool ClockService::onSet(const Args &c, std::string &error)
    {
        int num = 0, den = 0;
        if (c.has("signature") && !parseSignature(c.text("signature"), num, den))
        {
            error = "signature: '" + c.text("signature") + "' is not 1 to 32 / 1, 2, 4, 8 or 16";
            return false;
        }
        if (mOwnSet) return true;  // the timeline has it already
        const std::string source = c.has("source") ? c.text("source") : svc.text("source");
        if (c.has("bpm") && source == "midi")
        {
            error = "bpm: the tempo follows the incoming MIDI clock; set source=internal first";
            return false;
        }
        const int64_t t = now();
        if (c.has("source"))
        {
            mMidi.reset();
            mLocked = mArmed = false;
            mPending = true;
            mTransport.setMidi(t, source == "midi");
        }
        if (c.has("signature")) mTransport.setSignature(t, num, den);
        if (c.has("bpm") || (c.has("source") && source == "internal"))
        {
            const double bpm = c.has("bpm") ? c.number("bpm") : svc.number("bpm");
            mTransport.setTempo(t, bpm);
            if (c.has("bpm")) svc.emit("tempo.changed", {{"bpm", bpm}, {"source", source}});
        }
        mPage.publish(timeline());
        return true;
    }

    void ClockService::locate(const std::string &where, Reply &r)
    {
        const size_t dot = where.find('.');
        const auto number = [](const std::string &s, int64_t &v) {
            if (s.empty() || s.size() > 6 || s.find_first_not_of("0123456789") != std::string::npos) return false;
            v = std::atoll(s.c_str());
            return v >= 1;
        };
        int64_t bar = 1, beat = 1;
        if (!number(where.substr(0, dot), bar) || (dot != std::string::npos && !number(where.substr(dot + 1), beat)))
        {
            r.fail("position: '" + where + "' is not <bar> or <bar>.<beat>, both from 1");
            return;
        }
        if (beat > timeline().numerator)
        {
            r.fail("position: there is no beat " + std::to_string(beat) + " in a bar of " + svc.text("signature"));
            return;
        }
        mTransport.locate(now(), bar, (int)beat);
        mPending = true;
        tell("locate");
    }

    void ClockService::tap(const Args &a, Reply &r)
    {
        if (svc.text("source") == "midi") { r.fail("the tempo follows the incoming MIDI clock; set source=internal first"); return; }
        const int64_t t = now(), at = a.has("at") ? a.integer("at") : t;
        if (std::llabs(t - at) > 1000000000) { r.fail("at: more than a second away from now (it is CLOCK_MONOTONIC, in ns)"); return; }
        const double bpm = mTap.tap(at);
        if (bpm != 0 && (bpm < kMinBpm || bpm > kMaxBpm))
        {
            mTap.reset();
            r.fail("tapped " + Value(tenth(bpm)).text + " bpm, which is outside 20 to 300");
            return;
        }
        if (bpm != 0)
        {
            std::string error;
            if (!svc.set({{"bpm", tenth(bpm)}}, error)) { r.fail(error); return; }
        }
        r.record("", {{"taps", mTap.taps()}, {"bpm", svc.number("bpm")}});
    }

    // ── following MIDI ───────────────────────────────────────────────────────────────────────
    bool ClockService::midiLeads(Reply &r)
    {
        if (svc.text("source") == "midi") return true;
        r.fail("this clock leads (source=internal); set source=midi to follow");
        return false;
    }

    void ClockService::midiTick(int64_t at, Reply &r)
    {
        if (!midiLeads(r)) return;
        const int64_t t = now();
        if (std::llabs(t - at) > 1000000000) { r.fail("at: more than a second away from now (it is CLOCK_MONOTONIC, in ns)"); return; }
        checkMidi();  // after a silence this tick is the first of a new count
        if (!mMidi.tick(at)) { r.fail("at: not later than the tick before it"); return; }

        const Timeline before = timeline();
        if (mPending)
        {
            // Which position this tick is: where we stand, on the grid of ticks.
            mRefIndex = mMidi.count();
            mRefBeat = std::round((mArmed ? before.anchorBeat : before.beatAt(at)) * 24) / 24;
            mPending = false;
        }
        if (mArmed)
        {
            mArmed = false;
            mTransport.moveTo(at, mRefBeat);
            mTransport.play(at);
            tell("midi");
        }
        if (!mMidi.usable()) return;

        const double bpm = mMidi.bpm();
        if (mTransport.steer(t, mRefBeat + (mMidi.indexAt(t) - (double)mRefIndex) / 24, bpm)) tell("midi");
        else mPage.publish(timeline());

        if (!mMidi.locked()) return;
        if (!mLocked)
        {
            mLocked = true;
            svc.emit("midi.locked", {{"bpm", tenth(bpm)}, {"jitter_ms", std::round(mMidi.jitterRmsMs() * 1000) / 1000}});
        }
        // The setting is what people read, and it is kept in a file: leave out what is only noise.
        const double shown = svc.number("bpm"), to = std::min(std::max(tenth(bpm), kMinBpm), kMaxBpm);
        if (to != shown && std::fabs(bpm - shown) > 0.055 + 2 * mMidi.bpmError())
        {
            ownSet({{"bpm", to}});
            svc.emit("tempo.changed", {{"bpm", to}, {"source", "midi"}});
        }
    }

    void ClockService::checkMidi()
    {
        if (mMidi.empty() || now() - mMidi.lastNs() < MidiFollower::kLostNs) return;
        // The music goes on at the tempo it had, without the small correction of the last tick (R-CLOCK-10).
        const double bpm = mMidi.usable() ? mMidi.bpm() : timeline().bpm;
        mMidi.reset();
        mPending = true;
        mTransport.setTempo(now(), bpm);
        mPage.publish(timeline());
        if (mLocked) svc.emit("midi.lost", {{"bpm", tenth(bpm)}});
        mLocked = false;
    }
}
}
