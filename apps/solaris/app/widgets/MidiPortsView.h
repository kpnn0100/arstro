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
        static constexpr double kHeadH = 30.0, kDeviceH = 32.0, kPortH = 124.0, kGap = 12.0;
        enum Part { kNameDevice = 1, kAdd, kName, kFrom, kDown, kUp, kRange, kChannel, kOn, kRemove, kKeys };
        static constexpr int kFirstKey = 21, kLastKey = 108; // the piano: A0 … C8

        void bind(const solaris::AppModel &m);
        void advance(double nowMs);
        /** LIVE: what it takes on the page now (rows growing in and shrinking out). */
        double height() const;
        /** At `oy` on a page `w` wide. */
        void paint(artboard::IRenderTarget &t, double w, double oy) const;
        /** The pointer, in the page's own coordinates; `click` true when it was on a control. */
        void hover(const artboard::Point &p, bool inside);
        bool click(const artboard::Point &p, const artboard::Point &world);

        /** The range drawn on a port's piano: `press` true when it began on one; `drag` follows the pointer; `release`
         *  sends ONE line, or nothing when it never moved. A double-click takes every key. */
        bool press(const artboard::Point &p);
        bool drag(const artboard::Point &p);
        bool release();
        bool doubleClick(const artboard::Point &p);
        bool dragging() const { return !mGrabbed.empty(); }
        /** A key of a port's piano as last drawn, page coordinates. */
        artboard::Rect keyRect(const std::string &name, int pitch) const;
        double keyInRange(const std::string &name, int pitch) const; // LIVE: 1 taken, 0 not
        double keyNamed(const std::string &name, int pitch) const;   // LIVE: its name over it
        double keyHeld(const std::string &name, int pitch) const;    // LIVE: 1 pressed on the keyboard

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
            struct Key { LiveAmount in, held, named; };
            std::vector<Key> keys = std::vector<Key>(kLastKey - kFirstKey + 1);
            bool leaving = false;
        };
        static artboard::Rect keyIn(const artboard::Rect &piano, int pitch);
        static int keyAt(const artboard::Rect &piano, const artboard::Point &p);
        void paintKeys(artboard::IRenderTarget &t, const PortRow &r, const artboard::Rect &piano, double a) const;
        PortRow *row(const std::string &name);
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
        std::string mHoverPort; // the piano under the pointer, and its key
        int mHoverPitch = -1;
        std::string mGrabbed;   // the port whose piano is being dragged on
        artboard::Rect mGrabbedPiano;
        artboard::Point mGrabAt;
        int mAnchor = 0, mEnd = 0;
        bool mMoved = false;
    };
}
}
