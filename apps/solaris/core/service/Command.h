/*
 *  solaris_core — Command: the ONE way anything gets into the service (R-SVC-1, R-SVC-2, R-G-4).
 *
 *  The GUI, `solaris-cc`, a script file and an agent all hand the service the same thing: a TEXT
 *  line in the grammar of `docs/project-format.md` §12, parsed here into a tagged Command. A
 *  drag-and-drop in the UI is one of these lines; there is no other door.
 *
 *  **The grammar is a TABLE, and everything reads it**: `commandSpecs()` is the parser's input, the
 *  formatter's input, and the generated API document's source (R-API-1). A command not in the table
 *  cannot be parsed; a command in it cannot be undocumented.
 *
 *      <verb words…> <positional…> [--flag value | --flag=value | --switch]…
 *      set <address>=<value> …
 *
 *  An unknown verb or flag is REJECTED, naming it and the nearest candidates (R-SVC-3).
 */
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace arstro
{
namespace solaris
{
    struct Command
    {
        enum class Kind
        {
            None,
            ProjectNew, ProjectOpen, ProjectSave, ProjectClose, ProjectRecover, ProjectDiscardRecovery,
            Set, Get,
            MixerAdd, MixerDelete, MixerMove,
            StripAdd, StripDelete, StripDuplicate, StripMove, StripRelink, StripArm, Route,
            StripFreeze, StripUnfreeze, StripBounce,         // R-PERF-3
            SendAdd, SendDelete,
            DeviceAdd, DeviceRemove, DeviceMove,
            LaneAdd, LaneDelete, LaneMove,
            ClipAdd, ClipMove, ClipTrim, ClipDuplicate, ClipUnique, ClipDelete,
            PatternNew, NoteAdd, NoteDelete, NoteMove, PatternQuantize,
            NotesAdd, NotesMove, NotesDelete, PatternSteps, PatternDuplicate, PatternClear, PatternDelete, PatternTranspose, // R-SVC-8
            PatternImport, PatternExport, ProjectExportMidi, // R-MIDI-1
            ExprAdd, ExprDelete, ExprClear,                  // R-MIDI-3
            ExprSet,                                         // R-ROLL-13
            PatternScale, NotesSet, PatternHumanise, PatternLegato, PatternArpeggiate, // R-ROLL-11
            MarkerAdd, MarkerRename, MarkerMove, MarkerDelete, // R-ARR-1
            TimeInsert, TimeDelete,                          // R-ARR-2
            LaneGroup, LaneUngroup, ClipsMove,               // R-ARR-3
            ClipsDuplicate, ClipsDelete,                     // R-CLIP-11
            PortAdd, TransportPunch,                         // R-REC-1
            InputAdd, OutputAdd,                             // R-REC-3, R-DEV-10
            ClipComp,                                        // R-REC-2
            ClipSplit, ClipConsolidate, ClipSlice,           // R-EDIT-1
            ClipSeparate, ClipToMidi, ChordsDetect, ChordsClear, // R-ASSIST-1
            TempoAdd, TempoMove, TempoDelete,                // R-TEMPO-1
            PresetSave, PresetLoad, PresetList, PresetDelete, // R-PRESET-1
            TemplateSave, TemplateList, TemplateDelete,       // R-PRESET-2
            SampleTag, SampleUntag, SampleFavourite,          // R-PRESET-3
            PluginsScan, PluginsList, DeviceReload, DeviceEditor, // R-VST-6
            PluginsFolders, PluginsFolderAdd, PluginsFolderRemove, // R-VST-12
            DeviceDraw, DeviceRecipes, DeviceTable, DeviceLabel,                                           // R-INST-15: a drawn sound kept beside the song
            MapAdd, MapRemove, MapList, MapLearn,            // R-CTRL-1
            VersionNew, VersionList, VersionOpen, VersionDiff, VersionFreeze, VersionThaw, VersionRebase, VersionDelete, Revert, // R-VER
            ProjectFiles, ProjectCollect, ProjectRelink, ClipRelink, // R-COLLECT-1
            ProjectSync, // R-COLLAB-1
            SceneAdd, SceneDelete, SceneMove, SlotAdd, SlotDelete, Launch, LaunchStop, LaunchBack, // R-LAUNCH-1
            VideoSet, VideoRemove, // R-VIDEO-1
            Ls, Show, PatternPrint,                                                                   // R-SVC-8: read back
            Undo, Redo, HistoryPrint, HistoryJump,
            AutoAdd, AutoCreate, AutoDelete, AutoPointAdd, AutoPointMove, AutoPointDelete, AutoPointShape, BindClear, Eval,
            Render,
            MatrixPrint, Audit, StatePrint, Api,
            SettingsSet, SettingsPrint, FolderAdd, FolderRemove, FolderMove, DevicesList, Browse, RecentsRemove,
            TransportPlay, TransportStop, TransportSeek, TransportLoop, TransportRecord, TransportMono, Wait, Audition, NotePreview, NoteRelease,
            MetersClear, // R-METER-2
            MidiDevices, // R-MIDI-2
            MidiAdd, MidiSet, MidiRemove, MidiPorts, MidiLearn, MidiTranspose, MidiPanic, // R-MIDI-4
            MacroAdd, MacroSet, MacroDelete, MacroList, MacroRun, MacroLearn, MacroRecord, // R-CTRL-3
            KnobAdd, KnobSet, KnobDelete, KnobList, KnobLink, KnobUnlink, KnobLearn, // R-CTRL-4
            PinAdd, PinDelete, PinList, // R-LIVE-5
            AssistStart, AssistSend, AssistStop, AssistAgents // R-AGENT-1
        };
        Kind kind = Kind::None;
        std::vector<std::string> args;                           // positionals after the verb
        std::vector<std::pair<std::string, std::string>> flags;  // --name value; a switch = "1"
        std::vector<std::pair<std::string, std::string>> fields; // `set`: address=value pairs

        std::string arg(size_t i, const std::string &fallback = std::string()) const;
        bool has(const std::string &flag) const;
        std::string flag(const std::string &name, const std::string &fallback = std::string()) const;
    };

    struct CommandSpec
    {
        Command::Kind kind;
        std::string verb;               // "clip add"
        std::string args;               // "<ac>" — the positional hint
        int minArgs = 0, maxArgs = 0;   // −1 = unbounded
        std::vector<std::string> flags; // "pre" (a switch) or "to=<target>" (valued)
        std::string summary;
        std::string requirement;        // the R- id that asked for it
        bool fieldArgs = false;         // `set`: positionals are address=value
        std::vector<std::string> required; // flags it cannot run without: the usage shows them unbracketed, a line without one is refused
    };

    const std::vector<CommandSpec> &commandSpecs();
    const CommandSpec *specFor(Command::Kind k);
    std::string usageOf(const CommandSpec &s);
    /** Parse one line. A blank line or a whole-line `#`/`;` comment is Kind::None with no error; a `#`
     *  that starts a word outside quotes ends the line (a trailing comment, R-SVC-8) — `F#3` is a pitch. */
    Command parseCommand(const std::string &line, std::string &err);
    std::string formatCommand(const Command &c);
    /** Up to three candidates from `pool` near `word` (prefix or small edit distance). */
    std::vector<std::string> nearest(const std::string &word, const std::vector<std::string> &pool);
    std::vector<std::string> tokenize(const std::string &line);
    std::string quoteToken(const std::string &s);
}
}
