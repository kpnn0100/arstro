/*
 *  synos-control — Backend: the MIDI system of a machine, as this service needs it. Two exist: the ALSA
 *  sequencer, and a fake one that lives in memory (R-CONTROL-12).
 *
 *  THREADS. All of it belongs to the service's thread, except sendClock(), which the clock-out thread
 *  calls and which must not wait.
 */
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace arstro
{
namespace control
{
    enum class Kind { NoteOn, NoteOff, KeyPressure, Cc, Program, Pressure, Bend, Start, Stop, Continue, Clock, Position, Other };
    /** The names in events and commands, in the order of Kind. */
    const std::vector<std::string> &kindNames();
    std::string nameOf(Kind k);

    struct Message
    {
        Kind kind = Kind::Other;
        int channel = 0;            // 1 to 16; 0: it has none
        int number = -1;            // note, controller or program; -1: it has none
        int value = -1;             // velocity, value, bend (-8192 to 8191), song position in sixteenths
        bool hasValue() const { return kind <= Kind::Cc || kind == Kind::Pressure || kind == Kind::Bend || kind == Kind::Position; }
    };

    struct Port
    {
        std::string id;             // "24:0", as aconnect writes it
        std::string name;           // may be shared by two equal devices
        bool gives = false, takes = false;
    };
    struct Link { std::string from, to; };   // ids

    class Backend
    {
    public:
        virtual ~Backend() = default;
        virtual std::string name() const = 0;
        virtual bool open(std::string &error) = 0;
        /** To wait on for reading; then call pump(). */
        virtual std::vector<int> fds() const { return {}; }

        /** Every port but our own. */
        virtual std::vector<Port> ports() = 0;
        /** Every connection between those, whoever made it. */
        virtual std::vector<Link> links() = 0;
        virtual bool connect(const std::string &from, const std::string &to, std::string &error) = 0;
        virtual bool disconnect(const std::string &from, const std::string &to, std::string &error) = 0;

        /** Receive what this port gives: onMessage. */
        virtual bool listen(const std::string &from, bool on, std::string &error) = 0;
        virtual bool send(const std::string &to, const Message &m, std::string &error) = 0;
        /** This port gets what sendClock() sends. */
        virtual bool clockTo(const std::string &to, bool on, std::string &error) = 0;
        virtual void sendClock(const Message &m) = 0;

        /** Take what has arrived and call the two below. */
        virtual void pump() = 0;
        /** `ns`: when it arrived, on CLOCK_MONOTONIC. */
        std::function<void(const std::string &from, const Message &, int64_t ns)> onMessage;
        /** Ports or connections are not what they were. `gone`: the ids that went away, also when the same
         *  id is already there again. */
        std::function<void(const std::vector<std::string> &gone)> onChange;
    };

    std::unique_ptr<Backend> makeAlsaBackend();
}
}
