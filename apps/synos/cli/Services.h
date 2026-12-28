/*
 *  synos-cc — Services: every synos service on this device, as one thing (R-MCP-1…4).
 *
 *  Both front ends stand on this: the command line (main.cpp) and the MCP server (../mcp/). It finds
 *  the services, runs a line against one, reads their API documents and collects their events. It
 *  knows no service by name except the shell, which is not built on svc/: it lacks `get`,
 *  and its document has another form. run() and document() make up for that, and stop doing so by
 *  themselves once the shell has it.
 *
 *  One Services belongs to one thread at a time (the MCP server guards it with a mutex).
 */
#pragma once
#include "ntwb/Json.h"
#include "svc/Client.h"
#include <map>
#include <memory>

namespace arstro
{
namespace cc
{
    using Json = ntwb::Json;
    constexpr const char *kShell = "shell";

    struct Found
    {
        std::string name, version, reason;  // reason: why it does not answer
        bool answers = false;
    };

    class Services
    {
    public:
        using Sink = std::function<void(const std::string &service, const std::string &event)>;

        /** With a sink, every service found is watched from then on, and again after it restarts. */
        explicit Services(Sink onEvent = {});

        /** Set before the first scan when an agent is the one speaking: the shell is told so on every
         *  new connection, and every line is marked the way the shell's document asks (R-MCP-12). */
        bool agent = false;

        /** Look in the runtime directory: new sockets are taken up, vanished ones let go. Never waits. */
        void scan();
        /** Scan, then ping them all at the same time, waiting for the slowest up to `timeoutMs`. */
        std::vector<Found> find(int timeoutMs = 1000);
        /** The sockets the last scan saw. */
        std::vector<std::string> names() const;
        /** Is there a socket of this name? Otherwise `error` names it and lists those there are. */
        bool known(const std::string &service, std::string &error);

        svc::Result run(const std::string &service, const std::string &line, int timeoutMs = 5000);

        /** The service's API document with, for each command, `readsOnly`. Null when it has none. */
        const Json &document(const std::string &service);
        /** True only when the document says this line's command reads and changes nothing. */
        bool isQuery(const std::string &service, const std::string &line);

        /** One merged document of every service that answers; the shell is always in it. */
        std::string api(bool json);
        /** Every model, each line with its service in front. False when one could not be read. */
        bool state(bool full, std::string &out);

        /** Read what has arrived, waiting up to `timeoutMs` for the first of it. */
        void pump(int timeoutMs);

    private:
        struct Peer
        {
            std::unique_ptr<svc::Client> client;
            unsigned greeted = 0, documented = 0;  // the connection each was done for
            Json document;
        };
        void hello(const std::string &name, Peer &p);
        /** THE MARK: what goes in front of an agent's line to this service, "" for nothing. */
        std::string mark(const std::string &service);

        Sink mSink;
        std::map<std::string, Peer> mPeers;
    };

    /** Words from argv as one line. One word is a whole line already; several are quoted where the
     *  grammar needs it, so `set label="two words"` typed in a shell arrives as it was meant. */
    std::string joinWords(const std::vector<std::string> &words);
}
}
