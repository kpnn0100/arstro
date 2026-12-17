---
name: arstro.instrument.grand
description: Use when developing, changing, calibrating or fixing Grand (Grand by arstro), the physically modelled grand piano — its implicit felt hammer, modal stiff strings, unison strings coupled through the bridge (two-stage decay, beating), soundboard modes and mobility, dampers, sustain pedal and sympathetic strings, una corda, its 26 parameters (the microphones among them), its face "Night", its VST3, and the tools that measure it against recordings of a real grand. Invoke for "the piano sounds…", "make the grand brighter / longer / more real", "calibrate the piano", "add a face to Grand", "phantom partials", "piano pedal".
---

# arstro.instrument.grand — Grand by arstro

> Load `arstro.instrument` first, and `arstro.solaris.instrument.implement` for the recipe.

**What it is.** A grand piano computed from its physics — nothing sampled. The user, 2026-12-13: *"learn, research and
make me physical base piano that can replicate true sound of grand pino"*. Built the same day from four research
reports (strings, hammer, soundboard, existing models) and measurements of the Salamander grand (a Yamaha C5).

**State (2026-12-17).** The sound is liked (the user, 2026-12-13: *"nice piano"*). Its face **"Night"** is built — the
user chose it from three rounds of design pages (`docs/design-options*.html`: round 1 *"look like a toy"*, round 2 *"too
cluttered … only show simple adjustment in the main, the other need to open detail"*, round 3 K *"i choose Night,
implement it"*). Movable microphones are built (*"also can we add microphone position"*). The built face has been seen
only in test PNGs, not by the user in a window; the lifted microphone's sound is measured, not heard.

## Files (in `apps/solaris/instrument/grand/`)

| part | file |
|---|---|
| sound | `dsp/Grand.{h,cpp}` — math `dsp/README.md` (G1)–(G16); every constant named there |
| device | `device/GrandDevice.cpp` — `instrument::grand()`, 26 parameters in six groups (`""`, `hammer`, `string`, `board`, `pedal`, `mic`; the first 21 as first shipped, `mic.height/.lalong/.lacross/.ralong/.racross` APPENDED), 9 readings (`key`, `strikes`, `contact`, `force`, `level`, `sounding.low/.high`, `answering.low/.high` — a bit a key) |
| face | `face/GrandEditor.{h,cpp}` behind `GrandAccess`; `face/GrandInSolaris.h`, `face/GrandInPlugin.h`; colours `Theme.h` `grand::`; words in `lang/vi.strings`; Solaris R-UI-38 |
| its plugin | `vst3/plugin.cmake` — `ArstroGrand.vst3`, kInstrumentPiano, ids B5C70CCF-3C4E46ED-9844C050-2103DDF5 / EB065AE4-1917482A-BBB9CADE-C19DF266 (FROZEN) |
| tests | `tests/grandTests.cpp` (ctest `instrument_grand`, 13 tests, ~12 s); the face: UI `test_grands_window_is_its_face`, plugin `test_grands_editor_is_its_face`, `tests/integration_checks.py` (B from ten partials; two-stage decay), scenario `grand <note>` in `../tests/render.cpp` |
| calibration | `tools/grand_render.cpp` (target `grand_render`), `tools/{analyze,compare,bands,fit,decay}.py`, `docs/calibration.md` |
| requirements | `docs/requirements.md` (REQ-grand-1…15); Solaris R-INST-20, R-UI-38 |

## How to change its sound

1. Say which physical law is wrong (README ## Math) — never add a filter or an envelope to make a number move.
2. Measure before and after with the tools (`docs/calibration.md` has the commands; the reference samples are NOT in the
   repo — 1.45 GB from archive.org, CC BY 3.0; `GRAND_REF` points at them). `fit.py` = spectra, `decay.py` = time,
   `compare.py <name> <midi> <layer> <velocity> [param=value…]` = one note's partials.
3. Update the README's equation, `calibration.md`'s tables, and the unit test that pins the behaviour.

Gotchas paid for: At these
felt stiffnesses the STRINGS set the contact time (hammer mass over 2·S·Z0), so `hammer.hardness` moves brightness less
than velocity does. A partial's pitch is pulled by the board (G9) — the first is tuned out (G16b), the others are real.
The board's modes are random with the right statistics: note-to-note spread against any one real piano is 8–10 dB.

## The face, and what to keep when changing it

- **The main face stays simple**: the picture and six dials. A new control goes in the Details sheet (a row in
  `groups()` in `GrandEditor.cpp`), never on the picture, unless the user asks.
- The renderer has no blur and no additive blending: a glow is the same path stroked wider and fainter (`grand::burn`).
- What rings is the ENGINE's (readings); `law()` is only for a key struck on the picture where there are no readings.
- The microphones' defaults are where the piano was calibrated (`mic.height` 0 = on the board): at the defaults the
  sound is bit-equal to the piano before they could move — a test holds this. The voicing (G12b) does not follow them.
- A face that still moves must say so (`animating()` → `DevicePanel::wantsFrames` → `FloatWindow::contentMoves`), or
  Solaris stops drawing frames once the pointer is still.

## Open

- The user's ears. Then, by what they say: longitudinal modes / phantom partials (bass growl, audible below C5 — not
  modelled), the softest dynamics (5–10 dB dull above 1 kHz against the reference), C2's first second, treble tails.
- Presets, a `vst3Equivalence` scene. The face's touch layout; a bound parameter (a formula) drawn where it plays.
- The face in the plugin has no readings (the editor holds no handle on the processor's device): nothing burns there
  unless a key of the picture is clicked, and that click is drawn, not heard.
- Speed: nothing is vectorised (the build's GCC 9 at −O2 does not); the board is the fixed cost.
