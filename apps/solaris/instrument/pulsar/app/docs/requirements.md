# Pulsar — requirements as built

What the code does today, with anchors. Intent: [`../REQUIREMENTS.md`](../REQUIREMENTS.md). An entry is current or
it is a bug.

### DP-CORE-1 One instrument, three places (P-CORE-1…3)
`PulsarEngine` (`PulsarEngine.cpp`) builds `DeviceRegistry::find("pulsar")` and nothing else; `PulsarApp`
(`PulsarApp.cpp`) owns a `solaris_ui::InstrumentEditor` over that type — the class the VST3 plugin's view owns
(`apps/solaris/plugins/X11View.cpp`) — through a `ParamAccess` whose `perform` is `PulsarEngine::set`. The presets are
`apps/solaris/presets/pulsar/*.slpreset` (ten: four future bass, two dubstep, two melodic dubstep, two festival
trap). **Not verified:** any preset by ear.

### DP-ENG-1 Live and offline, one path (P-ENG-1)
`PulsarEngine::render(float *interleaved, int frames)`: drains the queue, then renders pieces of at most `kBlock`
(128) through `Device::process` after `setTransport`; samples past full scale are held at it; a decaying peak
(`level()`) and the voice count are published in atomics. The constructor sets the library's rate (48 kHz), warms the
device with a block of silence and resets it, as Solaris does. Test `test_a_key_sounds_and_the_same_keys_give_the_same_samples`
(`tests/engineTests.cpp`): 0.14 rms held, silence a second after the release, 0 samples differ between blocks of 256
and of 100.

### DP-ENG-2 Values and the queue (P-ENG-2)
`set(index, value)` clamps by the registry's `ParamSpec`, pushes a message and updates the control thread's copy
(`value`); an index the type lacks, or a full queue, returns false and changes nothing. The queue is a ring of 4096
messages: writers (the window's thread, a MIDI thread) take `mWriters` among themselves; `render`, its one reader,
takes nothing. Test `test_a_value_is_the_registrys_and_a_change_is_heard`: a cutoff of 1e9 reads back 20 000; at
200 Hz the chord falls from 0.14 to 0.017 rms.

### DP-ENG-3 The beat (P-ENG-3)
`setTempo` (clamped 40 … 240) is a message; applying it rescales the song's position so the beat stays where it is.
Test `test_the_beat_is_the_engines_tempo`: the Pump at 1/4, depth 1, ducks to 0.018 rms just after beat 3 at 120 bpm
(0.10 before it) and to 0.010 at 60 bpm — where 120's beat is NOT ducked.

### DP-ENG-4 Presets (P-ENG-4)
`loadPreset(text, name, err)`: every parameter to its default, then the file's `<name> = <value>` lines through
`paramFromText`; refused — `err` naming the line — for an unknown parameter, a value that is not one of the
parameter's, a type that is neither `pulsar` nor `analog`, or no `arstro-preset` line; on a refusal nothing was
pushed. `presetText` writes the values that differ from their defaults. Tests
`test_every_shipped_preset_loads_sounds_and_does_not_clip` (each of the ten: loads, over 0.003 rms held, under full
scale with four keys down — the loudest peaks −2.1 dBFS — and reads back as itself) and
`test_a_preset_it_does_not_understand_is_refused_by_name`.

### DP-UI-1 The window (P-UI-1)
`PulsarApp::preferredSize` = the editor's (1170 × at most 780) plus `kDeckH` (149.5); `setSize` gives the editor the
height above the deck. `deck()` draws, in the Neon look (Solaris R-UI-21; `Theme.h` `neon::`): the dark panel, a rail of
light each side, a display
(`PRESET nn/nn`, the name, eight level lamps eased toward `engine.level()`), six keys, the voice count, the keybed.
Test `test_the_window_is_the_machine_and_its_deck` (`tests/appTests.cpp`); frame `pulsar-window.png` looked at.

### DP-UI-2 The keybed (P-UI-2)
`kKeys` 49 from `kFirstNote` 36; `keyRect(note)` (a black key 62 % as wide and as long, over the join); `keyAt`
tests black keys first. A press holds the key's note at velocity 60 … 127 by how far down the key it lands; a move
onto another key releases the first and holds the next; `mPress[i]` is set to 1 the frame a key is held and eased to 0
over 110 ms when it is let go. Test `test_a_key_pressed_is_heard_and_comes_back_up_eased`: down that frame, heard, a
slide moves the note, the release caught mid-way (0 < travel < 1).

### DP-UI-3 Computer keys, octave, tempo (P-UI-3)
`key(ch, down)`: `awsedftgyhujkolp` → semitones 0 … 15 over `12·(octave + 1)`; a repeat while down is the one press;
the release ends the note the press started (`mKeyNote`); `z` / `x` and `octaveKey(±1)` move the octave 1 … 7;
`tempoKey(±1)` moves the tempo by 1 (Shift: 10). Test `test_the_computers_keys_play_and_the_octave_moves`.

### DP-UI-4 Presets (P-UI-4)
`stepPreset(dir)` loads the next or previous of the presets the host found, round the ends; a refusal leaves the
sound and writes `lastError()`, which the display shows. `presetKey(±1)`, `,` and `.`. Test
`test_the_preset_keys_step_through_the_presets`: the first by name is DS Hard Bass; the engine has its values and
the face's knob turns to them.

### DP-UI-5 The face moves the engine (P-UI-5)
The editor has the pointer from a press in it until the release, wherever it goes. Test
`test_a_knob_of_the_face_moves_the_engine`: the cutoff dragged down, the chorus switched on by its key.

### DP-UI-6 The preset browser (P-UI-6)
`Preset::category` (`PulsarApp.h`; `Preset::categoryOf(text)` reads the `category = …` line, "User" without one);
the constructor collects the folders in name order (`mCats`). The face's `onPresetOpen` hook (the name's part of the
preset bar, Solaris R-UI-23) toggles `openBrowser`, which opens on the playing preset's folder. `browserRect()` (468 ×
325 under the bar), `categoryRect(k)`, `presetRowRect(row)`, `presetRowName(row)`, `categorySize(k)`. While it is open
`pointer` gives it every press: a folder → `mCat`; a row → `loadPreset(index)` and shut; outside → shut (a press on the
name itself only shuts it); `wheel` scrolls the list. `browser()` draws it through `mBrowserFade` (140 ms).
`PulsarEngine::loadPreset` and Solaris's preset reader (`ServicePresets.cpp`) skip the `category` line. Test
`test_the_preset_keys_step_through_the_presets` (`tests/appTests.cpp`): ten folders, Dubstep holds twelve, the counts
sum to all sixty-two; DS Hard Bass picked from its folder is loaded and the face turns to it; a press on a key with
the browser open shuts it and plays nothing. Frame `pulsar-browser.png` looked at.

### DP-CLI-1 The shell (P-CLI-1)
`linux_main.cpp`: `render` (`--out --preset --set --notes --hold --seconds --bpm`; prints the measured peak and
level), `shot`, `params`, `presets`, `--help`; exit 2 for usage, 3 for a refusal that says what. Run:
`pulsar render --out x.wav --set filter.cutof=3` → ``refused: Pulsar has no parameter `filter.cutof` ``, exit 3.
The window: GTK3 through Artboard's `CairoTarget` on the frame clock; sound through `pa_simple` in blocks of 256; every
ALSA sequencer input connected. **Not verified:** the window, its sound and MIDI on a real display.

### DP-PRESET-2, DP-UI-9, DP-UI-10 (2026-12-03)

- DP-PRESET-2: `apps/solaris/presets/pulsar/` holds 181 presets, their `category` a feature — Bass 24, Lead 28, Pad 28,
  Pluck 29, Keys 22, Chords 27, FX 23. `tools/make_presets.py` re-files the earlier 62 (table `REFILE`) and writes the 119
  new ones (`NEW`, each `BASE[kind]` + its own values; files marked `; made by make_presets.py`). Verified: every one
  loads through Solaris's `preset load` (serviceTests `test_the_shipped_presets_load`: 183 with the two Inits; twenty or
  more per folder asserted) and through `pulsar render`; rendered peaks 0.10 … 0.97 (none silent, none at full scale —
  three were, and five were under 0.1: their volumes set). appTests: eight folders (Init first), each ≥ 20. Unjudged by ear.
- DP-UI-9: see Solaris DR-UI-26 (`FaceLayouts.h` row 2 = 186; fixed size in the app, the plugin, Solaris).
- DP-UI-10 (built 2026-12-03, after the user's pick "B … remove the piano"): `PulsarCompact.h/.cpp` — the compact
  layout: `bar` (preset steps, PLAY / EDIT, level, gear), `play` (the pad: `padRect`, `padDot`; `mPlay[8]`,
  `setPlayTurn` — an effect's knob switches it), `edit` (`kGroups` the one table: group → tab; `layoutPage` flows a
  group's switches then grids its knobs; `Ctl` Knob / Keys / Step), `browser` (`saveAsNew` names the copy), `Swap`
  (a screen or a page fades out, then the next in), `follow` (every drawn value eased toward the engine's; the hand's
  is exact). `LayoutSheet` + `drawGear`: the gear's sheet, shared with the full window (`PulsarApp::gearRect`, in the
  gap before the nameplate's tabs). `PulsarApp::setCompact` / `onLayout` / `preferredSize`; the deck stays the one
  owner of the presets (`PulsarDeck::presetsIn`, `saveAsName`). `linux_main.cpp`: `settingsPath`, `savedCompact`,
  `saveCompact`, `--layout`, `--fullscreen`, `shot --layout compact --screen play|edit|presets|settings --tab --group
  --size`. Tests (appTests, four): no keys — a press where the keybed was plays nothing, a MIDI note is heard; the pad
  and a knob under the hand, eased from elsewhere, double-tap default, the effect switch; EDIT walks 8 tabs / 40
  groups — every parameter on exactly one page (51 curve points apart), every control inside the screen, ≥ 40 px, none
  over another; a switch, a knob, a long choice by hand; the browser, Save / copy naming into a temp folder; the gear
  both ways, the preset kept, a 1024 × 600 screen scaled. Mutants seen red: the effect switch removed; easing made
  instant; curve points not skipped; the page's fade-out made instant. Looked at: Play, Edit (Osc, Wave, LFO, FX,
  Matrix), presets, both sheets. **Not verified:** on a real touch screen, with a real MIDI keyboard, by hand.
