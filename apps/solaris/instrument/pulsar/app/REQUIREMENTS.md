# Pulsar — requirements (intent)

What was asked for, and why. What the code does today is [`docs/requirements.md`](docs/requirements.md) (DP- ids,
each citing its P- tag). Ids are stable: never renumbered, never reused.

**The brief** (user request, 2026-12-02): *"remake pulsa — now make pulsa like an analog synth with cool 2.5d UI
like a real synth refer that online — i want a professional vst3 synth that can use for most of the case, focus on
future bass, dubstep, melodic dubstep, festival trap — then add that to solaris for me."*

Read against what the repository already had: an analog synth voice the approver had judged and kept (DSP
REQ-analog, Solaris R-INST-13), a VST3 wrapper for any registry instrument (REQ-vst), a generated instrument face
(Solaris R-UI-12), and an `apps/solaris/instrument/pulsar/app` that was a UI mock-up with no sound. So Pulsar is that voice made a whole
instrument — an effects rack inside it — given a hardware face, wrapped as a plugin, and put in Solaris; and the
mock-up is replaced.

## P-CORE — one instrument, three places — ✅ BUILT (DP-CORE-1)

- **P-CORE-1 The sound is the DSP library's `pulsar`** (REQ-pulsar-1…4). Nothing in `apps/solaris/instrument/pulsar/app` makes or shapes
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
- **P-UI-10 A compact layout for a small touch screen** ✅ (DP-UI-10) (user request, 2026-12-03: *"add setting for
  pulsar, user now can choose compact UI UX (later will be use pulsar for small touch screen as an digital synthersizer)
  propose me some design"*; four proposals drawn in `docs/compact-options.html`; **the user's pick, 2026-12-03: *"B good
  but remove the piano, for small touch screen there will be midi connect to it"***). So:
  - **The setting**: a gear — on the full window's nameplate, in the compact bar — opens a sheet: Layout — Full ·
    Compact, and the tempo. The window takes the layout's size; the machine remembers the choice
    (`~/.config/pulsar/settings`, `layout = compact`); `pulsar --layout full|compact` says it for one run,
    `--fullscreen` fills a small screen. The preset playing stays across the change. Standalone app only (the plugin
    and Solaris keep the full face until asked otherwise).
  - **Compact is 800 × 480**, scaled to the screen it is given, and has **no keybed and no wheels** — notes, bend and
    modulation are a MIDI keyboard's (the computer's keys still play).
  - **PLAY** (home): a touch pad — cutoff across, resonance up — and eight large knobs: Attack, Release, Glide,
    Volume, Drive, Filter Env, Delay, Reverb. These are real parameters, not the four macros of the mock-up: no shipped
    preset assigns a macro, so macro knobs would do nothing in any of the 181. An effect's knob is its mix and its
    switch (turned down to nothing it is off).
  - **EDIT**: every parameter of the registry, a group at a time — eight tabs along the bottom (Osc, Wave, Filter, Env,
    LFO, Matrix, FX, Voice), the tab's groups in a row, the group's switches and knobs filling the screen. Generated
    from the registry; a group no table names lands on a tab MORE. An LFO's own curve is not drawn here (its points
    have no knobs): a custom curve plays as its preset set it and is edited in the full window.
  - **Presets**: the steps; the name opens a full-screen browser — folders, the folder's presets (a tap plays one and
    the browser stays; a drag scrolls), Save and Save As New. P-UI-8 holds: the default and a shipped preset are never
    written over. With no keys to type on, a copy is named after its source: "<name> 2", then 3 …
  - **For a finger**: nothing pressed is under 40 px; a knob is dragged up or down anywhere on its cell (a second tap
    sets its default); a long choice is a display with a step either side, also dragged sideways.
  - **Open** (the user's to say): the real screen's size (800 × 480 assumed; it scales), an on-screen keyboard for
    naming a preset, drawing an LFO curve on the small screen, Compact in the plugin and in Solaris.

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

- **P-UI-11 The compact layout is the lab's** ✅ (user request, 2026-12-08: a compact design for a small touch screen,
  accepted on `docs/lab-compact.html` — *"implement it"*). **AMENDS P-UI-10:** `--layout compact` draws the lab face's
  compact layout (Solaris R-UI-37) in the neon compact layout's place — a rail of eight sections, finger-sized cells,
  a strip with a fine step and a MOD sheet; "full face" in its bar goes back to the full window. The preset that
  plays is the same in either layout. Still no piano on it (P-UI-10: a MIDI keyboard plays it).
