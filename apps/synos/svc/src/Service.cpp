#include "svc/Service.h"
#include "svc/Log.h"
#include "svc/Paths.h"
#include "svc/Settings.h"
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <mutex>
#include <set>
#include <stdexcept>
#include <sys/eventfd.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace arstro
{
namespace svc
{
    using Clock = std::chrono::steady_clock;
    using std::chrono::milliseconds;

    namespace
    {
        constexpr size_t kMaxLine = 64 * 1024;   // one command line
        constexpr size_t kMaxClients = 64;
        constexpr int kLinesPerTurn = 32;        // then the other clients get theirs
        constexpr milliseconds kSaveQuiet{500};  // R-SVC-19: this long without a change ...
        constexpr milliseconds kSaveLatest{5000}; // ... but never later than this
        constexpr milliseconds kGoodbye{200};    // for the last replies when the service ends

        // The signal handler may only touch these.
        std::atomic<int> gSignalFd{-1};
        volatile std::sig_atomic_t gSignalled = 0;
        void onSignal(int)
        {
            const int keep = errno;
            gSignalled = 1;
            const uint64_t one = 1;
            const int fd = gSignalFd.load();
            if (fd >= 0) (void)!::write(fd, &one, sizeof one);
            errno = keep;
        }

        void splitLines(const std::string &t, std::vector<std::string> &out)
        {
            size_t at = 0;
            for (size_t nl; (nl = t.find('\n', at)) != std::string::npos; at = nl + 1) out.push_back(t.substr(at, nl - at));
            if (at < t.size()) out.push_back(t.substr(at));
        }
    }

    std::string Result::text() const
    {
        std::string o;
        for (const std::string &l : lines) o += l + "\n";
        return o;
    }
    void Reply::text(const std::string &t) { splitLines(t, mResult.lines); }
    void Reply::record(const std::string &name, const Pairs &fields)
    {
        Record r;
        r.name = name;
        for (const auto &p : fields) r.fields.emplace_back(p.first, p.second.text);
        line(formatRecord(r));
    }

    // ── what is behind it ────────────────────────────────────────────────────────────────────
    struct Conn
    {
        int fd = -1;
        int id = 0;
        std::string in, out;
        size_t allowance = 0;    // reply bytes in `out`: asked for, so not held against a watcher
        bool watching = false;
        bool eof = false;        // it will send nothing more, but may still read
        bool closing = false;    // close once `out` is written
        bool dead = false;
        std::string dropped;     // the reason, when WE ended it
    };
    struct Tick { milliseconds period; Clock::time_point next; std::function<void()> fn; };
    struct UserFd { int fd; short events; std::function<void(short)> fn; };

    struct Service::Impl
    {
        Service &self;
        Spec spec;
        std::vector<Handler> handlers;                       // beside spec.commands
        std::vector<std::function<Value()>> readers;         // beside spec.model
        std::vector<std::function<std::vector<Pairs>()>> listReaders;  // beside spec.lists
        std::vector<std::string> values;                     // beside spec.settings
        std::vector<std::function<void(const Event &)>> subscribers;
        std::function<bool(const Args &, std::string &)> apply;
        std::function<bool(std::string &)> starting;
        std::function<void()> stopping;
        std::string lastError;
        std::set<std::string> reported;                      // model mistakes, said once

        std::string settingsFile;
        bool dirty = false, started = false, inStep = false;
        Clock::time_point dirtySince, dirtyLast;

        int wake = -1, listenFd = -1, lockFd = -1;
        std::string path;
        dev_t sockDev = 0;
        ino_t sockIno = 0;
        Clock::time_point acceptAgain;
        std::vector<std::unique_ptr<Conn>> conns;
        Conn *current = nullptr;                             // whose line is running
        int nextId = 1;
        size_t limit = 256 * 1024;
        std::vector<Tick> ticks;
        std::vector<UserFd> userFds;

        std::mutex postLock;
        std::vector<std::function<void()>> posts;            // guarded by postLock
        std::atomic<bool> stop{false};

        explicit Impl(Service &s) : self(s) {}

        // ── running lines ───────────────────────────────────────────────────────────────────
        void clearError() { lastError.clear(); reported.clear(); }

        Result execute(const std::string &line)
        {
            Command c;
            Result r;
            if (!parseCommand(spec, line, c, r.error)) { reject(line, r.error); return r; }
            Reply reply;
            const Handler &h = handlers[(size_t)(c.spec - spec.commands.data())];
            const bool query = c.spec->query;
            try { h(c.args, reply); }
            catch (const std::exception &e) { reply.fail(std::string("internal error: ") + e.what()); }
            r = std::move(reply.mResult);
            if (!r.ok)
            {
                if (r.error.empty()) r.error = "refused";
                reject(line, r.error);
            }
            else if (!query)
            {
                clearError();
                noteOften("commands", "command " + (line.size() > 400 ? line.substr(0, 400) + "..." : line));
            }
            return r;
        }

        void reject(const std::string &line, const std::string &why)
        {
            lastError = why;
            const std::string shown = maskSecrets(line);
            self.emit("rejected", {{"line", shown.size() > 200 ? shown.substr(0, 200) + "..." : shown}, {"message", why}});
        }

        void guarded(const std::function<void()> &fn)
        {
            try { fn(); }
            catch (const std::exception &e) { self.fault(std::string("internal error: ") + e.what()); }
        }

        // ── the model ───────────────────────────────────────────────────────────────────────
        void modelMistake(const std::string &what)
        {
            if (reported.insert(what).second) self.fault("model: " + what);
        }
        std::string fieldLine(size_t i)
        {
            const Field &f = spec.model[i];
            const std::string raw = readers[i]().text;
            std::string v, bad;
            if ((raw.empty() && !f.required) || !checkValue(f, raw, v, bad)) v = raw;
            if (!bad.empty()) modelMistake(bad);
            return f.name + "=" + quoteValue(v);
        }
        void listLines(size_t i, bool full, std::vector<std::string> &out)
        {
            const ListSpec &l = spec.lists[i];
            for (const Pairs &row : listReaders[i]())
            {
                for (const auto &p : row)
                    if (std::none_of(l.fields.begin(), l.fields.end(), [&](const Field &f) { return f.name == p.first; }))
                        modelMistake("list '" + l.name + "' has no field '" + p.first + "'");
                Record r;
                r.name = l.name;
                for (const Field &f : l.fields)
                {
                    if (f.isVolatile && !full) continue;
                    const auto p = std::find_if(row.begin(), row.end(), [&](const auto &x) { return x.first == f.name; });
                    if (p == row.end())
                    {
                        if (f.required) modelMistake("list '" + l.name + "' needs the field '" + f.name + "'");
                        continue;
                    }
                    std::string v, bad;
                    if (!checkValue(f, p->second.text, v, bad)) { modelMistake("list '" + l.name + "' " + bad); v = p->second.text; }
                    r.fields.emplace_back(f.name, v);
                }
                out.push_back(formatRecord(r));
            }
        }
        bool get(const std::string &key, Reply &r)
        {
            std::string known;
            for (size_t i = 0; i < spec.model.size(); ++i)
            {
                if (spec.model[i].name == key) { r.line(fieldLine(i)); return true; }
                known += (known.empty() ? "" : ", ") + spec.model[i].name;
            }
            for (size_t i = 0; i < spec.settings.size(); ++i)
            {
                if (spec.settings[i].name == key) { r.line(key + "=" + quoteValue(values[i])); return true; }
                known += ", " + spec.settings[i].name;
            }
            for (size_t i = 0; i < spec.lists.size(); ++i)
            {
                if (spec.lists[i].name == key) { listLines(i, true, r.mResult.lines); return true; }
                known += ", " + spec.lists[i].name;
            }
            r.fail("unknown key '" + key + "' — keys: " + known);
            return false;
        }
        size_t settingIndex(const std::string &key) const
        {
            for (size_t i = 0; i < spec.settings.size(); ++i)
                if (spec.settings[i].name == key) return i;
            throw std::logic_error("no settable key '" + key + "'");
        }
        /** `a` was checked by the parser. Nothing changes until the author's hook agreed. */
        bool change(const Args &a, std::string &error)
        {
            Args changes;
            for (const auto &p : a.given)
                if (values[settingIndex(p.first)] != p.second) changes.given.push_back(p);
            if (changes.given.empty()) return true;
            if (apply && !apply(changes, error))
            {
                if (error.empty()) error = "the change was refused";
                return false;
            }
            for (const auto &p : changes.given) values[settingIndex(p.first)] = p.second;
            const auto now = Clock::now();
            if (!dirty) dirtySince = now;
            dirtyLast = now;
            dirty = true;
            for (const auto &p : changes.given) self.emit("setting.changed", {{"key", p.first}, {"value", p.second}});
            return true;
        }
        Clock::time_point saveAt() const { return std::min(dirtyLast + kSaveQuiet, dirtySince + kSaveLatest); }
        void save()
        {
            dirty = false;
            if (settingsFile.empty()) return;
            Pairs p;
            for (size_t i = 0; i < values.size(); ++i)
            {
                std::string def, ignored;
                checkValue(spec.settings[i], spec.settings[i].defText, def, ignored);
                if (values[i] != def) p.emplace_back(spec.settings[i].name, values[i]);
            }
            std::string error;
            if (!saveSettings(settingsFile, p, error)) self.fault("the settings are not saved: " + error);
        }

        // ── connections ─────────────────────────────────────────────────────────────────────
        void flush(Conn &c)
        {
            size_t at = 0;
            while (at < c.out.size())
            {
                const ssize_t n = ::send(c.fd, c.out.data() + at, c.out.size() - at, MSG_NOSIGNAL | MSG_DONTWAIT);
                if (n > 0) { at += (size_t)n; continue; }
                if (n < 0 && errno == EINTR) continue;
                if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
                c.dead = true;
                break;
            }
            c.out.erase(0, at);
            if (c.out.empty()) c.allowance = 0;
        }
        void sendEvent(Conn &c, const std::string &line)
        {
            if (c.dead || c.closing) return;
            c.out += line;
            if (c.out.size() <= limit + c.allowance) return;
            flush(c);  // a burst inside one handler is not the watcher's fault
            if (!c.dead && c.out.size() > limit + c.allowance) { c.dead = true; c.dropped = "stalled"; }
        }
        void answer(Conn &c, const std::string &bytes)
        {
            c.out += bytes;
            c.allowance += bytes.size();
        }
        static bool hasLine(const Conn &c) { return c.in.find('\n') != std::string::npos; }
        /** Has a line that can run now, whether or not the socket has news. */
        bool ready(const Conn &c) const { return !c.closing && c.out.size() < limit && hasLine(c); }
        void runLines(Conn &c)
        {
            size_t at = 0;
            // One that asks but does not read waits here, in its own buffer (R-SVC-13).
            for (int n = 0; n < kLinesPerTurn && !c.dead && !c.closing && c.out.size() < limit; ++n)
            {
                const size_t nl = c.in.find('\n', at);
                if (nl == std::string::npos) break;
                std::string line = c.in.substr(at, nl - at);
                at = nl + 1;
                if (!line.empty() && line.back() == '\r') line.pop_back();
                Conn *before = current;
                current = &c;
                const Result r = execute(line);
                current = before;
                answer(c, encodeReply(r.lines, r.ok, r.error));
            }
            c.in.erase(0, at);
            if (c.in.size() > kMaxLine && !hasLine(c) && !c.closing)
            {
                answer(c, encodeReply({}, false, "the line is longer than " + std::to_string(kMaxLine) + " bytes"));
                c.closing = true;
                c.dropped = "line-too-long";
                c.in.clear();
            }
        }
        void serveConn(Conn &c, short revents)
        {
            if (revents & (POLLERR | POLLNVAL)) c.dead = true;
            if (revents & POLLIN)
            {
                char buf[16384];
                const ssize_t n = ::recv(c.fd, buf, sizeof buf, MSG_DONTWAIT);
                if (n > 0) c.in.append(buf, (size_t)n);
                else if (n == 0) c.eof = true;
                else if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) c.dead = true;
            }
            else if (revents & POLLHUP) c.dead = true;
            if (c.dead) return;
            flush(c);
            runLines(c);
            flush(c);
            // A line cut off by the end of the input is never run: `set gain=0.55` may have become
            // `set gain=0.5`.
            if (c.eof && !hasLine(c) && !c.watching) c.closing = true;
            if (c.closing && c.out.empty()) c.dead = true;
        }
        short wants(const Conn &c) const
        {
            short e = 0;
            if (!c.eof && !c.closing && c.out.size() < limit && !hasLine(c)) e |= POLLIN;
            if (!c.out.empty()) e |= POLLOUT;
            return e;
        }
        void acceptAll()
        {
            for (;;)
            {
                const int fd = ::accept4(listenFd, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK);
                if (fd < 0)
                {
                    if (errno == EINTR || errno == ECONNABORTED) continue;
                    // Out of descriptors: the listener stays readable, so without a rest this
                    // would be a loop at full speed.
                    if (errno != EAGAIN && errno != EWOULDBLOCK) acceptAgain = Clock::now() + milliseconds(1000);
                    return;
                }
                if (conns.size() >= kMaxClients)
                {
                    const std::string no = encodeReply({}, false, "too many clients");
                    (void)!::send(fd, no.data(), no.size(), MSG_NOSIGNAL);
                    ::close(fd);
                    continue;
                }
                conns.push_back(std::make_unique<Conn>());
                conns.back()->fd = fd;
                conns.back()->id = nextId++;
            }
        }
        void reap()
        {
            Pairs gone;
            for (size_t i = 0; i < conns.size();)
            {
                Conn &c = *conns[i];
                if (!c.dead) { ++i; continue; }
                if (!c.dropped.empty()) gone.emplace_back(c.dropped, c.id);
                ::close(c.fd);
                conns.erase(conns.begin() + (long)i);
            }
            for (const auto &g : gone) self.emit("client.dropped", {{"client", g.second}, {"reason", g.first}});
        }
        void closeSocket()
        {
            for (auto &c : conns) ::close(c->fd);
            conns.clear();
            if (listenFd >= 0)
            {
                ::close(listenFd);
                listenFd = -1;
                struct stat st{};
                if (::lstat(path.c_str(), &st) == 0 && st.st_dev == sockDev && st.st_ino == sockIno) ::unlink(path.c_str());
            }
            // The lock FILE stays: removing it would let two starters lock two different files.
            if (lockFd >= 0) { ::close(lockFd); lockFd = -1; }
            path.clear();
        }
        void runPosts()
        {
            std::vector<std::function<void()>> now;
            {
                std::lock_guard<std::mutex> g(postLock);
                now.swap(posts);
            }
            for (const auto &fn : now) guarded(fn);
        }
    };

    // ── declare ──────────────────────────────────────────────────────────────────────────────
    Service::Service(Info info) : d(new Impl(*this))
    {
        d->spec.name = std::move(info.name);
        d->spec.version = std::move(info.version);
        d->spec.help = std::move(info.help);
        d->wake = ::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
        if (d->wake < 0) throw std::runtime_error(std::string("eventfd: ") + std::strerror(errno));

        query("api", {svc::flag("json").help("The machine form.")}, "This document, from the running service.",
              [this](const Args &a, Reply &r) { r.text(a.flag("json") ? apiJson(d->spec) : apiMarkdown(d->spec)); });
        query("state", {svc::flag("full").help("Also the fields marked transient.")}, "The whole model, one line for each fact.",
              [this](const Args &a, Reply &r) { r.mResult.lines = state(a.flag("full")); });
        query("get", {svc::text("key").help("A model field, a settable key or a list.")}, "One of them, as key=value; a list gives one line for each row.",
              [this](const Args &a, Reply &r) { d->get(a.text("key"), r); });
        command("set", {}, "Change settable keys, all of them or none.", [this](const Args &a, Reply &r) {
            std::string error;
            if (!d->change(a, error)) r.fail(error);
        });
        d->spec.commands.back().setsKeys = true;
        query("watch", {}, "Send every event on this connection from now on, until it closes.", [this](const Args &, Reply &r) {
            if (d->current) d->current->watching = true;
            else r.fail("watch needs a connection to the socket");
        });
        query("ping", {}, "Answers pong.", [](const Args &, Reply &r) { r.line("pong"); });
        query("version", {}, "The name and version of the service.", [this](const Args &, Reply &r) { r.line("synos-" + d->spec.name + " " + d->spec.version); });
        query("help", {}, "Every command, one line each.", [this](const Args &, Reply &r) {
            for (const CommandSpec &c : d->spec.commands)
            {
                const std::string g = grammar(c);
                r.line(c.name + (g.empty() ? "" : " " + g) + "  — " + c.help);
            }
        });

        event("rejected", {svc::text("line"), svc::text("message")}, "A command was refused. The message is also kept in lastError.");
        event("error", {svc::text("message")}, "Something went wrong that no command caused. Also kept in lastError.");
        event("setting.changed", {svc::text("key"), svc::text("value")}, "A settable key has a new value.");
        event("setting.ignored", {svc::text("key"), svc::text("reason")}, "A line of the settings file was not used.");
        event("client.dropped", {svc::integer("client"), choice("reason", {"stalled", "line-too-long"})}, "The service closed a connection.");
        field(svc::text("lastError").help("Why the last command was refused, or the last error. Cleared by the next command that changes something."),
              [this] { return Value(d->lastError); });
    }
    Service::~Service()
    {
        finish();
        ::close(d->wake);
    }

    void Service::command(std::string name, std::vector<Field> args, std::string help, Handler run)
    {
        CommandSpec c;
        c.name = std::move(name);
        c.args = std::move(args);
        c.help = std::move(help);
        d->spec.commands.push_back(std::move(c));
        d->handlers.push_back(std::move(run));
    }
    void Service::query(std::string name, std::vector<Field> args, std::string help, Handler run)
    {
        command(std::move(name), std::move(args), std::move(help), std::move(run));
        d->spec.commands.back().query = true;
    }
    void Service::event(std::string name, std::vector<Field> fields, std::string help)
    {
        d->spec.events.push_back({std::move(name), std::move(fields), std::move(help)});
    }
    void Service::field(Field f, std::function<Value()> read)
    {
        d->spec.model.push_back(std::move(f));
        d->readers.push_back(std::move(read));
    }
    void Service::list(std::string name, std::vector<Field> fields, std::string help, std::function<std::vector<Pairs>()> read)
    {
        d->spec.lists.push_back({std::move(name), std::move(fields), std::move(help)});
        d->listReaders.push_back(std::move(read));
    }
    void Service::setting(Field f)
    {
        std::string v = f.defText, canonical, ignored;
        if (checkValue(f, v, canonical, ignored)) v = canonical;  // a bad default stops start()
        d->values.push_back(v);
        d->spec.settings.push_back(std::move(f));
    }
    void Service::onSet(std::function<bool(const Args &, std::string &)> apply) { d->apply = std::move(apply); }
    void Service::onStart(std::function<bool(std::string &)> start) { d->starting = std::move(start); }
    void Service::onStop(std::function<void()> stop) { d->stopping = std::move(stop); }

    // ── use ──────────────────────────────────────────────────────────────────────────────────
    std::string Service::text(const std::string &key) const { return d->values[d->settingIndex(key)]; }
    static Args one(const std::string &key, const std::string &value)
    {
        Args a;
        a.given.emplace_back(key, value);
        return a;
    }
    double Service::number(const std::string &key) const { return one(key, text(key)).number(key); }
    int64_t Service::integer(const std::string &key) const { return one(key, text(key)).integer(key); }
    bool Service::flag(const std::string &key) const { return text(key) == "true"; }

    bool Service::set(const Pairs &changes, std::string &error)
    {
        std::string line = "set";
        for (const auto &p : changes) line += " " + p.first + "=" + quoteValue(p.second.text);
        Command c;
        return parseCommand(d->spec, line, c, error) && d->change(c.args, error);
    }

    void Service::emit(const std::string &name, const Pairs &fields)
    {
        Event e;
        std::string error;
        if (!makeEvent(d->spec, name, fields, e, error)) { fault(error); return; }
        noteOften(e.name, "event " + formatRecord(e));
        for (size_t i = 0; i < d->subscribers.size(); ++i) d->subscribers[i](e);
        std::string line;
        for (auto &c : d->conns)
        {
            if (!c->watching) continue;
            if (line.empty()) line = "[evt] " + formatRecord(e) + "\n";
            d->sendEvent(*c, line);
        }
    }
    void Service::fault(const std::string &message)
    {
        d->lastError = message;
        emit("error", {{"message", message}});
    }
    const std::string &Service::lastError() const { return d->lastError; }

    void Service::post(std::function<void()> fn)
    {
        {
            std::lock_guard<std::mutex> g(d->postLock);
            d->posts.push_back(std::move(fn));
        }
        const uint64_t n = 1;
        (void)!::write(d->wake, &n, sizeof n);
    }
    void Service::post(std::string event, Pairs fields)
    {
        post([this, event = std::move(event), fields = std::move(fields)] { emit(event, fields); });
    }
    void Service::stop()
    {
        d->stop = true;
        const uint64_t n = 1;
        (void)!::write(d->wake, &n, sizeof n);
    }

    void Service::every(int ms, std::function<void()> fn)
    {
        const milliseconds p{std::max(1, ms)};
        d->ticks.push_back({p, Clock::now() + p, std::move(fn)});
    }
    void Service::addFd(int fd, short events, std::function<void(short)> fn)
    {
        removeFd(fd);
        d->userFds.push_back({fd, events, std::move(fn)});
    }
    void Service::removeFd(int fd)
    {
        auto &v = d->userFds;
        v.erase(std::remove_if(v.begin(), v.end(), [fd](const UserFd &u) { return u.fd == fd; }), v.end());
    }

    // ── drive ────────────────────────────────────────────────────────────────────────────────
    Result Service::run(const std::string &line)
    {
        Conn *before = d->current;
        d->current = nullptr;  // a handler that runs a line is not the client it works for
        Result r = d->execute(line);
        d->current = before;
        return r;
    }
    void Service::subscribe(std::function<void(const Event &)> fn) { d->subscribers.push_back(std::move(fn)); }
    const Spec &Service::spec() const { return d->spec; }

    std::vector<std::string> Service::state(bool full)
    {
        std::vector<std::string> out;
        for (size_t i = 0; i < d->spec.model.size(); ++i)
            if (full || !d->spec.model[i].isVolatile) out.push_back(d->fieldLine(i));
        for (size_t i = 0; i < d->spec.lists.size(); ++i) d->listLines(i, full, out);
        for (size_t i = 0; i < d->spec.settings.size(); ++i)
            out.push_back("setting " + d->spec.settings[i].name + "=" + quoteValue(d->values[i]));
        return out;
    }

    bool Service::settingsFile(const std::string &path, std::string &error)
    {
        Pairs values;
        std::vector<IgnoredLine> ignored;
        // Unreadable is not the same as absent: do not write over what could not be read.
        if (!loadSettings(path, d->spec.settings, values, ignored, error)) return false;
        for (const auto &p : values) d->values[d->settingIndex(p.first)] = p.second.text;
        d->settingsFile = path;
        for (const IgnoredLine &i : ignored)
        {
            d->lastError = path + ": " + i.key + ": " + i.reason;
            emit("setting.ignored", {{"key", i.key}, {"reason", i.reason}});
        }
        return true;
    }

    bool Service::start(std::string &error)
    {
        const std::vector<std::string> bad = checkSpec(d->spec);
        if (!bad.empty())
        {
            error = "the tables of synos-" + d->spec.name + " are wrong:";
            for (const std::string &b : bad) error += "\n  " + b;
            return false;
        }
        if (d->starting && !d->starting(error))
        {
            if (error.empty()) error = "could not start";
            return false;
        }
        d->started = true;
        return true;
    }

    void Service::finish()
    {
        if (d->started && d->stopping) d->guarded(d->stopping);
        d->started = false;
        if (d->dirty) d->save();
        const auto until = Clock::now() + kGoodbye;
        for (auto &c : d->conns)
        {
            d->flush(*c);
            while (!c->dead && !c->out.empty() && Clock::now() < until)
            {
                pollfd p{c->fd, POLLOUT, 0};
                ::poll(&p, 1, 10);
                d->flush(*c);
            }
        }
        d->closeSocket();
    }

    bool Service::listen(const std::string &wanted, std::string &error)
    {
        if (d->listenFd >= 0) { error = "already listening at " + d->path; return false; }
        const std::string path = wanted.empty() ? socketPath(d->spec.name) : wanted;
        sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        if (path.size() >= sizeof addr.sun_path)
        {
            error = "the socket path is " + std::to_string(path.size()) + " bytes and the limit is " +
                    std::to_string(sizeof addr.sun_path - 1) + ": " + path;
            return false;
        }
        std::memcpy(addr.sun_path, path.c_str(), path.size() + 1);
        if (wanted.empty() && (!makeDirs(runtimeDir(), error) || !trustRuntimeDir(error))) return false;

        const std::string running = "synos-" + d->spec.name + " is already running at " + path;
        const auto failed = [&](const std::string &why) {
            error = why;
            if (d->listenFd >= 0) { ::close(d->listenFd); d->listenFd = -1; }
            if (d->lockFd >= 0) { ::close(d->lockFd); d->lockFd = -1; }
            return false;
        };
        const auto sys = [&](const char *what) { return failed(std::string(what) + " " + path + ": " + std::strerror(errno)); };

        // The lock decides between two that start at the same moment; the kernel frees it when a
        // process dies, however it dies.
        d->lockFd = ::open((path + ".lock").c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
        if (d->lockFd < 0) return sys("cannot lock");
        if (::flock(d->lockFd, LOCK_EX | LOCK_NB) != 0) return errno == EWOULDBLOCK ? failed(running) : sys("cannot lock");

        d->listenFd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
        if (d->listenFd < 0) return sys("cannot make a socket for");
        struct stat st{};
        if (::lstat(path.c_str(), &st) == 0)
        {
            if (!S_ISSOCK(st.st_mode)) return failed(path + " exists and is not a socket");
            const int probe = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
            if (probe < 0) return sys("cannot make a socket for");
            const int rc = ::connect(probe, (const sockaddr *)&addr, sizeof addr);
            const int why = errno;
            ::close(probe);
            if (rc == 0 || why == EAGAIN) return failed(running);
            if (why != ECONNREFUSED) { errno = why; return sys("cannot check"); }
            if (::unlink(path.c_str()) != 0) return sys("cannot replace");
        }
        if (::bind(d->listenFd, (const sockaddr *)&addr, sizeof addr) != 0) return sys("cannot listen at");
        // Before listen(), so nobody can connect in between.
        if (::chmod(path.c_str(), 0600) != 0 || ::listen(d->listenFd, 64) != 0 || ::lstat(path.c_str(), &st) != 0)
        {
            const int why = errno;
            ::unlink(path.c_str());
            errno = why;
            return sys("cannot listen at");
        }
        d->sockDev = st.st_dev;
        d->sockIno = st.st_ino;
        d->path = path;
        return true;
    }
    const std::string &Service::listeningAt() const { return d->path; }

    std::vector<pollfd> Service::fds() const
    {
        std::vector<pollfd> p{{d->wake, POLLIN, 0}};
        // Always present, so step() can count on the order; events 0 while it rests.
        p.push_back({d->listenFd, (short)(Clock::now() >= d->acceptAgain ? POLLIN : 0), 0});
        for (const UserFd &u : d->userFds) p.push_back({u.fd, u.events, 0});
        for (const auto &c : d->conns) p.push_back({c->fd, d->wants(*c), 0});
        return p;
    }

    int Service::timeoutMs() const
    {
        bool any = false;
        Clock::time_point at;
        const auto due = [&](Clock::time_point t) { if (!any || t < at) at = t; any = true; };
        const auto now = Clock::now();
        for (const Tick &t : d->ticks) due(t.next);
        if (d->dirty) due(d->saveAt());
        if (d->acceptAgain > now) due(d->acceptAgain);
        for (const auto &c : d->conns)
            if (d->ready(*c)) return 0;
        if (!any) return -1;
        if (at <= now) return 0;
        // Rounded up, so it does not wake just before the time and spin.
        return (int)std::chrono::ceil<milliseconds>(at - now).count();
    }

    bool Service::step(int timeout)
    {
        if (d->inStep) throw std::logic_error("Service::step called from inside step");
        struct Mark { bool &b; explicit Mark(bool &x) : b(x) { b = true; } ~Mark() { b = false; } } mark(d->inStep);

        const int due = timeoutMs();
        if (due >= 0 && (timeout < 0 || due < timeout)) timeout = due;
        std::vector<pollfd> p = fds();
        const std::vector<UserFd> users = d->userFds;   // a callback may add or remove
        const size_t clientsPolled = d->conns.size();
        if (::poll(p.data(), p.size(), d->stop ? 0 : timeout) < 0)
            for (pollfd &x : p) x.revents = 0;           // interrupted: do what is due by time

        if (p[0].revents)
        {
            uint64_t n;
            (void)!::read(d->wake, &n, sizeof n);
        }
        d->runPosts();
        for (size_t i = 0; i < users.size(); ++i)
        {
            const short got = p[2 + i].revents;
            const bool still = std::any_of(d->userFds.begin(), d->userFds.end(), [&](const UserFd &u) { return u.fd == users[i].fd; });
            if (got && still) d->guarded([&] { users[i].fn(got); });
        }
        for (size_t i = 0; i < clientsPolled; ++i)
        {
            const short got = p[2 + users.size() + i].revents;
            if (got || d->ready(*d->conns[i])) d->serveConn(*d->conns[i], got);
        }
        if (p[1].revents) d->acceptAll();

        const auto now = Clock::now();
        for (size_t i = 0; i < d->ticks.size(); ++i)
        {
            if (d->ticks[i].next > now) continue;
            Tick &t = d->ticks[i];
            t.next += t.period;
            if (t.next <= now) t.next = now + t.period;
            const auto fn = t.fn;  // it may call every(), which moves the vector
            d->guarded(fn);
        }
        if (d->dirty && Clock::now() >= d->saveAt()) d->save();

        for (auto &c : d->conns)
            if (!c->dead && !c->out.empty()) d->flush(*c);
        d->reap();
        return !d->stop;
    }

    void Service::serve(bool handleSignals)
    {
        struct sigaction mine{}, oldInt{}, oldTerm{};
        if (handleSignals)
        {
            gSignalled = 0;
            gSignalFd = d->wake;
            mine.sa_handler = onSignal;
            sigemptyset(&mine.sa_mask);
            ::sigaction(SIGINT, &mine, &oldInt);
            ::sigaction(SIGTERM, &mine, &oldTerm);
        }
        while (step(-1))
            if (handleSignals && gSignalled) break;
        if (handleSignals)
        {
            ::sigaction(SIGINT, &oldInt, nullptr);
            ::sigaction(SIGTERM, &oldTerm, nullptr);
            gSignalFd = -1;
        }
    }

    void Service::setClientLimit(size_t bytes) { d->limit = bytes; }
    size_t Service::clients() const { return d->conns.size(); }
}
}
