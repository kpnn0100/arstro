#include "AudioAlsa.h"
#include "AudioThread.h"
#include "WorkerPool.h"
#include <alsa/asoundlib.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <mutex>
#include <pthread.h>
#include <semaphore.h>
#include <thread>
#include <unistd.h>
#ifdef SOLARIS_HAVE_PULSE
#include <pulse/pulseaudio.h>
#endif

namespace arstro
{
namespace solaris_host
{
    // ── samples ────────────────────────────────────────────────────────────────────────────────

    int pcmBytes(Pcm f) { return f == Pcm::S16 ? 2 : f == Pcm::S24in3 ? 3 : 4; }

    void toPcm(Pcm f, const float *in, void *out, int samples)
    {
        auto *b = static_cast<uint8_t *>(out);
        for (int i = 0; i < samples; ++i)
        {
            const double x = in[i] > 1.0f ? 1.0 : in[i] >= -1.0f ? (double)in[i] : in[i] < -1.0f ? -1.0 : 0.0; // a NaN is silence
            if (f == Pcm::F32) { const float v = (float)x; std::memcpy(b + 4 * i, &v, 4); continue; }
            if (f == Pcm::S16) { const int16_t v = (int16_t)std::lrint(x * 32767.0); std::memcpy(b + 2 * i, &v, 2); continue; }
            const int32_t v = f == Pcm::S32 ? (int32_t)std::llrint(x * 2147483647.0) : (int32_t)std::lrint(x * 8388607.0);
            std::memcpy(b + pcmBytes(f) * i, &v, (size_t)pcmBytes(f)); // little-endian, as every machine this runs on
        }
    }

    void fromPcm(Pcm f, const void *in, float *out, int samples)
    {
        const auto *b = static_cast<const uint8_t *>(in);
        for (int i = 0; i < samples; ++i)
        {
            if (f == Pcm::F32) { std::memcpy(out + i, b + 4 * i, 4); continue; }
            if (f == Pcm::S16) { int16_t v; std::memcpy(&v, b + 2 * i, 2); out[i] = (float)(v / 32768.0); continue; }
            uint32_t v = 0;
            std::memcpy(&v, b + pcmBytes(f) * i, (size_t)pcmBytes(f));
            if (f != Pcm::S32) v <<= 8; // 24 bits: its sign to the top
            out[i] = (float)((int32_t)v / 2147483648.0);
        }
    }

    void pickChannels(const float *in, int inCh, int first, float *out, int outCh, int frames)
    {
        for (int i = 0; i < frames; ++i)
            for (int c = 0; c < outCh; ++c) out[i * outCh + c] = first + c < inCh ? in[i * inCh + first + c] : 0.0f;
    }

    // ── which card ─────────────────────────────────────────────────────────────────────────────

    namespace
    {
        std::string firstLine(const std::string &path)
        {
            std::ifstream f(path);
            std::string l;
            std::getline(f, l);
            return l;
        }
        bool there(const std::string &path) { return ::access(path.c_str(), F_OK) == 0; }
        int usbCard()
        {
            for (int c = 0; c < 32; ++c)
            {
                const std::string d = "/proc/asound/card" + std::to_string(c);
                if (there(d + "/usbid") && there(d + "/pcm0p")) return c;
            }
            return -1;
        }

#ifdef SOLARIS_HAVE_PULSE
        /** One question to PulseAudio, at most a second: the card behind the output or input `name` (−1: not one), or —
         *  `card` given — every stream on that card suspended (it closes the card) or resumed. */
        struct PulseAsk
        {
            struct Dev { uint32_t index; std::string name; int card; bool sink; int channel; };
            std::vector<Dev> devs;
            int pending = 0;
            static int cardOf(pa_proplist *p)
            {
                const char *c = pa_proplist_gets(p, "alsa.card");
                return c ? std::atoi(c) : -1;
            }
            /** Which socket a mono input of synos is (`synos.channel`, 1 …), from 0; else the first. */
            static int channelOf(pa_proplist *p)
            {
                const char *c = pa_proplist_gets(p, "synos.channel");
                return c ? std::max(0, std::atoi(c) - 1) : 0;
            }
            int channel = 0; // … of the input asked for
            static void sink(pa_context *, const pa_sink_info *i, int eol, void *u)
            {
                auto *a = static_cast<PulseAsk *>(u);
                if (eol) --a->pending;
                else a->devs.push_back({i->index, i->name, cardOf(i->proplist), true, 0});
            }
            static void source(pa_context *, const pa_source_info *i, int eol, void *u)
            {
                auto *a = static_cast<PulseAsk *>(u);
                if (eol) --a->pending;
                else if (i->monitor_of_sink == PA_INVALID_INDEX) a->devs.push_back({i->index, i->name, cardOf(i->proplist), false, channelOf(i->proplist)});
            }
            static void done(pa_context *, int, void *u) { --static_cast<PulseAsk *>(u)->pending; }

            int run(const std::string &name, int card, int suspend)
            {
                pa_mainloop *ml = pa_mainloop_new();
                pa_context *ctx = pa_context_new(pa_mainloop_get_api(ml), "Solaris");
                const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(1);
                int found = -1, stage = pa_context_connect(ctx, nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr) < 0 ? 3 : 0;
                const auto drop = [](pa_operation *o) { if (o) pa_operation_unref(o); return o != nullptr; };
                while (stage < 3 && std::chrono::steady_clock::now() < until)
                {
                    if (pa_mainloop_prepare(ml, 50000) < 0 || pa_mainloop_poll(ml) < 0 || pa_mainloop_dispatch(ml) < 0) break;
                    const pa_context_state_t st = pa_context_get_state(ctx);
                    if (!PA_CONTEXT_IS_GOOD(st)) break;
                    if (st != PA_CONTEXT_READY || pending > 0) continue;
                    if (stage == 0)
                    {
                        pending += drop(pa_context_get_sink_info_list(ctx, sink, this));
                        pending += drop(pa_context_get_source_info_list(ctx, source, this));
                    }
                    else if (stage == 1)
                        for (const auto &d : devs)
                        {
                            if (!name.empty() && d.name == name) { found = d.card; channel = d.channel; }
                            if (suspend < 0 || d.card != card) continue;
                            found = card;
                            pending += drop(d.sink ? pa_context_suspend_sink_by_index(ctx, d.index, suspend, done, this)
                                                   : pa_context_suspend_source_by_index(ctx, d.index, suspend, done, this));
                        }
                    ++stage;
                }
                pa_context_disconnect(ctx);
                pa_context_unref(ctx);
                pa_mainloop_free(ml);
                return found;
            }
        };
        int cardNamed(const std::string &name, int &channel)
        {
            PulseAsk a;
            const int c = a.run(name, -1, -1);
            channel = a.channel;
            return c;
        }
        bool serverHolds(int card, bool off) { return PulseAsk().run("", card, off ? 1 : 0) == card; }
#else
        int cardNamed(const std::string &, int &) { return -1; }
        bool serverHolds(int, bool) { return false; }
#endif

        int findCard(const std::string &device, int &channel, std::string &err)
        {
            int c = -1;
            channel = 0;
            if (device.empty())
            {
                if ((c = usbCard()) < 0) err = "no USB audio interface is plugged in";
            }
            else if (device.rfind("hw:", 0) == 0)
            {
                if ((c = snd_card_get_index(device.substr(3).c_str())) < 0) err = "there is no sound card " + device.substr(3);
            }
            else if ((c = cardNamed(device, channel)) < 0) err = device + " is not a sound card of this machine";
            return c;
        }

        /** The calling thread at the priority of an audio thread (synos' table: 80), when this user may (RLIMIT_RTPRIO). */
        bool realtime(int priority)
        {
            sched_param p{};
            p.sched_priority = priority;
            return ::pthread_setschedparam(::pthread_self(), SCHED_FIFO | SCHED_RESET_ON_FORK, &p) == 0;
        }
    }

    std::string usbInterface()
    {
        const int c = usbCard();
        return c < 0 ? std::string() : firstLine("/proc/asound/card" + std::to_string(c) + "/id");
    }

    // ── the card ───────────────────────────────────────────────────────────────────────────────

    class AlsaCard
    {
    public:
        static constexpr int kStreams = 16;
        struct Stream
        {
            AudioRing *ring = nullptr;
            solaris::CaptureStamp *stamp = nullptr;
            int channels = 2;
            int first = 0; // an input: the card's channel it begins at
        };

        /** The card's owner: the one there is, or a new one. */
        static std::shared_ptr<AlsaCard> get(const std::string &device, int rate, int block, int &channel, std::string &err)
        {
            static std::mutex mx;
            static std::map<int, std::weak_ptr<AlsaCard>> all;
            std::lock_guard<std::mutex> l(mx);
            const int c = findCard(device, channel, err);
            if (c < 0) return nullptr;
            if (auto have = all[c].lock(); have && have->alive())
            {
                if (have->mRate == rate) return have;
                err = "the card already plays at " + std::to_string(have->mRate) + " Hz";
                return nullptr;
            }
            auto card = std::make_shared<AlsaCard>();
            if (!card->open(c, rate, block, err)) return nullptr;
            all[c] = card;
            return card;
        }

        AlsaCard()
        {
            for (auto &s : mWake) sem_init(&s, 0, 0);
        }
        ~AlsaCard()
        {
            mRun.store(false);
            if (mThread.joinable()) mThread.join();
            closePcm();
            if (mTaken) serverHolds(mIndex, false);
            for (auto &s : mWake) sem_destroy(&s);
        }

        bool alive() const { return mAlive.load(std::memory_order_acquire); }
        bool hears() const { return mIn != nullptr; }
        bool plays() const
        {
            for (const auto &s : mOuts)
                if (s.load()) return true;
            return false;
        }
        int period() const { return mPeriod; }
        bool isRealtime() const { return mRealtime; }
        double playDelay() const { return mDelay.load(std::memory_order_relaxed) / std::max(1, mRate); }
        long long xruns() const { return mXruns.load(std::memory_order_relaxed); }

        int add(bool out, const Stream &s)
        {
            std::lock_guard<std::mutex> l(mStreamsMx);
            auto &slots = out ? mOuts : mIns;
            for (int i = 0; i < kStreams; ++i)
                if (!slots[(size_t)i].load())
                {
                    auto &keep = (out ? mOutKeep : mInKeep)[(size_t)i];
                    keep = s;
                    slots[(size_t)i].store(&keep, std::memory_order_release);
                    return i;
                }
            return -1;
        }
        /** Back when the realtime thread can no longer be using it. */
        void remove(bool out, int i)
        {
            if (i < 0) return;
            std::lock_guard<std::mutex> l(mStreamsMx);
            (out ? mOuts : mIns)[(size_t)i].store(nullptr, std::memory_order_seq_cst);
            const unsigned at = mCycle.load(std::memory_order_seq_cst);
            while (alive() && mCycle.load(std::memory_order_seq_cst) - at < 2) std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
        /** Until the card has taken another period (or a fifth of a second). */
        void wait(int slot)
        {
            timespec t{};
            ::clock_gettime(CLOCK_REALTIME, &t);
            t.tv_nsec += 200000000;
            if (t.tv_nsec >= 1000000000) { t.tv_nsec -= 1000000000; ++t.tv_sec; }
            sem_timedwait(&mWake[(size_t)slot], &t);
        }

    private:
        static bool setUp(snd_pcm_t *p, int rate, int &channels, int &period, int &buffer, Pcm &format, std::string &err)
        {
            snd_pcm_hw_params_t *hw;
            snd_pcm_hw_params_alloca(&hw);
            const auto bad = [&](const char *what, int e) { err = std::string(what) + ": " + snd_strerror(e); return false; };
            int e = snd_pcm_hw_params_any(p, hw);
            if (e < 0) return bad("the card does not say what it can do", e);
            snd_pcm_hw_params_set_rate_resample(p, hw, 0);
            if ((e = snd_pcm_hw_params_set_access(p, hw, SND_PCM_ACCESS_RW_INTERLEAVED)) < 0) return bad("interleaved samples", e);
            static const std::pair<snd_pcm_format_t, Pcm> kFormats[] = {{SND_PCM_FORMAT_S32_LE, Pcm::S32}, {SND_PCM_FORMAT_S24_3LE, Pcm::S24in3},
                                                                        {SND_PCM_FORMAT_S24_LE, Pcm::S24in4}, {SND_PCM_FORMAT_FLOAT_LE, Pcm::F32},
                                                                        {SND_PCM_FORMAT_S16_LE, Pcm::S16}};
            e = -EINVAL;
            for (const auto &f : kFormats)
                if ((e = snd_pcm_hw_params_set_format(p, hw, f.first)) >= 0) { format = f.second; break; }
            if (e < 0) return bad("no sample format in common", e);
            if ((e = snd_pcm_hw_params_set_rate(p, hw, (unsigned)rate, 0)) < 0) return bad(("it does not run at " + std::to_string(rate) + " Hz").c_str(), e);
            unsigned ch = 2; // the main pair; an interface that has only more (an EVO 4: four) gets silence in the rest
            if ((e = snd_pcm_hw_params_set_channels_near(p, hw, &ch)) < 0) return bad("channels", e);
            channels = (int)ch;
            snd_pcm_uframes_t per = (snd_pcm_uframes_t)period, buf;
            if ((e = snd_pcm_hw_params_set_period_size_near(p, hw, &per, nullptr)) < 0) return bad("the buffer size", e);
            buf = per * (snd_pcm_uframes_t)buffer;
            if ((e = snd_pcm_hw_params_set_buffer_size_near(p, hw, &buf)) < 0) return bad("the buffer size", e);
            if ((e = snd_pcm_hw_params(p, hw)) < 0) return bad("the card refused", e);
            snd_pcm_sw_params_t *sw;
            snd_pcm_sw_params_alloca(&sw);
            snd_pcm_sw_params_current(p, sw);
            snd_pcm_sw_params_set_start_threshold(p, sw, buf * 4); // started by hand, both directions at once
            snd_pcm_sw_params_set_stop_threshold(p, sw, buf);
            snd_pcm_sw_params_set_avail_min(p, sw, per);
            if ((e = snd_pcm_sw_params(p, sw)) < 0) return bad("the card refused", e);
            period = (int)per;
            buffer = (int)buf;
            return true;
        }

        bool open(int card, int rate, int block, std::string &err)
        {
            mIndex = card;
            mRate = rate;
            const std::string hw = "hw:" + std::to_string(card);
            mTaken = serverHolds(card, true);
            // PulseAudio lets go within a moment (and opens a card that has just been plugged in, to look at it)
            int e = 0;
            for (int i = 0; i < 20; ++i)
            {
                if ((e = snd_pcm_open(&mOut, hw.c_str(), SND_PCM_STREAM_PLAYBACK, SND_PCM_NONBLOCK)) != -EBUSY) break;
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
            if (e < 0) { mOut = nullptr; err = "the sound card did not open: " + std::string(e == -EBUSY ? "another program is using it" : snd_strerror(e)); return false; }
            // Two periods wait in the card when this thread cannot be held up, else three.
            mPeriod = std::max(32, block);
            mRealtime = mayBeRealtime();
            mBuffer = mRealtime ? 2 : 3;
            if (!setUp(mOut, rate, mOutCh, mPeriod, mBuffer, mOutFmt, err)) return false;
            if (snd_pcm_open(&mIn, hw.c_str(), SND_PCM_STREAM_CAPTURE, SND_PCM_NONBLOCK) < 0) mIn = nullptr;
            if (mIn)
            {
                int per = mPeriod, buf = 4;
                if (!setUp(mIn, rate, mInCh, per, buf, mInFmt, mInErr)) { snd_pcm_close(mIn); mIn = nullptr; }
                else mLinked = snd_pcm_link(mOut, mIn) == 0;
            }
            mMix.assign((size_t)mPeriod * (size_t)std::max({mOutCh, mInCh, 2}), 0.0f);
            mOne.assign((size_t)mPeriod * 8, 0.0f);
            mRaw.assign((size_t)mPeriod * (size_t)std::max({mOutCh, mInCh, 2}) * 4, 0);
            if (!start()) { err = "the sound card did not start"; return false; }
            mAlive.store(true);
            mRun.store(true);
            mThread = std::thread([this] { run(); });
            return true;
        }
        static bool mayBeRealtime()
        {
            bool ok = false;
            std::thread([&] { ok = realtime(80); }).join();
            return ok;
        }
        void closePcm()
        {
            if (mIn) snd_pcm_close(mIn);
            if (mOut) snd_pcm_close(mOut);
            mIn = mOut = nullptr;
        }

        /** From nothing, or after a dropout: silence as deep as the buffer, then both directions together. */
        bool start()
        {
            snd_pcm_drop(mOut);
            if (mIn) snd_pcm_drop(mIn);
            if (snd_pcm_prepare(mOut) < 0) return false;
            if (mIn && !mLinked) snd_pcm_prepare(mIn);
            std::fill(mMix.begin(), mMix.end(), 0.0f);
            toPcm(mOutFmt, mMix.data(), mRaw.data(), mPeriod * mOutCh);
            for (int left = mBuffer; left > 0;)
            {
                const snd_pcm_sframes_t n = snd_pcm_writei(mOut, mRaw.data(), (snd_pcm_uframes_t)std::min(left, mPeriod));
                if (n <= 0) break;
                left -= (int)n;
            }
            if (snd_pcm_start(mOut) < 0) return false;
            if (mIn && !mLinked) snd_pcm_start(mIn);
            return true;
        }

        void capture()
        {
            for (;;)
            {
                const snd_pcm_sframes_t n = snd_pcm_readi(mIn, mRaw.data(), (snd_pcm_uframes_t)mPeriod);
                if (n <= 0) return; // nothing more, or a dropout: the output's side starts both again
                fromPcm(mInFmt, mRaw.data(), mMix.data(), (int)n * mInCh);
                for (auto &slot : mIns)
                    if (Stream *s = slot.load(std::memory_order_seq_cst))
                    {
                        pickChannels(mMix.data(), mInCh, s->first, mOne.data(), s->channels, (int)n);
                        s->ring->push(mOne.data(), (int)n);
                        s->stamp->mark((int)n);
                    }
            }
        }

        bool play()
        {
            std::fill(mMix.begin(), mMix.end(), 0.0f);
            for (size_t k = 0; k < mOuts.size(); ++k)
                if (Stream *s = mOuts[k].load(std::memory_order_seq_cst))
                {
                    s->ring->read(mOne.data(), mPeriod);
                    for (int i = 0; i < mPeriod; ++i)
                        for (int c = 0; c < std::min(s->channels, mOutCh); ++c) mMix[(size_t)(i * mOutCh + c)] += mOne[(size_t)(i * s->channels + c)];
                    sem_post(&mWake[k]);
                }
            toPcm(mOutFmt, mMix.data(), mRaw.data(), mPeriod * mOutCh);
            const size_t frame = (size_t)(mOutCh * pcmBytes(mOutFmt));
            for (int at = 0; at < mPeriod;)
            {
                const snd_pcm_sframes_t n = snd_pcm_writei(mOut, mRaw.data() + (size_t)at * frame, (snd_pcm_uframes_t)(mPeriod - at));
                if (n <= 0) return false;
                at += (int)n;
            }
            return true;
        }

        void run()
        {
            solaris::beAudioThread("solaris");
            realtime(80);
            int silent = 0;
            while (mRun.load(std::memory_order_relaxed))
            {
                const int w = snd_pcm_wait(mOut, 250);
                mCycle.fetch_add(1, std::memory_order_seq_cst);
                if (mIn) capture();
                snd_pcm_sframes_t room = w < 0 ? w : snd_pcm_avail_update(mOut);
                bool ok = room >= 0;
                while (ok && room >= mPeriod) { ok = play(); room -= mPeriod; }
                snd_pcm_sframes_t d = 0;
                if (ok && snd_pcm_delay(mOut, &d) >= 0) mDelay.store((double)d, std::memory_order_relaxed);
                if (w == 0 && ++silent >= 4) break; // a second with no period: it stands still
                if (w > 0) silent = 0;
                if (ok) continue;
                const snd_pcm_state_t st = snd_pcm_state(mOut);
                if (st == SND_PCM_STATE_DISCONNECTED || room == -ENODEV) break; // unplugged
                mXruns.fetch_add(1, std::memory_order_relaxed);
                if (!start()) break;
            }
            mAlive.store(false, std::memory_order_release);
            for (auto &s : mWake) sem_post(&s);
        }

        int mIndex = -1, mRate = 48000, mPeriod = 256, mBuffer = 512, mOutCh = 2, mInCh = 2;
        Pcm mOutFmt = Pcm::S32, mInFmt = Pcm::S32;
        snd_pcm_t *mOut = nullptr, *mIn = nullptr;
        bool mLinked = false, mTaken = false;
        std::atomic<bool> mRealtime{false}, mRun{false}, mAlive{false};
        std::string mInErr;
        std::vector<float> mMix, mOne;
        std::vector<uint8_t> mRaw;
        std::mutex mStreamsMx;
        std::array<std::atomic<Stream *>, kStreams> mOuts{}, mIns{};
        std::array<Stream, kStreams> mOutKeep, mInKeep;
        std::array<sem_t, kStreams> mWake;
        std::atomic<unsigned> mCycle{0};
        std::atomic<double> mDelay{0};
        std::atomic<long long> mXruns{0};
        std::thread mThread;
    };

    // ── a stream to it ─────────────────────────────────────────────────────────────────────────

    AudioOutAlsa::AudioOutAlsa() = default;
    AudioOutAlsa::~AudioOutAlsa()
    {
        if (mCard) mCard->remove(true, mSlot);
    }

    bool AudioOutAlsa::open(const std::string &device, int rate, int channels, int bufferFrames, std::string &err)
    {
        int first = 0;
        mCard = AlsaCard::get(device, rate, bufferFrames, first, err);
        if (!mCard) return false;
        mChannels = std::clamp(channels, 1, 8);
        mRate = rate;
        // One block waits beside the card's own buffer: written while the card takes the one before
        mRing.reset(mChannels, std::max(bufferFrames, mCard->period()) * (mCard->isRealtime() ? 1 : 2));
        mXrunsAt = mCard->xruns();
        mSlot = mCard->add(true, {&mRing, nullptr, mChannels, 0});
        if (mSlot < 0) { err = "too many streams"; mCard.reset(); }
        return mSlot >= 0;
    }

    bool AudioOutAlsa::write(const float *interleaved, int frames)
    {
        if (!mCard) return false;
        if (!mAsked)
        {
            // what renders for the card is as urgent as the card's own thread, just under it — and its helpers with it
            mAsked = true;
            if (realtime(79)) solaris::WorkerPool::callerPriority() = 79;
        }
        for (int at = 0; at < frames;)
        {
            if (!mCard->alive())
            {
                // unplugged: the time still passes, so whoever renders does not run away with a core
                std::this_thread::sleep_for(std::chrono::microseconds((long long)(frames - at) * 1000000 / std::max(1, mRate)));
                return false;
            }
            const int n = std::min(frames - at, mRing.capacity() - mRing.filled());
            if (n <= 0) { mCard->wait(mSlot); continue; }
            mRing.write(interleaved + (size_t)at * (size_t)mChannels, n);
            at += n;
        }
        return true;
    }

    double AudioOutAlsa::latency() { return mCard ? (double)mRing.filled() / std::max(1, mRate) + mCard->playDelay() : 0.0; }
    long long AudioOutAlsa::xruns() const { return mCard ? mRing.xruns() + mCard->xruns() - mXrunsAt : 0; }

    AudioInAlsa::AudioInAlsa() = default;
    AudioInAlsa::~AudioInAlsa()
    {
        if (mCard) mCard->remove(false, mSlot);
    }

    bool AudioInAlsa::open(const std::string &device, int rate, int channels, int bufferFrames, std::string &err)
    {
        int first = 0;
        mCard = AlsaCard::get(device, rate, bufferFrames, first, err);
        if (!mCard) return false;
        if (!mCard->hears()) { err = "the sound card has no input"; mCard.reset(); return false; }
        mChannels = std::clamp(channels, 1, 2);
        mRate = rate;
        mRing.reset(mChannels, std::max(8 * std::max(bufferFrames, mCard->period()), 4096));
        mSlot = mCard->add(false, {&mRing, &mStamp, mChannels, first});
        if (mSlot < 0) { err = "too many streams"; mCard.reset(); }
        return mSlot >= 0;
    }

    int AudioInAlsa::read(float *interleaved, int frames)
    {
        const long long before = mRing.xruns();
        const int n = mRing.read(interleaved, frames);
        if (mRing.xruns() != before) mMissed.fetch_add(frames - n, std::memory_order_relaxed);
        return n;
    }

    bool AudioInAlsa::onClock() const { return mCard && mCard->plays(); }
    double AudioInAlsa::latency() { return mCard ? (double)(mRing.filled() + mCard->period()) / std::max(1, mRate) : 0.0; }
}
}
