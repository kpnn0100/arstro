#include "MidiWinmm.h"
#include "MidiBytes.h"
#include <algorithm>
#include <map>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>

namespace arstro
{
namespace solaris_host
{
    namespace
    {
        std::string narrow(const wchar_t *w)
        {
            if (!w || !*w) return std::string();
            const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
            std::string s((size_t)std::max(0, n - 1), '\0');
            if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
            return s;
        }

        /** A second device of one name is "<name> (2)": a name must pick ONE device. */
        void unique(std::vector<std::string> &names)
        {
            std::map<std::string, int> seen;
            for (std::string &n : names)
            {
                const int k = ++seen[n];
                if (k > 1) n += " (" + std::to_string(k) + ")";
            }
        }

        /** Every MIDI input, by Windows' index. A device that will not say its name keeps its place, unnamed. */
        std::vector<std::string> inputNames()
        {
            std::vector<std::string> names;
            const UINT count = midiInGetNumDevs();
            for (UINT i = 0; i < count; ++i)
            {
                MIDIINCAPSW caps{};
                names.push_back(midiInGetDevCapsW(i, &caps, sizeof caps) == MMSYSERR_NOERROR ? narrow(caps.szPname) : std::string());
            }
            unique(names);
            return names;
        }

        std::vector<std::string> outputNames()
        {
            std::vector<std::string> names;
            const UINT count = midiOutGetNumDevs();
            for (UINT i = 0; i < count; ++i)
            {
                MIDIOUTCAPSW caps{};
                names.push_back(midiOutGetDevCapsW(i, &caps, sizeof caps) == MMSYSERR_NOERROR ? narrow(caps.szPname) : std::string());
            }
            unique(names);
            return names;
        }

        std::string why(MMRESULT r)
        {
            switch (r)
            {
            case MMSYSERR_ALLOCATED: return "it is in use by another application";
            case MMSYSERR_BADDEVICEID: return "it is no longer there";
            case MMSYSERR_NOMEM: return "Windows is out of memory for it";
            case MMSYSERR_NODRIVER: return "its driver is not there";
            default: return "error " + std::to_string((unsigned)r);
            }
        }

        constexpr int kSysexBuffers = 4;
        constexpr int kSysexBytes = 1024;
    }

    bool listMidiInputsWinmm(std::vector<solaris::MidiPort> &out, std::string &err)
    {
        (void)err;
        out.clear();
        for (const std::string &n : inputNames())
            if (!n.empty()) out.push_back(solaris::MidiPort{n, n});
        return true; // no device is an empty list, not an error
    }

    // ── in ──────────────────────────────────────────────────────────────────────────────────────

    struct MidiInWinmm::Impl
    {
        struct Device
        {
            Impl *owner = nullptr;
            uint8_t source = 0; // its place in `listening()` (R-MIDI-4)
            HMIDIIN handle = nullptr;
            MIDIHDR header[kSysexBuffers]{};
            char data[kSysexBuffers][kSysexBytes]{};
            std::vector<uint8_t> sysex; // a message longer than one buffer, gathered
        };
        std::vector<std::unique_ptr<Device>> devices; // by pointer: Windows keeps each one's address
        std::function<void(const solaris::MidiEvent &)> sink;
        std::atomic<bool> run{false};

        static void CALLBACK onMidi(HMIDIIN, UINT msg, DWORD_PTR instance, DWORD_PTR p1, DWORD_PTR)
        {
            auto *d = reinterpret_cast<Device *>(instance);
            if (!d || !d->owner->run.load()) return;
            Impl &self = *d->owner;
            if (msg == MIM_DATA)
            {
                solaris::MidiEvent m;
                if (midiEventFromShort((uint8_t)(p1 & 0xFF), (uint8_t)((p1 >> 8) & 0xFF), (uint8_t)((p1 >> 16) & 0xFF), m) && self.sink) { m.source = d->source; self.sink(m); }
            }
            else if (msg == MIM_LONGDATA)
            {
                auto *h = reinterpret_cast<MIDIHDR *>(p1);
                if (!h || h->dwBytesRecorded == 0) return; // handed back by a reset: closing
                const auto *b = reinterpret_cast<const uint8_t *>(h->lpData);
                d->sysex.insert(d->sysex.end(), b, b + h->dwBytesRecorded);
                if (d->sysex.back() == 0xF7 || d->sysex.size() > 4 * (size_t)kSysexBytes)
                {
                    solaris::MidiEvent m;
                    if (mmcFromSysex(d->sysex.data(), d->sysex.size(), m) && self.sink) self.sink(m);
                    d->sysex.clear();
                }
                midiInAddBuffer(d->handle, h, sizeof(MIDIHDR)); // the buffer back to the driver, for the next one
            }
        }
    };

    MidiInWinmm::MidiInWinmm() : mImpl(new Impl) {}
    MidiInWinmm::~MidiInWinmm() { close(); }

    bool MidiInWinmm::open(const std::vector<std::string> &ports, std::function<void(const solaris::MidiEvent &)> sink, std::string &err)
    {
        close();
        mImpl->sink = std::move(sink);
        mImpl->run.store(true);
        const std::vector<std::string> names = inputNames();
        std::string refused;
        for (UINT i = 0; i < (UINT)names.size(); ++i)
        {
            const std::string &name = names[i];
            if (name.empty()) continue;
            if (!ports.empty() && std::find(ports.begin(), ports.end(), name) == ports.end()) continue;
            auto d = std::make_unique<Impl::Device>();
            d->owner = mImpl.get();
            d->source = (uint8_t)std::min<size_t>(mListening.size(), 255);
            d->sysex.reserve(4 * (size_t)kSysexBytes + kSysexBytes); // the callback never grows it
            const MMRESULT r = midiInOpen(&d->handle, i, (DWORD_PTR)&Impl::onMidi, (DWORD_PTR)d.get(), CALLBACK_FUNCTION);
            if (r != MMSYSERR_NOERROR)
            {
                // one keyboard held by another program does not silence the others
                if (!refused.empty()) refused += "; ";
                refused += "`" + name + "`: " + why(r);
                continue;
            }
            for (int k = 0; k < kSysexBuffers; ++k)
            {
                MIDIHDR &h = d->header[k];
                h.lpData = d->data[k];
                h.dwBufferLength = kSysexBytes;
                if (midiInPrepareHeader(d->handle, &h, sizeof h) == MMSYSERR_NOERROR) midiInAddBuffer(d->handle, &h, sizeof h);
            }
            midiInStart(d->handle);
            mImpl->devices.push_back(std::move(d));
            mListening.push_back(name);
        }
        // asked for by name and none could be opened: say why. Nothing plugged in is not an error (as on Linux)
        if (mListening.empty() && !refused.empty()) { err = "cannot open MIDI input " + refused; close(); return false; }
        return true;
    }

    void MidiInWinmm::close()
    {
        mImpl->run.store(false); // the callback hands nothing more on, and gives no buffer back
        for (auto &d : mImpl->devices)
        {
            midiInStop(d->handle);
            midiInReset(d->handle); // every buffer comes back, marked done
            for (MIDIHDR &h : d->header)
                if (h.dwFlags & MHDR_PREPARED) midiInUnprepareHeader(d->handle, &h, sizeof h);
            midiInClose(d->handle);
        }
        mImpl->devices.clear();
        mImpl->sink = nullptr;
        mListening.clear();
    }

    // ── R-CTRL-2: out ───────────────────────────────────────────────────────────────────────────

    MidiOutWinmm::~MidiOutWinmm() { close(); }

    bool MidiOutWinmm::open(const std::string &port, std::string &err)
    {
        close();
        const std::vector<std::string> names = outputNames();
        // the output of that name; else its counterpart where the driver spells the two sides MIDIIN… / MIDIOUT…
        std::string other = port;
        const size_t at = other.find("MIDIIN");
        if (at != std::string::npos) other.replace(at, 6, "MIDIOUT");
        int index = -1;
        for (int pass = 0; pass < 2 && index < 0; ++pass)
            for (size_t i = 0; i < names.size(); ++i)
                if (names[i] == (pass == 0 ? port : other)) { index = (int)i; break; }
        if (index < 0) { err = "no MIDI port `" + port + "` takes output"; return false; }
        HMIDIOUT out = nullptr;
        const MMRESULT r = midiOutOpen(&out, (UINT)index, 0, 0, CALLBACK_NULL);
        if (r != MMSYSERR_NOERROR) { err = "cannot open MIDI output `" + port + "`: " + why(r); return false; }
        mOut = out;
        return true;
    }

    void MidiOutWinmm::send(const std::vector<uint8_t> &bytes)
    {
        if (!mOut) return;
        const HMIDIOUT out = (HMIDIOUT)mOut;
        for (const auto &m : splitMidiMessages(bytes))
        {
            const uint8_t *b = bytes.data() + m.first;
            if (b[0] != 0xF0)
            {
                DWORD word = b[0];
                if (m.second > 1) word |= (DWORD)b[1] << 8;
                if (m.second > 2) word |= (DWORD)b[2] << 16;
                midiOutShortMsg(out, word);
                continue;
            }
            // system exclusive: one prepared buffer, sent, and waited for (a surface's text is a few dozen bytes)
            std::vector<char> copy(b, b + m.second);
            MIDIHDR h{};
            h.lpData = copy.data();
            h.dwBufferLength = h.dwBytesRecorded = (DWORD)copy.size();
            if (midiOutPrepareHeader(out, &h, sizeof h) != MMSYSERR_NOERROR) continue;
            if (midiOutLongMsg(out, &h, sizeof h) == MMSYSERR_NOERROR)
                for (int tries = 0; tries < 200 && !(h.dwFlags & MHDR_DONE); ++tries) Sleep(1);
            for (int tries = 0; tries < 200 && midiOutUnprepareHeader(out, &h, sizeof h) == MIDIERR_STILLPLAYING; ++tries) Sleep(1);
        }
    }

    void MidiOutWinmm::close()
    {
        if (!mOut) return;
        midiOutReset((HMIDIOUT)mOut);
        midiOutClose((HMIDIOUT)mOut);
        mOut = nullptr;
    }
}
}
