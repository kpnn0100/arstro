/* synos-guard — Guard: the service. Tables, timer and Live mode; the work is in the files beside it. */
#pragma once
#include "Doctor.h"
#include "Jitter.h"
#include "Keeper.h"
#include "svc/Main.h"
#include <memory>
#include <thread>

namespace arstro
{
namespace guard
{
    class Guard
    {
    public:
        Guard(svc::Service &s, const svc::Options &o) : Guard(s, o, nullptr) {}
        /** Tests give their own Setter. */
        Guard(svc::Service &s, const svc::Options &o, std::unique_ptr<Setter> setter);
        ~Guard();

    private:
        struct Step { std::string name; bool granted; std::string reason; };
        struct Numbers
        {
            CpuStat times;
            std::optional<double> cpu, load, disk;
            std::map<int, std::optional<double>> cores, mhz;
            std::optional<Memory> memory;
            std::vector<Temperature> temps;
            std::string slow;
        };

        void declare();
        bool start(std::string &error);
        void stop();
        void sample();
        void tick();
        void arm();
        void emitStats();
        void readCores(const std::string &choice);
        /** The machine is held ready: a show, or a focus. */
        bool held() const { return mLive || mSound || mCamera; }
        bool focused() const { return mSound || mCamera; }
        std::string doing() const { return mSound && mCamera ? "audio+video" : mSound ? "audio" : mCamera ? "video" : "nothing"; }
        void look(const std::vector<Thread> &list, const std::string &setting);
        void focus(bool sound, bool camera, const std::string &why);
        Outcome holdThreads();
        Outcome releaseThreads();
        std::string holdIdle(bool on);
        void sayBackground();
        std::string mediaDir() const;
        std::string wantGovernor(const FreqPolicy &p, bool live, const std::string &speed) const;
        Outcome applyGovernors(bool live, const std::string &speed);
        bool onSet(const svc::Args &changes, std::string &error);

        void live(bool on, svc::Reply &r);
        void apply(const svc::Args &a, svc::Reply &r);
        void measure(const svc::Args &a, svc::Reply &r);
        void joinProbe();
        svc::Pairs row(const Thread &t) const;
        svc::Pairs jitterRow() const;

        svc::Service &mSvc;
        Machine mMachine;
        const bool mPassive;       // --once on the real machine: only look
        bool mFake;
        std::unique_ptr<Setter> mSetter;
        Keeper mKeeper;
        rt::Cores mBase, mCores;   // the machine's; and as they are shared out now
        bool mSound = false, mCamera = false;
        std::string mWhy;
        double mSoundAt = -1e18, mCameraAt = -1e18;   // when the work was last seen, in ms
        rt::Grant mRealtime;
        Numbers mNow;
        bool mStarted = false, mLive = false;
        std::vector<Step> mSteps;
        std::string mRecovered, mSpeedReason;
        int mTimer = -1, mIdleFd = -1;
        double mSinceStats = 0;
        std::thread mProbe;
        std::atomic<bool> mProbeStop{false};
        bool mProbing = false, mHaveJitter = false;
        const bool mOnce;
        JitterResult mJitter;
    };
}
}
