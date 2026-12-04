# Prism — requirements

Moved 2026-12-04 from the DSP library's `docs/requirements.md` with the instrument (each arstro instrument is one folder:
Solaris R-UI-30). The ids are unchanged. Its math: [`../dsp/README.md`](../dsp/README.md). Solaris's side of it: the
R- lines named here, in `apps/solaris/REQUIREMENTS.md`.

### Prism — an equaliser by band, mid or side, IIR or FIR (source: user request, 2026-12-04: *"now start from EQ — the name will be Prism by arstro — the feature: eq by band (dynamic add band), eq mid or side, expose all param so that i can link a band amplitude [to] a side chain using formula of solaris"*; then *"add feature for kind of processing, iir or fir … also show the output audio spectrum in the background so user can see what happening"*)

- **REQ-prism-1** **Bands.** Up to 24, each on or off, each one of six shapes — bell, low shelf, high shelf, low cut,
  high cut, notch — with a frequency (20 Hz … 20 kHz), a Q (0.1 … 18) and, for a bell and the shelves, a gain (±24 dB).
  A band is the RBJ biquad its shape is (P2). With no band on nothing is done to the sound. A band switched while it
  plays fades over τ = 10 ms (P5); a setting made before anything is heard is where the render starts.
- **REQ-prism-2** **Mid or side.** Each band hears the whole signal, its mid ((L + R)/2) or its side ((L − R)/2) (P1); a
  mid band leaves the side untouched and the reverse. One channel is all mid.
- **REQ-prism-3** **IIR.** The bands in series as biquads: exactly the curve (P3), no latency (P4).
- **REQ-prism-4** **FIR.** The same curve as a linear-phase kernel (P6)–(P8): symmetric about its centre, a latency of
  N/2 + B samples (2560 at 48 kHz) that the device reports (P10); within 0.05 dB of the curve from 200 Hz up and 0.5 dB
  below at N = 4096. A change of the curve cross-fades over one block (P9).
- **REQ-prism-5** **The curve is published.** `Prism::bandDb` and `responseDb` give a band's and a path's curve from the
  settings alone, so a face draws what is played (P2), (P3).
- **REQ-prism-6** **The output's spectrum.** `Device::spectrumTap()`: a handle (`SpectrumTap`) that gives the level of what
  comes out at `points` frequencies from 20 Hz to 20 kHz, 0 dB a full-scale sine — read from a thread that does not
  render, and valid for as long as the host holds it, whatever becomes of the device (P12). nullptr for every device
  that shows none.
- **REQ-prism-7** **A device.** Registry type `prism` (an Effect): `mode`, `gain`, and for N = 1 … 24 `bandN.on`,
  `.shape`, `.freq`, `.gain`, `.q`, `.hears` — every setting of every band a parameter, so a host can automate or bind
  any of them. "Add a band" is the first band that is off. The same samples however a host cuts time; no allocation
  while playing (the first choice of FIR allocates). Amends REQ-device-14.
- **REQ-prism-8** **A VST3 plugin** (source: user request, 2026-12-04: *"make those instrument a source that can be build to
  vst3 and import to solaris as default"*). `ArstroPrism.vst3` ("Prism by arstro", `Fx|EQ`), ids FROZEN in
  `../vst3/plugin.cmake` — processor 0157EBC4-7CE444AB-A4FF4779-CFCA26E5, controller 6CF8C0AA-177E4B39-AEC49DEA-21447C26;
  a stereo input bus worked on in place; equal to the device sample for sample, FIR, a band moved and one switched off
  the block's grid (`vst3_equivalence`); passes the SDK's validator. Its editor is Prism's face (`PluginPrismAccess`): no
  formulas, no parameter menu, no spectrum in a plugin (the editor holds no handle on the processor's device).
