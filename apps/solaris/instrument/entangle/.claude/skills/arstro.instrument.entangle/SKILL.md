---
name: arstro.instrument.entangle
description: Use when developing, changing or fixing Entangle (Entangle by arstro), the reverb — its feedback delay network, pre-delay, early reflections, per-band decay (bass ×, damping), modulation, width and cuts; its face (six knobs in two columns, the decay field with its handles); its VST3 (ArstroEntangle.vst3). Load arstro.instrument first. Lists every file of its folder, apps/solaris/instrument/entangle/ (dsp, device, face, vst3, tests, docs), its requirement ids, tests, the user's decisions and what is still open.
---

# arstro.instrument.entangle — Entangle by arstro

> Load `arstro.instrument` first. Its place in the Sugary Side list: `arstro.solaris.instrument.development.remaining`.

**What it is.** A reverb: a pre-delay, twelve early reflections, four diffusing all-passes and an eight-line feedback
delay network whose tail rings longer in the lows (bass ×) and dies faster above the damping frequency; modulated,
widened, cut and mixed with the dry. It answers Fruity Reeverb 2, which Sugary Side uses sixteen times (two buses).
The user, 2026-12-04: *"now do reverb, give me design option, reverb will named Entangle by arstro"*; picking:
*"option A good but make the UI smaller in width and put all knob to the left in 2 column, implement the vst3 and add to
solaris"*.

## Files

| part | file (in `apps/solaris/instrument/entangle/`) |
|---|---|
| sound | `dsp/Entangle.{h,cpp}` — math `dsp/README.md` (E1)–(E12); `Entangle::rt60At` the curve the face draws |
| device | `device/EntangleDevice.cpp` — `instrument::entangle()`, twelve parameters (% knobs are 0 … 100) |
| face | `face/EntangleEditor.{h,cpp}` behind `EntangleAccess` — 760 × 330: knobs `knobRect(0…5)` (Size, Diffusion · Width, Modulation · Dry, Wet), the field `fieldRect()` (a 140 × 64 picture recomputed when a drawn value moves, `fieldRevision()`), handles `handlePoint(PreDelay, Decay, Bass, Damping, LowCut, HighCut)` |
| in Solaris | `face/EntangleInSolaris.h` (`SolarisEntangleAccess`: ONE `set` line a step; right-click → `openParamMenuFor`); wired in `DevicePanel::build` / `layout`, `FloatWindow` (its size) |
| in its plugin | `face/EntangleInPlugin.h` (`PluginEntangleAccess`: the host's edits; no menu) |
| its plugin | `vst3/plugin.cmake` — `ArstroEntangle.vst3`, "Entangle by arstro", kFxReverb, ids D5A1326C-D92A4CBD-9F9FAD95-B79817FA / 48D62843-8B674272-AD8E820A-AFB78313 (FROZEN) |
| requirements | `docs/requirements.md` (REQ-entangle-1…7) |
| design page | `docs/design-options.html` (A–D; A chosen, narrowed, knobs left in two columns) |

**Requirements.** REQ-entangle-1…7; Solaris R-FX-21 (the device), R-UI-31 (its face), R-UI-30 (named "by arstro").

**Tests.** `tests/entangleTests.cpp` (ctest `instrument_entangle`), `tests/integration_checks.py` (`check_entangle_rt60`);
`instrument_catalog`; `vst3_validate_entangle`, `vst3_equivalence`; Solaris `test_entangles_window_is_its_face`,
`test_mixer_matrix_effects_and_device_panel` (the "+ Effect" menu: True Position, Prism, Entangle); plugin
`test_entangles_editor_is_its_face`.

## Decided (do not undo without the user)

- Option A, the decay field — narrowed to 760 wide, all six knobs on the left in two columns.
- Twelve parameters: Fruity Reeverb 2's set without its tempo-synced pre-delay.
- The field's curve and brightness are `rt60At` — the engine's own filters, never a separate drawing model.

## Usual changes

- **A new parameter** (duck, freeze, send): `Entangle::Params` + (E-n) in the README, `device/EntangleDevice.cpp` (a new
  index LAST — a shipped plugin stores ids by index order through the registry), the face (a knob slot or a handle),
  vi.strings, tests.
- **The tail's colour**: (E6)–(E8) — keep `rt60At` computing from the same `loopFilters`, and the decay test within 20 %.

## Open / unverified

- NOT heard by the user; the window and the plugin not tried by hand or in a third-party host.
- Asked on the design page, not answered: ducking, a Send switch, a tempo-synced pre-delay, freeze (shimmer needs a pitch
  shifter).
