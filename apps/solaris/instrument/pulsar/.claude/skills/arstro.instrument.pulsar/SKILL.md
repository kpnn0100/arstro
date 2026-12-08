---
name: arstro.instrument.pulsar
description: Use when developing, changing or fixing Pulsar (Pulsar by arstro), the analog synth — its voice (two oscillators that each play a shape or a wavetable, sub, noise, ladder filter, envelopes, LFOs), 13-effect rack, mod matrix and macros, its presets, its neon deck in Solaris and its plugin, its standalone app with the compact touch layout, its VST3. Load arstro.instrument first. Lists every file of its folder, apps/solaris/instrument/pulsar/ (dsp, device, face, vst3, tests, docs, app), requirement ids, tests, the looks the user chose, and what is unjudged.
---

# arstro.instrument.pulsar — Pulsar by arstro

> Load `arstro.instrument` first. For a SOUND (a patch, a preset), also `arstro.solaris.sound.design` — the user
> approves sounds by ear and its taste ledger says what they liked.

**What it is.** An analog synth voice — two oscillators that each play an analog shape or a WAVETABLE (a built-in or
the oscillator's own, made from a sound), a sub, noise, the ladder filter, three envelopes, a beat-locked LFO —
through a rack of thirteen effects each with a switch;
two more LFOs, four macros and the mod wheel move any continuous parameter through an eight-slot matrix. The user,
2026-12-02: *"analog synth with cool 2.5d UI like a real synth … professional vst3 … future bass, dubstep, melodic
dubstep, festival trap … add to solaris"*. One instrument, one folder: its sound and device, its face (in Solaris and in its plugin), its VST3 and its standalone app.

## Files

| part | file (in `apps/solaris/instrument/pulsar/`) |
|---|---|
| voice | `dsp/AnalogSynth.{h,cpp}` — math `dsp/README.md` (A1)–(A23), (P1)–(P9) |
| device | `device/PulsarDevice.{h,cpp}` — `instrument::pulsar()` (its type), `instrument::analogPart()` (the voice as a part), `pulsarSlots()` (the rack, in chain order), `pulsarSpecs()`, `PulsarDevice`; the rack's effects are the DSP library's `DeviceRegistry::part("eq")`, `"reverb"`, …; `tables = {osc1, osc2}` (`setTable`, REQ-pulsar-14); `paramIds` from `vst3/ParamIds.inc` (FROZEN — add a line at the end for a new parameter, never change one); `migratePulsar` rewrites a patch from before 2026-12-08 (the `wt.*` layer) |
| face (lab, Solaris) | `face/PulsarLab.{h,cpp}` — behind `PulsarLabHost`; built by Solaris's `DevicePanel` |
| face (deck) | `face/PulsarDeck.{h,cpp}` — the standalone's own deck, used by Solaris, the plugin and `app/` (behind `PulsarHost`) |
| the panel under it | Solaris's `app/widgets/AnalogFace` + `FaceLayouts.h` (the designed layout), `AnalogFace::Skin::Neon`, `app/Theme.h` `neon::` |
| in Solaris | `face/PulsarInSolaris.h` (`SolarisPulsarHost`: a key `note preview` / `note release`, presets `preset load` / `preset save`, the tempo the song's, the level the strip's meter) |
| its plugin | `vst3/plugin.cmake` — `ArstroPulsar.vst3`, "Pulsar by arstro", kInstrumentSynth, ids 8E07A5BA-6087428B-8AE5F8BD-4CE3DF1A / F204DAC2-24E14018-A9B4EBF6-280F24DE (FROZEN; were kind 3); its editor is the generated face (`plugins/InstrumentEditor`) |
| standalone | `app/` — `PulsarApp`, `PulsarEngine`, `PulsarCompact` (800 × 480 touch layout, P-UI-10), `REQUIREMENTS.md`, `docs/` (`face-options.html`, `compact-options.html`, PROGRESS), `tools/make_presets.py`, `tests/` |
| presets | Solaris's store `apps/solaris/presets/pulsar/` — 181 `.slpreset` in feature folders (Bass, Lead, Pad, Pluck, Keys, Chords, FX) |
| requirements | `docs/requirements.md` (REQ-analog-1…7, REQ-pulsar-1…10) |

**Requirements.** REQ-analog-1…7, REQ-pulsar-1…16 (6 and 11 withdrawn by 13). Solaris R-INST-13, R-INST-14, R-INST-16, R-UI-19…23, R-UI-25,
R-UI-26, R-UI-30; Pulsar's own `apps/solaris/instrument/pulsar/app/REQUIREMENTS.md` (P-…, P-UI-10 compact).

**Tests.** `tests/analogTests.cpp`, `tests/pulsarTests.cpp`, `tests/expressionTests.cpp` (ctest `instrument_pulsar`),
`tests/integration_checks.py` (`analog_supersaw_and_ladder`); `app/tests/` (ctest `pulsar_engine`, `pulsar_app`);
`vst3_validate_pulsar`, `vst3_equivalence`; Solaris `test_pulsars_window_is_the_standalones`,
`test_pulsars_face_is_a_machine`, `test_an_instruments_face_is_an_analog_panel`; plugin `test_pulsars_editor_is_the_machine`.

## Decided

- The look is **festival NEON** (R-UI-21, chosen of five in `apps/solaris/instrument/pulsar/app/docs/face-options.html`) and the face is that
  demo "exactly 100%" (R-UI-23) — lamps as switches, word keys, cyan knobs on envelopes / LFOs / macros, the preset bar
  and meter in the header. The Hardware skin stays in code, unassigned.
- Solaris's window IS the standalone's deck (R-UI-25), short and of one size (1170 × 672, R-UI-26).
- The compact layout (small touch screen): option B WITHOUT the piano — *"for small touch screen there will be midi
  connect to it"* (P-UI-10, `pulsar --layout compact`).
- A silent Pulsar costs nothing (A23).

- **2026-12-08: the oscillators are wavetables** (REQ-pulsar-12…16; the user picked face option B — one picker — of
  `docs/wavetable-options.html`). The wavetable LAYER is withdrawn (`wt.*` gone, their plugin ids retired). A sound →
  a table: Solaris's `device table <dv> <osc> --src <file>`, or a sample dropped on the oscillator; the cycles live in
  the song, never a path. `tools/make_presets.py` still writes `wt.*` for 29 presets — they migrate on load; the files
  in `presets/pulsar/` are already converted.

- **2026-12-08: the lab face** (REQ-pulsar-17…19, Solaris R-UI-36; accepted on `docs/lab-design.html`).
  `face/PulsarLab.{h,cpp}` is Pulsar's face IN SOLARIS — one page, a route = `modK.source/dest/amount` written by a
  right-click, a dropped source or the equation; `app/Theme.h` `lab::`. The plugin's editor and the standalone still
  use the machine face (`AnalogFace` Neon + `PulsarDeck`), built without the lab's additions. Not built, told to the
  user: an effect twice in the rack, functions in equations, macro names, the Paper tone, per-voice vel/pitch.
  A word drawn on the lab is the table's: add it to `lang/vi.strings` AND as `N_("…")` in the code (two UI tests check).

- **2026-12-08: the compact layout is the lab's** (Solaris R-UI-37, `pulsar --layout compact`): `PulsarLab::setCompact`
  — a rail of eight sections, a strip with − / + and a MOD sheet. The neon `PulsarCompact` is no longer drawn.
- **2026-12-08: wavetable presets** — `app/tools/make_wavetable_presets.py` writes 46 (20 Bell `BL …`, 20 Dubstep
  `DS …`, six more); 225 preset files in nine folders. Measure a new one with `pulsar render --preset …` before shipping.

## Usual changes

- **A sound / preset**: a `.slpreset` (or `tools/make_presets.py`) — judged by the user in the Sound Lab, never called
  good unheard.
- **A new parameter**: its binding in `analogBindings` (or a slot), AND a line at the END of `vst3/ParamIds.inc` — a
  parameter with no line fails `Pulsar_layer_is_withdrawn_…` (its id would be −1).
- **A voice feature**: `AnalogSynth` with (A-n) in the README; a parameter in `pulsarSpecs`; the designed layout
  (`FaceLayouts.h`) needs its control placed or it is not on the face.
- **A rack effect**: a part type + a slot in `pulsarSlots()` (order = the chain).

## Open / unverified

- The table oscillators unheard by the user; the plugin's editor cannot be given a sound yet (its state carries one);
  the standalone plays the basic table for `user`; Width / Pos are not dimmed where they do nothing.
- None of the 181 presets judged by ear. The compact layout not tried on a real touch panel. The live window and the
  plugin in a third-party host not tried by hand.
