---
name: arstro.instrument.drumfactory
description: Use when developing, changing or fixing Drum Factory (Drum Factory by arstro) — the drum you draw: its sample engine tuned to a root note, the fade, its 157 drum recipes in nine kinds, `device draw` / `device recipes`, its face (pencil, smooth, level, fade tools, the tone-curve retune, the kind-by-kind list), its VST3. Load arstro.instrument first. Lists every file of its folder, apps/solaris/instrument/drumfactory/ (dsp, device, face, vst3, tests, docs), requirement ids, tests, the user's choices and what is unheard.
---

# arstro.instrument.drumfactory — Drum Factory by arstro

> Load `arstro.instrument` first.

**What it is.** One drum sample — drawn by hand, edited, or rendered from a recipe — tuned to a root note and played
resampled from it so it sits in the song's key, a fade-out applied as it plays, eight voices. The user, 2026-12-02:
the user draws their own sample or edits an existing one; basic presets for all kinds of kick; the sample plays at the
correct tone; a guide to standard notes; then, choosing prototype B (Draw): *"Draw seem to work but need to have
option to draw from scratch and user can modify the tone curve, so that bad drawing got a way to fix to snap to the
tone, also fadeout mechanic"*.

## Files

| part | file (in `apps/solaris/instrument/drumfactory/`) |
|---|---|
| sound | `dsp/DrumFactory.{h,cpp}` (`renderKick`: the recipes, a noise layer, a metal ring) — math `dsp/README.md` |
| sample codec | the DSP library's `util/SampleText.h` (`encodePcm16` — the one codec, REQ-drumfactory-6) |
| device | `device/DrumFactoryDevice.cpp` — `instrument::drumfactory()`, `DrumFactoryDevice` (Instrument, `takesSample`) |
| face | `face/DrumFactoryEditor.{h,cpp}` behind `DrumAccess` — fixed size |
| in Solaris | `face/DrumFactoryInSolaris.h` (`SolarisDrumAccess`: a value one `set`; a drawn sound ONE `device draw … --data … --rate … --root …`, kept as a file beside the song; a key `note preview`) |
| in its plugin | `face/DrumFactoryInPlugin.h` (`PluginDrumAccess`: the host's edits; the sound through the controller) |
| grammar | `device recipes [kind]`, `device draw <dv> --recipe "<kind>: <name>"` (R-INST-17) |
| its plugin | `vst3/plugin.cmake` — `ArstroDrumFactory.vst3`, "Drum Factory by arstro", kInstrumentDrum, ids 713B2EB4-274347E4-93C65131-0E6CD48E / 4F4D2828-22C64941-8F3C36FC-10D9BADD (FROZEN; were kind 4) |
| requirements | `docs/requirements.md` (REQ-drumfactory-1…7) |
| prototypes / brief | `apps/drumfactory/REQUIREMENTS.md`, `apps/drumfactory/prototypes/index.html` (A, B, C — B chosen) |

**Requirements.** REQ-drumfactory-1…7. Solaris R-INST-15 (the instrument), R-INST-17 (a drum by name), R-UI-24
(its face), R-UI-27 (one kind at a time), R-INST-16 (the clean-out that left Pulsar and Drum Factory; its limit withdrawn 2026-12-13), R-UI-30.

**Tests.** `tests/drumFactoryTests.cpp` (ctest `instrument_drumfactory`); `vst3_validate_drumfactory`,
`vst3_equivalence`; Solaris `test_drum_factorys_window_draws_through_the_grammar`, `test_a_sample_dropped_on_a_drum_loads_it`;
plugin `test_drum_factorys_editor_draws_in_tune`, `test_drum_factorys_list_shows_a_kind_at_a_time`.

## Decided

- Direction B (Draw): pencil / smooth / level / fade tools, a tone-curve lane that re-times cycles (Snap, Even out,
  Tail to one note), New blank + a guide note, Ctrl zoom / pan.
- 157 recipes in nine kinds (Kick 50, 808 11, Snare 24, Clap 10, Hat 20, Cymbal 8, Tom 8, Perc 15, FX 11); the list shows
  one kind at a time.

## Usual changes

- **A recipe**: `DrumFactory::renderKick` + its list (kind, name, root); `device recipes` and the face's list follow.
- **A drawing tool**: `DrumFactoryEditor` only; the result is one `commit` (one `device draw` line, one undo step).

## Open / gotchas

- No recipe has been judged by ear. Open questions: a kit (several drums in one), a file picker, a standalone app.
- Test gotcha: never set `SOLARIS_TEST_DIR` to a long path for a full ctest — `solaris_control`'s Unix socket path
  must stay under 108 characters.
