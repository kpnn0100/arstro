/*
 *  synos-audio — PipewireBackend: the machine's own graph through libpipewire-0.3 (written against 0.3.48).
 *
 *  PipeWire's loop runs inside the service's: its descriptor is handed to svc.addFd, so there is one
 *  thread and no lock. Only looking needs no request; every change goes through Backend's gate.
 */
#pragma once
#include "Backend.h"
#include <pipewire/pipewire.h>
#include <list>
#include <set>

struct pw_metadata;

namespace arstro
{
namespace audio
{
    class PipewireBackend : public Backend
    {
    public:
        PipewireBackend();
        ~PipewireBackend() override;
        const char *name() const override { return "pipewire"; }
        void start(svc::Service &svc) override;
        void stop() override;
        /** 0.3.48 collects its records and hands them over about once a second. */
        std::chrono::milliseconds blockDelay() const override { return std::chrono::milliseconds(1500); }
        void watchBlocks(bool on) override;

    protected:
        bool doLink(const std::string &, uint32_t, uint32_t, std::string &) override;
        bool doUnlink(const std::string &, uint32_t, std::string &) override;
        bool doDefault(const std::string &, bool, const std::string &, std::string &) override;
        bool doClock(const std::string &, int, int, std::string &) override;
        bool doVolume(const std::string &, uint32_t, double, std::string &) override;
        bool doMute(const std::string &, uint32_t, bool, std::string &) override;
        bool doProfile(const std::string &, uint32_t, int, std::string &) override;

    private:
        enum class Kind { Device, Node, Port, Link, Settings, Defaults, Profiler };
        /** One thing on the server that we follow. */
        struct Object
        {
            PipewireBackend *owner = nullptr;
            Kind kind = Kind::Node;
            uint32_t id = 0;
            pw_proxy *proxy = nullptr;
            spa_hook hook{};
            Device device;
            std::map<int, Profile> profiles;
            std::map<int, int> routes;             // a card's profile device -> the active route's index
            Node node;
            int profileDevice = -1;
            std::vector<float> volumes;            // linear, one for each channel
            Port port;
            bool audio = false;                    // the port carries sound
            Link link;
        };
        /** A link of ours on its way. */
        struct Creating
        {
            PipewireBackend *owner = nullptr;
            std::string what;
            pw_proxy *proxy = nullptr;
            spa_hook hook{};
            bool dead = false;
        };

        bool connect();
        void disconnect();
        /** Run what PipeWire has for us, then tell the service what came of it. */
        void iterate();
        void wait(int ms, const std::function<bool()> &done);
        void rebuild();
        void follow(Object &o, const char *type, uint32_t version);
        void unfollow(Object &o);
        void bindProfiler();
        void profile(const spa_pod *pod);
        void property(Kind kind, const char *key, const char *value);
        bool sent(const std::string &what, int result, std::string &e);
        bool setProps(const std::string &what, uint32_t node, const std::vector<float> *volumes, const bool *mute, std::string &e);
        Object *object(Kind kind, uint32_t id = 0);

        static void onGlobal(void *, uint32_t id, uint32_t permissions, const char *type, uint32_t version, const spa_dict *props);
        static void onGlobalRemove(void *, uint32_t id);
        static void onCoreDone(void *, uint32_t id, int seq);
        static void onCoreError(void *, uint32_t id, int seq, int res, const char *message);
        static void onDeviceInfo(void *, const pw_device_info *info);
        static void onDeviceParam(void *, int seq, uint32_t id, uint32_t index, uint32_t next, const spa_pod *param);
        static void onNodeInfo(void *, const pw_node_info *info);
        static void onNodeParam(void *, int seq, uint32_t id, uint32_t index, uint32_t next, const spa_pod *param);
        static void onPortParam(void *, int seq, uint32_t id, uint32_t index, uint32_t next, const spa_pod *param);
        static void onLinkInfo(void *, const pw_link_info *info);
        static int onProperty(void *, uint32_t subject, const char *key, const char *type, const char *value);
        static void onProfile(void *, const spa_pod *pod);
        static void onCreateRemoved(void *);
        static void onCreateError(void *, int seq, int res, const char *message);

        svc::Service *mSvc = nullptr;
        pw_main_loop *mLoop = nullptr;
        pw_context *mContext = nullptr;
        pw_core *mCore = nullptr;
        pw_registry *mRegistry = nullptr;
        spa_hook mCoreHook{}, mRegistryHook{};
        std::map<uint32_t, Object> mObjects;       // by global id; a map so that addresses stay
        std::list<Creating> mCreating;
        std::map<int, std::string> mAsked;         // message number -> what it asked
        std::vector<std::pair<std::string, std::string>> mFailures;
        Clock mClock;
        std::string mOutput, mInput;
        uint32_t mProfilerId = 0;
        uint64_t mBirths = 0;
        bool mSpeaksProfiler = false, mWatch = true, mDirty = false, mLost = false, mReady = false, mUnsent = false;
        int mSync = 0, mRound = 0, mSynced = -1;
        std::string mLostWhy;
    };
}
}
