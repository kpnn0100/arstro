/*
 *  solaris_ui — the design tokens. ALIASED from cosmo, one token forked (R-G-2, R-UI-2).
 *
 *  Solaris is "cosmo wearing one different colour", as Interstellar is. Every neutral, radius, font,
 *  the spacing ladder and the shared artboard Theme are cosmo's, reached through namespace ALIASES —
 *  a value changed in `apps/cosmo/Theme.h` reaches this app the next time it builds.
 *
 *  The accent is cosmo's RUNTIME slot (`palette::setAccent`, cosmo R-G-5): `installSolarisAccent()`
 *  moves it to orange #DD5A0C once, before the first widget exists, so every reused cosmo widget and
 *  every Interstellar helper draws orange with nothing forked. It is the orange of the Synth sun
 *  logo (arstro.rule.brand §7) taken down to cosmo blue's LUMINANCE (0.227), so white text on it
 *  reads at 3.8:1, as well as on cosmo's. The accent was teal #159387 until 2026-11-17 (R-UI-2,
 *  amended on the founder's word: Solaris is the sun, so it is orange; teal went to Interstellar).
 *
 *  What IS declared here is only what cosmo has no word for, because cosmo has no timeline and no
 *  mixer: lanes, the ruler, clips, strips, meters, the playhead. Each is a NAMED token, defined AS a
 *  cosmo surface wherever one already has the right value. Domain adaptations, written down as the
 *  design law requires: the meter ramps success → amber → destructive, the universal meter colours,
 *  meaning-only; solo is amber and record red, never the accent.
 *
 *  The accent is orange (R-UI-2, amended 2026-11-17) and sits at the destructive red's LUMINANCE,
 *  19° of hue away — amber solo, far lighter, reads apart; the accent and the red do not. So the
 *  two never stand for neighbouring things (R-UI-2, amended again the same day): the playhead is
 *  `foreground` (a POSITION, not a state — it was `destructive`, and a red line across the lanes
 *  read as "recording"), a grip that is neither a selection nor a state is `grip()`, a warning is
 *  the meter's amber, and red is kept for recording, destructive actions and errors.
 */
#pragma once
#include "Words.h" // R-ACCESS-2: every widget draws its words through the table
#include "../../cosmo/Theme.h"

namespace arstro
{
namespace solaris_ui
{
    namespace palette = ::arstro::cosmo_v2::palette;
    namespace radius = ::arstro::cosmo_v2::radius;
    namespace font = ::arstro::cosmo_v2::font;
    namespace metrics = ::arstro::cosmo_v2::metrics;
    using ::arstro::cosmo_v2::sharedTheme;

    /** Call ONCE at startup, before the first widget (cosmo's contract for the slot). */
    inline void installSolarisAccent() { ::arstro::cosmo_v2::palette::setAccent(artboard::Color::hex(0xDD5A0C)); }

    // ── the spacing ladder: cosmo's 3.25 px unit; Home and modals on the 8/16/32 rhythm ─────
    namespace space
    {
        inline constexpr double u(double n) { return n * 3.25; }
        inline constexpr double padX() { return u(3); }     // 9.75 — the dominant panel padding
        inline constexpr double gap() { return u(2); }      // 6.5
        inline constexpr double rowH() { return u(7); }     // 22.75 — a list row
        inline constexpr double barH() { return u(9); }     // 29.25 — the top bar, deck headers
    }

    // ── motion: cosmo's durations, named once (design rule §2.5) — the same names Interstellar uses
    namespace motion
    {
        inline constexpr double kHoverMs = artboard::interaction::kHoverMs;  // 120
        inline constexpr double kModalOpenMs = 150.0;
        inline constexpr double kModalCloseMs = 120.0;
        inline constexpr double kScrollMs = 180.0;     // eased scroll everywhere; scrim
        inline constexpr double kCrossFadeMs = 200.0;  // page cross-fade
        inline constexpr double kDissolveMs = 160.0;   // a picture's cross-dissolve — LINEAR, as cosmo's photo's
        inline constexpr double kSelectMs = 200.0;     // selection ring / wash slide
        inline constexpr double kSlideMs = 220.0;      // tab / segmented highlight travel
        inline constexpr double kCatchUpMs = 220.0;    // a value catching up to a source it does not control
        inline constexpr double kReflowMs = 260.0;     // grid reflow
        inline constexpr double kScreenFadeMs = 260.0; // shell cross-fade (Home / Project)
        inline constexpr double kToastInMs = 150.0, kToastOutMs = 300.0;
        inline constexpr double kToastHoldMs = 3200.0; // a HOLD, not a tween
        inline constexpr double kMeterFallMs = 300.0;  // a meter's release: fast attack, slow fall
    }

    // ── Solaris-only surfaces: named, and derived from cosmo's where cosmo has the value ─────
    namespace surface
    {
        inline artboard::Color stageBg() { return palette::canvasBg(); }        // behind the lanes
        inline artboard::Color rulerBg() { return palette::histogramBg(); }
        inline artboard::Color headerBg() { return palette::leftRailBg(); }      // lane headers, the browser
        inline artboard::Color laneBg() { return palette::segmentedBg(); }
        inline artboard::Color laneAltBg() { return palette::whiteAlpha(0.012); }
        inline artboard::Color deckBg() { return palette::filmstripBg(); }       // the mixer dock
        inline artboard::Color stripBg() { return palette::card(); }
        inline artboard::Color scrim(double a) { return artboard::Color{0.0, 0.0, 0.0, 0.55 * a}; } // cosmo's modal scrim
        inline artboard::Color playhead() { return palette::foreground(); }      // a position, not a state (R-UI-2 amended)
        inline artboard::Color grip() { return palette::secondaryForeground(); } // a handle that is neither selected nor a state: the roll's pattern end
        inline artboard::Color meterLow() { return palette::success(); }
        inline artboard::Color meterMid() { return artboard::Color::hex(0xE3B341); } // amber: hot, not yet clipping
        inline artboard::Color meterHigh() { return palette::destructive(); }
        inline artboard::Color solo() { return artboard::Color::hex(0xE3B341); }      // = meterMid: one amber
        inline artboard::Color warning() { return meterMid(); }                       // a toast that warns (R-UI-15): the same amber
        inline artboard::Color skeleton() { return palette::whiteAlpha(0.045); }
        // the analog face (R-UI-12): a module a recessed card, a screen cosmo's curve-plot black, a knob's cap a key's grey
        inline artboard::Color moduleBg() { return palette::card(); }
        inline artboard::Color screenBg() { return palette::curvePlotBg(); }
        inline artboard::Color knobCap() { return palette::secondary(); }
        inline artboard::Color knobTrack() { return palette::whiteAlpha(0.09); }
        inline artboard::Color screenGrid() { return palette::whiteAlpha(0.04); }
        /** A strip's colour index (−1 = by kind) → a desaturated hue for its clips' plates. */
        inline artboard::Color track(int index)
        {
            static const uint32_t hues[10] = {0x5B7FA6, 0x6E9A68, 0xA67B5B, 0x8E6EA6, 0x5B9A95,
                                              0xA65B6E, 0x9A915B, 0x6E86A6, 0x7FA65B, 0xA6705B};
            return artboard::Color::hex(hues[((index % 10) + 10) % 10]);
        }
    }

    // The Hardware face's MATERIALS (R-UI-19) — the one place the app names colours that are not cosmo's: a painted
    // plate, wood, turned metal and moulded plastic are not theme surfaces. Every LIGHT on that face (an LED arc, a lit
    // key, a trace) is still the accent, so the panel stays Solaris's.
    namespace machine
    {
        inline artboard::Color chassisTop() { return artboard::Color::hex(0x2B2D31); }    // the anodised plate, toward the light …
        inline artboard::Color chassisBottom() { return artboard::Color::hex(0x17181A); } // … and away from it
        inline artboard::Color plateTop() { return artboard::Color::hex(0x34373C); }      // a module's raised plate
        inline artboard::Color plateBottom() { return artboard::Color::hex(0x24262A); }
        inline artboard::Color plateEdge() { return artboard::Color::hex(0x0C0D0E); }
        inline artboard::Color woodLight() { return artboard::Color::hex(0x8A5429); }     // a cheek: walnut, its crown …
        inline artboard::Color woodDark() { return artboard::Color::hex(0x3F2410); }      // … its edges …
        inline artboard::Color woodGrain() { return artboard::Color::hex(0x2C1809); }     // … and its grain
        inline artboard::Color skirtTop() { return artboard::Color::hex(0x5C5F66); }      // a knob's metal foot
        inline artboard::Color skirtBottom() { return artboard::Color::hex(0x1B1C1F); }
        inline artboard::Color capTop() { return artboard::Color::hex(0x4B4E55); }        // its cap: the grip …
        inline artboard::Color capBottom() { return artboard::Color::hex(0x1D1E21); }
        inline artboard::Color capSide() { return artboard::Color::hex(0x0D0E0F); }       // … the cylinder's side under it …
        inline artboard::Color faceLight() { return artboard::Color::hex(0x747882); }     // … and its domed top
        inline artboard::Color faceDark() { return artboard::Color::hex(0x2A2C30); }
        inline artboard::Color keyTop() { return artboard::Color::hex(0x3D4046); }        // a switch's key, and a keybed's black key
        inline artboard::Color keyBottom() { return artboard::Color::hex(0x222427); }
        inline artboard::Color screwLight() { return artboard::Color::hex(0xA4A7AD); }
        inline artboard::Color screwDark() { return artboard::Color::hex(0x34363A); }
        inline artboard::Color ivoryTop() { return artboard::Color::hex(0xF1EEE6); }      // a keybed's white key …
        inline artboard::Color ivoryBottom() { return artboard::Color::hex(0xC9C5BA); }   // … toward the player
        inline artboard::Color silk() { return artboard::Color::hex(0xE4E0D6); }          // the plate's printing: a warm white
        inline artboard::Color black(double a) { return artboard::Color{0.0, 0.0, 0.0, a}; }
        inline artboard::Color ink(double a) { artboard::Color c = silk(); c.a = a; return c; }
    }

    // The NEON face's lights and glass (R-UI-21) — Pulsar's look, chosen by the user from five (2026-12-02): deep violet
    // glass, magenta and cyan light. The second place the app names colours that are not cosmo's; nothing outside a
    // Neon face uses them.
    namespace neon
    {
        inline artboard::Color bgInner() { return artboard::Color::hex(0x2A1246); }    // the panel, under the light …
        inline artboard::Color bgOuter() { return artboard::Color::hex(0x0A0714); }    // … and away from it
        inline artboard::Color magenta() { return artboard::Color::hex(0xFF3FB4); }    // what is ON, and a value's arc
        inline artboard::Color cyan() { return artboard::Color::hex(0x49E6FF); }       // a trace, a reading
        inline artboard::Color violet() { return artboard::Color::hex(0x8A5CFF); }     // between the two, in a gradient
        inline artboard::Color title() { return artboard::Color::hex(0xFF7AD0); }      // a module's name
        inline artboard::Color text() { return artboard::Color::hex(0xEADCFF); }
        inline artboard::Color muted() { return artboard::Color::hex(0x9A86C4); }
        inline artboard::Color capLight() { return artboard::Color::hex(0x2F2052); }   // a knob's cap
        inline artboard::Color capDark() { return artboard::Color::hex(0x120A22); }
        inline artboard::Color display() { return artboard::Color::hex(0x07040F); }    // a screen's glass
        inline artboard::Color ivoryTop() { return artboard::Color::hex(0xF4ECFF); }   // a keybed's white key
        inline artboard::Color ivoryBottom() { return artboard::Color::hex(0xC9B8EC); }
        inline artboard::Color blackKey() { return artboard::Color::hex(0x160C2A); }
        inline artboard::Color a(artboard::Color c, double alpha) { c.a = alpha; return c; }
        inline artboard::Color glass(double alpha) { return artboard::Color{1.0, 1.0, 1.0, alpha}; }
    }

    // Pulsar's lab face (R-UI-36) — the user asked for "clean minimalism lab like plugin so that user can immediately
    // understand this is pure digital": graphite, hairlines, and ONE hue per kind of thing, a domain adaptation and not
    // decoration — a player reads what moves a control by its colour (envelopes amber, LFOs cyan, macros violet, the
    // note's velocity and pitch green) and how loud a thing is by orange. Nothing outside that face uses them.
    namespace lab
    {
        inline artboard::Color bg() { return artboard::Color::hex(0x0E0F11); }
        inline artboard::Color panel() { return artboard::Color::hex(0x141518); }     // the band under the page
        inline artboard::Color well() { return artboard::Color::hex(0x0A0B0C); }      // a screen, a bar's track
        inline artboard::Color line() { return artboard::Color::hex(0x26282D); }      // a hairline
        inline artboard::Color line2() { return artboard::Color::hex(0x34373D); }     // a dial's track, a key's edge
        inline artboard::Color text() { return artboard::Color::hex(0xE6E7EA); }      // a value, a trace
        inline artboard::Color muted() { return artboard::Color::hex(0x8A8D96); }     // a name
        inline artboard::Color dim() { return artboard::Color::hex(0x5A5D66); }
        inline artboard::Color level() { return artboard::Color::hex(0xF0711F); }     // how loud: a level, the volume
        inline artboard::Color env() { return artboard::Color::hex(0xE8A33A); }
        inline artboard::Color lfo() { return artboard::Color::hex(0x3EC6D8); }
        inline artboard::Color macro() { return artboard::Color::hex(0x9B7BFF); }
        inline artboard::Color key() { return artboard::Color::hex(0x62CC7C); }       // what the note brings
    }

    // True Position's face (R-UI-28) — the colours of the user's own plugin (kpnn0100/TruePosition, colorTheme.cpp), kept so
    // the port looks like what they made: a domain adaptation, not decoration — three room axes to tell apart at a glance
    // (x teal, y magenta, z orange; the reverb's decay red), over a near-black chassis. Nothing outside that face uses them.
    namespace gyrus
    {
        inline artboard::Color background() { return artboard::Color::hex(0x0E0F10); }
        inline artboard::Color card() { return artboard::Color::hex(0x141517); }       // JUCE's background.brighter(0.02)
        inline artboard::Color white() { return artboard::Color::hex(0xD4D4D4); }      // its whiteColor (212)
        inline artboard::Color greyDark() { return artboard::Color::hex(0x323232); }   // its grayColorDark (50)
        inline artboard::Color knobTrack() { return artboard::Color::hex(0x2A2C2F); }  // background.brighter(0.2): a knob's unlit arc
        inline artboard::Color axis(int k)                                             // its mainColor[0 … 3]
        {
            static const unsigned c[4] = {0x42D6BE, 0xC74A99, 0xC7704A, 0xED4E39};
            return artboard::Color::hex(c[k < 0 ? 0 : k > 3 ? 3 : k]);
        }
        inline artboard::Color a(artboard::Color c, double alpha) { c.a = alpha; return c; }
    }

    // Prism's three (R-UI-29): what a band hears, told apart on one plot — a domain adaptation, meaning only. The whole
    // signal is the neutral foreground, the mid the accent, the side a cyan; nothing outside that face uses the cyan.
    namespace prism
    {
        inline artboard::Color stereo() { return palette::foreground(); }
        inline artboard::Color mid() { return palette::primary(); }
        inline artboard::Color side() { return artboard::Color::hex(0x4FB8D6); }
    }

    // Grand's face (R-UI-38) — "Night", the design the user chose: a piano seen in the dark, lit only by its strings. A
    // domain adaptation, meaning only — the stage is darker than any panel so the strings are the light; a string that
    // sounds BURNS (the accent, lifted toward a filament's colour); the sound in the board is a warm white; felt and the
    // microphones' rings are the cream of felt and nickel. Nothing outside that face uses them.
    namespace grand
    {
        inline artboard::Color stage() { return artboard::Color::hex(0x070707); }
        inline artboard::Color floorFar() { return artboard::Color::hex(0x060606); }
        inline artboard::Color floorNear() { return artboard::Color::hex(0x0E0E0E); }
        inline artboard::Color wall(double lit) { const double v = (6.0 + 10.0 * lit) / 255.0; return artboard::Color{v, v, v, 1.0}; } // the rim's inner side, by how it faces
        inline artboard::Color burn(double a) { artboard::Color c = artboard::Color::hex(0xFF8A3C); c.a = a; return c; }
        inline artboard::Color glow(double a) { artboard::Color c = artboard::Color::hex(0xFFECD6); c.a = a; return c; }
        inline artboard::Color cream() { return artboard::Color::hex(0xF1EBDD); }
        inline artboard::Color ebony() { return artboard::Color::hex(0x050505); }
        inline artboard::Color micBody() { return artboard::Color::hex(0x0B0B0B); }
        inline artboard::Color shade(double a) { return artboard::Color{0.0, 0.0, 0.0, a}; }
        inline artboard::Color sheet() { artboard::Color c = artboard::Color::hex(0x0A0A0A); c.a = 0.92; return c; } // Details: the picture still seen through it
    }

    // Aether's face (R-UI-39) — the Rack the user chose, and their words for it: "color seperated for each … so that user
    // can immediately clock in what they want". A domain adaptation, meaning only: ONE hue a module, the same wherever
    // that module is drawn (its tile, its panel's head, its knobs' arcs, its picture), so a module is found by colour
    // before its name is read. Chain order: the dynamics warm, the sends cool-to-pink, the output plain. Nothing outside
    // that face uses them.
    namespace aether
    {
        inline artboard::Color hue(int module) // gate, tune, de-ess, eq, compress, warmth, chorus, harmony, delay, reverb, output
        {
            static const unsigned c[11] = {0x8FA6BF, 0x56C7F7, 0xF2D35A, 0x7ED98C, 0xF7A353, 0xF2766B, 0x45D0C2, 0xB9A2FF, 0x6E9BFF, 0xE88BD0, 0xE2E2E2};
            return artboard::Color::hex(c[module < 0 ? 0 : module > 10 ? 10 : module]);
        }
        inline artboard::Color a(artboard::Color c, double alpha) { c.a *= alpha; return c; }
        inline artboard::Color well() { return artboard::Color::hex(0x0B0C0E); }   // a picture's ground
        inline artboard::Color track() { return artboard::Color::hex(0x2E2E2E); }  // a slider's, a fader's, a dial's unlit run
        inline artboard::Color thumb() { return artboard::Color::hex(0xFFFFFF); }
        inline artboard::Color ink() { return artboard::Color::hex(0x0B0C0E); }    // a word on a lit button
        inline artboard::Color mode() { return artboard::Color::hex(0x9AD7F5); }   // the lit mode: the air's own pale blue
    }
}
}
