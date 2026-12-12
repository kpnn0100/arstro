/*
 *  interstellar_core — AppModel: the whole observable state of Interstellar, as plain data.
 *
 *  **This header is a FROZEN CONTRACT between the service and the UI.** The UI is built against it
 *  without linking the service at all: a widget reads `const AppModel &` and reports intent through
 *  a callback; the App turns that intent into a TEXT COMMAND LINE in the same grammar the CLI and an
 *  agent use (`docs/project-format.md` §8) and hands it to a `dispatch` hook. So the GUI cannot do
 *  anything a script cannot — R-G-4 holds by construction rather than by discipline.
 *
 *  Three rules keep it honest:
 *   1. **No pixels.** A frame is referenced by `frameSeq`; the bytes come through a render hook.
 *   2. **No presentation.** Easing, hover, scroll offsets, which tab is open — the view's business.
 *      The model says the playhead is at 4.271 s; the view knows how to travel there.
 *   3. **`revision` rises on every change**, so a view that has drawn revision N can skip work and a
 *      test can assert that a command changed something.
 *
 *  Adding a field is fine. Renaming or removing one is a contract change and needs both sides.
 */
#pragma once
#include "engine/EditParams.h"
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace arstro
{
namespace interstellar
{
    using NodeId = std::string;

    /** Which surface is up. Derived by the service from whether a project is open — a TAB is not
     *  here, because which tab is showing is presentation (rule 2). */
    enum class Screen { Home, Loading, Edit };

    /** One card on Home. A projection of the recents index, so the view never reads a file. */
    struct RecentModel
    {
        std::string name, path;
        std::string coverPath;        // first frame of the project's first source; "" = none
        int sourceCount = 0;
        long long sizeBytes = 0;
        long long lastOpened = 0;     // unix seconds
    };

    /** One node of the rack — the colour authority, hosted Cosmo — flattened in tree order. */
    struct RackNodeModel
    {
        int node = -1;                // the Cosmo node id
        NodeId rackObj;               // the #rackobj id (Interstellar's)
        std::string bindName;         // `gr1`, `s_day01` — what an ADDRESS spells (R-RACK-6)
        std::string cosmoName;        // Cosmo's own name; may contain spaces. For display.
        int parent = -1;              // index into AppModel::rack, -1 at the root
        int depth = 0;
        bool group = false;
        bool bypass = false;
        bool pending = false;         // pixels still decoding
        bool failed = false;          // offline: reads as MISSING, never as a stall (R-RACK-7)
        std::string offlineWhy;       // R-MEDIA-1: why, when it is not just missing ("REDCODE RAW needs the RED R3D SDK…")
        std::string proxy;            // R-MEDIA-2: its proxy file, resolved; "" = none
        NodeId parallelOf;            // R-CLR-3: a parallel node of that source (#rackobj id); "" = not one
        double parallelMix = 1.0;
        double weight = 1.0;          // grade weight, 0..1 — a continuous bypass (R-RACK-4)
        std::string media;            // source file
        double frame = 0.0;           // reference frame a video is graded on, seconds (R-RACK-3)
        bool video = false;
        int usedBy = 0;               // clips referencing it in the CURRENT timeline. 0 is not an error
        bool overridden = false;      // the current timeline has a #tlgrade on this node (R-VER)
        bool selected = false;        // in the selection (Shift = range, Ctrl = toggle — R-RACK-8)
        double mediaDuration = 0;     // seconds of source; 0 = a still, or not yet opened (R-RACK-3)
        double mediaFps = 0;          // the source's own frame rate once opened — a ref-frame step is 1/mediaFps (R-RACK-3)
        int sharesMedia = 0;          // OTHER sources on the same file (a variant and its original, R-RACK-5)
        int mediaBitDepth = 0;        // bits per component the source carries once opened (R-UI-15); 0 = unknown
        std::string input = "rec709"; // what the source IS — its input colour transform (R-COLOR-2)
        std::string lut;              // its input LUT, as written in the project; "" = none (R-COLOR-5)
        std::string timecode;         // R-XCH-5: the file's first frame as source timecode, once opened; "" = none
        std::string reel;             // R-XCH-5: the reel/tape name the file carries, once opened; "" = none
    };

    /** A plugin parameter as the UI draws it: its catalog definition and the value now (R-FX-5). */
    struct EffectParamModel
    {
        std::string key, label, unit;           // unit: "px" (source pixels), "deg", "" (0..1)
        double value = 0, def = 0, min = 0, max = 1;
    };

    /** One plugin in a rack node's stack, after Cosmo (R-FX-5). */
    struct EffectModel
    {
        NodeId id;                    // `ef_<n>` — stable for the effect's life; the address root
        NodeId node;                  // the #rackobj whose stack it is in
        std::string nodeBind;         // that node's bind name
        std::string type, label, family;
        int order = 0;                // 0 = first after Cosmo
        bool enabled = true;
        double mix = 1.0;
        std::vector<EffectParamModel> params;
        std::string file;             // the file a file-taking plugin reads (a LUT's .cube); "" = none chosen
        std::string fileKey;          // the parameter that names it (`path`); "" = the plugin takes no file
    };

    /** One keyframe (R-ANIM-2): a time on its curve's clock, a value, and each side's shape. */
    struct KeyframeModel
    {
        double t = 0, v = 0;
        std::string in = "linear", out = "linear";   // linear | bezier | hold
        double speedIn = 0, speedOut = 0;            // units per second
        double inflIn = 33.333, inflOut = 33.333;    // percent of the segment
        std::string shape;                           // a shape key's value (R-ANIM-6); "" = a number
    };

    /** One animated parameter (R-ANIM-1). The UI evaluates `keys` with model/Anim.h — the same
     *  function the render path runs. */
    struct AnimModel
    {
        NodeId id;                    // `an_<n>`
        NodeId node;                  // the #rackobj, #effect or #clip it animates
        std::string nodeBind;         // that node's name (an effect: its id)
        std::string owner;            // rack | effect | clip
        std::string key;              // "basic.exposure", "radius", "opacity", "geom.x"
        std::string address;          // nodeBind + "." + key
        std::string clock;            // source (the footage's time) | clip (the clip's own footage time)
        std::string mode = "fixed";   // R-ANIM-10: offset (keys added to the base) | fixed (keys are the value)
        double base = 0;              // the parameter's own value — Grade's (an offset's base, a fixed curve's start)
        double now = 0;               // the current time on that clock (Grade's reference frame; the playhead in the clip)
        double value = 0;             // the curve's value now
        double min = 0, max = 0;      // the parameter's range, for the graph's value axis
        bool shape = false;           // a curve, a wheel or a crop: keys carry text, the graph draws a key row (R-ANIM-6)
        std::string shapeNow;         // a shape curve's value now
        std::vector<KeyframeModel> keys;
    };

    /** A plugin the catalog offers ("Add effect"). */
    struct EffectTypeModel
    {
        std::string type, label, family;
    };

    /** A colour space a menu offers (R-COLOR): what to dispatch, and its name for a person. */
    struct ColourChoiceModel
    {
        std::string id, label;
    };

    /** One timeline — a VERSION (R-VER). Ordered so a base precedes everything derived from it. */
    struct TimelineModel
    {
        NodeId id, name;
        NodeId base;                  // "" = a root
        int depth = 0;                // depth in the version tree, for indenting the switcher
        bool colourPinned = false;
        std::string pinCommit;        // when pinned
        bool cutFrozen = false;
        int danglingDeltas = 0;       // deltas whose target the base deleted — `rebase` reports them
        int overrides = 0;            // #tlset + #tlgrade count — "how far this version has diverged"
        bool hasSound = false;        // something on it sounds: a video render will carry the mix (R-AUD-9)
        bool placeable = false;       // R-EDT-4: it can be placed as a clip in the current timeline (no loop)
        int captions = 0;             // R-DLV-1: how many captions it carries (a render can burn, mux or write them)
    };

    /** Where a node in the RESOLVED current timeline came from. Drawn differently, because "this
     *  clip is the base's" and "this clip is mine" ask the editor for different things. */
    enum class Provenance { Local, Inherited, Overridden, Dangling };

    struct TrackModel
    {
        NodeId id, name;
        bool audio = false;
        int order = 0;
        bool mute = false;
        double opacity = 1.0;
        double gain = 0.0;            // dB, audio tracks
        Provenance provenance = Provenance::Local;
    };

    struct ClipModel
    {
        NodeId id, name, track;
        NodeId src;                   // the #rackobj id (video), a #timeline id (nested, R-EDT-4) or a media path (audio)
        std::string srcName;          // the rack node's (or nested timeline's) bind name, for the clip label
        double at = 0, in = 0, out = 0, speed = 1.0;
        double duration = 0;          // timeline seconds — derived, (out-in)/speed
        double opacity = 1.0;
        double gain = 0.0;            // audio clips, dB
        bool audio = false;
        std::string media;            // audio clips: the file, resolved — its waveform's key (R-AUD-7)
        bool offline = false;
        bool nested = false;          // R-EDT-4: it places another timeline (src is that timeline's id)
        int angle = 0;                // R-EDT-5: the placed timeline's video track it shows (0 = all of it)
        // R-SONG: a song clip — its src is a Solaris song; the version and section it plays
        bool song = false;
        std::string version, section; // "" = main / the whole song
        /** R-SONG-8: the song's lanes as the clip shows them — each lane's clips, seconds into the clip's
         *  source (its section's start is 0) and cut to what it plays. */
        struct SongLane
        {
            std::string name;
            int colour = -1;          // Solaris's lane colour index (−1 = its default)
            std::vector<std::pair<double, double>> spans;
        };
        std::vector<SongLane> songLanes;
        std::string songError;        // R-SONG-2: why its version and section cannot be played now ("" none)
        Provenance provenance = Provenance::Local;
    };

    /** R-SONG: a Solaris song hosted by the service — what a front end offers when it places one. */
    struct SongSectionModel
    {
        std::string id, name;         // the marker's
        double from = 0, to = 0;      // seconds, where the section is heard in the song
    };
    struct SongVersionModel
    {
        std::string id, name, base;   // main: id = name = "main", base ""
        bool frozen = false;
        std::string problem;          // why it does not stand as a song ("" when it does)
    };
    struct SongModel
    {
        std::string name;             // the song's name — `song run <name> …`
        std::string path;             // the .slp, absolute
        std::string src;              // as the project's clips name it (relative to the .isp)
        bool dirty = false;           // edited here and not saved to its .slp
        double bpm = 0, seconds = 0;  // seconds: to its last clip's end
        std::string open = "main";    // the version open in the hosted song (what `song run` edits)
        std::vector<SongVersionModel> versions;   // main first
        std::vector<SongSectionModel> sections;   // the open version's, by time
        std::string error;            // why a clip of it cannot be played ("" none)
    };

    /** R-SONG-9/10: the song Cut keeps time with — the followed song clip (`song follow`, else the current
     *  timeline's first song clip) — and its beats, where they fall on the timeline. */
    struct SongGridModel
    {
        std::string clip, song;       // the song clip and its song's name ("" = no song on this timeline)
        int beatsPerBar = 4;          // the song's meter
        int firstBeat = 0;            // the song's beat number of beats[0] (0 = bar 1, beat 1)
        std::vector<double> beats;    // timeline seconds of every whole beat the clip plays, in order
    };

    struct TransitionModel
    {
        NodeId id, clipA, clipB;
        std::string kind;             // dissolve | dip
        double dur = 0.5;
    };

    struct MarkerModel
    {
        NodeId id, name;
        double at = 0;
        std::string note;
    };

    /** R-DLV-1: a caption — words on screen for a span of the current timeline. */
    struct CaptionModel
    {
        NodeId id, name;
        double at = 0, dur = 0;
        std::string text;   // a line break is a new line on screen
    };

    /** R-DLV-3: a render preset — a render's whole spec, by name. */
    struct RenderPresetModel
    {
        std::string name;
        bool builtIn = false;
        std::string flags;            // what `render --preset` lays under the flags given
        std::string spec;             // in words: "H.264 · q18 · slow · fits 1920x1080"
    };

    /** R-CLR-4: a still in the gallery. */
    struct StillModel
    {
        NodeId id, name;
        std::string file;             // its picture, resolved
        std::string from;             // the rack node it was grabbed from (bind name; "" = gone)
        double at = 0;                // its source time
    };

    /** R-CLR-2: a window being tracked. */
    struct TrackJobModel
    {
        NodeId id;                    // t1, t2, …
        NodeId effect;                // the window
        bool backward = false;
        long long done = 0, total = 0;   // frames
        std::string state;            // queued | running | done | failed | cancelled
        std::string error;
    };

    /** R-MEDIA-2: a proxy being made, made or refused. */
    struct ProxyJobModel
    {
        NodeId id;                    // p1, p2, …
        NodeId rackObj;
        std::string bindName;
        std::string codec;            // prores (ProRes Proxy) | h264
        int edge = 0;                 // the long edge asked for
        std::string outPath;
        long long done = 0, total = 0;
        std::string state;            // queued | running | done | failed | cancelled
        std::string error;
    };

    struct RenderJobModel
    {
        NodeId id;
        NodeId timeline;              // ALWAYS named — a render never implies "current" (R-RENDER-1)
        std::string timelineName;
        std::string outPath, format;  // h264 | h265 | prores | dnxhr | png-seq
        int done = 0, total = 0;
        int width = 0, height = 0;    // the output frame (R-RENDER-6)
        double fps = 0;               // the output rate the timeline is sampled at
        std::string spec;             // the whole spec in words: "H.265 10-bit · q18 · medium · 1920×1080 · 25 fps"
        std::string state;            // queued | running | done | failed | cancelled
        std::string error;
    };

    /** Engine settings, as Cosmo's Engine Settings dialog shows them (R-SET). Persisted by the
     *  service in the host's settings file; one CPU budget serves the hosted Cosmo rack and
     *  Interstellar's own render path. */
    struct SettingsModel
    {
        int cpuPercent = 50;          // share of the machine's cores the app may schedule (R-SET-2)
        int threads = 0;              // engine worker threads; 0 = auto (from cpuPercent)
        int previewEdge = 1600;       // monitor/preview render long edge, px; a cap, never an upscale
        bool useGpu = false;
        int uiScale = 100;            // percent of the design size — the host draws through it
        bool hardwareVideo = false;   // R-PLAY-3: H.264/H.265 encode on the GPU's video unit (VA-API) where present
        bool previewCache = true;     // R-PLAY-1: a window builds the graded preview cache when idle
        int keyLaneHeight = 140;      // R-ANIM-8: the Cut key lane's height, px (dragged at its top edge)
        int autosaveSeconds = 60;     // R-DLV-5: unsaved changes written beside the project this often; 0 = off
        // ── measured, read-only ──
        bool gpuAvailable = false;
        bool gpuInUse = false;        // the last frame graded on the UI thread ran on the GPU (R-GPU-1)
        int cores = 0, engineThreads = 0, decodeWorkers = 0;
    };

    /** One preset in the shared library (Cosmo's `.apf`), for the Preset menu. */
    struct PresetModel
    {
        std::string name;             // what `preset apply <name>` spells ("Portrait/Soft")
        std::string folder;
    };

    struct AppModel
    {
        unsigned revision = 0;
        Screen screen = Screen::Home;

        std::vector<RecentModel> recents;

        // ── the open project ──
        std::string projectPath, projectName;
        bool dirty = false;
        bool songsDirty = false;      // R-SONG-5: a hosted song is edited and unsaved — the project is unsaved too
        double fps = 24.0;
        int width = 1920, height = 1080;

        // ── Grade: the rack ──
        std::vector<RackNodeModel> rack;
        int selectedRack = -1;        // index into `rack`, -1 = none
        /** The selected node's params, as Cosmo's panels show them: `gradeParams` is the stacked
         *  reach (effective), `gradeOwnParams` is what an edit changes. Both, because they differ
         *  and a slider needs both — exactly cosmo's own model. */
        EditParams gradeParams;
        EditParams gradeOwnParams;
        bool hasGradeTarget = false;
        int sourceWidth = 0, sourceHeight = 0;

        // ── Cut: versions and the resolved current timeline ──
        std::vector<TimelineModel> timelines;
        NodeId currentTimeline;
        std::vector<TrackModel> tracks;
        std::vector<ClipModel> clips;
        std::vector<SongModel> songs;     // R-SONG: every hosted song, by name
        SongGridModel songGrid;           // R-SONG-9/10: the song Cut keeps time with, and its beats
        std::vector<TransitionModel> transitions;
        std::vector<MarkerModel> markers;
        NodeId selectedClip;
        double duration = 0;

        // ── transport ──
        double playhead = 0;
        long long playheadFrame = 0;
        bool playing = false;

        // ── frame metadata. Never pixels (rule 1). MACHINE-DEPENDENT: excluded from stable dumps. ──
        unsigned frameSeq = 0;
        int frameWidth = 0, frameHeight = 0;

        // ── Deliver ──
        std::vector<RenderJobModel> renders;
        std::vector<RenderPresetModel> renderPresets;   // R-DLV-3: built in, then the saved ones
        // ── proxies (R-MEDIA-2) ──
        bool useProxies = false;                   // the project's switch: the monitor decodes proxies where a source has one
        bool matteView = false;                    // R-CLR-1: Grade's monitor shows the selected source's matte
        // ── safety (R-DLV-5/6) ──
        long long autosavedAt = 0;                 // when this session last autosaved (unix seconds); 0 = not yet
        bool recoveryAvailable = false;            // an autosave newer than the project file waits: `project recover`
        long long recoveryTime = 0;                // when it was written (unix seconds)
        // ── captions (R-DLV-1) ──
        std::vector<CaptionModel> captions;        // the current timeline's, by time
        bool captionsShown = true;                 // the monitor shows the caption under the playhead
        std::vector<TrackJobModel> trackJobs;      // R-CLR-2: this session's window tracks, oldest first
        std::vector<StillModel> stills;            // R-CLR-4: the gallery, oldest first
        NodeId wipeRef;                            // R-CLR-5: the monitor's wipe reference (a still or a timeline id); "" = none
        std::string wipeLabel;                     // its name
        bool wipeVertical = true;                  // left | right; false = top / bottom
        double wipeAt = 0.5;                       // the split, a share of the frame
        std::vector<ProxyJobModel> proxyJobs;      // this session's proxy jobs, oldest first

        // ── Edit: one undo history across the rack and the project (R-EDIT-1) ──
        bool canUndo = false, canRedo = false;
        std::string undoLabel, redoLabel;   // "set a.basic.exposure", "clip move shotA"
        bool hasGradeClipboard = false;     // `grade copy` has something to paste
        std::string gradeClipboardFrom;     // the bind name it was copied from
        // ── playback (R-PLAY-2) ──
        int playbackEdge = 0;                      // the long edge playback grades at now; 0 = not playing (full preview)
        double playbackRate = 0;                   // frames the read-ahead finished per second, last half second
        bool playbackFromCache = false;            // the frame on the monitor came from the preview cache (R-PLAY-1)
        // ── the graded preview cache of the current timeline (R-PLAY-1). MACHINE-DEPENDENT. ──
        int previewCacheFrames = 0, previewCacheTotal = 0;   // frames cached AND current, of the timeline's
        bool previewCacheBuilding = false;
        double previewCacheSegmentSeconds = 1.0;   // what one entry below covers
        std::vector<int> previewCacheSegments;     // per segment: 0 none · 1 cached · 2 stale · 3 building

        // ── the image-processing stacks (R-FX-5) ──
        std::vector<EffectModel> effects;          // every plugin of every node, by node then order
        std::vector<EffectTypeModel> effectTypes;  // what `effect add --type` accepts, in menu order
        // ── editing (R-EDT-1, R-EDT-2) ──
        double shuttle = 0.0;                      // playback rate: 0 paused, ±1, ±2, ±4 (J/K/L)
        double markIn = -1.0, markOut = -1.0;      // the timeline's In/Out, seconds; -1 = unset
        std::string sourceView;                    // the rack source the viewer shows (bind name); "" = the timeline
        double sourceIn = -1.0, sourceOut = -1.0;  // its In/Out, source seconds; -1 = unset
        double sourcePlayhead = 0.0;               // its playhead, source seconds
        double sourceDuration = 0.0;               // its length, seconds (0 = a still or unknown)
        NodeId targetTrack;                        // the video track Insert/Overwrite place on
        // ── multicam (R-EDT-5): the multicam clip under the playhead, what `multicam angle` switches ──
        NodeId multicamClip;                       // "" = none under the playhead
        int multicamAngle = 0;                     // the angle it shows there, 1-based
        std::vector<std::string> multicamAngles;   // its angles' names (the source each angle track shows)
        // ── sound (R-AUD-6..8) ──
        bool soundPlaying = false;                 // the audio clock drives the playhead (a sound output, something to hear)
        double meterPeakL = 0, meterPeakR = 0;     // the master's level the listener hears now, linear (1 = full scale)
        double meterRmsL = 0, meterRmsR = 0;
        bool meterClip = false;                    // the sum passed full scale in the last 3 s of playback
        unsigned peaksEpoch = 0;                   // rises when a waveform envelope lands (`AppHooks::audioPeaks`)
        // ── colour management (R-COLOR) ──
        std::string workingSpace = "rec709";        // the project's: rec709 | acescct
        std::vector<ColourChoiceModel> colourInputs;   // what `set <bind>.input=` accepts, in menu order
        std::vector<ColourChoiceModel> colourOutputs;  // what `render --output` accepts
        // ── keyframes (R-ANIM) ──
        std::vector<AnimModel> anims;              // every curve of the project
        int keyClipboardCount = 0;                 // keyframes `key copy` holds (R-ANIM-7); 0 = none
        int keyClipboardCurves = 0;                // …from how many properties
        bool hasClipClipboard = false;      // `clip copy` has something to paste (R-TL-6)
        std::string clipClipboardFrom;      // the clip it was copied from

        // ── Settings + Preset ──
        SettingsModel settings;
        std::vector<PresetModel> presets;

        // ── failure, inspectable after the fact by a front end that was not listening ──
        std::string lastError;
    };
    /** R-SONG-5: unsaved work anywhere — the project's own, or a song it hosts. The dot, the title's
     *  `*` and the close prompt read this, never `dirty` alone. */
    inline bool unsaved(const AppModel &m) { return m.dirty || m.songsDirty; }
}
}
