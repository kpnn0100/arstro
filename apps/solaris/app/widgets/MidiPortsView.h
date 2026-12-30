/*
 *  solaris_ui — MidiPortsView: Settings › MIDI's first part (R-MIDI-4): the MIDI devices connected now, each with
 *  "Name it midi1", and the named ports a song and a macro use — what feeds each, and its filter.
 *
 *  Not a Segment: the sheet's MIDI page draws it (as it draws its rows), hands it the pointer, and gives it the room its
 *  eased `height()` asks for. Every control is ONE `midi …` line; everything shown is the model's, eased.
 */
#pragma once
#include "AppModel.h"
#include "LiveText.h"
#include "../../../cosmo/widgets/ContextMenu.h"
#include "../../../cosmo/widgets/HoverFade.h"
#include <functional>
#include <string>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    class MidiPortsView
    {
    public:
        static constexpr double kHeadH = 30.0, kDeviceH = 32.0, kPortH = 64.0, kGap = 12.0;
        enum Part { kNameDevice = 1, kAdd, kName, kFrom, kDown, kUp, kRange, kChannel, kOn, kRemove };

        void bind(const solaris::AppModel &m);
        void advance(double nowMs);
        /** LIVE: what it takes on the page now (rows growing in and shrinking out). */
        double height() const;
        /** At `oy` on a page `w` wide. */
        void paint(artboard::IRenderTarget &t, double w, double oy) const;
        /** The pointer, in the page's own coordinates; `click` true when it was on a control. */
        void hover(const artboard::Point &p, bool inside);
        bool click(const artboard::Point &p, const artboard::Point &world);

        /** Where a control was last drawn, page coordinates: a port's by its name, a device's by its id. */
        artboard::Rect rectOf(Part part, const std::string &owner = std::string()) const;
        double portAmount(const std::string &name) const; // LIVE
        double learnAmount(const std::string &name) const; // LIVE: its range chip lit, waiting for two keys

        std::function<void(const std::string &line)> onCommand;
        std::function<void(std::vector<cosmo_v2::ContextMenu::Item> items, artboard::Point world)> onMenu;
        std::function<void(const std::string &current, artboard::Point world, std::function<void(const std::string &)> done)> onRename;

    private:
        struct DeviceRow
        {
            std::string id;
            LiveText name, feeds;
            LiveAmount on, amount, named;
            bool leaving = false, listening = false;
        };
        struct PortRow
        {
            solaris::MidiRouteModel m;
            LiveText name, from, transpose, live, range, channel, onText;
            LiveAmount on, amount, connected, learning;
            bool leaving = false;
        };
        struct Hit { Part part; std::string owner; artboard::Rect r; };

        std::string freeName() const;
        std::vector<cosmo_v2::ContextMenu::Item> sources(const std::string &port, const std::function<void(const std::string &)> &pick) const;
        const solaris::MidiRouteModel *port(const std::string &name) const;
        void set(const std::string &name, const std::string &flags) const;
        int hoverOf(Part part, const std::string &owner) const;

        std::vector<DeviceRow> mDevices;
        std::vector<PortRow> mPorts;
        std::string mLearning;
        bool mPlaced = false;
        LiveAmount mNoDevices, mNoPorts; // the empty lines' heights
        cosmo_v2::HoverFade mHover;
        mutable std::vector<Hit> mHits; // from the last paint
        std::string mHoverKey;
    };
}
}
