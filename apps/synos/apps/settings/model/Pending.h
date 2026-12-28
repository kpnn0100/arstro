/*
 *  synos.settings — Pending: a change between the tap and the service's answer (R-SET-8).
 *
 *  A change is asked for, answered (`ok` or `error:`), and confirmed when the service's own state
 *  shows it. Where `ok` only means asked (Row::asks), the confirmation is the state, and a failure
 *  comes as an event. This class holds the changes that are on their way and the errors that are
 *  still to be read, and writes both into the rows. No socket and no clock: times are given.
 */
#pragma once
#include "Row.h"
#include "svc/Codec.h"
#include <map>
#include <string>

namespace arstro
{
namespace settings
{
    class Pending
    {
    public:
        /** Longer than audio's own limit (2 s), so its words arrive before ours. */
        static constexpr double kPatienceMs = 5000.0;

        /** `value` was asked of this row with `line`. An older error of the row goes away. Returns a
         *  number that answered() takes: a later change of the same row makes the older one void. */
        unsigned ask(const std::string &page, const Row &row, const std::string &value, const std::string &line, double nowMs);
        void answered(unsigned ticket, bool ok, const std::string &error);
        /** An event of a service: `request.failed` (audio) and `error` (the shell) end a change. */
        void event(const std::string &service, const svc::Event &e);
        /** The service went away. */
        void gone(const std::string &service, const std::string &why);

        /** Write what waits and what failed into the rows, and settle what the rows confirm. */
        void apply(Page &page, double nowMs);
        /** The state of a service was read; `askedMs` is when it was asked for. */
        void stateRead(const std::string &service, double askedMs);
        /** The time, for the answers that come next. */
        void now(double nowMs) { mNow = nowMs; }

        bool waiting() const;
        /** A page was left: its errors have been read. */
        void forget(const std::string &page);

    private:
        struct Change
        {
            unsigned ticket = 0;
            std::string to, line, wanted, error;
            bool asks = false, valued = false;
            bool ok = false, settled = false, failed = false;
            double at = 0, okAt = 0;
            bool seen = false;  // a state asked for after the ok has been read
        };
        static void fail(Change &c, const std::string &why);

        std::map<std::string, Change> mChanges;  // "<page>/<row>"
        unsigned mTickets = 0;
        double mNow = 0;
    };
}
}
