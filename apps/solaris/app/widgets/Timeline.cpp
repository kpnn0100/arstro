#include "Timeline.h"
#include "MidiMenu.h"
#include "ParamMenu.h"
#include "../../../interstellar/app/widgets/TextFit.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace arstro
{
namespace solaris_ui
{
    using namespace artboard;
    namespace textfit = interstellar_v1::textfit;

    namespace
    {
        constexpr double kZoomRatio = 1.25;   // one Ctrl+wheel notch
        constexpr double kPpq = 960.0;        // a tick (R-TIME-1): what a beat is rounded to
        Color fade(Color c, double a) { c.a *= a; return c; }
        std::string q(const std::string &s) { return s.find_first_of(" \t\"") == std::string::npos && !s.empty() ? s : "\"" + s + "\""; }
        std::string beats(double b) { return Timeline::beatText(b); }
        double smooth01(double u)
        {
            u = std::clamp(u, 0.0, 1.0);
            return u * u * (3.0 - 2.0 * u);
        }
        /** How much of a grid level is drawn when its lines are `px` apart (R-UI-10). */
        double room(double px) { return smooth01((px - Timeline::kGridHidePx) / (Timeline::kGridFullPx - Timeline::kGridHidePx)); }
        double deepestPpb() { return Timeline::kZoomPpb * std::pow(kZoomRatio, Timeline::kZoomInSteps); }
        /** R-UI-33: the bars' stride far out — 1 while a bar has room, else the fewest of 4, 8, 16 … bars that has. */
        long long phraseStride(double barAlpha, double barPx)
        {
            if (barAlpha > 0.001) return 1;
            long long s = 4;
            while (s * barPx < Timeline::kGridHidePx && s < (1LL << 24)) s *= 2;
            return s;
        }
        /** Line n of a level is drawn by a COARSER level (a beat on a bar, a half on a beat …). */
        bool coarser(int level, long long n, int beatsPerBar)
        {
            if (level == 1) return n % beatsPerBar == 0;
            return level >= 2 && n % 2 == 0;
        }
        // the lanes' lines: bars strongest, beats next, the divisions faintest (R-UI-10)
        constexpr double kLineA[3] = {0.11, 0.065, 0.04}; // bars · beats · divisions: the subdivisions must READ (R-UI-10: "divide into smaller note")
        // the ruler's ticks: long and bright for a bar, shorter and fainter as the level gets finer
        constexpr double kTickA[3] = {0.15, 0.12, 0.09}, kTickH[3] = {7.0, 4.5, 2.5};
    }

    std::string Timeline::beatText(double beat)
    {
        const double tick = std::round(beat * kPpq);
        if (tick == 0.0) return "0";
        char buf[48];
        for (int d = 0; d <= 6; ++d) // six decimals always suffice: 1e-6 · 960 < ½
        {
            std::snprintf(buf, sizeof buf, "%.*f", d, tick / kPpq);
            if (std::round(std::strtod(buf, nullptr) * kPpq) == tick) break;
        }
        return buf;
    }

    // ---- the grid follows the zoom (R-UI-10, R-TIME-5) --------------------------------------------

    double Timeline::gridSpan(int level) const
    {
        if (level <= 0) return (double)mBeatsPerBar;
        return 1.0 / (double)(1 << std::min(level - 1, kGridLevels - 2)); // 1, 1/2, 1/4 … 1/32
    }

    double Timeline::gridAlpha(int level) const
    {
        if (level < 0 || level >= kGridLevels) return 0.0;
        return room(gridSpan(level) * mPpb.value()); // the EASED zoom: a level fades as the zoom eases
    }

    bool Timeline::atDeepestZoom() const { return mPpb.value() >= deepestPpb() * (1.0 - 1e-9); }

    double Timeline::snapStep() const
    {
        if (atDeepestZoom()) return 0.0; // R-TIME-5: zoomed all the way in, nothing snaps
        for (int l = kGridLevels - 1; l > 0; --l)
            if (gridSpan(l) * mPpb.value() >= kSnapPx) return gridSpan(l);
        return gridSpan(0); // never coarser than a bar
    }

    double Timeline::snap(double beat) const
    {
        const double step = snapStep();
        const double b = step > 0.0 ? std::round(beat / step) * step : beat;
        return std::max(0.0, std::round(b * kPpq) / kPpq);
    }

    std::string Timeline::stepName(double step, int beatsPerBar)
    {
        if (step <= 0.0) return say("Off"); // words: the ruler's name cross-fades a step, the window a language
        if (beatsPerBar > 1 && step >= beatsPerBar - 1e-9) return say("Bar");
        char buf[16];
        std::snprintf(buf, sizeof buf, "1/%lld", (long long)std::llround(4.0 / step)); // the piano roll's note values: a beat = 1/4
        return buf;
    }

    std::string Timeline::snapLabel() const { return ::arstro::solaris_ui::shown(stepName(snapStep(), mBeatsPerBar)); } // as drawn

    Timeline::Timeline() { clipToBounds = true; }

    void Timeline::bind(const solaris::AppModel &m)
    {
        mMidiPorts = m.settings.midiPorts; // R-MIDI-5
        mModelRef = &m;
        mBeatsPerBar = std::max(1, std::atoi(m.sig.c_str()));
        mArmed = m.armed; // R-MIDI-2
        mStrips.clear();
        for (const auto &s : m.strips) mStrips.push_back(StripRef{s.id, s.name, s.kind});
        {
            bool still = false;
            for (const auto &s : m.strips) still |= s.id == mChosen;
            if (!still) mChosen.clear();
        }
        mPortOwnDevice.clear();
        for (const auto &e : m.settings.ports)
            if (const auto eq = e.find('='); eq != std::string::npos) mPortOwnDevice[e.substr(0, eq)] = e.substr(eq + 1, e.rfind(':') - eq - 1);
        mInstruments.clear(); // R-UI-16
        for (const auto &t : m.deviceTypes)
            if (t.kind == "instrument") mInstruments.push_back({"--instrument " + t.name, t.label});
        for (const auto &pl : m.plugins) // R-VST-6: another maker's instruments too
            if (pl.kind == "instrument") mInstruments.push_back({"--plugin " + pl.id, pl.name});
        mMuteSolo.clear(); // R-LANE-4
        for (const auto &s : m.strips) mMuteSolo[s.id] = {s.mute, s.solo};
        mLength = m.lengthBeats;
        mPosition = m.transport.position;
        mCue = m.transport.cue;
        mVideo = m.video; // R-VIDEO-1: the picture's row
        mPlaying = m.transport.playing;
        mLoopFrom = m.transport.loopFrom;
        mLoopTo = m.transport.loopTo;
        mPunchFrom = m.transport.punchFrom; // R-REC-1
        mPunchTo = m.transport.punchTo;
        if (m.projectPath != mSong)
        {
            // another song: nothing of the last one may travel into it
            mSong = m.projectPath;
            mRowMotion = interstellar_v1::AnimatedRows<Row>();
            mLive.clear();
            mStripes.clear();
            mTracks.clear();
            mMarkers.clear(); // R-ARR-1
            mTempos.clear();  // R-TEMPO-1
            mChords.clear();  // R-ASSIST-1
            mTakesOpen.clear(); // R-REC-2
            mTakeLit.clear();
            mEver = mBound = mEmptyInit = mLoopInit = false;
        }
        bindMarkers(m); // R-ARR-1: after a song change has cleared the last song's
        bindTempos(m);  // R-TEMPO-1
        bindChords(m);  // R-ASSIST-1
        bindTakes(m);   // R-REC-2
        std::map<std::string, int> colourOf; // the service resolves a strip's colour (stable by id)
        for (const auto &st : m.strips) colourOf[st.id] = st.colour;
        mRows.clear();
        std::map<std::string, int> rowOfLane, rowOfStrip, rowOfGroup;
        std::map<std::string, const solaris::LaneGroupModel *> groupOf; // R-ARR-3
        for (const auto &g : m.groups)
            for (const auto &ln : g.lanes) groupOf[ln] = &g;
        for (const auto &l : m.lanes)
        {
            const solaris::LaneGroupModel *g = groupOf.count(l.id) ? groupOf[l.id] : nullptr;
            if (g && g->folded)
            {
                // R-ARR-3: a folded group is ONE row, its lanes' clips in it
                if (!rowOfGroup.count(g->id))
                {
                    rowOfGroup[g->id] = (int)mRows.size();
                    Row gr{"group:" + g->id, "", g->name, -1};
                    gr.group = g->id;
                    gr.groupName = g->name;
                    gr.folded = true;
                    gr.groupLanes = (int)g->lanes.size();
                    mRows.push_back(gr);
                }
                rowOfLane[l.id] = rowOfGroup[g->id];
                continue;
            }
            rowOfLane[l.id] = (int)mRows.size();
            Row r{l.id, l.id, l.name, l.colour};
            if (g)
            {
                r.group = g->id;
                r.groupName = g->name;
                r.groupHead = !g->lanes.empty() && g->lanes.front() == l.id;
                r.groupLanes = (int)g->lanes.size();
            }
            r.automation = l.automation; // R-AUTO-14: an automation's track — its header says what reads it
            if (!l.strip.empty())
            {
                // R-LANE-3: an instrument's track — its stripe the strip's colour (unless it has its own), its
                // instrument named under its name
                r.strip = l.strip;
                if (r.colour < 0) r.colour = colourOf[l.strip];
                for (const auto &st : m.strips)
                    if (st.id == l.strip)
                    {
                        for (const auto &d : st.devices)
                            if (d.instrument && r.sub.empty()) r.sub = d.label;
                        r.midi = st.midi; // R-MIDI-5: fixed to a named port — said before its instrument
                        if (!st.midi.empty()) r.sub = st.midi + "  \xC2\xB7  " + r.sub;
                        // R-REC-3: an input line's track shows the device it hears, in a combo
                        if (st.kind == "audio" && !st.input.empty())
                            for (const auto &po : m.ports)
                                if (po.id == st.input) { r.port = po.name; r.device = po.device.empty() ? say("System default") : po.deviceLabel; }
                    }
            }
            mRows.push_back(r);
            for (const auto &c : m.clips) // R-REC-2: a clip's takes, shown, are rows under its lane
                if (c.lane == l.id && !c.takes.empty() && mTakesOpen.count(c.id))
                    for (int k = 1; k <= (int)c.takes.size(); ++k)
                    {
                        Row tr{"take:" + c.id + ":" + std::to_string(k), "", say("Take {1}", k), r.colour};
                        tr.takeClip = c.id;
                        tr.take = k;
                        tr.strip = "";
                        mRows.push_back(tr);
                    }
        }
        for (const auto &c : m.clips)
            if (c.lane.empty() && !rowOfStrip.count(c.track))
            {
                std::string name = c.track;
                for (const auto &st : m.strips)
                    if (st.id == c.track) name = st.name;
                rowOfStrip[c.track] = (int)mRows.size();
                mRows.push_back(Row{"strip:" + c.track, "", name, colourOf[c.track]}); // a clip with no lane: its strip's own row
            }
        mClips.clear();
        for (const auto &c : m.clips)
        {
            ClipView v;
            v.c = c;
            v.row = c.lane.empty() ? rowOfStrip[c.track] : (rowOfLane.count(c.lane) ? rowOfLane[c.lane] : 0);
            if (!c.lane.empty() && groupOf.count(c.lane) && groupOf[c.lane]->folded) // R-ARR-3: its lane's band of the group's row
            {
                const auto &ls = groupOf[c.lane]->lanes;
                const size_t k = (size_t)(std::find(ls.begin(), ls.end(), c.lane) - ls.begin());
                v.bandOff = (double)k / (double)ls.size();
                v.bandFrac = 1.0 / (double)ls.size();
            }
            v.colour = c.kind == "automation" ? kAutoHue : colourOf.count(c.track) ? colourOf[c.track] : 0; // R-AUTO-14: the accent
            for (const auto &p : m.patterns)
                if (p.id == c.pattern) { v.notes = p.notes; v.patternLength = p.length; }
            mClips.push_back(v);
        }
        if (mAdoptNew)
        {
            // R-CLIP-9/10/11: the copies just made are the clips that were not there — they are the selection; a refusal
            // brings none
            std::set<std::string> fresh;
            for (const auto &v : mClips)
                if (!mKnownClips.count(v.c.id))
                {
                    if (mAdoptInstant) mInstantClips.insert(v.c.id);
                    fresh.insert(v.c.id);
                }
            if (!fresh.empty()) setSelection(fresh);
            mAdoptNew = false;
        }
        // a lane with no colour of its own wears its first clip's strip's, so its stripe says something
        for (auto &r : mRows)
            if (r.colour < 0)
                for (const auto &v : mClips)
                    if (v.row == (int)(&r - &mRows[0])) { r.colour = v.colour; break; }

        // what is drawn follows: rows keyed by lane, clips by id; the ones gone stay as ghosts while they fade
        std::vector<std::pair<std::string, Row>> keyed;
        for (const auto &r : mRows)
        {
            keyed.emplace_back(r.key, r);
            mStripes[r.key].want = r.colour;
        }
        // R-AUTO-14: each automation's curve, eased from what was shown to what the model says — one for every clip of it
        std::set<std::string> autos;
        for (const auto &a : m.automations)
        {
            autos.insert(a.id);
            AutoLive &l = mAutos[a.id];
            l.model = a;
            bool same = l.to.size() == a.points.size();
            for (size_t i = 0; same && i < a.points.size(); ++i)
                same = l.to[i].at == a.points[i].at && l.to[i].value == a.points[i].value && l.to[i].shape == a.points[i].shape &&
                       l.to[i].speedIn == a.points[i].speedIn && l.to[i].inflIn == a.points[i].inflIn && l.to[i].speedOut == a.points[i].speedOut &&
                       l.to[i].inflOut == a.points[i].inflOut;
            if (!same)
            {
                l.shownBefore = shownPoints(l); // what is drawn NOW: the next tween starts there
                l.to = a.points;
                l.changed = true;
            }
        }
        for (auto it = mAutos.begin(); it != mAutos.end();)
            it = autos.count(it->first) ? std::next(it) : mAutos.erase(it);
        mRowMotion.sync(keyed, kRowH);
        for (auto &l : mLive) l.gone = true;
        for (const auto &v : mClips)
        {
            ClipLive *l = nullptr;
            for (auto &x : mLive)
                if (x.v.c.id == v.c.id) l = &x;
            if (!l) { mLive.emplace_back(); l = &mLive.back(); }
            l->v = v;
            l->atTarget = v.c.at;
            l->rowTarget = v.row;
            l->lenTarget = v.c.length;
            l->gone = false;
        }
        mBound = true;
        std::set<std::string> kept; // a clip that went away leaves the selection
        for (const auto &id : mSelection)
            if (clipRect(id).w > 0) kept.insert(id);
        if (kept != mSelection) setSelection(kept);
    }

    const Timeline::ClipLive *Timeline::live(const std::string &id) const
    {
        for (const auto &l : mLive)
            if (!l.gone && l.v.c.id == id) return &l;
        return nullptr;
    }

    double Timeline::clipAlpha(const std::string &id) const
    {
        for (const auto &l : mLive)
            if (l.v.c.id == id) return l.placed ? l.alpha.value() : 0.0;
        return 0.0;
    }

    double Timeline::trackAmount(const std::string &lane) const
    {
        const auto it = mTracks.find(lane);
        return it == mTracks.end() ? 0.0 : it->second.amt.value();
    }

    std::string Timeline::trackLabel(const std::string &lane) const
    {
        const auto it = mTracks.find(lane);
        return it == mTracks.end() ? std::string() : it->second.sub;
    }

    double Timeline::clipHueAmount(const std::string &id) const
    {
        const ClipLive *l = live(id);
        return l ? l->hueT.value() : 0.0;
    }

    double Timeline::rowY(int i) const
    {
        const auto *r = mRowMotion.byIndex(i);
        if (!r) return i * kRowH;                 // below the last row: where a new lane would go
        return r->placed ? r->liveY() : r->yTarget;
    }

    void Timeline::accessibles(std::vector<A11yNode> &out)
    {
        for (int i = 0; i < (int)mRows.size(); ++i)
        {
            const Rect r = rowRect(i);
            if (r.bottom() <= top() || r.y >= height.value()) continue; // scrolled out
            const auto &row = mRows[(size_t)i];
            if (!row.takeClip.empty()) continue; // a take's row: Not yet
            out.push_back(a11yNode("lanes." + row.key, "listitem", row.label.empty() ? tr("Lane") : row.label, worldRect(*this, Rect{r.x, r.y, kHeaderW, r.h}),
                                   !row.automation.empty() ? fillIn(tr("automation {1}"), row.automation) // R-AUTO-14: an automation's track
                                   : row.strip.empty()     ? std::string()
                                                           : fillIn(tr("track of {1}"), row.strip)));
            if (const Rect a = armRect(i); a.w > 0)
            {
                A11yNode arm = a11yNode("lanes." + row.key + ".arm", "toggle", fillIn(tr("{1} record arm"), row.label.empty() ? tr("Lane") : row.label),
                                        worldRect(*this, a), mArmed == row.strip ? tr("on") : tr("off"));
                arm.checked = mArmed == row.strip;
                out.push_back(arm);
            }
            if (rowIsAudioTrack(i)) // R-REC-3: an input's device, a combo
                out.push_back(a11yNode("lanes." + row.key + ".device", "combo", fillIn(tr("{1} input device"), row.label), worldRect(*this, deviceRect(i)), row.device));
            if (const std::string ms = rowStrip(i); !ms.empty() && !rowIsAudioTrack(i)) // R-LANE-4: its M and S, as toggles
            {
                const auto st = mMuteSolo.find(ms);
                const bool m = st != mMuteSolo.end() && st->second.first, so = st != mMuteSolo.end() && st->second.second;
                const std::string name = row.label.empty() ? tr("Lane") : row.label;
                A11yNode mute = a11yNode("lanes." + row.key + ".mute", "toggle", fillIn(tr("{1} mute"), name), worldRect(*this, muteRect(i)), m ? tr("on") : tr("off"));
                mute.checked = m;
                out.push_back(mute);
                A11yNode solo = a11yNode("lanes." + row.key + ".solo", "toggle", fillIn(tr("{1} solo"), name), worldRect(*this, soloRect(i)), so ? tr("on") : tr("off"));
                solo.checked = so;
                out.push_back(solo);
            }
        }
        for (const auto &l : mChords) // R-ASSIST-1: each chord on screen, named — its span its value
        {
            if (l.gone || !l.placed || mChordH.value() <= 0.5) continue;
            const Rect r = chordRectOf(l);
            const double x0 = std::max(r.x, kHeaderW), x1 = std::min(r.right(), width.value());
            if (x1 <= x0) continue;
            out.push_back(a11yNode("chords." + l.c.id, "listitem", fillIn(tr("Chord {1}"), l.c.name), worldRect(*this, Rect{x0, r.y, x1 - x0, r.h}),
                                   fillIn(tr("beats {1} to {2}"), beatText(l.c.at), beatText(l.c.at + l.c.length))));
        }
    }

    Rect Timeline::deviceRect(int i) const
    {
        if (i < 0 || i >= (int)mRows.size() || mRows[(size_t)i].port.empty()) return Rect{};
        const Rect r = rowRect(i);
        return Rect{12.0, r.y + 25.0, kHeaderW - 20.0, 15.0}; // the whole sub-line: a device's name needs it
    }

    double Timeline::chosenAmount(const std::string &strip) const
    {
        const auto it = mChosenLive.find(strip);
        return it == mChosenLive.end() ? 0.0 : it->second.value();
    }

    Rect Timeline::armRect(int i) const
    {
        if (i < 0 || i >= (int)mRows.size() || mRows[(size_t)i].strip.empty()) return Rect{};
        const Rect r = rowRect(i);
        return Rect{kHeaderW - 24.0, r.y + 9.75, 13.0, 13.0}; // space::u(4): at the header's right, level with the name
    }

    // ── R-UI-17: where the lanes are in the song, and the whole of it on request ────────────────────────────────────────

    Rect Timeline::hScrollThumb() const
    {
        const double viewW = mScrollX.viewH(), content = mScrollX.contentH(); // the helper's one axis: here the sideways one
        if (!mScrollX.scrollable() || viewW <= 0.0) return Rect{};
        const double w = std::max(18.0, viewW * viewW / content); // the view's share of the song (EasedScroll's vertical thumb, turned)
        return Rect{kHeaderW + (viewW - w) * (mScrollX.value() / mScrollX.maxScroll()), height.value() - 4.0, w, 3.0};
    }

    void Timeline::zoomToFit()
    {
        // the song and the four bars of air the scroll's extent gives it (so that, fitted, there is nothing to scroll); the
        // fit may go FURTHER out than Ctrl+wheel does (kFitOutSteps) — a three-minute song is wider than the wheel's floor
        const double viewW = std::max(1.0, width.value() - kHeaderW), beats = std::max(1.0, mLength + 4.0 * mBeatsPerBar);
        int step = -kFitOutSteps;
        for (int k = -kFitOutSteps; k <= kZoomInSteps; ++k)
            if (beats * kZoomPpb * std::pow(kZoomRatio, k) <= viewW) step = k; // the largest that fits
        mZoomStep = step;
        mPpbTarget = kZoomPpb * std::pow(kZoomRatio, step);
        mPpb.animateTo(mPpbTarget, motion::kCatchUpMs, Easing::EaseOutCubic, mNowMs); // as a Ctrl+wheel's
        layout();
        mScrollX.scrollBy(-mScrollX.target()); // back at the start, eased
    }

    // ── R-UI-16: an empty song offers its first sound ──────────────────────────────────────────────────────────────────

    Rect Timeline::emptyButtonRect() const
    {
        const double cx = kHeaderW + (width.value() - kHeaderW) * 0.5;
        return Rect{cx - mEmptyBtnW * 0.5, top() + 126.0, mEmptyBtnW, 26.0}; // under the two sentences
    }

    std::vector<cosmo_v2::ContextMenu::Item> Timeline::instrumentMenu()
    {
        std::vector<cosmo_v2::ContextMenu::Item> items;
        for (const auto &in : mInstruments)
        {
            const std::string what = in.first;
            // the line the browser's drop sends: a strip, its track, a first clip to write in — ONE line
            items.push_back({in.second, [this, what] { if (onCommand) onCommand("clip add " + what + " --at 0 --length 4"); }});
        }
        return items;
    }

    // ── R-LANE-4: a track's header mutes and solos its strip ───────────────────────────────────────────────────────────

    std::string Timeline::rowStrip(int i) const
    {
        if (i < 0 || i >= (int)mRows.size()) return std::string();
        const Row &r = mRows[(size_t)i];
        if (!r.takeClip.empty() || !r.automation.empty() || r.folded) return std::string();
        if (!r.strip.empty()) return r.strip;                                              // an instrument's track
        return r.lane.empty() && r.key.rfind("strip:", 0) == 0 ? r.key.substr(6) : std::string(); // a strip's own row
    }

    Rect Timeline::muteRect(int i) const
    {
        if (rowStrip(i).empty() || rowIsAudioTrack(i)) return Rect{}; // an input's track: the device combo has the line (its M S are the mixer's)
        const Rect r = rowRect(i);
        return Rect{kHeaderW - 8.0 - 2.0 * kMsW - kMsGap, r.y + 26.0, kMsW, kMsH}; // under the arm ring, on the sub-line
    }

    Rect Timeline::soloRect(int i) const
    {
        if (rowStrip(i).empty() || rowIsAudioTrack(i)) return Rect{};
        const Rect r = rowRect(i);
        return Rect{kHeaderW - 8.0 - kMsW, r.y + 26.0, kMsW, kMsH};
    }

    double Timeline::muteAmount(const std::string &strip) const
    {
        const auto it = mMs.find(strip);
        return it == mMs.end() ? 0.0 : it->second.mute.value();
    }

    double Timeline::soloAmount(const std::string &strip) const
    {
        const auto it = mMs.find(strip);
        return it == mMs.end() ? 0.0 : it->second.solo.value();
    }

    double Timeline::armAmount(const std::string &strip) const
    {
        const auto it = mArm.find(strip);
        return it == mArm.end() ? 0.0 : it->second.value();
    }

    double Timeline::beatToX(double beat) const { return kHeaderW + beat * mPpb.value() - mScrollX.value(); }
    double Timeline::xToBeat(double x) const { return (x - kHeaderW + mScrollX.value()) / std::max(1e-6, mPpb.value()); }

    int Timeline::rowAt(double y) const
    {
        if (y < top()) return -1;
        for (int i = 0; i < (int)mRows.size(); ++i)   // the rows as drawn — live, mid-tween included
        {
            const Rect r = rowRect(i);
            if (y >= r.y && y < r.bottom()) return i;
        }
        const int r = (int)std::floor((y - top() + mScrollY.value()) / kRowH);
        return std::clamp(r, 0, (int)mRows.size());
    }

    Rect Timeline::rowRect(int i) const { return Rect{0.0, top() + rowY(i) - mScrollY.value(), width.value(), kRowH}; }
    Rect Timeline::rulerRect() const { return Rect{kHeaderW, 0.0, std::max(0.0, width.value() - kHeaderW), kRulerH}; }

    double Timeline::liveLength(const ClipLive &l) const
    {
        if (mResizing && l.v.c.id == mEdgeClip) return mTrimLeft ? mTrimEnd - mTrimStart : mResizeLen;
        if (mResizing && !mTrimLeft && mResizeGroup.count(l.v.c.id)) return groupResizeLen(l.v.c.id);
        return l.placed ? l.len.value() : l.lenTarget;
    }

    double Timeline::groupResizeLen(const std::string &id) const
    {
        // R-CLIP-13: the held clip's change in length, on this one — never shorter than one step of the grid
        const auto it = mResizeGroup.find(id), held = mResizeGroup.find(mEdgeClip);
        if (it == mResizeGroup.end() || held == mResizeGroup.end()) return mResizeLen;
        return std::max(std::max(snapStep(), 1.0 / kPpq), it->second + (mResizeLen - held->second));
    }

    double Timeline::clipLengthLive(const std::string &id) const
    {
        const ClipLive *l = live(id);
        return l ? liveLength(*l) : 0.0;
    }

    Rect Timeline::clipBox(const ClipView &, double at, double y, double len, double off, double frac) const
    {
        const double top = this->top() + y - mScrollY.value(), h = kRowH - 6.0;
        const double x0 = beatToX(at), x1 = beatToX(at + std::max(0.25, len));
        // R-ARR-3: in a folded group's row each lane keeps a band of it, so its clips never lie on one another
        return Rect{x0, top + 3.0 + off * h, std::max(3.0, x1 - x0 - 1.0), std::max(2.0, frac * h - (frac < 0.999 ? 1.0 : 0.0))};
    }

    Rect Timeline::punchRect() const
    {
        if (mPunchAmt.value() <= 0.001 && !(mPunchTo > mPunchFrom)) return Rect{};
        const double a = beatToX(mPunchA.value()), b = beatToX(mPunchB.value());
        return Rect{a, kMarkH + 1.5, std::max(0.0, b - a), 3.0}; // atop the bars, under the markers' band
    }

    // R-ARR-3: a group's chevron and name — on its folded row, or its first lane's header, in the bottom band
    Rect Timeline::groupToggleRect(const std::string &lg) const
    {
        for (const auto &row : mRowMotion.rows())
            if (!row.gone && row.data.group == lg && (row.data.folded || row.data.groupHead))
                return Rect{6.0, top() + row.liveY() - mScrollY.value() + 34.0, kHeaderW - 12.0, 13.0};
        return Rect{};
    }
    double Timeline::groupTurn(const std::string &lg) const
    {
        const auto it = mGroupTurn.find(lg);
        return it == mGroupTurn.end() ? 0.0 : it->second.value();
    }
    int Timeline::groupRow(const std::string &lg) const
    {
        for (size_t i = 0; i < mRows.size(); ++i)
            if (mRows[i].folded && mRows[i].group == lg) return (int)i;
        return -1;
    }
    double Timeline::groupDelta() const
    {
        if (mDragGroupClips.empty() || !mDragging) return 0.0;
        double d = 0.0, first = 1e300;
        for (const auto &v : mClips)
        {
            if (v.c.id == mPressClip) d = mDragBeat - v.c.at;
            if (std::find(mDragGroupClips.begin(), mDragGroupClips.end(), v.c.id) != mDragGroupClips.end()) first = std::min(first, v.c.at);
        }
        return std::max(d, first < 1e299 ? -first : d); // none of them before beat 0
    }

    Timeline::ClipView Timeline::trimmedView(const ClipView &v, double start) const
    {
        // R-CLIP-12: the content stays where it is in the song — only where the clip begins moves (as `clip trim` does)
        ClipView o = v;
        const double d = start - v.c.at;
        o.c.at = start;
        if (v.c.kind == "note" && v.patternLength > 0)
            o.c.offset = std::fmod(std::fmod(v.c.offset + d, v.patternLength) + v.patternLength, v.patternLength);
        else if (v.c.kind == "automation")
        {
            const auto it = mAutos.find(v.c.automation);
            const double L = it != mAutos.end() ? it->second.model.length : 0.0;
            if (L > 0) o.c.offset = std::fmod(std::fmod(v.c.offset + d, L) + L, L);
        }
        return o;
    }

    Rect Timeline::clipRect(const std::string &id) const
    {
        const ClipLive *l = live(id);
        if (!l) return Rect{};
        if (mDragging && id == mPressClip) return clipBox(l->v, mDragBeat, rowY(mDragRow), liveLength(*l), l->off.value(), l->frac.value());
        if (mResizing && mTrimLeft && id == mEdgeClip) return clipBox(l->v, mTrimStart, l->row.value() * kRowH, liveLength(*l), l->off.value(), l->frac.value());
        if (mDragging && std::find(mDragGroupClips.begin(), mDragGroupClips.end(), id) != mDragGroupClips.end())
            return clipBox(l->v, l->v.c.at + groupDelta(), l->row.value() * kRowH, liveLength(*l), l->off.value(), l->frac.value()); // carried with the group (or the selection)
        return l->placed ? clipBox(l->v, l->at.value(), l->row.value() * kRowH, liveLength(*l), l->off.value(), l->frac.value())
                         : clipBox(l->v, l->atTarget, l->rowTarget * kRowH, liveLength(*l), l->v.bandOff, l->v.bandFrac);
    }

    std::string Timeline::clipAt(const Point &p) const
    {
        if (p.x < kHeaderW || p.y < top()) return std::string();
        for (auto it = mLive.rbegin(); it != mLive.rend(); ++it) // topmost (drawn last) first; a ghost takes no input
            if (!it->gone && clipRect(it->v.c.id).contains(p)) return it->v.c.id;
        return std::string();
    }

    Cursor Timeline::dragCursor() const
    {
        if (mResizing) return Cursor::ResizeH; // a clip's end
        if (mEditZone == 1 || mEditZone == 2) return Cursor::ResizeH; // a fade handle held (R-EDIT-1)
        if (mEditZone == 3) return Cursor::ResizeV;                   // the gain line held
        const RulerDrag held = mRuler == RulerDrag::Pending ? mRulerZone : mRuler; // pressed on an end, not yet moved
        return held == RulerDrag::LoopFrom || held == RulerDrag::LoopTo ? Cursor::ResizeH : Cursor::Default;
    }

    Cursor Timeline::cursorAt(const Point &local) const
    {
        const Cursor held = dragCursor();
        if (held != Cursor::Default || mDragging || mLoopDragging || mRuler != RulerDrag::None) return held;
        // the loop brace's ends — as the press reads them (rulerGesture)
        const Rect br = loopRect();
        if (rulerRect().contains(local) && br.w > 0 && mLoopTo > mLoopFrom && local.y >= kMarkH + (kRulerH - kMarkH) * 0.5 &&
            (std::fabs(local.x - br.x) <= kBraceGrip || std::fabs(local.x - br.right()) <= kBraceGrip))
            return Cursor::ResizeH;
        // an audio clip's fade handles and gain line (R-EDIT-1) — as the press reads them
        {
            std::string eid;
            const int z = clipEditZoneAt(local, eid);
            if (z == 1 || z == 2) return Cursor::ResizeH;
            if (z == 3) return Cursor::ResizeV;
        }
        // a clip's end (R-CLIP-7) — as the press reads it
        const std::string id = clipAt(local);
        if (!id.empty())
        {
            const Rect r = clipRect(id);
            if (r.w > 3.0 * kEdgeGrip && (local.x >= r.right() - kEdgeGrip || local.x <= r.x + kEdgeGrip)) return Cursor::ResizeH; // either end (R-CLIP-12)
        }
        return Cursor::Default;
    }

    void Timeline::expectCopy(bool instant)
    {
        mKnownClips.clear();
        for (const auto &v : mClips) mKnownClips.insert(v.c.id);
        mAdoptNew = true;
        mAdoptInstant = instant;
    }

    void Timeline::selectClip(const std::string &id)
    {
        std::set<std::string> one;
        if (!id.empty()) one.insert(id);
        mSelected = id;
        setSelection(one);
    }

    void Timeline::setSelection(const std::set<std::string> &ids)
    {
        // R-CLIP-11: each clip's ring eases in or out in advance(); the clip clicked last stays it while it is selected,
        // else the selection's first in the song's order
        mSelection = ids;
        const std::string was = mSelected;
        if (!mSelection.count(mSelected))
        {
            mSelected.clear();
            for (const auto &v : mClips)
                if (mSelection.count(v.c.id)) { mSelected = v.c.id; break; }
            if (mSelected.empty() && !mSelection.empty()) mSelected = *mSelection.begin();
        }
        if (mSelected != was && onSelect) onSelect(mSelected);
    }

    std::vector<std::string> Timeline::selectedClips() const
    {
        std::vector<std::string> v;
        for (const auto &c : mClips)
            if (mSelection.count(c.c.id)) v.push_back(c.c.id);
        return v;
    }

    double Timeline::clipSelectAmount(const std::string &id) const
    {
        for (const auto &l : mLive)
            if (l.v.c.id == id) return l.sel.value();
        return 0.0;
    }

    Rect Timeline::selectBoxRect() const
    {
        if (mBox != Box::Drawing && mBoxAmt.value() <= 0.001) return Rect{};
        const double x0 = beatToX(mBoxA), x1 = beatToX(mBoxB), y0 = top() + mBoxAY - mScrollY.value(), y1 = top() + mBoxBY - mScrollY.value();
        return Rect{std::min(x0, x1), std::min(y0, y1), std::fabs(x1 - x0), std::fabs(y1 - y0)};
    }

    void Timeline::boxTo(const Point &local)
    {
        // the pointer's corner, kept on the lanes; every clip the box touches is selected now — lit as it is reached
        const double x = std::clamp(local.x, kHeaderW, std::max(kHeaderW, width.value())), y = std::clamp(local.y, top(), std::max(top(), height.value()));
        mBoxB = xToBeat(x);
        mBoxBY = y - top() + mScrollY.value();
        const Rect b = selectBoxRect();
        std::set<std::string> next = mBoxAdd ? mBoxBase : std::set<std::string>{};
        for (const auto &l : mLive)
        {
            if (l.gone) continue;
            const Rect r = clipRect(l.v.c.id);
            if (r.x < b.right() && r.right() > b.x && r.y < b.bottom() && r.bottom() > b.y) next.insert(l.v.c.id);
        }
        if (next != mSelection) setSelection(next);
    }

    bool Timeline::boxGesture(const Gesture &g, const Point &local)
    {
        // R-CLIP-11: Ctrl+drag draws the box from anywhere on the lanes (a drag on empty space starts one in Down)
        if (mBox == Box::None)
        {
            if (g.type != Gesture::Type::Down || !g.ctrl || local.x < kHeaderW || local.y < top()) return false;
            mBox = Box::Pending;
            mBoxA = mBoxB = xToBeat(local.x);
            mBoxAY = mBoxBY = local.y - top() + mScrollY.value();
            mBoxAdd = g.shift;
            return true;
        }
        switch (g.type)
        {
        case Gesture::Type::DragStart:
            mBox = Box::Drawing;
            mBoxBase = mSelection;
            mBoxAmt.set(1.0); // it grows from the press with the pointer: the pointer is the animation
            [[fallthrough]];
        case Gesture::Type::Drag:
            if (mBox == Box::Drawing) boxTo(local);
            return true;
        case Gesture::Type::Up:
        case Gesture::Type::Drop:
            if (mBox == Box::Pending) { mBox = Box::None; return false; } // a click: what it does is the click's
            boxTo(local);
            mBox = Box::None;
            mBoxAmt.animateTo(0.0, motion::kHoverMs, Easing::EaseOutCubic, mNowMs); // let go: the box fades, the selection stays lit
            return true;
        case Gesture::Type::Click:
        case Gesture::Type::DoubleClick:
        case Gesture::Type::RightClick:
            mBox = Box::None;
            return false;
        default:
            return false; // a hover before the drag starts, the wheel while it is drawn: the box stays
        }
    }

    void Timeline::setDropHint(bool on, double beat, int row, const std::string &label)
    {
        if (on != mDropOn) mDropAmt.animateTo(on ? 1.0 : 0.0, motion::kHoverMs, Easing::EaseOutCubic, mNowMs);
        mDropOn = on;
        if (on)
        {
            mDropBeat = beat;
            mDropRow = row;
            mDropLabel = label;
        }
    }

    void Timeline::layout()
    {
        const double viewW = std::max(0.0, width.value() - kHeaderW);
        // while a zoom eases about the pointer the content is as wide as the WIDER of the drawn and the target zoom, so
        // the scroll derived from the eased zoom is never clamped short mid-way (R-UI-33)
        const double ppb = mZoomAnchored ? std::max(mPpbTarget, mPpb.value()) : mPpbTarget;
        mScrollX.setExtent(kHeaderW, viewW, std::max(viewW, (mLength + 4.0 * mBeatsPerBar) * ppb));
        mScrollY.setExtent(top(), std::max(0.0, height.value() - top()), (mRows.size() + 1) * kRowH);
    }

    bool Timeline::wantsFrames() const
    {
        if (mZoomAnchored || mPpb.isAnimating() || (mRuler == RulerDrag::Scrub && mScrubX >= 0.0)) return true;
        if (std::fabs(mScrollX.value() - mScrollX.target()) > 0.01) return true;
        for (const auto &kv : mPeaks)
            if (kv.second.a.isAnimating()) return true;
        if (filePeaks)
            for (const auto &l : mLive)
                if (!l.gone && l.v.c.kind == "audio" && !l.v.c.src.empty() && !l.v.c.offline && !mPeaks.count(l.v.c.src))
                {
                    const Rect r = clipRect(l.v.c.id);
                    if (r.right() >= kHeaderW && r.x <= width.value() && r.w >= 1.0) return true; // a waveform still to ask
                }
        return false;
    }

    double Timeline::waveAmount(const std::string &src) const
    {
        const auto it = mPeaks.find(src);
        return it != mPeaks.end() && it->second.ok ? it->second.a.value() : 0.0;
    }

    void Timeline::askPeaks(double nowMs)
    {
        // R-UI-34: the audio clips on screen whose file has not been asked — a couple a frame, so opening a song of many
        // long files never stalls one frame; each waveform fades in as it arrives
        int asks = 0;
        const double W = width.value();
        for (const auto &l : mLive)
        {
            if (l.gone || l.v.c.kind != "audio" || l.v.c.src.empty() || l.v.c.offline || mPeaks.count(l.v.c.src)) continue;
            if (asks >= kPeaksAsksPerFrame || !filePeaks) break;
            const Rect r = clipRect(l.v.c.id);
            if (r.right() < kHeaderW || r.x > W || r.w < 1.0) continue;
            Peaks &pk = mPeaks[l.v.c.src];
            pk.ok = filePeaks(l.v.c.src, pk.p, pk.perSecond) && pk.p && !pk.p->empty() && pk.perSecond > 0.0;
            if (pk.ok) pk.a.animateTo(1.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs);
            ++asks;
        }
        for (auto &kv : mPeaks) kv.second.a.update(nowMs);
    }

    void Timeline::paintWave(IRenderTarget &t, const ClipView &v, const Rect &r, double a, double len) const
    {
        // R-UI-34: the file's peaks over the span the clip plays — in → out across its length (so a warped clip and the
        // tempo map come for free), reversed backwards, a loop repeating its span — scaled by its gain
        const auto it = mPeaks.find(v.c.src);
        if (it == mPeaks.end() || !it->second.ok || len <= 0.0) return;
        const Peaks &pk = it->second;
        const double wa = pk.a.value() * a;
        const double top = r.y + 17.0, bot = r.bottom() - 3.0, mid = 0.5 * (top + bot), half = 0.5 * (bot - top);
        if (wa <= 0.001 || half < 2.0) return;
        const std::vector<float> &p = *pk.p;
        const double fileS = (double)p.size() / pk.perSecond, ppb = mPpb.value();
        const double in = std::clamp(v.c.in, 0.0, fileS), out = v.c.out > in ? std::min(v.c.out, fileS) : fileS;
        const double span = out - in;
        if (span <= 0.0) return;
        const double songBpm = mModelRef && mModelRef->bpm > 0 ? mModelRef->bpm : 120.0;
        const double sPerBeat = v.c.loop ? (v.c.warp && v.c.bpm > 0 ? 60.0 / v.c.bpm : 60.0 / songBpm) : span / len;
        auto secsAt = [&](double beat) {
            double d = beat * sPerBeat;
            if (v.c.loop) d = std::fmod(std::max(0.0, d), span);
            d = std::clamp(d, 0.0, span);
            return v.c.reverse ? out - d : in + d;
        };
        const double gain = std::min(4.0, std::pow(10.0, v.c.gain / 20.0));
        const double x0 = std::max(r.x, kHeaderW), x1 = std::min(r.right(), width.value());
        t.setStroke(fade(palette::foreground(), 0.42 * wa), 1.0);
        t.beginPath();
        for (double x = std::floor(x0) + 0.5; x < x1; x += 1.0)
        {
            const double s0 = secsAt((x - 0.5 - r.x) / ppb), s1 = secsAt((x + 0.5 - r.x) / ppb);
            long long i0 = (long long)std::floor(std::min(s0, s1) * pk.perSecond), i1 = (long long)std::ceil(std::max(s0, s1) * pk.perSecond);
            i0 = std::clamp<long long>(i0, 0, (long long)p.size() - 1);
            i1 = std::clamp<long long>(std::max(i1, i0 + 1), 1, (long long)p.size());
            const long long stride = std::max<long long>(1, (i1 - i0) / 64); // far out: a sample of the buckets, never thousands a pixel
            float m = 0.0f;
            for (long long i = i0; i < i1; i += stride) m = std::max(m, p[(size_t)i]);
            const double h = std::max(0.5, half * std::min(1.0, m * gain));
            t.moveTo(x, mid - h);
            t.lineTo(x, mid + h);
        }
        t.strokePath();
    }

    void Timeline::edgeSlide(double nowMs)
    {
        // R-TIME-9 (a): a scrub held near an edge slides the view, deeper faster, the playhead kept under the pointer
        const double dt = mEdgeLastMs < 0.0 ? 16.0 : std::clamp(nowMs - mEdgeLastMs, 0.0, 50.0);
        mEdgeLastMs = nowMs;
        const double W = width.value(), viewW = W - kHeaderW;
        if (viewW <= 0.0) return;
        if (mRuler == RulerDrag::Scrub && mScrubX >= 0.0)
        {
            double depth = 0.0;
            if (mScrubX > W - kEdgeZone) depth = std::min(1.0, (mScrubX - (W - kEdgeZone)) / kEdgeZone);
            else if (mScrubX < kHeaderW + kEdgeZone) depth = -std::min(1.0, (kHeaderW + kEdgeZone - mScrubX) / kEdgeZone);
            if (depth != 0.0 && mScrollX.scrollable())
            {
                mScrollX.follow(mScrollX.value() + depth * kEdgeSpeed * dt); // the pointer holds it: no tween of its own
                mScrubBeat = snap(xToBeat(std::clamp(mScrubX, kHeaderW, W)));
                if (mScrubBeat != mScrubSent && onCommand)
                {
                    mScrubSent = mScrubBeat;
                    onCommand("transport seek " + beats(mScrubBeat));
                }
            }
            return;
        }
        // (b) playing: a playhead in view that reaches 85 % of it slides the view (eased) so it sits at 20 %; one the
        // user scrolled away from (outside the view) is left alone
        if (!mPlaying || mZoomAnchored || mRuler != RulerDrag::None) return;
        const double x = mPlayhead.value() * mPpb.value() - mScrollX.target();
        if (x >= 0.0 && x < viewW && x > kFollowAt * viewW) mScrollX.scrollBy(x - kFollowTo * viewW);
    }

    void Timeline::advance(double nowMs)
    {
        mNowMs = nowMs;
        if (!mInit) { mPlayhead.set(mPosition); mInit = true; }
        if (mRuler == RulerDrag::Scrub) mPlayhead.set(mScrubBeat); // the pointer is the animation (R-TIME-6)
        else if (mPlaying) mPlayhead.set(mPosition); // continuous: it follows the audio, not a tween
        else if (std::fabs(mPlayhead.value() - mPosition) > 1e-6 && !mPlayhead.isAnimating())
            mPlayhead.animateTo(mPosition, 140.0, Easing::EaseOutCubic, nowMs); // a seek eases
        mPlayhead.update(nowMs);
        // R-TIME-7: the cue's mark — where Stop takes the time bar back — fades in with the play and out with it
        if (mPlaying != mCueShown)
        {
            mCueAmt.animateTo(mPlaying ? 1.0 : 0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs);
            mCueShown = mPlaying;
        }
        mCueAmt.update(nowMs);
        mPpb.update(nowMs);
        // the snap step follows the EASED zoom; its name on the ruler cross-fades when it changes (§1)
        if (const std::string name = stepName(snapStep(), mBeatsPerBar); mStepNames.empty() || mStepNames.back().text != name)
        {
            const bool first = mStepNames.empty(); // nowhere to travel from: placed
            for (auto &n : mStepNames)
                if (!n.out)
                {
                    n.out = true;
                    n.a.animateTo(0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs);
                }
            mStepNames.push_back(StepName{name});
            if (first) mStepNames.back().a.set(1.0);
            else mStepNames.back().a.animateTo(1.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs);
        }
        for (auto &n : mStepNames) n.a.update(nowMs);
        mStepNames.erase(std::remove_if(mStepNames.begin(), mStepNames.end(), [](const StepName &n) { return n.out && !n.a.isAnimating() && n.a.value() <= 0.001; }),
                         mStepNames.end());
        for (const auto &row : mRows)
        {
            if (row.lane.empty()) continue;
            TrackLive &tk = mTracks[row.lane];
            const bool want = !row.strip.empty();
            if (!row.sub.empty()) tk.sub = row.sub;
            tk.line.set(tk.sub);
            tk.line.advance(nowMs);
            if (!tk.placed)
            {
                tk.amt.set(want ? 1.0 : 0.0); // nowhere to travel from: placed
                tk.want = want;
                tk.placed = true;
            }
            else if (want != tk.want)
            {
                tk.want = want;
                tk.amt.animateTo(want ? 1.0 : 0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs);
            }
            tk.amt.update(nowMs);
        }
        // R-MIDI-2: an instrument track's arm light, eased on and off
        for (const auto &row : mRows)
        {
            if (row.strip.empty()) continue;
            const double want = row.strip == mArmed ? 1.0 : 0.0;
            auto it = mArm.find(row.strip);
            if (it == mArm.end()) { mArm[row.strip].set(want); mArmLast[row.strip] = want; continue; }
            if (mArmLast[row.strip] != want) { it->second.animateTo(want, motion::kSelectMs, Easing::EaseOutCubic, nowMs); mArmLast[row.strip] = want; }
            it->second.update(nowMs);
        }
        // R-REC-4: the chosen line's header, lit and let go eased
        for (const auto &row : mRows)
        {
            if (row.strip.empty()) continue;
            const double want = row.strip == mChosen ? 1.0 : 0.0;
            auto it = mChosenLive.find(row.strip);
            if (it == mChosenLive.end()) { mChosenLive[row.strip].set(want); mChosenWant[row.strip] = want; continue; }
            if (mChosenWant[row.strip] != want) { it->second.animateTo(want, motion::kSelectMs, Easing::EaseOutCubic, nowMs); mChosenWant[row.strip] = want; }
            it->second.update(nowMs);
        }
        // R-LANE-4: a strip's mute and solo lights in its header, eased on and off whoever changed them
        for (int i = 0; i < (int)mRows.size(); ++i)
        {
            const std::string id = rowStrip(i);
            if (id.empty()) continue;
            const auto ms = mMuteSolo.find(id);
            const bool m = ms != mMuteSolo.end() && ms->second.first, so = ms != mMuteSolo.end() && ms->second.second;
            MsLive &l = mMs[id];
            if (!l.placed) { l.mute.set(m ? 1.0 : 0.0); l.solo.set(so ? 1.0 : 0.0); l.m = m; l.s = so; l.placed = true; } // first seen: placed
            if (l.m != m) { l.mute.animateTo(m ? 1.0 : 0.0, motion::kSelectMs, Easing::EaseOutCubic, nowMs); l.m = m; }
            if (l.s != so) { l.solo.animateTo(so ? 1.0 : 0.0, motion::kSelectMs, Easing::EaseOutCubic, nowMs); l.s = so; }
            l.mute.update(nowMs);
            l.solo.update(nowMs);
        }
        if (!isHovered()) mMsHover.clear();
        mMsHover.advance(nowMs);
        mBoxAmt.update(nowMs);
        mDropAmt.update(nowMs);
        // the loop region: appears and goes with a fade; moved by anyone it eases there (§1)
        {
            const bool on = mLoopTo > mLoopFrom;
            if (!mLoopInit)
            {
                mLoopA.set(mLoopFrom);
                mLoopB.set(mLoopTo);
                mLoopAmt.set(on ? 1.0 : 0.0);
                mLoopALast = mLoopFrom;
                mLoopBLast = mLoopTo;
                mLoopOnLast = on;
                mLoopInit = true;
            }
            if (on != mLoopOnLast)
            {
                mLoopAmt.animateTo(on ? 1.0 : 0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs);
                mLoopOnLast = on;
            }
            if (on && (mLoopFrom != mLoopALast || mLoopTo != mLoopBLast))
            {
                if (mLoopAmt.value() <= 0.001)
                {
                    // from nothing: it fades in where it is — there is nowhere to travel from
                    mLoopA.set(mLoopFrom);
                    mLoopB.set(mLoopTo);
                }
                else
                {
                    mLoopA.animateTo(mLoopFrom, motion::kCatchUpMs, Easing::EaseOutCubic, nowMs);
                    mLoopB.animateTo(mLoopTo, motion::kCatchUpMs, Easing::EaseOutCubic, nowMs);
                }
                mLoopALast = mLoopFrom;
                mLoopBLast = mLoopTo;
            }
            mLoopA.update(nowMs);
            mLoopB.update(nowMs);
            mLoopAmt.update(nowMs);
        }
        for (auto &kv : mAutos)
        {
            AutoLive &l = kv.second;
            if (!l.placed || !mEver) { l.from = l.to; l.t.set(1.0); l.placed = true; l.changed = false; }
            else if (l.changed)
            {
                // a curve the model changed eases there: point by point, or (a point more or fewer) cross-faded
                l.from = l.shownBefore;
                l.t.set(0.0);
                l.t.animateTo(1.0, motion::kCatchUpMs, Easing::EaseOutCubic, nowMs);
                l.changed = false;
            }
            l.t.update(nowMs);
        }
        advanceAuto(nowMs); // a click's point waiting out the double-click (R-AUTO-11)
        advanceChords(nowMs);  // R-ASSIST-1: before the picture's row — it moves down under the band
        advanceVideo(nowMs);   // R-VIDEO-1: before the markers — the lanes' top moves with its row
        advanceMarkers(nowMs); // R-ARR-1
        advanceTempos(nowMs);  // R-TEMPO-1
        advanceTakes(nowMs);   // R-REC-2
        {
            // R-REC-1: the punch — present or not, eased; its ends travel when it moves (from where they ARE)
            const bool on = mPunchTo > mPunchFrom;
            if (!mPunchInit)
            {
                mPunchA.set(mPunchFrom);
                mPunchB.set(mPunchTo);
                mPunchAmt.set(on ? 1.0 : 0.0);
                mPunchALast = mPunchFrom;
                mPunchBLast = mPunchTo;
                mPunchOnLast = on;
                mPunchInit = true;
            }
            if (on != mPunchOnLast) { mPunchAmt.animateTo(on ? 1.0 : 0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs); mPunchOnLast = on; }
            if (on && (mPunchFrom != mPunchALast || mPunchTo != mPunchBLast))
            {
                if (mPunchAmt.value() <= 0.001) { mPunchA.set(mPunchFrom); mPunchB.set(mPunchTo); } // appearing: nowhere to travel from
                else { mPunchA.animateTo(mPunchFrom, motion::kCatchUpMs, Easing::EaseOutCubic, nowMs); mPunchB.animateTo(mPunchTo, motion::kCatchUpMs, Easing::EaseOutCubic, nowMs); }
                mPunchALast = mPunchFrom;
                mPunchBLast = mPunchTo;
            }
            mPunchA.update(nowMs);
            mPunchB.update(nowMs);
            mPunchAmt.update(nowMs);
        }
        for (const auto &r : mRows) // R-ARR-3: a group's chevron turns, eased, as it folds and opens
        {
            if (r.group.empty()) continue;
            const double want = r.folded ? 1.0 : 0.0;
            auto &turn = mGroupTurn[r.group];
            const auto last = mGroupTurnLast.find(r.group);
            if (last == mGroupTurnLast.end()) turn.set(want);
            else if (last->second != want) turn.animateTo(want, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs);
            mGroupTurnLast[r.group] = want;
        }
        for (auto &g : mGroupTurn) g.second.update(nowMs);
        const bool fadeIn = mEver && !reducedMotion();
        mRowMotion.advance(nowMs);
        {
            // R-CLIP-9: Shift pressed or let go mid-drag eases between a move and a copy
            const double cw = mDragging && mDropCopy ? 1.0 : 0.0;
            if (cw != mCopyLast) { mCopyAmt.animateTo(cw, motion::kHoverMs, Easing::EaseOutCubic, nowMs); mCopyLast = cw; }
            mCopyAmt.update(nowMs);
        }
        for (auto &l : mLive)
        {
            const double aWant = l.gone ? 0.0 : 1.0;
            if (!l.placed)
            {
                l.at.set(l.atTarget);
                l.row.set(l.rowTarget);
                l.len.set(l.lenTarget);
                l.lenLast = l.lenTarget;
                l.atLast = l.atTarget;
                l.rowLast = l.rowTarget;
                l.off.set(l.v.bandOff);
                l.frac.set(l.v.bandFrac);
                l.offLast = l.v.bandOff;
                l.fracLast = l.v.bandFrac;
                placeClipEdit(l);
                const bool instant = mInstantClips.erase(l.v.c.id) > 0; // a Shift-drop: the pointer already showed it there
                l.alpha.set(fadeIn && !instant ? 0.0 : 1.0);
                l.aLast = l.alpha.value();
                l.hueFrom = l.hueTo = l.v.colour == kAutoHue ? palette::primary() : surface::track(l.v.colour);
                l.hueLast = l.v.colour;
                l.placed = true;
            }
            if (l.v.colour != l.hueLast)
            {
                l.hueFrom = lerpColor(l.hueFrom, l.hueTo, l.hueT.value());
                l.hueTo = l.v.colour == kAutoHue ? palette::primary() : surface::track(l.v.colour);
                l.hueT.set(0.0);
                l.hueT.animateTo(1.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs);
                l.hueLast = l.v.colour;
            }
            l.hueT.update(nowMs);
            // the same 200 ms ease as the rows, so a clip and its lane travel together
            if (l.atTarget != l.atLast) { l.at.animateTo(l.atTarget, motion::kSelectMs, Easing::EaseOutCubic, nowMs); l.atLast = l.atTarget; }
            if (l.rowTarget != l.rowLast) { l.row.animateTo(l.rowTarget, motion::kSelectMs, Easing::EaseOutCubic, nowMs); l.rowLast = l.rowTarget; }
            if (l.lenTarget != l.lenLast) { l.len.animateTo(l.lenTarget, motion::kSelectMs, Easing::EaseOutCubic, nowMs); l.lenLast = l.lenTarget; }
            l.len.update(nowMs);
            if (l.v.bandOff != l.offLast) { l.off.animateTo(l.v.bandOff, motion::kSelectMs, Easing::EaseOutCubic, nowMs); l.offLast = l.v.bandOff; }
            if (l.v.bandFrac != l.fracLast) { l.frac.animateTo(l.v.bandFrac, motion::kSelectMs, Easing::EaseOutCubic, nowMs); l.fracLast = l.v.bandFrac; }
            l.off.update(nowMs);
            l.frac.update(nowMs);
            advanceClipEdit(l, nowMs); // R-EDIT-1: fades, gain, reversed — eased
            if (aWant != l.aLast) { l.alpha.animateTo(aWant, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs); l.aLast = aWant; }
            // R-CLIP-11: its ring, eased in as it joins the selection and out as it leaves (or goes)
            const double sw = !l.gone && mSelection.count(l.v.c.id) ? 1.0 : 0.0;
            if (sw != l.selLast) { l.sel.animateTo(sw, motion::kSelectMs, Easing::EaseOutCubic, nowMs); l.selLast = sw; }
            l.sel.update(nowMs);
            l.at.update(nowMs);
            l.row.update(nowMs);
            l.alpha.update(nowMs);
        }
        mLive.erase(std::remove_if(mLive.begin(), mLive.end(), [](const ClipLive &l) { return l.gone && !l.alpha.isAnimating() && l.alpha.value() <= 0.001; }),
                    mLive.end());
        auto stripeColour = [](int c) { return c >= 0 ? surface::track(c) : palette::whiteAlpha(0.12); };
        for (auto &kv : mStripes)
        {
            Stripe &st = kv.second;
            if (!st.placed || !mEver) { st.from = st.to = stripeColour(st.want); st.last = st.want; st.t.set(1.0); st.placed = true; }
            else if (st.want != st.last)
            {
                st.from = lerpColor(st.from, st.to, st.t.value());
                st.to = stripeColour(st.want);
                st.last = st.want;
                st.t.set(0.0);
                st.t.animateTo(1.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs);
            }
            st.t.update(nowMs);
        }
        const double emptyWant = mRows.empty() ? 1.0 : 0.0;
        if (!mEmptyInit) { mEmptyAmt.set(emptyWant); mEmptyLast = emptyWant; mEmptyInit = true; }
        else if (emptyWant != mEmptyLast) { mEmptyAmt.animateTo(emptyWant, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs); mEmptyLast = emptyWant; }
        mEmptyAmt.update(nowMs);
        {
            // R-UI-17: the sideways thumb is there only while the song is wider than the view — fading in and out
            const bool want = mScrollX.scrollable();
            if (!mHBarInit) { mHBarAmt.set(want ? 1.0 : 0.0); mHBarWant = want; mHBarInit = true; }
            else if (want != mHBarWant) { mHBarAmt.animateTo(want ? 1.0 : 0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs); mHBarWant = want; }
            mHBarAmt.update(nowMs);
        }
        if (!isHovered()) mEmptyOver = false; // R-UI-16: the button's hover, eased
        if (mEmptyOver != mEmptyOverLast) { mEmptyHover.animateTo(mEmptyOver ? 1.0 : 0.0, motion::kHoverMs, Easing::EaseOutCubic, nowMs); mEmptyOverLast = mEmptyOver; }
        mEmptyHover.update(nowMs);
        if (mBound) mEver = true;
        mScrollX.advance(nowMs);
        if (mZoomAnchored)
        {
            // R-UI-33: the scroll follows the eased zoom, the anchor beat held under the pointer
            layout();
            mScrollX.follow(mZoomAnchorBeat * mPpb.value() - (mZoomAnchorX - kHeaderW));
            if (!mPpb.isAnimating()) { mZoomAnchored = false; layout(); }
        }
        edgeSlide(nowMs);
        askPeaks(nowMs);
        mScrollY.advance(nowMs);
        if (!isHovered()) mHover.clear();
        mHover.advance(nowMs);
        Segment::advance(nowMs);
    }

    void Timeline::loopSpan(double &a, double &b) const
    {
        if (mLoopDragging) { a = std::min(mLoopGrab, mLoopLive); b = std::max(mLoopGrab, mLoopLive); return; }
        if (braceDragging()) { a = mBraceA; b = mBraceB; return; } // the pointer's (R-TIME-6)
        a = mLoopA.value();
        b = mLoopB.value();
    }

    Rect Timeline::loopRect() const
    {
        if (!mLoopDragging && !braceDragging() && mLoopAmt.value() <= 0.001) return Rect{};
        double a, b;
        loopSpan(a, b);
        return Rect{beatToX(a), kRulerH - 7.0, std::max(0.0, beatToX(b) - beatToX(a)), 5.0};
    }

    bool Timeline::loopGesture(const Gesture &g, const Point &local)
    {
        // R-EDM-7: Shift-drag on the ruler sets the loop — the brace is the pointer's while held, ONE
        // `transport loop` on release, where it was let go; a click inside the brace clears it
        switch (g.type)
        {
        case Gesture::Type::Down:
            if (!rulerRect().contains(local) || !g.shift) return false;
            mLoopDragging = true;
            mLoopGrab = mLoopLive = snap(xToBeat(local.x));
            return true;
        case Gesture::Type::DragStart:
        case Gesture::Type::Drag:
            if (!mLoopDragging) return false;
            mLoopLive = snap(xToBeat(local.x));
            return true;
        case Gesture::Type::Up:
        case Gesture::Type::Drop:
        {
            if (!mLoopDragging) return false;
            double a, b;
            loopSpan(a, b);
            mLoopDragging = false;
            if (b - a < 0.5 / kPpq) return true; // a Shift-click (both ends on one line): no region
            mLoopA.set(a);
            mLoopB.set(b);
            mLoopAmt.set(1.0);
            mLoopALast = a;
            mLoopBLast = b;
            mLoopOnLast = true;
            if (onCommand) onCommand("transport loop " + beats(a) + " " + beats(b));
            return true;
        }
        case Gesture::Type::Click:
        {
            if (!rulerRect().contains(local) || g.shift) return g.shift && rulerRect().contains(local);
            const Rect br = loopRect();
            if (br.w > 0 && local.x >= br.x && local.x <= br.right() && mLoopTo > mLoopFrom)
            {
                if (onCommand) onCommand("transport loop off");
                return true;
            }
            return false; // outside the brace: the ruler's own click (a seek)
        }
        default:
            return false;
        }
    }

    void Timeline::openDevices(int ri, Point world)
    {
        // R-REC-3: the machine's inputs as connected now — one picked is ONE `settings set port.<name>=…` line (the
        // machine's, never the song's); System default takes the port's own device away
        if (ri < 0 || ri >= (int)mRows.size() || mRows[(size_t)ri].port.empty() || !onMenu) return;
        const std::string port = mRows[(size_t)ri].port;
        const auto own = mPortOwnDevice.find(port);
        const std::string now = own == mPortOwnDevice.end() ? std::string() : own->second, dot = "  \xC2\xB7 " + say("now");
        std::vector<cosmo_v2::ContextMenu::Item> items = {{say("System default") + (now.empty() ? dot : std::string()), [this, port] { if (onCommand) onCommand("settings set " + q("port." + port + "=")); }}};
        const std::vector<solaris::DeviceInfo> devs = onDevices ? onDevices() : std::vector<solaris::DeviceInfo>{};
        for (const auto &d : devs)
            if (d.dir == "in")
                items.push_back({(d.name.empty() ? d.id : d.name) + (d.id == now ? dot : std::string()), [this, port, dev = d.id] { if (onCommand) onCommand("settings set " + q("port." + port + "=" + dev + ":0")); }});
        onMenu(std::move(items), world);
    }

    bool Timeline::newClipOn(const Point &local)
    {
        // R-CLIP-6: a one-bar MIDI clip on the instrument's track under the pointer, on the snap step — ONE
        // `clip add`, the track's instrument implied, a new empty pattern for it
        if (local.x < kHeaderW || local.y < top() || !onCommand) return false;
        const int ri = rowAt(local.y);
        if (ri < 0 || ri >= (int)mRows.size() || mRows[(size_t)ri].strip.empty() || !mRows[(size_t)ri].port.empty()) return false; // R-REC-3: an input's track holds audio
        onCommand("clip add --lane " + q(mRows[(size_t)ri].lane) + " --at " + beats(snap(xToBeat(local.x))) + " --length " + beats((double)mBeatsPerBar));
        return true;
    }

    bool Timeline::rulerGesture(const Gesture &g, const Point &local)
    {
        // R-TIME-6: a drag on the ruler. A press waits — a click is still the seek (R-TIME-5) or clears the
        // loop (R-EDM-7) — and the drag decides once, by where it began: on the brace's end or body (its
        // lower half) it moves the loop, ONE `transport loop` on release; anywhere else the playhead is the
        // pointer's, on the grid you see, with a seek at each new line (as a fader sends each step) so a
        // playing song is heard from there. A Shift-drag is the loop's own (loopGesture).
        switch (g.type)
        {
        case Gesture::Type::Down:
        {
            mRuler = RulerDrag::None;
            if (!rulerRect().contains(local) || g.shift) return false;
            mRuler = RulerDrag::Pending;
            mRulerDownBeat = xToBeat(local.x);
            mPressClip.clear();
            mRulerZone = RulerDrag::Scrub;
            const Rect br = loopRect();
            if (br.w > 0 && mLoopTo > mLoopFrom && local.y >= kMarkH + (kRulerH - kMarkH) * 0.5) // the bars' band's lower half
            {
                if (std::fabs(local.x - br.x) <= kBraceGrip) mRulerZone = RulerDrag::LoopFrom;
                else if (std::fabs(local.x - br.right()) <= kBraceGrip) mRulerZone = RulerDrag::LoopTo;
                else if (local.x > br.x && local.x < br.right()) mRulerZone = RulerDrag::LoopBody;
            }
            return true;
        }
        case Gesture::Type::DragStart:
            if (mRuler != RulerDrag::Pending) return mRuler != RulerDrag::None;
            mRuler = mRulerZone;
            if (mRuler == RulerDrag::Scrub) mScrubSent = -1.0;
            else
            {
                mBraceA0 = mBraceA = mLoopFrom;
                mBraceB0 = mBraceB = mLoopTo;
            }
            [[fallthrough]];
        case Gesture::Type::Drag:
        {
            if (mRuler == RulerDrag::None || mRuler == RulerDrag::Pending) return false;
            const double beat = xToBeat(local.x);
            if (mRuler == RulerDrag::Scrub)
            {
                mScrubX = local.x; // R-TIME-9: an edge held slides the view (edgeSlide)
                mScrubBeat = snap(beat);
                if (mScrubBeat != mScrubSent && onCommand)
                {
                    mScrubSent = mScrubBeat;
                    onCommand("transport seek " + beats(mScrubBeat));
                }
                return true;
            }
            // the brace: moved by its body (its length kept), resized by an end — never shorter than a step
            const double d = beat - mRulerDownBeat, minLen = std::max(snapStep(), 1.0 / kPpq);
            if (mRuler == RulerDrag::LoopBody)
            {
                mBraceA = snap(mBraceA0 + d);
                mBraceB = mBraceA + (mBraceB0 - mBraceA0);
            }
            else if (mRuler == RulerDrag::LoopFrom) mBraceA = std::min(snap(mBraceA0 + d), mBraceB0 - minLen);
            else mBraceB = std::max(snap(mBraceB0 + d), mBraceA0 + minLen);
            return true;
        }
        case Gesture::Type::Up:
        case Gesture::Type::Drop:
        {
            const RulerDrag was = mRuler;
            mRuler = RulerDrag::None;
            if (was == RulerDrag::None || was == RulerDrag::Pending) return false; // a click: the seek, or clearing the loop
            if (was == RulerDrag::Scrub)
            {
                mScrubX = -1.0;
                mEdgeLastMs = -1.0;
                mPlayhead.set(mScrubBeat); // where it was let go — the pointer was the animation
                if (mScrubBeat != mScrubSent && onCommand) onCommand("transport seek " + beats(mScrubBeat));
                return true;
            }
            // the brace stays where it was let go, then the one line; a refusal eases it home
            mLoopA.set(mBraceA);
            mLoopB.set(mBraceB);
            mLoopAmt.set(1.0);
            mLoopALast = mBraceA;
            mLoopBLast = mBraceB;
            mLoopOnLast = true;
            if ((mBraceA != mBraceA0 || mBraceB != mBraceB0) && onCommand)
                onCommand("transport loop " + beats(mBraceA) + " " + beats(mBraceB));
            return true;
        }
        case Gesture::Type::Click:
            mRuler = RulerDrag::None;
            return false;
        default:
            return false;
        }
    }

    bool Timeline::handleGesture(const Gesture &g, const Point &local)
    {
        if (boxGesture(g, local)) return true;   // a box drawn to select clips (R-CLIP-11)
        if (videoGesture(g, local)) return true; // the picture's span, dragged (R-VIDEO-1)
        if (autoGesture(g, local)) return true; // an automation row's curve and points (R-AUTO-6)
        if (takeGesture(g, local)) return true; // a take's row: a range of it into the comp (R-REC-2)
        if (clipEditGesture(g, local)) return true; // an audio clip's fade handles and gain line (R-EDIT-1)
        if (tempoGesture(g, local)) return true;  // a tempo change's flag on the ruler's band (R-TEMPO-1)
        if (markerGesture(g, local)) return true; // a marker's flag on the ruler's band (R-ARR-1)
        if (rulerGesture(g, local)) return true; // the ruler dragged: the playhead, the loop's brace (R-TIME-6)
        if (loopGesture(g, local)) return true; // the loop region on the ruler (R-EDM-7)
        switch (g.type)
        {
        case Gesture::Type::Move:
        {
            mEmptyOver = mEmptyAmt.value() > 0.5 && emptyButtonRect().contains(local); // R-UI-16
            {
                int over = -1; // R-LANE-4: the header's M / S under the pointer
                if (local.x < kHeaderW && local.y >= top())
                    for (int i = 0; i < (int)mRows.size() && over < 0; ++i)
                    {
                        if (muteRect(i).contains(local)) over = i * 2;
                        else if (soloRect(i).contains(local)) over = i * 2 + 1;
                    }
                mMsHover.setHovered(over);
            }
            const std::string id = clipAt(local);
            int h = -1;
            for (size_t i = 0; i < mClips.size(); ++i)
                if (mClips[i].c.id == id) h = (int)i;
            mHover.setHovered(h);
            return true;
        }
        case Gesture::Type::Down:
            mPressClip = clipAt(local);
            mEdgeClip.clear();
            if (!mPressClip.empty())
            {
                // R-CLIP-7: on its right edge the press takes the clip's END, not the clip
                const Rect r = clipRect(mPressClip);
                mTrimLeft = false;
                if (local.x >= r.right() - kEdgeGrip && r.w > 3.0 * kEdgeGrip) { mEdgeClip = mPressClip; mPressClip.clear(); }
                // R-CLIP-12 (user request 2026-12-04: "automation, clip, midi … should be able to shrink from left side"):
                // on its LEFT edge the press takes the clip's START
                else if (local.x <= r.x + kEdgeGrip && r.w > 3.0 * kEdgeGrip) { mEdgeClip = mPressClip; mPressClip.clear(); mTrimLeft = true; }
            }
            if (const ClipLive *l = live(mPressClip)) mGrab = xToBeat(local.x) - l->at.value(); // where it is DRAWN: a drag never teleports
            mDragGroup.clear(); // R-ARR-3: a clip on a folded group's row carries the group's clips
            mDragGroupClips.clear();
            for (const auto &v : mClips)
                if (v.c.id == mPressClip && v.row >= 0 && v.row < (int)mRows.size() && mRows[(size_t)v.row].folded)
                {
                    mDragGroup = mRows[(size_t)v.row].group;
                    for (const auto &o : mClips)
                        if (o.row == v.row) mDragGroupClips.push_back(o.c.id);
                }
            // R-CLIP-11: a clip of a selection of several carries the selection; a press on empty space may draw a box
            if (mDragGroupClips.empty() && !mPressClip.empty() && mSelection.size() > 1 && mSelection.count(mPressClip))
                for (const auto &v : mClips)
                    if (mSelection.count(v.c.id)) mDragGroupClips.push_back(v.c.id);
            if (mPressClip.empty() && mEdgeClip.empty() && local.x >= kHeaderW && local.y >= top())
            {
                mBox = Box::Pending;
                mBoxA = mBoxB = xToBeat(local.x);
                mBoxAY = mBoxBY = local.y - top() + mScrollY.value();
                mBoxAdd = g.shift;
            }
            return true;
        case Gesture::Type::DragStart:
            if (!mEdgeClip.empty())
            {
                if (const ClipLive *l = live(mEdgeClip))
                {
                    mResizeLen = liveLength(*l);
                    mTrimStart = l->atTarget;
                    mTrimEnd = l->atTarget + mResizeLen;
                }
                mResizeGroup.clear();
                if (!mTrimLeft && mSelection.count(mEdgeClip) && mSelection.size() > 1)
                {
                    // R-CLIP-13: a selected clip's end — the selection stays, every clip in it follows
                    for (const auto &l : mLive)
                        if (!l.gone && mSelection.count(l.v.c.id)) mResizeGroup[l.v.c.id] = liveLength(l);
                    mSelected = mEdgeClip;
                }
                mResizing = true;
                if (mResizeGroup.empty()) selectClip(mEdgeClip);
            }
            if (!mPressClip.empty())
            {
                mDragging = true;
                mCopyLatch = false; // R-CLIP-9 amended: Shift seen once in this drag makes it a copy
                if (!mDragGroup.empty() || mDragGroupClips.empty()) selectClip(mPressClip); // a selection carried stays the selection
            }
            [[fallthrough]];
        case Gesture::Type::Drag:
            if (mResizing)
            {
                if (mTrimLeft) // the start on the grid you see, never past the end less one step, never before the song
                {
                    mTrimStart = std::clamp(snap(xToBeat(local.x)), 0.0, mTrimEnd - std::max(snapStep(), 1.0 / kPpq));
                    return true;
                }
                // the end on the grid you see, never shorter than one step of it
                if (const ClipLive *l = live(mEdgeClip))
                    mResizeLen = std::max(std::max(snapStep(), 1.0 / kPpq), snap(xToBeat(local.x)) - l->atTarget);
                return true;
            }
            if (mDragging)
            {
                mCopyLatch |= g.shift; // R-CLIP-9 amended (2026-12-03): pressed once is enough — let go, it is still a copy
                mDropCopy = mCopyLatch && mDragGroup.empty(); // … the drop duplicates (a group's drag never copies)
                mDragBeat = std::max(0.0, snap(xToBeat(local.x) - mGrab));
                int row = rowAt(local.y);
                for (const auto &v : mClips)
                    if (v.c.id == mPressClip && (!mDragGroupClips.empty() || row < 0 || row >= (int)mRows.size() || mRows[(size_t)row].lane.empty())) row = v.row;
                mDragRow = row; // a clip moves between LANES; a strip's own row is not a lane; clips carried together keep theirs
                for (const auto &v : mClips) // carried together: the one in hand where the rest are — none before beat 0
                    if (!mDragGroupClips.empty() && v.c.id == mPressClip) mDragBeat = v.c.at + groupDelta();
            }
            return true;
        case Gesture::Type::Drop:
        case Gesture::Type::Up:
            if (mResizing)
            {
                // where it was let go — the pointer was the animation — then ONE line; a refusal eases it back
                mResizing = false;
                std::string send;
                if (mTrimLeft)
                {
                    // R-CLIP-12: ONE line; where it was let go is where it is drawn until the model comes back
                    for (auto &l : mLive)
                        if (!l.gone && l.v.c.id == mEdgeClip && std::fabs(mTrimStart - l.atTarget) > 1e-9)
                        {
                            l.at.set(mTrimStart);
                            l.atTarget = l.atLast = mTrimStart;
                            l.len.set(mTrimEnd - mTrimStart);
                            l.lenTarget = l.lenLast = mTrimEnd - mTrimStart;
                            l.v = trimmedView(l.v, mTrimStart);
                            send = "clip trim " + l.v.c.id + " --start " + beats(mTrimStart);
                        }
                    mTrimLeft = false;
                    mEdgeClip.clear();
                    if (!send.empty() && onCommand) onCommand(send);
                    return true;
                }
                if (!mResizeGroup.empty())
                {
                    // R-CLIP-13: every selected clip where it was let go, then ONE line for all of them
                    for (auto &l : mLive)
                        if (!l.gone && mResizeGroup.count(l.v.c.id))
                        {
                            const double len = groupResizeLen(l.v.c.id);
                            l.len.set(len);
                            l.lenTarget = l.lenLast = len;
                            if (std::fabs(len - l.v.c.length) > 1e-9) send += " " + l.v.c.id + ".length=" + beats(len);
                        }
                    if (!send.empty()) send = "set" + send;
                    mResizeGroup.clear();
                }
                else
                    for (auto &l : mLive)
                        if (!l.gone && l.v.c.id == mEdgeClip)
                        {
                            l.len.set(mResizeLen);
                            l.lenTarget = l.lenLast = mResizeLen;
                            if (std::fabs(mResizeLen - l.v.c.length) > 1e-9) send = "set " + l.v.c.id + ".length=" + beats(mResizeLen);
                            break;
                        }
                mEdgeClip.clear();
                if (!send.empty() && onCommand) onCommand(send); // after the loop: the model it brings back re-keys mLive
                return true;
            }
            mEdgeClip.clear();
            if (mDragging && !mDragGroupClips.empty())
            {
                // R-ARR-3, R-CLIP-11: the group's (or the selection's) clips where they were let go — the pointer was the
                // animation — then ONE line; a selection let go with Shift held is copied there, the originals staying
                const double d = groupDelta();
                const bool copy = (mCopyLatch || g.shift) && mDragGroup.empty();
                mDragging = false;
                std::string ids;
                for (const auto &id : mDragGroupClips) ids += (ids.empty() ? "" : " ") + id;
                for (auto &l : mLive)
                    if (!copy && !l.gone && std::find(mDragGroupClips.begin(), mDragGroupClips.end(), l.v.c.id) != mDragGroupClips.end())
                    {
                        l.at.set(l.v.c.at + d);
                        l.atTarget = l.atLast = l.v.c.at + d;
                    }
                mDragGroup.clear();
                mDragGroupClips.clear();
                mPressClip.clear();
                if (copy) expectCopy(true); // the copies appear where the pointer left them, selected
                if ((copy || std::fabs(d) > 1e-9) && onCommand) onCommand(std::string(copy ? "clips duplicate \"" : "clips move \"") + ids + "\" --by " + beats(d));
                return true;
            }
            if (mDragging)
            {
                mDragging = false;
                mDropCopy = mCopyLatch || g.shift; // Shift at any moment of the drag
                std::string send;
                bool copy = false;
                for (auto &l : mLive)
                    if (!l.gone && l.v.c.id == mPressClip && mDropCopy)
                    {
                        // R-CLIP-9: Shift held — a copy where it was dropped, ONE line; the original stays where it is
                        const ClipView &v = l.v;
                        send = "clip duplicate " + v.c.id + " --at " + beats(mDragBeat);
                        if (mDragRow != v.row) send += " --lane " + q(mRows[(size_t)mDragRow].lane);
                        copy = true;
                        break;
                    }
                for (auto &l : mLive)
                    if (!copy && !l.gone && l.v.c.id == mPressClip)
                    {
                        const ClipView &v = l.v;
                        std::string line = "clip move " + v.c.id;
                        bool any = false;
                        if (std::fabs(mDragBeat - v.c.at) > 1e-9) { line += " --at " + beats(mDragBeat); any = true; }
                        if (mDragRow != v.row) { line += " --lane " + q(mRows[(size_t)mDragRow].lane); any = true; }
                        // it is where the pointer left it — the pointer was the animation. The model confirms
                        // it there; a refusal puts the old target back and it eases home.
                        l.at.set(mDragBeat);
                        l.row.set(rowY(mDragRow) / kRowH);
                        l.atTarget = l.atLast = mDragBeat;
                        l.rowTarget = l.rowLast = l.row.value();
                        if (any) send = line;
                        break;
                    }
                if (copy) expectCopy(true); // the copy appears where the pointer left it, selected
                if (!send.empty() && onCommand) onCommand(send); // after the loop: the model it brings back re-keys mLive
            }
            mPressClip.clear();
            return true;
        case Gesture::Type::Click:
            if (rulerRect().contains(local))
            {
                if (onCommand) onCommand("transport seek " + beats(snap(xToBeat(local.x)))); // on the grid you see (R-TIME-5)
                return true;
            }
            for (const auto &r : mRows) // R-ARR-3: a group's chevron and name — folded or opened, ONE line
                if (!r.group.empty() && (r.folded || r.groupHead) && groupToggleRect(r.group).contains(local))
                {
                    if (onCommand) onCommand("set " + r.group + ".folded=" + (r.folded ? "off" : "on"));
                    return true;
                }
            if (mEmptyAmt.value() > 0.5 && emptyButtonRect().contains(local))
            {
                // R-UI-16: the empty song's button — its menu drops from under it
                const Rect b = emptyButtonRect();
                const Point at{g.pos.x - local.x + b.x, g.pos.y - local.y + b.bottom() + 2.0};
                if (onMenu) onMenu(instrumentMenu(), at);
                return true;
            }
            for (int i = 0; i < (int)mRows.size() && local.x < kHeaderW && local.y >= top(); ++i)
            {
                // R-LANE-4: a track's M and S — the ONE line the dock's own button sends
                const std::string id = rowStrip(i);
                if (id.empty()) continue;
                const auto ms = mMuteSolo.find(id);
                const bool m = ms != mMuteSolo.end() && ms->second.first, so = ms != mMuteSolo.end() && ms->second.second;
                if (muteRect(i).contains(local)) { if (onCommand) onCommand("set " + id + ".mute=" + (m ? "false" : "true")); return true; }
                if (soloRect(i).contains(local)) { if (onCommand) onCommand("set " + id + ".solo=" + (so ? "false" : "true")); return true; }
            }
            for (int i = 0; i < (int)mRows.size(); ++i)
            {
                // R-MIDI-2: an instrument track's arm button — ONE line, arming it (or disarming it, armed)
                const Rect ar = armRect(i);
                if (ar.w <= 0.0 || !Rect{ar.x - 3.0, ar.y - 3.0, ar.w + 6.0, ar.h + 6.0}.contains(local)) continue;
                const std::string s = mRows[(size_t)i].strip;
                if (onCommand) onCommand(s == mArmed ? std::string("strip arm none") : "strip arm " + s);
                return true;
            }
            if (local.x < kHeaderW && local.y >= top())
            {
                // R-LANE-5 (user request 2026-12-03: "when click to instrument list on the left of the timeline, show the
                // instrument panel"): an instrument track's header — its instrument's window, opened or brought forward
                const int ri = rowAt(local.y);
                if (ri >= 0 && ri < (int)mRows.size() && deviceRect(ri).contains(local))
                {
                    openDevices(ri, g.pos);
                    return true;
                }
                if (ri >= 0 && ri < (int)mRows.size() && !mRows[(size_t)ri].strip.empty() && !mRows[(size_t)ri].folded)
                {
                    mChosen = mRows[(size_t)ri].strip; // R-REC-4: the line R records — the user's choice, not the song's
                    // R-REC-6: and the line that is PLAYED — the keyboard goes to the chosen instrument, the chosen input
                    // line is the one heard. ONE line, only when it is not the armed one already
                    if (armRect(ri).w > 0.0 && mChosen != mArmed && onCommand) onCommand("strip arm " + mChosen);
                }
                if (ri >= 0 && ri < (int)mRows.size() && !mRows[(size_t)ri].folded)
                {
                    // R-LANE-8: any track with a strip — its strip shown in the mixer
                    if (const std::string s = rowStrip(ri); !s.empty() && onFocusStrip) onFocusStrip(s);
                    if (!mRows[(size_t)ri].strip.empty() && mRows[(size_t)ri].port.empty() && onOpenStrip) onOpenStrip(mRows[(size_t)ri].strip); // an input has no window
                }
                return true;
            }
            if (g.shift || g.ctrl)
            {
                // R-CLIP-11: Shift/Ctrl+click adds a clip to the selection, or takes it out; on empty space it keeps it
                const std::string id = clipAt(local);
                if (id.empty()) return true;
                std::set<std::string> next = mSelection;
                const bool added = !next.erase(id);
                if (added) next.insert(id);
                setSelection(next);
                if (added && mSelected != id) { mSelected = id; if (onSelect) onSelect(id); } // the clip clicked last
                return true;
            }
            selectClip(clipAt(local));
            return true;
        case Gesture::Type::DoubleClick:
            if (clipAt(local).empty() && newClipOn(local)) return true; // R-CLIP-6: on an instrument's track, a MIDI clip there
            for (const auto &v : mClips)
            {
                if (v.c.id == clipAt(local) && v.c.kind == "note" && onOpenPattern) onOpenPattern(v.c.pattern, v.c.id);
                if (v.c.id == clipAt(local) && v.c.kind == "automation" && onOpenAutomation) onOpenAutomation(v.c.automation); // R-AUTO-14
            }
            return true;
        case Gesture::Type::RightClick:
        {
            if (local.x < kHeaderW && local.y >= top())
                for (int i = 0; i < (int)mRows.size(); ++i)
                    if (!rowStrip(i).empty() && soloRect(i).contains(local))
                    {
                        // R-MIX-23: an S's right-click, while anything is soloed, unsolos every strip — the dock's ONE line
                        std::string line;
                        for (const auto &[id, ms] : mMuteSolo)
                            if (ms.second) line += " " + id + ".solo=false";
                        if (!line.empty()) { if (onCommand) onCommand("set" + line); return true; }
                        break;
                    }
            if (local.x < kHeaderW && local.y >= top())
            {
                // a lane's menu (R-LANE-3): whose track it is — or a plain lane — each one line
                const int ri = rowAt(local.y);
                if (ri >= 0 && ri < (int)mRows.size() && mRows[(size_t)ri].folded && onMenu)
                {
                    // R-ARR-3: a folded group's row — open it, rename it, ungroup it
                    const std::string lg = mRows[(size_t)ri].group, name = mRows[(size_t)ri].groupName;
                    const Point world = g.pos;
                    onMenu({{say("Open Group"), [this, lg] { if (onCommand) onCommand("set " + lg + ".folded=off"); }},
                            {say("Rename group\xE2\x80\xA6"), [this, lg, name, world] {
                                 if (onRename) onRename(name, world, [this, lg](const std::string &n) { if (onCommand && !n.empty()) onCommand("set " + lg + ".name=" + q(n)); });
                             }},
                            {say("Ungroup"), [this, lg] { if (onCommand) onCommand("lane ungroup " + lg); }},
                            {say("Copy ID"), [this, lg] { if (onCopy) onCopy(lg); }}},
                           world);
                    return true;
                }
                if (ri < 0 || ri >= (int)mRows.size() || mRows[(size_t)ri].lane.empty() || !onMenu) return true;
                const std::string ln = mRows[(size_t)ri].lane, owner = mRows[(size_t)ri].strip, au = mRows[(size_t)ri].automation;
                std::vector<cosmo_v2::ContextMenu::Item> owners, items;
                if (!au.empty()) // R-AUTO-14: an automation's track — the automation, not an instrument
                {
                    items.push_back({say("Open Automation"), [this, au] { if (onOpenAutomation) onOpenAutomation(au); }});
                    items.push_back({say("Copy as Formula"), [this, au] { if (onCopy) onCopy("=" + au); }});
                    items.push_back({say("Delete Automation"), [this, au] { if (onCommand) onCommand("auto delete " + au + " --unbind"); }});
                }
                for (const auto &s : mStrips)
                    if (s.kind == "instrument")
                    {
                        const std::string sid = s.id;
                        owners.push_back({s.name + (sid == owner ? "  \xC2\xB7 " + say("now") : std::string()),
                                          [this, ln, sid] { if (onCommand) onCommand("set " + ln + ".strip=" + sid); }});
                    }
                const Point world = g.pos;
                if (!owners.empty() && au.empty()) items.push_back({say("Track of \xE2\x96\xB8"), [this, owners, world] { if (onMenu) onMenu(owners, world); }});
                if (!owner.empty()) items.push_back({say("Plain Lane"), [this, ln] { if (onCommand) onCommand("set " + ln + ".strip=none"); }});
                {
                    // R-ARR-3: its group — a new one, into another, out of its own, folded, ungrouped
                    const std::string lg = mRows[(size_t)ri].group;
                    std::vector<cosmo_v2::ContextMenu::Item> into;
                    std::set<std::string> seen;
                    for (const auto &r : mRows)
                        if (!r.group.empty() && seen.insert(r.group).second && r.group != lg)
                            into.push_back({r.groupName, [this, ln, gid = r.group] { if (onCommand) onCommand("set " + ln + ".group=" + gid); }});
                    if (lg.empty())
                    {
                        const std::string name = fillIn(tr("Group {1}"), std::to_string(seen.size() + 1)); // a new group's name — the user's, in their words
                        items.push_back({say("New Group"), [this, ln, name] { if (onCommand) onCommand("lane group " + ln + " --name " + q(name)); }});
                    }
                    if (!into.empty()) items.push_back({say("Into Group\xE2\x80\xA6"), [this, into, world] { if (onMenu) onMenu(into, world); }});
                    if (!lg.empty())
                    {
                        items.push_back({say("Leave Group"), [this, ln] { if (onCommand) onCommand("set " + ln + ".group=none"); }});
                        items.push_back({say("Fold Group"), [this, lg] { if (onCommand) onCommand("set " + lg + ".folded=on"); }});
                        items.push_back({say("Ungroup"), [this, lg] { if (onCommand) onCommand("lane ungroup " + lg); }});
                    }
                }
                if (au.empty())
                {
                    // R-LANE-9 (user request 2026-12-21: "should be able to rename the instrument and it sync to source"): a
                    // track's name IS its strip's — ONE line, the mixer shows it too; a plain lane's its own
                    const std::string cur = mRows[(size_t)ri].label;
                    items.insert(items.begin(), {say("Rename\xE2\x80\xA6"), [this, ln, cur, world] {
                                                     if (onRename) onRename(cur, world, [this, ln](const std::string &n) { if (onCommand && !n.empty()) onCommand("set " + ln + ".name=" + q(n)); });
                                                 }});
                }
                items.push_back({say("Copy ID"), [this, ln, au] { if (onCopy) onCopy(au.empty() ? ln : au); }}); // R-UI-11: the id its header shows
                if (!owner.empty() && au.empty())
                {
                    // R-LANE-6 (user request 2026-12-03: "right click on instrument should show delete option to delete that
                    // instrument"): the instrument, its rack and its clips — ONE line, one undo
                    items.push_back(cosmo_v2::ContextMenu::Item::sep());
                    // R-LANE-7 (user request 2026-12-03: "need option to duplicate instrument"): a second one like it —
                    // its rack and every value, a track of its own under this one — ONE line
                    if (mRows[(size_t)ri].port.empty())
                    {
                        // R-MIDI-5 (user request 2026-12-30): fixed to a named MIDI port, it plays whatever is chosen
                        items.push_back({say("MIDI Input\xE2\x80\xA6"), [this, owner, now = mRows[(size_t)ri].midi, world] {
                                             if (onMenu) onMenu(midiInputItems(mMidiPorts, owner, now, onCommand), world);
                                         }});
                        items.push_back({say("Duplicate Instrument"), [this, owner] { if (onCommand) onCommand("strip duplicate " + owner); }});
                        items.push_back({say("Delete Instrument"), [this, owner] { if (onCommand) onCommand("strip delete " + owner + " --with-clips"); }});
                    }
                    else // R-REC-3: an input line — its device here too, and gone with its takes in ONE line
                    {
                        items.push_back({say("Input Device\xE2\x80\xA6"), [this, ri, world] { openDevices(ri, world); }});
                        items.push_back({say("Delete Input"), [this, owner] { if (onCommand) onCommand("strip delete " + owner + " --with-clips"); }});
                    }
                }
                onMenu(std::move(items), world);
                return true;
            }
            // a clip's menu: what it plays through (R-MIX-14), its notes, a copy, gone — each one line
            const std::string id = clipAt(local);
            if (id.empty() && onMenu && local.x >= kHeaderW)
            {
                // an instrument's track, where no clip is: New MIDI Clip there (R-CLIP-6)
                const int ri = rowAt(local.y);
                if (ri >= 0 && ri < (int)mRows.size() && !mRows[(size_t)ri].strip.empty() && mRows[(size_t)ri].port.empty())
                {
                    const Point here = local, world = g.pos;
                    onMenu({{say("New MIDI Clip"), [this, here] { newClipOn(here); }}}, world);
                }
                return true;
            }
            const ClipView *v = nullptr;
            for (const auto &x : mClips)
                if (x.c.id == id) v = &x;
            if (!v || !onMenu) return true;
            selectClip(id);
            const solaris::ClipModel c = v->c;
            if (c.kind == "automation")
            {
                // R-AUTO-14: its own curve, its automation's length (a clip longer repeats it), its window — each one line
                const std::string au = c.automation;
                const auto am = mAutos.find(au);
                const double now = am != mAutos.end() ? am->second.model.length : 0.0;
                const Point world = g.pos;
                std::vector<cosmo_v2::ContextMenu::Item> lengths, items;
                const double bar = (double)mBeatsPerBar;
                const std::vector<std::pair<std::string, double>> opts = {{say("1/4 beat"), 0.25}, {say("1/2 beat"), 0.5}, {sayn(1, "{1} beat", "{1} beats", 1), 1.0},
                                                                          {sayn(2, "{1} beat", "{1} beats", 2), 2.0}, {sayn(1, "{1} bar", "{1} bars", 1), bar},
                                                                          {sayn(2, "{1} bar", "{1} bars", 2), 2.0 * bar}, {sayn(4, "{1} bar", "{1} bars", 4), 4.0 * bar}};
                for (const auto &o : opts)
                {
                    const double b = o.second;
                    lengths.push_back({o.first + (std::fabs(b - now) < 1e-9 ? "  \xC2\xB7 " + say("now") : std::string()),
                                       [this, au, b] { if (onCommand) onCommand("set " + au + ".length=" + beats(b)); }});
                }
                if (c.linked > 1) items.push_back({say("Make Unique"), [this, id] { if (onCommand) onCommand("clip unique " + id); }});
                items.push_back({say("Length \xE2\x96\xB8"), [this, lengths, world] { if (onMenu) onMenu(lengths, world); }});
                items.push_back({say("Open Automation"), [this, au] { if (onOpenAutomation) onOpenAutomation(au); }});
                items.push_back({say("Duplicate"), [this, id] { if (onCommand) onCommand("clip duplicate " + id); }});
                items.push_back({say("Copy ID"), [this, id] { if (onCopy) onCopy(id); }}); // R-UI-11
                items.push_back({say("Delete"), [this, id] { if (onCommand) onCommand("clip delete " + id); }});
                onMenu(std::move(items), world);
                return true;
            }
            const std::string want = c.kind == "note" ? "instrument" : "audio";
            std::vector<cosmo_v2::ContextMenu::Item> through, items;
            for (const auto &s : mStrips)
                if (s.kind == want)
                {
                    const std::string sid = s.id;
                    through.push_back({s.name + (sid == c.track ? "  \xC2\xB7 " + say("now") : std::string()),
                                       [this, id, sid] { if (onCommand) onCommand("clip move " + id + " --strip " + sid); }});
                }
            const Point world = g.pos;
            items.push_back({say("Play Through \xE2\x96\xB8"), [this, through, world] { if (onMenu) onMenu(through, world); }});
            if (c.kind == "note")
            {
                const std::string pt = c.pattern;
                items.push_back({say("Piano Roll"), [this, pt, id] { if (onOpenPattern) onOpenPattern(pt, id); }});
            }
            if (!c.takes.empty()) // R-REC-2: its takes under it — the view's
            {
                const bool shown = mTakesOpen.count(id) > 0;
                items.push_back({shown ? say("Hide Takes") : say("Show Takes"), [this, id, shown] { showTakes(id, !shown); }});
            }
            clipEditItems(c, items, world); // R-EDIT-1: split, reverse, consolidate, slice
            items.push_back({say("Duplicate"), [this, id] { if (onCommand) onCommand("clip duplicate " + id); }});
            items.push_back({say("Copy ID"), [this, id] { if (onCopy) onCopy(id); }}); // R-UI-11
            items.push_back({say("Delete"), [this, id] { if (onCommand) onCommand("clip delete " + id); }});
            onMenu(std::move(items), world);
            return true;
        }
        case Gesture::Type::Scroll:
            if (g.ctrl)
            {
                // zoom about the pointer: the beat under it stays under it
                const double anchor = xToBeat(local.x);
                // (a Zoom to Fit may have gone further out than the wheel does, R-UI-17: from there the wheel only comes in)
                const int step = std::clamp(mZoomStep + (g.delta.y < 0 ? 1 : -1), -kZoomOutSteps, kZoomInSteps);
                if (step == mZoomStep) return true;
                mZoomStep = step; // a lattice: in and out are exact inverses, and the deepest zoom is one place
                const double next = kZoomPpb * std::pow(kZoomRatio, step);
                mPpbTarget = next;
                mPpb.animateTo(next, motion::kCatchUpMs, Easing::EaseOutCubic, mNowMs);
                // R-UI-33: no scroll tween of its own — each frame the scroll is derived from the EASED zoom so the beat
                // under the pointer stays under it (two curves disagreeing was the wiggle)
                mZoomAnchored = true;
                mZoomAnchorBeat = anchor;
                mZoomAnchorX = local.x;
                layout();
                return true;
            }
            if (g.shift || !mScrollY.scrollable()) return mScrollX.scrollBy(g.delta.y);
            return mScrollY.scrollBy(g.delta.y);
        default:
            return Segment::handleGesture(g, local);
        }
    }

    void Timeline::paintClip(IRenderTarget &t, const ClipView &v, const Rect &r, double a, double ring, const Color &hue, double len) const
    {
        drawRoundedRect(t, r, radius::control(), Paint::filledStroked(fade(hue, 0.32 * a), fade(hue, 0.85 * a), 1.0));
        t.save();
        t.clipRect(r.x, r.y, r.w, r.h);
        if (!v.c.takes.empty()) // R-REC-2: how many takes it has, at its top right — where there is room beside its name (R5)
        {
            const std::string n = fillIn(trn((long)v.c.takes.size(), "{1} take", "{1} takes"), std::to_string(v.c.takes.size()));
            const std::string name = v.c.name.empty() ? v.c.id : v.c.name;
            const double nw = t.measureText(n, 9.0, font::sans());
            if (r.w > nw + t.measureText(name, 11.0, font::sans()) + 24.0)
            {
                t.setFill(fade(palette::foreground(), 0.75 * a));
                t.drawText(n, r.right() - nw - 5.0, r.y + 12.0, 9.0, font::sans());
            }
        }
        const double px = 10.0;
        const double lx = std::max(r.x, kHeaderW) + 5.0; // a clip begun off-screen keeps its name at the visible edge
        const double ids = idsAmount ? idsAmount() : 0.0; // R-UI-11: its id (and its pattern's) beside its name
        std::string name = v.c.name.empty() ? v.c.id : v.c.name;
        double linkedW = 0.0; // R-AUTO-14: an automation clip's "linked ×N" keeps its room beside its name (R5)
        if (v.c.kind == "automation")
        {
            if (const auto au = mAutos.find(v.c.automation); au != mAutos.end()) name = au->second.model.name; // a copy's its own
            if (v.c.linked > 1)
            {
                const std::string s = fillIn(tr("linked \xC3\x97{1}"), std::to_string(v.c.linked));
                const double sw = t.measureText(s, 9.0, font::sans());
                if (r.w > sw + 60.0)
                {
                    t.setFill(fade(palette::mutedForeground(), a * (1.0 - ids)));
                    t.drawText(s, r.right() - sw - 6.0, r.y + 12.0, 9.0, font::sans());
                    linkedW = sw + 10.0;
                }
            }
        }
        drawNameWithId(t, name, v.c.kind == "note" ? v.c.id + " " + v.c.pattern : v.c.kind == "automation" ? v.c.id + " " + v.c.automation : v.c.id, lx,
                       r.y + 12.0, std::max(0.0, r.right() - lx - 5.0 - linkedW), px, font::sansMedium(), palette::foreground(), ids, a);
        if (v.c.kind == "automation") paintAutoClip(t, v, r, a, len); // R-AUTO-14: its automation's curve, pass after pass
        if (v.c.kind == "note" && v.patternLength > 0)
        {
            // the pattern's notes, repeated where the clip loops it; its seams marked
            int lo = 127, hi = 0;
            for (const auto &n : v.notes) { lo = std::min(lo, n.pitch); hi = std::max(hi, n.pitch); }
            const double top = r.y + 17.0, h = std::max(4.0, r.bottom() - 3.0 - top);
            const double ppb = mPpb.value();
            const double off = v.c.offset; // R-LAUNCH-1: a clip may start into its pattern — its repetitions shifted back
            for (double k = -off; k < len - 1e-9; k += v.patternLength)
            {
                if (k > 1e-9)
                {
                    t.setStroke(fade(hue, 0.5 * a), 1.0);
                    t.beginPath(); t.moveTo(r.x + k * ppb, r.y + 15.0); t.lineTo(r.x + k * ppb, r.bottom()); t.strokePath();
                }
                for (const auto &n : v.notes)
                {
                    if (k + n.at >= len || k + n.at < 0) continue;
                    const double y = hi == lo ? top + h * 0.5 : top + h * (1.0 - (double)(n.pitch - lo) / (hi - lo)) - 1.5;
                    const double w = std::max(2.0, std::min(n.length, len - k - n.at) * ppb - 1.0);
                    drawRoundedRect(t, Rect{r.x + (k + n.at) * ppb, std::clamp(y, top, top + h - 3.0), w, 3.0}, radius::control(),
                                    Paint::filled(fade(palette::foreground(), 0.75 * a)));
                }
            }
            if (v.c.linked > 1)
            {
                const std::string s = fillIn(tr("linked \xC3\x97{1}"), std::to_string(v.c.linked));
                const double sw = t.measureText(s, 9.0, font::sans());
                if (r.w > sw + 60.0)
                {
                    t.setFill(fade(palette::mutedForeground(), a * (1.0 - ids))); // the ids take its place
                    t.drawText(s, r.right() - sw - 6.0, r.y + 12.0, 9.0, font::sans());
                }
            }
        }
        else if (v.c.kind == "audio")
        {
            // R-UI-34: its waveform, under its gain line and its fades as heard (R-EDIT-1)
            paintWave(t, v, r, a, len);
            paintClipEdit(t, v, r, a, hue);
            if (v.c.offline)
            {
                t.setFill(fade(palette::destructive(), a));
                t.drawText(textfit::ellipsize(t, tr("offline"), std::max(0.0, r.w - 10.0), 9.0, font::sans()), r.x + 5.0, r.bottom() - 5.0, 9.0, font::sans());
            }
        }
        t.restore();
        if (ring > 0.001) drawRoundedRect(t, r, radius::control(), Paint::stroked(fade(palette::primary(), ring * a), 1.5));
    }

    void Timeline::paintGrid(IRenderTarget &t, double b0, double b1) const
    {
        // R-UI-10: every level's lines, faded by their room at the EASED zoom; a line is drawn once, by the
        // coarsest level it belongs to; every fourth bar is always drawn (a far-out song keeps its phrases)
        const double H = height.value();
        for (int l = 0; l < kGridLevels; ++l)
        {
            const double a = gridAlpha(l), span = gridSpan(l);
            if (l > 0 && a <= 0.001) continue;
            const double strength = kLineA[std::min(l, 2)];
            // R-UI-33: zoomed far out the bars thin themselves — every 4, 8, 16 … bars, only as many as have room
            const long long step = l == 0 ? phraseStride(a, span * mPpb.value()) : 1;
            for (long long n = (long long)std::ceil(b0 / span / step - 1e-9) * step; n * span <= b1; n += step)
            {
                if (coarser(l, n, mBeatsPerBar)) continue;
                const double la = l != 0 ? a : step > 1 ? room(step * span * mPpb.value()) : n % 4 == 0 ? std::max(a, room(4.0 * span * mPpb.value())) : a;
                if (la <= 0.001) continue;
                const double x = std::round(beatToX(n * span)) + 0.5;
                t.setStroke(palette::whiteAlpha(strength * la), 1.0);
                t.beginPath(); t.moveTo(x, top()); t.lineTo(x, H); t.strokePath();
            }
        }
    }

    void Timeline::paintRuler(IRenderTarget &t, double b0, double b1) const
    {
        const double W = width.value(), ppb = mPpb.value(), barPx = ppb * mBeatsPerBar;
        drawRoundedRect(t, Rect{0, 0, W, kRulerH}, 0.0, Paint::filled(surface::rulerBg()));
        // the corner over the lane headers names the snap step (R-UI-10), cross-faded as it changes
        const std::string snap = tr("Snap");
        const double nameX = 12.0 + t.measureText(snap, 9.0, font::sans()) + 6.0;
        t.setFill(palette::mutedForeground());
        t.drawText(snap, 12.0, kMarkH + 13.0, 9.0, font::sans());
        for (const auto &n : mStepNames)
            if (n.a.value() > 0.001)
            {
                t.setFill(fade(palette::foreground(), 0.8 * n.a.value()));
                t.drawText(textfit::ellipsize(t, ::arstro::solaris_ui::shown(n.text), std::max(0.0, kHeaderW - 8.0 - nameX), 9.0, font::mono()), nameX, kMarkH + 13.0, 9.0, font::mono());
            }
        t.save();
        t.clipRect(kHeaderW, 0, W - kHeaderW, kRulerH);
        // ticks: the lanes' levels, the same fades — long and bright for a bar, shorter as they get finer
        for (int l = 0; l < kGridLevels; ++l)
        {
            const double a = gridAlpha(l), span = gridSpan(l);
            if (l > 0 && a <= 0.001) continue;
            const int k = std::min(l, 2);
            // R-UI-33: zoomed far out the bars thin themselves — every 4, 8, 16 … bars, only as many as have room
            const long long step = l == 0 ? phraseStride(a, span * mPpb.value()) : 1;
            for (long long n = (long long)std::ceil(b0 / span / step - 1e-9) * step; n * span <= b1; n += step)
            {
                if (coarser(l, n, mBeatsPerBar)) continue;
                const double la = l != 0 ? a : step > 1 ? room(step * span * mPpb.value()) : n % 4 == 0 ? std::max(a, room(4.0 * span * mPpb.value())) : a;
                if (la <= 0.001) continue;
                const double x = std::round(beatToX(n * span)) + 0.5;
                t.setStroke(palette::whiteAlpha(kTickA[k] * la), 1.0);
                t.beginPath(); t.moveTo(x, kRulerH - kTickH[k]); t.lineTo(x, kRulerH); t.strokePath();
            }
        }
        // labels, MEASURED (R5): a bar's number fades in as its every-1/2/4/8… bars get room for the widest;
        // zoomed in, the beats are named too ("2.3": bar 2, beat 3), fading in as a beat gets room for one
        const long long lastBar = (long long)std::floor(b1 / mBeatsPerBar) + 1;
        const double barNeed = t.measureText(std::to_string(lastBar), 9.0, font::mono()) + 8.0;
        const double beatNeed = t.measureText(std::to_string(lastBar) + ".8", 9.0, font::mono()) + 8.0;
        const double beatA = mBeatsPerBar > 1 ? smooth01((ppb - beatNeed) / 10.0) : 0.0;
        // R-UI-33: far out only the bars that can carry a number are visited (a power of two of bars), not every beat
        long long stepBeats = 1;
        if (beatA <= 0.001)
        {
            long long every = 1;
            while (smooth01((every * barPx - barNeed) / 10.0) <= 0.001 && every < (1LL << 24)) every *= 2;
            stepBeats = every * mBeatsPerBar;
        }
        for (long long n = std::max(0LL, (long long)std::ceil(std::floor(b0) / stepBeats) * stepBeats); n <= (long long)b1; n += stepBeats)
        {
            const long long bar = n / mBeatsPerBar;
            const int beat = (int)(n % mBeatsPerBar);
            double a = beatA;
            std::string s = std::to_string(bar + 1);
            if (beat == 0)
            {
                long long every = 1LL << 24; // the coarsest of 1, 2, 4 … bars this one starts (R-UI-33: no ceiling at 64)
                while (every > 1 && bar % every != 0) every /= 2;
                a = smooth01((every * barPx - barNeed) / 10.0);
            }
            else s += "." + std::to_string(beat + 1);
            if (a <= 0.001) continue;
            const double x = std::round(beatToX((double)n)) + 0.5;
            t.setFill(fade(palette::mutedForeground(), (beat == 0 ? 1.0 : 0.7) * a));
            t.drawText(s, x + 4.0, kMarkH + 13.0, 9.0, font::mono());
        }
        t.restore();
    }

    void Timeline::onPaint(IRenderTarget &t) const
    {
        const double W = width.value(), H = height.value(), ppb = mPpb.value();
        drawRoundedRect(t, Rect{0, 0, W, H}, 0.0, Paint::filled(surface::stageBg()));
        const double b0 = std::max(0.0, std::floor(xToBeat(kHeaderW))), b1 = xToBeat(W) + 1.0;

        // rows and the grid
        t.save();
        t.clipRect(0, top(), W, H - top());
        for (const auto &row : mRowMotion.rows())
        {
            const double y = top() + row.liveY() - mScrollY.value(), a = row.liveAlpha();
            if (y + kRowH < top() || y > H || a <= 0.001) continue;
            // the zebra is a function of the LIVE slot, so a row sliding to an odd slot shades as it goes
            const double odd = 0.5 - 0.5 * std::cos(M_PI * row.liveY() / kRowH);
            drawRoundedRect(t, Rect{kHeaderW, y, W - kHeaderW, kRowH}, 0.0, Paint::filled(fade(surface::laneBg(), (1.0 - odd) * a)));
            drawRoundedRect(t, Rect{kHeaderW, y, W - kHeaderW, kRowH}, 0.0, Paint::filled(fade(surface::laneAltBg(), odd * a)));
        }
        paintGrid(t, b0, b1);
        t.restore();

        // the loop region, tinted under the clips (R-EDM-7)
        if (const Rect br = loopRect(); br.w > 0)
        {
            const double la = mLoopDragging ? 1.0 : mLoopAmt.value();
            t.save();
            t.clipRect(kHeaderW, kRulerH, W - kHeaderW, H - kRulerH);
            drawRoundedRect(t, Rect{br.x, kRulerH, br.w, H - kRulerH}, 0.0, Paint::filled(palette::primaryAlpha(0.07 * la)));
            t.restore();
        }

        // clips
        t.save();
        t.clipRect(kHeaderW, top(), W - kHeaderW, H - top());
        for (const auto &l : mLive)
        {
            const ClipView &v = l.v;
            const double a = l.placed ? l.alpha.value() : 0.0;
            if (a <= 0.001) continue;
            const bool carried = !l.gone && mDragging &&
                                 std::find(mDragGroupClips.begin(), mDragGroupClips.end(), v.c.id) != mDragGroupClips.end(); // R-ARR-3, R-CLIP-11
            const bool dragged = !l.gone && mDragging && (v.c.id == mPressClip || carried);
            const bool trimming = !l.gone && mResizing && mTrimLeft && v.c.id == mEdgeClip;
            const Rect r = trimming ? clipRect(v.c.id) : clipBox(v, l.at.value(), l.row.value() * kRowH, liveLength(l), l.off.value(), l.frac.value());
            if (r.right() < kHeaderW || r.x > W || r.bottom() < top() || r.y > H) continue;
            const double ring = l.sel.value(); // R-CLIP-11: eased as it joins the selection or leaves it
            // dragged: the original dims where it was — unless Shift makes it a copy, when it stays at full strength
            paintClip(t, trimming ? trimmedView(v, mTrimStart) : v, r, (dragged ? 0.35 + 0.65 * mCopyAmt.value() : 1.0) * a, dragged ? 0.0 : ring,
                      lerpColor(l.hueFrom, l.hueTo, l.hueT.value()), liveLength(l));
            int hi = -1;
            for (size_t i = 0; i < mClips.size() && !l.gone; ++i)
                if (mClips[i].c.id == v.c.id) hi = (int)i;
            const double hv = hi >= 0 ? mHover.amount(hi) : 0.0;
            if (hv > 0.001 && !dragged) drawRoundedRect(t, r, radius::control(), Paint::filled(palette::hoverWash(hv * a)));
        }
        if (mDragging)
            for (const auto &id : mDragGroupClips) // R-ARR-3, R-CLIP-11: the group's (or the selection's) clips carried with the one in hand
                if (const ClipLive *l = live(id); l && id != mPressClip)
                    paintClip(t, l->v, clipRect(id), 1.0, 0.0, lerpColor(l->hueFrom, l->hueTo, l->hueT.value()), liveLength(*l));
        if (mDragging)
            if (const ClipLive *l = live(mPressClip))
            {
                const Rect dr = clipBox(l->v, mDragBeat, rowY(mDragRow), liveLength(*l), l->off.value(), l->frac.value());
                paintClip(t, l->v, dr, 1.0, 1.0, lerpColor(l->hueFrom, l->hueTo, l->hueT.value()), liveLength(*l));
                const double k = mCopyAmt.value();
                if (k > 0.001)
                {
                    // R-CLIP-9: a "+" on the copy in hand
                    const Rect b{dr.right() - 18.0, dr.y + 3.0, 15.0, 15.0};
                    Color bg = palette::primary(), fg = palette::primaryForeground();
                    bg.a *= k;
                    fg.a *= k;
                    drawRoundedRect(t, b, radius::pill(), Paint::filled(bg));
                    t.setStroke(fg, 1.4);
                    t.beginPath();
                    t.moveTo(b.x + 4.0, b.y + b.h * 0.5); t.lineTo(b.right() - 4.0, b.y + b.h * 0.5);
                    t.moveTo(b.x + b.w * 0.5, b.y + 4.0); t.lineTo(b.x + b.w * 0.5, b.bottom() - 4.0);
                    t.strokePath();
                }
            }
        paintTakes(t);      // R-REC-2: a clip's takes, under its lane
        // the browser's drop hint: where it would land
        if (mDropAmt.value() > 0.001 && mDropRow >= 0)
        {
            const Rect rr = rowRect(mDropRow);
            const double x = beatToX(mDropBeat);
            const std::string label = ::arstro::solaris_ui::shown(mDropLabel);
            const double w = std::max(4.0 * ppb, t.measureText(label, 10.0, font::sans()) + 16.0);
            const Rect r{x, rr.y + 3.0, w, rr.h - 6.0};
            drawRoundedRect(t, r, radius::control(), Paint::filledStroked(palette::primaryAlpha(0.12 * mDropAmt.value()), palette::primaryAlpha(mDropAmt.value()), 1.5));
            t.setFill(fade(palette::foreground(), mDropAmt.value()));
            t.drawText(textfit::ellipsize(t, label, r.w - 10.0, 10.0, font::sans()), r.x + 5.0, r.y + 13.0, 10.0, font::sans());
        }
        // R-CLIP-11: the box drawn to select (the pointer's), fading once let go
        if (const double ba = mBoxAmt.value(); ba > 0.001)
            drawRoundedRect(t, selectBoxRect(), radius::control(), Paint::filledStroked(palette::primaryAlpha(0.12 * ba), palette::primaryAlpha(0.7 * ba), 1.0));
        t.restore();

        // lane headers
        drawRoundedRect(t, Rect{0, top(), kHeaderW, H - top()}, 0.0, Paint::filled(surface::headerBg()));
        t.save();
        t.clipRect(0, top(), kHeaderW, H - top());
        auto stripeColour = [](int c) { return c >= 0 ? surface::track(c) : palette::whiteAlpha(0.12); };
        for (const auto &row : mRowMotion.rows())
        {
            const Rect r{0.0, top() + row.liveY() - mScrollY.value(), W, kRowH};
            const double a = row.liveAlpha();
            if (r.bottom() < top() || r.y > H || a <= 0.001) continue;
            const Row &d = row.data;
            Color stripe = stripeColour(d.colour);
            const auto st = mStripes.find(row.key);
            if (st != mStripes.end() && st->second.placed) stripe = lerpColor(st->second.from, st->second.to, st->second.t.value());
            drawRoundedRect(t, Rect{0, r.y + 6.0, 3.0, r.h - 12.0}, radius::control(), Paint::filled(fade(stripe, a)));
            if (!d.takeClip.empty())
            {
                // R-REC-2: a take's row — its number, indented under its clip's lane
                t.setFill(fade(palette::mutedForeground(), a));
                t.drawText(textfit::ellipsize(t, ::arstro::solaris_ui::shown(d.label), kHeaderW - 30.0, 10.0, font::sans()), 22.0, textfit::baseline(r.y + r.h * 0.5, 10.0), 10.0, font::sans()); // a take's words
                t.setStroke(fade(palette::border(), a), 1.0);
                t.beginPath(); t.moveTo(0, r.bottom() - 0.5); t.lineTo(W, r.bottom() - 0.5); t.strokePath();
                continue;
            }
            if (!d.automation.empty())
            {
                // an automation row: the accent stripe, its name, what reads it
                drawRoundedRect(t, Rect{0, r.y + 6.0, 3.0, r.h - 12.0}, radius::control(), Paint::filled(fade(palette::primary(), a)));
                drawNameWithId(t, d.label, d.automation, 12.0, textfit::baseline(r.y + 16.0, 11.0), kHeaderW - 20.0, 11.0, font::sans(), palette::foreground(),
                               idsAmount ? idsAmount() : 0.0, a);
                const auto al = mAutos.find(d.automation);
                const std::string sub = al != mAutos.end() && !al->second.model.usedBy.empty() ? al->second.model.usedBy[0] : tr("moves nothing yet");
                t.setFill(fade(palette::mutedForeground(), a));
                t.drawText(textfit::ellipsize(t, sub, kHeaderW - 20.0, 9.0, font::mono()), 12.0, textfit::baseline(r.y + 31.0, 9.0), 9.0, font::mono());
                t.setStroke(fade(palette::border(), a), 1.0);
                t.beginPath(); t.moveTo(0, r.bottom() - 0.5); t.lineTo(W, r.bottom() - 0.5); t.strokePath();
                continue;
            }
            if (!d.strip.empty())
                if (const double ch = chosenAmount(d.strip); ch > 0.001) // R-REC-4: the line R records — its header lit
                    drawRoundedRect(t, Rect{0.0, r.y, kHeaderW - 1.0, r.h - 1.0}, 0.0, Paint::filled(fade(palette::secondary(), a * ch)));
            const bool own = d.lane.empty() && !d.folded;
            const double nameW = d.strip.empty() ? kHeaderW - 20.0 : kHeaderW - 40.0; // a track keeps room for its arm button
            drawNameWithId(t, d.label, d.folded ? d.group : own ? row.key.substr(row.key.find(':') + 1) : d.lane, 12.0, textfit::baseline(r.y + 16.0, 11.0), nameW,
                           11.0, font::sans(), own ? palette::mutedForeground() : palette::foreground(), idsAmount ? idsAmount() : 0.0, a);
            if (d.folded || d.groupHead)
            {
                // R-ARR-3: the chevron (turning as it folds) and the group's name — or, folded, how many lanes it holds
                const double turn = groupTurn(d.group), cx = 15.0, cy = r.y + 40.5, ang = -1.5707963 * turn;
                auto pt = [&](double x, double y) { return Point{cx + x * std::cos(ang) - y * std::sin(ang), cy + x * std::sin(ang) + y * std::cos(ang)}; };
                const Point p0 = pt(-3.5, -1.75), p1 = pt(3.5, -1.75), p2 = pt(0.0, 2.25);
                t.setFill(fade(palette::secondaryForeground(), a));
                t.beginPath(); t.moveTo(p0.x, p0.y); t.lineTo(p1.x, p1.y); t.lineTo(p2.x, p2.y); t.closePath(); t.fillPath();
                std::string band = d.folded ? fillIn(trn(d.groupLanes, "{1} lane", "{1} lanes"), std::to_string(d.groupLanes)) : d.groupName;
                band = solaris_strings::upper(band); // a micro-label: in capitals, in any language
                t.setFill(fade(palette::mutedForeground(), a));
                t.drawText(textfit::ellipsize(t, band, kHeaderW - 34.0, 8.0, font::sansSemiBold()), 23.0, textfit::baseline(cy, 8.0), 8.0, font::sansSemiBold(), 0.13 * 8.0);
            }
            if (!d.strip.empty())
            {
                // R-MIDI-2: the arm button — a ring, filled red as it is armed
                const Rect ar{kHeaderW - 24.0, r.y + 9.75, 13.0, 13.0};
                const double lit = armAmount(d.strip);
                drawRoundedRect(t, ar, radius::pill(), Paint::filledStroked(fade(lerpColor(palette::input(), palette::destructive(), lit), a),
                                                                           fade(lerpColor(palette::mutedForeground(), palette::destructive(), lit), a), 1.0));
            }
            // R-LANE-4: a row that IS a strip's — M and S under the arm ring, lit as the dock's are (mute white, solo amber)
            int rowIndex = -1;
            for (int k = 0; k < (int)mRows.size(); ++k)
                if (mRows[(size_t)k].key == row.key) rowIndex = k;
            const std::string msId = rowIsAudioTrack(rowIndex) ? std::string() : rowStrip(rowIndex);
            const double subW = msId.empty() ? kHeaderW - 20.0 : kHeaderW - 24.0 - 2.0 * kMsW - kMsGap - 8.0; // the sub-line gives the buttons room
            if (!msId.empty())
            {
                auto mini = [&](double x, const char *label, double on, const Color &onCol, int hoverId) {
                    const Rect b{x, r.y + 26.0, kMsW, kMsH};
                    const double hv = mMsHover.amount(hoverId);
                    drawRoundedRect(t, b, radius::control(), Paint::filled(fade(lerpColor(lerpColor(palette::secondary(), palette::popover(), hv), onCol, on), a)));
                    t.setFill(fade(lerpColor(lerpColor(palette::mutedForeground(), palette::foreground(), hv), palette::background(), on), a));
                    t.drawText(label, b.x + (b.w - t.measureText(label, 9.0, font::sansMedium())) * 0.5, textfit::baseline(b.y + b.h * 0.5, 9.0), 9.0, font::sansMedium());
                };
                mini(kHeaderW - 8.0 - 2.0 * kMsW - kMsGap, "M", muteAmount(msId), palette::whiteAlpha(0.82), rowIndex * 2);
                mini(kHeaderW - 8.0 - kMsW, "S", soloAmount(msId), surface::solo(), rowIndex * 2 + 1);
            }
            if (own)
            {
                t.setFill(fade(palette::mutedForeground(), a));
                t.drawText(textfit::ellipsize(t, tr("its strip's row"), subW, 9.0, font::sans()), 12.0, textfit::baseline(r.y + 31.0, 9.0), 9.0, font::sans());
            }
            else if (d.folded)
            {
                t.setFill(fade(palette::mutedForeground(), a));
                t.drawText(textfit::ellipsize(t, tr("a group, folded"), kHeaderW - 20.0, 9.0, font::sans()), 12.0, textfit::baseline(r.y + 31.0, 9.0), 9.0, font::sans());
            }
            else if (!d.port.empty())
            {
                // R-REC-3: an input's track — the device it hears, a combo (its list: the machine's inputs)
                const Rect cb{12.0, r.y + 25.0, kHeaderW - 20.0, 15.0};
                drawRoundedRect(t, cb, radius::control(), Paint::filled(fade(palette::input(), a)));
                t.setFill(fade(palette::secondaryForeground(), a));
                t.drawText(textfit::ellipsize(t, d.device, cb.w - 18.0, 9.0, font::sans()), cb.x + 5.0, textfit::baseline(cb.y + cb.h * 0.5, 9.0), 9.0, font::sans());
                const double vx = cb.right() - 8.0, vy = cb.y + cb.h * 0.5; // the chevron, drawn (the font has none)
                t.setFill(fade(palette::mutedForeground(), a));
                t.beginPath(); t.moveTo(vx - 3.0, vy - 1.5); t.lineTo(vx + 3.0, vy - 1.5); t.lineTo(vx, vy + 2.0); t.closePath(); t.fillPath();
            }
            else if (const auto tk = mTracks.find(d.lane); tk != mTracks.end() && tk->second.amt.value() > 0.001 && !tk->second.sub.empty())
            {
                // R-LANE-3: an instrument's track names its instrument
                tk->second.line.draw(t, 12.0, r.y + 31.0, subW, 9.0, font::sans(), fade(palette::mutedForeground(), a * tk->second.amt.value()));
            }
            t.setStroke(fade(palette::border(), a), 1.0);
            t.beginPath(); t.moveTo(0, r.bottom() - 0.5); t.lineTo(W, r.bottom() - 0.5); t.strokePath();
        }
        {
            // R-ARR-3: an open group's bar down its lanes' headers — from where its rows ARE (eased), as faint as they are
            std::map<std::string, std::pair<double, double>> span;
            std::map<std::string, double> alpha;
            for (const auto &row : mRowMotion.rows())
            {
                if (row.data.group.empty() || row.data.folded || row.liveAlpha() <= 0.001) continue;
                const double y = top() + row.liveY() - mScrollY.value();
                auto it = span.find(row.data.group);
                if (it == span.end()) span[row.data.group] = {y, y + kRowH};
                else { it->second.first = std::min(it->second.first, y); it->second.second = std::max(it->second.second, y + kRowH); }
                alpha[row.data.group] = std::max(alpha[row.data.group], row.liveAlpha());
            }
            for (const auto &g : span)
                drawRoundedRect(t, Rect{5.5, g.second.first + 6.0, 2.0, g.second.second - g.second.first - 12.0}, radius::pill(),
                                Paint::filled(palette::whiteAlpha(0.22 * alpha[g.first])));
        }
        t.restore();
        t.setStroke(palette::border(), 1.0);
        t.beginPath(); t.moveTo(kHeaderW - 0.5, 0); t.lineTo(kHeaderW - 0.5, H); t.strokePath();

        // ruler: bars from 1, the grid's ticks, the step named in its corner
        paintRuler(t, b0, b1);
        t.save();
        t.clipRect(kHeaderW, 0, W - kHeaderW, kRulerH);
        // the loop's brace on the ruler, with its ends
        if (const Rect br = loopRect(); br.w > 0)
        {
            const double la = mLoopDragging ? 1.0 : mLoopAmt.value();
            drawRoundedRect(t, br, radius::control(), Paint::filled(palette::primaryAlpha(0.85 * la)));
            t.setStroke(palette::primaryAlpha(la), 1.5);
            for (double x : {br.x, br.right()})
            {
                t.beginPath(); t.moveTo(std::round(x) + 0.5, 3.0); t.lineTo(std::round(x) + 0.5, kRulerH); t.strokePath();
            }
        }
        t.restore();
        paintChords(t);  // R-ASSIST-1: the chords' band at the ruler's foot
        paintVideo(t);   // R-VIDEO-1: the picture's row, between the ruler (and its chords) and the lanes
        paintMarkers(t); // R-ARR-1: the ruler's band
        paintTempos(t);  // R-TEMPO-1: over it, at their beats
        if (const Rect pr = punchRect(); pr.w > 0 && mPunchAmt.value() > 0.001) // R-REC-1: where a recording keeps — red
        {
            t.save();
            t.clipRect(kHeaderW, 0, W - kHeaderW, kRulerH);
            drawRoundedRect(t, pr, radius::control(), Paint::filled(fade(palette::destructive(), 0.9 * mPunchAmt.value())));
            t.restore();
        }
        t.setStroke(palette::border(), 1.0);
        t.beginPath(); t.moveTo(0, kRulerH - 0.5); t.lineTo(W, kRulerH - 0.5); t.strokePath();

        // the cue (R-TIME-7): an outlined mark on the ruler where Stop takes the time bar back, while playing
        if (mCueAmt.value() > 0.001)
        {
            const double cx = std::round(beatToX(mCue)) + 0.5;
            if (cx >= kHeaderW - 1.0 && cx <= W)
            {
                const double ca = mCueAmt.value();
                Color pc = surface::playhead();
                pc.a *= 0.85 * ca;
                t.setStroke(pc, 1.25);
                t.beginPath(); t.moveTo(cx - 5.0, 0.75); t.lineTo(cx + 5.0, 0.75); t.lineTo(cx, 7.5); t.closePath(); t.strokePath();
                pc.a *= 0.35;
                t.setStroke(pc, 1.0);
                t.beginPath(); t.moveTo(cx, 7.5); t.lineTo(cx, rulerRect().bottom()); t.strokePath();
            }
        }
        // playhead: a position, not a state — `foreground` (R-UI-2 amended: red read as "recording")
        const double px = beatToX(mPlayhead.value());
        if (px >= kHeaderW - 1.0 && px <= W)
        {
            t.setStroke(surface::playhead(), 1.0);
            t.beginPath(); t.moveTo(px, 0); t.lineTo(px, H); t.strokePath();
            t.setFill(surface::playhead());
            t.beginPath(); t.moveTo(px - 5.0, 0); t.lineTo(px + 5.0, 0); t.lineTo(px, 7.0); t.closePath(); t.fillPath();
        }

        if (mEmptyAmt.value() > 0.001)
        {
            const double ea = mEmptyAmt.value();
            const std::string a = tr("Drag a sample or an instrument here from the browser.");
            const std::string b = tr("Every sample gets its own strip in the mixer; lanes only arrange.");
            const double cx = kHeaderW + (W - kHeaderW) * 0.5;
            t.setFill(fade(palette::mutedForeground(), ea));
            const std::string ae = textfit::ellipsize(t, a, W - kHeaderW - 32.0, 13.0, font::sans());
            t.drawText(ae, cx - t.measureText(ae, 13.0, font::sans()) * 0.5, top() + 90.0, 13.0, font::sans());
            t.setFill(fade(palette::mutedForeground(), 0.75 * ea));
            const std::string be = textfit::ellipsize(t, b, W - kHeaderW - 32.0, 11.0, font::sans());
            t.drawText(be, cx - t.measureText(be, 11.0, font::sans()) * 0.5, top() + 110.0, 11.0, font::sans());
            // R-UI-16: … and the way to the first sound, offered — the primary action of an empty song
            const std::string label = textfit::ellipsize(t, tr("Add an instrument"), W - kHeaderW - 60.0, 12.0, font::sansMedium());
            mEmptyBtnW = t.measureText(label, 12.0, font::sansMedium()) + 28.0;
            const Rect br = emptyButtonRect();
            drawRoundedRect(t, br, radius::control(), Paint::filled(fade(brighten(palette::primary(), interaction::kHoverFillLift * mEmptyHover.value()), ea)));
            t.setFill(fade(palette::primaryForeground(), ea));
            t.drawText(label, br.x + 14.0, textfit::baseline(br.y + br.h * 0.5, 12.0), 12.0, font::sansMedium());
        }
        mScrollY.drawBar(t, W - 5.0);
        // R-UI-17: … and the sideways one along the lanes' foot — the same pill, only when the song is wider than the view
        if (const Rect hb = hScrollThumb(); hb.w > 0.0 && mHBarAmt.value() > 0.001)
            drawRoundedRect(t, hb, radius::pill(), Paint::filled(palette::whiteAlpha(0.14 * mHBarAmt.value())));
    }
}
}
