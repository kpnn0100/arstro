# The approver's taste in SOUND — read this first

The user judges in the Sound Lab (`scripts/lab.py`, http://127.0.0.1:8788/) or in chat. Every verdict is in
`data/judgments.jsonl`. This file is the ledger a person reads: the user's words, what they loved and rejected, and
the lessons. A lesson needs evidence — two or three verdicts, or the user's explicit words. A lesson that is a rule
changes a patch (`scripts/futurebass.py` and `references/analog-patches.md`, together).

## What the user has asked for (standing)

- **Future bass**, mainstream — "like martin garrix, illenium, san holo" — "with clean sound and energy drop"
  (2026-11-27). Whole songs.
- The verse has **a reese bass, an airy bell and a main synth**; the drop has **a supersaw, a bass, the kick and the
  bassline in sync, and a lot of percussion filling between** (2026-10-22).
- A new instrument must have "good UI UX, physical base (math base) and follow music industrial standard".

## Standing lessons

1. **The instrument comes first.** *"the synth you use is scrap and the sound design quality is nowhere near
   acceptable"* (2026-11-27), after three batches on the Basic Synth never rose above "okay" (fb-002: 1 good, 6 okay,
   1 weak) and a full song on it was rejected. Every synth sound is now the analog synth's.
2. **Soft, not rough, in the verse.** *"synth is too rough, need to have more soft synth"*. The only verse rated good,
   twice, was the softest: a vocal chop singing the line.
3. **The vocal chop is liked** (good in fb-002 and fb-003). It sings the verse and answers the drop.
4. **The reese is deep and ambient.** *"reese bass is not deep enough, it need more ambient"*.
5. **The bell must be pretty.** *"bell need to high cut a little bit and more depth"*, then *"bell is not good"* twice
   after the cut and the longer reverb. The fault was its design (inharmonic, out of tune with itself, an octave too
   high, drowned), not its EQ.
6. **The supersaw is sharp**, *"super saw need to be more sharp"* (twice) — and the sound is **clean**. Both: bright by
   the synth itself (free-running unison, an octave stack, an open ladder), not by boosts.
7. **The kick punches; the bass is hard.** *"kick is not punchy enough, need some hard bass"*.
8. **The drop's melody rests, and something answers it.** *"need some rest note and counter melody"*.
10. **Start from the bare drop.** songs-002 (the first songs on the analog synth): *"still not good, your bass design
   is worst"*, *"currently the kick is not punchy enough"* (2026-11-27). The user then set the drop's shape themselves:
   a trap kick and snare — a READY-MADE kick sample first — and one saw: *"don't do gliding, just straight powerful saw
   play the chord that end when the snare come and play along the kick"*. So: no pitch envelope, no glide, no decay on
   the saw; it strikes with every kick, holds flat, and stops dead at the snare; the bass does the same. Build back up
   from there only on their word. *(scripts/drops.py)*
11. **The kick is a sample, and it is loud.** The user's pack (26 kicks, kept outside the repository); `kick_trap` is
   the punchiest by measure (159 ms body, 14 dB crest). At −13 LUFS its hit stood 4.8 dB over the mix; at −10, 8.4 dB.
12. **The bass is an 808.** drops-001: Drop 2 **love** — *"love the bass of this"* (the 808: a sine with a 5-semitone
   thump in 18 ms, driven 0.55, no glide; under the wider, brighter supersaw). A pure sine and a driven saw bass were
   okay; a hollow square weak; a distorted, clipped sub **no**. *(the 808 design is the default for every drop)*
13. **Fewer kicks; chords that carry a mood.** *"make it less kick, just drop snare at 3 and 7, kick at 1, 4, 6, now play
   some more advanced chord that bring mood"*. Over two bars: kick on 1, 4, 6; snare on 3, 7. Triads are not enough:
   ninths, sus chords that resolve, a borrowed minor iv, a bass that walks under a held chord. *(drops.py --moods)*
14. **Dark, and with a twist.** drops-002: Longing **love** (*"really love the chord progression"*: Em9 · Cmaj7♯11 ·
   Am9 · B7sus4 → B7) and Falling **love** (*"really bring in the dark mood"*: a bass stepping down under Em to B7);
   Dreamy good (*"the chord progression have twist point, nice"*: the borrowed Cm6); Lifted good (*"very easy to
   listen"*); Bittersweet good. Minor with ninths and a dominant that resolves is their centre; one surprising chord
   in four is welcome. Then: *"you are getting somewhere, try adding melody, i really love the progress"*.
15. **The lead slides, and the melody must move the listener.** On drops-003 (a straight lead, stepwise lines): *"for
   the lead it need portamento and try different melody that is more emotion"*. The no-glide rule (lesson 10) is the
   CHORD saw's, not the lead's. *(the lead: legato, an 80 ms glide, a late vibrato; melodies built on a reach, a sigh,
   the ♭6 → 5, a leading tone left hanging — and allowed to measure more "surprising" than the melody skill's gate,
   because a reach is a leap)*
16. **The lead's SOUND must be its own.** On drops-004 (a three-saw lead that slides): *"the lead is too simple, future
   bass need some unique lead, learn online"*. A plain saw with a glide is not a lead in this genre: it needs layers
   (pulse, octave, noise), a filter that moves at each note, a wobble or a voice, or a second instrument on the attack.
   *(drops.py `LEADS`, `--leads`; references/research.md ## The lead)*
17. **The Glass stack is the lead; the melody is shared with a pluck.** drops-005: Lead 1 **love** — *"love the 1, now
   make it more advance, a call and response using pluck and lead"*. The lead is the stacked saw-and-pulse one with a
   filter that opens at each note (`LEADS[0]`); a second, struck voice answers it. *(drops.py `CALLS`, `--calls`)*
18. **The pluck is clean and thick.** drops-006 (a pluck made by a resonant filter flicking open): *"not this kind of
   pluck, should be clean and thick pluck"*. No resonance, no drive, the filter nearly still; thickness from unison,
   octaves and a sine or saws under the note; the pluck is the amp envelope falling. *(drops.py `THICK`, `--plucks`)*
19. **Melodic dubstep, in the user's words** (on dubstep-001): *"melodic dubstep need to drop kick on 1 3, snare on 2 4
   and need hard snare, saw stop on snare, there will be 8 bit pluck arp run with chord, heavy bass, remove wobble
   bass, use heavy lead to make emotional melody"*. No wobble or LFO bass at all; the saw's stop-at-the-snare rule
   (lesson 10) holds in this genre too. *My reading:* the count is the slow one (kick and snare each once a bar at
   150); one option of dubstep-002 counts it fast, to be told which. Then, on dubstep-002: *"arp stop when snare"* —
   the arp plays from the kick to the snare, like the saw (dubstep-003). *(dubstep.py)*
20. **Simple melodies.** On dubstep-003 (the "emotional" melodies of drops-004 on a heavy lead): *"please make more
   simple melody, you are not ready for advanced melody"* (2026-11-28). Two or three long notes in two bars, each a
   note of the chord, ONE rhythm repeated in every unit, steps and thirds, inside an octave. Leaps, sighs, late
   climaxes and call-and-response wait until a simple line has been approved. *(dubstep.py `SIMPLE`)*
21. **A loop needs an ending.** On dubstep-004 (simple melodies, every unit alike): *"please make the end of each loop
   more advanced so it got good ending"* (2026-11-28). The simple rhythm holds for six bars; the last bar of every
   eight is where the line may run (to the leading tone, then home), the snare fills, and the chord stabs once more.
   *(dubstep.py: the `u % 4 == 3` ending, `SIMPLE`'s fourth unit and `last`)*
22. **The ending run is slow.** On dubstep-005 (a flurry of sixteenths in the last beat): *"the final note run should be
   more slow, maybe run at the last bar not last beat"* — the ending is the whole last BAR, in quarter notes; the snare
   fill in eighths. *(dubstep.py `SONGS`)*
23. **The future bass saw wobbles at an eighth note, and the wobble FALLS.** drops-008: *"lfo is not correct … should
   be peak at first then fade to end wave, also the bass is need to be more heavier, the saw need to more electronic,
   eight note wob is correct"*. The LFO is a falling ramp (the synth's `saw`: full at the start of each eighth, fading
   to its end) on the cutoff, and on the level — never a sine. The bass is the 808 PLUS a driven mid layer.
   "Electronic" is being asked of the saw: pulse waves, resonance, clipping (drops-009 tries three). *(drops.py --lfo)*
24. **The crushed saw; the lead pulses too; heavier still.** drops-009: *"lead lfo too, and need more heavy bass, try
   different melody and chord for each option, option 5's saw have pontential"*. The "Digital" saw (the falling LFO,
   clipped, half-crushed) is the reading of "electronic" that landed; the lead takes the same falling eighth-note LFO;
   the bass has now been asked heavier TWICE — if a third time, it is the instrument or the level of the kick, not
   more drive. A batch should vary chords and melody, not one song five times. *(drops.py --lfo, `LFO_SONGS`)*
25. **A straight fade, not a wob; the lead thickens the chord; the bass is saw and square.** drops-010: *"make the saw
   less wob, just linear fade out for each loop of lfo, lead need more heavy and maybe add pluck for melody, lead only
   run with chord to more thickness, bass is still not hard enough, bass need to be more of saw, square"*. The LFO
   moves the saw's LEVEL in a straight line each eighth; the filter stays still. The lead sounds only with the chords
   (and is heavier, an octave below added); a pluck carries the melody. The bass's voice is a driven, clipped saw and
   square — the 808 only the sub under it (third request for a harder bass: it was the WAVE, not more drive on a sine).
   *(drops.py --lfo)*
9. *My own reading, awaiting a verdict:* the earlier batches sat an octave too high; the registers are lower now.

## Batches

### festival-001 (2026-12-03) — the first whole song on Pulsar and Drum Factory: "Longing"

*"now the instrument is ready, make me a festival future bass track like trap nation style, following san holo,
illenium, make it precisely"*. `scripts/festival.py`: E minor, 150 (half time), 88 bars, 2:21 — intro 8 · verse 16 ·
build 8 · drop 16 · break 8 · build 8 · a bigger drop 16 · outro 8. Every choice a lesson above, carried to Pulsar:
Longing's chords; kick 1 · 4 · 6 and snare 3 · 7 (the user's kick sample in Drum Factory; a recipe snare, clap, hats,
crash, toms); the chord saw striking with the kick and stopping at the snare, its level falling in a straight line each
eighth (measured across one eighth: 1.00 · 0.96 · 0.91 · 0.80 · 0.75 · 0.67 · 0.52 · 0.36; 53 dB down in the gap after
the snare), clipped and half-crushed; a saw-and-square bass over an 808; the Glass stack lead only with the chords; a
thick pluck on "Three notes" with the slow run in the last bar of every eight; a soft verse — pad, a deep reese, a vowel
voice singing the hook an octave down, then a fourth higher. 32 of 32 long melody notes are notes of the chord.
Levelled by stems to the targets (the drop 6.5 LU over the verse).
**What the two instruments could not do:** with every effect gone there is NO LIMITER and no reverb on drums. A drop's
downbeat (kick, crash, every chord) stands 8 dB over its body, so the Solaris render is −19 LUFS at −1 dBTP. Beside it is
a copy mastered OUTSIDE Solaris (ffmpeg's limiter; −12.8 LUFS, the drop −10.4) and named so. A master limiter is a
DSP / Solaris task for the user to ask for.
*Awaiting verdicts.*

### drops-011 (2026-11-28) — the straight fade, a chord-gated heavy lead, a melody pluck, a saw-and-square bass

The five songs of drops-010. Saw: the eighth-note LFO on the level only (measured across one eighth, option 1:
1.00 · 0.94 · 0.85 · 0.73 · 0.59 · 0.46 · 0.27 · 0.11): 1 **Fade to silence** · 2 **Fade to a fifth** · 3 **Fade, a
touch darker** · 4 **Gentle fade** · 5 **Fade, pulse**. Lead: the Glass stack + an octave below, only kick-to-snare.
Pluck: the thick supersaw pluck on the whole melody (−15 LUFS). Bass: a saw and a square through a ladder at 1.3 kHz,
driven and clipped, the 808 5 dB under it (−12.5 LUFS). *Awaiting verdicts.*

### drops-010 (2026-11-28) — the Digital saw, the lead on the LFO too, a heavier bass, five songs

Each option its own mood and simple melody (the last bar of every eight a slow run), the lead's filter and level on
the falling eighth-note LFO, the bass at −12.5 LUFS (808 at full drive + a 22 dB-driven layer as loud as it, glued):
1 Longing · "Three notes" · Digital · 2 Bittersweet · "Climb to the ninth" · Digital, harder · 3 Dreamy · "Hold and
fall" · Digital pulse · 4 Lifted · "One note a bar" · Digital acid · 5 Falling · "The rise" · Digital, cleaner.
87–100 % of strong notes in the chord. verdict (chat): less wob, a linear fade; lead heavier and with the chords; a
pluck for the melody; the bass harder, saw and square → lesson 25, drops-011.

### drops-009 (2026-11-28) — the falling eighth-note LFO, a heavier bass, a more electronic saw

Every option: the saw LFO at an eighth, peak first and fading (measured: brightness across one eighth 1.00 · 0.81 ·
0.61 · 0.38 · 0.21 · 0.12 · 0.07 · 0.05); the bass the 808 driven harder with a driven saw-and-square over it, −14 LUFS.
1 **Filter fall** (the plain shape) · 2 **Filter and level** · 3 **Pulse** (pulse waves, their width swept) · 4 **Acid**
(resonance 0.5, a driven ladder, 3 octaves) · 5 **Digital** (clipped, half-crushed to 9 bits).
verdict (chat): 5's saw "have potential" (recorded good) → lesson 24, drops-010.

### drops-008 (2026-11-28) — future bass again: the supersaw with an LFO

*"wait, try future bass with 1 4 6 kick like before, but super saw lfo"*. The drops-002 pattern (kick 1, 4, 6 · snare
3, 7), Longing, the 808, the Glass stack on a simple line; the chord saw's filter or level moved by the synth's
beat-locked LFO (`drops.py --lfo`, `SAW_LFOS`):
1 **Eighth-note wob** (measured 5.0 Hz) · 2 **Triplet wob** (7.5 Hz) · 3 **Sixteenth flutter** (10 Hz) · 4 **Quarter
swell** (2.5 Hz) · 5 **Gate** (the level switched every eighth, 5.0 Hz). The saw still stops at the snare.
verdict (chat): the eighth-note rate is right; the sine shape is wrong; bass heavier; saw more electronic → lesson 23.

### dubstep-006 (2026-11-28) — five new songs: key, tempo, progression, melody, arp

*"try 5 new chord progression, melody and style, the final note run should be more slow …"*:
1 **Anthem** (G major, 150: G · D/F♯ · Em7 · Cadd9 → D) · 2 **Heartbreak** (A minor, 140: Am9 · Fmaj7 · Cadd9 · G → E7)
· 3 **Epic** (D minor, 145: Dm9 · B♭maj7 · Fadd9 · A7sus4 → A7) · 4 **Nostalgia** (C major, 150: Fmaj9 · G · Am7 · Em7
→ Gsus4) · 5 **Dark hero** (E Dorian, 142: Em(add9) · G · Dadd9 · A → B). Simple melodies (lesson 20), the last bar of
every eight a run of four quarter notes; 91–100 % of long notes in the chord. *Awaiting verdicts — the user moved to
drops-008 while it rendered.*

### dubstep-005 (2026-11-28) — the simple melodies, with an ending to every loop

The same five; in the last bar of every eight: the lead leaves its rhythm for a short run (up to the leading tone the
first time, into the home note the second), four snares rising in the last beat, one more chord stab with kick, bass
and arp on that beat; the piece ends on the home chord held a whole bar. 21–33 notes a melody.
No marks; in chat: new progressions, melodies and styles, and a slower run → lesson 22, dubstep-006.

### dubstep-004 (2026-11-28) — the same drop, five SIMPLE melodies

1 **Three notes** (Longing: long, a step down, long) · 2 **One note a bar** (Longing) · 3 **The rise** (Falling: two
steps up, a long note) · 4 **Hold and fall** (Dreamy) · 5 **Say it, wait** (Longing: three notes, then a bar of rest).
17–25 notes in 16 bars (the earlier ones: 50–60); 84–100 % of strong notes in the chord. All in the slow count — the
count question (lesson 19) is still unanswered.
No marks; in chat: "please make the end of each loop more advanced so it got good ending" → lesson 21, dubstep-005.

### dubstep-003 (2026-11-27) — dubstep-002 with the arp stopping at the snare

The same five drops; the 8-bit arp now runs only from each kick to the snare, with the saw.
No marks; in chat: "please make more simple melody, you are not ready for advanced melody" → lesson 20, dubstep-004.

### dubstep-002 (2026-11-27) — melodic dubstep to the user's specification

Kick 1, 3 · a hard snare 2, 4 (tuned up, a rim and a clap in it, attack pushed, clipped; −13 LUFS) · the supersaw from
kick to snare · an 8-bit arp (one square, 6 bits, sixteenths, C6–B6) · a heavy bass (808 + a driven saw-and-square, no
LFO) · a heavy lead (the Glass stack + saws an octave below, a tube). Five melodies:
1 **The cry** (Longing) · 2 **Sighs** (Longing) · 3 **Tears** (Falling) · 4 **The ache** (Dreamy) · 5 **The cry,
counted fast** (the same with the drums counted at 150).
No marks; in chat: "arp stop when snare" → dubstep-003.

### dubstep-001 (2026-11-27) — "try melodic dubstep": five drops

The approved parts kept (the kick sample, the 808 as sub, the wide supersaw, the mood chords, the Glass stack lead);
new: the chords HELD and pumping, a bigger snare on 3 of every bar, hats, and a GROWL bass (`dubstep.py`):
1. **Soaring** (Longing) — chords and lead throughout, the eighth-note wobble only as a fill.
2. **Melody asks, bass answers** (Longing) — chords + lead for five beats, the wobble alone for three.
3. **Bass asks, melody answers** (Falling) — a triplet growl alone in bar one, chords and a long sliding lead in bar two.
4. **Talking bass** (Longing) — chords held, the lead's rises answered by a 'yoi' bass (band-pass + vowel filter).
5. **Wall** (Dreamy) — chords, lead and a slow half-bar swell bass all at once.
Measured: every element at its target alone; the growl's brightness moves at 5.0 Hz (an eighth), 7.5 Hz (eighth
triplets), 1.25 Hz (half a bar) as set; drop 4's quarter-note sweep was not resolved by the measure.
No marks; in chat the user gave the genre's shape themselves → lesson 19, dubstep-002. (The growl designs were removed
from the script.) drops-007's plucks are still unjudged.

### drops-007 (2026-11-27) — one call and response, five clean, thick plucks

"Question and answer" over Longing, the Glass stack lead; only the pluck differs (−17 LUFS alone, low cut 160 Hz, a
quieter echo): 1 **Supersaw** (7 saws + 7 an octave up, a 12 dB low-pass at 3.8 kHz) · 2 **Saw and sine** (5 saws, a
sine inside and one an octave below) · 3 **Round** (triangles under saws an octave up) · 4 **Deep** (saws with saws an
octave below, a short ringing tail) · 5 **Open** (saws, an octave, a sine below, the filter off).
*Awaiting verdicts.*

### drops-006 (2026-11-27) — call and response: the Glass stack and a pluck

The loved lead and an analog pluck (the ladder flicked open for 130–170 ms, gone in 0.3 s, a dotted-eighth echo) share
the line; lead −14.5, pluck −17 LUFS alone:
1. **Question and answer** (Longing) — the lead asks in bar one and holds; the pluck answers in bar two.
2. **Echo** (Longing) — the lead's three-note rise thrown back an octave up, twice as fast, in the gap.
3. **The pluck calls** (Falling, a rounder pulse pluck) — the pluck runs the chord, the lead answers with one long slide.
4. **Trading** (Dreamy, the pulse pluck) — two beats each, four turns a unit; both reach E♭ over the Cm6.
5. **Apart, then together** (Longing) — two units of answer, then both play the climb to E6 as one sound.
Measured: 88–100 % of each voice's strong notes in the chord; the voices overlap only at hand-overs (and in 5's unison).
No marks on the page; in chat: "not this kind of pluck, should be clean and thick pluck" → lesson 18, drops-007. The
five WRITINGS are still unjudged.

### drops-005 (2026-11-27) — one melody, five lead SOUNDS

Longing with "the cry", the 808 design, the sparse pattern — only the lead's sound differs (all at −14.5 LUFS alone):
1. **Glass stack** — 7 saws + 3 pulses + noise, 5 pulses an octave up; a ladder at 2.4 kHz opened 2 octaves by an
   envelope at each note, fluttered at a 32nd note; slides 140 ms. (centroid 2.1 kHz — the brightest)
2. **Seasick** — saws an octave down under saws, a square sub, a 110 ms swell, a 1.1 Hz LFO bending the tuning ±0.3 st,
   a 220 ms slide, a chorus. (1.35 kHz, 19 % below 400 Hz — the widest and lowest)
3. **Voice** — saws and a pulse through the vowel filter, AH on held notes, EE / OH on quick ones. (0.8 kHz)
4. **Bite** — two saws 16 cents apart, the ladder at 950 Hz snapped by a 200 ms envelope, clipped hard after it, a
   phaser, a quarter-note echo. (crest 12.7 dB — the densest)
5. **Bell & air** — an FM bell an octave up striking each note over soft sliding saws and a sine below.
counts: love 1 (chat, recorded) · the other four unmarked. loved: 1 Glass stack. lesson: 17.

### drops-004 (2026-11-27) — a lead with portamento, five melodies built on feeling

The same sound, pattern and moods; the lead now slides (measured on a fifth: 658 Hz, 787 Hz mid-slide, 980 Hz) and
has a late vibrato. 1 **the cry** (Longing): a climb, then a leap to a note held alone, E6 at the third phrase ·
2 **sighs** (Longing): falling pairs, lean and resolve · 3 **tears** (Falling): a held note, then a line falling with
the bass, each phrase a third higher · 4 **the reach** (Falling): one long low note, a slide up a fifth, a sixth, a
minor sixth · 5 **the ache** (Dreamy): the line reaches E♭ over the borrowed Cm6 and holds it.
Measured: 80–100 % of strong notes in the chord; 3.49–3.85 bits a note — over the 3.25 gate, knowingly (lesson 15).
No marks on the page; in chat: "the lead is too simple, future bass need some unique lead, learn online" → lesson 16,
drops-005.

### drops-003 (2026-11-27) — a melody over the loved moods

The same sound and pattern, a lead added on its own strip (three saws close together, no glide, flat; an echo and a
room), two shapes:
- **answering**: a held note with the first chord, a figure through the hits, running on alone after the second snare;
- **soaring**: three long notes on the three hits and one ringing alone in the air.

1 Longing, answering · 2 Longing, soaring · 3 Falling, answering · 4 Falling, soaring · 5 Dreamy, answering (it leans
on E♭ over the Cm6). Each is four units, then three and a last one that climbs to the leading tone and lands home.
Measured: 82–97 % of strong notes in the chord under them; 2.89–3.23 bits a note (under the melody skill's 3.25 gate;
the first drafts measured 4.0–5.0 and were rewritten stepwise); the lead −14.5 LUFS beside the saw's −14.5.
No marks on the page; in chat: "for the lead it need portamento and try different melody that is more emotion"
→ lesson 15, drops-004. (The stepwise rewrite had taken the feeling out with the leaps.)

### drops-002 (2026-11-27) — one sound, five moods

The loved design (Drop 2: the wide supersaw, the 808) on the user's sparser pattern, five chord sets in E minor / G major:
1. **Bittersweet** — Cmaj9 · Dadd9 · Em9 · G/B.
2. **Longing** — Em9 · Cmaj7♯11 · Am9 · B7sus4 → B7.
3. **Dreamy** — Gmaj9 · Bm11 · Cmaj9 · Cm6 (the borrowed minor iv).
4. **Lifted** — Em7 · Cadd9 · Gsus2 → G · Dsus4 → D, one top note held.
5. **Falling** — Em(add9) over a bass stepping down E · D♯ · D · C♯ · C · B, to B7.

The third hit of each two bars moves the top note or resolves the chord. Levels as drops-001.
counts: love 2 · good 3 · okay 0 · weak 0 · no 0 (mean 4.4 — the best batch yet)
loved: 2 Longing, 5 Falling · good: 1 Bittersweet, 3 Dreamy, 4 Lifted. lesson: 14.

### drops-001 (2026-11-27) — the bare drop: five saws, five basses

One piece of music for all five (E minor, 150 bpm half time, Em · C · G · D, 16 bars; the user's `kick_trap` sample;
a tight snare and clap on 3), so only the saw and the bass differ:
1. **Classic** — the JP-8000 supersaw (7 + 7 an octave up); a pure sine sub.
2. **808** — a wider, brighter supersaw; an 808 (a 5-semitone thump, driven, no glide).
3. **Stack** — three octaves of saw (body, chord, air); a saw over a sine through the ladder, driven 12 dB.
4. **Tight** — five saws close together with a square under them; a hollow square bass over a sine.
5. **Driven** — the supersaw pushed 10 dB into the ladder; a sine driven 20 dB and clipped.

Measured, the same in every option: kick −10, saw −14.5, bass −16, snare −16.5 LUFS alone; the kick's hit 8.3–8.5 dB
over the mix; the saw 31–35 dB down within the gap after the snare (only its short room), the bass silent; true peak
−1.5 dBTP.
counts: love 1 · good 0 · okay 2 · weak 1 · no 1
loved: 2 (808) — "love the bass of this" · okay: 1 (Classic), 3 (Stack) · weak: 4 (Tight) · no: 5 (Driven)
in chat: "all 5 is good but make it less kick …" — the page's marks are the record. lesson: 12, 13.

### songs-002 (2026-11-27) — the first songs on the analog synth

Hold the Sky (E minor, 150 — emotional and wide, Illenium-like) and Wildfire Hearts (D major, 140 — bright, staccato,
Garrix's pop side). Every synth part is the analog synth: a 14-voice free-running supersaw with a lead on its top
note, a sine sub from phase zero, a driven ladder mid bass, a two-saw reese that breathes, a pad, a pluck and lead or
a vocal chop, an arp in the second drop. Levels set by measurement.
verdict (chat): *"still not good, your bass design is worst … currently the kick is not punchy enough"* → lessons
10 and 11, drops-001.

### songs-001 (2026-11-27) — five songs on the Basic Synth — rejected

One song (Hold the Sky) was previewed: *"the synth you use is scrap and the sound design quality is nowhere near
acceptable"*. The batch was stopped and the skill removed (lesson 1). Its songs' WRITING lives on in `futurebass.py`.

### fb-003, fb-002, fb-001 (2026-10-22) — 30-second section clips on the Basic Synth

fb-002: good 1 (verse 2 Glass Garden) · okay 6 · weak 1. fb-003: 2 of 8 judged, good 1 · okay 1, both "bell is not
good". fb-001: unjudged. Their words are lessons 2–8.

<!-- entry format:
### songs-NNN (date) — what it tried
counts: love n · good n · okay n · weak n · no n
loved / rejected: which song, which element, in the user's words
lesson: the general pattern, and its evidence
changed: which patch moved
-->
