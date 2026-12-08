/*
 *  solaris_ui — AnalogFace: an instrument's parameters as a hardware synth panel (R-UI-12) — the body of
 *  its DevicePanel in Solaris's window and in the plugins' own editor (R-VST-7), so a Basic Synth looks the
 *  same in either.
 *
 *  Still GENERATED from the registry (law 2, R-UI-5): nothing here knows a synth from a drum machine.
 *  Every parameter group (the prefix before a name's dot) is a MODULE, titled by the registry's group label
 *  (`devices[].groups`, REQ-device-10), in the registry's order with the ungrouped last; a number is a KNOB
 *  (a 270° dial, its arc in the accent from the minimum — or from zero for a range that spans it — detents
 *  for a whole-number range of a few steps); a choice is a SWITCH (a row of keys, each the choice's shape
 *  or its name, the chosen one lit by a light that slides). A module whose parameters say so gets a
 *  SCREEN: a `wave` choice draws the oscillator (its level, its octave, its unison voices spread by the
 *  detune); `cutoff` + `res` draw the filter's response (the DSP library's own documented prototype,
 *  `responseDb`, measured against the filter by the plugin tests); `attack` `decay` `sustain` `release`
 *  draw the envelope (linear stages, as the library's ADSR). A parameter the library adds tomorrow is a
 *  knob in its module with no code here.
 *
 *  Modules flow left to right and wrap with the width (design rule R4); a row's modules share its height
 *  and its spare width. Every value is drawn eased (design rule §1): a value set anywhere turns its knob
 *  there and every screen redraws through the turning knob; the light of a switch slides, so a screen
 *  morphs between shapes; the last change is lit (R-WIN-2). A drag is direct manipulation — the knob is
 *  the pointer's — and each step that moved the value is ONE `set` line through the panel, as a slider's
 *  was. A bound parameter (a formula, an automation) names its binding under its knob, follows its live
 *  value and takes no drag (its menu clears it). Show IDs puts each address over its label (R-UI-11).
 */
#pragma once
#include "../Theme.h"
#include "AppModel.h"
#include "../../../cosmo/widgets/HoverFade.h"
#include <functional>
#include <string>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    class DevicePanel;

    class AnalogFace : public artboard::Segment
    {
    public:
        // the module ladder (space::u = 3.25 px)
        static constexpr double kDial = 39.0;       // u(12): a knob's diameter
        static constexpr double kCellW = 65.0;      // u(20): a knob's column
        static constexpr double kCellH = 78.0;      // u(24): its dial, its label, its value, and air under them
        static constexpr double kKeysH = 22.75;     // u(7): a switch's keys
        static constexpr double kSwitchH = 45.5;    // u(14): the keys and the label under them
        static constexpr double kKeyGap = 3.25;     // u(1)
        static constexpr double kKeyMinW = 29.25;   // u(9)
        static constexpr double kKeyMaxW = 42.25;   // u(13)
        static constexpr double kScreenH = 58.5;    // u(18): a module's screen
        static constexpr double kTitleH = 26.0;     // u(8)
        static constexpr double kPad = 9.75;        // u(3)
        static constexpr double kGap = 6.5;         // u(2): between modules, and a screen's margin
        static constexpr int kMaxCols = 4;
        static constexpr double kTurnPx = 195.0;    // u(60): a drag this far is the whole turn; Shift is 5× finer
        enum class Screen { None, Wave, Filter, Envelope, Lfo };
        /** R-UI-19: how the face is DRAWN. `Flat` is the Arstro panel every instrument has (R-UI-12). `Hardware` is
         *  Pulsar's: the same modules, knobs and switches — the same layout rules, gestures and command lines — drawn
         *  as a machine seen from the front in parallel projection, lit from above: an anodised plate between two
         *  wooden cheeks, a nameplate, each module a raised plate held by four screws, a knob a knurled cap standing
         *  on a skirt and casting a shadow, its value an LED arc, a switch a row of keys that light, a screen glass
         *  set into the plate. Set before `build`. */
        enum class Skin { Flat, Hardware, Neon };  // Neon (R-UI-21): Hardware's layout and behaviour, drawn as glass and light
        Skin skin = Skin::Flat;
        std::string brand;                          // the nameplate's word (the instrument's label), Hardware only
        static constexpr double kCheekW = 22.75;    // u(7): a wooden cheek
        static constexpr double kBrandH = 42.25;    // u(13): the nameplate's strip
        bool hardware() const { return skin != Skin::Flat; }   // a machine's layout: insets, larger controls, pages, selectors
        bool neon() const { return skin == Skin::Neon; }
        // … and its controls are a size larger, as a machine's are: there is a cap, a skirt and a scale to draw
        double dial() const { return neon() ? kDial : hardware() ? 45.5 : kDial; }          // u(14); Neon's ring needs no skirt: u(12)
        double cellW() const { return neon() ? 58.5 : hardware() ? 68.25 : kCellW; }       // u(21); u(18)
        double cellH() const { return neon() ? 74.75 : hardware() ? 84.5 : kCellH; }       // u(26); u(23)
        int maxCols() const { return hardware() ? 6 : kMaxCols; }     // twelve knobs in two rows, so the face stays low
        double sideInset() const { return kPad + (hardware() ? kCheekW : 0.0); }  // the modules' left and right margin
        double topInset() const { return kPad + (hardware() ? kBrandH : 0.0); }   // … and where the first row begins

        explicit AnalogFace(DevicePanel &owner);
        void build(const solaris::DeviceModel &d);
        void bind(const solaris::DeviceModel &d, const std::vector<solaris::BindingModel> &bindings);
        /** The modules flowed into `width`, in content coordinates (before scrolling); the content's height. */
        double layoutFor(double width);
        double contentHeight() const { return mContentH; }
        double scroll = 0.0;                        // the panel's eased scroll, set each frame
        void advance(double nowMs) override;

        // ── R-UI-20: pages. An instrument whose registry groups name pages (REQ-device-13) shows ONE page of modules
        //    at a time, picked by a row of tabs in the nameplate (Hardware skin; the Flat skin shows every module). The
        //    page leaving fades out, then the one arriving fades in; the tabs' light slides. The view's, like scroll:
        //    not a command, not saved. A parameter revealed (a menu, a shell's `set`) brings its page.
        int pageCount() const { return hardware() ? (int)mPages.size() : 0; }
        std::string pageTitle(int k) const { return k >= 0 && k < (int)mPages.size() ? mPages[(size_t)k] : std::string(); }
        int page() const { return mPageNext >= 0 ? mPageNext : mPage; }   // where it is, or is going
        void setPage(int k, bool eased = true);
        void showPageOf(const std::string &param);
        artboard::Rect tabRect(int k) const;
        double pageAmount() const { return mPageFade.value(); }           // LIVE: the modules' opacity
        /** The tallest page's content at `width` — what a window that never scrolls must hold. */
        double tallestPage(double width);
        // ── R-UI-20: a SELECTOR — a choice of more than six (an LFO's seventeen lengths, the matrix's eighty-eight
        //    destinations — more than five) is a small display with a step either side, not a row of keys: click a step, or drag it
        //    as a knob (8 px a choice). Hardware skin.
        static constexpr int kSelectorOver = 5;
        static constexpr double kSelectorW = 162.5;    // u(50)
        static constexpr double kStepW = 22.75;        // u(7)
        static constexpr double kStepPx = 8.0;
        bool isSelector(int i) const { return i >= 0 && i < controlCount() && mControls[(size_t)i].selector; }
        /** A module's own switch — its group's `on`, off / on — is a lamp key in the module's title, not a row of its
         *  own: one click turns the module on or off (`keyRect(i, 0 or 1)` is that key). Hardware skin. */
        bool isPower(int i) const { return i >= 0 && i < controlCount() && mControls[(size_t)i].power; }
        static constexpr double kPowerW = 35.75;       // u(11)
        static constexpr double kPowerNarrowW = 16.25; // u(5): in a module too narrow for the word
        artboard::Rect stepRect(int i, int dir) const; // −1 previous, +1 next

        // ── R-UI-22: a DESIGNED layout (FaceLayouts.h). `designWidth` > 0: the face is laid out at that width whatever
        //    the window's, centred in a wider one — a window's size never moves a control. `fixed`: per page, each
        //    module's rectangle and knob columns; a module of several groups is a STACK with a tab per group.
        /** `side` (R-UI-26): the module's knobs stand in a column BESIDE its screen, its switches share one row under it —
         *  a short module with a large screen (the LFO, whose screen is drawn into). */
        struct FixedModule { std::vector<std::string> prefixes; double x = 0, y = 0, w = 0, h = 0; int cols = 4; bool side = false; };
        struct FixedPage { std::string page; std::vector<FixedModule> modules; };
        std::vector<FixedPage> fixed;
        double designWidth = 0.0;
        double originX() const { return mOriginX; }              // where the design's left edge is in the face
        int stackOf(int section) const { return mSections[(size_t)section].stack; }   // −1: not stacked
        int stackTab(int stack) const { return stack >= 0 && stack < (int)mStackTab.size() ? mStackTab[(size_t)stack] : 0; }
        void setStackTab(int stack, int k);
        artboard::Rect stackTabRect(int section) const;          // a stacked group's tab, in its module's title
        // ── R-UI-22: modulation by hand. A group that is one of the matrix's sources (its title is a choice of
        //    `mod1.source`: LFO 1, Env 2 …) carries a BADGE in its title; dragged onto a knob the matrix may move, it
        //    takes the first free slot — ONE `set` line: the slot's source, destination and amount. A knob that is
        //    moved shows the reach as a second arc and carries a DOT: dragged, it is that slot's amount;
        //    double-clicked, the slot is cleared.
        static constexpr double kModAmount = 0.5;                // what a drop starts a slot at
        static constexpr double kModPx = 120.0;                  // a dot dragged this far is the whole amount
        int sourceOf(int section) const { return mSections[(size_t)section].source; } // its index in `mod1.source`; −1: not one
        /** What is dragged: a source's own TAB in its stack (R-UI-23 — the badge of R-UI-22 is gone). */
        artboard::Rect sourceRect(int section) const { return mSections[(size_t)section].source >= 0 ? stackTabRect(section) : artboard::Rect{}; }
        // ── R-UI-23: an LFO's own curve. With its shape "custom" the LFO's screen IS an editor: its points (the
        //    registry's `<lfo>.points`, `.p1x`, `.p1y` … — never knobs) are handles; a handle dragged is ONE `set` line
        //    of its x and y a step; a double-click on the curve adds a point, on a handle removes it (one line: the
        //    count and every point that moved); a double-click on a screen of another shape makes it custom.
        artboard::Rect screenRect(int section) const;            // a module's screen (empty: none, or hidden)
        // ── R-UI-35: an oscillator that reads tables (it has a wave and a position). Its wave's choices are the
        //    shapes, then the tables; with a table chosen its screen draws the table's frames one behind another, the
        //    frame at the position lit. Its wave's name clicked lists every choice.
        static constexpr int kShapes = 4;                        // saw, pulse, triangle, sine — the choices before the tables
        bool tableSection(int section) const;
        bool tableShown(int section) const;                      // … and a table is what it plays now
        bool customCurve(int section) const;                     // an LFO whose shape is "custom"
        int curvePoints(int section) const;
        artboard::Point curvePoint(int section, int k) const;    // its k-th point: x 0 … 1, y −1 … 1
        artboard::Rect curveHandleRect(int section, int k) const;
        // ── R-UI-23: what a host of the face may put in the nameplate (Neon): a preset's name between two steps, a
        //    line of status after it, a level meter at the right. Unset: not drawn.
        std::function<std::string()> presetName, statusText;
        std::function<void(int)> onPresetStep;
        std::function<void()> onPresetOpen;                      // the name clicked: a host's list of presets
        std::function<void()> onPresetSave, onPresetSaveAs;      // P-UI-8: the nameplate's Save and Save As (a host's)
        std::function<bool()> presetEditing;                     // P-UI-8: the name is being typed (drawn as a field)
        std::function<double()> level;                           // 0 … 1, linear
        artboard::Rect presetRect(int dir) const;                // −1 previous · 0 the whole bar · +1 next
        artboard::Rect presetSaveRect(int which) const;          // P-UI-8: 0 Save · 1 Save As, after the bar (empty: no host)
        double switchH() const { return neon() ? 32.5 : kSwitchH; } // Neon's keys carry no caption under them
        artboard::Rect modDotRect(int i) const;                  // empty when nothing moves the knob
        int modSlotOf(const std::string &param) const;           // 1 … 8, the first slot moving it; 0: none
        double modAmountOf(const std::string &param) const;      // the sum of its slots' amounts
        bool draggingSource() const { return mSrcDrag >= 0; }
        int dropTarget() const { return mSrcTarget; }            // the knob a dragged badge is over; −1

        // ── what a test aims at and reads (LOCAL to the face, scrolled) ──
        int controlCount() const { return (int)mControls.size(); }
        int controlIndex(const std::string &param) const;
        std::string controlParam(int i) const;
        bool isKnob(int i) const { return i >= 0 && i < controlCount() && mControls[(size_t)i].knob; }
        artboard::Rect controlRect(int i) const;    // the whole cell
        artboard::Rect dialRect(int i) const;       // a knob's dial; a switch's keys
        artboard::Rect keyRect(int i, int choice) const;
        double contentTop(int i) const;             // unscrolled, for revealing it
        int sectionCount() const { return (int)mSections.size(); }
        std::string sectionTitle(int s) const { return mSections[(size_t)s].title; }
        std::string sectionPrefix(int s) const { return mSections[(size_t)s].prefix; }
        artboard::Rect sectionRect(int s) const;
        Screen sectionScreen(int s) const { return mSections[(size_t)s].screen; }
        double sectionTop(const std::string &prefix) const; // unscrolled; −1 when there is none
        double turnLive(const std::string &param) const;    // a knob's DRAWN turn 0…1 (eased)
        double turnTarget(const std::string &param) const;  // … and where it is going
        double lightLive(const std::string &param) const;   // a switch's light, as a choice index (slides)
        double litAmount(const std::string &param) const;   // the last change's light (eased)
        std::string valueText(const std::string &param) const;
        int controlAt(const artboard::Point &local) const;  // −1: none
        bool dragging() const { return mDrag >= 0; }

        /** The filter screen's curve: the DSP library's documented analog prototype of its state-variable
         *  filter — StateVariableFilter (S4) LP 1/D, BP s/D, HP s²/D, Notch (s²+1)/D with D = s² + s/Q + 1,
         *  s = j·w, w = f/fc — at (S5)'s Q(res) = 0.7071·2^(5.5·res). Public: the plugin tests measure the
         *  real filter against it, so the screen cannot drift from the sound. */
        static double responseDb(const std::string &mode, double w, double res);

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override;
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }

    private:
        struct Control
        {
            solaris::ParamModel spec;               // value, formula — the model's
            int section = 0;
            bool knob = true;                       // a number; else a switch (a choice)
            bool selector = false;                  // … or, of many choices, a selector (R-UI-20)
            bool curve = false;                     // R-UI-23: a point of an LFO's curve — drawn on its screen, never a knob
            int modSlot = 0;                        // R-UI-22: the first matrix slot moving it (1 … 8), 0: none
            double modAmount = 0.0;                 // … and its slots' amounts, summed
            bool power = false;                     // … or a module's own off / on (`<group>.on`): a lamp key in its title (R-UI-20)
            artboard::Rect cell;                    // content coordinates
            double turn = 0.0, turnLast = 0.0;      // a knob: where it is going (0…1) …
            artboard::AnimatedProperty shown{0.0};  // … and where it is DRAWN
            artboard::AnimatedProperty light{0.0};  // a switch: the light, as a choice index
            int choice = 0, choiceLast = 0;
            artboard::AnimatedProperty lit{0.0};
            bool placed = false, litLast = false;
            bool bound = false;                     // a formula or an automation decides it
        };
        struct Section
        {
            std::string prefix, title;
            Screen screen = Screen::None;
            std::vector<int> controls;              // in the registry's order
            int knobs = 0, switches = 0, cols = 1, rows = 0;
            double naturalW = 0.0, naturalH = 0.0;
            artboard::Rect box;                     // content coordinates
            int stack = -1, stackIndex = 0;         // R-UI-22: its module is shared, a tab each
            int source = -1;                        // … it is the matrix's source of this index
            int fixedCols = 0;                      // … its designed knob columns (0: generated)
            int page = 0;                           // R-UI-20
            bool hidden = false;                    // … on another page: no box, no controls
            double screenH = kScreenH;              // a Hardware screen takes its row's spare height
            bool side = false;                      // R-UI-26: knobs beside the screen, switches in one row (its design's)
            double screenW = 0.0;                   // … the screen's width then (0: the module's)
        };
        int find(const std::string &section, const std::string &suffix, int s) const; // a control of section s by its name's tail
        double liveValue(int i) const;              // a control's DRAWN value, engineering units
        void paintKnob(artboard::IRenderTarget &t, const Control &c, int i, const artboard::Rect &cell) const;
        void paintSwitch(artboard::IRenderTarget &t, const Control &c, int i, const artboard::Rect &cell) const;
        void paintScreen(artboard::IRenderTarget &t, const Section &s, int si, const artboard::Rect &r) const;
        // the Hardware skin (R-UI-19)
        void paintChassis(artboard::IRenderTarget &t) const;
        void paintPlate(artboard::IRenderTarget &t, const Section &s, const artboard::Rect &box) const;
        void paintKnobHardware(artboard::IRenderTarget &t, const Control &c, int i, const artboard::Rect &cell) const;
        void paintSwitchHardware(artboard::IRenderTarget &t, const Control &c, int i, const artboard::Rect &cell) const;
        void paintGlass(artboard::IRenderTarget &t, const artboard::Rect &r) const;
        void paintSelector(artboard::IRenderTarget &t, const Control &c, int i, const artboard::Rect &cell) const;
        void paintTabs(artboard::IRenderTarget &t) const;
        void paintPower(artboard::IRenderTarget &t, const Control &c, int i, const artboard::Rect &cell) const;
        /** A screen's trace and its fill: the theme's accent, or the Neon face's cyan. */
        artboard::Color trace(double alpha = 1.0) const;
        void send(const Control &c, const std::string &value) const;

        DevicePanel &mOwner;
        std::vector<Control> mControls;
        std::vector<Section> mSections;
        std::string mLastChanged;
        std::vector<solaris::TableModel> mTables;                // R-UI-35: the device's own tables, as the model has them
        double mContentH = 0.0, mWidth = 0.0, mNowMs = 0.0;
        int mPress = -1, mDrag = -1;
        double mPressY = 0.0, mPressTurn = 0.0;
        std::string mSent;                          // the last value a drag sent (a step that moved nothing says nothing)
        void placeInside(Section &s);               // a module's screen, switches and knobs in its box
        bool visible(const Section &s) const;       // on the page shown and, in a stack, the tab shown
        void assign(int section, int control);      // a badge dropped on a knob
        void refreshMods();
        std::vector<int> mStackTab;                 // R-UI-22: the tab shown, per stack
        std::vector<artboard::Rect> mStackBox;      // … and the stack's box (content coordinates)
        std::vector<std::string> mDestNames;        // the matrix's destinations (`mod1.dest`'s choices)
        double mOriginX = 0.0, mLayoutW = 0.0;
        int mSrcPress = -1, mSrcDrag = -1, mSrcTarget = -1, mModDrag = -1;
        int mCurveSec = -1, mCurvePt = -1;          // R-UI-23: a handle in the hand
        artboard::Rect curveInner(int section) const;
        void sendCurve(int section, const std::vector<artboard::Point> &pts) const;
        artboard::Point mSrcPos{};
        double mModStart = 0.0;
        std::vector<std::string> mPages;            // R-UI-20
        int mPage = 0, mPageNext = -1, mPressChoice = 0;
        artboard::AnimatedProperty mPageFade{1.0}, mTabAt{0.0};
        cosmo_v2::HoverFade mHover;
    };
}
}
