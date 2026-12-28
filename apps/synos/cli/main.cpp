/*
 *  synos-cc — the whole device from a shell (R-CORE-4, R-CORE-5, R-MCP-1…6).
 *
 *    synos-cc services                 which services run, and their versions
 *    synos-cc <service> <line…>        one line against one service: synos-cc clock play
 *    synos-cc <service> watch          its events, until interrupted
 *    synos-cc api [--json]             one document of the shell and every running service
 *    synos-cc state [--full]           every model, each line with its service in front
 *    synos-cc watch                    every event, the same way
 *    synos-cc mcp …                    the device for an agent (../mcp/)
 *    synos-cc run <script|->           command lines against a fresh shell service, with no shell
 *                                      running; prints every event and the final state
 *    synos-cc send <socket> <line…>    one control line to the shell at this socket
 *
 *  `run` uses the real ShellService with the installed apps (or $SYNOS_APPS): it is the whole
 *  application minus pixels and processes.
 */
#include "../core/AppRegistry.h"
#include "../core/ShellService.h"
#include "../mcp/Tools.h"
#include "../protocol/Channel.h"
#include <cstdio>
#include <fstream>
#include <iostream>
#include <poll.h>
#include <string>
#include <unistd.h>

using namespace arstro::shell;
using arstro::cc::Services;

static int usage(FILE *to = stderr)
{
    std::fputs("usage: synos-cc services\n"
               "       synos-cc <service> <line…>      e.g. synos-cc shell nav home\n"
               "       synos-cc <service> watch\n"
               "       synos-cc api [--json]           the shell and every running service\n"
               "       synos-cc state [--full]\n"
               "       synos-cc watch\n"
               "       synos-cc mcp [--read-only] [--rate <n>] | mcp --tools [--json]\n"
               "       synos-cc run <script|->         a shell service of its own, no shell needed\n"
               "       synos-cc send <socket> <line…>\n"
               "\n"
               "One argument after <service> is the line as it is; several are quoted for you.\n", to);
    return to == stdout ? 0 : 2;
}

/** `watch` for one service, or for all with "". Ends only with a signal. */
static int watch(const std::string &only)
{
    Services all([&only](const std::string &service, const std::string &event) {
        if (!only.empty() && service != only) return;
        std::printf("%s%s\n", only.empty() ? (service + " ").c_str() : "", event.c_str());
        std::fflush(stdout);
    });
    std::string error;
    if (!only.empty())
    {
        if (!all.known(only, error)) { std::fprintf(stderr, "error: %s\n", error.c_str()); return 1; }
        const arstro::svc::Result r = all.run(only, "ping");
        if (!r.ok) { std::fprintf(stderr, "error: %s\n", r.error.c_str()); return 1; }
    }
    for (int turn = 0;; ++turn)
    {
        if (turn % 5 == 0) all.scan();
        all.pump(200);
    }
}

static int runLine(const std::string &service, const std::vector<std::string> &words)
{
    const arstro::svc::Result r = Services().run(service, arstro::cc::joinWords(words));
    std::fputs(r.text().c_str(), stdout);
    if (!r.ok) std::fprintf(stderr, "error: %s\n", r.error.c_str());
    return r.ok ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc < 2) return usage();
    const std::string cmd = argv[1];
    const std::vector<std::string> rest(argv + 2, argv + argc);
    if (cmd == "help" || cmd == "--help" || cmd == "-h") return usage(stdout);
    if (cmd == "--version") { std::printf("synos %s\n", kShellVersion); return 0; }
    if (cmd == "mcp") return arstro::cc::mcpMain(rest);
    if (cmd == "services")
    {
        if (!rest.empty()) return usage();
        for (const arstro::cc::Found &f : Services().find())
        {
            arstro::svc::Record r{"service", {{"name", f.name}, {"answers", f.answers ? "true" : "false"}}};
            r.fields.emplace_back(f.answers ? "version" : "reason", f.answers ? f.version : f.reason);
            std::printf("%s\n", arstro::svc::formatRecord(r).c_str());
        }
        return 0;
    }
    if (cmd == "api")
    {
        if (rest.size() > 1 || (rest.size() == 1 && rest[0] != "--json")) return usage();
        std::fputs(Services().api(rest.size() == 1).c_str(), stdout);
        return 0;
    }
    if (cmd == "state")
    {
        if (rest.size() > 1 || (rest.size() == 1 && rest[0] != "--full")) return usage();
        std::string out;
        const bool good = Services().state(rest.size() == 1, out);
        std::fputs(out.c_str(), stdout);
        return good ? 0 : 1;
    }
    if (cmd == "watch") return rest.empty() ? watch("") : usage();
    if (cmd == "run")
    {
        if (argc != 3) return usage();
        ShellService svc;
        svc.subscribe([](const Event &e) { std::printf("[evt] %s\n", formatEvent(e).c_str()); });
        svc.setScanner([] { return scanApps(defaultAppRoots()); });
        svc.run("apps rescan");
        std::ifstream file;
        const bool in = std::string(argv[2]) == "-";
        if (!in) { file.open(argv[2]); if (!file) { std::fprintf(stderr, "cannot read %s\n", argv[2]); return 2; } }
        std::istream &src = in ? std::cin : file;
        int failed = 0;
        for (std::string line; std::getline(src, line);)
        {
            if (line.empty() || line[0] == '#') continue;
            if (!svc.run(line)) ++failed;
        }
        std::fputs(svc.dump().c_str(), stdout);
        return failed ? 1 : 0;
    }
    if (cmd == "send")
    {
        if (argc < 4) return usage();
        const int fd = arstro::wire::connectTo(argv[2]);
        if (fd < 0) { std::fprintf(stderr, "cannot reach a shell at %s\n", argv[2]); return 2; }
        std::string line;
        for (int i = 3; i < argc; ++i) line += (i > 3 ? " " : "") + quoteValue(argv[i]);
        line += "\n";
        (void)!::write(fd, line.data(), line.size());
        // The reply ends with a line that is "ok" or starts with "error:".
        std::string reply;
        for (;;)
        {
            pollfd p{fd, POLLIN, 0};
            if (::poll(&p, 1, 3000) <= 0) break;
            char buf[4096];
            const ssize_t n = ::read(fd, buf, sizeof buf);
            if (n <= 0) break;
            reply.append(buf, (size_t)n);
            const size_t last = reply.rfind('\n', reply.size() - 2);
            const std::string tail = reply.substr(last == std::string::npos ? 0 : last + 1);
            if (reply.back() == '\n' && (tail == "ok\n" || tail.compare(0, 6, "error:") == 0)) break;
        }
        ::close(fd);
        std::fputs(reply.c_str(), stdout);
        return reply.find("error:") == std::string::npos && !reply.empty() ? 0 : 1;
    }
    if (cmd[0] == '-') return usage();
    if (rest.empty())
    {
        std::fprintf(stderr, "error: %s needs a line, for example: synos-cc %s help\n", cmd.c_str(), cmd.c_str());
        return 2;
    }
    if (rest.size() == 1 && rest[0] == "watch") return watch(cmd);
    return runLine(cmd, rest);
}
