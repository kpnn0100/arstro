/*
 *  solaris_ui — MacroPanel: the song's macros — the content of the Macros window (R-CTRL-3, R-WIN).
 *
 *  Each macro: its trigger (a click CAPTURES the next key or control used), what its press does and what the next press
 *  does instead, said in words; "+ Do…" builds the lines from menus, Record keeps what is done in the window until it is
 *  stopped. Every control is ONE `macro …` line, and what a macro does is said from the model's lines.
 */
#pragma once
#include "AppModel.h"
#include "LiveText.h"
#include "../../../cosmo/widgets/ContextMenu.h"
#include "../../../cosmo/widgets/HoverFade.h"
#include "../../../interstellar/app/widgets/EasedScroll.h"
#include <functional>
#include <string>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    /** A macro's lines as a person would say them: "Voice Chorus Mix 0.6  ·  Strings on". */
    /** The same, a thing it does each. `brief` (a pad): a device's number without its line and device, its value with its unit. */
    std::vector<std::string> macroItems(const std::vector<solaris::StripModel> &strips, const std::vector<solaris::SceneModel> &scenes, const std::string &script, bool brief = false);
    std::string macroWords(const std::vector<solaris::StripModel> &strips, const std::vector<solaris::SceneModel> &scenes, const std::string &script);

    class MacroPanel : public artboard::Segment
    {
    public:
        static constexpr double kHeaderH = 35.75; // space::u(11), as the Loudness window's
        static constexpr double kRowH = 110.0;
        enum Part { kAdd = 1, kName, kTrigger, kRun, kOn, kRemove, kDo, kRecord };

        void bind(const solaris::AppModel &m);
        void layout() {}
        void advance(double nowMs) override;

        // what a test aims at and reads (from the last paint, local coordinates; LIVE values)
        artboard::Rect rectOf(Part part, const std::string &macro = std::string()) const;
        double rowAmount(const std::string &macro) const;
        double flash(const std::string &macro) const;    // 1 as it runs, falling
        double learning(const std::string &macro) const;
        double recording(const std::string &macro) const;
        /** A script in the window's words: "Turn Drums on · midi1 +1". */
        std::string inWords(const std::string &script) const;

        std::function<bool(const std::string &line)> onCommand;
        std::function<void(std::vector<cosmo_v2::ContextMenu::Item> items, artboard::Point world)> onMenu;
        std::function<void(const std::string &current, artboard::Point world, std::function<void(const std::string &)> done)> onRename;

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override;
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }

    private:
        struct Row
        {
            solaris::MacroModel m;
            LiveText name, trigger, does, again, onText, record, problem;
            LiveAmount amount, on, learning, recording, engaged;
            artboard::AnimatedProperty flash{0.0};
            long long ran = -1;
            bool leaving = false;
        };
        struct Hit { Part part; std::string owner; artboard::Rect r; };
        using Items = std::vector<cosmo_v2::ContextMenu::Item>;

        void send(const std::string &line) const { if (onCommand) onCommand(line); }
        /** `line` added to what a macro does; `back` to its second press ("" = the same at both). */
        void add(const std::string &macro, const std::string &line, const std::string &back) const;
        void openDo(const std::string &macro, const artboard::Point &world) const;
        const solaris::MacroModel *macro(const std::string &id) const;
        int hoverOf(Part part, const std::string &owner) const;

        solaris::AppModel mModel;
        std::vector<Row> mRows;
        bool mPlaced = false;
        LiveAmount mEmpty;
        cosmo_v2::HoverFade mHover;
        interstellar_v1::EasedScroll mScroll;
        mutable std::vector<Hit> mHits;
    };
}
}
