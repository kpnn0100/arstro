# Pulsar — requirements

Moved 2026-12-04 from the DSP library's `docs/requirements.md` with the instrument (each arstro instrument is one folder:
Solaris R-UI-30). The ids are unchanged. Its math: [`../dsp/README.md`](../dsp/README.md). Solaris's side of it: the
R- lines named here, in `apps/solaris/REQUIREMENTS.md`.

## Analog synth (source: user request 2026-11-27 — *"the synth you use is scrap … create me a synth that replicate an analog synth … learn from serum, massive … physical base (math base) and follow music industrial standard"*)

- `REQ-analog-1` — **Oscillators free of audible aliasing.** `AnalogSynth`: two oscillators (saw, pulse with width,
  triangle, sine), a sub oscillator and white noise. Saw and pulse are corrected at every step by a two-point
  polynomial band-limited step, the triangle at every corner by its integral, and the whole voice runs at TWICE the
  sample rate and is brought down by a 63-tap half-band filter, its 15-sample delay reported. Measured: a 3 kHz saw's
  strongest alias is at least 70 dB under its fundamental. `instrument/README.md` (A1)–(A5).
- `REQ-analog-2` — **A supersaw as the JP-8000 made it** (Szabo 2010): up to seven unison voices an oscillator, free-
  running from random phases; their detune by Szabo's measured offsets and eleventh-order detune curve; the centre and
  side levels by his mix law, normalised to one voice's power; the sum high-passed at the note's fundamental; the
  sides spread left and right. (A6)–(A9).
- `REQ-analog-3` — **A four-pole ladder low-pass with zero-delay feedback** (Zavalishin's topology-preserving
  transform): four one-pole stages, the feedback resolved within the sample, a tanh at the input for the drive and to
  bound self-oscillation; 24 and 12 dB low-pass, 12 dB band-pass and high-pass from the stages; resonance to self-
  oscillation AT the cutoff; cutoff moved in octaves by its envelope, the key, the velocity and the LFO. (A10)–(A14).
- `REQ-analog-4` — **Envelopes that move as a capacitor charges**: amp and filter ADSRs whose attack aims past its
  peak and whose decay and release fall exponentially (the time named is the time to −60 dB); a pitch envelope
  (semitones, decaying to the note). (A15)–(A17).
- `REQ-analog-5` — **Modulation and voice**: an LFO (sine, triangle, saw, square, random; in Hz or locked to the
  song's beat; fading in; to pitch, cutoff, level and pulse width); the mod wheel's vibrato and the pitch wheel as the
  other instruments have them; poly, mono and legato with glide; a drift that lets each voice wander a few cents.
  Sixteen voices; the same notes from `reset` render the same samples however a host chops time; nothing is allocated
  after construction. (A18)–(A22).
- `REQ-analog-6` — **The registry's "analog"**: every parameter above with its unit and range, grouped (Oscillator 1,
  Oscillator 2, Sub & Noise, Filter, Filter Envelope, Amp Envelope, Pitch Envelope, LFO, Voice, Vibrato), its latency,
  and the song's beat handed to its LFO.

### Pulsar — the analog voice through its own rack (source: user request, 2026-12-02: *"make pulsa like an analog synth … a professional vst3 synth that can use for most of the case, focus on future bass, dubstep, melodic dubstep, festival trap"*)

- `REQ-analog-7` — **Silence costs nothing** (2026-12-04, from Solaris R-PERF-4: an idle Pulsar on a song's track took a
  core's tenth): with no voice active and the decimator's history all zeros, `render` does not run the 63-tap filter —
  its output is exactly zero — and only steps the volume's ease, so every render is the same samples however chopped
  (`instrument/README.md` (A23); test `Analog_silence_is_skipped_and_changes_nothing`).
- `REQ-pulsar-1` — **The registry's "pulsar" is a composition.** An instrument made only of devices the registry
  already has: the `analog` synth as its voice, then a rack of eight slots in signal order — Distortion (`drive`),
  Vowel (`vowel`), Multiband (`multiband`), Pump (`shaper`), Chorus (`chorus`), Delay (`delay`), Reverb (`reverb`),
  Tone (`eq`) — each created by `DeviceRegistry::create` and driven through the `Device` face. No oscillator, filter,
  envelope or effect is written for it (rule 1). Its parameters are the analog synth's, by its names and in its
  order, then for each slot `<slot>.on` (off / on, default off) and the controls a synth's panel should carry, each
  the child's own `ParamSpec` (range, unit, taper) under Pulsar's name, with a default chosen for a synth where the
  child's is an insert's. One Pulsar control may write several of a child's (the Multiband's Threshold and Ratio move
  all three bands). Listed with the instruments, after `analog`. Every group is titled.
- `REQ-pulsar-2` — **With every slot off it IS the analog synth, to the bit**; a slot on changes the sound; a slot
  switched off forgets its tail, so on again it starts clean. Its latency is the voice's (no slot holds a latent
  effect — which is why the distortion is `drive`, not the oversampled `saturator`).
- `REQ-pulsar-3` — **Deterministic and allocation-free**: the same notes give the same samples however a host cuts
  time, the whole rack on; `process` allocates nothing. The song's beat (`setTransport`) reaches the voice's LFO and
  the Pump at every piece it renders.
- `REQ-pulsar-4` — **A VST3 instrument**, `ArstroPulsar.vst3` ("Arstro Pulsar", Instrument + Synth), by the wrapper
  every registry instrument uses (REQ-vst-2…5): frozen class ids, parameters by index, state as text, the SDK's
  validator, and equality with the device sample for sample with the whole rack on.
- `REQ-pulsar-5` — **Thirteen slots, and it only grows at its end** (source: user request, 2026-12-02: *"add feature so
  that it can use for most case … refer xfer serum"*). Five more slots — Crusher (`bitcrusher`), FX Filter (`filter`),
  Phaser, Flanger, Width (`imager`) — placed in the SIGNAL where they belong (distortion, crusher, vowel, FX filter,
  multiband, pump, phaser, flanger, chorus, delay, reverb, tone, width) while their PARAMETERS come after the first
  release's ninety-one: a plugin's parameter id is its index (REQ-vst-3), so nothing that shipped moves.
- `REQ-pulsar-6` — **A wavetable layer**: the registry's `wavetable` as a second source under the same keys — its first
  oscillator (table, position, the envelope's pull on the position, tuning, unison, level) and its filter — following
  the voice's envelopes, mode, glide, bend, vibrato, volume and velocity (one value written to both), delayed by the
  voice's latency so the two start together, mixed before the rack. Off by default: REQ-pulsar-2 holds.
- `REQ-pulsar-7` — **A modulation matrix**: eight slots of source → destination × amount (−1 … 1). Sources: LFO 2,
  LFO 3, Macro 1 … 4, the mod wheel. A destination is ANY continuous parameter of Pulsar by its own name — except the
  voice's `volume` and the Tone's two shelves, which ramp a write over the call that follows it and so would make a
  render depend on how a host cuts time (measured: 18 864, 18 944 and 7 656 of 19 200 samples). A destination's value
  is its own (the base) moved in its own taper: `normalized(base) + Σ amount·source`, clamped, mapped back. The base
  stays what a host stores and a panel shows. Applied on a grid of 64 samples counted from `reset`, and at a note
  struck on a grid point, so the same notes give the same samples however time is cut; with no slot active nothing is
  written and REQ-pulsar-2 holds.
- `REQ-pulsar-8` — **Two global LFOs and four macros**: `lfo2`, `lfo3` — sine, triangle, saw down (the peak first), saw
  up, square, random (one value a cycle, the same on every machine) — in Hz from `reset`, or a note value on the song's
  beat (the voice's list); `macro.1 … 4`, 0 … 1, which a player or a host's automation moves. Neither makes sound: they
  are the matrix's sources.
- `REQ-pulsar-9` — **Envelopes of the keys, a third LFO, and LFOs numbered from one** (source: user request,
  2026-12-02: *"like serum where i can drag and drop lfo and env directly to filter … env1 2 3 should be in a tab … lfo
  too"*). Three more matrix sources `env 1 … 3` (`env1…3.attack|decay|sustain|release`): one envelope each for the
  whole instrument, 0 … 1, linear stages stepped on the matrix's grid — every key struck starts it again from where it
  is, the last key let go releases it. And `lfo3` (shape, rate, sync), source `lfo 3`. Parameters and source choices
  are APPENDED (a host's indices hold). **AMENDS REQ-pulsar-8, the day it was written:** the matrix's LFOs are named
  `lfo1`, `lfo2`, `lfo3` and their sources `lfo 1 … 3` (they were `lfo2`, `lfo3` / `lfo 2`, `lfo 3`, numbered after the
  voice's own `lfo`, which a panel now titles "Voice LFO"); same indices, new names — a state text written in those
  hours with `lfo2.*` now addresses the second LFO. The thirty presets were rewritten.
- `REQ-pulsar-10` — **An LFO plays a curve drawn by hand** (source: user request, 2026-12-02: *"LFO should be able to
  custom draw curve like curve in cosmo"*). A seventh shape, `custom`, for each of the matrix's three LFOs, and its
  curve: `<lfo>.points` (2 … 8) and `<lfo>.p1x`, `.p1y` … `.p8x`, `.p8y` (x 0 … 1 across one cycle, y −1 … 1). The
  curve is `functional/MonotoneCurve.h` — piecewise cubic Hermite with Fritsch–Carlson tangents: through every point,
  flat at a turning point, never outside two neighbours' values, a step where two points share an x; before the first
  point its value, after the last the last's; an x behind its neighbour is held at it. Header-only, so a panel draws
  the function the engine plays. Parameters appended; the shape's choice appended to its list.
- `REQ-pulsar-11` — **The layer plays a sound given to it** (source: user request, 2026-12-07: Serum's patches remade
  by Pulsar, *"yeah, add that feature"* — their wavetables loaded). Pulsar takes a sample as the wavetable device does
  (REQ-wavetable-3): `--sample <file>` / `<dv>.sample`, and `wt.table` = `sample` plays it — cut into cycles of 2048
  points, a Serum table's frame (at most 256 frames; shorter than one cycle: stretched to one), `wt.position` across
  them. Pulsar keeps no copy: the file is the song's (`sample=`), given again at every build. Without a sound the
  `sample` table is the basic one. The plugin build has no file to give, so there it is the basic table.

## The oscillators are wavetables — BUILT 2026-12-08 (the user picked face option B: one picker)

Source: user request, 2026-12-08: *"remove wavetable, each osc is now a wavetable — osc selected will now like serum,
there will be basic shape and advanced shape with wavetable so that pos will contribute as a param — user can drag
and drop a sample to the wave table and it decode the sample into 3d map of wave (auto detect the note of the sample
and load it in like a 3d map wave (show on UI)), must be save as a wavetable not path so that i can be move to
another computer"*. Options for the face: `docs/wavetable-options.html`.

- `REQ-pulsar-12` — **Each oscillator plays a shape or a table.** `osc1.wave` / `osc2.wave` keep their four analog
  shapes (saw, pulse, triangle, sine — the band-limited steps of (A2)–(A3), unchanged to the sample) and gain the
  tables after them, appended: `basic`, `pwm`, `harmonics`, `formant`, `sync`, `fold` (the library's built-ins, W5) and
  `user` (REQ-pulsar-14). A table is read by the library's `Wavetable` (W2)–(W4) inside the same voice: the same
  unison (≤ 7, the JP detune law), high-pass at the note, 2× rate, ladder, envelopes, drift — one voice, two sources.
  New per oscillator, appended: `oscN.position` (0 … 1, where in the table; nothing for a shape) and `oscN.posenv`
  (−1 … 1, how far the filter envelope pulls it). `oscN.position` is a matrix destination like any other.
- `REQ-pulsar-13` — **The wavetable layer is withdrawn** (**AMENDS REQ-pulsar-6 and REQ-pulsar-11**: neither is in
  force once this is built). The fourteen `wt.*` parameters are RETIRED, not recycled: their places in the parameter
  order stay (a plugin's parameter id is its index, REQ-vst-3) but they are no longer offered, drawn, documented or
  stored. What the withdrawal must not break: a song or preset written before it still opens — its `wt.*` lines are
  moved onto an oscillator that is silent in that patch (oscillator 2 first: table, position, posenv, tuning, level,
  unison), the layer's own filter (`wt.cutoff`, `wt.res`, `wt.env`) is dropped and the open SAYS so, naming
  the device; where both oscillators sound, the layer replaces oscillator 2 and the open says that too.
  **As built:** the ids are frozen in `vst3/ParamIds.inc` (`DeviceType::paramIds`; 112 … 125 retired, the four new
  parameters 226 … 229); the rewrite is `DeviceType::migrate` (`migratePulsar`), run by Solaris at every open and
  preset load and by the standalone's preset reader. Where the main filter is already set as the layer's was (one
  filter translated into both — the Sugary Side patches) nothing is said; where the layer was the ONLY source and the
  main filter open, the layer's filter becomes the main filter; a matrix route to `wt.position/posenv/fine/level/
  detune` follows the oscillator, any other becomes `none`. A file the layer played (`sample=`, REQ-pulsar-11) becomes
  that oscillator's table, in the song. The 29 factory presets were converted BY THE SAME RULE (a port of it), not
  by ear: 13 of them used both oscillators and lost their second to the layer — unjudged, like the rest.
- `REQ-pulsar-14` — **A sound given to an oscillator becomes its table.** One command (and one drop on the
  oscillator's screen): `device table <dv> <osc1|osc2> --src <file>` decodes the file, finds its note, cuts it into
  single cycles and makes them the oscillator's `user` table, selecting it. A file that already IS a table (its length
  a whole number of 2048-point frames, at most 256 — Serum's) is taken as it is. Otherwise the note is found
  (the strongest period between 20 Hz and 2 kHz by normalised autocorrelation, refined between samples), the sound is
  cut at that period into cycles, each resampled to 2048 points, and at most 256 of them kept, evenly spread across
  the sound; a sound with no clear note is refused, saying so. The command prints the note it found and the number of
  frames. `--clear` takes the table away (the oscillator falls back to `basic`).
- `REQ-pulsar-15` — **The table is the song's, not a path.** The cycles are stored IN the song (`.slp`, per device,
  per oscillator: 16-bit points, base64), in a preset saved from it, and in the plugin's state — so a song opened on
  another computer plays the same with no file beside it. The file the table came from is remembered only as a name
  to show. `<dv>.sample` on a Pulsar is withdrawn with the layer (REQ-pulsar-11).
- `REQ-pulsar-16` — **The oscillator's screen shows what it plays.** A shape: its one cycle, as now. A table: its
  frames drawn one behind another (a 3D map), the frame at `position` lit and moving as the position moves (by hand,
  by the envelope, by the matrix); the table's name and, for a table made from a sound, the note found. The Wavetable
  module leaves the Main page and the two oscillators take its width. The model publishes each table's mesh (thinned),
  name, frames and note, so a second front end draws the same.

Tests: `tests/pulsarTests.cpp` `Pulsar_oscillator_reads_a_table_and_its_position_moves_the_sound`,
`Pulsar_oscillator_plays_the_table_it_was_given`, `Pulsar_layer_is_withdrawn_its_ids_retired_and_old_patches_rewritten`;
the library's `Wavetable_cycles_of_a_recorded_note`; Solaris `test_a_sound_becomes_a_devices_wavetable_kept_in_the_song`
(service) and `test_a_sound_dropped_on_an_oscillator_becomes_its_table` (UI).

Open: the plugin's editor has no way to be GIVEN a sound yet (its state carries a table and plays it; the face there
draws the basic table for `user`); the standalone app plays the basic table for `user` (it skips a preset's
`table.*`); the wave list is one column with a rule between shapes and tables, not two columns; Width is not dimmed
for a wave that has none, nor Pos for a shape; a table is not exportable as a `.wav`; whether the layer's own filter
is missed (a third source with its own filter is not offered any more).

## The lab face, and what it needed of the device — BUILT 2026-12-08 (the user accepted docs/lab-design.html: "i accept, implement it")

Source: user request, 2026-12-08: *"matrix is hard to use, add macro, make every param now can right click and apply
env, lfo or macro, user can add macro, upto 20 macro, show it like a list — env, lfo, macro ring will have different
color or custom a equation like env1+lfo1+macro1 … should have preview range for equation with different color —
filter type should in a list too, cutoff should be a slider following the UI of the frequency … remove env key and
vel — add a drag and drop for vel and pitch … — should have tutorial page (? sign on top right) — make fx a panel
like serum so that we can add and remove or reorder … each filter have their own visuallize — redesign make it clean
minimalism lab like plugin … major, minor section"*; then, of the page: one page only, the sub's wave and octave, the
ENV / LFO tabs dragged as sources, level last and orange, the LFO a drawn curve with a sync SLIDER, short lower-case
names.

- `REQ-pulsar-17` — **The sub plays any of the four shapes**: `sub.wave` = sine · square · saw · triangle (the last
  two appended; the first two where they were).
- `REQ-pulsar-18` — **More to move things with, and a rack in any order** (all appended; ids in `vst3/ParamIds.inc`):
  macros 5 … 20 (`macro.5` …) and `macro.count` (4 … 20: how many a face shows); the matrix's sources gain `macro 5` …
  `macro 20`, `vel` and `pitch` — the LAST note's velocity (0 … 1) and pitch (middle C 0, five octaves either way
  ±1); routes 9 … 32 (`mod9.source`, `.dest`, `.amount` …); each slot's `place` (1 … 13: the signal runs through the
  slots that are on in the order of their places, a tie in the order they shipped in) and `rack` (off · on: a face
  lists a slot that is in the rack or on; the sound is the switch's alone). **Not per voice:** `vel` and `pitch` are
  one value for the instrument, the last note's — a chord's notes share it.
- `REQ-pulsar-19` — **The lab face** (Solaris R-UI-36; `face/PulsarLab`): one page, 1180 × 640 — 01 SOURCES · 02
  FILTER · 03 AMP · 04 MODULATION over 05 EFFECTS and 06 CONTROL. A route is three parameters of the device's own
  matrix, written three ways: a source dropped on a control, the control's right-click, the equation typed.
  **What the accepted page showed and this does not, said so:** an effect cannot be in the rack twice (the rack is
  the thirteen slots: add = in the rack and on, × = out and off); an equation is a SUM of scaled sources (no min,
  max, abs or brackets — it is the matrix, not Solaris's formula grammar; what is not understood is refused, saying
  what); macros have no names of their own (a name is not a parameter); the Paper tone is not built; the filter's
  Env / Key / Vel and the voice's other controls are on the VOICE sheet (the top bar's key), not removed — old
  patches keep sounding as they did; the face is Solaris's — the plugin's editor and the standalone still draw the
  machine face, without the lab's additions.

Tests: `tests/pulsarTests.cpp` `Pulsar_sub_shapes_more_sources_more_routes_and_a_rack_in_any_order`; Solaris
`test_pulsars_face_is_the_lab`, `test_a_sound_dropped_on_an_oscillator_becomes_its_table`.
