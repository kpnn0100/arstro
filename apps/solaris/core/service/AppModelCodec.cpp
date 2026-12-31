#include "AppModelCodec.h"
#include "Format.h"
#include "Notation.h"

namespace arstro
{
namespace solaris
{
    const std::vector<ModelField> &appModelFields()
    {
        static const std::vector<ModelField> f = {
            {"screen", "string", "home | project"},
            {"projectPath", "string", "the open .slp"},
            {"projectName", "string", "the song's name"},
            {"dirty", "bool", "unsaved changes"},
            {"bpm", "number", "tempo"},
            {"sig", "string", "meter, n/d"},
            {"sampleRate", "int", "the project's rate"},
            {"masterGain", "number", "dB"},
            {"masterGainFormula", "string", "the formula driving it, \"\" = none (R-AUTO-1)"},
            {"undoLabel", "string", "what `undo` would take back, \"\" = nothing (R-EDM-1)"},
            {"redoLabel", "string", "what `redo` would put back"},
            {"undoDepth", "int", "edits `undo` can take back"},
            {"redoDepth", "int", "steps `redo` can put back (down the newest branches)"},
            {"history", "object[]", "the song's history TREE, oldest first (R-HIST-2) — what `history` prints"},
            {"history[].id", "int", "never reused while the song is open; `history jump <id>`"},
            {"history[].parent", "int", "-1 at the root (the song as it was opened or made)"},
            {"history[].label", "string", "what made it: the command (`set ch_2.gain`), or New song / Opened"},
            {"historyCurrent", "int", "the node the song is now (-1: no song)"},
            {"recovery", "string", "the open song's path when it has an autosave newer than it — `project recover` restores it (R-SAFE-2)"},
            {"recoveryAge", "number", "how old that autosave is, seconds (-1: none)", false},
            {"masterOut", "string[]", "the port ids the master feeds"},
            {"mixers", "object[]", "mixer pages in order"},
            {"mixers[].id", "string", ""},
            {"mixers[].name", "string", ""},
            {"mixers[].order", "int", "processing and tab order"},
            {"mixers[].strips", "string[]", "its strips in processing order"},
            {"strips", "object[]", "every strip, in processing order"},
            {"strips[].id", "string", ""},
            {"strips[].name", "string", ""},
            {"strips[].kind", "string", "audio | instrument | bus"},
            {"strips[].mixer", "string", "the mixer it lives on (resolved)"},
            {"strips[].order", "int", "position on its mixer"},
            {"strips[].out", "string", "master, a strip id, or a port id (resolved)"},
            {"strips[].gain", "number", "dB"},
            {"strips[].pan", "number", "−1 … +1"},
            {"strips[].gainFormula", "string", "the formula driving the gain, \"\" = none (R-AUTO-1)"},
            {"strips[].panFormula", "string", "the formula driving the pan, \"\" = none"},
            {"strips[].mute", "bool", ""},
            {"strips[].solo", "bool", ""},
            {"strips[].input", "string", "R-REC-1: the input port it monitors and records; empty = none"},
            {"strips[].midi", "string", "R-MIDI-5: the named MIDI port it is fixed to; empty = the keyboard reaches it when armed"},
            {"strips[].midiProblem", "string", "… why that port brings nothing on this machine; empty = it does"},
            {"strips[].monitor", "string", "R-REC-1: auto (heard while armed and stopped or recording) | on | off"},
            {"strips[].audible", "bool", "false when muted or silenced by another strip's solo (R-MIX-7)"},
            {"strips[].colour", "int", "an index into the track colours: its own, else from its id — never −1"},
            {"strips[].sends", "object[]", "its sends"},
            {"strips[].sends[].id", "string", ""},
            {"strips[].sends[].to", "string", "a strip on a later mixer, master, or a port"},
            {"strips[].sends[].gain", "number", "dB"},
            {"strips[].sends[].pre", "bool", "pre-fader"},
            {"strips[].sends[].gainFormula", "string", "the formula driving the send's gain, \"\" = none"},
            {"strips[].sends[].sidechain", "bool", "a sidechain key: into the target's compressors' detectors, not its input (R-MIX-15)"},
            {"strips[].devices", "object[]", "the rack, in order (an instrument strip's first is its instrument)"},
            {"strips[].devices[].id", "string", ""},
            {"strips[].devices[].type", "string", "the DSP registry type"},
            {"strips[].devices[].label", "string", "the registry's label"},
            {"strips[].devices[].instrument", "bool", ""},
            {"strips[].devices[].bypass", "bool", ""},
            {"strips[].devices[].takesSample", "bool", "it plays a recorded sound (a sampler, R-EDM-8)"},
            {"strips[].devices[].takesDefinition", "bool", "R-INST-9: … its sample an instrument's definition — an .sfz naming its sounds (a multi-sample)"},
            {"strips[].devices[].sample", "string", "that sound, as stored (relative to the song); \"\" = none"},
            {"strips[].devices[].labels", "object[]", "R-INST-19: the player's own names for its parameters (`device label`); absent when it has none"},
            {"strips[].devices[].labels[].param", "string", "the parameter (\"macro.1\")"},
            {"strips[].devices[].labels[].name", "string", "its name (\"Brightness\")"},
            {"strips[].devices[].tables", "object[]", "R-INST-18: the wavetables it holds, one per name its type has (Pulsar: osc1, osc2); empty for most"},
            {"strips[].devices[].tables[].name", "string", "the table's name — `device table <dv> <name> --src <file>` gives it one"},
            {"strips[].devices[].tables[].label", "string", "the sound it was made from (to show); \"\" = none given"},
            {"strips[].devices[].tables[].hz", "number", "the note found in that sound; 0 = it was a table already"},
            {"strips[].devices[].tables[].frames", "int", "its cycles (2048 points each); 0 = none given — `user` plays the basic table"},
            {"strips[].devices[].tables[].meshFrames", "int", "the table thinned to draw: this many frames …"},
            {"strips[].devices[].tables[].meshPoints", "int", "… of this many points"},
            {"strips[].devices[].tables[].mesh", "number[]", "… −1 … 1, frame after frame"},
            {"strips[].devices[].known", "bool", "false when this build's registry lacks the type (kept, not played)"},
            {"strips[].devices[].lastChanged", "string", "the parameter last written, by anyone (R-WIN-2)"},
            {"strips[].devices[].plugin", "string", "R-VST-6: type vst3 — another maker's plugin, its class id (its name is `label`); \"\" = a registry device"},
            {"strips[].devices[].offline", "bool", "R-VST-6: the plugin is not playing (never started, crashed, overran) — an effect passes dry, an instrument is silent"},
            {"strips[].devices[].why", "string", "R-VST-6: why it is offline (`device reload <dv>` starts it again)"},
            {"strips[].devices[].editor", "bool", "R-VST-6: the plugin's own editor window is open (`device editor <dv>`)"},
            {"strips[].devices[].readings", "object[]", "R-FX-17: what it measures (a tuner's pitch) — the registry's readings; absent for a device that measures nothing"},
            {"strips[].devices[].readings[].name", "string", "the key `get <dv>.<name>` reads it by"},
            {"strips[].devices[].readings[].label", "string", "for a person"},
            {"strips[].devices[].readings[].unit", "string", "\"Hz\", \"dB\", \"ct\", \"\" (a number: a tuner's note is a MIDI number)"},
            {"strips[].devices[].readings[].value", "number", "as heard now, while playing; 0 stopped", false},
            {"strips[].devices[].groups", "object[]", "R-UI-12: its parameter groups' titles, the registry's — `prefix` (before a parameter's dot, \"\" for none) and `label`"},
            {"strips[].devices[].groups[].prefix", "string", "the prefix before a parameter's dot; \"\" = the parameters with none"},
            {"strips[].devices[].groups[].label", "string", "its title, for a person"},
            {"strips[].devices[].groups[].page", "string", "R-UI-20: the page of the instrument's face it is on, the registry's (REQ-device-13) — the groups are in the pages' order; \"\" = the one panel"},
            {"strips[].devices[].params", "object[]", "every registry parameter, stored or default (R-UI-5)"},
            {"strips[].devices[].params[].name", "string", "the registry name, e.g. filter.cutoff"},
            {"strips[].devices[].params[].label", "string", ""},
            {"strips[].devices[].params[].unit", "string", "Hz, dB, ms, st, ct, oct, or empty"},
            {"strips[].devices[].params[].text", "string", "as stored: a number, or a choice's name"},
            {"strips[].devices[].params[].value", "number", "engineering units; a choice = its index"},
            {"strips[].devices[].params[].min", "number", ""},
            {"strips[].devices[].params[].max", "number", ""},
            {"strips[].devices[].params[].def", "number", ""},
            {"strips[].devices[].params[].choices", "string[]", "empty unless a choice"},
            {"strips[].devices[].params[].logScale", "bool", "a control's taper: moves in ratios (frequencies, times)"},
            {"strips[].devices[].params[].integer", "bool", "whole steps only"},
            {"strips[].devices[].params[].formula", "string", "the formula driving it, \"\" = its own value plays (R-AUTO-1)"},
            {"strips[].peak", "number[]", "the last played block's peaks, L/R (R-PLAY-3)", false},
            {"strips[].rms", "number[]", "RMS over the last 300 ms, L/R (R-METER-2)", false},
            {"strips[].hold", "number[]", "the held peak, L/R: the most of the last 1.5 s, then falling 20 dB a second", false},
            {"strips[].clip", "bool", "reached full scale since `meters clear` — a latch", false},
            {"strips[].cpu", "number", "R-PERF-1: its share of the audio thread's time, of a block (0 stopped)", false},
            {"strips[].frozen", "string", "R-PERF-3: the file it plays instead of its own work ('' not frozen) — `strip freeze|unfreeze`"},
            {"strips[].vca", "string", "R-MIX-19: the VCA (a strip of kind vca) it follows — `set <ch>.vca=…`; \"\" none"},
            {"strips[].vcaGain", "number", "R-MIX-19: the dB its VCA adds to its own gain (0 for none)"},
            {"strips[].members", "string[]", "R-MIX-19: on a VCA, the strips that follow it, in processing order"},
            {"strips[].phase", "bool", "R-MIX-20: its polarity inverted (after its rack) — `set <ch>.phase=on|off`"},
            {"strips[].width", "number", "R-MIX-20: its stereo width, % (0 one channel … 100 as it is … 200 the side doubled)"},
            {"strips[].soloSafe", "bool", "R-MIX-20: a bus no solo silences — `set <bus>.soloSafe=true|false`"},
            {"strips[].clipCount", "int", "fed by: clips playing through it (R-MIX-8)"},
            {"strips[].fromLanes", "string[]", "fed by: the lanes those clips are drawn on"},
            {"strips[].fromStrips", "string[]", "fed by: strips whose output or a send lands here"},
            {"strips[].targets", "string[]", "where its output or a send may go (R-MIX-4): strips LATER in processing order (a later mixer, or after it on its own), master, output ports"},
            {"strips[].keyTargets", "string[]", "where a sidechain key may go (R-MIX-15): the strips of targets"},
            {"masterDevices", "object[]", "the master's rack, shaped like strips[].devices"},
            {"lanes", "object[]", "timeline rows, in order"},
            {"lanes[].id", "string", ""},
            {"lanes[].name", "string", ""},
            {"lanes[].order", "int", ""},
            {"lanes[].colour", "int", "−1 = none"},
            {"lanes[].strip", "string", "R-LANE-3: the instrument strip it is the track of — what is on it plays through it; empty = a plain lane"},
            {"lanes[].ownName", "bool", "false: a track showing its instrument strip's name (renaming the strip renames it)"},
            {"lanes[].group", "string", "R-ARR-3: the lane group it is in; empty = none"},
            {"lanes[].automation", "string", "R-AUTO-14: the automation it is the track of — its clips go there; empty = none"},
            {"groups", "object[]", "R-ARR-3: lane groups, in the order of their first lanes — each group's lanes side by side"},
            {"groups[].id", "string", "lg_n"},
            {"groups[].name", "string", ""},
            {"groups[].folded", "bool", "folded: its lanes are ONE row on the timeline"},
            {"groups[].lanes", "string[]", "its lanes, in order"},
            {"versions", "object[]", "R-VER: versions of the song, in creation order — each its base resolved live with its changes on top"},
            {"versions[].id", "string", "vr_n"},
            {"versions[].name", "string", "never `main` (the song itself)"},
            {"versions[].base", "string", "an earlier version's id, or `main`"},
            {"versions[].frozen", "bool", "R-VER-3: it reads its snapshot; an edit while it is open is refused"},
            {"versions[].changes", "number", "its deltas: fields set or unset, nodes dropped, bodies, orders"},
            {"versions[].own", "number", "nodes only it has"},
            {"versions[].dangling", "number", "changes whose node its base no longer has — ignored until `version rebase` prunes them"},
            {"versions[].problem", "string", "why it does not stand as a song (its base broke it); \"\" when it does"},
            {"version", "string", "R-VER: the open version's id, or `main` — the song on screen and heard is its resolution"},
            {"transport.launched", "object[]", "R-LAUNCH-1: the strips the session plays (or will) — live, never in a render"},
            {"transport.launched[].strip", "string", "ch_n"},
            {"transport.launched[].session", "bool", "its launch has landed: it plays `slot`, not the arrangement"},
            {"transport.launched[].slot", "string", "the slot playing, \"\" none (stopped: silent)"},
            {"transport.launched[].next", "string", "what lands on `at`: a slot's id, `stop`, `back` — \"\" nothing"},
            {"transport.launched[].at", "number", "beats"},
            {"transport.launched[].progress", "number", "0 … 1 through the playing slot's loop"},
            {"missing", "object[]", "R-COLLECT-1: each file the song names (main or any version) that cannot be read — `project relink` finds it"},
            {"missing[].path", "string", "as the song names it (relative to its folder, or absolute)"},
            {"missing[].users", "string[]", "what names it — ids; a version's prefixed `vr_n:`"},
            {"scenes", "object[]", "R-LAUNCH-1: the session grid's rows, by order"},
            {"scenes[].id", "string", "sc_n"},
            {"scenes[].name", "string", ""},
            {"scenes[].order", "int", "its row, 0 the top"},
            {"slots", "object[]", "R-LAUNCH-1: the grid's cells — what a strip plays when launched in a scene"},
            {"slots[].id", "string", "sl_n"},
            {"slots[].name", "string", "\"\" = its pattern's or file's"},
            {"slots[].scene", "string", "its row"},
            {"slots[].strip", "string", "its column: an instrument strip (a pattern) or an audio strip (a file)"},
            {"slots[].pattern", "string", "pt_n, or \"\""},
            {"slots[].src", "string", "a file as the song names it, or \"\""},
            {"slots[].length", "number", "beats a loop lasts — the pattern's, or the file span's, when not set"},
            {"slots[].gain", "number", "dB"},
            {"launchQuantize", "string", "R-LAUNCH-1: where a launch, a stop or a return lands — bar, beat or none"},
            {"video", "object", "R-VIDEO-1: the song's picture — `id` \"\" when it has none"},
            {"video.id", "string", "vd_n"},
            {"video.src", "string", "its file, as the song names it"},
            {"video.offset", "number", "seconds into the song (its clock, the tempo map's) its first frame shows"},
            {"video.duration", "number", "seconds, as the host read it"},
            {"video.width", "int", "pixels"},
            {"video.height", "int", "pixels"},
            {"video.fps", "number", "frames a second"},
            {"video.offline", "bool", "the host cannot read it"},
            {"video.time", "number", "the picture's seconds at the heard position (−1: before it starts or after it ends) — moving while playing"},
            {"video.path", "string", "the file as the host opens it — resolved against the song's folder"},
            {"video.at", "number", "the beat its first frame shows on (through the tempo map; negative: before the song)"},
            {"video.end", "number", "the beat it ends on (its length after `at`, through the tempo map)"},
            {"sync", "object", "R-COLLAB-1: the song's file, watched — what the last sync did, and the conflicts it asked"},
            {"sync.count", "int", "times the song followed its file (a front end says each)"},
            {"sync.said", "string", "what the last sync did, as a sentence"},
            {"sync.conflicts", "object[]", "the nodes two people changed, asked — `project sync --take theirs|mine <node>`"},
            {"sync.conflicts[].node", "string", "an id, rack:<track>, bind:<address>, or project:<field> (a header field)"},
            {"sync.conflicts[].what", "string", "what it is, said (\"strip Bass\", \"the song's sig\")"},
            {"sync.conflicts[].how", "string", "both changed | changed here, removed there | removed here, changed there | both added"},
            {"sync.conflicts[].mine", "string", "its lines here (\"\" where it is not)"},
            {"sync.conflicts[].theirs", "string", "its lines in the file (\"\" where it is not)"},
            {"sync.waiting", "bool", "the file changed again while conflicts are asked: merged once they are answered"},
            {"sync.unreadable", "bool", "the file is there but does not read as a song (a copy still arriving, Git's markers)"},
            {"video.thumbs", "object[]", "a point every second of the picture (every length/240 s for a long one) — where the lane draws a thumbnail"},
            {"video.thumbs[].beat", "number", "the song's beat (through the tempo map)"},
            {"video.thumbs[].time", "number", "the picture's seconds there"},
            {"clips", "object[]", "every clip"},
            {"clips[].id", "string", ""},
            {"clips[].name", "string", ""},
            {"clips[].track", "string", "the strip it sounds through"},
            {"clips[].lane", "string", "the lane it is drawn on (\"\" = its strip's own row)"},
            {"clips[].kind", "string", "audio | note | automation (R-AUTO-14)"},
            {"clips[].src", "string", "audio: the file"},
            {"clips[].pattern", "string", "note: the pattern it plays"},
            {"clips[].at", "number", "beats"},
            {"clips[].length", "number", "beats, resolved"},
            {"clips[].offset", "number", "R-LAUNCH-1: a note clip's start, beats into its pattern (0: its start)"},
            {"clips[].in", "number", "seconds into the file"},
            {"clips[].out", "number", "seconds into the file"},
            {"clips[].gain", "number", "dB"},
            {"clips[].fadeIn", "number", "beats"},
            {"clips[].fadeOut", "number", "beats"},
            {"clips[].loop", "bool", ""},
            {"clips[].offline", "bool", "the file could not be read"},
            {"clips[].linked", "int", "clips playing the same pattern — or, an automation clip, the same automation — this one included (R-CLIP-3, R-AUTO-14)"},
            {"clips[].takes", "string[]", "R-REC-2: a loop recording's passes, the files, in the order played (1-based in the comp)"},
            {"clips[].comp", "object[]", "R-REC-2: which take plays where — song beats [from, to); elsewhere the last take"},
            {"clips[].comp[].take", "int", "1-based"},
            {"clips[].comp[].from", "number", "beats"},
            {"clips[].comp[].to", "number", "beats"},
            {"clips[].plays", "object[]", "R-REC-2: the comp resolved — runs covering the clip, each the take heard there (the last where the comp says nothing)"},
            {"clips[].plays[].take", "int", ""},
            {"clips[].plays[].from", "number", "beats"},
            {"clips[].plays[].to", "number", "beats"},
            {"clips[].reverse", "bool", "R-EDIT-1: the span played backwards (audio)"},
            {"clips[].fadeInHeard", "number", "beats — R-EDIT-1: the fade in as heard: grown to cover an earlier clip overlapping it on its lane (a crossfade)"},
            {"clips[].fadeOutHeard", "number", "beats — R-EDIT-1: the fade out as heard: grown to cover a later clip overlapping it on its lane"},
            {"clips[].warp", "bool", "R-WARP-1: it follows the song's tempo — it lasts its span's own beats, stretched"},
            {"clips[].bpm", "number", "R-WARP-1: its own tempo (0: not known)"},
            {"clips[].pitch", "number", "semitones — R-WARP-1: its span moved, its length kept"},
            {"clips[].automation", "string", "R-AUTO-14: an automation clip's automation (it plays through no strip)"},
            {"patterns", "object[]", "every pattern"},
            {"patterns[].id", "string", ""},
            {"patterns[].name", "string", ""},
            {"patterns[].length", "number", "beats"},
            {"patterns[].clips", "int", "clips playing it"},
            {"patterns[].strip", "string", "the strip its first clip plays through"},
            {"patterns[].instrument", "string", "that strip's instrument type (what names its keys)"},
            {"patterns[].strips", "string[]", "R-BROWSE-4: every strip a clip of it plays through, in clip order"},
            {"patterns[].lastStrip", "string", "the strip its newest clip plays through — where the MIDI list drops it off a track"},
            {"patterns[].notes", "object[]", "sorted by (at, pitch)"},
            {"patterns[].notes[].pitch", "int", "0…127"},
            {"patterns[].notes[].at", "number", "beats from the pattern's start"},
            {"patterns[].notes[].length", "number", "beats"},
            {"patterns[].notes[].vel", "int", "1…127"},
            {"patterns[].notes[].chance", "number", "R-ROLL-11: the odds it sounds in a repetition, 0 … 1 — rolled per clip and repetition by a hash"},
            {"patterns[].scale", "string", "R-ROLL-11: \"D dorian\" — placed and moved notes land on it; \"\" none"},
            {"patterns[].scaleMask", "int", "its pitch classes: bit k for pitch class k (C = 0); 0 none"},
            {"patterns[].expr", "object[]", "R-MIDI-3: expression lanes' points, sorted by (lane, at) — linear between, held at the ends"},
            {"patterns[].expr[].lane", "string", "bend (−1 … +1) | cc0 … cc127 (0 … 1; cc1 the mod wheel)"},
            {"patterns[].expr[].at", "number", "beats from the pattern's start"},
            {"patterns[].expr[].value", "number", "bend −1 … +1, a controller 0 … 1"},
            {"markers", "object[]", "R-ARR-1: named places in the song, by time"},
            {"markers[].id", "string", "mk_n"},
            {"markers[].name", "string", ""},
            {"markers[].note", "string", "free text (Interstellar's marker note)"},
            {"markers[].at", "number", "beats"},
            {"markers[].length", "number", "beats — a section; 0 a point"},
            {"markers[].end", "number", "where its section ends: at + length, else the next marker, else the song's end"},
            {"markers[].seconds", "number", "where `at` is heard, through the tempo map"},
            {"markers[].endSeconds", "number", "where `end` is heard"},
            {"songChords", "object[]", "R-ASSIST-1: the song's chords, by time — what `chords detect` heard (`chords` is `--chord`'s vocabulary)"},
            {"songChords[].id", "string", "cd_n"},
            {"songChords[].name", "string", "C, Am, F#, Bbm — a major or minor triad"},
            {"songChords[].at", "number", "beats"},
            {"songChords[].length", "number", "beats"},
            {"tempos", "object[]", "R-TEMPO-1: the tempo map's changes, by time — before the first, `bpm`"},
            {"tempos[].id", "string", "tp_n"},
            {"tempos[].at", "number", "beats"},
            {"tempos[].bpm", "number", "beats a minute from there"},
            {"tempos[].ramp", "bool", "reached gliding (linearly in beats) from the tempo before"},
            {"tempos[].seconds", "number", "where it is heard (computed through the map)"},
            {"presets", "object[]", "R-PRESET-1: every device preset — yours, then the factory's of a name you have not — by type, then name"},
            {"presets[].category", "string", "R-PRESET-4: the folder a browser files it under (its file's `category`); \"Init\" for every type's built-in default"},
            {"presets[].type", "string", "the registry type it is for"},
            {"presets[].name", "string", ""},
            {"presets[].factory", "bool", "shipped with the app (never written or deleted)"},
            {"templates", "object[]", "R-PRESET-2: every song template — yours, then the factory's of a name you have not — by name"},
            {"templates[].name", "string", "what `project new --template` takes"},
            {"templates[].factory", "bool", "shipped with the app (never written or deleted)"},
            {"automations", "object[]", "every automation (R-AUTO-4)"},
            {"automations[].id", "string", "au_n — what a formula names"},
            {"automations[].name", "string", "\"<owner> · <parameter>\" when made from one"},
            {"automations[].unit", "string", ""},
            {"automations[].from", "string", "the address it was made from (a hint, not a link)"},
            {"automations[].min", "number", ""},
            {"automations[].max", "number", ""},
            {"automations[].loop", "number", "beats — the cycle its clips repeat: its `length` (R-AUTO-14; R-AUTO-12's own loop withdrawn)"},
            {"automations[].at", "number", "always 0 — R-AUTO-12's span, withdrawn (R-AUTO-14: clips place it)"},
            {"automations[].length", "number", "beats — its own time, 0 … length; a clip longer repeats it (R-AUTO-14)"},
            {"automations[].rest", "number", "R-AUTO-14: its value before its first clip, and with none"},
            {"automations[].of", "string", "R-AUTO-14: a clip's own curve (Make unique) — the automation it is a copy of, which it drives; empty = none"},
            {"automations[].clips", "int", "R-AUTO-14: clips playing it"},
            {"automations[].points", "object[]", "sorted by at"},
            {"automations[].points[].at", "number", "beats — its own (R-AUTO-14)"},
            {"automations[].points[].value", "number", "in the automation's unit"},
            {"automations[].points[].shape", "string", "linear | hold | smooth | bezier — the segment after it (bezier: both its sides)"},
            {"automations[].points[].speedIn", "number", "bezier (R-AUTO-10): the slope arriving, in the automation's unit per beat"},
            {"automations[].points[].inflIn", "number", "bezier: how far into the segment before it that slope pulls, % (0 < x ≤ 100)"},
            {"automations[].points[].speedOut", "number", "bezier: the slope leaving, unit per beat"},
            {"automations[].points[].inflOut", "number", "bezier: how far into the segment after it, %"},
            {"automations[].usedBy", "string[]", "addresses whose formula reads it"},
            {"automations[].now", "number", "its value at the playhead (`transport.position`) by the engine's own evaluator; follows the "
                                            "transport while playing (R-AUTO-11)", false},
            {"bindings", "object[]", "every formula (R-AUTO-1/9)"},
            {"bindings[].address", "string", "what it drives"},
            {"bindings[].formula", "string", "as typed, with its leading ="},
            {"bindings[].reads", "string[]", "the automations and addresses it reads"},
            {"bindings[].ok", "bool", "false = INERT: the address's own value plays"},
            {"bindings[].problem", "string", "why it is inert"},
            {"bindings[].live", "number", "its value at the HEARD position (R-MIX-16): the engine's while playing, eval's at the transport when stopped", false},
            {"ports", "object[]", "logical ports (R-DEV-3)"},
            {"ports[].id", "string", ""},
            {"ports[].name", "string", ""},
            {"ports[].dir", "string", "in | out"},
            {"ports[].channels", "int", ""},
            {"ports[].device", "string", "R-DEV-10: the device this machine's settings give it (\"\" = the default output or input)"},
            {"ports[].deviceLabel", "string", "that device's name as shown — \"System default\" for none"},
            {"matrix", "object", "the routing matrix (R-MIX-9), computed once for every face"},
            {"matrix.columns", "string[]", "its columns: every strip some strip may or does reach (processing order), \"master\", the output ports — every route and key has a cell"},
            {"lengthBeats", "number", "where the last clip ends"},
            {"lengthSeconds", "number", "where the last clip ends, heard (through the tempo map)"},
            {"audit", "string[]", "the last `audit`'s findings"},
            {"lastError", "string", "the last refusal or failure"},
            {"recents", "object[]", "Home's cards, newest first (R-HOME-1)"},
            {"recents[].path", "string", ""},
            {"recents[].name", "string", ""},
            {"recents[].bpm", "number", ""},
            {"recents[].lengthBeats", "number", ""},
            {"recents[].strips", "int", ""},
            {"recents[].missing", "bool", "the file is gone or no longer a song"},
            {"recents[].recovery", "bool", "an autosave newer than it: unsaved edits to recover (R-SAFE-2)"},
            {"settings", "object", "the MACHINE's settings (R-SET-2)"},
            {"settings.sampleRate", "int", "new songs, and the clock device's rate"},
            {"settings.bufferSize", "int", "frames per device write"},
            {"settings.latencyMs", "number", "what that buffer costs at that rate"},
            {"settings.output", "string", "the clock device ('' = the system default)"},
            {"settings.input", "string", ""},
            {"settings.folders", "string[]", "the browser's quick-access folders, in order"},
            {"settings.pluginFolders", "string[]", "R-VST-12: where `plugins scan` looks, in order"},
            {"settings.pluginFoldersDefault", "bool", "R-VST-12: the list is still the host's defaults (never edited)"},
            {"settings.ports", "string[]", "<port>=<device>:<channel> on this machine"},
            {"settings.metronome", "bool", "clicks while playing (R-TIME-4), never in a render"},
            {"settings.metronomeLevel", "number", "dB"},
            {"settings.auditionLevel", "number", "dB: a sample previewed from the browser (R-EDM-9)"},
            {"settings.newBpm", "number", "a new song's tempo without --bpm"},
            {"settings.newSig", "string", "a new song's meter without --sig"},
            {"settings.reducedMotion", "bool", "the UI's tweens collapse (with the OS's own setting)"},
            {"settings.uiScale", "int", "R-ACCESS-1: the window drawn at this % — 75, 90, 100, 125, 150, 175 or 200; eased"},
            {"settings.highContrast", "bool", "R-ACCESS-1: the neutrals toward black, white text and solid borders; eased"},
            {"settings.language", "string", "R-ACCESS-2: auto (the OS's, when Solaris has it) | a code of settings.languages"},
            {"settings.languages", "object[]", "R-ACCESS-2: every language the window can draw in — English, each table compiled in, en-XA"},
            {"settings.languages[].code", "string", "R-ACCESS-2: en, vi, en-XA (the pseudo-language) …"},
            {"settings.languages[].name", "string", "R-ACCESS-2: the language's name in itself"},
            {"settings.showIds", "bool", "every object's id drawn beside its name (R-UI-11)"},
            {"settings.agent", "string", "R-AGENT-2: the user's agent: claude | acp:<command> | cmd:<command>"},
            {"assist", "object", "R-AGENT-1: the conversation with the user's agent; left out of a stable dump (a process, not the song)"},
            {"assist.state", "string", "R-AGENT-1: off | starting | ready | busy | failed (left out of a stable dump: it is a process, not the song)"},
            {"assist.agent", "string", "R-AGENT-1: the agent as it named itself"},
            {"assist.messages", "object[]", "R-AGENT-1: the conversation, oldest first"},
            {"assist.messages[].role", "string", "user | agent | tool | error | info"},
            {"assist.messages[].text", "string", ""},
            {"assist.choices", "object[]", "R-AGENT-1: the agents found on this machine, after `assist agents`"},
            {"assist.choices[].id", "string", "claude, gemini, custom …"},
            {"assist.choices[].name", "string", ""},
            {"assist.choices[].agent", "string", "what `settings set agent=` takes to use it"},
            {"assist.choices[].installed", "bool", ""},
            {"assist.choices[].note", "string", "installed, or how to get it"},
            {"settings.autosave", "int", "seconds between autosaves of an unsaved song; 0 = off (R-SAFE-1)"},
            {"settings.driver", "string", "pulse | pipewire | alsa | web: how the clock device is reached (R-DEV-9; alsa = the sound card itself, R-DEV-11; web = the pages that listen, R-SVC-7)"},
            {"settings.recordQuantize", "string", "off | 1/4 | 1/8 | 1/16 | 1/32: where a recorded note's start lands (R-MIDI-2)"},
            {"settings.countIn", "int", "bars of click before a recording, 0 … 4 (R-MIDI-2)"},
            {"settings.midiInputs", "string", "all | none | MIDI port names, comma-separated: the keyboards Solaris listens to (R-MIDI-2)"},
            {"armed", "string", "the strip the MIDI keyboard plays ('' none) — the session's, never saved (R-MIDI-2)"},
            {"macros", "object[]", "R-CTRL-3: the song's macros, in creation order"},
            {"macros[].id", "string", "mc_1 …"},
            {"macros[].name", "string", ""},
            {"macros[].port", "string", "the named MIDI port it listens to; empty = any device"},
            {"macros[].kind", "string", "note | cc; empty = no trigger yet"},
            {"macros[].number", "number", "the key as pressed on the device, or the controller"},
            {"macros[].trigger", "string", "the trigger in words: `midi10 · C2`"},
            {"macros[].script", "string", "its lines, `;` between them"},
            {"macros[].again", "string", "what the next press runs instead; empty = the same again"},
            {"macros[].problem", "string", "what would keep it from working here; empty = nothing"},
            {"macros[].through", "bool", "its key sounds too"},
            {"macros[].on", "bool", "off: it rests"},
            {"macros[].engaged", "bool", "its next press runs `again`"},
            {"macros[].runs", "number", "times it ran in this session"},
            {"macros[].current", "bool", "R-LIVE-4: the scene in force: the last run of the macros with no second press that set something"},
            {"knobs", "object[]", "R-CTRL-4: the song's macro knobs, in creation order"},
            {"knobs[].id", "string", "kn_1 …"},
            {"knobs[].name", "string", ""},
            {"knobs[].value", "number", "its position, 0 … 1 (driven by a formula: `bindings[].live` says where it is)"},
            {"knobs[].formula", "string", "what drives the knob itself; empty = nothing"},
            {"knobs[].port", "string", "the named MIDI port its control is on; empty = any device"},
            {"knobs[].cc", "number", "the controller that turns it; -1 = none"},
            {"knobs[].control", "string", "that control in words: `midi10 · CC 20`"},
            {"knobs[].problem", "string", "what keeps its control from being heard here; empty = nothing"},
            {"knobs[].destinations", "object[]", "every number that reads it"},
            {"knobs[].destinations[].address", "string", ""},
            {"knobs[].destinations[].owner", "string", "the strip, and the device on it"},
            {"knobs[].destinations[].label", "string", ""},
            {"knobs[].destinations[].unit", "string", ""},
            {"knobs[].destinations[].formula", "string", ""},
            {"knobs[].destinations[].curve", "string", "lerp | glide | fade; empty = a formula written by hand (from, to say nothing)"},
            {"knobs[].destinations[].from", "number", "its value with the knob at the bottom"},
            {"knobs[].destinations[].to", "number", "… at the top"},
            {"liveLines", "string[]", "R-LIVE-4: the strips the Live screen shows, in the song's order: instruments, input lines, and any with a pinned number"},
            {"pins", "object[]", "R-LIVE-5: the numbers those lines show, line by line: the pinned ones, or while a line has none, what its macros and knobs move, its devices' first numbers and its volume"},
            {"pins[].id", "string", "pn_1 …; empty = automatic"},
            {"pins[].address", "string", ""},
            {"pins[].strip", "string", "the line it is on"},
            {"pins[].label", "string", "an effect's with its name: `Reverb Mix`"},
            {"pins[].unit", "string", ""},
            {"pins[].value", "number", "its own value (driven by a formula: `bindings[].live` says where it is)"},
            {"pins[].min", "number", ""},
            {"pins[].max", "number", ""},
            {"pins[].integer", "bool", ""},
            {"pins[].logScale", "bool", "it moves in ratios"},
            {"pins[].automatic", "bool", "chosen for a line that has none pinned"},
            {"knobLearning", "string", "the macro knob whose control a `knob learn` waits for"},
            {"macroLearning", "string", "the macro whose trigger a `macro learn` waits for"},
            {"macroRecording", "string", "the macro a `macro record` keeps the moves of"},
            {"midiLearning", "string", "the named port a `midi learn` waits for two keys on"},
            {"mapLearning", "string", "R-CTRL-1: the address a `map learn` waits to bind ('' none) — the session's"},
            {"surface", "object", "R-CTRL-2: the control surface as it is now — the session's"},
            {"surface.protocol", "string", "none | mcu | hui"},
            {"surface.connected", "bool", "its port is open, in and out"},
            {"surface.why", "string", "why it is not connected ('' when it is, or none is set)"},
            {"surface.bank", "int", "the first of its eight strips, 0-based, in processing order"},
            {"midiDevices", "object[]", "this machine's MIDI inputs, as `midi devices` last listed them (R-MIDI-2)"},
            {"midiDevices[].id", "string", "what `settings set midiInputs=` names"},
            {"midiDevices[].name", "string", ""},
            {"midiDevices[].listening", "bool", "Solaris is subscribed to it"},
            {"midiMessages", "int", "messages the keyboard sent since start — an activity light", false},
            {"settings.keys", "object[]", "every keyboard action (R-SET-4), in the sheet's order — a pressed combo is looked up here"},
            {"settings.keys[].id", "string", "transport.play … — set with `settings set key.<id>=<combos>`"},
            {"settings.keys[].area", "string", "Transport | Song | Lanes | Piano roll (the first three are one keyboard)"},
            {"settings.keys[].label", "string", ""},
            {"settings.keys[].keys", "string[]", "its combos on this machine, canonical (Ctrl+Alt+Shift+<key>); empty = no key"},
            {"settings.keys[].defaults", "string[]", "what `default` gives back"},
            {"settings.midiPorts", "object[]", "R-MIDI-4: the named MIDI ports (`midi add|set|remove`)"},
            {"settings.midiPorts[].name", "string", ""},
            {"settings.midiPorts[].from", "string[]", "devices and other named ports"},
            {"settings.midiPorts[].transpose", "number", "semitones"},
            {"settings.midiPorts[].shift", "number", "the live transpose on top (`midi transpose`), the session's"},
            {"settings.midiPorts[].low", "number", "the lowest key that passes, as it arrives"},
            {"settings.midiPorts[].high", "number", "the highest"},
            {"settings.midiPorts[].channel", "number", "1 … 16; 0 any"},
            {"settings.midiPorts[].on", "bool", "off: nothing passes"},
            {"settings.midiPorts[].held", "number[]", "the keys held now, as they arrive at it (before its own range and transpose)", false},
            {"settings.midiPorts[].messages", "number", "R-LIVE-6: what it got since the app started", false},
            {"settings.midiPorts[].connected", "bool", "a device that feeds it is listened to now"},
            {"settings.mappings", "object[]", "R-CTRL-1: the MIDI controls and what they move (`map add|remove|learn`)"},
            {"settings.mappings[].cc", "string", "`<n>` (any channel) or `<ch>/<n>`"},
            {"settings.mappings[].address", "string", "the number it moves"},
            {"settings.mappings[].inert", "bool", "the open song has no such address"},
            {"settings.surface", "string", "R-CTRL-2: none | mcu (Mackie Control) | hui — `settings set surface=…`"},
            {"settings.surfacePort", "string", "… the MIDI port it is on, in and out (the keyboard never listens there)"},
            {"settings.threads", "string", "R-PERF-2: auto (cpuPercent of the cores, never all of them, at most 16) | 1 … 16 — the engine's threads, live and in a render"},
            {"settings.cpuPercent", "number", "R-PERF-4: the share of the machine's cores `auto` threads may take, 1 … 100 (the sheet offers 25 / 50 / 75 / 100)"},
            {"settings.engineThreads", "number", "R-PERF-4: the threads the engine will use, as the two settings resolve on this machine"},
            {"devices", "object[]", "from the last `devices list`"},
            {"devices[].id", "string", "what `settings set output=` takes"},
            {"devices[].name", "string", ""},
            {"devices[].dir", "string", "out | in"},
            {"devices[].channels", "int", ""},
            {"devices[].rate", "int", ""},
            {"transport", "object", "play, position, loop (R-TIME-4)"},
            {"transport.playing", "bool", ""},
            {"transport.position", "number", "beats — what is heard", false},
            {"transport.tempo", "number", "R-TEMPO-1: the tempo where the time bar is (bpm)", false},
            {"transport.tempoId", "string", "R-TEMPO-1: the change in effect there — tp_n, or '' before the first (the song's bpm)", false},
            {"transport.loopFrom", "number", "beats"},
            {"transport.loopTo", "number", "beats; equal to loopFrom = no loop"},
            {"transport.punchFrom", "number", "R-REC-1: beats — a recording keeps only from here … (the session's)"},
            {"transport.punchTo", "number", "… to here; equal to punchFrom = all of it"},
            {"transport.cue", "number", "beats: where the time bar was last put (a seek, or a play's --from / --clip; never a plain play) — `transport stop --return` goes back there (R-TIME-7)"},
            {"transport.loopClip", "string", "the clip the loop follows (`transport play --clip <ac> --loop`); '' = the song's own loop"},
            {"transport.playClip", "string", "the clip the play began at (`transport play --clip`, the piano roll's play — looped or not); '' = the song's play"},
            {"transport.latencyMs", "number", "the clock device's", false},
            {"transport.device", "string", "the clock device ('' = the system default)"},
            {"transport.monitoring", "bool", "R-LIVE-6: the song is stopped and its live lines sound: the levels, cpu, xruns and latencyMs are theirs", false},
            {"transport.masterPeak", "number[]", "L/R peaks of the last played block", false},
            {"transport.masterRms", "number[]", "the master's RMS over 300 ms, L/R (R-METER-2)", false},
            {"transport.masterHold", "number[]", "the master's held peak, L/R", false},
            {"transport.masterClip", "bool", "the master reached full scale since `meters clear`", false},
            {"transport.driver", "string", "what the clock device plays through now: pulse | pipewire | alsa | web ('' stopped) — R-DEV-9, R-SVC-7", false},
            {"transport.recording", "bool", "`transport record` is keeping the armed strip's keyboard (R-MIDI-2)"},
            {"transport.countingIn", "bool", "… and its count-in still clicks", false},
            {"transport.recorded", "int", "notes struck that will land (a count-in's are not)", false},
            {"transport.silent", "string", "the output that takes no sound now, while something plays into it; empty = it plays — R-DEV-12"},
            {"transport.xruns", "int", "underruns since play (−1: this driver cannot count them) — R-DEV-5", false},
            {"transport.cpu", "number", "R-PERF-1: the audio thread's load — a block's work over its duration, smoothed (0 stopped)", false},
            {"transport.mono", "bool", "R-MIX-20: the mono check — what the speakers get folded to mono (`transport mono on|off`); never a render"},
            {"transport.swaps", "number", "engines built and swapped in since play — an edit the live path could not carry (a fader, a mute, a device value move with none)", false},
            {"transport.cpuPeak", "number", "… its worst single block in the last second, unsmoothed (over 1: a block that missed its deadline)", false},
            {"transport.devices", "object[]", "R-DEV-5: while playing, every device the song plays through — the clock first, then each FOLLOWER (a device a port is mapped to, held to the clock, R-DEV-1/2), and an armed input on another device; none stopped", false},
            {"transport.devices[].id", "string", "the device as the settings name it ('' = the system default)", false},
            {"transport.devices[].role", "string", "clock | follower | input (an input on another device, held to the clock — R-DEV-1/2)", false},
            {"transport.devices[].latencyMs", "number", "from a frame rendered to its being heard — the same on every device that plays (R-DEV-4)", false},
            {"transport.devices[].driftPpm", "number", "a follower's or an input's crystal against the clock's, ppm: + it runs fast (0 the clock)", false},
            {"transport.devices[].xruns", "int", "its underruns (−1: the driver cannot count them)", false},
            {"transport.devices[].starved", "int", "a follower's blocks with too little to play (the clock stalled; it primes again)", false},
            {"transport.devices[].dropped", "int", "the clock's blocks a follower had no room for (its own device stalled)", false},
            {"transport.devices[].problem", "string", "why it is silent ('' it plays) — a follower that would not open", false},
            {"loudness", "object", "the master as measured while playing, kept after a stop (R-METER-1, ITU-R BS.1770-4)", false},
            {"loudness.momentary", "number", "LUFS over the last 400 ms; −144 = nothing measured", false},
            {"loudness.shortTerm", "number", "LUFS over the last 3 s", false},
            {"loudness.integrated", "number", "LUFS, gated (−70 absolute, −10 LU relative), since play or `meters clear`", false},
            {"loudness.truePeak", "number", "dBTP (4× oversampled), the most since play or `meters clear`", false},
            {"loudness.correlation", "number", "stereo correlation over 300 ms, −1 … +1 (0: nothing to compare)", false},
            {"loudness.live", "number", "R-LIVE-6: LUFS over 3 s of the live lines while the song is stopped; −144 = nothing", false},
            {"loudness.spectrum", "number[]", "61 bands of 1/6 octave, dB re a full-scale sine: band b's centre is 1000·2^((b−34)/6) Hz", false},
            {"audition", "object", "a sample heard from the browser, outside the song (R-EDM-9)"},
            {"audition.file", "string", "the file previewed ('' = none)"},
            {"audition.playing", "bool", ""},
            {"audition.progress", "number", "0 … 1 of the file handed to the device", false},
            {"deviceTypes", "object[]", "the DSP registry: every instrument and effect a strip can host (R-BROWSE-1)"},
            {"deviceTypes[].name", "string", "the registry type, what `device add --type` and `--instrument` take"},
            {"deviceTypes[].label", "string", ""},
            {"deviceTypes[].kind", "string", "instrument | effect"},
            {"deviceTypes[].noteNames", "object[]", "a kit's keys, named (REQ-device-6)"},
            {"deviceTypes[].takesSample", "bool", "it plays a recorded sound: give it one with --sample / <dv>.sample (R-EDM-8)"},
            {"deviceTypes[].takesDefinition", "bool", "R-INST-9: … an .sfz naming its sounds, given the same way"},
            {"deviceTypes[].noteNames[].note", "int", ""},
            {"deviceTypes[].noteNames[].name", "string", ""},
            {"chords", "object[]", "R-ROLL-11: the qualities `note add --chord <root><name>` takes"},
            {"chords[].name", "string", "\"\" (major), m, 7, maj7, m7 …"},
            {"chords[].label", "string", ""},
            {"scales", "object[]", "R-ROLL-11: the scales `pattern scale <pt> <key> <name>` takes"},
            {"scales[].name", "string", ""},
            {"scales[].label", "string", ""},
            {"grooves", "object[]", "R-ROLL-11: the templates `pattern quantize --groove <name>` takes"},
            {"grooves[].name", "string", ""},
            {"grooves[].label", "string", ""},
            {"browser", "object", "the folder last browsed"},
            {"browser.path", "string", ""},
            {"browser.entries", "object[]", "folders first, then by name"},
            {"browser.entries[].name", "string", ""},
            {"browser.entries[].path", "string", ""},
            {"browser.entries[].kind", "string", "dir | audio | song | other"},
            {"browser.search", "string", "R-PRESET-3: what the entries were searched for ('' a folder listed; `favourites`)"},
            {"library", "object[]", "R-PRESET-3: every tagged sound in the machine's library, by path"},
            {"library[].path", "string", "absolute"},
            {"library[].tags", "string[]", "lower case, sorted — `favourite` not among them"},
            {"library[].favourite", "bool", ""},
            {"plugins", "object[]", "R-VST-6: the VST3 plugins the last scan found (the machine's)"},
            {"plugins[].id", "string", "the class's UID, 32 hex digits — what `device add --plugin` takes"},
            {"plugins[].name", "string", ""},
            {"plugins[].vendor", "string", ""},
            {"plugins[].kind", "string", "instrument | effect"},
            {"plugins[].path", "string", "its bundle"},
            {"pluginProblems", "string[]", "R-VST-12: each bundle the last scan in this session could not read, and why"},
            {"revision", "int", "bumps on every change", false},
        };
        return f;
    }

    namespace
    {
        Json strings(const std::vector<std::string> &v)
        {
            Json a = Json::array();
            for (const auto &s : v) a.push(Json::string(s));
            return a;
        }
        Json groupsOf(const std::vector<ParamGroupModel> &gs)
        {
            Json a = Json::array();
            for (const auto &g : gs) a.push(Json::object().set("prefix", g.prefix).set("label", g.label).set("page", g.page));
            return a;
        }
        Json devices(const std::vector<DeviceModel> &ds, bool stable)
        {
            Json a = Json::array();
            for (const auto &d : ds)
            {
                Json params = Json::array();
                for (const auto &p : d.params)
                    params.push(Json::object()
                                    .set("name", p.name).set("label", p.label).set("unit", p.unit).set("text", p.text)
                                    .set("value", p.value).set("min", p.min).set("max", p.max).set("def", p.def)
                                    .set("choices", strings(p.choices)).set("logScale", p.logScale).set("integer", p.integer)
                                    .set("formula", p.formula));
                Json dj = Json::object().set("id", d.id).set("type", d.type).set("label", d.label)
                              .set("instrument", d.instrument).set("bypass", d.bypass).set("known", d.known).set("lastChanged", d.lastChanged)
                              .set("takesSample", d.takesSample).set("takesDefinition", d.takesDefinition).set("sample", d.sample)
                              .set("plugin", d.plugin).set("offline", d.offline).set("why", d.why).set("editor", d.editor)
                              .set("groups", groupsOf(d.groups))
                              .set("params", params);
                if (!d.labels.empty()) // R-INST-19
                {
                    Json ls = Json::array();
                    for (const auto &kv : d.labels) ls.push(Json::object().set("param", kv.first).set("name", kv.second));
                    dj.set("labels", ls);
                }
                if (!d.tables.empty()) // R-INST-18
                {
                    Json ts = Json::array();
                    for (const auto &tb : d.tables)
                    {
                        Json mesh = Json::array();
                        if (tb.mesh)
                            for (float v : *tb.mesh) mesh.push(Json::number((double)(long)((double)v * 1000.0 + (v < 0 ? -0.5 : 0.5)) / 1000.0));
                        ts.push(Json::object().set("name", tb.name).set("label", tb.label).set("hz", tb.hz).set("frames", tb.frames)
                                    .set("meshFrames", tb.meshFrames).set("meshPoints", tb.meshPoints).set("mesh", mesh));
                    }
                    dj.set("tables", ts);
                }
                if (!d.readings.empty()) // R-FX-17: what it measures — the value a measurement, not the song's state
                {
                    Json rs = Json::array();
                    for (const auto &rd : d.readings)
                    {
                        Json o = Json::object().set("name", rd.name).set("label", rd.label).set("unit", rd.unit);
                        if (!stable) o.set("value", rd.value);
                        rs.push(o);
                    }
                    dj.set("readings", rs);
                }
                a.push(dj);
            }
            return a;
        }
    }

    namespace
    {
        // R-SVC-8: `state print --json --compact` — the SONG for an agent's context: no registry, no machine, no
        // recents or browser; a device's non-default parameters as pasteable `name=value`; notes in the notation
        Json compactDevices(const std::vector<DeviceModel> &ds)
        {
            Json a = Json::array();
            for (const auto &d : ds)
            {
                Json params = Json::array();
                for (const auto &p : d.params)
                    if (!p.formula.empty()) params.push(Json::string(p.name + "=" + p.formula));
                    else if (!d.known || p.value != p.def) params.push(Json::string(p.name + "=" + p.text));
                Json j = Json::object();
                j.set("id", d.id).set("type", d.type);
                if (d.bypass) j.set("bypass", true);
                if (!d.sample.empty()) j.set("sample", d.sample);
                if (!d.plugin.empty()) j.set("plugin", d.plugin).set("label", d.label); // R-VST-6
                if (d.offline) j.set("offline", d.why);
                a.push(j.set("params", params));
            }
            return a;
        }
        std::string beatText(double b)
        {
            std::string s = canonicalBeats(b);
            if (s.size() > 2 && s.compare(s.size() - 2, 2, ".0") == 0) s.resize(s.size() - 2);
            return s;
        }
        Json compactJson(const AppModel &m)
        {
            Json j = Json::object();
            j.set("projectPath", m.projectPath).set("projectName", m.projectName).set("dirty", m.dirty).set("bpm", m.bpm)
                .set("sig", m.sig).set("sampleRate", m.sampleRate).set("lengthBeats", m.lengthBeats);
            if (m.masterGain != 0) j.set("masterGain", m.masterGain);
            if (!m.masterGainFormula.empty()) j.set("masterGainFormula", m.masterGainFormula);
            j.set("masterOut", strings(m.masterOut));
            Json mixers = Json::array();
            for (const auto &x : m.mixers) mixers.push(Json::object().set("id", x.id).set("name", x.name).set("strips", strings(x.strips)));
            j.set("mixers", mixers);
            Json strips = Json::array();
            for (const auto &s : m.strips)
            {
                Json st = Json::object();
                st.set("id", s.id).set("name", s.name).set("kind", s.kind).set("out", s.out);
                if (s.gain != 0) st.set("gain", s.gain);
                if (s.pan != 0) st.set("pan", s.pan);
                if (!s.gainFormula.empty()) st.set("gainFormula", s.gainFormula);
                if (!s.panFormula.empty()) st.set("panFormula", s.panFormula);
                if (s.mute) st.set("mute", true);
                if (s.solo) st.set("solo", true);
                if (!s.sends.empty())
                {
                    Json sends = Json::array();
                    for (const auto &sd : s.sends)
                    {
                        Json x = Json::object();
                        x.set("id", sd.id).set("to", sd.to).set("gain", sd.gain);
                        if (sd.pre) x.set("pre", true);
                        if (sd.sidechain) x.set("sidechain", true);
                        if (!sd.gainFormula.empty()) x.set("gainFormula", sd.gainFormula);
                        sends.push(x);
                    }
                    st.set("sends", sends);
                }
                if (!s.devices.empty()) st.set("devices", compactDevices(s.devices));
                strips.push(st);
            }
            j.set("strips", strips);
            if (!m.masterDevices.empty()) j.set("masterDevices", compactDevices(m.masterDevices));
            Json lanes = Json::array();
            for (const auto &l : m.lanes)
            {
                Json x = Json::object().set("id", l.id).set("name", l.name);
                if (!l.strip.empty()) x.set("track", l.strip);
                if (!l.group.empty()) x.set("group", l.group); // R-ARR-3
                if (!l.automation.empty()) x.set("automation", l.automation); // R-AUTO-14
                lanes.push(x);
            }
            j.set("lanes", lanes);
            if (!m.groups.empty())
            {
                Json gs = Json::array(); // R-ARR-3: "<id> <name>[ folded]"
                for (const auto &g : m.groups) gs.push(Json::string(g.id + " " + g.name + (g.folded ? " folded" : "")));
                j.set("groups", gs);
            }
            if (!m.versions.empty()) // R-VER: the song an agent reads is the open version's — say which, and what else there is
            {
                Json vs = Json::array();
                for (const auto &v : m.versions) vs.push(Json::string(v.id + " " + v.name + " on " + v.base + (v.frozen ? " frozen" : "")));
                j.set("versions", vs);
                j.set("version", m.version);
            }
            if (!m.video.id.empty()) j.set("video", Json::string(m.video.id + " " + m.video.src + " @" + canonicalNumber(m.video.offset) + "s")); // R-VIDEO-1
            if (!m.slots.empty()) // R-LAUNCH-1: the grid, scene by scene
            {
                Json sl = Json::array();
                for (const auto &x : m.slots) sl.push(Json::string(x.id + " " + x.scene + "/" + x.strip + " " + (x.pattern.empty() ? x.src : x.pattern)));
                j.set("slots", sl);
            }
            if (!m.missing.empty()) // R-COLLECT-1: what the song cannot find
            {
                Json ms = Json::array();
                for (const auto &x : m.missing) ms.push(Json::string(x.path));
                j.set("missing", ms);
            }
            Json clips = Json::array();
            for (const auto &c : m.clips)
            {
                Json x = Json::object();
                x.set("id", c.id).set("track", c.track).set("lane", c.lane).set("at", c.at).set("length", c.length);
                if (c.kind == "audio") x.set("src", c.src);
                else if (c.kind == "automation") x.set("automation", c.automation); // R-AUTO-14
                else x.set("pattern", c.pattern);
                if (c.gain != 0) x.set("gain", c.gain);
                if (c.fadeIn != 0) x.set("fadeIn", c.fadeIn);
                if (c.fadeOut != 0) x.set("fadeOut", c.fadeOut);
                if (c.offline) x.set("offline", true);
                clips.push(x);
            }
            j.set("clips", clips);
            Json patterns = Json::array();
            for (const auto &p : m.patterns)
            {
                Json notes = Json::array();
                for (const auto &n : p.notes)
                    notes.push(Json::string(pitchName(n.pitch) + "@" + beatText(n.at) + ":" + beatText(n.length) + ":" + std::to_string(n.vel) +
                                            (n.chance < 1 ? ":" + canonicalNumber(n.chance) : std::string()))); // R-ROLL-11
                Json pj = Json::object().set("id", p.id).set("name", p.name).set("length", p.length).set("clips", p.clips).set("notes", notes);
                if (!p.scale.empty()) pj.set("scale", p.scale);
                if (!p.expr.empty())
                {
                    Json ex = Json::array(); // R-MIDI-3: "<lane>@<beat>=<value>"
                    for (const auto &x : p.expr) ex.push(Json::string(x.lane + "@" + beatText(x.at) + "=" + canonicalNumber(x.value)));
                    pj.set("expr", ex);
                }
                patterns.push(pj);
            }
            j.set("patterns", patterns);
            if (!m.markers.empty())
            {
                Json mk = Json::array(); // R-ARR-1: "<id> <name>@<at>..<end>"
                for (const auto &x : m.markers) mk.push(Json::string(x.id + " " + x.name + "@" + beatText(x.at) + ".." + beatText(x.end)));
                j.set("markers", mk);
            }
            if (!m.songChords.empty())
            {
                Json cd = Json::array(); // R-ASSIST-1: "<id> <name>@<at>+<length>"
                for (const auto &x : m.songChords) cd.push(Json::string(x.id + " " + x.name + "@" + beatText(x.at) + "+" + beatText(x.length)));
                j.set("songChords", cd);
            }
            if (!m.automations.empty())
            {
                Json autos = Json::array();
                for (const auto &a : m.automations)
                {
                    Json pts = Json::array();
                    for (const auto &pt : a.points) pts.push(Json::string(beatText(pt.at) + "=" + canonicalNumber(pt.value) + (pt.shape == "linear" ? "" : " " + pt.shape)));
                    Json ao = Json::object().set("id", a.id).set("name", a.name).set("min", a.min).set("max", a.max).set("points", pts)
                                  .set("usedBy", strings(a.usedBy));
                    ao.set("length", a.length).set("rest", a.rest).set("clips", a.clips); // R-AUTO-14
                    if (!a.of.empty()) ao.set("of", a.of);
                    autos.push(ao);
                }
                j.set("automations", autos);
            }
            if (!m.bindings.empty())
            {
                Json binds = Json::array();
                for (const auto &b : m.bindings)
                {
                    Json x = Json::object();
                    x.set("address", b.address).set("formula", b.formula);
                    if (!b.ok) x.set("problem", b.problem);
                    binds.push(x);
                }
                j.set("bindings", binds);
            }
            if (!m.audit.empty()) j.set("audit", strings(m.audit));
            if (!m.lastError.empty()) j.set("lastError", m.lastError);
            return j;
        }
    }

    Json modelToJson(const AppModel &m, bool stable, bool compact)
    {
        if (compact) return compactJson(m);
        Json j = Json::object();
        j.set("screen", m.screen).set("projectPath", m.projectPath).set("projectName", m.projectName).set("dirty", m.dirty)
            .set("bpm", m.bpm).set("sig", m.sig).set("sampleRate", m.sampleRate).set("masterGain", m.masterGain)
            .set("masterGainFormula", m.masterGainFormula).set("undoLabel", m.undoLabel).set("redoLabel", m.redoLabel)
            .set("undoDepth", m.undoDepth).set("redoDepth", m.redoDepth).set("masterOut", strings(m.masterOut));
        {
            Json h = Json::array();
            for (const auto &n : m.history) h.push(Json::object().set("id", n.id).set("parent", n.parent).set("label", n.label));
            j.set("history", h).set("historyCurrent", m.historyCurrent).set("recovery", m.recovery);
            if (!stable) j.set("recoveryAge", m.recoveryAge);
        }
        Json mixers = Json::array();
        for (const auto &x : m.mixers)
            mixers.push(Json::object().set("id", x.id).set("name", x.name).set("order", x.order).set("strips", strings(x.strips)));
        j.set("mixers", mixers);
        Json strips = Json::array();
        for (const auto &s : m.strips)
        {
            Json sends = Json::array();
            for (const auto &sd : s.sends)
                sends.push(Json::object().set("id", sd.id).set("to", sd.to).set("gain", sd.gain).set("pre", sd.pre).set("gainFormula", sd.gainFormula).set("sidechain", sd.sidechain));
            Json st = Json::object();
            st.set("id", s.id).set("name", s.name).set("kind", s.kind).set("mixer", s.mixer).set("order", s.order)
                            .set("out", s.out).set("gain", s.gain).set("pan", s.pan).set("gainFormula", s.gainFormula)
                            .set("panFormula", s.panFormula).set("mute", s.mute).set("solo", s.solo).set("input", s.input).set("monitor", s.monitor).set("midi", s.midi).set("midiProblem", s.midiProblem)
                            .set("audible", s.audible).set("colour", s.colour).set("sends", sends).set("devices", devices(s.devices, stable));
            if (!stable)
                st.set("peak", Json::array().push(Json::number(s.peak[0])).push(Json::number(s.peak[1])))
                    .set("rms", Json::array().push(Json::number(s.rms[0])).push(Json::number(s.rms[1])))
                    .set("hold", Json::array().push(Json::number(s.hold[0])).push(Json::number(s.hold[1])))
                    .set("clip", s.clip).set("cpu", s.cpu);
            st.set("clipCount", s.clipCount).set("fromLanes", strings(s.fromLanes)).set("fromStrips", strings(s.fromStrips))
                .set("targets", strings(s.targets)).set("keyTargets", strings(s.keyTargets)).set("frozen", s.frozen)
                    .set("vca", s.vca).set("vcaGain", s.vcaGain).set("members", strings(s.members))
                    .set("phase", s.phase).set("width", s.width).set("soloSafe", s.soloSafe);
            strips.push(st);
        }
        j.set("strips", strips);
        j.set("masterDevices", devices(m.masterDevices, stable));
        Json lanes = Json::array();
        for (const auto &l : m.lanes)
            lanes.push(Json::object().set("id", l.id).set("name", l.name).set("order", l.order).set("colour", l.colour).set("strip", l.strip).set("ownName", l.ownName)
                           .set("group", l.group).set("automation", l.automation));
        j.set("lanes", lanes);
        Json groups = Json::array(); // R-ARR-3
        for (const auto &g : m.groups) groups.push(Json::object().set("id", g.id).set("name", g.name).set("folded", g.folded).set("lanes", strings(g.lanes)));
        j.set("groups", groups);
        Json versions = Json::array(); // R-VER
        for (const auto &v : m.versions)
            versions.push(Json::object().set("id", v.id).set("name", v.name).set("base", v.base).set("frozen", v.frozen)
                              .set("changes", (long long)v.changes).set("own", (long long)v.own).set("dangling", (long long)v.dangling)
                              .set("problem", v.problem));
        j.set("versions", versions);
        j.set("version", m.version);
        Json missing = Json::array(); // R-COLLECT-1
        for (const auto &x : m.missing) missing.push(Json::object().set("path", x.path).set("users", strings(x.users)));
        j.set("missing", missing);
        Json scenes = Json::array(), slots = Json::array(); // R-LAUNCH-1
        for (const auto &x : m.scenes) scenes.push(Json::object().set("id", x.id).set("name", x.name).set("order", (long long)x.order));
        for (const auto &x : m.slots)
            slots.push(Json::object().set("id", x.id).set("name", x.name).set("scene", x.scene).set("strip", x.strip).set("pattern", x.pattern)
                           .set("src", x.src).set("length", x.length).set("gain", x.gain));
        j.set("scenes", scenes).set("slots", slots).set("launchQuantize", m.launchQuantize);
        Json conflicts = Json::array(); // R-COLLAB-1
        for (const auto &k : m.sync.conflicts)
            conflicts.push(Json::object().set("node", k.node).set("what", k.what).set("how", k.how).set("mine", k.mine).set("theirs", k.theirs));
        j.set("sync", Json::object().set("count", (long long)m.sync.count).set("said", m.sync.said).set("conflicts", conflicts)
                          .set("waiting", m.sync.waiting).set("unreadable", m.sync.unreadable));
        Json thumbs = Json::array();
        for (const auto &th : m.video.thumbs) thumbs.push(Json::object().set("beat", th.beat).set("time", th.time));
        j.set("video", Json::object().set("id", m.video.id).set("src", m.video.src).set("offset", m.video.offset).set("duration", m.video.duration)
                           .set("width", (long long)m.video.width).set("height", (long long)m.video.height).set("fps", m.video.fps)
                           .set("offline", m.video.offline).set("time", m.video.time)
                           .set("path", m.video.path).set("at", m.video.at).set("end", m.video.end).set("thumbs", thumbs)); // R-VIDEO-1
        Json clips = Json::array();
        for (const auto &c : m.clips)
        {
            Json comp = Json::array(); // R-REC-2
            for (const auto &x : c.comp) comp.push(Json::object().set("take", x.take).set("from", x.from).set("to", x.to));
            Json plays = Json::array();
            for (const auto &x : c.plays) plays.push(Json::object().set("take", x.take).set("from", x.from).set("to", x.to));
            clips.push(Json::object()
                           .set("id", c.id).set("name", c.name).set("track", c.track).set("lane", c.lane).set("kind", c.kind)
                           .set("src", c.src).set("pattern", c.pattern).set("at", c.at).set("length", c.length).set("offset", c.offset).set("in", c.in)
                           .set("out", c.out).set("gain", c.gain).set("fadeIn", c.fadeIn).set("fadeOut", c.fadeOut)
                           .set("loop", c.loop).set("offline", c.offline).set("linked", c.linked).set("takes", strings(c.takes)).set("comp", comp)
                           .set("plays", plays).set("reverse", c.reverse).set("fadeInHeard", c.fadeInHeard).set("fadeOutHeard", c.fadeOutHeard)
                           .set("warp", c.warp).set("bpm", c.bpm).set("pitch", c.pitch).set("automation", c.automation));
        }
        j.set("clips", clips);
        Json patterns = Json::array();
        for (const auto &p : m.patterns)
        {
            Json notes = Json::array();
            for (const auto &n : p.notes)
                notes.push(Json::object().set("pitch", n.pitch).set("at", n.at).set("length", n.length).set("vel", n.vel).set("chance", n.chance));
            Json ex = Json::array();
            for (const auto &x : p.expr) ex.push(Json::object().set("lane", x.lane).set("at", x.at).set("value", x.value));
            patterns.push(Json::object().set("id", p.id).set("name", p.name).set("length", p.length).set("clips", p.clips).set("notes", notes)
                              .set("expr", ex).set("strip", p.strip).set("instrument", p.instrument).set("strips", strings(p.strips)).set("lastStrip", p.lastStrip)
                              .set("scale", p.scale).set("scaleMask", p.scaleMask));
        }
        j.set("patterns", patterns);
        Json markers = Json::array(); // R-ARR-1
        for (const auto &x : m.markers)
            markers.push(Json::object().set("id", x.id).set("name", x.name).set("note", x.note).set("at", x.at).set("length", x.length).set("end", x.end)
                             .set("seconds", x.seconds).set("endSeconds", x.endSeconds));
        j.set("markers", markers);
        Json songChords = Json::array(); // R-ASSIST-1
        for (const auto &x : m.songChords) songChords.push(Json::object().set("id", x.id).set("name", x.name).set("at", x.at).set("length", x.length));
        j.set("songChords", songChords);
        Json tempos = Json::array(); // R-TEMPO-1
        for (const auto &x : m.tempos) tempos.push(Json::object().set("id", x.id).set("at", x.at).set("bpm", x.bpm).set("ramp", x.ramp).set("seconds", x.seconds));
        j.set("tempos", tempos);
        Json presets = Json::array(); // R-PRESET-1
        for (const auto &x : m.presets) presets.push(Json::object().set("type", x.type).set("name", x.name).set("factory", x.factory).set("category", x.category));
        j.set("presets", presets);
        Json templates = Json::array(); // R-PRESET-2
        for (const auto &x : m.templates) templates.push(Json::object().set("name", x.name).set("factory", x.factory));
        j.set("templates", templates);
        Json autos = Json::array();
        for (const auto &a : m.automations)
        {
            Json pts = Json::array();
            for (const auto &pt : a.points)
                pts.push(Json::object().set("at", pt.at).set("value", pt.value).set("shape", pt.shape).set("speedIn", pt.speedIn)
                             .set("inflIn", pt.inflIn).set("speedOut", pt.speedOut).set("inflOut", pt.inflOut));
            Json ao = Json::object().set("id", a.id).set("name", a.name).set("unit", a.unit).set("from", a.from).set("min", a.min)
                          .set("max", a.max).set("loop", a.loop).set("at", a.at).set("length", a.length).set("points", pts)
                          .set("usedBy", strings(a.usedBy)).set("rest", a.rest).set("of", a.of).set("clips", a.clips);
            if (!stable) ao.set("now", a.now);
            autos.push(ao);
        }
        j.set("automations", autos);
        Json binds = Json::array();
        for (const auto &b : m.bindings)
        {
            Json bj = Json::object();
            bj.set("address", b.address).set("formula", b.formula).set("reads", strings(b.reads)).set("ok", b.ok).set("problem", b.problem);
            if (!stable) bj.set("live", b.live); // it moves with the transport
            binds.push(bj);
        }
        j.set("bindings", binds);
        Json ports = Json::array();
        for (const auto &p : m.ports) ports.push(Json::object().set("id", p.id).set("name", p.name).set("dir", p.dir).set("channels", p.channels).set("device", p.device).set("deviceLabel", p.deviceLabel));
        j.set("ports", ports);
        j.set("matrix", Json::object().set("columns", strings(m.matrix.columns)));
        j.set("lengthBeats", m.lengthBeats).set("lengthSeconds", m.lengthSeconds).set("audit", strings(m.audit)).set("lastError", m.lastError);
        Json recents = Json::array();
        for (const auto &r : m.recents)
            recents.push(Json::object().set("path", r.path).set("name", r.name).set("bpm", r.bpm).set("lengthBeats", r.lengthBeats)
                             .set("strips", r.strips).set("missing", r.missing).set("recovery", r.recovery));
        j.set("recents", recents);
        Json keys = Json::array();
        for (const auto &k : m.settings.keys)
            keys.push(Json::object().set("id", k.id).set("area", k.area).set("label", k.label).set("keys", strings(k.keys)).set("defaults", strings(k.defaults)));
        Json midiPorts = Json::array(); // R-MIDI-4
        for (const auto &x : m.settings.midiPorts)
        {
            Json from = Json::array();
            for (const auto &f : x.from) from.push(Json::string(f));
            Json held = Json::array();
            for (int k : x.held) held.push(Json::number(k));
            Json port = Json::object();
            port.set("name", x.name).set("from", from).set("transpose", x.transpose).set("shift", x.shift).set("low", x.low)
                               .set("high", x.high).set("channel", x.channel).set("on", x.on).set("connected", x.connected);
            if (!stable) port.set("held", held).set("messages", (double)x.messages); // where the hands are now, not what the song is
            midiPorts.push(port);
        }
        Json mappings = Json::array();
        for (const auto &x : m.settings.mappings) mappings.push(Json::object().set("cc", x.cc).set("address", x.address).set("inert", x.inert));
        j.set("settings", Json::object().set("sampleRate", m.settings.sampleRate).set("bufferSize", m.settings.bufferSize)
                              .set("latencyMs", m.settings.latencyMs).set("output", m.settings.output).set("input", m.settings.input)
                              .set("folders", strings(m.settings.folders)).set("ports", strings(m.settings.ports))
                              .set("pluginFolders", strings(m.settings.pluginFolders)).set("pluginFoldersDefault", m.settings.pluginFoldersDefault)
                              .set("metronome", m.settings.metronome).set("metronomeLevel", m.settings.metronomeLevel).set("auditionLevel", m.settings.auditionLevel)
                              .set("newBpm", m.settings.newBpm).set("newSig", m.settings.newSig).set("reducedMotion", m.settings.reducedMotion)
                              .set("uiScale", (long long)m.settings.uiScale).set("highContrast", m.settings.highContrast)
                              .set("language", m.settings.language).set("languages", [&] {
                                  Json ls = Json::array();
                                  for (const auto &l : m.settings.languages) ls.push(Json::object().set("code", l.code).set("name", l.name));
                                  return ls;
                              }())
                              .set("showIds", m.settings.showIds).set("agent", m.settings.agent).set("autosave", m.settings.autosave).set("driver", m.settings.driver).set("midiInputs", m.settings.midiInputs).set("recordQuantize", m.settings.recordQuantize)
                              .set("countIn", m.settings.countIn).set("keys", keys).set("mappings", mappings).set("midiPorts", midiPorts)
                              .set("surface", m.settings.surface).set("surfacePort", m.settings.surfacePort).set("threads", m.settings.threads).set("cpuPercent", m.settings.cpuPercent).set("engineThreads", m.settings.engineThreads));
        if (!stable) // R-AGENT-1: a conversation with a process is not a property of the song
        {
            Json msgs = Json::array(), choices = Json::array();
            for (const auto &x : m.assist.messages) msgs.push(Json::object().set("role", x.role).set("text", x.text));
            for (const auto &c : m.assist.choices) choices.push(Json::object().set("id", c.id).set("name", c.name).set("agent", c.agent).set("installed", c.installed).set("note", c.note));
            j.set("assist", Json::object().set("state", m.assist.state).set("agent", m.assist.agent).set("messages", msgs).set("choices", choices));
        }
        Json midi = Json::array();
        for (const auto &d : m.midiDevices) midi.push(Json::object().set("id", d.id).set("name", d.name).set("listening", d.listening));
        j.set("armed", m.armed).set("midiDevices", midi).set("mapLearning", m.mapLearning);
        Json macros = Json::array(); // R-CTRL-3
        for (const auto &x : m.macros)
            macros.push(Json::object().set("id", x.id).set("name", x.name).set("port", x.port).set("kind", x.kind).set("number", x.number)
                            .set("trigger", x.trigger).set("script", x.script).set("again", x.again).set("problem", x.problem).set("through", x.through)
                            .set("on", x.on).set("engaged", x.engaged).set("runs", (double)x.runs).set("current", x.current));
        Json knobs = Json::array(); // R-CTRL-4
        for (const auto &x : m.knobs)
        {
            Json to = Json::array();
            for (const auto &d : x.destinations)
                to.push(Json::object().set("address", d.address).set("owner", d.owner).set("label", d.label).set("unit", d.unit).set("formula", d.formula)
                            .set("curve", d.curve).set("from", d.from).set("to", d.to));
            knobs.push(Json::object().set("id", x.id).set("name", x.name).set("value", x.value).set("formula", x.formula).set("port", x.port).set("cc", x.cc)
                           .set("control", x.control).set("problem", x.problem).set("destinations", to));
        }
        Json lines = Json::array(), pins = Json::array(); // R-LIVE-4/5
        for (const auto &x : m.liveLines) lines.push(Json::string(x));
        for (const auto &x : m.pins)
            pins.push(Json::object().set("id", x.id).set("address", x.address).set("strip", x.strip).set("label", x.label).set("unit", x.unit).set("value", x.value)
                          .set("min", x.min).set("max", x.max).set("integer", x.integer).set("logScale", x.logScale).set("automatic", x.automatic));
        j.set("liveLines", lines).set("pins", pins);
        j.set("knobs", knobs).set("knobLearning", m.knobLearning);
        j.set("macros", macros).set("macroLearning", m.macroLearning).set("macroRecording", m.macroRecording).set("midiLearning", m.midiLearning);
        j.set("surface", Json::object().set("protocol", m.surface.protocol).set("connected", m.surface.connected).set("why", m.surface.why).set("bank", (long long)m.surface.bank));
        if (!stable) j.set("midiMessages", (int)m.midiMessages);
        Json devs = Json::array();
        for (const auto &d : m.devices)
            devs.push(Json::object().set("id", d.id).set("name", d.name).set("dir", d.dir).set("channels", d.channels).set("rate", d.rate));
        j.set("devices", devs);
        Json tr = Json::object();
        tr.set("playing", m.transport.playing);
        if (!stable) tr.set("position", m.transport.position).set("tempo", m.transport.tempo).set("tempoId", m.transport.tempoId);
        tr.set("loopFrom", m.transport.loopFrom).set("loopTo", m.transport.loopTo).set("loopClip", m.transport.loopClip).set("playClip", m.transport.playClip).set("cue", m.transport.cue)
            .set("punchFrom", m.transport.punchFrom).set("punchTo", m.transport.punchTo);
        if (!stable) tr.set("latencyMs", m.transport.latencyMs);
        tr.set("device", m.transport.device).set("mono", m.transport.mono);
        Json launched = Json::array(); // R-LAUNCH-1
        for (const auto &x : m.transport.launched)
            launched.push(Json::object().set("strip", x.strip).set("session", x.session).set("slot", x.slot).set("next", x.next).set("at", x.at)
                              .set("progress", x.progress));
        tr.set("launched", launched);
        if (!stable)
            tr.set("masterPeak", Json::array().push(Json::number(m.transport.masterPeak[0])).push(Json::number(m.transport.masterPeak[1])))
                .set("masterRms", Json::array().push(Json::number(m.transport.masterRms[0])).push(Json::number(m.transport.masterRms[1])))
                .set("masterHold", Json::array().push(Json::number(m.transport.masterHold[0])).push(Json::number(m.transport.masterHold[1])))
                .set("masterClip", m.transport.masterClip).set("driver", m.transport.driver).set("silent", m.transport.silent).set("xruns", (int)m.transport.xruns)
                .set("countingIn", m.transport.countingIn).set("recorded", m.transport.recorded)
                .set("monitoring", m.transport.monitoring).set("cpu", m.transport.cpu).set("cpuPeak", m.transport.cpuPeak).set("swaps", m.transport.swaps);
        if (!stable)
        {
            Json devs = Json::array(); // R-DEV-5
            for (const auto &d : m.transport.devices)
                devs.push(Json::object().set("id", d.id).set("role", d.role).set("latencyMs", d.latencyMs).set("driftPpm", d.driftPpm)
                              .set("xruns", (int)d.xruns).set("starved", (int)d.starved).set("dropped", (int)d.dropped).set("problem", d.problem));
            tr.set("devices", devs);
        }
        tr.set("recording", m.transport.recording);
        j.set("transport", tr);
        if (!stable)
        {
            Json bands = Json::array();
            for (double b : m.loudness.spectrum) bands.push(Json::number(b));
            j.set("loudness", Json::object().set("momentary", m.loudness.momentary).set("shortTerm", m.loudness.shortTerm)
                                  .set("integrated", m.loudness.integrated).set("truePeak", m.loudness.truePeak)
                                  .set("correlation", m.loudness.correlation).set("live", m.loudness.live).set("spectrum", bands));
        }
        Json au = Json::object();
        au.set("file", m.audition.file).set("playing", m.audition.playing);
        if (!stable) au.set("progress", m.audition.progress);
        j.set("audition", au);
        Json types = Json::array();
        for (const auto &d : m.deviceTypes)
        {
            Json names = Json::array();
            for (const auto &n : d.noteNames) names.push(Json::object().set("note", n.note).set("name", n.name));
            types.push(Json::object().set("name", d.name).set("label", d.label).set("kind", d.kind).set("noteNames", names).set("takesSample", d.takesSample).set("takesDefinition", d.takesDefinition));
        }
        j.set("deviceTypes", types);
        auto vocab = [](const std::vector<VocabModel> &v) { // R-ROLL-11
            Json a = Json::array();
            for (const auto &x : v) a.push(Json::object().set("name", x.name).set("label", x.label));
            return a;
        };
        j.set("chords", vocab(m.chords)).set("scales", vocab(m.scales)).set("grooves", vocab(m.grooves));
        Json entries = Json::array();
        for (const auto &e : m.browser.entries) entries.push(Json::object().set("name", e.name).set("path", e.path).set("kind", e.kind));
        j.set("browser", Json::object().set("path", m.browser.path).set("entries", entries).set("search", m.browser.search));
        Json library = Json::array(); // R-PRESET-3
        for (const auto &x : m.library) library.push(Json::object().set("path", x.path).set("tags", strings(x.tags)).set("favourite", x.favourite));
        j.set("library", library);
        Json plugins = Json::array(); // R-VST-6
        for (const auto &x : m.plugins)
            plugins.push(Json::object().set("id", x.id).set("name", x.name).set("vendor", x.vendor).set("kind", x.kind).set("path", x.path));
        j.set("plugins", plugins);
        j.set("pluginProblems", strings(m.pluginProblems)); // R-VST-12
        if (!stable) j.set("revision", m.revision);
        return j;
    }
}
}
