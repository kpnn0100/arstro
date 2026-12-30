# solaris_app — notes for whoever changes a widget

Read `arstro.rule.design` first; values are cosmo's (aliased in `Theme.h`), the accent is teal
`#DD5A0C` (orange — R-UI-2, amended 2026-11-17; teal `#159387` before). This file is the app's own record: what each control SENDS, the shots, and the
helpers it borrows.

## Every control is a command line

| control | sends |
|---|---|
| Home › New song / the empty state's button | the host's save picker → `project new "<path>.slp"` |
| Home › Open song… | the host's open picker → `project open "<path>"` |
| Home › a card | `project open "<path>"` |
| Home › a card, right-click | `recents remove "<path>"` |
| Any shortcut on this page | the DEFAULT keys: each is a keymap action (R-SET-4) — `settings set key.<action>=<combos>` re-keys it, the model's `settings.keys` has this machine's; `App::key` looks every press up there (a roll with the keys first). API.md › Keyboard lists them |
| Opening a song with a newer autosave › Recover · Open the Saved One | `project recover <path>` · `project discard-recovery <path>` (R-SAFE-2) |
| Settings › Interface › Autosave (combo) | `settings set autosave=<seconds|off>` (R-SAFE-1) |
| Browser › a `.mid` dragged onto an instrument's track · onto empty space | `pattern import <file> --lane <ln> --at <b>` · `… --instrument synth --at <b>` (R-MIDI-1) |
| Song bar › the `solaris.` wordmark | Home: `project close` (an unsaved song asks Save / Discard / Cancel first) — R-UI-3 amended |
| Home › Settings · song bar › File › Settings… · Ctrl+, (R-FAM-1: no Settings button in the bar) | `devices list`, then the sheet opens |
| The window's close button (R-FAM-2) | nothing when saved or on Home; unsaved: the dialog — Save is `project save` then quit, Don't save `project close` then quit |
| Ctrl+N · Ctrl+O · Ctrl+Shift+S (R-FAM-8, keymap `song.new` / `song.open` / `song.saveAs`) | the host's pickers, then `project new` / `project open` / `project save <path>` |
| Home › the dashed "New song" card (R-FAM-7) | as New song: the host's picker, then `project new` |
| Song bar › File › New Song… · Open… · Save · Save As… · Render… · Export… · Render Stems… · Home | picker → `project new` · picker → `project open` · `project save` · picker → `project save "<path>"` · picker → `render --out "<path>"` · the Export sheet, then picker → `render --out "<path>" --format <f> [--rate <Hz>] (--bits <b> \| --kbps <k>) [--normalize <LUFS> --ceiling <dBTP>] [--stems all]` (R-EXPORT-1) — with the video on (R-VIDEO-1): `render --out "<path>.mp4\|.mkv" --video [--rate <Hz>] [--normalize <LUFS> --ceiling <dBTP>]` · picker → `render --out "<path>" --stems <every strip>` · `project close` |
| Song bar › Edit › Undo · Redo · Duplicate Clip · Delete Clip | `undo` · `redo` · `clip duplicate <ac>` · `clip delete <ac>` |
| Song bar › Song › Add Mixer · Add Bus · Add Audio Line · Add Lane · Quantize Clip | `mixer add` · `strip add --kind bus` (placed before Main, feeding it) · `strip add --kind audio` · `lane add` · `pattern quantize <pt> --grid <the lanes' snap step, 1/32 when none>` (the selected note clip's pattern) |
| Song bar › View › Hide/Show Mixer · Hide/Show Browser · Metronome · Show/Hide IDs (Settings… is File's since R-FAM-1; rows are found by label — a rule is a row) | the view's · the view's · `settings set metronome=on\|off` · `settings set showIds=on\|off` (R-UI-11) |
| Song bar › File › Collect and Save | `project collect --save` — every file the song names, every version's too, gathered into its folder's `Samples/` and saved; a toast says it (and what is still missing) (R-COLLECT-1) |
| Song bar › File › Relink… | `project files --missing` (a read: a file may have gone since), then the Relink window over the song (R-COLLECT-1) |
| Relink › a row's Locate… · Search a Folder… · Done, Escape, Enter, the scrim | the host's file picker → `project relink "<file>" --to "<picked>"` · the host's folder picker → `project relink --folder "<dir>"` · the view's — a found row fades out where it is, the rest slide up, the card shrinks with them |
| A song opened with files missing | a toast: "N files are missing — File › Relink…" (once per song opened) |
| Song bar › View › Show Session / Show Arrangement | the view's — the session grid cross-fades into the lanes' place (R-LAUNCH-1) |
| Session › a slot · its right-click › Rename… · Delete Slot | `launch <sl>` (stopped: the transport starts, it plays at once) · cosmo's field → `set <sl>.name="…"` · `slot delete <sl>` |
| Session › an empty cell | a menu of the song's patterns (an instrument's column) or the strip's clips (an audio column) → `slot add <sc> <ch> --pattern <pt>` / `--clip <ac>` |
| Session › a scene's ▶ · its name, right-click › Rename… · Delete Scene · "+ Scene" | `launch <sc>` · `set <sc>.name="…"` · `scene delete <sc>` · `scene add` |
| Session › a column's ■ · Back to Arrangement | `launch stop <ch>` · `launch back` — a playing slot fills with its strip's colour (eased), its loop's progress along its foot; a queued one's outline pulses until it lands |
| Song bar › View › Show Video / Hide Video · the Video window's × | the view's — the Video window (R-VIDEO-1): the frame at the model's `video.time`, from the HOST's decoder (`App::onVideoFrame`), asked only when the time, the file or the box changes; "Before / After the picture", "No picture in this song" outside it; nothing sent |
| Lanes › the picture's row (between the ruler and the lanes) · its span dragged sideways | the pointer's while held, nothing sent; on release ONE `set <vd>.at=<beat>` (on the grid you see; before the song too) — R-VIDEO-1 |
| Export › With the video | greyed while the song has no picture; on: Format MP4 / MKV, the bit depth, quality and stems greyed; Export… → `render --out <f> --video …` |
| Keyboard: Tab / Shift+Tab · Enter / Space · ← → ↑ ↓ (Shift: fine) · Escape | the focus to the next / previous control (`App::accessibles`, a modal's alone) · the click it stands for (the line a click sends) · a value's step (a fader ±0.5 dB, a pan ±5 %, a parameter by its registry step, a combo's next choice — ONE line) · let go; when the focus is not held these keys are the keymap's (R-ACCESS-1) |
| A screen reader (AT-SPI): a control's click · increment / decrement | `App::activateNode` · `App::stepNode` — the keyboard's, so the line a click sends; the list it reads is `App::accessibles`, given by the window's host through ATK (`host/Accessibility.h`) when a screen reader asks, re-read every 200 ms and when the focus moves (R-ACCESS-1) |
| Settings › Interface › Language | `settings set language=auto\|en\|vi\|en-XA` — Automatic (the system's, when Solaris has it), then each language by its own name; the window dissolves to it (R-ACCESS-2) |
| Settings › Interface › UI scale · High contrast | `settings set uiScale=<75…200>` · `settings set highContrast=on\|off` — the window zooms to the scale and the tokens fade, both eased (R-ACCESS-1) |
| Song bar › File › Conflicts… · (opened on its own when a sync asks) | the Conflicts sheet (R-COLLAB-1): a row's Keep Mine / Take Theirs → `project sync --take mine\|theirs <node>`; Keep All Mine / Take All Theirs → `project sync --take mine\|theirs` (inert with nothing asked); Done, Escape, Enter close it. A toast says each sync (`sync.said`) |
| Song bar › the version chip (after the menus: "main", or the open version's name, " · frozen" when it is) | its menu: the versions as a tree under main (four spaces a level; " · open", " · frozen", " · does not stand") → `version open main\|<vr>` · New Version… → cosmo's field → `version new "<name>" [--base <open vr>] --open` (R-VER) |
| Song bar › the version chip, a version open › Freeze / Thaw · Rebase · Rename… · Delete Version | `version freeze\|thaw <vr>` · `version rebase <vr>` · cosmo's field → `set <vr>.name="<name>"` · `version delete <vr>` — the chip's label cross-fades, its width eases to it (the name and the transport sliding with it), its accent ring eases in while a version, not main, is open |
| Settings › a section in the rail | nothing — its page cross-fades in, the highlight slides (the view's, R-SET-5) |
| Settings › a combo box, then a row of its list | `settings set output=<id>` · `input=<id>` · `sampleRate=<hz>` · `bufferSize=<frames>` · `metronomeLevel=<dB>` · `auditionLevel=<dB>` · `newBpm=<bpm>` · `newSig=<n/d>` (R-SET-6) |
| Settings › a toggle (Metronome, Reduced motion) | `settings set metronome=on\|off` · `reducedMotion=on\|off` |
| Settings › × on a folder | `folder remove "<path>"` |
| Settings › Keyboard › a key chip, then a key · "+", then a key | listens ("Press a key…"), then `settings set "key.<action>=<its keys, that slot replaced or added>"` — refused naming the action that has it (the toast) (R-SET-4) |
| Settings › Keyboard › Backspace · Escape while listening | `settings set "key.<action>=<the rest>"` (`none` when it was the last) · nothing — it stops listening |
| Settings › Keyboard › Reset to defaults | `settings set key.<a>=default key.<b>=default …` — every changed action, ONE line |
| Settings › Add folder… | the host's folder picker → `folder add "<path>"` |
| Settings › Plugins › Add folder… · × on a folder | the host's folder picker → `plugins folder add "<path>"` · `plugins folder remove "<path>"` (R-VST-12) |
| Settings › Plugins › Scan now | the label cross-fades to "Scanning…"; once drawn whole, `plugins scan`; the line under says what it found and could not read (R-VST-12) |
| Song bar › Home | `project close` — behind cosmo's ConfirmDialog when unsaved (Save → `project save` then close) |
| Song bar › Play/Stop, Space | `transport play` / `transport stop --return` — back where the time bar was put (R-TIME-7) |
| Lanes › a track's header, clicked | the line R records (lit, eased) — then R is `transport record --strip <ch>` (R-REC-4) |
| Lanes › an input's track › the device combo | `settings set "port.<name>=<device>:0"` / `settings set "port.<name>="` (R-REC-3) |
| Lanes › a header's menu › Rename… | `set <ln>.name=<text>` — on a track, the strip is renamed (R-LANE-9) |
| Lanes › an input's track's menu › Delete Input | `strip delete <ch> --with-clips` (R-REC-3) |
| Mixer › a device chip, right-clicked › Open / Try Loading Again / Bypass / Remove Effect / Delete Instrument | its window / `device reload <dv>` / `set <dv>.bypass=…` / `device remove <dv>` / `strip delete <ch> --with-clips` (R-MIX-25) |
| Mixer › + Strip › Audio Input | `input add` (R-REC-3) |
| R (keymap `transport.record`) | `transport record` — with nothing armed the first input line is armed by it; recording: `transport stop`, the take lands on the line's lane (R-REC-4) |
| Browser › Instruments › Audio Input (double-click, or dropped on the lanes) | `input add` — a port, an audio line, its lane (R-REC-3) |
| Mixer › a strip's Out › New Output… › (the default device / a device) | `output add --from <ch> [--device <device>]` (R-DEV-10) |
| Mixer › the master's Out (its label: the device it plays on) › Device of <port>… › (a device / System default) | `settings set "port.<name>=<device>:0"` / `settings set "port.<name>="`; New Output… → `output add --from master [--device …]` (R-DEV-10) |
| Mixer › an audio line's menu › Input… › Device of <port>… | `settings set "port.<name>=<device>:0"` — the machine's inputs, listed as connected now (R-REC-3) |
| Settings › a page's segments (Devices, Engine, Metronome, Recording, Preview, Language & display, Files, Keyboard, Control surface) | titles only — every row under them is its `settings set` line as before; MIDI input is on the MIDI page (R-SET-7) |
| Ctrl+Space | stopped: as Space; playing: `transport stop` — the time bar stays where it was heard, for now: the next play starts there, and Space's stop after it goes back to where the time bar was put (R-TIME-8) |
| Song bar › the tempo dragged up/down (Shift: fine) · double-clicked | `set project.bpm=<n>` per step that moved it · the App's field → one `set project.bpm=<typed>` (R-UI-13) |
| Song bar › Save, Ctrl+S | `project save` |
| Enter | `transport seek 0` |
| Ctrl+Z · Ctrl+Shift+Z / Ctrl+Y | `undo` · `redo` — up the history tree / down its newest branch (R-HIST-1) |
| Edit › Show History Tree… | nothing — cosmo's history view opens over the model's `history[]` (R-HIST-3) |
| History tree › a node | `history jump <id>` — the view stays, its highlight travels to the node |
| History tree › the undo / redo key · Escape · drag · wheel | `undo` / `redo` · closes it · pans · pans a row a notch (the view's) |
| Browser › a tab | nothing — the list is the model's (`settings.folders`, `deviceTypes`, the song's clips) |
| Browser › a sample folder, a sub-folder, the row back up | `browse "<path>"` |
| Browser › Samples with no folders, a click | `devices list`, then the settings sheet |
| Pulsar (lab face) › a dial dragged · the cutoff slider · a macro's bar | `set <dv>.<param>=<value>` a step (R-UI-36) |
| Pulsar › a source dropped on a control · its right-click › Modulate by … | `set <dv>.modK.source="<source>" <dv>.modK.dest=<param> <dv>.modK.amount=0.4` (an LFO 0.2) — the first free route |
| Pulsar › 06 Control › a source's bar · its × · the equation (clicked, typed) | `set <dv>.modK.amount=…` · `set <dv>.modK.source=none …dest=none …amount=0` · every route of that control in ONE `set` line |
| Pulsar › + Add macro · + Add effect › a name · a rack row's switch · its × · a row dragged | `set <dv>.macro.count=N` · `set <dv>.<slot>.rack=on <dv>.<slot>.on=on <dv>.<slot>.place=N` · `set <dv>.<slot>.on=…` · `…on=off …rack=off` · `set <dv>.<slot>.place=…` for each slot that moved |
| Pulsar › a macro's name tapped, typed | `device label <dv> macro.N "<name>"` (R-INST-19; no name takes it away) |
| Pulsar › an LFO's screen (pressed, a point dragged, double-click) · its sync slider | `set <dv>.lfoN.shape=custom …points=… …pKx= …pKy=` · `set <dv>.lfoN.sync=<choice>` |
| Browser › a sample dragged onto a Pulsar oscillator (its window) | `device table <dv> <osc1\|osc2> --src "<file>"` — the oscillator under the pointer, the first when over the rest of the window (R-UI-35) |
| Pulsar › an oscillator's wave: a step, or its name → the list | `set <dv>.<osc>.wave=<choice>` (shapes, then tables; R-UI-35) |
| Browser › a sample dragged onto the lanes | `clip add --src "<file>" --at <beat> --lane <ln\|new>` — `<beat>` on the lanes' snap step; below the last lane: `--lane new`, a new one (said explicitly since R-SVC-8: with no `--lane` a clip joins its strip's lane — a used sample would have landed on its old row) |
| Browser › an instrument dragged onto the lanes | `clip add --instrument <type> --at <beat> --length 4 --lane <ln\|new>` — ONE line (R-BROWSE-3); onto another instrument's track: `--lane new` (R-LANE-3), as for a sample |
| Browser › a double-click | the same, at the playhead |
| Browser › an effect dragged onto the lanes | nothing; a notice (effects go on a strip — U3) |
| Lanes › a clip dragged | `clip move <ac> [--at <beat>] [--lane <ln>]` on release (on the snap step; between lanes only) |
| Lanes › a ruler click | `transport seek <beat>` — on the grid you see: the finest level with room, named in the ruler's corner ("Snap 1/8"); at the deepest zoom ("Off") the exact tick (R-TIME-5, R-UI-10) |
| Lanes › a double-click on an instrument's track where no clip is · its right-click › New MIDI Clip | `clip add --lane <ln> --at <beat on the snap step> --length <a bar>` — a MIDI clip of a new pattern, through the track's instrument (R-CLIP-6) |
| Lanes › a clip's right edge dragged | `set <ac>.length=<beats>` ONCE on release, the end on the snap step and never shorter than a step; the length is the pointer's while held, a shell's eases (R-CLIP-7) |
| Browser › Song › New MIDI · a MIDI row double-clicked · its menu | `pattern new --name "MIDI <n>"` · its piano roll · Rename… (`set <pt>.name=`) / Piano Roll / Duplicate (`pattern duplicate`) / Copy ID / Delete (`pattern delete`) (R-BROWSE-4) |
| Browser › Song › a MIDI row dragged onto the lanes | onto a track: `clip add --pattern <pt> --lane <ln> --at <beat>`; elsewhere: `… --strip <its newest clip's strip> --at <beat> --lane <ln\|new>`; unplayed, off a track: a notice, nothing sent (R-BROWSE-4) |
| Lanes › a lane header, right-click | Track of ▸ (the instrument strips) → `set <ln>.strip=<ch>` · Plain Lane → `set <ln>.strip=none` · Copy ID — a track names its instrument under its name, the line fading in and out (R-LANE-3) |
| Lanes › a clip dragged onto an instrument's track | `clip move <ac> --lane <ln>` — the service re-routes a note clip to that instrument (its colour eases); audio is refused there and eases home (R-LANE-3) |
| Lanes › Shift-drag on the ruler · a click inside the loop's brace | `transport loop <from> <to>` on release (both on the snap step) · `transport loop off` |
| Lanes › the ruler dragged (anywhere but the brace) | `transport seek <beat>` at each new line of the snap step while held — the playhead is the pointer's — and once more where let go if it moved on (R-TIME-6) |
| Lanes › a group's chevron (on an open group's first lane, or its folded row) | `set <lg>.folded=on\|off` — the chevron turns, the lanes fold into one row, eased (R-ARR-3) |
| Lanes › a clip dragged on a folded group's row | `clips move "<ac> …" --by <beats>` on release — every clip of the group, carried with the pointer (R-ARR-3) |
| Lanes › a lane header right-clicked · a folded row's header right-clicked | … New group → `lane group <ln> --name "Group <n>"` · Into group… → `set <ln>.group=<lg>` · Leave group → `set <ln>.group=none` · Fold group · Ungroup → `lane ungroup <lg>` · — · Open group → `set <lg>.folded=off` · Rename group… → `set <lg>.name=<n>` · Ungroup · Copy ID |
| Mixer › a strip's R (audio and instrument strips) | `strip arm <ch>` · `strip arm none` when armed · an audio line with no input: "Arm with <port>" → `strip arm <ch> --input <port>`, or "Add an input port (In)" → `port add In --dir in` (R-REC-1) |
| Mixer › an audio line's menu › Input… · Monitor… | `set <ch>.input=<port>\|none` · `port add "<name>" --dir in` (named in cosmo's field) · `set <ch>.monitor=auto\|on\|off` (R-REC-1) |
| Lanes › a clip with takes, right-clicked › Show takes · Hide takes | nothing — the view's: a row per take under its lane (R-REC-2) |
| Lanes › an audio clip's fade handle (the square under its name at either end) dragged · its gain line dragged up/down | `set <ac>.fadeIn=<beats>` / `.fadeOut=<beats>` · `set <ac>.gain=<dB>` — ONE line when let go, the drawing the pointer's while held; the line is the amplitude, 0 dB a quarter up, +12 at the top (R-EDIT-1) |
| Lanes › an audio clip, right-clicked › Split at the time bar · Reverse / Play forwards · Consolidate (N clips) · Slice ▸ Every bar / beat / half beat · At its hits · To a kit, a slice a beat | `clip split <ac> --at <time bar>` · `set <ac>.reverse=true\|false` · `clip consolidate <ac> …` (the clips it runs into on its lane through its strip, touching or overlapping) · `clip slice <ac> --every <b>` · `--transients` · `--every 1 --kit` (R-EDIT-1; no Slice on a loop, no At its hits on a comped clip) |
| Lanes › an audio clip, right-clicked › Separate harmonic / percussive · To MIDI · Detect chords | `clip separate <ac>` · `clip to-midi <ac>` · `chords detect <ac>` (R-ASSIST-1: the DSP library listens to what it plays, raw) |
| Ctrl+E (keymap `lanes.split`) · Edit › Split Clip at the Time Bar | `clip split <the clip clicked last> --at <time bar>` (R-EDIT-1) |
| Ruler band › a tempo flag dragged · clicked · right-clicked › Tempo… · Glide into it / Step to it · Delete tempo change · Copy ID | `tempo move <tp> --at <b>` (when let go) · `transport seek <b>` · `tempo move <tp> --bpm <typed>` · `tempo move <tp> --ramp true\|false` · `tempo delete <tp>` (R-TEMPO-1) |
| Ruler › right-clicked › Tempo change here… | `tempo add --at <b> --bpm <typed>` (R-TEMPO-1) |
| Browser › Presets tab › an instrument's preset dragged onto the lanes (or double-clicked) | `clip add --instrument <type> --preset <name> --at <b> --length 4 [--lane …]` (R-PRESET-1) |
| Device window › Presets › a preset · Save as preset… | `preset load <dv> "<name>"` · `preset save <dv> "<typed>"` (R-PRESET-1) |
| Device window of a plugin › Editor (where Presets stands; lit while its window is open) | `device editor <dv>` · open: `device editor <dv> --close` (R-VST-6, N26) |
| Device window of a plugin, offline › the band under the header › Reload | `device reload <dv>` (R-VST-6) |
| A number's right-click (a fader, a pan, a send, the master, a device row or knob) › Learn MIDI CC · Forget CC <n> | `map learn <address>` · `map remove <n>` (R-CTRL-1) |
| Song bar › the MIDI learn pill (while a learn waits) | `map learn --cancel` (R-CTRL-1) |
| Settings › MIDI › a mapping's × | `map remove <cc>` (R-CTRL-1) |
| Settings › MIDI › a device's "Name it midi1" · "+ Port" › what feeds it | `midi add midi<N> --from "<device>"` · `midi add midi<N> [--from <device\|port>]` (R-MIDI-4; `MidiPortsView`) |
| Settings › MIDI › a port: its name · what feeds it · − + · keys · channel · On · × | `midi set <name> --name` · `--from <list\|none>` · `--transpose` · `midi learn <name>` / `--cancel`, `midi set --low --high` · `--channel` · `--on` · `midi remove` (R-MIDI-4) |
| Settings › MIDI › a port's piano: dragged across · an end dragged · double-clicked · a key played on the keyboard | `midi set <name> --low <k> --high <k>` on release · the same · `--low 0 --high 127` · nothing sent, the key lights with its name (R-MIDI-4) |
| Settings › MIDI, while looked at | `midi devices` every two seconds: a keyboard plugged in shows (R-MIDI-4) |
| An instrument's track header or strip, right-click › MIDI Input… | `set <ch>.midi=<port>\|none` (R-MIDI-5; `MidiMenu.h`); its header then names the port before the instrument |
| Song bar › View › Live Acoustic | the view's — the player's screen (R-LIVE-4, `LiveView`); `solaris --live <song>` opens in it |
| Live › a pad, or keys 1 … 6 | `macro run <mc>` as the finger lands (on release where the pads scroll) |
| Live › a dial dragged · Mute · Panic | `set <kn>.value=<v>` (at most one every 33 ms, the last on release) · `set <ch>.mute=` · `midi panic` |
| Live › a line's name | the view's — the line opened to all its numbers |
| Live › a number right-clicked or held | the shared menu; Unpin from Live |
| Live › Agent · Monitor (again: folded) · the mode chip › Edit | the view's |
| Live › Agent › a suggested sentence | `assist send` |
| Any number's menu › Pin to Live / Unpin from Live | `pin add <address>` · `pin delete <address>` (R-LIVE-5) |
| Song bar › View › Show Macro Knobs / Hide Macro Knobs | the view's — the Macro Knobs window (R-CTRL-4, `KnobPanel`) |
| Macro Knobs window › "+ Knob" · a knob's MIDI chip · its name · × | `knob add --learn` · `knob learn <kn>`, again `knob learn --cancel` · `knob set <kn> --name` · `knob delete <kn> --unbind` (what it moved stays where it is) |
| Macro Knobs window › a dial dragged · right-clicked | `set <kn>.value=<v>` (at most one every 33 ms, the last where it was let go) · the shared menu, and `knob set <kn> --cc none` |
| Macro Knobs window › "+ Destination…" · an end of a range · a destination's × | `knob link <kn> <address>` · `knob link <kn> <address> --from\|--to <v>` (a formula of the user's own: `set <address>="=…"`) · `knob unlink <kn> <address>` |
| Any number's menu › Macro Knob… (R-CTRL-4) | `knob link <kn> <address>` · `knob add --link <address>` · `knob unlink <kn> <address>` |
| Song bar › View › Show Macros / Hide Macros | the view's — the Macros window (R-CTRL-3, `MacroPanel`) |
| Macros window › "+ Macro" · a macro's trigger | `macro add --learn` · `macro learn <mc>`, again `macro learn --cancel` |
| Macros window › its name · ▶ · On · × | `macro set <mc> --name` · `macro run <mc>` · `macro set <mc> --on` · `macro delete <mc>` |
| Macros window › "+ Do…" · Record / Stop recording | `macro set <mc> --do "<lines>" [--again "<lines>"]` (a channel turned on goes off at the next press) · `macro record <mc>` / `--stop` |
| Settings › MIDI › Control surface · Surface port | `settings set surface=none\|mcu\|hui` · `settings set "surfacePort=<port>"` (R-CTRL-2) |
| Home › From template… · File › New from Template… › a template | the host asks where, then `project new <path> --template <name>` (R-PRESET-2) |
| File › Save as Template… | `template save "<typed>"` (R-PRESET-2) |
| Browser › Samples › Search samples… (typed) · Favourites · the search's first row | `browse --search <text>` · `browse --favourites` · nothing — back to the folders (R-PRESET-3) |
| Browser › a sound's star · right-click › Tag… · Remove tag · <tag> · Favourite / Not a favourite | `sample favourite <file> on\|off` · `sample tag <file> <typed>` · `sample untag <file> <tag>` · `sample favourite …` (R-PRESET-3) |
| Song bar › the tempo dragged / typed (with tempo changes) | the change in effect at the time bar: `tempo move <tp> --bpm <v>`, or `set project.bpm=<v>` before the first (R-TEMPO-1) |
| Lanes › an audio clip, right-clicked › Warp to the song's tempo / Unwarp · Tempo… (typed) · Pitch ▸ +12 … −12 | `set <ac>.warp=true\|false` (on with no tempo: heard first, refused when none is) · `set <ac>.bpm=<typed>` · `set <ac>.pitch=<n>`; the clip's tag "60 bpm · +7 st" cross-fades (R-WARP-1) |
| Lanes › a take's row › dragged across · double-clicked | `clip comp <ac> --take <k> --from <b> --to <b>` on release · `clip comp <ac> --take <k>` (the whole clip) |
| Lanes › the ruler right-clicked › Punch the loop's span · Punch off | `transport punch <loop from> <loop to>` · `transport punch off` — a red line atop the bars (R-REC-1) |
| Lanes › the ruler's top band › a marker's flag clicked · double-clicked · dragged | `transport seek <mk>` · `transport loop <mk>` · `marker move <mk> --at <b>` on release (R-ARR-1) |
| Lanes › a marker's flag right-clicked · the ruler right-clicked elsewhere | Loop its section · Rename… → `marker rename <mk> "<name>"` · Delete marker → `marker delete <mk>` · Copy ID · Add marker here → `marker add "Marker <n>" --at <b>` · Insert a bar here → `time insert --at <bar> --length <a bar>` · Delete this bar → `time delete --from <bar> --to <bar + a bar>` · Delete the loop's time (with a loop) → `time delete --from <loop> --to <loop end>` (R-ARR-2) · Detect chords → `chords detect` (the whole song's mix) · Clear chords (while it has some) → `chords clear` (R-ASSIST-1) |
| Lanes › the chords' band (at the ruler's foot, there while the song has chords) | nothing on a click; right-clicked, the ruler's menu above (R-ASSIST-1) — the band eases in and out, the lanes slide under it, each chord fades and eases |
| Lanes › the loop's brace dragged by its body · by an end (the lower half of the ruler's bars) | `transport loop <from> <to>` ONCE on release: moved with its length kept · resized, never past the other end (R-TIME-6) |
| Lanes › a click on a clip · on empty space · Shift+click or Ctrl+click on a clip | nothing — the selection is the view's: that clip alone · none · it added or taken out (R-CLIP-11; U4 links it to the strip) |
| Lanes › a drag from empty space · Ctrl+drag anywhere (on a clip too) · either with Shift | nothing — a box: every clip it touches selected, lit as it reaches them; let go, it fades · added to the selection (R-CLIP-11) |
| Lanes › a clip of a selection of several dragged · with Shift held when let go | `clips move "<ac> …" --by <beats>` · `clips duplicate "<ac> …" --by <beats>` — the selection carried, the pointer's; the copies selected (R-CLIP-11) |
| Lanes › Delete / Backspace with clips selected | `clip delete <ac>` · several: `clips delete "<ac> …"` (R-CLIP-11) |
| Lanes › Ctrl+D with clips selected | `clip duplicate <ac>` (a note clip's copy is linked) · several: `clips duplicate "<ac> …"` — after them; the copies selected (R-CLIP-11) |
| Pointer over a resize grip (a clip's end, the loop brace's ends, a note's end, the pattern's end · the dock's top edge, a velocity bar · a window's corner) | nothing — the cursor is ↔ · ↕ · ⤡ there and while it is held (`App::cursor`, R-UI-14) |
| Lanes › a clip dragged with Shift held when let go | `clip duplicate <ac> --at <beat> [--lane <ln>]` — the original stays; a "+" on the copy while Shift is held (R-CLIP-9) |
| Lanes › Ctrl+C · Ctrl+V (Edit › Copy Clip · Paste Clip) | nothing (the window keeps the clip; a toast) · `clip duplicate <ac> --at <the time bar>` — again, the time bar unmoved: right after the last copy (R-CLIP-10) · several: `clips duplicate "<ac> …" --by <the time bar − the earliest>`, their spacing kept (R-CLIP-11) |
| Lanes › Ctrl+wheel · wheel · Shift+wheel | nothing — zoom about the pointer (×1.25 a notch, 0.004–637 px a beat, R-UI-33: no floor; the scroll derived every frame from the eased zoom, the beat under the pointer held; the grid's levels and the ruler's bar numbers thin themselves far out), scroll, scroll sideways (the view's) |
| Lanes › a track's header clicked | nothing — its strip's card shown in the dock: the dock opened, its page, scrolled into view, ringed in the accent a moment (R-LANE-8; `MixerDock::focusStrip`, `focusAmount`) — and an instrument's window (R-LANE-5) |
| Lanes › the ruler scrubbed to an edge · playing past 85 % | `transport seek <beat>` as the view slides (deeper, faster) · nothing — the view slides, eased, to put the playhead at 20 % (R-TIME-9; `Timeline::edgeSlide`) |
| Lanes › an audio clip | its waveform (R-UI-34): the host's `filePeaks` (the service's, 200 a second per file), a couple of files a frame, faded in; `Timeline::waveAmount(src)` |
| Mixer › a strip's card right-clicked › Mute / Solo | `set <ch>.mute=true|false` · `set <ch>.solo=true|false` — first in every strip's menu, a bus's too (R-MIX-22) |
| Export / Render card while rendering | no line — the service's progress: bar filled to the fraction, stage %, song time, elapsed, left, file k of n (R-RENDER-5) |
| Lanes › a selected clip's right edge dragged (2+ selected) | `set <a>.length=… <b>.length=…` — each by the same beats, one line (R-CLIP-13) |
| Lanes › a selected audio clip's fade handle dragged (2+ selected) | `set <a>.fadeIn=… <b>.fadeIn=…` (or fadeOut) — the same fade on each, one line (R-CLIP-14) |
| Mixer S / a track header's S right-clicked, anything soloed | `set <a>.solo=false <b>.solo=false …` — every soloed strip, one line; nothing soloed → the menu (R-MIX-23) |
| Dock › a mixer tab · the chevron · its top edge dragged · a fold header | nothing — the page shown, the dock folded or sized, a group folded (the view's) |
| Dock › "+" in the tabs | `mixer add` |
| Dock › an effect's chip dragged up or down its card (never the generator) | `device move <dv> --to <index>` once let go — the chip the pointer's, the others making room, eased; past the effects shown, to the rack's end (R-FX-5a) |
| Dock › a mixer tab, right-click | Rename… → `set <mx>.name="…"` · Copy ID → the host's clipboard · Delete mixer → `mixer delete <mx>` |
| Dock › a fader dragged (each step) · double-click | `set <ch>.gain=<dB>` (master: `set project.masterGain=<dB>`) · `…=0` |
| Dock › pan dragged · double-click | `set <ch>.pan=<−1…1>` · `…=0` |
| Dock › M · S | `set <ch>.mute=true\|false` · `set <ch>.solo=true\|false` |
| Dock › "→ out" | a menu of `strips[].targets` → `route <ch> --to <target>` |
| Dock › "+ Effect" | a menu of the registry's effects → `device add <ch\|master> --type <t>` |
| Dock › "+N more" chip | a menu of the rest of the rack, each opening its window |
| Dock › a send · dragged sideways | Pre/Post-fader → `set <sd>.pre=…` · Make it the main output → `route` then `send delete` · Remove → `send delete <sd>` · `set <sd>.gain=<dB>` |
| Dock › a strip, right-click (not on a number) | Rename… → `set <ch>.name="…"` · Copy ID · Move its clips to ▸ (the strips of its kind) → `strip relink <ch> --to <ch2>` · Delete strip → `strip delete <ch>` |
| Dock › a strip, right-click › Sidechain to ▸ (its `keyTargets`) | `send add <ch> --to <ch2> --sidechain` — shown "key <target>" in amber |
| Dock › "+ Line" (after a page's last card) | Audio line · Bus · VCA · each instrument → `strip add --kind audio\|bus\|vca\|instrument [--instrument <type>] --mixer <mx>`; each scanned instrument plugin → `strip add --kind instrument --plugin <id> --mixer <mx>` (R-VST-6) |
| Browser › Instruments › a scanned plugin's row (its maker beside it) dropped on the lanes · double-clicked | `clip add --plugin <id> --at <b> --length 4 [--lane …]` (R-VST-6); its effects listed under Effects |
| Dock › a strip, right-click › VCA ▸ (the song's VCAs; None when it follows one) | `set <ch>.vca=<vca>\|none` (R-MIX-19) — then "VCA <name> <dB>" over its fader, faded in, its dB easing as the VCA moves (sliding right beside a bound gain's tag) |
| Dock › a VCA's card (R-MIX-19) | "VCA · moves N", its members named where a rack would be; a fader (`set <vca>.gain=…`), M and S — no meter, pan, sends or route (none to press); its menu offers no Freeze, Bounce or VCA |
| Dock › a strip, right-click › Invert Phase (" · on" when on) | `set <ch>.phase=on\|off` (R-MIX-20) — then a "Ø" in the accent at the right of its card's sub line, faded in |
| Dock › a strip, right-click › Width ▸ (0 % (mono) · 50 · 100 · 150 · 200, " · now" on the current) | `set <ch>.width=<0…200>` — off 100 its card reads "<w>%" beside the Ø, faded in; the sub text ellipsizes to leave room |
| Dock › a bus, right-click › Solo-safe (" · on" when on; buses only) | `set <bus>.soloSafe=true\|false` — its S gets a ring, eased in: a solo elsewhere no longer silences it |
| Dock › the master's "Mono" pill (where a pan would be) | `transport mono on\|off` — the whole mix folded to mono at the output, a check, not an edit; the pill eases to the accent while on |
| Matrix › an open cell · double-click · a send cell · dragged up/down | `send add <ch> --to <col>` · `route <ch> --to <col>` · its menu (as a send) · `set <sd>.gain=<dB>` — the columns are the model's `matrix.columns` (every strip a route may reach, master, out ports — the same `matrix print` prints); a send cell reads its dB, `P` pre-fader, `K` a sidechain key |
| Dock › a fader · a pan · a send's level (card or matrix cell) · the master fader, right-click | the PARAMETER menu (`ParamMenu`, R-MIX-16) on `<ch>.gain` · `<ch>.pan` · `<sd>.gain` · `project.masterGain`: Create Automation → `auto create <address>` · Formula… → cosmo's field → `set <address>="=<typed>"` · Clear Binding → `bind clear <address>` · Reset to Default → `set <address>=0` · Copy Address · Copy Value · Copy as Formula → the host's clipboard |
| Dock › a device chip · an instrument strip's name, double-click | its WINDOW opens or comes forward (the view's) |
| Device window › a slider · a choice (left/right half) · double-click a slider | `set <dv>.<param>=<value in its unit>` · `set <dv>.<param>=<name>` · the registry default — an EFFECT's list |
| Instrument window (its analog face, R-UI-12) › a knob dragged up/down (Shift: 5× finer) · double-clicked · right-clicked | `set <dv>.<param>=<value>` at each step that moved it · the registry default · the parameter's menu (R-WIN-3); a bound knob names its binding and takes no drag |
| Pulsar's window (the Hardware skin, R-UI-19) › every knob and key | the SAME lines as the row above — the skin changes the drawing, the insets (`sideInset`, `topInset`) and the metrics (`dial()`, `cellW()`, `cellH()`), never a gesture; a rack slot's key: `set <dv>.<slot>.on=on` |
| Instrument window › a switch's key | `set <dv>.<param>=<choice>` — its light slides there; a screen morphs through the shapes between |
| Device window › a row, right-click › Create Automation · Formula… · Clear Binding · Reset to Default · Copy Address · Copy Value · Copy as Formula | `auto create <dv>.<param>` · cosmo's field → `set <dv>.<param>="=<typed>"` · `bind clear <dv>.<param>` · `set <dv>.<param>=<default>` · the host's clipboard (`dv_1.filter.cutoff` · `900 Hz` · `=dv_1.filter.cutoff`; a choice: no binding items, no "as Formula") — the SAME menu as the dock's numbers (`ParamMenu`) |
| Device window › On/Bypassed · Remove | `set <dv>.bypass=…` · `device remove <dv>` |
| Device window (a sampler, a convolution reverb) › a browser sample dropped on it | `set <dv>.sample="<file>"` — ONE line; the window lights while it hovers (any type that takes a sample: its response, for the reverb) |
| Device window (a device that measures — the tuner) › its band under the header | nothing sent: drawn from `devices[].readings` (R-FX-17) — the note large (26 px, a display), a needle across −50 … +50 cents easing to each reading (`kCatchUpMs`; greener the nearer the centre, from the eased value), the rest small; no pitch: a dash, the needle home and faded. The rows below it (`readingsH`, `needleCents`, `pitchedAmount`) |
| Device window (an instrument) › Piano Roll | its strip's pattern's roll (a menu when several); none yet → `clip add --strip <ch>`, then its roll |
| Browser › a click on a sample · on the one being heard | `audition "<file>"` · `audition stop` (a double-click still places it) |
| Settings › Playback › Preview level | `settings set auditionLevel=<dB>` |
| Lanes › a note clip double-clicked | its pattern's piano-roll WINDOW (the view's) |
| Lanes › a clip, right-click | Play through ▸ (the strips of its kind) → `clip move <ac> --strip <ch>` · Piano Roll (a note clip) · Duplicate → `clip duplicate <ac>` · Copy ID → the host's clipboard · Delete → `clip delete <ac>` |
| Piano roll › a click on empty grid · a note dragged (on release) · its right edge dragged | `note add <pt> --pitch <p> --at <cell> --length <last>` · `note move <pt> --pitch <p> --at <b> --to-pitch <p2> --to-at <b2>` · `note move … --length <b>` |
| Piano roll › a velocity stem dragged · a note double-/right-clicked · the end dragged | `note move … --vel <v>` · `note delete <pt> --pitch <p> --at <b>` · `set <pt>.length=<b>` |
| Piano roll › a note added · pressed · dragged into a new row · a key pressed or swept · a Steps cell on | beside the edit's own line: `note preview <ch> <pitch> --vel <v> --length <b>` through the clip's track — never in undo (R-ROLL-7) |
| Piano roll › a click on a note · Shift+click · Ctrl+drag anywhere on the grid (even from a note) · Ctrl+A · Escape | the selection — the view's (R-ROLL-8) |
| Piano roll › the selection dragged · ↑/↓ (Shift: octave) · ←/→ | `notes move <pt> "<pitch@beat> …" --by <beats> --semi <n>` — ONE line |
| Piano roll › a note — or a note of the selection — dragged with Shift held when let go | `notes add <pt> "<pitch@beat:len:vel[:chance]> …"` — copies, the originals staying; the originals shown and a "+" while Shift is held, eased; the copies selected (R-ROLL-12) |
| Piano roll › Alt+wheel over the grid or the lane (the selection, else the note or stem under the pointer) | ONE line once the wheel rests (400 ms) or the next gesture: Vel `notes set <pt> "…" --vel-by <4·notches>` · Chance `… --chance-by <0.05·notches>` · Bend / Mod `expr set <pt> "<beat>:<value> …" --lane bend\|mod` — the lane moved under the notes only (R-ROLL-13) |
| Piano roll › a click on empty grid, after a note was pressed | `note add <pt> --pitch <p> --at <b> --length <its length> [--vel <its velocity>] [--chance <its chance>]` — like the note last pressed (R-ROLL-14) |
| Piano roll › Delete/Backspace · Ctrl+D · Ctrl+C then Ctrl+V (any roll) | `notes delete <pt> "…"` · `notes add <pt> "<pitch@beat:len:vel> …"` (a copy after the selection) · the shared clipboard, then `notes add` at the same beats — in another clip's roll too: a roll just opened, or pressed anywhere in its window, has the keys (D-25) |
| Piano roll › ▶ (■ while its clip plays; R-ROLL-6 amended 2026-12-03: NOT looped — add ` --loop` when the loop key beside ▶ is lit) · Space with a roll in front that has the keys (last opened or pressed in), stopped | `transport play --clip <ac>` (the clip it was opened from, else the pattern's first) · `transport stop --return` (R-TIME-7); Space stops whatever plays (R-ROLL-6); after a click on the lanes Space is the song's `transport play` (R-ROLL-6 amended) |
| Settings › Audio › CPU limit (25 / 50 / 75 / 100 %) · Engine threads (Auto, 1 … 16) | `settings set cpuPercent=<n>` · `settings set threads=<auto|n>` (R-PERF-4) |
| Mixer dock › the wheel over a page, plain or Shift | its strips sideways (R-MIX-21); nothing scrolls down — a card is the dock's height |
| Timeline › a clip's LEFT edge dragged | `clip trim <ac> --start <beats>` at the release (R-CLIP-12); a point at an automation clip's start is still the curve's |
| File › Export… › Range | `render … --from <beats> --to <beats>` — the loop region or a marker's section (R-EXPORT-2) |
| Entangle's window › a knob dragged · double-clicked · right-clicked · a handle on the field dragged (pre-delay, decay, bass across; damping, low cut, high cut up/down) | `set <dv>.size=…` (one line a step; likewise diffusion, width, modulation, dry, wet) · `set <dv>.<param>=<default>` · the parameter menu · `set <dv>.predelay=…` / `.decay=…` / `.bass=…` / `.damping=…` / `.lowcut=…` / `.highcut=…` (R-UI-31). Test hooks: `DevicePanel::entangle()`, `EntangleEditor::knobRect / fieldRect / handlePoint / shown / rt60 / fieldRevision`. |
| Grand's window › a dial (Tone, Dynamics, Sustain, Resonance, Pedal, Volume) dragged · double-clicked · right-clicked · Details / Close · a row of the sheet dragged · a microphone dragged · a key pressed · let go | `set <dv>.hammer.hardness=…` (likewise `dynamics`, `string.sustain`, `board.resonance`, `pedal.sustain`, `volume`; at most one line a frame) · `set <dv>.<param>=<default>` · the parameter menu · nothing sent (the sheet slides) · `set <dv>.<param>=…` · `set <dv>.mic.lalong=… <dv>.mic.lacross=…` (one line; the right one `.ralong` / `.racross`) · `note preview <strip> <key> --vel <v> --length 16` · `note release <strip>` (R-UI-38). Test hooks: `DevicePanel::grand()`, `GrandEditor::dialRect / detailsRect / sheetRect / rowRect / micPoint / keyPoint / hammerPoint / sheetOpen / shown / stringLit / stringAnswers / damperLift / readout`. |
| Files dragged in from the file manager › let go over the lanes · anywhere else in the song view | `clip add --src <path> --at <beat> --lane <lane or new>` a file (`.mid`: `pattern import`) · the same at the playhead on a new lane (R-BROWSE-5) |
| Aether's window › Realtime / Full clicked · a tile clicked · the on/off switch · a knob (Threshold, Attack, Hold, Release), a slider (Look-ahead, Range) or the Amount fader dragged · double-clicked · right-clicked | `set dv.mode=0|1` · (the Gate's panel; an unbuilt tile does nothing) · `set dv.gate.on=0|1` · `set dv.gate.<control>=<v>` (at most one a frame while dragged; Look-ahead takes no drag in Realtime) · `set` to the default · the parameter menu |
| Aether › Tune's tile · key or scale ◀ ▶ (the left half back, the right half on; wraps) · a note key clicked · Voice / Tracking buttons · Keep formant · its knobs and sliders | (Tune's panel, fading in) · `set dv.tune.key=<0…11>` / `set dv.tune.scale=<0…9>` · ONE `set dv.tune.scale=9 dv.tune.note1=… … dv.tune.note11=…` (the key's own note takes no click) · `set dv.tune.range=<0…3>` / `set dv.tune.tracking=0|1` (no click in Realtime) · `set dv.tune.formant=0|1` · `set dv.tune.<control>=<v>` |
| Aether › De-ess's tile · split / wide · Listen · its knobs, Look-ahead, the Amount fader | (De-ess's panel, fading in) · `set dv.deess.band=0|1` · `set dv.deess.listen=0|1` · `set dv.deess.<control>=<v>` (Look-ahead takes no drag in Realtime). Playing, the picture's cut is the reading `deess.reduction` (`AetherEditor::deessCut()`) |
| Aether › the EQ's tile · a slope · Linear phase · a gain fader or a frequency knob, the Amount fader | (the EQ's panel, fading in) · `set dv.eq.slope=0|1|2` · `set dv.eq.linear=0|1` (no click in Realtime) · `set dv.eq.<control>=<v>`. The curve is `AetherEditor::eqCurveDb(hz)` |
| Aether › Compress's tile · a style · Threshold, Ratio, Attack, Release, Makeup · Knee, Mix, Look-ahead sliders, the Amount fader | (Compress's panel, fading in) · `set dv.comp.style=0|1|2` · `set dv.comp.<control>=<v>` (Look-ahead: nothing in Realtime). The curve is `AetherEditor::compCurveDb(dB)`; playing, `compLevel()` and `compCut()` move |
| Aether › Warmth's tile · a type · an oversampling · Drive · Tone and Mix sliders, the Amount fader | (Warmth's panel, fading in) · `set dv.warm.type=0|1|2` · `set dv.warm.oversampling=0|1|2` (no click in Realtime) · `set dv.warm.<control>=<v>`. The curve is `AetherEditor::warmCurve(x)` |
| Aether › Chorus's tile · voices · Rate · Depth · Delay time · Low cut · Width slider, the Send fader | (Chorus's panel, fading in) · `set dv.chorus.voices=0|1|2` (2, 4, 6 voices) · `set dv.chorus.<control>=<v>`. How late copy i is: `AetherEditor::chorusDelayMs(i, s)` |
| Aether › Harmony's tile · "+ Add voice" · a voice's dot, ◀ interval ▶ (or dragged), level, pan, detune, × · Humanize, Timing, Formant, Low cut, Width, Keep formant, the Send fader | (Harmony's panel, fading in) · one `set` of `dv.harmony.on=1` (if off) and `dv.harmony.vN.on/interval/level/pan/detune` · `set dv.harmony.vN.on=1|2` (sings, muted) · `set dv.harmony.vN.<control>=<v>` · × one `set` moving the later voices up · `set dv.harmony.<control>=<v>` |
| Aether › Delay's tile · Tempo sync · a note · Free time · Feedback, Ping-pong, Duck, Low cut, High cut, Width, the Send fader | (Delay's panel, fading in) · `set dv.delay.sync=0|1` · `set dv.delay.note=<0…5>` (with `dv.delay.sync=1` if it was off) · `set dv.delay.sync=0 dv.delay.time=<ms>` · `set dv.delay.<control>=<v>` |
| Aether › Reverb's tile · a type · Quality (Full only) · Size, Decay, Pre-delay, Duck, Low cut, High cut, Width, the Send fader | (Reverb's panel, fading in) · `set dv.reverb.type=<0…3>` · `set dv.reverb.quality=0|1` · `set dv.reverb.<control>=<v>` |
| Venturi's window › a number (Threshold, Ratio, Knee) or a knob (Attack, Release, Makeup, Mix) or SC high-pass dragged · double-clicked · right-clicked · a handle on the curve dragged · a switch clicked | `set <dv>.threshold=…` (one line a step; likewise every parameter) · `set <dv>.<param>=<default>` · the parameter menu · `set <dv>.threshold=…` / `.knee=…` / `.ratio=…` · `set <dv>.auto=0/1` / `.sidechain=` / `.detector=` (R-UI-32). Test hooks: `DevicePanel::venturi()`, `VenturiEditor::numberRect / plotRect / handlePoint / knobRect / scRect / switchRect / shown / scLit / switchLit`. |
| Prism's window › the plot double-clicked · a dot dragged · the wheel on a dot · the right button on a dot · Hears · Shape · IIR \| FIR · Remove | `set <dv>.bandN.on=1 <dv>.bandN.shape=0 <dv>.bandN.freq=… <dv>.bandN.gain=… <dv>.bandN.q=1 <dv>.bandN.hears=0` (ONE line, N the first band off) · `set <dv>.bandN.freq=… <dv>.bandN.gain=…` (a line a step; the gain by the pointer's travel) · `set <dv>.bandN.q=…` · `set <dv>.bandN.on=0` · `set <dv>.bandN.hears=0\|1\|2` · `set <dv>.bandN.shape=0…5` · `set <dv>.mode=0\|1` · `set <dv>.bandN.on=0` (R-UI-29). A VALUE right-clicked (frequency, gain, Q, hears, shape, an address row, the mode): the parameter menu — `auto create`, `set …=<formula>`, `bind clear`, `set …=<default>`, `map learn`, or a copy. Test hooks: `DevicePanel::prism()`, `PrismEditor::plotRect / bandPoint / xOf / yOf / rangeDb / shownGain / lit / modeLit / curveDb / spectrumLit / hearsRect / shapeRect / modeRect / removeRect`. The spectrum needs the song PLAYING (`deviceSpectrum`). |
| True Position's window › the cube dragged (Shift: depth) · a room slider · a knob · Keep gain | `set <dv>.source.x=… <dv>.source.y=…` (one line a step) · `set <dv>.room.x=…` · `set <dv>.reverb.mix=…` (double-click: its default) · `set <dv>.keepgain=…` (R-UI-28) |
| Piano roll › the loop key beside ▶ | the view's (`loopRect`, `loopPlay`): nothing sent; ▶ then sends `transport play --clip <ac> --loop` |
| Piano roll › right button pressed on the grid and drawn across notes (R-ROLL-17) | at the release ONE `notes delete <pt> "<pitch@beat> …"` (`note delete` for one); `erasing()` while held |
| Piano roll › a note made or moved WHILE THE SONG PLAYS | its edit line only — no `note preview` (R-ROLL-7 amended); the engine is kept (R-PLAY-4) |
| Piano roll / Timeline › a drag in which Shift was down at any moment | a copy (`notes add` / `clip duplicate`), Shift let go or not (R-ROLL-12, R-CLIP-9 amended) |
| Timeline › a track's header › right-click › Duplicate Instrument · Mixer card › menu › Duplicate Instrument | `strip duplicate <ch>` (R-LANE-7) |
| Piano roll › Snap · Notes/Steps · Ctrl+wheel · wheel | nothing — the view's (Steps zooms to fit) |
| Piano roll › Length ▾ (its menu) | nothing — the length a click makes (the view's; R-ROLL-10) |
| A window's bottom-right corner dragged | nothing — its size (the view's; R-WIN-5) |
| Piano roll › Quantize… | `pattern quantize <pt> --grid <snap> [--swing 0.25\|0.5]` · `… --groove <name>` (R-ROLL-11); ` --notes "<sel>"` with a selection |
| Piano roll › Scale ▾ · its Change key… | `pattern scale <pt> <key> <scale>` · `pattern scale <pt> off` (R-ROLL-11) — the rows off it dim |
| Piano roll › Chord ▾ | nothing — the view's: a click on the grid stamps `note add <pt> --chord <root><q> --octave <o> --at <b> --length <l>` |
| Piano roll › Tools ▾ | `pattern humanise` · `pattern legato` · `pattern arpeggiate <pt> --rate <snap> --mode up\|down\|updown\|random` · `notes set <pt> "<sel>" --chance 0.5\|1` — on the selection (`--notes`), else the pattern (R-ROLL-11) |
| Piano roll › Steps › a cell | `note add <pt> --pitch <p> --at <b> --length 0.25` · `note delete …` when one is there |
| A window › its title dragged · × · a click on it | the view's: moved exactly, closed (eased), raised |
| Automation clip › its curve: a click · a point dragged (on release) · a point double-clicked | `auto point add <au> --at <b> --value <v>` (sent once the double-click has had its chance, ~350 ms; a ghost point at once; in a repeat, `<b>` its place in the cycle) · `auto point move <au> --at <b> --to <b2> --value <v>` · `auto point delete <au> --at <b>` — `<b>` in the automation's own beats, on the lanes' snap step; its points are the first pass's (R-AUTO-14) |
| Automation clip › right-click a point | Linear/Hold/Smooth/Bezier → `auto point shape <au> --at <b> --shape …` · Delete Point |
| Automation clip › right-click elsewhere in it | Make unique (while linked) → `clip unique <ac>` · Length ▸ 1/4, 1/2, 1, 2 beats, 1, 2, 4 bars → `set <au>.length=<b>` · Open automation · Duplicate → `clip duplicate <ac>` · Copy ID · Delete → `clip delete <ac>` (R-AUTO-14) |
| Automation clip › its name strip dragged · Shift-dragged · its end dragged · Ctrl+C / Ctrl+V | `clip move <ac> --at <b> [--lane <ln>]` · `clip duplicate <ac> --at <b> [--lane <ln>]` (linked) · `set <ac>.length=<b>` (longer repeats the automation) · `clip duplicate <ac> --at <time bar>` — as any clip (R-CLIP-7/9/10) |
| Automation clip › Alt-drag a point · drag a handle · Alt-drag a handle (on release) | ONE `auto point shape <au> --at <b> --shape bezier --speed-in <v> --influence-in <%> --speed-out <v> --influence-out <%>` — symmetric handles · the opposite mirrored · that side alone |
| Automation track › double-click its header · an automation clip (its name, or its curve away from a point) | its `auto:<au>` WINDOW (the view's); the click's pending point is dropped |
| Automation track › right-click its header | Open automation · Copy as Formula (`=au_1`) · Delete Automation → `auto delete <au> --unbind` · its group's items · Copy ID (`au_1`) (R-AUTO-14) |
| Automation window › Length (combo) | `set <au>.length=<beats>` — 1/4, 1/2, 1, 2 beats, 1, 2, 4 bars; a clip longer repeats it (R-AUTO-14) |
| Automation window › Rename | cosmo's field → `set <au>.name="<typed>"` |
| Mixer › a meter's clip light (any strip, the master) | `meters clear` — every light out, the holds zeroed, the master's true peak and integrated loudness started again (R-METER-2) |
| Song bar › ● (before ▶) | `transport record` · `transport stop` while recording — the take lands as one undo (R-MIDI-2) |
| Settings › Playback › Record quantize · Count-in (combos) | `settings set recordQuantize=off\|1/4\|…\|1/32` · `settings set countIn=<bars>` (R-MIDI-2) |
| Lanes › an instrument track's header › the arm ring | `strip arm <ch>` · `strip arm none` when it is armed (R-MIDI-2) |
| Settings › Audio › MIDI input (combo) | `settings set midiInputs=all\|none\|<port>` (R-MIDI-2) |
| Piano roll › Vel · Bend · Mod · Chance (beside the lower lane) | nothing — the view's: what the lane shows (R-MIDI-3, R-ROLL-11) |
| Piano roll › the Chance lane › a stem dragged | `note move <pt> --pitch <p> --at <b> --chance <0…1>` on release (R-ROLL-11) |
| Piano roll › a wheel's lane › a click · a point dragged up/down · a point double-clicked | `expr add <pt> --lane bend\|cc1 --at <b> --value <v>` · the same at its beat, on release · `expr delete <pt> --lane … --at <b>` |
| Settings › Audio › Ports › a port's device field (menu) | `settings set port.<name>=<device>:<channel>` — or `port.<name>=` (back on the clock / the default input) (R-DEV-1, R-DEV-3); the line under its name says where it plays — playing, how its device is (R-DEV-5) |
| Settings › Audio › Driver (combo) | `settings set driver=pulse\|pipewire` (R-DEV-9) |
| Mixer › right-click a strip › Freeze / Unfreeze | `strip freeze <ch>` / `strip unfreeze <ch>` (R-PERF-3) — Freeze only on a strip nothing feeds (`strips[].fromStrips` empty), Unfreeze on a frozen one; frozen, its rack recedes under a FROZEN pill (`frozenAmount`, eased) |
| Mixer › right-click a strip › Bounce to a new strip | `strip bounce <ch>` (R-PERF-3) — its own sound as a clip at beat 0 on a new strip; only on a strip nothing feeds |
| Mixer › right-click a strip › Duck Under ▸ <strip> | `strip duck <ch> --under <key>` — a keyed compressor and its pre-fader key in one line (R-MIX-18); the strips offered are those whose `keyTargets` include it |
| Mixer › the master's LUFS chip (where a strip has M / S) | its `loudness` WINDOW (the view's; R-METER-1) |
| Loudness window › Reset | `meters clear` |

A refusal is the toast, with the service's own sentence (`App::dispatch`). A copy is the toast too — "Copied
<text>", outlined in the accent, not the destructive red (`App::copy`); the text went to the HOST's clipboard
(`App::onCopy`: GTK's CLIPBOARD and PRIMARY in `linux_main.cpp`; `Rig::copied` in the tests).

## Shots — `solaris_app_shots [--outdir D] [--only S] [--size WxH] [--check]`

The REAL App over the REAL service (`tests/Rig.h`): home-empty · home-cards (a long name, a missing
song) · settings-open (the Audio page: combo boxes) · settings-ports (Settings › Audio's ports: Phones on the USB interface, Mic on its input, each with its line — R-DEV-1/5) · settings-ports-arriving (a port added, its row mid-grow) · settings-folders (its page) · settings-mid-open (mid-fade) · settings-combo-open (a list
dropping over the page) · settings-page-changing (Audio fading out as Playback fades in, the highlight on its way) · history-tree (a branched history in cosmo's view) · mixer-effect-dragging (Bass's EQ in hand below its reverb, which moved up to make room — R-FX-5a) · mixer-rack-sliding (Bass's rack reordered from a shell: its reverb and EQ mid-slide — R-FX-5a/5b; every mixer shot now shows GENERATOR / INPUT and EFFECTS) · piano-roll-alt-wheel (two notes on Bend turned up four notches: the lane raised under them only, easing, nothing sent yet — R-ROLL-13) · piano-roll-copy-dragging (two notes Shift-dragged a bar on: the originals in place, a "+" beside the note in hand — R-ROLL-12) · clips-box-select (a box drawn back over every lane from after the song: the clips it touches lit, the last still easing in) · clips-selection-dragging (the selection in hand: every selected clip carried with the one held, the originals dimmed — R-CLIP-11) · clip-copy-dragging (Shift held: the original at full strength, a "+" on the copy in hand) · automation-length (an automation a beat long, its window: the Length combo on 1 beat, its rest, its clips — R-AUTO-14) · history-tree-jumping (a node clicked, the highlight mid-way) · settings-keyboard (re-keyed actions dotted, Reset live) · settings-key-listening (a chip mid cross-fade to "Press a key…") · project-open · home-to-project-mid (mid cross-fade) · toast-refusal ·
browser-instruments · browser-folder · drag-sample-mid (the ghost and the drop hint) ·
clip-dragging · clip-selected-zoomed · lanes-zoomed-in (bars to thirty-seconds, the beats named, Snap 1/128) · lanes-zoomed-out (bars only, Snap Bar) · lanes-zoom-mid (mid Ctrl+wheel: a level mid-fade, the step's names cross-fading) · menu-file-open (Edit open, naming its undo) · mixer-sources · mixer-buses · mixer-tab-mid (pages mid
cross-fade) · mixer-matrix · mixer-folded · device-panel (its window) · device-window-bound (two windows, a bound row, the last change lit) · automation-clips (the sweep's clip on its track under the bass; the pump's, a beat repeated four times — first pass bright, repeats faint, seams — copied at bar 3, linked ×2; R-AUTO-14) · automation-clips-easing (the pump's dip moved from a shell: both clips mid-ease) · automation-bezier (bezier points with their handle stems, a log-Hz row and a pan row) · automation-window (an automation's window: its facts, a bezier point, two formulas reading it, its value at the playhead) · piano-roll (a bassline, velocities) · piano-roll-note-in (a note mid-fade) · piano-roll-bend (the lane on Bend: a dip and a rise through its points — R-MIDI-3) · piano-roll-tools (D minor: the rows off it dimmed, a stamped chord, the lane on Chance, faint notes, Chord m7 — R-ROLL-11) · piano-roll-scale-fading (D minor → D major, the rows mid-fade) · piano-roll-playing (its ▶ lit, the clip looping, the playhead in the pattern — R-ROLL-6) · step-mode (a kit's pads, a beat) · browser-audition (a sample being heard, its row filling) · markers (the ruler's band: Intro, Verse, Chorus as a section, looped, Outro — R-ARR-1) · markers-arriving (a marker fading in, another easing to where a shell moved it) · lane-groups (Drums and Bass a group, open: its bar, its chevron and name — R-ARR-3) · lane-group-folded (ONE row, each lane's clips in its band, "▸ 2 LANES") · lane-group-folding (mid-fold) · takes (the vocal's three takes shown under it: take 1 lit over its start, take 3 the rest — R-REC-2) · clip-edit (a drum loop's fades and lifted gain line, a second over its end crossfading — the X — and a reversed vocal — R-EDIT-1) · clip-edit-dragging (the fade in held by the pointer, two beats long) · clip-warp (the drums warped at 120, the vocal at 60 and +7: their tags, clear of the fades and the gain lines — R-WARP-1) · tempo-map (140 from bar 3 gliding to 100 by bar 5: the flags and the slope; the song bar at 130, the glide's tempo at the time bar — R-TEMPO-1) · home-templates (Home's From template… open: the shipped templates — R-PRESET-2) · browser-library (a sample folder: the favourite's star lit, tags beside two sounds — R-PRESET-3) · browser-presets (the Presets tab: the shipped ones by type, the user's "My Bass" beside them — R-PRESET-1) · device-presets-menu (a synth's window, its Presets open) · plugin-device (another maker's effect's window: its list as percentages, Editor lit while its own window is open — R-VST-6) · plugin-offline (an instrument plugin that crashed: the band under the header, why, Reload) · plugin-offline-mid (the band sliding open, the rows pushed with it) · midi-learn (a fader's menu with Learn MIDI CC and Forget CC 74; the song bar's pill, a learn waiting — R-CTRL-1) · macros-window (Chorus with its second press waiting, Hush, one waiting for its key; the Bass fixed to midi10 — R-CTRL-3, R-MIDI-5) · settings-midi (Settings › MIDI: the device, midi1 and midi10 chained from it — R-MIDI-4; a Mackie Control surface connected — its note; three mappings, one the song lacks dimmed — R-CTRL-1/2) · recording-audio (the vocal line armed — its R lit red — a punch over the loop, R-REC-1) · ruler-menu (the ruler right-clicked: a marker, a bar opened or taken out, the loop's time — R-ARR-1/2) · loop-region (the brace and the tint) · loop-dragging (mid Shift-drag) · device-face-turning (a shell's change mid-turn: knobs on their way, a wave mid-morph, the filter's peak growing — R-UI-12) · effect-window (an effect keeps its list) · ruler-scrubbing (the playhead held by the pointer, R-TIME-6) · ruler-cue (playing: the cue's outlined mark where Stop takes the time bar back, R-TIME-7) · midi-list (the Song tab: New MIDI, patterns with length, notes and players, then samples — R-BROWSE-4) · clip-end-dragging (a MIDI clip's end held, its pattern repeating, seams marked — R-CLIP-7) · loop-brace-moving (the brace taken by its body) · mixer-sidechain (a key in amber) · mixer-frozen (the Bass frozen: its rack receded under FROZEN — R-PERF-3) · mixer-frozen-mid (the same, mid-ease) · mixer-add-line (the "+ Line" menu) · mixer-vca (a VCA "Synths" at −6 dB moving two synth lines: its card names them, no meter; theirs say "VCA Synths -6.0" — R-MIX-19) · relink-window (File › Relink… on a song whose three samples moved: name, old folder, what uses it — a version's clip as vr_1:… — R-COLLECT-1) · relink-found-mid (one found: its row fading out, the rest sliding up, the card shrinking) · session-view (View › Session: Verse playing, its loops' progress; the bass's Drop slot queued, pulsing; ■ under each column — R-LAUNCH-1) · session-view-mid (the lanes giving way to the grid) · launch-recorded (what a recorded launch leaves: the bass cut, its tail starting into its pattern, the riff between) · video-window (View › Show Video: the song's picture at the time bar, letterboxed — the rig's dusk sky, its amber band's edge the frame's time; the foot: the file, its size and rate, the picture's time — R-VIDEO-1) · video-window-mid (a jump mid cross-dissolve: both frames' bands) · video-lane (the picture's row between the ruler and the lanes: its tiles, each band's edge its own time, its name pinned left) · video-lane-dragging (its span held two beats on, ringed) · chords-band (the song's chords at the ruler's foot: C Am F G over the pad's clip — R-ASSIST-1) · chords-band-growing (just detected: the band a third grown, the lanes sliding down, the chords fading in) · chords-menu (the band right-clicked: the ruler's menu, Detect chords and Clear chords) · conflicts-sheet (another window changed the song's file — the bass and the tempo asked, each side told apart; the merge's toast — R-COLLAB-1) · conflicts-answered-mid (the tempo answered: its row fading, the bass's sliding up) · ui-scale-150 (the window drawn at 150 % — R-ACCESS-1) · ui-scale-mid (mid-zoom, laid out at the scale drawn) · high-contrast (black, white text, light quiet text, solid borders) · keyboard-focus (the keyboard's focus ring on the Bass fader — R-ACCESS-1) · keyboard-focus-mid (the ring travelling to its pan) · home-vi (Home in Vietnamese — R-ACCESS-2) · menus-vi (the File menu open, Tệp) · settings-vi (Settings › Interface, the Language list open) · home-pseudo (Home in en-XA: every word the table's, a third longer, bracketed) · settings-pseudo (Settings › Audio in en-XA — the longest words fitting) · language-dissolve-mid (English giving way to Vietnamese, the whole window, a third of the way) · lanes-vi (the song in Vietnamese: the browser on Nhạc cụ, the lanes, the ruler) · lanes-pseudo (the same in en-XA) · dock-vi (the mixer in Vietnamese, a drum machine's face and the roll over it) · dock-pseudo (the roll and the loudness window in en-XA) · song-versions ("Radio edit" open on a frozen Instrumental: the chip ringed, its menu the tree and what a version can do — R-VER) · song-versions-mid (main opened from a shell: the label cross-fading, the ring going out, the chip narrowing) · mixer-tools (the synth's phase inverted and 150 % wide — "Ø 150%" on its card; the Verb bus solo-safe, its S ringed; the master's Mono on — R-MIX-20) · clip-play-through (a clip's "Play through ▸") · mixer-bound (faders, a pan, a send and the master driven by formulas: their tags, readouts in the accent, values where the transport is) · show-ids (every id: lanes, clips, an automation, the dock, a device window's addresses) · show-ids-mid (the ids mid-fade) · copied-toast (a copy said, in the accent) · dock-folded · meters-playing (the RMS core under the peak, held lines, a hot strip — R-METER-2; the song bar's CPU readout — R-PERF-1) · loudness-window (played and stopped: the readings, the needle, the 61 bands — R-METER-1) · export-sheet (File › Export…: MP3 chosen, its quality up, the bit depth greyed, a loudness target — R-EXPORT-1) · export-with-video (With the video on: MKV, the bit depth, quality and stems greyed — R-VIDEO-1) · recording (the Bass armed, its ring red; Record lit, playing — R-MIDI-2) · confirm-unsaved.
Each at 1440×900 and 1024×640. **Look at them** after a change.

## Borrowed, not copied

`interstellar/app/widgets/TextFit.h`, `EasedScroll.h`, `Glyphs.h`, `AnimatedRows.h`, `FadePage.h` are included in place (namespace
`interstellar_v1`): they draw with the cosmo palette, so they draw teal here. Their right home is
Artboard — a task in `docs/PROGRESS.md`. Cosmo's `ConfirmDialog`, `ContextMenu`, `SliderRow` (with
its opt-in `formatValue`), `Icons`, `Theme`, `EmbeddedFonts` are compiled from `apps/cosmo`.

## Gotchas found building U1
- **Words (R-ACCESS-2).** Draw a word with `tr("…")` at paint. A word a widget STORES (a menu label, a dialog line, a
  toast, a combo's choice, a note that cross-fades) is `say("…", data…)` / `sayn(n, "…", "…", …)` and shown with `shown()` —
  never stored translated, or a language switch cannot dissolve it. Unmarked text is data and is never translated. An
  English literal in an array is `N_("…")`. A new word fails `test_the_table_has_every_word_the_window_says` until
  `lang/vi.strings` has its line; a word drawn raw fails the en-XA test.

- A path with a space must be quoted in a command line — the grammar tokenizes on spaces.
- After a click changes a list, render a frame before aiming at a control below it: the geometry is
  measured in the paint and the button has moved.
- `ConfirmDialog::advance` is protected: host it in a plain Segment (`mModalRoot`) whose tree advance
  reaches it.
- The embedded Roboto has no "→" — say "to".

## Gotchas found building U2

- A list drawn as `model[i]` at `i × rowH` snaps when the model changes shape. Key it
  (`AnimatedRows`, or a per-id live state as `Timeline::ClipLive`) — and a clip keyed by id needs
  its own eased beat and row, eased with the SAME duration as the rows so it travels with its lane.
- A drag's release is direct manipulation: `set` the live position to where the pointer let go and
  set the target too, before sending the line — or the next `advance` eases it back to the old
  target for a frame until the model arrives.
- Send a command AFTER iterating your own live state: the model it brings back can re-key it.
- The model lists strips in PROCESSING order — the Main bus comes after Mixer 1's strips, so the
  newest strip is not `strips.back()`.
- After a zoom a clip may begin off-screen: aim a test's click at `max(clip.x, kHeaderW)`.

## Gotchas found building U3

- A label measured in the weight it is DRAWN in moves its neighbours when the weight changes (the
  current tab is Medium): the highlight's tween is retargeted and restarts — a one-frame stall a
  mid-tween test caught. Measure geometry in one weight.
- A widget built lazily must build in `advance`, not `bind`: `bind` runs only when the model's
  revision moves, and a click that only SHOWS something (a device panel) moves nothing.
- A culled row takes no input: aim a test at a row only after `reveal` has scrolled it in.
- The arrow "→" is drawn (`arrowText`): the embedded Roboto has no U+2192; "●" is not there either.
- `Rig` publishes `world()`, `cx()`, `cy()` for the shots and the UI tests alike.

## Gotchas found building B3/B4

- **Right-clicks and clicks do not bubble** in Artboard (`dispatchGesture`): the topmost child takes
  them whether it handles them or not. A row's slider swallows a right-click meant for the row — the
  App offers right-clicks to the window layer FIRST (`ProjectScreen::contextClick`).
- **A long readout in a SliderRow runs left over its track** (it right-aligns by estimate): cut it to
  the value column before handing it over.
- **A settings sheet taller than the window scrolls** — a test aims at a control only after
  `revealRect` has brought it in.

## Gotchas found building C1 (the grid follows the zoom)

- **A threshold on the zoom is a pop**: "label every 2nd bar below 56 px" swapped labels in one frame
  while the zoom eased past it. Derive an ALPHA from the eased value (`gridAlpha`, the labels' room)
  instead of a switch on it.
- **`%g` keeps six significant digits**: past beat 1000 a printed beat lost ticks. Print beats with
  `Timeline::beatText` (to the tick, the fewest decimals).
- **One snap for every gesture on the lanes** — `Timeline::snap`. A widget beside the lanes (the
  browser's drop) asks the timeline; it never rounds a beat itself.

## Gotchas found building C3 (R-MIX-16, R-UI-11)

- **A value that follows the engine is SET while playing, but a new driver is EASED onto first** — a
  formula typed while playing jumps the evaluated value; `MixerDock`'s `follow` eases until the catch-up
  ends (retargeting with the time LEFT, so it lands exactly then) and only then sets each frame. Play
  pressed mid-ease starts a catch-up too. Restarting a 220 ms ease every frame on a moving target never
  ends — it chases forever.
- **`bindings[].live` moves without a revision** — the App binds every frame while playing, so the dock
  sees it; stopped, it only moves with a command (a seek, an edit), which bumps the revision.
- **Draw ids from ONE eased amount** (`ProjectScreen::idsAmount`), passed to every widget as a hook — a
  per-widget copy would let the lanes and the dock fade out of step.
- **A label a child draws cannot be faded by its parent**: the device window's addresses are a child
  added AFTER the sliders (`ParamIds`), painting a pill over their labels; Artboard's overlay pass is
  unclipped and over the whole tree, so a lower window's ids would show through a higher one.
- **The UI rig's output plays at quarter speed** (`Rig.h`'s `SilentOut`): a test of something that moves
  while playing must let REAL time pass between frames (`sleep_for`), the rig's clock is fake.

## Gotchas found building C2 (bezier automation, its window)

- **A click that a double-click must be able to cancel waits.** Artboard's recognizer emits `Click` on
  the first release and `DoubleClick` on the second (no `Click`), so a click that adds a point would
  land before the double-click that should open the window. The row's click waits out the
  double-click (`Timeline::advanceAuto`) and draws a ghost point at once (R2: a response this frame).
  A test that clicks an automation clip's curve then asserts the `auto point add` must pump ~350 ms first.
- **A handle's release sends the numbers it DRAWS**: format them, parse them back, put THOSE in the
  live state — the model returns exactly the text, so nothing eases after the release.
- **A pan's row is ~36 px of range**: a test's handle drag must stay inside the row, or the drawn end
  clamps at the edge and is no longer under the pointer.
- **An automation clip's curve is ~25 px tall** (every row is one height, its name strip on top): a test that drags a
  point or a handle must stay inside it, or the value clamps at the range's end and the drawn point stops short.
- **At 1024×640 an automation's track can sit under the dock**: a shot or a test wheels the lanes
  (`App::wheel`, negative notches = down) before aiming at them.

## The plugins' own editor (R-VST-7, `apps/solaris/plugins`)

The same DevicePanel, inside a VST3 host: `InstrumentEditor` builds a model of one device from the host's
values and turns the panel's lines into the host's edits. Its controls, each the host's edit (the plugin
normalises by the shared mapping):

| gesture | what the host is told |
|---|---|
| a slider dragged | `beginEdit(id)` on the first step, `performEdit(id, normalizedFromValue(value))` per step that moved, `endEdit(id)` at release |
| a choice clicked (left / right half) | begin, perform (the previous / next name), end — at once |
| a slider double-clicked | begin, perform (the registry's default), end |
| the host moves a value (automation, a preset) | nothing back; the thumb springs there and the row is lit |
| a pad pressed · released (Drum Machine) | no edit: the pad heard through the processor (`playNote` → `arstro.note`), the pad picked (its ring eases in, its hit flashes and dies away), the panel scrolled so that pad's group begins at the top · its note-off |

Shots: `solaris_plugin_editor` writes `plugin-editor-synth.png`, `plugin-editor-synth-small.png` (360×320),
`plugin-editor-drums.png`, `plugin-editor-drums-pads.png` (Closed Hat picked, CHAT at the top) into its working directory. Live: `vst3_editorhost build/vst3/ArstroBasicSynth.vst3`.
Gotcha: the SDK's editor host reads `_XEMBED_INFO` from the plugin's window on its CreateNotify — set it
before mapping, in the same batch as the window's creation, or the host exits ("XGetWindowProperty for
_XEMBED_INFO failed").

## Gotchas found building N4 (the meters)

- **The window cannot measure.** It draws at 60 Hz and sees one block's peak in twenty; RMS, a held peak and a clip
  latch computed from that would miss what played between frames. The player measures them per block and the model
  carries them (`strips[].rms/.hold/.clip`) — the widget only eases them.
- **A clear is a message, not a flag.** `meters clear` right after `set <ch>.gain=0` must not be undone by a block
  rendered at the old gain: the clear rides the same queue as the edit (`Live::ClearMeters`), and the service reads no
  holds or latches while it is still on its way (`Player::clearing`).
- **The rig plays at a quarter speed** (`SilentOut`): a UI test that needs a reading sleeps for real time — 1.6 s of
  wall clock is 0.4 s of audio, one integrated-loudness gating block.
- **A sample's strip is not `strips.back()`** in the rig's songs (a later mixer's bus comes after it in processing
  order): take it from the clip (`clips.front().track`).

## Gotchas found building N6 (delivery formats)

- **A default render is dithered now** (24 bits drop bits from float). A test that compares a render to an
  analytic signal, or to the live stream, asks for the mix as mixed: `--bits 32f`.
- **The rig's host has no encoders** (`writeAudio` unset): an Export to MP3 in a UI test is refused, and the
  refusal is the toast — which is the path worth testing there; the service tests' fake records the format.
- **Rendering at another rate re-tunes the library** (`AudioConfig` is one per process): `render` puts the rate back
  after, and refuses `--rate` while playing.

**A multi-sample's instrument (R-INST-9).** The device panel's header asks for "an .sfz" (`takesDefinition`); give it
with `set <dv>.sample=<file.sfz>` — a browser drop of an .sfz onto the device is not yet wired.

## The Hardware skin (R-UI-19) — gotchas
- **Use `dial()`, `cellW()`, `cellH()`, `maxCols()`, `sideInset()`, `topInset()`** in the face, never the `k…`
  constants: those are the Flat skin's, and a Hardware face laid out with them puts its modules under the cheeks.
- **A material is a token** (`Theme.h` `machine::`): `test_small_things_the_frames_showed` fails any `Color::hex(` in a
  widget file — it caught the skin's first draft.
- **`say()` returns a marked string**: draw it through `shown()`, and add its English to `lang/vi.strings`, or
  `test_the_table_has_every_word_the_window_says` fails (the nameplate's words did).
- **Shot:** `pulsar-window`. A new look is judged at 1440×900 — at 1024×640 the window is clamped and scrolls.
- **Pages (R-UI-20):** a control on another page has an EMPTY rect — `reveal(param)` first (it brings the page), then
  aim. Use `tabRect`, `stepRect`, `isSelector`, `isPower`; a lamp key's `keyRect(i, 0 or 1)` is the one key.
- **A choice's name with a space is sent quoted** (D-31) — assert the quoted line.
- **`pulsar shot --page k`** renders a page of the real face without a display — the quickest look at a layout change.

## Drum Factory's face (R-UI-24)
- A press in the wave is a drawing step; **Ctrl+press is a pan**, Ctrl+wheel a zoom at the pointer — tests use
  `editor.pointer(..., ctrl=true)` / `App::wheel(..., ctrl=true)`.
- A drawing reaches the song only at the release: ONE `device draw` line (the working copy is the editor's until
  then). `waveAmount()` < 1 means a sound replaced from outside is fading in.
- The embedded face has no ◀ ▶ glyphs: the steps are drawn as triangles.
