/*
 *  synos-shell — Poses: how a toast, a dialog and the hold bar move (R-ANIM, arstro.rule.animation).
 *
 *  Pure functions of time: milliseconds in, a pose out, no clock and no state. That is what lets a
 *  test stand at any millisecond and measure the motion law. A pose has a travel, one uniform scale
 *  and an opacity; there is no field a stretch could be written in.
 *
 *  `in` is the time since it was asked for, `out` the time since it began to leave (< 0: it has not).
 *  The two are multiplied, so something sent away before it had fully arrived leaves from where it is.
 */
#pragma once
#include "../core/Keyboard.h"
#include "artboard/artboard.h"
#include <algorithm>

namespace arstro
{
namespace shell
{
    namespace pose
    {
        struct Pose
        {
            double dy = 0.0;     // dp
            double scale = 1.0;  // uniform
            double alpha = 0.0;
        };

        // The fades are as long as they are because opacity may not change by more than 0.06 in 8 ms.
        constexpr double kToastIn = 320.0, kToastOut = 260.0, kToastTravel = 14.0;
        constexpr double kDialogIn = 300.0, kDialogOut = 240.0, kDialogScale = 0.94;
        constexpr double kFade = 220.0;

        constexpr double kBubbleTravel = 8.0, kBubbleStay = 160.0;

        inline double at(artboard::Easing e, double ms, double length)
        {
            return ms < 0.0 ? 0.0 : artboard::applyEasing(e, std::min(1.0, ms / length));
        }
        inline double fade(double in, double out)
        {
            return at(artboard::Easing::EaseInOutSine, in, kFade) * (1.0 - at(artboard::Easing::EaseInOutSine, out, kFade));
        }

        /** Comes down a little from above; leaves the way it came, fading while it moves. */
        inline Pose toast(double in, double out)
        {
            Pose p;
            p.alpha = fade(in, out);
            if (!artboard::reducedMotion())
                p.dy = -kToastTravel * (1.0 - at(artboard::Easing::EaseOutCubic, in, kToastIn)) -
                       kToastTravel * at(artboard::Easing::EaseInCubic, out, kToastOut);
            return p;
        }

        /** Grows evenly from a little smaller; its scrim has the same opacity. */
        inline Pose dialog(double in, double out)
        {
            Pose p;
            p.alpha = fade(in, out);
            if (!artboard::reducedMotion())
                p.scale = 1.0 - (1.0 - kDialogScale) * (1.0 - at(artboard::Easing::EaseOutCubic, in, kDialogIn)) -
                          (1.0 - kDialogScale) * at(artboard::Easing::EaseInCubic, out, kDialogOut);
            return p;
        }

        /** The keyboard's sheet: `up` 0 = below the screen, 1 = in its place. */
        struct KeyboardPose { double up = 0.0, alpha = 0.0; };
        /** `ms` after it was told to rise or to leave, from wherever it was then. From rest it arrives slowing
         *  down and leaves speeding up; turned round on its way it eases at both ends, having no speed to keep. */
        inline KeyboardPose keyboard(const KeyboardPose &from, bool rising, double ms)
        {
            using E = artboard::Easing;
            const double to = rising ? 1.0 : 0.0, a = at(E::EaseInOutSine, ms, kFade);
            const bool rest = from.up == 1.0 - to;
            const double k = at(!rest ? E::EaseInOutCubic : rising ? E::EaseOutCubic : E::EaseInCubic, ms, rising ? keyb::kRiseMs : keyb::kLeaveMs);
            return {artboard::reducedMotion() ? 1.0 : from.up + (to - from.up) * k, from.alpha + (to - from.alpha) * a};
        }

        /** The letter over a finger, and a held key's other letters: a short way up, and on up as it leaves. */
        inline Pose keyBubble(double in, double out)
        {
            Pose p;
            p.alpha = fade(in, out);
            if (!artboard::reducedMotion())
                p.dy = kBubbleTravel * (1.0 - at(artboard::Easing::EaseOutCubic, in, kFade)) -
                       kBubbleTravel * at(artboard::Easing::EaseInCubic, out, kFade);
            return p;
        }

        /** How much of the bottom bar is lit while a finger rests on it: slow at both ends, full
         *  exactly when the hold is complete. */
        inline double holdFill(double progress) { return artboard::applyEasing(artboard::Easing::EaseInOutCubic, std::clamp(progress, 0.0, 1.0)); }

        /** The lock screen from how far it is down (1 = covering, 0 = gone): it fades while it
         *  travels and is gone exactly when it has left. */
        struct LockPose { double y = 0.0, alpha = 1.0; };
        inline LockPose lock(double amount, double height)
        {
            const double a = std::clamp(amount, 0.0, 1.0);
            return {artboard::reducedMotion() ? 0.0 : -(1.0 - a) * height, std::min(1.0, a / 0.85)};
        }
    }
}
}
