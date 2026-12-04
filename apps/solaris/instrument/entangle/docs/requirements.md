# Entangle — requirements

Source: user request, 2026-12-04 — *"now do reverb, give me design option, reverb will named Entangle by arstro"*, then,
picking option A of four (`design-options.html`): *"option A good but make the UI smaller in width and put all knob to the
left in 2 column, implement the vst3 and add to solaris"*. The reverb Sugary Side needs (Fruity Reeverb 2 ×16). Math:
[`../dsp/README.md`](../dsp/README.md). Solaris's side: R-FX-21, R-UI-31.

- **REQ-entangle-1** **A reverb that leaves the dry alone.** dry and wet are linear gains on the input and the reverb;
  wet 0 is the input to the bit. Nothing allocated while it plays; every setting may move while it plays (a size change
  glides the lines, τ 60 ms).
- **REQ-entangle-2** **Pre-delay and early reflections.** 0 … 250 ms before anything wet; twelve reflections over ~4 … 89
  ms scaled by size (E2)–(E3).
- **REQ-entangle-3** **A decay that differs by band.** RT60 = decay at the mids, × bass in the lows, × 0.3 above the damping
  frequency — `Entangle::rt60At` says it from the loops' own filters, and the measured tail agrees within 20 % (E6)–(E10).
- **REQ-entangle-4** **Width.** Mid/side on the wet: 0 a mono tail, 1 the network's two halves apart (E12).
- **REQ-entangle-5** **Wet cuts.** A low cut and a high cut, Butterworth, on the wet sound only (E12).
- **REQ-entangle-6** **A device.** Type `entangle` (an Effect), twelve parameters — `predelay`, `size`, `diffusion`,
  `decay`, `bass`, `damping`, `lowcut`, `highcut`, `width`, `modulation`, `dry`, `wet` — every one an address in Solaris;
  stereo in (their mean feeds the network), stereo out; the same samples however a host cuts time.
- **REQ-entangle-7** **A VST3 plugin.** `ArstroEntangle.vst3` ("Entangle by arstro", `Fx|Reverb`), ids FROZEN in
  `../vst3/plugin.cmake` — processor D5A1326C-D92A4CBD-9F9FAD95-B79817FA, controller 48D62843-8B674272-AD8E820A-AFB78313;
  equal to the device sample for sample with the size and damping moved off the block's grid (`vst3_equivalence`); passes
  the SDK's validator; its editor is Entangle's face.

Not built (asked on the design page, not answered): a ducking amount, a Send switch (dry to 0 in one click), a
tempo-synced pre-delay, freeze; shimmer needs a pitch shifter the library does not have.
