# Entangle — its sound

A reverb (REQ-entangle-1…7, [`../docs/requirements.md`](../docs/requirements.md)). The user, 2026-12-04: *"now do reverb …
reverb will named Entangle by arstro"*. Built from the DSP library's `Delay` (its fractional read, DL2) and
`Biquad::design` (B1)–(B9). Why not the library's `reverb/Reverb`: it has no pre-delay, one decay for every frequency and
no modulation — Fruity Reeverb 2, which Sugary Side uses sixteen times, has all three. A new network, not a new block:
its parts are the library's.

## Math — `Entangle.cpp`

```
(E1)  x = (L + R) / 2                                   the network hears the channels' mean           (`process`)
(E2)  x_p[n] = x[n − D_pre],  D_pre = predelay · fs / 1000,  0 … 250 ms                                 (`process`)
(E3)  twelve early reflections on x_p: tap k at t_k = (4 + (k + u_k)/12 · 85) · (0.15 + 0.85 · size) ms, gain
      g_k = 10^((−5 − 1.9k − 5u_k)/20), u_k a fixed table (a render is the same every time); the right channel's
      tap at t_k · (1 ± 0.06 · width), the sign alternating                              (`tapMs`, `tapDb`)
(E4)  four Schroeder all-passes on x_p into the tail: w[n] = d[n] + g·w[n − A], y[n] = w[n − A] − g·w[n],
      g = 0.7 · diffusion, A = {4.7, 3.6, 12.7, 9.3} ms · s,  s = 0.4 + 0.8 · size
(E5)  eight lines, L_i = {29.7, 37.1, 41.1, 43.7, 53.3, 59.3, 67.1, 73.9} ms · s (empirical, after Jot: mutually prime-
      ish, 29 … 89 ms); a size change glides the lengths, τ = 60 ms (a pitch bend, never a click)     (`lineMs`)
      y_i = line_i read L_i − 1 samples back;  f_i = H_i(y_i) (E6–E8);  v = H·f,  H = I − (2/N)·11ᵀ (Householder:
      orthogonal, it loses nothing);  line_i ← v_i + (−1)^i · d   (the alternating signs start the lines apart)
(E6)  each line's gain: G_i = 10^(−3 · L_i / (T · fs))      — RT60 = T (decay) at the mids
(E7)  its low shelf (250 Hz, Q 1/√2):  gain = −60·L_i/fs · (1/(T·bass) − 1/T) dB   — the lows' RT60 = T · bass
(E8)  its high shelf (at damping, Q 1/√2): gain = −60·L_i/fs · (1/(0.3·T) − 1/T) dB — above damping RT60 = 0.3 · T
      (0.3 empirical: a damped hall's highs die about three times sooner)
(E9)  lines 0 … 3 read ± modulation · 0.25 ms · sin(2π·r_i·t), r = {0.31, 0.43, 0.57, 0.71} Hz   — a moving tail
(E10) RT60(f) = mean over the lines of 60 · L_i/fs / −(20·log10 G_i + |S_low,i(f)|dB + |S_high,i(f)|dB)
      — from the loops' own filters, so the face draws what is heard                               (`rt60At`)
(E11) wet_L = early_L + 0.35 · Σ_{i even} f_i,  wet_R = early_R + 0.35 · Σ_{i odd} f_i   (0.35 empirical: the tail's
      level against the early reflections; early_L, early_R × `early`, 1 but for Aether's Reverb)
(E12) M = (wet_L + wet_R)/2, S = (wet_L − wet_R)/2 · width;  then a Butterworth high-pass at low cut and low-pass at
      high cut (12 dB/oct) on M + S and M − S;  out = dry · in + wet · that
```

| parameter (device `entangle`) | symbol | range | default | in `Params` |
|---|---|---|---|---|
| `predelay` | D_pre | 0 … 250 ms | 20 | `predelayMs` |
| `size` | size | 0 … 100 % | 60 | `size` (0 … 1) |
| `diffusion` | g/0.7 | 0 … 100 % | 80 | `diffusion` |
| `decay` | T | 0.2 … 12 s (log) | 2.4 | `decayS` |
| `bass` | bass | 0.5 … 2 × (log) | 1.15 | `bass` |
| `damping` | — | 1 … 20 kHz (log) | 6 kHz | `dampingHz` |
| `lowcut`, `highcut` | — | 20 … 1000 Hz, 2 … 20 kHz (log) | 120 Hz, 14 kHz | `lowCutHz`, `highCutHz` |
| `width` | width | 0 … 100 % | 100 | `width` |
| `modulation` | — | 0 … 100 % | 15 | `modulation` |
| `dry`, `wet` | dry, wet | 0 … 100 % (linear) | 100, 30 | `dry`, `wet` |

**Measured:** [`../tests/entangleTests.cpp`](../tests/entangleTests.cpp) — wet 0 is the input to the bit; the first
reflection lands at pre-delay + t_0 (± 2 samples) for 0, 40 and 180 ms; the RT60 measured by Schroeder integration in a
band, against (E10): 1.46 / 1.50 s and 2.99 / 3.00 s at 1 kHz, 3.77 / 3.78 s at 125 Hz with bass × 2, 0.53 / 0.60 s at
8 kHz with damping 2 kHz; width 0 gives one channel twice, width 1 two; a 400 Hz low cut takes a 50 Hz wet sound down
more than 20 dB; nothing allocated while the size and decay move; as a device the same samples however a host cuts time.
[`../tests/integration_checks.py`](../tests/integration_checks.py): the broadband RT60 worked out in Python, 1.85 s for a
setting of 2 s. Mutant seen red: no bass shelf.
