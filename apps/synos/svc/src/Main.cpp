#include "svc/Main.h"
#include "svc/Log.h"
#include "svc/Paths.h"
#include <cstdio>
#include <unistd.h>

namespace arstro
{
namespace svc
{
    static const char *kUsage =
        "  --socket <path>    listen here instead of <runtime dir>/<name>.sock\n"
        "  --root <dir>       a private root for tests: settings and files go under it\n"
        "  --foreground       print every event\n"
        "  --once \"<line>\"    run one line in a fresh instance with no socket, and exit\n"
        "  --api [--json]     print the API document and exit\n"
        "  --version          print the version and exit\n";

    int serviceMain(int argc, char **argv, const Info &info, const MakeService &make)
    {
        const std::string program = "synos-" + info.name;
        Options opt;
        std::string once;
        bool api = false, json = false, version = false;
        const auto wrong = [&](const std::string &why) {
            std::fprintf(stderr, "%s: %s\nusage: %s [options]\n%s", program.c_str(), why.c_str(), program.c_str(), kUsage);
            return 2;
        };
        for (int i = 1; i < argc; ++i)
        {
            const std::string a = argv[i];
            const bool takes = a == "--socket" || a == "--root" || a == "--once";
            if (takes && (i + 1 >= argc || !*argv[i + 1])) return wrong(a + " needs a value");
            if (a == "--socket") opt.socket = argv[++i];
            else if (a == "--root") opt.root = argv[++i];
            else if (a == "--once") { once = argv[++i]; opt.once = true; }
            else if (a == "--foreground") opt.foreground = true;
            else if (a == "--api") api = true;
            else if (a == "--json") json = true;
            else if (a == "--version") version = true;
            else if (a == "--help")
            {
                std::printf("%s %s — %s\nusage: %s [options]\n%s", program.c_str(), info.version.c_str(), info.help.c_str(), program.c_str(), kUsage);
                return 0;
            }
            else return wrong("unknown option '" + a + "'");
        }
        if (json && !api) return wrong("--json goes with --api");
        if (version) { std::printf("%s %s\n", program.c_str(), info.version.c_str()); return 0; }

        if (!api && !opt.once && opt.root.empty())
        {
            captureOutput(info.name);  // before there is a thread
            openLog(info.name);
            note("started version=" + info.version + " pid=" + std::to_string(::getpid()));
        }
        Service s(info);
        const std::shared_ptr<void> author = make(s, opt);
        std::string error;
        const auto failed = [&] {
            std::fprintf(stderr, "%s: %s\n", program.c_str(), error.c_str());
            return 1;
        };
        const auto finished = [&](int code) {
            std::fflush(stdout);
            s.finish();
            note("stopped");
            return code;
        };

        if (api)
        {
            const std::vector<std::string> bad = checkSpec(s.spec());
            for (const std::string &b : bad) std::fprintf(stderr, "%s: %s\n", program.c_str(), b.c_str());
            if (!bad.empty()) return 1;
            std::fputs((json ? apiJson(s.spec()) : apiMarkdown(s.spec())).c_str(), stdout);
            return 0;
        }

        if (opt.foreground)
            s.subscribe([](const Event &e) { std::printf("[evt] %s\n", formatRecord(e).c_str()); std::fflush(stdout); });
        else
            s.subscribe([&](const Event &e) {
                // What an operator should find in the journal even when nobody watches.
                if (e.name == "error" || e.name == "setting.ignored") std::fprintf(stderr, "%s: %s\n", program.c_str(), formatRecord(e).c_str());
            });

        // The socket first: a second copy must be refused before it touches a device or a file.
        if (!opt.once && !s.listen(opt.socket, error)) return failed();
        // The user's own file is for the real service only (R-SVC-20).
        if (!opt.root.empty() || !opt.once)
            if (!s.settingsFile(opt.root.empty() ? settingsPath(info.name) : settingsPath(info.name, opt.root), error)) s.fault(error);
        if (!s.start(error)) return failed();

        if (opt.once)
        {
            const Result r = s.run(once);
            s.step(0);  // what the line posted to itself
            std::fputs(r.text().c_str(), stdout);
            if (!r.ok) std::fprintf(stderr, "error: %s\n", r.error.c_str());
            return finished(r.ok ? 0 : 1);
        }
        s.serve();
        return finished(0);
    }
}
}
