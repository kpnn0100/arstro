#include "svc/Client.h"
#include "svc/Paths.h"
#include <cerrno>
#include <chrono>
#include <cstring>
#include <deque>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace arstro
{
namespace svc
{
    using Clock = std::chrono::steady_clock;
    using std::chrono::milliseconds;
    using Done = std::function<void(const Result &)>;

    namespace
    {
        constexpr milliseconds kRetry{250};
        constexpr size_t kMaxPending = 256;

        /** A connected descriptor, or -1 and why. A unix socket connects at once or not at all. */
        int connectTo(const std::string &path, std::string &error)
        {
            sockaddr_un addr{};
            addr.sun_family = AF_UNIX;
            if (path.size() >= sizeof addr.sun_path)
            {
                error = "the socket path is " + std::to_string(path.size()) + " bytes and the limit is " +
                        std::to_string(sizeof addr.sun_path - 1) + ": " + path;
                return -1;
            }
            std::memcpy(addr.sun_path, path.c_str(), path.size() + 1);
            const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
            if (fd < 0) { error = std::string("socket: ") + std::strerror(errno); return -1; }
            if (::connect(fd, (const sockaddr *)&addr, sizeof addr) == 0) return fd;
            const int why = errno;
            ::close(fd);
            error = why == ENOENT || why == ECONNREFUSED ? "not running (" + path + ")"
                  : why == EAGAIN                        ? "too busy to answer (" + path + ")"
                                                         : "cannot reach " + path + ": " + std::strerror(why);
            return -1;
        }
        Result failure(const std::string &why)
        {
            Result r;
            r.error = why;
            return r;
        }
    }

    struct Client::Impl
    {
        struct Pending { Done done; Clock::time_point until; bool given = false; };

        std::string name, path;         // path "" = look at the environment at every connect
        int fd = -1;
        unsigned count = 0;
        std::string error, in, out;
        std::vector<std::string> lines; // of the reply being read
        std::deque<Pending> pending;    // the order of replies is the order of requests
        std::deque<std::function<void()>> ready;
        std::function<void(const Event &)> onEvent;
        Clock::time_point retryAt;

        void drop(const std::string &why)
        {
            if (fd >= 0) ::close(fd);
            fd = -1;
            error = why;
            retryAt = Clock::now() + kRetry;
            in.clear();
            out.clear();
            lines.clear();
            // Never sent again by us: it may have run (R-SVC-17).
            for (Pending &p : pending)
                if (!p.given && p.done) ready.push_back([done = std::move(p.done), r = failure(why)] { done(r); });
            pending.clear();
        }
        bool connect(bool now)
        {
            if (fd >= 0) return true;
            if (!now && Clock::now() < retryAt) return false;
            retryAt = Clock::now() + kRetry;
            if (path.empty() && !trustRuntimeDir(error)) return false;
            fd = connectTo(path.empty() ? socketPath(name) : path, error);
            if (fd < 0) { error = name + ": " + error; return false; }
            error.clear();
            ++count;
            if (onEvent) request("watch", {}, 5000);
            return true;
        }
        void request(const std::string &line, Done done, int timeoutMs)
        {
            out += line + "\n";
            pending.push_back({std::move(done), Clock::now() + milliseconds(timeoutMs)});
        }
        void write()
        {
            while (fd >= 0 && !out.empty())
            {
                const ssize_t n = ::send(fd, out.data(), out.size(), MSG_NOSIGNAL);
                if (n > 0) { out.erase(0, (size_t)n); continue; }
                if (n < 0 && errno == EINTR) continue;
                if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;
                // Read first what the service said before it went: it may be a last reply.
                out.clear();
                return;
            }
        }
        void read()
        {
            char buf[16384];
            // A few turns only: a service that talks without end may not hold a frame.
            for (int turn = 0; fd >= 0 && turn < 16; ++turn)
            {
                const ssize_t n = ::recv(fd, buf, sizeof buf, 0);
                if (n > 0)
                {
                    in.append(buf, (size_t)n);
                    take();
                    continue;
                }
                if (n < 0 && errno == EINTR) continue;
                if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;
                drop(name + ": the connection was lost");
            }
        }
        void take()
        {
            size_t at = 0;
            for (size_t nl; fd >= 0 && (nl = in.find('\n', at)) != std::string::npos; at = nl + 1)
            {
                std::string content;
                const WireLine kind = decodeLine(in.substr(at, nl - at), content);
                if (kind == WireLine::Payload) lines.push_back(content);
                else if (kind == WireLine::Event)
                {
                    Event e;
                    if (onEvent && parseRecord(content, e))
                        ready.push_back([this, e = std::move(e)] { const auto call = onEvent; call(e); });
                }
                else if (pending.empty())
                {
                    drop(name + ": " + (content.empty() ? "an answer to nothing" : content));
                    return;
                }
                else
                {
                    Pending p = std::move(pending.front());
                    pending.pop_front();
                    Result r;
                    r.ok = kind == WireLine::Ok;
                    r.lines.swap(lines);
                    r.error = content;
                    if (!p.given && p.done) ready.push_back([done = std::move(p.done), r = std::move(r)] { done(r); });
                }
            }
            in.erase(0, at);
        }
        void expire()
        {
            const auto now = Clock::now();
            for (Pending &p : pending)
            {
                if (p.given || p.until > now) continue;
                // It keeps its place: the late reply belongs to it and to nothing after it.
                p.given = true;
                if (p.done) ready.push_back([done = std::move(p.done), r = failure(name + ": no answer in time; the command may still have run")] { done(r); });
            }
        }
        bool dispatch()
        {
            bool any = false;
            // Only what is here now: a callback that sends on every reply may not hold a frame.
            for (size_t n = ready.size(); n > 0 && !ready.empty(); --n)
            {
                const auto fn = std::move(ready.front());
                ready.pop_front();
                fn();
                any = true;
            }
            return any;
        }
        bool pump(int timeoutMs, bool force)
        {
            connect(force);
            write();
            if (timeoutMs > 0 && ready.empty())
            {
                auto until = Clock::now() + milliseconds(timeoutMs);
                for (const Pending &p : pending)
                    if (!p.given) until = std::min(until, p.until);
                if (fd < 0) until = std::min(until, retryAt);
                const auto left = std::chrono::ceil<milliseconds>(until - Clock::now()).count();
                pollfd p{fd, (short)(POLLIN | (out.empty() ? 0 : POLLOUT)), 0};
                ::poll(&p, 1, left > 0 ? (int)left : 0);  // fd -1 is only a sleep
                write();
            }
            read();
            expire();
            return dispatch();
        }
    };

    Client::Client(std::string name, std::string path) : d(new Impl)
    {
        d->name = std::move(name);
        d->path = std::move(path);
    }
    Client::~Client() { if (d->fd >= 0) ::close(d->fd); }

    static std::string oneLine(const std::string &line)
    {
        const size_t end = line.find_last_not_of("\r\n");
        return end == std::string::npos ? "" : line.substr(0, end + 1);
    }

    bool Client::send(const std::string &line, Done done, int timeoutMs)
    {
        const std::string l = oneLine(line);
        std::string why;
        if (l.find('\n') != std::string::npos) why = "a command is one line";
        else if (d->pending.size() >= kMaxPending) why = d->name + ": too many commands are waiting for an answer";
        else if (!d->connect(false)) why = d->error;
        if (!why.empty())
        {
            if (done) d->ready.push_back([done = std::move(done), r = failure(why)] { done(r); });
            return false;
        }
        d->request(l, std::move(done), timeoutMs);
        d->write();
        return true;
    }

    Result Client::run(const std::string &line, int timeoutMs)
    {
        const std::string l = oneLine(line);
        if (l.find('\n') != std::string::npos) return failure("a command is one line");
        // Notice first that the service restarted since the last call, so this line goes to the new one.
        d->read();
        if (!d->connect(true)) return failure(d->error);
        if (d->pending.size() >= kMaxPending) return failure(d->name + ": too many commands are waiting for an answer");
        auto got = std::make_shared<std::pair<bool, Result>>(false, Result{});
        d->request(l, [got](const Result &r) { *got = {true, r}; }, timeoutMs);
        while (!got->first) d->pump(1000, false);
        return got->second;
    }

    void Client::watch(std::function<void(const Event &)> onEvent)
    {
        const bool first = !d->onEvent;
        d->onEvent = std::move(onEvent);
        if (first && d->onEvent && d->fd >= 0) d->request("watch", {}, 5000);
        else d->connect(false);
    }

    void Client::poll() { d->pump(0, false); }
    bool Client::wait(int timeoutMs) { return d->pump(timeoutMs, false); }
    bool Client::connected() const { return d->fd >= 0; }
    const std::string &Client::error() const { return d->error; }
    unsigned Client::connections() const { return d->count; }
    int Client::fd() const { return d->fd; }
    void Client::close()
    {
        if (d->fd >= 0) d->drop(d->name + ": closed");
    }

    bool available(const std::string &name)
    {
        std::string ignored;
        if (!trustRuntimeDir(ignored)) return false;
        const int fd = connectTo(socketPath(name), ignored);
        if (fd >= 0) ::close(fd);
        return fd >= 0;
    }

    State::State(const std::vector<std::string> &lines)
    {
        for (const std::string &l : lines)
        {
            Record r;
            if (!parseRecord(l, r)) continue;
            if (r.name.empty() || r.name == "setting") mValues.fields.insert(mValues.fields.end(), r.fields.begin(), r.fields.end());
            else mRows.push_back(std::move(r));
        }
    }
    bool State::has(const std::string &k) const { return mValues.has(k); }
    std::string State::text(const std::string &k) const { return mValues.text(k); }
    double State::number(const std::string &k, double o) const { return mValues.number(k, o); }
    bool State::flag(const std::string &k) const { return mValues.flag(k); }
    std::vector<Record> State::rows(const std::string &list) const
    {
        std::vector<Record> o;
        for (const Record &r : mRows)
            if (r.name == list) o.push_back(r);
        return o;
    }
}
}
