// SolarisService — named MIDI ports (R-MIDI-4), instruments fixed to one (R-MIDI-5), every live line at once
// (R-MIDI-6) and macros (R-CTRL-3). The routing itself is `MidiRouter`'s, on the audio thread; here the table is built
// from the machine's ports, the song's strips and macros, and handed over whenever one of them changed.
//
// A macro's trigger arrives as the mapped controls do (R-CTRL-1): from the host's thread into `mCtlQ`, drained by
// `pump`, and becomes a `macro run` line that lands when no command is running.
#include "Format.h"
#include "Notation.h"
#include "SolarisService.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <sstream>

namespace arstro
{
namespace solaris
{
    using K = Command::Kind;

    namespace
    {
        std::string trimmed(const std::string &s)
        {
            const auto a = s.find_first_not_of(" \t\r\n");
            return a == std::string::npos ? std::string() : s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
        }

        /** A script's lines: split at `;` and line ends outside double quotes. */
        std::vector<std::string> linesOf(const std::string &script)
        {
            std::vector<std::string> out;
            std::string cur;
            bool quoted = false;
            for (size_t i = 0; i < script.size(); ++i)
            {
                const char ch = script[i];
                if (ch == '\\' && quoted && i + 1 < script.size()) { cur += ch; cur += script[++i]; continue; }
                if (ch == '"') quoted = !quoted;
                if (!quoted && (ch == ';' || ch == '\n'))
                {
                    if (const auto t = trimmed(cur); !t.empty()) out.push_back(t);
                    cur.clear();
                }
                else cur += ch;
            }
            if (const auto t = trimmed(cur); !t.empty()) out.push_back(t);
            return out;
        }

        std::string joined(const std::vector<std::string> &lines)
        {
            std::string s;
            for (const auto &l : lines) s += (s.empty() ? "" : "; ") + l;
            return s;
        }

        // R-CTRL-3: what a script may hold — what a show needs; nothing that writes, opens or runs a file (a song may
        // come from someone else, and a key press is no consent)
        bool allowed(K k)
        {
            switch (k)
            {
            case K::Set: case K::MidiTranspose: case K::MidiPanic: case K::TransportPlay: case K::TransportStop: case K::TransportSeek:
            case K::TransportLoop: case K::Launch: case K::LaunchStop: case K::LaunchBack: case K::StripArm: case K::MetersClear:
                return true;
            default:
                return false;
            }
        }

        bool portName(const std::string &n)
        {
            return !n.empty() && n.size() <= 24 && n != "none" && n != "any" &&
                   n.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == std::string::npos;
        }

        std::string signedText(int n) { return (n > 0 ? "+" : "") + std::to_string(n); }

        std::vector<std::string> commaList(const std::string &s)
        {
            std::vector<std::string> out;
            std::stringstream ss(s);
            std::string x;
            while (std::getline(ss, x, ','))
                if (const auto t = trimmed(x); !t.empty()) out.push_back(t);
            return out;
        }
    }

    MidiRoute *SolarisService::midiRoute(const std::string &name)
    {
        for (auto &m : mSettings.midiPorts)
            if (m.name == name) return &m;
        return nullptr;
    }

    const MidiRoute *SolarisService::midiRoute(const std::string &name) const { return const_cast<SolarisService *>(this)->midiRoute(name); }

    void SolarisService::keepMidiDevices(const std::vector<MidiPort> &ports)
    {
        const auto on = midiSources();
        mMidiPorts.clear();
        for (const auto &pt : ports) mMidiPorts.push_back(MidiPortModel{pt.id, pt.name, std::find(on.begin(), on.end(), pt.id) != on.end()});
        mModel.midiDevices = mMidiPorts;
    }

    std::vector<std::string> SolarisService::midiSources() const { return mMidiIn ? mMidiIn->listening() : std::vector<std::string>(); }

    bool SolarisService::pinned(const Strip &s) const { return s.kind == "instrument" && !s.midi.empty() && midiRoute(s.midi); }

    // ── the table ────────────────────────────────────────────────────────────────────────────────

    void SolarisService::publishMidi()
    {
        if (!mRouter) return;
        const bool playing = mPlayer && mPlayer->running();
        if (!playing && !mMonitor) return; // no one plays: the next player gets a table of its own
        const auto &strips = playing ? mLiveStrips : mMonitorStrips;
        const auto sources = midiSources();
        MidiTable t;
        std::vector<MidiFixed> fixed;
        const auto keyOf = [](const std::string &id) { return (int)(std::hash<std::string>()(id) & 0x7FFFFFFF); };
        for (size_t i = 0; i < strips.size(); ++i)
        {
            const Strip *s = mProject.strip(strips[i]);
            if (!s || s->kind != "instrument") continue;
            const bool armed = s->id == mArmed;
            if (armed) t.recordStrip = (int)i;
            if (pinned(*s)) fixed.push_back(MidiFixed{keyOf(s->id), (int)i, s->midi});
            else if (armed && s->midi.empty())
            {
                t.armed = (int)fixed.size();
                t.armedFree = true;
                fixed.push_back(MidiFixed{keyOf(s->id), (int)i, ""});
            }
        }
        compileMidi(mSettings.midiPorts, sources, fixed, t);
        const auto chosen = commaList(mSettings.midiInputs);
        for (size_t i = 0; i < sources.size() && i < (size_t)MidiTable::kSources; ++i)
        {
            t.keyboard[i] = mSettings.midiInputs == "all" || std::find(chosen.begin(), chosen.end(), sources[i]) != chosen.end();
            for (const auto &m : mProject.macros)
            {
                if (!m.on || m.through || m.number < 0 || m.number > 127 || m.kind.empty()) continue;
                if (sources[i].empty() || (!m.port.empty() && !midiFeeds(mSettings.midiPorts, m.port, sources[i]))) continue;
                (m.kind == "note" ? t.quietNotes : t.quietControls)[i].set((size_t)m.number);
            }
            for (const auto &k : mProject.knobs) // R-CTRL-4: a control that turns a knob is the knob's alone
                if (k.cc >= 0 && k.cc <= 127 && !sources[i].empty() && (k.port.empty() || midiFeeds(mSettings.midiPorts, k.port, sources[i]))) t.quietControls[i].set((size_t)k.cc);
        }
        const std::string sig = t.signature();
        if (sig == mTableSig) { mRouter->collect(); return; }
        mTableSig = sig;
        mRouter->publish(std::move(t));
    }

    // ── R-MIDI-6: every live line ───────────────────────────────────────────────────────────────

    std::vector<std::string> SolarisService::liveInputs(bool playing) const
    {
        // the audio lines whose input is open: the armed one (stopped, unless its monitoring is off), and every line
        // monitored `on` — while the song plays, or in a host that keeps its lines live (the window)
        std::vector<std::string> ids;
        for (const Strip &s : mProject.strips)
        {
            if (s.kind != "audio" || s.input.empty()) continue;
            if (s.id == mArmed ? (playing || s.monitor != "off") : (s.monitor == "on" && (playing || mHost.liveLines))) ids.push_back(s.id);
        }
        return ids;
    }

    bool SolarisService::inputHeard(const Strip &s, bool playing) const
    {
        if (s.id != mArmed) return s.monitor == "on";
        return monitorHears(s, playing, mRecordingAudio && s.id == mRecordStrip);
    }

    bool SolarisService::monitorWanted(std::string &sig) const
    {
        if (!mOpen || !mHost.audioOut) return false;
        const Strip *armed = mArmed.empty() ? nullptr : mProject.strip(mArmed);
        const auto inputs = mHost.audioIn ? liveInputs(false) : std::vector<std::string>();
        bool keys = armed && armed->kind == "instrument";
        if (mHost.liveLines)
            for (const Strip &s : mProject.strips) keys = keys || pinned(s);
        if (!(keys && mMidiQ) && inputs.empty()) return false;
        std::ostringstream o; // what a running monitor cannot be told: another one is started for it
        o << mSettings.driver << "|" << mSettings.output << "|" << mSettings.input << "|" << mSettings.bufferSize << "|" << mProject.header.sampleRate;
        for (const auto &p : mSettings.ports) o << "|" << p.first << "=" << p.second;
        for (const auto &id : inputs)
            if (const Strip *s = mProject.strip(id)) o << "|" << id << "<" << s->input;
        sig = o.str();
        return true;
    }

    std::string SolarisService::monitorShape() const
    {
        // the song as the monitor plays it, as text: what only the arrangement, the keyboard or the eye reads left out
        Project p = mProject;
        p.clips.clear();
        p.bindings.clear();
        p.patterns.clear();
        p.automations.clear();
        p.lanes.clear();
        p.groups.clear();
        p.markers.clear();
        p.chords.clear();
        p.tempos.clear();
        p.scenes.clear();
        p.slots.clear();
        p.macros.clear();
        p.knobs.clear(); // R-CTRL-4: what follows them is `knobShape`'s
        p.pins.clear();  // R-LIVE-5
        p.videos.clear();
        p.versions.clear();
        p.mainText.clear();
        p.raw.clear();
        for (auto &s : p.strips) { s.midi.clear(); s.monitor = "auto"; s.name.clear(); s.colour = -1; }
        return serializeProject(p);
    }

    void SolarisService::syncLive(const Command *edit)
    {
        const bool playing = mPlayer && mPlayer->running();
        bool pins = false;
        for (const Strip &s : mProject.strips) pins = pins || (mOpen && pinned(s));
        if (pins && (playing || mHost.liveLines) && !(mMidiIn && mMidiOpenFor == midiFor()) && mMidiTried != midiFor())
        {
            mMidiTried = midiFor(); // asked once for these ports
            std::string err;
            if (!ensureMidi(err)) emit(Event(Event::Kind::Info).with("text", "the instruments fixed to a MIDI port cannot hear it: " + err));
        }
        if (playing)
        {
            for (size_t i = 0; i < mPlayerInputs.size(); ++i)
                if (const Strip *s = mProject.strip(mPlayerInputs[i]))
                {
                    const auto at = std::find(mLiveStrips.begin(), mLiveStrips.end(), s->id);
                    mPlayer->setHeard((int)i, at == mLiveStrips.end() ? -1 : (int)(at - mLiveStrips.begin()), inputHeard(*s, true));
                }
                else mPlayer->setHeard((int)i, -1, false);
            publishMidi();
            return;
        }
        std::string sig;
        if (!monitorWanted(sig)) { if (mMonitor || !mMonitorFor.empty()) stopMonitor(); return; }
        if (sig != mMonitorFor) { startMonitor(); return; }
        if (!mMonitor) return; // it would not start for this: asked again when something it depends on changes
        if (edit)
        {
            std::vector<Player::Live> msgs;
            bool rebuild = edit->kind != K::Set || liveMessages(*edit, mMonitorStrips, mMonitorDevices, mMonitorLatency, mMonitorBinds, msgs);
            if (!rebuild)
                for (const auto &m : msgs) rebuild = !mMonitor->send(m) || rebuild;
            if (knobShape() != mMonitorKnobs) { startMonitor(); return; } // R-CTRL-4: a number linked, or let go
            const std::string shape = monitorShape();
            if (rebuild && shape != mMonitorShape) { startMonitor(); return; }
            mMonitorShape = shape;
        }
        publishMidi();
    }

    // ── named ports ─────────────────────────────────────────────────────────────────────────────

    bool SolarisService::midiPortCommand(const Command &c, std::string &err)
    {
        auto &ports = mSettings.midiPorts;
        const std::string name = c.arg(0);
        auto known = [&]() -> MidiRoute * {
            if (MidiRoute *r = midiRoute(name)) return r;
            std::string all;
            for (const auto &m : ports) all += (all.empty() ? "" : ", ") + m.name;
            err = "no MIDI port named `" + name + "` (" + (all.empty() ? std::string("none is defined — `midi add <name> --from <device>`") : "there are: " + all) + ")";
            return nullptr;
        };
        if (c.kind == K::MidiPorts)
        {
            for (const auto &m : ports)
            {
                std::string from;
                for (const auto &f : m.from) from += (from.empty() ? "" : ", ") + f;
                mOutput += m.name + "\t" + (from.empty() ? "nothing" : from) + "\tkeys " + pitchName(m.low) + "…" + pitchName(m.high) + "\ttranspose " + signedText(m.transpose) +
                           (m.shift ? " (live " + signedText(m.shift) + ")" : "") + (m.channel ? "\tchannel " + std::to_string(m.channel) : "") + (m.on ? "" : "\toff") + "\n";
            }
            if (ports.empty()) mOutput = "no named MIDI ports\n";
            return true;
        }
        if (c.kind == K::MidiPanic)
        {
            if (mRouter) mRouter->panic();
            return true;
        }
        if (c.kind == K::MidiLearn)
        {
            mMidiLearnt.clear();
            if (c.has("cancel")) { mMidiLearning.clear(); refreshModel(); mOutput = "not waiting\n"; return true; }
            if (name.empty()) { err = "midi learn <name> — or --cancel"; return false; }
            if (!known() || !ensureMidi(err)) return false;
            mMidiLearning = name;
            refreshModel();
            mOutput = "press the lowest and the highest key of " + name + "\n";
            return true;
        }
        if (c.kind == K::MidiTranspose)
        {
            MidiRoute *r = known();
            if (!r) return false;
            const std::string v = c.arg(1);
            double x = 0;
            const bool step = !v.empty() && (v[0] == '+' || v[0] == '-');
            if (!parseNumber(v[0] == '+' ? v.substr(1) : v, x) || x != std::floor(x) || std::abs(x) > 60) { err = "a transpose is whole semitones: +1 and -1 step, 0 sets — got `" + v + "`"; return false; }
            const int to = step ? r->shift + (int)x : (int)x;
            if (to < -60 || to > 60) { err = name + " is already shifted " + signedText(r->shift) + " — at most 60 semitones either way"; return false; }
            r->shift = to;
            publishMidi();
            refreshModel();
            emit(Event(Event::Kind::MidiShifted).with("port", name).with("shift", to));
            mOutput = name + " " + signedText(to) + "\n";
            return true;
        }

        // add, set, remove: the machine's settings
        const Settings keep = mSettings;
        const auto refuse = [&]() { mSettings = keep; return false; };
        std::string now = name;
        if (c.kind == K::MidiRemove)
        {
            if (!known()) return false;
            ports.erase(std::remove_if(ports.begin(), ports.end(), [&](const MidiRoute &m) { return m.name == name; }), ports.end());
            for (auto &m : ports) m.from.erase(std::remove(m.from.begin(), m.from.end(), name), m.from.end());
            if (mMidiLearning == name) mMidiLearning.clear();
        }
        else
        {
            if (c.kind == K::MidiAdd)
            {
                if (!portName(name)) { err = "a MIDI port's name is letters, digits, _ and - (at most 24): `" + name + "`"; return false; }
                if (midiRoute(name)) { err = "there is a MIDI port `" + name + "` already — `midi set " + name + " …`"; return false; }
                for (const auto &d : midiSources())
                    if (d == name) { err = "`" + name + "` is a device — call the port something else"; return false; }
                ports.push_back(MidiRoute());
                ports.back().name = name;
            }
            else if (!known()) return false;
            MidiRoute *r = midiRoute(name);
            auto pitch = [&](const char *flag, int &to) {
                if (!c.has(flag)) return true;
                double x = 0;
                if (parseNumber(c.flag(flag), x))
                {
                    if (x < 0 || x > 127 || x != std::floor(x)) { err = std::string("--") + flag + " is a key, 0 … 127 or a name (C2)"; return false; }
                    to = (int)x;
                    return true;
                }
                return parsePitchName(c.flag(flag), to, err);
            };
            double x = 0;
            if (c.has("transpose"))
            {
                std::string v = c.flag("transpose");
                if (!v.empty() && v[0] == '+') v.erase(0, 1);
                if (!parseNumber(v, x) || x != std::floor(x) || std::abs(x) > 60) { err = "--transpose is whole semitones, -60 … 60"; return refuse(); }
                r->transpose = (int)x;
            }
            if (!pitch("low", r->low) || !pitch("high", r->high)) return refuse();
            if (r->low > r->high) { err = "the lowest key " + pitchName(r->low) + " is above the highest " + pitchName(r->high); return refuse(); }
            if (c.has("channel"))
            {
                if (c.flag("channel") == "any") r->channel = 0;
                else if (!parseNumber(c.flag("channel"), x) || x < 1 || x > 16 || x != std::floor(x)) { err = "--channel is 1 … 16, or any"; return refuse(); }
                else r->channel = (int)x;
            }
            if (c.has("on"))
            {
                if (c.flag("on") != "on" && c.flag("on") != "off") { err = "--on is on or off"; return refuse(); }
                r->on = c.flag("on") == "on";
            }
            if (c.has("from"))
            {
                // the whole value is one source when a device or a port is called so (a device's name may hold a comma)
                const std::string v = trimmed(c.flag("from"));
                bool whole = midiRoute(v) != nullptr;
                for (const auto &d : midiSources()) whole = whole || d == v;
                for (const auto &d : mMidiPorts) whole = whole || d.id == v;
                r->from = v == "none" ? std::vector<std::string>() : whole ? std::vector<std::string>{v} : commaList(v);
                if (r->from.empty() && v != "none") { err = "--from names devices (`midi devices`) or MIDI ports, or none"; return refuse(); }
                if (const std::string round = midiCircle(ports, name); !round.empty()) { err = "that would feed " + name + " from itself: " + round; return refuse(); }
            }
            if (c.has("name") && c.flag("name") != name)
            {
                now = c.flag("name");
                if (!portName(now)) { err = "a MIDI port's name is letters, digits, _ and - (at most 24): `" + now + "`"; return refuse(); }
                if (midiRoute(now)) { err = "there is a MIDI port `" + now + "` already"; return refuse(); }
                r->name = now;
                for (auto &m : ports) std::replace(m.from.begin(), m.from.end(), name, now);
            }
        }
        if (!saveSettings(err)) return refuse();
        if (mMidiIn && mMidiOpenFor != midiFor()) // a device it now needs
        {
            std::string why;
            if (!ensureMidi(why)) emit(Event(Event::Kind::Info).with("text", "MIDI: " + why));
        }
        syncLive();
        refreshModel();
        emit(Event(Event::Kind::SettingsChanged).with("what", "midi." + now));
        mOutput = c.kind == K::MidiRemove ? std::string() : now + "\n";
        return true;
    }

    // ── macros ──────────────────────────────────────────────────────────────────────────────────

    std::string SolarisService::scriptProblem(const std::string &script) const
    {
        for (const auto &l : linesOf(script))
        {
            std::string err;
            const Command c = parseCommand(l, err);
            if (!err.empty()) return "`" + l + "`: " + err;
            if (!allowed(c.kind)) return "`" + l + "`: a macro may only set, midi transpose, midi panic, transport play|stop|seek|loop, launch, strip arm and meters clear";
            for (const auto &f : c.fields)
            {
                std::string was;
                if (!getAddress(f.first, was, err)) return "`" + l + "`: " + err;
            }
            if (c.kind == K::MidiTranspose && !midiRoute(c.arg(0))) return "`" + l + "`: this machine has no MIDI port named " + c.arg(0);
        }
        return std::string();
    }

    std::string SolarisService::triggerText(const Macro &m) const
    {
        if (m.kind.empty()) return std::string();
        return (m.port.empty() ? std::string("any") : m.port) + " · " + (m.kind == "note" ? pitchName(m.number) : "CC " + std::to_string(m.number));
    }

    bool SolarisService::macroCommand(const Command &c, std::string &err)
    {
        Project &p = mProject;
        if (c.has("cancel") && (c.kind == K::MacroLearn || c.kind == K::MacroRecord))
        {
            (c.kind == K::MacroLearn ? mMacroLearning : mMacroRecording).clear();
            if (c.kind == K::MacroRecord) mMoves.clear();
            refreshModel();
            mOutput = c.kind == K::MacroLearn ? "not waiting\n" : "nothing kept\n";
            return true;
        }
        if (!requireOpen(err)) return false;
        if (c.kind == K::MacroList)
        {
            for (const auto &m : p.macros)
                mOutput += m.id + "\t" + m.name + "\t" + (m.kind.empty() ? "no trigger" : triggerText(m)) + "\t" + m.script + (m.again.empty() ? "" : "\tagain: " + m.again) + (m.on ? "" : "\toff") + "\n";
            if (p.macros.empty()) mOutput = "no macros\n";
            return true;
        }
        if (c.kind == K::MacroRecord && c.has("stop"))
        {
            if (mMacroRecording.empty()) { err = "no macro is being recorded"; return false; }
            const Macro *m = p.macro(mMacroRecording);
            const std::string id = mMacroRecording;
            const auto moves = mMoves;
            mMacroRecording.clear();
            mMoves.clear();
            refreshModel();
            if (!m) { err = "the macro is gone"; return false; }
            if (moves.empty()) { mOutput = "nothing was set\n"; return true; }
            // its lines with the moves in them: a value set before is replaced, the rest follow in one `set`
            auto with = [&](const std::string &script, bool before) {
                std::vector<std::string> lines;
                Command set;
                set.kind = K::Set;
                for (const auto &l : linesOf(script))
                {
                    std::string e;
                    const Command k = parseCommand(l, e);
                    if (!e.empty() || k.kind != K::Set) { lines.push_back(l); continue; }
                    for (const auto &f : k.fields) set.fields.push_back(f);
                }
                for (const auto &mv : moves)
                {
                    bool there = false;
                    for (auto &f : set.fields)
                        if (f.first == mv.address) { there = true; if (!before) f.second = mv.now; }
                    if (!there) set.fields.emplace_back(mv.address, before ? mv.was : mv.now);
                }
                lines.push_back(formatCommand(set));
                return joined(lines);
            };
            Command set;
            set.kind = K::MacroSet;
            set.args = {id};
            set.flags = {{"do", with(m->script, false)}, {"again", with(m->again, true)}};
            if (!dispatch(set, err)) return false;
            mMacros[id].engaged = true; // what it does is done already: its next press takes it back
            refreshModel();
            mOutput = id + "\n";
            return true;
        }

        Macro *m = nullptr;
        if (c.kind != K::MacroAdd)
        {
            if (c.args.empty()) { err = "which macro? (`macro list` names them)"; return false; }
            m = p.macro(c.arg(0));
            if (!m) { err = "no macro `" + c.arg(0) + "` (`macro list` names them)"; return false; }
        }
        switch (c.kind)
        {
        case K::MacroLearn:
            if (!ensureMidi(err)) return false; // nothing could be captured
            mMacroLearning = m->id;
            refreshModel();
            mOutput = "press a key or move a control for " + m->name + "\n";
            return true;
        case K::MacroRecord:
            mMacroRecording = m->id;
            mMoves.clear();
            refreshModel();
            mOutput = "recording what " + m->name + " does — `macro record --stop`\n";
            return true;
        case K::MacroRun:
        {
            const std::string id = m->id;
            MacroRunState &st = mMacros[id];
            const bool second = st.engaged && !m->again.empty();
            const auto lines = linesOf(second ? m->again : m->script);
            if (lines.empty()) { err = id + " (" + m->name + ") does nothing yet — `macro set " + id + " --do \"…\"` or `macro record " + id + "`"; return false; }
            st.engaged = !m->again.empty() && !second;
            ++st.runs;
            if (m->again.empty())
                for (const auto &l : lines)
                    if (l.rfind("set ", 0) == 0) mMacroCurrent = id; // R-LIVE-4
            std::string failed;
            int bad = 0;
            const bool was = mInMacro;
            mInMacro = true;
            for (const auto &l : lines)
            {
                std::string why;
                Command k = parseCommand(l, why);
                if (why.empty() && !allowed(k.kind)) why = "not a line a macro may hold";
                if (!why.empty() || !dispatch(k, why)) { ++bad; failed += (failed.empty() ? "`" : "; `") + l + "`: " + why; } // the show goes on
            }
            mInMacro = was;
            refreshModel();
            mOutput.clear();
            emit(Event(Event::Kind::MacroRan).with("macro", id).with("press", second ? 2 : 1));
            if (bad) { err = std::to_string(bad) + " of " + std::to_string(lines.size()) + " lines of " + id + " refused: " + failed; return false; }
            return true;
        }
        case K::MacroDelete:
        {
            const std::string id = m->id;
            p.macros.erase(std::remove_if(p.macros.begin(), p.macros.end(), [&](const Macro &x) { return x.id == id; }), p.macros.end());
            if (mMacroLearning == id) mMacroLearning.clear();
            if (mMacroRecording == id) { mMacroRecording.clear(); mMoves.clear(); }
            mMacros.erase(id);
            if (mMacroCurrent == id) mMacroCurrent.clear();
            changed("macro.deleted", id);
            return true;
        }
        default:
            break;
        }

        // add, set
        if (c.kind == K::MacroAdd)
        {
            Macro n;
            n.id = p.nextId("mc");
            n.name = c.args.empty() ? "Macro " + std::to_string(p.macros.size() + 1) : c.arg(0);
            p.macros.push_back(n);
            m = &p.macros.back();
        }
        if (c.has("name")) { if (c.flag("name").empty()) { err = "a name cannot be empty"; return false; } m->name = c.flag("name"); }
        if (c.has("note") && c.has("cc")) { err = "a macro has one trigger: --note or --cc"; return false; }
        if (c.has("port"))
        {
            const std::string port = c.flag("port");
            if (port != "any" && !portName(port)) { err = "--port is a named MIDI port (`midi ports`), or any"; return false; }
            m->port = port == "any" ? std::string() : port; // one this machine lacks is kept (R-MIDI-5), and said in the model
        }
        double x = 0;
        if (c.has("note"))
        {
            int n = 0;
            if (parseNumber(c.flag("note"), x))
            {
                if (x < 0 || x > 127 || x != std::floor(x)) { err = "--note is a key, 0 … 127 or a name (C2)"; return false; }
                n = (int)x;
            }
            else if (!parsePitchName(c.flag("note"), n, err)) return false;
            m->kind = "note";
            m->number = n;
        }
        if (c.has("cc"))
        {
            if (!parseNumber(c.flag("cc"), x) || x < 0 || x > 127 || x != std::floor(x)) { err = "--cc is a controller, 0 … 127"; return false; }
            m->kind = "cc";
            m->number = (int)x;
        }
        for (const char *flag : {"do", "again"})
        {
            if (!c.has(flag)) continue;
            const std::string script = c.flag(flag) == "none" ? std::string() : joined(linesOf(c.flag(flag)));
            if (const std::string why = scriptProblem(script); !why.empty()) { err = why; return false; }
            {
                // … and every value tried, on a song that is put back: a line that could only be refused is refused now,
                // not on the night
                const Project before = p;
                const auto pending = mPending; // … and announces nothing
                const std::string id = m->id;
                std::string bad, stored;
                for (const auto &l : linesOf(script))
                {
                    std::string e;
                    const Command k = parseCommand(l, e);
                    if (k.kind != K::Set) continue;
                    for (const auto &f : k.fields)
                        if (bad.empty() && !setAddress(f.first, f.second, stored, e)) bad = "`" + l + "`: " + e;
                }
                p = before;
                mPending = pending;
                m = p.macro(id);
                if (!bad.empty()) { err = bad; return false; }
            }
            (std::string(flag) == "do" ? m->script : m->again) = script;
            mMacros[m->id].engaged = false;
        }
        for (const char *flag : {"through", "on"})
        {
            if (!c.has(flag)) continue;
            const std::string v = c.kind == K::MacroAdd ? "on" : c.flag(flag);
            if (v != "on" && v != "off") { err = std::string("--") + flag + " is on or off"; return false; }
            (std::string(flag) == "on" ? m->on : m->through) = v == "on";
        }
        mOutput = m->id + "\n";
        if (std::string why; c.has("learn") && ensureMidi(why)) mMacroLearning = m->id; // no keyboard: the macro is made all the same, and waits for none
        changed(c.kind == K::MacroAdd ? "macro.added" : "macro.changed", m->id);
        return true;
    }

    // ── what a device sent, for a capture and the macros (from `controlMidi`) ───────────────────

    bool SolarisService::macroMidi(const MidiEvent &e, const std::vector<std::string> &sources)
    {
        const std::string device = e.source < sources.size() ? sources[e.source] : std::string();
        const bool cc = e.kind() == 0xB0;
        const int n = e.d1 & 0x7F, v = e.d2 & 0x7F;
        bool pressed = e.noteOn();
        if (cc)
        {
            // a control fires as it rises past half; one that only ever says 127 (a button with no release), each time
            int &last = mCcLast[{(int)e.source, n}];
            pressed = v >= 64 && (last < 64 || (last == 127 && v == 127));
            last = v;
        }
        if (!mMidiLearning.empty() && e.noteOn())
        {
            const int at = midiArrivesAt(mSettings.midiPorts, mMidiLearning, device, n, (e.status & 0x0F) + 1);
            if (at < 0) return false;
            mMidiLearnt.push_back(at);
            if (mMidiLearnt.size() < 2) return false;
            const int lo = std::min(mMidiLearnt[0], mMidiLearnt[1]), hi = std::max(mMidiLearnt[0], mMidiLearnt[1]);
            mControlLines.push_back("midi set " + mMidiLearning + " --low " + std::to_string(lo) + " --high " + std::to_string(hi));
            emit(Event(Event::Kind::MidiRangeLearned).with("port", mMidiLearning).with("low", pitchName(lo)).with("high", pitchName(hi)));
            mMidiLearning.clear();
            mMidiLearnt.clear();
            return true;
        }
        if (!mMacroLearning.empty() && (e.noteOn() || (cc && pressed)))
        {
            const Macro *m = mProject.macro(mMacroLearning);
            if (!m) { mMacroLearning.clear(); return true; }
            std::string port = m->port;
            if (!port.empty() && midiRoute(port) && !midiFeeds(mSettings.midiPorts, port, device)) return false; // another keyboard's
            if (port.empty() || !midiRoute(port))
                for (const auto &r : mSettings.midiPorts)
                    if (midiFeeds(mSettings.midiPorts, r.name, device)) { port = r.name; break; }
            const std::string trigger = (cc ? "cc " : "note ") + std::to_string(n);
            mControlLines.push_back("macro set " + m->id + " --port " + (port.empty() ? "any" : port) + (cc ? " --cc " : " --note ") + std::to_string(n));
            emit(Event(Event::Kind::MacroLearned).with("macro", m->id).with("port", port).with("trigger", trigger));
            mMacroLearning.clear();
            return true;
        }
        if (!pressed || !mOpen) return false;
        for (const auto &m : mProject.macros)
        {
            if (!m.on || m.number != n || m.kind != (cc ? "cc" : "note")) continue;
            if (!m.port.empty() && !midiFeeds(mSettings.midiPorts, m.port, device)) continue;
            mControlLines.push_back("macro run " + m.id);
        }
        return false;
    }

    std::vector<int> SolarisService::heldAt(const MidiRoute &r, const std::vector<std::string> &sources) const
    {
        std::set<int> at;
        for (const auto &[source, channel, k] : mKeysDown)
            if (source < (int)sources.size() && (!r.channel || r.channel == channel))
                if (const int p = midiArrivesAt(mSettings.midiPorts, r.name, sources[(size_t)source], k, channel); p >= 0) at.insert(p);
        return {at.begin(), at.end()};
    }

    void SolarisService::midiModel()
    {
        const auto sources = midiSources();
        auto connected = [&](const std::string &name) {
            for (const auto &s : sources)
                if (!s.empty() && midiFeeds(mSettings.midiPorts, name, s)) return true;
            return false;
        };
        mModel.settings.midiPorts.clear();
        for (const auto &r : mSettings.midiPorts)
            mModel.settings.midiPorts.push_back(MidiRouteModel{r.name, r.from, r.transpose, r.shift, r.low, r.high, r.channel, r.on, connected(r.name), heldAt(r, sources), mPortMessages[r.name]});
        mModel.midiLearning = mMidiLearning;
        mModel.macroLearning = mMacroLearning;
        mModel.macroRecording = mMacroRecording;
        mModel.macros.clear();
        if (!mOpen) return;
        for (const auto &m : mProject.macros)
        {
            MacroModel x;
            x.id = m.id;
            x.name = m.name;
            x.port = m.port;
            x.kind = m.kind;
            x.number = m.number;
            x.trigger = triggerText(m);
            x.script = m.script;
            x.again = m.again;
            x.through = m.through;
            x.on = m.on;
            if (!m.port.empty() && !midiRoute(m.port)) x.problem = "this machine has no MIDI port named " + m.port;
            else if (const std::string a = scriptProblem(m.script); !a.empty()) x.problem = a;
            else if (const std::string b = scriptProblem(m.again); !b.empty()) x.problem = b;
            if (const auto st = mMacros.find(m.id); st != mMacros.end())
            {
                x.engaged = st->second.engaged;
                x.runs = st->second.runs;
            }
            x.current = m.again.empty() && mMacroCurrent == m.id;
            mModel.macros.push_back(std::move(x));
        }
        for (auto &s : mModel.strips)
        {
            const Strip *st = mProject.strip(s.id);
            if (!st || st->midi.empty()) continue;
            s.midi = st->midi;
            const MidiRoute *r = midiRoute(st->midi);
            if (!r) s.midiProblem = "this machine has no MIDI port named " + st->midi;
            else if (!r->on) s.midiProblem = st->midi + " is off";
            else if (mMidiIn && !connected(st->midi)) s.midiProblem = "nothing that feeds " + st->midi + " is connected";
        }
    }
}
}
