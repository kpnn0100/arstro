/*
 *  synos kit — InputFocus: which text field has the focus, and where the keyboard begins (R-TEXT-2, R-KEYB-7).
 *
 *  One per process, because there is one keyboard. The field writes it, the SDK tells the shell and
 *  writes back how much of the screen is covered, and every TouchScroll reads it to keep the field in
 *  sight. None of the three knows the others, and an app wires nothing.
 */
#pragma once
#include "artboard/artboard.h"

namespace arstro
{
namespace kit
{
    struct InputFocus
    {
        static constexpr double kNone = 1e9;
        artboard::Segment *field = nullptr;  // a TextField, or none
        unsigned asked = 0;                  // counts focus and taps: each asks for the keyboard
        unsigned reveal = 0;                 // counts the reasons to bring the field into sight
        double keyboardTop = kNone;          // pixels in the app's buffer; kNone = no keyboard

        static InputFocus &get()
        {
            static InputFocus one;
            return one;
        }
    };
}
}
