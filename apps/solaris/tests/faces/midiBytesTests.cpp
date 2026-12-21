// solaris_host — MIDI bytes with no platform in them (host/MidiBytes.h; R-MIDI-2, R-CTRL-1, R-CTRL-2): what the Windows
// MIDI host (MidiWinmm.cpp) hands the core and sends a surface, tested where there is no Windows.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "MidiBytes.h"
#include <cassert>
#include <cstdio>

using namespace arstro;
using solaris::MidiEvent;

int main()
{
    MidiEvent m;
    // notes, controllers and pitch bend arrive as their bytes; a note-off loses its velocity; the rest does not arrive
    assert(solaris_host::midiEventFromShort(0x93, 60, 100, m) && m.noteOn() && m.status == 0x93 && m.d1 == 60 && m.d2 == 100);
    assert(solaris_host::midiEventFromShort(0x90, 60, 0, m) && m.noteOff());
    assert(solaris_host::midiEventFromShort(0x81, 61, 77, m) && m.noteOff() && m.d1 == 61 && m.d2 == 0);
    assert(solaris_host::midiEventFromShort(0xB0, 64, 127, m) && m.kind() == 0xB0 && m.d1 == 64 && m.d2 == 127);
    assert(solaris_host::midiEventFromShort(0xE2, 0, 64, m) && m.kind() == 0xE0 && m.d1 == 0 && m.d2 == 64);
    assert(!solaris_host::midiEventFromShort(0xC0, 5, 0, m) && !solaris_host::midiEventFromShort(0xD0, 5, 0, m) &&
           !solaris_host::midiEventFromShort(0xA0, 60, 5, m) && !solaris_host::midiEventFromShort(0xF8, 0, 0, m) && !solaris_host::midiEventFromShort(0xFE, 0, 0, m));
    std::printf("[PASS] a short message: notes, controllers and bends are the core's events; clock, sensing, program and pressure are not\n");

    // MIDI Machine Control, any device id; other system exclusive is not one
    const uint8_t play[] = {0xF0, 0x7F, 0x7F, 0x06, 0x02, 0xF7}, stop[] = {0xF0, 0x7F, 0x01, 0x06, 0x01, 0xF7};
    const uint8_t identity[] = {0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7}, cut[] = {0xF0, 0x7F, 0x7F, 0x06};
    assert(solaris_host::mmcFromSysex(play, sizeof play, m) && m.mmc() && m.d1 == 0x02);
    assert(solaris_host::mmcFromSysex(stop, sizeof stop, m) && m.mmc() && m.d1 == 0x01);
    assert(!solaris_host::mmcFromSysex(identity, sizeof identity, m) && !solaris_host::mmcFromSysex(cut, sizeof cut, m) && !solaris_host::mmcFromSysex(nullptr, 0, m));
    std::printf("[PASS] system exclusive: a Machine Control command is the transport's event (R-CTRL-1); anything else is not\n");

    // what a surface is sent, cut into whole messages: a bend, a system exclusive text, a note, a program change
    const std::vector<uint8_t> out = {0xE0, 0x00, 0x40, 0xF0, 0x00, 0x00, 0x66, 0x14, 0x12, 0x00, 0x48, 0x69, 0xF7, 0x90, 0x10, 0x7F, 0xC1, 0x05};
    const auto parts = solaris_host::splitMidiMessages(out);
    assert(parts.size() == 4 && parts[0] == std::make_pair((size_t)0, (size_t)3) && parts[1] == std::make_pair((size_t)3, (size_t)10) &&
           parts[2] == std::make_pair((size_t)13, (size_t)3) && parts[3] == std::make_pair((size_t)16, (size_t)2));
    // stray data is skipped; a message cut short, or an exclusive never closed, is not sent
    assert(solaris_host::splitMidiMessages({0x40, 0x41, 0x90, 0x3C, 0x64}).size() == 1 && solaris_host::splitMidiMessages({0x90, 0x3C}).empty() &&
           solaris_host::splitMidiMessages({0xF0, 0x01, 0x02}).empty() && solaris_host::splitMidiMessages({0xF8, 0xF2, 0x01, 0x02}).size() == 2);
    std::printf("[PASS] bytes for a surface are cut into whole messages (R-CTRL-2): the exclusive to its F7, the rest by their status; a cut one is not sent\n");
    std::printf("\n3 passed, 0 failed\n");
    return 0;
}
