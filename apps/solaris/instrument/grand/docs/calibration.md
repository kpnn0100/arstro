# Grand — what it was fitted to, and how close it is

**The reference.** The Salamander Grand Piano V3 (a Yamaha C5 recorded by Alexander Holm, CC BY 3.0, 48 kHz / 24 bit,
16 velocity layers, every third key) — <https://archive.org/details/SalamanderGrandPianoV3>. It is NOT in the repository
and no sample of it is in the instrument: only numbers measured from it. To run the tools again, unpack the archive and
point `GRAND_REF` at its `48khz24bit` folder.

```bash
cmake --build build --target grand_render
export GRAND_REF=<…>/SalamanderGrandPianoV3_48khz24bit/48khz24bit
python3 apps/solaris/instrument/grand/tools/compare.py C4 60 13 100   # one note: partials, their levels and decays
python3 apps/solaris/instrument/grand/tools/fit.py                    # attack spectra in octave bands, all notes
python3 apps/solaris/instrument/grand/tools/decay.py                  # level over time, all notes
```
Layers 3, 8, 13, 16 are compared with MIDI velocities 20, 60, 100, 124 (a layer spans 8 velocities).

## 1. What came straight from the literature (not fitted)

Hammer masses (Chabassier, Chaigne & Joly 2013); velocity → hammer speed (Goebl 2005); felt hysteresis time (Stulov);
board loss factor and modal density (Ege & Boutillon 2013); the coupled-string model (Weinreich 1977); the modal string
(Bank, Zambon & Fontana 2010). Sources and the numbers read in each: the four research reports this was built from are
summarised in `../dsp/README.md` ## References.

## 2. What was measured on the reference and put in

| law | measured (C1 C2 C3 C4 C5 C6 C7) | in the model |
|---|---|---|
| inharmonicity B | 1.6e-4, 8.8e-5, 1.1e-4, 2.9e-4, 8.3e-4, 2.4e-3, 7e-3 (A0 2.1e-4) | the two-exponential fit (G4) |
| stretch, cents | −15, −7, −5, −1, +2, +5, +23 (A0 −13) | the table (G16) |
| striking point | partial 8 missing at A0, C2, C4 | β = 1/8 to C4 |
| aftersound decay of partial 1, dB/s | 0.3–0.7, 1.0, 3–4, 1.5, 5, 5, 10 | b1 (G4) |
| prompt decay of partial 1 at C4 | 28 dB/s | board mass 20 kg → 1/Re Y ≈ 1000 kg/s (G10) |
| spectrum above 3 kHz | falls about 30 dB an octave in bass and middle | ρ(f) (G12) |
| brightness against velocity | partials 9–12 of C4 gain 20–30 dB from v20 to v124 | felt exponent p = 3.0–3.7 (G6) |

## 3. How close (2026-12-13, commit of this file)

**Attack spectrum** — model minus reference, octave bands, mean over 14 notes A0…C7 (`fit.py`):

| velocity | 0–250 | 250–500 | 500–1k | 1–2k | 2–4k | 4–8k | 8–16k Hz |
|---|---|---|---|---|---|---|---|
| 20 | +4.3 | +2.8 | +0.1 | −4.5 | −8.5 | −7.3 | −10.9 dB |
| 60 | +0.5 | +0.9 | +1.2 | +2.6 | −2.9 | +1.6 | +2.6 |
| 100 | −1.4 | −0.3 | +0.4 | +3.5 | −2.7 | +3.1 | +3.6 |
| 124 | −1.0 | +0.1 | +0.3 | +2.9 | −3.8 | −2.2 | +0.3 |

The mean is within 4 dB from mezzo-piano up; the softest blows are 5–10 dB too dull above 1 kHz. **Note to note the
spread is large: 8–10 dB (one standard deviation) in every band.** A single key's partials can sit 10–20 dB from the
reference's — the board's modes are drawn at random with the right statistics, they are not this piano's.

**Level over time**, dB below the first 100 ms, velocity 100, held (`decay.py`; reference | model):

| | 0.5 s | 1 s | 2 s | 5 s | 8 s |
|---|---|---|---|---|---|
| A0 | −1.9 \| −3.7 | −4.0 \| −6.7 | −7.5 \| −10.7 | −16.9 \| −18.8 | −23.6 \| −26.0 |
| C2 | −8.6 \| −3.7 | −16.4 \| −6.9 | −20.0 \| −11.6 | −26.1 \| −21.0 | −29.9 \| −25.3 |
| C3 | −11.9 \| −7.6 | −16.3 \| −14.2 | −23.5 \| −19.2 | −36.8 \| −32.5 | −39.8 \| −42.1 |
| C4 | −9.4 \| −11.4 | −23.2 \| −15.8 | −26.2 \| −25.3 | −34.0 \| −37.4 | −37.8 \| −45.7 |
| C5 | −15.3 \| −18.4 | −23.0 \| −21.7 | −24.3 \| −26.5 | −36.7 \| −39.7 | −44.2 \| −52.6 |
| C6 | −24.3 \| −21.4 | −35.6 \| −26.8 | −38.9 \| −32.7 | −44.8 \| −54.2 | (noise) |
| C7 | −34.4 \| −24.3 | −41.7 \| −31.7 | −47.0 \| −41.0 | (noise) | |

Two-stage decay is there in every register; within about 5 dB through the first two seconds from A0 to C5 except C2
(the reference's C2 drops 16 dB in its first second, the model 7); the model's treble falls more slowly at first and its
tail faster than the reference's (whose own tail meets its noise floor near −45 dB).

**Also measured:** B and f0 of rendered notes fit the law to 2 % and 1 cent (`compare.py`); contact times 5.8 ms (A0),
2.0 (C4), 0.6 (C7), 0.5 (C8) at forte.

## 4. What this does not show

No ear has judged it. Octave bands and decay curves are necessary, not sufficient: the attack's first 20 ms, the
character of the knock, and how chords and pedalled passages sit were not compared. The reference is one piano through
one pair of microphones in one room; the model has no room. Dynamic LEVEL was not fitted (the samples are levelled).
