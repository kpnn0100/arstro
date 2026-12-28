/*
 *  synos_svc — Client: the other end of a service's socket (R-SVC-16, R-SVC-17).
 *
 *  In a program:        Client c("clock");  Result r = c.run("transport start");
 *  In a frame loop:     c.watch(onEvent);  then every frame c.poll();  and c.send(line, onResult);
 *
 *  It connects by itself and again after the service restarts (a try every 250 ms). Nothing here
 *  but run() and wait() ever waits. One Client belongs to one thread. A callback may call send(),
 *  run() or watch(), but may not destroy the Client.
 */
#pragma once
#include "svc/Service.h"

namespace arstro
{
namespace svc
{
    class Client
    {
    public:
        /** `path` is for a service started with --socket; "" means socketPath(name). */
        explicit Client(std::string name, std::string path = "");
        ~Client();
        Client(const Client &) = delete;
        Client &operator=(const Client &) = delete;

        /** Send one line and wait for its reply. On a timeout the command may still have run. */
        Result run(const std::string &line, int timeoutMs = 2000);

        /** Never waits. `done` is called once, from a later poll()/wait()/run(): with the reply, or
         *  ok=false when the service is not there, went away, or did not answer in time.
         *  False when it could not be sent (done is still called). */
        bool send(const std::string &line, std::function<void(const Result &)> done = {}, int timeoutMs = 5000);
        /** Ask for events, on this connection and on every later one. */
        void watch(std::function<void(const Event &)> onEvent);

        /** Once a frame: connect if needed, write, read, call the callbacks. Never waits. */
        void poll();
        /** The same, waiting up to `timeoutMs` for something to happen. True if a callback ran. */
        bool wait(int timeoutMs);

        bool connected() const;
        /** Why it is not connected, or the last connection problem. "" when all is well. */
        const std::string &error() const;
        /** Goes up with every connection: when it changes, read the state again. */
        unsigned connections() const;
        /** For your own poll(); -1 when not connected. Changes when it reconnects. */
        int fd() const;
        void close();

    private:
        struct Impl;
        std::unique_ptr<Impl> d;
    };

    /** Is a service listening? */
    bool available(const std::string &name);

    /** The lines of `state`, read back. */
    struct State
    {
        explicit State(const std::vector<std::string> &lines = {});
        bool has(const std::string &key) const;
        /** A model field or a settable key. */
        std::string text(const std::string &key) const;
        double number(const std::string &key, double otherwise = 0) const;
        bool flag(const std::string &key) const;
        std::vector<Record> rows(const std::string &list) const;

    private:
        Record mValues;
        std::vector<Record> mRows;
    };
}
}
