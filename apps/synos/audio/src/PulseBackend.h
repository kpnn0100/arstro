/*
 *  synos-audio — PulseBackend: the sound cards and streams of a machine whose sound server is PulseAudio (R-AUDIO-23).
 *
 *  libpulse runs its own thread. It reads everything there is into one Snapshot and posts that to the service's
 *  thread, which is the only one that touches the Graph. PulseAudio has no free connections and no common block:
 *  there are no ports and no links here, and rate and buffer cannot be asked for.
 */
#pragma once
#include "Backend.h"
#include <pulse/pulseaudio.h>
#include <condition_variable>
#include <mutex>

namespace arstro
{
namespace audio
{
    class PulseBackend : public Backend
    {
    public:
        ~PulseBackend() override { stop(); }
        const char *name() const override { return "pulseaudio"; }
        void start(svc::Service &svc) override;
        void stop() override;

    protected:
        bool doLink(const std::string &, uint32_t, uint32_t, std::string &e) override { return fixed(e); }
        bool doUnlink(const std::string &, uint32_t, std::string &e) override { return fixed(e); }
        bool doClock(const std::string &, int, int, std::string &) override;
        bool doDefault(const std::string &, bool, const std::string &, std::string &) override;
        bool doVolume(const std::string &, uint32_t, double, std::string &) override;
        bool doMute(const std::string &, uint32_t, bool, std::string &) override;
        bool doProfile(const std::string &, uint32_t, int, std::string &) override;

    private:
        enum Kind { Card, Sink, Source, Playback, Recording, Kinds };
        /** PulseAudio counts each kind by itself; here one number must do. It never gives a number twice. */
        static uint32_t idOf(Kind k, uint32_t index) { return index * Kinds + k + 1; }
        struct Snapshot
        {
            Graph graph;
            std::map<uint32_t, pa_cvolume> volumes;   // by node
        };
        struct Asked { PulseBackend *me; std::string what; };

        static bool fixed(std::string &e) { e = "PulseAudio has no free connections; choose the main output instead"; return false; }
        void connect();                               // these four with the loop's lock held
        void disconnect();
        void refresh();
        void listed();
        void lost();
        /** The result of a list call: true while there is a thing to take. */
        static bool more(PulseBackend *b, int eol);
        template <class Info> void add(Kind k, const Info &i, const char *mediaClass);
        void take(Snapshot s);                        // on the service's thread
        bool send(const std::string &what, std::string &e, const std::function<pa_operation *(pa_context_success_cb_t, void *)> &call);

        svc::Service *mSvc = nullptr;
        pa_threaded_mainloop *mLoop = nullptr;
        pa_context *mContext = nullptr;               // the loop's lock guards it and the next five
        Snapshot mNext;
        int mLeft = 0;                                // lists still to come
        bool mAgain = false;
        uint64_t mBirth = 0;                          // one for each connection: a new server counts from 0
        std::string mDefaultSink, mDefaultSource;
        std::shared_ptr<bool> mAlive = std::make_shared<bool>(true);

        std::map<uint32_t, pa_cvolume> mVolumes;      // the service's thread only
        std::mutex mFirstLock;                        // start() waits for the first list
        std::condition_variable mFirstCome;
        bool mWaiting = false, mCame = false;
        Snapshot mFirst;
    };
}
}
