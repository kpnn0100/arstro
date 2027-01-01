/*
 *  solaris_host — a sound card played and recorded DIRECTLY (R-DEV-11): the kernel's own ALSA driver, no sound server
 *  between — what ASIO is on Windows. A USB interface that follows the USB audio class (an Audient EVO 4) needs nothing
 *  installed.
 *
 *  A card opened this way has ONE owner, and Solaris has several streams (the song or its live lines, a preview, an
 *  input). So one `AlsaCard` per card holds it, both directions started together on its one crystal, on one realtime
 *  thread: it takes a period from every output's AudioRing, mixed, and gives every input what came in. It never waits
 *  for a stream; the streams wait for it (that is the clock). PulseAudio is asked to let go of the card meanwhile.
 */
#pragma once
#include "AudioIn.h"
#include "AudioOut.h"
#include "AudioRing.h"
#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace arstro
{
namespace solaris_host
{
    /** The USB audio interface that is plugged in and can play: its card's short name ("EVO4"); "" none. Reads /proc
     *  only, so it may be asked every second. */
    std::string usbInterface();

    class AlsaCard;

    class AudioOutAlsa : public solaris::IAudioOut
    {
    public:
        AudioOutAlsa();
        ~AudioOutAlsa() override;
        /** `device`: "" the USB interface; "hw:<card>"; or a PulseAudio output's name — the card behind it. */
        bool open(const std::string &device, int rate, int channels, int bufferFrames, std::string &err) override;
        bool write(const float *interleaved, int frames) override;
        double latency() override;
        void flush() override { mRing.clear(); }
        long long xruns() const override;

    private:
        std::shared_ptr<AlsaCard> mCard;
        AudioRing mRing;
        int mSlot = -1, mChannels = 2, mRate = 48000;
        long long mXrunsAt = 0;
        bool mAsked = false; // the writing thread has asked for its priority
    };

    class AudioInAlsa : public solaris::IAudioIn
    {
    public:
        AudioInAlsa();
        ~AudioInAlsa() override;
        bool open(const std::string &device, int rate, int channels, int bufferFrames, std::string &err) override;
        int read(float *interleaved, int frames) override;
        double latency() override;
        bool onClock() const override;
        long long missed() const override { return mMissed.load() + mRing.dropped(); }
        bool held(long long &frames, long long &lastNs, int &lastFrames) const override
        {
            frames = mRing.filled();
            return mStamp.read(lastNs, lastFrames);
        }

    private:
        std::shared_ptr<AlsaCard> mCard;
        AudioRing mRing;
        solaris::CaptureStamp mStamp;
        int mSlot = -1, mChannels = 2, mRate = 48000;
        std::atomic<long long> mMissed{0};
    };

    // ── samples, as a card has them (tested with no card) ──────────────────────────────────────
    enum class Pcm { S16, S24in3, S24in4, S32, F32 };
    int pcmBytes(Pcm f);
    /** `frames` of `n` samples each: clamped, never wrapped. */
    void toPcm(Pcm f, const float *in, void *out, int samples);
    void fromPcm(Pcm f, const void *in, float *out, int samples);
    /** `outCh` of a card's `inCh` interleaved channels, from channel `first` (0 …) on; one it has not is silence. */
    void pickChannels(const float *in, int inCh, int first, float *out, int outCh, int frames);
}
}
