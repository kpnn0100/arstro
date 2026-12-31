/*
 *  synos.camera — the full screen as numbers: what is seen in which state, where it stands and how large it is, and what a
 *  tap on the picture means (R-CAM-23…27). Pure functions of their arguments: a test asks them with no window.
 *
 *  Lengths are dp. The proposal's own numbers (docs/synos/camera-full.html, option A) are the constants here.
 */
#pragma once
#include "CameraModel.h"

namespace arstro
{
namespace camera
{
    enum class Sheet { None, Look, Monitor, Settings, Gallery };
    constexpr int kSheets = 4;  // without None

    enum class Fit { Fill, Whole };
    /** Which of the two, and whose choice it is (R-CAM-24). */
    class FitChoice
    {
    public:
        void mode(Mode m)
        {
            const bool raw = m == Mode::Raw;
            if (raw && !mInRaw) mRaw = Fit::Whole;
            mInRaw = raw;
        }
        Fit now() const { return mInRaw ? mRaw : mElse; }
        void toggle() { Fit &f = mInRaw ? mRaw : mElse; f = f == Fit::Fill ? Fit::Whole : Fit::Fill; }

    private:
        Fit mElse = Fit::Fill, mRaw = Fit::Whole;
        bool mInRaw = false;
    };

    enum class Part { Source, Take, Room, Look, Monitor, Settings, Fit, Photo, Video, Raw, Record, Gallery, Marker,
                      Histogram, Waveform, Sound, LookWords, Legend, Sheet,
                      Back, Title, Version, Play, StepBack, StepOn, Bar, Note };  // from Back on: the player's (R-CAM-29)
    constexpr int kParts = 27;

    /** Everything the page depends on. */
    struct Screen
    {
        double w = 0, h = 0, top = 0, bottom = 0;  // the surface, and what the shell draws over at both ends
        bool recording = false, finishing = false;
        bool clean = false;                        // a tap on the picture has hidden the controls
        camera::Sheet sheet = camera::Sheet::None;
        bool histogram = false, waveform = false, sound = false, look = false, legend = false;
        bool player = false, photo = false;        // a take is on show in place of the source
        double title = 0, version = 0, note = 0;   // how wide its words are; 0: none
        // how wide the words are: each from the longest form to the shortest
        double source[2] = {0, 0}, room[3] = {0, 0, 0}, take = 0, lookWords = 0, marker = 0;
    };
    struct Place
    {
        artboard::Rect r;
        bool shown = false;
        bool press = false;  // a finger can do something here
    };
    struct Layout
    {
        Place at[kParts];
        int sourceForm = 0, roomForm = 0;
        double left = 0, right = 0, under = 0;  // what is free between the two sides, below the top strip
        const Place &operator[](Part p) const { return at[(int)p]; }
    };

    namespace measure
    {
        inline constexpr double kPress = 56.0, kEdge = 16.0, kGap = 10.0, kPill = 36.0, kScopePad = 8.0;
        inline bool small(const Screen &s) { return s.h < 520.0 || s.w < 900.0; }
        inline double sheet(const Screen &s) { return small(s) ? 330.0 : 372.0; }
        inline double sheetPad(const Screen &s) { return small(s) ? 14.0 : 20.0; }
        inline double shutter(const Screen &s) { return small(s) ? 76.0 : 84.0; }
    }

    Layout place(const Screen &s);
    /** The player's page: the live page's parts are all away. */
    Layout placePlayer(const Screen &s);

    /** The picture on a `w` × `h` screen: one scale for both directions. `whole` 0 covers the screen, 1 shows all of it, and
     *  between them is the way from one to the other. */
    artboard::Rect pictureRect(double w, double h, double picW, double picH, double whole);

    /** Is this point the picture itself, with no control over it? A locked control is a control. */
    bool bare(const Layout &l, double x, double y);

    enum class Tap { Nothing, CloseSheet, Hide, Show };
    Tap tapOnPicture(const Screen &s, const Layout &l, double x, double y);

    /** The dot of a take: `ms` since it began. A loop that begins and ends lit. */
    double blink(double ms);
}
}
