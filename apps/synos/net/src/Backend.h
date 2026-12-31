/*
 *  synos-net — Backend: the radios of a machine as this service needs them. Two exist: BusBackend asks
 *  NetworkManager and BlueZ over the system bus, FakeBackend lives in memory (R-NET-10).
 *
 *  THREADS. Every call here comes from the service's thread and returns at once. What a back end has to say it
 *  says through `tell`, from whatever thread; the service posts it to its own.
 */
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace arstro
{
namespace net
{
    struct Network
    {
        std::string name;              // the SSID; a hidden one that says nothing is not listed
        int strength = 0;              // percent
        std::string security = "none"; // none | password | enterprise
        bool saved = false, connected = false;
        bool operator==(const Network &o) const { return name == o.name && strength == o.strength && security == o.security && saved == o.saved && connected == o.connected; }
    };
    struct Peer
    {
        std::string id;                // the address: AA:BB:CC:DD:EE:FF
        std::string name, kind;        // kind: Audio, MIDI, Keyboard, ... or empty
        bool paired = false, connected = false;
        bool operator==(const Peer &o) const { return id == o.id && name == o.name && kind == o.kind && paired == o.paired && connected == o.connected; }
    };
    /** Everything at one moment. */
    struct Snapshot
    {
        std::string wifiReason, btReason;  // why there is none; "" = there is one
        bool wifi = false, wifiScanning = false, bt = false, btScanning = false;
        std::string address;               // the IPv4 address on Wi-Fi
        std::vector<Network> networks;     // strongest first, the connected one before all
        std::vector<Peer> peers;           // connected, then paired, then the others
    };
    struct Ask
    {
        std::string op;         // wifi.power wifi.scan wifi.connect wifi.disconnect wifi.forget, bt.power bt.scan bt.pair bt.connect bt.disconnect bt.remove bt.answer
        std::string target;     // the network or the device
        std::string secret;     // the password, or the code that was typed
        bool on = false;
        bool hidden = false;    // wifi.connect: it does not say its name, so it is looked for
    };
    struct Tell
    {
        enum class What { State, Done, Prompt, PromptOver } what = What::State;
        Snapshot state;
        Ask ask;                // Done: what was asked for
        std::string error;      // Done: why not; "" = it is so
        bool password = false;  // Done: another password may help
        std::string id, name, kind, code;  // Prompt: kind = confirm (is it `code`?) | type (type the code the device shows) | show (type `code` on the device)
    };

    class Backend
    {
    public:
        virtual ~Backend() = default;
        virtual void start() = 0;
        virtual void stop() = 0;
        virtual void ask(const Ask &a) = 0;
        /** For one that has no thread: about ten times a second. */
        virtual void tick() {}
        std::function<void(Tell)> tell;
    };

    std::unique_ptr<Backend> makeBusBackend();
    std::unique_ptr<Backend> makeFakeBackend();

    /** Which strength is which word: 0..4 bars would be a picture, a word can be read aloud. */
    const char *strengthWord(int percent);
    void sortNetworks(std::vector<Network> &v);
    void sortPeers(std::vector<Peer> &v);
}
}
