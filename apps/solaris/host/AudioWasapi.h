/*
 *  solaris_host — the clock device, capture and the device list on Windows (R-PLAY-1, R-REC-1, R-DEV-8): WASAPI in
 *  shared mode, what every Windows audio device speaks. The stream is float at the song's rate and channels; Windows
 *  converts to the device's own format (AUTOCONVERTPCM), as the sound server does on Linux (R-DEV-7).
 *
 *  Output: `write` waits on the stream's event for room — that back-pressure is the clock, as Pulse's blocking write
 *  is. Capture: a thread of its own takes each packet and pushes it into an AudioRing; the player reads it and never
 *  waits — what has not arrived is silence, counted (as AudioInPulse).
 *
 *  A device is named by its endpoint id (what `devices` lists); "" is the system default. COM is joined per thread
 *  (multithreaded) wherever one of these is touched.
 */
#pragma once
#include "AudioIn.h"
#include "AudioOut.h"
#include "AudioRing.h"
#include "AppModel.h"
#include <atomic>
#include <string>
#include <thread>
#include <vector>

struct IAudioClient;
struct IAudioRenderClient;
struct IAudioCaptureClient;

namespace arstro
{
namespace solaris_host
{
    class AudioOutWasapi : public solaris::IAudioOut
    {
    public:
        ~AudioOutWasapi() override;
        bool open(const std::string &device, int rate, int channels, int bufferFrames, std::string &err) override;
        bool write(const float *interleaved, int frames) override;
        double latency() override;
        void flush() override;
        long long xruns() const override { return mXruns.load(); }

    private:
        void close();
        IAudioClient *mClient = nullptr;
        IAudioRenderClient *mRender = nullptr;
        void *mEvent = nullptr; // HANDLE
        unsigned mBufferFrames = 0;
        int mChannels = 2, mRate = 48000;
        bool mStarted = false;
        double mStreamLatency = 0;
        std::atomic<long long> mXruns{0};
    };

    class AudioInWasapi : public solaris::IAudioIn
    {
    public:
        ~AudioInWasapi() override;
        bool open(const std::string &device, int rate, int channels, int bufferFrames, std::string &err) override;
        int read(float *interleaved, int frames) override;
        double latency() override;
        long long missed() const override { return mMissed.load() + mRing.dropped(); }
        /** R-DEV-2: the ring's frames and when its last block landed. */
        bool held(long long &frames, long long &lastNs, int &lastFrames) const override
        {
            frames = mRing.filled();
            return mStamp.read(lastNs, lastFrames);
        }

    private:
        void close();
        IAudioClient *mClient = nullptr;
        IAudioCaptureClient *mCapture = nullptr;
        void *mEvent = nullptr; // HANDLE
        AudioRing mRing;
        solaris::CaptureStamp mStamp;
        std::thread mThread;
        std::atomic<bool> mRun{false};
        std::atomic<long long> mMissed{0};
        double mStreamLatency = 0;
        int mChannels = 2, mRate = 48000;
    };

    /** Every active output and input endpoint: its id, its name as Windows shows it, its mix format. */
    bool listDevicesWasapi(std::vector<solaris::DeviceInfo> &out, std::string &err);
}
}
