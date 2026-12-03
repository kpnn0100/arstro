---
name: arstro.solaris.sound.design
description: Sound design in Solaris — how a track SOUNDS — on its two instruments, Pulsar (registry `pulsar`: a virtual-analog voice with supersaw unison, a wavetable layer, thirteen effect sections, three LFOs, three envelopes and a modulation matrix) and Drum Factory (`drumfactory`: one drawn or recipe drum per strip), judged by ear in the Sound Lab. Use it whenever a sound is about to be designed, chosen, changed or judged — "make the bass heavier", "brighter", "more punch", "add a wobble", "more reverb", "make it wider", a synth patch (supersaw, bass, reese, pluck, lead, pad, vocal chop, riser), drums, a mix balance, a drop — including when you are the agent inside the Solaris window driving the song through the `solaris_*` MCP tools: references/where-to-edit.md maps the user's words to the exact address to `set`. Also before writing any demo track's sounds, when the user asks for better sound, "sound design", "make it sound professional / clean / energetic / like Illenium, San Holo, Martin Garrix", and on `/arstro.solaris.sound.design` — even when sound is a small part of a bigger task. It holds the method, the where-to-edit map (references/where-to-edit.md), the older patch guide and research (references/analog-patches.md, research.md), the Sound Lab scripts (scripts/), and the approver's ledger (taste.md).
---

# arstro.solaris.sound.design

> **The user is the approver of the sound.** Their verdicts outrank everything here. **Read `taste.md` first, every
> time**: what they loved and rejected, in their words, and what it taught.

This skill was removed and remade on 2026-11-27, at the user's word: *"remove the skill, remake the skill for me — i'm
starting to think the problem is the synth, the synth limited you so you can not make good music … create me a synth
that replicate an analog synth, learn future bass online and make me a song that is good, energetic"*. The synth came
first (the DSP library's `AnalogSynth`, Solaris R-INST-13); this skill is how to use it.

The melody skill (`arstro.solaris.compose.melody`) owns the notes. This skill owns the sound: which instrument, which
patch, which register, which space, and how loud. **The sound lives in the DSP library** (`arstro.solaris.implement`
law 1): a sound the devices cannot make is a DSP task (`arstro.dsp.implement`), never a sample hidden in a script. The
first version of this skill spent a month turning knobs on a synth that could not do the job. If three honest tries at
a patch do not get there, say the INSTRUMENT is the limit, and fix the instrument.

## Where to edit — read this before touching a sound (2026-12-03)

**Solaris now has two instruments and no separate effects** (R-INST-16): **Pulsar** and **Drum Factory**. Everything
this file says below about the `analog` synth is true of Pulsar's voice (it is that synth inside Pulsar — the same
parameter names, `osc1.*`, `filter.*`, `amp.*` …); what it says about the Drum Machine, FM, the piano, the guitar, the
Sampler and `strip duck` is HISTORY — those are gone. A kick ducking a bass is now Pulsar's own `pump.*` section.

**`references/where-to-edit.md` is the map**: the signal path, a table from what the user says ("heavier", "brighter",
"wobble", "more space", "tighter kick") to the address to `set` and which way, every parameter group, recipes checked
against the grammar, and — for code changes — which file owns what. When the user prompts about a sound, find the row,
find the ids with `ls` / `show <dv>`, make the smallest change, say what you changed.

The lab scripts in `scripts/` were written for the removed instruments and are NOT yet converted: do not run them
expecting a render — ask the user before rewriting one.

## Inside Solaris — when the app itself started you

If the environment variable `SOLARIS_CONTROL` is set, you are the user's agent inside the Solaris window:
- work on the song that is open, through the `solaris_*` MCP tools; every line is one step of their undo. Do not
  `project new`, write into the skill folder, or render a batch;
- the user judges in their own window. Make ONE proposal, say what you made and where, let them play it; `undo` if
  they dislike it;
- **open `references/where-to-edit.md` first**: it tells you which address a request means;
- the method and the patch guide below still apply. You cannot hear: check with `show <id>` and
  `render --out <file.wav> --measure`, and say what you measured.

## 1. The method

1. **Read `taste.md`.**
2. **Know the section's job.** A verse makes room for the line that sings; a build makes the listener wait; a drop
   delivers. Energy is CONTRAST: the drop hits hard because the bar before it is nearly empty and the verse is thin.
3. **Choose the register first.** It decides more than any knob. The verse line B4–B5; the drop's top line C5–E6;
   chords filling down to C4; the mid bass an octave over the sub; the sub E1–D♯2; a bell E5–G6.
4. **One job and one place for every element**: its register, its width, its moment in the bar, its space.
5. **Start every patch from the analog synth** and from `references/analog-patches.md`. Reach for another
   instrument only for what an analog synth is not: drums (the Drum Machine), a bell (FM), keys (the piano, the
   guitar), an 808.
6. **Clean is subtraction**: no low end in anything but the kick and the sub; one room for the verse, a drier drop;
   drive only where a sound should growl.
7. **Measure, then let the user hear.** Levels by the levelling pass (§3); sections by loudness; the kick by its hit
   over the mix. A measure is trusted only after it has agreed with a verdict.

## 2. What makes it sound professional

- **The supersaw is free-running unison.** Seven voices an oscillator, random phases, the JP-8000's detune law,
  centre and sides blended, a second stack an octave up, a breath of noise. The old synth started its voices in
  phase: a click and a comb. Detune 0.35–0.5 for chords (wider smears the pitch), blend 0.7–0.8.
- **The kick and the bass are one event.** Every drop kick strikes a bass note; the kick ducks the sub and the mid
  bass (`strip duck`, release 70 ms) so the punch comes first. The sub is a sine from phase zero (`voice.phase=reset`),
  so every note has the same weight.
- **The chords pump**: ducked 10 dB by the kick (release 130 ms), 3 dB by the snare.
- **Movement is in the synth**: a pitch envelope for the rise into a stab, an LFO with a fade-in for a late vibrato,
  an LFO on the beat for a sway, the filter envelope for a pluck. Not a gate after it, not a lane drawn by hand.
- **The mix is set by faders, measured**; the limiter is a ceiling. The drop's loudness stands 4–7 LU over the verse's.

## 3. The tools — `scripts/`

| script | what it does |
|---|---|
| `festival.py --out ~/Music/Solaris/sound-lab/festival-NNN --kick <kick.wav> [--check]` | **a whole song on Pulsar and Drum Factory** (2026-12-03 — the only script here that runs on today's instruments): the form in `SECTIONS`, the mood in `UNITS`, the melodies (`DROP_MEL`, `VERSE_1` …), every patch in `SYNTHS` (Pulsar's own parameter names), the drums in `DRUMS` (Drum Factory recipes by name; the kick a sample). Writes the solaris-cc script, builds `<name>.slp` (open it in Solaris: a strip a sound, a clip a section, markers), levels every strip by its stem to `TARGETS`, sets the master so the true peak is −1 dBTP, renders WAV and MP3, and — because Solaris has no limiter now — a copy mastered outside it, named `-mastered`. `--check`: the writing only. About five minutes |
| `futurebass.py --check` | the writing, checked before rendering: chord tones on strong notes, registers, surprise, hook/counter collisions |
| `futurebass.py --out ~/Music/Solaris/sound-lab/songs-NNN [--songs a,b] [--stems] [--quick]` | each song in `SONGS` (intro, verse, build, drop, break, build, bigger drop, outro): writes the solaris-cc script, renders, LEVELS (every element measured alone, its fader set to `TARGETS`, rendered again), and measures into `batch.json`. The song and every element alone as MP3. Slow: the analog synth runs hundreds of oscillators at twice the rate — allow minutes a song |
| `drops.py --out ~/Music/Solaris/sound-lab/drops-NNN --kick <kick.wav> [--only 1,3]` | **the bare drop**, to judge the SAW and the BASS alone: one piece of music (Em · C · G · D, 16 bars, half time), a kick SAMPLE (the Sampler, one-shot), a trap snare, a saw that strikes its chord with every kick, holds flat and stops at the snare, a bass with it — and `OPTIONS`, five saw and bass designs. Levelled to `TARGETS`; every element alone for the lab. Seconds an option. Start here before a whole song (taste.md lesson 10). `--moods [--design 808]`: one design, the five chord sets in `MOODS` (ninths, sus chords, a borrowed iv, a walking bass) on the sparser pattern — kick on 1, 4, 6, snare on 3, 7 of two bars. `--melody`: a lead over the loved moods (`MELODIES`, written in order; `melody_fit` and the melody skill's surprise check them). `--leads`: one melody and mood, the five lead SOUNDS in `LEADS` (layers on a Lead bus: a pulse stack, a tuning wobble, a vowel voice, a clipped mono, a bell over saws). `--calls`: the loved lead and a pluck (`PLUCKS`) in call and response — `CALLS`, two lines written over the same units. `--plucks`: the first of `CALLS` with the five clean, thick plucks in `THICK`. `--lfo`: the future bass drop as the user has shaped it (taste.md lessons 23–25) — the chord saw's LEVEL faded in a straight line every eighth note by the synth's falling `saw` LFO (`SAW_LFOS`, the filter still; clipped and bit-crushed), the lead heavier (`WEIGHT`) and sounding only with the chords, a thick pluck on the melody, a bass that is a driven, clipped saw and square (`HEAVY`) over the 808 as sub, and a mood and simple melody per option (`LFO_SONGS`) |
| `dubstep.py --out ~/Music/Solaris/sound-lab/dubstep-NNN --kick <kick.wav> [--only 1,3]` | **the melodic dubstep drop**, to the user's specification (taste.md lesson 19): kick 1 and 3, a HARD snare 2 and 4, the approved supersaw from kick to snare, an 8-bit pluck arp (a crushed square) running the chord in sixteenths, a heavy bass (808 + a driven saw-and-square — no wobble, no LFO), a heavy lead (the Glass stack with an octave below) on an emotional melody. `SONGS`: five songs, each its own key, tempo, progression, arp and simple melody whose last bar of every eight is a slow run; `GRIDS`: the slow count and the fast one |
| `lab.py [--port 8788]` | the Sound Lab: the melody skill's lab server on `~/Music/Solaris/sound-lab`, verdicts into THIS skill's `data/judgments.jsonl`. A card a song: sections on a timeline (click to jump), the song or any element alone, the recipes, the measures, five verdicts and a note |

A new song is a `SONGS` entry (key, tempo, chords, melodies written in order, a small design). A new genre is a new
script beside `futurebass.py` (as `dubstep.py` is, built on `drops.py`'s approved parts).

## 4. The loop — the user approves

1. Make a batch (the next `songs-NNN`), steered by `taste.md`.
2. Serve the lab (`lab.py`, in the background); give the user the URL.
3. Take their verdicts (page, or chat → `POST /api/verdict`).
4. Learn: the batch's entry in `taste.md` — counts, the user's words, the lesson. A lesson that is a rule changes the
   patch in `futurebass.py` AND `references/analog-patches.md`.
5. **Before changing a number, ask what the complaint is about.** "The bell is not good", twice, was its design (an
   inharmonic ratio, a detuned partial, an octave too high), not its EQ. "The sound design is nowhere near
   acceptable" was the instrument.
6. Commit the ledger, the data and the patches (named files only).

## 5. Failure modes already paid for

- **A whole song before its two sounds were right**: songs-002 was 2:25 of arrangement around a bass the user called
  the worst and a kick that did not punch. Get the kick, the bass and the saw approved bare (`drops.py`) first.
- **A synthesized kick when a good sample exists**: use the user's kick pack (ask where it is; never commit it).

- **Polishing a weak instrument** (a month, three batches, verdicts stuck at "okay").
- **An octave too high**: thin and piercing; no patch fixes a wrong register.
- **Answering a word with more of everything**: "sharp" → boosts, "hard" → 18 dB of drive, "punchy" → saturation;
  the sum was harsh, and the user then asked for clean. Make the smallest change that moves the measure.
- **A limiter doing the mix**; **30-second clips** that never show a drop lifting off its verse.
- **A duck that never lets go**: `strip duck`'s default half-beat release holds the bass down 600 ms. Set 70 ms.
- **Quiet drums, quiet guitar** at the same volume as a synth (10–20 LU): the levelling pass exists for this.
- **A measure that does not track the ear**: check it against a verdict before trusting it.
- **A scratch path too long for a unix socket** fails `solaris_control`, not your change.

## References

- `references/where-to-edit.md` — **the user's words → the address to set**, Pulsar's sections, Drum Factory, recipes,
  and which source file owns what.
- `references/analog-patches.md` — the analog synth's controls in a sound designer's terms, and every patch.
- `references/research.md` — what the synth and the genre were learned from, with sources.
- `taste.md` — the approver's verdicts and the lessons; read first.
- The synth's math: `core/DigitalSignalProcessing/src/instrument/README.md` ## AnalogSynth.
