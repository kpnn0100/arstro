---
name: arstro.instrument
description: Use FIRST whenever an arstro instrument or effect is developed, changed, fixed, restyled or added — Pulsar, Drum Factory, True Position, Prism, or a new one (a reverb, compressor, limiter, delay, piano…). Says where each part of an instrument lives (its sound in the DSP library, its face and adapters in apps/solaris/instrument/<name>/, its VST3, its standalone), the order to work in (design options on localhost first, then DSP, registry, face, plugin, tests, docs), how they are named ("<Name> by arstro"), and that each instrument has its own skill — arstro.instrument.pulsar, .drumfactory, .trueposition, .prism — to load next. Invoke for "change Pulsar's filter", "Drum Factory's window", "True Position's reverb", "Prism's bands", "make a reverb", "add an effect to Solaris", "the plugin's editor".
---

# arstro.instrument

**Every arstro instrument and effect is ONE thing in up to four places.** This skill is the map and the order of
work for all of them; each instrument's own skill (in its folder) holds what is particular to it — its files, its
requirements, what the user decided about it, what is still open. **Load both: this one, then
`arstro.instrument.<name>`.** For a new instrument, write its skill as part of the work (§5).

> Invoke `arstro.rule` first, `arstro.rule.design` for any pixel, `arstro.rule.animation` for any motion,
> `arstro.dsp.implement` for any sample of sound, `arstro.solaris.implement` for Solaris itself. This skill does not
> repeat them; it says where they apply to an instrument.

## 1. Where an instrument lives

| part | where | rule |
|---|---|---|
| **its sound** | `core/DigitalSignalProcessing/src/<module>/` — the DSP library (a submodule, the user's own repo, branch `feature/1.0.0`) | ALL sound is here (the user, 2026-10: *"make sure all the core of those instruments and basic filters is in dsp"*). Never an oscillator, filter, envelope or effect in `apps/`. |
| **its parameters** | `core/DigitalSignalProcessing/src/device/DeviceRegistry.cpp` — a `DeviceType` (name, label, kind, every parameter once) and its `Device` adapter | The registry is the ONLY description of a parameter. Solaris's addresses, `.slp` keys, API document, panels and the VST3's parameters are all read from it. |
| **its face and adapters in Solaris** | `apps/solaris/instrument/<name>/` — the face (`<Name>Editor` / `PulsarDeck`), `<Name>InSolaris.h` (its access over the song's grammar, included by `app/widgets/DevicePanel.cpp` only), `<Name>InPlugin.h` (its access in the VST3 editor, included by `plugins/InstrumentEditor.cpp` only), its design-options page, its skill | The user asked (2026-12-04): *"put all instrument and effect inside solaris folder under sub folder name instrument"*. The face is host-free: it reads and edits through a `<Name>Access` interface; Solaris and the plugin each implement it. |
| **its VST3** | `core/DigitalSignalProcessing/apps/vst3/` (`factory.cpp` frozen ids, `arstro_vst3_plugin(... kind)` in its CMakeLists) + the editor from `apps/solaris/plugins/` | Ids, once shipped, never change. The plugin's audio equals the device's render sample for sample (`vst3_equivalence`). |
| **its standalone** | `apps/<name>/` — Pulsar only today | |

Shared Solaris pieces an instrument plugs into (not moved, shared by all): `app/widgets/DevicePanel` (builds the face for
the type), `FloatWindow` (sizes and fixes its window), `ParamMenu` (a value's right-click menu), `AnalogFace` +
`FaceLayouts.h` (Pulsar's generated face), `app/Theme.h` (tokens; an instrument's own hues as a named namespace —
`neon::`, `gyrus::`, `prism::` — each with a written reason).

## 2. Naming

**An instrument is arstro's.** Its name everywhere is `<Label> by arstro` — the VST3's name (`ARSTRO_PLUGIN_NAME`),
vendor `arstro`, its Solaris window's title and its panel header (R-UI-30). The strip it sits on is shown as WHERE it
sits — `on Pulsar` — never as its owner (the user, 2026-12-04: *"why true position and prism have name pulsar, it should
belong to arstro"* — the window had read "Prism — Pulsar", the strip being named after its instrument). A registry
`name` is lower-case one word (`prism`), its `label` the product name (`Prism`).

## 3. The order of work

**A NEW instrument or effect — the user's way, every time so far:**
1. **Design options first, on localhost** (the user, Prism: *"give me option for design first, it need to be clean and
   follow arstro theme in local host"*). A self-contained live page `apps/solaris/instrument/<name>/design-options.html`
   (three or four options sharing one state, real gestures, the Arstro tokens, the suite fonts by a `fonts` symlink to
   `../../../cosmo/assets/fonts`), served with `python3 -m http.server <port> --bind 127.0.0.1` from that folder, checked
   with a headless Chrome screenshot (`DISPLAY= google-chrome --headless=new …`). Never publish it (keep work local).
   Recommend one; list what you assumed. **Build nothing until the user picks.** Their pick usually adds features —
   put them in the page, then build.
2. **The sound** in the DSP library under `arstro.dsp.implement`: compose existing modules first, `## Math` in the
   module README, unit tests (`unittest/<name>Tests.cpp`, registered in `buildSynthTests.sh` AND `CMakeLists.txt`),
   an integration check in `tests/run_integration.py` that measures the math, `REQ-<name>-n` in `docs/requirements.md`,
   `docs/design.md` + `docs/architecture.puml`. Mutants seen red. Commit and push the submodule FIRST.
3. **The registry entry** — every parameter a parameter (the user, Prism: *"expose all param so that i can link …
   using formula of solaris"*). A list that varies in use (bands, slots) is a FIXED list of slots with an `on` switch:
   hosts store parameter ids. `DeviceRegistry::types()` lists it — update `deviceTests.cpp`'s list and REQ-device-14.
4. **Solaris**: it appears in "+ Effect" / as an instrument with no code (law 1). Its own face in
   `apps/solaris/instrument/<name>/`: `<Name>Editor.{h,cpp}` behind `<Name>Access`, `<Name>InSolaris.h`, wired in
   `DevicePanel::build` and `FloatWindow` (one fixed size). Every value eased toward the host's, a value in the hand
   drawn as it is, every transition testable mid-tween; a value right-clicked opens `ParamMenu` (`Access::menu`); words
   through `tr`/`say`/`N_` and `lang/vi.strings`. A UI test that clicks the published geometry and catches each
   transition mid-tween; frames written and LOOKED at.
5. **Its skill**: `apps/solaris/instrument/<name>/.claude/skills/arstro.instrument.<name>/SKILL.md`, shaped like the
   others (§6). Add it to the table in §7.
6. **The VST3** (`ArstroName.vst3`, `<Name> by arstro`, a new kind and frozen ids) with `<Name>InPlugin.h`, validator,
   equivalence test, `editorTests.cpp`.
7. **Docs in the same commits**: Solaris `REQUIREMENTS.md` (R- line, the user's words quoted), `docs/requirements.md`
   (DR with file anchors), `docs/PROGRESS.md` (NEXT), `app/NOTES.md` (every control's command line), the API document
   regenerated AFTER the final build (`build/apps/solaris/cli/solaris-cc api --json|--md`).

**CHANGING an instrument**: load its skill; find the layer the change belongs to (a sound → DSP; a parameter → the
registry; how it looks or is handled → its folder); amend the R-/REQ- line in place with the user's words; change; test
at the lowest level that proves it; update its skill's "state" section.

## 4. Verify

- DSP: `bash core/DigitalSignalProcessing/unittest/buildSynthTests.sh` (0 failed), `python3 tests/run_integration.py`.
- Solaris: `cmake --build build -j 8`, then **`DISPLAY= ctest --test-dir build -R solaris`** — never a window on `:1`
  (the user's desktop). One UI test: `cd build/apps/solaris/app && DISPLAY= ./solaris_app_ui_tests --only <test>`;
  frames land in `/tmp/solaris_ui_tests/<rig name>/`.
- Real-time tests (`test_the_cpu_in_the_song_bar`, `test_an_input_on_another_device_follows_the_clock`,
  `test_a_port_on_another_device_follows_the_clock`) fail under heavy machine load; re-run before blaming a change.
- `build/` is Debug at -O2 — keep it.

## 5. Commit

DSP submodule first (`feature/1.0.0`, push), then the umbrella (`main`): another session leaves files STAGED in the
umbrella (apps/interstellar/*) — commit through a temporary index (`GIT_INDEX_FILE=… git read-tree HEAD`, add your
files, commit), `git reset -- <your files>`, `git pull --rebase --autostash`, push, then re-`git add` their files. A
requirements table (request item → R- id → status) in every commit message.

## 6. An instrument's skill holds

What it is and the user's words that made it · every file of it (DSP, registry, Solaris folder, plugin, VST3 ids,
standalone, presets, docs) · its requirement ids · its tests · what the user decided (looks picked, behaviour
chosen) · how to make the usual changes · what is unverified or waiting on the user. **Keep it current: a change to the
instrument that its skill does not reflect is unfinished.**

## 7. The instruments

| skill | registry | kind | Solaris folder |
|---|---|---|---|
| `arstro.instrument.pulsar` | `pulsar` | instrument | `instrument/pulsar/` (+ the standalone `apps/pulsar/`) |
| `arstro.instrument.drumfactory` | `drumfactory` | instrument | `instrument/drumfactory/` |
| `arstro.instrument.trueposition` | `trueposition` | effect | `instrument/trueposition/` |
| `arstro.instrument.prism` | `prism` | effect | `instrument/prism/` |

The user's larger goal (2026-12-04): remake their song **Sugary Side** in Solaris; they ask for the missing effects one
at a time (reverb, compressor, limiter / master chain, delay, a sampled piano are still to come), design options first.
