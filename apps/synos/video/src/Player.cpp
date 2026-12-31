#include "Player.h"
#include "Source.h"
#include "Worker.h"
#include "synosvideo/Preview.h"
#include <cerrno>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

namespace arstro
{
namespace video
{
    static constexpr int kIdle = 20000;           // ms a decoder may take for one picture
    static constexpr int kRate = 48000, kBlock = 960, kBytes = 4;  // the sound: 20 ms of 16 bit stereo at a time
    static constexpr double kLead = 0.12;         // s between a sample leaving here and being heard
    static constexpr double kLate = 0.5;          // s behind the clock: the machine is too slow for every picture

    const char *playStateName(PlayState s)
    {
        static const char *const names[] = {"loading", "playing", "paused", "ended", "failed"};
        return names[(int)s];
    }
    static std::string seconds(double s) { char b[32]; std::snprintf(b, sizeof b, "%.6f", s); return b; }

    /** The index of a raw file: where each picture stands and when it was taken. A file with none is walked. */
    static bool rawIndex(const std::string &file, ArhInfo &info, std::vector<std::pair<uint64_t, uint64_t>> &index, std::string &error)
    {
        ArhReader r;
        if (!r.open(file, false, error)) return false;
        info = r.info();
        if (!info.finalized || !readArhIndex(file, info, index))
        {
            ArhChunk c;
            index.clear();
            while (r.next(c)) if (c.video) index.push_back({c.offset - 32, c.pts});
        }
        if (index.empty()) error = "the raw has no frames";
        return !index.empty();
    }

    namespace
    {
        class RawPictures : public PlaySource
        {
        public:
            explicit RawPictures(const PlayPlan &p) : mPlan(p) {}
            ~RawPictures() override { if (mFd >= 0) ::close(mFd); }
            bool open(int64_t, int, std::string &error) override
            {
                if (mFd >= 0) return true;
                ArhInfo info;
                if (!rawIndex(mPlan.file, info, mIndex, error)) return false;
                mFd = ::open(mPlan.file.c_str(), O_RDONLY | O_CLOEXEC);
                if (mFd < 0) { error = mPlan.file + ": " + std::strerror(errno); return false; }
                mLayout = std::make_shared<Layout>(info.layout);
                return true;
            }
            bool next(int64_t n, std::shared_ptr<Frame> &f, int64_t &number, std::string &error) override
            {
                if (n >= (int64_t)frames()) return false;
                // a gap in the source's counter shows the picture before it, as the coded copies do
                const auto at = (uint64_t)(((double)n + 0.5) / mPlan.fps() * 1e9) + mIndex[0].second;
                auto i = std::upper_bound(mIndex.begin(), mIndex.end(), at, [](uint64_t t, const auto &e) { return t < e.second; });
                if (i != mIndex.begin()) --i;
                f = mPool->take(mLayout);
                for (size_t got = 0; got < mLayout->size;)
                {
                    const ssize_t k = ::pread(mFd, f->data.data() + got, mLayout->size - got, (off_t)(i->first + 32 + got));
                    if (k < 0 && errno == EINTR) continue;
                    if (k <= 0) { error = "cannot read " + mPlan.file; return false; }
                    got += (size_t)k;
                }
                number = n;
                return true;
            }
            bool jumps() const override { return true; }
            uint64_t frames() const override { return mIndex.empty() ? 0 : (uint64_t)std::llround((double)(mIndex.back().second - mIndex[0].second) / 1e9 * mPlan.fps()) + 1; }

        private:
            const PlayPlan mPlan;
            int mFd = -1;
            std::vector<std::pair<uint64_t, uint64_t>> mIndex;
            std::shared_ptr<const Layout> mLayout;
            std::shared_ptr<FramePool> mPool = std::make_shared<FramePool>();
        };

        /** As readFull(), and it ends at once when nobody waits for it any more. */
        ssize_t readUnless(const std::atomic<bool> &stop, int fd, uint8_t *to, size_t n, int idleMs)
        {
            size_t got = 0;
            for (int idle = 0; got < n && !stop;)
            {
                pollfd p{fd, POLLIN, 0};
                const int k = ::poll(&p, 1, 50);
                if (k == 0) { if ((idle += 50) >= idleMs) return -1; continue; }
                const ssize_t b = k > 0 ? ::read(fd, to + got, n - got) : -1;
                if (b < 0 && errno == EINTR) continue;
                if (b <= 0) break;
                got += (size_t)b;
                idle = 0;
            }
            return (ssize_t)got;
        }
        /** A helper that writes to us. */
        struct Reader
        {
            Child c;
            std::unique_ptr<ErrorTail> tail;
            bool group = false;
            ~Reader() { end(); }
            bool start(const Argv &a, bool together, std::string &error)
            {
                end();
                SpawnPlan p;
                p.out = p.err = true;
                group = p.group = together;
                if (!spawn(a, p, c, error)) return false;
                tail = std::make_unique<ErrorTail>();
                tail->start(c.err);
                c.err = -1;
                return true;
            }
            void end()
            {
                if (c.pid > 0) endChild(c.pid, group);
                c.pid = -1;
                c.closeAll();
                tail.reset();
            }
            /** After the last byte: "" when it ended well. */
            std::string why()
            {
                int code = 0;
                if (c.pid <= 0 || !waitChild(c.pid, 2000, code)) return "the decoder stopped responding";
                c.pid = -1;
                const std::string said = tail->finish();
                return code == 0 ? "" : said.empty() ? "the decoder failed: " + exitText(code) : said;
            }
        };

        class CodedPictures : public PlaySource
        {
        public:
            CodedPictures(const PlayPlan &p, const std::atomic<bool> &stop) : mPlan(p), mEnd(stop)
            {
                int w = 0, h = 0;
                pictureSize(p.width, p.height, std::min(p.show, (int)((int64_t)kPreviewMaxHeight * p.width / std::max(1, p.height))), w, h);
                w = std::max(2, w & ~1);
                h = std::max(2, h & ~1);
                Layout l = tightLayout(p.rgb ? Pix::BGR : Pix::NV12, w, h);
                l.full = p.full;
                l.bt709 = p.bt709;
                mLayout = std::make_shared<Layout>(l);
            }
            bool open(int64_t n, int step, std::string &error) override
            {
                const std::string ff = tool("ffmpeg"), from = seconds(std::max(0.0, ((double)n - 0.5) / mPlan.fps()));
                Argv out = {"-map", "0:v:0", "-an", "-sn", "-dn"};
                for (const std::string &s : keepFrames()) out.push_back(s);
                out.insert(out.end(), {"-vf", "scale=" + std::to_string(mLayout->width) + ":" + std::to_string(mLayout->height) + ":flags=fast_bilinear", "-pix_fmt", mPlan.rgb ? "bgr24" : "nv12", "-f", "rawvideo", "pipe:1"});
                Argv a;
                if (step > 1)  // the first one copies every n-th coded picture, the second decodes what is left
                {
                    a = {"/bin/sh", "-c",
                         "ff=$1 from=$2 file=$3 drop=$4; shift 4; \"$ff\" -v error -nostdin -ss \"$from\" -i \"$file\" -map 0:v:0 -c copy -copypriorss 0 -bsf:v \"$drop\" -f nut pipe:1 2>/dev/null | \"$ff\" -v error -nostdin -threads 0 -f nut -i pipe:0 \"$@\"",
                         "sh", ff, from, mPlan.file, "noise=drop=mod(n\\," + std::to_string(step) + ")"};
                }
                else
                {
                    a = {ff, "-v", "error", "-nostdin", "-threads", "0"};
                    if (n > 0) a.insert(a.end(), {"-ss", from});
                    a.insert(a.end(), {"-i", mPlan.file});
                }
                a.insert(a.end(), out.begin(), out.end());
                mNext = n;
                mStep = step;
                return mHelper.start(a, step > 1, error);
            }
            bool next(int64_t, std::shared_ptr<Frame> &f, int64_t &number, std::string &error) override
            {
                f = mPool->take(mLayout);
                const ssize_t k = readUnless(mEnd, mHelper.c.out, f->data.data(), mLayout->size, kIdle);
                if (mEnd) return false;
                if (k != (ssize_t)mLayout->size)
                {
                    error = k < 0 ? "the decoder stopped responding" : mHelper.why();
                    return false;
                }
                number = mNext;
                mNext += mStep;
                return true;
            }
            bool jumps() const override { return false; }
            uint64_t frames() const override { return 0; }

        private:
            const PlayPlan mPlan;
            const std::atomic<bool> &mEnd;
            std::shared_ptr<const Layout> mLayout;
            std::shared_ptr<FramePool> mPool = std::make_shared<FramePool>();
            Reader mHelper;
            int64_t mNext = 0;
            int mStep = 1;
        };

        /** The sound of the file as 16 bit stereo at 48 kHz, from any sample on. */
        class SoundIn
        {
        public:
            SoundIn(const PlayPlan &p, const std::atomic<bool> &stop) : mPlan(p), mEnd(stop) {}
            ~SoundIn() { if (mFd >= 0) ::close(mFd); }
            /** False: there is none, `error` says why when it should be there. `at` is the sample it really begins with. */
            bool open(int64_t sample, int64_t &at, std::string &error)
            {
                mLeft.clear();
                at = sample;
                if (mPlan.kind == "raw") return openRaw(sample, at, error);
                return mHelper.start({tool("ffmpeg"), "-v", "error", "-nostdin", "-ss", seconds((double)sample / kRate), "-i", mPlan.file, "-map", "0:a:0", "-vn", "-f", "s16le", "-ar", "48000", "-ac", "2", "pipe:1"}, false, error);
            }
            /** Whole samples; fewer than asked for only at the end. */
            size_t read(uint8_t *to, size_t bytes)
            {
                if (mPlan.kind != "raw") { const ssize_t k = readUnless(mEnd, mHelper.c.out, to, bytes, 3000); return k <= 0 ? 0 : (size_t)k / kBytes * kBytes; }
                size_t got = 0;
                while (got < bytes)
                {
                    if (mLeft.empty() && !chunk()) break;
                    const size_t k = std::min(bytes - got, mLeft.size());
                    std::memcpy(to + got, mLeft.data(), k);
                    mLeft.erase(mLeft.begin(), mLeft.begin() + (ptrdiff_t)k);
                    got += k;
                }
                return got;
            }

        private:
            bool openRaw(int64_t sample, int64_t &at, std::string &error)
            {
                if (mFd < 0)
                {
                    if (!rawIndex(mPlan.file, mInfo, mIndex, error)) return false;
                    if (!mInfo.audio.present) return false;
                    if (mInfo.audio.format != "S16LE" || mInfo.audio.rate != kRate || mInfo.audio.channels != 2) { error = "its sound is " + mInfo.audio.format + " at " + std::to_string(mInfo.audio.rate) + " Hz, only S16LE stereo at 48000 Hz can be played"; return false; }
                    mFd = ::open(mPlan.file.c_str(), O_RDONLY | O_CLOEXEC);
                    if (mFd < 0) { error = std::strerror(errno); return false; }
                }
                // sound stands near its picture; a second earlier is before it for certain
                const double from = std::max(0.0, (double)sample / kRate - 1.0);
                const uint64_t first = mIndex[0].second, t = first + (uint64_t)(from * 1e9);
                auto i = std::upper_bound(mIndex.begin(), mIndex.end(), t, [](uint64_t v, const auto &e) { return v < e.second; });
                if (i != mIndex.begin()) --i;
                mPos = i == mIndex.begin() ? 4096 : i->first;
                while (chunk())
                {
                    const int64_t begin = std::llround(((double)mPts - (double)first) / 1e9 * kRate), end = begin + (int64_t)(mLeft.size() / kBytes);
                    if (end <= sample) { mLeft.clear(); continue; }
                    if (begin < sample) mLeft.erase(mLeft.begin(), mLeft.begin() + (ptrdiff_t)((sample - begin) * kBytes));
                    at = std::max(begin, sample);
                    return true;
                }
                return false;
            }
            bool chunk()
            {
                ArhChunk c;
                while (readArhChunk(mFd, mInfo, mPos, c))
                {
                    mPos = c.offset + c.size;
                    if (c.video) continue;
                    mLeft.resize(c.size / kBytes * kBytes);
                    mPts = c.pts;
                    return ::pread(mFd, mLeft.data(), mLeft.size(), (off_t)c.offset) == (ssize_t)mLeft.size();
                }
                return false;
            }
            const PlayPlan mPlan;
            const std::atomic<bool> &mEnd;
            Reader mHelper;
            int mFd = -1;
            ArhInfo mInfo;
            std::vector<std::pair<uint64_t, uint64_t>> mIndex;
            std::vector<uint8_t> mLeft;
            uint64_t mPos = 4096, mPts = 0;
        };

        /** The loudspeakers: a helper that takes samples. It is fed all the time, silence too, so its delay stays the same. */
        class SoundOut
        {
        public:
            ~SoundOut() { end(); }
            /** False when no way out works; reason() says why. */
            bool put(const uint8_t *block, size_t bytes)
            {
                int code = 0;
                if (mChild.pid > 0 && waitChild(mChild.pid, 0, code))
                {
                    mChild.pid = -1;
                    mReason = mTail->finish();
                    if (mReason.empty()) mReason = "the sound output ended: " + exitText(code);
                    end();
                    // one that worked for a while (the sound server went) is tried from the start again
                    mWay = monotonicNs() - mSince > 3000000000ull ? 0 : mWay + 1;
                }
                if (mChild.pid <= 0 && !start()) return false;
                // a full pipe means the other side is behind: this block is left out, not queued. A block is one atomic write.
                (void)!::write(mChild.in, block, bytes);
                return true;
            }
            const std::string &reason() const { return mReason; }

        private:
            bool start()
            {
                for (; mWay < 2; ++mWay)
                {
                    Argv a = {tool("ffmpeg"), "-v", "error", "-nostdin", "-probesize", "32", "-analyzeduration", "0", "-fflags", "nobuffer", "-f", "s16le", "-ar", "48000", "-ac", "2", "-i", "pipe:0", "-flush_packets", "1"};
                    if (mWay == 0) a.insert(a.end(), {"-f", "pulse", "-name", "synos", "-stream_name", "Playback", "-buffer_duration", "80", "default"});
                    else a.insert(a.end(), {"-f", "alsa", "default"});
                    SpawnPlan p;
                    p.in = p.err = true;
                    if (!spawn(a, p, mChild, mReason)) continue;
                    ::fcntl(mChild.in, F_SETPIPE_SZ, 16384);
                    ::fcntl(mChild.in, F_SETFL, ::fcntl(mChild.in, F_GETFL) | O_NONBLOCK);
                    mTail = std::make_unique<ErrorTail>();
                    mTail->start(mChild.err);
                    mChild.err = -1;
                    mSince = monotonicNs();
                    return true;
                }
                return false;
            }
            void end()
            {
                if (mChild.pid > 0) endChild(mChild.pid, false);
                mChild.pid = -1;
                mChild.closeAll();
                mTail.reset();
            }
            Child mChild;
            std::unique_ptr<ErrorTail> mTail;
            int mWay = 0;
            uint64_t mSince = 0;
            std::string mReason;
        };
    }

    Player::Player(PlayPlan plan, std::shared_ptr<Preview> preview, std::function<void()> changed)
        : mPlan(std::move(plan)), mPreview(std::move(preview)), mChanged(std::move(changed)), mFrames(std::max<uint64_t>(1, mPlan.frames))
    {
        mPictures = std::thread([this] { pictures(); });
        if (mPlan.sound) mSound = std::thread([this] { sound(); });
    }
    Player::~Player()
    {
        { std::lock_guard<std::mutex> hold(mLock); mStop = true; }
        mWake.notify_all();
        mPictures.join();
        if (mSound.joinable()) mSound.join();
    }

    void Player::play()
    {
        {
            std::lock_guard<std::mutex> hold(mLock);
            if (mState == PlayState::Failed) return;
            mWant = true;
            if (mState == PlayState::Ended && mSeek < 0) mSeek = 0;
            else if (mState == PlayState::Paused) { mState = PlayState::Playing; mAnchor = (double)mFrame; mAnchorNs = monotonicNs(); ++mTurn; }
        }
        mWake.notify_all();
        mChanged();
    }
    void Player::pause()
    {
        {
            std::lock_guard<std::mutex> hold(mLock);
            mWant = false;
            if (mState == PlayState::Playing) mState = PlayState::Paused;
        }
        mWake.notify_all();
        mChanged();
    }
    void Player::seek(int64_t frame)
    {
        {
            std::lock_guard<std::mutex> hold(mLock);
            if (mState == PlayState::Failed) return;
            mSeek = std::clamp<int64_t>(frame, 0, (int64_t)mFrames - 1);
        }
        mWake.notify_all();
    }
    PlayState Player::state() const { std::lock_guard<std::mutex> hold(mLock); return mState; }
    int64_t Player::frame() const { std::lock_guard<std::mutex> hold(mLock); return mSeek >= 0 ? mSeek : mFrame; }
    uint64_t Player::frames() const { std::lock_guard<std::mutex> hold(mLock); return mFrames; }
    int Player::step() const { std::lock_guard<std::mutex> hold(mLock); return mStep; }
    bool Player::slow() const { std::lock_guard<std::mutex> hold(mLock); return mSlow; }
    std::string Player::error() const { std::lock_guard<std::mutex> hold(mLock); return mError; }
    std::string Player::soundReason() const { std::lock_guard<std::mutex> hold(mLock); return mSoundReason; }
    double Player::clock(uint64_t now) const { return mAnchor + ((double)now - (double)mAnchorNs) / 1e9 * mPlan.fps(); }

    void Player::show(const std::shared_ptr<Frame> &f, int64_t number, bool always)
    {
        f->seq = (uint64_t)number;
        f->pts = monotonicNs();
        if (always) mPreview->show(f); else mPreview->frame(f);
    }

    void Player::pictures()
    {
        std::unique_ptr<PlaySource> src;
        if (mPlan.kind == "raw") src = std::make_unique<RawPictures>(mPlan); else src = std::make_unique<CodedPictures>(mPlan, mStop);
        int64_t last = -1;            // what the source gave last; -1: it is not open
        int open = 1;                 // the step it was opened with
        uint64_t openedNs = 0;
        int64_t given = 0;            // pictures since it was opened
        const auto fail = [&](const std::string &why) { mError = why; mState = PlayState::Failed; };

        std::unique_lock<std::mutex> hold(mLock);
        for (;;)
        {
            mWake.wait(hold, [&] { return mStop || mSeek >= 0 || mState == PlayState::Playing; });
            if (mStop) return;

            if (mSeek >= 0)  // to that picture, and show it whatever the clock says
            {
                const int64_t wish = mSeek;
                int64_t want = wish;
                const int step = mWant ? mStep : 1;
                mBusy = true;
                hold.unlock();
                std::shared_ptr<Frame> f;
                std::string error;
                int64_t number = -1;
                bool ok = false;
                if (!src->jumps() && last >= 0 && open == 1 && step == 1 && want > last && want - last <= 15)  // near: read on
                    while (number < want && src->next(want, f, number, error)) ok = number == want;
                for (int64_t back = 1; !ok; back *= 2)
                {
                    error.clear();
                    openedNs = monotonicNs();
                    given = 0;
                    open = step;
                    if (!src->open(want, step, error)) break;
                    if (src->frames()) want = std::min(want, (int64_t)src->frames() - 1);
                    ok = src->next(want, f, number, error);
                    if (ok || !error.empty() || want == 0) break;
                    want = std::max<int64_t>(0, want - back);  // the file is a little shorter than the take says
                }
                if (ok) { last = number; ++given; show(f, number, true); }
                hold.lock();
                if (mStop) return;
                if (!ok) { fail(error.empty() ? "the file has no picture" : error); hold.unlock(); mChanged(); return; }
                if (src->frames()) mFrames = src->frames();
                else if (want < wish) mFrames = (uint64_t)want + 1;
                mFrame = number;
                mAnchor = (double)number;
                mAnchorNs = monotonicNs();
                if (mSeek != wish) continue;  // a newer one
                mSeek = -1;
                mBusy = false;
                ++mTurn;
                mState = mWant ? PlayState::Playing : PlayState::Paused;
                hold.unlock();
                mChanged();
                hold.lock();
                continue;
            }

            // playing
            const uint64_t now = monotonicNs();
            const double at = clock(now), fps = mPlan.fps();
            if (!src->jumps() && open != mStep)  // it runs on, but with fewer pictures: the clock is not touched
            {
                const int64_t n = std::max(last + 1, (int64_t)std::ceil(at + 0.4 * fps));
                if (n < (int64_t)mFrames)
                {
                    const int step = mStep;
                    hold.unlock();
                    std::string error;
                    const bool ok = src->open(n, step, error);
                    openedNs = monotonicNs();
                    given = 0;
                    open = step;
                    last = n - step;
                    hold.lock();
                    if (!ok) { fail(error); hold.unlock(); mChanged(); return; }
                    continue;
                }
            }
            const int64_t n = src->jumps() ? std::max(last + 1, (int64_t)std::floor(at)) : last + open;
            const auto due = [&](int64_t k) { return mAnchorNs + (uint64_t)std::max(0.0, ((double)k - mAnchor) / fps * 1e9); };
            const auto sleep = [&](uint64_t until) {  // false: something else came up
                const unsigned turn = mTurn;
                const auto other = [&] { return mStop || mSeek >= 0 || mState != PlayState::Playing || mTurn != turn; };
                const uint64_t t = monotonicNs();
                return until <= t ? !other() : !mWake.wait_for(hold, std::chrono::nanoseconds(until - t), other);
            };
            const auto ended = [&] {
                mState = PlayState::Ended;
                mWant = false;
                hold.unlock();
                mChanged();
                hold.lock();
            };
            if (n >= (int64_t)mFrames)
            {
                if (sleep(due((int64_t)mFrames))) ended();
                continue;
            }
            if (!sleep(due(n))) continue;
            hold.unlock();
            std::shared_ptr<Frame> f;
            std::string error;
            int64_t number = n;
            const bool ok = src->next(n, f, number, error);
            if (ok) { last = number; ++given; }
            hold.lock();
            if (mStop) return;
            if (!ok)
            {
                if (!error.empty()) { fail(error); hold.unlock(); mChanged(); return; }
                last = -1;
                mFrames = (uint64_t)std::max<int64_t>(1, mFrame + 1);
                if (mSeek < 0) ended();
                continue;
            }
            if (mSeek >= 0 || mState != PlayState::Playing)
            {
                // a pause came while it was read: the picture on show stays, and this one is the next
                if (mSeek < 0) { mFrame = number; show(f, number, true); }
                continue;
            }
            const double lag = (clock(monotonicNs()) - (double)number) / fps;
            const bool end = number + open >= (int64_t)mFrames;
            mFrame = number;
            if (lag < std::max(0.08, 1.5 * open / fps) || src->jumps() || end || given % 8 == 0) show(f, number, end);
            if (src->jumps() || lag < kLate || given < 3) continue;
            if (mPlan.alone())
            {
                const double rate = (double)given / ((double)(monotonicNs() - openedNs) / 1e9);
                mStep = std::clamp((int)std::ceil(fps / std::max(0.5, rate * 0.85)), mStep + 1, 60);
            }
            else { mAnchor = (double)number; mAnchorNs = monotonicNs(); mSlow = true; }  // every picture needs the one before it: play slowly
            hold.unlock();
            mChanged();
            hold.lock();
        }
    }

    void Player::sound()
    {
        SoundIn in(mPlan, mStop);
        SoundOut out;
        uint8_t block[kBlock * kBytes];
        const uint8_t silence[kBlock * kBytes] = {};
        unsigned turn = ~0u;
        int64_t cursor = 0;       // the next sample `in` gives
        bool opened = false, any = false;
        const auto say = [&](const std::string &why) {
            { std::lock_guard<std::mutex> hold(mLock); if (mSoundReason == why) return; mSoundReason = why; }
            mChanged();
        };
        uint64_t next = monotonicNs();
        std::unique_lock<std::mutex> hold(mLock);
        while (!mStop)
        {
            const uint64_t now = monotonicNs();
            if (now < next) { mWake.wait_for(hold, std::chrono::nanoseconds(next - now), [&] { return mStop.load(); }); continue; }
            next = now > next + 200000000ull ? now : next + 20000000ull;
            const bool jump = mTurn != turn, runs = mState == PlayState::Playing && !mSlow && !mBusy;
            if (jump && mTurn == 0) continue;  // the first picture is not there yet
            turn = mTurn;
            const int64_t want = std::llround((clock(now) / mPlan.fps() + kLead) * kRate), stand = std::llround((double)mFrame / mPlan.fps() * kRate);
            hold.unlock();
            std::string error;
            if (jump && (!opened || std::llabs((runs ? want : stand) - cursor) > kRate / 4))
            {
                opened = in.open(runs ? want : stand, cursor, error);
                if (!any)  // is there any sound in it? Without, no loudspeaker is opened at all.
                {
                    const size_t k = opened ? in.read(block, sizeof block) : 0;
                    if (k == 0 && stand == 0) { say(error); return; }
                    any = k > 0;
                    opened = opened && in.open(runs ? want : stand, cursor, error);
                }
            }
            const uint8_t *give = silence;
            if (runs && opened && cursor < want + kBlock)
            {
                // it began late, or a block was held up: go on where the picture is
                while (want - cursor > kRate / 20)
                {
                    const size_t k = in.read(block, std::min<size_t>(sizeof block, (size_t)(want - cursor) * kBytes));
                    if (!k) break;
                    cursor += (int64_t)(k / kBytes);
                }
                const size_t k = in.read(block, sizeof block);
                std::memset(block + k, 0, sizeof block - k);
                cursor += kBlock;
                give = block;
            }
            if (any && !out.put(give, sizeof block)) { say(out.reason()); return; }
            hold.lock();
        }
    }
}
}
