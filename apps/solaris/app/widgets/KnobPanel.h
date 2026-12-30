/*
 *  solaris_ui — KnobPanel: the song's macro knobs — the content of the Macro Knobs window (R-CTRL-4, R-WIN).
 *
 *  Each knob: its dial (a vertical drag turns it, as a MIDI control does), its name, the control that turns it (a click
 *  CAPTURES the next one moved), and every number it moves — where it is, its value with the knob at the bottom and at the
 *  top, and its value now. "+ Destination…" finds a number through menus; a parameter's own menu (ParamMenu) links it from
 *  the other side. Every control is ONE line, and what a knob moves is the model's list.
 */
#pragma once
#include "AppModel.h"
#include "LiveText.h"
#include "ParamMenu.h"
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
    class KnobPanel : public artboard::Segment
    {
    public:
        static constexpr double kHeaderH = 35.75; // the Macros window's
        static constexpr double kTopH = 40.0, kLineH = 24.0, kFootH = 32.0; // a knob: its name's line, a line a destination, "+ Destination…"
        enum Part { kAdd = 1, kDial, kName, kControl, kRemove, kLinkTo, kFrom, kTo, kUnlink };

        void bind(const solaris::AppModel &m);
        void layout() {}
        void advance(double nowMs) override;

        // what a test aims at and reads (from the last paint, local coordinates; LIVE values)
        artboard::Rect rectOf(Part part, const std::string &knob = std::string(), const std::string &address = std::string()) const;
        double turned(const std::string &knob) const;      // where its dial is drawn, 0 … 1
        double rowAmount(const std::string &knob) const;
        double learning(const std::string &knob) const;
        double linkAmount(const std::string &knob, const std::string &address) const;
        /** An address's value in its own words: "1.20 kHz", "-6.0 dB". */
        std::string valueText(const std::string &address, double v) const;

        std::function<bool(const std::string &line)> onCommand;
        std::function<void(std::vector<cosmo_v2::ContextMenu::Item> items, artboard::Point world)> onMenu;
        std::function<void(const std::string &current, artboard::Point world, std::function<void(const std::string &)> done)> onRename;
        std::function<void(const std::string &text)> onCopy;

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override;
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }

    private:
        struct Link
        {
            solaris::KnobLinkModel m;
            LiveText name, from, to;
            LiveAmount amount, now;
            bool leaving = false;
        };
        struct Row
        {
            solaris::KnobModel m;
            std::vector<Link> links;
            LiveText name, control, note;
            LiveAmount amount, turn, learning;
            bool leaving = false;
            double height() const;
        };
        struct Hit { Part part; std::string knob, address; artboard::Rect r; };
        using Items = std::vector<cosmo_v2::ContextMenu::Item>;

        bool send(const std::string &line) const { return onCommand && onCommand(line); }
        const Hit *hitAt(const artboard::Point &p) const;
        int hoverOf(const Hit &h) const;
        double liveOf(const std::string &address, double own) const;
        const solaris::ParamModel *param(const std::string &address) const;
        void openDestinations(const std::string &knob, const artboard::Point &world) const;
        void editEnd(const Hit &h, const artboard::Point &world) const;
        void openDial(const std::string &knob, const artboard::Point &world) const;
        void flush(double nowMs, bool now);

        solaris::AppModel mModel;
        std::vector<Row> mRows;
        bool mPlaced = false;
        LiveAmount mEmpty;
        cosmo_v2::HoverFade mHover;
        interstellar_v1::EasedScroll mScroll;
        mutable std::vector<Hit> mHits;
        // the dial under the hand: it follows every move; its line goes at most once a frame's time, the newest only
        std::string mHeld;
        double mHeldAt = 0.0, mHeldFrom = 0.0, mHeldY = 0.0, mSentMs = -1e9;
        bool mUnsent = false;
    };
}
}
