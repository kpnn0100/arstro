---
name: arstro.instrument.grand
description: Use when developing, changing, calibrating or fixing Grand (Grand by arstro), the physically modelled grand piano — its implicit felt hammer, modal stiff strings, unison strings coupled through the bridge (two-stage decay, beating), soundboard modes and mobility, dampers, sustain pedal and sympathetic strings, una corda, its 21 parameters, its VST3, and the tools that measure it against recordings of a real grand. Invoke for "the piano sounds…", "make the grand brighter / longer / more real", "calibrate the piano", "add a face to Grand", "phantom partials", "piano pedal".
---

# arstro.instrument.grand — Grand by arstro

> Load `arstro.instrument` first, and `arstro.solaris.instrument.implement` for the recipe.

**What it is.** A grand piano computed from its physics — nothing sampled. The user, 2026-12-13: *"learn, research and
make me physical base piano that can replicate true sound of grand pino"*. Built the same day from four research
reports (strings, hammer, soundboard, existing models) and measurements of the Salamander grand (a Yamaha C5).

**State (2026-12-13).** Built, measured, **not heard by the user**. A render through Solaris: `grand-demo.wav` at the
repo root (untracked). No face of its own — Solaris and the plugin show the default panel; the user's loop wants design
options on localhost before one is built.

## Files (in `apps/solaris/instrument/grand/`)

| part | file |
|---|---|
| sound | `dsp/Grand.{h,cpp}` — math `dsp/README.md` (G1)–(G16); every constant named there |
| device | `device/GrandDevice.cpp` — `instrument::grand()`, 21 parameters in five groups (`""`, `hammer`, `string`, `board`, `pedal`) |
| its plugin | `vst3/plugin.cmake` — `ArstroGrand.vst3`, kInstrumentPiano, ids B5C70CCF-3C4E46ED-9844C050-2103DDF5 / EB065AE4-1917482A-BBB9CADE-C19DF266 (FROZEN) |
| tests | `tests/grandTests.cpp` (ctest `instrument_grand`, 11 tests, ~10 s), `tests/integration_checks.py` (B from ten partials; two-stage decay), scenario `grand <note>` in `../tests/render.cpp` |
| calibration | `tools/grand_render.cpp` (target `grand_render`), `tools/{analyze,compare,bands,fit,decay}.py`, `docs/calibration.md` |
| requirements | `docs/requirements.md` (REQ-grand-1…12); Solaris R-INST-20 |

## How to change its sound

1. Say which physical law is wrong (README ## Math) — never add a filter or an envelope to make a number move.
2. Measure before and after with the tools (`docs/calibration.md` has the commands; the reference samples are NOT in the
   repo — 1.45 GB from archive.org, CC BY 3.0; `GRAND_REF` points at them). `fit.py` = spectra, `decay.py` = time,
   `compare.py <name> <midi> <layer> <velocity> [param=value…]` = one note's partials.
3. Update the README's equation, `calibration.md`'s tables, and the unit test that pins the behaviour.

Gotchas paid for: `ARSTRO_INSTRUMENTS` is a CACHE variable — an existing build tree needs
`cmake -S . -B build -DARSTRO_INSTRUMENTS="pulsar;drumfactory;grand;trueposition;prism;entangle;venturi"` once. At these
felt stiffnesses the STRINGS set the contact time (hammer mass over 2·S·Z0), so `hammer.hardness` moves brightness less
than velocity does. A partial's pitch is pulled by the board (G9) — the first is tuned out (G16b), the others are real.
The board's modes are random with the right statistics: note-to-note spread against any one real piano is 8–10 dB.

## Open

- The user's ears. Then, by what they say: longitudinal modes / phantom partials (bass growl, audible below C5 — not
  modelled), the softest dynamics (5–10 dB dull above 1 kHz against the reference), C2's first second, treble tails.
- A face (design page first), presets, a `vst3Equivalence` scene, an editor in the plugin.
- Speed: nothing is vectorised (the build's GCC 9 at −O2 does not); the board is the fixed cost.
