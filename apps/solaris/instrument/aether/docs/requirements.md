# Aether — requirements

Source: user request, 2026-12-21 — *"now make me Arstro Aether / this will be a filter use for vocal / it will include /
- de es / - pitch correction / - eq / - compressor / - chorus / - harmony (like pitch correction but in send) / - delay /
- reverb / add more if needed / propose the design first, give me 5 option"*.

**State: building, one module at a time** (skill `arstro.solaris.aether.continue` holds what is left). Built: the
foundation and the **Gate** (REQ-aether-15…17, 2026-12-21; accepted by the user the same day: *"ok, next implement tune"*)
**Tune** (REQ-aether-18, 2026-12-21; accepted 2026-12-22: *"continue implement Aether"*) **De-ess** (REQ-aether-19,
2026-12-22; accepted the same day: *"continue implement eq Aether"*) the **EQ** (REQ-aether-20,
2026-12-22; accepted the same day: *"continue implement compression Aether"*) **Compress** (REQ-aether-21, 2026-12-22;
accepted the same day: *"continue implement warmth Aether"*) **Warmth** (REQ-aether-22,
2026-12-22; accepted the same day: *"continue implement chorus Aether"*) **Chorus** (REQ-aether-23, 2026-12-22;
accepted the same day: *"continue implement Harmony Aether"*) **Harmony** (REQ-aether-24, 2026-12-22; accepted
the same day: *"continue implement both delay and reverb Aether"*), **Delay** and **Reverb** (REQ-aether-25, -26, 2026-12-22) —
awaiting the user's check. The face is the Rack of
[`design-options-4.html`](design-options-4.html); rounds 1–3 ([`design-options.html`](design-options.html),
[`design-options-3.html`](design-options-3.html)) are history. REQ-aether-1…14 are the design; a line is "as built" only
where it says so.

- **REQ-aether-1** **One device for a voice.** "Aether by arstro" (type `aether`, an Effect): everything between the
  microphone and the mix, in one device, every value a parameter.
- **REQ-aether-2** **The modules the user named**, each with an on/off: a de-esser, pitch correction to a key and scale,
  an equaliser, a compressor, a chorus, harmony voices, a delay, a reverb.
- **REQ-aether-3** **Harmony is a send.** *"like pitch correction but in send"*: voices pitched to intervals of the key,
  made beside the dry voice and mixed in by a level — never replacing it. (Proposed: up to three voices, each with its
  interval, level and pan.)
- **REQ-aether-4** **Proposed additions** (*"add more if needed"*) — each awaits the user's yes: a gate before the chain,
  a warmth (soft saturation) after the compressor, an output stage (level and a limiter).
- **REQ-aether-5** **Its engines are the suite's.** The equaliser, compressor and reverb reuse what Prism, Venturi and
  Entangle are built from; pitch detection and pitch shifting are new building blocks of the DSP library (none exists
  since 2026-12-03).
- **REQ-aether-6** **A face the user chose** from the design page, in a window in Solaris and in its VST3.

Second request, 2026-12-21 (on round 1 of the page) — *"not correct, each filter need to have detail of it, example tune
need to select key and scale type / harmony will follow tune and user can add a voice at +5th or -5th or +3rd fully
custom, dynamic voice count / the same for every other / and need 2 mode, realtime mode and full mode, so that i can use
this for performance"*.

- **REQ-aether-7** **Every module has its own controls**, in its own units — not one amount. Tune: key, scale type (and
  a scale of the user's own notes), retune speed, humanize, vibrato kept, transpose, fine tune, reference, formant. The
  others likewise (the page lists each module's proposed set; the user's corrections fix it).
- **REQ-aether-8** **Harmony follows Tune** (its key and scale) **and is a list of voices the user adds and removes**,
  each at an interval of its own above or below (+3rd, +5th, −5th, … an octave or more), with level, pan and detune.
  (**AMENDS REQ-aether-3**'s "up to three". Proposed for the build: up to 8, a fixed parameter list with a switch each,
  as a host stores parameter ids.)
- **REQ-aether-9** **Two modes.** **Realtime** — for performing through it: no look-ahead anywhere, the least delay
  (target under about 10 ms, to be measured). **Full** — for the mix: look-ahead, finer pitch tracking, linear-phase EQ
  and oversampling on offer; its delay reported so Solaris compensates it.

Third request, 2026-12-21 (on round 2) — *"the UI is hard to watch, can you make it fixed size, color seperated for each,
and visual more easy to watch, so that user can immediately clock in what they want, and no unwanted space"*. Round 3 is
[`design-options-3.html`](design-options-3.html): three faces (Rack, Board, Perform).

- **REQ-aether-10** **One fixed size.** The face never grows, scrolls or leaves empty space; a module's controls open
  inside it.
- **REQ-aether-11** **A colour a module**, the same wherever the module appears, so it is found by colour first.
- **REQ-aether-12** **Read at a glance.** Each module shows a picture of what it does, drawn from its own values, and
  its main value in words; nothing moves unless the user moves it.

Fourth request, 2026-12-21 — *"try to fill the UI of each item, so that it don't have vacancy in the UI / currently text
is overlapped (the text send) fix that"*: REQ-aether-10 made exact — **a module's controls share its whole panel**,
whatever their number (and Harmony's eight voice places are always drawn, the free ones as "+ Add voice"); no label may
touch another.

Fifth request, 2026-12-21 — *"option A good but box will not work, every knob don't have to be same size, make big,
medium, small knob and slider for more diversity and use correctly, some important knob need to be bigger than other,
you decide"*. **The user chose face A, the Rack.** Round 4 is [`design-options-4.html`](design-options-4.html).

- **REQ-aether-13** **The face is the Rack**: the modules as one coloured row in chain order, the selected module's
  controls in the panel below.
- **REQ-aether-14** **Controls by importance and by kind**, no equal boxes: a module's one or two main controls are big
  knobs, the next medium, set-once ones small; an amount from nothing to all is a slider; a level is a fader (the EQ's
  gains, each module's Amount / Send at the right edge); a choice of a few is a row of buttons; an on/off is a switch.
  Which is which, per module: `LAY` in the page (the user: "you decide").

Open, on the page: which additions stay; a "Live" low-latency mode for singing through it; a fixed or a draggable order;
one device or a rack of small ones.

Sixth request, 2026-12-21 — *"write skill to implement it arstro.solaris.aether.continue, everytime i invoke this skill
you know what to implement left, and how to implement it, each item one, i need to check each item start with gate"*,
then *"implement gate"*. Built, module by module; each waits for the user's word.

- **REQ-aether-15** **The Gate** — AS BUILT (`dsp/Gate`, math `dsp/README.md` AE-1). Closes the microphone between
  phrases. Parameters `gate.on`, `gate.amount` (0…1, 0.6: the share of the range), `gate.threshold` (−80…0 dB, −45),
  `gate.range` (−60…0 dB, −24), `gate.attack` (0.1…50 ms, 1), `gate.hold` (0…500 ms, 60), `gate.release`
  (10…1000 ms, 150), `gate.lookahead` (0…10 ms, 3; Full only). It opens at the threshold and closes 3 dB under it
  (so a fading note does not chatter), after `hold`; the gain glides in dB (63 % after attack / release) to
  `range × amount`. In Full the sound is delayed by the look-ahead and the detector is not, so the gate is open when
  the phrase arrives. Off: the sound untouched, bit for bit. Readings `gate.level`, `gate.gain` (dB). (The gate was
  Claude's addition to the user's list — theirs to keep or drop.)
- **REQ-aether-16** **The device, its two modes, its plugin** — AS BUILT. Type `aether`, an Effect, "Aether by arstro";
  `mode` (realtime | full) first, then each module's parameters `<module>.<control>`, only ever APPENDED as modules
  arrive. **Realtime is late by 10 ms** (`Aether::kRealtimeBudgetMs`) — **AMENDED (Tune, 2026-12-21): it was 0 with the
  gate alone.** Tune's grains need 10 ms, and a mode's delay may not depend on which modules are on (a host plans its
  compensation once), so Realtime costs 10 ms even with Tune off. Open with the user: 0 ms while Tune is off instead.
  **Full is late by one fixed budget, 120 ms** (**AMENDED (REQ-aether-20, 2026-12-22): it was 48.** The EQ's linear phase
  needs up to 58, and 3 were left; raised once, with 16 kept for the compressor's and the limiter's look-ahead)
  (`Aether::kFullBudgetMs`; AE-0b) whatever the modules use of it, reported as the device's latency — Solaris
  compensates it (a render in Full lines up with one in Realtime to the sample). `ArstroAether.vst3`, category
  Fx|Vocals, ids A2452B34-A82E40B9-9404CE75-E4F63A5A / 186219B7-4FD04726-877BF67D-F8417888 (FROZEN).
- **REQ-aether-17** **The Rack, as built so far** (REQ-aether-13, -14; Solaris R-UI-39). One size, **960 × 432** (the
  page's rows add up to 432, not the 426 first written). The bar: Realtime | Full and the delay that mode costs. The
  eleven tiles in chain order, each in its hue; a module not built yet is dim, says "soon" and takes no click, so the
  row never changes. The Gate's panel as `LAY.gate`: its picture (the level's history against the threshold, from the
  readings while the song plays; an example phrase when there is nothing to read), "Opens at" — Threshold the BIG
  knob, Look-ahead a slider (dim and "Full only" in Realtime); "Envelope" — Attack, Hold, Release medium knobs, Range
  a slider; Amount the fader at the right edge. The bar's right end reads Tune's key and scale (REQ-aether-18).
- **REQ-aether-18** **Tune** — AS BUILT 2026-12-21 (the user: *"pitch correction"*; *"tune need to select key and scale
  type"*; *"ok, next implement tune"*). Sound: `dsp/Tune` (math AE-2) over the DSP library's new `PitchTracker` and
  `Psola` (REQ-pitchtracker-1, REQ-fx-psola-1).
  - **Parameters** (appended, indices 9…33): `tune.on`, `tune.amount` (0.7), `tune.key` (C…B), `tune.scale` (major,
    minor, harmonic minor, dorian, mixolydian, major pentatonic, minor pentatonic, blues, chromatic, custom),
    `tune.note1…note11` (the custom scale's notes above the key; the key's own is always in), `tune.speed` (0…400 ms,
    25), `tune.humanize` (20 %), `tune.vibrato` (keep 70 %), `tune.transpose` (±12 st), `tune.fine` (±100 ct),
    `tune.reference` (425…455 Hz), `tune.range` (auto, low, middle, high), `tune.formant` (keep, on),
    `tune.formantshift` (±12 st), `tune.tracking` (fast, fine — Full only). Readings `tune.pitch`, `tune.target`,
    `tune.confidence`.
  - **Measured** (synthetic voice-like tones; no real voice, not judged by ear). Unit: A4 sung 45 cents flat lands
    within 5 cents of 440 Hz in both modes; C♯+20 ct in C major goes to D; a custom scale, transpose and the reference
    are honoured; vibrato of ±35 ct is flattened to under 30 ct of swing with Keep vibrato 0 and kept (over 55) at 100;
    off is the input delayed, bit for bit; noise passes. End to end through `solaris-cc` (amount 1, keep vibrato 0):
    428.70 Hz → 440.00 Hz in Realtime and in Full; C♯4+20 ct (280.38 Hz) → 293.66 Hz (D4); vibrato ±32.8 ct → ±9.4
    (Realtime), ±8.3 (Full); the "s" burst unchanged; Tune off = the dry render, sample for sample. At the default
    amount 0.7 the 45 cents become 13.6 (30 % of the error is left, as amount says).
  - **Honest about time.** Realtime adds 10 ms (REQ-aether-16). On top of that, a NEW note is read only once the
    tracker's window holds enough of it: about 11 ms for a high voice (512 samples), 21 ms middle, 43 ms low — until
    then the note passes as sung. The ~10 ms target of REQ-aether-9 therefore holds for the delay, not for how soon a
    low note is corrected.
  - **Face** (`LAY.pitch`): picture — the scale's notes as lines, the sung line pale and the corrected line in Tune's
    hue (an example when there is no pitch to read). "Key and scale": key and scale each stepped ◀ ▶ (the page drew
    drop-downs — steppers need no list over the face), the twelve notes as keys named from the key (a click makes the
    scale `custom` in ONE edit; the key's own cannot be taken out), Voice a row of four. "Correction": Amount and
    Retune speed BIG, Humanize and Keep vibrato sliders. "Pitch and formant": Transpose, Fine tune medium; Ref A,
    Formant small; Keep formant a switch; Tracking a row, "Full only" in Realtime. No fader (Amount is a knob). The
    tile reads key + scale; so does the bar.
- **REQ-aether-19** **De-ess** — AS BUILT 2026-12-22 (the user: *"de es"*; *"continue implement Aether"*). Sound:
  `dsp/DeEss` (math AE-3) on the DSP library's `StateVariableFilter`.
  - **Parameters** (appended, indices 34…41): `deess.on` (on), `deess.amount` (0.6), `deess.frequency` (3…12 kHz, 7),
    `deess.threshold` (−60…0 dB, −28), `deess.range` (0…24 dB, 8), `deess.band` (split, wide), `deess.listen` (off),
    `deess.lookahead` (0…5 ms, 2 — Full only). Readings `deess.level`, `deess.reduction`. It adds nothing to either
    mode's delay.
  - **Measured** (synthetic sounds; no real voice, not judged by ear). Unit: noise from 6 to 9 kHz at −10 dBFS loses the
    8 dB range within 1 dB, split and wide, in both modes; 300 Hz just as loud moves under 0.1 dB; a 7 kHz tone loses
    exactly range × amount; nothing over = the sound bit for bit; the split band's response is AE-3c's curve. End to end through
    `solaris-cc` (a sung-like tone with noise bursts for "s"; gate and Tune off): at the defaults the "s" falls 4.4 dB and
    the vowels 0.00; amount 1 with range 12: 9.9 dB; its first 5–15 ms fall 6.7 of 7.1 dB in Full (amount 1, range 8);
    off = the dry render, sample for sample.
  - **Known limits.** The threshold is a fixed level, so a quieter singer needs it lower. `split` reaches a deep
    range only near its frequency.
  - **Face** (`LAY.deess`): picture — an example voice's spectrum (pale) and what is left of it (the hue): the cut is the
    engine's own curve, as deep as the device takes away while the song plays, as deep as it may go when it does not; the band
    listened to shaded; beside it, ADDED to the page, the band's level against the threshold. "Where": Frequency BIG,
    Band a row of two. "How much": Threshold, Range medium, Look-ahead a slider ("Full only" in Realtime), Listen a
    switch. Amount the fader. The tile reads the frequency.
- **REQ-aether-20** **EQ** — AS BUILT 2026-12-22 (the user: *"eq"*; *"continue implement eq Aether"*). Sound: `dsp/Eq` (math
  AE-4) over Prism's filters and kernel.
  - **Parameters** (appended, indices 42…52): `eq.on` (on), `eq.amount` (1), `eq.lowcut` (20…400 Hz, 90), `eq.slope`
    (12, 24, 48 dB; 24), `eq.body` (80…600 Hz, 220), `eq.bodygain` (±15 dB, +1.5), `eq.presence` (1…6 kHz, 3.2),
    `eq.presencegain` (+2.5), `eq.air` (6…18 kHz, 11), `eq.airgain` (+3), `eq.linear` (off — Full only). No readings.
  - **Measured** (tones, impulses, a synthetic voice; not judged by ear). Each bell is its gain at its frequency within
    0.2 dB; the air shelf half of it there and all of it above; the low cut −3.0 dB at its frequency at every slope, its
    slope within 1 dB an octave; the curve drawn is the curve played within 0.05 dB; linear phase: the impulse response
    symmetric to 1e-9, within 0.1 dB of the curve from 220 Hz up; switching it while a tone sounds makes no step. End to end
    through `solaris-cc` at the defaults: 220 Hz +1.51, 3.2 kHz +2.51, 11 kHz +1.69 dB, the same in Realtime and linear in
    Full; off = the dry render, sample for sample. About 0.7 % of a core, 1.1 % linear.
  - **Known limit.** Linear phase blurs a low cut a little (AE-4d).
  - **Face** (`LAY.eq`): picture — the engine's own curve, 20 Hz…20 kHz by ±18 dB, its three hills marked. "Low cut":
    Frequency medium, the slope a row, Linear phase a switch ("Full only" in Realtime). Body, Presence, Air: each a gain
    FADER, filled from its 0 dB, over a small frequency knob. Amount the fader. The tile reads the low cut.
- **REQ-aether-21** **Compress** — AS BUILT 2026-12-22 (the user: *"compressor"*; *"continue implement compression Aether"*).
  Sound: `dsp/Compress` (math AE-5) over Venturi.
  - **Parameters** (appended, indices 53…63): `comp.on` (on), `comp.amount` (0.55), `comp.threshold` (−60…0 dB, −20),
    `comp.ratio` (1…20, 3), `comp.attack` (0.1…100 ms, 8), `comp.release` (10…1000 ms, 120), `comp.knee` (0…24 dB, 6),
    `comp.makeup` (0…24 dB, 4), `comp.style` (clean, opto, vintage), `comp.mix` (0…100 %, 100), `comp.lookahead` (0…10 ms,
    3 — Full only). Readings `comp.level`, `comp.reduction` (indices 7, 8).
  - **Amount** is the share of the ratio AND of the makeup (3:1 at 55 % is 2.1:1; +4 dB is +2.2), so that 0 is the sound
    itself — the page had it for the ratio alone, which left the makeup playing at 0.
  - **Measured** (tones and a synthetic voice; not judged by ear). 12 dB over at 4:1 comes out within 0.3 dB of the curve at
    1 kHz in every style, 0.5 dB at 110 Hz; attack and release within 10 % of their settings; opto's release 1.3 × after
    3 dB, 2.6 × after 15; vintage's third harmonic −54 dB, clean's under −100. A word starting at −0.9 dB, attack 2 ms: its
    first peak −1.1 dB in Realtime, −14.3 with 6 ms of look-ahead in Full. End to end, phrases 18 dB apart: 13.5 apart at
    the defaults, 6.9 at −30 dB with amount 1. Off = the dry render, sample for sample.
  - **Face** (`LAY.comp`): picture — the engine's curve with the threshold dashed; while the song plays a dot at the level
    heard, and beside it a bar hanging by the reduction, 0…24 dB (the bar and the dot are additions to the page). "Level":
    Threshold, Ratio big, Knee a slider. "Time": Attack, Release medium, Look-ahead a slider. "Output": Makeup medium, Mix a
    slider, Style a row. Amount the fader. The tile reads threshold and ratio ("−20 3.0:1").
- **REQ-aether-22** **Warmth** — AS BUILT 2026-12-22 (Claude's addition to the list; the user, told so and offered to skip it:
  *"continue implement warmth Aether"* — it stays). Sound: `dsp/Warmth` (math AE-6) over the DSP library's new `Oversampler`
  (REQ-resample-4).
  - **Parameters** (appended, indices 64…70): `warm.on` (on), `warm.amount` (0.3), `warm.type` (tape, tube, soft clip),
    `warm.drive` (0…24 dB, 6), `warm.tone` (0…100 %, 50), `warm.mix` (0…100 %, 60), `warm.oversampling` (2x, 4x, 8x; 4x — Full
    only, Realtime runs as it is). No readings. **Amount** is the share of the drive, the tone and the tape's top.
  - **Measured** (tones and a synthetic voice; not judged by ear). At −18 dBFS the level holds within 0.1 dB at every drive while
    the colour goes 1 → 34 % (tape), 9 → 36 (tube), 1 → 40 (soft clip); tube's 2nd harmonic leads up to 12 dB of drive, the
    others' 3rd. Folding back: AE-6c. End to end at the defaults: level −0.2 dB, peak 0.82 → 0.71; driven 10 dB with
    all of it wet: level −0.9 (tube) … −2.6 dB (soft clip), its peaks being louder than −18. Off = the dry render, sample for sample.
  - **Known limits.** Realtime folds back what a hard drive makes of a very high note. Past some 18 dB of drive the tube is
    flat on both sides and its odd harmonics lead.
  - **Face** (`LAY.warm`): picture — the engine's curve scaled to its frame, the bend from the straight line filled. "Drive": one
    knob, the biggest of the Rack (radius 58, for the page's `L`: it is alone in its group). "Character": Type a row, Tone and
    Mix sliders, Oversampling a row ("Full only" in Realtime). Amount the fader. The tile reads type and drive ("tape 6 dB").
- **REQ-aether-23** **Chorus**, the first send — AS BUILT 2026-12-22 (*"continue implement chorus Aether"*). Sound: `dsp/Chorus` (math AE-7).
  - **Parameters** (appended, indices 71…78): `chorus.on` (on), `chorus.send` (0…1, 0.25: −12 dB), `chorus.voices` (2, 4, 6 voices; 2),
    `chorus.rate` (0.05…5 Hz, 0.6), `chorus.depth` (0…100 %, 35), `chorus.delay` (5…40 ms, 14), `chorus.width` (0…100 %, 100),
    `chorus.lowcut` (20…800 Hz, 200). No readings. The same in Realtime and Full; no delay of the voice in either.
  - The voices are named "2 voices" …, not "2": `set …=2` is the choice NAMED 2 before it is the third one, so the
    button "6" gave two voices. A catalog test now refuses a choice named by a bare number (0 or more).
  - **Measured** (tones, noise and a synthetic voice; not judged by ear). Each copy within 0.01 ms of its swing; the pitch bent 9
    cents at the defaults, 51 at most; the copies 0.8 … 0.9 dB under the voice at send 1 with 2, 4 or 6 of them (noise, low cut
    20 Hz); the low cut −3.0 dB at its frequency. End to end at the defaults: the voice +0.3 dB, what is added 12 dB
    under it, folded to mono +0.1 dB. Off = the dry render, sample for sample.
  - **Decided here.** It hears the mono sum of the voice (a voice is one thing; the copies are what is spread). The pitch
    limit. On by default at 25 %, as the page has it.
  - **Face** (`LAY.chorus`): picture — the voice a white line, each copy under it as late as the engine plays it, four seconds
    across; below, where each stands from left to right (an addition to the page: Width was not in its picture). "Movement":
    Rate and Depth, radius 58. "Voices": a row of three, Delay time medium, Low cut small, Width a slider. Send the fader.
- **REQ-aether-24** **Harmony**, a send — AS BUILT 2026-12-22 (*"continue implement Harmony Aether"*; what it is: REQ-aether-3, -8).
  Sound: `dsp/Harmony` (math AE-8).
  - **Parameters** (appended, indices 79…126): `harmony.on` (off), `harmony.send` (0…1, 0.5), `harmony.humanize` (0…100 %, 30),
    `harmony.timing` (0…60 ms, 12), `harmony.formant` (off, keep; keep), `harmony.formantshift` (±12 st), `harmony.lowcut` (20…800 Hz, 160),
    `harmony.width` (0…100 %, 100); then eight times `harmony.vN.on` (off, on, muted), `.interval` (−14…14 steps of the scale), `.level`
    (−24…6 dB), `.pan` (±100), `.detune` (±50 ct). A +3rd and a +5th are ready; the rest free. No readings.
  - **It follows the note sung, whether Tune is on or not**, by Tune's key and scale. The voice's own delay is unchanged in both modes.
  - **Measured** (sung-like tones and a synthetic voice; not judged by ear). A3, A4 and C5 sung 20 cents sharp, at a 3rd, a 5th above and
    below, an octave and doubled, both modes: 0.04 cents off at most; the whole chain with Tune off (integration) and on (below). Behind the singer: 10 ms in Realtime, 0 in Full (14 with
    the budget all but spent). Level and pan as set. A vibrato of 80 cents: 7 left at humanize 0, all of it at 100 %. Changed
    while singing: no click. End to end at the defaults +0.3 dB; off = the dry render, sample for sample. 4 … 6 % of a core.
  - **Decided here.** Off until asked for (the page draws every module on; this is Claude's decision). `muted` beside `off`, so a silent voice stays in the list. Two
    octaves is the furthest.
  - **Face** (`LAY.harmony`): the picture (the voice white, each other above or below it where it stands) over the shared controls, small;
    eight places: a voice's row — dot, interval ◀ ▶ (or dragged), level, pan, detune, × — or "+ Add voice". Adding turns
    Harmony on; × moves the later ones up; each ONE edit. The page's drop-down is the stepper; its second "+ Add voice"
    button at the top is left out (every free place is one).
- **REQ-aether-25** **Delay**, a send — AS BUILT 2026-12-22 (*"continue implement both delay and reverb Aether"*). Sound: `dsp/Echo` (AE-9).
  - **Parameters** (appended, 127…137): `delay.on` (off), `delay.send` (0…1, 0.35), `delay.sync` (on), `delay.note` (1/16, 1/8, 1/8 dot,
    1/4, 1/4 dot, 1/2; 1/8 dot), `delay.time` (20…2000 ms, 375), `delay.feedback` (0…95 %, 45), `delay.pingpong` (on), `delay.width`
    (0…100 %, 80), `delay.lowcut` (20…1000 Hz, 250), `delay.highcut` (1…18 kHz, 6k), `delay.duck` (0…24 dB, 6). The tempo is the song's
    (`Device::setTransport`), the host's in the plugin.
  - **Measured** (clicks and tones; not judged by ear): every note at 97, 120 and 174 bpm to the sample; six echoes within 0.001 dB of the
    feedback; ping-pong a side each; duck as set; off bit-exact; every change while it sounds without a click. 0.4 % of a core.
  - **Face** (`LAY.delay`): the voice white, its echoes as late and as loud as they are, over a bar of four (two seconds when free),
    left over the line and right under it; the notes in two rows of three; the time that does not count is dimmed. Dragging Free time turns
    Tempo sync off, clicking a note turns it on, each in the same edit.
- **REQ-aether-26** **Reverb**, a send — AS BUILT 2026-12-22 (the same words). Sound: `dsp/Room` over Entangle's network (AE-10).
  - **Parameters** (appended, 138…148): `reverb.on` (off), `reverb.send` (0…1, 0.5), `reverb.type` (plate, room, hall, chamber),
    `reverb.size` (0…100 %, 55), `reverb.decay` (0.2…10 s, 2.2), `reverb.predelay` (0…200 ms, 30), `reverb.lowcut` (20…1000 Hz, 220),
    `reverb.highcut` (1…18 kHz, 8k), `reverb.width` (0…100 %, 100), `reverb.duck` (0…24 dB, 3), `reverb.quality` (normal, high; high; Full).
  - **Measured** (noise and tones; not judged by ear): 1.5 s asked, 1.44…1.58 s rung by the four types, normal and high; the
    pre-delay to the sample; duck as set; off bit-exact; changes while it sounds without a click. End to end on the synthetic voice at the defaults
    17.6 dB under the voice. 2.3 % of a core, 4.8 % with `high`.
  - **Face** (`LAY.reverb`): the voice white, then the tail dying as long as it rings, its highs sooner, over five seconds.
- **Decided for both** (Claude's; the user to say): they hear the harmonies and the chorus, not each other; the duck listens to the voice alone;
  the Send is on the way in, so a word can be thrown; off until asked for (the page draws them on), so a song made before them is as it was.
