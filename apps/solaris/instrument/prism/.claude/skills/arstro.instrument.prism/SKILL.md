---
name: arstro.instrument.prism
description: Use when developing, changing or fixing Prism (Prism by arstro), the equaliser — its bands, mid/side, IIR/FIR, the output spectrum, its face (the plot, the ±12/±24 scale, the band inspector, the right-click parameter menu), a band's gain bound to a side chain (`ch_1.level`), or its VST3 (ArstroPrism.vst3). Load arstro.instrument first. Lists every file of its folder, apps/solaris/instrument/prism/ (dsp, device, face, vst3, tests, docs), its requirement ids, tests, the user's decisions and what is still open.
---

# arstro.instrument.prism — Prism by arstro

> Load `arstro.instrument` first (where things live, the order of work, naming, verifying, committing).

**What it is.** An equaliser of up to 24 bands, each bell / low shelf / high shelf / low cut / high cut / notch, each
hearing the whole signal, its mid or its side, worked as IIR (biquads, no latency) or FIR (the same curve, linear
phase), with the output's spectrum drawn behind its curve. The first effect of the Sugary Side remake.
The user, 2026-12-04: *"now start from EQ — the name will be Prism by arstro — eq by band (dynamic add band), eq mid or
side, expose all param so that i can link a band amplitude [to] a side chain using formula of solaris — give me option
for design first"*; then, picking: *"Option D is nice, but add feature for kind of processing, iir or fir and if a band
is too low, expand the scale to twice, example when band 7 go to pass -12 db, the scale expand to +-24; also show the
output audio spectrum in the background so user can see what happening"*; then *"when right click on the value should
show option for param"*.

## Files

| part | file (in `apps/solaris/instrument/prism/`) |
|---|---|
| sound | `dsp/Prism.{h,cpp}` — math `dsp/README.md` (P1)–(P12); a band is the library's `Biquad` (B1)–(B10) |
| spectrum | the DSP library's `spectral/SpectrumTap` — `Device::spectrumTap()`, a shared handle the render thread writes |
| device | `device/PrismDevice.cpp` — `instrument::prism()`: `mode` (iir·fir), `gain` (dB), `band1…24` × `on`, `shape`, `freq`, `gain`, `q`, `hears` = 146 parameters |
| face | `face/PrismEditor.{h,cpp}` behind `PrismAccess` (value, set, spectrum, address, bound, live, menu) — 1000 × 432 |
| in Solaris | `face/PrismInSolaris.h` (`SolarisPrismAccess`); wired in `DevicePanel::build` / `layout`, `FloatWindow` (size) |
| in its plugin | `face/PrismInPlugin.h` (`PluginPrismAccess`: the host's edits; no formulas, no menu, no spectrum) |
| spectrum path | `engine/Engine::deviceTap` → `SolarisService::mLiveTaps` / `deviceSpectrum` → `AppHooks::deviceSpectrum` → `FloatWindow` → `DevicePanel::readSpectrum` |
| side chain | `<strip>.level` in formulas: Solaris's `core/Bindings.cpp levelRead`, `core/Compile.cpp` (`g.levels`), `engine/Expr.h` (`varSlots`, `kLevelAttackMs` 2, `kLevelReleaseMs` 120), `engine/Engine.cpp` (`StripState::level`) |
| colours | Solaris's `app/Theme.h` `prism::` — stereo the foreground, mid the accent, side cyan `0x4FB8D6` |
| its plugin | `vst3/plugin.cmake` — `ArstroPrism.vst3`, "Prism by arstro", kFxEQ, ids 0157EBC4-7CE444AB-A4FF4779-CFCA26E5 / 6CF8C0AA-177E4B39-AEC49DEA-21447C26 (FROZEN, new 2026-12-04) |
| requirements | `docs/requirements.md` (REQ-prism-1…8) |
| design page | `docs/design-options.html` (options A–D; D chosen) |

**Requirements.** REQ-prism-1…7 (`core/DigitalSignalProcessing/docs/requirements.md`). Solaris R-FX-20 (the device),
R-UI-29 (the face, amended for the right-click menu), R-AUTO-15 (`<strip>.level`), R-UI-30 (named "by arstro").
As built: DR-FX-20, DR-UI-29, DR-AUTO-15 in `apps/solaris/docs/requirements.md`.

**Tests.** `tests/prismTests.cpp` (ctest `instrument_prism`), `tests/integration_checks.py` (`check_prism_curve`);
`vst3_validate_prism`, `vst3_equivalence` (FIR, a band moved and one switched off the grid); Solaris
`test_prisms_window_is_its_face` (uiTests), `test_a_formula_reads_a_strips_level` (serviceTests),
`test_mixer_matrix_effects_and_device_panel`; plugin `test_prisms_editor_is_its_face`.

## Decided (do not undo without the user)

- Layout D: one plot, the mid's and the side's curves as two tinted bodies, the chosen band beside it.
- The scale ±12 dB, opening to ±24 when any band's gain passes ±12, closing under ±11 — eased. A gain is dragged by the
  pointer's TRAVEL, so it never jumps as the scale moves.
- A band's number is the registry's (band 7 is `band7.gain`), not its place among the lit bands.
- "Add a band" lights the first band that is off (ONE `set` line); the right button on a dot puts the band out; a VALUE
  right-clicked opens the shared parameter menu (Create Automation, Formula…, Clear Binding, Reset to Default, Learn
  MIDI CC, Copy…).
- A bound value is drawn as it plays (the binding's live value). The spectrum shows only while the song plays.
- The level is written `ch_1.level` (not `level(ch_1)`); attack 2 ms, release 120 ms, fixed.
- FIR: N = 4096 at 48 kHz, latency N/2 + B = 2560 samples (53 ms), compensated by Solaris.

## Usual changes

- **A new band shape**: `Prism::Shape` + `typeOf` (a `Biquad` type) in `dsp/`, the `shape` choices in `device/PrismDevice.cpp`, the
  face's `kShapeNames` and its 2 × 3 shape grid (`shapeRect`), vi.strings, (P2) in the README, a case in
  `Prism_a_band_is_its_biquad`.
- **Steeper cuts (24 / 48 dB/oct)**: cascade the band's biquad (a `slope` parameter per band), the curve
  (`bandDb`, `responseDb`, the face's `bandDb`) sums the stages; the FIR follows by itself (it samples the magnitude).
- **More bands**: `Prism::kBands` and `PrismEditor::kBands` — but parameter ids are frozen once a VST3 ships.
- **The face**: `PrismEditor` only; publish geometry (`…Rect`) and live values for the test; ease everything.

## Open / unverified

- NOT heard by the user; the window not tried by hand in the live app.
- `ArstroPrism.vst3` built (2026-12-04) and equal to the device; NOT tried in a third-party host. In the plugin the face
  draws no spectrum (the editor holds no handle on the processor's device) and offers no formulas or menu.
- Not built: typing a value, an output-gain control on the face (the `gain` parameter exists), a level of the master or
  a port, a choice of the level's attack / release.
