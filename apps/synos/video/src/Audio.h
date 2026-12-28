/*
 *  synos-video — Audio: sound beside the picture (R-VIDEO-20). Always 48 kHz, 16 bit, stereo.
 *  A helper (`ffmpeg -f alsa|pulse`) opens the device for reading; nothing here can play or set anything.
 */
#pragma once
#include "Process.h"
#include <atomic>
#include <functional>

namespace arstro
{
namespace video
{
    class AudioIn
    {
    public:
        ~AudioIn() { stop(); }
        /** "test" | "alsa:<pcm>" | "pulse:<source>". Call it on the service's thread. */
        bool start(const std::string &what, std::function<void(const uint8_t *, size_t, uint64_t pts)> give, std::function<void(std::string)> ended, std::string &error);
        void stop();
        bool running() const { return mRunning; }
        /** The peak since the last call, dBFS. */
        void takePeak(float out[2]);
    private:
        std::thread mThread;
        Child mChild;
        std::atomic<bool> mStop{false}, mRunning{false};
        std::atomic<int> mPeak[2] = {{0}, {0}};
    };
    bool goodAudioName(const std::string &what, std::string &error);
    struct AudioSourceRow { std::string id, name; };
    /** Capture devices, read from /proc/asound; nothing is opened. */
    std::vector<AudioSourceRow> listAudio();
    /** Sample `n` of the test sound: a value that says which sample it is. */
    int16_t testSample(uint64_t n, int channel);
}
}
