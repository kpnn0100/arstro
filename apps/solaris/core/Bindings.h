/*
 *  solaris_core — Bindings: what an address IS, and a project's formulas checked and ordered
 *  (R-AUTO-1…3).
 *
 *  `describeAddress` is the one answer to "is this a number a formula can drive, and what are its
 *  range, unit, label and owner?" — the `set` refusal, `auto create`'s range and name, the compile
 *  and `eval` all ask it, so they cannot disagree. Bindable: a strip's `gain` (dB) and `pan`, a
 *  send's `gain`, `project.masterGain`, and every numeric (non-choice) registry parameter of every
 *  device.
 *
 *  `orderBindings` parses every formula, resolves each name to an automation, an address (bound or
 *  not) or nothing, and orders the bindings so a link always reads one evaluated before it. A
 *  binding that cannot be read — a syntax error, an unknown name, a loop — is reported and left out
 *  (inert: the address keeps its own value), so a hand-edited file still opens; the service refuses
 *  such a binding before it is ever stored.
 */
#pragma once
#include "Formula.h"
#include "Project.h"
#include <map>
#include <string>
#include <vector>

namespace arstro
{
namespace solaris
{
    struct AddressSpec
    {
        enum Kind { StripGain, StripPan, SendGain, MasterGain, DeviceParam, Knob } kind = StripGain; // Knob: a macro knob's position (R-CTRL-4)
        std::string node, field;  // `dv_2`, `filter.cutoff`
        std::string owner;        // the strip's name (a device's: its rack's strip; the master's: "Master")
        std::string label, unit;  // "Cutoff", "Hz"
        double lo = 0, hi = 1, value = 0; // its range and its own (stored) value
        bool integer = false;
        bool masterRack = false;  // a device on the master's rack
        int paramIndex = -1;      // DeviceParam: the registry index
    };

    /** R-AUTO-15: `name` is `<strip>.level` — a strip's output level, 0 … 1, which a formula may READ (nothing sets it):
     *  true, and the strip's id. A VCA puts out no sound, so it has none. */
    bool levelRead(const Project &p, const std::string &name, std::string &strip);

    /** False + `err` (naming why) when `address` is not a number a formula can drive. */
    bool describeAddress(const Project &p, const std::string &address, AddressSpec &out, std::string &err);

    struct OrderedBinding
    {
        const Binding *binding = nullptr;
        AddressSpec spec;
        ParsedFormula formula;
        std::vector<std::string> reads; // the names it reads: automation ids and addresses
    };

    /** The project's bindings in evaluation order; the unreadable ones go to `problems`
     *  ("<address>: <why>"). */
    std::vector<OrderedBinding> orderBindings(const Project &p, std::vector<std::string> &problems);

    /** R-CTRL-4: a formula that is a knob's travel over a range — `lerp|glide|fade(<from>, <to>, <kn>.value)`. */
    struct KnobRange
    {
        std::string knob, curve; // "kn_1"; lerp | glide | fade
        double from = 0, to = 1;
        /** The address's value with the knob at `x`, and the knob's position for a value (clamped to 0 … 1). */
        double at(double x) const;
        double position(double value) const;
        std::string formula() const;
    };
    bool knobRange(const std::string &formula, KnobRange &out);
    /** The range a link to `spec` begins with: its curve by what it is; its whole travel — a gain from silence to where it
     *  stands (0 dB when it is down). `logScale`: the registry's taper. */
    KnobRange rangeFor(const Project &p, const AddressSpec &spec);

    /** R-CTRL-4: the bindings a knob ALONE moves — no automation, clock or level anywhere under them: what is heard while
     *  the song is stopped and a line is live (R-MIDI-6), where nothing else has a place in time to be read at. */
    std::vector<Binding> knobBindings(const Project &p);

    /** Would `formula` on `address` be accepted beside the project's other bindings? (`p` unchanged.) */
    bool checkBinding(const Project &p, const std::string &address, const std::string &formula, std::string &err);
}
}
