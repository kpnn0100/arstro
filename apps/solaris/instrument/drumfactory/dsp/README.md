# Drum Factory — its sound

Moved from the DSP library (`core/DigitalSignalProcessing/src/instrument/README.md`) on 2026-12-04, when each instrument became one
folder (Solaris R-UI-30). It is built from the library's building blocks only; its requirements are
[`../docs/requirements.md`](../docs/requirements.md).

## DrumFactory — Math (REQ-drumfactory-1…6)

A drum is one sample and the note it is. The math is how a kick recipe becomes a sample, and how a sample is played
at another note.

- **(D1) a kick's phase** follows its pitch curve: `φ[n] = φ[n−1] + f(P(t_n))/fs`, `P` the breakpoint curve (ms → MIDI
  note, straight between points, held after the last), `f(m) = 440·2^((m−69)/12)`.
- **(D2) its tone**: `s = sin 2πφ + tone·(½ sin 4πφ + 0.33 sin 6πφ)`.
- **(D3) its click**: a burst of the library's LCG noise (seeded the same every time: a render is pure),
  `click·u·e^(−t/2.5 ms)·1.2`, `u` uniform in [−1, 1).
- **(D4) its level and drive**: `y = 0.9·clamp(tanh(g·s·L(t))/tanh g, −1, 1)`, `L` the level curve, `g = 1 + 7·drive`.
- **(D5) playing it**: a voice steps through the sample by `Δ = (fs_sample/fs_out)·2^((key − root + tune/100)/12)` per
  output sample, four-point Catmull-Rom between samples; at `key = root` and equal rates `Δ = 1`: the sample as drawn.
- **(D6) the fade**, in the sample's own time `τ = 1000·pos/fs_sample` ms: gain 1 before `fade.start`; then
  `g(x)`, `x = (τ − start)/length`: smooth `r²(3 − 2r)`, linear `r`, fast `r³`, slow `1 − x³` (`r = 1 − x`); the
  voice ends at `start + length`.
- **(D7) the noise layer** (REQ-drumfactory-7): white noise `w[n]` from a seeded LCG (its own seed: a render is pure),
  level `noise`, through a high-pass at `noiseLow` then a low-pass at `noiseHigh` — each an RBJ biquad, Q = 1/√2
  (`Biquad::design`), run in transposed direct form II — times its own envelope `N(t)` (`noiseLevel`; the body's `L`
  when it has none). A snare is a short body under this band; a clap is the band alone, `N` a few bursts.
- **(D8) the metal ring**: `m[n] = (1.6/6)·Σ_q sgn(sin 2π φ_q)`, six square partials with `φ_q` advancing at `r_q·f(t)`,
  `r = {1, 1.4471, 1.6170, 1.9265, 2.5028, 2.6637}` — the inharmonic ratios a drum machine's cymbal is made of — added
  to the noise BEFORE the band, level `metal`, so the band and `N(t)` shape it too. A hat is this ring and noise, high-passed.
- **(D9) the level**: the sum `body·(D2)·L(t) + band((D7) + (D8))·N(t)` goes through (D4); then a recipe whose peak is
  under 0.6 is scaled to 0.8 (a band of noise sits far under a sine's level) — every drum starts loud enough, none past 0.9.

**Measured** (`../tests/drumFactoryTests.cpp`): every kick's body within 0.01 cent of its root, peak ≤ 0.9; a 110 Hz
drawing with root A2 plays 110.000 Hz at A2, 220.000 at A3, 164.814 at E3, 82.407 at E2, 110.0 from a 44.1 kHz
recording; tune −50 is 50 cents flatter; a linear fade 100 + 200 ms on a level of 0.5: 0.500 before, 0.250 half way,
0.000 after — and an octave up the same points come at half the time; three ways of cutting time give the same
samples; nothing allocated after warm-up. A mutant that turned the transposition upside down failed two tests.
