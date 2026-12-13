# Grand — requirements

Source: user request, 2026-12-13 — *"now learn, research and make me physical base piano that can replicate true sound of
grand pino, free to use multi sub agent upto 4 subagent opus 5.5 for more accuracy to simulate the real piano sound"*.
Math: [`../dsp/README.md`](../dsp/README.md). Measurements: [`calibration.md`](calibration.md). Solaris's side: R-INST-20.

- **REQ-grand-1** **A piano from its physics.** Every note is computed from a hammer, strings, a bridge and a soundboard
  in SI units; nothing is sampled, and no part of the sound is a recording.
- **REQ-grand-2** **Strings.** Partials at `n·f0·√(1+B·n²)` with a grand's `B` in every register (G1, G4); one, two or
  three strings a key; tuned with a tuner's stretch (G16).
- **REQ-grand-3** **A hammer that is stable everywhere.** The felt's force is solved implicitly against the string (G7):
  finite and passive on all 88 keys at every velocity, with a real hammer's contact time in each register (about 4 ms in
  the bass, 2 ms in the middle, under 1 ms at the top).
- **REQ-grand-4** **Dynamics from the felt.** A harder blow is louder and brighter because of the felt's curve (G6) — no
  filter that follows velocity.
- **REQ-grand-5** **Unisons.** The strings of a key are coupled through the bridge (G8): a fast first decay and a slow
  aftersound, with the slow beat of strings a tuner left a fraction of a cent apart.
- **REQ-grand-6** **A soundboard.** Bending modes with a real board's density, loss and mass (G10); its mobility at the
  bridge sets each partial's decay (G9); two listening points make the stereo picture (G12).
- **REQ-grand-7** **Dampers and the sustain pedal**, half-pedalling included (G13, G14); the top keys undamped.
- **REQ-grand-8** **Sympathetic strings.** Strings whose dampers are up answer the bridge (G15).
- **REQ-grand-9** **Una corda.** The hammer misses one string of two or three and meets the others with softer felt.
- **REQ-grand-10** **A device.** Type `grand` (an Instrument), 21 parameters — `volume`, `tune`, `dynamics`,
  `hammer.hardness/.mass/.felt/.strike/.knock`, `string.unison/.stretch/.stiffness/.sustain/.damping/.bloom`,
  `board.impedance/.ring/.resonance/.width`, `pedal.sustain/.soft/.damper` — every one an address in Solaris (the pedal
  is a parameter: a Device has no controller 64). 32 keys sound at once; a key struck again is the same strings struck
  as they move. The same samples however a host cuts time; nothing allocated while it plays.
- **REQ-grand-11** **A VST3 plugin.** `ArstroGrand.vst3` ("Grand by arstro", `Instrument|Piano`), ids FROZEN in
  `../vst3/plugin.cmake` — processor B5C70CCF-3C4E46ED-9844C050-2103DDF5, controller EB065AE4-1917482A-BBB9CADE-C19DF266;
  passes the SDK's validator. No face of its own yet.
- **REQ-grand-12** **Measured against a real grand.** The laws that cannot be derived (inharmonicity, loss, stretch,
  radiation, felt) are fitted to recordings of a real grand and the fit is re-runnable (`tools/`, `calibration.md`).

Not yet asked for or built: a face of its own (the user's loop: design options on localhost first); longitudinal modes /
phantom partials; presets.
