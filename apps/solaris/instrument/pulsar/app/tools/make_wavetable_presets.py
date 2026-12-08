#!/usr/bin/env python3
"""Pulsar's wavetable presets (2026-12-08, the user: "now there are wavetable, make me more preset, especially bell and
dubstep bass"). Each is written from a few named choices so a family stays a family; none is judged by ear here — the
levels are MEASURED by tools/check_presets.py (rendered through `pulsar render`).

    python3 make_wavetable_presets.py <presets/pulsar folder>
"""
import os, sys

def preset(name, category, note, **kv):
    lines = ["arstro-preset = 1", "type = pulsar", "name = " + name, "category = " + category, "; " + note]
    for k, v in kv.items():
        lines.append("%s = %s" % (k.replace("__", "."), v))
    return name, "\n".join(lines) + "\n"

def bell(name, note, table, pos, posenv, partial, ratio, decay, cutoff, verb, extra=None):
    """A bell: a table struck bright that mellows as the filter envelope falls (posenv), a quiet partial above it a
    little out of tune, no sustain, a long release, a low-pass a little under the top ("high cut a little") and a
    deep reverb ("more depth")."""
    semi, octave, fine = ratio
    kv = {
        "osc1.wave": table, "osc1.position": pos, "osc1.posenv": posenv, "osc1.level": 0.8, "osc1.unison": 1,
        "osc2.wave": partial, "osc2.octave": octave, "osc2.semi": semi, "osc2.fine": fine, "osc2.level": 0.28, "osc2.unison": 1,
        "filter.mode": "lowpass 12", "filter.cutoff": cutoff, "filter.res": 0.08, "filter.env": 1.6, "filter.keytrack": 0.5, "filter.velocity": 1.2,
        "fenv.attack": 0, "fenv.decay": int(decay * 0.45), "fenv.sustain": 0, "fenv.release": int(decay * 0.5),
        "amp.attack": 1, "amp.decay": decay, "amp.sustain": 0, "amp.release": int(decay * 0.8),
        "voice.drift": 0.05, "velocity": 0.8,
        "reverb.on": "on", "reverb.size": 180, "reverb.decay": verb, "reverb.highcut": 6500, "reverb.mix": 0.38,
        "volume": -10,
    }
    kv.update(extra or {})
    return preset("BL " + name, "Bell", note, **kv)

def growl(name, note, table, pos, octave, second, sub, cutoff, drive, talk, extra=None):
    """A dubstep bass: one voice, legato with a short glide, a table an octave or two down that MACRO 1 walks through
    (the player's hand is the mouth — no wobble unless the preset says so), a second oscillator for body, a sub under
    it, the ladder driven, distortion and the multiband squeezing it flat. MACRO 2 opens the filter."""
    kv = {
        "osc1.wave": table, "osc1.position": pos, "osc1.octave": octave, "osc1.level": 0.85, "osc1.unison": 1,
        "osc2.wave": second[0], "osc2.octave": second[1], "osc2.level": second[2], "osc2.unison": second[3], "osc2.detune": 0.22,
        "sub.level": sub[0], "sub.wave": sub[1], "sub.octave": sub[2],
        "filter.mode": "lowpass 24", "filter.cutoff": cutoff, "filter.res": 0.18, "filter.drive": drive,
        "amp.attack": 0, "amp.decay": 200, "amp.sustain": 1, "amp.release": 60,
        "voice.mode": "legato", "voice.glide": 35, "voice.phase": "reset", "voice.drift": 0, "velocity": 0.3,
        "mod1.source": '"macro 1"', "mod1.dest": "osc1.position", "mod1.amount": talk,
        "mod2.source": '"macro 2"', "mod2.dest": "filter.cutoff", "mod2.amount": 0.35,
        "dist.on": "on", "dist.drive": 14, "dist.tone": 6500, "dist.level": -12,
        "comp.on": "on", "comp.threshold": -26, "comp.ratio": 6, "comp.gain": 5,
        "volume": -12,
    }
    kv.update(extra or {})
    return preset("DS " + name, "Dubstep", note, **kv)

P = []
# ── bells ── (the table at the strike, where the envelope takes it, the partial above and how far out of tune)
P += [
    bell("Glass Chime", "a clear chime: the harmonics table struck high and falling to its fundamental, a sine an octave and a fifth up", "harmonics", 0.15, 0.55, "sine", (7, 1, 4), 2600, 6800, 3200),
    bell("Music Box", "a small music box: short, dry-ish, a triangle two octaves up", "harmonics", 0.1, 0.35, "triangle", (0, 2, 3), 1400, 7500, 1800, {"reverb.mix": 0.26, "osc2.level": 0.2}),
    bell("Crystal", "crystal: the fold table's glassy end at the strike, a sine a twelfth up, long", "fold", 0.1, 0.5, "sine", (7, 1, -5), 3600, 7200, 4200, {"chorus.on": "on", "chorus.mix": 0.2}),
    bell("Tubular", "tubular bell: low, the sync table's hollow strike, a partial a tritone over the octave", "sync", 0.2, 0.4, "sine", (6, 1, 0), 4200, 5200, 4800, {"osc1.octave": -1, "osc2.level": 0.34}),
    bell("Soft Mallet", "a mallet on glass, soft: the basic table near its sine, a fifth above, the filter low", "basic", 0.05, 0.25, "sine", (7, 0, 2), 1900, 3800, 2600, {"filter.env": 1.0}),
    bell("Icicle", "icicles: thin and high, the pwm table narrowing, a sine two octaves up, a little delay", "pwm", 0.5, 0.3, "sine", (0, 2, 6), 1700, 8200, 3600, {"osc1.level": 0.6, "delay.on": "on", "delay.time": 375, "delay.feedback": 0.35, "delay.mix": 0.22}),
    bell("Temple", "a temple bell: slow to die, two partials beating, deep in the room", "harmonics", 0.3, 0.3, "sine", (4, 1, 9), 5200, 4600, 6500, {"osc1.octave": -1, "osc1.unison": 3, "osc1.detune": 0.08, "reverb.mix": 0.5}),
    bell("FM Bell", "the electric-piano kind of bell: the fold table folding in at the strike, a sine three octaves up, quiet", "fold", 0.35, 0.6, "sine", (0, 3, 0), 2200, 7000, 2800, {"osc2.level": 0.14}),
    bell("Vibes", "vibraphone: the basic table, a slow tremolo from the voice's LFO, a soft strike", "basic", 0.08, 0.2, "sine", (0, 2, 0), 2800, 4200, 3000, {"lfo.rate": 5.2, "lfo.amp": 0.35, "osc2.level": 0.16}),
    bell("Celesta", "celesta: bright and short, an octave up, the harmonics table half way", "harmonics", 0.25, 0.3, "triangle", (0, 1, 2), 1200, 8000, 2200, {"osc1.octave": 1, "osc2.level": 0.22}),
    bell("Dream Bell", "an airy bell for a verse: wide, a chorus and a long room, the high end cut", "harmonics", 0.12, 0.45, "sine", (7, 1, 3), 3000, 5200, 5200, {"chorus.on": "on", "chorus.mix": 0.35, "width.on": "on", "width.width": 150, "reverb.mix": 0.48}),
    bell("Formant Bell", "a bell that says a vowel as it dies: the formant table swept by the envelope", "formant", 0.7, -0.5, "sine", (0, 1, 5), 2400, 6200, 3400),
    bell("Sync Chime", "a harder chime: the sync table swept down by the envelope, a fifth over two octaves", "sync", 0.6, -0.45, "sine", (7, 2, -4), 2000, 7400, 3000, {"osc2.level": 0.18}),
    bell("Kalimba", "kalimba: a thumb on a tine — very short, a little pitch drop at the strike, nearly dry", "basic", 0.2, 0.3, "sine", (0, 2, 12), 700, 5600, 1400, {"penv.amount": 3, "penv.decay": 18, "reverb.mix": 0.18, "osc2.level": 0.18}),
    bell("Wind Chimes", "wind chimes: high, each note a little different (the drift up), a long delay", "fold", 0.2, 0.4, "sine", (7, 2, 8), 2600, 9000, 4200, {"osc1.octave": 1, "voice.drift": 0.5, "delay.on": "on", "delay.time": 500, "delay.feedback": 0.5, "delay.mix": 0.3}),
    bell("Low Gong", "a small gong: two octaves down, the fold table opening as it is struck, a dissonant partial, huge room", "fold", 0.45, 0.4, "sine", (1, 1, 0), 6000, 3600, 8000, {"osc1.octave": -2, "osc2.octave": 0, "osc2.semi": 6, "osc2.level": 0.4, "reverb.mix": 0.55}),
]
P += [
    bell("Carillon", "a carillon: hard and bright, the sync table struck high, a partial a major third over the octave", "sync", 0.3, 0.5, "sine", (4, 1, 0), 3200, 8200, 3800, {"osc2.level": 0.3}),
    bell("Warm Tine", "a warm tine, between a bell and an electric piano: the basic table, a quiet octave, the filter soft", "basic", 0.12, 0.3, "sine", (0, 1, 2), 2400, 3200, 2400, {"filter.env": 1.2, "chorus.on": "on", "chorus.mix": 0.25}),
    bell("Space Bell", "a bell far away: the formant table, a dotted delay, a very long room", "formant", 0.4, -0.3, "sine", (7, 1, 6), 3400, 5600, 7000, {"delay.on": "on", "delay.time": 560, "delay.feedback": 0.5, "delay.mix": 0.3, "reverb.mix": 0.5}),
    bell("Glockenspiel", "glockenspiel: tiny and high, two octaves up, very short, a little room", "harmonics", 0.08, 0.3, "sine", (0, 2, 4), 900, 9500, 2000, {"osc1.octave": 2, "osc2.octave": 1, "osc2.level": 0.15, "reverb.mix": 0.28}),
]
# ── dubstep basses ── (the table, where it rests, its octave; the second oscillator; the sub; cutoff, drive; how far MACRO 1 talks)
P += [
    growl("Vowel Growl", "the growl that talks: the formant table under MACRO 1, a saw an octave down for teeth", "formant", 0.15, -1, ("saw", -1, 0.45, 1), (0.7, "sine", -1), 2400, 10, 0.6),
    growl("Sync Screamer", "a screaming mid bass: the sync table climbing under MACRO 1, a pulse beside it", "sync", 0.1, -1, ("pulse", -1, 0.4, 1), (0.6, "square", -1), 3600, 12, 0.7, {"dist.drive": 20}),
    growl("Fold Monster", "the fold table folding in under MACRO 1 — the more it folds the more it barks; a square sub", "fold", 0.05, -1, ("saw", -2, 0.5, 1), (0.75, "square", -1), 2000, 14, 0.8),
    growl("Heavy Reese", "a heavy reese, no wobble: two detuned saws low, the harmonics table adding an edge MACRO 1 brings in", "harmonics", 0.2, -1, ("saw", -1, 0.8, 5), (0.6, "sine", -1), 900, 8, 0.5, {"osc1.level": 0.45, "osc2.detune": 0.3, "dist.drive": 8, "chorus.on": "on", "chorus.mix": 0.2}),
    growl("Saw Square Heavy", "the heavy bass of a melodic drop: a saw and a square, hard — the table only a rasp on top (MACRO 1)", "pwm", 0.3, -1, ("saw", -1, 0.9, 3), (0.8, "square", -1), 1600, 10, 0.4, {"osc1.level": 0.5, "sub.octave": -1}),
    growl("Yoi Talker", "it says 'yoi' by itself: LFO 1 walks the formant table each half note (MACRO 1 moves where it starts)", "formant", 0.2, -1, ("saw", -1, 0.4, 1), (0.65, "sine", -1), 2600, 10, 0.3,
          {"lfo1.shape": '"saw up"', "lfo1.sync": "1/2", "mod3.source": '"lfo 1"', "mod3.dest": "osc1.position", "mod3.amount": 0.4, "vowel.on": "on", "vowel.vowel": 1.5, "vowel.resonance": 2.5, "vowel.mix": 0.6}),
    growl("Wub Eighths", "a wub in eighths: LFO 1 closes the filter every eighth, falling — for when a wobble IS wanted", "harmonics", 0.5, -1, ("saw", -1, 0.7, 3), (0.7, "sine", -1), 3200, 10, 0.,
          {"lfo1.shape": '"saw down"', "lfo1.sync": "1/8", "mod3.source": '"lfo 1"', "mod3.dest": "filter.cutoff", "mod3.amount": 0.3}),
    growl("Robot Throat", "a robot's throat: the formant table through the crusher, MACRO 1 the vowel", "formant", 0.4, -1, ("pulse", -1, 0.35, 1), (0.6, "square", -1), 3000, 8, 0.6, {"crush.on": "on", "crush.bits": 6, "crush.rate": 9000, "crush.mix": 0.5}),
    growl("Laser Dive", "each note dives in from above: a pitch envelope on the sync table", "sync", 0.5, -1, ("saw", -1, 0.4, 1), (0.6, "sine", -1), 4200, 10, 0.5, {"penv.amount": 12, "penv.decay": 90}),
    growl("Neuro Scrape", "a neuro scrape: the fold table under a moving phaser, MACRO 1 the scrape", "fold", 0.3, -1, ("saw", -1, 0.5, 3), (0.65, "sine", -1), 2800, 12, 0.7, {"phaser.on": "on", "phaser.rate": 0.3, "phaser.depth": 2.5, "phaser.feedback": 0.6, "phaser.mix": 0.5}),
    growl("Sub Cannon", "the sub alone, shaped: a square sub under a quiet table, the filter low — the drop's floor", "basic", 0.0, -2, ("sine", -1, 0.5, 1), (0.95, "square", -1), 320, 6, 0.3, {"osc1.level": 0.35, "dist.drive": 5, "dist.tone": 2500}),
    growl("Metal Grind", "metal: the sync table an octave down and a detuned saw stack, the top pushed", "sync", 0.35, -1, ("saw", -1, 0.7, 5), (0.5, "square", -1), 5200, 14, 0.5, {"dist.drive": 24, "tone.on": "on", "tone.high": 4}),
    growl("Donk", "a donk: short, hollow, a pitch drop — the pwm table narrow", "pwm", 0.7, -1, ("triangle", -1, 0.4, 1), (0.6, "sine", -1), 1800, 8, 0.4, {"amp.decay": 260, "amp.sustain": 0.0, "amp.release": 120, "penv.amount": 7, "penv.decay": 40, "filter.env": 2.5, "fenv.decay": 180, "fenv.sustain": 0}),
    growl("Machine Gun", "sixteenths by itself: LFO 1 a square on the level's own filter — hold a note", "harmonics", 0.6, -1, ("saw", -1, 0.6, 1), (0.6, "square", -1), 3400, 10, 0.4,
          {"lfo1.shape": "square", "lfo1.sync": "1/16", "mod3.source": '"lfo 1"', "mod3.dest": "filter.cutoff", "mod3.amount": 0.45}),
    growl("Velocity Bark", "it barks when struck hard: the note's velocity moves the fold table (and MACRO 1 from there)", "fold", 0.05, -1, ("saw", -1, 0.45, 1), (0.7, "sine", -1), 2400, 12, 0.4, {"mod3.source": "vel", "mod3.dest": "osc1.position", "mod3.amount": 0.6, "velocity": 0.5}),
    growl("Riddim Square", "riddim: a dry square stack, the pwm table's width under MACRO 1, nothing wet", "pwm", 0.1, -1, ("pulse", -1, 0.7, 3), (0.7, "square", -1), 2200, 9, 0.7, {"dist.drive": 10, "comp.ratio": 10}),
]
P += [
    growl("Hollow Throat", "hollow: the pwm table through the vowel filter — MACRO 1 narrows it, the vowel stays put", "pwm", 0.4, -1, ("triangle", -1, 0.4, 1), (0.7, "sine", -1), 2200, 9, 0.5, {"vowel.on": "on", "vowel.vowel": 2.5, "vowel.resonance": 2.5, "vowel.mix": 0.7}),
    growl("Deep Morph", "deep and round: the basic table from sine to square under MACRO 1, a triangle sub two octaves down", "basic", 0.1, -1, ("sine", -1, 0.5, 1), (0.8, "triangle", -2), 1200, 8, 0.8, {"dist.drive": 9}),
    growl("Formant Scream", "a scream on top: the formant table an octave up from the others, crushed a little, the filter open", "formant", 0.6, 0, ("saw", -1, 0.5, 3), (0.6, "square", -1), 6200, 12, 0.4, {"crush.on": "on", "crush.bits": 8, "crush.rate": 14000, "crush.mix": 0.35, "volume": -14}),
    growl("Octave Stack", "an octave stack: the harmonics table low, a saw an octave over it, wide — for a held note under a lead", "harmonics", 0.4, -1, ("saw", 0, 0.5, 5), (0.7, "sine", -1), 2600, 9, 0.5, {"osc2.detune": 0.3, "chorus.on": "on", "chorus.mix": 0.2, "volume": -14}),
]
# ── and a few more that are wavetables first ──
P += [
    preset("PD Table Drift", "Pad", "a pad that never sits still: two tables, each walked slowly by its own LFO, a long room",
           **{"osc1.wave": "harmonics", "osc1.position": 0.3, "osc1.unison": 3, "osc1.detune": 0.18, "osc1.level": 0.6, "osc2.wave": "formant", "osc2.position": 0.5, "osc2.level": 0.4, "osc2.unison": 3, "osc2.detune": 0.2,
              "filter.mode": '"lowpass 12"', "filter.cutoff": 3200, "amp.attack": 600, "amp.decay": 1500, "amp.sustain": 0.8, "amp.release": 1800,
              "lfo1.rate": 0.08, "lfo2.rate": 0.05, "mod1.source": '"lfo 1"', "mod1.dest": "osc1.position", "mod1.amount": 0.3, "mod2.source": '"lfo 2"', "mod2.dest": "osc2.position", "mod2.amount": 0.3,
              "chorus.on": "on", "chorus.mix": 0.35, "reverb.on": "on", "reverb.size": 200, "reverb.decay": 5000, "reverb.mix": 0.4, "volume": -13}),
    preset("PL Table Pluck", "Pluck", "a pluck whose colour is the table's: struck bright, the envelope walks it back",
           **{"osc1.wave": "sync", "osc1.position": 0.1, "osc1.posenv": 0.6, "osc1.level": 0.8, "osc1.unison": 3, "osc1.detune": 0.12, "filter.mode": '"lowpass 24"', "filter.cutoff": 1400, "filter.env": 3.2,
              "fenv.attack": 0, "fenv.decay": 220, "fenv.sustain": 0, "amp.attack": 0, "amp.decay": 380, "amp.sustain": 0, "amp.release": 300, "delay.on": "on", "delay.mix": 0.2, "reverb.on": "on", "reverb.mix": 0.2, "volume": -10}),
    preset("LD Vocal Lead", "Lead", "a lead that sings a vowel: the formant table, the mod wheel's vibrato, MACRO 1 the vowel",
           **{"osc1.wave": "formant", "osc1.position": 0.3, "osc1.level": 0.8, "osc2.wave": "saw", "osc2.level": 0.3, "osc2.unison": 3, "voice.mode": "legato", "voice.glide": 60, "filter.mode": '"lowpass 12"', "filter.cutoff": 5200,
              "amp.attack": 8, "amp.sustain": 0.9, "amp.release": 220, "mod1.source": '"macro 1"', "mod1.dest": "osc1.position", "mod1.amount": 0.6, "vibrato.depth": 0.4, "delay.on": "on", "delay.mix": 0.18, "reverb.on": "on", "reverb.mix": 0.22, "volume": -11}),
    preset("KY Glass Piano", "Keys", "glass keys: the harmonics table falling as each note fades, velocity opening it",
           **{"osc1.wave": "harmonics", "osc1.position": 0.1, "osc1.posenv": 0.4, "osc1.level": 0.8, "osc2.wave": "sine", "osc2.octave": 1, "osc2.level": 0.2, "filter.mode": '"lowpass 12"', "filter.cutoff": 4200, "filter.velocity": 1.5, "filter.keytrack": 0.6,
              "fenv.decay": 900, "fenv.sustain": 0.1, "amp.attack": 1, "amp.decay": 1800, "amp.sustain": 0.25, "amp.release": 600, "velocity": 0.8, "chorus.on": "on", "chorus.mix": 0.2, "reverb.on": "on", "reverb.mix": 0.25, "volume": -10}),
    preset("FX Table Sweep", "FX", "a riser that is a table being walked: hold a note and LFO 1 climbs it over four bars",
           **{"osc1.wave": "fold", "osc1.position": 0.0, "osc1.unison": 5, "osc1.detune": 0.3, "osc1.level": 0.8, "filter.mode": '"highpass 12"', "filter.cutoff": 200, "amp.attack": 1500, "amp.sustain": 1, "amp.release": 400,
              "lfo1.shape": '"saw up"', "lfo1.sync": '"4 bars"', "mod1.source": '"lfo 1"', "mod1.dest": "osc1.position", "mod1.amount": 1.0, "mod2.source": '"lfo 1"', "mod2.dest": "filter.cutoff", "mod2.amount": 0.4,
              "reverb.on": "on", "reverb.mix": 0.35, "width.on": "on", "volume": -13}),
    preset("CH Table Stack", "Chords", "a chord stack with an edge: a supersaw and the pwm table moving under it",
           **{"osc1.wave": "saw", "osc1.unison": 7, "osc1.detune": 0.35, "osc1.level": 0.7, "osc2.wave": "pwm", "osc2.position": 0.4, "osc2.level": 0.4, "osc2.unison": 3, "filter.mode": '"lowpass 24"', "filter.cutoff": 5200,
              "amp.attack": 4, "amp.sustain": 0.9, "amp.release": 350, "lfo1.rate": 0.3, "mod1.source": '"lfo 1"', "mod1.dest": "osc2.position", "mod1.amount": 0.3, "chorus.on": "on", "chorus.mix": 0.25, "reverb.on": "on", "reverb.mix": 0.2, "volume": -13}),
]

# measured (tools: `pulsar render`, A1 held): these peaked above −4 dBFS at the family's −12 — set lower
LEVEL = {"DS Metal Grind": -16, "DS Neuro Scrape": -16, "DS Wub Eighths": -14, "DS Laser Dive": -14, "DS Saw Square Heavy": -14, "DS Velocity Bark": -14}

if __name__ == "__main__":
    out = sys.argv[1]
    for name, text in P:
        if name in LEVEL: text = text.replace("volume = -12", "volume = %d" % LEVEL[name])
        open(os.path.join(out, name + ".slpreset"), "w").write(text.replace('"', ''))  # a preset's values are bare
    print(len(P), "presets written to", out)
