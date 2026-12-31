/* synos-net — the fake world: three networks, four devices, and every way they can refuse. */
#include "Backend.h"
#include <algorithm>
#include <deque>

namespace arstro
{
namespace net
{
    const char *strengthWord(int p) { return p >= 75 ? "Strong" : p >= 50 ? "Good" : p >= 30 ? "Fair" : "Weak"; }
    void sortNetworks(std::vector<Network> &v)
    {
        // Strength wavers by a few percent: by its word, then by name, so a list does not dance under a finger.
        const auto step = [](const Network &n) { return n.strength >= 75 ? 3 : n.strength >= 50 ? 2 : n.strength >= 30 ? 1 : 0; };
        std::sort(v.begin(), v.end(), [&](const Network &a, const Network &b) {
            if (a.connected != b.connected) return a.connected;
            if (a.saved != b.saved) return a.saved;
            return step(a) != step(b) ? step(a) > step(b) : a.name < b.name;
        });
    }
    void sortPeers(std::vector<Peer> &v)
    {
        std::sort(v.begin(), v.end(), [](const Peer &a, const Peer &b) {
            if (a.connected != b.connected) return a.connected;
            if (a.paired != b.paired) return a.paired;
            return a.name != b.name ? a.name < b.name : a.id < b.id;
        });
    }

    namespace
    {
        class FakeBackend : public Backend
        {
        public:
            void start() override
            {
                mState.wifi = true;
                mState.networks = {{"Studio", 82, "password", true, true}, {"Rehearsal Room", 64, "password", false, false}, {"Cafe", 41, "none", false, false}, {"Office", 28, "enterprise", false, false}};
                mState.address = "192.168.1.20";
                mState.peers = {{"00:11:22:33:44:01", "Old Speaker", "Audio", true, false}};
                push();
            }
            void stop() override {}
            void tick() override
            {
                if (mLater.empty()) return;
                if (mLater.front().first-- > 0) return;
                const auto fn = mLater.front().second;
                mLater.pop_front();
                fn();
            }
            void ask(const Ask &a) override
            {
                if (a.op == "bt.answer") { answered(a); return; }
                later(2, [this, a] { act(a); });
            }

        private:
            void later(int ticks, std::function<void()> fn) { mLater.push_back({ticks, std::move(fn)}); }
            void push()
            {
                Tell t;
                t.state = mState;
                if (!mState.wifi) t.state.networks.clear();
                if (!mState.bt) t.state.peers.clear();
                sortNetworks(t.state.networks);
                sortPeers(t.state.peers);
                tell(t);
            }
            void done(const Ask &a, const std::string &error = "", bool password = false)
            {
                push();
                Tell t;
                t.what = Tell::What::Done;
                t.ask = a;
                t.error = error;
                t.password = password;
                tell(t);
            }
            Network *network(const std::string &n)
            {
                for (Network &x : mState.networks) if (x.name == n) return &x;
                return nullptr;
            }
            Peer *peer(const std::string &id)
            {
                for (Peer &x : mState.peers) if (x.id == id) return &x;
                return nullptr;
            }
            void act(const Ask &a)
            {
                if (a.op == "wifi.power") { mState.wifi = a.on; for (Network &n : mState.networks) n.connected = a.on && n.saved; done(a); return; }
                if (a.op == "wifi.scan") { mState.wifiScanning = true; push(); later(8, [this, a] { mState.wifiScanning = false; done(a); }); return; }
                if (a.op == "bt.power") { mState.bt = a.on; mState.btScanning = false; for (Peer &p : mState.peers) p.connected = false; done(a); return; }
                if (a.op == "bt.scan")
                {
                    mState.btScanning = a.on;
                    done(a);
                    if (a.on) later(4, [this] {
                        for (const Peer &p : std::vector<Peer>{{"00:11:22:33:44:02", "Headphones", "Audio", false, false}, {"00:11:22:33:44:03", "Keys Air", "MIDI", false, false}, {"00:11:22:33:44:04", "Typing Board", "Keyboard", false, false}})
                            if (!peer(p.id)) mState.peers.push_back(p);
                        push();
                    });
                    return;
                }
                if (a.op.compare(0, 5, "wifi.") == 0)
                {
                    if (a.hidden && !network(a.target) && a.target == "Backstage") mState.networks.push_back({"Backstage", 58, "password", false, false});
                    Network *n = network(a.target);
                    if (!n) { done(a, "This network is not in reach."); return; }
                    if (a.op == "wifi.connect" && n->security == "password" && !(a.secret.empty() && n->saved) && a.secret != "correct horse") { done(a, "The password is wrong.", true); return; }
                    if (a.op == "wifi.connect") for (Network &x : mState.networks) x.connected = &x == n;
                    if (a.op == "wifi.connect") n->saved = true;
                    if (a.op != "wifi.connect") n->connected = false;
                    if (a.op == "wifi.forget") n->saved = false;
                    done(a);
                    return;
                }
                Peer *p = peer(a.target);
                if (!p) { done(a, "This device is not in reach."); return; }
                if (a.op == "bt.pair" && p->kind != "Audio")
                {
                    mAsked = a;
                    Tell t;
                    t.what = Tell::What::Prompt;
                    t.id = p->id;
                    t.name = p->name;
                    t.kind = p->kind == "Keyboard" ? "show" : "confirm";
                    t.code = "482913";
                    tell(t);
                    if (t.kind == "show") later(20, [this] { answered({"bt.answer", mAsked.target, "", true}); });
                    return;
                }
                if (a.op == "bt.connect" && p->name == "Old Speaker") { done(a, "The device does not answer. Is it switched on?"); return; }
                pairedNow(a, *p);
            }
            void pairedNow(const Ask &a, Peer &p)
            {
                if (a.op == "bt.pair") p.paired = p.connected = true;
                else if (a.op == "bt.connect") p.connected = true;
                else if (a.op == "bt.disconnect") p.connected = false;
                else if (a.op == "bt.remove") mState.peers.erase(mState.peers.begin() + (&p - mState.peers.data()));
                done(a);
            }
            void answered(const Ask &a)
            {
                if (mAsked.op.empty()) return;
                Tell t;
                t.what = Tell::What::PromptOver;
                tell(t);
                const Ask was = mAsked;
                mAsked = Ask{};
                Peer *p = peer(was.target);
                if (a.on && p) pairedNow(was, *p);
                else done(was, "Pairing was cancelled.");
            }

            Snapshot mState;
            Ask mAsked;
            std::deque<std::pair<int, std::function<void()>>> mLater;
        };
    }
    std::unique_ptr<Backend> makeFakeBackend() { return std::make_unique<FakeBackend>(); }
}
}
