# Prism — its sound

Moved from the DSP library (`core/DigitalSignalProcessing/src/equalizer/README.md`) on 2026-12-04, when each instrument became one
folder (Solaris R-UI-30). It is built from the library's building blocks only; its requirements are
[`../docs/requirements.md`](../docs/requirements.md).

## Math

### Prism (REQ-prism-1…7) — `Prism::process`, `runIir`, `design`, `block`, `SpectrumTap::read`

An equaliser of up to 24 bands, each hearing the whole signal, its mid or its side; worked as IIR or as FIR. **Mostly a
composition:** a band is a `Biquad` (B1)–(B10), and the FIR kernel is those biquads' own magnitudes (B9). `ParametricEQ`
was not enough: its seven bands are fixed in number and in shape, it has no mid/side, and a `Block` of one-channel
processors cannot say "this band hears L + R". What is new is (P1), (P5) and (P6)–(P12).

```
(P1)  the matrix:  M = (L + R)/2,  S = (L − R)/2;  after the bands  L = (M + S)·g,  R = (M − S)·g     (`process`)
      g the output gain, 10^(dB/20), gliding by (P5). A stereo band is the same filter on M and on S — which is the
      same filter on L and on R.
(P2)  a band:  its shape's biquad at its frequency, Q and gain —
      bell → Peak, low shelf → LowShelf, high shelf → HighShelf, low cut → HighPass, high cut → LowPass, notch → Notch
      |H_b(f)| by (B9)                                                                              (`bandDb`)
(P3)  the curve of a path p ∈ {mid, side}:  C_p(f) = Σ (B9) in dB over the bands that are ON and hear p
      (stereo: both; mid: the mid; side: the side)                                                  (`responseDb`)
(P4)  IIR:  each path through its bands' biquads in series, (B10) — exactly C_p; no latency       (`runIir`)
(P5)  a band coming or going (switched, or its "hears" changed) is mixed in, never stepped:
        x ← x + a·(H_b(x) − x),   a ← a + (a* − a)·(1 − e^(−1/(τ·fs))),   τ = 10 ms,  a* ∈ {0, 1}
      at a = 0 the biquad's memory is cleared, so it comes back clean. A band's frequency, Q and gain glide inside
      its Biquad (its smoothed properties). τ is empirical: no click, and a switch still feels like one.
      Before the first sample is heard nothing fades or glides: a render starts where it is set.

(P6)  FIR: a kernel of N taps per path;  N = 4096 at fs ≤ 50 kHz, doubled per doubling of the rate (8192 ≤ 100 kHz,
      16384 above), so its resolution fs/N stays ≈ 11.7 Hz.                                         (`ensureRate`)
      A_p[k] = Π_b |H_b(f_k)|,  f_k = k·fs/N,  k = 0 … N/2 — (B9) with its squares multiplied out, so only cos ω_k and
      cos 2ω_k (tabled) are needed:
        |H|² = (b0² + b1² + b2² + 2(b0b1 + b1b2)cos ω + 2 b0b2 cos 2ω) / (1 + a1² + a2² + 2(a1 + a1a2)cos ω + 2 a2 cos 2ω)
(P7)  h₀ = IFFT_N(A, mirrored, zero phase) — real and even;  h[n] = h₀[(n − N/2) mod N] · w[n],
      w[n] = ½ − ½cos(2πn/N) (Hann), n = 0 … N − 1                                                  (`design`)
      h is symmetric about N/2: a LINEAR phase, a pure delay of N/2 at every frequency. With no band on, A = 1,
      h₀ = δ and h is exactly that delay. The window smooths A over ≈ ±2 bins (±23 Hz): the cost of a kernel that
      ends. Measured, against C_p: 0.007 dB at 200 Hz and above, 0.10 dB around a 120 Hz low cut.
(P8)  run as a uniformly partitioned convolution: B = N/8, the kernel in P = 8 blocks, each zero-padded to 2B and
      transformed once, H_j = FFT_2B(h[jB … (j+1)B), 0 …);  every B samples
        X_t = FFT_2B(the previous block, this block)
        y_t = the LAST B samples of IFFT_2B( Σ_{j<P} X_{t−j} · H_j )                                (`block`)
      — the same samples as the direct convolution x ∗ h, for a small fraction of its N multiplies a sample.
(P9)  a changed curve: at the next block the new kernel is designed, that block is computed with BOTH, and
        y = y_old + (y_new − y_old)·(i + 1)/B,  i = 0 … B − 1
      then the new one is the kernel. So a band moved by a formula at control rate is redesigned once a block
      (10.7 ms at 48 kHz) and never steps.
(P10) latency:  N/2 + B samples as FIR (the kernel's centre and the block being gathered): 2560 at 48 kHz, 53.3 ms;
      0 as IIR. A host compensates it (REQ-device-8).                                               (`latency`)
(P11) a side that has been silent for the whole kernel (P + 1 blocks) is not transformed: silence in, silence out.
      When no band hears only the mid or only the side, the two paths share one kernel.

(P12) the analyser: the last W = 4096 samples of the OUTPUT's mid, Hann-windowed, FFT_W;
        level(k) = |X[k]| · 4/W  — a full-scale sine reads 0 dB (2/W for one side, 2 for the window's gain of ½)
      read at `points` frequencies f_i = 20 · 1000^(i/(points−1)) Hz: the strongest bin a point covers, or — where a
      point is narrower than a bin — the two bins it lies between, by its place.                    (`spectrum`)
      (`SpectrumTap::read`.) The ring's samples are atomics: one thread writes, any other reads; a device hands the
      tap out shared, so a host that holds it never reads freed memory.
```

| parameter (registry `prism`) | symbol | range | default | setter |
|---|---|---|---|---|
| `mode` | — | iir · fir | iir | `setMode` |
| `gain` | g | −24 … 24 dB | 0 | `setOutputDb` |
| `bandN.on` (N = 1 … 24) | a* | off · on | off | `setOn` |
| `bandN.shape` | (P2) | bell · lowshelf · highshelf · lowcut · highcut · notch | bell | `setShape` |
| `bandN.freq` | f0 | 20 … 20000 Hz (log) | 1000 | `setFrequency` |
| `bandN.gain` | gain | −24 … 24 dB | 0 | `setGainDb` (bell and shelves) |
| `bandN.q` | Q | 0.1 … 18 (log) | 0.7071 | `setQ` |
| `bandN.hears` | p | stereo · mid · side | stereo | `setHears` |

"Add a band" in a host is `bandN.on` of the first band that is off: the parameter list is fixed (a plugin host stores
its ids), the bands in use are not. A mode is chosen, not swept: a change clears the memory, and the first choice of
FIR allocates its tables (about 1 MB — a Prism left as IIR never holds them).

**Measured:** `../tests/prismTests.cpp` — no band: the input to 1e−15; each of the six shapes with a sine against (B9)
to 0.01 dB; the first samples of a render against a `Biquad` at the same settings; a mid band leaves the side at 0 dB and
the reverse; a switched band one τ later at 1 − e⁻¹; the FIR impulse response symmetric about (P10) to 1e−12 and its
curve against (P3); a change cross-faded with no step over the sine's own slope; the analyser's reading of a sine; as a
device: the same samples however a host cuts time in both modes, nothing allocated while a band moves.
`../tests/integration.py` `check_prism_curve`: an impulse in the left channel alone, the mid's and the side's curves
from the two channels against (B1)–(B9) worked out in Python — IIR within 0.006 dB, FIR within 0.007 dB, the FIR's
response centred on sample 2560.
