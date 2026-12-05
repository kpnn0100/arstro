---
name: arstro.instrument.venturi
description: Use when developing, changing or fixing Venturi (Venturi by arstro), the compressor — its detector (peak / RMS, side chain with its high-pass), soft-knee curve, attack / release, makeup (auto) and mix; its face (C3 "Tall": numbers, the curve with its handles, four knobs, SC high-pass, switches); its VST3 (ArstroVenturi.vst3). Load arstro.instrument first. Lists every file of its folder, apps/solaris/instrument/venturi/ (dsp, device, face, vst3, tests, docs), its requirement ids, tests, the user's decisions and what is still open.
---

# arstro.instrument.venturi — Venturi by arstro

> Load `arstro.instrument` first. Its place in the Sugary Side list: `arstro.solaris.instrument.development.remaining`.

**What it is.** A feed-forward compressor in the log domain: the louder channel's level (peak, or RMS over 10 ms) — or
another strip's sound through a side chain and its high-pass — on a soft-kneed curve, the gain smoothed by attack and
release, makeup (or auto makeup) and a dry/wet mix. It answers Fruity Compressor (×16 in Sugary Side) and Pro-C 2 (the
kick). The user, 2026-12-05: *"now do compressor, give me design option named Venturi"*; picking: *"C3 nice, implement it
add to solaris too"*.

## Files

| part | file (in `apps/solaris/instrument/venturi/`) |
|---|---|
| sound | `dsp/Venturi.{h,cpp}` — math `dsp/README.md` (V1)–(V8); `Venturi::curveDb` the curve the face draws |
| device | `device/VenturiDevice.cpp` — `instrument::venturi()`, eleven parameters, `takesKey`, readings `reduction`, `level` |
| face | `face/VenturiEditor.{h,cpp}` behind `VenturiAccess` — 218 × 344: `numberRect(0…2)` (Threshold, Ratio, Knee), `plotRect()` (−54 … 0 dB both ways), `meterRect()`, `handlePoint(Threshold, Knee, Ratio)`, `knobRect(0…3)` (Attack, Release, Makeup, Mix), `scRect()` (SC high-pass, dim unless the side chain is on: `scLit()`), `switchRect(0…2)` (Auto, Side chain, RMS: `switchLit`) |
| in Solaris | `face/VenturiInSolaris.h` (`SolarisVenturiAccess`: ONE `set` line a step; readings from the model; right-click → `openParamMenuFor`); wired in `DevicePanel::build` / `layout` / `readingsH` (no readings band — the face draws them), `FloatWindow` (its size) |
| in its plugin | `face/VenturiInPlugin.h` (`PluginVenturiAccess`: the host's edits; no menu, no meters) |
| its plugin | `vst3/plugin.cmake` — `ArstroVenturi.vst3`, "Venturi by arstro", kFxDynamics, ids CC2B232D-A54A4025-A4970E8C-2E8D1AF6 / 1C1B02A6-757446AD-9431B63C-8B8220C9 (FROZEN) |
| requirements | `docs/requirements.md` (REQ-venturi-1…7) |
| design page | `docs/design-options.html` (A–D, then C1–C4; C3 chosen) |

**Requirements.** REQ-venturi-1…7; Solaris R-FX-22 (the device), R-UI-32 (its face), R-UI-30 (named "by arstro").

**Tests.** `tests/venturiTests.cpp` (ctest `instrument_venturi`), `tests/integration_checks.py` (`check_venturi_curve`);
`instrument_catalog`; `vst3_validate_venturi`, `vst3_equivalence`; Solaris `test_venturis_window_is_its_face`,
`test_mixer_matrix_effects_and_device_panel` (the "+ Effect" menu: True Position, Prism, Entangle, Venturi); plugin
`test_venturis_editor_is_its_face`.

## Decided (do not undo without the user)

- C3 "Tall": numbers on top, the curve, four knobs, switches; as small as possible. The SC high-pass row was added (C3
  had no place for `schp`) — dim until the side chain is on.
- The curve drawn is `Venturi::curveDb` of the drawn values — the engine's own function.
- Handles: threshold at the knee's start, the knee's end, ratio at 0 dB in.

## Usual changes

- **A new parameter** (lookahead, range, link, style): `Venturi::Params` + (V-n) in the README, `device/VenturiDevice.cpp`
  (a new index LAST), the face, vi.strings, tests.
- **The plugin's side chain**: a second input bus in the shared VST3 wrapper, handed to `setKey`.

## Open / unverified

- NOT heard by the user; the window and the plugin not tried by hand or in a third-party host.
- The plugin has no side-chain bus and no meters.
- Asked on the design page, not answered: lookahead, stereo link, a range limit, styles (opto / VCA / vintage).
