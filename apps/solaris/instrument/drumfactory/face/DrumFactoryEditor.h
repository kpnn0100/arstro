/*
 *  solaris_ui — DrumFactoryEditor: Drum Factory's face — a drum you DRAW, kept in tune (R-INST-15, R-UI-24).
 *
 *  The face of the DSP library's `drumfactory` in its plugin's editor and in Solaris's window, the Arstro look
 *  (cosmo's tokens, one accent). It is the prototype the user chose (apps/drumfactory/prototypes, direction B):
 *
 *    the WAVE   drawn into with a tool — Pencil (samples), Smooth (edges rubbed out), Level (a stretch louder or
 *               quieter), Fade (a stretch that dies away: the device's `fade.*`, kept apart from the samples). A ruler
 *               names every cycle by its note and cents; a GUIDE note's lines, one cycle of it apart, are what to draw
 *               against; under the pointer, ghost lines show one cycle of the nearest notes.
 *    the TONE CURVE  the note of every drawn cycle on a lane ruled a line a note: a cycle dragged onto a line (or many
 *               swept across) is RETUNED — the wave re-timed, each cycle resampled to its note's length; Snap all,
 *               Even out, Tail to one note. A rough drawing lands in tune.
 *    the KICKS  every kind of kick (the library's recipes) to start from; New blank to draw from nothing.
 *    the VIEW   Ctrl+wheel zooms at the pointer, the wheel moves along, Ctrl+drag (or the overview strip) drags the
 *               view. Only a drawing step is a press without Ctrl.
 *
 *  Platform-free and host-free: it reads and writes through `DrumAccess` — parameters by name in engineering units,
 *  the sound, and `commit` (a drawn sound and the root it ends on: ONE edit, at the release). Every value it shows is
 *  drawn from what the host holds; a sound replaced from outside (a preset, undo) arrives by its revision.
 */
#pragma once
#include "../../../app/Theme.h"
#include "../../../../cosmo/widgets/HoverFade.h"
#include <functional>
#include <string>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    /** What Drum Factory's face edits, through its host. */
    struct DrumAccess
    {
        virtual ~DrumAccess() = default;
        virtual double value(const std::string &param) const = 0;   // engineering units
        virtual void set(const std::string &param, double v) = 0;   // ONE edit
        virtual const std::vector<float> &sample() const = 0;       // mono
        virtual double sampleRate() const = 0;
        virtual int sampleRevision() const = 0;                     // moves when the sound changes outside the face
        /** A drawn sound and the root it is tuned to — ONE edit (an undo step in Solaris; the host's edits in a plugin). */
        virtual void commit(const std::vector<float> &mono, double rate, int root) = 0;
        virtual void play(int pitch, int velocity) { (void)pitch; (void)velocity; }
    };

    class DrumFactoryEditor : public artboard::Segment
    {
    public:
        static constexpr double kWidth = 1120.0, kHeight = 720.0;
        enum class Tool { Pencil, Smooth, Level, Fade };
        struct Cycle { long a, b; double note; };                    // a rising zero crossing to the next; its note

        explicit DrumFactoryEditor(DrumAccess &access);
        void advance(double nowMs) override;

        // ── what a test (or a host) aims at and reads — LOCAL coordinates ──
        artboard::Rect waveRect() const;          // the wave (under its ruler)
        artboard::Rect toneRect() const;          // the tone curve's lane
        artboard::Rect overviewRect() const;
        artboard::Rect toolRect(const std::string &name) const; // "blank" "pencil" "smooth" "level" "fade" "shape" "nofade" "normalize" "play" "snap" "even" "tail" "guide-" "guide+" "root-" "root+"
        /** The recipe `k`'s row in the list — empty when it is of another kind than the one shown, or scrolled out of it. */
        artboard::Rect kickRect(int k) const;
        // R-UI-27: the list shows ONE kind (Kick, 808, Snare …) at a time — its steps, its name; the wheel scrolls it
        artboard::Rect kindRect(int dir) const;   // −1 the step before · 0 its name · +1 the step after
        int kind() const { return mKind; }
        std::string kindName() const;
        void setKind(int k);
        int kindRows() const;                     // how many recipes the kind shown has
        artboard::Rect listRect() const;
        artboard::Rect keyRect(int note) const;   // the keybed: C1 … C3
        artboard::Rect sliderRect(const std::string &param) const; // "tune" "volume" "velocity"
        Tool tool() const { return mTool; }
        int guide() const { return mGuide; }      // 0: none
        int root() const;                         // the host's `root`
        double viewStart() const { return mViewA; }   // samples
        double viewSpan() const { return mViewSpan; }
        double xOfSample(double i) const;         // local x of sample i in the wave
        double sampleAt(double x) const;          // … and back
        const std::vector<float> &working() const { return mWork; }
        const std::vector<Cycle> &cycles() const;
        int kickCount() const;
        /** The note the drawn sound's last cycles are on (the root a commit gives it); `fallback` when it has none. */
        int drawnRoot(int fallback) const;
        double waveAmount() const { return mWaveIn.value(); } // LIVE: a sound replaced fades in
        /** A host's wheel with its modifiers (the plugin's view): Ctrl zooms at `local.x`, else the view moves along. */
        void wheel(artboard::Point local, double notches, bool ctrl);

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override;
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }

    private:
        enum class Mode { None, Draw, Pan, Tone, Overview, Slider };
        void pull();                              // the host's sound into the working copy (a new revision)
        void commitWork();                        // the working copy back as ONE edit
        void retune(const std::function<double(const Cycle &, int)> &target); // NaN: a cycle kept as it is
        void editAt(artboard::Point local, bool first);
        void zoomAt(double x, double factor);
        void clampView();
        void loadKick(int k);
        void press(const std::string &tool);
        double fadeA() const, fadeB() const;      // the fade in samples (from the host's ms)
        std::string noteName(double note) const;

        DrumAccess &mA;
        std::vector<float> mWork;
        double mRate = 48000.0;
        int mRevision = -1;
        mutable std::vector<Cycle> mCycles;
        mutable bool mCyclesDirty = true;
        Tool mTool = Tool::Pencil;
        int mGuide = 0;
        double mViewA = 0.0, mViewSpan = 1.0;
        Mode mMode = Mode::None;
        artboard::Point mLast{}, mDown{};
        double mLastValue = 0.0, mPanStart = 0.0, mFadeFrom = 0.0, mFadeTo = 0.0;
        bool mFading = false, mHasLast = false;
        std::string mSlider;
        double mHover = -1.0;                     // the sample under the pointer, −1 when it is away
        int mHoverTool = -1;
        int mKind = 0;                            // R-UI-27: the kind of drum the list shows
        double mListScroll = 0.0;
        artboard::AnimatedProperty mWaveIn{1.0};
        double mNowMs = 0.0;
    };
}
}
