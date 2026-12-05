# Venturi — the compressor's math

`Venturi.{h,cpp}` — REQ-venturi-1…6 (`../docs/requirements.md`). Feed-forward, log-domain, one gain for both channels.

**Why a new block and not `effects/Compressor`.** The library's compressor has a hard knee and no RMS detector, no auto
makeup, no mix and no high-pass on its key; Venturi needs all five and a curve the face can draw from the same function.
The side chain's high-pass is the library's `Biquad::design` (composed, not re-derived).

## Math

```
(V1) the detector's input        s[n] = max(|L[n]|, |R[n]|)                     side chain off
                                 s[n] = |HP(k)[n]|                               side chain on: k the key (the louder of
                                                                                  its channels), HP a Butterworth high-pass
                                                                                  at f_hp, Q = 1/√2 (Biquad::design, TDF-II)
(V2) its level                   peak:  v[n] = s[n]
                                 RMS:   m[n] = a_r m[n−1] + (1 − a_r) s[n]²,   a_r = e^(−1/(0.010 fs))
                                        v[n] = √(2 m[n])                         (× √2: a sine reads its peak either way)
                                 x[n] = max(−120, 20 log10 v[n])  dB
(V3) the static curve            d = x − T
                                 y = x                                   2d < −W
                                 y = x + (1/R − 1)(d + W/2)² / (2W)      |2d| ≤ W   (W > 0: the soft knee)
                                 y = T + d/R                             2d > W
(V4) the gain, smoothed (dB)     t = y − x   (≤ 0)
                                 g[n] = a_a g[n−1] + (1 − a_a) t          t < g[n−1]   (closing: attack)
                                 g[n] = a_l g[n−1] + (1 − a_l) t          otherwise    (opening: release)
                                 a_a = e^(−1000/(attack_ms fs)),  a_l = e^(−1000/(release_ms fs))
(V5) the gain, linear            G = 10^(g/20)
(V6) makeup                      M = 10^((makeup + auto)/20),  auto = −½ (y(0) − 0) when Auto is on, else 0
(V7) the mix                     out = in (1 − mix) + in G M mix
(V8) what the face reads         reductionDb() = g,  levelDb() = x — the device's readings "reduction" and "level"
```

| parameter (device) | symbol | unit | range | used in |
|---|---|---|---|---|
| `threshold` | T | dB | −60 … 0 | `curveDb` |
| `ratio` | R | :1 | 1 … 20 (log) | `curveDb` |
| `knee` | W | dB | 0 … 24 | `curveDb` |
| `attack` | attack_ms | ms | 0.05 … 200 (log) | `setParams` → `mAttack` |
| `release` | release_ms | ms | 5 … 2000 (log) | `setParams` → `mRelease` |
| `makeup` | makeup | dB | −12 … 24 | `setParams` → `mMakeup` |
| `auto` | Auto | off / on | | `autoMakeupDb` |
| `mix` | mix | % | 0 … 100 (÷ 100) | `process` |
| `sidechain` | | off / on | | `process` (V1) |
| `schp` | f_hp | Hz | 20 … 500 (log) | `setParams` → `mHp` |
| `detector` | | peak / rms | | `process` (V2) |

Empirical: the RMS window 10 ms (`kRmsMs`) — short enough to follow a kick, long enough not to ripple at 50 Hz; the
floor −120 dB (`kFloorDb`). The knee's quadratic is the standard one (Giannoulis, Massberg & Reiss 2012): it meets both
lines with their slopes, so the curve is C¹.

Verified: `../tests/venturiTests.cpp` (curve continuity and slopes, steady gain, attack/release to 1 − e⁻¹ and e⁻¹, the
side chain and its high-pass, RMS on a sine, makeup and mix, no allocation, the device chunk-invariant) and
`../tests/integration_checks.py` (a stepped sine measured on the curve).
