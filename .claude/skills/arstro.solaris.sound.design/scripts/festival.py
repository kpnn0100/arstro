#!/usr/bin/env python3
"""A festival future bass SONG on Solaris's two instruments — Pulsar and Drum Factory (R-INST-16).

The user (2026-12-03): "now the instrument is ready, make me a festival future bass track like trap nation style,
following san holo, illenium, make it precisely". Every choice here is one the taste ledger (../taste.md) already
made, carried from the old instruments to Pulsar:

  the mood          Longing — Em9 · Cmaj7#11 · Am9 · B7sus4 -> B7 (loved, lesson 14); E minor, 150, half time
  the drop's drums  two bars: kick on 1, 4, 6 · snare on 3, 7 (lesson 13); the user's kick SAMPLE (lesson 11)
  the chord saw     strikes with every kick, stops at the snare (lesson 10); its LEVEL fades in a straight line every
                    eighth note — Pulsar's falling `saw` LFO on the level, the filter still; clipped and half-crushed
                    (lessons 23–25)
  the bass          a driven, clipped saw and square, the 808 as the sub under it (lessons 12, 25)
  the lead          the Glass stack with an octave below, sounding only with the chords (lessons 17, 25)
  the melody        simple — three long notes a unit, one rhythm — on a clean thick pluck; the last bar of every eight
                    a slow run, quarter notes, the snare filling in eighths, the chord stabbing once more (18, 20–22)
  the verse         soft: a pad, a deep ambient reese, a vowel voice singing the line (lessons 2–4); no bell (5)
  the form          intro · verse · build · drop · break · build · bigger drop · outro; the bar before a drop nearly empty

It writes a solaris-cc script, builds the song (`<out>/<name>.slp` — open it in Solaris), LEVELS it (every strip's stem
measured alone on the section it matters in, its fader set to `TARGETS`), renders the mix, and measures.

    festival.py --out ~/Music/Solaris/sound-lab/festival-001 --kick ~/Music/Solaris/sound-lab/kicks/ELX_BTD_kick_trap.wav
"""
import argparse, json, os, re, shlex, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
BPM = 150
BAR = 4

# ── the form ─────────────────────────────────────────────────────────────────────────────────────
SECTIONS = [("Intro", 8), ("Verse", 16), ("Build", 8), ("Drop", 16), ("Break", 8), ("Build 2", 8), ("Drop 2", 16), ("Outro", 8)]
START = {}
_b = 0
for _n, _bars in SECTIONS:
    START[_n] = _b * BAR
    _b += _bars
SONG_BEATS = _b * BAR
LENGTH = {n: bars * BAR for n, bars in SECTIONS}

# ── the mood: Longing. A unit is two bars; its three voicings are the three hits (beats 0, 3, 5) ───
UNITS = [
    dict(name="Em9", hits=["E3 B3 D4 F#4 B4 G5", "E3 B3 D4 F#4 B4 G5", "E3 B3 D4 F#4 B4 F#5"], bass="E1"),
    dict(name="Cmaj7#11", hits=["C3 G3 B3 E4 F#4 B4 G5", "C3 G3 B3 E4 F#4 B4 G5", "C3 G3 B3 E4 F#4 B4 E5"], bass="C2"),
    dict(name="Am9", hits=["A2 E3 G3 C4 E4 B4 E5", "A2 E3 G3 C4 E4 B4 E5", "A2 E3 G3 C4 E4 B4 C5"], bass="A1"),
    dict(name="B7sus4 -> B7", hits=["B2 A3 E4 F#4 B4 E5", "B2 A3 E4 F#4 B4 E5", "B2 A3 D#4 F#4 B4 D#5"], bass="B1"),
]
HOME = dict(name="Em9", hits=["E3 B3 D4 F#4 B4 G5"] * 3, bass="E1")
HITS = [(0.0, 2.0), (3.0, 5.0), (5.0, 6.0)]          # kick to snare, kick to kick, kick to snare
KICK_AT, SNARE_AT = [0.0, 3.0, 5.0], [2.0, 6.0]

# ── the melodies (beats: note:length; a unit is 8 beats). Simple: one rhythm, chord notes, steps and thirds ──
DROP_MEL = ["B5:3 A5:1 G5:4", "B5:3 A5:1 G5:4", "C6:3 B5:1 A5:4", "B5:3 A5:1 F#5:1 A5:1 B5:1 D#6:1"]   # the run: the last bar, in quarters
DROP_LAST = "B5:3 A5:1 F#5:1 B5:1 D#6:1 F#6:1"                                                          # … the second time, up to the leading tone's fifth
VERSE_1 = ["B4:3 A4:1 G4:4", "B4:3 A4:1 G4:4", "C5:3 B4:1 A4:4", "B4:3 A4:1 F#4:4"]                      # the hook, an octave down, sung
VERSE_2 = ["E5:3 D5:1 B4:4", "E5:3 D5:1 B4:2 G4:2", "E5:3 C5:1 A4:4", "F#5:3 E5:2 D#5:3"]                # it reaches a fourth higher; D# as the B7 lands
INTRO_MEL = [None, None, "C6:3 B5:1 A5:4", "B5:3 A5:1 F#5:4"]                                           # the hook, teased
OUTRO_MEL = ["E6:3 D6:1 B5:4", "B5:3 A5:1 G5:4", "A5:3 F#5:1 D#5:4", "E5:8"]                            # home first, and home last: held
OUTRO_UNITS = [UNITS[0], UNITS[1], UNITS[3], HOME]                                                     # V7 -> i to end (melody lesson 8)

NOTE = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}


def midi(name):
    m = re.fullmatch(r"([A-G])([#b]?)(-?\d)", name)
    return NOTE[m.group(1)] + {"#": 1, "b": -1, "": 0}[m.group(2)] + 12 * (int(m.group(3)) + 1)


def name_of(n):
    return ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"][n % 12] + str(n // 12 - 1)


def line(mel):
    """'B5:3 A5:1' -> [(pitch, start, length)] from beat 0."""
    out, t = [], 0.0
    for tok in mel.split():
        p, l = tok.split(":")
        out.append((p, t, float(l)))
        t += float(l)
    return out


# ── the sounds ───────────────────────────────────────────────────────────────────────────────────
FLAT = {"amp.attack": 1, "amp.decay": 0, "amp.sustain": 1, "amp.release": 30, "velocity": 0, "voice.glide": 0}
SUPERSAW = {"osc1.wave": "saw", "osc1.unison": 7, "osc1.detune": 0.5, "osc1.blend": 0.85, "osc1.spread": 1, "osc1.level": 0.75,
            "osc2.wave": "saw", "osc2.octave": 1, "osc2.unison": 7, "osc2.detune": 0.55, "osc2.blend": 0.85, "osc2.spread": 1,
            "osc2.level": 0.6, "voice.drift": 0.25}
THICK = {"osc1.wave": "saw", "osc1.unison": 7, "osc1.detune": 0.3, "osc1.blend": 0.7, "osc1.spread": 0.9, "osc1.level": 0.8,
         "osc2.wave": "saw", "osc2.unison": 7, "osc2.detune": 0.3, "osc2.blend": 0.7, "osc2.spread": 0.9, "osc2.octave": 1,
         "osc2.level": 0.4, "filter.mode": '"lowpass 12"', "filter.cutoff": 3800, "filter.res": 0, "filter.env": 1.4,
         "filter.keytrack": 0.6, "fenv.attack": 0, "fenv.decay": 260, "fenv.sustain": 0, "fenv.release": 200, "amp.attack": 1,
         "amp.decay": 480, "amp.sustain": 0, "amp.release": 300, "voice.mode": "poly", "voice.drift": 0.1, "velocity": 0.3}
ECHO = 60000.0 / BPM * 0.75      # a dotted eighth, ms

SYNTHS = [
    # (name, patch, what it is)
    ("Saw", dict(SUPERSAW, **FLAT, **{
        "filter.mode": '"lowpass 24"', "filter.cutoff": 6500, "filter.res": 0.05, "filter.keytrack": 0.3,
        "lfo.shape": "saw", "lfo.sync": '"1/8"', "lfo.fade": 0, "lfo.amp": 0.85, "lfo.cutoff": 0, "lfo.pitch": 0,
        "dist.on": "on", "dist.drive": 3, "dist.tone": 9000, "dist.level": -5,
        "crush.on": "on", "crush.bits": 9, "crush.rate": 16000, "crush.mix": 0.5,
        "reverb.on": "on", "reverb.mix": 0.1, "reverb.decay": 900, "width.on": "on", "width.width": 150, "volume": -10}),
     "the chord saw: 7 + 7 saws, its level falling in a straight line every eighth, clipped and half-crushed"),
    ("Lead", {
        "osc1.wave": "saw", "osc1.unison": 7, "osc1.detune": 0.3, "osc1.blend": 0.6, "osc1.spread": 0.7, "osc1.level": 0.8,
        "osc2.wave": "pulse", "osc2.width": 0.35, "osc2.unison": 3, "osc2.detune": 0.2, "osc2.spread": 0.5, "osc2.level": 0.45,
        "sub.level": 0.5, "sub.wave": "square", "sub.octave": -1, "sub.noise": 0.05,
        "filter.mode": '"lowpass 24"', "filter.cutoff": 2400, "filter.res": 0.22, "filter.env": 2.2, "filter.keytrack": 0.5,
        "filter.drive": 8, "fenv.attack": 4, "fenv.decay": 420, "fenv.sustain": 0.45, "fenv.release": 200,
        "lfo.shape": "saw", "lfo.sync": '"1/8"', "lfo.fade": 0, "lfo.cutoff": 0.3, "lfo.amp": 0.7,
        "voice.mode": "mono", "voice.glide": 0, "amp.attack": 3, "amp.decay": 0, "amp.sustain": 1, "amp.release": 60, "velocity": 0,
        "reverb.on": "on", "reverb.mix": 0.14, "reverb.decay": 1400, "volume": -10},
     "the Glass stack — saws, pulses, a square an octave below — only while the chords sound, on the same falling eighth"),
    ("Pluck", dict(THICK, **{
        "delay.on": "on", "delay.time": ECHO, "delay.feedback": 0.35, "delay.tone": 3500, "delay.mix": 0.22,
        # its attack shaved (a gentle clip, the tone left open): fourteen saws striking at once peak 9 dB over their body,
        # and that peak, not the body, is what a mix with no limiter has to make room for
        "dist.on": "on", "dist.drive": 2.5, "dist.tone": 14000, "dist.level": -6,
        "reverb.on": "on", "reverb.mix": 0.18, "reverb.decay": 1800, "volume": -4}),
     "the melody: a clean thick supersaw pluck, a dotted-eighth echo"),
    ("Bass", {
        "osc1.wave": "saw", "osc1.unison": 1, "osc1.level": 0.8, "osc2.wave": "pulse", "osc2.width": 0.5, "osc2.unison": 1,
        "osc2.level": 0.8, "sub.level": 0, "filter.mode": '"lowpass 24"', "filter.cutoff": 1300, "filter.res": 0.15,
        "filter.drive": 20, "filter.env": 1.6, "filter.keytrack": 0.3, "fenv.attack": 0, "fenv.decay": 320, "fenv.sustain": 0.4,
        "fenv.release": 80, "amp.attack": 18, "amp.decay": 0, "amp.sustain": 1, "amp.release": 40, "velocity": 0,
        "voice.mode": "mono", "voice.glide": 0, "voice.phase": "reset", "voice.drift": 0,
        "dist.on": "on", "dist.drive": 6, "dist.tone": 4000, "dist.level": -9, "volume": -8},
     "the bass's voice: a saw and a square through a driven ladder, clipped; it speaks 18 ms after the kick, so the punch is first"),
    ("Sub", {
        "osc1.wave": "sine", "osc1.level": 1, "osc2.level": 0, "filter.mode": "off", "penv.amount": 5, "penv.decay": 18,
        "amp.attack": 30, "amp.decay": 1800, "amp.sustain": 0.7, "amp.release": 40, "velocity": 0,
        "voice.mode": "mono", "voice.glide": 0, "voice.phase": "reset", "voice.drift": 0,
        "dist.on": "on", "dist.drive": 2.2, "dist.tone": 1800, "dist.level": -3, "volume": -8},
     "the 808: a sine with a 5-semitone thump, driven a little so it is heard on small speakers; in under the kick over 30 ms"),
    ("Answer", dict(THICK, **{
        "filter.cutoff": 5200, "amp.decay": 360, "delay.on": "on", "delay.time": ECHO, "delay.feedback": 0.45, "delay.tone": 4500,
        "delay.mix": 0.32, "reverb.on": "on", "reverb.mix": 0.25, "reverb.decay": 2200, "width.on": "on", "width.width": 150,
        "volume": -6}),
     "the second drop's answer: the pluck an octave up, in the gap after the second snare"),
    ("Pad", {
        "osc1.wave": "saw", "osc1.unison": 5, "osc1.detune": 0.3, "osc1.blend": 0.6, "osc1.spread": 0.9, "osc1.level": 0.7,
        "osc2.wave": "triangle", "osc2.level": 0.4, "sub.noise": 0.03, "filter.mode": '"lowpass 24"', "filter.cutoff": 1900,
        "filter.res": 0.05, "amp.attack": 700, "amp.decay": 0, "amp.sustain": 1, "amp.release": 1800, "voice.drift": 0.25,
        "velocity": 0.2, "mod1.source": '"mod wheel"', "mod1.dest": "filter.cutoff", "mod1.amount": -0.42,
        "chorus.on": "on", "chorus.mix": 0.35, "reverb.on": "on", "reverb.mix": 0.4, "reverb.decay": 4000, "reverb.size": 200,
        "width.on": "on", "width.width": 140, "volume": -14},
     "the verse's bed: soft saws and a triangle, slow, in a long room; its filter on the wheel for the intro and outro"),
    ("Keys", dict(THICK, **{
        "filter.cutoff": 1500, "filter.env": 1.8, "osc2.level": 0.25, "amp.decay": 380, "velocity": 0.5,
        "delay.on": "on", "delay.time": ECHO, "delay.feedback": 0.4, "delay.tone": 3000, "delay.mix": 0.28,
        "reverb.on": "on", "reverb.mix": 0.3, "reverb.decay": 2400, "volume": -8}),
     "the soft pluck: the chord in eighths under the verse, and the hook teased in the intro"),
    ("Vox", {
        "osc1.wave": "saw", "osc1.unison": 3, "osc1.detune": 0.15, "osc1.level": 0.7, "osc2.wave": "pulse", "osc2.width": 0.3,
        "osc2.level": 0.4, "filter.mode": '"lowpass 24"', "filter.cutoff": 3500, "filter.res": 0.1,
        "vowel.on": "on", "vowel.vowel": 0, "vowel.resonance": 1.6, "vowel.mix": 0.9,
        "mod1.source": '"mod wheel"', "mod1.dest": "vowel.vowel", "mod1.amount": 0.5,
        "voice.mode": "legato", "voice.glide": 70, "amp.attack": 25, "amp.decay": 0, "amp.sustain": 1, "amp.release": 250,
        "lfo.shape": "sine", "lfo.rate": 5.5, "lfo.fade": 350, "lfo.pitch": 0.18, "velocity": 0.3,
        "chorus.on": "on", "chorus.mix": 0.2, "delay.on": "on", "delay.time": 60000.0 / BPM, "delay.feedback": 0.3,
        "delay.mix": 0.18, "reverb.on": "on", "reverb.mix": 0.32, "reverb.decay": 2600, "volume": -12},
     "the verse's voice: saws and a pulse through the vowel filter — AH on held notes, EE on quick ones — sliding, a late vibrato"),
    ("Reese", {
        "osc1.wave": "saw", "osc1.fine": -9, "osc1.level": 0.8, "osc2.wave": "saw", "osc2.fine": 9, "osc2.level": 0.8,
        "sub.level": 0.5, "sub.wave": "sine", "sub.octave": -1, "filter.mode": '"lowpass 24"', "filter.cutoff": 320,
        "filter.res": 0.1, "filter.keytrack": 0.2, "lfo.shape": "sine", "lfo.rate": 0.15, "lfo.cutoff": 0.5,
        "voice.mode": "legato", "voice.glide": 60, "amp.attack": 120, "amp.decay": 0, "amp.sustain": 1, "amp.release": 900,
        "velocity": 0, "chorus.on": "on", "chorus.mix": 0.2, "reverb.on": "on", "reverb.mix": 0.3, "reverb.decay": 3500,
        "volume": -12},
     "the verse's bass: two saws beating, a sine below, dark, breathing slowly, in a room — deep and ambient"),
    ("Build", dict(SUPERSAW, **{
        "filter.mode": '"lowpass 24"', "filter.cutoff": 280, "filter.res": 0.15, "amp.attack": 10, "amp.decay": 0,
        "amp.sustain": 1, "amp.release": 200, "velocity": 0, "mod1.source": '"mod wheel"', "mod1.dest": "filter.cutoff",
        "mod1.amount": 0.6, "pump.on": "on", "pump.rate": "1/4", "pump.shape": "pump", "pump.depth": 0.55,
        "reverb.on": "on", "reverb.mix": 0.2, "reverb.decay": 1800, "width.on": "on", "width.width": 140, "volume": -12}),
     "the build: the supersaw held, pumping on the beat, its filter opened by the wheel over the eight bars"),
    ("Riser", None, "the last four bars of a build: noise and saws rising (the preset FX Uplifter)"),
]
DRUMS = [
    # (name, recipe or None for the kick sample, what it is)
    ("Kick", None, "the user's kick sample"),
    ("Snare", "Festival Snare", "the drop's snare"),
    ("Clap", "Clap Big", "under every snare"),
    ("Hat", "Closed Trap", "eighths, and sixteenth rolls into the snares"),
    ("Open Hat", "Open Trap", "the off-beats"),
    ("Crash", "Crash", "every eight bars of a drop"),
    ("Impact", "Sub Boom", "a drop's first beat"),
    ("Rim", "Sidestick", "the verse's back-beat"),
    ("Shaker", "Shaker", "the verse's and the second drop's sixteenths"),
    ("Tom", "808 Tom Low", "the fill before a loop comes round"),
]
DRUM_NOTE = 60                    # every drawn drum is tuned to C4 and played there: as drawn
KICK_NOTE = 33                    # the sample's own root

# LUFS of each strip ALONE, measured over the section named (the ledger's targets; the verse 5–7 LU under the drop)
TARGETS = {
    "Kick": (-11.0, "Drop"), "Snare": (-15.5, "Drop"), "Clap": (-21.0, "Drop"), "Hat": (-25.0, "Drop"), "Open Hat": (-27.0, "Drop"),
    "Crash": (-24.0, "Drop"), "Impact": (-20.0, "Drop"), "Tom": (-26.0, "Drop"), "Shaker": (-30.0, "Drop 2"), "Rim": (-27.0, "Verse"),
    "Saw": (-14.5, "Drop"), "Lead": (-15.5, "Drop"), "Pluck": (-17.0, "Drop"), "Bass": (-13.7, "Drop"), "Sub": (-18.7, "Drop"),
    "Answer": (-21.0, "Drop 2"), "Pad": (-22.0, "Verse"), "Keys": (-23.0, "Verse"), "Vox": (-18.0, "Verse"), "Reese": (-21.0, "Verse"),
    "Build": (-17.0, "Build"), "Riser": (-21.0, "Build"),
}


# ── the writing: notes per strip per section ─────────────────────────────────────────────────────
class Song:
    def __init__(self):
        self.notes = {}       # (strip, section) -> [(pitch, beat, length, vel)]
        self.expr = {}        # (strip, section) -> [(beat, value)] of the mod wheel

    def add(self, strip, section, pitch, at, length, vel=100):
        self.notes.setdefault((strip, section), []).append((pitch if isinstance(pitch, str) else name_of(pitch), at, length, vel))

    def wheel(self, strip, section, at, value):
        self.expr.setdefault((strip, section), []).append((at, value))


def write_drop(s, sec, second):
    for p in range(2):
        for u, unit in enumerate(UNITS):
            base = (p * 4 + u) * 8.0
            ending = u == 3                       # the last two bars of every eight: the loop's ending
            hits = [(a, b, unit["hits"][k]) for k, (a, b) in enumerate(HITS)]
            if ending: hits.append((7.0, 7.5, unit["hits"][2]))          # the chord stabs once more
            mel = line(DROP_LAST if (ending and p == 1) else DROP_MEL[u])
            for a, b, voicing in hits:
                for n in voicing.split(): s.add("Saw", sec, n, base + a, b - a - 0.02)
                root = midi(unit["bass"])
                s.add("Sub", sec, root, base + a, b - a - 0.02)
                s.add("Bass", sec, root + 12, base + a, b - a - 0.02)
                s.add("Kick", sec, KICK_NOTE, base + a, 0.5, 127)
                # the lead: the melody's note, only while the chord sounds
                for pitch, t, l in mel:
                    lo, hi = max(a, t), min(b, t + l)
                    if hi - lo > 0.05: s.add("Lead", sec, pitch, base + lo, hi - lo - 0.02)
            for pitch, t, l in mel: s.add("Pluck", sec, pitch, base + t, l - 0.02, 108)
            for t in SNARE_AT:
                s.add("Snare", sec, DRUM_NOTE, base + t, 0.5, 124)
                s.add("Clap", sec, DRUM_NOTE, base + t, 0.5, 110)
            if ending:
                for k, t in enumerate([6.5, 7.0, 7.5]): s.add("Snare", sec, DRUM_NOTE, base + t, 0.25, 88 + 14 * k)   # the fill, in eighths
                for k, t in enumerate([4.5, 6.75, 7.25, 7.75]): s.add("Tom", sec, DRUM_NOTE - 2 * k, base + t, 0.25, 96)
            # a lot of percussion between: eighths, a sixteenth roll into each snare, the off-beat open hat
            for k in range(16):
                t = k * 0.5
                s.add("Hat", sec, DRUM_NOTE, base + t, 0.2, 84 if k % 2 == 0 else 58)
            for t, v in [(1.25, 44), (1.75, 62), (5.25, 44), (5.75, 62)]: s.add("Hat", sec, DRUM_NOTE, base + t, 0.2, v)
            if not ending:
                for k, t in enumerate([7.0, 7 + 1 / 3.0, 7 + 2 / 3.0]): s.add("Hat", sec, DRUM_NOTE, base + t + 0.001 * k, 0.15, 50 + 10 * k)
            for t in [2.5, 4.5, 6.5]: s.add("Open Hat", sec, DRUM_NOTE, base + t, 0.4, 80)
            if u == 0:
                s.add("Crash", sec, DRUM_NOTE, base, 4.0, 112)
                if p == 0: s.add("Impact", sec, DRUM_NOTE, base, 4.0, 120)
            if second:
                for k in range(32): s.add("Shaker", sec, DRUM_NOTE, base + k * 0.25, 0.12, 62 if k % 4 == 0 else 40)
                if not ending:
                    # the answer, in the gap after the second snare: three notes of the chord, an octave up
                    top = [midi(n) for n in unit["hits"][2].split()][-3:]
                    for k, n in enumerate(top): s.add("Answer", sec, n + 12, base + 6.5 + 0.5 * k, 0.45, 84 + 8 * k)


def write_soft(s, sec, units, voice, keys, beat, hold_all=False):
    """A verse-like section: the pad and the reese under a sung line; `keys`: the soft pluck runs the chord; `beat`: a light beat."""
    for u, unit in enumerate(units):
        base = u * 8.0
        first = unit["hits"][0].split()[:5]
        if unit["hits"][2] != unit["hits"][0] and not hold_all:
            for n in first: s.add("Pad", sec, n, base, 4.98)
            for n in unit["hits"][2].split()[:5]: s.add("Pad", sec, n, base + 5.0, 2.98)   # the chord resolves on the third hit
        else:
            for n in first: s.add("Pad", sec, n, base, 7.98)
        s.add("Reese", sec, midi(unit["bass"]) + 12, base, 7.98)
        if voice and voice[u]:
            for pitch, t, l in line(voice[u]):
                s.add("Vox", sec, pitch, base + t, l + (0.03 if t + l < 8 else -0.05), 96)   # legato: each note into the next
                s.wheel("Vox", sec, base + t, 0.0 if l >= 2 else 1.0)                        # AH held, EE passing
        if keys:
            tones = [midi(n) for n in unit["hits"][0].split()][1:]
            order = [0, 2, 3, 1, 4, 3, 2, 3, 0, 2, 3, 1, 4, 3, 2, 1]
            for k in range(16):
                s.add("Keys", sec, tones[order[k] % len(tones)], base + k * 0.5, 0.45, 70 if k % 4 == 0 else 52)
        if beat:
            for t in [0.0, 3.0]: s.add("Kick", sec, KICK_NOTE, base + t, 0.5, 92)
            for t in SNARE_AT: s.add("Rim", sec, DRUM_NOTE, base + t, 0.3, 96)
            for k in range(16): s.add("Hat", sec, DRUM_NOTE, base + k * 0.5, 0.2, 52 if k % 2 == 0 else 36)
            for k in range(32): s.add("Shaker", sec, DRUM_NOTE, base + k * 0.25, 0.12, 50 if k % 4 == 2 else 30)


def write_build(s, sec):
    for u, unit in enumerate(UNITS):
        base = u * 8.0
        for bar in range(2):
            end = 3.95 if not (u == 3 and bar == 1) else 1.95        # the last two beats: nearly nothing
            for n in unit["hits"][0 if bar == 0 else 2].split()[1:]: s.add("Build", sec, n, base + bar * 4, end)
    s.wheel("Build", sec, 0.0, 0.0)
    s.wheel("Build", sec, 28.0, 1.0)
    for k in range(16): s.add("Kick", sec, KICK_NOTE, k * 1.0, 0.5, 104)                       # four on the floor, then it leaves
    for k in range(16): s.add("Snare", sec, DRUM_NOTE, k * 1.0, 0.25, 56 + 2 * k)              # the roll: quarters …
    for k in range(16): s.add("Snare", sec, DRUM_NOTE, 16 + k * 0.5, 0.25, 84 + 2 * k)         # … eighths …
    for k in range(24): s.add("Snare", sec, DRUM_NOTE, 24 + k * 0.25, 0.2, 100 + k)            # … sixteenths, to the edge of the gap
    for k in range(24): s.add("Clap", sec, DRUM_NOTE, 24 + k * 0.25, 0.2, 80 + k)
    s.add("Riser", sec, "E5", 16.0, 13.9, 110)
    for k, (n, t) in enumerate([("F#5", 30.5), ("A5", 31.0), ("B5", 31.5)]): s.add("Pluck", sec, n, t, 0.45, 82 + 10 * k)  # the pickup, alone


def write(second_drop_bigger=True):
    s = Song()
    # intro: the pad opening, the hook teased
    write_soft(s, "Intro", UNITS, None, False, False)
    s.wheel("Pad", "Intro", 0.0, 1.0)
    s.wheel("Pad", "Intro", 30.0, 0.0)
    for u, mel in enumerate(INTRO_MEL):
        if mel:
            for pitch, t, l in line(mel): s.add("Keys", "Intro", pitch, u * 8.0 + t, l - 0.02, 80)
    # verse: twice round — the line, then the line reaching higher over the soft pluck and a light beat
    v = Song()
    write_soft(v, "Verse", UNITS, VERSE_1, False, False)
    w = Song()
    write_soft(w, "Verse", UNITS, VERSE_2, True, True)
    for src, off in [(v, 0.0), (w, 32.0)]:
        for (strip, sec), notes in src.notes.items():
            for p, t, l, vel in notes: s.add(strip, sec, p, t + off, l, vel)
        for (strip, sec), pts in src.expr.items():
            for t, val in pts: s.wheel(strip, sec, t + off, val)
    write_build(s, "Build")
    write_drop(s, "Drop", False)
    write_soft(s, "Break", UNITS, VERSE_1, True, False)
    write_build(s, "Build 2")
    write_drop(s, "Drop 2", second_drop_bigger)
    # outro: home — the pad closing, the hook once more, V7 -> i, the tonic held
    write_soft(s, "Outro", OUTRO_UNITS, None, False, False, hold_all=False)
    s.wheel("Pad", "Outro", 0.0, 0.0)
    s.wheel("Pad", "Outro", 30.0, 0.8)
    for u, mel in enumerate(OUTRO_MEL):
        for pitch, t, l in line(mel): s.add("Keys", "Outro", pitch, u * 8.0 + t, l - 0.02, 84)
    s.add("Impact", "Outro", DRUM_NOTE, 0.0, 4.0, 110)
    s.add("Crash", "Outro", DRUM_NOTE, 0.0, 4.0, 100)
    return s


def melody_fit():
    """The share of long melody notes (2 beats or more) that are notes of the chord under them."""
    ok = n = 0
    for mels in (DROP_MEL, [DROP_MEL[0], DROP_MEL[1], DROP_MEL[2], DROP_LAST], VERSE_1, VERSE_2):
        for u, mel in enumerate(mels):
            for pitch, t, l in line(mel):
                if l < 2: continue
                hit = 2 if t >= 5 else 0
                pcs = {midi(x) % 12 for x in UNITS[u]["hits"][hit].split()} | {midi(UNITS[u]["bass"]) % 12}
                n += 1
                ok += midi(pitch) % 12 in pcs
    return ok, n


# ── the script ───────────────────────────────────────────────────────────────────────────────────
def fmt(v):
    if isinstance(v, str): return v
    return ("%.6f" % v).rstrip("0").rstrip(".") if isinstance(v, float) else str(v)


def build_script(song, slp, kick):
    L = ["project new %s --bpm %d" % (slp, BPM), "project save"]
    ids = {}
    ch, dv = 2, 1
    for name, recipe, _ in DRUMS:
        L.append('strip add --kind instrument --instrument drumfactory --name "%s"%s' % (name, ' --sample "%s"' % kick if recipe is None else ""))
        ids[name] = ("ch_%d" % ch, "dv_%d" % dv)
        if recipe: L.append('device draw dv_%d --recipe "%s" --root %d' % (dv, recipe, DRUM_NOTE))
        ch += 1
        dv += 1
    L.append("set %s.velocity=0.8" % ids["Hat"][1])
    L.append("set %s.velocity=0.9 %s.velocity=0.9 %s.velocity=0.8" % (ids["Snare"][1], ids["Clap"][1], ids["Shaker"][1]))
    for name, patch, _ in SYNTHS:
        L.append('strip add --kind instrument --instrument pulsar --name "%s"' % name)
        ids[name] = ("ch_%d" % ch, "dv_%d" % dv)
        if patch is None: L.append('preset load dv_%d "FX Uplifter"' % dv)
        else:
            items = list(patch.items())
            for i in range(0, len(items), 8):
                L.append("set " + " ".join("dv_%d.%s=%s" % (dv, k, fmt(val)) for k, val in items[i:i + 8]))
        ch += 1
        dv += 1
    for name, bars in SECTIONS: L.append('marker add "%s" --at %d --length %d' % (name, START[name], bars * BAR))
    pt = 1
    order = [d[0] for d in DRUMS] + [x[0] for x in SYNTHS]
    for strip in order:
        for sec, _ in SECTIONS:
            notes = song.notes.get((strip, sec))
            if not notes: continue
            L.append('pattern new --name "%s - %s" --length %d' % (strip, sec, LENGTH[sec]))
            toks = ["%s@%s:%s:%d" % (p, fmt(float(t)), fmt(float(l)), vel) for p, t, l, vel in sorted(notes, key=lambda x: (x[1], x[0]))]
            for i in range(0, len(toks), 120): L.append('notes add pt_%d "%s"' % (pt, " ".join(toks[i:i + 120])))
            pts = song.expr.get((strip, sec))
            if pts:
                seen = {}
                for t, val in pts: seen[round(t, 4)] = val
                L.append('expr set pt_%d "%s" --lane mod' % (pt, " ".join("%s:%s" % (fmt(float(t)), fmt(float(val))) for t, val in sorted(seen.items()))))
            L.append("set pt_%d.length=%d" % (pt, LENGTH[sec]))
            L.append("clip add --strip %s --pattern pt_%d --at %d --length %d" % (ids[strip][0], pt, START[sec], LENGTH[sec]))
            pt += 1
    L.append("project save")
    return L, ids


def cc(args, **kw):
    exe = os.path.join(ROOT, "build", "apps", "solaris", "cli", "solaris-cc")
    if args and args[0] != "--script":     # commands: each a line of words, `:` between them
        words = []
        for c in args: words += [":"] if c == ":" else shlex.split(c)
        args = words
    return subprocess.run([exe] + args, capture_output=True, text=True, **kw)


def lufs(path, start, dur):
    r = subprocess.run(["ffmpeg", "-hide_banner", "-nostats", "-ss", "%.3f" % start, "-t", "%.3f" % dur, "-i", path, "-af", "ebur128=peak=true",
                        "-f", "null", "-"], capture_output=True, text=True)
    tail = r.stderr[r.stderr.rfind("Summary:"):]
    i = re.search(r"I:\s+(-?[\d.]+) LUFS", tail)
    p = re.search(r"Peak:\s+(-?[\d.]+|-inf) dBFS", tail)
    return (float(i.group(1)) if i else -70.0), (float(p.group(1)) if p and p.group(1) != "-inf" else -99.0)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--kick", required=True)
    ap.add_argument("--name", default="Longing")
    ap.add_argument("--check", action="store_true", help="the writing only: the melody against the chords, the note counts")
    a = ap.parse_args()
    song = write()
    ok, n = melody_fit()
    print("melody: %d of %d long notes are notes of the chord under them (%d %%)" % (ok, n, round(100.0 * ok / n)))
    print("form: " + " · ".join("%s %d" % (name, bars) for name, bars in SECTIONS) + " = %d bars, %.0f s at %d" % (SONG_BEATS // BAR, SONG_BEATS * 60.0 / BPM, BPM))
    if a.check: return 0
    out = os.path.abspath(os.path.expanduser(a.out))
    os.makedirs(out, exist_ok=True)
    slp = os.path.join(out, a.name + ".slp")
    for f in os.listdir(out):
        if f.startswith(a.name) and (f.endswith(".slp") or "-drawn-" in f or f.endswith(".autosave")): os.remove(os.path.join(out, f))
    lines, ids = build_script(song, slp, os.path.abspath(os.path.expanduser(a.kick)))
    script = os.path.join(out, a.name + ".script.txt")
    open(script, "w").write("\n".join(lines) + "\n")
    r = cc(["--script", script])
    if r.returncode != 0:
        print(r.stderr[-2000:])
        return 1
    print("built %s: %d lines, %d strips" % (slp, len(lines), len(ids)))

    # ── the levelling pass: every strip's stem alone, on the section it matters in ──
    spb = 60.0 / BPM
    stems = os.path.join(out, "stems")
    os.makedirs(stems, exist_ok=True)
    r = cc(["project open " + slp, ":", "render --out %s/s.wav --stems all --bits 32f" % stems], timeout=7200)
    if r.returncode != 0:
        print(r.stderr[-2000:])
        return 1
    sets, report = [], {}
    for name, (target, sec) in TARGETS.items():
        chid = ids[name][0]
        path = os.path.join(stems, "s.%s.wav" % chid)
        got, _ = lufs(path, START[sec] * spb, LENGTH[sec] * spb)
        gain = max(-40.0, min(12.0, target - got)) if got > -69.0 else 0.0
        report[name] = dict(strip=chid, section=sec, alone=round(got, 1), target=target, gain=round(gain, 1))
        sets.append("%s.gain=%s" % (chid, fmt(round(gain, 2))))
    r = cc(["project open " + slp, ":", "set " + " ".join(sets), ":", "project save"])
    if r.returncode != 0:
        print(r.stderr[-2000:])
        return 1
    # the mix as mixed, then the master set so its true peak is at −1 dBTP (there is no limiter: the level is honest)
    # (measured on a FLOAT render: a 24-bit file would hide by how much the sum goes over full scale)
    mix = os.path.join(out, a.name + ".wav")
    raw = os.path.join(stems, "mix-before-trim.wav")
    r = cc(["project open " + slp, ":", "render --out %s --bits 32f" % raw], timeout=7200)
    _, peak = lufs(raw, 0, SONG_BEATS * spb + 8)
    trim = -1.0 - peak
    r = cc(["project open " + slp, ":", "set project.masterGain=%s" % fmt(round(trim, 2)), ":", "project save", ":",
            "render --out %s --bits 24 --measure" % mix, ":", "render --out %s --kbps 320" % (mix[:-4] + ".mp3")], timeout=7200)
    print(r.stdout[-900:])
    # A MASTERED COPY, made OUTSIDE Solaris and named so: since R-INST-16 Solaris has no limiter, and a drop's downbeat —
    # kick, crash and every chord at once — stands 8 dB over its body. This is the float mix 2 dB down through ffmpeg's
    # limiter at −1 dB; the Solaris render beside it is the song exactly as the two instruments make it.
    mastered = mix[:-4] + "-mastered.mp3"
    subprocess.run(["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-i", raw, "-af",
                    "volume=-2dB,alimiter=limit=-1dB:attack=2:release=60:level=disabled", "-b:a", "320k", mastered], check=True)
    mlufs, mpeak = lufs(mastered, 0, SONG_BEATS * spb + 8)
    sections = {}
    for name, bars in SECTIONS:
        sections[name] = lufs(mix, START[name] * spb, bars * BAR * spb)[0]
    whole, peak = lufs(mix, 0, SONG_BEATS * spb + 8)
    json.dump(dict(song=a.name, bpm=BPM, key="E minor", chords=[u["name"] for u in UNITS], strips=report, sections=sections,
                   integrated=whole, peak=peak, master_gain=round(trim, 2), melody_fit=[ok, n],
                   mastered=dict(file=os.path.basename(mastered), integrated=mlufs, peak=mpeak,
                                 sections={name: lufs(mastered, START[name] * spb, bars * BAR * spb)[0] for name, bars in SECTIONS})),
              open(os.path.join(out, "measures.json"), "w"), indent=1)
    print("levels (alone → fader):")
    for name, v in report.items(): print("  %-9s %-7s %6.1f LUFS → %+5.1f dB (target %.1f, on %s)" % (name, v["strip"], v["alone"], v["gain"], v["target"], v["section"]))
    print("sections: " + " · ".join("%s %.1f" % (k, v) for k, v in sections.items()))
    print("the song: %.1f LUFS integrated, peak %.1f dBFS, master %+.1f dB" % (whole, peak, trim))
    print(mix[:-4] + ".mp3")
    print("mastered outside Solaris (ffmpeg limiter): %s — %.1f LUFS, peak %.1f dBFS" % (mastered, mlufs, mpeak))
    return 0


if __name__ == "__main__":
    sys.exit(main())
