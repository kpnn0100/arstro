# Pulsar — requirements (intent)

What was asked for, and why. What the code does today is [`docs/requirements.md`](docs/requirements.md) (DP- ids,
each citing its P- tag). Ids are stable: never renumbered, never reused.

**The brief** (user request, 2026-12-02): *"remake pulsa — now make pulsa like an analog synth with cool 2.5d UI
like a real synth refer that online — i want a professional vst3 synth that can use for most of the case, focus on
future bass, dubstep, melodic dubstep, festival trap — then add that to solaris for me."*

Read against what the repository already had: an analog synth voice the approver had judged and kept (DSP
REQ-analog, Solaris R-INST-13), a VST3 wrapper for any registry instrument (REQ-vst), a generated instrument face
(Solaris R-UI-12), and an `apps/pulsar` that was a UI mock-up with no sound. So Pulsar is that voice made a whole
instrument — an effects rack inside it — given a hardware face, wrapped as a plugin, and put in Solaris; and the
mock-up is replaced.

## P-CORE — one instrument, three places — ✅ BUILT (DP-CORE-1)

- **P-CORE-1 The sound is the DSP library's `pulsar`** (REQ-pulsar-1…4). Nothing in `apps/pulsar` makes or shapes
  sound. The application, the VST3 plugin and Solaris's instrument play the same device with the same parameters, so
  a preset, a measurement or a fix is true of all three.
- **P-CORE-2 The face is the generated one** (Solaris R-UI-12, in the Hardware skin of R-UI-19) — the editor the
  plugin shows. Pulsar draws only what an instrument on its own needs and a plugin's host already gives: a deck with
  keys, presets, a tempo.
- **P-CORE-3 It serves the four genres named**: future bass (a sharp, clean supersaw; a pluck; a lead that slides; a
  vocal chop; a level that falls every eighth), dubstep (a hard saw-and-square bass; a growl through the vowel
  filter), melodic dubstep (a heavy lead; an 8-bit arp), festival trap (an 808; a brass stab) — as presets, built
  from the approver's recorded sound lessons, and JUDGED BY EAR before any is called good.

## P-ENG — the engine — ✅ BUILT (DP-ENG-1…4)

- **P-ENG-1 It plays the device live and offline with one code path**: a key sounds, its release ends it, and the
  same keys give the same samples however time is cut into blocks.
- **P-ENG-2 A value is the registry's**: clamped as its spec says, read back as set, an unknown name refused. A
  change made by the window reaches the thread that renders without that thread locking, waiting or allocating.
- **P-ENG-3 It keeps the beat**: a tempo (40 … 240 bpm) the LFO and the Pump follow.
- **P-ENG-4 Presets are Solaris's** (`.slpreset`, R-PRESET-1) — one set of sounds for the app, the plugin's host and
  the DAW. A file with a name or a value Pulsar does not have is refused NAMING it and nothing changes; an analog
  synth's preset loads (its parameters are Pulsar's first). Every preset shipped loads, is heard and does not clip.
- **P-PRESET-2 The presets are filed by what they are, twenty or more of each** ✅ (DP-PRESET-2) (user request, 2026-12-03:
  *"add a lot more preset, group that by feature, bass go into 1, lead into 1 and so on need at least 20 preset each
  category"*; AMENDS P-UI-6's genre folders — a preset's genre stays in its name: DS, FB, MD …): seven folders — Bass 24,
  Lead 28, Pad 28, Pluck 29, Keys 22, Chords 27, FX 23 — 181 presets. The 119 new ones are written by
  `tools/make_presets.py` (a base per kind and what makes each itself; it never overwrites a file it did not write).
  Unjudged by ear.

## P-UI — the window — ✅ BUILT (DP-UI-1…6) — live window ⚠️ UNVERIFIED

- **P-UI-1 The window is the machine**: the face, and under it a deck drawn in the same look, with a display, keys
  and a keybed. (**AMENDED (the user's choice of five, 2026-12-02):** the look is festival neon — Solaris R-UI-21 —
  not the wood and metal this entry first named.) It opens at the face's own size and lays out
  from its size.
- **P-UI-2 A keybed that plays**: four octaves; a key is down the frame it is pressed (a response at once) and
  comes back up eased (nothing changes in one frame); a slide plays each key as the pointer reaches it; a key
  struck toward its front is struck harder. Drawn in parallel projection from above and a little in front: a key's
  top and its front face, a black key's shadow on the white ones, less of the front showing while it is down.
- **P-UI-3 The computer's keys play**, an octave and a half from the deck's octave; a key releases the note it
  started even if the octave moved; the octave and the tempo each have a pair of deck keys.
- **P-UI-4 Presets are stepped through** from the deck (and `,` / `.`), round the ends; the display names the one
  loaded, or says in the destructive colour why one was refused.
- **P-UI-5 The face moves the engine**: a knob dragged, a key clicked — the engine's value, heard at once.

- **P-UI-6 Presets are chosen from folders** (user request, 2026-12-02: *"make preset select section have folder so
  that user can fast choose by category"*). A preset says its folder in its own text (`category = <name>`, a header
  line like `name`; one with none is in "User"). The preset's name in the face's header, clicked, opens a browser
  under it: the folders on the left in name order, each with how many it holds; the presets of the folder shown on
  the right, the one playing marked. A folder clicked shows its presets; a preset clicked is loaded and the browser
  shuts; a click anywhere else shuts it and does nothing more. It opens on the folder of the preset that is playing,
  arrives and leaves through its opacity, and a long folder scrolls with the wheel. The steps beside the name still
  walk the whole list. The folders shipped are the GENRES asked for: Future Bass, Dubstep, Melodic Dubstep, Trap,
  House, Drum & Bass, Trance, Lo-fi, Hardstyle, Synthwave — sixty-two presets.
- **P-UI-7 One deck for the app and for Solaris** ✅ (DP-UI-7) (user request, 2026-12-03): the deck, the browser and the
  presets' keys are Solaris's `PulsarDeck` (apps/solaris/app/widgets) behind a host — here the engine — so Solaris's window
  is this window (Solaris R-UI-25).
- **P-UI-8 Init, Save, Save As** ✅ (DP-UI-8) (user request, 2026-12-03: *"add init (default preset), and save + save as for
  storing preset, default preset can not be overwrite"*): Init first (its own folder), every value the default's; SAVE and
  SAVE AS beside the name. Save writes over the user's own preset; on Init or a shipped preset it is Save As. Save As takes
  a name typed into the nameplate (Enter saves, Backspace erases, Escape lets go) and writes `<name>.slpreset` into the
  user's folder (Solaris's `preset save` folder); "Init" is refused.
- **P-UI-9 A short window of one size** ✅ (DP-UI-9) (user request, 2026-12-03): 1170 × 672 (was 746) — the second row no taller
  than its modules need; never resized, in the app, the plugin or Solaris (Solaris R-UI-26).
- **P-UI-10 A compact layout for a small touch screen** 🚧 PROPOSED, not built (user request, 2026-12-03: *"add setting for
  pulsar, user now can choose compact UI UX (later will be use pulsar for small touch screen as an digital synthersizer)
  propose me some design"*): four proposals drawn at 800 × 480 in `docs/compact-options.html` — A Pages, B Perform,
  C Rack, D Eight; the recommendation B with A's pages as its Edit. Waiting on the user's pick, the screen's real size,
  and whether the device has physical encoders. The setting: a gear on the nameplate, Layout — Full · Compact.

## P-CLI — with no window — ✅ BUILT (DP-CLI-1)

- **P-CLI-1** `pulsar render` (a preset, `--set name=value`, notes held then released, a WAV and its measured peak
  and level), `pulsar shot` (the window drawn into a picture), `pulsar params`, `pulsar presets`. An unknown
  option, name or value is refused by name with a non-zero exit. (Pulsar has no command grammar of its own: the
  scriptable, automatable instrument is Solaris's `pulsar` device — arstro.rule's ladder, rung 2.)

## Not asked for, and not built (so nobody assumes them)

(**AMENDED 2026-12-02:** LFO 2 and 3, the matrix, the macros, the wavetable layer, the phaser, flanger, crusher, FX
filter and width were then asked for and built — DSP REQ-pulsar-5…8.) FM oscillators, oscillator sync, per-voice
(polyphonic) modulation, an envelope or velocity as a matrix source, tempo-synced delay times, MPE, a preset browser with tags, saving a preset from the standalone window (Solaris's `preset save` writes
the folder Pulsar reads), Windows and macOS hosts, VST3 factory programs inside the plugin (a host's own preset
system stores its state).
