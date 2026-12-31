#include "Remote.h"
#include "ntwb/Json.h"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace arstro
{
namespace terminal
{
    namespace
    {
        constexpr uint8_t kJson = 1, kKeys = 2, kOutput = 3;
        constexpr size_t kLargest = 8u << 20, kWaiting = 1u << 20;
    }

    std::vector<std::pair<std::string, std::string>> findRemotes(const std::string &directory)
    {
        std::vector<std::pair<std::string, std::string>> out;
        DIR *d = ::opendir(directory.c_str());
        if (!d) return out;
        const std::string head = "arstro-remote", tail = ".sock";
        while (const dirent *e = ::readdir(d))
        {
            const std::string n = e->d_name;
            if (n.size() < head.size() + tail.size() || n.compare(0, head.size(), head) != 0 || n.compare(n.size() - tail.size(), tail.size(), tail) != 0) continue;
            const std::string slot = n.substr(head.size(), n.size() - head.size() - tail.size());  // "", "-a"; "-a-ntwb" is another thing
            if (slot.empty()) out.push_back({"", directory + "/" + n});
            else if (slot.size() == 2 && slot[0] == '-' && slot[1] >= 'a' && slot[1] <= 'z') out.push_back({std::string(1, (char)(slot[1] - 32)), directory + "/" + n});
        }
        ::closedir(d);
        std::sort(out.begin(), out.end());
        return out;
    }

    Remote::~Remote() { if (mFd >= 0) ::close(mFd); }

    Shell *Remote::shell(int id)
    {
        const auto i = mShells.find(id);
        return i == mShells.end() ? nullptr : &i->second;
    }

    void Remote::frame(uint8_t type, const std::string &payload)
    {
        // Somebody who does not read must not fill our memory.
        if (mFd < 0 || mOut.size() > kWaiting) return;
        const uint32_t n = (uint32_t)payload.size();
        mOut += (char)type;
        for (int s = 24; s >= 0; s -= 8) mOut += (char)(n >> s & 255);
        mOut += payload;
    }
    void Remote::ask(const std::string &op, ntwb::Json m, int id)
    {
        if (mFd < 0) return;
        Asked a{op, id, (int)m["cols"].asInt(), (int)m["rows"].asInt()};
        m.set("op", op);
        m.set("id", ++mNext);
        mAsked[mNext] = a;
        frame(kJson, m.dump());
    }

    void Remote::open(int cols, int rows)
    {
        ntwb::Json m = ntwb::Json::object();
        m.set("cols", cols);
        m.set("rows", rows);
        ask("term.open", m, -1);
    }
    void Remote::attach(int id)
    {
        Shell *s = shell(id);
        if (!s || s->ours || s->asked) return;
        s->asked = true;
        ntwb::Json m = ntwb::Json::object();
        m.set("term", id);
        if (s->screen) m.set("since", (unsigned long long)s->have);
        ask("term.attach", m, id);
    }
    void Remote::resize(int id, int cols, int rows)
    {
        Shell *s = shell(id);
        if (!s || (s->cols == cols && s->rows == rows)) return;
        s->cols = cols;
        s->rows = rows;
        if (s->screen) s->screen->resize(cols, rows);
        ntwb::Json m = ntwb::Json::object();
        m.set("term", id);
        m.set("cols", cols);
        m.set("rows", rows);
        ask("term.resize", m, id);
    }
    void Remote::close(int id)
    {
        ntwb::Json m = ntwb::Json::object();
        m.set("term", id);
        ask("term.close", m, id);
    }
    void Remote::write(int id, const std::string &bytes) { if (!bytes.empty()) frame(kKeys, std::string(1, (char)id) + bytes); }

    void Remote::drop()
    {
        if (mFd >= 0) ::close(mFd);
        mFd = -1;
        mIn.clear();
        mOut.clear();
        mAsked.clear();
        // The shells may outlive this connection: what was on the screen stays until the remote is back.
        for (auto &s : mShells) s.second.ours = s.second.asked = false;
        mListed = false;
        mChanged = true;
    }

    void Remote::gone(int id)
    {
        if (!mShells.erase(id)) return;
        mChanged = true;
        if (onGone) onGone(id);
    }

    void Remote::listing(const ntwb::Json &terminals)
    {
        if (!terminals.isArray()) return;
        std::vector<int> there;
        for (const ntwb::Json &t : terminals.items())
        {
            const int id = (int)t["term"].asInt(-1);
            if (id < 0 || id > 255) continue;
            there.push_back(id);
            Shell &s = mShells[id];
            s.id = id;
            s.viewers = (int)t["viewers"].asInt();
            const int cols = (int)t["cols"].asInt(80), rows = (int)t["rows"].asInt(24);
            // Whoever looked at it last gave it this size; its lines are made for it.
            if (s.screen && (cols != s.screen->cols() || rows != s.screen->rows())) s.screen->resize(cols, rows);
            s.cols = cols;
            s.rows = rows;
        }
        std::vector<int> over;
        for (const auto &s : mShells) if (std::find(there.begin(), there.end(), s.first) == there.end()) over.push_back(s.first);
        for (int id : over) gone(id);
        mListed = mChanged = true;
    }

    void Remote::output(int id, uint64_t offset, const std::string &bytes)
    {
        Shell &s = mShells[id];  // a new one may speak before the answer to `open`
        s.id = id;
        if (!s.screen)
        {
            s.screen = std::make_unique<Screen>(s.cols, s.rows);
            s.have = s.replayTo = offset;
        }
        Screen &screen = *s.screen;
        // Everyone who watches would answer the program's question, so only the last one does; and never
        // an old question, which was answered when it was new.
        screen.onReply = [this, &s](const std::string &r) { if (s.viewers <= 1 && s.have >= s.replayTo) write(s.id, r); };
        const uint64_t skip = s.have > offset ? s.have - offset : 0;
        if (skip >= bytes.size()) return;
        const uint64_t end = offset + bytes.size();
        if (end <= s.replayTo || offset < s.replayTo) screen.onReply = nullptr;
        screen.feed(bytes.data() + skip, bytes.size() - skip);
        s.have = end;
        mChanged = true;
    }

    void Remote::json(const std::string &text)
    {
        std::string error;
        const ntwb::Json m = ntwb::Json::parse(text, error);
        if (!m.isObject()) return;
        if (m["ev"].isString())
        {
            if (m["ev"].asString() == "term.exit") gone((int)m["term"].asInt(-1));
            else if (m["ev"].asString() == "state" && m["topic"].asString() == "terminals") listing(m["data"]);
            return;
        }
        const auto i = mAsked.find((long)m["id"].asInt(-1));
        if (i == mAsked.end()) return;
        const Asked a = i->second;
        mAsked.erase(i);
        const ntwb::Json &data = m["data"];
        if (!m["ok"].asBool())
        {
            if (Shell *s = shell(a.id)) s->asked = false;
            // It ended a moment ago, and the list says so.
            if (a.op == "term.attach") ask("term.list", ntwb::Json::object(), -1);
            else if (onError && a.op != "term.resize") onError(m["error"].asString());
            return;
        }
        if (a.op == "term.list" || a.op == "hello") listing(data["terminals"]);
        else if (a.op == "term.open")
        {
            const int id = (int)data["term"].asInt(-1);
            if (id < 0) return;
            Shell &s = mShells[id];
            s.id = id;
            s.ours = true;
            s.asked = false;
            s.cols = a.cols;
            s.rows = a.rows;
            s.viewers = std::max(1, s.viewers);
            if (!s.screen) s.screen = std::make_unique<Screen>(a.cols, a.rows);
            mChanged = true;
            if (onOpened) onOpened(id);
        }
        else if (a.op == "term.attach")
        {
            Shell *s = shell(a.id);
            if (!s) return;
            s->ours = true;
            s->asked = false;
            const uint64_t start = (uint64_t)data["start"].asInt();
            // `gap`: what we have does not join what comes. The old picture would be a lie.
            if (!s->screen || data["gap"].asBool(true)) { s->screen = std::make_unique<Screen>((int)data["cols"].asInt(80), (int)data["rows"].asInt(24)); s->have = start; }
            s->cols = s->screen->cols();
            s->rows = s->screen->rows();
            s->replayTo = start + (uint64_t)data["replayed"].asInt();
            mChanged = true;
        }
    }

    bool Remote::poll(double now)
    {
        if (mFd < 0)
        {
            if (now - mTried < 1000.0) { const bool c = mChanged; mChanged = false; return c; }
            mTried = now;
            sockaddr_un a{};
            a.sun_family = AF_UNIX;
            if (mPath.size() >= sizeof a.sun_path) return false;
            std::memcpy(a.sun_path, mPath.c_str(), mPath.size());
            const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
            if (fd < 0) return false;
            if (::connect(fd, (sockaddr *)&a, sizeof a) != 0) { ::close(fd); return false; }
            mFd = fd;
            mChanged = true;
            ntwb::Json hello = ntwb::Json::object();
            hello.set("app", "synos");
            hello.set("version", "1");
            hello.set("device", "synos");
            ask("hello", hello, -1);
            ask("term.list", ntwb::Json::object(), -1);
        }
        // At most so much in one frame: a program that prints without end must not hold the finger up.
        for (size_t read = 0; read < (4u << 20);)
        {
            char b[65536];
            const ssize_t n = ::recv(mFd, b, sizeof b, 0);
            if (n > 0) { mIn.append(b, (size_t)n); read += (size_t)n; continue; }
            if (n < 0 && errno == EINTR) continue;
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
            drop();
            break;
        }
        size_t at = 0;
        while (mFd >= 0 && mIn.size() - at >= 5)
        {
            const auto byte = [&](size_t i) { return (uint32_t)(uint8_t)mIn[at + i]; };
            const uint32_t n = byte(1) << 24 | byte(2) << 16 | byte(3) << 8 | byte(4);
            if (n > kLargest) { drop(); at = 0; break; }
            if (mIn.size() - at < 5u + n) break;
            const uint8_t type = (uint8_t)mIn[at];
            const std::string payload = mIn.substr(at + 5, n);
            at += 5u + n;
            if (type == kJson) json(payload);
            else if (type == kOutput && payload.size() >= 9)
            {
                uint64_t offset = 0;
                for (int i = 1; i < 9; ++i) offset = offset << 8 | (uint8_t)payload[(size_t)i];
                output((uint8_t)payload[0], offset, payload.substr(9));
            }
        }
        if (at) mIn.erase(0, at);
        while (mFd >= 0 && !mOut.empty())
        {
            const ssize_t n = ::send(mFd, mOut.data(), mOut.size(), MSG_NOSIGNAL);
            if (n > 0) { mOut.erase(0, (size_t)n); continue; }
            if (n < 0 && errno == EINTR) continue;
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
            drop();
        }
        const bool c = mChanged;
        mChanged = false;
        return c;
    }
}
}
