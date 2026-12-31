/*
 *  synos-video — Capture: one running source and everything that hangs on it (R-VIDEO-3, R-VIDEO-4).
 *
 *  THREADS. The capture thread takes a frame from the source and hands the same reference-counted frame
 *  to every sink. A sink must not wait: it queues or drops. Each recorder and the preview has a thread
 *  of its own. Everything else happens on the service's thread; the hooks below are called on others
 *  and must only post.
 */
#pragma once
#include "Arh.h"
#include "Coders.h"
#include "Look.h"
#include "Monitor.h"
#include "Source.h"
#include "Timecode.h"
#include <condition_variable>
#include <deque>
#include <thread>

namespace arstro
{
namespace video
{
    struct FrameSink
    {
        virtual ~FrameSink() = default;
        virtual void frame(const FramePtr &f) = 0;                                    // capture thread
        virtual void sound(const uint8_t *, size_t, uint64_t /*pts*/) {}              // sound thread
    };

    class Capture
    {
    public:
        ~Capture() { requestStop(); join(); }
        /** `ended` is called once, from the capture thread, with "" or why the source went away. */
        void start(std::shared_ptr<Source> source, std::function<void(std::string)> ended);
        void requestStop() { mStop = true; }
        bool stopping() const { return mStop; }
        void join() { if (mThread.joinable()) mThread.join(); }
        void attach(const std::shared_ptr<FrameSink> &s);
        void detach(const std::shared_ptr<FrameSink> &s);
        void sound(const uint8_t *data, size_t n, uint64_t pts);
        /** CLOCK_MONOTONIC of the last frame, 0 before the first. */
        uint64_t lastFrame() const { return mLast; }
        uint64_t frames() const { return mFrames; }
        uint64_t lost() const { return mLost; }   // gaps in the source's own counter

    private:
        std::vector<std::shared_ptr<FrameSink>> sinks();
        std::thread mThread;
        std::atomic<bool> mStop{false};
        std::atomic<uint64_t> mLast{0}, mFrames{0}, mLost{0};
        std::mutex mLock;
        std::vector<std::shared_ptr<FrameSink>> mSinks;
    };

    // ── recording ────────────────────────────────────────────────────────────────────────────
    /** Where a recorder's frames end up. Used by the recorder's thread only. */
    struct TakeWriter
    {
        virtual ~TakeWriter() = default;
        virtual bool video(const Frame &f, uint64_t pts, std::string &error) = 0;
        virtual bool sound(const std::vector<uint8_t> &data, uint64_t pts, std::string &error) = 0;
        /** A coder reads its two inputs in an order of its own: while it wants sound it takes no picture. So sound
         *  must never queue behind a picture: sound() then only hands over, on any thread, and lastSound() ends it. */
        virtual bool soundApart() const { return false; }
        virtual void lastSound() {}
        virtual bool close(std::string &error) = 0;
        virtual uint64_t frames() const = 0;
        virtual uint64_t bytes() const { return 0; }
    };
    std::unique_ptr<TakeWriter> makeRawWriter(std::unique_ptr<ArhWriter> opened);
    /** A running coder. Must be spawned by the service's thread; the writer ends it. */
    std::unique_ptr<TakeWriter> makeCoderWriter(const Child &c, const Layout &l, const std::string &planar, int fpsN, int fpsD, const AudioFormat &a);

    class Recorder : public FrameSink
    {
    public:
        struct Outcome { std::string error; uint64_t frames = 0, drops = 0; };
        /** `first`: a first frame is waiting: answer with begin(). `done`: everything is written and closed. */
        Recorder(size_t bufferBytes, std::function<void(FramePtr)> first, std::function<void()> done);
        ~Recorder() override;
        void frame(const FramePtr &f) override;
        void sound(const uint8_t *data, size_t n, uint64_t pts) override;
        /** Null: it could not be opened, for the reason given. */
        void begin(std::unique_ptr<TakeWriter> w, const AudioFormat &a, const std::string &error = "");
        /** Take no more; write what is queued; then done(). */
        void finish(const std::string &error = "");
        void join() { if (mThread.joinable()) mThread.join(); }
        Outcome outcome();                          // after done()
        uint64_t written() const { return mWritten; }
        uint64_t drops() const { return mDrops; }
        uint64_t bytes() const { return mBytes; }
        /** Frames of the take up to now, dropped ones included: the position a marker gets. */
        int64_t position() const { return mPosition; }
        double fill() const { return mLimit ? (double)mQueued / (double)mLimit : 0; }

    private:
        struct Item { FramePtr video; std::vector<uint8_t> sound; uint64_t pts = 0; };
        void run();
        std::function<void(FramePtr)> mFirst;
        std::function<void()> mDone;
        std::thread mThread;
        std::mutex mLock;
        std::condition_variable mWake;
        std::deque<Item> mItems;
        std::unique_ptr<TakeWriter> mWriter;
        AudioFormat mAudio;
        void put(std::vector<uint8_t> &&sound, uint64_t pts);
        bool mBegun = false, mEnd = false, mStarted = false, mSoundStarted = false, mPadded = false;
        uint64_t mSoundBytes = 0;
        uint64_t mBase = 0, mBaseSeq = 0;
        std::string mError;
        const size_t mLimit;
        std::atomic<size_t> mQueued{0};
        std::atomic<uint64_t> mWritten{0}, mDrops{0}, mBytes{0};
        std::atomic<int64_t> mPosition{0};
    };

    /** The next frame, once. */
    class OneShot : public FrameSink
    {
    public:
        explicit OneShot(std::function<void(FramePtr)> f) : mTake(std::move(f)) {}
        void frame(const FramePtr &f) override { if (!mTaken.exchange(true)) mTake(f); }
    private:
        std::function<void(FramePtr)> mTake;
        std::atomic<bool> mTaken{false};
    };

    // ── preview ──────────────────────────────────────────────────────────────────────────────
    struct PreviewPlan
    {
        int width = 960;
        double fps = 30, zebra = 95;
        Overlay overlay = Overlay::Off;
        std::shared_ptr<const Look> look;
    };
    class Preview : public FrameSink
    {
    public:
        ~Preview() override;
        /** Make or take over the shared page; "" keeps the preview inside the process. */
        bool open(const std::string &path, std::string &error);
        void start(std::function<void()> shown);
        void stop();
        void set(const PreviewPlan &p);
        void frame(const FramePtr &f) override;
        /** This one, however short ago the last one was. */
        void show(const FramePtr &f);
        void soundPeak(const float peak[2]);
        /** The picture on show, or null. `fresh`: null also when it was made before the last change of the plan. */
        std::shared_ptr<const Picture> latest(bool fresh = false);
        Analysis analysis();
        /** CLOCK_MONOTONIC a viewer last asked for frames. */
        uint64_t viewer() const;

    private:
        void run();
        bool publish(const Picture &p);
        void publishScopes(const Analysis &a);
        PreviewHeader *mPage = nullptr;
        int mFd = -1;
        size_t mReserved = 0;
        std::thread mThread;
        std::mutex mLock;
        std::condition_variable mWake;
        FramePtr mNext;
        PreviewPlan mPlan;
        unsigned mPlans = 0, mShownPlan = 0;  // counts the changes of mPlan
        bool mStop = false;
        uint64_t mDue = 0;                   // capture thread only
        std::shared_ptr<const Picture> mShown;
        Analysis mAnalysis;
        std::function<void()> mOnShown;
        std::atomic<float> mPeak[2] = {{-120}, {-120}};
    };
}
}
