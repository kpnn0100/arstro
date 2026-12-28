#include "FakeBackend.h"
#include "clock/Page.h"
#include <algorithm>

namespace arstro
{
namespace control
{
    const std::vector<std::string> &kindNames()
    {
        static const std::vector<std::string> n{"note_on", "note_off", "key_pressure", "cc", "program", "pressure", "bend",
                                                "start", "stop", "continue", "clock", "position", "other"};
        return n;
    }
    std::string nameOf(Kind k) { return kindNames()[(size_t)k]; }

    const Port *FakeBackend::find(const std::string &id) const
    {
        for (const Port &p : mPorts)
            if (p.id == id) return &p;
        return nullptr;
    }
    static auto at(std::vector<Link> &v, const std::string &from, const std::string &to)
    {
        return std::find_if(v.begin(), v.end(), [&](const Link &l) { return l.from == from && l.to == to; });
    }

    bool FakeBackend::connect(const std::string &from, const std::string &to, std::string &error)
    {
        if (!find(from) || !find(to)) { error = "no such port"; return false; }
        if (at(mLinks, from, to) != mLinks.end()) { error = "it is connected already"; return false; }
        mLinks.push_back({from, to});
        mChanged = true;
        return true;
    }
    bool FakeBackend::disconnect(const std::string &from, const std::string &to, std::string &error)
    {
        const auto l = at(mLinks, from, to);
        if (l == mLinks.end()) { error = "it is not connected"; return false; }
        mLinks.erase(l);
        mChanged = true;
        return true;
    }
    bool FakeBackend::listen(const std::string &from, bool on, std::string &error)
    {
        if (on && !find(from)) { error = "no such port"; return false; }
        if (on) mListen.insert(from);
        else mListen.erase(from);
        return true;
    }
    bool FakeBackend::send(const std::string &to, const Message &m, std::string &error)
    {
        if (!find(to)) { error = "no such port"; return false; }
        std::lock_guard<std::mutex> l(mLock);
        hear(to, m, clock::monotonicNs());
        return true;
    }
    bool FakeBackend::clockTo(const std::string &to, bool on, std::string &error)
    {
        if (on && !find(to)) { error = "no such port"; return false; }
        std::lock_guard<std::mutex> l(mLock);
        if (on) mClock.insert(to);
        else mClock.erase(to);
        return true;
    }
    void FakeBackend::sendClock(const Message &m)
    {
        const int64_t ns = clock::monotonicNs();
        std::lock_guard<std::mutex> l(mLock);
        for (const std::string &id : mClock) hear(id, m, ns);
    }
    void FakeBackend::pump()
    {
        if (!mChanged) return;
        mChanged = false;
        std::vector<std::string> gone;
        gone.swap(mGone);
        if (onChange) onChange(gone);
    }

    std::string FakeBackend::plug(const std::string &name, bool gives, bool takes)
    {
        int client = 128;
        while (find(std::to_string(client) + ":0")) ++client;
        Port p;
        p.id = std::to_string(client) + ":0";
        p.name = name;
        p.gives = gives;
        p.takes = takes;
        mPorts.push_back(p);
        mChanged = true;
        return p.id;
    }
    void FakeBackend::unplug(const std::string &id)
    {
        mPorts.erase(std::remove_if(mPorts.begin(), mPorts.end(), [&](const Port &p) { return p.id == id; }), mPorts.end());
        mLinks.erase(std::remove_if(mLinks.begin(), mLinks.end(), [&](const Link &l) { return l.from == id || l.to == id; }), mLinks.end());
        mListen.erase(id);
        mGone.push_back(id);
        mChanged = true;
        std::lock_guard<std::mutex> l(mLock);
        mClock.erase(id);
        mHeard.erase(id);
    }
    void FakeBackend::play(const std::string &id, const Message &m, int64_t ns)
    {
        {
            std::lock_guard<std::mutex> l(mLock);
            for (const Link &k : mLinks)
                if (k.from == id) hear(k.to, m, ns);
        }
        if (mListen.count(id) && onMessage) onMessage(id, m, ns);
    }
    void FakeBackend::hear(const std::string &id, const Message &m, int64_t ns)
    {
        std::vector<Heard> &h = mHeard[id];
        if (h.size() >= 4096) h.erase(h.begin(), h.begin() + 2048);
        h.push_back({m, ns});
    }
    std::vector<FakeBackend::Heard> FakeBackend::heard(const std::string &id)
    {
        std::lock_guard<std::mutex> l(mLock);
        return mHeard[id];
    }
}
}
