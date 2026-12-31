/*
 *  synos-video — Player: one file of a take, played into the shared preview (R-VIDEO-23…27).
 *
 *  A picture has one number: its place in the take at the take's constant frame rate, from 0. A raw file is read by its
 *  own index, so only the pictures that are shown are read. A coded one is decoded by a helper (ffmpeg) that gives
 *  pictures of the preview's size through a pipe. The clock leads: a picture that comes too late is not shown, and when
 *  the machine cannot decode them all, only every n-th one is decoded, so the time and the sound stay right.
 */
#pragma once
#include "Arh.h"
#include "Capture.h"
#include "Process.h"

namespace arstro
{
namespace video
{
    struct PlayPlan
    {
        std::string file, kind;      // the kind of the variant: raw, magicyuv, h264_720p, photo ...
        int width = 0, height = 0;   // of the take
        int show = 960;              // the preview's width
        int fpsN = 30, fpsD = 1;
        uint64_t frames = 1;
        bool rgb = false, full = false, bt709 = true;  // what the file's picture is
        bool sound = true;
        double fps() const { return (double)fpsN / fpsD; }
        /** Each picture stands alone in the file, so some can be left out before they are decoded. */
        bool alone() const { return kind == "magicyuv" || kind == "ffv1"; }
    };
    enum class PlayState { Loading, Playing, Paused, Ended, Failed };
    const char *playStateName(PlayState s);

    /** Where the pictures come from. Used by the player's own thread only. */
    class PlaySource
    {
    public:
        virtual ~PlaySource() = default;
        /** From picture `n` on, every `step`-th. */
        virtual bool open(int64_t n, int step, std::string &error) = 0;
        /** The next picture: at least `n`, which only a source that can jump looks at. False: the end, or `error`. */
        virtual bool next(int64_t n, std::shared_ptr<Frame> &f, int64_t &number, std::string &error) = 0;
        virtual bool jumps() const = 0;
        virtual uint64_t frames() const = 0;  // 0: as the take says
    };

    class Player
    {
    public:
        /** `changed` is called on another thread whenever state() may differ. */
        Player(PlayPlan plan, std::shared_ptr<Preview> preview, std::function<void()> changed);
        ~Player();
        void play();                  // from the start again when it had ended
        void pause();
        void seek(int64_t frame);     // the newest wish wins; playing goes on from there
        PlayState state() const;
        int64_t frame() const;        // on show, or the one that was asked for
        uint64_t frames() const;
        int step() const;             // every n-th picture is shown
        bool slow() const;            // it runs slower than the take
        std::string error() const;
        std::string soundReason() const;
        const PlayPlan &plan() const { return mPlan; }

    private:
        void pictures();
        void sound();
        double clock(uint64_t now) const;  // in pictures; mLock is held
        void show(const std::shared_ptr<Frame> &f, int64_t number, bool always);

        const PlayPlan mPlan;
        const std::shared_ptr<Preview> mPreview;
        const std::function<void()> mChanged;
        mutable std::mutex mLock;
        std::condition_variable mWake;
        std::atomic<bool> mStop{false};
        bool mWant = false, mSlow = false, mBusy = false;
        PlayState mState = PlayState::Loading;
        int64_t mSeek = 0, mFrame = 0;     // mSeek: -1 = none
        uint64_t mFrames = 1;
        int mStep = 1;
        uint64_t mAnchorNs = 0;            // the picture mAnchor is due at this time
        double mAnchor = 0;
        unsigned mTurn = 0;                // counts the jumps, for the sound
        std::string mError, mSoundReason;
        std::thread mPictures, mSound;
    };
}
}
