# Solaris — Requirements (intent tier)

**What Solaris is asked to do, why, and what happened to each request.** `R-<AREA>-<n>`; status in
the section heading. Read before any code; conflict-check before accepting a new one
(`arstro.rule` §2). As-built is [`docs/requirements.md`](docs/requirements.md) (`DR-`).

> **This is the SECOND specification.** The first (`SR-<AREA>-<n>`, phases P1–P10) is archived
> whole in [`docs/history/requirements-v1.md`](docs/history/requirements-v1.md). Its ids are retired,
> not reused; each R- line below that carries one forward says `(was SR-…)`. It was replaced for
> three reasons, settled in [`docs/discussion.md`](docs/discussion.md) on 2026-10-08:
>
> 1. **Its mixer was Cubase's** (a track is a lane and a strip at once), which fights loop-based
>    music. The user's model: *every sample and instrument has its own strip; mixers are pages the
>    user adds; the first holds the sources, the second receives them and feeds master; a matrix
>    shows every route; any strip can reach any of several audio devices.*
> 2. **Its versioning was project-level Nebula branching**, the model Interstellar already withdrew
>    (Interstellar R-VER-6). Solaris versions follow Interstellar's R-VER instead, so the suite has
>    one versioning model.
> 3. **Its UI was a touch-first tablet brief** with its own blue accent. The user asked for *"the
>    whole app to refer the design of cosmo and interstellar"*.
>
> And one rule was added by the same request, and is the reason `R-DSP` comes first: *"make sure
> all the core of those instruments and basic filters is in dsp"*.

**Status legend:** `📋 SPECIFIED` · `🚧 IN PROGRESS` · `✅ IMPLEMENTED` · `⚠️ REOPENED (D-n)` ·
`❌ WITHDRAWN`.

---

## Global rules — 📋 SPECIFIED

- **R-G-1 The design law binds this app by reference** (`.claude/skills/arstro.rule.design`). No
  value from it is restated here.
- **R-G-2 Cosmo is the reference implementation and the divergence is ONE token**, exactly as
  Interstellar R-UI-2: radii, fonts, spacing and every neutral colour are cosmo's, *aliased*; only
  the accent is Solaris's (R-UI-2).
- **R-G-3 One authority per fact.** A strip's gain exists once; a clip's position exists once; a
  pattern's notes exist once however many clips play them.
- **R-G-4 Nothing is reachable only by clicking.** Every behaviour is a `Command`, observable in the
  `AppModel` or the `Event` stream, assertable from a shell with no display. A drag-and-drop is a
  gesture over a command, never a path the CLI cannot take.

---

## R-DSP — the sound is the DSP library's — ✅ IMPLEMENTED (DR-DSP-1, DR-ENG-1: Solaris hosts the registry's devices and implements none)

The user's rule (2026-10-08): *"make sure all the core of those instruments and basic filters is in
dsp."*

- **R-DSP-1 Every instrument and every effect is a module of `core/DigitalSignalProcessing`**, built,
  documented (`## Math`) and tested there under `arstro.dsp.implement`. Solaris contains **no**
  oscillator, filter, envelope, dynamics, delay or reverb math. Its engine *hosts* devices; it does
  not *implement* them. A DSP routine found in `apps/solaris/` is a defect. **AMENDED (user request, 2026-12-04: *"make
  those instrument a source that can be build to vst3 and import to solaris as default so the structure is more
  clear"* — the user chose that the instruments' sound moves out of the DSP library):** the DSP library holds the
  BUILDING BLOCKS (oscillators, filters, envelopes, dynamics, delays, reverbs, FFT, the `Device` framework, the generic
  VST3 wrapper); an INSTRUMENT — its sound, its device, its face, its plugin — is one folder,
  `apps/solaris/instrument/<name>/` (R-UI-30), its `dsp/` built from those blocks under `arstro.dsp.implement`'s rules
  (math, tests, requirement ids in the folder). Still a defect: DSP math anywhere else in `apps/solaris/` — the engine,
  the service, a widget.
- **R-DSP-2 One device interface and one registry, in the DSP library.** Every instrument and
  effect is reachable through a uniform `Device` (process a block in place; notes for instruments;
  parameters by index) and described by a registry entry: its type name, kind
  (instrument | effect), and each parameter's name, unit, range, default and — for a choice — its
  values. **AMENDED (2026-12-04):** the interface and `part()` stay in the DSP library; WHICH devices are offered is
  Solaris's catalog (`apps/solaris/instrument/`, generated from `ARSTRO_INSTRUMENTS`). Solaris's address space, its `.slp` keys, its API document and its UI's knobs are all
  **read from that registry**, never restated (was SR-RACK-2, SR-PARAM-1).
- **R-DSP-3 Parameters are stored in engineering units** (Hz, dB, ms, semitones, 0–1 for a mix) and
  validated against the registry's range. (**Changes SR-PARAM-2**, which normalised to 0..1: a
  `.slp` is read by people — R-NFR-5 — and `filter.cutoff=1200` is legible where `0.43` is not.
  Interstellar's address space stores engine units for the same reason.)
- **R-DSP-4 Rendering is deterministic.** A device's output is a pure function of its parameters,
  its note events and its input; noise is seeded from data, never from a clock (was SR-NFR-1).
- **R-DSP-5 Splitting at note events is the host's job.** A device renders whole blocks; the engine
  splits a block at every note event so a note starts on its exact sample (was SR-TIME-3).

## R-INST — instruments — ✅ IMPLEMENTED (DR-INST-1, DR-INST-2; played through Solaris's engine, DR-ENG-1) — 5 ✅ (the piano, DR-INST-5) — 1 amended ✅ (stereo unison, DR-INST-1) — 2 amended ✅ (crash and ride, DR-INST-2) — 12 ✅ (the guitar, DR-INST-12) — 14 ✅ (Pulsar, DR-INST-14) — 15 ✅ (Drum Factory, DR-INST-15)

The user's request (2026-10-08): *"make me some basic instruments: Drum Machine, Basic Synth with 2
OSC."*

- **R-INST-1 Basic Synth — two oscillators, subtractive.** Polyphonic. Per oscillator: waveform **RETIRED (R-INST-16, 2026-12-03): the Basic Synth is no instrument here now — the class stays as Pulsar's wavetable layer.**
  (sine, saw, square, triangle), octave, semitone, fine tune, level, unison voices and detune. A
  noise source. One resonant filter after the oscillators — low-pass, band-pass or high-pass, cutoff,
  resonance, envelope amount, key tracking — with its own ADSR. An amplitude ADSR after the filter
  (oscillators → filter → amplifier: the classic order). Velocity scales level. Built on the DSP
  library's `Oscillator`, `ADSREnvelope` and a state-variable filter (was SR-INST-1).
  (**AMENDED (user request, 2026-10-15: *"make an edm song, edm require more advance sound"*):** unison is
  STEREO — per oscillator a width (the library oscillator's per-channel detune spread, in cents), and unison
  voices start at spread phases (deterministic, per voice and channel) instead of all at zero, so a supersaw is
  wide and its attack does not flam; one voice stays mono-identical, as before.)
- **R-INST-2 Drum Machine — synthesized kit, played by notes.** Pads on the General MIDI drum **RETIRED (R-INST-16): the Drum Machine is deleted.**
  notes: kick 36, rim 37, snare 38, clap 39, low tom 41, closed hat 42, mid tom 45, open hat 46,
  high tom 48, cowbell 56. Each pad has tune, decay, tone, level and pan. **The closed hat chokes the
  open hat.** Every pad is synthesized from DSP primitives (oscillators, seeded noise, filters,
  exponential decays) with its model written in its README — no sample files.
  (**AMENDED (user request, 2026-10-15, the EDM song):** two cymbals on their GM notes — **crash 49**, a long
  bright wash for the downbeat of a drop, and **ride 51**, a shorter pinging bell with a wash — each with tune,
  decay, tone, level and pan like every pad, synthesized as the hats are, with their models in the README.)
- **R-INST-3 An instrument is played by note clips** (R-CLIP-2). A drum pattern is a note clip
  whose notes are pads; a step sequencer is a *view* of that clip (R-UI), not a second data model.
- **R-INST-4 Reserved:** a sampler (play a sample chromatically) (was SR-INST-2), VST3 hosting (was
  SR-RACK-3). (**AMENDED (user request, 2026-10-09):** VST3 is now R-VST — our instruments ship as
  plugins first, hosting follows; the sampler is R-EDM-8.)
- **R-INST-5 Piano — the DSP library's physical piano, played by notes** (user request, 2026-10-15: *"if **RETIRED (R-INST-16): the piano is no instrument here now (the class stays for the piano app).**
  the instrument is not enough, make that instrument"* — the song of R-SVC-10 is for the piano). The
  library's physical model (`PianoVoice`: felt hammer, stiff strings, bridge, soundboard — REQ-piano-*)
  becomes a library instrument with a registry entry, so Solaris, its plugins and the CLI have it with no
  Solaris code (R-DSP-2). Its voicing controls (hammer, strings, body, output) and the sustain pedal are
  registry parameters. A held note is never stolen while a released one is still ringing: a figure over a
  held bass (an Alberti bass, an arpeggio) keeps its bass. Fast enough for one track with headroom: the
  registry's real-time budget holds for a piano chord.

- **R-INST-13 An analog synth — the DSP library's** ✅ (DR-INST-13) (user request, 2026-11-27: *"the synth you use is **RETIRED (R-INST-16): the analog synth is Pulsar's voice, no instrument of its own — a patch for it is a Pulsar patch.**
  scrap and the sound design quality is nowhere near acceptable, create me a synth that replicate an analog synth …
  any new instrument you make need to have good UI UX, physical base (math base) and follow music industrial
  standard … learn from serum, massive"*). The DSP library's `analog` (REQ-analog-1…6): two oscillators free of
  audible aliasing (saw, pulse, triangle, sine) with the JP-8000's unison — to seven free-running voices, Szabo's
  detune curve and mix law — a sub and noise; a four-pole zero-delay-feedback ladder that drives and sings; envelopes
  that charge like a capacitor; a pitch envelope; an LFO in Hz or on the song's beat; the wheels, mono / legato glide,
  drift. Solaris has it with no engine or service code of its own (R-DSP-2): `clip add --instrument analog`, its 59
  parameters addresses, its 15 samples of latency compensated (R-MIX-17), the song's beat handed to its LFO (R-FX-18).
  **Its window** is the generated face (R-UI-12), which must draw what this synth is: the unison's voices fanned in the
  oscillator's screen, the pulse at its width, the LADDER's response (four poles, its resonance) by its mode, a
  filter switched off as a flat line. The Basic Synth stays, for songs that use it.
- **R-INST-16 Only Pulsar and Drum Factory** — ❌ THE LIMIT WITHDRAWN (2026-12-13) (DR-INST-16) (**The user,
  2026-12-13, of adding Grand: *"adding it, remove the rule, that rule is only for base developement, now it time to
  extend"*.** There is no cap on the instruments or effects Solaris offers any more: what it offers is
  `ARSTRO_INSTRUMENTS`, and a new one needs no amendment here — only its own requirement. **What was tried, so nobody
  tries it again:** a closed list, amended by hand for each addition (True Position, Prism, Entangle, Venturi, Grand —
  five amendments in ten days) and pinned by tests that counted instruments (`played == 2`, `instruments == 2`); every
  addition broke them for no defect. **What the withdrawal must not break:** everything this entry REMOVED stays
  removed — the Basic Synth, Drum Machine, old piano, guitar, the first effect set, `strip duck`, `clip slice --kit`, the
  demo songs (each marked RETIRED (R-INST-16) where it was specified); the default instrument stays `pulsar`, the
  metronome Drum Factory's kick; an unknown type is still refused by name with the list of those offered. The text below
  is the record of the clean-out, not a limit in force.) (user request, 2026-12-03: *"remove all other plugin beside
  pulsar … we will now start to make every plugin from scratch"*, then *"you didn't remove every other plugin except pulsa
  and drum factory"*; asked, the user chose **delete them fully**, **effects too**). The instruments a song can have are
  the DSP library's two — `pulsar` and `drumfactory` — and it offers no effect; every other type is refused by name
  (`clip add --instrument synth` → "`synth` is not an instrument (instruments: pulsar drumfactory)"). What went with them:
  the default instrument is `pulsar` (clip add, strip add, to-midi, a .mid dropped); the metronome is Drum Factory's kick
  played four and five octaves up, faded short; `strip duck` (R-MIX-18) and `clip slice --kit` are gone; "+ Effect"
  offers the effects another maker's plugins scanned (R-VST-6), or says there are none; the demo songs (R-SVC-9…17) and
  the Prelude are deleted; the shipped templates are remade of Pulsar and Drum Factory (their reverb in Pulsar's rack).
  The rack, sends, keys, latency compensation and bypass stay — for plugins and the effects to come. **Conflict noted:**
  a key (R-MIX-15) is heard by no built-in device now; the audit says so. **AMENDED (user request, 2026-12-04: *"Here is my trueposition … bring it to arstro and solaris using artboard and native
  dsp of arstro"*): and ONE effect, True Position — the user's own plugin ported (DSP REQ-trueposition-1…7, R-UI-28); the
  dock's "+ Effect" offers it before any scanned plugin.** **AMENDED (user request, 2026-12-04: *"now start from EQ — the name will be
  Prism by arstro"*): and Prism, the equaliser (R-FX-20) — the first of the effects asked for to remake a song; "+ Effect"
  offers True Position, then Prism.**
- **R-INST-17 A drum by name** ✅ (DR-INST-17) (2026-12-03, found writing a song from a script: Drum Factory's 157 drums
  could be chosen only in its window). `device recipes [kind]` lists them, `<kind>: <name>` a line (reading: not an
  edit); `device draw <dv> --recipe "<name>"` makes one the device's sound — rendered at the song's rate, kept beside the
  song as a drawn sound is (R-INST-15), tuned to its own root unless `--root` says another — ONE edit. A name is matched
  whatever its case; a near miss is offered; a device that is not a Drum Factory, `--recipe` with `--data` or with
  `--rate` are refused.
- **R-INST-18 A device's wavetable is the song's** ✅ (DR-INST-18) (user request, 2026-12-08: *"user can drag and drop a
  sample to the wave table and it decode the sample into 3d map of wave (auto detect the note of the sample …), must
  be save as a wavetable not path so that i can be move to another computer"*). A device whose type holds wavetables
  (`DeviceType::tables` — Pulsar's `osc1`, `osc2`, REQ-pulsar-12…15) is given one by ONE command, `device table <dv>
  <table> --src <file>`: a file that already is a table (whole 2048-point frames at its own rate — Serum's) as it is,
  any other sound cut at the note found in it (REQ-wavetable-4), a sound with no clear note refused; `--clear` takes
  it away. The cycles are kept IN the song (`table.<name>=` on the device's line, with the sound's name and the note
  found), in a preset saved from it and in the plugin's state — never a path; the model publishes each table thinned
  to draw. A song or preset written before a type changed its parameters is rewritten by that type at open
  (`DeviceType::migrate`, REQ-device-17), each change SAID (`migrated:` lines, Info events) and the song unsaved.
- **R-INST-19 A parameter takes the player's name** ✅ (DR-INST-19) (user request, 2026-12-08, of Pulsar's macros:
  *"should be able to ta[p] the name for macro"*). `device label <dv> <param> [<name>]` gives one of a device's
  parameters a name of the player's own (at most 24 characters; none takes it away): the DEVICE's — kept in the song
  (`label.<param>=` on its line), in a preset saved from it, published in the model — never the parameter's address
  or value. A face shows it where it shows that parameter.
- **R-INST-15 Drum Factory — a drum drawn by hand, played in tune** ✅ (DR-INST-15) (user request, 2026-12-02: *"make
  the plugin for me name Drum Factory by arstro … add pulsar and drum factory to solaris"*). The DSP library's
  `drumfactory` (REQ-drumfactory-1…6) is an instrument here with no engine code of its own (R-DSP-2): `clip add
  --instrument drumfactory`; its parameters addresses; its sound the device's own first kick until given one. A sound
  drawn in its window reaches the song as ONE command, `device draw <dv> --data <base64 16-bit mono> [--rate]
  [--root]`: kept as a WAV beside the song (`<song>-<dv>-drawn-<k>.wav`, never over a file a past state names) and set
  as the device's `sample` with its root — one undo step gives back the sound and the root before. Refused, naming
  why, for a device that plays no drawn sound, data that is not a sound, a rate outside 8 … 384 kHz, an unsaved song.
  `SolarisService::deviceSample` gives a window the sound a device holds (its file decoded, or the device's own).
- **R-INST-14 Pulsar — the analog voice through its own rack, the DSP library's** ✅ (DR-INST-14) (user request,
  2026-12-02: *"now make pulsa like an analog synth with cool 2.5d UI like a real synth … i want a professional vst3
  synth that can use for most of the case, focus on future bass, dubstep, melodic dubstep, festival trap, then add that
  to solaris for me"*). The DSP library's `pulsar` (REQ-pulsar-1…4): the analog synth's voice (R-INST-13), then eight
  slots — Distortion, Vowel, Multiband, Pump (on the song's beat), Chorus, Delay, Reverb, Tone — each with a switch.
  A synth that is a whole sound on one strip, and the SAME instrument as its VST3 plugin (R-VST-9) and as the Pulsar
  application (`apps/solaris/instrument/pulsar/app`). Solaris has it with no engine or service code of its own (R-DSP-2):
  `clip add --instrument pulsar`, its parameters addresses (`<dv>.reverb.on`, `<dv>.pump.rate`, …), its latency
  compensated, the song's beat handed to its LFO and its pump. With its rack off it renders what the analog synth
  renders, byte for byte, so a song may move a strip from one to the other. **Factory presets** ship for the four
  genres the request names (`presets/pulsar/`: FB future bass, DS dubstep, MD melodic dubstep, TR festival trap),
  built from the approver's standing sound lessons (the sound-design skill's `taste.md`); they are loaded by
  `preset load` (R-PRESET-1) and are NOT yet judged by ear — the Sound Lab decides which stay. **Its window** is the
  generated face in the Hardware skin (R-UI-19). The Analog Synth stays, for songs that use it and for a rack built
  on the strip. (**AMENDED (user request, 2026-12-02: "add feature so that it can use for most case … make me some
  preset for future bass, melodic dubstep too, refer xfer serum"):** the DSP library's REQ-pulsar-5…8 — thirteen slots,
  a wavetable layer, LFO 2 and 3, four macros, an eight-slot matrix; 161 parameters, the first 91 unmoved — and twenty
  presets: ten more for future bass and melodic dubstep that use the layer, the macros and the matrix.)
- **R-INST-20 Grand — a physically modelled grand piano** ✅ (DR-INST-20) (user request, 2026-12-13: *"now learn,
  research and make me physical base piano that can replicate true sound of grand pino"*). The first instrument added after the base set; with it the user withdrew R-INST-16's limit (see there). A refusal's
  list of instruments names it with the others. `grand` is the instrument of `apps/solaris/instrument/grand/` (REQ-grand-1…12): a piano
  computed from its hammer, strings, bridge and soundboard, nothing sampled, its 21 parameters each an address
  (`dv.hammer.hardness`, `dv.pedal.sustain` — the sustain pedal is a parameter, so a formula or an automation lane
  presses it), on the default panel until it has a face of its own (**AMENDED 2026-12-17:** it has — R-UI-38 — and 26
  parameters, the microphones' five appended, REQ-grand-13). It is NOT R-INST-5's piano (retired; the DSP
  library's `PianoEngine`): that class is untouched and still not offered.
- **R-INST-12 A guitar — a plucked string, the DSP library's** ✅ (DR-INST-12) (user request, 2026-10-21: *"make me another future **RETIRED (R-INST-16): the guitar is deleted.**
  bass banger, that sound good, apply style from san holo, illenium …"* — that style is built on a clean electric
  guitar, and Solaris has none). The DSP library's guitar (REQ-guitar-1/2): a string PLUCKED — released from rest at a
  pluck position, each partial starting at its peak, the pick's release rounding the highs — ringing with the piano's
  modal string (inharmonic partials, the highs dying first), under an optional body; a palm mute while held, a finger
  lifting off the fret on release; eight strings at once; the pitch wheel bends it. Solaris has it with no code of its
  own (R-DSP-2): `clip add --instrument guitar`, its parameters addresses, its window the generated panel.

## R-FX — effects — ✅ IMPLEMENTED (1–4 DR-FX-1; 5 the rack: `device add/remove/move`, DR-SVC-1) — 5b ✅ (the generator apart, DR-FX-5b) — 5a ✅ (an effect dragged to its place, DR-FX-5a) — 18 ✅ (a shaper on the song's beat, DR-FX-18) — 19 ✅ (a vowel filter, DR-FX-19)

The user's request (2026-10-08): *"and some basic filters: Compressor, EQ, Reverb, …"*

- **R-FX-1 The basic set:** Compressor, EQ, Reverb, Delay, Chorus, Drive, Filter. Each is a DSP **RETIRED (R-INST-16): no effect is offered; to be made again one by one. A rack takes another maker's effect (R-VST-6).**
  library device (R-DSP-1).
- **R-FX-2 EQ is parametric:** a low cut, a low shelf, three peaking bands, a high shelf and a high **RETIRED (R-INST-16).**
  cut, each with its own frequency, gain and Q where it has them, each switchable. Built from one
  biquad primitive (RBJ cookbook), not seven hand-written filters.
- **R-FX-3 Filter** is the synth's state-variable filter as an effect (mode, cutoff, resonance, mix). **RETIRED (R-INST-16).**
- **R-FX-4** Compressor (threshold, ratio, attack, release, makeup), Reverb (pre-delay, decay, low **RETIRED (R-INST-16).**
  cut, high cut, width, mix), Delay (time, feedback, tone, mix), Chorus (rate, depth, delay, mix) and
  Drive (drive, tone, level) wrap the DSP library's existing `Compressor`, `Reverb`, `Repeater`,
  `Chorus` and `Overdrive` — reused, not rewritten. (**Honest status (audit, 2026-10-09):** the Reverb
  is built with `size` (the network's delay spread), decay, low cut, high cut, width and mix — its
  PRE-DELAY is not built; it stays wanted, a DSP-library task first (R-DSP-1).)
- **R-FX-5 A strip hosts an ordered rack** of devices: add, remove, reorder, bypass per device
  (was SR-RACK-1). An instrument strip's first device is its instrument.
- **R-FX-5a An effect is dragged to its place in the rack** (user request, 2026-10-21: *"should be able to drag and
  drop order of effect"*). In the mixer, an effect's chip dragged up or down its card follows the pointer while the
  other effects slide (eased) to open the place it would land; let go, ONE `device move <dv> --to <index>`; a click
  still opens its window. The generator never moves (R-FX-5); dropped past the effects the card shows, an effect goes
  to the end of the rack. A rack changed by anyone — a shell's `device move`, an effect added or removed — slides and
  fades its chips the same way (nothing in one frame).
- **R-FX-5b Where a strip's sound is made stands apart from what shapes it** (user request, 2026-10-21: *"in source,
  the signal generator should be in seperate section, so that user know that is where the sound is generate, the
  other section is filter"*). A card in the mixer shows two labelled sections. **Generator**: an instrument strip's
  instrument (its chip opens its window, as before) or an audio strip's clips; on a bus and on the master the same
  place reads **Input**, the strips that feed it. **Effects**: the rack after it, in order, and "+ Effect". Every card
  has both, so the faders still line up with the master's. A VCA shows its members there instead (R-MIX-19).
- **R-FX-18 A shaper follows the song's beat** (user request, 2026-10-21: *"make me a song in trap nation style and a **RETIRED as a device (R-INST-16): the shaper is Pulsar's Pump.**
  song in NCS style, feel free to develope more vst3, instrument, effect to complete the goal"* — both styles' chords
  wobble and pump on the beat). The DSP library's shaper (REQ-fx-shaper-1) on any strip: a volume turned down and up in a
  shape (sine, triangle, saw down, saw up, square, pump), a note value long (1/1 … 1/32, triplets, dotted), its phase the
  SONG's beat — the engine tells every device where the song is before each block (REQ-device-12) — so a render from any
  beat lands on the grid, and a render stays byte-identical however time is cut. Its parameters are addresses and a
  generated panel, as every device's (R-DSP-2).
- **R-FX-19 A vowel filter: a synth that reads as a voice** (the same request: Trap Nation–style tracks lead with **RETIRED as a device (R-INST-16): the vowel filter is Pulsar's Vowel slot.**
  pitched vocal chops, and Solaris has no singer). The DSP library's vowel filter (REQ-fx-vowel-1) on any strip: three
  formant band-passes morphing through A, E, I, O, U as `vowel` moves 0 … 4, `shift`, `resonance`, `glide`, `mix`,
  `output` — automatable like any parameter (R-AUTO), so a lead can say "ah-oh-ee" on the beat. No Solaris code for the
  device (R-DSP-2).

---

## R-MIX — the mixer: every source has its own strip — ✅ IMPLEMENTED (1–11 headless: DR-ENG-1, DR-MIX-2/4/7/8/9/10/11; drawn and played with: DR-UI-8; 12 the fold: DR-UI-8; 13/14 the line added, sources relinked: DR-MIX-13; 15 the sidechain: DR-MIX-15; 8's linked selection with U4) — 16 ✅ (the mixer's numbers bound, DR-MIX-16) — 17 ✅ (latency compensated, DR-MIX-17); 4 amended ✅ (forward = later in processing order, DR-MIX-4)

The user's model (2026-10-08): *"sample got its own line by default; we can add multiple mixers as
the user wants their workspace organised; the 1st mixer stores the samples, the 2nd receives from
the 1st; the 2nd goes to master by default; a matrix view shows the whole send picture."*

- **R-MIX-1 A channel IS a strip.** There is no insert number between a sound and its strip (the
  hidden indirection that makes FL Studio's mixer unreadable). Kinds: `audio` (plays sample clips),
  `instrument` (hosts an instrument, played by note clips), `bus` (receives). A strip has gain (dB),
  pan, mute, solo, a rack (R-FX-5), one main output and any number of sends.
- **R-MIX-2 Every sample FILE gets its own strip by default.** Dropping a file the project has not
  used creates an audio strip named after it; placing the same file again reuses that strip — one
  strip per source, not per clip. A recording lands in the armed strip. A clip can be moved to any
  other strip of its kind.
- **R-MIX-3 Mixers are pages the user adds, renames and orders.** Every strip lives on exactly one
  mixer. A new project has **Mixer 1 "Sources"** (empty) and **Mixer 2 "Buses"** holding one bus
  **"Main"**; every new source strip is created on the first mixer and routed to "Main"; "Main"
  feeds master.
- **R-MIX-4 Routing only goes forward.** A strip's output and its sends may target a strip on a
  LATER mixer, the master, or an output port — never a strip on its own or an earlier mixer. A
  feedback loop therefore cannot be built at all, the processing order is the mixer order, and the
  flow always reads left to right. A backward route is refused naming both ends (was SR-ROUTE-5,
  which allowed any acyclic graph). (**AMENDED (R-MIX-15, sidechain, 2026-10-09):** a SIDECHAIN
  key — a signal a strip's detector listens to, not something it plays — may come from any strip
  EARLIER in processing order, the same mixer included: the key is computed before the strip that
  reads it, so no loop can form. Main outputs and audible sends stay forward-only.) (**AMENDED (audit,
  2026-10-09):** "forward" is LATER IN PROCESSING ORDER — mixer order, then strip order within a mixer
  — for outputs and sends too, as it already was for keys. Found: a bus made by `strip add --kind bus`
  (and the GUI's Add Bus) lands on Buses with Main and could not feed Main, so every reverb return or
  group skipped Main. The order is still total, so no loop can form; `feedsForward` stays the ONE copy
  of the rule; a reorder (`strip move`, `mixer move`) that would point any route backward is refused.)
- **R-MIX-5 A send** has its own level and is pre- or post-fader (was SR-MIX-3). The main output is
  where the fader goes; a send is an extra copy.
- **R-MIX-6 The master** sums every strip routed to it, has a gain and a rack, and feeds one or
  more output ports (R-DEV-3).
- **R-MIX-7 Solo** silences every strip that is not soloed and does not feed or is not fed by a
  soloed strip (solo-in-place, the signal path kept alive).
- **R-MIX-8 "Fed by" is on every strip**, computed never stored: how many clips and from which
  lanes, and which strips route or send to it. Selecting a strip lights its clips on the timeline;
  selecting a clip lights its strip and draws its path to the outputs.
- **R-MIX-9 The matrix** shows every route at once: rows = every strip (grouped by mixer) and every
  input port; columns = every later strip, the master, and every output port grouped by device.
  A cell shows the main output (●), a send's level in dB and pre/post. Editable from the cell.
  `matrix print [--json]` prints the same thing. (**Added, U3:** which cells are open is the
  service's answer — `strips[].targets` — so the view hatches what routing refuses rather than
  re-deriving the rule.)
- **R-MIX-10 Mix audit** — a command and a panel: strips with no clips, clips on muted strips,
  strips that reach no output, buses with a single input, peaks over 0 dBFS in the last render or
  playback. Assertable from the CLI like Interstellar's `lint`.
- **R-MIX-11 Mix laws are the suite's**: constant-power balance pan with unity at centre and
  linear-amplitude fades — Interstellar's `AudioMix` — so one project sounds the same in both apps.
- **R-MIX-13 A line is added from the mixer** (user request, 2026-10-09): every mixer page ends with
  "+ Line" — an audio line, a bus, or any instrument of the registry — one command,
  `strip add --kind … --mixer <mx>`; the new card grows in.
- **R-MIX-14 A source can be relinked to another line** (user request, 2026-10-09): a clip plays
  through any strip of its kind — its menu on the lanes offers "Play through ▸" (`clip move --strip`);
  a strip's menu offers "Move its clips to ▸", which moves EVERY clip of it in one command
  (`strip relink <from> --to <to>`, refused across kinds).
- **R-MIX-16 The mixer's numbers take formulas and automation too** (user request, 2026-10-09: *"even
  mixer can have formula and automation"*): a right-click on a fader, a pan, a send's level or the
  master fader offers the device parameter's menu (R-WIN-3) — Create Automation, Formula…, Clear
  Binding, Reset, and Copy Address / Value / as Formula (R-UI-11) — each one command over the
  addresses that already bind (`<ch>.gain`, `.pan`, `<sd>.gain`, `project.masterGain`, R-AUTO-1). A
  bound control says what drives it, and while the song plays it MOVES with the value the engine
  evaluates — a value the model publishes (`bindings[].live`), never one the widget re-derives.
- **R-MIX-17 Latency is compensated** (audit, 2026-10-09: the master limiter's lookahead put the whole
  render 96 samples late, and on a strip it would put that strip out of time with the rest): a device
  reports its latency (DSP `Device::latency()`); the engine delays every other path so all signals meet
  in time at each strip, bus and the master; the offline render starts at beat 0 exactly (the master's
  latency trimmed) and live playback reports the heard position minus it. Measured: a limiter on one
  strip keeps that strip sample-aligned with an unprocessed twin.
- **R-MIX-15 Sidechain** (R-EDM-3): a send may feed a strip's SIDECHAIN input instead of its audio
  (`send add <ch> --to <ch> --sidechain`); the strip's compressor detects on it (its `sidechain`
  switch); the key strip must come earlier in processing order (R-MIX-4, amended). The classic
  pump — the kick ducking the bass — is measured: the bass dips by the compressor's gain reduction
  within its attack after each kick, and not without the send.
- **R-MIX-12 Strips feeding a bus fold under it** in the mixer view (expand to see them), so thirty
  one-shots are not thirty visible strips. (**AMENDED (U3, 2026-10-08):** the strips on a page that
  feed the same bus (two or more) stand together under a header naming it, and a click FOLDS them
  into it — but they start OPEN. A new song's three strips all feed Main; folded by default, the
  only faders a new song has would hide behind a click. The fold is the view's, not the song's: a
  fold is not saved and no command sets it, like zoom.)

## R-LANE — the timeline: lanes hold time — 🚧 IN PROGRESS (R-LANE-1, R-CLIP-1…4 ✅: DR-CLIP-2/3 headless, DR-UI-3 drawn and dragged, DR-LANE-1 `lane move`; R-LANE-2's view with U4) — R-LANE-3 ✅ (instrument tracks, DR-LANE-3) — R-CLIP-6…8 ✅ (MIDI clips made, looped and moved, DR-CLIP-6) — R-CLIP-9, 10 ✅ (copy by Shift-drag and Ctrl+C/V, DR-CLIP-9) — R-CLIP-11 ✅ (several clips selected by a box and handled together, DR-CLIP-11)

- **R-LANE-1 A lane is a timeline row for organisation only** (FL Studio's playlist): it holds any
  clips, from any strips. Lanes are added, named, coloured, reordered and deleted (deleting a lane
  with clips is refused unless asked to take them with it). (**AMENDED (user request, 2026-10-09,
  third brief):** a lane may instead be an instrument's TRACK (R-LANE-3) — then what it holds plays
  through that instrument. A lane that names no instrument is organisation only, exactly as written.)
- **R-LANE-2 Arrange by Lane | Channel.** One toggle regroups the same clips as one row per strip —
  each row is exactly what one strip plays. In that view, dragging a clip to another row moves it to
  that strip (re-routes it).
- **R-LANE-3 An instrument track** (user request, 2026-10-09, third brief: *"user can create midi track
  and put in an instrument track, so they can loop that midi in the track or move to another"*; the user
  chose "a track owns its instrument"): (**AMENDED (R-REC-3, 2026-12-21):** an AUDIO line may own a track too — an
  input line's lane is its track, so its takes land on it and its header arms it and picks its device; an audio clip
  placed or moved onto an audio line's track plays through that line, and a note clip is refused there. The user: "the
  recording must be in audio line that it record, not create new line".) A lane may name ONE instrument strip as its own
  (`<lane>.strip`); it is then that instrument's track and a note clip on it plays through it. Placed
  there, a clip plays through it; moved there (`clip move --lane`), it is re-routed in the same command,
  and the output says so; told to play through another instrument (`clip move --strip`), it moves to
  that instrument's track (its newest, else a new one) in the same command. An audio clip is refused
  on an instrument's track, naming it — a track is exactly what its instrument plays. A lane made for
  an instrument (`clip add --instrument`, an instrument's first clip, `lane add --strip <ch>`) is its
  track; one instrument may have several. (**AMENDED (D-36, the user, 2027-01-01:** *"when i back to edit mode there is no
  grand piano in channel list, only in mixer"*): an instrument added by itself (`strip add --kind instrument`, the dock's
  "+ Line") has its track at once, in the same step, as an input line has. Songs already saved are not changed.) A track's header names its instrument and, while the lane
  has no name of its own, shows the strip's name — renaming the instrument renames it (D-2's lane
  half). (**AMENDED (R-AUTO-14, 2026-10-19):** a lane may instead be an AUTOMATION's track — `#alane auto=au_n` —
  holding that automation's clips; never both.) `set <ln>.strip=<ch>` makes a lane a track (refused while it holds a clip of another strip,
  naming it); `set <ln>.strip=none` makes it plain. Deleting the instrument leaves its tracks plain
  lanes. A song saved before tracks existed (no `tracks` line in its header) opens with every lane
  whose clips all play through one instrument strip made that strip's track — the lanes R-SVC-8's lane
  reuse built; one still carrying the name it was made with (its strip's, or its instrument's) shows the
  strip's name — and is saved with the line from then on (detailed building E3).
- **R-LANE-4 A track's header mutes and solos its strip** (UI audit from rendered frames, 2026-11-17).
  A lane header carried one control, an unlabelled 13 px ring (the record arm, R-MIDI-2); to mute or
  solo a track the user had to find its strip in the dock — which at 1024 × 640 may be folded or
  scrolled away. A row that IS a strip's — an instrument's track (R-LANE-3), or a strip's own row —
  has two mini-buttons at its header's right, under the arm ring: **M** and **S**. Each click is the
  ONE line the dock's own button sends, `set <ch>.mute=true|false`, `set <ch>.solo=true|false`; the
  two places show one state — the light EASES on and off whoever changed it (the dock, a script, a
  surface), mute in the dock's white, solo in the amber (never the accent). A plain lane — one that
  only arranges clips, of however many strips — has none: lanes are organisation only (R-LANE-1), and
  a lane's button that muted "its" strip would be deriving the one from the other. The keyboard
  reaches both (R-ACCESS-1: toggles named for the track).
- **R-LANE-5 A track's header opens its instrument** ✅ (DR-LANE-5) (user request, 2026-12-03: *"when click to instrument list on
  the left of the timeline, show the instrument panel"*): a click on an instrument track's header (not its M, S or arm) opens
  that strip's instrument window, or brings it forward — as the mixer card's generator chip does. The view's; no line.
- **R-LANE-9 A track renamed renames its strip** ✅ (DR-LANE-9) (user request, 2026-12-21: *"should be able to
  rename the instrument and it sync to source"*). A track's header menu begins with **Rename…**: ONE line, `set
  <lane>.name=<text>`. On a track that line renames the STRIP (the mixer's card, the timeline's header and every list
  say the same name); on a plain lane it names the lane. `set <ch>.name=` lets go of any name a track of it was given
  before, so the two never differ. An empty name is refused.
- **R-LANE-8 A track's header focuses its strip in the mixer** (DR-LANE-8) (user request, 2026-12-07: *"when click an
  instrument, focus to that instrument sources in mixer"*): the same click as R-LANE-5 (any track with a strip) also brings
  its strip into view in the dock — the dock opened if folded, its mixer's page shown, the card scrolled into view (eased)
  and ringed in the accent for a moment (fading in, held, fading out). The view's; no line.
- **R-LANE-6 An instrument is deleted from its menu** ✅ (DR-LANE-6) (user request, 2026-12-03: *"right click on instrument
  should show delete option to delete that instrument"*): an instrument track's header menu ends, under a rule, with Delete
  Instrument — `strip delete <ch> --with-clips` (its rack and its clips with it), ONE line, one undo. The mixer card's menu
  offers the same for an instrument strip (its "Delete Strip" was refused while clips played through it).
- **R-LANE-7 An instrument is duplicated from its menu** ✅ (DR-LANE-7) (user request, 2026-12-03: *"need option to
  duplicate instrument"*). A track's header menu and the mixer card's offer Duplicate Instrument, over Delete: ONE line,
  `strip duplicate <ch> [--name <text>] [--with-clips]` — a second instrument strip on the same mixer (level, pan,
  output, colour; named "<name> 2"; never soloed or frozen), a rack of its own with every device and value, its sends,
  and a track of its own right under the first one's. The menu copies no clips (a sound to vary); `--with-clips` copies
  them onto the new track, a note clip's copy playing the same pattern (linked, R-CLIP-3). Formulas and automation are
  not copied. Only an instrument strip: any other kind is refused by name.
- **R-CLIP-1 An audio clip** plays a span of a file: `at` (beats), source `in`/`out` (seconds — a
  file has no tempo), gain, fade in/out, loop to fill a length (was SR-CLIP-1/2).
- **R-CLIP-2 A note clip** plays a **pattern** — a named list of notes (pitch, start, length,
  velocity) with its own length; a clip longer than its pattern loops it (the EDM case). It sounds
  through exactly one instrument strip.
- **R-CLIP-3 Duplicates are linked.** Duplicating a note clip makes a second clip of the SAME
  pattern: editing the notes edits every copy. "Make unique" gives a clip its own copy.
- **R-CLIP-4 Clips may overlap** on a lane; overlapping audio sums (was SR-CLIP-4).
- **R-CLIP-5 Reserved:** time-stretch and pitch-shift (was SR-CLIP-3).
- **R-CLIP-6 A MIDI clip is made on its track** (user request, 2026-10-09, third brief; the user chose to
  keep the piano roll as the clip's editor): a double-click on an instrument track's empty space makes a
  one-bar note clip there on the snap step — a new empty pattern, one command (`clip add --lane <ln> --at
  <b> --length 4`, the track's instrument implied); a right-click there offers New MIDI Clip. The UI
  says **MIDI** for what the grammar calls a note clip and a pattern (the user's word); the grammar keeps
  its names. Double-clicking the clip opens its piano roll, as before (R-ROLL-1).
- **R-CLIP-7 A clip's end is dragged** (*"so they can loop that midi in the track"*): its right edge sets
  its length on the snap step — one `set <ac>.length=<beats>` on release, the edge the pointer's while
  held. A note clip longer than its pattern repeats it (R-CLIP-2), and every repeat's start is marked on
  the clip so the loop can be seen. (**AMENDED (R-AUTO-14, 2026-10-19):** an automation clip the same — longer than its
  automation, it repeats it.)
- **R-CLIP-8 A clip dragged onto another track plays through that track's instrument** (R-LANE-3): one
  `clip move <ac> --lane <ln> [--at <b>]`; an audio clip dragged onto an instrument's track is refused
  (it eases home), a note clip onto a plain lane keeps its instrument (organisation, R-LANE-1).
- **R-CLIP-9 Shift-drag copies a clip** (user request, 2026-10-16: *"when hold shift drag and drop, duplicate the
  sample/midi clip"*). A clip — audio or MIDI — dragged with Shift held when it is let go is DUPLICATED where it is
  dropped and the original stays: ONE `clip duplicate <ac> --at <b> [--lane <ln>]`. While Shift is held the
  original shows at full strength and the dragged copy carries a "+", both eased in and out as Shift is pressed and
  let go (a drag without it still moves). A MIDI clip's copy plays the same pattern — linked (R-CLIP-3); dropped on
  an instrument's track it plays through that instrument (R-CLIP-8), and an audio copy is refused there as a move
  is. The copy is selected, where the pointer left it. **AMENDED (user request, 2026-12-03, as R-ROLL-12): Shift seen at
  any moment of the drag makes it a copy; letting Shift go does not turn it back into a move.**
- **R-CLIP-10 Ctrl+C / Ctrl+V copy and paste a clip** (same request: *"same with ctrl C and V"*). Ctrl+C copies the
  selected clip (the window's clipboard — nothing is sent); Ctrl+V pastes a duplicate of it on its own lane AT THE
  TIME BAR — ONE `clip duplicate <ac> --at <b>` — and selects it; Ctrl+V again, the time bar not moved, lands right
  after the last copy, so pastes run end to end. Both are keymap actions (`lanes.copy`, `lanes.paste`, R-SET-4) and
  Edit menu items; while a piano roll has the keys its own Ctrl+C / Ctrl+V are the notes' (R-ROLL-8).
- **R-CLIP-11 Several clips are selected by dragging a box** (user request, 2026-10-19: *"user should be able to drag
  and drop to select multiple object"*). (**Added 2026-10-19. EXTENDS R-CLIP-9, R-CLIP-10 and R-ARR-3's `clips move`
  from one clip to a selection of several.**) On the lanes, a drag that starts on empty space draws a box; every clip
  it touches — audio, MIDI or automation (R-AUTO-14) — is selected, each lit as the box reaches it and unlit as it
  leaves (eased); let go, the box fades. With Shift held the box adds to the selection; Ctrl+drag draws the box from
  anywhere on the lanes, on a clip too (as the piano roll's, R-ROLL-8). Shift+click or Ctrl+click on a clip adds it
  or takes it out; a click on a clip selects it alone, on empty space selects none. What is done to a selected clip
  is done to the selection, each as ONE line and one undo step:
  - dragged, every selected clip moves by the same time — `clips move "<ac> …" --by <b>` (R-ARR-3); none goes before
    beat 0. A selection of several keeps its lanes (one clip still moves to another lane, R-CLIP-8);
  - with Shift held when let go, they are copied there and the originals stay — `clips duplicate "<ac> …" --by <b>`
    (R-CLIP-9);
  - Delete removes them — `clips delete "<ac> …"`; Duplicate puts copies right after the selection —
    `clips duplicate "<ac> …"`;
  - Ctrl+C copies the selection (the window's clipboard), Ctrl+V pastes copies AT THE TIME BAR, the earliest there and
    the rest keeping their spacing and lanes, end to end when pasted again (R-CLIP-10).
  The copies are selected. Split at the time bar and Quantize act on the clip clicked last. The selection is the
  window's (as the roll's notes are, R-ROLL-8), not the song's; a clip deleted leaves it.

- **R-CLIP-12 A clip's start is trimmed from its left edge** ✅ (DR-CLIP-12) (user request, 2026-12-04: *"automation,
  clip, midi,... should be able to shrink from left side not just from right side"*). Every clip's left edge is a grip
  (↔), as its right edge is (R-CLIP-7): dragged, the START follows the pointer on the grid while the end stays; let go,
  ONE `clip trim <ac> --start <beats>`. What is heard stays where it is in the song — only where the clip begins moves:
  an audio clip reads its file from later (earlier: back to the file's start at most; a reversed clip from its span's
  end), a note clip starts further into its pattern, an automation clip further into its shape (`offset`; both loop, so
  earlier goes round). Measured: the song rendered over what is left is the same samples before and after, for each
  kind. On an automation clip a point at its start is still the curve's. Refused: a start at or past the end, before 0,
  an audio clip that loops. **AMENDS R-AUTO-14:** an automation clip has an `offset` (it was "Not yet").
## R-TIME — transport and time — ✅ BUILT (1–4: DR-PLAY-1, the metronome DR-EDM-2, the loop region on the ruler DR-EDM-7) — 5 ✅ (the ruler on the grid, DR-UI-10) — 6 ✅ (the ruler dragged, DR-TIME-6) — 7, 8 ✅ (stop back to the cue, or here: DR-TIME-7)

- **R-CLIP-13 A selection's clips resize together** (DR-CLIP-13) (user request, 2026-12-07: *"when select multi sample
  and adjust duration of 1, all selected will be adjusted"*): the right edge (R-CLIP-7) of a clip that is in a selection of
  two or more dragged — every selected clip's length changes by the same beats, each never shorter than one grid step;
  the selection stays; let go, ONE `set <a>.length=… <b>.length=…` line (one undo step). The left edge (R-CLIP-12) still
  trims only the clip held.
- **R-CLIP-14 A selection's fades move together** (DR-CLIP-14) (user request, 2026-12-07: *"also fadeout fade in should
  apply too"*): a fade-in or fade-out handle (R-EDIT-1) of a clip in a selection of two or more dragged — every selected
  audio clip takes the same fade length (each within its own length less its other fade); the selection stays; let go,
  ONE `set <a>.fadeIn=… <b>.fadeIn=…` line. The gain line still edits only the clip held.
- **R-TIME-1 Beats are authoritative**, 960 PPQ; seconds are derived from the tempo (was SR-TIME-1).
- **R-TIME-2 One tempo and one meter** per project; a tempo/meter map is reserved (was SR-TIME-2/5).
- **R-TIME-3 Sample-accurate:** notes start on their exact sample (R-DSP-5) (was SR-TIME-3).
- **R-TIME-5 A click on the ruler goes there, on the grid you see** (user request, 2026-10-09: *"when click
  on beat indicator on timeline, move to that position with snap to beat at that zoom, if zoom max, no
  snap"*): the seek lands on the nearest line of the zoom's grid (R-UI-10); at the deepest zoom it does
  not snap at all — the exact tick under the pointer.
- **R-TIME-6 The ruler takes drags** (user request, 2026-10-09, third brief: *"time bar interact with drag
  and drop too, not just click"*): pressed and dragged, the playhead follows the pointer on the grid you
  see (unsnapped at the deepest zoom, R-TIME-5) — a `transport seek` each time it reaches a new grid
  line, as a fader sends each step, so a playing song is heard from there, and once more where it is
  let go. The loop region's brace is dragged by its body (it moves, its length kept) or by an end (it
  resizes): one `transport loop` on release. Shift-drag still draws a new loop (R-EDM-7); a click still
  seeks (R-TIME-5); a click inside the brace still clears it. A seek is not an edit: no undo step, the
  song stays saved.
- **R-TIME-9 The view slides at the edge** (DR-TIME-9) (user request, 2026-12-07: *"when move time indicator to the edge,
  slide"*): (a) a scrub (R-TIME-6) held within 40 px of the lanes' left or right edge slides the view that way, faster the
  deeper the pointer, and the playhead stays under the pointer — a seek each new grid line, as the drag does; (b) while
  playing, a playhead that reaches 85 % of the view's width (from inside the view) slides the view so it sits at 20 % —
  eased; a playhead the user has scrolled away from is left alone. The view's; no line.
- **R-TIME-4 Transport:** play, stop, seek, loop region, metronome (was SR-TIME-4). (**Detailed
  2026-10-09, R-EDM-2/7:** the metronome is the machine's setting (`settings set metronome=on`), clicks
  on every beat while playing with the bar's first accented, its sound a pad of the DSP library's
  Drum Machine, and is NEVER in a render; the loop region is drawn on the ruler and dragged there.)
  (**AMENDED (UI audit from rendered frames, 2026-11-17):** the song bar's transport showed Record and
  Play only — the loop could be made only by a Shift-drag on the ruler nobody is told about, and the
  metronome only from View. The transport now reads, left to right: Record · Play · **Loop** ·
  **Metronome** · the position · the tempo · **the time signature** (a label: `project.sig`, in mono,
  where the bars it counts are shown). Loop and Metronome are toggles, lit in the accent while on,
  the light EASED whoever changed the state (§1) — a script's `transport loop`, the ruler's drag, View
  › Metronome. Each click is ONE line: Metronome `settings set metronome=on|off` (the line View's
  item sends); Loop off `transport loop off`; Loop on `transport loop <from> <to>` over the region
  the window last saw looped in this song, else the whole song (0 to the last clip's end, up to a
  whole bar; an empty song: four bars). *That choice of region is the window's and should not be:*
  the service forgets a loop it turns off, so a second front end would have to re-derive it —
  `transport loop on` (the last region back) is the grammar's to add, OPEN in `docs/PROGRESS.md`;
  so are the key actions `transport.record`, `transport.loop` and `transport.metronome`, which need
  rows in the service's keymap table. **The bar gives way before its content does (design rule R4):**
  when the transport's right end would reach the CPU readout, the time signature folds first
  (eased); while a MIDI learn waits and its pill would have under 140 px, the CPU readout folds too
  (eased) and the pill takes its room. The song's name keeps what it had.)
- **R-TIME-7 Stop returns the time bar to where it was put** (user request, 2026-10-16: *"remember where user
  put the time bar, when stop using space return to that time bar"*). The transport keeps a CUE — where the
  user last PUT the time bar: a seek (a ruler click or drag, the start key), or a play that says where it
  begins (`--from`, a roll's clip). A plain `transport play` starts wherever the time bar stands and leaves the
  cue alone. `transport stop --return` stops and puts the time bar back at the cue; the play/stop key (Space
  by default) and the song bar's Stop are that. The cue is published (`transport.cue`) and marked on the
  ruler while playing — where the time bar will go back — fading in and out with the play.
  (**AMENDED (user follow-up, 2026-10-16:** *"Ctrl space only temp remember that position, when use space to
  stop again back to original position that user set"*). The first cut also moved the cue to wherever ANY
  play began, so after a Ctrl+Space stop the next Space stop came back to the Ctrl+Space position, not to the
  one the user had set. A plain play no longer moves the cue.)
- **R-TIME-8 Or stop where it is** (same request: *"when ctrl space stop at the time user stop"*): the
  stop-here key (Ctrl+Space by default) stops and leaves the time bar where it was heard (`transport stop`, as
  before); the next play starts from there. That place is TEMPORARY: it is not the cue, so a play/stop key
  stop after it goes back to where the user put the time bar (R-TIME-7). Pressed while stopped, either key
  plays. (**AMENDED (same follow-up, 2026-10-16):** it said "and there is the new cue".)

---

## R-DEV — audio devices: use every device you have — 🚧 IN PROGRESS (listing and the port map ✅ DR-SET-1; output followers held to the clock and aligned ✅ DR-DEV-1; an input on another device ✅ DR-DEV-1a; each port's device seen ✅ DR-DEV-5; a device at a rate unlike the song's, R-DEV-7, not yet)

The user (2026-10-08): *"we can send to multiple output devices; I want solaris to handle multiple
audio devices so the user can take advantage of their devices."*

- **R-DEV-1 Several devices at once,** inputs and outputs. The user enables devices in Settings and
  marks one as the **clock**.
- **R-DEV-2 Followers are drift-corrected.** Every device has its own crystal, and 48 000 vs 48 003 Hz
  becomes a click within minutes. The engine runs on the clock device; every other device is fed
  through a ring buffer read by an **adaptive resampler** that holds the buffer's fill steady. The
  resampler is a DSP library module (R-DSP-1).
- **R-DEV-3 Logical ports, not device names, in the project.** A project names output and input
  ports ("Main 1–2", "Phones", "Click"); Settings maps each port to a device's channels, per machine.
  A port whose device this machine lacks is **offline** — shown, silent, never fatal.
  (**Changes SR-OUT-3**, which persisted hardware routing in the project: a project moves between
  machines and device names do not.)
- **R-DEV-4 Latency compensation across devices:** outputs on faster devices are delayed so every
  port is heard at the same moment; a recording is aligned per input device.
- **R-DEV-5 Each device's state is observable:** latency, measured drift (ppm), xruns.
- **R-DEV-6 Any strip, send or the master can reach any output port** (was SR-OUT-1/2). Use cases:
  master → speakers on device A; a headphone cue (sends) → device B; the click → device B only.
- **R-DEV-7 The project rate is the project's.** The clock device opens at it when it can; otherwise
  the driver resamples and the transport says so.
- **R-DEV-8 Linux first**, over the PulseAudio API (which PipeWire also serves); Windows later. (**AMENDED
  (R-DEV-9, 2026-10-16):** a native PipeWire driver beside it, for low latency; PulseAudio stays the fallback.)
  (**AMENDED (2026-12-13):** Windows plays, records and lists its devices through WASAPI in shared mode
  (host/AudioWasapi.*): float at the song's rate, converted by Windows to the device's format; a device is
  its endpoint id, "" the default. The `driver` setting's `pulse` means this default driver there.)

## R-SET — settings — ✅ IMPLEMENTED (DR-SET-1, DR-SET-2, DR-SET-3, DR-SET-4, DR-SET-5)

- **R-SET-1 A settings sheet in Cosmo's modal style** — the same scrim, card, chips, fade and Done
  button — with Solaris's rows: output and input devices (the clock is the output), sample rate
  (the default for new projects and the preferred device rate), buffer size with the latency it
  costs in ms, the port map, and the **sample folders** (add, remove, reorder) that become the
  browser's quick-access list.
  (**AMENDED 2026-10-08, building it:** this said "Cosmo's Settings dialog, reused" with Solaris rows
  added. Cosmo's dialog is an IMAGE engine's — preview quality, GPU, threads, CPU share — none of
  which Solaris has, and its extension point is rows of chips, which cannot hold a folder list with
  add and remove. Showing a DAW's user five rows about a photo engine is worse than a second dialog
  that looks the same; so the reuse is the look, not the class. A test tone waits for P2.)
- **R-SET-3 The full option set** (user request, 2026-10-09: *"full option like cosmo and
  interstellar"*): the sheet is in sections as their Engine Settings are — **Audio** (output, input,
  sample rate, buffer), **Playback** (metronome on/off and level), **New songs** (tempo and time
  signature a new song starts with), **Sample folders**, **Interface** (reduced motion) — every
  option a `settings set <key>=…` line. (**AMENDED (R-SET-5, 2026-10-16):** the sections are PAGES now, not
  titles down one long sheet.)
- **R-SET-2 Settings are the machine's**, persisted beside the app's other settings, never in a
  project. Each change is a `settings set` line the service validates, applies and persists.
- **R-SET-5 Settings in sections, a page each** (user request, 2026-10-16: *"setting need to have section,
  don't put all in 1 page"*). The sheet is a rail of sections — Audio, Playback, New songs, Sample folders,
  Interface, Keyboard — beside ONE page, the chosen section's; a section clicked cross-fades its page in (never
  a cut) and the rail's highlight slides to it. A page taller than the sheet scrolls on its own. The sheet opens
  on the section it was last left on while the app runs (the view's — nothing a script needs). Every control
  is still one `settings set …` line, and a change from a shell shows on its page.
- **R-SET-6 A choice is a combo box** (same request: *"for option need to have combo box"*). A setting that is
  one value of a list — Output, Input, Sample rate, Buffer, Click level, Preview level, a new song's Tempo and
  Meter — is a combo box: the value it has, a caret; clicked, its list drops (eased, scrolling when long), a
  row picked is ONE `settings set` line. An on/off setting (Metronome, Reduced motion) is a toggle switch,
  its thumb sliding. The folder list and the keymap keep their own rows (they are lists, not a choice). The
  combo box is Artboard's (`ComboBox`), dressed in cosmo's tokens as Genesis dresses it — never a fork. A value
  the list does not have (a device not connected now, a tempo set from a shell) is still shown, as an entry of
  its own, so the setting is never invisible. (**AMENDS R-SET-1's "chips"**: the look stays cosmo's — scrim,
  card, fade, Done — the controls are combo boxes and toggles.)
- **R-SET-4 Hotkeys are settings** (user request, 2026-10-16: *"need to have setting for hot key"*). Every
  keyboard shortcut is an ACTION with its keys — in areas: Transport (play/stop back to the cue, stop here,
  to the start), Song (save, undo, redo, settings), Lanes (delete, duplicate and copy the selected clip, paste it — R-CLIP-10; **AMENDED (R-CLIP-11), 2026-10-19:** the
  selection, one clip or several), Piano roll
  (select all, deselect, delete, duplicate, copy, paste, up, down, octave up and down, left, right). (**AMENDED
  (R-REC-4), 2026-12-21:** Transport has Record too, default key R.) The
  sheet's **Keyboard** section lists them, each with its keys: a key clicked listens for the next ("Press a
  key…" — Escape cancels, Backspace removes it), "+" adds one, Reset gives the defaults back. Each change is
  `settings set key.<action>=<keys>` — a comma list of combos (`Ctrl+Shift+Z, Ctrl+Y`), `none`, or `default`;
  a key not known, or one another action of the same area uses (the song's three areas count as one; the
  roll's keys shadow the song's while the roll has the keyboard) is refused naming it. Machine settings
  (R-SET-2), persisted; the model publishes every action with its label, keys and defaults, so any front end
  resolves a key the same way.

- **R-SET-7 A page in segments** ✅ (DR-SET-7) (user request, 2026-12-21: *"reorganize the setting, so it have segment to look
  at, user can locate setting item quickly"*). Each page's settings are gathered under small titled segments, a rule
  between them, so the eye lands on a group before a row: **Audio** — Devices (Output, Input, Driver) · Engine (Sample
  rate, Buffer, CPU limit, Engine threads) · Ports; **Playback** — Metronome (Metronome, Click level) · Recording
  (Count-in, Record quantize) · Preview (Preview level); **Interface** — Language & display (Language, UI scale, High
  contrast, Reduced motion) · Files (Autosave); **MIDI** — Keyboard (MIDI input — moved here from Audio, where it was
  the one MIDI setting among audio ones) · Control surface (Control surface, Surface port) · Mapped controls. No
  setting is added or removed and every one is still its `settings set` line; a segment title is a word of the
  window's (R-ACCESS-2). (**AMENDS R-SET-3/R-SET-5's lists**: MIDI input is on the MIDI page.)
## R-HOME — Home — ✅ IMPLEMENTED (DR-HOME-1, DR-UI-1)

- **R-HOME-1 Like Interstellar's and Cosmo's.** Recent projects as cards, newest first: name,
  `bpm · length`, version count. New (name, tempo, meter, sample rate defaulting from Settings),
  Open, Settings.

## R-BROWSE — the left panel: samples and presets — 🚧 IN PROGRESS (1 ✅ DR-BROWSE-1/2, presets wait for a preset store; 2 ✅ audition, DR-EDM-9 (R-EDM-9); 3 ✅ onto the lanes, DR-BROWSE-2 — onto a strip or a rack with U3/U4) — 4 ✅ (the song's MIDI list, DR-BROWSE-4)

- **R-BROWSE-1 Three sections:** Folders (the sample folders from Settings), Presets (every
  instrument and effect in the registry with its factory and user presets), Project (the sounds the
  project already uses). (**AMENDED (U2, 2026-10-08):** the tabs read **Samples · Instruments ·
  Song** — a tab is named for what is in it: "Folders" named the mechanism; "Presets" promised a
  preset store that does not exist yet, so the tab lists the registry's instruments and effects and
  a type's factory and user presets will join it under its row; "Project" is "the song" everywhere
  else in this app.) (**AMENDED (R-FAM-5, 2026-11-17):** the tabs are underlined words, not boxed
  chips — they switch a page.)
- **R-BROWSE-4 The song's MIDI list** (user request, 2026-10-09, third brief: *"there should be a midi
  list of project to drag and drop into project"*): the Song tab lists the song's MIDI (its patterns)
  above its samples — each with its name, length, note count and the instruments that play it; keyed
  rows that grow in and shrink out. Dragged onto an instrument's track → a clip of it there, on the snap
  step (`clip add --pattern <pt> --lane <ln> --at <b>`, the track's instrument implied); onto a plain
  lane or below the last → it plays through the instrument its newest clip plays through (on that
  lane, or a new track for it); a pattern no clip plays, dropped off a track → a notice naming what to
  do, nothing sent. **New MIDI** → `pattern new`; a double-click → its piano roll; its menu: Rename,
  Duplicate (`pattern duplicate`), Delete (refused while a clip plays it, naming them), Copy ID. Every
  drop is one command (R-BROWSE-3).
- **R-BROWSE-2 Click auditions** a sample through the master's port without touching the project.
- **R-BROWSE-3 Drag and drop.** A sample onto a lane → a clip at the drop point on a new or reused
  strip (R-MIX-2); into empty space → a new lane too; onto a strip → load it there. An instrument
  preset into empty space → a new instrument strip + lane + an empty clip; onto a strip's rack → an
  effect inserted at that slot. **Every drop is one command** (R-G-4). (**Added 2026-10-08,
  building U2:** an instrument dropped is `clip add --instrument <type>` — the new strip and its
  empty clip in one command, so a refusal of either leaves nothing half made; and a refused command
  emits no `project.changed` for the work it undid.) (**AMENDED (R-SVC-8, 2026-10-09):** a `clip
  add` with no `--lane` now goes on the lane its strip's clips are on — a new lane only for a strip
  with none — so the drop into empty space asks for its new lane with `--lane new`; the gesture and
  what it makes are unchanged.)

---

- **R-BROWSE-5 Files dropped from outside the app** ✅ (DR-BROWSE-5) (user request, 2026-12-21: *"drag and drop audio (wav,
  mp3) directly into timeline should auto create an sample channel"*). Audio files dragged from the machine's file
  manager and let go over the window become clips exactly as the browser's own drop (R-BROWSE-3, R-MIX-2): **each
  file ONE `clip add --src` line** — its own sample strip (the same file again reuses its strip), a clip at the
  pointer's beat on the lane under it; a second file of the same drop gets its own lane; over an instrument's track or
  below the last lane, a new lane; let go anywhere else in the song view, at the playhead on a new lane. A `.mid` is
  `pattern import`. A file that is neither is refused in words; with no song open nothing is made and the app says so.
  The kinds are the browser's (wav, flac, mp3, ogg, oga, opus, aif, aiff, m4a, aac, wv). No hint follows the pointer
  while the files are still held (the browser's own drag has one) — open.
## R-HIST — the history is a tree, as cosmo's (user request, 2026-10-16: *"need to have tree history like cosmo"*) — ✅ IMPLEMENTED (1, 2, 4 DR-HIST-1; 3 DR-HIST-2)

Cosmo keeps an image's edits as a branching tree (cosmo DR-HIST-1…3): undo walks to the parent, an edit made
there starts a NEW branch and leaves the old future as it was, and History ▸ Show History Tree… draws it
git-style, a node clicked jumping there. Solaris's undo was a stack whose redo half a new edit erased. One
suite (law 16): the same model, the same view.

- **R-HIST-1 Branching.** Each landed edit is a node — the song as it was made, its label (what made it:
  `notes add pt_1`, `set ch_2.gain`), its parent. `undo` moves to the parent; `redo` to the NEWEST child (the
  branch made last); an edit made with children below starts another child — a branch — and every older
  branch stays. Consecutive `set`s of the same addresses stay ONE node (R-EDM-1). The tree keeps at most 200
  nodes: past that the oldest nodes off the path to the current one go first. A new, opened or closed song
  starts its own tree at one root ("Opened" / "New song").
- **R-HIST-2 Any node, by one line.** `history` prints the tree (one node a line: its number, its parent, its
  label, `*` at the current one); `history jump <n>` makes node `n` the song — an edit, so the song is
  unsaved and the player hears it, but NOT a node itself (it moves through the tree, as undo does). The model
  publishes the tree (`history[]`: id, parent, label; `historyCurrent`), so any front end draws the same tree.
- **R-HIST-3 The tree, seen.** Edit ▸ Show History Tree… opens cosmo's own history view (reused from
  `apps/cosmo`, never copied — R-UI-4): root at the top, branches fanning into lanes, the current node lit;
  a node clicked is ONE `history jump <n>`, the view staying open on the new current; drag pans, Escape or the
  scrim closes. Its open and close fade, its highlight eases (design rule §1).
- **R-HIST-4 The tree lives while the song is open** (the user's answer, 2026-10-16: *"only while the song is
  open"*). It is never written — not into the `.slp`, not beside it; a song saved and opened again starts a new
  tree at one root, as the undo stack did. Cosmo saves an image's tree with its project (cosmo R-PERSIST-1); for a
  song that would be up to 200 copies of it, and the user chose not to. This is a deliberate difference from
  cosmo, not a gap.

## R-VER — versions of a song — ✅ IMPLEMENTED (N37; docs/discussion.md Round 15; DR-VER-1)

The user (2026-10-08): *"should have branching too for multi version of a song."* Interstellar's
R-VER, applied to an arrangement:

- **R-VER-1 A project holds many arrangements;** `main` is the root; any other declares a base and
  stores **deltas**, never a copy.
- **R-VER-2 The sound is shared** — strips, instruments, racks, mixers — as Interstellar's rack is.
  A version may override any field of any node (a strip's mute, a device's parameter, a clip's
  position) and may add or drop nodes.
- **R-VER-3 Inherit live, override to diverge, pin/freeze to stop, rebase to reconcile** — the same
  four verbs and meanings as Interstellar R-VER-2..4. Examples: *Instrumental* = base + the vocal
  strip muted; *Extended* = base + a longer intro; *Radio edit, delivered* = frozen.
- **R-VER-4 Every version renders by name.** (**Replaces SR-VCS-1..3**, the project-level Nebula
  branching with its own commit store, for Interstellar's reason: it puts the version boundary
  around the thing versions share. Merging two songs — SR-MERGE-2 — survives as an import, R-VER-5.)
- **Detailed before building (N37 — 2026-10-17, docs/discussion.md Round 15):** a version's deltas nest in its
  `#aversion` node — `#vset`/`#vunset` (fields), `#vdrop`, `#vbody` (a node's id-less lines, as one field), `#vorder` (a
  rack's devices), nodes of its own; no `base` = main; a base is main or an EARLIER version. The deltas are worked out
  again after every edit that lands while a version is open, so every command is version-aware with no code of its own,
  and an inherited node edited stores a `#vset`, never a copy. A delta whose node the base dropped is dangling (counted,
  ignored, pruned by `version rebase`); a version the base broke is reported and cannot be opened or rendered. **Freeze is
  ONE lever** (Interstellar has two — a pinned colour and a frozen cut — because its colour lives in another file): a
  frozen version keeps a snapshot (`#vsnapshot`), stops inheriting and refuses edits; thaw makes its deltas live again;
  rebase advances its snapshot. Grammar: `version new <name> [--base] [--open]`, `version list|open|diff|freeze|thaw|
  rebase [--dry-run]|delete`, `revert <address|node>`, `set <vr>.name=`, `render --version`. Opening a version is a
  history step, not an unsaved change: a song always opens on main.
- **R-VER-5 Reserved:** import another song (concatenate or overlay), embed a song in a song or in
  Interstellar (was SR-MERGE-2, SR-EMBED-1..4). (**AMENDED (Interstellar R-SONG), 2026-11-18:** the
  Interstellar half is built — on Interstellar's side, through Solaris's own service: a song placed there
  is a hosted `SolarisService`, its sound this app's `render --version --from --to`, its edits this app's
  command lines, its save this app's `project save`. Nothing here changed for it but R-ARR-1's seconds.
  Importing a song into a song stays reserved.)

## R-RENDER — offline render — ✅ IMPLEMENTED (DR-RENDER-1) — 4 ✅ the minimum (a render from the window seen and its result said, DR-RENDER-4); the worker, progress and cancel OPEN

- **R-RENDER-1 Render is offline and deterministic:** the same project, version and range give the
  same bytes (was SR-NFR-1, SR-RENDER-1).
- **R-RENDER-2 What it writes:** the master mixdown; selected strips as stems; or one file per
  output port. WAV, 24-bit or 32-bit float, at the project rate (was SR-RENDER-1/2).
- **R-RENDER-3 A range or the whole song**, with the tail rendered until the output falls below
  −90 dBFS or a 10 s cap (was SR-RENDER-3/4). (**AMENDED (Aether's Delay, 2026-12-22):** and stays below it for 6 s — a slow
  echo comes back after a silence, and an export lost it; the file still ends where the sound does.)
- **R-RENDER-4 A render started from the window is SEEN, and its result SAID** (**AMENDED (R-FAM-6,
  2026-11-17): File › Render… is now File › Export Mix as WAV…, and the card has the family's 3 px
  sweeping progress bar.**) (UI audit from rendered
  frames, 2026-11-17; design rule R2 — a visible response this frame). File › Render…, Render Stems…
  and the Export sheet each send ONE `render …` line, which the service runs to its end before it
  answers: the window froze on whatever frame it was showing, with nothing to say a render had begun
  and nothing to say it had ended — `render.finished` was never shown. So: (a) BEFORE the line is
  sent, a modal eases in over the window — "Rendering…", the file's name, and the plain statement that
  the window waits until the file is written — and at least one frame of it at full opacity has been
  PAINTED before the line goes out, so that frame is what stands on screen while the service works;
  it takes all input while it is there; (b) when the service answers, the modal eases out and the
  result is said in an INFO toast (R-UI-15) from the service's own `render.finished` — the file and
  the master's peak in dBFS; a refusal is the error toast with the service's sentence, as any refused
  line. The host hears the event (it subscribes to the service; the app links none, R-G-4) and tells
  the App. **This is the minimum, and it is said to be:** the render still runs on the UI thread, so
  the window does not repaint, shows no progress and cannot be cancelled while it runs. The proper
  version — the render on a worker (the service's, behind a `render --async` or a job the model
  publishes), a progress fraction in the model, `render cancel` — is OPEN in `docs/PROGRESS.md`; it
  needs the service and is not a window change.

## R-PLAY — real-time playback — ✅ IMPLEMENTED on one device (1–2: DR-PLAY-1/2) — 3 ✅ (peaks DR-PLAY-3; RMS, held peak, clip latch DR-METER-2) — several devices: P2, R-DEV-2/4

- **R-RENDER-5 An export shows how far it is** (DR-RENDER-5) (user request, 2026-12-07: *"exporting song need more detail
  progress so user know if it being progress"*): while a render from the window runs, the service tells the host where it
  is from inside it (stage, fraction of the whole job never going back, the song's time done of its length, file k of n)
  and the host repaints the card at once (~30 a second): its bar FILLS to the fraction (eased, kCatchUpMs) instead of the
  sweep (R-FAM-6, kept until the first progress), the title the stage and percent ("Rendering the mix… 42%", "Writing
  files…", "Measuring loudness…", "Adding the video…"), the detail "0:42 of 3:10 · 0:12 elapsed · about 0:06 left" or
  "File 2 of 5", the file being written. The repaint draws only — no input, no timer, nothing re-enters the service — and
  only for the window's own render. What the render writes does not depend on it. Amends R-RENDER-4's frame that stands
  after the render: it now reads "Rendered 100%" with the time it took.
- **R-PLAY-1 Playback runs the same graph the render runs** on the clock device's callback;
  offline and live produce the same samples (was SR-RT-1..3, SR-SCOPE-2).
- **R-PLAY-2 The audio thread never allocates, locks or does I/O;** edits reach it through lock-free
  queues; xruns are counted (was SR-NFR-3).
- **R-PLAY-3 Meters** on every strip and the master: peak and RMS per channel, a held peak, a clip
  latch — the numbers in the model, not only drawn.
- **R-PLAY-4 A note edit while playing keeps what sounds** ✅ (DR-PLAY-4) (user request, 2026-12-03: *"when add a note
  during playing, don't mute the playing, just don't play the note sound"*). An edit that changes only WHICH notes and
  wheels play — a note added, moved, removed, a lane point, a pattern's length, a note clip's length; by a command or by
  undo — reaches the playing engine as notes only: its devices go on, so no ringing voice is cut and no reverb or
  delay tail is lost (before, every such edit replaced the engine, and the song fell silent until the next note). A note
  still held open by the new notes rings on to its new end; one the edit removed is let go; a note placed around the
  position is NOT struck — it is heard the next time its start is played. Any other structural edit still replaces the
  engine (R-PLAY-1). A song using the session grid keeps the old way (its cells play patterns too).

## R-AUTO — automation and parameter formulas — ✅ IMPLEMENTED (user request, 2026-10-09; DR-AUTO-1…5, made from a window: DR-UI-5) — 10 ✅ (bezier, DR-AUTO-6), 11 ✅ (its window, DR-AUTO-7) — 12, 13 ❌ WITHDRAWN (2026-10-19, replaced by 14) — 14 ✅ automation clips (Round 23, DR-AUTO-9)

The user: *"all number param can be link, apply formula, create automation, apply formula with
automation like FL Studio. Automation is created separately, make the formula core of the binding.
When creating automation from a property, solaris creates the automation named with the property and
the object it belongs to, shows it on the timeline, and that property will use a formula like
=automation1."*

- **R-AUTO-1 Every numeric address can be BOUND** — a strip's gain and pan, the master gain, a send's
  gain, every numeric parameter of every device. A binding is a formula: `set <address>="=<expr>"`;
  `set <address>=<number>` clears it. One binding per address (R-G-3); a choice or a switch is not
  bindable.
- **R-AUTO-2 The formula language:** numbers; `+ − * / ^`, parentheses, unary minus; `sin cos tan abs
  sign min max clamp lerp glide fade pow exp log sqrt floor ceil round frac` (**`glide`, `fade` added 2026-12-30, R-CTRL-4**); `pi`; the song's `beat`, `bar`,
  `bpm` and `t` (seconds); an automation's id (`au_1` — its curve's value at the position); and any
  numeric address — a LINK (`ch_2.gain`, `dv_1.filter.cutoff`) reading that address's EVALUATED value.
  The result is clamped to the target's range (rounded when it is an integer). A syntax error or an
  unknown name is refused, naming it (R-SVC-3).
- **R-AUTO-3 Bindings are acyclic.** A binding that would make an address depend on itself, directly
  or through links, is refused naming the loop.
- **R-AUTO-4 An automation is its own object** (FL Studio's automation clip): an id (`au_n`), a name, a
  unit and range, and points — beat, value, shape `linear | hold | smooth`. It moves nothing until a
  formula reads it. (**AMENDED (R-AUTO-10, 2026-10-09):** and `bezier`, shaped by handles.) (**AMENDED (R-AUTO-14,
  2026-10-19):** its points are in its OWN beats, 0 … its `length`, and CLIPS place it in the song, as note clips
  place a pattern; it also has a `rest` value, what it reads before its first clip.) Stored as `#aauto` with `#point` children (amends the suite schema's sketch,
  `docs/audio-format.md` §2.5, which nothing wrote yet).
- **R-AUTO-5 Automation is created from a property in ONE command** (`auto create <address>`): a new
  `au_n` named *"<owner> · <parameter label>"* (*"Bass · Cutoff"*), ranged as the property, with points
  at beat 0 and at the song's end holding the property's current value; it shows on the timeline; and
  the property is bound to `=au_n`. (The user wrote `=automation1`; ids follow the suite's scheme.)
  `auto add --name … [--min --max --unit]` makes one from nothing. (**AMENDED (R-AUTO-14, 2026-10-19):** it also
  makes the automation's TRACK and one clip of it from beat 0, the automation as long as the song in whole bars, its
  rest the property's value; `auto add` makes no clip.)
- **R-AUTO-6 Automations are drawn on the timeline** — an AUTOMATION section under the lanes, a row per
  automation showing its name and curve. A click adds a point, a drag moves it (time snapped to a
  sixteenth), a double-click removes it, a right-click sets its shape or deletes the automation; each
  gesture is one command (`auto point add|move|delete|shape`, `auto delete`). (**AMENDED (R-UI-10,
  R-AUTO-11, 2026-10-09):** a point's time snaps to the zoom's grid, not a fixed sixteenth; a double-click
  ON A POINT still removes it, a double-click on the row's header or on the curve away from a point
  opens the automation's window.) (**AMENDED (R-AUTO-14, 2026-10-19):** there is no AUTOMATION section — an
  automation's TRACK is a row among the lanes and its curve is drawn in its CLIPS; the point gestures are the same,
  made inside a clip, in the automation's own beats.)
- **R-AUTO-7 Evaluated by the engine, at control rate.** The service compiles the bindings and the
  curves into the graph; the engine evaluates every binding every 64 samples at ABSOLUTE positions,
  so playback and render agree whatever the chunking (R-RENDER-1); gain and pan ramp across each
  control period so nothing zippers. Measured: an automated gain renders the curve's level at known
  beats within 0.1 dB.
- **R-AUTO-8 Explainable:** `eval <address> [--at <beat>] [--explain]` prints the value there and, with
  `--explain`, the formula and every name it reads with its value.
- **R-AUTO-9 Observable:** the model publishes `bindings[]` (address, formula, what it reads) and
  `automations[]` (id, name, unit and range, points, which addresses use it).

- **R-AUTO-10 Bezier automation, like cosmo's curve** (user request, 2026-10-09: *"automation need bezier
  curve like cosmo curve"*): a point's sides may be bezier. The MODEL is Interstellar's (R-ANIM-2,
  `apps/interstellar/model/Anim.h` — After Effects' keyframe: each side linear | bezier | hold with a
  speed, in the automation's unit per beat, and an influence, % of the neighbouring segment) so the
  suite has ONE curve model (law 16); the GESTURE is cosmo's (`CurvePanel`): Alt-drag a point pulls
  out symmetric handles, a handle drags (the opposite one mirrors), Alt breaks the symmetry. One command
  per gesture (`auto point shape <au> --at <b> --shape bezier [--speed-in --influence-in --speed-out
  --influence-out]`); stored on `#point`; evaluated by the engine at control rate from compiled data;
  `eval` agrees with what renders, measured.
- **R-AUTO-11 Double-click an automation to see it** (user request, 2026-10-09: *"double click to see
  information of automation"*): its window (R-WIN) shows its name (renamable), id, unit and range,
  the address it was made from, its points (beat, value, shape), every formula that reads it (address
  and formula), and its value at the playhead — all from the model, nothing re-derived. (**AMENDED (R-AUTO-14,
  2026-10-19):** and its length — a combo, in place of R-AUTO-12's Loop — its rest value and how many clips play it.)
- **R-AUTO-12, R-AUTO-13 — ❌ WITHDRAWN (2026-10-19).** The trigger, the user after M2: *"it is not create pump — it
  should be create a clip for automation and user can copy just like a midi track"*; asked, the user chose to remove
  Create Pump and to replace the loop setting by clips that repeat (docs/discussion.md Round 23). **What was tried, so
  nobody tries it again:** a loop as a SETTING of the automation (`<au>.loop/.at/.length` — one cycle repeated over one
  span, the span's ends dragged on the automation's row, a Loop combo in its window) and a one-gesture pump preset
  (`auto create --pump`, ParamMenu › Create Pump). Both answered the request's words ("loop the automation clip", "side
  chain is hard") and missed its intent: the user thinks of automation as CLIPS they draw once and copy around the song
  as they copy MIDI clips — a setting gives one span per automation and no copies, and a preset draws the shape for
  them. **What the withdrawal must not break:** every song saved with a loop plays as it did (read, it becomes an
  automation as long as its cycle and a clip over its span, resting where a cycle ends — Round 23's one stated
  difference: a span ending mid-cycle now holds where it stopped); `=au_n` formulas, bezier points (R-AUTO-10) and the
  automation's window (R-AUTO-11) are untouched; a pump is still one drawing and a copy (R-AUTO-14), and a real
  side-chain stays (R-MIX-15).

  <details><summary>The withdrawn requirements</summary>

  - **R-AUTO-12 An automation LOOPS, like FL Studio's automation clip** (user request, 2026-10-16: *"there should be
    option to loop the automation clip like FL studio, so that we can manipulate property in a loop"*). An
    automation has a loop length (`<au>.loop`, beats; 0 = off, the curve as drawn): its first `loop` beats are one
    CYCLE, repeated through its SPAN — from `<au>.at` for `<au>.length` beats (0 = to the end of the song); outside
    the span it rests at the value a cycle ends on. One `set` line each; stored on `#aauto`. Evaluated by the engine
    from compiled data as every curve is (R-AUTO-7), so `eval`, playback and a render agree, measured. On the
    timeline the automation's row shows the span — the first cycle as drawn (edited as ever), each repeat after it
    drawn dimmer with a seam at its start — and the span's two ends are grips (the resize cursor, R-UI-14): dragged,
    ONE `set <au>.at=` / `set <au>.length=` line. Its window offers the loop as a combo box (Off, 1/4, 1/2, 1, 2
    beats, 1, 2, 4 bars) — one line.
  - **R-AUTO-13 A pump in one gesture** (the same request: *"right now setup a side chain is hard"*): the side-chain
    FEEL without a side-chain — `auto create <address> --pump` makes the property's automation already looping every
    beat: down on the beat, back to the property's value by the middle of the beat (smooth), then held — and binds
    it, as `auto create` does. The dip is 18 dB for a level in dB, otherwise most of the way to the bottom of the
    range (to 20 % of the way up from it). Right-click a number (a fader, a knob, a parameter row — ParamMenu) offers
    "Create Pump" — the same one line. (A real side-chain — a compressor keyed by the kick, R-MIX-15 — stays; making
    it one gesture is in the analysis, M3.)

  None of them is in force.
  </details>

- **R-AUTO-14 Automation CLIPS, copied like MIDI clips** (user request, 2026-10-19: *"it should be create a clip for
  automation and user can copy just like a midi track"*; detailed in docs/discussion.md Round 23). An automation is to
  its clips what a pattern is to its note clips (R-CLIP-3): its points are in its own beats, 0 … its `length`; a clip
  (`#aclip auto=au_n at= [length=]`) places it; a clip longer than it repeats it (R-CLIP-7); a copy — `clip
  duplicate`, Shift-drag, Ctrl+C / Ctrl+V (R-CLIP-9/10) — plays the same automation, linked; `clip unique` gives a clip
  its own curve, a copy `of` the first, still driving what the first drives. Its value at a beat is the clip playing
  there (a later-starting one cuts an earlier); between its clips and after the last, where the one before ended;
  before the first, and with none, its `rest`. Clips live on lanes: an automation has a TRACK (`#alane auto=au_n`),
  made by `auto create` under its property's strip's track; any plain lane may hold one; an instrument's track or
  another automation's may not. Commands: `auto create` (with its track and one clip), `auto add [--length --rest]`,
  `clip add --auto <au>`, `set <au>.length=`, `set <au>.rest=`, the clip verbs. Evaluated by the engine from compiled
  data, pure (R-RENDER-1), measured: `eval` = a render at known beats, a copy heard where it is put, the rest before
  the first clip. Drawn on its track and its clips; edited in a clip (the point gestures of R-AUTO-6/10), moved and
  copied by its name strip, resized by its end; its menu: Make unique, Length ▸, Open automation, Copy ID, Delete.
  Songs saved before (no `autoclips = on`) are adopted when read and play exactly as before.

## R-WIN — windows inside the song view — ✅ IMPLEMENTED (user request, 2026-10-09; DR-WIN-1, DR-UI-5) — 5 ✅ (resized by the corner, DR-WIN-5)

- **R-WIN-1 A device opens in a WINDOW** (FL Studio's channel window), *"when open a synth setting,
  need to show a window of that synth"*: a rack chip clicked, or an instrument strip's name
  double-clicked, opens a floating window over the song view — titled by the device and its strip,
  closed by ×, dragged by its title bar, several open at once, the last touched on top, at most one
  per device. Opening and closing ease.
- **R-WIN-2 The window lists every parameter the device supports** — label, value in its unit, and
  whether it is a number, a link, a formula or an automation — and **HIGHLIGHTS THE LAST CHANGED**
  (eased). Which parameter changed last is the model's (`devices[].lastChanged`), written by any `set`
  from anywhere — a shell's edit lights it too. (**AMENDED (R-UI-12, user request 2026-10-15):** an
  instrument's window shows its analog face instead of the list; every knob and switch carries the same
  facts — its value in its unit or its binding, the light of the last change, its menu.)
- **R-WIN-3 A parameter's menu** (right-click): Create Automation (R-AUTO-5), Formula… (type one — a
  link is a formula naming an address), Clear Binding, Reset to Default — each one command.
- **R-WIN-4 Window placement and stacking are the view's** — not saved, not commands, like zoom.
- **R-WIN-5 A window is resized by its corner** (the UX audit's U-5, R-SVC-11): dragging a window's
  bottom-right corner sizes it — the pointer's while held, never smaller than its content's floor nor
  out of the layer — and its content lays itself out at the new size (a roll shows more rows, a face
  reflows its modules). The view's, like its place (R-WIN-4): not saved, not a command.

## R-ROLL — the piano roll — ✅ BUILT (user request, 2026-10-09; DR-ROLL-1) — 6 ✅ (play from the roll, DR-ROLL-6) — 7 ✅ (a note heard when made, DR-ROLL-7) — 8 ✅ (the selection, DR-ROLL-8) — 9 ✅ (the pattern grows, DR-ROLL-9) — 10 ✅ (the length chosen, DR-ROLL-10) — 11 ✅ (the note tools, DR-ROLL-11) — 12 ✅ (Shift-drag copies notes, DR-ROLL-12) — 17 ✅ (the right button erases, DR-ROLL-17) — 14 ✅ (a new note takes the last selected one's attributes, DR-ROLL-14) — 13 ✅ (Alt+wheel, DR-ROLL-13)

- **R-ROLL-1 A piano-roll WINDOW per pattern** (R-WIN's frame), opened by double-clicking a note clip **AMENDED (user request 2026-12-03: "in instrument panel please remove tab piano roll … piano roll should be independent from instrument and can edit independently, only play sound of which it belong to"): the instrument's window has no "Piano Roll" — a roll opens from its clip (or the Song tab); it sounds through the strip it plays on.**
  or from its instrument's window: keys on the left (C named with its octave; a drum machine's keys
  named by its pads — the registry's note names), a beat grid with bars, the pattern's notes in the
  strip's colour, a velocity lane below, the pattern's end marked.
- **R-ROLL-2 Editing, one command per gesture:** a click on empty grid adds a note of the last-used
  length at the snapped beat (`note add`); a drag moves a note in time and pitch, a drag on its right
  edge resizes it (`note move`); a double-click or right-click deletes it; a drag in the velocity lane
  sets its velocity. Snap 1/4, 1/8, 1/16 (default), 1/32 — NOTE values, a beat being 1/4 — or off; Ctrl+wheel zooms, the wheel
  scrolls, eased.
- **R-ROLL-3 Step mode** — the step sequencer, a VIEW of the same pattern (R-INST-3): a row per pad
  (or per key), sixteen steps a bar; a click toggles a note there. (Detailed while building it, B6: for
  a melodic instrument a row per pitch the pattern uses, and middle C; Steps zooms to fit the pattern.)
- **R-ROLL-4 Quantize and swing:** `pattern quantize <pt> [--grid <beats>] [--swing <0…0.75>]` moves
  every note start onto the grid, delaying every second grid step by the swing.
- **R-ROLL-5 The pattern's length** is set from the roll (`set <pt>.length=`), its end dragged.
- **R-ROLL-6 Play from the roll** (user request, 2026-10-15: *"when open a midi roll, user can press play
  directly in that"*). A ▶ at the start of the roll's toolbar plays the clip the roll belongs to — the one it
  was opened from, else the pattern's first clip in time — from its start, LOOPING its span, the whole song
  sounding there, until stopped (■, the same button); the song's own loop region comes back when it stops.
  One command, `transport play --clip <ac>`; the transport publishes which clip it loops so every front end
  can show it. (**AMENDED (user request, 2026-10-21: *"when selected none (click to nothing on timeline) that mean play
  section is belong to timeline … not midi clip"*):** Space plays a roll's clip only while that roll has the keys — the
  roll last opened or pressed in, R-ROLL-8 — so a click on the lanes, on nothing or on a clip, gives Space back to the
  song.) Space stops whatever plays; stopped, with a roll window in front, it is that ▶ (else the
  song's play). The
  roll draws the playhead where its clip is heard and keeps it in view while playing, eased. A pattern on no
  track has nothing to sound through: its ▶ is dimmed and says so.
  **AMENDED (user request, 2026-12-03: *"don't auto loop the midi"*):** the roll's play no longer loops. ▶ is
  `transport play --clip <ac>`: from the clip's start, the whole song sounding, going on PAST the clip's end until
  stopped; the song's own loop waits meanwhile (a clip outside it would be thrown back into it) and returns at the stop.
  A loop key beside ▶ — the view's, off when a roll opens — makes ▶ send `--loop`: the clip's span looped, following its
  edits, as before. `transport.playClip` names the clip a play began at (looped or not), `transport.loopClip` only a
  looped one.
- **R-ROLL-7 A note is heard when it is made** (user request, 2026-10-15: *"when create a note, play **AMENDED (user request 2026-12-03: "when remove note, don't play audio"): a note pressed is heard when it is dragged, or 260 ms later when no second click comes — so a double-click that deletes it, or a right-click, is silent.**
  sound"*). A click that adds a note, a drag that takes a note into a new pitch row (each row it enters) and
  a press on the roll's keys play that pitch through the clip's track — its instrument and its rack, at its
  fader and pan, as it will sound in the song — on a stream of its own, so it is heard whether the song plays
  or not. **AMENDED (user request, 2026-12-03: *"when add a note during playing … just don't play the note sound"*):
  while the song plays a note made or moved is NOT previewed — it lands, and is heard when its start is played
  (R-PLAY-4); a key of the roll's keyboard pressed still sounds.** Never in a render, never an edit, never in undo. One command, `note preview <ch> <pitch> [--vel]
  [--length]`. A preview started while another rings takes over with a short fade, never a click.

- **R-ROLL-8 A selection, and what is done to it** (U-2, R-SVC-11): a click on a note selects it (Shift+click
  adds or removes one; a click on empty grid still adds a note and clears the selection); Ctrl+drag on the
  grid draws a box selecting every note it touches — wherever it starts, even on a note: Ctrl is selecting and
  never moves a note (**AMENDED (the UX audit's U-10, 2026-10-15):** a box started on a note used to grab the
  note — and, the note being selected, carried the whole selection away); Ctrl+A selects all. The selection is lit. Done to it, each
  ONE edit: a selected note dragged moves the whole selection (`notes move <pt> "<pitch@beat> …" --by <beats>
  --semi <n>`); ↑/↓ transpose it a semitone (Shift: an octave), ←/→ move it a snap step; Delete removes it
  (`notes delete <pt> "<pitch@beat> …"`); Ctrl+D duplicates it right after itself — by its span, the earliest
  start to the latest end, rounded up to the snap — and the copy becomes the selection (`notes add`, the copy's
  tokens); Ctrl+C copies it to the app's clipboard and Ctrl+V pastes it into this roll or another at the same
  beats, selected, ready to be dragged. (**AMENDED (D-25, the user, 2026-10-21: *"ctrl c and ctrl v the midi from one
  to another midi clip"*):** the roll that takes the keys is the one last opened — from its clip, the browser,
  anywhere — or last pressed, anywhere in its window, its title bar too; so notes copied in one clip's roll paste
  into another clip's roll with Ctrl+V right after it is opened. A press on the lanes gives the keys back to them.) A bulk edit that would land a note on an unselected one, below beat 0 or
  outside 0–127 is refused whole, naming the first.
- **R-ROLL-9 The pattern grows to hold what is written in it** (U-3, R-SVC-11): a note added, moved, resized or
  pasted past the pattern's end lengthens the pattern to the end of the bar that holds the note's end — one
  edit with the note's — and a clip that played its pattern whole (its length the pattern's) grows with it; a
  clip cut shorter or looping on stays as it is. (**AMENDS R-SVC-8's "warns of notes past the pattern's end":**
  `notes add` grows the pattern instead of warning — a note no one hears is never what was asked for; the
  audit's warning stays for a song saved before.)
- **R-ROLL-10 The length a click makes is shown and chosen** (U-4, R-SVC-11): the toolbar names it ("Length ¼"
  — the last length, as now), and its menu sets it — the snap values, ½, 1, 2 and 4 beats, or "Last" (the
  length of the note last made or resized, the default). The view's, not a command. (**AMENDED (R-ROLL-14),
  2026-10-20:** "Last" is the length of the note last selected, made or resized.)
- **R-ROLL-12 Shift-drag copies notes** (user request, 2026-10-20: *"piano roll note should be able to copy too — when
  you shift, copy note too"*; as R-CLIP-9 copies clips). A note — or, pressed on a note of the selection, the whole
  selection — dragged with Shift held when it is let go is COPIED where it is dropped, the originals staying: ONE
  `notes add <pt> "<pitch@beat:length:vel[:chance]> …"`, each copy keeping its length, velocity and chance (a copy
  landing on a note replaces it, as a paste does). While Shift is held the originals show at their places at full
  strength and a "+" rides on the note in hand, eased in and out as Shift is pressed and let go; without it the drag
  still moves (R-ROLL-2, R-ROLL-8). The copies are the selection, where the pointer left them. Ctrl+C / Ctrl+V copy
  and paste as before (R-ROLL-8). **AMENDED (user request, 2026-12-03: *"when hold shift for copying, don't need to hold
  for effect, 1 shift is enough so if user release the shift, it still treat as duplicate"*): Shift seen at ANY moment
  of the drag — at the press, part-way, at the release — makes it a copy, and it stays one when Shift is let go; the
  "+" eases in and stays. A drag in which Shift was never down moves.**
- **R-ROLL-13 Alt+wheel changes the selection's value in the lane shown** (user request, 2026-10-20: *"when alt
  scroll, lower the selected param of note (vel, bend, mod, ..)"*). With notes selected — or, with none, the note
  under the pointer — Alt+wheel over the roll raises (up) or lowers (down) what the lane below shows, for those
  notes: **Velocity**, each note's own by 4 a notch, kept within 1–127; **Chance**, each note's own by 0.05, within
  0–1; **Bend**, **Mod** (an expression lane, R-MIDI-3), the lane under the notes by 0.05 a notch within the lane's
  range, and only there. (**Detailed while building it, Q2 — 2026-10-20:** a lane is points joined by lines, held
  before the first and after the last, so a note's value is the lane over its span: every point under a note — its
  start to its end — moves; its start and its last tick carry the lane's value there, moved, as points; and one tick
  before its start and at its end, unless another of the notes is there, a point keeps the value the lane had — so
  what plays outside the notes is as it was.) Each value moves with the wheel at once, eased; the wheel's turn is
  ONE edit, sent once it rests (a pause, or another gesture): `notes set <pt>
  "<pitch@beat> …" --vel-by <n> | --chance-by <x>` (each note moved by, within range) or `expr set <pt> --lane <l>
  "<beat>:<value> …"` (many points of a lane at once). Nothing selected and nothing under the pointer, the wheel
  scrolls as it does without Alt.
- **R-ROLL-14 A new note takes the last selected note's attributes** (user request, 2026-10-20: *"when create new
  note, use the same attribute as last selected note"*). (**AMENDS R-ROLL-2's "of the last-used length" and R-ROLL-10's
  "Last".**) The note last selected — clicked, Shift+clicked into the selection, or dragged — is the roll's model:
  a click on empty grid makes a note of its length, velocity and chance (`note add <pt> --pitch --at --length --vel
  [--chance]`), as a chord stamp's notes are, and a step's in Step mode (which keeps the step's length); the note
  made is heard at that velocity (R-ROLL-7). The model follows that note's edits (resized, its velocity or chance
  changed — by the roll or a shell; moved by the roll) and keeps its last values once the selection is cleared or the
  note is deleted. A note value chosen in the Length menu (R-ROLL-10) still sets the length. Until a note is selected: the
  last length, velocity 100, chance 1. The view's, not a command.
- **R-ROLL-15 A selection is edited together** ✅ (DR-ROLL-15) (user request, 2026-12-03: *"when select multi note, adjust will
  apply for all in selected (vel, length,...) when ctrl scroll at vel/bend/mod/chance adjust that value"*): a velocity or
  chance stem, or a note's end, dragged on a note of the selection moves every selected note by as much — shown as the
  pointer has it — and lands as ONE `notes set <pt> "<notes>" --vel-by | --chance-by | --length-by` (new: each length moved by
  that many beats, at least a tick). Ctrl+wheel over the lane turns it as Alt+wheel does (R-ROLL-13), on every lane.
- **R-ROLL-16 A stem shows how long its note sounds** ✅ (DR-ROLL-16) (user request, 2026-12-03: *"level in vel/... should indicate
  the length of the note by adding a thin line till next note on the top of the level"*): on the Vel and Chance lanes, a
  thin line runs from each stem's top for its note's length, stopping where the next note begins.

- **R-ROLL-17 The right button erases what it passes** ✅ (DR-ROLL-17) (user request, 2026-12-03: *"when use right click
  drag and drop on piano roll, delete every note it come throught"*). On the note grid the right button is an eraser:
  the note under the press and every note the pointer's path crosses while it is held (the straight line between two
  reports of it, so a fast hand misses none) fade as they are swept and go when it is let go — ONE `notes delete`
  (`note delete` for one), one undo, however many; nothing is previewed. A right click with no travel still removes
  the one note under it (R-ROLL-2); over nothing, nothing.
## R-VST — VST3 — ✅ BUILT 1–5 (user request, 2026-10-09; replaces R-INST-4's VST3 half; DR-VST-1; 6 reserved) — 7, 8 ✅ (the plugins' own editor — the shared panel, Drum Machine's pads — DR-VST-7) — 9 ✅ (Pulsar as a plugin, DR-VST-9) — 10 ✅ (only Pulsar, DR-VST-10) — 11 ✅ (Drum Factory by arstro; names, DR-VST-11)

The user: *"need to sync with current workflow of other apps that use VST3 (because this will use
VST3 later) — install the VST3 SDK and adapt Basic Synth and Drum Machine to VST3."* No app in the
workspace hosts VST3; the workflow is the industry's: an instrument is a plugin with a processor, a
controller, normalised parameters and saved state.

- **R-VST-1 The SDK is installed once per machine** (`~/sdk/vst3sdk`, Steinberg's `vst3sdk`, its
  version and licence recorded in DR-VST-1) and found through `VST3_SDK_ROOT`; with no SDK the build
  skips the plugins and says so.
- **R-VST-2 Basic Synth and Drum Machine build as VST3 instruments FROM THE DSP LIBRARY'S OWN
  CLASSES** (`core/DigitalSignalProcessing/apps/vst3`) — no copy of their sound (R-DSP-1).
- **R-VST-3 Their parameters ARE the registry's:** one VST parameter per registry parameter, its id
  the parameter's index in its type (frozen — a shipped id never moves), title, unit, default and step
  count from the spec; the normalised 0…1 is ONE shared mapping in the DSP library
  (`normalizedFromValue` / `valueFromNormalized`, honouring `logScale`, `integer`, choices).
- **R-VST-4 State** saves and restores every parameter as the registry's text — the values a `.slp`
  stores.
- **R-VST-5 Verified:** the SDK's validator passes both plugins; an offline host renders each and
  equals the DSP device's own render sample for sample at the same parameters, notes and block size.
- **R-VST-6 Reserved:** hosting other makers' VST3 in Solaris (scan `~/.vst3`, load, process, their
  editor window) — host work (R-SVC-4). **AMENDED (user, 2026-12-07: *"i don't see serum in instruments"* — Serum, a
  Windows plugin bridged by yabridge into `~/.vst3`, was scanned and played but offered only to the command line): an
  INSTRUMENT the scan found is offered wherever Solaris's own instruments are — the browser's Instruments (after ours,
  its maker beside it; its effects under Effects), the lanes' instrument menu (Song › Add Instrument…) and the mixer's
  "+ Line" — each ONE line (`clip add --plugin <id>`, `strip add --kind instrument --plugin <id>`), as ours are.**
- **R-VST-7 Their own editor, in the Arstro look** (user request, 2026-10-09, third brief: *"make the
  Basic Synth a vst3 app and make the UI follow Arstro theme like Cosmo/Interstellar and Solaris, drum
  machine also"*; the user chose "plugins with an Arstro editor", not standalone apps): each plugin opens
  its own editor (`IPlugView` — on Linux an X11 window embedded in the host's, driven by the host's
  `IRunLoop`) instead of the host's generic sliders. It is drawn by Artboard with cosmo's tokens and
  embedded fonts and Solaris's teal (they are Solaris's instruments) and obeys `arstro.rule.design` like
  any Arstro window — nothing snaps; a value the HOST changes (automation, a preset, undo) eases in.
  Its controls are GENERATED from the registry (law 2): a section per parameter group, a slider per
  number with its unit and taper, a segmented choice per choice, double-click → the default; every
  gesture is a host-automatable edit (`beginEdit` / `performEdit` / `endEdit`) through the ONE shared
  normalisation (R-VST-3). Drum Machine's editor adds its pads: a grid named by the registry's note
  names, a click plays the pad through the plugin's own processor, the pad picked shows its controls.
  The editor is the umbrella's (it needs Artboard and cosmo, which the DSP repo does not carry): the DSP
  repo alone still builds both plugins with the host's generic view, through one seam. (**AMENDED (R-UI-12,
  user request 2026-10-15):** the editor's content is the instrument's analog face — sections, knobs,
  switches, displays — not the parameter list, and it opens at the face's own size.)
- **R-VST-8 Verified:** the validator still passes both plugins with their editors; each editor is
  rendered headless at its size and looked at; a slider dragged makes `performEdit` with the shared
  mapping's value; a host change is caught mid-tween; a pad click reaches the processor as a note; and
  the editor runs embedded in a real VST3 host window on X11 (the SDK's editor host, L5).
- **R-VST-12 The plugin folders are the user's** ✅ (DR-VST-12) (user request, 2026-12-08: *"need a plugin scan manager in
  setting so that user can add or remove plugin folder"*). Settings › Plugins lists the folders `plugins scan` looks in —
  the host's defaults (R-VST-6: `SOLARIS_VST3_PATH`, else `~/.vst3`, `/usr/lib/vst3`, `/usr/local/lib/vst3`) until the
  user edits the list, then theirs, kept with the machine's settings (an emptied list stays empty). "Add folder…" (the
  host's picker) is `plugins folder add <path>`, a row's × `plugins folder remove <path>`, each ONE line, refused for a
  folder already there, not there, or that cannot be listed; `plugins folders` prints them. "Scan now" is `plugins scan`,
  sent once "Scanning…" is drawn (the scan holds the thread, R2); the page says how many plugins it found and each
  bundle it could not read. Adding or removing a folder does not scan by itself — the user scans when ready. **AMENDS
  R-VST-6** (where a scan looks: a list the user owns, no longer fixed).
- **R-VST-11 Drum Factory by arstro, and the plugins named by their maker** (user, 2026-12-02: *"make the plugin for
  me name Drum Factory by arstro, pulsar need also name by arstro"*). `ArstroDrumFactory.vst3`, "Drum Factory by arstro"
  (DSP REQ-drumfactory-5, REQ-vst-11), its editor R-UI-24, its drawn sound in its state; Pulsar listed as "Pulsar by
  arstro"; vendor "arstro". **AMENDS R-VST-10** ("Pulsar is the only plugin") — there are two, each made from scratch
  as asked. A host keeps finding Pulsar by its unchanged class id.
- **R-VST-10 Pulsar is the only plugin** (user request, 2026-12-02: *"now remove all other plugin beside pulsar — we
  will now start to make every plugin from scratch"*). Basic Synth and Drum Machine are no longer plugins (DSP
  REQ-vst-9): not built, not installed, their editors not compiled. **AMENDS R-VST-2, -5, -7, -8** where they name
  the two. In Solaris nothing a song plays changed — `synth` and `drums` are still instruments here; what is gone is
  their life outside it. The tests of hosting other makers' plugins (R-VST-6) use this build's Pulsar as the plugin
  under test. Each plugin from here on is made as Pulsar was: its own requirements, its own designed face.
- **R-VST-9 Pulsar is a VST3 instrument with its own editor** (user request, 2026-12-02, with R-INST-14).
  `ArstroPulsar.vst3` — the DSP library's wrapper around its `pulsar` (REQ-pulsar-4), parameters the registry's
  (R-VST-3), state as text (R-VST-4), the host's tempo and position reaching its LFO and pump (REQ-vst-8) — with
  Solaris's instrument editor compiled into it (R-VST-7), drawn in the Hardware skin (R-UI-19) at a machine's size
  (1170 wide, no taller than 780: the rest scrolls). Verified as R-VST-5 and R-VST-8 ask: the validator, equality with
  the device, the editor rendered headless and looked at, a key and a knob as the host's edits.

## R-EDM — what a professional EDM DAW needs (user request, 2026-10-09: *"suggest all necessary features"*) — 🚧 IN PROGRESS (1 ✅ DR-EDM-1; 2 ✅ DR-EDM-2; 3 ✅ with R-MIX-15, DR-MIX-15; 4 ✅ DR-EDM-4; 5 ✅ with R-AUTO, DR-AUTO-2; 6 ✅ with R-ROLL, DR-ROLL-1; 7 ✅ DR-EDM-7; 8 ✅ DR-EDM-8; 9 ✅ DR-EDM-9)

**Built with this brief:**
- **R-EDM-1 Undo and redo** of every edit — `undo`, `redo`; Ctrl+Z, Ctrl+Shift+Z / Ctrl+Y; the model
  names what each would undo. A machine setting or the transport is not an edit. Consecutive `set`s of
  the same addresses — a dragged fader — are ONE step (added while building it, B2).
  (**AMENDED (R-HIST, user request 2026-10-16):** the history is a TREE — an edit after an undo no longer
  throws the undone steps away; they stay a branch. `redo` takes the newest branch.)
- **R-EDM-2 Metronome** (R-TIME-4, detailed).
- **R-EDM-3 Sidechain compression** (R-MIX-15): the DSP Compressor gains a sidechain detector input.
- **R-EDM-4 A limiter** — a DSP brickwall limiter (lookahead, ceiling, release) for the master: the
  output never exceeds its ceiling, measured.
- **R-EDM-5 Tempo-synced values** by formula: `bpm` in a formula (R-AUTO-2) makes a delay time or an
  LFO rate follow the song (`=60000/bpm*0.75` is a dotted eighth).
- **R-EDM-6 Step sequencer, quantize, swing** (R-ROLL-3/4).
- **R-EDM-7 The loop region on the ruler** (R-TIME-4, detailed): Shift-drag on the ruler sets it
  (`transport loop`), its brace drawn there; a click inside it clears it.

**Built after** (each its own ledger task): R-EDM-8 a sampler (one-shots, chromatic) — DR-EDM-8 ·
R-EDM-9 audition in the browser (R-BROWSE-2) — DR-EDM-9.

**Specified, scheduled after** (each its own ledger task): R-EDM-10 a MIDI keyboard (play, record into a pattern)
· R-EDM-11 audio recording (R-REC) · R-EDM-12 clip fades and gain on the lanes, slice, reverse ·
R-EDM-13 warp / time-stretch (R-CLIP-5) · R-EDM-14 a tempo map and tempo automation · R-EDM-15 a
spectrum analyser and a LUFS meter on the master · R-EDM-16 export MP3 / FLAC beside WAV · R-EDM-17
hosting other makers' VST3 (R-VST-6) · R-EDM-18 bounce / freeze a strip to audio · R-EDM-19 several
audio devices (R-DEV, P2) · R-EDM-20 song templates and device presets.

## R-PRO — a professional DAW (user request, 2026-10-16: *"implement all"* of `docs/pro-daw-analysis.md`) — ✅ BUILT (2026-10-17; the live checks on real hardware owed are listed in docs/PROGRESS.md) (R-SAFE ✅ DR-SAFE-1; R-MIDI-1 ✅ DR-MIDI-1; R-METER ✅ DR-METER-1/2; R-EDM-4a ✅ DR-EDM-4a; R-EXPORT-1 ✅ DR-EXPORT-1; R-MIX-18 ✅ DR-MIX-18; R-DEV-9 output ✅ DR-DEV-9; R-MIDI-2 ✅ DR-MIDI-2; R-INST-6 ✅ DR-INST-6; R-MIDI-3 ✅ DR-MIDI-3; R-ROLL-11 ✅ DR-ROLL-11; R-ARR-1 ✅ DR-ARR-1; R-ARR-2 ✅ DR-ARR-2; R-ARR-3 ✅ DR-ARR-3; R-REC-1 ✅ DR-REC-1 — loop takes are R-REC-2's; R-REC-2 ✅ DR-REC-2; R-EDIT-1 ✅ DR-EDIT-1; R-WARP-1 ✅ DR-WARP-1; R-TEMPO-1 ✅ DR-TEMPO-1; R-PRESET-1 ✅ DR-PRESET-1; R-PRESET-2 ✅ DR-PRESET-2; R-PRESET-3 ✅ DR-PRESET-3; R-VST-6 ✅ DR-VST-6 — the wheels to a plugin wait; R-CTRL-1 ✅ DR-CTRL-1; R-CTRL-2 ✅ DR-CTRL-2 — not yet against a real surface; R-PERF-1 ✅ DR-PERF-1; R-PERF-2 ✅ DR-PERF-2; R-PERF-3 ✅ DR-PERF-3; R-DEV-1/2/4 ✅ DR-DEV-1, DR-DEV-1a, DR-DEV-5 — not yet against a second real card; R-INST-7 ✅ DR-INST-7; R-INST-8 ✅ DR-INST-8; R-INST-9 ✅ DR-INST-9; R-INST-10 ✅ DR-INST-10; R-INST-11 ✅ DR-INST-11; R-FX-6 ✅ DR-FX-6; R-FX-7 ✅ DR-FX-6; R-FX-8 ✅ DR-FX-6; R-FX-9 ✅ DR-FX-6; R-FX-10 ✅ DR-FX-6; R-FX-11 ✅ DR-FX-6; R-FX-12 ✅ DR-FX-6; R-FX-13 ✅ DR-FX-6; R-FX-14 ✅ DR-FX-6; R-FX-15 ✅ DR-FX-6; R-FX-16 ✅ DR-FX-6; R-FX-17 ✅ DR-FX-6, DR-FX-17; R-MIX-19 ✅ DR-MIX-19; R-MIX-20 ✅ DR-MIX-20; R-VER ✅ DR-VER-1; R-COLLECT-1 ✅ DR-COLLECT-1; R-LAUNCH-1 ✅ DR-LAUNCH-1; R-VIDEO-1 ✅ DR-VIDEO-1 — a live look at the GTK window's decoder on a real file owed; R-COLLAB-1 ✅ DR-COLLAB-1; R-ACCESS-1 ✅ DR-ACCESS-1 — Orca on a real desktop owed; R-ACCESS-2 ✅ DR-ACCESS-2 — English, Vietnamese and en-XA; D-24 open; R-ASSIST-1 ✅ DR-ASSIST-1)

Each line is one ledger task (or two, a DSP half first); built in the analysis's phase order. Lines that an earlier
area already reserved keep that id and are detailed here. Every feature is a command line first (law 8), observable
in the model, and drawn eased (law 14); new sound is the DSP library's (law 1); a device, a file format, a driver or
a process is the host's (law 12).

**Phase 1 — finish a track safely and deliver it**
- **R-SAFE-1 Autosave.** While a song has unsaved edits, the service writes it beside the song every 60 s and after
  any edit that removes something (`<song>.slp.autosave`), atomically (a temporary file, then renamed); a save or a
  close removes it. `settings set autosave=<seconds|off>`.
- **R-SAFE-2 Recovery.** Opening a song whose autosave is NEWER than it offers it: `project open <path>` says so
  (`recovery: <path>.autosave from <time>`); `project recover <path>` opens the autosave as the song, unsaved;
  `project discard-recovery <path>` deletes it. Home marks the card; the window asks Recover / Open the saved one.
- **R-MIDI-1 MIDI files.** `pattern import <file.mid> [--track <n>] [--clip --at <b>]` makes a pattern (or a clip of
  one) from a Standard MIDI File (type 0 or 1; notes and velocities; the file's tempo map read for the beats);
  `pattern export <pt> <file.mid>` and `project export-midi <file.mid>` write one (a track per instrument, the
  song's tempo). Dropping a `.mid` from the browser onto a track is the import, one line. Round trip exact to the tick.
- **R-METER-1 Mastering meters** (R-EDM-15): the master's integrated, short-term (3 s) and momentary (400 ms)
  loudness in LUFS (ITU-R BS.1770-4, gated), true peak in dBTP (4× oversampled), stereo correlation, and a spectrum
  (1/6-octave, 20 Hz–20 kHz) — computed by the DSP library's meters on the audio thread without allocating,
  published in the model while playing and printed by `render --measure` for a render. The master's meter shows
  them (a Loudness panel opened from it); its numbers ease. (Built 2026-10-16: kept after a stop, so a played
  song's integrated loudness can be read; the panel opens from the master's LUFS chip — DR-METER-1.)
- **R-METER-2 Strip meters** (R-PLAY-3, completed): RMS beside peak, a held peak (1.5 s, then falling), a clip
  latch cleared by a click — on every strip and the master. (Built 2026-10-16: measured by the player, in samples, and
  published — a window cannot compute them from a peak per frame; falling 20 dB a second; the click is `meters
  clear` — DR-METER-2.)
- **R-EDM-4a A true-peak limiter**: the DSP Limiter gains `truePeak` (on: inter-sample peaks detected 4×
  oversampled), so a render with it on never exceeds its ceiling in dBTP, measured. (**AMENDED (a 4× detector read
  0.19 dB over on another 4× grid, 2026-10-16):** detected at 8× — 4× meters disagree on where their points fall, on
  the quarters or between them, by up to 0.19 dB on a 12 kHz sine 45° out; every ⅛ sample covers both. Built:
  measured under 10⁻⁵ dB over by the library's meter, −1.001 dBTP for −1 by an independent one — DR-EDM-4a.)
- **R-EXPORT-1 Delivery formats** (R-EDM-16): `render --out <file>` writes WAV, FLAC, MP3, OGG Vorbis or Opus by the
  file's extension (`--format` to override), at `--rate` and `--bits` (16, 24, 32 float), with TPDF dither when
  bits drop, and `--normalize <LUFS>` (measured integrated loudness to a target, the gain applied, the true peak
  kept under `--ceiling`); encoders are FFmpeg's, in the host. File › Export… is a sheet for the same line. (Built
  2026-10-16 — DR-EXPORT-1: `--rate` renders the song AT the rate, so no resampler is needed; `--kbps` sets a lossy
  file's rate; Opus is 48 kHz and MP3 goes to 48 kHz; an exact zero is not dithered, so silence stays silence.)
- **R-EXPORT-2 A range of the song is exported** ✅ (DR-EXPORT-2) (user request, 2026-12-04: *"should be able to select a
  range of a song to export"*). The export sheet's first row, **Range**: the whole song, the loop region (set by
  Shift-dragging the ruler, R-TIME-4), and each marker's section (R-ARR-1), each said in bars as the ruler counts them;
  chosen, the render line carries `--from <beats> --to <beats>` (R-RENDER-2: every file starts there exactly) and the
  suggested file name adds the range's name ("Song - Drop.wav"). The choice stays as left while the song has it.
- **R-MIX-18 A side-chain in one gesture**: `strip duck <ch> --under <key-strip> [--amount <dB>]` inserts a **RETIRED (R-INST-16): `strip duck` and the Duck Under menu are gone with the compressor.**
  Compressor (fast attack, release from the tempo, ratio for the amount) on `<ch>` keyed by a sidechain send from
  the key strip — ONE command (R-BROWSE-3's rule); right-click a strip › Duck Under ▸ <strip>. (Built 2026-10-16:
  the amount is the cut a FULL-SCALE key makes — a real kick cuts less; the key send is pre-fader — DR-MIX-18.)

**Phase 2 — play it in**
- **R-DEV-9 Low latency on PipeWire**: a native PipeWire output and input (beside PulseAudio, which stays the
  fallback): buffers down to 64 frames; the driver chosen in Settings › Audio (`settings set driver=pipewire|pulse`);
  every xrun counted and published (R-DEV-5). (Built 2026-10-16, the OUTPUT — DR-DEV-9; the input lands with the
  recording task N16; a failed PipeWire is said once and not retried until the driver is set again. Owed: a live
  check on a PipeWire server.)
- **R-DEV-12 A device that has stopped stops nothing else** (D-37; the user, 2027-01-01: *"why i click solaris, the app freeze"*):
  an output that takes no sound for a second is said, once; the song, the meters, a stop and the program's end go on
  without it, and it plays again when it takes sound again. No device is waited for without a limit.
- **R-DEV-11 A sound card itself** (user, 2026-12-31: *"driver for asio … work immediately with my evo4 when plug in and
  can perform music in real time"*). On Linux the kernel's ALSA driver is what ASIO is on Windows: `settings set
  driver=alsa` plays and records the card with no sound server between, both directions on its one clock. "System
  default" is then the USB interface that is plugged in; none: the sound server, said once. Plugged in while the song is
  stopped, the live lines move to it; pulled out, the song stops where it is. PulseAudio is asked to let go of the card
  and gets it back. The audio threads ask for real-time priority and work without it, with a deeper buffer.
- **R-DEV-13 One input of an interface** ✅ (DR-DEV-13) (the user, 2027-01-02: *"evo4, should have 2 independent input, like a mono in"*). Each socket
  of an interface is an input of its own, mono, chosen for a port as any device is; through the card's own driver
  (R-DEV-11) too, where it is on the clock's crystal: read as it is, not resampled.
- **R-DEV-10 An output, added and pointed at a device from the mixer** ✅ (DR-DEV-10) (user request, 2026-12-21: *"need to have
  output device so that user can send sound to, default is master out to default audio out device"*). The default is
  as it was and is now SEEN: the master feeds the port "Main", which plays on the machine's output (the default device
  unless Settings names one), and the master's Out label says that device (fed to several ports, it names the ports).
  Every Out menu (a strip's, and the master's — its Out is a control now) ends with **New Output…**: the default
  device or one of this machine's outputs, each ONE line, `output add [--name <text>] [--device <device>] [--from
  <ch|master>] [--mono]` — an output port (R-DEV-3; "Out", then "Out 2" …), on `--device` for this machine (`settings
  set port.<name>=<device>:0`'s effect — the machine's, so an undo keeps it), fed by `--from` when given (a strip
  routed to it; the master feeding it too). For each port the line feeds the menu has **Device of <port>…**: the
  machine's outputs as they are connected now, one picked ONE `settings set port.<name>=<device>:0` line ("System
  default" takes the port's own device away). The model says where each port plays: `ports[].device`,
  `ports[].deviceLabel`, resolved by the service.
- **R-MIDI-2 A MIDI keyboard** (R-EDM-10): MIDI input devices listed (`midi devices`) and enabled in Settings
  (ALSA sequencer, in the host); notes played sound through the ARMED instrument strip at once (`strip arm <ch>`),
  sustain pedal honoured; `transport record` with a strip armed records them into a new note clip at the play
  position (or into the clip under the playhead, `--overdub`), with an optional count-in and input quantize
  (`settings set recordQuantize=<grid|off>`). The notes land exactly where they were played (the audio
  callback's sample time, minus the output latency). (Built 2026-10-16 — DR-MIDI-2: the count-in clicks with the song
  waiting; a take lands at the stop as one undo; inputs chosen by `settings set midiInputs=`; arming is the session's.)
  (**AMENDED (user request, 2026-12-21: *"implement midi input for windows, also check if audio in is supported for
  windows, if not, implement it"*):** on Windows the host listens through the system's MIDI API (winmm,
  `host/MidiWinmm.*`) — the same list, the same settings, the same events; a control surface's output (R-CTRL-2) and a
  keyboard's transport keys (R-CTRL-1) with it. A port is the device's name as Windows shows it. Audio in on Windows
  was already there (WASAPI capture, R-DEV-8's amendment of 2026-12-13) — checked, nothing to add. `[!]` cross-built
  only: not yet run on a Windows machine.)
- **R-MIDI-4 Named MIDI ports** (the user, 2026-12-30: *"in setting midi show midi device, and can define that as a name
  like midi1, so later use different hardware i can use different device as midi1 … it like a mixer of midi like
  microkey49 -> midi1 -> midi10 -> …. each need it own filter like transpose, like i can transpose all midi in midi10,
  enable a range"*). This machine's settings hold NAMED PORTS (`midi add|set|remove|ports`): a name (letters, digits,
  `_`, `-`), what feeds it — any number of devices and other named ports, never in a circle — and its filter: a
  channel (or any), a RANGE of keys (as they arrive at the port) and a TRANSPOSE applied after it, each step of a chain
  its own; off, nothing passes. Other hardware: the port's `--from` changed, no song touched (law 7). `midi learn
  <name>` takes the range from the next two keys pressed. `midi transpose <name> <+n|-n|n>` shifts a port LIVE — on top
  of its setting, the session's, never saved. A key let go always ends the very note it began, whatever changed
  between. `midi panic` ends every note. A device plugged in again is heard again (Linux; its held notes end when it
  goes). (✅ DR-MIDI-4, 2026-12-30.) (**AMENDED, the user, 2026-12-30:** *"key range select need to be visualize, show a
  piano, user can hit key to know the range, and select using left click drag and drop"* — every port on the page has a
  PIANO of 88 keys: the keys it takes bright, the others dark; a key pressed on what feeds it lights, with its name, where
  it arrives; the left button dragged across it selects the range (one `midi set --low --high` on release), begun at an
  end of the range it moves that end; dragged to the piano's first or last key it is open at that end; a double-click
  takes all keys. `settings.midiPorts[].held` says the same to a script.)
- **R-MIDI-5 An instrument fixed to a named port** (same request: *"in project i can right click to fixed a midi device
  like midi 10 so when i hit a key in a range, it will go to the instrument, no matter what i am selecting"*). `set
  <ch>.midi=<name>|none`, the song's — a NAME, never a device; one this machine has not defined is kept and said.
  Any number of instruments play so at once, whatever is armed. The ARMED strip gets what no fixed instrument took; a
  fixed strip hears its own port only. (**AMENDS R-MIDI-2:** the keyboard reached the armed strip alone.) (✅ DR-MIDI-5, 2026-12-30.)
- **R-MIDI-6 Several lines live at once** (same request: *"plug in a midi that play piano, meanwhile i sing"*). Every
  audio line whose monitoring is `on` is heard, armed or not, beside every fixed instrument and the armed line — while
  the song plays, and, in the app's window, while it is stopped. Arming another track touches none of them; a value
  changed while stopped reaches the running monitor as it reaches the player — no restart, no gap. (**AMENDS
  R-REC-1/R-REC-6:** one armed line only was heard. What R records is still the armed line.) (✅ DR-MIDI-6, 2026-12-30; the user's own keyboard and
  microphone not tried.)
- **R-MIDI-3 Expression lanes**: pitch bend and any CC on a note clip as a lane in the piano roll (points, like
  automation), played into the instrument (the DSP instruments take pitch bend ±2 semitones and mod wheel →
  their filter or vibrato); recorded from the keyboard. (The DSP half built 2026-10-16 —
  DR-INST-6: the Basic Synth's bend ± its range and its wheel's vibrato, the Sampler's bend. The lanes built the same
  day — DR-MIDI-3: `bend` and `cc0`…`cc127` (`mod` = `cc1`), linear between points, at rest after their clip; the
  instruments play bend and cc1; every lane goes through MIDI files.)
- **R-ROLL-11 Note tools**: velocity humanise and timing humanise (seeded, so a render is pure), note
  probability (seeded per note), groove templates beside swing, scale lock (a key and a scale snap new and moved
  notes), chord stamps (a chord placed in one click), legato (notes stretched to the next), and
  `pattern arpeggiate <pt> --rate --mode up|down|updown|random --octaves` (a MIDI effect written as notes).
  (**Detailed while building it, N12 — 2026-10-16.** Each tool is ONE edit on the pattern, on its notes or on the
  ones named by `--notes "<pitch@beat> …"` (the roll's selection), and a seed makes it reproducible: the same line on
  the same notes writes the same notes. *Probability* is the one decided while playing: a note's `chance` (0 … 1,
  1 unless set) is rolled per clip and per repetition from a hash of the clip, the repetition, the note's pitch and
  tick — no clock — so the render stays pure, two clips of one pattern vary apart, and `project export-midi` writes
  what the render plays. *Scale lock* is the pattern's (`pattern scale <pt> <key> <scale>` | `off`): a note PLACED
  (`note add`, its `--chord`, `notes add`) lands on the nearest pitch of the scale — a tie goes down, so a major
  chord stamped on any degree becomes that degree's own triad — and a note MOVED in pitch (`note move --to-pitch`,
  `notes move --semi`) goes on in the direction it was moved to the next pitch of the scale; a move in time only, an
  import, a step row, a recording and `pattern transpose` keep their pitches. *Grooves* sit beside swing on
  `pattern quantize --groove <name> [--strength]`: a named template of per-step offsets and accents, empirical and
  listed in the API document. *Humanise* moves each start within ± `--timing` beats and each velocity within
  ± `--vel`. *Legato* ends every note where the next start begins (a chord's notes together), the last at the
  pattern's end. *Arpeggiate* plays, on every `--rate` step of the beat grid, the next pitch of what is held there
  (its pitches over `--octaves`, up, down, up-down without repeating the turns, or a seeded random), each step
  `--gate` of a step long at the held note's velocity, replacing what it arpeggiated.)
- **R-INST-6 Glide**: the Basic Synth gains a mono / legato mode with portamento time (DSP). (Built 2026-10-16 — **RETIRED (R-INST-16): went with the Basic Synth as an instrument.**
  DR-INST-6: constant-time glide, linear in semitones; legato does not strike again.)
- **R-ARR-1 Markers and sections**: `marker add <name> --at <b> [--length <b>]`, rename, move, delete; drawn on the
  ruler, clicked to jump, double-clicked to loop the section; the model lists them. (**Detailed while building it, N13 —
  2026-10-16.** One suite (law 16): Interstellar's `#marker` — `mk_` ids, `name`, `at`, `note`, `marker add <name> --at`
  — in the song's beats and the audio schema's prefix, `#amarker`, with `length` added: a marker with a length is a
  SECTION; one without is a point whose section runs to the next marker, else to the song's end, published as
  `markers[].end` so no front end re-derives it. `transport seek <mk>` and `transport loop <mk>` reach them — the
  ruler's click and double-click, one line each.) (**Added 2026-11-18, for Interstellar R-SONG:** each marker also says
  where its start and its section's end are HEARD — `markers[].seconds`, `markers[].endSeconds` — and the song its
  length heard, `lengthSeconds`: through the tempo map, so a host placing a section in its own seconds never
  re-derives the map.)
- **R-ARR-2 Time edits across the song**: `time insert --at <b> --length <b>` and `time delete --from <b> --to <b>`
  move every clip, automation point, marker and loop after it — ONE edit. (**Detailed while building it, N14 — 2026-10-16.**
  What CROSSES an edit point is decided before anything moves. Inserting, a clip that starts before the point and
  runs over it stays where it is and is named (there is no `clip split` yet — R-EDIT-1); a section, a looping
  automation's span or the loop that holds the point grows. Deleting, what lies wholly inside the span goes (clips,
  automation points, markers); a clip that repeats its material — a note clip, or an audio clip set to loop — and
  starts before the span is shortened by the overlap, since what repeats keeps repeating; any other clip across an
  edge is REFUSED, naming it, and nothing changes. The loop is the session's, not the song's: a time edit moves it,
  and undo leaves it where it is. The ruler's right-click offers a bar opened or taken out there, and the loop's span
  taken out.) (**AMENDED (R-AUTO-14, 2026-10-19):** an automation's points are its own beats and never move; its
  CLIPS move as clips — one crossing a deleted span is shortened, as a note clip is, since what repeats keeps
  repeating.)
- **R-ARR-3 Lane groups**: lanes folded into a named group (`lane group <ln>… --name`), the group collapsed or
  opened (eased); its clips moved together. (**Detailed while building it, N15 — 2026-10-16.** A group is organisation
  only, as a lane is (R-LANE-1): `#alanegroup id=lg_1 name=Drums [folded=on]`, each of its lanes naming it
  (`#alane … group=lg_1`), its lanes side by side in the lane order — `lane group` gathers them at the first one's
  place, `lane move <lg> --to <i>` moves the group whole, a lane moved out of its group's run leaves it and one moved
  into another's run joins it, a group left with no lane goes. `lane ungroup <lg>` lets its lanes go. Its name and
  whether it is folded are the song's (`set lg_1.name=`, `set lg_1.folded=on|off`). Folded, its lanes are ONE row
  showing all their clips; dragged there, they move together — `clips move "<ac> …" --by <beats>`, one edit, a
  grammar any front end can use for a selection of clips.)

**Phase 3 — work with audio**
- **R-REC-1 Record audio** (R-EDM-11): an input port monitored through an armed audio strip (`strip arm <ch>
  --input <port>`, `set <ch>.monitor=on|off|auto`); `transport record` writes the input to a new WAV beside the song
  and makes a clip of it where recording began, sample-aligned (the input latency compensated); punch in/out
  (`transport punch <from> <to>`) and loop recording making TAKES (R-REC-2). (**Detailed while building it, N16 —
  2026-10-16.** A strip's INPUT is the song's — `set <ch>.input=<port>|none`, an input port (`#aport … dir=in`) the
  machine's settings map to a capture device (`port.<name>=<device>`, R-DEV-3); `strip arm <ch> --input <port>` sets it
  and arms in one line. Arming stays the session's and one strip at a time (as R-MIDI-2). MONITORING is the song's —
  `set <ch>.monitor=auto|on|off` (`auto` unless set): `on` the input is heard through the strip — its rack, its fader,
  its meter — whenever it is armed; `off` never; `auto` while armed and the transport is stopped or recording, not
  while it plays the song back. RECORDING (`transport record [--from] [--count-in]` with an audio strip armed) keeps
  the input from the moment recording begins to the stop; at the stop it is written beside the song —
  `<song folder>/Recordings/<strip> <n>.wav`, 32-bit float, the next free number — and a clip of it is put on the
  strip where recording began, all ONE undo ("Record"); a song never saved is refused (there is nowhere beside it
  yet). ALIGNED: the take is moved earlier by the output's latency plus the input's (what was played was heard Lo
  after it was rendered; what was sung arrived Li after it was sung), both as the devices report them — a loop of the
  output back into the input lands on the beat it left. PUNCH: `transport punch <from> <to>` | `off` (the session's,
  as the loop): a recording keeps only `[from, to)` of the song and its clip starts at `from`. Loop takes are R-REC-2's
  (N17). The host's capture is a seam beside the output's (PulseAudio and PipeWire); without one, recording audio is
  refused by name.)
- **R-REC-2 Takes and comping**: each pass over a loop is a take on the clip; the comp is chosen by ranges
  (`clip comp <ac> --take <n> --from --to`), the takes shown under the clip. (**Detailed while building it, N17 — 2026-10-16.**
  Recording an audio line while the song loops makes ONE clip spanning the loop and a TAKE of each pass over it — what
  was heard there that pass (the latency taken out as R-REC-1 says, so the input heard just after the loop turned is
  the end of the pass before, not the start of the next) — each written beside the song as its own file; a pass that
  covers less than half the loop is dropped. The takes are the clip's, in the order they were played
  (`#aclip … ` then `#take src=…` lines), numbered from 1. The COMP is ranges of the song's beats, each naming the take
  that plays there (`#comp take=2 from=4.0 to=5.5`); where no range says, the LAST take plays. `clip comp <ac> --take
  <n> [--from <b> --to <b>]` (the whole clip without a range) is ONE edit — the range overwrites what it covers. A
  comped clip plays each range from its take, crossfaded 5 ms at each seam so a cut never clicks; a render of it is as
  pure as any. A recording with no loop is one take, as before.)
- **R-REC-3 An input, added like an instrument** ✅ (DR-REC-3) (user request, 2026-12-21: *"need feature to add input as an
  instrument, so that user can select audio in device"*). The browser's Instruments tab lists **Audio Input** with the
  instruments; dropped on the lanes or double-clicked it is ONE line, `input add [--name <text>] [--device <device>]
  [--mono]`: an input port of its own (R-DEV-3 — named as the line: "Audio In", "Audio In 2" …), an audio line that
  listens to it, and a plain lane of that name for what it records — one undo. Which device it hears is the machine's
  (`ports[].device`, `ports[].deviceLabel`; "System default" until chosen): the line's menu, **Input… → Device of
  <port>…**, lists the machine's capture devices as they are connected now, one picked ONE `settings set
  port.<name>=<device>:0` line (the machine's, never the song's — law 7). `--device` does that with the add. Deleted
  (R-MIX-24), the line takes its lane (when nothing else is drawn on it) and its port (when no other line records it)
  with it. **AMENDED (the user, 2026-12-21: "too hard to use, and also i don't see the delete button for audio in,
  should have combo box select for audio in the timeline"):** the line's lane is its TRACK (R-LANE-3 amended): the
  header shows the line's name, its arm ring, and a **combo of the device it hears** across its second line (its list:
  the machine's inputs as connected now; one picked ONE `settings set port.<name>=…` line; System default takes the
  port's own device away); the header's menu has Rename… (R-LANE-9), Input Device…, **Delete Input** (`strip delete
  --with-clips`). An input track's M and S are the mixer's (the header's width goes to the device's name). "Audio
  Input" is also in the mixer's + Strip menu. A song made before keeps working: at open the plain lane named as an
  input line, holding only what it plays, becomes its track.
- **R-REC-6 The line you add or choose is the one that sounds** ✅ (DR-REC-6) (the user, 2026-12-21: *"when add input
  to a channel, it should have sound to the line immediately, right now, only turn on record give it sound, and how
  midi work on windows, look like it doesn't link to selected instrument"*). (a) `input add` ARMS the line it makes and
  sets its monitoring to **on**: its input is heard at once, stopped or playing — no Record needed. (**AMENDS R-REC-3 /
  R-REC-1 for such a line:** monitoring was `auto` and nothing was armed until R. Through loudspeakers a microphone
  now feeds back until its monitoring is set off — said to the user.) (b) A track's header clicked ARMS that line (one
  `strip arm`): an instrument's track gets the keyboard, an input's track is the input heard. Arming stays one line at
  a time (R-MIDI-2). Before this the keyboard reached no instrument until its small arm ring was clicked — on every
  platform, not only Windows.
- **R-REC-5 An input is heard and recorded close** ✅ (DR-REC-5) (the user, 2026-12-21: *"why the delay is too much, on
  fl studio the route is audio interface -> fl process -> output, latency is under 20ms"*). An input on the clock's own
  device adds no delay of its own beyond one or two buffers: what its device captured before playback first read it
  (and whatever piles up while the clock stalls) is DROPPED, never kept as a standing delay. Before this it waited in
  the capture's ring for ever — up to half a second, differing from one start to the next. (An input on another device
  was already held at a target — R-DEV-2.) Not changed here, and the rest of the gap to an ASIO host: Solaris plays
  through the system's shared mixer (WASAPI shared mode on Windows, the sound server on Linux), which adds its own
  buffer each way — an exclusive / ASIO driver is a separate request.
- **R-REC-4 R records** ✅ (DR-REC-4) (user request, 2026-12-21: *"when hit R, turn on recording"*; *"recording when playing mean
  record the audio at input instrument above in the same line, save the file in temp folder at project place"*). The
  action `transport.record` (R-SET-4) — default key **R** — starts a recording, and pressed again (or Space) lands it.
  With nothing armed, `transport record` arms for that take the first input line of the song (an audio strip with an
  input; R-REC-3) — the user need not arm; with no input line and nothing armed it is refused, saying how to add one.
  **AMENDED (the user, 2026-12-21: "need to have way to select instrument so that system know which R trigger
  which"):** clicking a track's header CHOOSES the line R records (its header lit, eased — the view's, not the song's);
  R then sends `transport record --strip <ch>`, which arms that line (an instrument: its keyboard; an input line: its
  input) and records it. With no track chosen R records the armed line, else the first input line. **The take is the
  input before the line's effects and fader** (the user: "make sure the recording is pre effect") — measured: a 0.5
  tone recorded through an effect and −60 dB on the line is 0.5000 in the file.
  Pressed while the song plays, recording begins where the song is (no bars counted in unless `--count-in` asks). The take is a clip **on the input's own lane**
  (the lane its clips are on, else the lane `input add` made for it), where recording began (R-REC-1's alignment
  kept). The file is written beside the song, in `<song folder>/Recordings/` as R-REC-1 says. (**OPEN — asked of the
  user:** they said "temp folder"; a take is the song's audio, not a temporary file, so the folder keeps its name
  until they say otherwise.)
- **R-EDIT-1 Audio editing on the lanes** (R-EDM-12): `clip split <ac> --at <b>`; a clip's fades and gain dragged
  on the clip (its corners and a gain line; `set <ac>.fadeIn/.fadeOut/.gain` exist); overlapping clips on a lane
  crossfade by their fades; `set <ac>.reverse=on`; `clip consolidate <ac>…` (bounce in place to one audio clip);
  `clip slice <ac> --every <b>|--transients` making a Sampler kit or clips. (**Detailed while building it, N18 —
  2026-10-16.** SPLIT: `clip split <ac> --at <b>` cuts an AUDIO clip in two where `b` falls inside it — the first
  half keeps the clip's id and its fade in, the second is a new clip (its id said) from `b` with the fade out, each
  fade no longer than its half; the two play what the one did, to the sample (a fade across the cut aside). A
  reversed clip's first half is the END of its span; a clip with takes keeps every take in both halves and its comp
  divided at the cut. A looping clip is cut only where a repetition begins (the refusal names the nearest two); a
  note clip is refused — its notes are its pattern's, shared (R-CLIP-3). REVERSE: `set <ac>.reverse=true|false` (a
  boolean like every other) plays an audio clip's span backwards, `out` to `in`, its takes too (`#aclip … reverse=true`). CROSSFADES: where two audio
  clips on one lane, playing through one strip, overlap — the later beginning inside the earlier and ending after
  it — the earlier's fade out and the later's fade in each last at least the overlap (linear in amplitude,
  R-MIX-11), so one passes into the other without a click; a clip wholly inside another is mixed, not faded. What is
  heard is published (`clips[].fadeInHeard`, `.fadeOutHeard`), the clip's own fades left as set. CONSOLIDATE:
  `clip consolidate <ac> <ac>…` joins audio clips of ONE strip into one: what they play — gains, fades, crossfades,
  reverse, comps — rendered raw (before the strip's devices, fader and pan), from the first one's start to the last
  one's end, written beside the song (`Bounces/<strip> <n>.wav`, 32-bit float) and put where they were, on the
  first one's lane — one edit. A note clip is refused (its sound is its instrument's: a strip's bounce is
  R-PERF-3). SLICE: `clip slice <ac> --every <b>` cuts an audio clip into clips every `b` beats from its start;
  `--transients [--sensitivity 0…1]` where the DSP library's onset detector (REQ-onset-1) finds a sound begins in
  what the clip plays — one edit, the new clips said. `--every <b> --kit` instead makes a new instrument track: a
  Sampler of the clip's file playing its span in N equal slices (`mode=slices`, `slices`, `start`/`end` the span; N
  the whole number of slices nearest the clip's length over `b`, 1 … 64) and a note clip where the clip was, whose
  notes — root + k at the k-th slice's place — play the slices in order, so the kit plays what the clip did; the
  clip stays (mute or delete it). A reversed clip's kit plays its slices reversed, in its order. A looping clip is
  not sliced; a comped one only `--every` (consolidate it first for its transients).)
- **R-WARP-1 Time-stretch** (R-EDM-13, R-CLIP-5): an audio clip follows the song's tempo (`set <ac>.warp=on`, its
  own BPM detected on import or set, `.bpm`), pitch kept; `set <ac>.pitch=<semitones>` shifts pitch, tempo kept —
  a DSP time-stretcher (phase vocoder with transient handling), rendered deterministically. (**Detailed while building
  it, N20 — 2026-10-16.** An audio clip carries `warp` (on/off), `bpm` (its own tempo; 0 unknown) and `pitch`
  (semitones), written on its `#aclip` only when set. WARPED, a clip lasts its span's own beats — (out − in)·bpm/60 —
  whatever the song's tempo, its span stretched by bpm / the song's (pitch kept, REQ-stretch-1, attacks kept,
  REQ-stretch-3); PITCHED, its span is moved `pitch` semitones, its length kept (REQ-stretch-2); both may hold. Turning
  `warp` on with no `bpm` detects it in the same edit (REQ-tempo-1 on the clip's span; nothing heard refuses, naming
  `.bpm`); `clip add --src <file> --warp` drops a file warped, detected on import. `set <ac>.bpm` (20 … 999) and
  `set <ac>.pitch` (−24 … +24) are its addresses; a note clip or one comped from takes refuses them (consolidate a comp
  first). A stretched span is made once (per file, span, ratio and pitch) and kept while it is used; a song tempo
  change makes it again for the new ratio; a render at another rate stretches at that rate. As every render, pure. A
  warped clip cut (`clip split`, `clip slice`) cuts its span at its own beats — each half stretched apart, so a window's
  worth either side of the cut may differ from the whole; `--kit` of a warped or pitched clip is refused (consolidate
  first). The model publishes `clips[].warp`, `.bpm`, `.pitch`.)
- **R-TEMPO-1 A tempo map** (R-EDM-14): `tempo add --at <b> --bpm <v> [--ramp]`, the ruler and every beat↔second
  conversion follow it; render, playback, the metronome, warp and MIDI export agree; automating `project.bpm`
  writes it. (**Detailed while building it, N21 — 2026-10-16.**
  The song's tempo is its `bpm` from beat 0 and a CHANGE at a later beat (`#atempo id=tp_1 at=16.0 bpm=140.0
  ramp=true`): from there on that tempo — or, `ramp`, reached there gliding linearly (in beats) from the tempo before.
  `tempo add --at <b> --bpm <v> [--ramp]` (prints its id), `tempo move <tp> [--at] [--bpm] [--ramp true|false]`,
  `tempo delete <tp>`; one change to a beat, after beat 0, 20 … 999 bpm. Every beat↔sample conversion goes through
  the map — clips, notes, fades, the wheels, the render's range, playback's start, seek, loop and count-in, the time
  bar heard, the metronome's beats, a recording's notes and takes, formulas' `beat` and `bpm`, a warped clip's stretch
  (its own beats heard where the song puts them — the DSP's time map, REQ-stretch-4). A curve stays in BEATS (it is
  read at the song's beat). A song of one tempo renders the bytes it did. `time insert|delete` carry the changes as
  they carry markers. The MIDI file writes each change (a glide as a step every sixteenth). The model publishes
  `tempos[]` (each with where it is heard, in seconds) and `transport.tempo`, the tempo where the time bar is.
  **AMENDED (one model of tempo — law 16; the same day):** "automating `project.bpm` writes it" reads as: the tempo map
  IS `project.bpm`'s automation — `auto create project.bpm` and a formula on it are refused, naming `tempo add`; the
  window edits the changes as a lane of points (part 3), so there is never a second, competing curve of the tempo.
  "The ruler follows it" (part 3, the same day): the ruler stays in bars and beats (the song's time is beats); each change
  is a flag on its band, a glide drawn as a slope, dragged, retyped, glided or deleted there; the song bar shows the tempo
  where the time bar is and a drag on it changes the change in effect there (`transport.tempoId`).)

**Phase 4 — open the ecosystem**
- **R-PRESET-1 Device presets** (R-EDM-20): `preset save <dv> <name>`, `preset load <dv> <name>`, a preset store
  per device type in the machine's data folder (factory presets shipped beside it); the browser's Presets tab
  lists and drops them (R-BROWSE's preset half). (**Detailed while building it, N22 — 2026-10-16.** A PRESET is a
  device's set values (the registry's names and texts, as the `.slp` keeps them, and a sampler's sound) under a name,
  in a text file `<folder>/<type>/<name>.slpreset`. Two folders: the USER's — the machine's data folder
  (`$XDG_DATA_HOME/solaris/presets`, `SOLARIS_PRESETS` overriding, as the settings) — and the FACTORY's, shipped with the
  app and never written. `preset save <dv> <name> [--replace]` writes the user's (an existing name refused without
  --replace; a name with a path in it refused); `preset load <dv> <name>` sets the device to it — every value back to
  the registry's default first, then the preset's, ONE edit, each value checked as `set` checks it (a preset of another
  type refused); the user's preset of a name wins over the factory's. `preset list [<type>]` prints them; `preset delete
  <type> <name>` deletes a user's (a factory's refused). A drop is one line: `device add <ch> --type <t> --preset <name>`
  and `clip add --instrument <t> --preset <name>`. Saving and deleting change the machine, not the song (no undo, no
  unsaved mark). The model publishes `presets[]` (type, name, factory) for the browser.) (**AMENDED (Pulsar P-UI-6, user request 2026-12-02):** a preset file may carry a
  `category = <name>` header line — the folder a browser files it under. Solaris reads past it (as it does `name`);
  `preset save` does not write one; the Presets menu here is still one list a type.)
- **R-PRESET-2 Song templates**: `project new <path> --template <name>`; File › Save as Template. (**Detailed while
  building it, N23 — 2026-10-17.** A TEMPLATE is a song kept to start others from: `<folder>/<name>.slp`, in the user's
  templates folder (`$XDG_DATA_HOME/solaris/templates`, `SOLARIS_TEMPLATES` overriding) or the factory's shipped with the
  app (never written). `template save <name> [--replace]` writes the open song there as it is — its strips, devices,
  lanes, patterns, clips, markers, tempo — every file it names (a clip's, a sampler's) made absolute, so a song started
  from it anywhere finds them; an existing name refused without --replace, a name with a path in it refused.
  `project new <path> --template <name>` starts a song from it: the template's song with the new song's name and id
  (from its path, or --name), its tempo, meter and rate unless --bpm, --sig, --rate say; the user's template of a name
  before the factory's. `template list`, `template delete <name>` (a factory's refused). Saving and deleting change the
  machine. The model publishes `templates[]` (name, factory) for the window.)
- **R-PRESET-3 A sample library**: tags and favourites on files (`sample tag <file> <tag>`), search by name and tag
  (`browse --search`), in the browser. (**Detailed while building it, N24 — 2026-10-17.** The LIBRARY is the machine's
  (never a song's): a text file in its data folder (`$XDG_DATA_HOME/solaris/library`, `SOLARIS_LIBRARY` overriding), a
  line per file that has tags — its absolute path, then its tags. A tag is a word of 1 … 32 letters, digits or dashes,
  kept in lower case; `favourite` is one like any other, with its own command. `sample tag <file> <tag>`, `sample untag
  <file> <tag>`, `sample favourite <file> [on|off]` (on when not said) — no undo, no unsaved mark. `browse --search
  <text>` finds audio files whose name holds the text (any case) or that carry a tag starting with it, in the sample
  folders (or `<folder>` when given) and their sub-folders — eight levels down, the first 200 found — and the
  library's tagged files wherever they are; `browse --favourites` lists the favourites. Found files are the browser's
  entries (`browser.search` says what was searched). The model publishes `library[]` (path, tags, favourite).)
- **R-PRESET-4 Every type has a default, Init, never written over** ✅ (DR-PRESET-4) (user request, 2026-12-03: *"pulsar … add
  init (default preset), and save + save as for storing preset, default preset can not be overwrite"*): `presets[]` lists
  each type's "Init" first (factory, category "Init"); `preset load <dv> Init` puts every value back to the registry's
  (one edit); `preset save … Init` and `preset delete <type> Init` are refused. A preset's file `category` is published
  (`presets[].category`) — the folder Pulsar's browser files it under.
- **R-VST-6 Hosting other makers' VST3** (R-EDM-17): `plugins scan` lists `~/.vst3` and the system folders;
  `device add <ch> --plugin <id>` loads one, each in its OWN process (`solaris-plughost`), audio exchanged through
  shared memory a block at a time; a plugin that crashes or overruns its budget goes offline (its strip passes
  dry, said in the model) and never takes the song with it; its latency compensated (R-MIX-17); its parameters
  addressable and automatable; its own editor in a window (the host's X11 embed). (**Detailed while building it, N25 —
  2026-10-17**, the design in discussion.md Round 9. Scanning: `plugins scan` reads `SOLARIS_VST3_PATH` (colon-separated)
  or else `~/.vst3`, `/usr/lib/vst3`, `/usr/local/lib/vst3`, each bundle in a helper process of its own
  (`solaris-plughost --scan`) so a module that crashes while read loses only itself, said by name; the list — each class
  with its id (UID), name, vendor, instrument or effect, bundle — is the machine's, kept in its data folder
  (`SOLARIS_PLUGINS` overriding), printed by `plugins list`, published as `plugins[]`. A plugin in a song is a device of
  type `vst3` naming its class and bundle (`device add <ch> --plugin <id>`; an instrument's as the strip's first, as
  the registry's); its parameters are the plugin's, numbers 0 … 1 by id (`p<id>`) — set, read and bound as any; its
  state kept in the song as the plugin gives it. One helper process per plugin instance plays it — audio and events
  through shared memory a block at a time, the audio thread waiting at most the block's duration; a render runs its
  own instance and waits. Its latency compensated (R-MIX-17). The helper dying or overrunning takes it offline (an
  effect passes dry, an instrument is silent, the model says why); a missing bundle too, the song still opening.
  (**Detailed further while building it, N25 part 2 — 2026-10-17:** an instrument plugin is an instrument strip's —
  `strip add --kind instrument --plugin <id|name>` and `clip add --plugin` (one drop, R-BROWSE-3); `device add --plugin`
  takes an effect and refuses an instrument naming the line that takes it. A plugin is named by its id or its name in
  any case. Live, a block may wait its own duration, an engine block's (128 frames) at least — the engine splits at
  every note, so a plugin's notes and value changes go with the next block, at its start; a render waits up to 60 s a
  block. Offline is for good — the helper ended then and there — until `device reload <dv>` (not an edit) starts a new
  one from the last state; a plugin that goes offline is said once (`plugin.offline device why`), shown in
  `devices[].offline/why` and in `audit`; a render says which were offline, and so silent or dry in its file. An effect
  gone offline passes its input still as late as its latency (the engine compensated it), never early. The song's
  set values win over its state: a plugin is given its state, then the values the song sets; its state is asked for
  whenever the song or its autosave is written. A note preview and the input monitor play their own instance (another
  stream), never the song's. A plugin's presets are its own (`preset save|load` refused). Not yet: the pitch and mod
  wheels are not sent to a plugin (VST3 maps them to parameters through the plugin's own MIDI mapping — a later task).)
  (**Detailed while building it, N26 — 2026-10-17:** a plugin's OWN editor — `device editor <dv>` opens it in a window
  of its own made by the helper (the plugin's view in a top-level X11 window titled "<plugin> — <strip>", driven by the
  helper's run loop: the plugin's own process, so an editor that crashes takes only its plugin offline); `device editor
  <dv> --close` closes it, and so does the window's own close. Not an edit. The helper plays on a thread of its own, so
  an editor never delays a block. What is turned in the editor reaches the processor at once (the helper's next block)
  and the song as `set <dv>.p<id>` — consecutive ones one undo step, as a dragged fader's; a plugin that changes its own
  values (a preset of its own) puts the song's stored ones to what they became. The model: `devices[].editor` (open),
  said by `plugin.editor device open`. The device panel (part 2): a plugin device shows its parameter list (no face),
  an Editor button, and — offline — a banner saying why with Reload (`device reload`), each eased. With no display the
  editor is refused, saying so; tests never open a window on a display.)
- **R-CTRL-1 MIDI learn**: right-click a number › Learn MIDI CC — the next CC moved binds it (`map add <cc>
  <address>`); mappings are the machine's settings; the transport keys of a keyboard (MMC) work.
  (**Detailed while building it, N27 — 2026-10-17:** a CONTROL is a controller number — `<n>` (0–127, on any channel)
  or `<ch>/<n>` (on channel 1–16 only). `map add <cc> <address>` binds it to any NUMBER a formula can drive (a strip's
  gain or pan, a send's gain, the master gain, a device's numeric parameter, a plugin's `p<id>`), one address per
  control (added again: moved); `map remove <cc>`; `map list`; `map learn <address>` waits for the next controller
  moved and binds THAT one (said, `map.learned`; its value is not taken), `map learn --cancel` stops waiting. Mappings
  are the machine's settings (`map.<cc> = <address>` in its file) — not an edit, never in the song; one naming what the
  open song does not have does nothing, and `audit` says so. A mapped control moving sets its address — 0 … 127 over the
  address's travel: a gain by the mixer's fader law (the dock's, now one copy for both), a device's parameter by the
  registry's own normalisation (its taper, as a knob), anything else linearly — as `set <address>=<value>`, landing as
  a plugin editor's edits do (consecutive ones one undo step). MIDI Machine Control (a keyboard's transport keys):
  Play and Deferred Play → `transport play`, Stop and Pause → `transport stop`, Record Strobe → `transport record`,
  Rewind / Fast Forward → a bar back / on (`transport seek`). The MIDI input opens while there are mappings or a learn
  waits, as for an armed strip. The model: `settings.mappings[]` (cc, address, inert) and `mapLearning`. In the window
  (part 2): a number's menu offers Learn MIDI CC — and Forget CC <n> when it has one; while a learn waits the song bar
  says so; the Settings sheet's MIDI page lists the mappings, each removable.)
- **R-CTRL-3 Macros** (the user, 2026-12-30: *"must have macro that run a script, like when i create a macro, trigger on a
  note of midi10 hit, it will do midi1 transpose +1 or mute a channel, etc to do a live perform. macro must have
  capturing so that i can fast bind a key when create event"*). The song holds MACROS (`macro add|set|delete|list`): a
  trigger — a key or a control (CC, as it rises past half) of a named port, or of any device — and a SCRIPT: Solaris's
  own command lines, `;` between them; an optional second script (`--again`) is what the next press does, then the first
  again. A trigger is the key AS PRESSED on the port's devices, before any filter: a transpose never moves it. A
  trigger key makes no sound unless `--through`. **Capture:** `macro learn <mc>` binds the next key or control used.
  **Recording what it does:** `macro record <mc>` … `--stop`: every value set in between becomes the script, and the
  values they had before become the second press. `macro run <mc>` fires it by hand. A song may come from someone
  else: a script may only hold what a show needs (`set`, `midi`, `transport`, `launch`, `strip arm`, `meters clear`) —
  nothing that writes, opens or runs a file. What a macro sets IS the song's value, as a mapped control's is (R-CTRL-1).
  A line that could never run — an unknown address, a value out of its range — is refused when it is written. `macro add
  --learn` makes one that waits for its key at once. The window: View › Show Macros. (✅ DR-CTRL-3, 2026-12-30.)
- **R-CTRL-4 Macro knobs** (user request, 2026-12-30: *"also add macro knob for the whole project, so that i can link macro
  knob to midi and use the macro in instrument param, macro should show desination of it"*). The song holds KNOBS (`knob
  add|set|delete|list`): a name and a position, 0 … 1, at the address `kn_1.value` — a number like any other (R-AUTO-1):
  set, automated, read by a formula. **Linked to MIDI:** `knob learn <kn>` binds the next control moved — a CC of a named
  port, saved in the SONG as a macro's trigger is (R-CTRL-3), so other hardware can stand behind the port; that control
  then turns the knob and no longer reaches an instrument. **Used in a parameter:** `knob link <kn> <address> [--from
  --to]` — the knob's travel over a range of the address, which IS a formula (R-AUTO-2) and so is explained, saved and
  cleared as one: `lerp` (straight), and two curves new for it, `glide` (in ratios, for a frequency or a time) and `fade`
  (in loudness, for a gain). The first link moves the KNOB to where the parameter is, so linking changes no sound; an
  unlinked parameter stays where the knob left it. One knob moves many; a parameter has one knob. **Its destinations** are
  whatever reads it, a hand-written formula too, and the model lists them. **Live:** a knob turned moves its destinations
  without rebuilding the engine — held notes go on — while the song plays AND while it is stopped with an instrument or a
  line live (R-MIDI-6), gliding between a controller's 128 steps. The window: View › Show Macro Knobs; a parameter's menu:
  Macro Knob…. (✅ DR-CTRL-4, 2026-12-30.)
- **R-CTRL-2 Control surfaces**: a Mackie Control / HUI surface's faders, pans, mutes, solos and transport follow
  and move the mixer.
  (**Detailed before building it, N28 — 2026-10-17**, the design in discussion.md Round 10: `settings set
  surface=mcu|hui|none` and `surfacePort=<port>` — the machine's; the surface's port is its own, in and out, and the
  keyboard never listens to it. Eight channel strips over the song's strips in processing order, from a bank the
  surface moves (bank: eight, channel: one — the session's). In: a fader → `set <ch>.gain` by the fader law, the master
  fader → `project.masterGain`, a pot → the strip's pan (0.02 a step), mute / solo → `set <ch>.mute|solo` toggled, arm
  → `strip arm` (again: disarm), Play / Stop / Record / Rewind / Fast Forward → `transport …` as MIDI Machine Control's
  are. Out — only what changed: each fader at its strip's gain (not one a hand is on), mute / solo / arm lights, each
  pot's ring at its pan, each strip's name on the text (Mackie's scribble strip; HUI's four-character names); a slot
  past the last strip at the bottom and dark. HUI's ping is answered. The model: `settings.surface`,
  `settings.surfacePort`, and `surface` (connected, its bank). Not yet: values on the text, the jog wheel, function
  keys, several surfaces.)
- **R-PERF-1 A CPU meter**: the audio thread's load (DSP time over the block's time) and per strip, published and
  drawn in the song bar. (**Detailed while building it, N29 — 2026-10-17:** the load is the time the audio thread spends
  on a block — everything but waiting for the device — over the block's duration, read on that thread from a clock
  before and after (no allocation); smoothed over about a third of a second, and its worst block since the model last
  looked kept too (over 1 is a block that missed its deadline). A strip's share is the time its own processing took
  in those blocks (the engine adds it up only when asked — a render is never timed: it has no deadline). Published while
  playing: `transport.cpu`, `transport.cpuPeak`, `strips[].cpu`; stopped, 0. Drawn in the song bar before the master
  meter: "CPU" and its percentage over a thin bar, easing as a value catching up, the destructive colour from 80 %.)
- **R-PERF-2 A multi-core engine**: strips that do not feed each other render in parallel on a worker pool,
  byte-identical to one thread (R-RENDER-1). (**Detailed while building it, N30 — 2026-10-17:** a strip NOTHING feeds — no
  route, send or key into it — does its own work (its clips or notes, its instrument, its rack) before the others, on
  a pool, in any order: nothing it reads is written by another strip. Then everything else runs as on one thread, in
  processing order — the fed strips' own work, and every strip's fader, pan, sends, keys and outputs — so each sum is
  added in the same order, and the bytes are one thread's. Workers take the audio thread's floating-point mode. The
  audio thread takes items too and never waits to START (a worker still leaving an old job: it works alone); it waits
  only for the items it handed out. `settings set threads=auto|1…16` — the machine's (auto: the cores but one, at most
  8); live playback and a render both use it. Measured: a render and live playback, one thread against several,
  byte-identical; an engine run with its free strips in reverse order, byte-identical.)
- **R-PERF-3 Freeze / bounce** (R-EDM-18): `strip freeze <ch>` renders the strip to audio and plays that instead
  (its devices idle); `strip unfreeze`; `strip bounce <ch>` makes the audio a clip on a new strip. (**Detailed while building it, N31 — 2026-10-17:** what is rendered is the
  strip's OWN sound — its clips or notes through its instrument and rack, its devices' automation with them — at unity,
  centred, before its fader: from the song's start to its end and the tail after (until it falls under −90 dB, 10 s at
  most), 32-bit float, beside the song (`Frozen/<strip> <id>.wav`; a bounce: `Bounces/<strip> <n>.wav`). Frozen, the
  strip plays that file from the start instead — its clips, notes and devices kept but idle (not built: they cost
  nothing) — and its fader, pan, mute, solo, sends and output work as before; the song sounds as it did (to float
  precision). Only a strip NOTHING feeds can be frozen (its sound is its own); the file is beside the song's (an open
  song always has one — `project new` writes it). `strip unfreeze <ch>` plays its own work again (the file stays: an undo may want it). Both are edits (one undo
  each). `strip bounce <ch>` puts the same render as an audio clip at beat 0 on a NEW strip (R-MIX-2's rule for a new
  file), the strip itself untouched. The model: `strips[].frozen` (the file, "" none); `audit` says a frozen strip's
  edits are not heard until it is unfrozen. **Detailed while building it, N31 part 2 — 2026-10-17:** in the mixer, a
  strip's menu offers "Freeze" and "Bounce to a new strip" when nothing feeds it (`strips[].fromStrips` empty — the
  service's answer, not the widget's), "Unfreeze" when it is frozen — each one line. A frozen strip's rack recedes (its
  devices idle) under a "FROZEN" pill in the accent; both ease in and out, never snap. A freeze renders before it
  answers, as an export does.)
- **R-PERF-5 The threads that make sound say so** (user, 2026-12-31: *"when performing, all go to audio processing"*):
  each is named `audio:<who>`, by which synos keeps the fast cores for them (its R-GUARD-20). On a machine with fast and small
  cores, `auto` threads while playing are no more than the fast cores but one: a block waits for its slowest piece.
- **R-PERF-4 A CPU limit, and silence that costs nothing** ✅ (DR-PERF-4) (user request, 2026-12-03: *"setting should have
  cpu cap and UI size like cosmo too … some peak point is really lag, try optimize it by using multi core"*). Settings ›
  Audio has **CPU limit** — 25 / 50 / 75 / 100 % (Cosmo's row, R-CPU-3), default 75 — and **Engine threads** beside it
  (Auto, 1 … 16). Auto is now that share of the machine's cores, never all of them (one is the window's), at most 16 —
  **AMENDS R-PERF-2's "the cores but one, at most 8"**; a number is that many. `settings set cpuPercent=1…100`; the model
  publishes `settings.cpuPercent` and `settings.engineThreads` (what they come to here). An instrument with nothing
  sounding costs nothing past its effects' tails (DSP (A23)). UI size stays where it was: Settings › Interface › UI
  scale, 75 … 200 % (R-ACCESS-1). GPU: the sound is not moved to a GPU — a block is a few milliseconds and a GPU's
  round trip alone is longer; the window's drawing is Cairo on the CPU, and a GPU drawing back end is a separate project
  (offered, not built). Measured on this machine (24 threads), the festival song's drop, 25.6 s of audio: 20.6 s of one
  core in the Debug build, 4.3 s optimised; 1.9 s wall with Auto threads.
- **R-DEV-1/2/4 Several devices** (R-EDM-19, P2): a port on a second device played clocked to the first,
  drift-corrected (R-DEV-2), latency aligned (R-DEV-4). (**Detailed before building it, N32 — 2026-10-17, discussion
  Round 11:** a FOLLOWER is every device other than the clock that an output port of the playing song is mapped to;
  its own stream and thread, fed by the audio thread through a lock-free ring; a follower that cannot open is silent
  and said once, the song plays on. The DSP library's `AdaptiveResampler` (windowed sinc, 64 taps, a ratio changeable
  every block without a click) and `FillController` (a PI loop holding the ring's fill at its target — its integral
  the drift, in ppm, clamped at ±2000) keep it on the clock: two crystals 1000 ppm apart for simulated minutes hold
  the fill within a few frames, never underrun, and read the drift to under 1 ppm. Every port is heard at the same
  moment (within a millisecond, measured): a follower's fill target is its delay; a clock path faster than a follower
  is delayed on the clock's channels, set at play. An input on another device is held to the clock the same way (the
  input seam says what it has buffered). Seen while playing: `transport.devices[]` — id, role (clock | follower |
  input), latency, drift ppm, xruns, why silent — and in Settings › Audio. Not yet: a follower at a rate unlike the
  song's; re-aligning after play. **Detailed while building it, N32 part 4 — 2026-10-17:** Settings › Audio lists the
  open song's PORTS under its settings, one row each (growing in, shrinking out): its name and direction, a field
  naming the device it is on — "Clock device" / "Default input" when it is on none — and a line under the name: where
  it plays when stopped; while playing, its device's state (the clock, or held to it, its latency, drift and xruns, or
  why it is silent), the line cross-fading as it changes. A click on the field lists the clock (or the default input)
  and every device of its direction; a pick is ONE line, `settings set port.<name>=<device>:<channel>` (or empty).)

**Phase 5 — grow the sound and the craft**
- **R-INST-7 Wavetable synth** (**Detailed while building it, N33 — 2026-10-17:** the DSP library's "wavetable" **RETIRED (R-INST-16): the wavetable is Pulsar's layer, not an instrument of its own.**
  (REQ-wavetable-1…3) — two oscillators each reading a table: six built in (Basic, Pulse, Harmonics, Formant, Sync,
  Fold) or a sound of 2048-point cycles given as its sample (`set <dv>.sample=<file>`, as a sampler's); a position
  through it, moved by the filter envelope; nothing above Nyquist at any pitch; BasicSynth's filter, envelopes,
  unison, voices and expression. Solaris has it with no code of its own: its panel, face, addresses, `.slp` keys and
  API rows come from the registry.) · **R-INST-8 FM synth (4 operators)** (**Detailed while building it, N33 —
  2026-10-17:** the DSP library's "fm" (REQ-fm-1…3) — four sine operators by phase modulation in the TX81Z's eight
  algorithms, operator 4 fed back, an envelope, level and velocity sense each; bend and vibrato; 16 voices. Here with
  no code of its own, as the wavetable.) · **R-INST-9 Multi-sample instrument** (**Detailed while building it, N33 —
  2026-10-17:** the DSP library's "multisample" (REQ-multisample-1…3) read from an SFZ — its regions by key and
  velocity layers, in turn (round robin) or by chance, looped or one-shot, choking by group, an envelope each. Its
  `sample=` is the .sfz: Solaris reads the text and decodes the sounds it names beside it (the library never opens a
  file); an opcode it does not read, or a sound that cannot be read, is said, never fatal.) · **R-INST-10 Granular
  sampler** (**Detailed while building it, N33 — 2026-10-17:** the DSP library's "granular" (REQ-granular-1/2) — a
  sound given as its sample (`set <dv>.sample=`) played as a cloud of grains: their size, density and place (scanned,
  sprayed), pitched by the note against a root, sprayed in pitch and pan; an envelope. Here with no code of its own.)
  · **R-INST-11 808** (**Detailed while building it, N33 — 2026-10-17:** the DSP library's "808" (REQ-808-1/2) — one
  voice, its pitch the note punched down to at each attack, gliding between held notes, a long decay, a click, a
  normalised drive, a tone. Here with no code of its own.) · **R-INST-9 Multi-sample instrument**
  (SFZ import, velocity layers, round robin) · **R-INST-10 Granular sampler** · **R-INST-11 808** (a tuned bass
  drum with glide and drive) — each a DSP instrument with a registry entry (law 1).
- **R-FX-6 Multiband compressor** · **R-FX-7 Gate / expander** · **R-FX-8 Transient shaper** · **R-FX-9 De-esser** **RETIRED (R-INST-16): none is offered; those Pulsar's rack uses live on inside it.**
  · **R-FX-10 Saturator / bitcrusher** · **R-FX-11 Phaser** · **R-FX-12 Flanger** · **R-FX-13 Stereo imager**
  (width, mono below a frequency) · **R-FX-14 Convolution reverb** (an impulse-response file) · **R-FX-15 Pitch
  shifter** · **R-FX-16 Vocoder** (a sidechain carrier) · **R-FX-17 Tuner** (a meter, not a sound) — each a DSP
  effect with a registry entry. (**Detailed while building them, N34 — 2026-10-17:** each is the DSP library's, with a
  REQ- line and its math, and here with no code of its own — added as one line, its parameters addresses. R-FX-6: three
  bands split by Linkwitz-Riley crossovers that sum flat, each its own compressor (REQ-fx-multiband-1). R-FX-7: below
  its threshold turned down by its ratio (100: a gate; 2: a 2:1 expander), never by more than its range; held open
  a while before it closes; keyable — opened by another track (REQ-fx-gate-1). R-FX-8: more or less attack and more or
  less sustain (−100 … +100 % each), whatever the level — how the level moves, not how loud it is; untouched at 0 %
  (REQ-fx-transient-1). R-FX-9: the sibilance above a frequency heard and held at a threshold, never cut by more than
  a range — the band alone turned down (split) or the whole sound (wide); untouched while nothing is over
  (REQ-fx-deesser-1). R-FX-10: two devices — a saturator (soft, hard, tube or fold, driven; oversampled, so what it
  adds does not fold back into the band; its latency compensated as the limiter's is, R-MIX-17) and a bitcrusher
  (bits and a lower rate, its steps and images left in on purpose) (REQ-fx-saturator-1, REQ-fx-bitcrusher-1).
  R-FX-11: notches swept by an LFO — its stages, centre, depth, rate, feedback, the right channel ahead of the left,
  a mix (REQ-fx-phaser-1). R-FX-12: a short delay swept and fed back — a comb whose teeth sweep; its delay, depth,
  rate, feedback, the right ahead of the left, a mix; never running away at any feedback it offers (REQ-fx-flanger-1).
  R-FX-13: a width (0 … 200 %: mono … the side doubled) and mono below a frequency, the image above it kept where
  it was; untouched at its defaults (REQ-fx-imager-1). R-FX-14: a recorded room — an impulse-response file (any
  format the machine decodes, any rate) given to the device as a sampler is given its sound, dropped with it in ONE
  line (`device add --sample`, R-BROWSE-3); a mix and a wet level; its latency compensated (R-MIX-17)
  (REQ-fx-convolution-1). R-FX-15: a sound moved up or down (semitones and cents), its length kept, in real time; a
  window that trades smoothness for latency, the latency compensated; untouched (only late) at no shift
  (REQ-fx-pitch-1). R-FX-16: a channel vocoder on the strip that speaks (the modulator), its carrier another strip
  through a sidechain send exactly as a compressor's key (R-MIX-15) — it has no Sidechain switch: its key is always
  its carrier, and the audit counts it as heard; no key, silence (REQ-fx-vocoder-1). R-FX-17 (docs/discussion.md
  Round 12): a tuner — the pitch of what passes through it (untouched), as a frequency, the nearest note and its
  cents, against a reference A4; read while playing in its window (a needle that eases), in the model and by
  `get <dv>.<reading>` (never `set`); a device's READINGS described by the registry as its parameters are.)
- **R-MIX-19 Group / VCA faders**: a VCA moves the gain of the strips assigned to it, adding its dB. (**Detailed
  before building, N35 — 2026-10-17, docs/discussion.md Round 13:** a VCA is a strip of kind `vca` — a name, a colour,
  a fader, a mute and a solo, and no audio (no clips, rack, output or sends; nothing routes to it, each refused
  naming why). A strip follows at most one VCA (`set <ch>.vca=<vca>|none`; `vca=` on its `.slp` line); a VCA follows
  none. A member plays at its own gain plus the VCA's dB — a formula or automation on its gain too, the VCA's dB added
  after it; a muted VCA mutes its members, a soloed one solos them. Its fader moved while playing moves its members at
  once. The model says whom a strip follows and whom a VCA moves; the dock shows a VCA with no meter, and on a member
  the dB its VCA adds. Not yet: nesting, a VCA's own gain automated, a VCA's pan.)
- **R-MIX-20 Per-strip tools**: phase invert, width, mono check on the master; solo-safe on buses. (**Detailed before
  building, N36 — 2026-10-17, docs/discussion.md Round 14:** a strip's phase (on/off) and width (0 … 200 %: mono … the
  side doubled) are its own, applied to its sound after its rack and before its pre-fader sends and fader, untouched
  at their defaults, and moved live with no rebuild; the mono check is the listener's — `transport mono on|off` folds
  what the speakers get to mono, never a render or the song; a bus may be solo-safe — a solo never silences it, its
  mute still does; a line that is not a bus is refused. Seen in the strip's menu and on its card; the master's Mono
  lit while on. Not yet: a width automated or bound; polarity per channel.)
- **R-MIX-21 The dock's cards fit its height; the wheel walks sideways** ✅ (DR-MIX-21) (user request, 2026-12-03: *"fix
  the UI, the sources and buses need to fit to the height, scroll will use for horizontal scroll"*). A card is always
  exactly the dock's body: never scrolled up or down. Shorter than its whole layout, the rack's band (generator,
  effects, sends) gives way from its foot — the sends, then the last effects, then the generator — clipped and fading,
  a part that is gone taking no click; pan, fader, readout, M / S / R and the output keep their places at the foot; the
  fader's zone shrinks last, to 24 px. The dock is never dragged shorter than that least card (`kMinBodyH`). The wheel
  over a mixer page scrolls its strips sideways, plain or with Shift (**AMENDS R-UI-17's rule for the dock**; the
  matrix keeps its two directions).
- **R-MIX-22 A strip's menu mutes and solos it** (DR-MIX-22) (user request, 2026-12-07: *"can right click to mute or solo a
  bus"*): every strip's menu in the dock — a bus's, a source's — begins with Mute / Unmute and Solo / Unsolo, ONE `set
  <ch>.mute=…` / `.solo=…` line each, as its M and S buttons send.
- **R-MIX-23 Right-click an S to clear every solo** (DR-MIX-23) (user request, 2026-12-07: *"when right click solo button,
  if solo is turned on, deselect solo on all track"*): a right-click on any strip's S — the dock's or a track header's
  (R-LANE-4) — while any strip is soloed sends ONE `set <a>.solo=false <b>.solo=false …` line, so it is one undo step;
  with nothing soloed it opens the strip's menu as before (R-MIX-22 / R-LANE-3).
- **R-MIX-25 A device's own menu in the mixer** ✅ (DR-MIX-25) (user request, 2026-12-21: *"need to be able to delete
  the old plugin that is not available too"*). A device chip right-clicked opens its menu: Open (or **Try Loading
  Again** — `device reload` — when its plugin is offline), Bypass / Turn On, **Remove Effect** (`device remove`); an
  instrument's first device — one this build no longer knows included — offers **Delete Instrument** (`strip delete
  --with-clips`). Each ONE line; a plugin that is offline, or a type no longer in this build, is removed as any other.
- **R-MIX-24 A deleted instrument leaves nothing behind** ✅ (DR-MIX-24) (user request, 2026-12-21: *"when delete an
  instrument, it still there"*). `strip delete <ch> --with-clips` — the window's Delete Instrument — takes with the
  strip, in the one edit: its clips and slots (as before), **its tracks** (every lane that was its track and shows no
  other clip — it used to stay as an empty row named after the instrument, which is what the user saw) and **the
  patterns only it played** (a pattern another strip's clip or slot still plays stays). Undo brings all of it back.
  A track that still shows something else's clip stays, a plain lane keeping the name it showed. (**AMENDS R-LANE-3**,
  which said a deleted instrument's tracks become plain lanes.)
- **R-VER build** (R-VER-1…4): versions of a song — built (N37, DR-VER-1).
- **R-COLLECT-1 Collect and save**: `project collect` copies every file the song uses into its folder and rewrites
  the paths; a relink window for missing files (`clip relink <ac> <file>`, or a folder searched).
  (**Detailed before building, N38 — 2026-10-17, docs/discussion.md Round 16:** what a song uses — clips' files and
  takes, a device's sample, an `.sfz` and every sound it names, a frozen strip's render — in main and in EVERY version;
  `project files [--missing]` lists them. `project collect [--dry-run] [--save]` copies what is outside the song's folder
  into `Samples/` (an `.sfz` with its sounds, their layout kept), never over a different file, and rewrites every
  reference in main and every version as ONE edit. `project relink <file> --to <new>` and `project relink --folder <dir>`
  (each missing file found by name) relink across the whole song, ONE edit each; `clip relink <ac> <file> [--take n]`
  one clip of the open song. `missing[]` published. Seen: File › Collect and Save, File › Relink… (a window of missing
  files: Locate…, Search a Folder…), a toast when a song opens with files missing.)
- **R-LAUNCH-1 A clip launcher**: a session grid (scenes × tracks) whose slots start in time with the song, beside
  the arrangement; launched clips recorded into the arrangement.
  (**Detailed before building, N39 — 2026-10-17, docs/discussion.md Round 17:** scenes (`#ascene`) × strips; a slot
  (`#aslot`) a pattern or a file waiting in a scene for an instrument or audio strip. Launching is live, as the keyboard
  is: a strip follows the arrangement until a slot on it launches, then the session's (playing, looped, or stopped)
  until `launch back`; every launch, stop and return on the next quantum (`project.launchQuantize` bar|beat|none),
  heard from the same graph through live messages, never in a render. While recording, the session's spans land as
  clips on the strips' lanes and the arrangement under them gives way (a note clip gains `offset=`), so the song plays
  back what was heard. Seen: View › Session, a grid in the timeline's place.)
- **R-VIDEO-1 A video lane**: a video file shown in a window, synced to the transport (decoded by the host's
  FFmpeg), with an offset; a render can carry it into the export.
  (**Detailed before building, N40 — 2026-10-17, docs/discussion.md Round 18:** one picture a song (`#avideo`, its
  `offset` seconds on the song's clock); `video set <file> [--offset]`, `set vd_1.offset=`, `video remove`; the host
  probes it, decodes a frame at a time, and muxes the export; the model's `video.time` is the picture's seconds at the
  heard position. `render --out <f.mp4|.mov|.mkv> --video` copies the picture's stream (shifted by the offset) beside the
  mix. Seen: View › Show Video (a window), a video row on the lanes (thumbnails; dragged, the offset), the Export sheet's
  "With the video". **Part 1 built 2026-10-17 — DR-VIDEO-1:** the node, the grammar, the probe, `video` in
  the model, the frame decoder, `render --video` and its mux; an end cut in DECODE order, so a B-frame's reference stays
  — a frame or two may show past the mix's end, never a broken one. **Part 2 built 2026-10-17:** View › Show Video, the
  window — the frames the host's, asked only on a change. **Part 3 built 2026-10-17:** the picture's row on the lanes —
  thumbnails at the model's points, dragged as ONE `set <vd>.at=<beat>` (a beat, so the lane needs no tempo map) — and
  the Export sheet's "With the video" — greyed, not hidden, while the song has no picture: the sheet never jumps.)
- **R-COLLAB-1 Sharing a song through a folder**: no server — a song saved into a shared (or Git) folder; when the
  file changed under an open song, its edits and the other's are merged node by node (by id), a conflict on one
  node asked about (**Detailed before building, N41 — 2026-10-17, docs/discussion.md Round 19:** the base is the
  text this window last read or wrote; the save is atomic; the file is looked at once a second (`project sync` now);
  nothing unsaved → reload; else `mergeSongs(base, mine, theirs)` node by node — one side's change taken, both sides' a
  CONFLICT, the same new id on both renumbered on mine with its references; ONE edit; conflicts listed in the model and
  answered by `project sync --take theirs|mine [<id>]`; a save refused while one is pending. Seen: a toast and a
  Conflicts sheet. **Built 2026-10-17, DR-COLLAB-1:** the merge in the model (the versions' node table shared), the service (the base,
  an atomic save, `pump`'s look once a second, `project sync`; a save over a file that does not read as a song writes it
  whole), the window (a toast; the Conflicts sheet, its rows telling the sides apart by the fields that differ).)
- **R-ACCESS-1 Accessibility**: a UI scale setting (eased), a high-contrast theme, every control's name and value
  published for assistive technology (AT-SPI through the host), all of it reachable from the keyboard (**Detailed before building, N42 — 2026-10-17, docs/discussion.md Round 20:** `settings set uiScale=` on cosmo's
  steps, the shell drawn at the eased scale; `settings set contrast=normal|high`, one eased amount on cosmo's tokens
  (`palette::setContrast`); every widget lists its controls (`A11yNode`: key, role, name, value, bounds, actions) — the
  App's accessible list, which Tab / Enter / the arrows walk, and which the GTK host gives AT-SPI through ATK.)
- **R-ACCESS-2 Localisation**: every UI string from a table; a language setting (**Detailed before building, N43 —
  2026-10-17, docs/discussion.md Round 21:** the window's own words only — never the grammar, the events, the model,
  the service's lines, the registry's words or the user's data; English is the key (`tr`, `trc` with a context, `trn`
  with a count, `{1}` placeholders), one `lang/<code>.strings` per language compiled into the binary; English,
  Vietnamese, and the generated pseudo-language `en-XA`; `settings set language=auto|en|vi|en-XA`, `auto` the OS's;
  the model's `settings.language` and `settings.languages[]`; a switch dissolves the whole window over 180 ms; proved by
  a test that records every string drawn in `en-XA` and a scan that keeps `vi.strings` equal to the code's keys.)
- **R-ASSIST-1 Analysis tools (signal processing, no AI model)**: harmonic / percussive separation of an audio
  clip into two clips; monophonic audio-to-MIDI (pitch tracking); chord detection of a clip or the song
  (chroma), shown on the ruler (**Detailed before building, N44 — 2026-10-17, docs/discussion.md Round 22:** the
  analysis in the DSP library as offline functions — an exact STFT, median-filter separation with soft masks, YIN
  pitch tracking split at onsets, chroma against the 24 triads smoothed by Viterbi; `clip separate <ac>`,
  `clip to-midi <ac> [--instrument]`, `chords detect [<ac>]`, `chords clear` — each one edit; the chords saved
  (`#achord`), in the model, and on a ruler band of their own. **AMENDED (the model's `chords` was taken, 2026-10-17):**
  the model's field is `songChords[]` — `chords[]` was already the vocabulary of `--chord` (R-ROLL-11), and a model
  field is never renamed.)

## R-LIVE — a performance mode (user request, 2026-12-22: *"now propose me solaris performance mode design and feature that will use for performance 3 option"*) — Live acoustic ACCEPTED and built 2026-12-30 (R-LIVE-4 … 7); Live beat and Live looping 📋 later

- **R-LIVE-1 Three options, one page:** `docs/performance/design-options.html` (served on the local network, silent, its
  controls working). **A Stage** — finished songs in a set list, the section's name and countdown big, Next / Back /
  Repeat on the bar, Aether's pads following the sections until a hand takes one. **B Launch** — R-LAUNCH-1's grid full
  screen, a voice column that records loops, effects on the whole mix held by hand. **C Rig** — patches, four loops
  recorded live, keyboard zones, one big and three small knobs. Claude recommends A first; B and C as later views.
- **R-LIVE-2 What every option needs first** (proposed): several lines live at once (today `strip arm` is one line —
  R-MIDI-2, R-REC-6: AMENDED by R-MIDI-5/6, 2026-12-30); a performance never edits the song; nothing built while playing (no
  engine swap mid-show); the click to one output only; foot switches and pads learned; the show recorded; Panic.
- **R-LIVE-3 Modes, and the first one — Live performance** (proposed 2026-12-30, the user: *"propose me again a clean
  perfomance mode / we will come to first mode "live performance" later will have "live looping" and more / live
  performance mode must be easy to track the instrument param in cleanest form, minimized / should have agent tab /
  can monitor a lot / the goal is to play piano while singing, maybe live a whole edm track so that macro play a
  important role / the problem is on small display when perform, there will be no way to edit the full ui, so we need
  minimal ui that can still function with help of agent"*). One page, `docs/performance/live-performance.html`, working,
  at 1024 × 600, 800 × 480 and 1280 × 720: a mode chip (Live performance; Live looping later; Edit); one row a line
  (level, where its notes come from, two to four PINNED numbers that light for two seconds when anything moves them; a
  tap opens the row to all its pins); the song's sections with a bar count to the next, a section firing its macro
  (Follow song); six macro pads and four macro knobs (R-CTRL-3/4) with their keys and destinations; a side panel with
  two tabs — Agent (the way to edit what the screen has no room for; each answer its lines and an Undo) and Monitor
  (every level, MIDI ports, microphone, loudness, delay, dropouts, the show's recording); Panic. Supersedes R-LIVE-1's
  three options as the thing to choose; R-LIVE-2's base still holds. Nothing built. OPEN, the user's: which screen;
  touch or not; may the agent change a number while sound plays without asking; Follow song or keys only.
  (**AMENDED (the user, 2026-12-30:** *"this is more suitable for live beat performance, but for live acoustic, there
  shouldn't have time running like this just macro and macro knob"***):** the page is TWO modes. **Live acoustic**
  (shown first, proposed to be built first): no clock, tempo, position, song map or Follow song — the lines (Piano,
  Voice, a layer), the macro pads and the macro knobs, these the largest thing on the screen, with the same Agent and
  Monitor tabs and Panic. **Live beat**: what was proposed above, the song running.)
  (**AMENDED (the user, 2026-12-30:** *"i accept live acoustic, implement it"***):** Live acoustic is R-LIVE-4 … 7. The
  open questions were not answered; what is built takes: every size from 800 × 480 up; a finger, a mouse, keys and MIDI
  all work; the agent changes a number at once, each line one step of Undo. The recording of a show is not built — it
  was on the page's Monitor.)
- **R-LIVE-4 Live acoustic, the screen** (2026-12-30): View › Live Acoustic (and `solaris --live <song>`) turns the
  window into the accepted page: no clock, tempo, position or song map. A bar (the mode's chip, CPU, Panic, Agent,
  Monitor); a row for each LIVE LINE — an instrument, an input line, any other line with a pinned number — with its
  colour, name, where its notes or its sound come from, its level, its numbers and Mute; the song's macros as pads and
  its macro knobs as dials along the bottom, the largest thing there. A number that ANYTHING moves lights for two
  seconds. A tap on a line's name opens it to all its numbers. The mode chip lists Live acoustic, Live beat and Live
  looping (later: they cannot be chosen), and Edit, which goes back. Keys 1 … 6 run the pads. Every target 44 px or
  more, every word 11 px or more, at 800 × 480, 1024 × 600 and 1280 × 720. The mode is the window's, never the song's:
  entering and leaving edits nothing. A pad and a knob do what they do in their windows — they set the song's numbers.
- **R-LIVE-5 Pinned numbers** (2026-12-30): `pin add <address>…`, `pin delete <pn|address>`, `pin list` — the numbers a
  live line shows, the SONG's, in the order they were pinned; any number a formula can drive that belongs to a line. A
  line with none pinned shows what its macros and knobs move, then its instrument's and effects' first numbers, then
  its volume (`pins[].automatic`), so a song nobody prepared still says something. Every number's menu: Pin to Live /
  Unpin from Live. A pin goes with its device. Pinning never touches the sound.
- **R-LIVE-6 What is heard with the song stopped is measured** (2026-12-30): in an acoustic show the song never plays,
  and the meters read only its player: every level, the CPU, the delay and the dropouts now come from the lines being
  heard (R-MIDI-6) whenever the song is stopped, and `loudness.live` is their loudness (`loudness.*` stays the song's,
  R-METER-1). `transport.monitoring` says they are sounding. `settings.midiPorts[].messages` counts what each port got.
- **R-LIVE-7 A small screen** (2026-12-30): the window may be as small as 800 × 480. Under 960 × 600 the full window is
  drawn smaller to fit, never cropped; Live acoustic is drawn at its own size.

## Reserved areas — 📋 SPECIFIED, not scheduled

- **R-REC** recording from input ports into the armed strip, sample-aligned (was SR-REC-1..3,
  SR-ROUTE-4). (**Specified 2026-10-16 — R-REC-1/2 in R-PRO.**)
- ~~**R-AUTO** automation curves on any registry parameter and strip gain/pan (was SR-AUTO-1..3).~~
  Specified 2026-10-09 — see R-AUTO above.
- **R-MIDI** CC lanes, per-note expression, SMF import/export (was SR-MIDI-1..3). (**Specified 2026-10-16 —
  R-MIDI-1/2/3 in R-PRO.**)

---

## R-FMT — the `.slp` project — ✅ IMPLEMENTED (DR-FMT-1; R-FMT-3's offline flag: `clips[].offline` and `audit`, DR-MIX-8/9/10)

- **R-FMT-1 A `.slp` is a text document in the suite grammar** (`arstro-project = 1`, `app = solaris`,
  `#type id=… key=value`), normative in [`docs/project-format.md`](docs/project-format.md), and its
  audio nodes are the suite schema's ([`../../docs/audio-format.md`](../../docs/audio-format.md)),
  extended there — additively, so an Interstellar `.isp`'s audio means what it meant (was SR-FMT-1/2).
- **R-FMT-2 Parse → serialize is a byte-exact fixed point;** unknown keys and nodes survive (was
  SR-FMT-4).
- **R-FMT-3 Media is referenced, never embedded:** a path relative to the project, offline-flagged
  if missing (was SR-FMT-3; its content hash is deferred to R-VER-5, where merging needs it).
- **R-FMT-4 A structural error refuses, a numeric corruption repairs** (Interstellar's rule).

## R-SVC / R-API — the service and its document — ✅ IMPLEMENTED (DR-SVC-1…3, DR-API-1) — rung 5 — 5–9 ✅ (control channel + attach, equivalence, web, composition, the song: DR-SVC-5/7/8/9) — 10, 11 ✅ (the Prelude made in the window, 549 of 549 notes; its UX audit, U-1…U-10: DR-SVC-10/11) — 12 ✅ (Perihelion, an original EDM track measured as a master: DR-SVC-12) — 13–17 ✅ (Magnetar, Afterglow, Halation, Starward, Porch Light — trap, progressive house, Trap Nation–style, NCS-style, a story: DR-SVC-13…17)

- **R-SVC-1** `SolarisService`: `dispatch(Command)` / `pump` / `model()` / an `Event` sink. The GUI,
  `solaris-cc`, a script and an agent send the same text lines (was SR-CLI-1).
- **R-SVC-2 One way in, one way out, one codec.** The grammar is a table; `formatEvent()` output is
  the log line.
- **R-SVC-3 An unknown command, flag, address or parameter is REJECTED, naming it** with the nearest
  candidates, and lands in `lastError` (was SR-CLI-2).
- **R-SVC-4 The core carries no codec, no device API and no OS path.** Decoders, writers, devices,
  directory listing and the settings path are injected by the host.
- **R-API-1 The API document is generated, committed and drift-tested** — rung 4 — and includes the
  device registry (every instrument and effect parameter with unit and range).
- **R-MCP-1 An agent's client drives it over the Model Context Protocol** (**Added 2026-10-30**; the
  user: *"apply mcp for solaris, interstellar and cosmo"*). `solaris-cc mcp` serves ONE song session on
  stdio, undo kept like `shell` (R-SVC-8), as `solaris_api` / `solaris_run` / `solaris_state` —
  core/Mcp's text-service tools over the same `dispatchText` a shell line takes. A front end holding no
  behaviour; an undeclared tool argument is refused by name, and a refused line returns the service's
  own reason (`did you mean: kick.tune?`).
- **R-MCP-2 The same tools on the song open in the window** (**Added 2026-11-17**; the founder: *"final
  goal is both cosmo/interstellar/solaris have agent, have mcp and can agent can help user making
  music"*). `solaris-cc mcp --attach <socket>` serves `solaris_api` / `solaris_run` / `solaris_state`
  with **no service of its own**: each line goes down the control socket of a `solaris --control`
  window (R-SVC-5) and ends where the window says it ends (`[ok]` / `[refused]`). So an agent edits the
  song the user is looking at, each line is one step of the user's undo, and a refusal is the window's
  own sentence. It is the hands an in-app agent is given (as cosmo's `cosmo-cc mcp --attach`).

- **R-AGENT The user's own agent, inside Solaris** (**Added 2026-11-17**; the founder: *"final goal is
  both cosmo/interstellar/solaris have agent, have mcp and can agent can help user making
  music/video/edit photo"*). The prefix is R-AGENT because R-ASSIST here already names the analysis
  tools. It is cosmo's agent (cosmo R-ASSIST-1…13), built from Solaris's `AssistProfile`, not a
  second runner (`arstro.rule` §5).
  - **R-AGENT-1 The conversation is the service's.** `assist start | send <text…> | stop | agents`;
    the model's `assist` block (`state` off|starting|ready|busy|failed, `agent`, `messages[]`
    role+text, `choices[]`); events `assist.state` and `assist.message`. A front end only shows it.
    With no runner installed by the host, `assist start` is refused and says which front ends can.
  - **R-AGENT-2 Which agent is a machine setting:** `agent` (default `claude`; `acp:<command>`,
    `cmd:<command>`), `agentArgs`, `agentSkills` (extra skill folders, `:`-separated),
    `agentAllowAll` (on|off). Saved like every setting; a running agent keeps what it started with.
  - **R-AGENT-3 Its hands are the open song:** the agent is given `solaris-cc mcp --attach <the
    window's control socket>` (R-MCP-2), so it edits what the user sees and each line is one undo
    step. A window started without `--control` opens a socket the first time an agent starts. The
    agent's process is told where it is through `SOLARIS_CONTROL`, `SOLARIS_CC`, `SOLARIS_PROJECT`;
    `$SOLARIS_CC` in the window's own environment names the CLI when it is not beside the app.
  - **R-AGENT-4 The Agent panel in the window** (cosmo's `AgentPanel`), docked on the right of the
    song: closed until **View › Show Agent**; it folds by its width (eased) and the lanes and the
    mixer dock give it the room. What it asks for is the grammar's lines (`assist send "<text>"`,
    `assist start`, `assist stop`, `assist agents`, `settings set "agent=…"`); a closed panel asks
    the machine nothing. While its field has the focus the keyboard is the field's (Space is not
    Play). Its words are in the language table.
  - **R-AGENT-5 It is given the music skills** (`arstro.solaris.compose.melody`,
    `arstro.solaris.sound.design`), never a developer skill. Each has an "Inside Solaris" section
    that takes over when `SOLARIS_CONTROL` is set: work on the open song through the tools, one
    proposal the user plays in their own window, no lab server.

- **R-SVC-5 An agent can drive the running window** (user request, 2026-10-09: *"Agent friendly, make it
  like cosmo, core backend and front end can be cli (for Agent), GUI for user and web"*): `solaris
  --control <socket>` opens a line channel on the live window (cosmo's `ControlChannel`: it moves lines,
  never parses them); `solaris-cc attach <socket> [--script f]` sends command lines and prints the
  event lines — the user watches the song being made.
- **R-SVC-6 One script, two faces, one answer** (arstro.rule §1's equivalence test): a committed script
  run headless (`solaris-cc --script`) and through a live window (`attach`) ends in the same `state
  print --json --stable` and the same event stream.
- **R-SVC-7 A web face**: Solaris is an Arstro Remote app over NTWB (`solaris-cc ntwb serve | install |
  uninstall | api`, the `core/Ntwb` library, cosmo's worked example, `arstro.ntwb.implement`); its web UI
  (`apps/solaris/web`) shows the song — transport, lanes and clips, strips and their levels — and sends
  the same command lines. The service is the model; the web draws it.
  **The web face is THE SAME APP as the window** *(amended 2026-10-26: "have to make it like cosmo, port
  full UI of solaris and interstellar to web")*: every screen, panel, menu, sheet, window and control
  of `app/` — Home, the project screen's song bar, browser, timeline (lanes, clips, automation,
  chords, markers, takes, tempo, video), mixer dock, session view, the floating device / piano-roll /
  automation / loudness / video windows, the settings, export, relink and conflicts sheets, the song
  history — is ported widget by widget, as cosmo's web face ports its App (cosmo R-NTWB-5): the same
  logical-px geometry under a per-page UI scale, the generated tokens, the window's faces and words,
  every visible change eased (R-G-1), every control sending the command line the native widget sends;
  the board's files are browsed through the adapter where the window opens a native picker. A page
  smaller than the window's minimum is scaled down to fit (a phone sees the whole app).
  **The sound can be heard in the browser** *(added 2026-10-27: "setting of solaris need to add output audio
  to web, so that user can hear directly from web")*: Settings › Audio › Driver offers **This browser**
  (`settings set driver=web`) — the engine then plays into the pages of the session that listen instead of
  the machine's speakers, kept in time by the machine's clock with the page's buffer counted in the
  latency, so the playhead shows what is heard; a stop or a seek is heard at once (nothing scheduled plays
  out). Choosing it starts the page that chose it; every other page offers "Listen in this browser" (a
  browser starts sound only in a click). Nobody listening, the transport still runs and nothing is heard.
  The window and the CLI have no browser: with that driver they play through PulseAudio and say so once.
- **R-SVC-8 Composition is agent-sized**: whatever an agent needs to write a whole song in few,
  readable lines — bulk note entry with note names, the ids a command made printed back, a song
  overview — specified from an audit of an agent composing with the CLI (2026-10-09), with a guide,
  `docs/AGENTS.md`, that ends in a worked song. (**Detailed from the audit, 2026-10-09** — an agent's
  16-bar song took 110 commands, 64 of them single notes, every id guessed:)
  - **a session that lasts**: `solaris-cc shell [--song <f>]` reads lines from stdin into ONE service
    (undo kept); a one-shot call that would drop unsaved edits says so and exits 4 unless `--discard`;
  - **scripts that say where**: a refusal names its `line N`; `#` comments may end a line; a comment or
    blank line prints nothing (it reprinted the last output — ids came out twice); `--keep-going`;
  - **everything made is said**: a creating command prints its id first, then `made: strip=… device=…
    pattern=… lane=…` for whatever else it made, and each made node is announced (`project.changed`);
  - **notes in bulk, by name**: `notes add <pt> "<pitch>@<beat>[:<length>[:<vel>]] …"`; a pitch anywhere is
    a number, a name (`C4`, `F#3`, `Bb2`; C4 = 60) or a kit's pad (`kick`); `note add --chord <Cm7>`;
    `pattern steps <pt> --pitch <p> "x...x...x...x..."`; `pattern duplicate | clear | delete | transpose`;
  - **arrangement**: `clip duplicate <ac> --count N`; a `clip add` with no `--lane` goes on the lane its
    strip's clips are already on (a new lane only for a strip with none) — AMENDS ClipAdd's "a new lane";
  - **reading back**: `ls` (a tree of ids and names), `show <id>` (a node's non-default fields),
    `pattern print <pt>`, `state print --json --compact` (no registry, no defaults);
  - **honest values**: a device parameter out of its range is REFUSED as a strip's gain is (R-DSP-3), not
    clamped in silence; the audit names notes past their pattern's end, empty and unused patterns.
- **R-SVC-9 The goal, measured** (user request: *"the goal is you can make me a song that you know"*): an **RETIRED (R-INST-16): the demo songs (R-SVC-9…17) and their tests were made of the removed instruments — deleted.**
  agent makes a whole song with `solaris-cc` alone; the script is committed, the render measured (not
  silent, under 0 dBFS, the kick on the beats, the tempo right). The tune is public domain, so the
  result can be shared.
- **R-SVC-10 The second song, made in the window, measured against its score** (user request, 2026-10-15:
  *"make a song yourself … that you can replicate 99% … the goal is a production ready solaris app"*):
  J. S. Bach's Prelude in C major, BWV 846 (1722, public domain), on the piano (R-INST-5), made through the
  window's gestures — the roll, the mixer, the transport — not the CLI. Measured: the pattern diffed against
  the score note by note (pitch, start, length) — 99 % or better, the goal every note; the render: each
  bar's pitch classes match that bar's chord, not silent, under 0 dBFS, the tempo right. Committed with
  its score table and its measurement, as the canon is.
- **R-SVC-11 The UX found by making it** (same request: *"during making that song, analyze the UX, if any
  point that don't make sense to user fix it"*): every place the song's making stumbles — a gesture missing,
  a result a user would not expect, a step that takes ten when it should take one — is written down as it
  happens in `docs/ux-audit.md` (U-n: what was being done, what got in the way, what a user expects, how
  bad) and fixed in its own task with its own requirement, or deferred with the reason.
- **R-SVC-12 An EDM track, original, measured as a production** (user request, 2026-10-15: *"please make an edm
  song, edm require more advance sound, so it can be a test for you"*). An original track — its progression,
  melody and arrangement written for it, no one else's song — made with `solaris-cc` alone (as R-SVC-9), its
  script committed, its sounds the DSP library's: an intro, a build with a riser and a snare roll, a drop with a
  wide supersaw, a sub and a sidechained mid bass under a four-on-the-floor kick and a crash, a breakdown, a
  second build and drop, an outro. Measured as a master is judged, not only "not silent": integrated loudness
  and the drops' short-term loudness, true peak under −1 dBTP, the drops louder than the breakdown, the low end
  near-mono and the highs wide, the sidechain's pump in dB, the kick on every beat of the drops, the notes in
  the key, every section's energy where the form puts it. A sound the library lacks for it is made there first.
- **R-SVC-13 A trap / EDM track with a drop that hits, original, measured** ✅ (DR-SVC-13) (user request, 2026-10-21: *"make me a
  track that is trap/edm with really dope drop"*). As R-SVC-12 — original, made with `solaris-cc` alone, its script
  committed, every sound the DSP library's — in trap's language: a half-time groove (the snare on the third beat of
  every bar of the drops, never on the backbeat), an 808 carrying the bass that GLIDES between held notes and lands on
  the chords' roots, hi-hats with rolls (thirty-seconds and triplets), brass-like stabs on the hook, and builds that end
  in a beat of near-silence before the drop lands. Measured: loudness and true peak as a master; the drops over the
  breakdown; each build rising and brightening; the gap before each drop at least 12 dB under the drop's first bar;
  the snare's half-time grid; the 808's roots and its glides (the pitch moving through the notes between, not
  jumping); the hats' rolls; the low end mono, the highs wide; the pump; the key; the range from the sub to the air.
- **R-SVC-14 A progressive house track with an emotional melody, original, measured** ✅ (DR-SVC-14) (user request, 2026-10-21:
  *"make me a progressive house song that have really emotional melody"*). As R-SVC-12 — original, made with
  `solaris-cc` alone, its script committed, every sound the DSP library's — in progressive house's language: a
  four-on-the-floor kick, a rolling sixteenth bass and a sub under the pump, a sixteenth pluck arpeggio through a delay
  opening over the intro, long builds; and a MELODY written to be sung — eight bars over IV–I–V–vi, mostly steps, its
  climax in the second half of its phrase, each phrase landing on a chord tone — heard first on a bare piano in the
  breakdown, then on a wide lead in the drop, and lifted a whole tone in the last drop. Measured: loudness and true
  peak; the drops over the breakdown; the builds; the kick on every drop beat; the pump; the field; the range; and the
  melody itself — the lead's pitch in each drop following the written notes (in tune within 50 cents for most of them),
  the piano playing it in the breakdown, the last drop's key a whole tone above the first's.
- **R-SVC-15 A melodic trap / future bass track in the Trap Nation style, original, measured** ✅ (DR-SVC-15) (user request,
  2026-10-21: *"make me a song in trap nation style and a song in NCS style, feel free to develope more vst3,
  instrument, effect to complete the goal"*). The STYLE, nobody's song: as R-SVC-12 — original, made with `solaris-cc`
  alone, its script committed, every sound the DSP library's — half time at 140 bpm in a minor key; future bass chords
  held under the drops and CHOPPED on the song's grid by the shaper (R-FX-18), the chop speeding up through each build
  (a quarter, an eighth, a sixteenth, a thirty-second) and wobbling in triplet eighths in the drops; a lead that reads
  as a pitched vocal chop — a bright legato synth through the vowel filter (R-FX-19), each note given its syllable
  ("ah", "oh", "ee", "oo") by a held automation; an 808 that glides; a half-time snare and clap; rolling hats; a piano
  intro and breakdown; a reverb-heavy field. Measured: loudness and true peak; the drops over the breakdown; the
  builds rising and landing; the gap before each drop; half time; the 808's roots and glides; the hats' rolls; and
  what makes the style — the chords' chop at each section's rate, quietest ON the beat grid (phase-locked to the song,
  not to the render's start); the chop lead singing its written notes and SAYING its written vowels (an "ah" note's
  first formant band over an "ee" note's); the field; the key; the range.
- **R-SVC-16 An electro / future house track in the NCS style, original, measured** ✅ (DR-SVC-16) (the same request: *"… and a song
  in NCS style"*). The STYLE, nobody's song: as R-SVC-12 — original, made with `solaris-cc` alone, its script
  committed, every sound the DSP library's — at 128 bpm in a major key, bright and loud: a kick on every beat of the
  drops, a clap on two and four, open hats on the off-beats; a bouncy future house bass — an FM bass (REQ-fm) on the
  off-beats between the kicks, jumping octaves; chords and a pad PUMPING on the shaper's pump shape a beat long, on the
  song's grid (R-FX-18) — the sidechain the style is known for, with no compressor; a HOOK — a two-bar motif in one
  rhythm every bar, repeated through the drops on a bright lead and teased on a pluck in the intro and the breakdown;
  builds with a snare roll and a riser, and a beat of near-silence before each drop. Measured: loudness and true peak;
  the drops over the breakdown; the builds; the gap; the kick on every drop beat and the clap on two and four; the
  bass on the off-beats — its loudness folded on the beat, quiet where the kick is; the pump on the grid; the hook as
  written (its rhythm in every bar, its motif returning) and as heard (the lead's pitch on its notes); the field; the
  key; the brightness — the air present, as a bright master's is; the range.
- **R-SVC-17 A future bass track that tells a story, in the style of San Holo and Illenium, original, measured** ✅ (DR-SVC-17) (user
  request, 2026-10-21: *"make me another future bass banger, that sound good, apply style from san holo, illenium and use
  advance music theory for better melody, translate a real emotional, story into a music"*). The STYLE, nobody's song:
  as R-SVC-12 — original, made with `solaris-cc` alone, its script committed, every sound the DSP library's — half time
  at 150 bpm; San Holo's clean guitar (R-INST-12) and wonky, pitch-bent chords; Illenium's wide supersaw drops, piano,
  vocal chops (R-FX-19) and a talking growl; and a STORY written for it, each section a scene, each scene told by a
  device of harmony and melody chosen for it: a LEITMOTIF (her theme) stated, then sequenced, fragmented, AUGMENTED,
  INVERTED and transposed; chords BORROWED from the parallel minor (iv, ♭VI) for the loss; appoggiaturas and a ♭6 → 5
  sigh; a DECEPTIVE cadence where the tonic should be; a modulation up a MAJOR THIRD for the turn; a minor PLAGAL
  ending. Measured: loudness and true peak; the arc (the drops over the breakdown and the verse, the builds rising and
  landing, the gap, the second drop brighter than the first); half time; the theme as written (each transformation
  checked from the score) and as HEARD in each of its forms (its pitch read from the guitar, the lead and the piano);
  the harmony as heard — the borrowed tones sounding in their bars, the deceptive cadence's root, the plagal minor iv
  and the final major third, the second drop a major third above the first; the wonk (the chords' pitch sagging and
  returning); the growl talking (**detailed while building it, G2:** a syllable a sixteenth, open and shut in turn — its
  mouth cycling every eighth); the field; the range.

## R-UI — the screens — 🚧 IN PROGRESS (1, 2, 3, 5, 6, 7 ✅ DR-UI-1/3/5/6/7/8/9 — 3 without the version chip, X1; 4 partly: the Artboard move is T1) — 10 ✅ (the grid, DR-UI-10), 11 ✅ (ids shown and copied, DR-UI-11) — 12 ✅ (the analog face, DR-UI-12) — 13 ✅ (the tempo set in the song bar, DR-UI-13) — 14 ✅ (the resize cursor, DR-UI-14) — 19 ✅ (the Hardware face, DR-UI-19) — 20 ✅ (pages, selectors, lamp keys, DR-UI-20) — 21 ✅ (the Neon face, DR-UI-21) — 22 ✅ (a designed layout, modulation by hand, DR-UI-22) — 23 ✅ (the demo's face, a drawn LFO, tabs dragged, DR-UI-23) — 24 ✅ (Drum Factory's face, DR-UI-24)

- **R-UI-1 Two screens, as Interstellar:** Home (R-HOME) and the Project view.
- **R-UI-2 The accent is orange, `#DD5A0C`, the only forked token.**
  (**AMENDED (founder, 2026-11-17):** *"solaris need to have color orange and yellow … it will be
  more suitable"*, and, shown that this entry forbade it: *"change the requirement too"*. Solaris is
  the sun; its logo, Synth sun, is orange to yellow. `#DD5A0C` is that orange at cosmo blue's
  LUMINANCE (0.227), so white text on it reads at 3.8:1 — the same measurement the 2026-10-08
  amendment below made for teal. **What this gives up, knowingly:** the reason the entry chose teal
  still stands — orange sits between record-red and solo-amber on a mixer. Nothing else moved: solo
  is still amber, record still red, the meter still green → amber → red. (**AMENDED (UI audit from
  rendered frames, 2026-11-17):** this sentence named amber solo as the risk — *"if the three warm
  colours confuse on the mixer, the fix is to move `solo()`"*. Measured on the frames, solo is not
  the pair that collides: amber `#E3B341` is far lighter than the accent and reads apart. The pair
  is the ACCENT against RECORD / DESTRUCTIVE red `#E5534B` — the same luminance (0.227 against
  0.23) and 19° of hue apart, so wherever a filled orange sat beside a filled red, or orange and
  red each meant a state, the two read as one. The accent stays; what stood beside it moved, so
  that orange means "the primary action / the selection", red means "recording, destructive, an
  error", and nothing else wears either: (a) in a confirm dialog only the PRIMARY button is filled
  — the destructive one is OUTLINED, red words and a red border on no fill (an opt-in style of
  cosmo's `ConfirmDialog`; cosmo's own dialogs are unchanged); (b) the song bar's unsaved dot is
  `foreground`, not the accent — it sat a few pixels from the record dot; (c) the playhead is
  `foreground` in the lanes and in the piano roll — it is a POSITION, not a state, and a red line
  across the lanes read as "recording" (this REVERSES the first reading, "the playhead is
  `destructive`, Interstellar's reading too" — Interstellar has no record state to confuse it
  with); the cue mark follows it; the punch region, the armed ring and Record stay red; (d) the
  piano roll's pattern-end line and its handle are a neutral GRIP, not the accent — a line of the
  accent across the grid beside a red playhead was the same collision; (e) a toast no longer says
  "refused" in red and "done" in orange — R-UI-15.) The text below is the accent's HISTORY and is
  no longer in force.) It was teal, `#159387` — teal because orange, the
  "solar" reading, sits beside record-red and solo-amber, which a DAW cannot afford to confuse.
  (**AMENDED 2026-10-08, measuring it:** this said `#5AEDDE`, Interstellar's recipe — cosmo's blue
  rotated to H 174° at the same S 80 %, L 64 %. The recipe holds HSL LIGHTNESS, which is not
  luminance: at H 174° that lightness is a relative luminance of 0.71 against cosmo blue's 0.23, and
  white text (cosmo's `primaryForeground`, not forked) on it reads at 1.4:1. The hue stays; the
  lightness drops to cosmo blue's LUMINANCE — `#159387`, 0.228, white text at 3.8:1 against cosmo's
  3.7:1 — so every chip, button and fill that puts white on the accent stays as legible as cosmo's.)
- **R-UI-3 The Project view:** Cosmo's menu strip and wordmark with the version chip; the browser on
  the left (R-BROWSE); lanes in the centre (R-LANE); **the mixer docked under the timeline** with a
  tab per mixer and a Matrix tab (R-MIX); the transport (R-TIME-4) with the master meter and device
  status. Docked, not a separate screen, because linked selection (R-MIX-8) needs both in view.
  (**AMENDED (user request, 2026-10-09):** *"open setting need to be at top left next to home and have
  full option like cosmo and interstellar"* — the song bar's left reads: wordmark · Home · Settings ·
  cosmo's `MenuStrip` with **File** (New, Open, Save, Save As, Render, Render Stems, Home), **Edit**
  (Undo, Redo, Duplicate, Delete), **Song** (Add Mixer, Add Line, Add Lane, Quantize), **View** (the
  mixer dock, the browser, the metronome). Settings is no longer at the right. Every item is a command
  line or a host picker.) (**As built (audit, 2026-10-09):** Song reads Add Mixer, Add Bus, Add Audio
  Line, Add Lane, Quantize Clip — the selected note clip's pattern at the lanes' snap step, one
  `pattern quantize <pt> --grid <step>` line, DR-UI-9.) (**AMENDED (user request, 2026-10-16):** *"remove
  'Home', when click the logo solaris back to home just like cosmo and interstellar"* — the Home button is gone;
  the `solaris.` wordmark IS Home, as cosmo's and Interstellar's are: washed on hover, a click goes Home (with the
  unsaved-changes question, as the button asked). The left reads: wordmark · Settings · the menus. File › Home
  stays.)
  (**AMENDED (R-FAM-1, the family standard, 2026-11-17):** the Settings button beside the wordmark is
  gone — Settings… is in the File menu (and on Home), as in cosmo and Interstellar; the left reads
  wordmark · File · Edit · Song · View. The 2026-10-09 request ("settings at top left next to home")
  is still met: File is the first thing after the wordmark. The menus' rows, separators, shortcuts
  and disabled states are R-FAM-1's; the tabs of the browser and the dock are R-FAM-5's.)
  (**AMENDED (UI audit from rendered frames, 2026-11-17): the dock takes its share of the window, not a
  fixed 429 px.** At 1024 × 640 a 429 px dock left three lanes — the mixer had two thirds of the song
  view and the arrangement the rest. Until the user drags its top edge the dock is
  `min(429, 45 % of the window's height)` — 288 px at 640 (six lanes), 405 at 900 — and follows the
  window when it is resized, EASED (§1); the lanes' floor still wins (R4). Once dragged it is the
  user's height, as before, for as long as the window lives. *Keeping that height for the next
  session needs a machine setting (`settings set dockHeight=`), which is the service's — OPEN in
  `docs/PROGRESS.md`.*)
- **R-UI-4 Cosmo's widgets are reused as libraries** (`SliderRow`, `SegmentedControl`, `PillButton`,
  `IconButton`, `ConfirmDialog`, `MenuStrip`, `HoverFade`); Interstellar's timeline idioms are
  followed, and its header-only helpers (`TextFit`, `EasedScroll`, `Glyphs`) are INCLUDED from
  `apps/interstellar/app/widgets/`, not copied. A copied widget is a divergence with a delay fuse.
  (**Amended 2026-10-08:** `SettingsDialog` left the list — R-SET-1; the Interstellar helpers joined
  it — their home should be Artboard, a task filed in `docs/PROGRESS.md`. **U2:** `AnimatedRows`
  joined them — the browser's list and the lanes travel through it. **U3:** cosmo's `ContextMenu`
  (routes, effects, rename) and Interstellar's `FadePage` joined; `SliderRow` gained an OPT-IN
  readout formatter and value width — engineering units are not cosmo's −100…100 — following the
  precedent of Interstellar's key gutter: unset, cosmo's rows draw exactly as before.)
- **R-UI-5 Device panels are generated from the registry** (R-DSP-2): a knob or slider per
  parameter, grouped by its name's prefix (`osc1.*`, `filter.*`). A new DSP parameter appears in
  the UI with no UI code.
  (**AMENDED (R-WIN-1, 2026-10-09):** the generated controls now open in a device WINDOW — the rule is
  unchanged, the frame moved.)
- **R-UI-6 Every state is drawn and shot,** empty and loading included, at two window sizes,
  mid-transition as well as at rest. The shots drive the REAL service through the same hooks the
  window uses (no fake): the service is headless and cheap, so the shot is also an integration test.
- **R-UI-7 A strip has one colour everywhere** — its own, else one derived from its id, so it never
  changes when other strips come and go; a clip wears its strip's colour on whatever lane it sits
  (the timeline, and the mixer with U3). The service resolves it (R-G-3: a second front end must
  not re-derive it). (**Added 2026-10-08, building U2:** the lanes first took a strip's place in
  processing order, and deleting one strip recoloured every later strip's clips in one frame.)

- **R-UI-10 The grid follows the zoom** (user request, 2026-10-09: *"when zoom, divide into smaller note"*):
  zoomed out the lanes show bars; zooming in, beats appear, then halves, quarters and on to the
  thirty-second of a beat — each level fading in as it gets room (eased: nothing snaps, §1). The finest
  level that has room is THE snap step everywhere on the lanes — a ruler click (R-TIME-5), a clip drag,
  a loop drag (R-EDM-7), an automation point (R-AUTO-6), a browser drop; at the deepest zoom nothing
  snaps. The step is the view's, published for tests and drawn on the ruler.
- **R-UI-11 IDs you can see and copy** (user request, 2026-10-09: *"highlight id, right click to an object
  property to copy it property, for 3rd vst3, right click on item in parameter list to do it"*): View ›
  Show IDs draws every object's id beside its name — strips, lanes, clips, patterns, devices, sends,
  automations — and every parameter row's full address. A right-click on any property (a device
  parameter row, a fader, a pan, a send, an automation, a clip) offers Copy Address
  (`dv_1.filter.cutoff`), Copy Value (`1200 Hz`) and Copy as Formula (`=dv_1.filter.cutoff`), through
  the host's clipboard (the core has none, R-SVC-4). A third-party VST3's parameter list (R-VST-6) gets
  the same menu when hosting lands.
- **R-UI-12 An instrument's face is an analog synth panel** (user request, 2026-10-15: *"make a full GUI
  following analog synth design, with arstro theme that mean the basic synth should have section, knob,
  good design following an analog synth"*). An instrument's window (R-WIN-1) and its plugin's editor
  (R-VST-7) show its parameters as a hardware panel in the Arstro look — still GENERATED from the registry
  (R-UI-5, law 2: a parameter the DSP library adds tomorrow appears as a knob with no UI code):
  - **sections** — a module per parameter group, titled by the registry's group label (DSP REQ-device-10),
    in the registry's order with the ungrouped last; the modules flow left to right and wrap with the
    width (design rule R4), a row's modules sharing its height and its spare width;
  - **knobs** for numbers — a 270° dial whose arc, in the accent, grows from the minimum, or from zero for a
    range that spans it; detents for a whole-number range of a few steps; its label under it and its value,
    in its unit, under that;
  - **switches** for choices — a row of keys, each drawn as the choice's shape (a wave, a filter) or named,
    the chosen one lit, the light sliding to a new choice;
  - **displays** drawn from the live values — an oscillator's wave (its unison voices spread by the detune),
    a filter's response (the DSP library's own documented prototype, measured to agree with the filter),
    an envelope's shape (linear stages, as the library's ADSR);
  - **gestures** — drag up or down (Shift: fine), double-click → the default, right-click → the parameter's
    menu (R-WIN-3, in Solaris); each step of a drag one `set`, as a slider's was;
  - **nothing snaps** — a value changed anywhere turns its knob there and redraws its display through it;
    the last change is lit (R-WIN-2); a bound parameter names its binding under the knob and follows its
    live value (R-MIX-16); Show IDs puts each address over its label (R-UI-11).
  An effect's window keeps the parameter list.

- **R-UI-13 The song's tempo is set where it is shown** (U-1, R-SVC-11): the song bar's "<bpm> bpm" is a control
  — dragged up or down, a bpm a step (Shift: a tenth), one `set project.bpm=<n>` per step that moved it (as a
  fader sends each step); a double-click types one in. Drawn eased when it changes from elsewhere (§1).
- **R-UI-14 The pointer says a drag resizes** (user request, 2026-10-16: *"when on the edge to expand/shrink item,
  cursor change to resize icon so that it more clear to do"*). Over a grip that changes a SIZE the pointer is a
  resize cursor — ↔ over a clip's end (R-CLIP-7), a note's end and the pattern's end handle in a piano roll, the
  loop brace's two ends on the ruler; ↕ over the mixer dock's top edge and a note's velocity bar; ⤡ over a
  window's corner (R-WIN-5) — exactly where a press would take that grip (the same zone, never a second guess), and
  it stays that while the resize is in hand, wherever the pointer goes; anywhere else, and over any modal (the
  settings, a menu, the history tree, a dialog), the arrow. A window covers what is beneath it. The App decides the
  shape; the host only shows it (law 12) — the OS's own cursors, which do not ease (an OS cursor is not drawn by us).

- **R-UI-15 What the window says, it says in one of three voices** (UI audit from rendered frames,
  2026-11-17; R-UI-2 amended). A toast is INFO (something was done: "Copied …", "Collected …", the
  song followed its file), a WARNING (the song is open and something is owed: "3 files are missing —
  File › Relink…") or an ERROR (a line was refused — the service's own sentence). The three are told
  apart by SHAPE as well as colour, so the accent/red closeness cannot blur them and neither can a
  colour-blind eye: every toast has the popover's ground and a NEUTRAL border; a warning adds a 3 px
  bar at its left in the meter's amber and a triangle; an error a 3 px bar in `destructive` and a
  crossed circle; an info adds nothing. The accent is not a toast colour. A toast sits UNDER THE SONG
  BAR, centred — never over the mixer's M / S / R row, where it covered the controls a refusal is
  usually about — fades in while sliding down into place, holds, and fades out; one that replaces
  another cross-fades with it (§1). The kind is published for a test (`toastKind`), as the text is.
  (**AMENDED (R-FAM-4, 2026-11-17):** this toast is now the family's `Toast` widget — lifted from
  here, so nothing above changes; the App places it and forwards what it publishes.)

- **R-UI-16 An empty song says how to make a sound, and offers it** (UI audit from rendered frames,
  2026-11-17; design rule §7 — the empty state is the one that makes an app feel broken). A new song
  showed two sentences about dragging from the browser, a browser open on "No sample folders yet",
  and a mixer whose one offer read "+ Line" — on a machine with no sample folders there was no
  visible way to the first sound. So: (a) the lanes' empty state has a BUTTON under its sentence,
  "Add an instrument", whose menu lists the registry's instruments (R-DSP-2 — a new one appears with
  no UI code); one picked is ONE line, `clip add --instrument <type> --at 0 --length 4`, the line the
  browser's drop sends: a strip, its track and a first clip to write in; the button fades with the
  empty state (§1); (b) Song › **Add Instrument…** opens the same menu from the song bar, whatever
  the song holds; (c) the browser opens on **Instruments**, not Samples, when the machine has no
  sample folder — decided once, when the window is made: a tab the user chose is never taken back;
  (d) the mixer's slot after the last card reads **"+ Strip"** — "line" was the code's word (R-MIX-13)
  for what every other label, and the lanes' own sentence, call a strip. Its menu is unchanged.

- **R-UI-17 The lanes show where they are in the song, fit it on request, and the wheel means one
  thing** (UI audit from rendered frames, 2026-11-17; design rule R6 — a clip with no indicator
  silently deletes content). (a) When the song is wider than the lanes' view a thin pill thumb is
  drawn along the lanes' FOOT — the same thumb the vertical bar uses, its place and width the view's
  share of the song — and only then (a permanent track claims there is more when there is not); it
  fades in and out (§1) and follows the eased scroll. (b) View › **Zoom to Fit** puts the whole song
  in view: the largest step of the zoom's lattice (R-UI-10) at which the song's length and four bars
  of air fit the lanes' width, the scroll back at the start — both EASED, as a Ctrl+wheel's are; the
  view's own, as zoom is (nothing is sent). The fit may go further OUT than the wheel does (to 0.5
  px a beat, ten steps past the wheel's 4.7): a three-minute song is wider than the wheel's floor at
  1024 px; from there the wheel only zooms in, a step a notch. (c) **One wheel rule in the lanes and in the dock:** the
  wheel scrolls VERTICALLY where there is something to scroll vertically, else sideways; Shift+wheel
  scrolls sideways (a tilted wheel or a touchpad's sideways scroll arrives as Shift, D-5); Ctrl+wheel
  zooms the lanes. The dock had it the other way round — a plain wheel went sideways whenever the
  page was wider than the window — so the same gesture meant two things a few pixels apart.

- **R-UI-33 Zoom has no floor and stays at the pointer** (DR-UI-33) (user request, 2026-12-07: *"zoom out is currently
  maximum at 60 bar, i want zoom unlimit; zoom animation is not natural should be zoom at the mouse cursor, right now it
  wiggle"*). **AMENDS R-UI-17(b)'s "from there the wheel only zooms in" and R-UI-10's 8 steps out:** Ctrl+wheel goes out
  as far as Zoom to Fit and beyond — 40 steps of ×1.25 (0.004 px a beat: any song is a sliver); the ruler's ticks and bar
  numbers thin themselves (every 4, 8 … bars only when they have room). The zoom eases as before, and EVERY FRAME of it the
  scroll is derived from the eased zoom so the beat under the pointer stays under it (the scroll no longer eases on its
  own curve — the two curves disagreeing was the wiggle).
- **R-UI-34 An audio clip shows its waveform** (DR-UI-34) (user request, 2026-12-07: *"waveform of audio should show it's
  waveform"*): the clip draws its file's peaks over the span it plays (in → out, reversed when it plays backwards, looped
  when it loops), scaled by its gain, under its gain line and fades. The peaks are the service's (`filePeaks`: the decoded
  file the engine already holds, 200 a second, kept per file) through a host hook; a clip whose peaks are not there yet
  draws without them and they fade in as they arrive (a few files a frame, so a song's opening never stalls).
- **R-UI-35 Pulsar's oscillators are wavetables** ✅ (DR-UI-35) (user request, 2026-12-08: *"remove wavetable, each osc
  is now a wavetable — osc selected will now like serum, there will be basic shape and advanced shape with wavetable so
  that pos will contribute as a param"*; of three layouts in `instrument/pulsar/docs/wavetable-options.html` the user
  picked **B**, one picker: *"option B is good"*). The Wavetable module leaves the Main page and the two oscillators
  take its width (386.25 each, six knobs a row: Pos and Env Pos among them). An oscillator's wave is a SELECTOR — a
  step either side, its name clicked a list of every choice, the shapes, a rule, the tables. With a table chosen the
  screen draws its frames one behind another, the frame at the LIVE position lit (it moves as the knob eases), its
  frame count, and for a table made from a sound that sound's name and note. A sound dragged from the browser onto an
  oscillator lights the window and is ONE `device table <dv> <osc> --src` line for that oscillator.
- **R-UI-36 Pulsar's lab face** ✅ (DR-UI-36) (user request, 2026-12-08, and their acceptance of
  `instrument/pulsar/docs/lab-design.html`: *"redesign make it clean minimalism lab like plugin so that user can
  immediately understand this is pure digital — make sure to have major, minor section"*, *"i accept, implement it"*).
  **AMENDS R-UI-21, R-UI-23, R-UI-25, R-UI-26 for Solaris's window:** there Pulsar is no longer the neon machine with
  the standalone's deck but ONE flat page under the header every device has — 01 Sources, 02 Filter, 03 Amp, 04
  Modulation over 05 Effects and 06 Control. Every continuous parameter is modulated where it is: its right-click
  ("Modulate by …", then the shared items of R-WIN-3), or a source dragged onto it — an ENV or LFO tab, a macro's
  number, vel, pitch; a source has one colour per kind and draws an outer arc on each dial it moves. 06 Control shows
  the control last touched: its sources and amounts (a bar each), the same as an equation (clicked, typed in the
  shared field), its range. The filter's type is a row, its cutoff a slider that is the plot's frequency axis. Macros
  are a list grown one at a time to twenty. An LFO is a curve drawn on its screen, its sync a slider. The effects are
  a rack: added, removed, switched, dragged into order, each row with its picture, the chosen one beside the list. A
  level is last and orange; parameter names are short and lower case (and the table's). `?` fades a tutorial over the
  page, `voice` a sheet of what the page leaves out. The last change is lit (R-WIN-2); a bound parameter says its
  binding, is drawn where it plays and takes no drag (R-MIX-16). The plugin's editor and the standalone keep the
  machine face until asked.
- **R-UI-36a The lab's presets, and a window it always fits** ✅ (DR-UI-36) (user request, 2026-12-08: *"presets
  should show pop up that have folder to choose preset that is in folder like before — have button to move to next
  preset in the folder (make sure this order is correct) — need button to save and save as, can not overide default
  preset — right now the UI is too big it exceed the windows, make sure no content is hidden because windows size"*).
  The top bar carries previous · the preset's name · next · save · save as. The name opens a browser over the page
  (it fades): FOLDERS on the left — the default's first, then by name, each with its count — and the presets of the
  one chosen on the right, by name; a row is ONE `preset load`. A step loads the next or the previous of the PLAYING
  preset's folder in that listed order and stops at the folder's ends. Save writes over the user's own preset; the
  default (Init) and a shipped preset are NEVER written over — Save asks for a name there, and Save As refuses the
  default's and a shipped preset's names, saying why in the bar. The window is the design's size where the app has
  room and smaller where it has not: the face is SCALED down into it (never up), the window kept whole inside the
  app — no control is ever outside it.
- **R-UI-36b The lab under its sheets, its lists eased, a held control light** ✅ (DR-UI-36) (user request,
  2026-12-08: *"when show preset folder, don't remove the control, right now when i open preset, all knob disappear —
  should be able to ta the name for macro — when scroll do animation — it feel lag when slide, apply animation follow
  arstro rule, seperate core for processing and for UI"*). The page is drawn whole under the preset browser and the
  voice sheet (only its INPUT is the sheet's while one is open). A macro's name tapped is typed in the shared field —
  ONE `device label` line (R-INST-19) — and shown in its row and in a control's "Modulate by" menu. A wheel over the
  macros, the rack or the browser's presets EASES the rows (design rule §1), clipped to the list. A control held is
  the pointer's on every event, but the SONG is told a frame at most (33 ms): the newest value only, and where the
  hand lets go — the face's own time is never the service's (design rule R2); a control's routes are read once a
  bind, not once a frame.
- **R-UI-36c The sources lead the page** ✅ (DR-UI-36) (user request, 2026-12-08: *"let the source section wider …
  for filter and amp the visual is shorten, for modulation too, so that source take the most space, lead the focus to
  the sources"*). **AMENDS R-UI-36's proportions:** 01 Sources is 640 of the page's 1180 (it was 520) — an
  oscillator's screen 250 wide (was 150), its dials wider apart; 02 Filter and 03 Amp share 260 (was 320), the plot
  and the envelope shorter; 04 Modulation is 280 (was 340), its envelope's screen shorter, the LFO's narrower. The
  macro list shows five rows: the four a song starts with and "+ Add macro" without a scroll.
- **R-UI-36d The noise in the sub, the amp over a wide filter, the effects' wall the oscillators'** ✅ (DR-UI-36) (user
  request, 2026-12-08: *"try put noise in the sub, swap filter and amp, expand the filter so the left of filter touch
  the wall of sources — 5 shorter, so the right wall of sources match the right wall of effect"*). **AMENDS R-UI-36c's
  middle:** the sub's block holds its level AND the noise's, side by side, and ends half way down; 03 Amp is beside it,
  at the top; 02 Filter is under both, from the oscillators' wall (548) to the modulation's (900) — its plot 328 wide,
  its type a row of keys beside its name, the cutoff's reading and Res / Drive under the slider. 05 Effects ends at
  548 (its module 298 wide), so that one wall runs from the page's top to its bottom. The numbers stay the signal's
  (filter 02, amp 03) though the amp is drawn above.
- **R-UI-36e One wall, one floor** ✅ (DR-UI-36) (user request, 2026-12-09: *"the layout is still not good — propose me
  5 option for layout following rule: if line is near align make it align else make it seperate; the major part that
  capture eye first is the sources; no unwanted space"*, then of the five drawn in
  `instrument/pulsar/docs/lab-layouts.html`: *"option 1 nice, choose that"*). **REPLACES the page geometry of R-UI-36c
  and R-UI-36d.** Four lines run through more than one section and nothing else does: a wall at x 660 from the top bar
  to the bottom, the floor at y 452 from edge to edge, a wall at x 960 down to the floor, a line at y 246 from the
  first wall to the right edge. **01 Sources** is the whole top left (660 × 412), the one lighter block: each
  oscillator a row — its wave picker in its title's row, a 378-wide screen, ten dials in two rows of five — and under
  them the sub's strip: its wave drawn, its wave and its octave as keys, its level and the noise last. **02 Filter**
  (300 wide) and **03 Amp** (220) share the row over **04 Modulation** and its macros (eight rows in view).
  **04 has ONE screen and one row of six tabs** (ENV1…3, LFO1…3): the tab clicked last decides what the screen shows
  and which controls are under it — an envelope's four dials, or an LFO's rate and sync. A tab is still the source to
  drag. **05 Effects** ends at the wall (rack 250, the module 410: its picture beside its controls) and **06 Control**
  is the 520 right of it.
- **R-UI-37 The lab's compact layout, for a small touch screen** ✅ (DR-UI-37) (user request, 2026-12-08: *"also make
  me a compact design for small touch screen"*, then of the page *"it need to be more clean, no unwanted space"*, then
  *"implement it"* — `instrument/pulsar/docs/lab-compact.html`). The same face in a second layout, 800 × 480, scaled to
  the screen it is given: a RAIL of eight sections in the signal's order (OSC 1, OSC 2, SUB, FILTER, AMP, MOD, MACRO,
  FX) shows one at a time, each a grid of cells that fills its area (a dial's ring grows with its cell; a key 44 px, a
  slider 32 – 36); a STRIP under it is 06 Control — the control last touched, − and + a fine step, and MOD, which
  fades in a sheet of sources to tap on or off (each route's amount a bar on it). No right-click, no dragged source,
  no typing: a rack row is moved by its ▲ ▼, an effect added is the next not in the rack, Save on the default or a
  shipped preset makes a copy that names itself ("My Sound 2"). A list under a finger scrolls with it and settles on a
  row. Pulsar's standalone app draws it for `--layout compact` (its P-UI-11, in the neon compact layout's place).
- **R-UI-18 Small things the frames showed** (UI audit from rendered frames, 2026-11-17). (a) The
  Settings sheet is `min(900, the window − 64)` wide and `min(700, the window − 64)` high (it was a
  fixed 720 × 520, which cut its rows' hints off with the window's room unused); a hint that still
  does not fit is ellipsized, as before. (b) A device window's header names its owner and its type;
  the device's internal id (`dv_3`) is an ID — drawn after them, in the accent, only as far as View ›
  Show IDs is on (R-UI-11), eased with it. (c) Home's "Recent Songs" heading has no glyph before it
  (a speaker said nothing there), and a card's plate is a token (`segmentedBg`), not a raw hex
  (design rule §2). (**(c) AMENDED (R-FAM-7): the heading reads "Recent songs" and has a clock before it and
  the count after it.**) (d) File › Save and View › Settings… name the key the keymap has NOW (R-SET-4),
  as Edit's items do — a re-keyed action is followed, an action with no key has no hint; the padded
  "(Ctrl+S)" and "(Ctrl+,)" written into the labels are gone. (**(d) AMENDED (R-FAM-1): the key is in
  the row's shortcut column, not in its label, and Settings… is in File.**) (e) The `toast-refusal` shot's rig has
  no output device, so the refusal it is named for is what it shows (R-UI-6).
- **R-UI-19 Pulsar's face is drawn as hardware** (user request, 2026-12-02: *"cool 2.5d UI like a real synth, refer
  that online"*). The generated face (R-UI-12) gains a SKIN, `Hardware`, chosen for the `pulsar` device: the same
  modules, knobs, switches and screens — the same layout rules, gestures, command lines, menus and tests — drawn as a
  machine seen from the front in PARALLEL projection (a knob at the edge is drawn as the one in the middle: nothing
  leans toward a vanishing point), under one light from above and a little to the left. Depth is said three ways
  only: a thing that stands up casts a shadow down and to the right; a face turned to the light is brighter at its top
  than its bottom; an edge that catches the light has a thin bright line and the edge opposite a dark one. So: an
  anodised, brushed plate between two wooden cheeks; a nameplate (the instrument's name, a lamp); each module a raised
  plate held by four screws, its title printed; a knob a knurled cap standing on a metal skirt over its shadow, its
  grip turning with it, its value an arc of light in a groove, a printed scale round it; a switch a row of keys, the
  chosen one pressed in and its lamp lit; a screen glass set into the plate. Controls are a size larger (a 45.5 px
  dial) and nine knobs make two rows of five, so the face stays low; its window opens 1170 wide. **Clarity outranks
  the costume** (what the references agree on — hardware-style faces are loved for familiarity and faulted when
  wood and gloss cost contrast): every value is still printed under its control, every light is the theme's accent,
  text on the plate is a warm white at the suite's sizes, and motion is the suite's (every value eased, design rule
  §1). The materials are tokens (`Theme.h` `machine::`), the one place the app names colours that are not cosmo's.
  (**AMENDS R-UI-12's "in the Arstro look" and R-UI-2's "the only forked token":** one instrument's face may wear
  materials of its own; every other instrument keeps the flat face, and nothing outside a Hardware face uses them.)
- **R-UI-20 A large instrument's face is laid out in pages that fit** (user request, 2026-12-02: *"fix it, the layout
  need to be good … refer xfer serum"*, after R-UI-19's face scrolled through nineteen modules with gaps in them).
  (a) **Pages.** A type whose registry groups name pages (REQ-device-13; the model's `groups[].page`) shows one page of
  modules at a time, chosen by tabs in the nameplate; the page leaving fades out, the one arriving fades in, the tabs'
  light slides. A page is the view's (not a command, not saved); revealing a parameter brings its page. **No page is
  taller than the window it opens in** — Pulsar's five (Osc, Filter, Mod, Matrix, FX) fit 1170 × 672 with nothing to
  scroll. (b) **A selector.** A choice of more than five (an LFO's seventeen lengths, the matrix's destinations) is a
  small display with a step either side, not a row of keys: a step clicked or the display dragged like a knob is one
  `set` line a choice. (c) **A module's own switch** (`<group>.on`, off / on) is a lamp key in the module's title, not a
  row under it. (d) **A screen takes its module's spare height**, so a short module beside a tall one shows a larger
  curve instead of a gap. (e) The modules of a paged type are in the registry's group order (a rack in its signal's
  order). All in the machine skins (Hardware, Neon); the Flat face is unchanged. (**AMENDED (the user's choice,
  2026-12-02):** the look is settled by R-UI-21.)
- **R-UI-21 Pulsar's face is NEON** (user, 2026-12-02, shown five styles in `apps/solaris/instrument/pulsar/app/docs/face-options.html` —
  Arstro, wavetable modern, vintage hardware, studio light, festival neon: *"festival neon look good, go with that"*).
  A third skin, `Neon`, with the Hardware skin's layout and behaviour (R-UI-19's insets and metrics, R-UI-20's pages,
  selectors and lamp keys) and its own drawing: the panel a dark room lit violet from its upper left, a rail of light
  (magenta running to cyan) down each side where a cheek was; a module a pane of glass, its title pink while it is on
  and muted while it is switched off; a knob a ring of light round a dark cap — the value is how far the ring is lit,
  magenta, turning cyan while it is dragged or was the last change — with a glowing dot for its pointer; a switch
  glass keys, the chosen one filled with light; a selector and a screen dark glass edged in light, a screen's trace
  cyan; the page tab a pill of light that slides. Every reading (a value, a preset's name) is cyan; what is ON is
  magenta. Its colours are tokens (`Theme.h` `neon::`). **AMENDS R-UI-19:** "every light is the theme's accent" no
  longer holds for Pulsar — this face has its own two lights, by the user's choice, and is knowingly unlike the rest
  of the suite; the Hardware skin stays in the code, assigned to no instrument. The application's deck (its display,
  keys and keybed) wears the same look (Pulsar P-UI-1).
- **R-UI-22 Pulsar's face is DESIGNED, and modulation is done by hand** (user, 2026-12-02, with the mock-up of
  R-UI-21's style beside it: *"it should like serum where i can drag and drop lfo and env directly to filter, also the
  tab design is too lame, make it more clean and minimalism, also right now the size of windows affect the layout,
  make the layout fixed, it should look like the one you show me … for the amp env keep that way but env1 2 3 should
  be in a tab and can drag and drop that item, lfo too like the first version of pulsa"*).
  (a) **A designed layout** (`FaceLayouts.h`): a type may fix its face's width and, per page, each module's rectangle
  and knob columns. The face is laid out at that width WHATEVER the window's (centred in a wider one): a window's size
  never moves a control. Pulsar's first page, Main, is the mock-up's: Sub & Noise, Oscillator 1, Oscillator 2,
  Wavetable, Filter; under them Amp Envelope, the envelopes, the LFOs, Macros, Voice. What is INSIDE a module is still
  generated (R-UI-5): a parameter the DSP library adds appears. The application's window is not resizable.
  (b) **A stack**: a designed module naming several groups shows one at a time, a tab each in its title — Env 1 · Env 2
  · Env 3, LFO 1 · LFO 2 · LFO 3. The Amp Envelope stays its own module.
  (c) **Modulation by hand**: a group that is one of the matrix's sources carries a badge; DRAGGED onto any knob the
  matrix may move (those knobs ring while a badge is in the hand, the one under it brightest) it takes the slot that
  already joins the two or the first free one — ONE `set` line of three assignments (source, destination, amount 0.5).
  A knob that is moved shows the reach as a second arc and carries a dot: the dot dragged is that slot's amount (one
  line a step), double-clicked it clears the slot. The Matrix page shows the same eight slots; with all eight taken
  a drop changes nothing.
  (d) **Minimal tabs**: a page is a word, the one shown white, ONE short line of light sliding under the row; a
  stack's tabs the same. No pills, no keys. **AMENDS R-UI-20 (a)** (five pages chosen by key-like tabs → four pages —
  Main, Voice, Matrix, FX — chosen by words) and R-UI-19's metrics for the Neon skin (a 39 px ring, no skirt to draw).
- **R-UI-23 Pulsar's face is the demo's; an LFO is drawn; a tab is what is dragged** (user, 2026-12-02: *"LFO should
  be able to custom draw curve like curve in cosmo, drag and drop should be drag and drop directly the env tab or lfo
  tab item remove mod button"*, and: *"the UI is still far off from the scene you show me, i need it to be exactly
  100% the demo"* — the Festival neon board of `apps/solaris/instrument/pulsar/app/docs/face-options.html`).
  (a) **The demo, element by element** (Neon skin): a lamp before every module's name — for a module with a switch
  the lamp IS the switch (lit: on; a ring: off), no key at the right; a switch's keys carry WORDS (SAW · PULSE · TRI ·
  SINE; LP24 · LP12 · BP · HP · OFF), never glyphs, and neither keys nor selectors a caption under them; the knobs of
  a module that MOVES things (the envelopes, the LFOs, the macros) are cyan, of one that makes or shapes the sound
  magenta; a knob's label is shortened where its cell is narrow (Semi, Width, Res, Env, Key, Vel, Bend, Pos); the
  nameplate reads PULSAR · "ANALOG · WAVETABLE", then — where a host gives them — the preset between two steps, a
  line of status, and a level meter of eight bars at the right; no maker's name, no lamp. In its own window (the
  application, the plugin) the panel has NO header strip. Under the face the application shows two wheels in a pane
  of glass and the keybed across the rest — no display, no keys.
  **Where the demo cannot be met, and why:** it is a drawing of five knobs a module; the instrument has nine on an
  oscillator and twelve on the wavetable, and every parameter stays reachable (R-UI-5), so those modules carry more
  rows than the board; its typeface (a condensed display face) is not one the suite embeds (design rule §2.3: the
  typeface is in the binary), so the text is Roboto; and its page tabs were the pills the user then called "too lame"
  — they stay the minimal words of R-UI-22 (d).
  (b) **An LFO's own curve** (REQ-pulsar-10): with its shape `custom` the LFO's screen is an editor — its points are
  handles on the engine's own curve; a handle dragged is ONE `set` line of its x and y a step, kept between its
  neighbours; a double-click on the curve adds a point (eight at most), on a handle removes it (two at least) — one
  line each, the count and every point; a double-click on the screen of another shape makes it custom. The points
  are never knobs.
  (c) **A source's TAB is what is dragged** onto a knob (AMENDS R-UI-22 (c): the MOD badge is gone); a click on it
  still shows its group; a tab not shown can be dragged too.
  (d) **The wheels** (the application): the pitch wheel is the hand's while held and springs home eased; the mod
  wheel stays where it is left. Tempo: − and =; the octave: Z and X; presets: the nameplate's steps, or , and . .
- **R-UI-24 Drum Factory's face: draw a drum, keep it in tune** (user, 2026-12-02, choosing direction B of the
  prototypes in `apps/drumfactory/prototypes` and adding: *"need to have option to draw from scratch and user can modify
  the tone curve, so that bad drawing got a way to fix to snap to the tone, also fadeout mechanic"*, then *"ctrl scroll
  should zoom, and ctrl drag should drag the position"*). `DrumFactoryEditor`, the Arstro look, ONE size (1120 × 720,
  centred in a larger window — the window's size never moves a control), the same face in the plugin's editor and in
  Solaris's window: the WAVE drawn with a tool (Pencil, Smooth, Level, Fade out — the fade the device's `fade.*`, kept
  apart from the samples; its shape a key), a ruler naming every cycle by its note and cents, a GUIDE note's lines to
  draw against, ghost lines of the nearest notes at the pointer; the TONE CURVE — every cycle's note on a lane ruled a
  line a note: a cycle dragged onto a line (Alt: between) or Snap all to notes / Even out / Tail to one note RETUNES
  the wave (each cycle resampled to its note's length); the KICKS (the library's twelve) and New blank; the root and the
  guide stepped; tune, volume, velocity; a keybed (C1 … C3) that plays it from its root. **The view: Ctrl+wheel zooms at
  the pointer, the wheel moves along, Ctrl+drag or the overview strip drags it** — none of them an edit. Every drawing
  step is the working copy; the release is ONE edit (Solaris: one `device draw` line; a plugin: its host's edits).
- **R-UI-25 Pulsar's window is the standalone's own** ✅ (DR-UI-25) (user request, 2026-12-03: *"apply exact standalone pulsar
  and drum factory to solaris, maybe make solaris use same pulsar and drum factory source"*): ONE source — Solaris's
  `PulsarDeck` (the deck of wheels and keys, the preset browser in folders, Init / Save / Save As, the octave and tempo
  keys, the level) is what apps/solaris/instrument/pulsar/app draws under its face and what Solaris's window draws under the same face; the
  window has no header (the face is the window, as in the standalone). Every act is one line: a key held `note preview
  <ch> <pitch> --vel <v> --length 16`, let go `note release <ch>` (new: the held preview fades out in 10 ms); a preset
  `preset load`; Save `preset save … --replace` over the user's own, Save As (and Save on Init or a factory preset) a name
  asked in the rename field, then `preset save`. **Known difference:** a held key in Solaris is a preview — one at a time
  (a new key takes over), released with a fade, not the voice's own release; the wheels move nothing in Solaris (no live
  expression into a preview yet). Drum Factory has no standalone application: its plugin and Solaris share
  `DrumFactoryEditor` already (R-UI-24).
- **R-UI-26 Pulsar's window is short and of one size** ✅ (DR-UI-26) (user request, 2026-12-03: *"fix the UI: the second row take
  too much space, make the height of windows too much, shrink that down and let the UI fixed size, don't let user
  adjust"*): the Main page's second row is 186 high (was 268) — the LFO's knob stands beside its screen and its two
  selectors share one row (`FixedModule::side`), so the screen it is drawn into is no smaller; the window is 672 high with
  its deck (was 746). A designed face's window (Pulsar, Drum Factory) has no resize corner in Solaris, and the plugin's
  view says it cannot be resized (`canResize` false; any size asked is answered with its own); the standalone was fixed
  already.
- **R-UI-27 Drum Factory's list shows one kind of drum at a time** ✅ (DR-UI-27) (user request, 2026-12-03: *"add a lot more
  base preset … need at least 100 kind of wave"*): the 157 recipes are listed by kind — the kind's name and count between
  two steps (wrapping), its recipes under it, eighteen rows, the wheel scrolling a longer kind (a thumb says where); a
  tuned drum shows its note, another where it is from. A row clicked is that drum, as before (one `device draw`).

- **R-UI-28 True Position's window is the user's plugin's face** ✅ (DR-UI-28) (user request, 2026-12-04: *"bring it to arstro
  and solaris using artboard … the style of it is here https://github.com/kpnn0100/GyrusSpaceJuceComponent — the goal is
  porting from juce to arstro framework"*). True Position's window — in Solaris and as its VST3 plugin's editor — is the
  JUCE editor redrawn on Artboard, at its size (1000 × 340, fixed) and in its colours (`gyrus::`, a domain adaptation:
  three room axes): the XyzPad cube in oblique projection, its hidden edges dashed, the axes' colours at its near corner,
  guide lines from the source to the walls, the source a white dot and the listener a teal one, the nearer drawn over
  (drag: left / right, down / up; Shift: back / front); three CleanSliders for the room's width, height and depth, each
  in its axis's colour with its metres and a box icon either end (Ctrl finer); the rotary knobs dry, wet, reverb, decay
  (its milliseconds on a leader), low cut, high cut (a drag up or right; Ctrl finer; double-click its default); Keep gain
  as its words, orange when on. Every control is a registry parameter (law 2); each gesture step is ONE `set` line of what
  it moved (a host's begin / perform / end in the plugin); a value changed elsewhere eases there.
- **R-FX-20 Prism, the equaliser** ✅ the device (DR-FX-20) (user request, 2026-12-04: *"now start from EQ — the name will be
  Prism by arstro — the feature: eq by band (dynamic add band), eq mid or side, expose all param so that i can link a
  band amplitude [to] a side chain using formula of solaris"*; then *"add feature for kind of processing, iir or fir"*).
  The DSP library's `prism` (REQ-prism-1…7): up to 24 bands — bell, low shelf, high shelf, low cut, high cut, notch —
  each hearing the whole signal, its mid or its side; worked as IIR (no latency) or as FIR (linear phase, a latency
  Solaris compensates, R-MIX-17). **A band is "added" by switching on the first that is off** — the parameter list is
  fixed (a plugin host stores its ids), the bands in use are not. **Every setting of every band is an address**
  (`dv_n.band7.gain`, `.freq`, `.q`, `.on`, `.shape`, `.hears`; `dv_n.mode`, `dv_n.gain`), so any of them takes an
  automation or a formula (R-AUTO-1). With no Solaris code (law 1): the `.slp` keys, the addresses, the API document and
  a generated panel follow from the registry; its own face is R-UI-29.
- **R-UI-29 Prism's face** ✅ (DR-UI-29) (the user picked design D of four shown on a local page, 2026-12-04 —
  `instrument/prism/design-options.html` — *"Option D is nice, but add feature for kind of processing, iir or fir and if a band
  is too low, expand the scale to twice, example when band 7 go to pass -12 db, the scale expand to +-24; also show the
  output audio spectrum in the background so user can see what happening"*). One plot, 20 Hz … 20 kHz: the mid's curve
  and the side's as two tinted bodies (mid the accent, side a cyan, a stereo-only curve the neutral foreground — a domain
  adaptation: the two paths must be told apart on one plot), blended where they agree; the output's spectrum behind them
  (DSP REQ-prism-6); a dot a band, numbered, in the colour of what it hears, `ƒ` beside one whose gain is bound. Double-click
  adds a band, a drag moves its frequency and gain, the wheel its Q, the right button removes it. **The scale is ±12 dB
  and opens to ±24 when any band's gain passes ±12, closing again a dB inside** — eased; the gain is dragged by the
  pointer's travel so a value never jumps as the scale moves. Beside the plot the chosen band: its frequency, gain and
  Q, what it hears, its shape, its addresses and what each is bound to. On the bar: IIR or FIR, and what that means.
  **Decided while building:** a band's number is the registry's (band 7 is `band7.gain`), not its place among the lit
  ones — the number must be the address; a BOUND value is drawn as it plays (the binding's live value, R-MIX-16), so a
  band following a formula is seen to move; the spectrum is drawn only while the song plays (the playing engine's
  device, through a tap that outlives an engine swap) and sinks away when it stops; one size, 1000 × 432.
  **AMENDED (user request, 2026-12-04: *"when right click on the value should show option for param"*):** a value
  right-clicked — the chosen band's frequency, gain, Q, what it hears, its shape, an address row, its switch, the mode —
  opens that parameter's menu, the SAME one the generated list and the dock offer (R-WIN-3: Create Automation,
  Formula…, Clear Binding, Reset to Default, Learn MIDI CC, Copy Address / Value / as Formula; a choice has no formula).
  The right button on a DOT still puts its band out (the dot is the band, not one value).
- **R-FX-21 Entangle, the reverb** ✅ the device (DR-FX-21) (user request, 2026-12-04: *"now do reverb, give me design option,
  reverb will named Entangle by arstro"*). `apps/solaris/instrument/entangle/` (REQ-entangle-1…7): pre-delay, early
  reflections, an eight-line network whose decay differs by band (bass ×, damping), modulation, width, wet cuts, dry and
  wet — twelve parameters, each an address. Offered by "+ Effect" after Prism; `ArstroEntangle.vst3`. For Sugary Side's
  sixteen Fruity Reeverb 2 (two buses).
- **R-UI-31 Entangle's face** ✅ (DR-UI-31) (the user picked option A of four, 2026-12-04: *"option A good but make the UI
  smaller in width and put all knob to the left in 2 column, implement the vst3 and add to solaris"*). 760 × 330: six knobs
  in two columns on the left (Size, Diffusion · Width, Modulation · Dry, Wet); on the right the DECAY FIELD — time across,
  frequency up, the brightness how loud the tail still is there, computed from the engine's own RT60 (`rt60At`), less the
  wet cuts; the line where each frequency reaches −60 dB; handles on it for pre-delay, decay (its 1 kHz point), bass (its
  100 Hz point), damping, low cut and high cut. A knob: a drag up (Shift finer), a double-click its default; a knob or a
  handle right-clicked: the parameter menu (R-WIN-3). Every value eased toward the host's; the one in the hand drawn as it
  is. In the plugin the same face, no menu.
- **R-FX-22 Venturi, the compressor** ✅ the device (DR-FX-22) (user request, 2026-12-05: *"now do compressor, give me design
  option named Venturi"*). `apps/solaris/instrument/venturi/` (REQ-venturi-1…7): a soft-kneed curve on the louder channel's
  level (peak or RMS) — or on a key, another strip's sound (R-MIX-15), through its own high-pass — attack, release, makeup
  (or auto), mix; eleven parameters, each an address; readings `reduction` and `level`. Offered by "+ Effect" after
  Entangle; `ArstroVenturi.vst3`. For Sugary Side's sixteen Fruity Compressors and its Pro-C 2.
- **R-UI-32 Venturi's face** ✅ (DR-UI-32) (the user picked C3 "Tall" of four small Curve variants, 2026-12-05: *"C3 nice,
  implement it add to solaris too"*). 218 × 344, top to bottom: Threshold · Ratio · Knee as numbers dragged up/down; the
  curve (input across, output up, −54 … 0 dB) drawn from the engine's `curveDb`, with handles for threshold, knee and
  ratio, the signal's dot riding it and the reduction a bar down its right edge; Attack · Release · Makeup · Mix knobs; the
  side chain's high-pass (dim while the side chain is off); Auto · Side chain · RMS switches. A double-click a control's
  default; the right button its parameter menu (R-WIN-3); every value eased, the one in the hand as it is. The meters are
  the device's readings, so the panel shows no readings band over this face. In the plugin the same face, no menu and no
  meters.

- **R-UI-40 The caret moves inside a typed text** ✅ (DR-UI-40) (the user, 2026-12-30: *"yes, add click and arrow keys to
  move the cursor"*, after D-34). In the field every name, formula and number is typed in: a press puts the caret between
  the two letters it lands nearest; Left and Right step one letter, Home and End go to the ends; typing, Backspace and
  Delete act at the caret. While the whole text is selected, Left / Home go to its start and Right / End to its end. A
  text longer than the field scrolls with the caret. (Selecting a part of the text, copy and paste: R-UI-41.)
- **R-UI-41 A part of a typed text is selected, copied, cut and pasted** ✅ (DR-UI-41) (the user, 2026-12-30: *"yes, add
  select part of text and copy paste"*). In the same field: Shift with Left / Right / Home / End, a drag across the
  letters (held past an end of the field, the text scrolls and the selection goes on), Shift+click, a double click (a
  word) and Ctrl+A select; the selection is washed and the caret hidden while there is one. Typing, Backspace, Delete
  and a paste replace what is selected; Left / Right without Shift leave it by its own end. Ctrl+C copies and Ctrl+X
  cuts to the DESKTOP's clipboard, Ctrl+V pastes from it — line ends and tabs as one space, since the field is one
  line. With nothing selected, copy and cut do nothing. In a browser (`solaris-web`) a copy reaches the browser's
  clipboard, and a paste is what was last copied in Solaris.
- **R-UI-38 Grand's face** ✅ (DR-UI-38) (the user, 2026-12-13: *"nice piano, but it need a better UI, a UI that show
  visual of a real piano with show technical aspect to show that the simulate of physics, adjusting parameter will
  change the visual too, so that user understand what it will change"*; they chose K "Night" of the third round of
  design pages, 2026-12-17: *"i choose Night, implement it"*, having said of the second *"it too cluttered, can you make
  it simpler but the visual is more stunning, only show simple adjustment in the main, the other need to open
  detail"*). Grand's window is its face, 940 × 540 (REQ-grand-15): the piano seen from the keys in the dark, six dials
  under it (Tone, Dynamics, Sustain, Resonance, Pedal, Volume — each dragged up/down), and **Details**, which slides a
  sheet over the right side holding every value of the device as a row dragged left/right, the microphones' five among
  them. The picture stays drawn under the sheet; only the sheet's area takes its input. A value moves the picture,
  eased. A key of the picture pressed is a preview of that note through the strip (nearer its front edge: harder), let
  go its release. A microphone is dragged by its head; its two values go in ONE `set` line. The strings that burn and
  the strings that answer are the device's readings (REQ-grand-14), live while the song plays, so the panel shows no
  readings band over this face; stopped, a struck key is drawn by the instrument's laws. A double-click a value's
  default; the right button its parameter menu (R-WIN-3). A held control's `set` goes out at most once a frame. A
  window smaller than the face scales it down, never crops it. While a string still fades the window keeps drawing
  frames though nothing is touched. In the plugin the same face: no menu, no readings, and a key clicked is drawn, not
  heard. **Not built:** a small-screen (touch) layout of it; a bound parameter (a formula) drawn where it plays.

- **R-FX-23 Aether, the vocal chain** ✅ the device, its first module (DR-FX-23) (user request, 2026-12-21: *"now make me
  Arstro Aether / this will be a filter use for vocal"*; then *"implement gate"*). "+ Effect" offers **Aether** (type
  `aether`, `instrument/aether/`): one device for a voice, built a module at a time (REQ-aether-15…; skill
  `arstro.solaris.aether.continue`). Its `mode` is Realtime (one fixed 10 ms — **AMENDED (Tune, 2026-12-21): it was no
  delay; pitch correction needs 10 ms and a mode's delay may not depend on which modules are on**) or Full (one fixed
  delay, 120 ms — **AMENDED (the EQ's linear phase, 2026-12-22): it was 48**); Solaris compensates either as any device's latency — R-MIX-17. Built so far: the Gate, Tune (pitch
  correction: key, scale, custom notes — REQ-aether-18; the user: *"ok, next implement tune"*), De-ess (an "s" turned down while it lasts — REQ-aether-19, 2026-12-22; the user:
  *"continue implement Aether"*), the EQ (low cut, body, presence, air — REQ-aether-20; the user: *"continue implement eq
  Aether"*), Compress (three styles — REQ-aether-21; the user: *"continue implement compression Aether"*), Warmth
  (tape, tube, soft clip — REQ-aether-22; the user: *"continue implement warmth Aether"*), Chorus
  (the first send — REQ-aether-23; the user: *"continue implement chorus Aether"*), Harmony (up to
  eight voices the user adds and removes — REQ-aether-24; the user: *"continue implement Harmony Aether"*), Delay
  (echoes in the song's time — REQ-aether-25) and Reverb (plate, room, hall, chamber — REQ-aether-26; the user: *"continue
  implement both delay and reverb Aether"*).
- **R-UI-39 Aether's face, the Rack** ✅ so far (DR-UI-39) (the user, 2026-12-21, choosing face A of round 3: *"option A
  good but box will not work, every knob don't have to be same size, make big, medium, small knob and slider for more
  diversity and use correctly, some important knob need to be bigger than other, you decide"*; before it: *"make it
  fixed size, color seperated for each … no unwanted space"*). Aether's window is its face, 960 × 432 (REQ-aether-17):
  the mode and its delay; eleven tiles in chain order, a hue a module (`Theme.h` `aether::hue`), the unbuilt ones dim
  and "soon"; the chosen module's panel — picture, controls sized by importance, its Amount fader. A drag sends at
  most one `set` a frame and stays where it is let go; a control that works only in Full is dim in Realtime and takes
  no drag; a double-click is the default; the right button the parameter's menu. The same face in its plugin.
  **Added with Tune (2026-12-21):** a tile clicked shows that module's panel, fading in; the bar's right end reads the
  key and scale; a choice is a stepper (◀ value ▶), a row of buttons or a switch; Tune's twelve notes are keys — a click
  makes the scale the user's own in one edit.
- **R-UI-30 An instrument is arstro's, and lives in one folder** ✅ (DR-UI-30) (user request, 2026-12-04: *"why true
  position and prism have name pulsar, it should belong to arstro … put all instrument and effect inside solaris folder
  under sub folder name instrument"*). **Its name:** our device's window is titled `<Label> by arstro — on <strip>` and
  its panel header reads `<Label> by arstro · on <strip>` — the strip is WHERE it sits, never its owner (a strip is often
  named after the instrument on it, so "Prism — Pulsar" read as Prism belonging to Pulsar); another maker's plugin keeps
  its own name. **Its folder:** everything Solaris has of an instrument — its face and its adapters for Solaris and for
  the VST3 editor, its design page, its skill — is in `apps/solaris/instrument/<name>/` (`pulsar`, `drumfactory`,
  `trueposition`, `prism`). **Conflict noted, resolved:** the SOUND stays in the DSP library (R-DSP-1, the user's
  *"make sure all the core of those instruments and basic filters is in dsp"*; the VST3s and the Pulsar app build from it
  too) — each instrument's folder and skill point to its DSP files. **Its skill:** `arstro.instrument` (how any
  instrument is developed) and one per instrument, `arstro.instrument.<name>`, kept in its folder, kept current. **AMENDED (user request, 2026-12-04: *"so the source is fragmentation? can you make those
  instrument a source that can be build to vst3 and import to solaris as default so the structure is more clear"*;
  asked, the user chose to MOVE the sound into the folder):** the folder is the WHOLE instrument — `dsp/` (its sound,
  its math), `device/` (its parameters; `arstro::instrument::<name>()`), `face/`, `vst3/plugin.cmake` (its plugin and
  frozen ids), `tests/`, `docs/requirements.md` (its REQ- ids), `app/` (Pulsar's standalone), its skill. Each builds its
  own library (`arstro_instrument_<name>`) and its own VST3 (`Arstro<Name>.vst3`, a catalog of itself alone); Solaris
  links the catalog of `ARSTRO_INSTRUMENTS` (`pulsar drumfactory trueposition prism`, its order the order offered) — the
  defaults. Prism gained its plugin (`ArstroPrism.vst3`, REQ-prism-8, its face in the plugin's editor).
- **R-AUTO-15 A formula can read a strip's level** ✅ (DR-AUTO-15) (user request, 2026-12-04: *"expose all param so that i
  can link a band amplitude [to] a side chain using formula of solaris"*). Formulas read automations and addresses, never
  sound (R-AUTO-2) — so one more thing to read: **`<strip>.level`**, the envelope of what the strip puts out (after its
  fader; the louder channel), 0 … 1 linear, up in 2 ms and down in 120. `dv_3.band1.gain==0-9*ch_1.level` is a Prism band
  ducked by the kick; any bindable address may read it (a strip's gain, a send, a device parameter). **AMENDED while
  building (2026-12-04): written `ch_1.level`, not `level(ch_1)`** — the language already reads addresses by name, so a
  level is an address that is read and never set (`set ch_1.level=…` is refused; a VCA has none). **Order:** a level is
  read at each control boundary (64 samples) as the samples before it left it, so ANY strip may read any other's —
  earlier or later, R-MIX-4 does not apply — at the cost of one control period (1.3 ms). **Deterministic** (R-RENDER-1):
  it is the render's own signal, the same however time is chopped; a seek starts it from silence. **A shell hears
  nothing:** `eval` and the model's stopped `live` read it as 0, and `--explain` says so. The attack and release are fixed
  (a formula has no memory to smooth with); a slower pump is the formula's to shape (`min`, `pow`).

## R-WEB — Solaris in a browser — ✅ 1 (DR-WEB-1)

- **R-WEB-1 Solaris runs in a browser on this machine, with the window's UI** ✅ (DR-WEB-1) (user request, 2026-12-05:
  *"make solaris run on web at local host with the same ui as desktop verson"*). `solaris-web [--port 8796] [--bind
  127.0.0.1] [song.slp]`, then `http://127.0.0.1:8796/`. Not a second UI: the SAME App, service and machine host as the
  window (`host/ServiceHost` — one copy for both), its frames rendered by the same Cairo target with the same embedded fonts
  at the page's size × its devicePixelRatio, the tiles that changed sent to the page over a WebSocket — deflated, and the
  next only once the page has drawn the last (AMENDED 2026-12-05 after the user saw only black: a HiDPI page was drawn at ×1,
  and an uncompressed stream could bury a slower link; the page now says what it is waiting for instead of staying black); the page sends the
  pointer, the wheel and the keys (X keysyms, what the window's KeyInput reads) and what a key types. The cursor and the
  title follow; Copy reaches the page's clipboard; a file to open or save is asked on the page as a path on this machine
  (the window asks its file chooser); the sound is the machine's own. One page drives at a time — a new tab takes over and
  the old is told. Bound to 127.0.0.1 by default: whoever reaches the port drives Solaris, its files and its sound.
  **Conflict noted:** the older web face (R-SVC-7, `apps/solaris/web`, a widget-by-widget JS port over Arstro Remote) is a
  second UI and has fallen behind the window (no Prism, no Entangle); it is kept, but R-WEB-1 is the one that IS the window.
  Not here yet: a screen reader (the window's ATK bridge), the agent and its control socket, dragging files in from the
  desktop, sound in the page for a browser on another machine.

## R-NFR — non-functional — 📋 SPECIFIED

- **R-NFR-1 Performance:** a 64-strip project renders faster than real time on a laptop (was
  SR-NFR-4).
- **R-NFR-5 Legibility:** the `.slp` is plain text, hand-editable, one fact per line (was SR-NFR-5).
- **R-NFR-6 Build:** `apps/solaris` in the root CMake; every suite in `ctest` (was SR-NFR-6).
- **R-NFR-7 Known limit — `AudioConfig` is a process singleton** in the DSP library, so one process
  renders at one sample rate at a time. SR-NFR-2 asked for per-render config; that is a DSP library
  change (its REQ-base-1 says the opposite) and is deferred, written here so nobody assumes it.

## R-TEST — evidence — 📋 SPECIFIED

- **R-TEST-1** Every suite registers with the root `ctest` and undefines `NDEBUG` before `<cassert>`.
- **R-TEST-2** Lowest level that proves it; L2 (the real service, headless) is usually right.
- **R-TEST-3** A new behaviour's test fails without it — checked.
- **R-TEST-4 Audio is asserted by numbers:** a render's peak/RMS/spectral peak at a known place,
  byte-identical output across two runs, a golden hash.


## R-HOST — Solaris hosted inside another Arstro app — ✅ IMPLEMENTED (DR-HOST-1; the live GTK window not yet looked at)

The founder (2026-11-18), of Interstellar: *"it should be import as entire daw project, like a mini
solaris inside interstellar"* (Interstellar R-SONG-2/7/8, amended). Interstellar hosts a real
`SolarisService` per song already (Interstellar R-SONG-1); what it needs of Solaris to play the song
live and to show Solaris's window over it is below — nothing that changes Solaris on its own.

- **R-HOST-1 A version's mix, for a host that plays it.** `SolarisService::compileVersion(version,
  out, song, err)` gives a host what `render --version <v>` compiles: the version's graph, at the
  song's **own** rate (so the devices a playing song shares are never re-tuned — the reason `render`
  refuses another rate while playing), its plugins attached as a render attaches them (R-VST-6: an
  offline one silent or dry, said in `warnings`), and the version as a project, whose tempo map places
  beats. The graph shares the decoded media and nothing else of the service, so the host builds as
  many engines from it as it has readers, each on its own thread. An engine built from it, sought to
  `--from` and rendered in `render`'s chunks, writes the very samples `render` writes.
- **R-HOST-2 The window in another app's frame.** `App::setOrigin(x, y)` puts the window's top-left
  at a point of the host's target, in device pixels: everything is drawn from it and every pointer is
  read from it, so a host draws Solaris's real window — every widget, menu and tween — inside a frame
  of its own, and clips to it. (0, 0), the default, is a window of its own.

## R-BRAND — The logo and its animations — ✅ IMPLEMENTED (DR-BRAND-1)

Founder, 2026-11-17: *"fix the color, logo and animation in those actual application every section."*

- **R-BRAND-1 The logo is Synth sun** — an orange-to-yellow half sun over three white stripes that
  shorten like a reflection (level bars) — drawn by cosmo's `BrandMark` module, compiled here, never
  copied. Cosmo's R-BRAND is the requirement for the drawing and the three animations; this section
  only places them. (A wave-cut "sunrise on the beach" redraw was tried on 2026-11-17 and rejected
  by the founder — do not propose it again.)
- **R-BRAND-2 On Home**, above the wordmark; it shows up once, then rests.
- **R-BRAND-3 The opening splash** (cosmo R-SPLASH-6, R-SPLASH-7): cosmo's splash in Solaris's brand —
  the logo shows up, flies, disappears, and then the window appears. Skipped when launched with any
  argument (a song, `--control`) or with `SOLARIS_NO_SPLASH` set. It costs about 2.0 s of launch.
  **Known gap:** the splash's tagline is not drawn through the words table (R-ACCESS-2) — it is
  cosmo's widget and takes a C string; file it when a second language needs it.
- **R-BRAND-4 The web face's icon** (`web/icon.svg`) is the same logo.


## R-FAM — the family standard, adopted — 🚧 IN PROGRESS (1–6, 8 ✅ DR-FAM-1…6, 8; 7 partly — the relative time on a card waits for a time in the model's recents, DR-FAM-7; the live GTK window not yet looked at)

*(Added 2026-11-17, founder: Cosmo, Interstellar and Solaris answer the same questions the same
way — cosmo R-FAMILY-0, `.claude/skills/arstro.rule.design` §2.7.)* The shared pieces are cosmo's
(`apps/cosmo/widgets`, compiled in place — R-UI-4); these entries say how Solaris uses them and
which of its own earlier entries they AMEND. Where an entry below disagrees with an older one, the
older one carries an `AMENDED (R-FAM-n)` note and this one is in force.

- **R-FAM-1 Settings is File ▸ Settings…; a menu row has a shortcut, a separator, a disabled
  state.** (AMENDS R-UI-3: the song bar no longer has a Settings button — the left reads wordmark ·
  File · Edit · Song · View; and R-UI-18 (d): the key is not written into the label.) Settings… is
  in the File menu, with the key the keymap has now (`song.settings`), and on Home (R-HOME-1). Every
  row whose action has a key in the keymap shows it in the menu's right-aligned shortcut column —
  fed by the live keymap, so a re-keyed action shows its new key and an action with no key shows
  none (R-SET-4); a key is drawn as its character where it has one (`Ctrl+,` for the keymap's
  `Ctrl+Comma`). Redo shows the keymap's key too. Groups are divided by separators. A row that
  cannot act now is DISABLED (dim, no hover, a click does nothing): Undo / Redo with nothing to undo
  / redo, Show History Tree… with no history, Copy / Duplicate / Delete / Split Clip with no clip
  selected, Paste Clip with nothing copied, Quantize Clip unless a note clip is selected. The four
  menus keep their order (File, Edit, Song, View); Show Agent stays the last row of View (R-AGENT-4).
  The keyboard walks an open menu: Up / Down (skipping separators and disabled rows), Home / End,
  Left / Right to the neighbouring menu, Enter runs the row, Escape closes it.
  (**Amended 2026-11-17:** Edit's history row reads "History…" as Cosmo's does; it was "Show
  History Tree…".)
- **R-FAM-2 Closing the window with unsaved edits asks.** The window's close button, with a song
  open and unsaved, raises the SAME dialog Home's path does (R-FAM-3) and the window closes only on
  Save (after the save landed — a refused save keeps the window and says why) or Don't save; Cancel
  and Escape keep it. A saved song, or Home, closes at once.
- **R-FAM-3 The unsaved-changes dialog is the family's.** Title `Save changes to "<name>"?`; the body
  says what is lost ("Your changes will be lost if you don't save them."); buttons **Cancel · Don't
  save · Save** (AMENDS R-UI-2's "Discard": the word and the rule — the destructive button's weight
  is `DestructiveStyle::Auto`: outlined beside a primary button, filled when it is the only action;
  in this dialog it is therefore outlined, as before).
- **R-FAM-4 The toast is the family's `Toast`** (AMENDS R-UI-15's "drawn by the App": the behaviour
  and every number are unchanged — the widget was lifted from here; the warning's colour is now the
  family's `palette::warning()`, the same amber). Placed by the App under the song bar, centred;
  kind, text, rect, amount and swap amount stay published by the App.
- **R-FAM-5 A page is switched by an accent underline, a value by a segmented fill.** The browser's
  tabs (Samples · Instruments · Song · Presets) and the mixer dock's tabs (a mixer each, Matrix)
  switch PAGES: they are words in sentence case with a 2 px accent underline under the current one,
  no box; the underline TRAVELS between tabs, eased (§1). Their accessible ids and their gestures
  are unchanged. (AMENDS R-BROWSE-1's and R-UI-3's "chips".)
- **R-FAM-6 Words and the wait.** Menu items are Title Case; buttons, headings and sentences are
  sentence case; an ellipsis is U+2026. File's quick WAV render is **Export Mix as WAV…** (it was
  "Render…", next to "Export…" — two words for one idea); **Export…** stays the deliverable's sheet
  ("Render Stems…" keeps its name: it was not confused with anything). The "Rendering…" card (R-RENDER-4) gains the family's
  3 px accent progress bar — there is no fraction to show (the service runs a render to its end), so
  a segment sweeps along the track, eased in and out, looping without a visible seam.
  (AMENDS R-RENDER-4.)
- **R-FAM-7 Home is the family's.** The "Recent songs" header has a clock icon and the count
  (AMENDS R-UI-18 (c): the heading now has a glyph — a clock says "recent"; a speaker said nothing);
  every card says when the song was last opened, relative ("2 hours ago") (**NOT BUILT: the model's
  recents carry no time — the service must publish one first; docs/PROGRESS.md**); when there are songs a
  dashed "New song" card ends the grid; when there are none Home shows ONE sentence and ONE outline
  button. The version shown is the build's (`SOLARIS_VERSION`), not a literal in the widget.
- **R-FAM-8 Keys and the window's title.** New Song is Ctrl+N, Open is Ctrl+O, Save As is
  Ctrl+Shift+S by default — actions in the keymap (R-SET-4), so re-keyable and shown in the File
  menu. The window's title is `*<song> — Solaris` with unsaved changes, `<song> — Solaris` saved,
  `Solaris` on Home.

## R-SYNOS — Solaris on synos, the touch stack (user request, 2026-12-30: *"pull latest, install solaris to synos"*)

- **R-SYNOS-1 The same app.** Solaris is an app of synos (`arstro.solaris`, installed with `synos-pm`): the window's own
  App, service, sound, MIDI, files and agent, on Home with its icon. Nothing of it is drawn a second way. It fills the
  screen between the status bar and the home bar; its smallest size is the window's (R-LIVE-7).
- **R-SYNOS-2 Fingers.** One finger is the mouse: a tap clicks where it landed, a movement drags. A finger that rests
  half a second is the right button. Over a page (Home, Settings, the browser's list) one finger moving up or down
  scrolls it. Two fingers scroll, up-down or sideways, and apart or together zoom about their middle. What is scrolled
  runs on when let go. Live's own hands (R-LIVE-4) get every touch at once.
- **R-SYNOS-3 Typing.** Whenever a value, a name or a message to the agent is being typed, synos' keyboard is up, the
  field stands clear of it, and it goes when the typing ends.
- **R-SYNOS-4 Files** are chosen on a page made for a finger, starting in `~/Music/Solaris`; a file that is there is
  asked about before it is replaced.
- **R-SYNOS-5 Nothing is lost by leaving.** When the app leaves the screen, an unsaved song is written to its autosave at
  once (R-SAFE-1), so one swiped away is offered again (R-SAFE-2).
- **R-SYNOS-6 The agent works as in the window** (user, 2026-12-31: *"why i open solaris agent, it say not found in
  path"*): an agent installed for the user (`~/.local/bin`) is found though synos started at boot, and `solaris-cc`,
  its way to the song, comes with the app.
- **R-SYNOS-7 A USB interface is played directly** (R-DEV-11) when it is plugged in, though the machine's driver is
  "web", which this host has not. PulseAudio chosen in Settings is PulseAudio.
- *(Open)* A real keyboard's keys outside a field do not reach an app of synos, so Space does not play; copy and paste
  stay inside Solaris; a render shows no moving bar, since synos takes no frame from inside it.
