/*
 *  synos-video — Video: the service itself: the tables (commands, events, model, settings) and what
 *  connects the parts. Everything here runs on the service's one thread.
 */
#pragma once
#include "Audio.h"
#include "Capture.h"
#include "Jobs.h"
#include "Player.h"
#include "Takes.h"
#include "svc/Main.h"
#include <filesystem>
#include <future>
#include <map>

namespace arstro
{
namespace video
{
    /** What a test replaces. */
    struct Hooks
    {
        std::function<double(const std::string &dir)> freeGb;   // default: statvfs
        std::shared_ptr<V4l2Sys> v4l2 = std::make_shared<V4l2Sys>();
        int retryMs = 10000;
        std::string previewPath;                                // "" = beside the socket
    };

    class Video
    {
    public:
        Video(svc::Service &s, const svc::Options &o, Hooks h = Hooks());
        ~Video();
        Library &library() { return mLibrary; }
        Jobs &jobs() { return mJobs; }

    private:
        using Args = svc::Args;
        using Reply = svc::Reply;
        struct Recording
        {
            std::shared_ptr<Take> take;
            std::shared_ptr<Recorder> recorder;
            bool raw = false, stopped = false, begun = false;
            std::string reason;
            uint64_t startedNs = 0, bytesPerSecond = 0;
            FramePtr first;
        };

        void declareSettings();
        void declareModel();
        void declareCommands();
        bool start(std::string &error);
        void stop();
        bool change(const Args &changes, std::string &error);
        void applied();
        void tick();

        // sources and capture
        void scan();
        void watchHdmi();
        const SourceInfo *source(const std::string &id) const;
        void need(int ms = 5000);
        void ensureCapture();
        void captureEnded(uint64_t id, const std::string &error);
        bool users() const;
        std::string captureKey() const;
        void attach(const std::shared_ptr<FrameSink> &s);
        void maybeDropRaw(Take &t);
        template <class F> void task(F f);
        void applyAudio();

        // recording
        void recordStart(const std::string &mode, bool force, Reply &r);
        void recordStop(const std::string &reason);
        void firstFrame(const FramePtr &f);
        void recorded();
        std::string takeName() const;
        Timecode timecodeAt(uint64_t pts, double wall, int n, int d) const;
        double dataRate() const;                // MB/s of the chosen mode
        double freeGb() const;
        std::string tally() const;
        void setTally();

        // photo, frame, look
        void photo(Reply &r);
        void photoTaken(const FramePtr &f);
        void frameOut(const std::string &out, const std::string &from, Reply &r);
        bool framePath(const std::string &out, std::string &path, std::string &error) const;
        void otherFrame(const SourceInfo &s, const std::string &path, Reply &r);
        void shown();
        bool live() const;                      // pictures are coming right now
        bool buildLook(const std::function<std::string(const std::string &)> &value, std::shared_ptr<const Look> &out, std::string &error) const;
        void analyzeOut(Reply &r);
        Json lookJson() const;
        bool lookCube(const Json &look, const std::string &path, std::string &error) const;

        // takes and jobs
        void recover();
        bool oweLossless(Take &t, bool follow);
        void jobChanged(Job &j, const std::string &what);
        void refreshRaw(Take &t);
        void removeVariant(Take &t, const std::string &kind, const std::string &why);
        std::shared_ptr<Take> takeOf(const Args &a, Reply &r) const;
        bool takeBusy(const std::string &name) const;
        void convert(const Args &a, Reply &r);
        void exportTake(const Args &a, Reply &r);
        void showTake(const Take &t, Reply &r) const;
        void saveTake(Take &t);
        void diskTest(int mb, Reply &r);

        // playing a take
        void playStart(const Args &a, Reply &r);
        void playStop(const std::string &reason);
        void playChanged(uint64_t id);
        Player *playing(Reply &r);
        std::string playState() const;
        std::string playNote() const;

        svc::Service &svc;
        const svc::Options mOptions;
        Hooks mHooks;
        std::string mStateDir, mLutDir, mTakesDir;
        bool mRunning = false;

        std::vector<SourceInfo> mSources;
        std::vector<std::string> mNodes;
        std::vector<AudioSourceRow> mAudioSources;
        Coders mCoders;
        Chosen mChosen;
        std::string mReason;                    // why the source cannot be used

        std::unique_ptr<Capture> mCapture;
        std::shared_ptr<Source> mSource;        // its rate is final once a frame came
        std::string mCaptureKey;
        uint64_t mCaptureId = 0, mNeedUntil = 0;
        bool mSignal = false;
        uint64_t mCaptureStart = 0, mRetryAt = 0;
        AudioIn mAudio;
        std::string mAudioReason, mAudioKey;
        float mPeak[2] = {-120, -120};

        std::shared_ptr<Preview> mPreview;
        std::string mPreviewPath, mFramesDir;
        bool mOtherFrame = false;
        std::shared_ptr<const Look> mLook;
        std::vector<std::string> mFrameWaiting;
        uint64_t mFrameUntil = 0;
        std::atomic<bool> mTellShown{false};

        Library mLibrary;
        Jobs mJobs;
        std::unique_ptr<Recording> mRec;
        std::shared_ptr<OneShot> mPhotoTap;
        uint64_t mPhotoUntil = 0;
        bool mPhotoBusy = false;
        std::vector<std::future<void>> mTasks;  // photo, thumbnail, disk test

        std::unique_ptr<Player> mPlayer;        // while there is one, no source is captured for the preview
        std::string mPlayTake, mPlayWas;
        std::shared_ptr<const Look> mPlayLook;
        uint64_t mPlayId = 0;

        double mDiskSpeed = 0;
        bool mDiskTesting = false;
        std::string mDiskTested;                // the folder mDiskSpeed belongs to
        uint64_t mFreeRunNs = 0;
        std::string mFreeRunLabel = "00:00:00:00";

        int mButtonFd = -1, mLampFd = -1;
        std::string mGpioReason, mTallyWas = "off";
        uint64_t mLastProgress = 0;
    };
}
}
