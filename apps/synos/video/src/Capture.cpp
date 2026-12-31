#include "Capture.h"
#include "rt/Rt.h"
#include "svc/Paths.h"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace arstro
{
namespace video
{
    // ── capture ──────────────────────────────────────────────────────────────────────────────
    void Capture::start(std::shared_ptr<Source> source, std::function<void(std::string)> ended)
    {
        mThread = std::thread([this, ended = std::move(ended), src = std::move(source)] {
            rt::beginWork(rt::Role::Video, "capture");
            std::string error;
            if (src->start(error))
            {
                const auto pool = std::make_shared<FramePool>();
                uint64_t prev = 0;
                while (!mStop)
                {
                    std::shared_ptr<Frame> f;
                    const Grab g = src->grab(*pool, f, 100, error);
                    if (g == Grab::Gone) { if (error.empty()) error = "the source went away"; break; }
                    if (g == Grab::Nothing) continue;
                    if (mFrames++ && f->seq > prev + 1) mLost += f->seq - prev - 1;
                    prev = f->seq;
                    mLast = f->pts;
                    const FramePtr c = f;
                    for (const auto &s : sinks()) s->frame(c);
                }
                src->stop();
            }
            else if (error.empty()) error = "the source did not start";
            ended(error);
        });
    }
    std::vector<std::shared_ptr<FrameSink>> Capture::sinks() { std::lock_guard<std::mutex> hold(mLock); return mSinks; }
    void Capture::attach(const std::shared_ptr<FrameSink> &s) { std::lock_guard<std::mutex> hold(mLock); if (std::find(mSinks.begin(), mSinks.end(), s) == mSinks.end()) mSinks.push_back(s); }
    void Capture::detach(const std::shared_ptr<FrameSink> &s) { std::lock_guard<std::mutex> hold(mLock); mSinks.erase(std::remove(mSinks.begin(), mSinks.end(), s), mSinks.end()); }
    void Capture::sound(const uint8_t *data, size_t n, uint64_t pts) { for (const auto &s : sinks()) s->sound(data, n, pts); }

    // ── writers ──────────────────────────────────────────────────────────────────────────────
    namespace
    {
        class RawWriter : public TakeWriter
        {
        public:
            explicit RawWriter(std::unique_ptr<ArhWriter> w) : mFile(std::move(w)) {}
            bool video(const Frame &f, uint64_t pts, std::string &error) override { return mFile->video(f.data.data(), f.data.size(), pts, f.seq, error); }
            bool sound(const std::vector<uint8_t> &d, uint64_t pts, std::string &error) override
            {
                const uint64_t first = mSamples;
                mSamples += d.size() / 4;
                return mFile->audio(d.data(), d.size(), pts, first, error);
            }
            bool close(std::string &error) override
            {
                if (!mSamples) mFile->meta().set("audio", Json());  // a sound source that never gave any
                return mFile->finalize(error);
            }
            uint64_t frames() const override { return mFile->frames(); }
            uint64_t bytes() const override { return mFile->bytes(); }
        private:
            std::unique_ptr<ArhWriter> mFile;
            uint64_t mSamples = 0;
        };

        class CoderWriter : public TakeWriter
        {
        public:
            CoderWriter(const Child &c, const Layout &l, std::string planar, int fpsN, int fpsD, const AudioFormat &a)
                : mChild(c), mLayout(l), mPlanar(std::move(planar)), mPlanes(planarSize(mPlanar, l.width, l.height)), mMost((uint64_t)fpsN * 10 / (uint64_t)fpsD)
            {
                mTail.start(mChild.err);
                mChild.err = -1;
                if (a.present && mChild.extra >= 0)
                    mSoundThread = std::thread([this] {
                        rt::beginWork(rt::Role::Video, "sound");
                        for (;;)
                        {
                            std::vector<uint8_t> d;
                            {
                                std::unique_lock<std::mutex> hold(mLock);
                                mWake.wait(hold, [&] { return mSoundEnd || !mSound.empty(); });
                                if (mSound.empty()) break;
                                d = std::move(mSound.front());
                                mSound.pop_front();
                            }
                            if (!writeFull(mChild.extra, d.data(), d.size(), 30000)) break;
                        }
                        ::close(mChild.extra);
                        mChild.extra = -1;
                    });
            }
            ~CoderWriter() override { std::string ignored; if (mChild.pid > 0) { endChild(mChild.pid, true); close(ignored); } }
            bool video(const Frame &f, uint64_t, std::string &error) override
            {
                // a frame that was lost or dropped is the one before it again: the file keeps its time
                const uint64_t gap = mFrames && f.seq > mSeq + 1 ? std::min(f.seq - mSeq - 1, mMost) : 0;
                for (uint64_t i = 0; i < gap; ++i) if (!put(error)) return false;
                toPlanar(mLayout, f.data.data(), mPlanar, mPlanes.data());
                mSeq = f.seq;
                return put(error);
            }
            bool sound(const std::vector<uint8_t> &d, uint64_t, std::string &) override
            {
                if (!mSoundThread.joinable()) return true;
                { std::lock_guard<std::mutex> hold(mLock); if (mSound.size() < 3000) mSound.push_back(d); }
                mWake.notify_one();
                return true;
            }
            bool soundApart() const override { return true; }
            void lastSound() override
            {
                { std::lock_guard<std::mutex> hold(mLock); mSoundEnd = true; }
                mWake.notify_one();
            }
            bool close(std::string &error) override
            {
                if (mChild.pid <= 0) return true;
                if (mChild.in >= 0) ::close(mChild.in);
                mChild.in = -1;
                lastSound();
                int code = 0;
                const bool stuck = !waitChild(mChild.pid, 60000, code);
                if (stuck) endChild(mChild.pid, true);
                mChild.pid = -1;
                if (mSoundThread.joinable()) mSoundThread.join();
                mChild.closeAll();
                const std::string said = mTail.finish();
                if (!stuck && code == 0) return true;
                error = stuck ? "the coder stopped responding" : "the coder failed: " + (said.empty() ? exitText(code) : said + " (" + exitText(code) + ")");
                return false;
            }
            uint64_t frames() const override { return mFrames; }
        private:
            bool put(std::string &error)
            {
                if (!writeFull(mChild.in, mPlanes.data(), mPlanes.size(), 20000)) { error = "the coder takes no more pictures"; return false; }
                ++mFrames;
                return true;
            }
            Child mChild;
            Layout mLayout;
            std::string mPlanar;
            std::vector<uint8_t> mPlanes;
            const uint64_t mMost;
            uint64_t mFrames = 0, mSeq = 0;
            ErrorTail mTail;
            std::thread mSoundThread;
            std::mutex mLock;
            std::condition_variable mWake;
            std::deque<std::vector<uint8_t>> mSound;
            bool mSoundEnd = false;
        };
    }
    std::unique_ptr<TakeWriter> makeRawWriter(std::unique_ptr<ArhWriter> w) { return std::unique_ptr<TakeWriter>(new RawWriter(std::move(w))); }
    std::unique_ptr<TakeWriter> makeCoderWriter(const Child &c, const Layout &l, const std::string &planar, int fpsN, int fpsD, const AudioFormat &a)
    { return std::unique_ptr<TakeWriter>(new CoderWriter(c, l, planar, fpsN, fpsD, a)); }

    // ── recorder ─────────────────────────────────────────────────────────────────────────────
    Recorder::Recorder(size_t bufferBytes, std::function<void(FramePtr)> first, std::function<void()> done)
        : mFirst(std::move(first)), mDone(std::move(done)), mLimit(bufferBytes)
    {
        mThread = std::thread([this] { rt::beginWork(rt::Role::Video, "record"); run(); mDone(); });
    }
    Recorder::~Recorder() { finish(); join(); }
    static constexpr uint64_t kSoundPerSecond = 48000 * 4;
    static uint64_t soundAt(uint64_t ns) { return ns / 1000 * kSoundPerSecond / 1000000 & ~(uint64_t)3; }
    /** With mLock held. */
    void Recorder::put(std::vector<uint8_t> &&sound, uint64_t pts)
    {
        mSoundBytes += sound.size();
        std::string never;
        if (mWriter && mWriter->soundApart()) mWriter->sound(sound, pts, never);
        else mItems.push_back({nullptr, std::move(sound), pts});
    }
    void Recorder::frame(const FramePtr &f)
    {
        bool first = false;
        {
            std::lock_guard<std::mutex> hold(mLock);
            if (mEnd) return;
            if (!mStarted) { first = mStarted = true; mBase = f->pts; mBaseSeq = f->seq; }
            mPosition = (int64_t)(f->seq - mBaseSeq);
            if (!first && mQueued + f->data.size() > mLimit) { ++mDrops; return; }  // counted, never waited for
            mQueued += f->data.size();
            mItems.push_back({f, {}, f->pts - mBase});
            // a sound source that died or stalls: silence keeps the time, and a coder that waits for sound goes on
            const uint64_t due = soundAt(f->pts - std::min(f->pts, mBase));
            if (mBegun && mAudio.present && due > mSoundBytes + kSoundPerSecond)
            {
                const uint64_t missing = std::min<uint64_t>(due - mSoundBytes, 10 * kSoundPerSecond);
                put(std::vector<uint8_t>(missing, 0), mSoundBytes * 1000000 / kSoundPerSecond * 1000);
                mPadded = mSoundStarted = true;
            }
        }
        mWake.notify_one();
        if (first) mFirst(f);
    }
    void Recorder::sound(const uint8_t *data, size_t n, uint64_t pts)
    {
        {
            std::lock_guard<std::mutex> hold(mLock);
            if (mEnd || !mStarted || (mBegun && !mAudio.present)) return;
            std::vector<uint8_t> b;
            uint64_t at = pts > mBase ? pts - mBase : 0;
            if (!mSoundStarted)
            {
                // the sound shall start with the first picture: cut what is earlier, fill what is missing with silence
                if (pts < mBase)
                {
                    const size_t early = (size_t)soundAt(mBase - pts);
                    if (early >= n) return;
                    data += early; n -= early;
                }
                else b.assign((size_t)soundAt(std::min<uint64_t>(pts - mBase, 10000000000ull)), 0);
                mSoundStarted = true;
                at = 0;
            }
            else if (mPadded)
            {
                // it is back: what the silence already covers is left out
                const uint64_t place = soundAt(at);
                if (place + n <= mSoundBytes) return;
                if (place < mSoundBytes) { data += mSoundBytes - place; n -= (size_t)(mSoundBytes - place); }
                mPadded = false;
            }
            b.insert(b.end(), data, data + n);
            put(std::move(b), at);
        }
        mWake.notify_one();
    }
    void Recorder::begin(std::unique_ptr<TakeWriter> w, const AudioFormat &a, const std::string &error)
    {
        {
            std::lock_guard<std::mutex> hold(mLock);
            mWriter = std::move(w);
            mAudio = a;
            mBegun = true;
            if (!mWriter) { mEnd = true; if (mError.empty()) mError = error; }
            else if (mWriter->soundApart())
            {
                // what came before the coder was there
                std::string never;
                for (Item &i : mItems) if (!i.video && a.present) mWriter->sound(i.sound, i.pts, never);
                mItems.erase(std::remove_if(mItems.begin(), mItems.end(), [](const Item &i) { return !i.video; }), mItems.end());
                if (mEnd) mWriter->lastSound();
            }
        }
        mWake.notify_all();
    }
    void Recorder::finish(const std::string &error)
    {
        {
            std::lock_guard<std::mutex> hold(mLock);
            if (mEnd) return;
            mEnd = true;
            if (mWriter) mWriter->lastSound();
            if (mError.empty()) mError = error;
        }
        mWake.notify_all();
    }
    void Recorder::run()
    {
        std::unique_lock<std::mutex> hold(mLock);
        // frames that wait for a writer mean begin() is on its way, also when the end was asked for
        mWake.wait(hold, [&] { return mBegun || (mEnd && !mStarted); });
        if (!mWriter) { mItems.clear(); return; }
        for (;;)
        {
            mWake.wait(hold, [&] { return mEnd || !mItems.empty(); });
            if (mItems.empty()) break;
            Item i = std::move(mItems.front());
            mItems.pop_front();
            hold.unlock();
            std::string error;
            bool ok = true;
            if (i.video)
            {
                ok = mWriter->video(*i.video, i.pts, error);
                if (ok) mWritten = mWriter->frames();
                mBytes = mWriter->bytes();
                mQueued -= i.video->data.size();
            }
            else if (mAudio.present) ok = mWriter->sound(i.sound, i.pts, error);
            i = Item();
            hold.lock();
            if (!ok)
            {
                if (mError.empty()) mError = error;
                mEnd = true;
                mItems.clear();
                break;
            }
        }
        hold.unlock();
        std::string error;
        const bool ok = mWriter->close(error);
        mWritten = mWriter->frames();
        hold.lock();
        // the coder's own words say more than "it takes no more"
        if (!ok) mError = mError.empty() || mError == "the coder takes no more pictures" ? error : mError + "; " + error;
    }
    Recorder::Outcome Recorder::outcome() { std::lock_guard<std::mutex> hold(mLock); return {mError, mWritten, mDrops}; }

    // ── preview ──────────────────────────────────────────────────────────────────────────────
    Preview::~Preview()
    {
        stop();
        if (mPage) ::munmap(mPage, kPreviewBytes);
        if (mFd >= 0) ::close(mFd);
    }
    bool Preview::open(const std::string &path, std::string &error)
    {
        if (path.empty()) return true;
        const auto failed = [&](int fd) { error = "no shared preview, " + path + ": " + std::strerror(errno); if (fd >= 0) ::close(fd); return false; };
        int fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
        if (fd < 0) return failed(-1);
        struct stat st{};
        if (::fstat(fd, &st) != 0) return failed(fd);
        if (st.st_size != 0 && (size_t)st.st_size != kPreviewBytes)  // another version's: a new file, so its readers are not cut
        {
            ::close(fd);
            ::unlink(path.c_str());
            fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
            if (fd < 0) return failed(-1);
        }
        if (::ftruncate(fd, (off_t)kPreviewBytes) != 0) return failed(fd);
        // real pages for the header: a full tmpfs must be an error here and not a SIGBUS later
        if ((errno = ::posix_fallocate(fd, 0, (off_t)kPreviewHeaderBytes)) != 0) return failed(fd);
        void *m = ::mmap(nullptr, kPreviewBytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (m == MAP_FAILED) return failed(fd);
        mFd = fd;
        mPage = static_cast<PreviewHeader *>(m);
        mPage->headerBytes = kPreviewHeaderBytes;
        mPage->slotBytes = kPreviewSlotBytes;
        mPage->slots = kPreviewSlots;
        mPage->format = 1;
        for (PreviewSlot &s : mPage->slot) if (s.seq & 1) ++s.seq;  // a write that a crash cut off
        if (mPage->scopeSeq & 1) ++mPage->scopeSeq;
        std::memcpy(mPage->magic, "SYNOSPV1", 8);
        mPage->service.store((uint32_t)::getpid(), std::memory_order_release);
        return true;
    }
    void Preview::start(std::function<void()> shown)
    {
        mOnShown = std::move(shown);
        mStop = false;
        mThread = std::thread([this] { rt::beginWork(rt::Role::Video, "preview"); run(); });
    }
    void Preview::stop()
    {
        { std::lock_guard<std::mutex> hold(mLock); mStop = true; }
        mWake.notify_all();
        if (mThread.joinable()) mThread.join();
        if (mPage) mPage->service.store(0, std::memory_order_release);
    }
    void Preview::set(const PreviewPlan &p)
    {
        const auto look = [](const PreviewPlan &q) { return q.look ? q.look->plan() : LookPlan(); };
        std::lock_guard<std::mutex> hold(mLock);
        if (p.width != mPlan.width || p.zebra != mPlan.zebra || p.overlay != mPlan.overlay || !(look(p) == look(mPlan))) ++mPlans;
        mPlan = p;
    }
    uint64_t Preview::viewer() const { return mPage ? mPage->viewer.load(std::memory_order_acquire) : 0; }
    std::shared_ptr<const Picture> Preview::latest(bool fresh) { std::lock_guard<std::mutex> hold(mLock); return fresh && mShownPlan != mPlans ? nullptr : mShown; }
    Analysis Preview::analysis() { std::lock_guard<std::mutex> hold(mLock); return mAnalysis; }
    void Preview::soundPeak(const float peak[2]) { mPeak[0] = peak[0]; mPeak[1] = peak[1]; }
    void Preview::frame(const FramePtr &f)
    {
        {
            std::lock_guard<std::mutex> hold(mLock);
            const uint64_t step = (uint64_t)(1e9 / std::max(1.0, mPlan.fps));
            if (f->pts + step / 4 < mDue && mDue < f->pts + 2 * step) return;
            mDue = std::max(mDue + step, f->pts);
            mNext = f;  // one that was not shown in time is replaced, never queued
        }
        mWake.notify_one();
    }
    void Preview::show(const FramePtr &f)
    {
        { std::lock_guard<std::mutex> hold(mLock); mDue = 0; mNext = f; }
        mWake.notify_one();
    }
    void Preview::run()
    {
        uint64_t analysed = 0;
        for (;;)
        {
            FramePtr f;
            PreviewPlan plan;
            unsigned number = 0;
            {
                std::unique_lock<std::mutex> hold(mLock);
                mWake.wait(hold, [&] { return mStop || mNext; });
                if (mStop) return;
                f.swap(mNext);
                plan = mPlan;
                number = mPlans;
            }
            const Layout &l = *f->layout;
            auto signal = std::make_shared<Picture>();
            const int most = (int)((int64_t)kPreviewMaxHeight * l.width / l.height);  // a tall picture
            toPicture(l, f->data.data(), std::min(plan.width, most), *signal);
            signal->seq = f->seq;
            signal->pts = f->pts;
            f.reset();
            if (signal->pts - analysed > 240000000ull)
            {
                analysed = signal->pts;
                Analysis a;
                analyze(*signal, plan.zebra, a);
                publishScopes(a);
                std::lock_guard<std::mutex> hold(mLock);
                mAnalysis = a;
            }
            std::shared_ptr<Picture> shown = signal;
            const bool look = plan.look && !plan.look->plan().plain();
            if (look || plan.overlay != Overlay::Off)
            {
                shown = std::make_shared<Picture>(*signal);
                if (look) plan.look->apply(*shown);
                drawOverlay(plan.overlay, *signal, plan.zebra, signal->seq, *shown);
            }
            publish(*shown);
            { std::lock_guard<std::mutex> hold(mLock); mShown = shown; mShownPlan = number; }
            if (mOnShown) mOnShown();
        }
    }
    bool Preview::publish(const Picture &p)
    {
        if (!mPage || p.bgra.size() > kPreviewSlotBytes) return false;
        const uint64_t n = mPage->latest.load(std::memory_order_relaxed) + 1;
        PreviewSlot &s = mPage->slot[n % kPreviewSlots];
        uint8_t *to = reinterpret_cast<uint8_t *>(mPage) + kPreviewHeaderBytes + (size_t)(n % kPreviewSlots) * kPreviewSlotBytes;
        if (p.bgra.size() > mReserved)
        {
            // real pages first: on a full tmpfs this is an error, a store into a hole would be a SIGBUS
            for (int i = 0; i < kPreviewSlots; ++i)
                if (::posix_fallocate(mFd, (off_t)(kPreviewHeaderBytes + (size_t)i * kPreviewSlotBytes), (off_t)p.bgra.size()) != 0) return false;
            mReserved = p.bgra.size();
        }
        s.seq.fetch_add(1, std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
        s.width = (uint32_t)p.width; s.height = (uint32_t)p.height; s.stride = (uint32_t)p.width * 4;
        s.frame = n; s.captured = p.seq; s.pts = p.pts;
        std::memcpy(to, p.bgra.data(), p.bgra.size());
        s.seq.fetch_add(1, std::memory_order_release);
        mPage->latest.store(n, std::memory_order_release);
        return true;
    }
    void Preview::publishScopes(const Analysis &a)
    {
        if (!mPage) return;
        mPage->scopeSeq.fetch_add(1, std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
        mPage->mean = a.mean; mPage->black = a.black; mPage->white = a.white; mPage->zebra = a.zebra;
        std::memcpy(mPage->bands, a.bands, sizeof a.bands);
        mPage->focus = a.focus; mPage->peaking = a.peaking;
        mPage->audioPeak[0] = mPeak[0]; mPage->audioPeak[1] = mPeak[1];
        std::memcpy(mPage->hist, a.hist, sizeof a.hist);
        std::memcpy(mPage->wave, a.wave, sizeof a.wave);
        mPage->scopeSeq.fetch_add(1, std::memory_order_release);
    }
}
}
