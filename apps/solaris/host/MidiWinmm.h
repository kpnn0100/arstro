/*
 *  solaris_host — a MIDI keyboard and a control surface on Windows (R-MIDI-2, R-CTRL-1, R-CTRL-2): the multimedia
 *  MIDI API (winmm), which every Windows MIDI driver speaks. The same seams the ALSA host fills on Linux.
 *
 *  In: each chosen device is opened with a callback; Windows calls it on a thread of its own with each short message
 *  (handed to the sink as the core's MidiEvent — MidiBytes.h) and each system exclusive buffer (read for MIDI Machine
 *  Control, then given back to the driver). The sink only pushes into the service's lock-free queue.
 *
 *  A port is named by the device's name as Windows shows it (its index moves when a device is plugged in); two
 *  devices with one name get " (2)", " (3)" after it, in Windows' order. Out: the device of that name — or, where a
 *  driver names its two sides "MIDIIN2 (X)" / "MIDIOUT2 (X)", its counterpart.
 */
#pragma once
#include "MidiIn.h"
#include "MidiOut.h"
#include <atomic>
#include <memory>

namespace arstro
{
namespace solaris_host
{
    bool listMidiInputsWinmm(std::vector<solaris::MidiPort> &out, std::string &err);

    class MidiInWinmm : public solaris::IMidiIn
    {
    public:
        MidiInWinmm();
        ~MidiInWinmm() override;
        bool open(const std::vector<std::string> &ports, std::function<void(const solaris::MidiEvent &)> sink, std::string &err) override;
        void close() override;
        std::vector<std::string> listening() const override { return mListening; }

    private:
        struct Impl;
        std::unique_ptr<Impl> mImpl;
        std::vector<std::string> mListening;
    };

    class MidiOutWinmm : public solaris::IMidiOut
    {
    public:
        ~MidiOutWinmm() override;
        bool open(const std::string &port, std::string &err) override;
        void send(const std::vector<uint8_t> &bytes) override;
        void close() override;

    private:
        void *mOut = nullptr; // HMIDIOUT
    };
}
}
