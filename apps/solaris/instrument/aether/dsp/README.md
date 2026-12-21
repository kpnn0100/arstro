# Aether — the vocal chain's sound

Built from the DSP library's blocks and, where they already exist, the engines of Prism, Venturi and Entangle (linked,
never copied). One module at a time (skill `arstro.solaris.aether.continue`); this file gains a section a module.

## Math

### (AE-0) The chain and its two modes

- **(AE-0a)** `x → Gate → Tune → De-ess → EQ → Compress → Warmth → v`; `bus = v + Chorus(v)·sendC + Harmony(v)·sendH`;
  `out = Output(bus + Delay(bus)·sendD + Reverb(bus)·sendR)`. A module that is off passes its input unchanged; a module
  not built yet is absent. **Built so far: Gate.**
- **(AE-0b)** Modes. Realtime: no module delays the sound it need not; `latency = Σ unavoidable` (0 with the gate alone).
  Full: `latency = B = 48 ms · fs`, fixed. Each module may delay the sound by its own look-ahead `dᵢ`, `Σ dᵢ ≤ B`, and a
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
