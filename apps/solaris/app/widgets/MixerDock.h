/*
 *  solaris_ui — MixerDock: the mixer, docked under the lanes (R-UI-3, R-MIX, R-UI-5, R-UI-7).
 *
 *  A tab per mixer page (the song's order) and a **Matrix** tab; "+" adds a mixer. A page is a row
 *  of strip cards in processing order, the **master** pinned at the right. A card, top to bottom:
 *  its colour and name ("audio · 3 clips", "bus · fed by 4"); its rack as chips (a chip opens the
 *  device's WINDOW — R-WIN-1 — "+ Effect" offers the registry's effects); its sends; pan; the fader (dB, a
 *  fader law that puts 0 dB at 70 %) beside an L/R meter; mute and solo; and where it goes ("→
 *  Main" — a click offers exactly `strips[].targets`, the service's forward-only list). A strip a
 *  solo silences dims. Strips feeding the same bus are grouped under a header naming it, and a
 *  click FOLDS the group into that header (R-MIX-12) — thirty one-shots become one column.
 *
 *  A VCA (R-MIX-19) is a card with a fader, M and S and no sound — its members named where a rack would be, no
 *  meter, pan, sends or route; a member says "VCA <name> <dB>" over its fader, eased as the VCA moves.
 *  Per-strip tools (R-MIX-20), from the strip's menu: Invert Phase draws "Ø" at the right of the card's sub
 *  line, Width ▸ "<w>%" beside it when off 100; a bus's Solo-safe rings its S; the master's "Mono" pill,
 *  where a pan would be, sends `transport mono on|off` — a check, not an edit.
 *  The Matrix (R-MIX-9): a row per strip, grouped by mixer; the columns are the service's
 *  (`matrix.columns`, the same `matrix print` prints): every strip some strip may or does reach, the
 *  master and every output port — so a route or a key to an instrument or a same-mixer strip has its
 *  cell. A cell shows the main output (●) or a send's level (P when pre-fader, K when a sidechain
 *  key); a cell routing could not take (backward, R-MIX-4) is hatched. A click on an open cell adds a send, on a send offers pre/post, main
 *  output and remove; a vertical drag on a send sets its level.
 *
 *  The mixer's numbers bind (R-MIX-16): a right-click on a fader, a pan, a send's level (on a card or in
 *  the matrix) or the master fader offers the device parameter's menu (`ParamMenu`: Create Automation,
 *  Formula…, Clear Binding, Reset, Copy Address / Value / as Formula). A bound control says what drives
 *  it — a tag over the fader ("auto au_1", "= ch_3.gain"), "ƒ" by a pan or a send's level, the readout
 *  in the accent — and is drawn at the value the model publishes (`bindings[].live`): while playing it
 *  follows the engine continuously, like the playhead; stopped, a change of binding or position eases.
 *  With View › Show IDs each card, chip and send shows its id (eased).
 *
 *  Everything is a command line (`onCommand`): `set <ch>.gain|pan|mute|solo|phase|width|soloSafe=…`,
 *  `set project.masterGain=…`, `route`, `send add|delete`, `set <sd>.gain|pre=…`, `device add`,
 *  `mixer add|delete`, `set <mx|ch>.name=…`, `transport mono`. Folding, the shown tab, scroll and the dock's height
 *  are the view's.
 *
 *  Nothing snaps (§1). Every value the model sets is drawn through an eased copy — a gain or a pan
 *  set from a shell travels, mute and solo fills fade, a colour cross-fades, meters rise in 40 ms
 *  and fall in 300. A dragged fader, pan or send follows the pointer exactly (the one exemption)
 *  and the line it sends lands where it was let go. Cards are keyed: one that arrives grows from
 *  nothing, one that goes shrinks away, one that moves shrinks where it was and grows where it is;
 *  a fold eases the members' width. Tabs are keyed the same way; the highlight slides; pages
 *  cross-fade.
 */
#pragma once
#include "../Cursor.h"
#include "../Theme.h"
#include "../A11y.h"
#include "AppModel.h"
#include "../../../interstellar/app/widgets/EasedScroll.h"
#include "../../../cosmo/widgets/ContextMenu.h"
#include "../../../cosmo/widgets/HoverFade.h"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    class MixerDock : public artboard::Segment
    {
    public:
        static constexpr double kTabsH = 29.25;      // space::u(9): the browser's tab bar
        static constexpr double kTabUnderline = 2.0; // R-FAM-5: the current tab's accent underline, over the bar's foot rule
        static constexpr double kStripW = 84.5;      // space::u(26)
        static constexpr double kMasterW = 97.5;     // space::u(30)
        static constexpr double kFoldW = 29.25;      // space::u(9): an open group's header
        /** R-MIX-21: the least a card is drawn at — name, pan, a 24 px fader, the readout, M / S, the output. Above it a card is
         *  the body's height exactly (its rack band giving way first); the dock is never made shorter than this. */
        static constexpr double kMinBodyH = 162.5;   // space::u(50)
        static constexpr double kRowHeadW = 117.0;   // the matrix's row header = the lanes' header column
        static constexpr double kColHeadH = 39.0;    // space::u(12)
        static constexpr double kCellW = 61.75;      // space::u(19)
        static constexpr double kCellH = 26.0;       // space::u(8)
        static constexpr double kAddLineW = 78.0;    // space::u(24): the "+ Line" slot after a page's last card

        MixerDock();
        void bind(const solaris::AppModel &m, bool interacting);
        void layout();
        void advance(double nowMs) override;

        // tabs: 0 … mixers−1 a mixer page, then the matrix
        int tabCount() const { return (int)mMixers.size() + 1; }
        int tab() const { return mTab; }
        bool onMatrix() const { return mTab == (int)mMixers.size(); }
        void setTab(int t);
        /** R-LANE-8: bring a strip into view — its mixer's page shown, its card scrolled into view (eased) and ringed in the
         *  accent for a moment (in, held, out). The view's; nothing is sent. */
        void focusStrip(const std::string &id);
        double focusAmount(const std::string &id) const { return id == mFocusId ? mFocusAmt.value() : 0.0; } // LIVE
        bool wantsFrames() const { return !mFocusWant.empty() || mFocusUntil > 0.0 || mFocusAmt.isAnimating(); } // D-32: the ring held then fading
        artboard::Rect tabRect(int t) const;
        artboard::Rect addMixerRect() const;
        artboard::Rect toggleRect() const;
        double tabHighlightX() const { return mHiX.value(); }  // LIVE
        double pageAmount(int t) const;                         // a page's LIVE opacity

        // a strip's card on the page shown ("master" = the master's)
        artboard::Rect cardRect(const std::string &id) const;
        artboard::Rect faderRect(const std::string &id) const;
        /** R-ACCESS-1: the pages' tabs; on the page shown, each strip's fader and pan (sliders: ±0.5 dB / ±5 %, fine a
         *  tenth — ONE `set` line a step), its mute, solo and arm; the master's fader and Mono. */
        void accessibles(std::vector<A11yNode> &out);
        double faderLive(const std::string &id) const;          // the thumb's LIVE position, 0…1
        artboard::Rect panRect(const std::string &id) const;
        double panLive(const std::string &id) const;
        artboard::Rect muteRect(const std::string &id) const;
        artboard::Rect soloRect(const std::string &id) const;
        /** R-REC-1: an audio or instrument strip's arm button (R) — empty for a bus and the master — and how lit (LIVE). */
        artboard::Rect armRect(const std::string &id) const;
        double armAmount(const std::string &id) const;
        /** R-PERF-3: how frozen a strip is DRAWN (eased 0 … 1): its rack receding under the "FROZEN" pill. */
        double frozenAmount(const std::string &id) const;
        double phaseAmount(const std::string &id) const;  // R-MIX-20: its Ø, LIVE (0 … 1)
        double widthAmount(const std::string &id) const;  // … its width tag (shown while not 100 %), LIVE
        double safeAmount(const std::string &id) const;   // … a solo-safe bus's ring on its S, LIVE
        double monoAmount() const { return mMono.value(); } // … the master's Mono, lit while on, LIVE
        artboard::Rect monoRect() const;                  // … where it is (the master's pan row: a master has no pan)
        double vcaAmount(const std::string &id) const;   // R-MIX-19: a member's VCA tag, LIVE (0 none … 1 shown)
        double vcaDbShown(const std::string &id) const;  // … the dB it shows, LIVE (eased as the VCA moves)
        double muteAmount(const std::string &id) const;
        artboard::Rect outRect(const std::string &id) const;
        /** R-DEV-10: the devices a port may be on this machine (dir out | in) — each ONE `settings set port.<name>=…` line. */
        std::vector<solaris::DeviceInfo> devicesNow();
        std::vector<cosmo_v2::ContextMenu::Item> deviceItems(const std::string &dir, const std::string &port, const std::string &now);
        artboard::Rect chipRect(const std::string &id, int slot) const; // the slot's chip (a device, "+N", "+ Effect")
        int chipSlots(const std::string &id) const;
        /** R-FX-5b: a card's two sections — the title over each (0: Generator, or Input on a bus and the master; 1: Effects),
         *  where the sound comes from (an instrument's chip, an audio strip's clips, what feeds a bus or the master) and
         *  what that says; the titles as words (translated). */
        artboard::Rect sectionRect(const std::string &id, int section) const;
        artboard::Rect generatorRect(const std::string &id) const;
        std::string generatorText(const std::string &id) const;
        std::string sectionTitle(const std::string &id, int section) const;
        /** R-FX-5a/5b: an effect chip's place in its card's Effects, LIVE (a slot, eased — it slides when the rack changes),
         *  and its presence (fading in and out); −1 when the card shows no such chip. */
        double fxSlotLive(const std::string &id, const std::string &dv) const;
        double fxAlphaLive(const std::string &id, const std::string &dv) const;
        /** R-FX-5a: an effect's chip in hand — whether one is, and where the pointer has it (local, as drawn). */
        bool fxDragging() const { return mDragging && !mFxDv.empty(); }
        artboard::Rect fxDragRect() const;
        artboard::Rect sendRect(const std::string &id, int i) const;
        artboard::Rect foldRect(const std::string &bus) const;
        double foldAmount(const std::string &bus) const;
        artboard::Rect cellRect(const std::string &from, const std::string &to) const; // the matrix
        artboard::Rect addLineRect() const;          // the shown page's "+ Line" (R-MIX-13), where it is DRAWN
        double meterLive(const std::string &id, int channel) const;
        /** R-METER-2, LIVE as drawn (0…1 on the meter's −60…+6 dBFS scale): the RMS core, the held-peak line; the
         *  clip light's LIT amount and where it is (a click: `meters clear`). */
        double rmsLive(const std::string &id, int channel) const;
        double holdLive(const std::string &id, int channel) const;
        double clipAmount(const std::string &id) const;
        artboard::Rect clipRect(const std::string &id) const;
        /** R-METER-1: the master's loudness chip (its integrated LUFS; a click opens the Loudness window) and the
         *  LUFS it shows, LIVE. */
        artboard::Rect loudnessRect() const;
        double lufsLive() const { return mLufs.value(); }
        /** R-MIX-16: what a bound control's tag says ("" when the address is not bound), and its LIVE presence. */
        std::string tagText(const std::string &address) const;
        double tagAmount(const std::string &address) const;
        /** The value a control is DRAWN at: the model's live value when bound, its own otherwise. */
        double shownValue(const std::string &address) const;


        /** The fader law: 0 dB at 0.708, +6 at the top, −∞ at the bottom (gain ∝ position², +6 dB headroom). */
        static double faderPos(double dB);
        static double faderDb(double pos);

        std::function<bool(const std::string &line)> onCommand;
        std::function<void(std::vector<cosmo_v2::ContextMenu::Item> items, artboard::Point world)> onMenu;
        /** R-DEV-10: this machine's audio devices as they are NOW (`devices list`, then the model's) — for a menu of them. */
        std::function<std::vector<solaris::DeviceInfo>()> onDevices;
        std::function<void(const std::string &current, artboard::Point world, std::function<void(const std::string &)> done)> onRename;
        std::function<void()> onToggle;              // the chevron: fold the dock away or bring it back
        std::function<void(const std::string &dv)> onOpenDevice;      // a chip: the device's window (R-WIN-1)
        std::function<void()> onOpenLoudness;                         // the master's LUFS chip (R-METER-1)
        std::function<bool(const std::string &dv)> isDeviceOpen;      // its chip is outlined while it is
        std::function<void(double worldY)> onResize; // the top edge dragged (direct manipulation)
        /** R-UI-14: ↕ while its top edge is in hand, and over it. */
        Cursor dragCursor() const;
        Cursor cursorAt(const artboard::Point &local) const;
        std::function<void(const std::string &text)> onCopy;          // the host's clipboard (R-UI-11)
        std::function<double()> idsAmount;                            // View › Show IDs, eased by the screen

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override;
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }

    private:
        /** A strip's (or the master's) picture: each value the model sets, eased. */
        struct Live
        {
            artboard::AnimatedProperty fader{0.0}, pan{0.0}, mute{0.0}, solo{0.0}, dim{0.0}, colT{1.0}, arm{0.0}; // arm: R-REC-1
            artboard::AnimatedProperty frozen{0.0}; // R-PERF-3
            artboard::AnimatedProperty vca{0.0}, vcaDb{0.0}; // R-MIX-19: a member's tag — there, and the dB its VCA adds
            artboard::AnimatedProperty phase{0.0}, widthOn{0.0}, safe{0.0}; // R-MIX-20: its Ø, its width tag, a safe bus's ring
            double widthShown = 100.0;
            bool phaseLast = false, widthLast = false, safeLast = false, toolsInit = false;
            std::string vcaName;
            bool vcaLast = false, vcaInit = false;
            double vcaDbLast = 0.0;
            artboard::AnimatedProperty meter[2] = {artboard::AnimatedProperty{0.0}, artboard::AnimatedProperty{0.0}};
            artboard::AnimatedProperty rms[2] = {artboard::AnimatedProperty{0.0}, artboard::AnimatedProperty{0.0}};  // R-METER-2
            artboard::AnimatedProperty hold[2] = {artboard::AnimatedProperty{0.0}, artboard::AnimatedProperty{0.0}};
            artboard::AnimatedProperty clip{0.0};
            double faderLast = 0, panLast = 0, meterLast[2] = {0, 0}, rmsLast[2] = {0, 0}, holdLast[2] = {0, 0};
            bool clipLast = false;
            bool muteLast = false, soloLast = false, dimLast = false, placed = false, armLast = false, frozenLast = false;
            artboard::Color colFrom, colTo;
            int colLast = -1;
            // R-MIX-16: what drives the fader / pan; a change of it eases (catches up) before following the engine
            std::string gainBy, panBy;
            double gainCatchUntil = -1e9, panCatchUntil = -1e9;
        };
        /** A column on a page: a strip, or the header of the strips feeding one bus. Keyed. */
        struct Card
        {
            std::string key, id;   // id: the strip; for a header, the bus
            bool header = false;
            solaris::StripModel snap; // what it showed last: a card that goes is drawn from it as it shrinks
            double inLast = 0.0;
            artboard::AnimatedProperty in{0.0}; // presence: grows in, shrinks out
            bool placed = false, gone = false;
        };
        struct Page
        {
            std::vector<Card> cards;
            double sx = 0.0;                    // its scroll when it stopped being shown
            artboard::AnimatedProperty alpha{0.0};
            bool want = false, last = false, placed = false;
        };
        /** A tab, keyed by mixer id ("" = the matrix): eased x and presence. */
        struct Tab
        {
            std::string key, label;
            artboard::AnimatedProperty x{0.0}, in{0.0};
            double xWant = 0, xLast = 0, inLast = 0;
            bool placed = false, gone = false;
        };
        struct Toggle { artboard::AnimatedProperty a{0.0}; bool last = false, placed = false; };
        /** A bound control's tag (R-MIX-16), keyed by address: its presence and its text, cross-faded. */
        struct Tag
        {
            std::string from, to;
            artboard::AnimatedProperty a{0.0}, t{1.0};
            bool on = false, placed = false;
        };
        /** R-FX-5a/5b: a card's effect chips, keyed by "<card>><dv>" ("<card>>+more", "<card>>+add" for the two that are not
         *  devices): each in its slot of the card's Effects, eased; fading in and out — a rack changed anywhere slides. */
        struct FxChip
        {
            std::string card, dv, label;        // label: a device's (data); "+N more" and "+ Effect" are words, drawn at paint
            int kind = 0, more = 0;             // 0 a device, 1 "+N more" (more = N), 2 "+ Effect"
            bool bypass = false;
            artboard::AnimatedProperty slot{0.0}, alpha{0.0};
            double slotWant = 0.0, slotLast = -1.0, aLast = 0.0;
            bool placed = false, gone = false;
        };
        std::map<std::string, FxChip> mFx;
        std::vector<std::string> inputNames(const std::string &id) const; // R-FX-5b: what feeds a bus, or the master, by name
        // R-FX-5a: an effect's chip in hand — its card and device, where it was grabbed, where the pointer has it (local y),
        // and where it would land: an effects slot, or past the effects shown (the end of the rack)
        std::string mFxCard, mFxDv;
        double mFxGrabY = 0.0, mFxY = 0.0;
        int mFxTo = 0;
        bool mFxEnd = false;
        const std::vector<solaris::DeviceModel> *devicesOf(const std::string &id) const;
        void syncFx(double nowMs, bool fadeIn);
        void paintRack(artboard::IRenderTarget &t, const std::string &id, const std::vector<solaris::DeviceModel> &devs, double x, double w, double a,
                       double ra, const artboard::Color &col) const;
        enum class Part { None, Tab, AddMixer, ToggleDock, Resize, Header, Chip, Send, Pan, Fader, Mute, Solo, Out, Fold, Cell, AddLine, Clip, Loudness, Arm, Mono };
        struct Hit
        {
            Part part = Part::None;
            std::string id;        // a strip, "master", a bus (Fold); the row's strip (Cell)
            std::string to;        // Cell: the column
            int index = -1;        // Tab, Chip slot, Send
        };

        const solaris::StripModel *strip(const std::string &id) const;
        std::string labelOf(const std::string &target) const;
        void syncCards();
        void syncTabs();
        double cardWidth(const Card &c) const;
        double pageLeft() const { return 0.0; }
        double stripsRight() const;        // where the master begins
        double bodyTop() const;            // the cards' top (scrolled)
        double bodyH() const;
        const Page *shownPage() const;
        std::string pageKey(int t) const;
        bool cardX(const std::string &key, double &x, double &w) const;
        Hit hitAt(const artboard::Point &p) const;
        void openOut(const std::string &id, artboard::Point world);
        void openAddEffect(const std::string &id, artboard::Point world);
        void openAddLine(artboard::Point world);
        static artboard::Rect addLineAt(double x, double top) { return artboard::Rect{x + 6.5, top + 6.5, kAddLineW - 13.0, 26.0}; }
        void openSend(const solaris::SendModel &sd, const std::string &from, artboard::Point world);
        bool openParam(const Hit &h, artboard::Point world); // a number's menu (R-MIX-16); false when it is not one
        std::string formulaOf(const std::string &address) const;
        double idsShown() const { return idsAmount ? idsAmount() : 0.0; }
        void paintTag(artboard::IRenderTarget &t, const std::string &address, const artboard::Rect &r, double alpha) const;
        bool send(const std::string &line) { return onCommand ? onCommand(line) : false; }
        Live &live(const std::string &id) { return mLive[id]; }
        const Live *liveOf(const std::string &id) const;
        // painting
        void paintPage(artboard::IRenderTarget &t, const std::string &key, double alpha) const;
        void paintCard(artboard::IRenderTarget &t, const solaris::StripModel &s, double x, double w, double alpha) const;
        void paintHeader(artboard::IRenderTarget &t, const std::string &bus, const std::string &mixer, double x, double w, double alpha) const;
        void paintMaster(artboard::IRenderTarget &t, double alpha) const;
        void paintMatrix(artboard::IRenderTarget &t, double alpha) const;
        void paintFader(artboard::IRenderTarget &t, const artboard::Rect &zone, const Live &l, double alpha, bool meters = true) const;

        solaris::AppModel mModel;
        std::vector<solaris::MixerModel> mMixers;
        std::string mFocusWant, mFocusId;         // R-LANE-8: the strip to bring into view (until its card is measured); the one ringed
        artboard::AnimatedProperty mFocusAmt{0.0};
        double mFocusAsked = -1.0, mFocusUntil = -1.0;
        std::map<std::string, Live> mLive;
        std::map<std::string, Page> mPages;      // by mixer id; "" = the matrix
        std::vector<Tab> mTabs;
        std::map<std::string, Toggle> mFold;     // by bus id: true = folded (the view's)
        std::map<std::string, Toggle> mCells;    // the matrix: "from>to" — a main output's dot, a send's presence
        std::map<std::string, Tag> mTags;        // bound controls, by address
        std::map<std::string, double> mLiveOf;   // address → bindings[].live
        mutable std::map<std::string, double> mTabTextW; // measured in the paint, read by the next layout
        int mTab = 0;
        bool mInteracting = false, mBound = false, mEver = false, mWasPlaying = false;
        double mNowMs = 0.0;
        artboard::AnimatedProperty mLufs{-70.0}, mLufsOn{0.0}; // R-METER-1: the master's integrated loudness, and whether there is one
        artboard::AnimatedProperty mMono{0.0};                // R-MIX-20: the mono check, lit
        bool mMonoLast = false, mMonoInit = false;
        double mLufsLast = -144.0;
        artboard::AnimatedProperty mHiX{0.0}, mHiW{0.0};
        bool mHiInit = false;
        double mHiXLast = 0, mHiWLast = 0;
        interstellar_v1::EasedScroll mScrollX, mScrollY, mMxX, mMxY;
        cosmo_v2::HoverFade mHover;

        // a drag in flight
        Hit mPress;
        bool mDragging = false;
        double mGrab = 0.0, mStart = 0.0;
        std::string mLastSent;
    };
}
}
