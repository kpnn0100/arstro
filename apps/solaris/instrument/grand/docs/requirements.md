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
- **REQ-grand-10** **A device.** (**AMENDED (REQ-grand-13), 2026-12-17:** 26 parameters — the microphones' five
  appended; the first 21 keep their places.) Type `grand` (an Instrument), 21 parameters — `volume`, `tune`, `dynamics`,
  `hammer.hardness/.mass/.felt/.strike/.knock`, `string.unison/.stretch/.stiffness/.sustain/.damping/.bloom`,
  `board.impedance/.ring/.resonance/.width`, `pedal.sustain/.soft/.damper` — every one an address in Solaris (the pedal
  is a parameter: a Device has no controller 64). 32 keys sound at once; a key struck again is the same strings struck
  as they move. The same samples however a host cuts time; nothing allocated while it plays.
- **REQ-grand-11** **A VST3 plugin.** `ArstroGrand.vst3` ("Grand by arstro", `Instrument|Piano`), ids FROZEN in
  `../vst3/plugin.cmake` — processor B5C70CCF-3C4E46ED-9844C050-2103DDF5, controller EB065AE4-1917482A-BBB9CADE-C19DF266;
  passes the SDK's validator. (**AMENDED (REQ-grand-15), 2026-12-17:** its editor is the face, REQ-grand-15; it was
  "no face of its own yet".)
- **REQ-grand-12** **Measured against a real grand.** The laws that cannot be derived (inharmonicity, loss, stretch,
  radiation, felt) are fitted to recordings of a real grand and the fit is re-runnable (`tools/`, `calibration.md`).

- **REQ-grand-13** **Microphones that move.** (the user, 2026-12-13: *"also can we add microphone position"*.) The two
  listening points are parameters: `mic.lalong`, `mic.lacross`, `mic.ralong`, `mic.racross` (0 … 1: along from the keys
  to the tail, across from the bass side to the treble; defaults 0.55/0.30 and 0.45/0.70 — where they were fixed) and
  `mic.height` (0 … 0.5 m above the board, default 0). At the defaults the sound is, sample for sample, the sound before
  they could move — the piano's calibration stands. Lifted, a microphone loses the board's near field (G12c): the lows
  thin, what the board radiates stays. Moved while a note rings they glide (32 ms) — no click. The key-by-key voicing
  (G12b) is the piano's, not the microphones': it does not follow them.
- **REQ-grand-14** **It says what rings.** The device's readings, for a face to draw and a script to read
  (`get dv.key`): `key` and `strikes` (the last blow), `contact` (ms) and `force` (N) of that blow, `level` (dB, what
  the microphones hear), and four numbers holding a bit a key — `sounding.low` / `.high` (keys 21…64 / 65…108: struck and
  ringing) and `answering.low` / `.high` (undamped strings answering in sympathy, G15, above 3 % of the strongest's
  energy). Bit 0 is the lowest key of its half.
- **REQ-grand-15** **A face: "Night".** (the user, 2026-12-13: *"it need a better UI, a UI that show visual of a real
  piano with show technical aspect to show that the simulate of physics, adjusting parameter will change the visual
  too"*; of three rounds of design pages, `design-options-3.html`, 2026-12-17: *"i choose Night, implement it"* — after
  *"it too cluttered … only show simple adjustment in the main, the other need to open detail"*.) 940 × 540: the piano
  seen from the keys in the dark — 88 strings of light, bridges, hammers, dampers, two microphones on stands — over six
  dials (Tone = `hammer.hardness`, Dynamics, Sustain = `string.sustain`, Resonance = `board.resonance`, Pedal =
  `pedal.sustain`, Volume); **Details** slides a sheet over the right side with all 26 values as rows. A value is SEEN:
  the hammers move with the strike point and widen with their mass, the dampers rise with the pedal, the microphones
  stand where and as high as they listen (dragged on the picture: both values in one edit), the board's rings last as
  `board.ring`. The strings that burn and the strings that glow in answer are the engine's readings (REQ-grand-14); a
  key clicked is struck (heard in Solaris; in the plugin's editor drawn by the laws, the host plays the notes). The same
  face in Solaris (R-UI-38) and in the plugin.

Not yet asked for or built: longitudinal modes / phantom partials; presets; the face's small-screen (touch) layout.

What the built face does not do that the design page did: the page blurred the strings into a bloom (the renderer has no
blur — each string has a drawn halo instead), and its strings faded along their length by a gradient (here the far end
of the whole case fades). The page drew the microphones at half height; the built default is on the board (0 m), where
the piano was calibrated.
