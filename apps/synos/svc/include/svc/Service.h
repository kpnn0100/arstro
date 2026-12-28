/*
 *  synos_svc — Service: one process with commands in, a model and events out (R-SYNOS-10).
 *
 *  Declare the tables, then drive it: run(line) in a test, listen() + serve() in a program, or
 *  fds() + step(0) inside a loop you own. README.md has a complete example.
 *
 *  THREADS. Everything here belongs to the one thread that drives the service, except post() and
 *  stop(), which any thread may call. Join your workers before the Service is destroyed.
 */
#pragma once
#include "svc/Codec.h"
#include <functional>
#include <memory>
#include <poll.h>

namespace arstro
{
namespace svc
{
    struct Info
    {
        std::string name;     // "clock": the socket is clock.sock, the program synos-clock
        std::string version;
        std::string help;     // one sentence, at the top of the API document
    };

    /** What one line gave. */
    struct Result
    {
        bool ok = false;
        std::vector<std::string> lines;
        std::string error;
        std::string text() const;   // the lines, each ended with a line break
    };

    /** What a command handler answers with. Doing nothing means "ok". */
    class Reply
    {
    public:
        void line(std::string l) { mResult.lines.push_back(std::move(l)); }
        void record(const std::string &name, const Pairs &fields);
        /** Many lines at once. */
        void text(const std::string &t);
        /** Refuse the command. The caller must then not have changed anything. */
        void fail(std::string why) { mResult.ok = false; mResult.error = std::move(why); }

    private:
        friend class Service;
        Result mResult{true, {}, ""};
    };

    class Service
    {
    public:
        using Handler = std::function<void(const Args &, Reply &)>;

        explicit Service(Info info);
        ~Service();
        Service(const Service &) = delete;
        Service &operator=(const Service &) = delete;

        // ── declare (before start) ──────────────────────────────────────────────────────────
        void command(std::string name, std::vector<Field> args, std::string help, Handler run);
        /** A command that only reads: its success leaves lastError alone (R-SVC-7). */
        void query(std::string name, std::vector<Field> args, std::string help, Handler run);
        void event(std::string name, std::vector<Field> fields, std::string help);
        /** A model field and the function that reads it. optional() allows an empty value. */
        void field(Field f, std::function<Value()> read);
        /** A list in the model, one row for each thing. */
        void list(std::string name, std::vector<Field> fields, std::string help, std::function<std::vector<Pairs>()> read);
        /** A settable key. The library holds the value: read it with text()/number()/... */
        void setting(Field f);
        /** Called with every changed key BEFORE any of them changes. Apply them, or return false
         *  with a reason and nothing changes. One hook; the last one given counts. */
        void onSet(std::function<bool(const Args &changes, std::string &error)> apply);
        /** Open devices here, not in a constructor: `--api` never gets this far. False stops the
         *  program — for a missing device prefer a model field that says why (R-SYNOS-9). */
        void onStart(std::function<bool(std::string &error)> start);
        void onStop(std::function<void()> stop);

        // ── use ─────────────────────────────────────────────────────────────────────────────
        /** The value of a settable key. */
        std::string text(const std::string &key) const;
        double number(const std::string &key) const;
        int64_t integer(const std::string &key) const;
        bool flag(const std::string &key) const;
        /** The same as a `set` line: checked, all or nothing, with events. */
        bool set(const Pairs &changes, std::string &error);
        /** Send an event. One that does not match its table becomes a fault() instead. */
        void emit(const std::string &name, const Pairs &fields = {});
        /** Something went wrong that no command caused: `[evt] error` and lastError. */
        void fault(const std::string &message);
        const std::string &lastError() const;

        /** From any thread: run this on the service's thread, in order. */
        void post(std::function<void()> fn);
        void post(std::string event, Pairs fields);

        /** Call `fn` every `ms`. A late tick is not repeated to catch up. */
        void every(int ms, std::function<void()> fn);
        /** Let the loop wait on a descriptor of yours too. */
        void addFd(int fd, short events, std::function<void(short revents)> fn);
        void removeFd(int fd);

        // ── drive ───────────────────────────────────────────────────────────────────────────
        /** One line, here and now: what the socket does, without a socket. */
        Result run(const std::string &line);
        /** Every event as it is sent. */
        void subscribe(std::function<void(const Event &)> fn);
        std::vector<std::string> state(bool full = false);
        const Spec &spec() const;

        /** Load the settable keys from this file and keep it up to date, half a second after the
         *  last change and at the end. False when it exists but cannot be read; the defaults stand. */
        bool settingsFile(const std::string &path, std::string &error);
        /** Check the tables, then call onStart. */
        bool start(std::string &error);
        /** Call onStop, write the settings, answer what is pending, remove the socket. */
        void finish();

        /** Open the control socket; "" means socketPath(name). */
        bool listen(const std::string &path, std::string &error);
        const std::string &listeningAt() const;

        /** For a loop you own: wait on these for at most timeoutMs() (-1: for ever), then step(0). */
        std::vector<pollfd> fds() const;
        int timeoutMs() const;
        /** Wait up to `timeoutMs` (-1: until something happens), do everything that is due.
         *  False once stop() was called. */
        bool step(int timeoutMs);
        /** step() until stop(), SIGINT or SIGTERM. Pass false to leave the signals alone. */
        void serve(bool handleSignals = true);
        void stop();

        /** How many bytes a client may leave unread before it is held back or dropped. */
        void setClientLimit(size_t bytes);
        size_t clients() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> d;
    };
}
}
