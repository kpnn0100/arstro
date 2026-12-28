/* synos-control — a MIDI system in memory: every test and every machine without a sequencer. */
#pragma once
#include "Backend.h"
#include <map>
#include <mutex>
#include <set>

namespace arstro
{
namespace control
{
    class FakeBackend : public Backend
    {
    public:
        struct Heard { Message message; int64_t ns; };

        std::string name() const override { return "fake"; }
        bool open(std::string &) override { return true; }
        std::vector<Port> ports() override { return mPorts; }
        std::vector<Link> links() override { return mLinks; }
        bool connect(const std::string &from, const std::string &to, std::string &error) override;
        bool disconnect(const std::string &from, const std::string &to, std::string &error) override;
        bool listen(const std::string &from, bool on, std::string &error) override;
        bool send(const std::string &to, const Message &m, std::string &error) override;
        bool clockTo(const std::string &to, bool on, std::string &error) override;
        void sendClock(const Message &m) override;
        void pump() override;

        // ── what the world does ─────────────────────────────────────────────────────────────
        /** Ids are given again from the lowest free number, as a sequencer does. */
        std::string plug(const std::string &name, bool gives, bool takes);
        void unplug(const std::string &id);
        /** The device `id` sends this. */
        void play(const std::string &id, const Message &m, int64_t ns);
        /** What arrived at a port that takes MIDI, oldest first; the last 4096. */
        std::vector<Heard> heard(const std::string &id);

    private:
        const Port *find(const std::string &id) const;
        void hear(const std::string &id, const Message &m, int64_t ns);
        std::vector<Port> mPorts;
        std::vector<Link> mLinks;
        std::set<std::string> mListen;
        std::vector<std::string> mGone;
        bool mChanged = false;
        std::mutex mLock;                                   // mClock and mHeard: the clock thread too
        std::set<std::string> mClock;
        std::map<std::string, std::vector<Heard>> mHeard;
    };
}
}
