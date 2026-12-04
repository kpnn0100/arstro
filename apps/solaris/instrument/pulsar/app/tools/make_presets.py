#!/usr/bin/env python3
"""Pulsar's presets, filed by what they ARE (P-PRESET-2): Bass, Lead, Pad, Pluck, Keys, Chords, FX — at least twenty each.

    python3 apps/solaris/instrument/pulsar/app/tools/make_presets.py            # writes apps/solaris/presets/pulsar/*.slpreset

It does two things, both safe to run again:
  1. re-files every preset already there under its feature (its genre stays in its name: DS, FB, MD …);
  2. writes the presets below — each a base for its kind and what makes this one itself. A file that exists and was not
     written by this script (no `; made by make_presets.py` line) is never overwritten.

Every value is the registry's (Solaris docs/API.md, `pulsar`); the loader refuses a name it does not have, and
`test_the_shipped_presets_load` loads every file.
"""
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, "..", "..", "solaris", "presets", "pulsar"))
MARK = "; made by make_presets.py"

# ── 1. the presets that were there, by feature ───────────────────────────────────────────────────────────────────────
REFILE = {
    "Bass": ["DB Neuro Bass", "DB Reese", "DS Hard Bass", "DS Machine Gun", "DS Metal Bass", "DS Reese Growl", "DS Screech", "DS Slow Wub",
             "DS Talking Growl", "DS Vowel Growl", "DS Wobble Bass", "DS Wobble Triplet", "DS Yoi Growl", "FB Drop Bass", "FB Reese Bass",
             "HD Hard Bass", "HS Donk Bass", "HS Organ Bass", "MD Deep Sub", "MD Rhythm Bass", "MD Talking Bass", "SW Analog Bass", "TR 808 Sub",
             "TR Hard 808"],
    "Lead": ["FB Formant Lead", "FB Glass Lead", "HD Screech Lead", "MD Heavy Lead", "MD Scream Lead", "TC Supersaw Lead", "TR Dark Lead", "MD Hyper Stack"],
    "Pad": ["DB Liquid Pad", "FB Shimmer Pad", "FB Sidechain Pad", "LF Tape Pad", "MD Choir Pad", "MD Swell Pad", "SW Brass Pad", "TC Gate Pad"],
    "Pluck": ["FB Kawaii Pluck", "FB Pluck", "HS Pluck", "MD Emotion Pluck", "SW Arp Pluck", "TC Pluck", "TR Bell Pluck", "MD 8-bit Arp", "MD Glass Arp"],
    "Keys": ["FB Bell Keys", "FB Soft Keys", "LF Dusty Keys"],
    "Chords": ["FB Neon Chords", "FB Supersaw Chords", "FB Wide Supersaw", "HS Stab Chord", "MD Stab Chords", "MD Vowel Chords", "TR Brass Stab"],
    "FX": ["FB Riser", "FB Vocal Chop", "DS Sub Drop"],
}

# ── 2. the bases: what every preset of a kind starts from ────────────────────────────────────────────────────────────
ON = "on"
BASE = {
    "Lead": {"osc1.wave": "saw", "osc1.unison": 3, "osc1.detune": 0.2, "filter.cutoff": 6000, "filter.keytrack": 0.5, "amp.attack": 2, "amp.sustain": 0.9,
             "amp.release": 180, "voice.mode": "legato", "voice.glide": 40, "delay.on": ON, "delay.mix": 0.2, "reverb.on": ON, "reverb.mix": 0.18, "volume": -11},
    "Pad": {"osc1.wave": "saw", "osc1.unison": 5, "osc1.detune": 0.3, "osc1.level": 0.6, "filter.cutoff": 2400, "filter.keytrack": 0.4, "amp.attack": 400,
            "amp.sustain": 0.9, "amp.release": 1500, "chorus.on": ON, "reverb.on": ON, "reverb.decay": 4200, "reverb.mix": 0.35, "width.on": ON, "volume": -11},
    "Pluck": {"osc1.wave": "saw", "filter.cutoff": 900, "filter.env": 3.5, "filter.keytrack": 0.5, "fenv.attack": 0, "fenv.decay": 220, "fenv.sustain": 0,
              "amp.attack": 0, "amp.decay": 350, "amp.sustain": 0, "amp.release": 250, "delay.on": ON, "delay.mix": 0.22, "reverb.on": ON, "reverb.mix": 0.2,
              "volume": -10},
    "Keys": {"osc1.wave": "triangle", "filter.cutoff": 3000, "filter.keytrack": 0.6, "filter.velocity": 1.5, "amp.attack": 1, "amp.decay": 1400,
             "amp.sustain": 0.2, "amp.release": 420, "velocity": 0.8, "reverb.on": ON, "reverb.mix": 0.2, "volume": -10},
    "Chords": {"osc1.wave": "saw", "osc1.unison": 7, "osc1.detune": 0.4, "osc1.level": 0.6, "osc2.wave": "saw", "osc2.unison": 7, "osc2.detune": 0.45,
               "osc2.level": 0.5, "osc2.octave": 1, "filter.cutoff": 5000, "filter.keytrack": 0.4, "amp.attack": 5, "amp.sustain": 0.85, "amp.release": 300,
               "comp.on": ON, "reverb.on": ON, "reverb.mix": 0.22, "width.on": ON, "volume": -13},
    "Bass": {"osc1.wave": "saw", "osc1.octave": -1, "sub.level": 0.5, "filter.cutoff": 700, "filter.env": 2.0, "fenv.decay": 200, "fenv.sustain": 0.3,
             "amp.attack": 0, "amp.sustain": 1.0, "amp.release": 60, "voice.mode": "mono", "voice.phase": "reset", "voice.drift": 0, "volume": -10},
    "FX": {"volume": -12},
}

def P(category, name, about, **kv):
    """One preset: its kind's base, then what makes it itself (a_b → a.b)."""
    params = dict(BASE[category])
    for k, v in kv.items():
        params[k.replace("_", ".", 1) if not k.startswith("mod") and not k.startswith("lfo1") and not k.startswith("env1") else k.replace("_", ".", 1)] = v
    return category, name, about, params

NEW = [
    # ── Lead ──
    P("Lead", "LD Classic Saw", "one saw voice, a little glide — the lead every synth starts with", osc1_unison=1, voice_glide=60),
    P("Lead", "LD Square Mono", "a hollow square, gliding", osc1_wave="pulse", osc1_unison=1, osc1_width=0.5, filter_cutoff=4200),
    P("Lead", "LD Thin Pulse", "a narrow pulse, nasal and bright", osc1_wave="pulse", osc1_width=0.14, osc1_unison=1, filter_cutoff=7000),
    P("Lead", "LD PWM Lead", "a pulse whose width breathes", osc1_wave="pulse", osc1_unison=1, lfo_width=0.3, lfo_rate=0.9, filter_cutoff=5200),
    P("Lead", "LD Fat Stack", "seven detuned saws and an octave under", osc1_unison=7, osc1_detune=0.38, osc2_wave="saw", osc2_octave=-1, osc2_level=0.45, comp_on=ON),
    P("Lead", "LD Acid Squelch", "a saw through the ladder near self-oscillation, the envelope snapping it", osc1_unison=1, filter_cutoff=600, filter_res=0.78, filter_env=4.2,
      fenv_decay=180, fenv_sustain=0.1, filter_drive=8, voice_glide=70, reverb_mix=0.08),
    P("Lead", "LD Sine Whistle", "a pure sine with a slow vibrato", osc1_wave="sine", osc1_unison=1, lfo_pitch=0.25, lfo_rate=5.2, lfo_fade=350, filter_cutoff=20000),
    P("Lead", "LD Sync Lead", "the wavetable's sync sweep under a saw", wt_on=ON, wt_table="sync", wt_position=0.2, wt_posenv=0.6, wt_level=0.7, osc1_level=0.4, fenv_decay=500),
    P("Lead", "LD Screamer", "driven hard into the ladder, then the distortion", osc1_unison=3, filter_drive=16, filter_res=0.4, filter_cutoff=3800, dist_on=ON, dist_drive=10, dist_level=-10),
    P("Lead", "LD Portamento Solo", "a long glide for slow solos", osc1_unison=1, osc2_wave="triangle", osc2_level=0.4, voice_glide=220, vibrato_depth=0.8),
    P("Lead", "LD Hyper Lead", "two supersaws an octave apart, wide", osc1_unison=7, osc1_detune=0.5, osc2_wave="saw", osc2_unison=7, osc2_octave=1, osc2_level=0.5, width_on=ON, comp_on=ON),
    P("Lead", "LD Chip Lead", "a square through the crusher: a console's lead", osc1_wave="pulse", osc1_unison=1, crush_on=ON, crush_bits=6, crush_rate=11000, delay_mix=0.25, reverb_mix=0.05),
    P("Lead", "LD Vowel Lead", "a saw speaking: the vowel filter moved by the mod wheel", osc1_unison=3, vowel_on=ON, vowel_vowel=1.0, vowel_resonance=2.0,
      volume=-2,
      **{"mod1.source": "mod wheel", "mod1.dest": "vowel.vowel", "mod1.amount": 0.8}),
    P("Lead", "LD Soft Flute", "a triangle with breath in it, slow to speak", osc1_wave="triangle", osc1_unison=1, sub_noise=0.08, amp_attack=45, filter_cutoff=3200, lfo_pitch=0.12, lfo_fade=400),
    P("Lead", "LD Trance Lead", "a bright supersaw with a dotted delay", osc1_unison=7, osc1_detune=0.35, filter_cutoff=9000, delay_time=375, delay_feedback=0.5, delay_mix=0.28, reverb_mix=0.25),
    P("Lead", "LD Detuned Fifth", "the second oscillator a fifth up", osc1_unison=3, osc2_wave="saw", osc2_semi=7, osc2_level=0.6, filter_cutoff=5000),
    P("Lead", "LD Resonant Sweep", "the filter envelope opens slowly on each note", osc1_unison=3, filter_cutoff=500, filter_res=0.5, filter_env=4.5, fenv_attack=260, fenv_decay=900, fenv_sustain=0.6),
    P("Lead", "LD Glass Bell Lead", "the wavetable's harmonics, glassy", wt_on=ON, wt_table="harmonics", wt_position=0.7, wt_level=0.8, osc1_wave="sine", osc1_level=0.4, amp_decay=900, amp_sustain=0.5),
    P("Lead", "LD Phaser Lead", "a saw swirling in the phaser", osc1_unison=3, phaser_on=ON, phaser_rate=0.3, phaser_mix=0.55),
    P("Lead", "LD Octave Jump", "the pitch envelope kicks each note down from an octave", osc1_unison=1, osc1_wave="pulse", penv_amount=12, penv_decay=45, filter_cutoff=6500),
    # ── Pad ──
    P("Pad", "PD Warm Analog", "soft saws under a low filter", filter_cutoff=1400),
    P("Pad", "PD Strings", "a string section: slow saws, a little vibrato", osc1_unison=7, osc1_detune=0.22, osc2_wave="saw", osc2_octave=1, osc2_level=0.3, amp_attack=260, filter_cutoff=3600, lfo_pitch=0.06),
    P("Pad", "PD Dark Drone", "low and still, the ladder nearly shut", osc1_octave=-1, sub_level=0.4, filter_cutoff=480, filter_res=0.25, amp_attack=1200, amp_release=3000),
    P("Pad", "PD Glass", "the wavetable's harmonics over a sine", wt_on=ON, wt_table="harmonics", wt_position=0.6, wt_level=0.6, osc1_wave="sine", osc1_unison=3, filter_cutoff=6000),
    P("Pad", "PD PWM Strings", "pulses whose width moves: the old string machine", osc1_wave="pulse", osc1_unison=5, lfo_width=0.28, lfo_rate=0.6, filter_cutoff=3000),
    P("Pad", "PD Slow Sweep", "the filter opens over four seconds", filter_cutoff=300, filter_env=4.5, fenv_attack=4000, fenv_decay=3000, fenv_sustain=0.7, filter_res=0.3),
    P("Pad", "PD Airy", "noise and a high sine: breath", osc1_wave="sine", osc1_octave=1, osc1_unison=3, sub_noise=0.2, filter_mode="highpass 12", filter_cutoff=900, reverb_mix=0.5, volume=-2),
    P("Pad", "PD Choir Ahh", "saws through the vowel A", vowel_on=ON, vowel_vowel=0.0, vowel_resonance=1.6, vowel_mix=0.85, filter_cutoff=5000, amp_attack=300),
    P("Pad", "PD Choir Ooh", "saws through the vowel O, darker", vowel_on=ON, vowel_vowel=3.0, vowel_resonance=1.8, vowel_mix=0.9, filter_cutoff=3000, amp_attack=380, volume=-2),
    P("Pad", "PD Formant Motion", "the wavetable's formants, moved by a slow LFO", wt_on=ON, wt_table="formant", wt_level=0.7, osc1_level=0.35,
      **{"lfo1.rate": 0.12, "mod1.source": "lfo 1", "mod1.dest": "wt.position", "mod1.amount": 0.45}),
    P("Pad", "PD Phased", "a pad turning slowly in the phaser", phaser_on=ON, phaser_rate=0.08, phaser_depth=3, phaser_mix=0.6),
    P("Pad", "PD Flanged Metal", "the flanger fed back: metal air", flanger_on=ON, flanger_rate=0.07, flanger_feedback=0.75, flanger_mix=0.5, filter_cutoff=4200),
    P("Pad", "PD Octave Halo", "a sine two octaves up over the saws", osc2_wave="sine", osc2_octave=2, osc2_level=0.25, filter_cutoff=2800, reverb_decay=6500, reverb_mix=0.45),
    P("Pad", "PD Sub Bed", "a low bed for a quiet verse", osc1_wave="triangle", osc1_octave=-1, sub_level=0.5, filter_cutoff=900, amp_attack=700),
    P("Pad", "PD Bright Wash", "wide open and very wide", osc1_unison=7, osc1_detune=0.45, filter_cutoff=9000, width_width=180, reverb_mix=0.45),
    P("Pad", "PD Tremolo", "the voice LFO moves its level, on the eighth", lfo_amp=0.7, lfo_sync="1/8", lfo_shape="triangle", filter_cutoff=3200),
    P("Pad", "PD Pump Pad", "ducked on every beat, with no kick needed", pump_on=ON, pump_rate="1/4", pump_depth=0.85, filter_cutoff=4200, amp_attack=120),
    P("Pad", "PD Lo-fi Dust", "crushed a little, slow drift, a dark hall", crush_on=ON, crush_bits=10, crush_rate=14000, crush_mix=0.5, voice_drift=0.6, filter_cutoff=1800, tone_on=ON, tone_high=-6),
    P("Pad", "PD Evolving", "the wavetable swept by its envelope, the filter by an LFO", wt_on=ON, wt_table="basic", wt_posenv=0.7, wt_level=0.6, fenv_attack=2500, fenv_decay=4000,
      lfo_cutoff=0.8, lfo_rate=0.15),
    P("Pad", "PD Fifth Pad", "the second oscillator a fifth up: one key, a chord", osc2_wave="saw", osc2_semi=7, osc2_unison=5, osc2_level=0.45, filter_cutoff=3000),
    # ── Pluck ──
    P("Pluck", "PL Classic", "a saw, the filter snapping shut"),
    P("Pluck", "PL Short Stab", "very short, dry", fenv_decay=90, amp_decay=140, amp_release=90, delay_mix=0.1, reverb_mix=0.08),
    P("Pluck", "PL Square Pluck", "a hollow square pluck", osc1_wave="pulse", filter_cutoff=1100),
    P("Pluck", "PL Supersaw Pluck", "seven saws plucked: the festival pluck", osc1_unison=7, osc1_detune=0.35, filter_cutoff=1400, filter_env=4, width_on=ON),
    P("Pluck", "PL Marimba", "a sine with a knock: wood", osc1_wave="sine", osc2_wave="sine", osc2_octave=2, osc2_level=0.25, filter_cutoff=5000, filter_env=1, amp_decay=420, penv_amount=5, penv_decay=12),
    P("Pluck", "PL Kalimba", "a thumb piano: sine and a high overtone, short", osc1_wave="sine", osc2_wave="triangle", osc2_octave=2, osc2_semi=4, osc2_level=0.18, filter_cutoff=6000, filter_env=0.5, amp_decay=300),
    P("Pluck", "PL Harp", "a triangle, long to die", osc1_wave="triangle", filter_cutoff=2400, filter_env=2, fenv_decay=600, amp_decay=1400, amp_release=900, reverb_mix=0.32),
    P("Pluck", "PL Muted Guitar", "a palm-muted string", osc1_wave="saw", filter_cutoff=500, filter_env=2.6, fenv_decay=70, amp_decay=180, filter_res=0.2, delay_mix=0.05),
    P("Pluck", "PL Glass Drop", "the wavetable's harmonics plucked, long tail", wt_on=ON, wt_table="harmonics", wt_position=0.5, wt_posenv=-0.4, wt_level=0.8, osc1_level=0.2, amp_decay=700, reverb_mix=0.38),
    P("Pluck", "PL Resonant Zap", "the ladder ringing as it closes", filter_res=0.7, filter_env=5, fenv_decay=140, filter_cutoff=500),
    P("Pluck", "PL Delay Rain", "a short pluck into a long ping-ponging delay", amp_decay=160, fenv_decay=110, delay_time=250, delay_feedback=0.65, delay_mix=0.45),
    P("Pluck", "PL Octave Pluck", "the second oscillator an octave up", osc2_wave="saw", osc2_octave=1, osc2_level=0.5, filter_cutoff=1200),
    P("Pluck", "PL Fifth Pluck", "a fifth stacked on it", osc2_wave="saw", osc2_semi=7, osc2_level=0.5),
    P("Pluck", "PL Sync Pluck", "the wavetable's sync, swept down by its envelope", wt_on=ON, wt_table="sync", wt_position=0.8, wt_posenv=-0.7, wt_level=0.8, osc1_level=0.3),
    P("Pluck", "PL Chip Pluck", "a crushed square, an arcade's pluck", osc1_wave="pulse", osc1_width=0.25, crush_on=ON, crush_bits=5, crush_rate=9000, reverb_mix=0.05),
    P("Pluck", "PL Soft Felt", "low filter, no bite: a felt pluck", filter_cutoff=600, filter_env=1.6, fenv_decay=300, amp_decay=600, osc1_wave="triangle"),
    P("Pluck", "PL Bright Pizz", "pizzicato strings", osc1_unison=3, osc1_detune=0.15, filter_cutoff=2600, filter_env=2.2, fenv_decay=120, amp_decay=220, reverb_mix=0.28),
    P("Pluck", "PL Deep House", "the organ-ish pluck of deep house", osc1_wave="pulse", osc1_width=0.35, osc2_wave="sine", osc2_octave=-1, osc2_level=0.5, filter_cutoff=800, fenv_decay=180),
    P("Pluck", "PL Vowel Pluck", "a pluck that says a vowel", vowel_on=ON, vowel_vowel=2.0, vowel_resonance=2.2, filter_cutoff=2000),
    P("Pluck", "PL Wide Chorus", "plucked into the chorus, wide", chorus_on=ON, chorus_mix=0.5, width_on=ON, width_width=170, osc1_unison=3),
    # ── Keys ──
    P("Keys", "KY Electric Piano", "a tine: a sine and a quiet overtone that dies first", osc1_wave="sine", osc2_wave="sine", osc2_octave=2, osc2_level=0.2, filter_cutoff=5000, chorus_on=ON, chorus_mix=0.25),
    P("Keys", "KY Dyno Piano", "the same tine, harder and brighter", osc1_wave="sine", osc2_wave="triangle", osc2_octave=2, osc2_level=0.35, filter_cutoff=8000, filter_velocity=2.5, penv_amount=3, penv_decay=8),
    P("Keys", "KY Wurli", "a reed: a triangle driven a little, a tremolo", filter_drive=8, filter_cutoff=2600, lfo_amp=0.35, lfo_rate=5.5),
    P("Keys", "KY Clav", "a narrow pulse, short and funky", osc1_wave="pulse", osc1_width=0.18, filter_cutoff=2400, filter_env=2.5, fenv_decay=160, fenv_sustain=0.1, amp_decay=500, amp_sustain=0.1, reverb_mix=0.06),
    P("Keys", "KY Organ Drawbars", "sines an octave and a fifth apart, held", osc1_wave="sine", osc2_wave="sine", osc2_octave=1, osc2_level=0.6, sub_level=0.5, amp_decay=100, amp_sustain=1.0,
      amp_release=40, filter_cutoff=20000, filter_velocity=0, chorus_on=ON, chorus_rate=5.5, chorus_mix=0.35),
    P("Keys", "KY Perc Organ", "an organ with its click", osc1_wave="sine", osc2_wave="sine", osc2_octave=2, osc2_semi=7, osc2_level=0.4, amp_sustain=0.9, amp_decay=200, penv_amount=12, penv_decay=6,
      filter_cutoff=20000, filter_velocity=0),
    P("Keys", "KY Church Organ", "pipes: pulses in octaves in a long hall", osc1_wave="pulse", osc1_width=0.4, osc2_wave="pulse", osc2_octave=1, osc2_level=0.5, sub_level=0.4, amp_attack=30, amp_sustain=1.0,
      amp_release=500, filter_cutoff=5000, filter_velocity=0, reverb_decay=6000, reverb_mix=0.4, volume=-18),
    P("Keys", "KY Vibraphone", "a sine with a slow tremolo, long", osc1_wave="sine", osc2_wave="sine", osc2_octave=2, osc2_level=0.12, amp_decay=2600, amp_release=1200, lfo_amp=0.3, lfo_rate=4.5, filter_cutoff=7000),
    P("Keys", "KY Music Box", "high and thin, a fourth overtone", osc1_wave="sine", osc1_octave=1, osc2_wave="sine", osc2_octave=2, osc2_semi=5, osc2_level=0.2, amp_decay=900, filter_cutoff=9000, reverb_mix=0.3),
    P("Keys", "KY Celesta", "bells for a lullaby", osc1_wave="triangle", osc1_octave=1, osc2_wave="sine", osc2_octave=3, osc2_level=0.15, amp_decay=1100, filter_cutoff=8000, reverb_mix=0.28),
    P("Keys", "KY FM-ish Bell", "the wavetable's harmonics struck", wt_on=ON, wt_table="harmonics", wt_position=0.85, wt_posenv=-0.5, wt_level=0.7, osc1_wave="sine", osc1_level=0.5, amp_decay=2200, amp_release=1500),
    P("Keys", "KY Analog Piano", "saws under a closing filter: a synth's piano", osc1_wave="saw", osc2_wave="saw", osc2_fine=7, osc2_level=0.5, filter_cutoff=1500, filter_env=2.5, fenv_decay=700, fenv_sustain=0.15),
    P("Keys", "KY House Piano", "bright and compressed, for stabs of chords", osc1_wave="saw", osc2_wave="pulse", osc2_level=0.4, filter_cutoff=3500, filter_env=2, fenv_decay=400, amp_decay=900, comp_on=ON, comp_gain=0, volume=-14),
    P("Keys", "KY Soft Rhodes", "mellow, a slow phaser", osc1_wave="sine", osc2_wave="triangle", osc2_octave=1, osc2_level=0.15, filter_cutoff=2200, phaser_on=ON, phaser_rate=0.25, phaser_mix=0.35),
    P("Keys", "KY Toy Piano", "tiny and a little crushed", osc1_wave="triangle", osc1_octave=1, crush_on=ON, crush_bits=9, crush_rate=16000, crush_mix=0.6, amp_decay=500),
    P("Keys", "KY Harpsichord", "a narrow pulse plucked, bright", osc1_wave="pulse", osc1_width=0.12, osc2_wave="pulse", osc2_octave=1, osc2_width=0.2, osc2_level=0.4, filter_cutoff=7000, amp_decay=900, filter_velocity=0.5),
    P("Keys", "KY Glass Keys", "sine keys with a glass edge and a wide chorus", osc1_wave="sine", wt_on=ON, wt_table="harmonics", wt_position=0.4, wt_level=0.35, chorus_on=ON, chorus_mix=0.4, width_on=ON),
    P("Keys", "KY Dream Keys", "soft keys in a long delay and hall", osc1_wave="triangle", filter_cutoff=2000, delay_on=ON, delay_time=500, delay_feedback=0.5, delay_mix=0.3, reverb_decay=5000, reverb_mix=0.4),
    P("Keys", "KY Stage Tine", "a tine with tremolo across the stereo", osc1_wave="sine", osc2_wave="sine", osc2_octave=2, osc2_level=0.25, lfo_amp=0.4, lfo_rate=6, chorus_on=ON),
    # ── Chords ──
    P("Chords", "CH Supersaw Wall", "two supersaws, everything open"),
    P("Chords", "CH Pumping Saws", "the wall, ducked on every beat", pump_on=ON, pump_rate="1/4", pump_depth=0.9),
    P("Chords", "CH Soft Stack", "filtered down for a verse", filter_cutoff=1800, amp_attack=40, amp_release=600),
    P("Chords", "CH Short Stab", "a chord stab: short, punchy", amp_decay=220, amp_sustain=0, amp_release=140, filter_env=2.5, fenv_decay=180, filter_cutoff=2500),
    P("Chords", "CH Rave Stab", "the old rave stab: a fifth inside, driven", osc2_semi=7, osc2_octave=0, filter_drive=10, amp_decay=260, amp_sustain=0, amp_release=160, filter_cutoff=4200),
    P("Chords", "CH Organ Chords", "pulses for house chords", osc1_wave="pulse", osc1_unison=3, osc2_wave="pulse", osc2_unison=3, osc2_width=0.3, filter_cutoff=2600, amp_decay=500, amp_sustain=0.5),
    P("Chords", "CH Brass Section", "saws that swell like brass", osc1_unison=3, osc2_unison=3, filter_cutoff=900, filter_env=3, fenv_attack=70, fenv_decay=500, fenv_sustain=0.6, amp_attack=35),
    P("Chords", "CH String Chords", "slow strings under a chord", amp_attack=220, amp_release=900, filter_cutoff=3400, osc1_detune=0.25, osc2_detune=0.25),
    P("Chords", "CH Wide Fifths", "the upper stack a fifth up", osc2_octave=0, osc2_semi=7, width_width=180),
    P("Chords", "CH Vowel Stack", "the wall through a vowel", vowel_on=ON, vowel_vowel=0.5, vowel_resonance=1.5, vowel_mix=0.7),
    P("Chords", "CH Gated Trance", "chopped on the sixteenth", pump_on=ON, pump_rate="1/16", pump_shape="square", pump_depth=1.0, reverb_mix=0.3),
    P("Chords", "CH Sweeping Wall", "the filter opening over two seconds", filter_cutoff=400, filter_env=4.5, fenv_attack=2000, fenv_decay=2000, fenv_sustain=0.8),
    P("Chords", "CH Detuned Dream", "very detuned, in a long hall", osc1_detune=0.6, osc2_detune=0.65, reverb_decay=5500, reverb_mix=0.4, chorus_on=ON),
    P("Chords", "CH Phaser Stack", "the wall turning in the phaser", phaser_on=ON, phaser_rate=0.15, phaser_mix=0.5),
    P("Chords", "CH Lo-fi Chords", "dull and a little crushed", filter_cutoff=1500, crush_on=ON, crush_bits=10, crush_rate=13000, crush_mix=0.5, voice_drift=0.5, osc1_unison=3, osc2_unison=3),
    P("Chords", "CH Octave Shimmer", "a sine wavetable two octaves over it", wt_on=ON, wt_table="basic", wt_position=0.0, wt_octave=2, wt_level=0.3),
    P("Chords", "CH Hard Stack", "the wall into the distortion", dist_on=ON, dist_drive=5, dist_level=-10, filter_cutoff=6500),
    P("Chords", "CH Triplet Pump", "ducked on the triplet", pump_on=ON, pump_rate="1/4T", pump_depth=0.85),
    P("Chords", "CH Thin Pluck Stack", "the wall plucked", amp_decay=420, amp_sustain=0, filter_env=3, fenv_decay=260, filter_cutoff=1400, delay_on=ON, delay_mix=0.2),
    P("Chords", "CH Minor Mood", "dark: the wall under a low filter, a minor third inside", osc2_octave=0, osc2_semi=3, filter_cutoff=1600),
    # ── FX ──
    P("FX", "FX Noise Riser", "white noise, the filter opening over eight seconds", osc1_level=0, sub_noise=1.0, filter_mode="bandpass 12", filter_cutoff=300, filter_res=0.4, filter_env=6,
      fenv_attack=8000, fenv_sustain=1.0, amp_attack=3000, amp_sustain=1.0, amp_release=200, reverb_on=ON, reverb_mix=0.3),
    P("FX", "FX Noise Fall", "noise, the filter closing: after a drop", osc1_level=0, sub_noise=1.0, filter_cutoff=12000, filter_env=-6, fenv_attack=0, fenv_decay=4000, fenv_sustain=0, filter_res=0.3,
      amp_decay=4500, amp_sustain=0, amp_release=800, reverb_on=ON, reverb_mix=0.35, volume=-1),
    P("FX", "FX Pitch Riser", "a saw climbing two octaves", osc1_unison=5, osc1_detune=0.4, penv_amount=-24, penv_decay=5000, amp_attack=1500, amp_sustain=1.0, filter_cutoff=5000,
      reverb_on=ON, reverb_mix=0.3, width_on=ON),
    P("FX", "FX Pitch Fall", "falling two octaves", osc1_unison=5, osc1_detune=0.4, penv_amount=24, penv_decay=3000, amp_decay=3200, amp_sustain=0, amp_release=600, reverb_on=ON, reverb_mix=0.3),
    P("FX", "FX Laser", "a zap: the pitch dropping in a tenth of a second", osc1_wave="pulse", penv_amount=24, penv_decay=110, amp_decay=220, amp_sustain=0, amp_release=80, filter_cutoff=9000,
      delay_on=ON, delay_mix=0.25),
    P("FX", "FX Siren", "the pitch swung by the LFO", osc1_wave="saw", lfo_pitch=7, lfo_rate=0.8, lfo_shape="triangle", amp_sustain=1.0, filter_cutoff=4000, reverb_on=ON),
    P("FX", "FX Alarm", "a square alarm on the sixteenth", osc1_wave="pulse", lfo_pitch=5, lfo_shape="square", lfo_sync="1/8", amp_sustain=1.0, filter_cutoff=5000),
    P("FX", "FX Impact", "a low hit with a long tail", osc1_octave=-2, sub_level=1.0, sub_noise=0.5, penv_amount=18, penv_decay=260, filter_cutoff=2000, filter_env=-3, fenv_decay=1500,
      amp_decay=2500, amp_sustain=0, amp_release=1500, dist_on=ON, dist_drive=6, reverb_on=ON, reverb_decay=6000, reverb_mix=0.45),
    P("FX", "FX Sub Boom", "a sine falling under the song", osc1_wave="sine", osc1_octave=-2, penv_amount=12, penv_decay=600, amp_decay=3000, amp_sustain=0, amp_release=1200),
    P("FX", "FX Wind", "noise through a slow band-pass", osc1_level=0, sub_noise=1.0, filter_mode="bandpass 12", filter_cutoff=900, filter_res=0.55, lfo_cutoff=1.6, lfo_rate=0.12,
      amp_attack=1500, amp_sustain=1.0, amp_release=2000, reverb_on=ON, reverb_mix=0.4),
    P("FX", "FX Vinyl Noise", "a bed of hiss", osc1_level=0, sub_noise=0.6, filter_mode="highpass 12", filter_cutoff=3000, amp_attack=300, amp_sustain=1.0, tone_on=ON, tone_high=-4),
    P("FX", "FX Robot Talk", "a saw through the vowel filter, the LFO choosing the vowel", osc1_wave="saw", vowel_on=ON, vowel_resonance=2.5, amp_sustain=1.0,
      **{"lfo1.rate": 6.0, "lfo1.shape": "random", "mod1.source": "lfo 1", "mod1.dest": "vowel.vowel", "mod1.amount": 1.0}),
    P("FX", "FX Glitch Crush", "everything through the crusher, its rate swung", osc1_wave="pulse", crush_on=ON, crush_bits=4, amp_sustain=1.0,
      **{"lfo1.rate": 9.0, "lfo1.shape": "random", "mod1.source": "lfo 1", "mod1.dest": "crush.rate", "mod1.amount": 0.8}),
    P("FX", "FX Reverse Swell", "a slow rise that stops dead: before a downbeat", osc1_unison=7, osc1_detune=0.4, amp_attack=2500, amp_sustain=1.0, amp_release=20, filter_cutoff=500, filter_env=4,
      fenv_attack=2500, reverb_on=ON, reverb_mix=0.3),
    P("FX", "FX Drone Machine", "a low drone turning in the flanger", osc1_octave=-2, osc1_unison=5, sub_level=0.6, amp_attack=800, amp_sustain=1.0, amp_release=2500, filter_cutoff=700,
      flanger_on=ON, flanger_rate=0.05, flanger_feedback=0.8, reverb_on=ON, reverb_mix=0.4),
    P("FX", "FX Telephone", "a thin band: a voice down a wire", osc1_wave="pulse", fxfilter_on=ON, fxfilter_mode="bandpass", fxfilter_cutoff=1800, fxfilter_res=0.5, amp_sustain=1.0, dist_on=ON,
      dist_drive=4, dist_level=-14, volume=-18),
    P("FX", "FX Uplifter", "noise and saws rising together", osc1_unison=7, osc1_level=0.5, sub_noise=0.7, penv_amount=-12, penv_decay=5000, filter_cutoff=400, filter_env=5, fenv_attack=6000,
      fenv_sustain=1.0, amp_attack=2500, amp_sustain=1.0, reverb_on=ON, reverb_mix=0.35, width_on=ON),
    P("FX", "FX Downlifter", "and falling", osc1_unison=7, osc1_level=0.5, sub_noise=0.7, penv_amount=12, penv_decay=4000, filter_cutoff=10000, filter_env=-5, fenv_decay=4000, fenv_sustain=0,
      amp_decay=4500, amp_sustain=0, amp_release=800, reverb_on=ON, reverb_mix=0.35, volume=-3),
    P("FX", "FX Wobble Texture", "a wide wall wobbling on the beat: under a build", osc1_unison=7, lfo_cutoff=2.5, lfo_sync="1/4", filter_cutoff=900, filter_res=0.4, amp_sustain=1.0, width_on=ON),
    P("FX", "FX Bit Rain", "tiny crushed notes falling through a delay", osc1_wave="pulse", osc1_octave=2, crush_on=ON, crush_bits=5, amp_decay=90, amp_sustain=0, amp_release=60,
      delay_on=ON, delay_time=180, delay_feedback=0.75, delay_mix=0.5, lfo_pitch=12, lfo_shape="random", lfo_rate=11),
]

def text_of(v):
    if isinstance(v, bool): return "on" if v else "off"
    if isinstance(v, int): return str(v)
    if isinstance(v, float): return repr(round(v, 4))
    return str(v)

def main():
    os.makedirs(OUT, exist_ok=True)
    refiled = written = kept = 0
    where = {name: cat for cat, names in REFILE.items() for name in names}
    for fn in sorted(os.listdir(OUT)):
        if not fn.endswith(".slpreset"): continue
        path = os.path.join(OUT, fn)
        body = open(path, encoding="utf-8").read()
        if MARK in body: continue
        cat = where.get(fn[:-len(".slpreset")])
        if not cat: raise SystemExit("no feature for " + fn + " — add it to REFILE")
        new = re.sub(r"(?m)^category\s*=.*$", "category = " + cat, body) if re.search(r"(?m)^category\s*=", body) else body.replace("\n", "\ncategory = " + cat + "\n", 3).replace("\ncategory = " + cat + "\n", "\n", 2)
        if new != body:
            open(path, "w", encoding="utf-8").write(new)
            refiled += 1
    names = set()
    for cat, name, about, params in NEW:
        assert name not in names and name not in where, name
        names.add(name)
        path = os.path.join(OUT, name + ".slpreset")
        if os.path.exists(path) and MARK not in open(path, encoding="utf-8").read():
            kept += 1
            continue
        lines = ["arstro-preset = 1", "type = pulsar", "name = " + name, "category = " + cat, "; " + about, MARK]
        lines += [k + " = " + text_of(v) for k, v in params.items()]
        open(path, "w", encoding="utf-8").write("\n".join(lines) + "\n")
        written += 1
    counts = {}
    for fn in os.listdir(OUT):
        if fn.endswith(".slpreset"):
            m = re.search(r"(?m)^category\s*=\s*(.+)$", open(os.path.join(OUT, fn), encoding="utf-8").read())
            counts[m.group(1).strip() if m else "?"] = counts.get(m.group(1).strip() if m else "?", 0) + 1
    print("re-filed %d, wrote %d, kept %d of the user's" % (refiled, written, kept))
    print("  " + "  ".join("%s %d" % kv for kv in sorted(counts.items())))

if __name__ == "__main__":
    main()
