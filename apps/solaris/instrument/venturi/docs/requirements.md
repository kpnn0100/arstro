# Venturi — requirements

Source: user request, 2026-12-05 — *"now do compressor, give me design option named Venturi"*; then *"redesign"*; then
*"C curve seem good but make it more clean and organize, give option arround that, as small as possible"*; then, picking
C3 "Tall" of four (`design-options.html`): *"C3 nice, implement it add to solaris too"*. The compressor Sugary Side needs
(Fruity Compressor ×16, FabFilter Pro-C 2 ×1). Math: [`../dsp/README.md`](../dsp/README.md). Solaris's side: R-FX-22,
R-UI-32.

- **REQ-venturi-1** **The curve.** Under the threshold nothing changes; over it the steady output is T + (x − T)/R, a soft
  knee of W dB between (V3); makeup adds, auto makeup adds half the full-scale reduction (V6); mix 0 is the input to the
  bit (V7). Nothing allocated while it plays.
- **REQ-venturi-2** **Attack and release.** One-pole on the gain in dB: closing 1 − e⁻¹ of the way in the attack time,
  opening likewise in the release time (V4).
- **REQ-venturi-3** **A soft knee** that meets both lines with their slopes (C¹) (V3).
- **REQ-venturi-4** **A side chain.** On: the key (another strip's sound, R-MIX-15) through its own Butterworth high-pass
  drives the gain, not the input (V1). Off: a key changes nothing.
- **REQ-venturi-5** **Peak or RMS.** RMS over 10 ms, × √2 so a sine reads its peak in both (V2).
- **REQ-venturi-6** **A device.** Type `venturi` (an Effect, `takesKey`), eleven parameters — `threshold`, `ratio`, `knee`,
  `attack`, `release`, `makeup`, `auto`, `mix`, `sidechain`, `schp`, `detector` — every one an address in Solaris; two
  readings, `reduction` and `level` (dB), which its face draws; the same samples however a host cuts time.
- **REQ-venturi-7** **A VST3 plugin.** `ArstroVenturi.vst3` ("Venturi by arstro", `Fx|Dynamics`), ids FROZEN in
  `../vst3/plugin.cmake` — processor CC2B232D-A54A4025-A4970E8C-2E8D1AF6, controller 1C1B02A6-757446AD-9431B63C-8B8220C9;
  equal to the device sample for sample with the threshold and ratio moved off the block's grid (`vst3_equivalence`);
  passes the SDK's validator; its editor is Venturi's face. It has no side-chain bus yet (the switch listens to silence
  there), and its face shows no meters (the editor holds no handle on the processor).

Not built (asked on the design page, not answered): lookahead, stereo link, a range limit, styles (opto / VCA / vintage).
