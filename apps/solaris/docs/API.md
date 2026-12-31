# Solaris — API

> **Generated** by `solaris-cc api --md` from the tables the code runs on — the grammar table, the event table, the model's field table and the DSP library's device registry. Do not edit: a test regenerates this file and fails on any difference (R-API-1).

A line is `<verb…> <positional…> [--flag value]…`; chain lines with ` : ` on the command line, one per line with `--script`, or a session on stdin with `shell` (one song, undo kept). `#` starts a comment, also at the end of a line. An unknown verb, flag, address or parameter is refused, naming the nearest candidates. A command that makes nodes prints the id it made first, then `made: kind=id …` for anything else it made. How an agent writes a song: `docs/AGENTS.md`.

## Commands

| usage | what | asked by |
|---|---|---|
| `project new <path.slp> [--bpm <n>] [--sig <n/d>] [--rate <hz>] [--name <text>] [--template <name>]` | Create a song and open it: Mixer 1 "Sources", Mixer 2 "Buses" with the bus "Main" → master, and the output port "Main" (R-MIX-3). --template <name>: the template's song instead (R-PRESET-2) — its tempo, meter and rate unless --bpm, --sig, --rate say; yours of a name before the factory's. | R-HOME-1 |
| `project open <path.slp>` | Open a song. If it has an autosave newer than it (unsaved edits from a session that never saved), says `recovery: …` and the model's `recovery` names it (R-SAFE-2). | R-HOME-1 |
| `project save [path.slp]` | Write the .slp (a path saves it there). | R-FMT-2 |
| `project close` | Close the song and return Home (its autosave is dropped: closing is choosing). | R-UI-1 |
| `project sync [<node>] [--take <theirs\|mine>]` | The song's file, looked at now (the window looks once a second — R-COLLAB-1): changed by someone else, and nothing unsaved here, the song becomes the file's; with edits here, the two are merged node by node — one side's change taken, the same new id on both renumbered here with its references — as ONE edit, and a node changed on both, or changed on one and removed on the other, is a CONFLICT, kept as here and listed (`sync.conflicts`). --take theirs\|mine answers one (<node>) or all; until every one is answered a save is refused, and a further change to the file waits. A save is also refused while the file has changed since this window read or wrote it. | R-COLLAB-1 |
| `project recover <path.slp>` | Open the song from its autosave (`<path>.autosave`, written while it had unsaved edits — R-SAFE-1): the song as it was, unsaved, saved to <path> by `project save`. | R-SAFE-2 |
| `project discard-recovery <path.slp>` | Delete a song's autosave — the saved song is the one kept. | R-SAFE-2 |
| `set <address>=<value> …` | Write addresses: project.bpm, <strip>.gain, <clip>.at, <device>.<param> (any DSP registry parameter, in its unit), … — `api` lists every one. An unknown address or parameter is refused. A value starting with `=` is a FORMULA that drives a number (R-AUTO); a plain number clears it. | R-SVC-3 |
| `get <address>` | Print an address's stored value. | R-SVC-1 |
| `undo` | Undo the last edit (prints what): back to the history node's parent. Consecutive `set`s of the same addresses — a fader dragged — are ONE step. A machine setting, the transport and a save are not edits; a new or opened song starts a new history. | R-EDM-1 |
| `redo` | Redo: forward to the NEWEST branch below the current node (prints what). An edit after an undo no longer clears it — it starts another branch, and the old ones stay (R-HIST-1). | R-EDM-1 |
| `history [--json]` | The song's history as a tree: one node a line — `*` at the current one, its id, its parent's (`-` at the root), what made it. --json: the same as `history[]` in the model. | R-HIST-2 |
| `history jump <id>` | Make history node <id> the song (prints what made it) — as undo does, it moves through the tree and is no node itself; the song is unsaved and the player hears it. | R-HIST-2 |
| `mixer add [name]` | Add a mixer page after the last one. | R-MIX-3 |
| `mixer delete <mx>` | Delete an empty mixer. Refused while strips live on it. | R-MIX-3 |
| `mixer move <mx> [--to <index>]` | Move a mixer to position <index> (0 = first). Refused if it would make any route point backward. | R-MIX-4 |
| `strip add [--kind <audio\|instrument\|bus\|vca>] [--name <text>] [--mixer <mx>] [--instrument <type>] [--plugin <id\|name>] [--sample <file>] [--out <target>]` | Add a strip. Default mixer: the first for audio/instrument, the second for a bus; default output: "Main" — the bus that leaves the nearest later mixer with buses, else the one leaving its own mixer (the new strip is then placed BEFORE it, so the route goes forward), else master. An instrument strip gets its instrument (default pulsar) as its first device, and its track in the lanes (R-LANE-3); --sample <file> gives a drum its sound (R-EDM-8); --plugin <id\|name> makes it another maker's instrument plugin, from `plugins list` (R-VST-6). --kind vca: a VCA — a fader, a mute and a solo for the strips that follow it (`set <ch>.vca=<vca>`), their gain its dB added; no sound of its own: no output, rack, clips or sends (R-MIX-19). | R-MIX-1 |
| `strip delete <ch> [--with-clips]` | Delete a strip and its rack. Refused while clips (or slots of the session grid) play through it or strips route to it, unless --with-clips (its clips and slots go too). | R-MIX-1 |
| `strip duplicate <ch> [--name <text>] [--with-clips]` | A second instrument like this one: the strip (its level, pan, output, colour), its whole rack with every value, and its sends — on the same mixer; a track of its own under the first one's when that has a track. --with-clips copies its clips onto it too (a note clip's copy plays the same pattern — linked, R-CLIP-3). Formulas and automation are not copied. Prints the new strip's id. | R-LANE-7 |
| `strip move <ch> [--mixer <mx>] [--order <n>]` | Move a strip to another mixer (at its end) and/or to position --order <n> on it (0 = first); its mixer's strips renumber in their new order, as `mixer move` renumbers mixers. Refused if a route would point backward. | R-MIX-3 |
| `strip freeze <ch>` | Render a strip's OWN sound — its clips or notes through its instrument and rack, at unity, before its fader, to the song's end and its tail — beside the song (Frozen/<strip> <id>.wav, 32-bit float) and play that instead: its clips, notes and devices kept but idle; its fader, pan, sends and output as ever. Only a strip nothing feeds; the song saved (R-PERF-3). | R-PERF-3 |
| `strip unfreeze <ch>` | Play a frozen strip's own work again (the file stays) (R-PERF-3). | R-PERF-3 |
| `strip bounce <ch>` | Render a strip's own sound as a freeze does (Bounces/<strip> <n>.wav) and put it as an audio clip at beat 0 on a NEW strip; the strip itself untouched. Prints the clip, then `made:` (R-PERF-3). | R-PERF-3 |
| `strip relink <ch> [--to <ch>]` | Move EVERY clip playing through <ch> to strip --to, one edit. Refused across kinds: audio clips need an audio strip, note clips an instrument strip; a bus plays no clips. | R-MIX-14 |
| `strip arm <ch\|none> [--input <port>]` | Arm an instrument strip for the MIDI keyboard (R-MIDI-2): what is played sounds through it at once — through the song while it plays, through an input monitor (the song's mix without its clips) while stopped — the sustain pedal held; `none` disarms. Not an edit: the song does not keep it. Opens the MIDI inputs `settings midiInputs` names. Or arm an AUDIO line for its input (R-REC-1): heard through it as `<ch>.monitor` says, recorded by `transport record`; --input <port> sets its input first (that part an edit). | R-MIDI-2 |
| `port add <name> [--dir <in\|out>] [--channels <1\|2>]` | A logical port (R-DEV-3): an output the master or a strip can feed, or an INPUT (--dir in) an audio line records (R-REC-1); this machine's settings say which device it is (`settings set port.<name>=<device>`). Prints its id. | R-REC-1 |
| `input add [--name <text>] [--device <device>] [--mono]` | An INPUT LINE, in one step (R-REC-3): an input port, an audio line that records it, and a lane of its name where its takes land. --name names all three ("Audio In"; a name a port has gets the next number); --mono one channel; --device <device> also tells THIS machine which device the port is (`settings set port.<name>=<device>:0` — the machine's, so an undo keeps it). Prints the strip, then `made:` the port and the lane. | R-REC-3 |
| `output add [--name <text>] [--device <device>] [--from <ch\|master>] [--mono]` | An OUTPUT, in one step (R-DEV-10): an output port ("Out"; a name a port has gets the next number). --device <device> tells THIS machine which device it is (the machine's — an undo keeps it); with none it plays on the default output. --from <ch> routes that strip to it; --from master has the master feed it too. Prints its id. | R-DEV-10 |
| `route <ch> [--to <ch\|master\|port>]` | Set a strip's main output: a strip LATER in processing order (a later mixer, or after it on its own), master, or an output port. | R-MIX-4 |
| `send add <ch> [--to <ch\|master\|port>] [--gain <dB>] [--pre] [--sidechain]` | Add a send (post-fader unless --pre). Same forward-only rule as `route`. With --sidechain it is a KEY: it feeds the target's compressors' detectors (their Sidechain switch), not its input, and goes to a strip (R-MIX-15). | R-MIX-5 |
| `send delete <sd>` | Remove a send. | R-MIX-5 |
| `device add <ch\|master> [--type <registry type>] [--plugin <id\|name>] [--at <index>] [--preset <name>] [--sample <file>]` | Insert a DSP registry device into a rack (default: at the end). An instrument goes only first on an instrument strip. --plugin <id\|name> (instead of --type) inserts another maker's effect plugin, from `plugins list`: it plays in a process of its own, its parameters are p<id>, numbers 0 … 1 (R-VST-6). --sample <file> gives a device that plays a recording its file in the same line — a convolution reverb's impulse response (R-FX-14); `<dv>.sample` changes it after. | R-FX-5 |
| `device remove <dv>` | Remove a device from its rack. An instrument strip keeps its instrument. | R-FX-5 |
| `device move <dv> [--to <index>]` | Move a device within its rack. | R-FX-5 |
| `lane add [name] [--strip <ch>]` | Add a timeline lane at the bottom. With --strip <instrument>: that instrument's TRACK — what is put on it plays through it, and it shows the strip's name until given its own (R-LANE-3). | R-LANE-1 |
| `lane delete <ln> [--with-clips]` | Delete a lane. Refused while clips are drawn on it, unless --with-clips. | R-LANE-1 |
| `lane move <ln\|lg> [--to <index>]` | Move a lane to row <index> (0 = the top); the lanes renumber in their new order. A lane moved out of its group's run leaves it, one moved into another group's run joins it; a group (lg_n) moves whole, its first lane to <index> (R-ARR-3). | R-LANE-1 |
| `lane group <ln> … [--name <text>]` | Gather lanes into a NEW named group (R-ARR-3): side by side at the first one's place, in their order; a lane already in another group leaves it. Folded (`set <lg>.folded=on`) the group is one row showing all its clips. Prints its id. | R-ARR-3 |
| `lane ungroup <lg>` | Let a group's lanes go; the group is gone, the lanes stay where they are. | R-ARR-3 |
| `clip add [--src <file>] [--strip <ch>] [--instrument <type>] [--plugin <id\|name>] [--sample <file>] [--pattern <pt>] [--lane <ln\|new>] [--at <beats>] [--length <beats>] [--in <s>] [--out <s>] [--warp] [--preset <name>] [--auto <au>]` | Place a clip. With --src: an audio clip; a file the song has not used gets its own new strip on the first mixer (R-MIX-2), a used one reuses its strip. With --strip <instrument>: a note clip of --pattern (a new empty 4-beat pattern if none). With --instrument <type>: the same on a NEW instrument strip of that type — what dropping an instrument does (R-BROWSE-3); --plugin <id\|name> the same with another maker's instrument plugin (R-VST-6). With no --lane it goes on the lane its strip's clips are on (the newest one's), a new lane only for a strip with none; --lane new asks for a new one (R-SVC-8). On an instrument's TRACK (--lane <ln>) a note clip plays through that instrument — --strip may be left out, --pattern places that pattern; audio and --instrument are refused there (R-LANE-3). --warp (with --src): it follows the song's tempo, its own detected now (R-WARP-1; refused when none is heard). --auto <au>: a clip of that automation (R-AUTO-14) — on its track (made if it has none), or --lane <a plain lane \| new>; --length 0 follows the automation's, longer repeats it. Prints the clip, then `made:` and whatever else it made. | R-MIX-2 |
| `clip move <ac> [--at <beats>] [--lane <ln>] [--strip <ch>]` | Move a clip in time, to another lane (where it is drawn), and/or another strip (what it sounds through). Onto an instrument's TRACK a note clip is re-routed to that instrument (and says so); a clip on a track told --strip <another> goes to that one's track; audio is refused on a track (R-LANE-3). | R-LANE-2 |
| `clip trim <ac> --start <beats>` | Move where a clip BEGINS, its end kept and everything in it heard at the same place in the song — the left edge dragged (R-CLIP-12): an audio clip reads its file from later (earlier: back to the file's start at most; a reversed one from its span's end), a note clip starts further into its pattern, an automation clip further into its shape (both looping, so earlier goes round). ONE edit. The fade in is kept within it. Refused: a start at or past the end, before beat 0, an audio clip that loops (set loop=off first). | R-CLIP-12 |
| `clip duplicate <ac> [--at <beats>] [--count <n>] [--lane <ln>]` | A copy right after it (or at --at); --count N makes N copies end to end; --lane puts them on another lane (onto an instrument's TRACK a note clip's copy plays through that instrument; audio is refused there, as a move is — R-CLIP-8). A note clip's copy plays the SAME pattern — linked. Prints the first copy, then `made:` the rest. Shift-drag and Ctrl+V in the window are this line (R-CLIP-9/10). | R-CLIP-3 |
| `clip unique <ac>` | Give a note clip its own copy of its pattern — or an automation clip its own curve: a new automation `of` its automation ("<name> 2", a copy of its points), still driving what that one drives (R-AUTO-14). Prints the new pattern or automation. | R-CLIP-3 |
| `clip delete <ac>` | Remove a clip. | R-LANE-1 |
| `pattern new [--name <text>] [--length <beats>]` | Create an empty pattern. | R-CLIP-2 |
| `note add <pt> [--pitch <pitch>] [--at <beats>] [--length <beats>] [--vel <1-127>] [--chance <0-1>] [--chord <name>] [--inversion <n>] [--octave <n>]` | Add a note to a pattern — every clip of it changes. A pitch is a number, a name (C4 = 60, F#3, Bb2) or a kit's pad (kick). --chord <Cm7> adds a chord instead (its root in --octave, default 4; --inversion n raises its n lowest notes an octave) as ONE edit — the qualities are under Notation. --chance: the odds it sounds in a pass (1). A pattern locked to a scale (`pattern scale`) puts each note on the scale's nearest pitch, a tie down — a major chord on any degree becomes that degree's own triad. | R-CLIP-2 |
| `note delete <pt> [--pitch <pitch>] [--at <beats>]` | Remove the note at that pitch and time. | R-CLIP-2 |
| `note preview <ch> <pitch> [--vel <1-127>] [--length <beats>]` | Hear one note through instrument strip <ch> — its instrument and its rack, at its fader and pan, as it sounds in the song — on a stream of its own, whether the song plays or not (the piano roll's sound when a note is made, a key pressed). A pitch is a number, a name or the strip's kit's pad; --length beats (default 0.5), --vel (default 100). A preview started while one rings takes over with a short fade. Not an edit, never in a render. | R-ROLL-7 |
| `note release <ch>` | Let the note a preview holds go (R-UI-25: Pulsar's keybed in its window) — it fades out over 10 ms. Not an edit; nothing to let go is no refusal. | R-UI-25 |
| `note move <pt> [--pitch <pitch>] [--at <beats>] [--to-pitch <pitch>] [--to-at <beats>] [--length <beats>] [--vel <1-127>] [--chance <0-1>]` | Change the note at --pitch / --at: move it (--to-pitch, --to-at), resize it (--length), set its velocity (--vel) or its chance (--chance) — one gesture, one line. Refused onto another note. In a pattern locked to a scale, --to-pitch goes on to the scale's next pitch the way it moved. | R-ROLL-2 |
| `pattern quantize <pt> [--grid <beats>] [--swing <0-0.75>] [--groove <name>] [--strength <0-1>] [--notes <"pitch@beat …">]` | Move every note's start onto the grid (default a sixteenth, 0.25), delaying every second grid step by --swing of a step — or onto a --groove (R-ROLL-11: a template's steps, offsets and accents, under Notation; it carries its own grid and swing). --strength moves each start (and velocity) that part of the way (1). --notes: only those notes (the roll's selection). Notes that land on one another merge (the louder stays). | R-ROLL-4 |
| `clips move "<ac> …" --by <beats>` | Move several clips in time as ONE edit (R-ARR-3 — a folded group's clips dragged together; any selection): each --by beats (negative = earlier). Refused whole, naming the first, when a clip is not the song's or would start before beat 0. | R-ARR-3 |
| `clips duplicate "<ac> …" [--by <beats>]` | Copies of several clips as ONE edit (R-CLIP-11 — a selection Shift-dragged, duplicated, pasted): each on its own lane, --by beats later (default: the clips' span, so the copies follow them). Linked as `clip duplicate`'s copies are. Prints the copies, in the order named. Refused whole, naming the first, when a clip is not the song's or a copy would start before beat 0. | R-CLIP-11 |
| `clips delete "<ac> …"` | Remove several clips as ONE edit (R-CLIP-11 — a selection deleted). Refused whole, naming the first, when a clip is not the song's. | R-CLIP-11 |
| `notes add <pt> "<note> …" [--length <beats>] [--vel <1-127>]` | Many notes in ONE edit (one undo step): each <note> is <pitch>@<beat>[:<length>[:<vel>[:<chance>]]] — C4@0:0.5:90, kick@1, E4@2::70, hat@1.5:::0.5. --length / --vel are the defaults (0.25, 100). A bad token is refused by name and nothing lands. Prints how many. A note past the pattern's end grows the pattern to the end of that bar, and a clip that played it whole with it (R-ROLL-9). A scale-locked pattern puts each on its scale (R-ROLL-11). | R-SVC-8 |
| `notes move <pt> "<pitch@beat> …" [--by <beats>] [--semi <n>]` | Move several notes as ONE edit (one undo step) — the piano roll's selection dragged, or moved by the arrow keys: each named by <pitch>@<beat>, all moved --by beats (default 0) and --semi semitones (default 0). Refused whole, naming the first, when a name matches no note, or a note would land on one not moved, below beat 0 or outside 0–127. | R-ROLL-8 |
| `notes delete <pt> "<pitch@beat> …"` | Remove several notes as ONE edit — the piano roll's selection deleted. Refused whole, naming the first, when a name matches no note. | R-ROLL-8 |
| `pattern steps <pt> "<steps>" [--pitch <pitch>] [--step <beats>] [--vel <1-127>] [--at <beats>] [--length <beats>]` | A step row: x = a note, X = an accent (velocity 127), . or - = a rest, one per --step (default 0.25) from --at (default 0); spaces and \| are ignored. REPLACES that pitch's notes in the span; --length defaults to a step. One edit. | R-SVC-8 |
| `pattern duplicate <pt> [--name <text>]` | A new pattern with the same notes and length (named "<name> copy"). Prints its id. | R-SVC-8 |
| `pattern clear <pt> [--pitch <pitch>]` | Remove every note (or only --pitch's). | R-SVC-8 |
| `pattern delete <pt>` | Delete a pattern. Refused while a clip plays it (naming the clips). | R-SVC-8 |
| `expr add <pt> --lane <bend\|mod\|cc<N>> --at <beats> --value <v>` | A point on one of a pattern's expression lanes (R-MIDI-3): the pitch wheel (`bend`, −1 … +1) or a controller (`cc0` … `cc127`, 0 … 1; `mod` is `cc1`) — linear to the next point, held before the first and after the last; a point already at that beat is moved to the value. The instruments play `bend` and `cc1` (their wheels); every lane goes out in a MIDI file. | R-MIDI-3 |
| `expr delete <pt> --lane <lane> --at <beats>` | Remove the lane's point at --at. | R-MIDI-3 |
| `expr clear <pt> [--lane <lane>]` | Remove a lane's points (--lane), or every lane's. | R-MIDI-3 |
| `expr set <pt> "<beat>:<value> …" --lane <bend\|mod\|cc<N>>` | Many points of one expression lane in ONE edit (R-ROLL-13 — the roll's Alt+wheel on Bend or Mod): each <beat>:<value> added, or a point already at that beat moved to the value, as `expr add` does. Refused whole, naming the first, when a token is not <beat>:<value>, a beat is below 0 or named twice, or a value is outside the lane's range. A point past the pattern's end grows it (R-ROLL-9). Prints how many. | R-ROLL-13 |
| `marker add <name> --at <beats> [--length <beats>] [--note <text>]` | A named place in the song (R-ARR-1 — Interstellar's marker, in beats): with --length a SECTION, else a point whose section runs to the next marker (or the song's end). On the ruler; `transport seek <mk>` goes there, `transport loop <mk>` loops its section. Prints its id. | R-ARR-1 |
| `marker rename <mk> <name> [--note <text>]` | Rename a marker (and set its --note). | R-ARR-1 |
| `marker move <mk> [--at <beats>] [--length <beats>]` | Move a marker (--at) and/or set its section's --length (0: a point again). | R-ARR-1 |
| `marker delete <mk>` | Delete a marker. | R-ARR-1 |
| `tempo add --at <beats> --bpm <20-999> [--ramp]` | Change the song's tempo (R-TEMPO-1): --bpm from --at (beats after 0; the start's tempo is `project.bpm`) on — or, with --ramp, reached there gliding from the tempo before. Every beat-to-time conversion follows the map: the render, playback, the metronome, recording, warped clips, the MIDI file. Prints its id. | R-TEMPO-1 |
| `tempo move <tp> [--at <beats>] [--bpm <20-999>] [--ramp <true\|false>]` | Move a tempo change (--at), change its --bpm, or whether it is reached gliding (--ramp true\|false). | R-TEMPO-1 |
| `tempo delete <tp>` | Delete a tempo change: the tempo before it holds on. | R-TEMPO-1 |
| `version new <name> [--base <version>] [--open]` | Make a version of the song (R-VER-1): its base resolved live with its changes on top — of main, or of --base (an earlier version, by id or name). It stores only what it changes; with --open it is opened at once (the UI's New Version is this one line). Prints its id. | R-VER-1 |
| `version list` | The versions as a tree under main: each one's changes, frozen, dangling changes, and why one does not stand. | R-VER-1 |
| `version open <version\|main>` | Open a version (or main): the song on screen and in your ears becomes it; an edit then changes only it — worked out as what it changes from its base (R-VER-2). A step of the history, not an unsaved change: a song always opens on main. One its base broke is refused, naming why. | R-VER-1 |
| `version diff <version>` | What a version changes from its base, one line each — #vset/#vunset (fields), #vdrop, #vbody (a node's notes, points or takes as one), #vorder (a rack's devices), then the nodes only it has. | R-VER-2 |
| `version freeze <version>` | Stop a version inheriting (R-VER-3): it keeps its resolution as a snapshot; while open, an edit is refused. | R-VER-3 |
| `version thaw <version>` | Inherit live again: its changes on its base as it is now. | R-VER-3 |
| `version rebase <version> [--dry-run]` | Reconcile (R-VER-3): name and prune the changes whose node its base no longer has; a frozen version's snapshot advanced to its base now, its changes on top. --dry-run names them and changes nothing. | R-VER-3 |
| `version delete <version>` | Delete a version — refused while another is based on it; the open one gives way to its base. | R-VER-1 |
| `revert <address\|node>` | Drop the open version's change at an address (`ch_2.mute`, `dv_1.filter.cutoff`, `project.bpm`) or every change to a node, so it inherits from its base again. Refused on main and where there is none. | R-VER-2 |
| `project files [--missing]` | Every file the song names — clips and their takes, a device's sample or .sfz, a frozen strip's render — in main and every version: as named, in the song's folder / outside / missing, and what uses it (a version's ids prefixed `vr_n:`). --missing: only those that cannot be read. | R-COLLECT-1 |
| `project collect [--dry-run] [--save]` | Copy every file the song names from outside its folder into <folder>/Samples/ — an .sfz with its sounds into Samples/<its name>/, their layout kept; never over a different file (" 2", " 3"…), the same bytes reused — and point every reference at the copy, in main and every version, as ONE edit (one undo; the copies stay). A missing file is named and left. --dry-run says what it would do; --save saves after. | R-COLLECT-1 |
| `project relink [<file>] [--to <file>] [--folder <dir>] [--dry-run]` | Point every reference to <file> at --to <file>, in main and every version, ONE edit; or with --folder, look for every MISSING file by its name under <dir> (the first by path order; several found, said) and relink each the same way. --dry-run says what it would do. | R-COLLECT-1 |
| `clip relink <ac> <file> [--take <n>]` | Point one audio clip's file (or its --take n's) at another — an edit of the song as open (on a version, that version's change). | R-COLLECT-1 |
| `scene add [<name>] [--at <index>]` | A row of the session grid (R-LAUNCH-1): slots launched together. --at places it (0 the top). Prints its id. | R-LAUNCH-1 |
| `scene delete <sc>` | Delete a scene and the slots in it. | R-LAUNCH-1 |
| `scene move <sc> --to <index>` | Move a scene to row --to (the others renumbered). | R-LAUNCH-1 |
| `slot add <sc> <strip> [--pattern <pt>] [--clip <ac>] [--src <file>] [--length <beats>]` | A cell of the grid: what <strip> plays when it is launched in scene <sc> — a pattern (an instrument strip's, shared as a clip's is), a file (an audio strip's), or --clip <ac>: that clip's pattern or file and length. --length: beats a loop lasts (default the pattern's, or the file span's). One a cell. Prints its id. | R-LAUNCH-1 |
| `slot delete <sl>` | Delete a slot. | R-LAUNCH-1 |
| `launch <sl\|sc>` | Launch a slot — or every slot of a scene — on the next quantum (`project.launchQuantize`: a bar, a beat, or at once): its strip plays it, looped, instead of the arrangement, until another launch, a stop or `launch back`. Live, as the keyboard is: heard, never rendered, until recorded. Stopped, the transport starts and it plays at once. A strip with no slot in the scene keeps what it plays. Not an edit. | R-LAUNCH-1 |
| `launch stop <strip\|all>` | On the next quantum the strip (or every strip in the session) plays nothing — the session's, silent. | R-LAUNCH-1 |
| `launch back [<strip>]` | On the next quantum the strip (or every strip in the session) follows the arrangement again. | R-LAUNCH-1 |
| `video set <file> [--offset <seconds>]` | The song's picture (R-VIDEO-1) — added, or another in its place: read by the host (its length, size, frame rate; a file that is no video is refused); its first frame shows --offset seconds into the song (the song's clock; negative: it began before). One a song. Prints its id. | R-VIDEO-1 |
| `video remove` | The song has no picture again. | R-VIDEO-1 |
| `preset save <dv> <name> [--replace]` | Save a device's set values (and a sampler's sound) as a preset of its type in your presets folder (R-PRESET-1) — a name you have is refused without --replace. The machine's, not the song's: no undo. | R-PRESET-1 |
| `preset load <dv> <name>` | Set a device to a preset of its type — every value back to its default, then the preset's, ONE edit; yours of a name before the factory's (R-PRESET-1). `device add --preset` and `clip add --instrument --preset` drop one in. | R-PRESET-1 |
| `preset list [type]` | The presets, yours and the factory's, by type (R-PRESET-1). | R-PRESET-1 |
| `template save <name> [--replace]` | Keep the open song as a template in your templates folder (R-PRESET-2) — as it is, every file it names made absolute; a name you have refused without --replace. The machine's, not the song's: no undo. `project new <path> --template <name>` starts a song from it. | R-PRESET-2 |
| `template list` | The song templates, yours and the factory's (R-PRESET-2). | R-PRESET-2 |
| `template delete <name>` | Delete a template of yours (a factory's is refused) — no undo (R-PRESET-2). | R-PRESET-2 |
| `preset delete <type> <name>` | Delete a preset of yours (a factory's is refused) — the machine's, no undo (R-PRESET-1). | R-PRESET-1 |
| `time insert --at <beats> --length <beats>` | Open a gap in the whole song (R-ARR-2), ONE edit: every clip, automation point, marker and the loop at or after --at moves --length beats later; a section, a looping automation's span or the loop that holds --at grows by it. A clip that starts before --at and crosses it stays (it is named — split it to open the gap through it, R-EDIT-1). The loop is the session's: undo leaves it. | R-ARR-2 |
| `time delete --from <beats> --to <beats>` | Take a span out of the whole song (R-ARR-2), ONE edit: what lies wholly inside it goes (clips, automation points, markers), what follows moves earlier by its length; a section, a looping span or the loop that crosses it shrinks. A clip that repeats its material (a note clip, an audio clip set to loop) and starts before --from is shortened by the overlap; any other clip crossing --from or --to is refused, naming it — split it first (R-EDIT-1) or move it. | R-ARR-2 |
| `pattern scale <pt> <key> <scale> \| off` | Lock a pattern to a scale (R-ROLL-11) — `pattern scale pt_1 D dorian`: a note placed (`note add`, its --chord, `notes add`) lands on the scale's nearest pitch, a tie going down (so a major chord stamped on any degree is that degree's own triad); a note moved in pitch (`note move --to-pitch`, `notes move --semi`) goes on to the scale's next pitch the way it moved. A move in time, an import, a step row, a recording and `pattern transpose` keep their pitches; notes already written stay. `off` unlocks it. The scales are under Notation. Prints its notes. | R-ROLL-11 |
| `notes set <pt> "<pitch@beat> …" [--vel <1-127>] [--chance <0-1>] [--length <beats>] [--vel-by <±n>] [--chance-by <±x>] [--length-by <±beats>]` | Set several notes' --vel, --chance and/or --length as ONE edit — the piano roll's selection. --vel-by / --chance-by / --length-by move each note's own velocity / chance / length by that much instead, kept within 1–127 / 0–1 / at least a tick (R-ROLL-13: the roll's Alt+wheel; R-ROLL-15: a selection's stems or ends dragged together). Refused whole, naming the first, when a name matches no note. | R-ROLL-11 |
| `pattern humanise <pt> [--timing <beats>] [--vel <0-127>] [--seed <n>] [--notes <"pitch@beat …">]` | Loosen the notes (R-ROLL-11): each start moved within ± --timing beats and each velocity within ± --vel (with neither: 0.02 and 8), a triangular spread from a seed — the same --seed on the same notes writes the same notes (by default a hash of the notes; printed). A note never goes before beat 0, nor onto another of its pitch (it keeps its time). --notes: only those notes (the roll's selection). | R-ROLL-11 |
| `pattern legato <pt> [--notes <"pitch@beat …">]` | End every note where the next start begins — a chord's notes together, the last at the pattern's end; an overlap is shortened as a gap is filled (R-ROLL-11). --notes: only those notes, the next start among them. | R-ROLL-11 |
| `pattern arpeggiate <pt> [--rate <beats>] [--mode <up\|down\|updown\|random>] [--octaves <1-4>] [--gate <0.05-1>] [--seed <n>] [--notes <"pitch@beat …">]` | A MIDI effect written as notes (R-ROLL-11): on every --rate step of the beat grid (0.25) where notes are held, the next pitch of what is held there — its pitches over --octaves (1), up, down, updown (the turns not repeated) or a seeded random (--seed) — --gate of a step long (1), at the held note's velocity and chance; it starts again from the first after a rest. Replaces the notes it arpeggiated (every note, or --notes); a step on another note of its pitch replaces that one. Prints how many. | R-ROLL-11 |
| `pattern import <file.mid> [--track <n>] [--at <beats>] [--lane <ln>] [--instrument <type>] [--name <text>]` | Make patterns of a Standard MIDI File (format 0/1/2; ticks or SMPTE time): one per track with notes, or --track n's alone; whole bars long; named after the track. With --lane <an instrument's track> or --instrument <type>: ONE pattern (every track merged, or --track's) and a clip of it at --at, by `clip add`'s rules — what dropping a .mid does. Prints the (first) pattern; `made:` the rest. | R-MIDI-1 |
| `pattern export <pt> <file.mid>` | Write a pattern as a MIDI file (format 1, 960 ticks a beat — Solaris's own, so it imports back exact; channel 10 when a kit plays it). | R-MIDI-1 |
| `project export-midi <file.mid>` | Write the song's notes as a MIDI file: a track per instrument strip, every note clip's pattern where the clip plays it (repeated to fill it), the song's tempo and meter. | R-MIDI-1 |
| `pattern transpose <pt> [--semi <n>]` | Move every note by --semi semitones (negative = down). Refused if a note would leave 0–127. | R-SVC-8 |
| `pattern print <pt>` | Its notes, one per line in the `notes add` notation (pitch as a name or pad), the number after `#`. | R-SVC-8 |
| `auto create <address>` | Automate a number: a new automation named "<owner> · <parameter>", ranged as it, as long as the song in whole bars and holding its value, resting at it before its clips (`.rest`) — its TRACK (a lane under its property's strip's track, else last) and ONE clip of it from beat 0 that follows its length — and the address bound to `=au_n`. Prints the id, `made:` the lane and the clip. Copy the clip as any clip (`clip duplicate`, Shift-drag, Ctrl+C/V): the copies are linked (R-AUTO-14). | R-AUTO-5 |
| `auto add [--name <text>] [--min <v>] [--max <v>] [--unit <text>] [--length <beats>] [--rest <v>]` | An automation from nothing (default range 0…1, a bar long, resting at its bottom) and no clip — `clip add --auto` places it. It moves nothing until a formula reads it. Prints the id. | R-AUTO-4 |
| `auto delete <au> [--unbind]` | Delete an automation — its copies, its clips and its tracks with it. Refused while a formula reads it, unless --unbind (those bindings are cleared). | R-AUTO-4 |
| `auto point add <au> [--at <beats>] [--value <v>] [--shape <linear\|hold\|smooth\|bezier>]` | Add a point at --at beats of the automation's OWN time (one at the same beat is replaced); one past its end grows it to the next whole beat (R-AUTO-14). Its shape governs the segment after it (a bezier point's handles start flat: speed 0, influence 33.333 %). | R-AUTO-6 |
| `auto point move <au> [--at <beats>] [--to <beats>] [--value <v>]` | Move the point at --at to another beat and/or value. | R-AUTO-6 |
| `auto point delete <au> [--at <beats>]` | Remove the point at --at. | R-AUTO-6 |
| `auto point shape <au> [--at <beats>] [--shape <linear\|hold\|smooth\|bezier>] [--speed-in <v/beat>] [--influence-in <%>] [--speed-out <v/beat>] [--influence-out <%>]` | Set how the curve leaves the point at --at. A BEZIER point is Interstellar's key (R-ANIM-2): on each side a speed — the slope there, in the automation's unit per beat — and an influence, how far into the neighbouring segment it pulls (0 < x ≤ 100 %); flags not given are kept. One line per handle gesture. | R-AUTO-10 |
| `bind clear <address>` | Clear an address's formula: it plays its own stored value again. (`set <address>=<number>` clears and sets.) | R-AUTO-1 |
| `eval <address> [--at <beats>] [--explain]` | The value an address plays at a beat (default 0); --explain shows its formula and every name it reads. | R-AUTO-8 |
| `render --out <file> [--format <wav\|flac\|mp3\|ogg\|opus>] [--rate <Hz>] [--bits <16\|24\|32f>] [--kbps <n>] [--normalize <LUFS>] [--ceiling <dBTP>] [--from <beats>] [--to <beats>] [--stems <ch,…\|all>] [--ports] [--measure] [--version <version\|main>] [--video]` | Render offline: the master to --out; with --stems, each named strip's (`all`: every strip's) post-fader output to <out>.<ch>.<ext>; with --ports, each output port to <out>.<port>.<ext>. The tail runs until −90 dBFS or 10 s. Every file starts at --from exactly: the latency of a lookahead device (a limiter) is compensated and trimmed (R-MIX-17). The format is the extension — .wav, .flac, .mp3, .ogg (Vorbis), .opus — or --format (R-EXPORT-1). --rate renders the song AT that rate (Opus: 48000, its default; MP3 to 48000); --bits 16 \| 24 (WAV and FLAC; default 24) \| 32f (WAV) — 16 and 24 TPDF-dithered; --kbps for the lossy ones (MP3 32…320, default 320; Ogg 45…500, 256; Opus 6…510, 192). --normalize gains every file alike to that integrated loudness, held so the master's true peak stays under --ceiling (dBTP, default −1) — said on a `normalize` line. --measure prints the written master's integrated loudness, the most of its momentary and short-term, its true peak and its lowest correlation (R-METER-1). --version renders that version (or main) whichever is open — every version renders by name (R-VER-4). --video writes the picture and the mix into ONE file — .mp4, .mov or .mkv: the picture's stream copied, where its offset puts it in the range rendered; the mix as AAC (FLAC in MKV) — no --format, --stems, --ports, --bits or --kbps with it (R-VIDEO-1). | R-RENDER-2 |
| `matrix print [--json]` | Every route and send at once: rows = strips, columns = destinations. | R-MIX-9 |
| `audit` | The mix report: unused strips, clips on muted strips, unreachable strips, single-input buses, offline media, unknown devices, clipping. | R-MIX-10 |
| `state print [--json] [--stable] [--compact]` | The whole AppModel; --stable omits what changes with time. --json --compact: the SONG only (no registry, machine, recents or browser), on one line; a device lists only its non-default parameters as `name=value`, a pattern its notes in the `notes add` notation. | R-SVC-2 |
| `ls` | The song as a tree of ids and names: mixers → strips (kind, devices, output, sends), the master, lanes → clips (at, length, pattern or file), patterns (length, notes, clips), automations. | R-SVC-8 |
| `show <id>` | One node's fields that differ from their defaults; a device's non-default parameters with their units (and the default); `show project` for the song. | R-SVC-8 |
| `api [--json] [--md]` | This document: every command, event, model field and device parameter. | R-API-1 |
| `assist start` | Start the user's agent (settings `agent`): it is given this song through `solaris-cc mcp --attach`. Refused where the front end cannot run one. | R-AGENT-1 |
| `assist send <text…>` | Say something to the agent (starting it first when none runs). Its reply arrives as assist.message events and in the model's assist.messages. | R-AGENT-1 |
| `assist stop` | Stop the agent and everything it started. Nothing to stop is not a refusal. | R-AGENT-1 |
| `assist agents` | Look for the agents installed on this machine; fills the model's assist.choices. | R-AGENT-1 |
| `settings set <key>=<value> …` | The MACHINE's settings (never a song's): sampleRate (new songs, and the clock device's rate), bufferSize (frames), output / input (device ids from `devices list`; empty = the system default), port.<name>=<device>:<channel> (where a song's port plays on this machine), metronome (on\|off), metronomeLevel (dB), auditionLevel (dB, the browser's preview), newBpm / newSig (what a new song starts at), reducedMotion (on\|off), showIds (on\|off: every object's id beside its name, R-UI-11), agent / agentArgs / agentSkills / agentAllowAll (R-AGENT-2: the user's agent — claude, acp:<command> or cmd:<command>; what is appended; extra skill folders; on\|off), autosave (seconds between autosaves of an unsaved song, or off — R-SAFE-1), key.<action>=<combos> (R-SET-4: a keyboard action's keys — a comma list such as "Ctrl+Shift+Z, Ctrl+Y", `none`, or `default`; a combo another action of the same keyboard has is refused naming it — the actions are in this document's Keyboard section). Saved at once. | R-SET-1 |
| `settings print [--json]` | The machine's settings. | R-SET-1 |
| `folder add <path>` | Add a sample folder to the browser's quick-access list. | R-SET-1 |
| `folder remove <path>` | Remove a sample folder from the list (the folder itself is untouched). | R-SET-1 |
| `folder move <path> [--to <index>]` | Reorder the sample folders. | R-SET-1 |
| `devices list` | List this machine's audio devices (ids for `settings set output=…`). | R-DEV-1 |
| `browse [folder] [--search <text>] [--favourites]` | List a folder for the browser: sub-folders, audio files, songs. --search <text> (R-PRESET-3): the audio files whose name holds it or that carry a tag starting with it — in the sample folders (or <folder>) eight levels down, the first 200, and the library's tagged files; --favourites: the favourites. | R-BROWSE-1 |
| `sample tag <file> <tag>` | Tag a sound in the machine's library (R-PRESET-3): a word of letters, digits or dashes, kept in lower case. No undo. | R-PRESET-3 |
| `sample untag <file> <tag>` | Take a tag off a sound (R-PRESET-3). | R-PRESET-3 |
| `sample favourite <file> [on\|off]` | Mark a sound a favourite, or not (R-PRESET-3; on when not said). | R-PRESET-3 |
| `plugins scan` | Find the VST3 plugins in the plugin folders (R-VST-12: `plugins folders`; until edited SOLARIS_VST3_PATH, else ~/.vst3, /usr/lib/vst3, /usr/local/lib/vst3) — each bundle read in a process of its own, so one that crashes loses only itself (said). Prints each found and each problem; the list is the machine's, kept. | R-VST-6 |
| `plugins list` | The VST3 plugins the last scan found (R-VST-6). | R-VST-6 |
| `plugins folders` | The folders `plugins scan` looks in, one a line (R-VST-12). | R-VST-12 |
| `plugins folder add <path>` | Look for plugins in one more folder too (R-VST-12; the machine's, kept — scan to find what is there). | R-VST-12 |
| `plugins folder remove <path>` | Stop looking for plugins in a folder (R-VST-12; the folder itself is untouched — scan to drop what it held). | R-VST-12 |
| `device reload <dv>` | Start a plugin device's process again — after a crash or an overrun took it offline — from its last state (R-VST-6). Not an edit. Prints `playing`, or `offline: <why>`. | R-VST-6 |
| `device recipes [kind]` | Drum Factory's drums, `<kind>: <name>` a line — Kick, 808, Snare, Clap, Hat, Cymbal, Tom, Perc, FX — or one kind's. A name is what `device draw <dv> --recipe` takes (R-INST-17). | R-INST-17 |
| `device draw <dv> [--data <base64 16-bit mono>] [--rate <Hz>] [--root <note>] [--recipe <name>]` | Give a device that plays a sound (Drum Factory) a sound DRAWN in its window (R-INST-15): `--data` the samples, 16-bit little-endian mono in base64 (DSP util/SampleText.h), `--rate` theirs (default the song's), `--root` the note it is tuned to. Kept as a WAV beside the song (`<song>-<dv>-drawn-<k>.wav`, never overwritten) and set as the device's sample — ONE edit, so undo gives the sound before. The song must have been saved once. `--recipe "<name>"` instead of --data: one of Drum Factory's own drums (`device recipes`), rendered at the song's rate and tuned to its own root (R-INST-17) — what its window's list does, for a shell. | R-INST-15 |
| `device table <dv> <table> [--src <file>] [--clear]` | Give a device that holds wavetables (Pulsar: `osc1`, `osc2`) a table made from a sound (R-INST-18): `--src` a file — one that already is a table (a whole number of 2048-point frames, at most 256: Serum's) is taken as it is; any other sound has its NOTE found, is cut at that note into single cycles and each made 2048 points (at most 256, spread over the sound); a sound with no clear note is refused. The cycles are kept IN the song — no file is needed after — and the oscillator's wave becomes `user`. ONE edit. `--clear` takes the table away. Prints `<table>: <frames> frames` and the note found. | R-INST-18 |
| `device label <dv> <param> [<name>]` | Give one of a device's parameters a name of the player's own (R-INST-19) — a Pulsar macro called "Brightness": kept with the device in the song and in a preset saved from it, shown where a face shows that parameter. At most 24 characters; no name takes it away. The parameter itself, its address and its value do not change. | R-INST-19 |
| `map add <cc> <address>` | Bind a MIDI control — `<n>` (0–127, on any channel) or `<ch>/<n>` (on channel 1–16) — to a number a formula can drive (R-CTRL-1): moved, it sets it over its travel (a gain by the fader law, a device parameter by its taper). One address per control. The machine's setting (`map.<cc>` in its file), not an edit. | R-CTRL-1 |
| `map remove <cc>` | Forget a MIDI control's mapping (R-CTRL-1). | R-CTRL-1 |
| `map list` | Every MIDI mapping: `<cc> <address>`, `(inert)` where the open song has no such address (R-CTRL-1). | R-CTRL-1 |
| `map learn [<address>] [--cancel]` | Wait for the next MIDI control moved and bind it — on its channel — to <address> (said: `map.learned`; its value is not taken); --cancel stops waiting (R-CTRL-1). | R-CTRL-1 |
| `device editor <dv> [--close]` | Open a plugin device's OWN editor in a window of its own — the plugin's process makes it (R-VST-6) — or, with --close, close it. What is turned there reaches the song as `set <dv>.p<id>`. Not an edit. Prints `open` or `closed`. | R-VST-6 |
| `recents remove <path>` | Take a song off Home's recent list (the file is untouched). | R-HOME-1 |
| `transport play [--from <beats>] [--clip <ac>] [--loop]` | Play on the clock device (settings output), from --from or where the transport stands. Edits while playing are heard: a gain, a pan, a mute, a solo, a device parameter at once; anything structural by a new engine swapped in at the same position — but an edit of notes only (a note, a lane point, a pattern's length) reaches the playing engine as notes: what sounds rings on, and a note placed around the position is not struck (R-PLAY-4). --clip plays from that clip's start, the whole song sounding there and going on past its end (the piano roll's play, R-ROLL-6); with --loop its span loops and follows the clip as it is edited. Either way the song's own loop waits, and comes back at `transport stop`, a plain `transport play` or a `transport loop`. | R-PLAY-1 |
| `transport stop [--return]` | Stop; the transport stays where it was heard — or, with --return, goes back to the cue: where the time bar was last put (a seek, or a play's --from or --clip; `transport.cue`). A plain stop's place is temporary: the next play starts there but the cue stays. | R-TIME-7 |
| `transport seek <beats\|mk>` | Move the transport (playing or not) — to a beat, or to a marker (R-ARR-1). | R-TIME-4 |
| `midi devices` | This machine's MIDI inputs (ALSA sequencer ports), each marked when Solaris listens to it — the names `settings set midiInputs=` takes. | R-MIDI-2 |
| `midi add <name> [--from <device\|port,…>] [--transpose <semitones>] [--low <pitch>] [--high <pitch>] [--channel <1-16\|any>]` | Name a MIDI port (R-MIDI-4): what a song and a macro call it, whatever hardware feeds it — `midi add midi1 --from "microKEY-49 MIDI 1"`, `midi add midi10 --from midi1`. Its filter: a channel, the keys from --low to --high as they arrive, then --transpose. The machine's setting, not an edit. | R-MIDI-4 |
| `midi set <name> [--from <device\|port,…>] [--transpose <semitones>] [--low <pitch>] [--high <pitch>] [--channel <1-16\|any>] [--on <on\|off>] [--name <name>]` | Change a named MIDI port: what feeds it (--from none: nothing), its filter, --on off to pass nothing, --name to call it something else (the ports it feeds follow). | R-MIDI-4 |
| `midi remove <name>` | Forget a named MIDI port; ports it fed lose that source. | R-MIDI-4 |
| `midi ports` | Every named MIDI port: what feeds it, its keys, its transpose (and the live shift on top). | R-MIDI-4 |
| `midi learn [<name>] [--cancel]` | Take a named port's range from the next two keys pressed on what feeds it — its lowest and its highest; --cancel stops waiting. | R-MIDI-4 |
| `midi transpose <name> <+n\|-n\|n>` | Shift a named port LIVE, on top of its own transpose: +n and -n step, a plain number sets (0: none). The session's, never saved — what a macro uses. Keys held keep the note they began. | R-MIDI-4 |
| `midi panic` | End every note the keyboards hold. | R-MIDI-4 |
| `macro add [<name>] [--port <midi port\|any>] [--note <pitch>] [--cc <0-127>] [--do <lines>] [--again <lines>] [--through] [--learn]` | A macro (R-CTRL-3): when --note (the key as pressed on the device, before any filter) or --cc (as it rises past half) of the named MIDI port --port comes, run --do — command lines, `;` between them: set, midi, transport, launch, strip arm, meters clear. --again: what the next press runs instead, in turn. Its key makes no sound unless --through. --learn: the next key or control used becomes its trigger (`macro learn`). Prints its id. | R-CTRL-3 |
| `macro set <mc> [--name <name>] [--port <midi port\|any>] [--note <pitch>] [--cc <0-127>] [--do <lines>] [--again <lines>] [--through <on\|off>] [--on <on\|off>]` | Change a macro: its trigger, its lines (--again none: no second press), whether its key sounds, --on off to rest it. | R-CTRL-3 |
| `macro delete <mc>` | Delete a macro. | R-CTRL-3 |
| `macro list` | Every macro: its trigger and its lines. | R-CTRL-3 |
| `macro run <mc>` | Run a macro as its trigger would. A line that is refused is said; the others still run. | R-CTRL-3 |
| `macro learn [<mc>] [--cancel]` | Capture: the next key or control used on a MIDI device becomes the macro's trigger (on its --port when it has one, else on the first named port that device feeds); --cancel stops waiting. | R-CTRL-3 |
| `macro record [<mc>] [--stop] [--cancel]` | Record what a macro does by doing it: every value set until `macro record --stop` becomes its lines, and the values they had before become its second press. --cancel keeps nothing. | R-CTRL-3 |
| `knob add [<name>] [--value <0-1>] [--link <address>] [--port <midi port\|any>] [--cc <0-127>] [--learn]` | A macro knob (R-CTRL-4): a position 0 … 1 at `<kn>.value`, turned by CC --cc of the named MIDI port --port, and followed by the numbers linked to it. --link: a number it moves at once (it then takes that number's name and place). --learn: the next control moved turns it (`knob learn`). Prints its id. | R-CTRL-4 |
| `knob set <kn> [--name <name>] [--value <0-1>] [--port <midi port\|any>] [--cc <0-127\|none>]` | Change a macro knob: its name, its position, the MIDI control that turns it (--cc none: none). | R-CTRL-4 |
| `knob delete <kn> [--unbind]` | Delete a macro knob; what it moved stays where it is. Refused while a formula written by hand reads it, unless --unbind. | R-CTRL-4 |
| `knob list` | Every macro knob: its position, its MIDI control, and every number it moves with its range. | R-CTRL-4 |
| `knob link <kn> <address> [--from <value>] [--to <value>]` | Make a number follow a macro knob: --from at its bottom, --to at its top (--from above --to: the other way round), else the number's whole range — a gain, from silence to where it stands. It becomes a formula: `lerp`, `glide` for a logarithmic number, `fade` for a gain. A knob's FIRST link moves the knob to where the number is. Again on a linked number: its range changed, or another knob takes it. | R-CTRL-4 |
| `knob unlink <kn> <address>` | The number no longer follows the knob; it stays at the value it has. | R-CTRL-4 |
| `knob learn [<kn>] [--cancel]` | Capture: the next MIDI control moved turns this macro knob from then on, on the first named port that device feeds; --cancel stops waiting. | R-CTRL-4 |
| `pin add <address>…` | Show numbers on their line of the Live screen (R-LIVE-5), after those pinned already: a device's parameter, a strip's gain or pan, a send's gain. The song keeps them; the sound is not touched. A line with none pinned shows what its macros and knobs move. Prints their ids. | R-LIVE-5 |
| `pin delete <pn\|address>` | The number is no longer pinned. | R-LIVE-5 |
| `pin list` | Every live line and the numbers it shows, pinned or chosen for it. | R-LIVE-5 |
| `meters clear` | Clear the meters: every clip light and held peak, and the master's true peak and integrated loudness start again (the song is not edited; a click on a clip light). | R-METER-2 |
| `transport record [--from <beats>] [--count-in <bars>] [--overdub] [--strip <ch>]` | --strip <ch> (R-REC-4): arm that line first (an instrument or an audio line with an input) — the track the user chose; with no --strip and nothing armed, the song's first input line is armed. Play and record the armed strip's keyboard (R-MIDI-2): at `transport stop` what was played becomes a new note clip on its track from the bar it began in — or, with --overdub, notes added to the strip's clip under the start — each note where it was HEARD, its start on the `recordQuantize` grid; one undo takes it back. --count-in (else `settings countIn`) bars of click first, the song waiting. With an AUDIO line armed (R-REC-1): its input from where recording begins to the stop, written beside the song (`Recordings/<strip> <n>.wav`) and put on the strip as a clip where it began — moved earlier by the output's and the input's latency, kept only inside `transport punch` — one undo. And what the session grid plays (R-LAUNCH-1) — with nothing armed, only that: each strip's span lands as clips on its lane, its own clips under it cut, so the song plays back what was heard. | R-MIDI-2 |
| `clip comp <ac> --take <n> [--from <beats>] [--to <beats>]` | Choose which take plays where (R-REC-2): take <n> (1-based) from --from to --to (song beats; the whole clip without them) — ONE edit, the range overwriting what it covers. Where no range says, the last take plays; the seams are crossfaded 5 ms. A loop recording makes the takes. | R-REC-2 |
| `clip split <ac> --at <beats>` | Cut an audio clip in two at --at (song beats, inside it) — ONE edit (R-EDIT-1): the first half keeps the id and the fade in, the second (printed) begins at --at with the fade out; together they play what the one did. A reversed clip's first half is its span's end; a clip with takes keeps them all, its comp divided. A looping clip is cut only where a repetition begins; a note clip not at all (its notes are its pattern's). | R-EDIT-1 |
| `clip consolidate <ac> [<ac> …]` | Join audio clips of one strip into ONE (R-EDIT-1): what they play — gain, fades, crossfades, reverse, comps — rendered raw (before the strip's devices, fader and pan) from the first's start to the last's end, written beside the song as Bounces/<strip> <n>.wav (32-bit float) and put in their place on the first's lane; one edit, the new clip printed. A note clip is refused (a strip's bounce is R-PERF-3). | R-EDIT-1 |
| `clip separate <ac>` | Split an audio clip's sound into what sustains and what strikes (R-ASSIST-1): what it plays, raw (as `clip consolidate` renders it — before its strip's devices, fader and pan), separated by the DSP library (REQ-analysis-2: median filtering, soft masks — the two sum back to the clip), written beside the song as Separated/<name> harmonic <n>.wav and … percussive <n>.wav (32-bit float); the clip replaced by two clips at its place, on two new lanes under its own, each on a new strip of its own (R-MIX-2) — ONE edit, the harmonic clip printed. A note clip is refused. | R-ASSIST-1 |
| `clip to-midi <ac> [--instrument <type>]` | An audio clip's melody as notes (R-ASSIST-1): what it plays, raw, transcribed by the DSP library (REQ-analysis-3: one note at a time — YIN's pitch, a note where one lasts 60 ms or more, split where a new attack is heard, its velocity from its loudest moment) into a pattern "<name> notes" on a new instrument track (--instrument <type>, the synth unless named) at the clip's place, on a new lane under its own; the notes in beats through the song's tempo map — ONE edit, the new clip printed. Refused when no note is heard (chords, noise, silence). | R-ASSIST-1 |
| `chords detect [<ac>]` | The song's chords, found (R-ASSIST-1): from an audio clip's sound (raw), or with no clip from the whole song's mix (rendered as `render` does, to the song's end) — the DSP library's chroma, beat by beat of the tempo map (REQ-analysis-4: the 24 major and minor triads; a chord changes only where the change holds) — replacing the chords that were in that span (one across its edge keeps what lies outside it); where no chord is heard, none. ONE edit; prints how many and their names, `chords.detected` says it. Refused when nothing is heard and nothing was there. | R-ASSIST-1 |
| `chords clear` | Take every chord out of the song (R-ASSIST-1) — ONE edit; refused when it has none. | R-ASSIST-1 |
| `clip slice <ac> [--every <beats>] [--transients] [--sensitivity <0-1>]` | Cut an audio clip into clips (R-EDIT-1): --every <beats> from its start, or --transients where a sound begins (the DSP library's onset detector, REQ-onset-1; --sensitivity 0 … 1, 0.5) — ONE edit, the clips printed. A looping clip is not sliced. | R-EDIT-1 |
| `transport punch <from\|off> [to]` | Punch in and out (R-REC-1): a recording keeps only what the song plays from <from> to <to> beats, and its clip starts at <from>; `off` keeps it all. The session's, as the loop. | R-REC-1 |
| `transport loop <from\|off\|mk> [to]` | Loop between two beats while playing — or a marker's section (R-ARR-1: its length, else to the next marker); `off` ends it. | R-TIME-4 |
| `transport mono <on\|off>` | The mono check: what the speakers get folded to mono (each output pair's L = R = their mean) while on — the listener's, never a render or an export, not kept in the song; `transport.mono` says it. | R-MIX-20 |
| `audition <file\|stop>` | Hear a sample now, outside the song (the browser's preview): through the output device at the audition level, to its end; `stop` ends it. Not an edit, never in a render. | R-EDM-9 |
| `wait <seconds>` | Let time pass (playback goes on, the model's transport and meters update) — for scripts that listen. | R-PLAY-3 |

## Addresses (`set` / `get`)

| address | value |
|---|---|
| `project.name` · `project.bpm` · `project.sig` · `project.masterGain` · `project.sampleRate` | text · 20…999 · n/d · dB · Hz |
| `project.launchQuantize` · `<scene>.name` · `<slot>.name` · `.length` · `.gain` (R-LAUNCH-1) | bar / beat / none — where a launch lands · text · text · beats a loop lasts (0: the pattern's or the file's) · dB |
| `<strip>.name` · `.gain` · `.pan` · `.mute` · `.solo` · `.colour` | text · dB (−120…12) · −1…1 · bool · bool · −1…15 |
| `<strip>.phase` · `.width` · `.soloSafe` (R-MIX-20) | on/off (its polarity, after its rack) · % 0 … 200 (0 one channel, 200 the side doubled) · bool, a bus's only (a solo never silences it) |
| `<strip>.midi` (R-MIDI-5) | the named MIDI port an instrument is fixed to (`midi ports`), or `none`: it plays that port whatever strip is armed; a name this machine lacks is kept, and said |
| `<strip>.vca` (R-MIX-19) | the VCA it follows — a strip of kind vca, by id or name — or `none`; a VCA's own gain adds to its members', its mute and solo are theirs; a VCA has no `.pan` and follows no VCA |
| `<clip>.name` · `.at` · `.length` · `.fadeIn` · `.fadeOut` · `.gain` · `.loop` · `.in` · `.out` · `.reverse` · `.warp` · `.bpm` · `.pitch` · `.offset` | text · beats · beats · beats · beats · dB · bool · s · s · bool (audio, R-EDIT-1) · bool · bpm 20 … 999 · semitones −24 … +24 (audio, R-WARP-1) · beats into its pattern (a note clip's, R-LAUNCH-1); an automation clip has `.name` · `.at` · `.length` only (R-AUTO-14) |
| `<lane>.name` · `.colour` · `.strip` (`<ch>` an instrument: the lane is its track; `none`: plain — R-LANE-3) · `<mixer>.name` · `<send>.gain` · `.pre` · `.sidechain` (a key, R-MIX-15) · `<sampler>.sample` (its sound, a file; R-EDM-8) · `<pattern>.name` · `.length` · `<port>.name` · `.channels` | |
| `<video>.offset` (R-VIDEO-1) | seconds on the song's clock (the tempo map's) its first frame shows, −36000 … 36000 — negative: it began before the song |
| `<video>.at` (R-VIDEO-1) | the beat its first frame shows on — set, it moves the offset through the tempo map (before beat 0, at beat 0's tempo); the lane's drag |
| `<version>.name` (R-VER) | text — never `main`, one per version; set on the version itself, never recorded as a change of the open one |
| `<lane group>.name` · `.folded` · `<lane>.group` (R-ARR-3) | text · `on` (one row) / `off` · `<lg>` joins it (gathered with it) / `none` leaves it (placed after it) |
| `<device>.bypass` · `<device>.<param>` | bool · any parameter of its type below, in its unit; a choice by name |
| `<device>.<reading>` (read only, R-FX-17) | what a device that measures reads now while playing — a tuner's `frequency`, `note`, `cents`, `level`; 0 stopped; a `set` is refused |
| `<plugin device>.p<id>` (type `vst3`, R-VST-6) | 0 … 1 — another maker's plugin's parameter by its id (its title is `devices[].params[].label`); read: also `.plugin` (its class id) |
| `<automation>.name` · `.unit` · `.min` · `.max` · `.length` · `.rest` (read: also `.from` · `.points` · `.of`) | text · text · number · number · beats > 0 (its own time; a clip longer repeats it) · in its range (before its first clip) — R-AUTO-14; `.loop`/`.at` refused (R-AUTO-12 withdrawn) |
| `<knob>.value` · `.name` (read: also `.port` · `.cc`) (R-CTRL-4) | 0 … 1, a macro knob's position — a number like any other: automated, read by a formula (`lerp(a, b, kn_1.value)` straight, `glide(…)` in ratios, `fade(…)` dB in loudness) · text |
| any NUMBER above (a strip's gain/pan, a send's gain, `project.masterGain`, a numeric device parameter) `=<formula>` | binds it (R-AUTO-1): numbers, `+ - * / ^ ( )`, `sin cos tan abs sign min max clamp lerp glide fade pow exp log sqrt floor ceil round frac`, `pi`, `beat bar bpm t`, an automation id (`au_1`), another numeric address (a link), a strip's LEVEL (`ch_1.level`: its output's envelope, 0 … 1, up in 2 ms and down in 120 — read only, heard only while the song plays or renders, R-AUTO-15: `dv_3.band1.gain==0-9*ch_1.level` ducks a band by a kick). `get` prints the formula; a plain number clears it |

## Notation (R-SVC-8)

| what | written | e.g. |
|---|---|---|
| a pitch (`--pitch`, `--to-pitch`, a note) | a number 0–127, a name — a letter, `#`/`b`, an octave; C4 = 60, c-1 = 0 — or a kit's pad (below, case and `-` ignored) | `60` · `C4` · `F#3` · `Bb2` · `kick` · `closed-hat` |
| a note (`notes add`) | `<pitch>@<beat>[:<length>[:<vel>[:<chance>]]]`; an empty field keeps the default; the chance 0 … 1 (R-ROLL-11) | `C4@0:0.5:90` · `kick@1` · `E4@2::70` · `hat@1.5:::0.5` |
| a step row (`pattern steps`) | `x` a note, `X` an accent (127), `.` or `-` a rest; spaces and `\|` ignored | `x...x...x...X...` |
| a chord (`note add --chord`) | a root (`C`, `F#`, `Bb`) then a quality below; the root sits in `--octave` (4) | `Cm7` · `F#dim` · `Bbmaj7` |

| chord quality | semitones | |
|---|---|---|
| `C` · `Cmaj` · `CM` | 0 4 7 | major |
| `Cm` · `Cmin` · `C-` | 0 3 7 | minor |
| `C5` | 0 7 | power (root and fifth) |
| `Cdim` | 0 3 6 | diminished |
| `Caug` · `C+` | 0 4 8 | augmented |
| `Csus2` | 0 2 7 | suspended second |
| `Csus4` · `Csus` | 0 5 7 | suspended fourth |
| `C6` | 0 4 7 9 | major sixth |
| `Cm6` | 0 3 7 9 | minor sixth |
| `C7` | 0 4 7 10 | dominant seventh |
| `Cmaj7` · `CM7` | 0 4 7 11 | major seventh |
| `Cm7` · `Cmin7` · `C-7` | 0 3 7 10 | minor seventh |
| `Cmmaj7` | 0 3 7 11 | minor-major seventh |
| `Cdim7` | 0 3 6 9 | diminished seventh |
| `Cm7b5` | 0 3 6 10 | half-diminished |
| `C7sus4` | 0 5 7 10 | dominant seventh, suspended fourth |
| `Cadd9` | 0 4 7 14 | major, added ninth |
| `Cmadd9` | 0 3 7 14 | minor, added ninth |
| `C9` | 0 4 7 10 14 | dominant ninth |
| `Cmaj9` | 0 4 7 11 14 | major ninth |
| `Cm9` | 0 3 7 10 14 | minor ninth |

| a scale (`pattern scale`, R-ROLL-11) | its pitch classes above the key | |
|---|---|---|
| `major` · `ionian` | 0 2 4 5 7 9 11 | major |
| `minor` · `aeolian` · `natural-minor` | 0 2 3 5 7 8 10 | natural minor |
| `harmonic-minor` | 0 2 3 5 7 8 11 | harmonic minor |
| `melodic-minor` | 0 2 3 5 7 9 11 | melodic minor (rising) |
| `dorian` | 0 2 3 5 7 9 10 | dorian |
| `phrygian` | 0 1 3 5 7 8 10 | phrygian |
| `lydian` | 0 2 4 6 7 9 11 | lydian |
| `mixolydian` | 0 2 4 5 7 9 10 | mixolydian |
| `locrian` | 0 1 3 5 6 8 10 | locrian |
| `major-pentatonic` · `pentatonic` | 0 2 4 7 9 | major pentatonic |
| `minor-pentatonic` | 0 3 5 7 10 | minor pentatonic |
| `blues` | 0 3 5 6 7 10 | blues (minor pentatonic and the flat fifth) |

A groove (`pattern quantize --groove`, R-ROLL-11) is a cycle of grid steps from beat 0, each moved by its offset (a fraction of a step, + late) and its velocity scaled by its accent — empirical, shaped by ear.

| groove | step | offsets | accents | |
|---|---|---|---|---|
| `mpc-54` | 0.25 | 0.0 0.08 | 1.0 1.0 | the MPC's 54 % sixteenth swing |
| `mpc-58` | 0.25 | 0.0 0.16 | 1.0 1.0 | the MPC's 58 % sixteenth swing |
| `mpc-62` | 0.25 | 0.0 0.24 | 1.0 1.0 | the MPC's 62 % sixteenth swing |
| `mpc-66` | 0.25 | 0.0 0.32 | 1.0 1.0 | the MPC's 66 % — a sixteenth triplet |
| `shuffle` | 0.5 | 0.0 0.3333333333333333 | 1.0 0.8 | an eighth-note triplet shuffle, the off-beat softer |
| `hip-hop` | 0.25 | 0.0 0.2 0.05 0.25 | 1.0 0.7 0.85 0.65 | laid back: sixteenths late, the off-beats more, the weak ones soft |
| `house` | 0.25 | 0.0 0.02 -0.03 0.08 | 1.0 0.55 0.9 0.7 | the off-beat eighth early and loud, the last sixteenth late |
| `push` | 0.5 | 0.0 -0.12 | 1.0 0.9 | the off-beat eighths early — ahead of the beat |
| `lazy` | 0.25 | 0.0 0.1 0.06 0.14 | 1.0 0.8 0.9 0.75 | every sixteenth behind the beat, the off-beat most |

## Keyboard (R-SET-4)

Every shortcut is an action; `settings set key.<id>=<combos>` gives it this machine's keys (`none` takes them all away, `default` gives these back). A combo is `[Ctrl+][Alt+][Shift+]<key>` — the key A–Z, 0–9, F1–F12, Backspace, Tab, Enter, Escape, Space, PageUp, PageDown, End, Home, Left, Up, Right, Down, Insert, Delete, Semicolon, Equal, Comma, Minus, Period, Slash, Backquote, BracketLeft, Backslash, BracketRight, Quote — and a list is comma-separated (`"Ctrl+Shift+Z, Ctrl+Y"`, quoted for its space). Transport, Song and Lanes are one keyboard and the piano roll another: a combo means one action on each, and the roll's shadow the song's while a roll has the keys. `settings.keys` in the model is every action with its keys now.

| action | area | what | default |
|---|---|---|---|
| `transport.play` | Transport | Play / stop — back to where the time bar was put | Space |
| `transport.record` | Transport | Record / stop — the armed line, or the first input line | R |
| `transport.stopHere` | Transport | Stop here | Ctrl+Space |
| `transport.toStart` | Transport | To the start | Enter |
| `song.new` | Song | New song | Ctrl+N |
| `song.open` | Song | Open a song | Ctrl+O |
| `song.save` | Song | Save | Ctrl+S |
| `song.saveAs` | Song | Save as | Ctrl+Shift+S |
| `song.undo` | Song | Undo | Ctrl+Z |
| `song.redo` | Song | Redo | Ctrl+Shift+Z, Ctrl+Y |
| `song.settings` | Song | Settings | Ctrl+Comma |
| `lanes.delete` | Lanes | Delete the clip | Delete, Backspace |
| `lanes.duplicate` | Lanes | Duplicate the clip | Ctrl+D |
| `lanes.copy` | Lanes | Copy the clip | Ctrl+C |
| `lanes.paste` | Lanes | Paste it at the time bar | Ctrl+V |
| `lanes.split` | Lanes | Split the clip at the time bar | Ctrl+E |
| `roll.selectAll` | Piano roll | Select all | Ctrl+A |
| `roll.deselect` | Piano roll | Deselect | Escape |
| `roll.delete` | Piano roll | Delete | Delete, Backspace |
| `roll.duplicate` | Piano roll | Duplicate | Ctrl+D |
| `roll.copy` | Piano roll | Copy | Ctrl+C |
| `roll.paste` | Piano roll | Paste | Ctrl+V |
| `roll.up` | Piano roll | Up a semitone | Up |
| `roll.down` | Piano roll | Down a semitone | Down |
| `roll.octaveUp` | Piano roll | Up an octave | Shift+Up |
| `roll.octaveDown` | Piano roll | Down an octave | Shift+Down |
| `roll.left` | Piano roll | Earlier by the snap | Left |
| `roll.right` | Piano roll | Later by the snap | Right |

## Events

Each is one line: `[evt] <name> key=value …` — the log line, the `--watch` stream.

| event | fields | when |
|---|---|---|
| `info` | text | A note worth logging; carries no state. |
| `error` | why | Something failed. Also set as AppModel.lastError. |
| `assist.state` | state, agent | R-AGENT-1: the user's agent is off \| starting \| ready \| busy \| failed. |
| `assist.message` | role, text | R-AGENT-1: one message of the conversation: user \| agent \| tool \| error \| info. A streamed reply repeats with the text so far. |
| `command.rejected` | line, why | A line was refused (R-SVC-3): unknown verb, flag, address or parameter; a refused edit. |
| `screen.changed` | screen | home \| project. |
| `project.opened` | path, strips, clips | A song is open. |
| `project.saved` | path | The .slp was written. |
| `project.synced` | how, theirs, mine, conflicts, renamed | The song's file changed under it and the song followed (R-COLLAB-1): how = reloaded (nothing unsaved here) \| merged; theirs and mine = the changes each side brought; conflicts = the nodes asked about; renamed = new ids of mine renumbered. |
| `project.closed` |  | Back to Home. |
| `project.changed` | what, node | A node was added, removed, moved or re-routed. what = e.g. strip.added, clip.moved, route.set. Every node a command makes is announced, one event each (R-SVC-8). |
| `params.changed` | address, value | An address was written; value is what was STORED, canonical (a value out of range is refused, never clamped — R-SVC-8). |
| `render.finished` | out, frames, peak | A render was written; peak is the master's, dBFS. |
| `render.failed` | why | A render stopped with an error. |
| `audit.report` | findings | How many findings `audit` printed. |
| `settings.changed` | what | A machine setting changed and was saved: sampleRate, bufferSize, output, input, port.<name>, folders, pluginFolders (R-VST-12), key.<action> (R-SET-4) … |
| `devices.changed` | count | `devices list` found this many devices. |
| `browse.changed` | path, entries | The browser now lists this folder — or, a search (path `search:<text>` / `favourites`), what it found. |
| `library.changed` | path, tags | R-PRESET-3: a file's tags (favourite among them) changed and were saved; tags comma-separated, '' none. |
| `plugins.changed` | count, problems | R-VST-6: a scan found this many plugins; problems: bundles that could not be read. |
| `plugin.offline` | device, why | R-VST-6: a song's plugin is not playing — it never started, crashed or overran its budget; an effect passes dry, an instrument is silent (`device reload <dv>`). Said once. |
| `surface.changed` | protocol, connected, bank, why | R-CTRL-2: the control surface connected (1) or not (0, why), or moved to another bank of eight. |
| `map.learned` | cc, address | R-CTRL-1: the MIDI control moved during a `map learn` is bound to the address (on its channel: `<ch>/<n>`). |
| `midi.range` | port, low, high | R-MIDI-4: the two keys pressed during a `midi learn` are the port's range. |
| `midi.shifted` | port, shift | R-MIDI-4: a named port's live transpose, in semitones. |
| `macro.learned` | macro, port, trigger | R-CTRL-3: the key or control used during a `macro learn` is its trigger (`note 36`, `cc 20`). |
| `macro.ran` | macro, press | R-CTRL-3: a macro ran — press 1 its lines, 2 its second press's. |
| `knob.learned` | knob, port, cc | R-CTRL-4: the MIDI control moved during a `knob learn` turns that macro knob. |
| `plugin.editor` | device, open | R-VST-6: a plugin's own editor window opened (1) or closed (0) — by `device editor`, or its window's own close. |
| `recents.changed` | count | Home's recent songs changed. |
| `transport.changed` | playing, position, loop | Play, stop, seek or loop: playing 1/0, position in beats, loop `from-to` or `off`. |
| `audition.changed` | file, playing | A sample previewed from the browser started (playing 1) or ended — stopped, or to its end (playing 0). |
| `note.previewed` | strip, pitch | A note was heard through a strip, outside the song (`note preview`, the piano roll's sound — R-ROLL-7). |
| `project.autosaved` | path | The unsaved song was written beside it (`<song>.autosave`, R-SAFE-1). |
| `project.recovery` | path, age | The song just opened has an autosave newer than it (age in seconds) — `project recover` restores it, `project discard-recovery` drops it (R-SAFE-2). |
| `record.finished` | clip, notes, seconds, takes | A recording landed: its notes in this clip ('' — nothing was played) (R-MIDI-2); an audio take, how long it is (R-REC-1); how many takes a looped recording made (R-REC-2). |
| `strip.armed` | strip | The MIDI keyboard plays this strip now ('' — none); the session's, not the song's (R-MIDI-2). |
| `chords.detected` | n, from, to | R-ASSIST-1: `chords detect` found n chords between beats from and to, replacing what was there (an edit's: said once it lands, after its chord.added lines). |
| `meters.cleared` |  | The clip lights and held peaks are out; the master's true peak and integrated loudness start again (R-METER-2). |

## Model (`state print --json`)

| field | type | meaning |
|---|---|---|
| `screen` | string | home \| project |
| `projectPath` | string | the open .slp |
| `projectName` | string | the song's name |
| `dirty` | bool | unsaved changes |
| `bpm` | number | tempo |
| `sig` | string | meter, n/d |
| `sampleRate` | int | the project's rate |
| `masterGain` | number | dB |
| `masterGainFormula` | string | the formula driving it, "" = none (R-AUTO-1) |
| `undoLabel` | string | what `undo` would take back, "" = nothing (R-EDM-1) |
| `redoLabel` | string | what `redo` would put back |
| `undoDepth` | int | edits `undo` can take back |
| `redoDepth` | int | steps `redo` can put back (down the newest branches) |
| `history` | object[] | the song's history TREE, oldest first (R-HIST-2) — what `history` prints |
| `history[].id` | int | never reused while the song is open; `history jump <id>` |
| `history[].parent` | int | -1 at the root (the song as it was opened or made) |
| `history[].label` | string | what made it: the command (`set ch_2.gain`), or New song / Opened |
| `historyCurrent` | int | the node the song is now (-1: no song) |
| `recovery` | string | the open song's path when it has an autosave newer than it — `project recover` restores it (R-SAFE-2) |
| `recoveryAge` | number | how old that autosave is, seconds (-1: none) *(not in `--stable`)* |
| `masterOut` | string[] | the port ids the master feeds |
| `mixers` | object[] | mixer pages in order |
| `mixers[].id` | string |  |
| `mixers[].name` | string |  |
| `mixers[].order` | int | processing and tab order |
| `mixers[].strips` | string[] | its strips in processing order |
| `strips` | object[] | every strip, in processing order |
| `strips[].id` | string |  |
| `strips[].name` | string |  |
| `strips[].kind` | string | audio \| instrument \| bus |
| `strips[].mixer` | string | the mixer it lives on (resolved) |
| `strips[].order` | int | position on its mixer |
| `strips[].out` | string | master, a strip id, or a port id (resolved) |
| `strips[].gain` | number | dB |
| `strips[].pan` | number | −1 … +1 |
| `strips[].gainFormula` | string | the formula driving the gain, "" = none (R-AUTO-1) |
| `strips[].panFormula` | string | the formula driving the pan, "" = none |
| `strips[].mute` | bool |  |
| `strips[].solo` | bool |  |
| `strips[].input` | string | R-REC-1: the input port it monitors and records; empty = none |
| `strips[].midi` | string | R-MIDI-5: the named MIDI port it is fixed to; empty = the keyboard reaches it when armed |
| `strips[].midiProblem` | string | … why that port brings nothing on this machine; empty = it does |
| `strips[].monitor` | string | R-REC-1: auto (heard while armed and stopped or recording) \| on \| off |
| `strips[].audible` | bool | false when muted or silenced by another strip's solo (R-MIX-7) |
| `strips[].colour` | int | an index into the track colours: its own, else from its id — never −1 |
| `strips[].sends` | object[] | its sends |
| `strips[].sends[].id` | string |  |
| `strips[].sends[].to` | string | a strip on a later mixer, master, or a port |
| `strips[].sends[].gain` | number | dB |
| `strips[].sends[].pre` | bool | pre-fader |
| `strips[].sends[].gainFormula` | string | the formula driving the send's gain, "" = none |
| `strips[].sends[].sidechain` | bool | a sidechain key: into the target's compressors' detectors, not its input (R-MIX-15) |
| `strips[].devices` | object[] | the rack, in order (an instrument strip's first is its instrument) |
| `strips[].devices[].id` | string |  |
| `strips[].devices[].type` | string | the DSP registry type |
| `strips[].devices[].label` | string | the registry's label |
| `strips[].devices[].instrument` | bool |  |
| `strips[].devices[].bypass` | bool |  |
| `strips[].devices[].takesSample` | bool | it plays a recorded sound (a sampler, R-EDM-8) |
| `strips[].devices[].takesDefinition` | bool | R-INST-9: … its sample an instrument's definition — an .sfz naming its sounds (a multi-sample) |
| `strips[].devices[].sample` | string | that sound, as stored (relative to the song); "" = none |
| `strips[].devices[].labels` | object[] | R-INST-19: the player's own names for its parameters (`device label`); absent when it has none |
| `strips[].devices[].labels[].param` | string | the parameter ("macro.1") |
| `strips[].devices[].labels[].name` | string | its name ("Brightness") |
| `strips[].devices[].tables` | object[] | R-INST-18: the wavetables it holds, one per name its type has (Pulsar: osc1, osc2); empty for most |
| `strips[].devices[].tables[].name` | string | the table's name — `device table <dv> <name> --src <file>` gives it one |
| `strips[].devices[].tables[].label` | string | the sound it was made from (to show); "" = none given |
| `strips[].devices[].tables[].hz` | number | the note found in that sound; 0 = it was a table already |
| `strips[].devices[].tables[].frames` | int | its cycles (2048 points each); 0 = none given — `user` plays the basic table |
| `strips[].devices[].tables[].meshFrames` | int | the table thinned to draw: this many frames … |
| `strips[].devices[].tables[].meshPoints` | int | … of this many points |
| `strips[].devices[].tables[].mesh` | number[] | … −1 … 1, frame after frame |
| `strips[].devices[].known` | bool | false when this build's registry lacks the type (kept, not played) |
| `strips[].devices[].lastChanged` | string | the parameter last written, by anyone (R-WIN-2) |
| `strips[].devices[].plugin` | string | R-VST-6: type vst3 — another maker's plugin, its class id (its name is `label`); "" = a registry device |
| `strips[].devices[].offline` | bool | R-VST-6: the plugin is not playing (never started, crashed, overran) — an effect passes dry, an instrument is silent |
| `strips[].devices[].why` | string | R-VST-6: why it is offline (`device reload <dv>` starts it again) |
| `strips[].devices[].editor` | bool | R-VST-6: the plugin's own editor window is open (`device editor <dv>`) |
| `strips[].devices[].readings` | object[] | R-FX-17: what it measures (a tuner's pitch) — the registry's readings; absent for a device that measures nothing |
| `strips[].devices[].readings[].name` | string | the key `get <dv>.<name>` reads it by |
| `strips[].devices[].readings[].label` | string | for a person |
| `strips[].devices[].readings[].unit` | string | "Hz", "dB", "ct", "" (a number: a tuner's note is a MIDI number) |
| `strips[].devices[].readings[].value` | number | as heard now, while playing; 0 stopped *(not in `--stable`)* |
| `strips[].devices[].groups` | object[] | R-UI-12: its parameter groups' titles, the registry's — `prefix` (before a parameter's dot, "" for none) and `label` |
| `strips[].devices[].groups[].prefix` | string | the prefix before a parameter's dot; "" = the parameters with none |
| `strips[].devices[].groups[].label` | string | its title, for a person |
| `strips[].devices[].groups[].page` | string | R-UI-20: the page of the instrument's face it is on, the registry's (REQ-device-13) — the groups are in the pages' order; "" = the one panel |
| `strips[].devices[].params` | object[] | every registry parameter, stored or default (R-UI-5) |
| `strips[].devices[].params[].name` | string | the registry name, e.g. filter.cutoff |
| `strips[].devices[].params[].label` | string |  |
| `strips[].devices[].params[].unit` | string | Hz, dB, ms, st, ct, oct, or empty |
| `strips[].devices[].params[].text` | string | as stored: a number, or a choice's name |
| `strips[].devices[].params[].value` | number | engineering units; a choice = its index |
| `strips[].devices[].params[].min` | number |  |
| `strips[].devices[].params[].max` | number |  |
| `strips[].devices[].params[].def` | number |  |
| `strips[].devices[].params[].choices` | string[] | empty unless a choice |
| `strips[].devices[].params[].logScale` | bool | a control's taper: moves in ratios (frequencies, times) |
| `strips[].devices[].params[].integer` | bool | whole steps only |
| `strips[].devices[].params[].formula` | string | the formula driving it, "" = its own value plays (R-AUTO-1) |
| `strips[].peak` | number[] | the last played block's peaks, L/R (R-PLAY-3) *(not in `--stable`)* |
| `strips[].rms` | number[] | RMS over the last 300 ms, L/R (R-METER-2) *(not in `--stable`)* |
| `strips[].hold` | number[] | the held peak, L/R: the most of the last 1.5 s, then falling 20 dB a second *(not in `--stable`)* |
| `strips[].clip` | bool | reached full scale since `meters clear` — a latch *(not in `--stable`)* |
| `strips[].cpu` | number | R-PERF-1: its share of the audio thread's time, of a block (0 stopped) *(not in `--stable`)* |
| `strips[].frozen` | string | R-PERF-3: the file it plays instead of its own work ('' not frozen) — `strip freeze\|unfreeze` |
| `strips[].vca` | string | R-MIX-19: the VCA (a strip of kind vca) it follows — `set <ch>.vca=…`; "" none |
| `strips[].vcaGain` | number | R-MIX-19: the dB its VCA adds to its own gain (0 for none) |
| `strips[].members` | string[] | R-MIX-19: on a VCA, the strips that follow it, in processing order |
| `strips[].phase` | bool | R-MIX-20: its polarity inverted (after its rack) — `set <ch>.phase=on\|off` |
| `strips[].width` | number | R-MIX-20: its stereo width, % (0 one channel … 100 as it is … 200 the side doubled) |
| `strips[].soloSafe` | bool | R-MIX-20: a bus no solo silences — `set <bus>.soloSafe=true\|false` |
| `strips[].clipCount` | int | fed by: clips playing through it (R-MIX-8) |
| `strips[].fromLanes` | string[] | fed by: the lanes those clips are drawn on |
| `strips[].fromStrips` | string[] | fed by: strips whose output or a send lands here |
| `strips[].targets` | string[] | where its output or a send may go (R-MIX-4): strips LATER in processing order (a later mixer, or after it on its own), master, output ports |
| `strips[].keyTargets` | string[] | where a sidechain key may go (R-MIX-15): the strips of targets |
| `masterDevices` | object[] | the master's rack, shaped like strips[].devices |
| `lanes` | object[] | timeline rows, in order |
| `lanes[].id` | string |  |
| `lanes[].name` | string |  |
| `lanes[].order` | int |  |
| `lanes[].colour` | int | −1 = none |
| `lanes[].strip` | string | R-LANE-3: the instrument strip it is the track of — what is on it plays through it; empty = a plain lane |
| `lanes[].ownName` | bool | false: a track showing its instrument strip's name (renaming the strip renames it) |
| `lanes[].group` | string | R-ARR-3: the lane group it is in; empty = none |
| `lanes[].automation` | string | R-AUTO-14: the automation it is the track of — its clips go there; empty = none |
| `groups` | object[] | R-ARR-3: lane groups, in the order of their first lanes — each group's lanes side by side |
| `groups[].id` | string | lg_n |
| `groups[].name` | string |  |
| `groups[].folded` | bool | folded: its lanes are ONE row on the timeline |
| `groups[].lanes` | string[] | its lanes, in order |
| `versions` | object[] | R-VER: versions of the song, in creation order — each its base resolved live with its changes on top |
| `versions[].id` | string | vr_n |
| `versions[].name` | string | never `main` (the song itself) |
| `versions[].base` | string | an earlier version's id, or `main` |
| `versions[].frozen` | bool | R-VER-3: it reads its snapshot; an edit while it is open is refused |
| `versions[].changes` | number | its deltas: fields set or unset, nodes dropped, bodies, orders |
| `versions[].own` | number | nodes only it has |
| `versions[].dangling` | number | changes whose node its base no longer has — ignored until `version rebase` prunes them |
| `versions[].problem` | string | why it does not stand as a song (its base broke it); "" when it does |
| `version` | string | R-VER: the open version's id, or `main` — the song on screen and heard is its resolution |
| `transport.launched` | object[] | R-LAUNCH-1: the strips the session plays (or will) — live, never in a render |
| `transport.launched[].strip` | string | ch_n |
| `transport.launched[].session` | bool | its launch has landed: it plays `slot`, not the arrangement |
| `transport.launched[].slot` | string | the slot playing, "" none (stopped: silent) |
| `transport.launched[].next` | string | what lands on `at`: a slot's id, `stop`, `back` — "" nothing |
| `transport.launched[].at` | number | beats |
| `transport.launched[].progress` | number | 0 … 1 through the playing slot's loop |
| `missing` | object[] | R-COLLECT-1: each file the song names (main or any version) that cannot be read — `project relink` finds it |
| `missing[].path` | string | as the song names it (relative to its folder, or absolute) |
| `missing[].users` | string[] | what names it — ids; a version's prefixed `vr_n:` |
| `scenes` | object[] | R-LAUNCH-1: the session grid's rows, by order |
| `scenes[].id` | string | sc_n |
| `scenes[].name` | string |  |
| `scenes[].order` | int | its row, 0 the top |
| `slots` | object[] | R-LAUNCH-1: the grid's cells — what a strip plays when launched in a scene |
| `slots[].id` | string | sl_n |
| `slots[].name` | string | "" = its pattern's or file's |
| `slots[].scene` | string | its row |
| `slots[].strip` | string | its column: an instrument strip (a pattern) or an audio strip (a file) |
| `slots[].pattern` | string | pt_n, or "" |
| `slots[].src` | string | a file as the song names it, or "" |
| `slots[].length` | number | beats a loop lasts — the pattern's, or the file span's, when not set |
| `slots[].gain` | number | dB |
| `launchQuantize` | string | R-LAUNCH-1: where a launch, a stop or a return lands — bar, beat or none |
| `video` | object | R-VIDEO-1: the song's picture — `id` "" when it has none |
| `video.id` | string | vd_n |
| `video.src` | string | its file, as the song names it |
| `video.offset` | number | seconds into the song (its clock, the tempo map's) its first frame shows |
| `video.duration` | number | seconds, as the host read it |
| `video.width` | int | pixels |
| `video.height` | int | pixels |
| `video.fps` | number | frames a second |
| `video.offline` | bool | the host cannot read it |
| `video.time` | number | the picture's seconds at the heard position (−1: before it starts or after it ends) — moving while playing |
| `video.path` | string | the file as the host opens it — resolved against the song's folder |
| `video.at` | number | the beat its first frame shows on (through the tempo map; negative: before the song) |
| `video.end` | number | the beat it ends on (its length after `at`, through the tempo map) |
| `sync` | object | R-COLLAB-1: the song's file, watched — what the last sync did, and the conflicts it asked |
| `sync.count` | int | times the song followed its file (a front end says each) |
| `sync.said` | string | what the last sync did, as a sentence |
| `sync.conflicts` | object[] | the nodes two people changed, asked — `project sync --take theirs\|mine <node>` |
| `sync.conflicts[].node` | string | an id, rack:<track>, bind:<address>, or project:<field> (a header field) |
| `sync.conflicts[].what` | string | what it is, said ("strip Bass", "the song's sig") |
| `sync.conflicts[].how` | string | both changed \| changed here, removed there \| removed here, changed there \| both added |
| `sync.conflicts[].mine` | string | its lines here ("" where it is not) |
| `sync.conflicts[].theirs` | string | its lines in the file ("" where it is not) |
| `sync.waiting` | bool | the file changed again while conflicts are asked: merged once they are answered |
| `sync.unreadable` | bool | the file is there but does not read as a song (a copy still arriving, Git's markers) |
| `video.thumbs` | object[] | a point every second of the picture (every length/240 s for a long one) — where the lane draws a thumbnail |
| `video.thumbs[].beat` | number | the song's beat (through the tempo map) |
| `video.thumbs[].time` | number | the picture's seconds there |
| `clips` | object[] | every clip |
| `clips[].id` | string |  |
| `clips[].name` | string |  |
| `clips[].track` | string | the strip it sounds through |
| `clips[].lane` | string | the lane it is drawn on ("" = its strip's own row) |
| `clips[].kind` | string | audio \| note \| automation (R-AUTO-14) |
| `clips[].src` | string | audio: the file |
| `clips[].pattern` | string | note: the pattern it plays |
| `clips[].at` | number | beats |
| `clips[].length` | number | beats, resolved |
| `clips[].offset` | number | R-LAUNCH-1: a note clip's start, beats into its pattern (0: its start) |
| `clips[].in` | number | seconds into the file |
| `clips[].out` | number | seconds into the file |
| `clips[].gain` | number | dB |
| `clips[].fadeIn` | number | beats |
| `clips[].fadeOut` | number | beats |
| `clips[].loop` | bool |  |
| `clips[].offline` | bool | the file could not be read |
| `clips[].linked` | int | clips playing the same pattern — or, an automation clip, the same automation — this one included (R-CLIP-3, R-AUTO-14) |
| `clips[].takes` | string[] | R-REC-2: a loop recording's passes, the files, in the order played (1-based in the comp) |
| `clips[].comp` | object[] | R-REC-2: which take plays where — song beats [from, to); elsewhere the last take |
| `clips[].comp[].take` | int | 1-based |
| `clips[].comp[].from` | number | beats |
| `clips[].comp[].to` | number | beats |
| `clips[].plays` | object[] | R-REC-2: the comp resolved — runs covering the clip, each the take heard there (the last where the comp says nothing) |
| `clips[].plays[].take` | int |  |
| `clips[].plays[].from` | number | beats |
| `clips[].plays[].to` | number | beats |
| `clips[].reverse` | bool | R-EDIT-1: the span played backwards (audio) |
| `clips[].fadeInHeard` | number | beats — R-EDIT-1: the fade in as heard: grown to cover an earlier clip overlapping it on its lane (a crossfade) |
| `clips[].fadeOutHeard` | number | beats — R-EDIT-1: the fade out as heard: grown to cover a later clip overlapping it on its lane |
| `clips[].warp` | bool | R-WARP-1: it follows the song's tempo — it lasts its span's own beats, stretched |
| `clips[].bpm` | number | R-WARP-1: its own tempo (0: not known) |
| `clips[].pitch` | number | semitones — R-WARP-1: its span moved, its length kept |
| `clips[].automation` | string | R-AUTO-14: an automation clip's automation (it plays through no strip) |
| `patterns` | object[] | every pattern |
| `patterns[].id` | string |  |
| `patterns[].name` | string |  |
| `patterns[].length` | number | beats |
| `patterns[].clips` | int | clips playing it |
| `patterns[].strip` | string | the strip its first clip plays through |
| `patterns[].instrument` | string | that strip's instrument type (what names its keys) |
| `patterns[].strips` | string[] | R-BROWSE-4: every strip a clip of it plays through, in clip order |
| `patterns[].lastStrip` | string | the strip its newest clip plays through — where the MIDI list drops it off a track |
| `patterns[].notes` | object[] | sorted by (at, pitch) |
| `patterns[].notes[].pitch` | int | 0…127 |
| `patterns[].notes[].at` | number | beats from the pattern's start |
| `patterns[].notes[].length` | number | beats |
| `patterns[].notes[].vel` | int | 1…127 |
| `patterns[].notes[].chance` | number | R-ROLL-11: the odds it sounds in a repetition, 0 … 1 — rolled per clip and repetition by a hash |
| `patterns[].scale` | string | R-ROLL-11: "D dorian" — placed and moved notes land on it; "" none |
| `patterns[].scaleMask` | int | its pitch classes: bit k for pitch class k (C = 0); 0 none |
| `patterns[].expr` | object[] | R-MIDI-3: expression lanes' points, sorted by (lane, at) — linear between, held at the ends |
| `patterns[].expr[].lane` | string | bend (−1 … +1) \| cc0 … cc127 (0 … 1; cc1 the mod wheel) |
| `patterns[].expr[].at` | number | beats from the pattern's start |
| `patterns[].expr[].value` | number | bend −1 … +1, a controller 0 … 1 |
| `markers` | object[] | R-ARR-1: named places in the song, by time |
| `markers[].id` | string | mk_n |
| `markers[].name` | string |  |
| `markers[].note` | string | free text (Interstellar's marker note) |
| `markers[].at` | number | beats |
| `markers[].length` | number | beats — a section; 0 a point |
| `markers[].end` | number | where its section ends: at + length, else the next marker, else the song's end |
| `markers[].seconds` | number | where `at` is heard, through the tempo map |
| `markers[].endSeconds` | number | where `end` is heard |
| `songChords` | object[] | R-ASSIST-1: the song's chords, by time — what `chords detect` heard (`chords` is `--chord`'s vocabulary) |
| `songChords[].id` | string | cd_n |
| `songChords[].name` | string | C, Am, F#, Bbm — a major or minor triad |
| `songChords[].at` | number | beats |
| `songChords[].length` | number | beats |
| `tempos` | object[] | R-TEMPO-1: the tempo map's changes, by time — before the first, `bpm` |
| `tempos[].id` | string | tp_n |
| `tempos[].at` | number | beats |
| `tempos[].bpm` | number | beats a minute from there |
| `tempos[].ramp` | bool | reached gliding (linearly in beats) from the tempo before |
| `tempos[].seconds` | number | where it is heard (computed through the map) |
| `presets` | object[] | R-PRESET-1: every device preset — yours, then the factory's of a name you have not — by type, then name |
| `presets[].category` | string | R-PRESET-4: the folder a browser files it under (its file's `category`); "Init" for every type's built-in default |
| `presets[].type` | string | the registry type it is for |
| `presets[].name` | string |  |
| `presets[].factory` | bool | shipped with the app (never written or deleted) |
| `templates` | object[] | R-PRESET-2: every song template — yours, then the factory's of a name you have not — by name |
| `templates[].name` | string | what `project new --template` takes |
| `templates[].factory` | bool | shipped with the app (never written or deleted) |
| `automations` | object[] | every automation (R-AUTO-4) |
| `automations[].id` | string | au_n — what a formula names |
| `automations[].name` | string | "<owner> · <parameter>" when made from one |
| `automations[].unit` | string |  |
| `automations[].from` | string | the address it was made from (a hint, not a link) |
| `automations[].min` | number |  |
| `automations[].max` | number |  |
| `automations[].loop` | number | beats — the cycle its clips repeat: its `length` (R-AUTO-14; R-AUTO-12's own loop withdrawn) |
| `automations[].at` | number | always 0 — R-AUTO-12's span, withdrawn (R-AUTO-14: clips place it) |
| `automations[].length` | number | beats — its own time, 0 … length; a clip longer repeats it (R-AUTO-14) |
| `automations[].rest` | number | R-AUTO-14: its value before its first clip, and with none |
| `automations[].of` | string | R-AUTO-14: a clip's own curve (Make unique) — the automation it is a copy of, which it drives; empty = none |
| `automations[].clips` | int | R-AUTO-14: clips playing it |
| `automations[].points` | object[] | sorted by at |
| `automations[].points[].at` | number | beats — its own (R-AUTO-14) |
| `automations[].points[].value` | number | in the automation's unit |
| `automations[].points[].shape` | string | linear \| hold \| smooth \| bezier — the segment after it (bezier: both its sides) |
| `automations[].points[].speedIn` | number | bezier (R-AUTO-10): the slope arriving, in the automation's unit per beat |
| `automations[].points[].inflIn` | number | bezier: how far into the segment before it that slope pulls, % (0 < x ≤ 100) |
| `automations[].points[].speedOut` | number | bezier: the slope leaving, unit per beat |
| `automations[].points[].inflOut` | number | bezier: how far into the segment after it, % |
| `automations[].usedBy` | string[] | addresses whose formula reads it |
| `automations[].now` | number | its value at the playhead (`transport.position`) by the engine's own evaluator; follows the transport while playing (R-AUTO-11) *(not in `--stable`)* |
| `bindings` | object[] | every formula (R-AUTO-1/9) |
| `bindings[].address` | string | what it drives |
| `bindings[].formula` | string | as typed, with its leading = |
| `bindings[].reads` | string[] | the automations and addresses it reads |
| `bindings[].ok` | bool | false = INERT: the address's own value plays |
| `bindings[].problem` | string | why it is inert |
| `bindings[].live` | number | its value at the HEARD position (R-MIX-16): the engine's while playing, eval's at the transport when stopped *(not in `--stable`)* |
| `ports` | object[] | logical ports (R-DEV-3) |
| `ports[].id` | string |  |
| `ports[].name` | string |  |
| `ports[].dir` | string | in \| out |
| `ports[].channels` | int |  |
| `ports[].device` | string | R-DEV-10: the device this machine's settings give it ("" = the default output or input) |
| `ports[].deviceLabel` | string | that device's name as shown — "System default" for none |
| `matrix` | object | the routing matrix (R-MIX-9), computed once for every face |
| `matrix.columns` | string[] | its columns: every strip some strip may or does reach (processing order), "master", the output ports — every route and key has a cell |
| `lengthBeats` | number | where the last clip ends |
| `lengthSeconds` | number | where the last clip ends, heard (through the tempo map) |
| `audit` | string[] | the last `audit`'s findings |
| `lastError` | string | the last refusal or failure |
| `recents` | object[] | Home's cards, newest first (R-HOME-1) |
| `recents[].path` | string |  |
| `recents[].name` | string |  |
| `recents[].bpm` | number |  |
| `recents[].lengthBeats` | number |  |
| `recents[].strips` | int |  |
| `recents[].missing` | bool | the file is gone or no longer a song |
| `recents[].recovery` | bool | an autosave newer than it: unsaved edits to recover (R-SAFE-2) |
| `settings` | object | the MACHINE's settings (R-SET-2) |
| `settings.sampleRate` | int | new songs, and the clock device's rate |
| `settings.bufferSize` | int | frames per device write |
| `settings.latencyMs` | number | what that buffer costs at that rate |
| `settings.output` | string | the clock device ('' = the system default) |
| `settings.input` | string |  |
| `settings.folders` | string[] | the browser's quick-access folders, in order |
| `settings.pluginFolders` | string[] | R-VST-12: where `plugins scan` looks, in order |
| `settings.pluginFoldersDefault` | bool | R-VST-12: the list is still the host's defaults (never edited) |
| `settings.ports` | string[] | <port>=<device>:<channel> on this machine |
| `settings.metronome` | bool | clicks while playing (R-TIME-4), never in a render |
| `settings.metronomeLevel` | number | dB |
| `settings.auditionLevel` | number | dB: a sample previewed from the browser (R-EDM-9) |
| `settings.newBpm` | number | a new song's tempo without --bpm |
| `settings.newSig` | string | a new song's meter without --sig |
| `settings.reducedMotion` | bool | the UI's tweens collapse (with the OS's own setting) |
| `settings.uiScale` | int | R-ACCESS-1: the window drawn at this % — 75, 90, 100, 125, 150, 175 or 200; eased |
| `settings.highContrast` | bool | R-ACCESS-1: the neutrals toward black, white text and solid borders; eased |
| `settings.language` | string | R-ACCESS-2: auto (the OS's, when Solaris has it) \| a code of settings.languages |
| `settings.languages` | object[] | R-ACCESS-2: every language the window can draw in — English, each table compiled in, en-XA |
| `settings.languages[].code` | string | R-ACCESS-2: en, vi, en-XA (the pseudo-language) … |
| `settings.languages[].name` | string | R-ACCESS-2: the language's name in itself |
| `settings.showIds` | bool | every object's id drawn beside its name (R-UI-11) |
| `settings.agent` | string | R-AGENT-2: the user's agent: claude \| acp:<command> \| cmd:<command> |
| `assist` | object | R-AGENT-1: the conversation with the user's agent; left out of a stable dump (a process, not the song) |
| `assist.state` | string | R-AGENT-1: off \| starting \| ready \| busy \| failed (left out of a stable dump: it is a process, not the song) |
| `assist.agent` | string | R-AGENT-1: the agent as it named itself |
| `assist.messages` | object[] | R-AGENT-1: the conversation, oldest first |
| `assist.messages[].role` | string | user \| agent \| tool \| error \| info |
| `assist.messages[].text` | string |  |
| `assist.choices` | object[] | R-AGENT-1: the agents found on this machine, after `assist agents` |
| `assist.choices[].id` | string | claude, gemini, custom … |
| `assist.choices[].name` | string |  |
| `assist.choices[].agent` | string | what `settings set agent=` takes to use it |
| `assist.choices[].installed` | bool |  |
| `assist.choices[].note` | string | installed, or how to get it |
| `settings.autosave` | int | seconds between autosaves of an unsaved song; 0 = off (R-SAFE-1) |
| `settings.driver` | string | pulse \| pipewire \| alsa \| web: how the clock device is reached (R-DEV-9; alsa = the sound card itself, R-DEV-11; web = the pages that listen, R-SVC-7) |
| `settings.recordQuantize` | string | off \| 1/4 \| 1/8 \| 1/16 \| 1/32: where a recorded note's start lands (R-MIDI-2) |
| `settings.countIn` | int | bars of click before a recording, 0 … 4 (R-MIDI-2) |
| `settings.midiInputs` | string | all \| none \| MIDI port names, comma-separated: the keyboards Solaris listens to (R-MIDI-2) |
| `armed` | string | the strip the MIDI keyboard plays ('' none) — the session's, never saved (R-MIDI-2) |
| `macros` | object[] | R-CTRL-3: the song's macros, in creation order |
| `macros[].id` | string | mc_1 … |
| `macros[].name` | string |  |
| `macros[].port` | string | the named MIDI port it listens to; empty = any device |
| `macros[].kind` | string | note \| cc; empty = no trigger yet |
| `macros[].number` | number | the key as pressed on the device, or the controller |
| `macros[].trigger` | string | the trigger in words: `midi10 · C2` |
| `macros[].script` | string | its lines, `;` between them |
| `macros[].again` | string | what the next press runs instead; empty = the same again |
| `macros[].problem` | string | what would keep it from working here; empty = nothing |
| `macros[].through` | bool | its key sounds too |
| `macros[].on` | bool | off: it rests |
| `macros[].engaged` | bool | its next press runs `again` |
| `macros[].runs` | number | times it ran in this session |
| `macros[].current` | bool | R-LIVE-4: the scene in force: the last run of the macros with no second press that set something |
| `knobs` | object[] | R-CTRL-4: the song's macro knobs, in creation order |
| `knobs[].id` | string | kn_1 … |
| `knobs[].name` | string |  |
| `knobs[].value` | number | its position, 0 … 1 (driven by a formula: `bindings[].live` says where it is) |
| `knobs[].formula` | string | what drives the knob itself; empty = nothing |
| `knobs[].port` | string | the named MIDI port its control is on; empty = any device |
| `knobs[].cc` | number | the controller that turns it; -1 = none |
| `knobs[].control` | string | that control in words: `midi10 · CC 20` |
| `knobs[].problem` | string | what keeps its control from being heard here; empty = nothing |
| `knobs[].destinations` | object[] | every number that reads it |
| `knobs[].destinations[].address` | string |  |
| `knobs[].destinations[].owner` | string | the strip, and the device on it |
| `knobs[].destinations[].label` | string |  |
| `knobs[].destinations[].unit` | string |  |
| `knobs[].destinations[].formula` | string |  |
| `knobs[].destinations[].curve` | string | lerp \| glide \| fade; empty = a formula written by hand (from, to say nothing) |
| `knobs[].destinations[].from` | number | its value with the knob at the bottom |
| `knobs[].destinations[].to` | number | … at the top |
| `liveLines` | string[] | R-LIVE-4: the strips the Live screen shows, in the song's order: instruments, input lines, and any with a pinned number |
| `pins` | object[] | R-LIVE-5: the numbers those lines show, line by line: the pinned ones, or while a line has none, what its macros and knobs move, its devices' first numbers and its volume |
| `pins[].id` | string | pn_1 …; empty = automatic |
| `pins[].address` | string |  |
| `pins[].strip` | string | the line it is on |
| `pins[].label` | string | an effect's with its name: `Reverb Mix` |
| `pins[].unit` | string |  |
| `pins[].value` | number | its own value (driven by a formula: `bindings[].live` says where it is) |
| `pins[].min` | number |  |
| `pins[].max` | number |  |
| `pins[].integer` | bool |  |
| `pins[].logScale` | bool | it moves in ratios |
| `pins[].automatic` | bool | chosen for a line that has none pinned |
| `knobLearning` | string | the macro knob whose control a `knob learn` waits for |
| `macroLearning` | string | the macro whose trigger a `macro learn` waits for |
| `macroRecording` | string | the macro a `macro record` keeps the moves of |
| `midiLearning` | string | the named port a `midi learn` waits for two keys on |
| `mapLearning` | string | R-CTRL-1: the address a `map learn` waits to bind ('' none) — the session's |
| `surface` | object | R-CTRL-2: the control surface as it is now — the session's |
| `surface.protocol` | string | none \| mcu \| hui |
| `surface.connected` | bool | its port is open, in and out |
| `surface.why` | string | why it is not connected ('' when it is, or none is set) |
| `surface.bank` | int | the first of its eight strips, 0-based, in processing order |
| `midiDevices` | object[] | this machine's MIDI inputs, as `midi devices` last listed them (R-MIDI-2) |
| `midiDevices[].id` | string | what `settings set midiInputs=` names |
| `midiDevices[].name` | string |  |
| `midiDevices[].listening` | bool | Solaris is subscribed to it |
| `midiMessages` | int | messages the keyboard sent since start — an activity light *(not in `--stable`)* |
| `settings.keys` | object[] | every keyboard action (R-SET-4), in the sheet's order — a pressed combo is looked up here |
| `settings.keys[].id` | string | transport.play … — set with `settings set key.<id>=<combos>` |
| `settings.keys[].area` | string | Transport \| Song \| Lanes \| Piano roll (the first three are one keyboard) |
| `settings.keys[].label` | string |  |
| `settings.keys[].keys` | string[] | its combos on this machine, canonical (Ctrl+Alt+Shift+<key>); empty = no key |
| `settings.keys[].defaults` | string[] | what `default` gives back |
| `settings.midiPorts` | object[] | R-MIDI-4: the named MIDI ports (`midi add\|set\|remove`) |
| `settings.midiPorts[].name` | string |  |
| `settings.midiPorts[].from` | string[] | devices and other named ports |
| `settings.midiPorts[].transpose` | number | semitones |
| `settings.midiPorts[].shift` | number | the live transpose on top (`midi transpose`), the session's |
| `settings.midiPorts[].low` | number | the lowest key that passes, as it arrives |
| `settings.midiPorts[].high` | number | the highest |
| `settings.midiPorts[].channel` | number | 1 … 16; 0 any |
| `settings.midiPorts[].on` | bool | off: nothing passes |
| `settings.midiPorts[].held` | number[] | the keys held now, as they arrive at it (before its own range and transpose) *(not in `--stable`)* |
| `settings.midiPorts[].messages` | number | R-LIVE-6: what it got since the app started *(not in `--stable`)* |
| `settings.midiPorts[].connected` | bool | a device that feeds it is listened to now |
| `settings.mappings` | object[] | R-CTRL-1: the MIDI controls and what they move (`map add\|remove\|learn`) |
| `settings.mappings[].cc` | string | `<n>` (any channel) or `<ch>/<n>` |
| `settings.mappings[].address` | string | the number it moves |
| `settings.mappings[].inert` | bool | the open song has no such address |
| `settings.surface` | string | R-CTRL-2: none \| mcu (Mackie Control) \| hui — `settings set surface=…` |
| `settings.surfacePort` | string | … the MIDI port it is on, in and out (the keyboard never listens there) |
| `settings.threads` | string | R-PERF-2: auto (cpuPercent of the cores, never all of them, at most 16) \| 1 … 16 — the engine's threads, live and in a render |
| `settings.cpuPercent` | number | R-PERF-4: the share of the machine's cores `auto` threads may take, 1 … 100 (the sheet offers 25 / 50 / 75 / 100) |
| `settings.engineThreads` | number | R-PERF-4: the threads the engine will use, as the two settings resolve on this machine |
| `devices` | object[] | from the last `devices list` |
| `devices[].id` | string | what `settings set output=` takes |
| `devices[].name` | string |  |
| `devices[].dir` | string | out \| in |
| `devices[].channels` | int |  |
| `devices[].rate` | int |  |
| `transport` | object | play, position, loop (R-TIME-4) |
| `transport.playing` | bool |  |
| `transport.position` | number | beats — what is heard *(not in `--stable`)* |
| `transport.tempo` | number | R-TEMPO-1: the tempo where the time bar is (bpm) *(not in `--stable`)* |
| `transport.tempoId` | string | R-TEMPO-1: the change in effect there — tp_n, or '' before the first (the song's bpm) *(not in `--stable`)* |
| `transport.loopFrom` | number | beats |
| `transport.loopTo` | number | beats; equal to loopFrom = no loop |
| `transport.punchFrom` | number | R-REC-1: beats — a recording keeps only from here … (the session's) |
| `transport.punchTo` | number | … to here; equal to punchFrom = all of it |
| `transport.cue` | number | beats: where the time bar was last put (a seek, or a play's --from / --clip; never a plain play) — `transport stop --return` goes back there (R-TIME-7) |
| `transport.loopClip` | string | the clip the loop follows (`transport play --clip <ac> --loop`); '' = the song's own loop |
| `transport.playClip` | string | the clip the play began at (`transport play --clip`, the piano roll's play — looped or not); '' = the song's play |
| `transport.latencyMs` | number | the clock device's *(not in `--stable`)* |
| `transport.device` | string | the clock device ('' = the system default) |
| `transport.monitoring` | bool | R-LIVE-6: the song is stopped and its live lines sound: the levels, cpu, xruns and latencyMs are theirs *(not in `--stable`)* |
| `transport.masterPeak` | number[] | L/R peaks of the last played block *(not in `--stable`)* |
| `transport.masterRms` | number[] | the master's RMS over 300 ms, L/R (R-METER-2) *(not in `--stable`)* |
| `transport.masterHold` | number[] | the master's held peak, L/R *(not in `--stable`)* |
| `transport.masterClip` | bool | the master reached full scale since `meters clear` *(not in `--stable`)* |
| `transport.driver` | string | what the clock device plays through now: pulse \| pipewire \| alsa \| web ('' stopped) — R-DEV-9, R-SVC-7 *(not in `--stable`)* |
| `transport.recording` | bool | `transport record` is keeping the armed strip's keyboard (R-MIDI-2) |
| `transport.countingIn` | bool | … and its count-in still clicks *(not in `--stable`)* |
| `transport.recorded` | int | notes struck that will land (a count-in's are not) *(not in `--stable`)* |
| `transport.silent` | string | the output that takes no sound now, while something plays into it; empty = it plays — R-DEV-12 |
| `transport.xruns` | int | underruns since play (−1: this driver cannot count them) — R-DEV-5 *(not in `--stable`)* |
| `transport.cpu` | number | R-PERF-1: the audio thread's load — a block's work over its duration, smoothed (0 stopped) *(not in `--stable`)* |
| `transport.mono` | bool | R-MIX-20: the mono check — what the speakers get folded to mono (`transport mono on\|off`); never a render |
| `transport.swaps` | number | engines built and swapped in since play — an edit the live path could not carry (a fader, a mute, a device value move with none) *(not in `--stable`)* |
| `transport.cpuPeak` | number | … its worst single block in the last second, unsmoothed (over 1: a block that missed its deadline) *(not in `--stable`)* |
| `transport.devices` | object[] | R-DEV-5: while playing, every device the song plays through — the clock first, then each FOLLOWER (a device a port is mapped to, held to the clock, R-DEV-1/2), and an armed input on another device; none stopped *(not in `--stable`)* |
| `transport.devices[].id` | string | the device as the settings name it ('' = the system default) *(not in `--stable`)* |
| `transport.devices[].role` | string | clock \| follower \| input (an input on another device, held to the clock — R-DEV-1/2) *(not in `--stable`)* |
| `transport.devices[].latencyMs` | number | from a frame rendered to its being heard — the same on every device that plays (R-DEV-4) *(not in `--stable`)* |
| `transport.devices[].driftPpm` | number | a follower's or an input's crystal against the clock's, ppm: + it runs fast (0 the clock) *(not in `--stable`)* |
| `transport.devices[].xruns` | int | its underruns (−1: the driver cannot count them) *(not in `--stable`)* |
| `transport.devices[].starved` | int | a follower's blocks with too little to play (the clock stalled; it primes again) *(not in `--stable`)* |
| `transport.devices[].dropped` | int | the clock's blocks a follower had no room for (its own device stalled) *(not in `--stable`)* |
| `transport.devices[].problem` | string | why it is silent ('' it plays) — a follower that would not open *(not in `--stable`)* |
| `loudness` | object | the master as measured while playing, kept after a stop (R-METER-1, ITU-R BS.1770-4) *(not in `--stable`)* |
| `loudness.momentary` | number | LUFS over the last 400 ms; −144 = nothing measured *(not in `--stable`)* |
| `loudness.shortTerm` | number | LUFS over the last 3 s *(not in `--stable`)* |
| `loudness.integrated` | number | LUFS, gated (−70 absolute, −10 LU relative), since play or `meters clear` *(not in `--stable`)* |
| `loudness.truePeak` | number | dBTP (4× oversampled), the most since play or `meters clear` *(not in `--stable`)* |
| `loudness.correlation` | number | stereo correlation over 300 ms, −1 … +1 (0: nothing to compare) *(not in `--stable`)* |
| `loudness.live` | number | R-LIVE-6: LUFS over 3 s of the live lines while the song is stopped; −144 = nothing *(not in `--stable`)* |
| `loudness.spectrum` | number[] | 61 bands of 1/6 octave, dB re a full-scale sine: band b's centre is 1000·2^((b−34)/6) Hz *(not in `--stable`)* |
| `audition` | object | a sample heard from the browser, outside the song (R-EDM-9) |
| `audition.file` | string | the file previewed ('' = none) |
| `audition.playing` | bool |  |
| `audition.progress` | number | 0 … 1 of the file handed to the device *(not in `--stable`)* |
| `deviceTypes` | object[] | the DSP registry: every instrument and effect a strip can host (R-BROWSE-1) |
| `deviceTypes[].name` | string | the registry type, what `device add --type` and `--instrument` take |
| `deviceTypes[].label` | string |  |
| `deviceTypes[].kind` | string | instrument \| effect |
| `deviceTypes[].noteNames` | object[] | a kit's keys, named (REQ-device-6) |
| `deviceTypes[].takesSample` | bool | it plays a recorded sound: give it one with --sample / <dv>.sample (R-EDM-8) |
| `deviceTypes[].takesDefinition` | bool | R-INST-9: … an .sfz naming its sounds, given the same way |
| `deviceTypes[].noteNames[].note` | int |  |
| `deviceTypes[].noteNames[].name` | string |  |
| `chords` | object[] | R-ROLL-11: the qualities `note add --chord <root><name>` takes |
| `chords[].name` | string | "" (major), m, 7, maj7, m7 … |
| `chords[].label` | string |  |
| `scales` | object[] | R-ROLL-11: the scales `pattern scale <pt> <key> <name>` takes |
| `scales[].name` | string |  |
| `scales[].label` | string |  |
| `grooves` | object[] | R-ROLL-11: the templates `pattern quantize --groove <name>` takes |
| `grooves[].name` | string |  |
| `grooves[].label` | string |  |
| `browser` | object | the folder last browsed |
| `browser.path` | string |  |
| `browser.entries` | object[] | folders first, then by name |
| `browser.entries[].name` | string |  |
| `browser.entries[].path` | string |  |
| `browser.entries[].kind` | string | dir \| audio \| song \| other |
| `browser.search` | string | R-PRESET-3: what the entries were searched for ('' a folder listed; `favourites`) |
| `library` | object[] | R-PRESET-3: every tagged sound in the machine's library, by path |
| `library[].path` | string | absolute |
| `library[].tags` | string[] | lower case, sorted — `favourite` not among them |
| `library[].favourite` | bool |  |
| `plugins` | object[] | R-VST-6: the VST3 plugins the last scan found (the machine's) |
| `plugins[].id` | string | the class's UID, 32 hex digits — what `device add --plugin` takes |
| `plugins[].name` | string |  |
| `plugins[].vendor` | string |  |
| `plugins[].kind` | string | instrument \| effect |
| `plugins[].path` | string | its bundle |
| `pluginProblems` | string[] | R-VST-12: each bundle the last scan in this session could not read, and why |
| `revision` | int | bumps on every change *(not in `--stable`)* |

## Devices — the DSP library's registry

Every instrument and effect is a module of `core/DigitalSignalProcessing`; this section is read from its `DeviceRegistry` (R-DSP-2).

### `pulsar` — Pulsar (instrument)

The analog synth's voice — two supersaw oscillators, a sub, noise, the ladder filter, three envelopes, a beat-locked LFO — with a wavetable layer beside it, through a rack of thirteen effects each with a switch; two more LFOs, four macros and the mod wheel move any continuous parameter through an eight-slot matrix.

| parameter | range | default |
|---|---|---|
| `osc1.wave` | saw · pulse · triangle · sine · basic · pwm · harmonics · formant · sync · fold · user | saw |
| `osc1.octave` | -3.0 … 3.0 oct | 0.0 oct |
| `osc1.semi` | -12.0 … 12.0 st | 0.0 st |
| `osc1.fine` | -100.0 … 100.0 ct | 0.0 ct |
| `osc1.level` | 0.0 … 1.0 | 0.8 |
| `osc1.width` | 0.05 … 0.95 | 0.5 |
| `osc1.unison` | 1.0 … 7.0 | 1.0 |
| `osc1.detune` | 0.0 … 1.0 | 0.3 |
| `osc1.blend` | 0.0 … 1.0 | 0.5 |
| `osc1.spread` | 0.0 … 1.0 | 0.7 |
| `osc1.position` | 0.0 … 1.0 | 0.0 |
| `osc1.posenv` | -1.0 … 1.0 | 0.0 |
| `osc2.wave` | saw · pulse · triangle · sine · basic · pwm · harmonics · formant · sync · fold · user | saw |
| `osc2.octave` | -3.0 … 3.0 oct | 0.0 oct |
| `osc2.semi` | -12.0 … 12.0 st | 0.0 st |
| `osc2.fine` | -100.0 … 100.0 ct | 0.0 ct |
| `osc2.level` | 0.0 … 1.0 | 0.0 |
| `osc2.width` | 0.05 … 0.95 | 0.5 |
| `osc2.unison` | 1.0 … 7.0 | 1.0 |
| `osc2.detune` | 0.0 … 1.0 | 0.3 |
| `osc2.blend` | 0.0 … 1.0 | 0.5 |
| `osc2.spread` | 0.0 … 1.0 | 0.7 |
| `osc2.position` | 0.0 … 1.0 | 0.0 |
| `osc2.posenv` | -1.0 … 1.0 | 0.0 |
| `sub.level` | 0.0 … 1.0 | 0.0 |
| `sub.octave` | -1 · -2 | -1 |
| `sub.wave` | sine · square · saw · triangle | sine |
| `sub.noise` | 0.0 … 1.0 | 0.0 |
| `filter.mode` | lowpass 24 · lowpass 12 · bandpass 12 · highpass 12 · off | lowpass 24 |
| `filter.cutoff` | 20.0 … 20000.0 Hz | 20000.0 Hz |
| `filter.res` | 0.0 … 1.0 | 0.0 |
| `filter.drive` | 0.0 … 24.0 dB | 0.0 dB |
| `filter.env` | -8.0 … 8.0 oct | 0.0 oct |
| `filter.keytrack` | 0.0 … 1.0 | 0.0 |
| `filter.velocity` | 0.0 … 4.0 oct | 0.0 oct |
| `fenv.attack` | 0.0 … 10000.0 ms | 3.0 ms |
| `fenv.decay` | 0.0 … 10000.0 ms | 400.0 ms |
| `fenv.sustain` | 0.0 … 1.0 | 0.5 |
| `fenv.release` | 0.0 … 10000.0 ms | 300.0 ms |
| `amp.attack` | 0.0 … 10000.0 ms | 3.0 ms |
| `amp.decay` | 0.0 … 10000.0 ms | 300.0 ms |
| `amp.sustain` | 0.0 … 1.0 | 0.8 |
| `amp.release` | 0.0 … 10000.0 ms | 250.0 ms |
| `penv.amount` | -24.0 … 24.0 st | 0.0 st |
| `penv.decay` | 1.0 … 5000.0 ms | 80.0 ms |
| `lfo.shape` | sine · triangle · saw · square · random | sine |
| `lfo.rate` | 0.01 … 30.0 Hz | 5.0 Hz |
| `lfo.sync` | free · 4 bars · 2 bars · 1/1 · 1/2 · 1/4 · 1/8 · 1/16 · 1/32 · 1/2D · 1/4D · 1/8D · 1/16D · 1/2T · 1/4T · 1/8T · 1/16T | free |
| `lfo.fade` | 0.0 … 5000.0 ms | 0.0 ms |
| `lfo.pitch` | -24.0 … 24.0 st | 0.0 st |
| `lfo.cutoff` | -4.0 … 4.0 oct | 0.0 oct |
| `lfo.amp` | 0.0 … 1.0 | 0.0 |
| `lfo.width` | 0.0 … 0.45 | 0.0 |
| `voice.mode` | poly · mono · legato | poly |
| `voice.glide` | 0.0 … 2000.0 ms | 0.0 ms |
| `voice.bend` | 0.0 … 24.0 st | 2.0 st |
| `voice.drift` | 0.0 … 1.0 | 0.15 |
| `voice.phase` | free · reset | free |
| `vibrato.depth` | 0.0 … 2.0 st | 0.5 st |
| `vibrato.rate` | 0.1 … 20.0 Hz | 5.5 Hz |
| `volume` | -60.0 … 6.0 dB | -12.0 dB |
| `velocity` | 0.0 … 1.0 | 0.6 |
| `dist.on` | off · on | off |
| `dist.drive` | 1.0 … 50.0 x | 6.0 x |
| `dist.tone` | 500.0 … 20000.0 Hz | 8000.0 Hz |
| `dist.level` | -24.0 … 12.0 dB | -6.0 dB |
| `vowel.on` | off · on | off |
| `vowel.vowel` | 0.0 … 4.0 | 0.0 |
| `vowel.resonance` | 0.5 … 4.0 | 1.0 |
| `vowel.mix` | 0.0 … 1.0 | 1.0 |
| `comp.on` | off · on | off |
| `comp.threshold` | -60.0 … 0.0 dB | -24.0 dB |
| `comp.ratio` | 1.0 … 20.0 :1 | 4.0 :1 |
| `comp.gain` | -24.0 … 24.0 dB | 6.0 dB |
| `pump.on` | off · on | off |
| `pump.rate` | 1/1 · 1/2 · 1/4 · 1/8 · 1/16 · 1/32 · 1/4T · 1/8T · 1/16T · 1/4D · 1/8D | 1/4 |
| `pump.shape` | sine · triangle · saw down · saw up · square · pump | pump |
| `pump.depth` | 0.0 … 1.0 | 0.8 |
| `chorus.on` | off · on | off |
| `chorus.rate` | 0.05 … 10.0 Hz | 0.6 Hz |
| `chorus.depth` | 0.0 … 10.0 ms | 3.0 ms |
| `chorus.mix` | 0.0 … 1.0 | 0.4 |
| `delay.on` | off · on | off |
| `delay.time` | 1.0 … 2000.0 ms | 375.0 ms |
| `delay.feedback` | 0.0 … 0.95 | 0.4 |
| `delay.tone` | 200.0 … 20000.0 Hz | 4000.0 Hz |
| `delay.mix` | 0.0 … 1.0 | 0.25 |
| `reverb.on` | off · on | off |
| `reverb.size` | 10.0 … 300.0 ms | 100.0 ms |
| `reverb.decay` | 100.0 … 10000.0 ms | 2400.0 ms |
| `reverb.highcut` | 1000.0 … 20000.0 Hz | 8000.0 Hz |
| `reverb.mix` | 0.0 … 1.0 | 0.25 |
| `tone.on` | off · on | off |
| `tone.low` | -18.0 … 18.0 dB | 0.0 dB |
| `tone.high` | -18.0 … 18.0 dB | 0.0 dB |
| `crush.on` | off · on | off |
| `crush.bits` | 1.0 … 24.0 | 8.0 |
| `crush.rate` | 100.0 … 96000.0 Hz | 12000.0 Hz |
| `crush.mix` | 0.0 … 1.0 | 1.0 |
| `fxfilter.on` | off · on | off |
| `fxfilter.mode` | lowpass · bandpass · highpass · notch | lowpass |
| `fxfilter.cutoff` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `fxfilter.res` | 0.0 … 1.0 | 0.3 |
| `fxfilter.mix` | 0.0 … 1.0 | 1.0 |
| `phaser.on` | off · on | off |
| `phaser.rate` | 0.01 … 10.0 Hz | 0.5 Hz |
| `phaser.depth` | 0.0 … 4.0 oct | 2.0 oct |
| `phaser.feedback` | -0.9 … 0.9 | 0.3 |
| `phaser.mix` | 0.0 … 1.0 | 0.5 |
| `flanger.on` | off · on | off |
| `flanger.rate` | 0.01 … 10.0 Hz | 0.25 Hz |
| `flanger.depth` | 0.0 … 10.0 ms | 3.0 ms |
| `flanger.feedback` | -0.95 … 0.95 | 0.5 |
| `flanger.mix` | 0.0 … 1.0 | 0.5 |
| `width.on` | off · on | off |
| `width.width` | 0.0 … 200.0 % | 140.0 % |
| `lfo1.shape` | sine · triangle · saw down · saw up · square · random · custom | sine |
| `lfo1.rate` | 0.01 … 30.0 Hz | 2.0 Hz |
| `lfo1.sync` | free · 4 bars · 2 bars · 1/1 · 1/2 · 1/4 · 1/8 · 1/16 · 1/32 · 1/2D · 1/4D · 1/8D · 1/16D · 1/2T · 1/4T · 1/8T · 1/16T | free |
| `lfo2.shape` | sine · triangle · saw down · saw up · square · random · custom | sine |
| `lfo2.rate` | 0.01 … 30.0 Hz | 0.25 Hz |
| `lfo2.sync` | free · 4 bars · 2 bars · 1/1 · 1/2 · 1/4 · 1/8 · 1/16 · 1/32 · 1/2D · 1/4D · 1/8D · 1/16D · 1/2T · 1/4T · 1/8T · 1/16T | free |
| `macro.1` | 0.0 … 1.0 | 0.0 |
| `macro.2` | 0.0 … 1.0 | 0.0 |
| `macro.3` | 0.0 … 1.0 | 0.0 |
| `macro.4` | 0.0 … 1.0 | 0.0 |
| `mod1.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod1.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod1.amount` | -1.0 … 1.0 | 0.0 |
| `mod2.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod2.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod2.amount` | -1.0 … 1.0 | 0.0 |
| `mod3.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod3.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod3.amount` | -1.0 … 1.0 | 0.0 |
| `mod4.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod4.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod4.amount` | -1.0 … 1.0 | 0.0 |
| `mod5.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod5.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod5.amount` | -1.0 … 1.0 | 0.0 |
| `mod6.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod6.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod6.amount` | -1.0 … 1.0 | 0.0 |
| `mod7.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod7.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod7.amount` | -1.0 … 1.0 | 0.0 |
| `mod8.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod8.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod8.amount` | -1.0 … 1.0 | 0.0 |
| `lfo3.shape` | sine · triangle · saw down · saw up · square · random · custom | sine |
| `lfo3.rate` | 0.01 … 30.0 Hz | 0.5 Hz |
| `lfo3.sync` | free · 4 bars · 2 bars · 1/1 · 1/2 · 1/4 · 1/8 · 1/16 · 1/32 · 1/2D · 1/4D · 1/8D · 1/16D · 1/2T · 1/4T · 1/8T · 1/16T | free |
| `env1.attack` | 0.0 … 10000.0 ms | 5.0 ms |
| `env1.decay` | 0.0 … 10000.0 ms | 300.0 ms |
| `env1.sustain` | 0.0 … 1.0 | 0.0 |
| `env1.release` | 0.0 … 10000.0 ms | 200.0 ms |
| `env2.attack` | 0.0 … 10000.0 ms | 5.0 ms |
| `env2.decay` | 0.0 … 10000.0 ms | 300.0 ms |
| `env2.sustain` | 0.0 … 1.0 | 0.0 |
| `env2.release` | 0.0 … 10000.0 ms | 200.0 ms |
| `env3.attack` | 0.0 … 10000.0 ms | 5.0 ms |
| `env3.decay` | 0.0 … 10000.0 ms | 300.0 ms |
| `env3.sustain` | 0.0 … 1.0 | 0.0 |
| `env3.release` | 0.0 … 10000.0 ms | 200.0 ms |
| `lfo1.points` | 2.0 … 8.0 | 4.0 |
| `lfo1.p1x` | 0.0 … 1.0 | 0.0 |
| `lfo1.p1y` | -1.0 … 1.0 | 0.0 |
| `lfo1.p2x` | 0.0 … 1.0 | 0.25 |
| `lfo1.p2y` | -1.0 … 1.0 | 1.0 |
| `lfo1.p3x` | 0.0 … 1.0 | 0.75 |
| `lfo1.p3y` | -1.0 … 1.0 | -1.0 |
| `lfo1.p4x` | 0.0 … 1.0 | 1.0 |
| `lfo1.p4y` | -1.0 … 1.0 | 0.0 |
| `lfo1.p5x` | 0.0 … 1.0 | 1.0 |
| `lfo1.p5y` | -1.0 … 1.0 | 0.0 |
| `lfo1.p6x` | 0.0 … 1.0 | 1.0 |
| `lfo1.p6y` | -1.0 … 1.0 | 0.0 |
| `lfo1.p7x` | 0.0 … 1.0 | 1.0 |
| `lfo1.p7y` | -1.0 … 1.0 | 0.0 |
| `lfo1.p8x` | 0.0 … 1.0 | 1.0 |
| `lfo1.p8y` | -1.0 … 1.0 | 0.0 |
| `lfo2.points` | 2.0 … 8.0 | 4.0 |
| `lfo2.p1x` | 0.0 … 1.0 | 0.0 |
| `lfo2.p1y` | -1.0 … 1.0 | 0.0 |
| `lfo2.p2x` | 0.0 … 1.0 | 0.25 |
| `lfo2.p2y` | -1.0 … 1.0 | 1.0 |
| `lfo2.p3x` | 0.0 … 1.0 | 0.75 |
| `lfo2.p3y` | -1.0 … 1.0 | -1.0 |
| `lfo2.p4x` | 0.0 … 1.0 | 1.0 |
| `lfo2.p4y` | -1.0 … 1.0 | 0.0 |
| `lfo2.p5x` | 0.0 … 1.0 | 1.0 |
| `lfo2.p5y` | -1.0 … 1.0 | 0.0 |
| `lfo2.p6x` | 0.0 … 1.0 | 1.0 |
| `lfo2.p6y` | -1.0 … 1.0 | 0.0 |
| `lfo2.p7x` | 0.0 … 1.0 | 1.0 |
| `lfo2.p7y` | -1.0 … 1.0 | 0.0 |
| `lfo2.p8x` | 0.0 … 1.0 | 1.0 |
| `lfo2.p8y` | -1.0 … 1.0 | 0.0 |
| `lfo3.points` | 2.0 … 8.0 | 4.0 |
| `lfo3.p1x` | 0.0 … 1.0 | 0.0 |
| `lfo3.p1y` | -1.0 … 1.0 | 0.0 |
| `lfo3.p2x` | 0.0 … 1.0 | 0.25 |
| `lfo3.p2y` | -1.0 … 1.0 | 1.0 |
| `lfo3.p3x` | 0.0 … 1.0 | 0.75 |
| `lfo3.p3y` | -1.0 … 1.0 | -1.0 |
| `lfo3.p4x` | 0.0 … 1.0 | 1.0 |
| `lfo3.p4y` | -1.0 … 1.0 | 0.0 |
| `lfo3.p5x` | 0.0 … 1.0 | 1.0 |
| `lfo3.p5y` | -1.0 … 1.0 | 0.0 |
| `lfo3.p6x` | 0.0 … 1.0 | 1.0 |
| `lfo3.p6y` | -1.0 … 1.0 | 0.0 |
| `lfo3.p7x` | 0.0 … 1.0 | 1.0 |
| `lfo3.p7y` | -1.0 … 1.0 | 0.0 |
| `lfo3.p8x` | 0.0 … 1.0 | 1.0 |
| `lfo3.p8y` | -1.0 … 1.0 | 0.0 |
| `macro.5` | 0.0 … 1.0 | 0.0 |
| `macro.6` | 0.0 … 1.0 | 0.0 |
| `macro.7` | 0.0 … 1.0 | 0.0 |
| `macro.8` | 0.0 … 1.0 | 0.0 |
| `macro.9` | 0.0 … 1.0 | 0.0 |
| `macro.10` | 0.0 … 1.0 | 0.0 |
| `macro.11` | 0.0 … 1.0 | 0.0 |
| `macro.12` | 0.0 … 1.0 | 0.0 |
| `macro.13` | 0.0 … 1.0 | 0.0 |
| `macro.14` | 0.0 … 1.0 | 0.0 |
| `macro.15` | 0.0 … 1.0 | 0.0 |
| `macro.16` | 0.0 … 1.0 | 0.0 |
| `macro.17` | 0.0 … 1.0 | 0.0 |
| `macro.18` | 0.0 … 1.0 | 0.0 |
| `macro.19` | 0.0 … 1.0 | 0.0 |
| `macro.20` | 0.0 … 1.0 | 0.0 |
| `macro.count` | 4.0 … 20.0 | 4.0 |
| `mod9.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod9.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod9.amount` | -1.0 … 1.0 | 0.0 |
| `mod10.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod10.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod10.amount` | -1.0 … 1.0 | 0.0 |
| `mod11.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod11.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod11.amount` | -1.0 … 1.0 | 0.0 |
| `mod12.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod12.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod12.amount` | -1.0 … 1.0 | 0.0 |
| `mod13.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod13.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod13.amount` | -1.0 … 1.0 | 0.0 |
| `mod14.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod14.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod14.amount` | -1.0 … 1.0 | 0.0 |
| `mod15.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod15.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod15.amount` | -1.0 … 1.0 | 0.0 |
| `mod16.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod16.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod16.amount` | -1.0 … 1.0 | 0.0 |
| `mod17.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod17.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod17.amount` | -1.0 … 1.0 | 0.0 |
| `mod18.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod18.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod18.amount` | -1.0 … 1.0 | 0.0 |
| `mod19.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod19.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod19.amount` | -1.0 … 1.0 | 0.0 |
| `mod20.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod20.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod20.amount` | -1.0 … 1.0 | 0.0 |
| `mod21.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod21.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod21.amount` | -1.0 … 1.0 | 0.0 |
| `mod22.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod22.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod22.amount` | -1.0 … 1.0 | 0.0 |
| `mod23.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod23.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod23.amount` | -1.0 … 1.0 | 0.0 |
| `mod24.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod24.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod24.amount` | -1.0 … 1.0 | 0.0 |
| `mod25.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod25.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod25.amount` | -1.0 … 1.0 | 0.0 |
| `mod26.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod26.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod26.amount` | -1.0 … 1.0 | 0.0 |
| `mod27.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod27.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod27.amount` | -1.0 … 1.0 | 0.0 |
| `mod28.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod28.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod28.amount` | -1.0 … 1.0 | 0.0 |
| `mod29.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod29.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod29.amount` | -1.0 … 1.0 | 0.0 |
| `mod30.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod30.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod30.amount` | -1.0 … 1.0 | 0.0 |
| `mod31.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod31.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod31.amount` | -1.0 … 1.0 | 0.0 |
| `mod32.source` | none · lfo 1 · lfo 2 · macro 1 · macro 2 · macro 3 · macro 4 · mod wheel · lfo 3 · env 1 · env 2 · env 3 · macro 5 · macro 6 · macro 7 · macro 8 · macro 9 · macro 10 · macro 11 · macro 12 · macro 13 · macro 14 · macro 15 · macro 16 · macro 17 · macro 18 · macro 19 · macro 20 · vel · pitch | none |
| `mod32.dest` | none · osc1.fine · osc1.level · osc1.width · osc1.detune · osc1.blend · osc1.spread · osc1.position · osc1.posenv · osc2.fine · osc2.level · osc2.width · osc2.detune · osc2.blend · osc2.spread · osc2.position · osc2.posenv · sub.level · sub.noise · filter.cutoff · filter.res · filter.drive · filter.env · filter.keytrack · filter.velocity · fenv.attack · fenv.decay · fenv.sustain · fenv.release · amp.attack · amp.decay · amp.sustain · amp.release · penv.amount · penv.decay · lfo.rate · lfo.fade · lfo.pitch · lfo.cutoff · lfo.amp · lfo.width · voice.glide · voice.drift · vibrato.depth · vibrato.rate · velocity · dist.drive · dist.tone · dist.level · vowel.vowel · vowel.resonance · vowel.mix · comp.threshold · comp.ratio · comp.gain · pump.depth · chorus.rate · chorus.depth · chorus.mix · delay.time · delay.feedback · delay.tone · delay.mix · reverb.size · reverb.decay · reverb.highcut · reverb.mix · crush.rate · crush.mix · fxfilter.cutoff · fxfilter.res · fxfilter.mix · phaser.rate · phaser.depth · phaser.feedback · phaser.mix · flanger.rate · flanger.depth · flanger.feedback · flanger.mix · width.width · lfo1.rate · lfo2.rate | none |
| `mod32.amount` | -1.0 … 1.0 | 0.0 |
| `dist.place` | 1.0 … 13.0 | 1.0 |
| `vowel.place` | 1.0 … 13.0 | 3.0 |
| `comp.place` | 1.0 … 13.0 | 5.0 |
| `pump.place` | 1.0 … 13.0 | 6.0 |
| `chorus.place` | 1.0 … 13.0 | 9.0 |
| `delay.place` | 1.0 … 13.0 | 10.0 |
| `reverb.place` | 1.0 … 13.0 | 11.0 |
| `tone.place` | 1.0 … 13.0 | 12.0 |
| `crush.place` | 1.0 … 13.0 | 2.0 |
| `fxfilter.place` | 1.0 … 13.0 | 4.0 |
| `phaser.place` | 1.0 … 13.0 | 7.0 |
| `flanger.place` | 1.0 … 13.0 | 8.0 |
| `width.place` | 1.0 … 13.0 | 13.0 |
| `dist.rack` | off · on | off |
| `vowel.rack` | off · on | off |
| `comp.rack` | off · on | off |
| `pump.rack` | off · on | off |
| `chorus.rack` | off · on | off |
| `delay.rack` | off · on | off |
| `reverb.rack` | off · on | off |
| `tone.rack` | off · on | off |
| `crush.rack` | off · on | off |
| `fxfilter.rack` | off · on | off |
| `phaser.rack` | off · on | off |
| `flanger.rack` | off · on | off |
| `width.rack` | off · on | off |

### `drumfactory` — Drum Factory (instrument)

A drum you draw: one sample — drawn by hand, edited, or rendered from a kick recipe — tuned to a root note and played resampled from it, so it sits in the song's key; a fade-out applied as it plays; eight voices.

| parameter | range | default |
|---|---|---|
| `root` | 12.0 … 96.0 | 33.0 |
| `tune` | -100.0 … 100.0 ct | 0.0 ct |
| `fade.start` | 0.0 … 4000.0 ms | 0.0 ms |
| `fade.length` | 0.0 … 4000.0 ms | 0.0 ms |
| `fade.shape` | smooth · linear · fast · slow | smooth |
| `volume` | -60.0 … 6.0 dB | -6.0 dB |
| `velocity` | 0.0 … 1.0 | 0.5 |

### `grand` — Grand (instrument)

A grand piano computed from its physics: felt hammers solved against stiff strings, unison strings coupled through the bridge (two-stage decay, beating), a soundboard of bending modes, dampers, the sustain pedal and the strings that answer it. Nothing is sampled. A new value is heard from the next note struck; the pedals and the volume at once.

| parameter | range | default |
|---|---|---|
| `volume` | -40.0 … 12.0 dB | 0.0 dB |
| `tune` | 415.0 … 466.0 Hz | 440.0 Hz |
| `dynamics` | 0.25 … 2.0 | 1.0 |
| `hammer.hardness` | 0.1 … 10.0 | 1.0 |
| `hammer.mass` | 0.5 … 2.0 | 1.0 |
| `hammer.felt` | 0.0 … 3.0 | 1.0 |
| `hammer.strike` | 0.5 … 2.0 | 1.0 |
| `hammer.knock` | 0.0 … 4.0 | 1.0 |
| `string.unison` | 0.0 … 5.0 | 1.0 |
| `string.stretch` | 0.0 … 2.0 | 1.0 |
| `string.stiffness` | 0.1 … 10.0 | 1.0 |
| `string.sustain` | 0.25 … 4.0 | 1.0 |
| `string.damping` | 0.1 … 10.0 | 1.0 |
| `string.bloom` | 0.0 … 3.0 | 1.0 |
| `board.impedance` | 0.25 … 4.0 | 1.0 |
| `board.ring` | 0.25 … 4.0 | 1.0 |
| `board.resonance` | 0.0 … 2.0 | 1.0 |
| `board.width` | 0.0 … 1.0 | 1.0 |
| `pedal.sustain` | 0.0 … 1.0 | 0.0 |
| `pedal.soft` | 0.0 … 1.0 | 0.0 |
| `pedal.damper` | 0.25 … 4.0 | 1.0 |
| `mic.height` | 0.0 … 0.5 m | 0.0 m |
| `mic.lalong` | 0.0 … 1.0 | 0.55 |
| `mic.lacross` | 0.0 … 1.0 | 0.3 |
| `mic.ralong` | 0.0 … 1.0 | 0.45 |
| `mic.racross` | 0.0 … 1.0 | 0.7 |

Readings — what it measures, `get <dv>.<name>` while playing (0 stopped), never set (R-FX-17): `key` · `strikes` · `contact` (ms) · `force` (N) · `level` (dB) · `sounding.low` · `sounding.high` · `answering.low` · `answering.high`

### `trueposition` — True Position (effect)

A sound placed in a room: heard by two ears at the room's centre — straight from where it is, from its six images in the walls, and through a reverb — each path delayed by its length over the speed of sound, quieter by its distance and shadowed by the head.

| parameter | range | default |
|---|---|---|
| `room.x` | 1.0 … 40.0 m | 2.0 m |
| `room.y` | 1.0 … 40.0 m | 2.0 m |
| `room.z` | 1.0 … 40.0 m | 2.0 m |
| `source.x` | -1.0 … 1.0 | 0.6 |
| `source.y` | -1.0 … 1.0 | 0.6 |
| `source.z` | -1.0 … 1.0 | 0.6 |
| `mix.dry` | 0.0 … 1.0 | 1.0 |
| `mix.wet` | 0.0 … 1.0 | 0.5 |
| `reverb.mix` | 0.0 … 1.0 | 0.5 |
| `reverb.decay` | 1000.0 … 6000.0 ms | 1000.0 ms |
| `cut.low` | 20.0 … 10000.0 Hz | 200.0 Hz |
| `cut.high` | 10000.0 … 20000.0 Hz | 19000.0 Hz |
| `keepgain` | off · on | off |

### `prism` — Prism (effect)

An equaliser of up to 24 bands — bell, shelves, cuts, notch — each hearing the whole signal, its mid or its side; worked as IIR (no latency) or as FIR (linear phase). A band is there when it is on; every setting of every band is a parameter.

| parameter | range | default |
|---|---|---|
| `mode` | iir · fir | iir |
| `gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band1.on` | off · on | off |
| `band1.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band1.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band1.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band1.q` | 0.1 … 18.0 | 0.7071 |
| `band1.hears` | stereo · mid · side | stereo |
| `band2.on` | off · on | off |
| `band2.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band2.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band2.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band2.q` | 0.1 … 18.0 | 0.7071 |
| `band2.hears` | stereo · mid · side | stereo |
| `band3.on` | off · on | off |
| `band3.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band3.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band3.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band3.q` | 0.1 … 18.0 | 0.7071 |
| `band3.hears` | stereo · mid · side | stereo |
| `band4.on` | off · on | off |
| `band4.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band4.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band4.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band4.q` | 0.1 … 18.0 | 0.7071 |
| `band4.hears` | stereo · mid · side | stereo |
| `band5.on` | off · on | off |
| `band5.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band5.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band5.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band5.q` | 0.1 … 18.0 | 0.7071 |
| `band5.hears` | stereo · mid · side | stereo |
| `band6.on` | off · on | off |
| `band6.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band6.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band6.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band6.q` | 0.1 … 18.0 | 0.7071 |
| `band6.hears` | stereo · mid · side | stereo |
| `band7.on` | off · on | off |
| `band7.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band7.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band7.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band7.q` | 0.1 … 18.0 | 0.7071 |
| `band7.hears` | stereo · mid · side | stereo |
| `band8.on` | off · on | off |
| `band8.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band8.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band8.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band8.q` | 0.1 … 18.0 | 0.7071 |
| `band8.hears` | stereo · mid · side | stereo |
| `band9.on` | off · on | off |
| `band9.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band9.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band9.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band9.q` | 0.1 … 18.0 | 0.7071 |
| `band9.hears` | stereo · mid · side | stereo |
| `band10.on` | off · on | off |
| `band10.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band10.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band10.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band10.q` | 0.1 … 18.0 | 0.7071 |
| `band10.hears` | stereo · mid · side | stereo |
| `band11.on` | off · on | off |
| `band11.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band11.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band11.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band11.q` | 0.1 … 18.0 | 0.7071 |
| `band11.hears` | stereo · mid · side | stereo |
| `band12.on` | off · on | off |
| `band12.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band12.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band12.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band12.q` | 0.1 … 18.0 | 0.7071 |
| `band12.hears` | stereo · mid · side | stereo |
| `band13.on` | off · on | off |
| `band13.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band13.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band13.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band13.q` | 0.1 … 18.0 | 0.7071 |
| `band13.hears` | stereo · mid · side | stereo |
| `band14.on` | off · on | off |
| `band14.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band14.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band14.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band14.q` | 0.1 … 18.0 | 0.7071 |
| `band14.hears` | stereo · mid · side | stereo |
| `band15.on` | off · on | off |
| `band15.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band15.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band15.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band15.q` | 0.1 … 18.0 | 0.7071 |
| `band15.hears` | stereo · mid · side | stereo |
| `band16.on` | off · on | off |
| `band16.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band16.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band16.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band16.q` | 0.1 … 18.0 | 0.7071 |
| `band16.hears` | stereo · mid · side | stereo |
| `band17.on` | off · on | off |
| `band17.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band17.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band17.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band17.q` | 0.1 … 18.0 | 0.7071 |
| `band17.hears` | stereo · mid · side | stereo |
| `band18.on` | off · on | off |
| `band18.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band18.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band18.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band18.q` | 0.1 … 18.0 | 0.7071 |
| `band18.hears` | stereo · mid · side | stereo |
| `band19.on` | off · on | off |
| `band19.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band19.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band19.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band19.q` | 0.1 … 18.0 | 0.7071 |
| `band19.hears` | stereo · mid · side | stereo |
| `band20.on` | off · on | off |
| `band20.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band20.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band20.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band20.q` | 0.1 … 18.0 | 0.7071 |
| `band20.hears` | stereo · mid · side | stereo |
| `band21.on` | off · on | off |
| `band21.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band21.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band21.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band21.q` | 0.1 … 18.0 | 0.7071 |
| `band21.hears` | stereo · mid · side | stereo |
| `band22.on` | off · on | off |
| `band22.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band22.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band22.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band22.q` | 0.1 … 18.0 | 0.7071 |
| `band22.hears` | stereo · mid · side | stereo |
| `band23.on` | off · on | off |
| `band23.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band23.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band23.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band23.q` | 0.1 … 18.0 | 0.7071 |
| `band23.hears` | stereo · mid · side | stereo |
| `band24.on` | off · on | off |
| `band24.shape` | bell · lowshelf · highshelf · lowcut · highcut · notch | bell |
| `band24.freq` | 20.0 … 20000.0 Hz | 1000.0 Hz |
| `band24.gain` | -24.0 … 24.0 dB | 0.0 dB |
| `band24.q` | 0.1 … 18.0 | 0.7071 |
| `band24.hears` | stereo · mid · side | stereo |

### `entangle` — Entangle (effect)

A reverb: a pre-delay, twelve early reflections and an eight-line feedback delay network whose tail rings longer in the lows (bass ×) and dies faster above the damping frequency; modulated, widened, cut and mixed with the dry sound.

| parameter | range | default |
|---|---|---|
| `predelay` | 0.0 … 250.0 ms | 20.0 ms |
| `size` | 0.0 … 100.0 % | 60.0 % |
| `diffusion` | 0.0 … 100.0 % | 80.0 % |
| `decay` | 0.2 … 12.0 s | 2.4 s |
| `bass` | 0.5 … 2.0 x | 1.15 x |
| `damping` | 1000.0 … 20000.0 Hz | 6000.0 Hz |
| `lowcut` | 20.0 … 1000.0 Hz | 120.0 Hz |
| `highcut` | 2000.0 … 20000.0 Hz | 14000.0 Hz |
| `width` | 0.0 … 100.0 % | 100.0 % |
| `modulation` | 0.0 … 100.0 % | 15.0 % |
| `dry` | 0.0 … 100.0 % | 100.0 % |
| `wet` | 0.0 … 100.0 % | 30.0 % |

### `venturi` — Venturi (effect)

A compressor: a soft-kneed curve on the louder channel's level (peak or RMS), or on another strip's sound through a side chain and its high-pass; attack, release, makeup (or auto), and a dry/wet mix.

| parameter | range | default |
|---|---|---|
| `threshold` | -60.0 … 0.0 dB | -18.0 dB |
| `ratio` | 1.0 … 20.0 :1 | 4.0 :1 |
| `knee` | 0.0 … 24.0 dB | 6.0 dB |
| `attack` | 0.05 … 200.0 ms | 10.0 ms |
| `release` | 5.0 … 2000.0 ms | 120.0 ms |
| `makeup` | -12.0 … 24.0 dB | 0.0 dB |
| `auto` | off · on | on |
| `mix` | 0.0 … 100.0 % | 100.0 % |
| `sidechain` | off · on | off |
| `schp` | 20.0 … 500.0 Hz | 80.0 Hz |
| `detector` | peak · rms | peak |

Readings — what it measures, `get <dv>.<name>` while playing (0 stopped), never set (R-FX-17): `reduction` (dB) · `level` (dB)

### `aether` — Aether (effect)

A vocal chain in one device, in two modes — Realtime (nothing looks ahead) and Full (look-ahead inside one fixed delay a host compensates). Built so far: a gate that closes between phrases, Tune, which pulls each note onto a key's scale, De-ess, which turns "s" and "sh" down, an EQ of a low cut, body, presence and air, Compress, which evens loud and quiet, Warmth, a soft saturation, Chorus, a doubled, wider voice added beside it, Harmony, up to eight voices at intervals of Tune's key and scale, Delay, echoes in the song's time, and Reverb, a plate, a room, a hall or a chamber around it all.

| parameter | range | default |
|---|---|---|
| `mode` | realtime · full | realtime |
| `gate.on` | off · on | on |
| `gate.amount` | 0.0 … 1.0 | 0.6 |
| `gate.threshold` | -80.0 … 0.0 dB | -45.0 dB |
| `gate.range` | -60.0 … 0.0 dB | -24.0 dB |
| `gate.attack` | 0.1 … 50.0 ms | 1.0 ms |
| `gate.hold` | 0.0 … 500.0 ms | 60.0 ms |
| `gate.release` | 10.0 … 1000.0 ms | 150.0 ms |
| `gate.lookahead` | 0.0 … 10.0 ms | 3.0 ms |
| `tune.on` | off · on | on |
| `tune.amount` | 0.0 … 1.0 | 0.7 |
| `tune.key` | C · C# · D · D# · E · F · F# · G · G# · A · A# · B | C |
| `tune.scale` | major · minor · harmonic minor · dorian · mixolydian · major pentatonic · minor pentatonic · blues · chromatic · custom | major |
| `tune.note1` | off · on | off |
| `tune.note2` | off · on | on |
| `tune.note3` | off · on | off |
| `tune.note4` | off · on | on |
| `tune.note5` | off · on | on |
| `tune.note6` | off · on | off |
| `tune.note7` | off · on | on |
| `tune.note8` | off · on | off |
| `tune.note9` | off · on | on |
| `tune.note10` | off · on | off |
| `tune.note11` | off · on | on |
| `tune.speed` | 0.0 … 400.0 ms | 25.0 ms |
| `tune.humanize` | 0.0 … 100.0 % | 20.0 % |
| `tune.vibrato` | 0.0 … 100.0 % | 70.0 % |
| `tune.transpose` | -12.0 … 12.0 st | 0.0 st |
| `tune.fine` | -100.0 … 100.0 ct | 0.0 ct |
| `tune.reference` | 425.0 … 455.0 Hz | 440.0 Hz |
| `tune.range` | auto · low · middle · high | auto |
| `tune.formant` | off · keep | keep |
| `tune.formantshift` | -12.0 … 12.0 st | 0.0 st |
| `tune.tracking` | fast · fine | fine |
| `deess.on` | off · on | on |
| `deess.amount` | 0.0 … 1.0 | 0.6 |
| `deess.frequency` | 3000.0 … 12000.0 Hz | 7000.0 Hz |
| `deess.threshold` | -60.0 … 0.0 dB | -28.0 dB |
| `deess.range` | 0.0 … 24.0 dB | 8.0 dB |
| `deess.band` | split · wide | split |
| `deess.listen` | off · on | off |
| `deess.lookahead` | 0.0 … 5.0 ms | 2.0 ms |
| `eq.on` | off · on | on |
| `eq.amount` | 0.0 … 1.0 | 1.0 |
| `eq.lowcut` | 20.0 … 400.0 Hz | 90.0 Hz |
| `eq.slope` | 12 dB · 24 dB · 48 dB | 24 dB |
| `eq.body` | 80.0 … 600.0 Hz | 220.0 Hz |
| `eq.bodygain` | -15.0 … 15.0 dB | 1.5 dB |
| `eq.presence` | 1000.0 … 6000.0 Hz | 3200.0 Hz |
| `eq.presencegain` | -15.0 … 15.0 dB | 2.5 dB |
| `eq.air` | 6000.0 … 18000.0 Hz | 11000.0 Hz |
| `eq.airgain` | -15.0 … 15.0 dB | 3.0 dB |
| `eq.linear` | off · on | off |
| `comp.on` | off · on | on |
| `comp.amount` | 0.0 … 1.0 | 0.55 |
| `comp.threshold` | -60.0 … 0.0 dB | -20.0 dB |
| `comp.ratio` | 1.0 … 20.0 :1 | 3.0 :1 |
| `comp.attack` | 0.1 … 100.0 ms | 8.0 ms |
| `comp.release` | 10.0 … 1000.0 ms | 120.0 ms |
| `comp.knee` | 0.0 … 24.0 dB | 6.0 dB |
| `comp.makeup` | 0.0 … 24.0 dB | 4.0 dB |
| `comp.style` | clean · opto · vintage | clean |
| `comp.mix` | 0.0 … 100.0 % | 100.0 % |
| `comp.lookahead` | 0.0 … 10.0 ms | 3.0 ms |
| `warm.on` | off · on | on |
| `warm.amount` | 0.0 … 1.0 | 0.3 |
| `warm.type` | tape · tube · soft clip | tape |
| `warm.drive` | 0.0 … 24.0 dB | 6.0 dB |
| `warm.tone` | 0.0 … 100.0 % | 50.0 % |
| `warm.mix` | 0.0 … 100.0 % | 60.0 % |
| `warm.oversampling` | 2x · 4x · 8x | 4x |
| `chorus.on` | off · on | on |
| `chorus.send` | 0.0 … 1.0 | 0.25 |
| `chorus.voices` | 2 voices · 4 voices · 6 voices | 2 voices |
| `chorus.rate` | 0.05 … 5.0 Hz | 0.6 Hz |
| `chorus.depth` | 0.0 … 100.0 % | 35.0 % |
| `chorus.delay` | 5.0 … 40.0 ms | 14.0 ms |
| `chorus.width` | 0.0 … 100.0 % | 100.0 % |
| `chorus.lowcut` | 20.0 … 800.0 Hz | 200.0 Hz |
| `harmony.on` | off · on | off |
| `harmony.send` | 0.0 … 1.0 | 0.5 |
| `harmony.humanize` | 0.0 … 100.0 % | 30.0 % |
| `harmony.timing` | 0.0 … 60.0 ms | 12.0 ms |
| `harmony.formant` | off · keep | keep |
| `harmony.formantshift` | -12.0 … 12.0 st | 0.0 st |
| `harmony.lowcut` | 20.0 … 800.0 Hz | 160.0 Hz |
| `harmony.width` | 0.0 … 100.0 % | 100.0 % |
| `harmony.v1.on` | off · on · muted | on |
| `harmony.v1.interval` | -14.0 … 14.0 steps | 2.0 steps |
| `harmony.v1.level` | -24.0 … 6.0 dB | -5.0 dB |
| `harmony.v1.pan` | -100.0 … 100.0 | -60.0 |
| `harmony.v1.detune` | -50.0 … 50.0 ct | 6.0 ct |
| `harmony.v2.on` | off · on · muted | on |
| `harmony.v2.interval` | -14.0 … 14.0 steps | 4.0 steps |
| `harmony.v2.level` | -24.0 … 6.0 dB | -7.0 dB |
| `harmony.v2.pan` | -100.0 … 100.0 | 60.0 |
| `harmony.v2.detune` | -50.0 … 50.0 ct | -5.0 ct |
| `harmony.v3.on` | off · on · muted | off |
| `harmony.v3.interval` | -14.0 … 14.0 steps | -3.0 steps |
| `harmony.v3.level` | -24.0 … 6.0 dB | -8.0 dB |
| `harmony.v3.pan` | -100.0 … 100.0 | -45.0 |
| `harmony.v3.detune` | -50.0 … 50.0 ct | 0.0 ct |
| `harmony.v4.on` | off · on · muted | off |
| `harmony.v4.interval` | -14.0 … 14.0 steps | 7.0 steps |
| `harmony.v4.level` | -24.0 … 6.0 dB | -8.0 dB |
| `harmony.v4.pan` | -100.0 … 100.0 | 45.0 |
| `harmony.v4.detune` | -50.0 … 50.0 ct | 0.0 ct |
| `harmony.v5.on` | off · on · muted | off |
| `harmony.v5.interval` | -14.0 … 14.0 steps | -7.0 steps |
| `harmony.v5.level` | -24.0 … 6.0 dB | -8.0 dB |
| `harmony.v5.pan` | -100.0 … 100.0 | -45.0 |
| `harmony.v5.detune` | -50.0 … 50.0 ct | 0.0 ct |
| `harmony.v6.on` | off · on · muted | off |
| `harmony.v6.interval` | -14.0 … 14.0 steps | -5.0 steps |
| `harmony.v6.level` | -24.0 … 6.0 dB | -8.0 dB |
| `harmony.v6.pan` | -100.0 … 100.0 | 45.0 |
| `harmony.v6.detune` | -50.0 … 50.0 ct | 0.0 ct |
| `harmony.v7.on` | off · on · muted | off |
| `harmony.v7.interval` | -14.0 … 14.0 steps | 5.0 steps |
| `harmony.v7.level` | -24.0 … 6.0 dB | -8.0 dB |
| `harmony.v7.pan` | -100.0 … 100.0 | -45.0 |
| `harmony.v7.detune` | -50.0 … 50.0 ct | 0.0 ct |
| `harmony.v8.on` | off · on · muted | off |
| `harmony.v8.interval` | -14.0 … 14.0 steps | 9.0 steps |
| `harmony.v8.level` | -24.0 … 6.0 dB | -8.0 dB |
| `harmony.v8.pan` | -100.0 … 100.0 | 45.0 |
| `harmony.v8.detune` | -50.0 … 50.0 ct | 0.0 ct |
| `delay.on` | off · on | off |
| `delay.send` | 0.0 … 1.0 | 0.35 |
| `delay.sync` | off · on | on |
| `delay.note` | 1/16 · 1/8 · 1/8 dot · 1/4 · 1/4 dot · 1/2 | 1/8 dot |
| `delay.time` | 20.0 … 2000.0 ms | 375.0 ms |
| `delay.feedback` | 0.0 … 95.0 % | 45.0 % |
| `delay.pingpong` | off · on | on |
| `delay.width` | 0.0 … 100.0 % | 80.0 % |
| `delay.lowcut` | 20.0 … 1000.0 Hz | 250.0 Hz |
| `delay.highcut` | 1000.0 … 18000.0 Hz | 6000.0 Hz |
| `delay.duck` | 0.0 … 24.0 dB | 6.0 dB |
| `reverb.on` | off · on | off |
| `reverb.send` | 0.0 … 1.0 | 0.5 |
| `reverb.type` | plate · room · hall · chamber | plate |
| `reverb.size` | 0.0 … 100.0 % | 55.0 % |
| `reverb.decay` | 0.2 … 10.0 s | 2.2 s |
| `reverb.predelay` | 0.0 … 200.0 ms | 30.0 ms |
| `reverb.lowcut` | 20.0 … 1000.0 Hz | 220.0 Hz |
| `reverb.highcut` | 1000.0 … 18000.0 Hz | 8000.0 Hz |
| `reverb.width` | 0.0 … 100.0 % | 100.0 % |
| `reverb.duck` | 0.0 … 24.0 dB | 3.0 dB |
| `reverb.quality` | normal · high | high |

Readings — what it measures, `get <dv>.<name>` while playing (0 stopped), never set (R-FX-17): `gate.level` (dB) · `gate.gain` (dB) · `tune.pitch` (MIDI) · `tune.target` (MIDI) · `tune.confidence` · `deess.level` (dB) · `deess.reduction` (dB) · `comp.level` (dB) · `comp.reduction` (dB)
