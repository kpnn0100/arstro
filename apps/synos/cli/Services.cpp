#include "Services.h"
#include "../core/Command.h"
#include "../core/ShellService.h"
#include "svc/Paths.h"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <poll.h>

namespace arstro
{
namespace cc
{
    namespace fs = std::filesystem;
    using Clock = std::chrono::steady_clock;

    static bool startsWith(const std::string &s, const std::string &p) { return s.compare(0, p.size(), p) == 0; }

    // ── the words the shell does not have (R-MCP-4) ──────────────────────────────────────────────────
    namespace
    {
        bool notUnderstood(const svc::Result &r) { return !r.ok && startsWith(r.error, "unknown command"); }

        svc::Result answer(std::vector<std::string> lines) { return {true, std::move(lines), ""}; }

        void split(const std::string &text, std::vector<std::string> &lines)
        {
            size_t at = 0;
            for (size_t nl; (nl = text.find('\n', at)) != std::string::npos; at = nl + 1) lines.push_back(text.substr(at, nl - at));
            if (at < text.size()) lines.push_back(text.substr(at));
        }
        /** What this side can answer for the shell. False: not one of those. */
        bool shellFree(const std::vector<std::string> &w, svc::Result &r)
        {
            if (w.empty()) return false;
            if (w[0] == "api" && (w.size() == 1 || (w.size() == 2 && w[1] == "--json")))
            {
                r = answer({});
                split(w.size() == 2 ? shell::apiJson() : shell::apiMarkdown(), r.lines);
                return true;
            }
            return false;
        }
    }

    // ── finding them ─────────────────────────────────────────────────────────────────────────
    Services::Services(Sink onEvent) : mSink(std::move(onEvent)) {}

    void Services::scan()
    {
        std::vector<std::string> there;
        std::error_code ec;
        for (fs::directory_iterator it(svc::runtimeDir(), ec), end; !ec && it != end; it.increment(ec))
        {
            const fs::path p = it->path();
            std::error_code ignored;
            if (p.extension() != ".sock" || !it->is_socket(ignored)) continue;
            const std::string name = p.stem().string();
            // The shell's socket for app processes is here too. It speaks frames, not lines.
            if (!startsWith(name, "shell-apps-")) there.push_back(name);
        }
        for (const std::string &n : there)
        {
            if (mPeers.count(n)) continue;
            Peer &p = mPeers[n];
            p.client.reset(new svc::Client(n));
            if (mSink) p.client->watch([this, n](const svc::Event &e) { mSink(n, svc::formatRecord(e)); });
        }
        for (auto it = mPeers.begin(); it != mPeers.end();)
        {
            const bool gone = std::find(there.begin(), there.end(), it->first) == there.end();
            if (gone && !it->second.client->connected()) it = mPeers.erase(it);
            else ++it;
        }
        for (auto &p : mPeers) hello(p.first, p.second);
    }

    /** What a new connection needs. Called wherever a connection may just have been made. */
    void Services::hello(const std::string &name, Peer &p)
    {
        svc::Client &c = *p.client;
        if (!c.connected() || p.greeted == c.connections()) return;
        p.greeted = c.connections();
        if (agent && name == kShell) c.send("agent attach");
    }

    std::vector<std::string> Services::names() const
    {
        std::vector<std::string> o;
        for (const auto &p : mPeers) o.push_back(p.first);
        return o;
    }

    bool Services::known(const std::string &service, std::string &error)
    {
        scan();
        if (mPeers.count(service)) return true;
        std::string there;
        for (const auto &p : mPeers)
            if (svc::available(p.first)) there += (there.empty() ? "" : ", ") + p.first;  // not a dead one's socket file
        error = "no service '" + service + "' is running (running: " + (there.empty() ? "none" : there) + ")";
        return false;
    }

    std::vector<Found> Services::find(int timeoutMs)
    {
        scan();
        std::vector<Found> out(mPeers.size());
        size_t left = 0, i = 0;
        for (auto &p : mPeers)
        {
            Found &f = out[i++];
            f.name = p.first;
            left += 2;
            p.second.client->send("ping", [&f, &left](const svc::Result &r) {
                --left;
                f.answers = r.ok;
                f.reason = f.answers ? "" : r.error;
            }, timeoutMs);
            p.second.client->send("version", [&f, &left](const svc::Result &r) {
                --left;
                if (r.ok && !r.lines.empty()) f.version = r.lines[0].substr(r.lines[0].rfind(' ') + 1);
            }, timeoutMs);
        }
        while (left > 0) pump(20);  // each of them ends by itself at the timeout
        return out;
    }

    void Services::pump(int timeoutMs)
    {
        std::vector<pollfd> fds;
        for (auto &p : mPeers)
        {
            p.second.client->poll();
            hello(p.first, p.second);
            if (p.second.client->fd() >= 0) fds.push_back({p.second.client->fd(), POLLIN, 0});
        }
        if (timeoutMs <= 0) return;
        ::poll(fds.data(), fds.size(), timeoutMs);
        for (auto &p : mPeers) p.second.client->poll();
    }

    std::string Services::mark(const std::string &service)
    {
        if (!agent || service != kShell) return "";
        const std::string m = document(service)["origin"]["marker"].asString();
        return m.empty() ? "" : m + " ";
    }

    // ── one line ─────────────────────────────────────────────────────────────────────────────
    svc::Result Services::run(const std::string &service, const std::string &line, int timeoutMs)
    {
        svc::Result r;
        if (!mPeers.count(service) && !known(service, r.error))
        {
            // The shell's document is part of this program: no shell is needed to read it.
            if (service == kShell && startsWith(line, "api")) shellFree(shell::splitWords(line), r);
            return r;
        }
        Peer &p = mPeers[service];
        p.client->poll();
        // The mark goes before the line, so wait out the pause before a second try at a connection.
        for (const auto until = Clock::now() + std::chrono::milliseconds(300); agent && !p.client->connected() && Clock::now() < until;)
            p.client->wait(50);
        hello(service, p);
        const std::string who = line == "api --json" ? "" : mark(service);  // the document says what the mark is
        r = p.client->run(who + line, timeoutMs);
        if (service != kShell || !notUnderstood(r)) return r;

        const std::vector<std::string> w = shell::splitWords(line);
        if (shellFree(w, r)) return r;
        if (w.size() == 2 && w[0] == "get")
        {
            const svc::Result s = p.client->run(who + "state", timeoutMs);
            svc::Result got = answer({});
            for (const std::string &l : s.lines)
                if (startsWith(l, "setting " + w[1] + "=")) got.lines.push_back(l.substr(8));
                else if (startsWith(l, w[1] + " ") || startsWith(l, w[1] + "=")) got.lines.push_back(l);
            if (!got.lines.empty()) return got;
            r.error = s.ok ? "unknown key '" + w[1] + "'" : s.error;
        }
        return r;
    }

    // ── what they can do ─────────────────────────────────────────────────────────────────────
    const Json &Services::document(const std::string &service)
    {
        static const Json none;
        std::string ignored;
        if (!mPeers.count(service) && !known(service, ignored)) return none;
        Peer &p = mPeers[service];
        if (p.client->connected() && p.documented == p.client->connections()) return p.document;

        const svc::Result r = run(service, "api --json");
        std::string bad;
        Json doc = r.ok ? Json::parse(r.text(), bad) : Json();
        if (!r.ok || !bad.empty() || !doc.isObject()) return none;  // asked again next time
        if (service == kShell)
        {
            // Its commands do not say whether they only read, and what the host answers is a list of
            // its own, `verbs`, that does. One list with one word for it, as every other service has.
            Json commands = Json::array();
            for (const char *list : {"commands", "verbs"})
                for (Json c : doc[list].items())
                {
                    if (!c.has("readsOnly")) c.set("readsOnly", c["query"].asBool());
                    c.erase("query");
                    commands.push(std::move(c));
                }
            doc.erase("verbs");
            doc.set("commands", std::move(commands));
        }
        p.document = std::move(doc);
        p.documented = p.client->connections();
        return p.document;
    }

    bool Services::isQuery(const std::string &service, const std::string &line)
    {
        // Two grammars disagree about an escape inside quotes. What cannot be read for certain is
        // not a query.
        if (line.find('\\') != std::string::npos) return false;
        const std::vector<std::string> w = shell::splitWords(line);
        if (w.empty()) return false;
        const Json &doc = document(service);
        size_t used = 0;
        bool query = false;
        for (const Json &c : doc["commands"].items())
        {
            const std::vector<std::string> n = shell::splitWords(c["name"].asString());
            if (n.size() <= used || n.size() > w.size() || !std::equal(n.begin(), n.end(), w.begin())) continue;
            used = n.size();
            query = c["readsOnly"].asBool();
        }
        // The free words where no document lists them: those run() answers for the shell, and any of a
        // service whose document cannot be had just now.
        if (used == 0 && (service == kShell || doc.isNull()))
            return w[0] == "state" || w[0] == "api" || w[0] == "get" || w[0] == "watch" || w[0] == "ping" || w[0] == "version";
        return query;
    }

    std::string Services::api(bool json)
    {
        Json all = Json::object();
        std::string text;
        bool shellIn = false;
        for (const Found &f : find())
        {
            Json one = Json::object();
            one.set("running", f.answers);
            if (!f.answers) one.set("reason", f.reason);
            else if (json) one.set("api", document(f.name));
            else
            {
                const svc::Result r = run(f.name, "api");
                text += (text.empty() ? "" : "\n") + (r.ok ? r.text() : "# " + f.name + "\n\nNo document: " + r.error + "\n");
            }
            shellIn = shellIn || (f.name == kShell && f.answers);
            all.set(f.name, std::move(one));
        }
        if (!shellIn)  // it is part of this program, so it can be read with no shell running
        {
            Json one = all.has(kShell) ? all[kShell] : Json::object();
            std::string ignored;
            one.set("running", false);
            one.set("api", Json::parse(shell::apiJson(), ignored));  // as it is: nothing to run it on
            all.set(kShell, std::move(one));
            text = shell::apiMarkdown() + (text.empty() ? "" : "\n" + text);
        }
        if (!json) return text;
        Json out = Json::object();
        out.set("app", "synos");
        out.set("services", std::move(all));
        return out.dump() + "\n";
    }

    bool Services::state(bool full, std::string &out)
    {
        bool good = true;
        for (const Found &f : find())
        {
            svc::Result r;
            r.error = f.reason;
            if (f.answers) r = run(f.name, full ? "state --full" : "state");
            for (const std::string &l : r.lines) out += f.name + " " + l + "\n";
            if (!r.ok) out += f.name + " error: " + r.error + "\n";
            good = good && r.ok;
        }
        return good;
    }

    std::string joinWords(const std::vector<std::string> &words)
    {
        if (words.size() == 1) return words[0];
        std::string o;
        for (const std::string &w : words)
        {
            const size_t eq = w.find('=');
            const bool key = eq != std::string::npos && eq > 0 && !startsWith(w, "-") &&
                             w.find_first_of(" \t\"") > eq;
            o += o.empty() ? "" : " ";
            if (key) o += w.substr(0, eq + 1) + svc::quoteValue(w.substr(eq + 1));
            else if (startsWith(w, "--")) o += w;
            else o += svc::quoteValue(w);
        }
        return o;
    }
}
}
