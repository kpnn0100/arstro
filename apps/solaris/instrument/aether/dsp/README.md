# Aether — the vocal chain's sound

Built from the DSP library's blocks and, where they already exist, the engines of Prism, Venturi and Entangle (linked,
never copied). One module at a time (skill `arstro.solaris.aether.continue`); this file gains a section a module.

## Math

### (AE-0) The chain and its two modes

- **(AE-0a)** `x → Gate → Tune → De-ess → EQ → Compress → Warmth → v`; `bus = v + Chorus(v)·sendC + Harmony(v)·sendH`;
  `out = Output(bus + Delay(sendD·bus) + Reverb(sendR·bus))`: these two hear the harmonies and the chorus, not each other. A module that is off passes its input unchanged; a module
  not built yet is absent. **Built so far: Gate, Tune, De-ess, EQ, Compress, Warmth, Chorus, Harmony, Delay, Reverb.** The pad (AE-0b) stands after Warmth: the
  sends hear the voice as it leaves, already late by the budget, and add nothing to that.
- **(AE-0b)** Modes. `latency` depends on the mode ONLY, never on which modules are on (a host plans its compensation
  once). Realtime: `latency = B_r = 10 ms · fs` — what Tune's grains need (AE-2f), spent whether Tune is on or not
  (**AMENDED 2026-12-21 with Tune: it was 0 with the gate alone**). Full: `latency = B = 120 ms · fs`, fixed
  (**AMENDED 2026-12-22 with the EQ: it was 48 ms**; a linear phase needs 58 of it, AE-4d). In both the
  pad is the budget less what the modules use. Each module may delay the sound by its own look-ahead `dᵢ`, `Σ dᵢ ≤ B`, and a
  pad delays what is left: `pad = B − Σ dᵢ`. So only the mode changes the latency a host compensates.

### (AE-1) Gate — `dsp/Gate`

- **(AE-1a) Detector.** `e[n] = max(|L|, |R|)` followed up at once and down with a 10 ms pole:
  `env[n] = e[n]` if `e[n] > env[n−1]`, else `e[n] + (env[n−1] − e[n])·a_f`, `a_f = exp(−1 / (0.010·fs))`.
- **(AE-1b) Open or closed.** With `T` the threshold (linear) and `T_c = T·10^(−3/20)`: `env ≥ T` opens it and arms the
  hold; `T_c ≤ env < T` keeps what it was (and keeps the hold armed while open); `env < T_c` counts the hold down,
  `hold·fs` samples, then closes. The 3 dB between `T` and `T_c` stops a fading note from chattering.
- **(AE-1c) Gain, in dB.** Target `G* = 0` when open, `range · amount` when closed (`range ≤ 0`, `amount` 0…1). A one-pole
  glide `G[n] = G* + (G[n−1] − G*)·a`, `a = exp(−1 / (τ·fs))`, `τ = attack` while `G* > G` and `release` otherwise — so
  63 % of the way after `τ`. The sound is multiplied by `10^(G/20)`, both channels alike.
- **(AE-1d) Look-ahead (Full only).** The sound is delayed `d = lookahead·fs` samples; the detector reads it undelayed,
  so the gate starts to open `d` samples before the phrase reaches its output. Realtime: `d = 0`.
- Off: the sound passes untouched (bit for bit in Realtime; delayed by the budget, unchanged, in Full).

### (AE-2) Tune — `dsp/Tune`

The shifting is the library's `Psola` (its README PS1…PS6), one a channel, steered together; the pitch is the library's
`PitchTracker` (PT1, PT2) on the mono sum. Every `hop` samples (256; 128 with Tracking `fine` in Full) the control below
runs once.

- **(AE-2a) The sung note.** With `P` the period read and `A` the reference: `m = 69 + 12·log2(fs / P / A)` (MIDI, so
  the reference moves every note with it). **Window by the voice:** `low` 2048 samples (60–350 Hz), `middle` 1024
  (100–600 Hz), `high` 512 (190–1200 Hz). `auto`: all three listen; the longest names the note `f`, and the SHORTEST
  that can read it is believed — the short one from 260 Hz up (it keeps it down to 225 Hz), the middle one from 135 Hz
  (down to 118 Hz), else the long one. `fine` (Full): the long window at half the hop.
- **(AE-2a′) Carried forward.** A reading is the pitch at its window's middle, `W/2` ago, while the grain being laid
  is the sound `d` ago (`d` = Tune's delay). Where the window is the longer, the reading is moved along its own slope:
  `lead = max(0, W/2 + hop/2 − d)/fs`, `slope ← slope + (Δm/Δt − slope)/2` (0 after a jump of half a semitone or more —
  a new note, not a slope), `m ← m + clamp(slope·lead, ±0.5)`.
- **(AE-2b) The aim.** Scale mask `M` (bit `i` = `i` semitones above the key; the key's own always in; `custom` = the
  eleven switches): `aim = argmin_k |k − m|` over the notes `k` with `M[(k − key) mod 12]`. It **stays**: the held aim is
  kept while `|m − held| < |m − aim| + 0.15` semitones — a note sung on a boundary does not flutter between two.
- **(AE-2c) The note under the vibrato.** `slow ← slow + (m − slow)(1 − e^(−2π·2 Hz·Δt))`; `fast = m − slow`. A new
  note (the aim changed, or voice after silence) starts `slow = m`.
- **(AE-2d) The glide.** `want = aim − slow`; `glide ← want + (glide − want)·e^(−Δt/τ)`,
  `τ = speed + humanize·1.5 ms·min(1, age/0.3 s)` — a long note is pulled more gently, a short one at `speed`.
- **(AE-2e) The shift**, semitones: `s = amount·(glide − (1 − vibrato/100)·fast) + transpose + fine/100`; pitch ratio
  `2^(s/12)`. Formant ratio (Psola PS5): `2^(formantshift/12)` with Keep formant, else the pitch ratio times it (the
  formants move with the pitch, as a tape would).
- **(AE-2f) Its delay and when it does nothing.** Tune delays the voice `d` = 10 ms in Realtime, 30 ms in Full (a
  grain needs its future half). Unvoiced (no period: an "s", a breath, silence) the shifters pass the delayed sound
  unchanged. Off, or with amount, transpose, fine and formant shift all 0, the output is the input `d` late, bit for
  bit (a plain delay line beside the shifters, which keep listening so that switching on has a past to cut from).
- **Readings:** `tune.pitch` = `m` as read (0 = no pitch), `tune.target` = the aim, `tune.confidence` = the tracker's
  clarity.

### (AE-3) De-ess — `dsp/DeEss`

The bands are the library's `StateVariableFilter` (S2…S5) as a band-pass scaled to 1 at its middle:
`H_Q(f) = 1 / (1 + j·Q·(f/f₀ − f₀/f))`, `f₀ = frequency` (its own warping near the top, S1).

- **(AE-3a) What it hears.** `e = max(|H_1.4·L|, |H_1.4·R|)`, followed by a pole of 1 ms going up and 40 ms coming down:
  `env ← e + (env − e)·a`. `level = 20·log10(env)`. One detector for both channels: the image does not move.
- **(AE-3b) How much.** With `o = level − threshold` and a knee of `k = 3 dB`: `r = 0` for `o ≤ −k/2`,
  `(o + k/2)² / 2k` inside the knee, `o` above it; the reduction is `R = amount · min(r, range)` dB — whatever is over
  the threshold comes back down to it, up to `range`. `g = 10^(−R/20)`.
- **(AE-3c) `split`.** `y = x − (1 − g)·H_c(x)`, `Q_c = 0.707`: at `f₀` the gain is `g`, and away from it
  `|y/x|² = (g² + d²)/(1 + d²)`, `d = Q_c·(f/f₀ − f₀/f)` — what the face draws (`splitGainDb`). While `R = 0` it is `x` itself,
  bit for bit: no crossover, nothing to sum. The cut is twice as wide as what is heard: an "s" is some 4 kHz wide, and
  with `Q_c = 1.4` a noise from 6 to 9 kHz lost well under the 8 dB asked (found by the test). A deep `range` is still reached only
  near `f₀`. **`wide`:** `y = g·x`. **Listen:** `y = H_c(x)`, the band that `split` lowers, unreduced.
- **(AE-3d) Look-ahead (Full only).** The sound waits `d = lookahead·fs`, its own `H_c` is run on the sound that waited, and
  the detector is not delayed. Realtime: `d = 0`, so an "s" is caught within about a millisecond of its start, not before it.
- **Off:** the sound itself, bit for bit. **Readings:** `deess.level` (dBFS of the band), `deess.reduction` (`R`, dB ≥ 0).

### (AE-4) EQ — `dsp/Eq`

The filters are Prism's (`instrument/prism`, linked; its biquads, their fades P5, its kernel P6…P10).

- **(AE-4a) The bands.** Low cut at `f_c`: Butterworth of 2, 4 or 8 poles (12, 24, 48 dB an octave) as 1, 2 or 4 high-pass
  sections, `Q = 1/(2·cos θ_k)`: {0.707}, {0.541, 1.307}, {0.510, 0.601, 0.900, 2.563} — so it is −3 dB at `f_c` whatever the
  slope. Body: a bell, Q 0.9. Presence: a bell, Q 0.8. Air: a high shelf, Q 0.707 — HALF its gain at its frequency, all of it
  above. The three gains are `amount · gain`; at `amount = 0` every band is out, the low cut too.
- **(AE-4b) The curve.** `C(f) = Σ` the sections' (B9) in dB (`responseDb`) — what the face draws.
- **(AE-4c)** Off, or with no amount, and once the bands have faded out (10 ms): the sound itself, bit for bit.
- **(AE-4d) Linear phase (Full only).** The same curve through Prism's kernel, late by `N/2 + B` = 2560 samples (53.3 ms at
  48 kHz, 58.0 at 44.1). In Full the module is ALWAYS late by that: the filters' sound `y` waits in a line, the kernel is fed
  beside it, and once it has heard its own length the output is `y + (y_lin − y)·m`, `m` gliding over 10 ms — two aligned
  sounds, so choosing it never jumps in time. The kernel's window blurs the curve by some 23 Hz: a 90 Hz, 24 dB low cut plays
  −2.9 dB at 90 Hz (the curve −2.7) and −22.4 at 45 Hz (−24.0); from 200 Hz up it is within 0.1 dB.

### (AE-5) Compress — `dsp/Compress`

The compressor is Venturi (`instrument/venturi`, linked): its curve V3, its detectors V2, its attack and release V4. It is
run on what is listened to; only the gain it finds, `G` dB ≤ 0, is taken from it.

- **(AE-5a) The curve.** Venturi's V3 at `T = threshold`, `W = knee`, `R = 1 + (ratio − 1)·amount` (`curveDb` — what the
  face draws, before the makeup).
- **(AE-5b) What is heard.** `x = max(|L|, |R|)`, one detector for both channels. clean and opto: `e = max(x, e·e^(−1/(5 ms·fs)))`,
  a peak held a few milliseconds so that the gain does not follow a low note's own waveform (−8 dB in at 4:1 over −20
  plays −16.9 at 1 kHz and −16.5 at 110 Hz; the curve −17). vintage: Venturi's average (RMS, 10 ms, ×√2) of `x`.
- **(AE-5c) opto.** Release × `min(4, 1 + |G|/6 dB)`, looked at every 32 samples (counted, so the block size does not matter):
  200 ms lets go in 264 ms after 3 dB and 522 ms after 15.
- **(AE-5d) vintage's colour.** `y = x_d·10^(G/20)`; `y ← y + c·(tanh(2y)/2 − y)`, `c = 0.25·amount·min(1, |G|/12 dB)`: odd
  harmonics that come with the reduction and are absent without it (third harmonic −54 dB at −4 dB in). Not oversampled.
- **(AE-5e) Out.** `out = x_d + o·mix·(y·M − x_d)`, `M = 10^(amount·makeup/20)`; `o` (on, and an amount), `mix` and `M` glide over
  10 ms. With `o·mix = 0` it is `x_d` itself, bit for bit.
- **(AE-5f) Look-ahead (Full only).** `x_d` is the sound `lookahead` ago, the detector is not delayed. In Full the module is
  late by it on or off, so switching never jumps in time. Realtime: 0.
- **Readings:** `comp.level` (what Venturi hears, dBFS), `comp.reduction` (`−G`, dB ≥ 0).

### (AE-6) Warmth — `dsp/Warmth`

The faster rate is the library's `Oversampler` (`src/resample`, O1…O4).

- **(AE-6a) The curves**, slope 1 at rest. tape and tube: `f(u) = (tanh(u + b) − tanh b)/(1 − tanh² b)`, `b = 0.03` (tape: hardly
  lopsided, odd harmonics first) or `0.6` (tube: one side gives first, even harmonics first — until it is driven so hard that
  both sides are flat). soft clip: `f(u) = v − v³/3`, `v = clamp(u, ±1)`. The voice is driven by `s = 2·amount·10^(drive/20)`:
  `y = M·f(s·x)/s`, so that with no amount it is `x`.
- **(AE-6b) Colour, not loudness.** `M` makes a sine at −18 dBFS (RMS) come out at −18 (what stands still not counted): 64 points
  of one turn, worked out when a setting changes. What is louder than that comes out lower, what is quieter comes up: a hard
  drive evens a voice. `curve(x) = y` — the face draws it scaled to fill its picture.
- **(AE-6c) The rate and the delay.** Realtime: the curve as it is, no delay. Full: at 2, 4 or 8 times the rate; the module is
  late by the longest, 54 samples, whichever is chosen, on or off; the shorter ones wait for the rest BEFORE they are
  shaped, so the dry and the shaped sound always arrive together. A 9 kHz tone driven 12 dB folds back −10 dB in Realtime,
  −22, −45 and −68 at 2, 4, 8 times.
- **(AE-6d) The rest, on the shaped sound.** What it adds less what stands still: `x + HP(y − x)`, 8 Hz. Tone: what is above 3 kHz
  (a bilinear one-pole's rest) times `10^(12·amount·(tone − 50)/50 / 20)`. tape: above 10 kHz, `−3·amount` dB.
- **(AE-6e) Out.** `out = x + o·mix·(wet − x)`. `o` runs 0…1 in 5 ms; another type or rate is changed while `o = 0` and comes in once
  the filters are full. Drive, tone and mix glide over 10 ms. With `o·mix = 0` it is `x` itself, bit for bit.

### (AE-7) Chorus, a send — `dsp/Chorus`

`N` = 2, 4 or 6 copies of the voice's mono sum, high-passed (the library's `StateVariableFilter`, Q 0.707, `low cut`), read from one
of the library's `Delay` lines. (Its `effects/Chorus` is one copy a side at fixed phases with the dry sound in it: not used.)

- **(AE-7a) How late.** Copy `i` rests at `D·(1 + 0.2·c_i)`, `c_i = 2i/(N − 1) − 1` (−1 … 1): no two at the same distance.
- **(AE-7b) The swing.** `d_i(t) = D·(1 + 0.2·c_i) + A·sin(2π(rate·t + i/N))`, `A = depth · min(4 ms, 0.03/(2π·rate), 0.72·D)`. A moving delay bends the
  pitch by `|d′| ≤ 2π·rate·A`; the second term keeps that under 3 % (half a semitone) at any rate, the third keeps the
  copy behind the voice. The phases are spread evenly, so the copies' bends cancel on average.
- **(AE-7c) Where, how loud.** Copy `i` stands at `p = width·c_i`: `L = √(2/N)·cos((p + 1)π/4)`, `R = √(2/N)·sin(…)` — equal power, and
  all the copies together as loud as the voice. `width` 0: the same at both sides.
- **(AE-7d) Between two samples:** a cubic through four (Catmull-Rom); 0.5 dB lost at 10 kHz halfway between two samples, where a straight line loses 2.
- **(AE-7e) Out.** `out = v + o·send·(L, R)`, `o` 0…1 in 10 ms. Another `N` is changed while `o = 0`. Send, width and low cut glide over
  10 ms, delay and swing over 150 (a delay that moves is heard as pitch). `o·send = 0`: `v` itself, bit for bit.

### (AE-8) Harmony, a send — `dsp/Harmony`, its ear `dsp/Ear`

Up to eight voices, each the library's `Psola` over the voice's mono sum, all told the note by one ear (`Ear`: the choice among
three `PitchTracker` windows and the reading carried forward, AE-2a, a' — Tune has one too).

- **(AE-8a) When.** The shifters need `D` = 10 ms of future (Realtime), 20 ms (Full). In Realtime there is none: the voices are 10 ms
  behind the singer. In Full Harmony hears the voice BEFORE the pad, delayed by `max(0, pad − D)`: `D` comes out of what the voice
  waits anyway, and they sing exactly together while `pad ≥ D` (with everything at its longest the pad is 5.7 ms: 14 ms behind).
  A reading is true for the moment `¾W − P/2 + hop/2` ago (YIN sets the window's oldest half against itself a period on);
  a grain is cut a period before it is due. In Full the ear is held back until the two meet; in Realtime the pitch is carried
  forward along its slope. (Tune takes `W/2` for that age: accepted by the user as it is, left alone.)
- **(AE-8b) An interval** is `n` steps of Tune's key and scale: from the note, semitone by semitone, counting those in the scale. Two
  octaves is the shifter's reach: a sparser scale's further steps are folded back by octaves.
- **(AE-8c) What is sung.** The note aimed at `N` is the scale's nearest to the sung `m`, kept as Tune keeps it (AE-2b), Tune on or
  off. Voice `i` glides to `G = steps(N, n_i)` with `τ = 8 + 40h ms` (a phrase begins on it) and sings
  `G + cents_i/100 + h·(m − N) + 0.15·h·w_i(t)`; `h` = humanize, `w_i` two slow sines of its own, |w| ≤ 1. Ratio `2^((sung − m)/12)`.
  Keep formant: the grains keep their speed (× the formant shift); off, they are played at the ratio. No pitch: passed as it is.
- **(AE-8d) Spread.** Voice `i` is `timing · frac(0.618·(i + 1))` later still.
- **(AE-8e) Where, how loud.** `p = width·pan`: `L = √2·g·cos((p + 1)π/4)`, `R = √2·g·sin(…)`: in the middle at its level on both sides.
- **(AE-8f) Out.** `out = v + o·send·HP(ΣL, ΣR)`; the low cut Q 0.707. `o`, levels, pans glide over 10 ms, lateness over 150; a voice joining is
  silent until its shifter has a past. Off, send 0 or nobody singing: `v` itself, bit for bit, and nothing is worked out.

### (AE-9) Delay, a send — `dsp/Echo`, its line `dsp/Tap`, the listener `dsp/Duck`

- **(AE-9a) When.** `D = round(beats(note)·samplesPerBeat)`, or `round(ms·fs/1000)`; halved while over 6 s; 120 a minute until the host
  says. Whole samples, so a repeat of a repeat loses nothing. A new `D` is crossfaded to over 30 ms, never slid to: no echo bends in pitch.
- **(AE-9b) The loop.** `a, b = LP(HP(lines))`, the library's `StateVariableFilter`, Q 0.707: the cuts stand inside, repeat `k` has been
  through them `k` times. In their pass band echo `k` is `send·fb^(k−1)`.
- **(AE-9c) What goes in.** With `c` = ping-pong, 0 … 1, and `m = (l + r)/2`: `inL = send·((1−c)l + c·m) + fb·((1−c)a + c·b)`,
  `inR = send·(1−c)r + fb·((1−c)b + c·a)`: crossed, the first echo is at the left. `send` is on the way IN: brought down after a word, the
  word's echoes go on (a throw).
- **(AE-9d) Width.** `mid ± width·side` of what comes out.
- **(AE-9e) Duck.** One listener to the voice alone (instant up, 50 ms down): `s` = 0 at −50 dBFS … 1 at −30, 10 ms up, 250 ms
  back. What comes out is `10^(−duck·s/20)` of itself; the loop is not touched. Reverb uses the same `s`.
- **(AE-9f) On and off** over 10 ms, going in and coming out; off it forgets (`Tap::forget` takes no time) and adds nothing, bit for bit.

### (AE-10) Reverb, a send — `dsp/Room` over Entangle's network

- **(AE-10a) A type** sets one `Entangle` up (its E-equations; linked, not copied), wet only:

  | | size, 0 … 100 % | diffusion | bass | damping | modulation | early |
  |---|---|---|---|---|---|---|
  | plate | 0.15 … 0.70 | 1 | 0.9 | 9 kHz | 0.30 | 0.25 |
  | room | 0.12 … 0.50 | 0.70 | 1 | 5 kHz | 0.05 | 1 |
  | hall | 0.45 … 1 | 0.85 | 1.25 | 5 kHz | 0.20 | 0.60 |
  | chamber | 0.15 … 0.65 | 0.95 | 1.1 | 6.5 kHz | 0.10 | 0.80 |

  `Decay` is its RT60 in the middle. All empirical (what each kind is known for); `early` was added to Entangle for this, 1 for itself.
- **(AE-10b) High** (Full only): a second network, every line 0.83 as long (`size' = 0.83·size − 0.085`), `(A + tB)/√(1 + t²)`; `t` glides, 100 ms.
- **(AE-10c) Around it.** Pre-delay a `Tap` (mono, crossfaded), then the network, the two cuts, the width as AE-9d, the duck as AE-9e; `send` on the
  way in; on and off as AE-9f.
- **(AE-10d) Level.** ×0.316: a plate of 2.2 s at send 1 is about 8 dB under what it hears (measured on low-passed noise).
