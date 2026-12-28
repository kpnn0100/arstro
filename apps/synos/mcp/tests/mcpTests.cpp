/* synos-cc mcp, spoken to in JSON-RPC over stdio as an MCP client does, against small real services. */
#include "Fakes.h"
#include <fcntl.h>
#include <algorithm>
#include <mutex>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>

/** 2x1 px, valid. */
static std::string tinyPng()
{
    static const unsigned char b[] = {
        0x89, 'P', 'N', 'G', 13, 10, 26, 10, 0, 0, 0, 13, 'I', 'H', 'D', 'R', 0, 0, 0, 2, 0, 0, 0, 1, 8, 2, 0, 0, 0, 0x7b, 0x40, 0xe8, 0xdd,
        0, 0, 0, 0x0f, 'I', 'D', 'A', 'T', 0x78, 0x9c, 0x63, 0xf8, 0xcf, 0xc0, 0xc0, 0xf0, 0x9f, 0x01, 0, 0x07, 0x01, 0x01, 0xff, 0x9b, 0x2e, 0x14, 0x0d,
        0, 0, 0, 0, 'I', 'E', 'N', 'D', 0xae, 0x42, 0x60, 0x82};
    return std::string((const char *)b, sizeof b);
}
static std::string base64(const std::string &in)
{
    static const char *k = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    for (size_t i = 0; i < in.size(); i += 3)
    {
        unsigned v = 0;
        for (size_t j = 0; j < 3; ++j) v = v << 8 | (i + j < in.size() ? (unsigned char)in[i + j] : 0);
        for (size_t j = 0; j < 4; ++j) o += j <= in.size() - i ? k[v >> (18 - 6 * j) & 63] : '=';
    }
    return o;
}

struct Answer { bool error = false; std::string text; Json raw; };

/** One `synos-cc mcp` process and the client's side of its pipes. */
struct Session
{
    pid_t pid = -1;
    int in = -1, out = -1, id = 0;
    std::string buffer, errFile;

    Session(const std::string &program, const std::string &err, std::vector<std::string> more = {}) : errFile(err)
    {
        int a[2], b[2];
        if (::pipe2(a, O_CLOEXEC) != 0 || ::pipe2(b, O_CLOEXEC) != 0) std::exit(1);
        pid = ::fork();
        if (pid == 0)
        {
            ::dup2(a[0], 0);
            ::dup2(b[1], 1);
            if (!std::freopen(err.c_str(), "w", stderr)) ::_exit(126);
            std::vector<char *> v{const_cast<char *>(program.c_str()), const_cast<char *>("mcp")};
            for (std::string &m : more) v.push_back(&m[0]);
            v.push_back(nullptr);
            ::execv(program.c_str(), v.data());
            ::_exit(127);
        }
        ::close(a[0]);
        ::close(b[1]);
        in = a[1];
        out = b[0];
        const Json r = ask("initialize", "{\"protocolVersion\":\"2025-06-18\",\"capabilities\":{},\"clientInfo\":{\"name\":\"t\",\"version\":\"1\"}}");
        CHECK(r["result"]["serverInfo"]["name"].asString() == "synos");
        put("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}");
    }
    ~Session() { end(); }
    int end(int signal = 0)
    {
        if (pid < 0) return -1;
        if (signal) ::kill(pid, signal);
        else ::close(in);
        int status = 0;
        const double t = nowMs();
        while (::waitpid(pid, &status, WNOHANG) == 0)
        {
            if (nowMs() - t > 5000) { ::kill(pid, SIGKILL); CHECK(!"the server did not end"); }
            sleepMs(10);
        }
        if (signal) ::close(in);
        ::close(out);
        pid = -1;
        return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    }
    void put(const std::string &line) { (void)!::write(in, (line + "\n").data(), line.size() + 1); }
    Json ask(const std::string &method, const std::string &params)
    {
        put("{\"jsonrpc\":\"2.0\",\"id\":" + std::to_string(++id) + ",\"method\":\"" + method + "\",\"params\":" + params + "}");
        size_t nl;
        while ((nl = buffer.find('\n')) == std::string::npos)
        {
            pollfd p{out, POLLIN, 0};
            char b[65536];
            const ssize_t n = ::poll(&p, 1, 20000) > 0 ? ::read(out, b, sizeof b) : -1;
            if (n <= 0) { CHECK(!"no answer from the server"); return Json(); }
            buffer.append(b, (size_t)n);
        }
        std::string bad;
        const Json r = Json::parse(buffer.substr(0, nl), bad);
        buffer.erase(0, nl + 1);
        CHECK(bad.empty() && r["id"].asInt() == id);
        return r;
    }
    Answer call(const std::string &tool, const std::string &args = "{}")
    {
        Answer a;
        a.raw = ask("tools/call", "{\"name\":\"" + tool + "\",\"arguments\":" + args + "}")["result"];
        a.error = a.raw["isError"].asBool(true);
        for (const Json &c : a.raw["content"].items()) a.text += c["text"].asString();
        return a;
    }
    Answer run(const std::string &service, const std::string &lines)
    {
        Json a = Json::object();
        a.set("service", service);
        a.set("lines", lines);
        return call("synos_run", a.dump());
    }
};

static std::string gProgram, gErr;

static void discoveryAndRun()
{
    Session s(gProgram, gErr);
    const Json list = s.ask("tools/list", "{}")["result"]["tools"];
    std::string names;
    for (const Json &t : list.items()) names += t["name"].asString() + " ";
    CHECK(names == "synos_api synos_run synos_state synos_watch synos_screen synos_camera_frame synos_measure synos_app ");

    // Nothing is there yet: named, not a crash. Then it starts, and is there without a restart.
    Answer a = s.run("audio", "set quantum=128");
    CHECK(a.error);
    HAS(a.text, "no service 'audio' is running (running: none)");
    CHECK(s.call("synos_screen").error);
    HAS(s.call("synos_camera_frame").text, "no service 'video' is running");
    FakeAudio audio;
    a = s.run("audio", "# half the delay\n\nset quantum=128\nget quantum");
    CHECK(!a.error && audio.changes == 1);
    HAS(a.text, "> set quantum=128\nok\n> get quantum\nquantum=128\nok\n");
    HAS(a.text, "[evt] audio setting.changed key=quantum value=128\n");
    HAS(s.call("synos_state").text, "audio setting quantum=128\n");
    HAS(s.call("synos_state", "{\"service\":\"audio\",\"full\":true}").text, "level=-12.5");
    HAS(s.call("synos_api", "{\"service\":\"audio\"}").text, "# synos-audio API");
    HAS(s.call("synos_api", "{\"json\":true}").text, "\"synos-audio\"");

    // The first refusal ends the run, by line, and what follows is not run.
    a = s.run("audio", "set quantum=64\nset quantun=32\nset quantum=512\nset quantum=1024");
    CHECK(a.error && audio.changes == 2);
    HAS(a.text, "refused at line 2: set quantun=32\n2 later lines were not run\n");
    HAS(a.text, "error: unknown key 'quantun'");

    // Refused by name.
    a = s.call("synos_run", "{\"service\":\"audio\",\"line\":\"ping\"}");
    CHECK(a.error);
    HAS(a.text, "unknown argument: line (accepted: service, lines)");
    HAS(s.run("audoi", "ping").text, "no service 'audoi' is running (running: audio)");
    CHECK(s.run("audio", "# nothing").error);
    CHECK(s.call("synos_watch", "{\"ms\":99999}").error);
    CHECK(s.call("synos_app", "{\"action\":\"delete\"}").error);
    HAS(s.ask("tools/call", "{\"name\":\"synos_nope\"}")["error"]["message"].asString(), "synos_nope");

    // Events between calls are kept, taken once, and can be waited for.
    s.call("synos_watch");
    Client other("audio");
    other.run("set quantum=256");
    sleepMs(100);
    a = s.call("synos_watch", "{\"service\":\"audio\"}");
    HAS(a.text, "[evt] audio setting.changed key=quantum value=256\n");
    HAS(s.call("synos_watch").text, "no events");
    std::thread later([] { sleepMs(300); Client c("audio"); c.run("set quantum=1024"); });
    const double t = nowMs();
    a = s.call("synos_watch", "{\"ms\":10000,\"until\":\"setting.changed key=quantum\"}");
    later.join();
    CHECK(nowMs() - t < 3000);
    HAS(a.text, "value=1024");
    HAS(s.call("synos_watch", "{\"ms\":50,\"until\":\"never\"}").text, "no event beginning with 'never' came in 50 ms");

    // The store is bounded and says what it lost; the service never drops this watcher as stalled.
    for (int i = 0; i < 2600; ++i) other.run("set quantum=" + std::to_string(100 + i % 900));
    sleepMs(500);
    a = s.call("synos_watch");
    HAS(a.text, "older events were lost");
    HAS(a.text, "more are kept");

    // Measuring.
    HAS(s.call("synos_measure").text, "audio measure <node>");
    a = s.call("synos_measure", "{\"service\":\"audio\",\"what\":\"mic\",\"ms\":100}");
    HAS(a.text, "node=mic rms=-18");
    HAS(a.text, "[evt] audio measured node=mic peak=-3");
    CHECK(s.end() == 0);
}

static void pictures()
{
    const std::string png = tinyPng();
    FakeShell shell(png);
    FakeVideo video(png);
    Session s(gProgram, gErr);
    Answer a = s.call("synos_screen");
    CHECK(!a.error);
    HAS(a.text, "shell: 2x1 px");
    const Json &i = a.raw["content"].at(1);
    CHECK(i["type"].asString() == "image" && i["mimeType"].asString() == "image/png");
    CHECK(i["data"].asString() == base64(png));
    a = s.call("synos_camera_frame", "{\"source\":\"hdmi\"}");
    CHECK(!a.error && video.source == "hdmi");
    CHECK(a.raw["content"].at(1)["data"].asString() == base64(png));
    HAS(s.call("synos_camera_frame", "{\"source\":\"tape\"}").text, "source");
    // A source that never starts: the service's reason, as soon as it is said.
    const double asked = nowMs();
    a = s.call("synos_camera_frame", "{\"source\":\"dead\"}");
    CHECK(a.error && a.text == "error: no signal on the input" && nowMs() - asked < 2000);
    CHECK(s.call("synos_camera_frame", "{\"source\":\"tape\"}").error);
    // Nothing is left in the runtime directory, and half a file is not a picture.
    for (const auto &e : std::filesystem::directory_iterator(runtimeDir())) HASNOT(e.path().string(), "agent-");
    shell.png = png.substr(0, 40);
    a = s.call("synos_screen");
    CHECK(a.error);
    HAS(a.text, "wrote no whole PNG");
}

static void liveMode()
{
    FakeShell shell(tinyPng());
    FakeAudio audio;
    {
        Session s(gProgram, gErr);
        CHECK(!s.run("audio", "set quantum=128").error);
        CHECK(shell.attached >= 1);
        shell.live = true;
        const int before = audio.changes;
        Answer a = s.run("audio", "get quantum\nset quantum=64");
        CHECK(a.error);
        HAS(a.text, "error: live mode — the agent is read-only: audio set quantum=64");
        CHECK(!s.run("audio", "ping\nversion\nstate\nmeasure mic").error);  // the document marks these as reading
        CHECK(s.run("audio", "measure reset").error);                        // and this one not, though it begins the same
        CHECK(s.run("audio", "measure \"reset\"").error);
        CHECK(s.run("audio", "measure \"re\\set\"").error);
        CHECK(s.run("audio", "no such thing").error);
        CHECK(s.call("synos_app", "{\"action\":\"open\",\"app\":\"synos.clock\"}").error);
        CHECK(shell.launched == 0 && audio.changes == before);
        CHECK(!s.call("synos_screen").error);
        CHECK(!s.call("synos_measure", "{\"service\":\"audio\",\"what\":\"mic\"}").error);
        HAS(s.call("synos_app", "{\"action\":\"list\"}").text, "synos.clock");

        // Released: at once.
        shell.live = false;
        CHECK(!s.run("audio", "set quantum=64").error && audio.changes == before + 1);
        CHECK(!s.call("synos_app", "{\"action\":\"open\",\"app\":\"synos.clock\"}").error);
        CHECK(shell.launched == 1);

        // The agent can neither take off its mark nor speak as the user.
        const int here = shell.detached;
        HAS(s.run("shell", "agent detach").text, "who is speaking is not for the agent to say");
        HAS(s.run("shell", "--origin user app launch synos.clock").text, "who is speaking is not for the agent to say");
        CHECK(shell.detached == here && shell.launched == 1);

        // Every change and every refusal is written down where the user can read it.
        for (const std::string &log : {slurp(gErr), slurp(std::string(std::getenv("XDG_STATE_HOME")) + "/synos/agent/agent.log")})
        {
            HAS(log, "agent.command service=audio line=\"set quantum=128\" result=ok");
            HAS(log, "agent.refused service=audio line=\"set quantum=64\" result=\"live mode");
            HASNOT(log, "get quantum");
        }
        CHECK(s.end() == 0);
        CHECK(shell.detached == 1);
    }
    {   // Ended by a signal it still says goodbye.
        Session s(gProgram, gErr);
        // In the middle of a call, when no read of stdin is there to be interrupted.
        s.put("{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"tools/call\",\"params\":{\"name\":\"synos_watch\",\"arguments\":{\"ms\":600}}}");
        sleepMs(250);
        s.end(SIGTERM);
        CHECK(shell.detached == 2);
    }
    {   // A shell that goes away during Live mode does not set the agent free. One that comes back does.

        Session s(gProgram, gErr);
        shell.live = true;
        CHECK(s.run("audio", "set quantum=99").error);
        shell.stop();
        const int before = audio.changes;
        HAS(s.run("audio", "set quantum=99").text, "the shell went away while it was on");
        CHECK(audio.changes == before);
        FakeShell back(tinyPng());
        for (int i = 0; i < 300 && back.attached == 0; ++i) sleepMs(10);
        CHECK(back.attached >= 1);  // marked again without being asked
        CHECK(!s.run("audio", "set quantum=99").error);
    }
}

/** A shell in its own grammar, not svc/'s: `verbs` beside `commands`, and a marker its document names. */
struct MarkedShell
{
    std::vector<std::string> heard;
    std::mutex mutex;
    std::atomic<bool> done{false};
    int listener;
    std::thread thread;
    MarkedShell()
    {
        sockaddr_un a{};
        a.sun_family = AF_UNIX;
        std::snprintf(a.sun_path, sizeof a.sun_path, "%s", socketPath("shell").c_str());
        ::unlink(a.sun_path);
        listener = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        CHECK(::bind(listener, (sockaddr *)&a, sizeof a) == 0 && ::listen(listener, 8) == 0);
        thread = std::thread([this] {
            std::vector<std::pair<int, std::string>> peers;
            while (!done)
            {
                std::vector<pollfd> p{{listener, POLLIN, 0}};
                for (auto &c : peers) p.push_back({c.first, POLLIN, 0});
                ::poll(p.data(), p.size(), 50);
                for (size_t i = 1; i < p.size(); ++i)
                {
                    char b[4096];
                    const ssize_t n = p[i].revents ? ::recv(p[i].fd, b, sizeof b, MSG_DONTWAIT) : 0;
                    std::string &in = peers[i - 1].second;
                    if (n > 0) in.append(b, (size_t)n);
                    for (size_t nl; (nl = in.find('\n')) != std::string::npos; in.erase(0, nl + 1))
                    {
                        const std::string line = in.substr(0, nl);
                        { std::lock_guard<std::mutex> hold(mutex); heard.push_back(line); }
                        std::string r = "ok\n";
                        if (line == "api --json")
                            r = "{\"app\":\"synos-shell\",\"commands\":[{\"name\":\"nav home\"}],\"verbs\":[{\"name\":\"state\",\"query\":true}],"
                                "\"origin\":{\"marker\":\"--origin agent\"}}\nok\n";
                        else if (line.find("state") != std::string::npos) r = "live=false\nok\n";
                        (void)!::send(p[i].fd, r.data(), r.size(), MSG_NOSIGNAL);
                    }
                }
                if (p[0].revents) peers.emplace_back(::accept(listener, nullptr, nullptr), "");
            }
            for (auto &c : peers) ::close(c.first);
        });
    }
    ~MarkedShell() { done = true; thread.join(); ::close(listener); ::unlink(socketPath("shell").c_str()); }
    bool has(const std::string &line)
    {
        std::lock_guard<std::mutex> hold(mutex);
        return std::find(heard.begin(), heard.end(), line) != heard.end();
    }
};

static void theMark()
{
    MarkedShell shell;
    {
        Session s(gProgram, gErr);
        CHECK(!s.run("shell", "nav home\nstate").error);
        CHECK(shell.has("agent attach"));
        CHECK(shell.has("--origin agent nav home") && !shell.has("nav home"));
        CHECK(shell.has("--origin agent state") && !shell.has("state"));
    }
    CHECK(shell.has("--origin agent agent detach"));
    // A person at the command line is not an agent.
    CHECK(cc(gProgram, {"shell", "nav", "home"}, gErr).code == 0);
    CHECK(shell.has("nav home"));
}

static void readOnlyAndRate()
{
    FakeAudio audio;
    {
        Session s(gProgram, gErr, {"--read-only"});
        HAS(s.run("audio", "set quantum=128").text, "error: read-only — this server was started with --read-only: audio set quantum=128");
        CHECK(!s.run("audio", "state").error && audio.changes == 0);
    }
    {
        Session s(gProgram, gErr, {"--rate", "3"});
        std::string lines;
        for (int i = 0; i < 6; ++i) lines += "set quantum=" + std::to_string(100 + i) + "\nget quantum\n";
        const Answer a = s.run("audio", lines);
        CHECK(a.error && audio.changes == 3);
        HAS(a.text, "error: rate limit — at most 3 changing lines a second: audio set quantum=103");
        CHECK(!s.run("audio", "get quantum\nget quantum\nget quantum\nget quantum\nget quantum").error);
        sleepMs(1050);
        CHECK(!s.run("audio", "set quantum=500").error);
    }
}

static void dying()
{
    // In a process of its own, since what is tested is that the process is gone in the middle of a call.
    const auto start = [] {
        const pid_t pid = ::fork();
        if (pid == 0)
        {
            struct Mortal : Fake
            {
                Mortal() : Fake("mortal")
                {
                    svc.command("die", {}, "Die.", [](const Args &, Reply &) { ::_exit(9); });
                    svc.command("live", {}, "Live.", [](const Args &, Reply &) {});
                }
            } m;
            std::string error;
            if (m.svc.listen("", error)) m.svc.serve(false);
            ::_exit(0);
        }
        for (int i = 0; i < 300 && !available("mortal"); ++i) sleepMs(10);
        return pid;
    };
    pid_t pid = start();
    Session s(gProgram, gErr);
    Answer a = s.run("mortal", "live\ndie\nlive");
    ::waitpid(pid, nullptr, 0);
    CHECK(a.error);
    HAS(a.text, "refused at line 2: die\n1 later line was not run\n");
    HAS(a.text, "error: mortal: the connection was lost");
    HAS(s.run("mortal", "live").text, "not running");  // its socket file is still there
    pid = start();
    CHECK(!s.run("mortal", "live").error);
    ::kill(pid, SIGKILL);
    ::waitpid(pid, nullptr, 0);
}

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    Place place;
    gProgram = argv[1];
    gErr = place.dir + "/err.txt";
    dying();  // first: it forks, and there are no threads yet
    discoveryAndRun();
    pictures();
    liveMode();
    theMark();
    readOnlyAndRate();
    return finish();
}
