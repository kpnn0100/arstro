/*
 *  solaris_engine — MixGraph: what the engine renders, as plain data (R-MIX, R-PLAY-1, R-RENDER-1).
 *
 *  The engine KNOWS NO PROJECT and no file: the core compiles a `.slp` into this — strips in
 *  processing order, each with its devices (DSP registry types + values), its audio regions in
 *  samples (decoded PCM handed in), its note events in samples, its output and its sends as
 *  indices — and the engine renders it. A second front end, a test or a benchmark can build one
 *  by hand.
 *
 *  The one structural promise: **every strip target points FORWARD** (a later strip index, the
 *  master, or a port). The model guarantees it (R-MIX-4); the engine checks it when it is built
 *  and refuses a graph that breaks it, because processing in index order is only correct then.
 */
#pragma once
#include "Expr.h"
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace arstro
{
class Device;
namespace solaris
{
namespace engine
{
    /** Decoded audio at the graph's sample rate. Interleaved; 1 or 2 channels. */
    struct Pcm
    {
        int channels = 2;
        long long frames = 0;
        std::vector<float> samples;
        float at(long long frame, int ch) const
        {
            return samples[(size_t)(frame * channels + (channels == 1 ? 0 : ch))];
        }
    };

    struct Target
    {
        enum Kind { Master, Strip, Port, None } kind = Master;
        int index = -1; // a strip index (later than the source) or a port index
    };

    struct DeviceDesc
    {
        std::string id, type;                               // a DSP registry type
        std::vector<std::pair<std::string, double>> params; // registry names, engineering units
        bool bypass = false;
        std::shared_ptr<const Pcm> sample;                  // R-EDM-8: a sampler's sound, decoded at the song's rate
        /** R-INST-18: the wavetables it holds, by name — cycles of Wavetable::kFrameSize points, one after another. */
        std::vector<std::pair<std::string, std::shared_ptr<const std::vector<float>>>> tables;
        std::string definition;                             // R-INST-9: an instrument's definition (SFZ text) …
        std::vector<std::pair<std::string, std::shared_ptr<const Pcm>>> named; // … and the sounds it names, by name
        /** R-VST-6: a device the caller makes (another maker's plugin, played elsewhere) instead of the registry's
         *  `type`. Its parameters are set by name as any; one it does not have is skipped (a plugin's list is its
         *  own). It is NOT warmed: what it plays may be another engine's until this one is swapped in. */
        std::function<std::unique_ptr<Device>()> make;
    };

    /** An audio clip, in samples. */
    struct Region
    {
        std::string clip;
        std::shared_ptr<const Pcm> pcm;   // null = offline media: the region is silent
        long long start = 0;              // timeline sample where it begins
        long long frames = 0;             // timeline samples it lasts
        long long srcOffset = 0;          // source frame at `start`
        long long srcFrames = 0;          // source span; with `loop` the region repeats it
        bool loop = false;
        bool reverse = false;             // R-EDIT-1: the source span read from its end
        double gain = 1.0;                // linear
        long long fadeIn = 0, fadeOut = 0; // samples
    };

    struct NoteEvent
    {
        long long at = 0;
        int note = 60, velocity = 100;
        bool on = true;
    };

    struct ControlEvent;
    /** R-PLAY-4: what a graph PLAYS on its instruments, apart from what it is — every strip's notes and wheels, and the
     *  song's end. An edit that changes only these (a note added, moved, removed; a pattern's length; a note clip's) is
     *  handed to a running engine with `Engine::swapNotes`: its devices go on sounding — no voice cut, no tail lost. */
    struct NoteLists
    {
        std::vector<std::vector<NoteEvent>> notes;       // one per strip of the graph, as `Strip::notes`
        std::vector<std::vector<ControlEvent>> controls; // … as `Strip::controls`
        long long end = 0;                               // … as `MixGraph::end`
    };

    /** The engine's control period: bindings evaluated, and a lane's ramp stepped, at every multiple of it. */
    inline constexpr int kControlSamples = 64;

    /** R-MIDI-3: a wheel's value from this sample on — kind 0 the pitch bend (−1 … +1), 1 the mod wheel (0 … 1). */
    struct ControlEvent
    {
        long long at = 0;
        int kind = 0;
        double value = 0;
    };

    /** R-LAUNCH-1: a slot of the session grid — what a strip plays once launched, looped every `length` samples: its
     *  notes from the slot's own start (an instrument strip's; offs before ons, none past `length`) or a file's span (an
     *  audio strip's). */
    struct SlotPlay
    {
        std::string id;
        long long length = 0;               // samples a loop lasts
        std::vector<NoteEvent> notes;       // from the slot's start, within [0, length]
        std::shared_ptr<const Pcm> pcm;     // an audio slot's file (null: offline — silent)
        long long srcOffset = 0, srcFrames = 0;
        double gain = 1.0;                  // linear — an audio slot's level
    };

    struct Send
    {
        Target to;
        double gain = 1.0; // linear
        bool pre = false;
        bool key = false;  // R-MIX-15: into the target strip's KEY — what its compressors detect on — not its input
    };

    struct Strip
    {
        std::string id;
        enum Kind { Audio, Instrument, Bus } kind = Audio;
        double gain = 1.0;                // linear
        double pan = 0.0;                 // −1 … +1, balance law
        bool silent = false;              // muted, or silenced by another strip's solo (the core decides)
        bool keyLive = true;              // its sidechain keys still run while silent — false only when muted
        bool invert = false;              // R-MIX-20: its polarity inverted, after its rack
        double width = 1.0;               // … its width (0 mono, 1 as it is, 2 the side doubled), after its rack
        std::vector<DeviceDesc> rack;     // an instrument strip's rack[0] is its instrument
        std::vector<Region> regions;      // audio strips
        std::vector<NoteEvent> notes;     // instrument strips; sorted by `at`, offs before ons
        std::vector<ControlEvent> controls; // R-MIDI-3: the wheels, sorted by `at` (a ramp a step every kControl samples)
        std::vector<SlotPlay> slots;      // R-LAUNCH-1: its cells of the session grid — heard only once launched
        Target out;
        std::vector<Send> sends;
    };

    struct Port
    {
        std::string id, name;
        int channels = 2;
    };

    struct MixGraph
    {
        int sampleRate = 48000;
        std::vector<Strip> strips;        // in processing order
        std::vector<DeviceDesc> masterRack;
        double masterGain = 1.0;          // linear
        std::vector<int> masterPorts;     // port indices the master feeds
        std::vector<Port> ports;
        long long end = 0;                // the last sample anything is scheduled at (the song's length)
        // automation and formulas (R-AUTO-7): evaluated every Engine::kControl samples at absolute positions
        Clock clock;
        std::vector<Curve> curves;        // automation curves, slot kClockSlots + i
        std::vector<int> levels;          // R-AUTO-15: the strips whose level a formula reads, slot kClockSlots + curves + i
        std::vector<Bind> binds;          // in evaluation order: a link reads only an earlier one (slots after the levels)
    };
}
}
}
