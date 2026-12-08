# Pulsar — its sound

Moved from the DSP library (`core/DigitalSignalProcessing/src/instrument/README.md`) on 2026-12-04, when each instrument became one
folder (Solaris R-UI-30). It is built from the library's building blocks only; its requirements are
[`../docs/requirements.md`](../docs/requirements.md).

## AnalogSynth — Math (REQ-analog-1…6)

A virtual-analog polysynth: what a voltage-controlled synthesizer does, computed. Sources: Välimäki & Huovilainen's
polynomial band-limited steps; Adam Szabo, *How to Emulate the Super Saw* (KTH, 2010) for the JP-8000's unison;
Vadim Zavalishin, *The Art of VA Filter Design* (Native Instruments, 2.1.0) for the ladder. `fs` is the sample rate;
the voice runs at `2·fs`.

```
OSCILLATORS (REQ-analog-1) — wave(), renderVoice()
(A1)  f = 440·2^((P + 12·octave + semi + (fine + drift)/100 − 69)/12)        ; P the voice's pitch (A19)
      φ[n+1] = φ[n] + Δ,  Δ = f/(2·fs) < 0.24                                 ; a phase in [0,1), at twice the rate
(A2)  saw  = 2φ − 1 − b(φ)                    pulse = ±1 (φ < w) + b(φ) − b(φ + 1 − w) − (2w − 1)
      b(φ) = 2·(C(x) − step(x)),  x = φ/Δ (after the step) or (φ − 1)/Δ (before it), |x| < 2
      C(x) = ∫ β³: the cubic B-spline's running integral —
             (2+x)⁴/24 · ½ + 2x/3 − x³/3 − x⁴/8 · ½ + 2x/3 − x³/3 + x⁴/8 · 1 − (2−x)⁴/24   on [−2,−1], [−1,0], [0,1], [1,2]
      — a step smeared over four samples by a kernel whose spectrum is sinc⁴: what is above 2·fs − 20 kHz is already
      60+ dB down before it can fold. The pulse's mean (2w − 1) is taken away, so its width moves no DC.
(A3)  triangle = (4φ − 1 | 3 − 4φ) + 4Δ·(a(φ) − a(φ + ½)),  a = 2·∫(C − step)   ; the same for a corner (slope ±8)
(A4)  down to fs: a 63-tap half-band low-pass — sinc(n/2)/2 under a Kaiser window, β = 8, normalised to 1 at DC —
      flat to 20 kHz, 80 dB down from 28 kHz (what would fold under 20 kHz).
(A5)  y[m] = Σ h[j]·x₂[2m + 1 − j]: the odd phase, so the delay (31 samples at 2·fs) is a whole 15 samples at fs —
      `kLatency`, reported by the device, compensated by a host.

UNISON — the JP-8000's Super Saw (REQ-analog-2) — buildTable(), control()
(A6)  f_k = f·(1 + o_k·d(detune)),  seven voices: o = −0.11002313, −0.06288439, −0.01952356, 0, +0.01991221,
      +0.06216538, +0.10745242 (Szabo's measurements). Another count n: o = ±0.11·|u|^1.55, u evenly over −1 … +1
      — a FIT of the seven (0.0200, 0.0587, 0.11 against 0.0195, 0.0629, 0.110), ours, not measured.
(A7)  d(x) = 10028.7312891634 x¹¹ − 50818.8652045924 x¹⁰ + 111363.4808729368 x⁹ − 138150.6761080548 x⁸
           + 106649.6679158292 x⁷ − 53046.9642751875 x⁶ + 17019.9518580080 x⁵ − 3425.0836591318 x⁴
           + 404.2703938388 x³ − 24.1878824391 x² + 0.6717417634 x + 0.0030115596      ; Szabo's fit of the detune knob:
      gentle for most of its travel, steep at the end.
(A8)  centre = −0.55366·blend + 0.99785;  each side = −0.73764·blend² + 1.2841·blend + 0.044372   ; Szabo's mix law
      (a count other than seven: each side × √(6/sides), the same side power); then ALL × 1/√(Σ gain²): one voice's
      power however many play — ours, so adding voices changes the sound and not the level.
(A9)  the sum of an oscillator's voices → a one-pole high-pass AT f: y = a·(y₋₁ + x − x₋₁), a = e^(−2π·f/(2·fs)).
      The JP-8000 does this: detuned saws beat far below the note, and the high-pass takes that rumble away.
(A9a) each voice starts at a random phase (seeded: the same from `reset`) — free-running oscillators. Seven saws
      starting together are one loud click and a comb; this is the largest single difference from BasicSynth.
(A9b) the sides alternate left and right, the further out the wider: pan = ±spread·|u|, equal power
      (L, R = √2·cos, sin of (pan + 1)·π/4), the centre in the middle.

THE LADDER (REQ-analog-3) — renderVoice()
(A10) four one-pole low-passes in series, each by the trapezoidal rule (Zavalishin's TPT):
      g = tan(π·fc/(2·fs));  G = g/(1 + g);   v = (x − s)·G;  y = v + s;  s ← y + v
      and the fourth fed back, inverted, to the first: u = x − k·y₄. No unit delay in that loop: with
      y₄ = G⁴·u + S,  S = (G³s₁ + G²s₂ + G·s₃ + s₄)/(1 + g),  the loop is solved before the stages run:
      u = (x − k·S)/(1 + k·G⁴).
(A11) k = 4.4·resonance. Each pole turns the phase 45° at fc, four turn it 180°: the loop sings AT the cutoff, from
      k = 4 (resonance 0.91); the rest of the knob lets it grow into the tanh. Measured: 250.0, 1000.0, 4000.0 Hz.
(A12) fc = cutoff·2^(env·fenv + keytrack·(note − 60)/12 + velocity·vel/127 + lfo·LFO), 20 Hz … min(20 kHz, 0.45·fs);
      g moves in a straight line across each grid cell (16 samples): no zipper.
(A13) the drive and the bound: u = tanh((x·c − k·S)/(1 + k·G⁴)),  c = 0.25·10^(drive/20)·(1 + k/2),
      out = y/(0.25·√(10^(drive/20))). 0.25 (EMPIRICAL) is where a full-level saw meets the tanh at drive 0 — 1 % of
      compression: clean; 1 + k/2 gives back half of what resonance takes from the passband; √ leaves half the
      drive's level in the sound. The tanh is applied to the loop's LINEAR solution — one step of the implicit
      equation, not its root — accurate while the signal is small against 1, a soft clip beyond, always bounded.
(A14) low-pass 24: y₄ · low-pass 12: y₂ · band-pass: 2(y₁ − y₂) · high-pass 12: u − 2y₁ + y₂ · off: the mix, untouched.
      Measured: −12.04 dB at the cutoff (four poles at −3.01), −23.3 dB from the 2nd octave above it to the 3rd.

ENVELOPES (REQ-analog-4) — EnvState::tick(), control()
(A15) attack:  L ← L + (1.3 − L)·c,  c = 1 − e^(−ln(1.3/0.3)/(T·rate)) — a capacitor charging toward 1.3 and
      stopped at 1, reached at T. 1.3 (EMPIRICAL, the classic analog shape): fast first, easing in.
(A16) decay:   L ← L + (S − L)·c;  release: L ← L − L·c;  c = 1 − e^(−ln 1000/(T·rate)) — T is the time to −60 dB.
      The amp envelope runs every sample at 2·fs; the filter's on the grid. A voice ends under −80 dB.
(A17) pitch envelope: e ← e − e·c from `amount` semitones at the note's start, T its time to 1/1000.

MODULATION AND VOICE (REQ-analog-5) — control(), lfoValue()
(A18) the LFO: a phase in cycles — from the note's start at `rate` Hz, or beat/length when locked (the song's beat:
      beatOffset + sample/samplesPerBeat) — read as a sine, triangle, falling saw, square or a random step a
      cycle; × min(1, age/fade). It moves the pitch (st), the cutoff (oct), the pulse width, and the level:
      × (1 − amp·(½ − ½·LFO)).
(A19) P = glide + bend·bendRange + LFO·pitch + pitchEnv + wheel·vibrato·sin(2π·vibratoRate·n/fs)
(A20) mono / legato: one voice and a stack of held keys; a glide is linear in semitones over its time.
(A21) drift: each oscillator of each voice sits ±0.4·12·drift cents from true (chosen at the note) and wanders
      ±0.6·12·drift more toward a new random place about six times a second (12 cents EMPIRICAL: at 1, the spread of a
      warm analog polysynth). Seeded.
(A22) sixteen voices: the same note again takes its voice; else an idle one; else the longest released; else the
      oldest. Every modulated value is set on a grid of 16 samples counted from `reset`: the same notes at the same
      samples render the same output whatever the block sizes (tested: 128, 1, and irregular).
(A23) silence costs nothing: a block in which no voice is active, after at least `kTaps` zeros have entered the
      decimator's history, is all zeros out of (A4) — Σ h_j · 0 — so the filter is not run; only the volume's ease (A5)
      steps, a sample at a time, so a render chopped any way is still the same samples. An idle Pulsar on a song's
      track costs its effects' tails and nothing more.
(A24) an oscillator may read a TABLE (REQ-pulsar-12): wave ≥ `TableBasic` replaces (A2)–(A3)'s shape by the library's
      Wavetable::read(phase, position, dt) (W2)–(W4) — per unison voice, dt that voice's own step at the 2× rate, so
      nothing is read above Nyquist; everything after it is unchanged ((A6)–(A9) the unison and its high-pass, the
      ladder, the envelopes). The position is p = clamp(position + posEnv · e_f, 0, 1), e_f the filter envelope's
      value at the grid point (A12), reached by a straight line across the cell (as g is, A10) — a moved position
      never steps; a note starts AT its position. `TableUser` reads the oscillator's own table (`setTable`: cycles of
      2048 points, band-limited once by (W1)), the basic table until one is given. A shape ignores both parameters,
      to the bit.
```

| parameter (registry `analog`) | symbol | range | default |
|---|---|---|---|
| `osc1.*`, `osc2.*`: `wave` · `octave` · `semi` · `fine` · `level` · `width` | (A1)–(A3), w | saw / pulse / triangle / sine · ±3 · ±12 st · ±100 ct · 0…1 · 0.05…0.95 | saw · 0 · 0 · 0 · 0.8 (osc 2: 0) · 0.5 |
| `…unison` · `detune` · `blend` · `spread` | (A6)–(A9b) | 1…7 · 0…1 · 0…1 · 0…1 | 1 · 0.3 · 0.5 · 0.7 |
| `sub.level` · `sub.octave` · `sub.wave` · `sub.noise` | under osc 1; white noise | 0…1 · −1 / −2 · sine / square · 0…1 | 0 · −1 · sine · 0 |
| `filter.mode` · `cutoff` · `res` · `drive` | (A14), (A12), (A11), (A13) | 5 modes · 20…20000 Hz · 0…1 · 0…24 dB | low-pass 24 · 20000 · 0 · 0 |
| `filter.env` · `keytrack` · `velocity` | (A12) | ±8 oct · 0…1 · 0…4 oct | 0 · 0 · 0 |
| `fenv.*`, `amp.*`: `attack` · `decay` · `sustain` · `release` | (A15)–(A16) | 0…10000 ms · 0…1 | 3, 400, 0.5, 300 · 3, 300, 0.8, 250 |
| `penv.amount` · `penv.decay` | (A17) | ±24 st · 1…5000 ms | 0 · 80 |
| `lfo.shape` · `rate` · `sync` · `fade` · `pitch` · `cutoff` · `amp` · `width` | (A18) | 5 shapes · 0.01…30 Hz · free or 16 lengths · 0…5000 ms · ±24 st · ±4 oct · 0…1 · 0…0.45 | sine · 5 · free · 0 · 0 · 0 · 0 · 0 |
| `voice.mode` · `glide` · `bend` · `drift` · `phase` | (A20), (A19), (A21), (A9a) | poly / mono / legato · 0…2000 ms · 0…24 st · 0…1 · free / reset | poly · 0 · 2 · 0.15 · free |
| `vibrato.depth` · `vibrato.rate` · `volume` · `velocity` | (A19); G = 10^(dB/20)·(1 − v + v·vel/127) | 0…2 st · 0.1…20 Hz · −60…+6 dB · 0…1 | 0.5 · 5.5 · −12 · 0.6 |

**Measured** (`../tests/analogTests.cpp`, `../tests/integration.py`): a 2.96 kHz saw's and pulse's strongest alias
under 18 kHz is 85.9 dB under the fundamental, a triangle's 114.5 dB (the two-point step it began with: 57 dB); seven
unison voices stand 43–47 dB over the gap between two and are within 2.2 dB of one voice's level (the high-pass's bite);
the output is the oscillator exactly 15 samples late; nothing is allocated while playing.

**Known limits.** The cubic step's kernel droops the top octave a little (−0.2 dB at 6 kHz, −2.5 dB at 20 kHz for a
step's own spectrum). The tanh (A13) is one step of the nonlinear equation; at high drive AND high resonance its
harmonics above 2·fs − 20 kHz fold (2× is the oversampling it has). Sixteen voices of two seven-voice oscillators are
448 oscillator steps a sample.

## Pulsar — Math (REQ-pulsar-1…8)

Pulsar has no class of its own in this directory and no sound of its own: it is the registry type `pulsar`
(`../device/PulsarDevice.cpp`, `PulsarDevice`), a composition of devices documented where they live.

### Signal flow

```
notes ─┬▶ analog (AnalogSynth, (A1)–(A23)) ──────────────┐
       └▶ [wavetable layer] ─▶ delay of 15 samples (P5) ──┴▶ + ─▶ [Distortion] ─▶ [Crusher] ─▶ [Vowel] ─▶ [FX Filter]
   ─▶ [Multiband] ─▶ [Pump] ─▶ [Phaser] ─▶ [Flanger] ─▶ [Chorus] ─▶ [Delay] ─▶ [Reverb] ─▶ [Tone] ─▶ [Width] ─▶ + out

LFO 1…3, Env 1…3, Macro 1…4, mod wheel ─▶ matrix (8 slots) ─▶ any continuous parameter above (P7)
```

A part in brackets is skipped while its `on` is off. The order is the one a patch is built in: grit and bits first,
so everything after shapes the distorted sound; the vowel and the filter over that; dynamics before the beat's pump,
so the compressor does not undo the ducking; the moving effects and the echoes before the room; tone and width last.

### Formulas

- **(P1) the block.** A piece is at most 256 frames and never crosses the matrix's grid (P7). For each: `bus = 0`; the
  voice ADDS into `bus`; the layer, when on, adds into it (P5); each slot that is on transforms `bus` in place, in the
  signal's order; `out += bus`. With everything off `out += voice` — REQ-pulsar-2's equality to the bit.
- **(P2) a control.** A Pulsar parameter `<slot>.<x>` is a list of the child's parameters; a write stores the clamped
  value and writes it to each. Its range, unit and taper are the FIRST target's `ParamSpec`. `comp.threshold` and
  `comp.ratio` write all three bands; `comp.gain` the multiband's `output`; `tone.low` / `tone.high` the EQ's shelves.
- **(P3) the beat.** The transport a host sets is handed to the voice and to every slot before each piece, with `sample`
  advanced by the frames already rendered in the block (REQ-device-12).
- **(P4) latency** = the voice's (`AnalogSynth::kLatency`, 15 samples). No slot adds any.
- **(P5) the layer.** `y[n] = wavetable[n − 15]`: a 15-sample line per channel, so the layer is as late as the voice's
  half-band makes the voice. Fifteen of the voice's parameters are written to the layer too, by name (the envelopes,
  `voice.mode`, `.glide`, `.bend`, the vibrato, `volume`, `velocity`); a test holds their ranges equal in both types.
  The layer's second oscillator and noise are off and its filter does not follow the keys.
- **(P6) parameter order.** The analog synth's 58, the first eight slots' 33, then — appended — five slots, the layer,
  the LFOs, the macros, the matrix: 161. A slot's place in the SIGNAL is its `chain` rank, not its place in the list.
- **(P7) the matrix.** At each grid point `g = 64·k` samples from `reset` (and at a note struck on one), for every
  destination `d` named by an active slot: `n_d = clamp(N_d(base_d) + Σ_k amount_k · s_k, 0, 1)`, `value_d = N_d⁻¹(n_d)`,
  where `N_d` is `normalizedFromValue` of d's own spec (so a cutoff moves in octaves, a level linearly) and `s_k` is the
  slot's source: an LFO in −1 … 1, a macro or the wheel in 0 … 1. `value_d` goes to the children only when it changed;
  a destination no slot names any more gets `base_d` back. A host's write to a modulated parameter changes `base_d`
  and is heard from the next grid point.
- **(P8) an LFO.** `cycles = rate · t / fs` (free; `t` samples from `reset`) or `beat / L` (locked; `L` the note
  value in beats, `beat` the song's — the transport's, or 120 bpm from `reset` when a host gives none); `p = frac(cycles)`.
  sine `sin 2πp` · triangle `1 − 4|p − ½|` · saw down `1 − 2p` · saw up `2p − 1` · square `±1` · random: a hash of
  `floor(cycles)` and the LFO's number, mapped to −1 … 1.
- **(P10) an envelope of the keys** (REQ-pulsar-9). One a source, for the whole instrument, stepped once a grid point
  (`Δ = 64/fs` s): attack `e += Δ/A` to 1; then decay `e −= (1 − S)·Δ/D` down to `S`; release `e −= e₀·Δ/R` to 0, `e₀`
  its level when the last key was let go. A stage shorter than a step is done in that step. A key struck sets the
  attack stage from the current level. `lfo 3` is (P8) with its own three parameters. Sources by index: 0 none, 1–2
  LFO 1–2, 3–6 the macros, 7 the mod wheel, 8 LFO 3, 9–11 Env 1–3.
- **(P11) an LFO's own curve** (REQ-pulsar-10). Shape `custom`: `value(p) = clamp(C(p), −1, 1)` with `C` the monotone
  cubic through the LFO's points (`functional/MonotoneCurve.h`, its header gives the tangents and the Hermite basis),
  `p = frac(cycles)` of (P8). Measured: through its points to 1e-12, never past ±1 between them, two points at one x a
  step (1 at 0.49, −1 at 0.51); a drawn step at 2 Hz on a level — 0.00000 rms while up, 0.137 while down.
- **(P9) what the matrix may not move**: `volume`, `tone.low`, `tone.high` — each ramps a write over the next call,
  so a value changing every grid point would be heard differently at different block sizes.

**Measured** (`../tests/pulsarTests.cpp`): rack off, 0 of 96 000 samples differ from `analog`; each of the thirteen
slots on alone moves the sound and, off again, the dry voice is back exactly; the layer alone starts at sample 15; a
macro at 1 with amount −1 on the cutoff is the cutoff at 20 Hz, to the bit; a 2 Hz square on a level: 0.00000 rms in
its first half, 0.137 in its second; the whole instrument on with eight slots moving: 0 of 72 000 samples differ
between three ways of cutting time; each of the 87 destinations walked alone: 0 differ; nothing allocated after
warm-up. Found on the way: the registry's `filter` ran a channel at a time over one parameter clock, so a moving
cutoff changed the render with the block size (1086 samples) — it now runs frame by frame.
