#include "Audio.h"
#include "Json.h"
#include "Source.h"
#include "rt/Rt.h"
#include <algorithm>
#include <cmath>
#include <csignal>
#include <cstdlib>
#include <sstream>
#include <unistd.h>

namespace arstro
{
namespace video
{
    static constexpr size_t kChunk = 480 * 4;  // 10 ms

    bool goodAudioName(const std::string &w, std::string &error)
    {
        if (w == "off" || w == "test") return true;
        const size_t at = w.find(':');
        const std::string kind = w.substr(0, at), name = at == std::string::npos ? "" : w.substr(at + 1);
        bool ok = (kind == "alsa" || kind == "pulse") && !name.empty() && name.size() < 200 && name[0] != '-';
        for (const char c : name) ok = ok && (isalnum((unsigned char)c) || std::string(":,._-+@=/").find(c) != std::string::npos);
        if (!ok) error = "audio: '" + w + "' is not off, test, alsa:<pcm> or pulse:<source>";
        return ok;
    }
    int16_t testSample(uint64_t n, int channel) { return (int16_t)((int)((n * (channel ? 7 : 3)) % 8192) - 4096); }

    bool AudioIn::start(const std::string &what, std::function<void(const uint8_t *, size_t, uint64_t)> give, std::function<void(std::string)> ended, std::string &error)
    {
        const bool test = what == "test";
        if (!test)
        {
            const size_t at = what.find(':');
            SpawnPlan p;
            p.out = p.err = true;
            if (!spawn({tool("ffmpeg"), "-hide_banner", "-nostdin", "-v", "error", "-f", what.substr(0, at), "-i", what.substr(at + 1), "-ac", "2", "-ar", "48000", "-f", "s16le", "-flush_packets", "1", "pipe:1"}, p, mChild, error)) return false;
        }
        mStop = false;
        mRunning = true;
        mThread = std::thread([this, test, give = std::move(give), ended = std::move(ended)] {
            rt::beginWork(rt::Role::Video, "sound");
            ErrorTail tail;
            if (!test) { tail.start(mChild.err); mChild.err = -1; }
            std::vector<uint8_t> b(kChunk);
            const uint64_t from = monotonicNs();
            uint64_t n = 0;
            std::string why;
            while (!mStop)
            {
                uint64_t pts;
                if (test)
                {
                    pts = from + n * 1000000000ull / 48000;
                    const uint64_t due = pts + 10000000, now = monotonicNs();
                    if (due > now) ::usleep((useconds_t)((due - now) / 1000));
                    for (size_t i = 0; i < 480; ++i)
                        for (int c = 0; c < 2; ++c)
                        {
                            const auto v = (uint16_t)testSample(n + i, c);
                            b[i * 4 + (size_t)c * 2] = (uint8_t)v; b[i * 4 + (size_t)c * 2 + 1] = (uint8_t)(v >> 8);
                        }
                }
                else
                {
                    if (readFull(mChild.out, b.data(), b.size(), 5000) != (ssize_t)b.size()) { why = "no sound came"; break; }
                    pts = monotonicNs() - 10000000;
                }
                n += 480;
                for (int c = 0; c < 2; ++c)
                {
                    int peak = mPeak[c];
                    for (size_t i = 0; i < 480; ++i) peak = std::max(peak, std::abs((int)(int16_t)(b[i * 4 + (size_t)c * 2] | b[i * 4 + (size_t)c * 2 + 1] << 8)));
                    mPeak[c] = peak;
                }
                give(b.data(), b.size(), pts);
            }
            mRunning = false;
            if (mStop) return;
            if (!test) { ::kill(mChild.pid, SIGKILL); const std::string said = tail.finish(); if (!said.empty()) why = said; }  // stop() reaps it
            ended(why);
        });
        return true;
    }
    void AudioIn::stop()
    {
        mStop = true;
        if (mChild.pid > 0) ::kill(mChild.pid, SIGKILL);  // this ends the read
        if (mThread.joinable()) mThread.join();
        int code;
        if (mChild.pid > 0) waitChild(mChild.pid, -1, code);
        mChild.pid = -1;
        mChild.closeAll();
        mRunning = false;
    }
    void AudioIn::takePeak(float out[2])
    {
        for (int c = 0; c < 2; ++c)
        {
            const int p = mPeak[c].exchange(0);
            out[c] = p ? (float)(20 * std::log10(p / 32768.0)) : -120.f;
        }
    }
    std::vector<AudioSourceRow> listAudio()
    {
        std::vector<AudioSourceRow> v = {{"test", "Test sound (recorded, never played)"}};
        std::string text;
        readFile("/proc/asound/pcm", text);
        std::istringstream in(text);
        for (std::string l; std::getline(in, l);)  // 01-00: USB Audio : USB Audio : playback 1 : capture 1
        {
            int card = 0, dev = 0;
            if (l.find(": capture") == std::string::npos || std::sscanf(l.c_str(), "%d-%d", &card, &dev) != 2) continue;
            const size_t a = l.find(": "), b = l.find(" : ", a + 2);
            v.push_back({"alsa:hw:" + std::to_string(card) + "," + std::to_string(dev), a == std::string::npos ? l : l.substr(a + 2, b == std::string::npos ? b : b - a - 2)});
        }
        return v;
    }
}
}
