---
name: arstro.instrument.trueposition
description: Use when developing, changing or fixing True Position (True Position by arstro) — the user's own JUCE room/position plugin ported to arstro: its DSP (a source placed in a room, two ears, wall images, head shadow, reverb), its face (the XyzPad cube, room sliders, knobs, Keep gain in the user's GyrusSpace style), its VST3. Load arstro.instrument first. Lists every file of its folder, apps/solaris/instrument/trueposition/ (dsp, device, face, vst3, tests, docs), the deliberate departures from the original, tests, and the open choices.
---

# arstro.instrument.trueposition — True Position by arstro

> Load `arstro.instrument` first.

**What it is.** The user's own plugin (they are kpnn0100, the DSP library's author), written in JUCE in 2023:
github.com/kpnn0100/TruePosition, styled by github.com/kpnn0100/GyrusSpaceJuceComponent. One mono source in a box
room heard by two ears at its centre: the direct path, six first-order wall images, a reverb; each path delayed by
its length, 1/r quieter, head-shadowed. The user, 2026-12-04: *"bring it to arstro and solaris using artboard and
native dsp of arstro … the goal is porting from juce to arstro framework"*. **A port: fidelity to the original is the
brief** — read `apps/solaris/instrument/trueposition/dsp/README.md` "Where the port differs" before changing its sound.

## Files

| part | file (in `apps/solaris/instrument/trueposition/`) |
|---|---|
| sound | `dsp/TruePosition.{h,cpp}` — math `dsp/README.md` (T1)–(T11); a composition of the library's `Delay`, `Biquad`, `Reverb` |
| device | `device/TruePositionDevice.cpp` — `instrument::trueposition()`, 13 parameters: `room.x/y/z` (1–40 m), `source.x/y/z` (−1…1), `mix.dry`, `mix.wet`, `reverb.mix`, `reverb.decay` (ms), `cut.low`, `cut.high` (Hz), `keepgain` — ranges and defaults the original's |
| face | `face/TruePositionEditor.{h,cpp}` behind `PositionAccess` — 1000 × 340 fixed, the original editor's cards |
| in Solaris | `face/TruePositionInSolaris.h` (`SolarisPositionAccess`: each gesture step ONE `set` line) |
| in its plugin | `face/TruePositionInPlugin.h` (`PluginPositionAccess`: begin / perform / end per value) |
| colours | Solaris's `app/Theme.h` `gyrus::` — the original's colorTheme (x teal, y magenta, z orange, decay red) — a domain adaptation |
| its plugin | `vst3/plugin.cmake` — `ArstroTruePosition.vst3`, "True Position by arstro", kFxSpatial, ids 4B3969F0-8DFD4B15-86B192E2-F0443C6B / 172AA1D8-811A4AD9-838CD93E-B4CD1122 (FROZEN; were kind 5); stereo in, stereo out |
| requirements | `docs/requirements.md` (REQ-trueposition-1…7) |

**Requirements.** REQ-trueposition-1…7. Solaris R-UI-28 (its face), R-INST-16 amended (offered in "+ Effect"),
R-UI-30 (named "by arstro"). As built: DR-UI-28.

**Tests.** `tests/truePositionTests.cpp` (ctest `instrument_trueposition`), `tests/integration_checks.py`
(`check_true_position_direct_path`); `vst3_validate_trueposition`, `vst3_equivalence`; Solaris
`test_true_positions_window_is_the_plugins_face`; plugin `test_true_positions_editor_is_the_plugins_face`.

## Deliberate departures from the original (told to the user; their word still awaited)

- The right ear's head shadow is the left's mirror (the original overwrote its angle with a constant — a bug).
- The old Block's ½ average is KEPT: below 500 Hz the shadowed (far) ear is LOUDER — faithful, odd; offered to change.
- Image sources, not a mirrored listener; the reverb sized from all six reflections; no path under 10 cm; a 160 m line.
- A move glides with τ = 20 ms (the original smoothed per host buffer); before the first sample nothing glides.

## Usual changes

- **Its sound**: `TruePosition.cpp` with the README's equation updated first; keep `truePositionTests` exact to 1e−9.
- **Its look**: `TruePositionEditor` — keep it the original's (`PluginEditor.cpp` geometry, `XyzPad`, `CleanSlider`,
  `LookAndFeelOfTruePosition`); a value changed elsewhere eases; the value in the hand is drawn exactly.
- **A parameter**: `device/TruePositionDevice.cpp`, then both accesses need nothing (by name) — but the face draws named controls: add
  the control. Never change a shipped parameter's name (the VST3 stores it).

## Open

- The head-shadow choice above. Not heard by the user; not opened by hand in a live window or a third-party host.
