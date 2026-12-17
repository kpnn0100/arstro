# Grand — a grand piano from its physics

`Grand` (`Grand.h`, `Grand.cpp`) computes a piano note from the equations of its parts, in SI units: a felt hammer, one
to three stiff strings, the bridge they share, a soundboard. Nothing is sampled. Requirements:
[`../docs/requirements.md`](../docs/requirements.md). What the constants were fitted to, and how well the result matches
a real grand: [`../docs/calibration.md`](../docs/calibration.md).

## Why a new class (reuse check)

The DSP library's `src/physical/PianoEngine` (modal, milestones M0–M12) is not offered by Solaris (retired with R-INST-5) and its own
ledger lists what it cannot do: an explicit hammer that had to be softened in the top 2.5 octaves to stay stable, at most
64 partials, per-partial decay from a two-parameter law, unison beating and double decay dialled in, constants calibrated
by hand. `Grand` shares its string model — a bank of decaying modes, which Bank & Chabassier (2019) name as the state of
the art for real-time pianos — and replaces the rest: an implicit hammer, unisons as coupled eigenmodes, decay from the
board's mobility. It uses the library's `Sample` and `AudioConfig`; a phasor here is four multiplies inline, not a
`StringResonator` object, because 5 000 of them run a sample.

## Math

Notation: `fs` sample rate, `h = 1/fs`; a key has `S` strings of length `L`, tension `T`, linear density `μ`,
`Z0 = √(Tμ)`, fundamental `f0`, inharmonicity `B`.

**(G1) Partials.** A stiff string's modes: `f_n = n·f0·√(1 + B·n²)`.

**(G2) A mode.** With the string's shape `y(x,t) = Σ q_n(t)·sin(nπx/L)`, each mode is
`m·(q̈ + 2α·q̇ + ω²·q) = F·sin(nπβ)`, `m = S·μ·L/2` for the `S` strings as one, `β = x0/L` the striking point.

**(G3) A phasor.** Each mode is kept as `z ≈ q̇ + iω·q` and advanced exactly: `z ← e^{(−α+iω)h}·z`; a force adds
`h·e^{(−α+iω)h/2}·F·sin(nπβ)/m`. The string's displacement under the hammer is `Σ sin(nπβ)·Im(z)/ω`; its force on the
bridge is `S·T·(nπ/L)·q_n·(−1)ⁿ = Σ S·T·nπ/(L·ω)·(−1)ⁿ·Im(z)`. The felt's footprint `w` (6–10 mm) scales a mode's
excitation by `sinc(nπw/2L)`.

**(G4) A key's scale.** `Grand::keyNominal`: `B(m) = 8.3e-4·e^{0.0888(m−72)} + 2.0e-4·e^{−0.087(m−21)}` (fitted,
calibration §2); one string to A#1, two to E2, three above; `L = Lt/∛(1+(Lt/2)³)`, `Lt = 0.052·1.88^{(108−m)/12}` m;
`T = 700 N`, rising to 1300 N at A0; `μ = T/(4L²f²)`; `β = 1/8` to C4 (the 8th partial is missing on the real
instrument), falling to 0.07 at C8; hammer mass 12.6 → 5.7 g (Chabassier, Chaigne & Joly 2013); string loss
`α = b1 + b2·f + b3·ω²`, `b1 = 0.08·2^{(m−21)/21}` s⁻¹, `b2 = 1.5e-4`, `b3 = 1e-9` s (halving each octave above C4).

**(G5) The blow.** MIDI velocity → hammer speed `v = 0.7·e^{0.0285·(vel−40)}` m/s, 0.1 … 7.5 (Goebl 2005: MIDI 40 ≈
0.7, 77 ≈ 2 m/s).

**(G6) The felt.** `F = K·(u + τ·du/dt)`, `u = ξ^p`, `ξ` the felt's compression, never negative (Stulov's hysteresis in
its simple form; `τ` from his fit, 20–300 µs). `p = 3.0 … 3.7` bass to treble; `K` is set by the felt's force at 0.5 mm,
`4e8·e^{0.0993(m−27)}·(5e-4)^{2.3…3.0}` N.

**(G7) The contact, implicit.** While the felt touches, a sample is `os` sub-steps (4, or 8 from C6), `hs = h/os`. Each:
rotate the modes; the compression the hammer would reach with no force is `ξf = η + v·hs − y`; a force `F` in this
sub-step moves hammer and string apart by `c·F`, `c = hs²/M + Σ sin(nπβ)/ω · Im(h_s·e^{(−α+iω)hs/2}·sin(nπβ)/m)`; so
`ξ + c·F(ξ) = ξf` with `F(ξ) = max(0, K(1+τ/hs)·ξ^p − K·τ·u_prev/hs)`. Its left side rises with ξ: ONE root, found by
Newton's step kept inside a bisection bracket. The modes include those above the audible band (to 0.45·fs·os) — they are
the string's give under the felt — and those are dropped when the hammer leaves. The hammer has left when it moves away
and has not touched for 1.5 ms.

**(G8) A unison.** For partial `n`, string `j` alone would be `e^{i(ω_n + d_j)t}`, `d_j = ω_n·(2^{c_j/1200} − 1) +
i·α_j` (its mistuning `c_j`, ±0.6 cent, and its own loss). All `S` end on one bridge point of mobility `Y`: a string
there is pulled by `ξ = i·2·f0·Z0·Y(ω_n)` (decay `2f0Z0·Re Y`, pitch `−2f0Z0·Im Y`), and by every other string the same.
The note's modes are the eigenvectors of `D + ξ·1·1ᵀ`, `D = diag(d_j)`: the roots λ of
`Π(d_j − λ) + ξ·Σ_j Π_{l≠j}(d_l − λ) = 0` (Durand–Kerner), eigenvector `v_j = 1/(λ − d_j)`. Struck with shares `e_j`
(1 ± 10 %; una corda: `e_1 = 0`), mode λ's weight in the bridge's force is `(Σv_j)(Σv_j·e_j)/(Σv_j²)/S`. Strings tuned
alike push together in one mode (decay ≈ `S` × a string's: the prompt sound) and cancel in the others (weight 0); mistuned
by about `|ξ|` the cancelling modes reach the bridge and outlast it (the aftersound, and its beat). Where mistuning ≫
`|ξ|` (above the 24th partial or 4 kHz) each string rings alone: one phasor, decay `α + 2f0Z0·Re Y`.
**(G8b)** The other polarisation: one more phasor per split partial, weight 0.10, the string's own loss only, 0.12–0.42
Hz off.

**(G9) The bridge's mobility.** `Y(ω) = Σ_m φ_m² · iω / (M_m·(ω_m² − ω² + 2i·α_m·ω))` over the board's modes, `φ_m` its
shape at the key's bridge point; tabulated for every key's partials when the piano is built.

**(G10) The board's modes.** Frequencies from 48 Hz to 12 kHz at the density of a real board, `n(f) = 0.09/(1+f/900)^0.9`
modes/Hz, Rayleigh-spaced (Boutillon & Ege 2013); loss factor `η = 2 % ± 30 %`, `α_m = π·f·η`; modal mass `M/4`,
`M = 20 kg` — which makes `1/Re Y ≈ 1000 kg/s` at C4 (Wogram; Giordano) and the measured prompt decay.

**(G11) Shapes.** `φ_m(u,v) = sin(k_x·u + θ)·sin(k_y·v + ψ)`, `|k| = 1.2π·√(f/48)` (bending waves), direction and phases
fixed per mode; eight bridge points (two on the bass bridge), a key between its two nearest.

**(G12) What is heard.** Each mode is a phasor driven by the bridge's force, `z ← R·z + h·φ·F/M_m`; a listening point
takes `ρ(f)·φ_m(point)·Re z`, `ρ = (f/400)/(1+(90/f)²)/(1+(f/3000)²)^2.5` (acceleration; weak under the first modes;
falling above 3 kHz — fitted, calibration §3). Two points: left, right. **(G12b) Voicing:** each key's level through the
board (first three partials) is pulled ¾ of the way to the mean of the 13 keys around it, as a technician evens a piano.

**(G12c) Microphones.** A listening point is `(across, along)` on the board, each 0 … 1, and `h` metres above it. Its
weight for mode `m` is `ρ(f_m)·φ_m(across, along)·H_m(h)`. A bending wave of wavenumber `k_b = |k|/1.4 m` (G11, the
board 1.4 m across) radiates sound of wavenumber `k_a = 2πf/343`. Below the board's coincidence (`k_b > k_a`, here under
about 450 Hz) the wave is shorter than its sound and its pressure does not travel: over an infinite plate it falls as
`e^{−γh}`, `γ = √(k_b² − k_a²)`. A finite board radiates part of it all the same — taken as `σ = (k_a/k_b)²` (the order
of a baffled plate's radiation efficiency below coincidence; an approximation) — so `H = σ + (1 − σ)·e^{−γh}`; above
coincidence `H = 1` (the path's delay is left out). `h = 0` is `H = 1` exactly: the piano as calibrated. Moved while
the board sounds, the weights go 8 % of the way every 16 samples for 96 steps (32 ms), then land.

**(G13) Dampers.** A key up (and the pedal up): the damper settles over 30 ms and the strings lose `6.91/T60·d³` s⁻¹
more, `T60` 0.30 s (A0) … 0.08 s (E6), `d` how far down it is; keys above E6 have none.
**(G14) The pedal.** `d` can fall to `smoothstep((0.7 − pedal)/0.4)`: fully on the strings under 0.3, clear over 0.7.

**(G15) Sympathetic strings.** The first eight partials (below 5 kHz) of every key whose damper is up, each a phasor
driven by the bridge: a bridge moving with velocity `Y·F` forces mode `n` by `4·f0·√(1+Bn²)·Y·F`; it decays at
`α + S·2f0Z0·Y` and pushes the bridge back by (G3). `Y` here is the mean, 8e-4 s/kg. A key that is itself sounding is
left out (its strings are the voice).

**(G16) Tuning.** The stretch from equal temperament is a table measured on a real grand (−13 cents at A0, −1 at C4,
+21 at C7). **(G16b)** A tuner tunes what sounds: the bridge's pull on the first partial, `S·Re ξ/ω_1`, is tuned out.

## Level

The board's two sums are scaled by 6 (`kOutputGain`): one fortissimo key peaks near −14 dBFS, an eight-note fortissimo
chord near −3.

## Cost

Per sample: 4 multiplies a phasor. A voice holds 20 (C7) to 200 (A0) at its strike and drops each as it dies; the board
is 250 modes whatever is played. Measured (Debug build, −O2, one core): one voice 25× real time, eight 15×, eight with
the pedal down 12×.

## Not modelled

Longitudinal string modes and phantom partials (audible below about C5); the hammer shank and repetition; the strings'
duplex lengths; the lid and the room (the microphones hear the board alone, G12c); a microphone's own delay and distance loss; key-off and pedal noises. A parameter change reaches a note at its
next strike.

## References

Bank & Chabassier, *Model-based digital pianos*, IEEE SPM 2019 · Bank, Zambon & Fontana, *A modal-based real-time piano
synthesizer*, IEEE TASLP 2010 · Weinreich, *Coupled piano strings*, JASA 1977 · Chabassier, Chaigne & Joly, *Modeling
and simulation of a grand piano*, JASA 2013 · Stulov, *Hysteretic model of the grand piano hammer felt*, JASA 1995 ·
Goebl et al., *Touch and temporal behavior of grand piano actions*, JASA 2005 · Ege, Boutillon & Rébillat,
*Vibroacoustics of the piano soundboard*, JSV 2013 · Boutillon & Ege, *… reduced models, mobility synthesis*, JSV 2013 ·
Askenfelt & Jansson, *From touch to string vibrations*, JASA 1990–93 · Rigaud, David & Daudet (inharmonicity and tuning
laws), DAFx 2011.
