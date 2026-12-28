#include "Tools.h"
#include "../core/Command.h"
#include "svc/Paths.h"
#include <atomic>
#include <charconv>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
#include <unistd.h>

namespace arstro
{
namespace cc
{
    using mcp::Tool;
    using mcp::ToolResult;
    using Clock = std::chrono::steady_clock;
    constexpr long kLongestWatch = 30000;
    constexpr int kFrameSeconds = 10;  // synos-video gives a source 6 s to start and then says why not

    static Json schema(const char *text)
    {
        std::string bad;
        Json s = Json::parse(text, bad);
        if (!bad.empty()) { std::fprintf(stderr, "synos-cc: a tool's schema is broken: %s\n", bad.c_str()); std::abort(); }
        return s;
    }

    /** The events a call returns, and what is missing from them. */
    static std::string eventText(const Agent::Taken &t)
    {
        std::string o;
        if (t.lost) o += "(" + std::to_string(t.lost) + " older events were lost: nobody asked for them in time)\n";
        for (const std::string &l : t.lines) o += "[evt] " + l + "\n";
        if (t.left) o += "(" + std::to_string(t.left) + " more are kept: call synos_watch)\n";
        return o;
    }

    /** An optional integer in a range: a value outside it is refused, not bent into it. */
    static bool milliseconds(const Json &a, const char *name, long &ms, std::string &error)
    {
        if (!a.has(name)) return true;
        const long long v = a[name].asInt();
        if (v < 0 || v > kLongestWatch) { error = std::string(name) + " must be 0 to " + std::to_string(kLongestWatch); return false; }
        ms = (long)v;
        return true;
    }

    /** Pump for `ms`, or until an event of `service` begins with `until`. */
    static bool waitFor(Agent &g, long ms, const std::string &service = "", const std::string &until = "")
    {
        const auto end = Clock::now() + std::chrono::milliseconds(ms);
        for (;;)
        {
            g.idle();
            if (!until.empty() && g.saw(service, until)) return true;
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - Clock::now()).count();
            if (left <= 0) return false;
            g.services.pump((int)std::min<long long>(left, 50));
        }
    }

    // ── pictures ─────────────────────────────────────────────────────────────────────────────
    static bool wholePng(const std::string &b)
    {
        return b.size() > 57 && b.compare(0, 8, "\x89PNG\r\n\x1a\n", 8) == 0 && b.compare(b.size() - 8, 4, "IEND") == 0;
    }
    static unsigned big32(const std::string &b, size_t at)
    {
        return (unsigned)(unsigned char)b[at] << 24 | (unsigned)(unsigned char)b[at + 1] << 16 |
               (unsigned)(unsigned char)b[at + 2] << 8 | (unsigned char)b[at + 3];
    }

    /** Ask a service to write a PNG into a private directory and return it as an image. A service may
     *  answer first and write at its next frame, so the file is waited for. `failed`: the event, with a `path`
     *  and an `error`, by which the service gives up on it. */
    static ToolResult picture(Agent &g, const std::string &service, const std::function<svc::Result(const std::string &path)> &ask,
                              int seconds = 4, const std::string &failed = "")
    {
        namespace fs = std::filesystem;
        std::string dir = svc::runtimeDir() + "/agent-XXXXXX";
        if (!::mkdtemp(&dir[0])) return ToolResult::error("cannot make a directory in " + svc::runtimeDir());
        const std::string path = dir + "/picture.png";
        const svc::Result r = ask(path);
        std::string bytes, gaveUp;
        for (const auto end = Clock::now() + std::chrono::seconds(seconds); r.ok && gaveUp.empty() && !wholePng(bytes) && Clock::now() < end;)
        {
            std::ifstream in(path, std::ios::binary);
            std::ostringstream all;
            all << in.rdbuf();
            bytes = all.str();
            if (!wholePng(bytes)) g.services.pump(20);
            if (!failed.empty()) g.saw(service, failed + " path=" + svc::quoteValue(path) + " ", &gaveUp);
        }
        std::error_code ignored;
        fs::remove_all(dir, ignored);
        if (!r.ok) return ToolResult::error("error: " + r.error);
        svc::Event e;
        if (!gaveUp.empty() && svc::parseRecord(gaveUp, e)) return ToolResult::error("error: " + e.text("error"));
        if (!wholePng(bytes)) return ToolResult::error("error: " + service + " said ok but wrote no whole PNG in " + std::to_string(seconds) + " s");
        return ToolResult::text(service + ": " + std::to_string(big32(bytes, 16)) + "x" + std::to_string(big32(bytes, 20)) + " px")
            .addImage(bytes, "image/png");
    }

    /** How this service's `frame` wants the path, read from its document: `out=<path>` or `<path>`. */
    static std::string framePath(Agent &g, const std::string &path)
    {
        for (const Json &c : g.services.document("video")["commands"].items())
        {
            if (c["name"].asString() != "frame") continue;
            for (const Json &p : c["params"].items())
            {
                const std::string n = p["name"].asString();
                if (p["type"].asString() != "text" || (n != "out" && n != "path" && n != "file")) continue;
                return (p["form"].asString() == "key" ? n + "=" : "") + svc::quoteValue(path);
            }
        }
        return svc::quoteValue(path);
    }

    static ToolResult reply(const svc::Result &r)
    {
        if (!r.ok) return ToolResult::error(r.text() + "error: " + r.error);
        return ToolResult::text(r.lines.empty() ? "ok" : r.text());
    }

    // ── the tools ────────────────────────────────────────────────────────────────────────────
    static ToolResult runLines(Agent &g, const std::string &service, const std::string &script)
    {
        std::string error;
        if (!g.services.known(service, error)) return ToolResult::error("error: " + error);
        g.services.pump(0);
        const size_t before = g.kept();
        std::istringstream in(script);
        std::string out, refused;
        int n = 0, ran = 0, left = 0;
        for (std::string line; std::getline(in, line);)
        {
            ++n;
            const size_t b = line.find_first_not_of(" \t\r");
            if (b == std::string::npos || line[b] == '#') continue;
            line = line.substr(b, line.find_last_not_of(" \t\r") - b + 1);
            if (!refused.empty()) { ++left; continue; }
            const svc::Result r = g.run(service, line);
            out += "> " + line + "\n" + r.text() + (r.ok ? "ok\n" : "error: " + r.error + "\n");
            if (r.ok) ++ran;
            else refused = "refused at line " + std::to_string(n) + ": " + line + "\n";
        }
        if (ran == 0 && refused.empty()) return ToolResult::error("error: lines holds no command");
        waitFor(g, 50);  // what other services make of it comes a moment later
        out += eventText(g.take("", before));
        if (refused.empty()) return ToolResult::text(out);
        if (left) refused += std::to_string(left) + " later line" + (left == 1 ? " was" : "s were") + " not run\n";
        return ToolResult::error(refused + out);
    }

    static ToolResult watch(Agent &g, const Json &a)
    {
        long ms = 0;
        std::string error;
        if (!milliseconds(a, "ms", ms, error)) return ToolResult::error("synos_watch: " + error);
        const std::string service = a["service"].asString(), until = a["until"].asString();
        if (a.has("service") && !g.services.known(service, error)) return ToolResult::error("error: " + error);
        const bool came = waitFor(g, ms, service, until);
        std::string out = eventText(g.take(service));
        if (out.empty()) out = "no events\n";
        if (!until.empty() && !came) out += "(no event beginning with '" + until + "' came in " + std::to_string(ms) + " ms)\n";
        return ToolResult::text(out);
    }

    static ToolResult measure(Agent &g, const Json &a)
    {
        long ms = 0;
        std::string error, list;
        if (!milliseconds(a, "ms", ms, error)) return ToolResult::error("synos_measure: " + error);
        const std::string service = a["service"].asString(), what = a["what"].asString();
        g.services.scan();
        for (const std::string &name : g.services.names())
        {
            if (a.has("service") && name != service) continue;
            for (const Json &c : g.services.document(name)["commands"].items())
            {
                const std::string n = c["name"].asString();
                if (n == "measure" || n.compare(0, 8, "measure ") == 0)
                    list += name + " " + n + (c["args"].asString().empty() ? "" : " " + c["args"].asString()) + "  — " + c["help"].asString() + "\n";
            }
        }
        if (!a.has("service"))
        {
            if (a.has("what")) return ToolResult::error("synos_measure: what needs service");
            return ToolResult::text(list.empty() ? "no running service has a measure command\n" : list);
        }
        if (!g.services.known(service, error)) return ToolResult::error("error: " + error);
        if (list.empty()) return ToolResult::error("error: " + service + " has no measure command");
        const size_t before = g.kept();
        ToolResult r = reply(g.run(service, what.empty() ? "measure" : "measure " + what));
        if (ms > 0 && !r.isError)
        {
            waitFor(g, ms);
            r.addText(eventText(g.take(service, before)));
        }
        return r;
    }

    static ToolResult app(Agent &g, const Json &a)
    {
        const std::string action = a["action"].asString(), id = a["app"].asString();
        if (action != "list" && action != "open" && action != "close")
            return ToolResult::error("synos_app: action must be list, open or close, not '" + action + "'");
        if (action == "list")
        {
            if (a.has("app")) return ToolResult::error("synos_app: list takes no app");
            const svc::Result s = g.run(kShell, "state");
            if (!s.ok) return reply(s);
            std::string out;
            for (const std::string &l : s.lines)
                if (l.compare(0, 4, "app ") == 0 || l.compare(0, 5, "task ") == 0) out += l + "\n";
            return ToolResult::text(out.empty() ? "no apps are installed\n" : out);
        }
        if (id.empty()) return ToolResult::error("synos_app: " + action + " needs app");
        if (action == "open") return runLines(g, kShell, "app launch " + shell::quoteValue(id));

        // The shell closes a task; a person says which app.
        const svc::Result s = g.run(kShell, "state");
        if (!s.ok) return reply(s);
        for (const std::string &l : s.lines)
        {
            const std::vector<std::string> w = shell::splitWords(l);
            if (w.size() > 2 && w[0] == "task")
                for (const std::string &f : w)
                    if (f == "app=" + id) return runLines(g, kShell, "app close " + w[1]);
        }
        return ToolResult::error("error: " + id + " is not running");
    }

    void addTools(mcp::Server &server, Agent *agent)
    {
        const auto add = [&](const char *name, const char *help, const char *args, std::function<ToolResult(Agent &, const Json &)> call) {
            Tool t;
            t.name = name;
            t.description = help;
            t.inputSchema = schema(args);
            t.call = [agent, call = std::move(call)](const Json &a) { return agent ? call(*agent, a) : ToolResult::error("only listed here"); };
            server.add(std::move(t));
        };

        add("synos_api",
            "What the device can do: every command, event, model field and setting with its legal values, generated "
            "from the code. Read it first. Without service: one document of the shell and every running service.",
            R"({"type":"object","properties":{
                "service":{"type":"string","description":"only this one, for example shell"},
                "json":{"type":"boolean","description":"the machine form, where readsOnly marks the commands that change nothing"}}})",
            [](Agent &g, const Json &a) {
                const bool json = a["json"].asBool();
                if (!a.has("service")) return ToolResult::text(g.services.api(json));
                return reply(g.run(a["service"].asString(), json ? "api --json" : "api"));
            });

        add("synos_run",
            "Run command lines on one service, in order, stopping at the first refusal. The grammar is that service's "
            "own (synos_api): `verb words key=value --flag`, a value with a space as key=\"two words\". Returns each "
            "reply and the events that came while they ran. While Live mode is on only lines that read are let through.",
            R"({"type":"object","properties":{
                "service":{"type":"string","description":"shell, or any service synos_api shows"},
                "lines":{"type":"string","description":"one command per line; # starts a comment"}},
                "required":["service","lines"]})",
            [](Agent &g, const Json &a) { return runLines(g, a["service"].asString(), a["lines"].asString()); });

        add("synos_state",
            "The model as text: apps, tasks, devices, routes, takes, jobs, settings. Without service: every running "
            "service, each line with the service in front.",
            R"({"type":"object","properties":{
                "service":{"type":"string","description":"only this one"},
                "full":{"type":"boolean","description":"also what depends on the moment: positions, levels, loads, counters"}}})",
            [](Agent &g, const Json &a) {
                const char *line = a["full"].asBool() ? "state --full" : "state";
                if (a.has("service")) return reply(g.run(a["service"].asString(), line));
                std::string out;
                g.services.state(a["full"].asBool(), out);
                return out.empty() ? ToolResult::error("error: no synos service is running in " + svc::runtimeDir()) : ToolResult::text(out);
            });

        add("synos_watch",
            "The events of every service since they were last returned. With ms it goes on listening that long; with "
            "until it ends as soon as such an event is there, which is how to wait for something to finish.",
            R"({"type":"object","properties":{
                "service":{"type":"string","description":"only the events of this one; the others are kept"},
                "ms":{"type":"integer","description":"how long to listen, 0 to 30000; default 0"},
                "until":{"type":"string","description":"the beginning of an event, for example: setting.changed key=volume"}}})",
            watch);

        add("synos_screen", "The frame on the device's screen now, as an image.", R"({"type":"object","properties":{}})",
            [](Agent &g, const Json &) {
                std::string error;
                if (!g.services.known(kShell, error)) return ToolResult::error("error: " + error);
                return picture(g, kShell, [&g](const std::string &path) { return g.look(kShell, "shot " + shell::quoteValue(path)); });
            });

        add("synos_camera_frame", "One frame from a video source, as an image.",
            R"({"type":"object","properties":{
                "source":{"type":"string","description":"a source from synos_state service=video; default: the one in use"}}})",
            [](Agent &g, const Json &a) {
                std::string error;
                if (!g.services.known("video", error)) return ToolResult::error("error: " + error);
                return picture(g, "video", [&](const std::string &path) {
                    return g.run("video", "frame " + framePath(g, path) +
                                              (a.has("source") ? " source=" + svc::quoteValue(a["source"].asString()) : ""));
                }, kFrameSeconds, "frame.failed");  // `waiting=true`: the source has to start first
            });

        add("synos_measure",
            "Let a service measure (delay, drop-outs, levels, wake-up times: what its measure commands offer) and return "
            "the figures. Without arguments it lists the measure commands the running services have.",
            R"({"type":"object","properties":{
                "service":{"type":"string","description":"which service measures"},
                "what":{"type":"string","description":"what follows the word measure in its grammar"},
                "ms":{"type":"integer","description":"then listen this long for its events, 0 to 30000; default 0"}}})",
            measure);

        add("synos_app", "The apps on the device: list them and the running tasks, open one, close one.",
            R"({"type":"object","properties":{
                "action":{"type":"string","description":"list, open or close"},
                "app":{"type":"string","description":"an app id from list, for open and close"}},
                "required":["action"]})",
            app);
    }

    // ── the catalogue ────────────────────────────────────────────────────────────────────────
    std::string toolsMarkdown(const mcp::Server &server)
    {
        std::string o = "# synos MCP tools\n\nGenerated by `synos-cc mcp --tools`. Do not edit: a test regenerates and compares it.\n";
        for (const Tool &t : server.tools())
        {
            o += "\n## `" + t.name + "`\n\n" + t.description + "\n";
            const auto &props = t.inputSchema["properties"].members();
            if (props.empty()) { o += "\nNo arguments.\n"; continue; }
            o += "\n| Argument | Type | Required | Meaning |\n|---|---|---|---|\n";
            for (const auto &p : props)
            {
                bool required = false;
                for (const Json &r : t.inputSchema["required"].items()) required = required || r.asString() == p.first;
                o += "| `" + p.first + "` | " + p.second["type"].asString() + " | " + (required ? "yes" : "") + " | " +
                     p.second["description"].asString() + " |\n";
            }
        }
        return o;
    }
    std::string toolsJson(const mcp::Server &server)
    {
        Json list = Json::array();
        for (const Tool &t : server.tools())
        {
            Json o = Json::object();
            o.set("name", t.name);
            o.set("description", t.description);
            o.set("inputSchema", t.inputSchema);
            list.push(std::move(o));
        }
        Json out = Json::object();
        out.set("app", "synos");
        out.set("tools", std::move(list));
        return out.dumpPretty() + "\n";
    }

    // ── the program ──────────────────────────────────────────────────────────────────────────
    static mcp::Server makeServer(Agent *agent)
    {
        mcp::Server server({"synos", "1",
                            "synos, a multimedia touch device, driven through the same command lines its own screen sends. "
                            "synos_api says which services run and what each can do (service=<name> for one). Typical loop: "
                            "synos_state -> synos_run service=<name> lines=\"...\" -> synos_watch until=<event> -> synos_screen "
                            "to look, synos_measure for figures. Every change you make is written in a log the user can read. While Live mode is on you "
                            "may look and measure but change nothing: do not try to work around that, tell the user."});
        addTools(server, agent);
        return server;
    }

    static int usage(const std::string &why)
    {
        std::fprintf(stderr, "%s\nusage: synos-cc mcp [--read-only] [--rate <changing lines a second, 0 = no limit>]\n"
                             "       synos-cc mcp --tools [--json]\n", why.c_str());
        return 2;
    }

    static int gNothing = -1;

    int mcpMain(const std::vector<std::string> &args)
    {
        Limits limits;
        bool tools = false, json = false, serving = false;
        for (size_t i = 0; i < args.size(); ++i)
        {
            const std::string &a = args[i];
            if (a == "--tools") tools = true;
            else if (a == "--json") json = true;
            else if (a == "--read-only") limits.readOnly = serving = true;
            else if (a == "--rate")
            {
                const std::string v = ++i < args.size() ? args[i] : "";
                const auto r = std::from_chars(v.data(), v.data() + v.size(), limits.rate);
                if (r.ec != std::errc() || r.ptr != v.data() + v.size() || limits.rate < 0) return usage("--rate needs a number, 0 or more");
                serving = true;
            }
            else return usage("unknown argument '" + a + "'");
        }
        if (tools && serving) return usage("--tools only prints the catalogue");
        if (json && !tools) return usage("--json goes with --tools");
        if (tools)
        {
            const mcp::Server server = makeServer(nullptr);
            std::fputs((json ? toolsJson(server) : toolsMarkdown(server)).c_str(), stdout);
            return 0;
        }

        // A client ends the server by closing stdin, or with a signal. The signal closes stdin for it, so
        // the agent still says goodbye: no SA_RESTART ends a read that waits, and /dev/null in its
        // place ends the next one, when the signal came between two.
        gNothing = ::open("/dev/null", O_RDONLY | O_CLOEXEC);
        struct sigaction end{};
        end.sa_handler = [](int) { ::dup2(gNothing, 0); };
        end.sa_flags = (int)SA_RESETHAND;
        ::sigaction(SIGTERM, &end, nullptr);
        ::sigaction(SIGINT, &end, nullptr);
        ::signal(SIGPIPE, SIG_IGN);

        Agent agent(limits);
        mcp::Server inner = makeServer(&agent);

        // Between calls somebody must go on reading, or a service drops this watcher as stalled.
        std::mutex mutex;
        std::atomic<bool> done{false};
        sigset_t ends, before;
        sigemptyset(&ends);
        sigaddset(&ends, SIGTERM);
        sigaddset(&ends, SIGINT);
        ::pthread_sigmask(SIG_BLOCK, &ends, &before);  // the signals are for the thread that reads stdin
        std::thread reader([&] {
            while (!done)
            {
                {
                    std::lock_guard<std::mutex> hold(mutex);
                    agent.idle();
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
        });
        ::pthread_sigmask(SIG_SETMASK, &before, nullptr);

        mcp::Server server = inner;
        for (Tool t : inner.tools())
        {
            t.call = [&mutex, call = t.call](const Json &a) {
                std::lock_guard<std::mutex> hold(mutex);
                return call(a);
            };
            server.add(std::move(t));
        }
        const int rc = mcp::serveStdio(server);
        done = true;
        reader.join();
        return rc;
    }
}
}
