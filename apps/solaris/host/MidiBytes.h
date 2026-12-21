/*
 *  solaris_host — MIDI bytes, with no platform in them (R-MIDI-2, R-CTRL-1, R-CTRL-2): what a driver that speaks raw
 *  bytes (Windows' winmm) needs to turn into the core's MidiEvent and back. Header-only, so a test reads it anywhere.
 *
 *  The same choice the ALSA host makes: notes, controllers and pitch bend arrive; a note-off's velocity is dropped
 *  (0); MIDI Machine Control (F0 7F <device> 06 <command> F7) arrives as {0xF0, <command>, 0x7F}; nothing else does.
 */
#pragma once
#include "MidiIn.h"
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace arstro
{
namespace solaris_host
{
    /** A short message (status, data 1, data 2): true when it is one the core takes; `out` is it. */
    inline bool midiEventFromShort(uint8_t status, uint8_t d1, uint8_t d2, solaris::MidiEvent &out)
    {
        d1 &= 0x7F;
        d2 &= 0x7F;
        switch (status & 0xF0)
        {
        case 0x90: out = {status, d1, d2}; return true;                       // velocity 0 is its off (MidiEvent::noteOff)
        case 0x80: out = {status, d1, 0}; return true;
        case 0xB0:
        case 0xE0: out = {status, d1, d2}; return true;
        default: return false;                                                // aftertouch, program change, clock, sensing
        }
    }

    /** System exclusive bytes: true when they are a MIDI Machine Control command, any device id. */
    inline bool mmcFromSysex(const uint8_t *b, size_t n, solaris::MidiEvent &out)
    {
        if (!b || n < 6 || b[0] != 0xF0 || b[1] != 0x7F || b[3] != 0x06) return false;
        out = {0xF0, (uint8_t)(b[4] & 0x7F), 0x7F};
        return true;
    }

    /** Whole MIDI messages in `bytes`, as (offset, length), in order: a system exclusive runs to its F7 (included); a
     *  channel or system message has the length its status says. Bytes that begin no message (stray data, a message
     *  cut short at the end) are skipped. */
    inline std::vector<std::pair<size_t, size_t>> splitMidiMessages(const std::vector<uint8_t> &bytes)
    {
        std::vector<std::pair<size_t, size_t>> out;
        size_t i = 0;
        while (i < bytes.size())
        {
            const uint8_t s = bytes[i];
            if (s < 0x80) { ++i; continue; }
            size_t len = 1;
            if (s == 0xF0)
            {
                size_t j = i + 1;
                while (j < bytes.size() && bytes[j] != 0xF7) ++j;
                if (j >= bytes.size()) break; // never closed
                len = j - i + 1;
            }
            else if (s < 0xF0) len = ((s & 0xF0) == 0xC0 || (s & 0xF0) == 0xD0) ? 2 : 3;
            else if (s == 0xF1 || s == 0xF3) len = 2;
            else if (s == 0xF2) len = 3;
            if (i + len > bytes.size()) break;
            out.emplace_back(i, len);
            i += len;
        }
        return out;
    }
}
}
