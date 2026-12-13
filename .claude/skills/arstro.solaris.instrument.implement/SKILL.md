---
name: arstro.solaris.instrument.implement
description: Use to BUILD or CHANGE an arstro instrument or effect end to end — a new one (a limiter, a delay, a synth) or a feature of Pulsar, Drum Factory, True Position, Prism, Entangle, Venturi. The working recipe - where every file goes (apps/solaris/instrument/<name>/ dsp, device, face, vst3, tests, docs, skill), the exact shape of each file (CMake, the DeviceType, the face behind an Access, plugin.cmake), what a VST3 build requires (frozen class ids, frozen parameter ids, state, the equivalence scene, the editor), and every place Solaris must be told (ARSTRO_INSTRUMENTS, DevicePanel, FloatWindow, Theme tokens, the word table, the API document). Also what to do when a parameter is withdrawn, a patch must migrate, a device holds its own data, or a face needs a touch layout. Invoke for "add an effect", "make a limiter", "implement the design", "add a parameter to Pulsar", "make it a VST3", "add it to Solaris".
---

# arstro.solaris.instrument.implement

> Invoke `arstro.rule` first (requirements-first, V-model, commit and push), `arstro.rule.design` and
> `arstro.rule.animation` for any pixel, `arstro.dsp.implement` for any sample. `arstro.instrument` is the MAP of the
> instruments and holds the user's order of work; each instrument's own skill (`arstro.instrument.<name>`, in its
> folder) holds what was decided for it. **This file is the recipe: what to write, where, in what shape.**

## 0. Before any code

1. **The user's loop.** A new instrument, a new face or a redesign starts as a LIVE page on localhost
   (`<name>/docs/<what>.html`, served `python3 -m http.server 8796 --bind 127.0.0.1` from that `docs/` folder, checked
   with `DISPLAY= google-chrome --headless=new --screenshot=…`). Nothing is built until the user says so ("i accept,
   implement it"). Expect several passes; each is a commit of the page. Never publish it (keep work local).
2. **Requirements first.** `REQ-<name>-n` lines in `<name>/docs/requirements.md` with the user's words quoted; a
   Solaris `R-…` line when Solaris itself changes (a command, a model field, a face in its window). A table
   *request item → id → new / changes / covered* goes in the reply and the commit.
3. **Say what the page showed that the build will not.** If the accepted design promises something the engine cannot
   do (an effect twice in a rack, functions in an equation), tell the user in the hand-over — never silently.

## 1. Where every file goes

```
apps/solaris/instrument/<name>/
  CMakeLists.txt                     three lines (below)
  dsp/<Name>.{h,cpp} + README.md     the SOUND, built only from core/DigitalSignalProcessing blocks; README = ## Math
  device/<Name>Device.cpp (+ .h)     the Device and `arstro::instrument::<name>()` — the ONLY description of a parameter
  face/<Name>Editor.{h,cpp}          the face, host-free, behind <Name>Access (or a host struct of std::function)
  face/<Name>InSolaris.h             Solaris's access — included by app/widgets/DevicePanel.cpp ONLY
  face/<Name>InPlugin.h              the plugin editor's access — included by plugins/InstrumentEditor.cpp ONLY
  vst3/plugin.cmake                  the bundle, its name, category and FROZEN class ids
  vst3/ParamIds.inc                  only once a parameter has been withdrawn or reordered (§4)
  tests/<name>Tests.cpp              MiniTest unit tests (ctest `instrument_<name>`)
  tests/integration_checks.py        CHECKS = [(title, fn)] measured from instrument_render's WAVs
  docs/requirements.md, *.html       REQ- lines; the design pages; `fonts` → ../../../../cosmo/assets/fonts
  .claude/skills/arstro.instrument.<name>/SKILL.md
```

A new BUILDING BLOCK (a filter topology, a pitch detector, a new seam on `Device`) is the DSP library's — the
submodule `core/DigitalSignalProcessing` (branch `feature/1.0.0`): its own REQ-, README math, unit test, commit and
PUSH first, then the umbrella records the pointer. An instrument's `dsp/` composes blocks; it never copies one.

## 2. The shapes

**`<name>/CMakeLists.txt`**
```cmake
arstro_instrument(<name> dsp/<Name>.cpp device/<Name>Device.cpp)
arstro_instrument_tests(<name> tests/<name>Tests.cpp)
include(vst3/plugin.cmake)
```
and the name added to `ARSTRO_INSTRUMENTS` in `apps/solaris/instrument/CMakeLists.txt` — its place in that list is its
place in Solaris's "+ Effect" / instrument list. `ARSTRO_INSTRUMENTS` is a CACHE variable: a build tree that
already exists keeps its old list until `cmake -S . -B build -DARSTRO_INSTRUMENTS="<the new list, ; between>"` is run
once (2026-12-13, Grand: `ninja: unknown target 'grand_tests'`). There is no limit on what is offered (the user,
2026-12-13: "remove the rule, that rule is only for base developement, now it time to extend" — Solaris R-INST-16's
limit withdrawn): a new one needs its own requirement, no amendment of another's, and one test line — the catalog's
list in `instrument/tests/catalogTests.cpp` (and its kind there, if it is an instrument). The face's `.cpp` needs no line: `apps/solaris/app/CMakeLists.txt`
globs `instrument/*/face/*.cpp` into `solaris_app`.

**The device** (`device/<Name>Device.cpp` — Venturi's is the shortest to copy):
```cpp
#include "device/Device.h"
#include "device/DeviceKit.h"          // num, choice, Binding, specsOf, lin, runChannels
namespace arstro {
  namespace { using namespace devicekit;
    class <Name>Device : public Device {
      explicit <Name>Device(const DeviceType &t) : Device(t) { applyAll(); }
      void process(Sample *const *io, int channels, int frames) override;   // allocates NOTHING
      void reset() override;
      void apply(int i, double v) override;                                 // parameter i took value v
    };
  }
  namespace instrument {
    DeviceType <name>() {
      DeviceType t;
      t.name = "<name>"; t.label = "<Label>"; t.kind = DeviceKind::Effect;  // or Instrument
      t.summary = "…";
      t.params = {num("threshold", "Threshold", "dB", -60, 0, -18), choice("mode", "Mode", {"a", "b"}, 0), …};
      t.groupLabels = {{"", "<Label>"}};        // every group (the prefix before a name's dot) titled
      t.create = [](const DeviceType &self) -> std::unique_ptr<Device> { return std::make_unique<<Name>Device>(self); };
      return t;
    }
  }
}
```
`num(name, label, unit, min, max, def, logScale=false, integer=false)`. Rules that bite later:
- **Every control is a parameter** (the user: "expose all param so that i can link … using formula"). A list that
  varies in use (bands, slots, macros) is a FIXED list with an `on` / count parameter — hosts store parameter ids.
- **Parameters are only ever APPENDED.** A choice list only grows at its end. See §4 before removing one.
- Optional seams on `DeviceType` / `Device`: `takesKey` + `setKey` (a side chain), `takesSample` + `setSample`,
  `readings` + `reading(i)` (meters a face draws), `tables` + `setTable` / `tableData` (data the SONG keeps — cycles
  of 2048 points), `migrate` (rewrite a stored patch from before a change), `paramIds` (§4), `latency()`.
- State a face needs that is NOT a number (a name, a table) is not a parameter: a name is `device label <dv> <param>`
  (R-INST-19, `DeviceNode::labels`), data is a table (R-INST-18). Do not invent a path where the song should own it.

**`vst3/plugin.cmake`**
```cmake
arstro_instrument_vst3(<name> Arstro<Name>
  TYPE <name> NAME "<Label> by arstro" CATEGORY kFxDynamics     # kFxEQ kFxReverb kFxSpatial kInstrumentSynth kInstrumentDrum …
  PROCESSOR 0x…… 0x…… 0x…… 0x……
  CONTROLLER 0x…… 0x…… 0x…… 0x……)
```
New ids: `python3 -c "import uuid; print(uuid.uuid4().hex, uuid.uuid4().hex)"`, eight hex digits a word. From then on
FROZEN (a host stores them in every project). Name is always `<Label> by arstro`.

**The face** — `<Name>Editor : artboard::Segment` with `static constexpr kWidth, kHeight` (one size), built from an
`<Name>Access` (`value(param)`, `set({{param, value}…})` — ONE edit, `menu(param, world)`, `reading(...)`), never from
a service or a panel. What works (Pulsar's lab face is the fullest example, `pulsar/face/PulsarLab.cpp`):
- **One hit list.** `layout()` fills a vector of hits (kind, rect, parameter) for the state shown; painting AND
  gestures read that list, and tests aim at accessors over it (`controlRect(param)`). A sheet over the page goes in a
  SECOND list: the page stays laid out and drawn under it, only its input is taken (the user: "when i open preset, all
  knob disappear" — never again).
- **Eased, always.** Every model value is drawn through an `AnimatedProperty` (`motion::kCatchUpMs`); a held control
  is `set()` to the pointer directly; a list scrolls by an eased offset, clipped; a sheet fades. Publish the LIVE value
  for a test to catch mid-way.
- **A drag is light.** The control follows every pointer event, but its `set` line is queued and sent from `advance`
  at most once a frame (33 ms), the newest only, flushed on release. Cache per-bind what paint asks per-frame.
- **Left button only on Down.** A right press is the menu, never a drag. The face's own menu items come first, then the
  host's shared ones (`DevicePanel::paramItems`: Copy Address, Create Automation, Formula…, Learn MIDI CC).
- **Bound and lit.** A parameter with a `formula` is drawn where it PLAYS (`BindingModel::live`), says its binding
  (`bindingText`) and takes no drag; the last change is lit (`DeviceModel::lastChanged`).
- **Words and colours.** Every drawn word goes through `tr(N_("…"))` and has a line in `apps/solaris/lang/vi.strings`
  (two UI tests fail otherwise — one for a word not from the table, one for a table line no code says). Colours are
  functions in `apps/solaris/app/Theme.h` in a namespace of the instrument's (`lab::`, `prism::`, `gyrus::`) with the
  reason written there — `Color::hex(` outside Theme fails a test. The suite's font has no ◀ ▶ ▲ ▼: draw them.
- **It fits.** One design size; where the window is smaller the face is SCALED down (`scaleX/scaleY`), never cropped,
  and its `FloatWindow` kept inside the app (`WindowLayer::layout`).
- **Touch.** A small-screen layout is a second layout of the SAME face (`setCompact`): sections on a rail, 44 px
  targets, taps instead of right-click / drag-and-drop / typing, lists that scroll under a finger. A host with no
  scene drives it with `renderInto` / `pointerIn`.

## 3. Telling Solaris (the default instrument needs no code; its own face does)

| where | what |
|---|---|
| `instrument/CMakeLists.txt` | the name in `ARSTRO_INSTRUMENTS` |
| `app/widgets/DevicePanel.h` | forward declarations, `<name>()` accessor, the `shared_ptr` members, `friend class Solaris<Name>Access` |
| `app/widgets/DevicePanel.cpp` | `#include "<name>/face/<Name>InSolaris.h"`; in `build`: `if (d.type == "<name>" && analogFace) { … addChild; mBody->visible = false; mBuilt = true; return; }`; in `layout`: centre it at `bodyTop()`; in `bind` if the face takes the model itself; `readingsH` 0 if it draws its own meters |
| `app/widgets/FloatWindow.cpp` | `openDevice`: the window's size `kWidth + 2` × `kHeight + DevicePanel::kHeaderH + FloatWindow::kTitleH + 2`, and `setFixedSize(true)` |
| `app/Theme.h` | its hues, named, with why |
| `lang/vi.strings` | every word it draws |
| `plugins/InstrumentEditor.{h,cpp}` | the same face in the plugin's editor, through `<Name>InPlugin.h` (`preferredSize`, `fixedSize`) |
| `docs/api.json`, `API.md`, `ntwb-api.json` | regenerated after the FINAL build — the registry is in them |

A new command, address or model field for it (a `device table`, a `device label`) is `arstro.solaris.implement`'s
recipe: a row in `commandSpecs()`, a case in `dispatch`, the `.slp` key in `model/Project.cpp`, the field in
`AppModel.h` + `AppModelCodec.cpp` (`appModelFields()` too), an L2 test, the API regenerated.

## 4. What the VST3 requires

- **It IS the device.** `arstro_vst3_plugin` (the DSP library's `apps/vst3/RegistryPlugin`) wraps the type from a
  catalog of that instrument alone; the plugin's audio must equal the device's, sample for sample: add a scene to
  `instrument/tests/vst3Equivalence.cpp` (values, a few automation points) and one to `tests/render.cpp` when an
  integration check needs it. `vst3_validate_<name>` (the SDK's validator) is declared automatically.
- **Parameter ids are frozen.** A parameter's id is its index — until one is withdrawn or inserted; then the type
  carries `paramIds` from `vst3/ParamIds.inc` (`{"name", id},` a line each, never changed, a withdrawn one's line kept,
  a new one the next number at the END). Pulsar does this; a parameter with no line fails its test. In tests, a host's
  id is `type.paramId(index)`, never the index.
- **State.** Values are stored by NAME (a later version's unknown name is skipped); a sample as `sample.rate/.data`,
  a table as `table.<name>=`; all in the library's 16-bit base64. `migrate` is not run on a plugin's state — keep old
  names readable or accept their loss knowingly.
- **The editor.** Attached by `apps/solaris/plugins` (`InstrumentEditor`): the SAME face class as Solaris's, behind
  `<Name>InPlugin.h`; a drag is `beginEdit` once, `performEdit` per step with the shared mapping, `endEdit` on release
  (`plugins/tests/editorTests.cpp` — add `test_<name>s_editor_is_its_face`).
- **The SDK** lives outside the repo (`VST3_SDK_ROOT`, default `~/sdk/vst3sdk`); without it the plugin targets are
  skipped and nothing else breaks. Bundles land in `build/vst3/Arstro<Name>.vst3`;
  `cmake --build build --target vst3_install` copies them to `~/.vst3`.

## 5. Changing what has shipped

| change | do |
|---|---|
| a new parameter | append it (its binding, its place on the face); Pulsar: also a line at the end of `ParamIds.inc` |
| a parameter withdrawn / renamed | remove it from the type, KEEP its id line; write `DeviceType::migrate` (name → text fields in place, return a line per thing done) — Solaris runs it at every song open and preset load and says `migrated: …`; convert the factory presets by the same rule; a test with an old patch |
| the song must carry data | `DeviceType::tables` + `device table`; never a path |
| a new look | the page on localhost first; the old face's tests are retired BY NAME with the reason, the face that still uses it elsewhere (plugin, standalone) keeps its tests |
| presets | a generator script in the instrument's `app/tools/` (or hand-written `.slpreset` in `apps/solaris/presets/<type>/`, `category = <Folder>`); render every one (`pulsar render --preset … --out …`) and MEASURE peak and level — none silent, none clipping; say they are not judged by ear. A folder holds twenty or more (a service test counts) |

## 6. Verify, in this order

```bash
cmake --build build -j 8
export SOLARIS_TEST_DIR=<scratch>/svc SOLARIS_UI_TEST_DIR=<scratch>/ui
DISPLAY= ctest --test-dir build -R 'instrument|vst3|editor|pulsar|^unit$|^integration$'   # the instrument, its plugin, the library
DISPLAY= ctest --test-dir build -R solaris                                                # the app (never a window on :1)
cd build/apps/solaris/app && DISPLAY= ./solaris_app_ui_tests --only <test>                # one UI test; frames in $SOLARIS_UI_TEST_DIR/<rig>/
build/apps/solaris/cli/solaris-cc api --json > apps/solaris/docs/api.json                 # then --md > API.md, and
build/apps/solaris/cli/solaris-cc ntwb api > apps/solaris/docs/ntwb-api.json              # `ntwb api` > ntwb-api.json
```
- **Sound is measured**: a unit test on numbers (a spectral ratio, a level, bit-equality across block sizes, no
  allocation after warm-up), an integration check against the README's math, and end to end through `solaris-cc`
  (`project new … : clip add --instrument <name> … : render --out x.wav`, then FFT the file). A render that "worked"
  and is silent is a bug.
- **A face is looked at**: `r.write(r.dir + "/<shot>.png")` in the UI test, then READ the PNG. Catch each transition
  mid-tween. The rig's `world()` only moves a rect — a scaled face is mapped by both corners.
- **Watch it fail first**; name in the commit what was seen red.
- `solaris_control` currently differs on `pluginFolders` between the CLI and the live window (R-VST-12) — check it is
  still only that before calling a run clean.

## 7. Hand over

- The instrument's skill updated (files, ids, tests, what the user decided, what is open) and
  `arstro.instrument` §7 / `instrument/README.md` for a new one; `apps/solaris/REQUIREMENTS.md`, `docs/requirements.md`
  (DR with anchors), `docs/PROGRESS.md` (NEXT), `app/NOTES.md` (every control's command line).
- **Commit and push** (the user: "auto push please"): the DSP submodule first when it moved — commit, push
  `feature/1.0.0` — then the umbrella. Another session leaves files staged: commit through a temporary index
  (`GIT_INDEX_FILE=<scratch>/idx git read-tree HEAD; git add -- <your paths>; git commit …`), then
  `git reset -q -- <your paths>` so the shared index matches HEAD. **Run `git diff --cached --stat` before EVERY
  commit, even a one-file one:** a plain `git commit` takes whatever is staged — on 2026-12-12 it swept 21 of another
  session's Interstellar files into this skill's own commit and pushed them (taken back in the next commit, the files
  staged again as they were). Never `rm` with a shell variable path.
- Tell the user, in plain words: what was built, what was measured (and that their ears and eyes have not judged it),
  what differs from the accepted design, what is not done.
