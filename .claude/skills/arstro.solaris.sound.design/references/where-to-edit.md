# Where to edit — from the user's words to an address

Solaris has **two instruments** (since 2026-12-03, R-INST-16): **Pulsar** (`pulsar`, the synth) and **Drum Factory**
(`drumfactory`, one drum per strip). There are **no separate effects**: every effect is a section INSIDE Pulsar. So a
request about sound is almost always one of these lines:

```
set <dv>.<parameter>=<value>          # e.g.  set dv_1.filter.cutoff=900
preset load <dv> "<name>"             # start from a shipped sound, then change a few values
set <ch>.gain=<dB>   set <ch>.pan=<-1…1>      # the strip: level and place, not the sound
```

**Find the ids first** — never guess them: `ls` (strips, their devices, clips, patterns), `show <dv>` (every value that
is not the default), `get <dv>.<parameter>`. A device belongs to a strip: `ch_2` (the track) holds `dv_1` (its
instrument). The full list of parameters with ranges is the `solaris_api` tool's Devices section; a wrong name is
refused naming the nearest, so a refusal is information, not failure.

**You cannot hear.** After a change: `show <dv>` to confirm it landed, `render --out <f.wav> --measure` when loudness or
peak matters, and tell the user what you changed (parameter, from → to) so they can listen and `undo`.

---

## 1. Pulsar's signal path (what comes before what)

```
notes ─┬▶ the analog voice: osc1 + osc2 + sub/noise ─▶ filter (its envelope fenv) ─▶ amp envelope
       └▶ the wavetable layer (wt.*)                                                         │
            both ─▶ dist ─▶ crush ─▶ vowel ─▶ fxfilter ─▶ comp ─▶ pump ─▶ phaser ─▶ flanger ─▶ chorus
                 ─▶ delay ─▶ reverb ─▶ tone ─▶ width ─▶ out
movers: lfo (wired), lfo1 lfo2 lfo3, env1 env2 env3, macro.1…4, the mod wheel ─▶ the matrix mod1…mod8 ─▶ almost any knob
```

An effect section does nothing until its `<section>.on=on`. Setting `reverb.mix` on a Pulsar whose `reverb.on` is off
changes nothing you can hear — switch it on in the same line: `set dv_1.reverb.on=on dv_1.reverb.mix=0.3`.

## 2. What the user says → what to edit

| they say | edit (Pulsar) | direction |
|---|---|---|
| brighter / duller, open / closed, muffled | `filter.cutoff` (20 … 20000 Hz, moves in octaves) | up = brighter. Also `tone.on=on` + `tone.high` (dB) for air without opening the filter |
| more bite, nasal, squelchy, acid | `filter.res` (0 … 1) with a lower cutoff; `filter.env` (± oct) + short `fenv.decay` | res 0.2–0.5 typical; above 0.8 it whistles |
| pluckier / snappier | `fenv.decay` 80–250 ms, `fenv.sustain` 0, `filter.env` +2 … +4, `amp.decay` 200–400, `amp.sustain` 0–0.3 | shorter decay = snappier |
| softer attack / swell / pad-like | `amp.attack` 100–1500 ms, `amp.release` 600–3000 ms | |
| clicks at the start | `amp.attack` 3–10 ms (never 0 on a sub) | |
| notes cut off too hard / ring too long | `amp.release` | up = longer tail |
| fatter / wider / supersaw | `osc1.unison` 5–7, `osc1.detune` 0.35–0.5, `osc1.blend` 0.7–0.8, `osc1.spread` 0.7–1; `osc2.level` > 0 with `osc2.octave=1` | detune past 0.5 smears the pitch |
| thinner / cleaner / more focused | `osc1.unison` 1–3, `osc1.detune` down, `osc2.level=0`, `chorus.on=off` | |
| heavier / more weight / more sub | `sub.level` 0.4–0.8 (`sub.octave=-1` or `-2`, `sub.wave=sine`), `osc1.octave=-1`; `tone.low` +2 … +4 dB | weight is the octave first, then the sub |
| harder / dirtier / growl / aggressive | `filter.drive` (0 … 24 dB, inside the voice) then `dist.on=on` `dist.drive` 4–20 `dist.tone` 3–8 kHz `dist.level` to match loudness | drive raises level: pull `dist.level` or `volume` down |
| 8-bit / lo-fi / crunchy | `crush.on=on`, `crush.bits` 4–8, `crush.rate` 4–12 kHz, `osc1.wave=pulse` | |
| talking / vowel / "yoi" | `vowel.on=on`, `vowel.vowel` 0 … 4 (a e i o u), moved by an LFO or env through the matrix | |
| wobble / wub | `lfo1.shape`, `lfo1.sync=1/8` (or 1/4, 1/8T), then `mod1.source="lfo 1"` `mod1.dest=filter.cutoff` `mod1.amount=0.3…0.6` | the amount is in the knob's own travel (a cutoff: octaves) |
| pumping / sidechain / ducking | `pump.on=on`, `pump.rate=1/4`, `pump.shape=pump`, `pump.depth` 0.5–0.9 | no kick needed: it follows the beat |
| vibrato | `vibrato.depth` (st), `vibrato.rate` (Hz) — on the mod wheel; or `lfo.pitch` with `lfo.fade` for a late one | |
| glide / portamento / slide | `voice.mode=mono` or `legato`, `voice.glide` 40–150 ms | glide needs mono or legato to be heard as a slide |
| pitch drop / zap / rise into the note | `penv.amount` (± st), `penv.decay` (ms) | negative = rises up to the note |
| more space / bigger / wet | `reverb.on=on`, `reverb.mix` 0.15–0.35, `reverb.decay` 1500–4000 ms, `reverb.size`; `delay.on=on` `delay.mix` 0.15–0.3 | dry = mix down or `on=off` |
| echo / delay in time | `delay.time` in ms: a quarter note = 60000/bpm, a dotted eighth = 45000/bpm; `delay.feedback` 0.3–0.5, `delay.tone` 2–5 kHz | |
| wider / mono | `width.on=on`, `width.width` 100 = as is, 0 mono, 140–180 wide; keep a bass at ≤ 100 | |
| warmer | `filter.cutoff` down a little, `tone.high` −2 dB, `voice.drift` 0.2–0.3, `chorus.on=on` `chorus.mix` 0.2–0.3 | |
| movement / alive / evolving | an LFO to `wt.position`, `osc1.width` (pulse) or `filter.cutoff` at a slow rate (0.1–0.5 Hz); `phaser.on`, `flanger.on` | |
| louder / quieter (this sound) | `volume` (dB) on the device, or `<ch>.gain` on its strip | prefer the strip's gain for mix balance; `volume` for a preset's own level |
| a different sound altogether | `preset list pulsar`, then `preset load <dv> "<name>"` | folders: Bass, Lead, Pad, Pluck, Keys, Chords, FX (181 presets) |
| plays chords but should be one note at a time | `voice.mode=mono` | `poly` for chords |

| they say | edit (Drum Factory) | direction |
|---|---|---|
| tune the kick / 808 to the key | `root` (the MIDI note the sample IS; 33 = A1) and `tune` (± ct) — or simply write the pattern's note | the drum plays resampled from `root`, so a note above it is higher and shorter |
| shorter / tighter / longer tail | `fade.start` (ms where the fade begins), `fade.length` (ms it takes), `fade.shape` smooth · linear · fast · slow | tight kick: start 60–120, length 80–150 |
| louder / quieter | `volume` (dB), `velocity` (0 … 1: how much a note's velocity matters) | |
| a different drum (punchier kick, a snare, a hat …) | `device recipes [kind]` lists the 157 drums (Kick, 808, Snare, Clap, Hat, Cymbal, Tom, Perc, FX); `device draw <dv> --recipe "<name>"` makes one this strip's drum (add `--root 60` to play it at C4 as drawn). A recorded sample: `strip add --kind instrument --instrument drumfactory --sample <file.wav>` | one drum per strip: a kit is several strips |

## 3. Pulsar, section by section (the parameter prefixes)

| prefix | what it is | the values that matter |
|---|---|---|
| `osc1.` `osc2.` | the two oscillators | `wave` saw · pulse · triangle · sine; `octave` `semi` `fine`; `level`; `width` (pulse only); `unison` 1–7, `detune`, `blend` (centre vs sides), `spread` (stereo). `osc2.level` is 0 by default: raise it to hear it |
| `sub.` | under the oscillators | `level`, `octave` −1 · −2, `wave` sine · square, `noise` (a breath of air; 0.02–0.1) |
| `wt.` | the wavetable layer (off by default) | `on`, `table` basic · pulse · harmonics · formant · sync · fold · sample, `position` (where in the table), `posenv`, `level`, `voices` `detune` `spread`, its own `cutoff` `res` `env` |
| `filter.` | the voice's filter | `mode` lowpass 24 · lowpass 12 · bandpass 12 · highpass 12 · off; `cutoff`, `res`, `drive`, `env` (how far fenv moves it, octaves), `keytrack`, `velocity` |
| `fenv.` `amp.` | the filter's and the level's envelopes | `attack` `decay` `release` in ms, `sustain` 0 … 1 |
| `penv.` | pitch envelope | `amount` st, `decay` ms |
| `lfo.` | the wired LFO | `shape`, `rate` or `sync`, `fade` (ms before it arrives), and where it goes: `pitch` st, `cutoff` oct, `amp`, `width` |
| `lfo1.` `lfo2.` `lfo3.` | free LFOs for the matrix | `shape` sine · triangle · saw down · saw up · square · random · custom, `rate` Hz or `sync` to the beat (1/4, 1/8, 1/8T, 1/4D …). A custom curve is drawn in the full window |
| `env1.` `env2.` `env3.` | free envelopes for the matrix | ADSR, as above |
| `macro.1…4` | four hand knobs | they do nothing until a matrix slot uses `macro N` as its source |
| `mod1.` … `mod8.` | the matrix: eight wires | `source` none · lfo 1–3 · env 1–3 · macro 1–4 · mod wheel; `dest` (the destination's own name, e.g. `filter.cutoff`, `wt.position`, `osc1.detune`, `reverb.mix`); `amount` −1 … 1. Free a slot with `source=none`. Use the first slot whose source is none |
| `voice.` | how notes are played | `mode` poly · mono · legato, `glide` ms, `bend` st, `drift` (analog wander), `phase` free · reset (reset = every note identical: use it on a sub) |
| `vibrato.` | the mod wheel's vibrato | `depth` st, `rate` Hz |
| `volume` `velocity` | the device's level and how much velocity matters | |
| `dist.` `crush.` `vowel.` `fxfilter.` `comp.` `pump.` `phaser.` `flanger.` `chorus.` `delay.` `reverb.` `tone.` `width.` | the effect sections, in signal order | each has `on`; most have `mix` |

A choice whose name has a space is quoted: `set dv_1.filter.mode="lowpass 12"`, `set dv_1.mod1.source="lfo 1"`.

## 4. Recipes that work (start here, then move one value at a time)

```
# a wobble bass on dv_1
preset load dv_1 "Init"
set dv_1.osc1.wave=saw dv_1.osc1.octave=-1 dv_1.sub.level=0.6 dv_1.voice.mode=mono dv_1.voice.glide=40
set dv_1.filter.cutoff=400 dv_1.filter.res=0.35 dv_1.filter.drive=10
set dv_1.lfo1.shape=sine dv_1.lfo1.sync=1/8
set dv_1.mod1.source="lfo 1" dv_1.mod1.dest=filter.cutoff dv_1.mod1.amount=0.45

# a wide supersaw chord stab
set dv_1.osc1.unison=7 dv_1.osc1.detune=0.42 dv_1.osc1.blend=0.75 dv_1.osc2.level=0.5 dv_1.osc2.octave=1 dv_1.osc2.unison=7
set dv_1.amp.attack=5 dv_1.amp.release=350 dv_1.filter.cutoff=9000 dv_1.reverb.on=on dv_1.reverb.mix=0.2

# a pluck
set dv_1.filter.cutoff=700 dv_1.filter.env=3.5 dv_1.fenv.decay=160 dv_1.fenv.sustain=0 dv_1.amp.decay=300 dv_1.amp.sustain=0.15 dv_1.amp.release=250

# a soft pad
set dv_1.amp.attack=900 dv_1.amp.release=2200 dv_1.filter.cutoff=2500 dv_1.osc1.unison=5 dv_1.osc1.detune=0.3
set dv_1.chorus.on=on dv_1.chorus.mix=0.35 dv_1.reverb.on=on dv_1.reverb.mix=0.3 dv_1.reverb.decay=3500

# the chords pump with the beat (no kick needed)
set dv_1.pump.on=on dv_1.pump.rate=1/4 dv_1.pump.shape=pump dv_1.pump.depth=0.8
```

## 5. When the request is not a parameter

| the request | where it is |
|---|---|
| notes, melody, chords, rhythm | the pattern: `notes add <pt> "C4@0:1 …"`, `note move`, `pattern print <pt>` — and the melody skill |
| louder in the mix, panned, muted | the strip: `set <ch>.gain=`, `.pan=`, `.mute=` |
| a parameter that changes over time | inside Pulsar first: an LFO or an envelope through the matrix (§3). Across the song: an automation — `auto add --name … --min … --max …` makes the curve, a formula binds a number to it (`set <address>=<formula>`); read the API's automation commands before writing one |
| a second copy of an instrument to vary | `strip duplicate <ch>` (its rack with every value; `--with-clips` its clips too) |
| the whole song's loudness or tone | the master: `set project.masterGain=`; there is no master effect rack to fill — the effects are Pulsar's |
| a sound Pulsar cannot make after three honest tries | say so: it is a DSP-library task (`arstro.dsp.implement`), not a longer chain of knobs |

## 6. For whoever changes the code (not the song)

| to change | the file |
|---|---|
| what a Pulsar parameter is called, its range, default, group, page | `apps/solaris/instrument/pulsar/device/PulsarDevice.cpp` (`PulsarDevice`, `pulsarSlots`, `pulsarSpecs`; the analog voice's: `analogPart`) — the one description; Solaris, the plugin and the standalone read it |
| how the voice sounds (oscillators, unison, filter, envelopes) | `apps/solaris/instrument/pulsar/dsp/AnalogSynth.cpp` (math: `instrument/README.md` ## AnalogSynth) |
| an effect section | its class under `src/effects/`, `src/reverb/`, `src/equalizer/` (each README's `## Math`); Pulsar's order is the `chain` rank in `pulsarSlots()` (`instrument/pulsar/device/`) |
| the matrix, the LFOs, the layer | `PulsarDevice` in `apps/solaris/instrument/pulsar/device/PulsarDevice.cpp` (math: `instrument/pulsar/dsp/README.md` ## Pulsar, (P1)–(P7)) |
| a drum recipe, a new kind | `apps/solaris/instrument/drumfactory/dsp/DrumFactory.cpp` (`recipes()`, builders `kick/snare/clap/hat/perc`; math (D1)–(D9)) |
| a shipped Pulsar preset | `apps/solaris/instrument/pulsar/app/tools/make_presets.py` → `apps/solaris/presets/pulsar/*.slpreset` |
| Pulsar's face (the full window) | `apps/solaris/app/widgets/AnalogFace.cpp`, layout `FaceLayouts.h`, the deck `PulsarDeck.cpp` |
| Pulsar's compact touch layout | `apps/solaris/instrument/pulsar/app/PulsarCompact.cpp` (`kGroups`: which group is on which tab) |
| Drum Factory's window | `apps/solaris/instrument/drumfactory/DrumFactoryEditor.cpp` |
