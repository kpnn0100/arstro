/*
 *  synos_svc — Main: the whole main() of a service (R-SVC-20).
 *
 *      struct Clock { Clock(arstro::svc::Service &s, const arstro::svc::Options &o); };
 *      int main(int argc, char **argv)
 *      { return arstro::svc::serviceMain<Clock>(argc, argv, {"clock", "1.0", "One tempo."}); }
 *
 *  The constructor DECLARES (and must touch no device: `--api` runs it); Service::onStart opens.
 *
 *    --socket <path>    listen here instead of <runtime dir>/<name>.sock
 *    --root <dir>       a private root for tests: settings under <dir>/config, and Options::root
 *    --foreground       print every event on stdout as `[evt] ...`
 *    --once "<line>"    run one line in a fresh instance with no socket, print the reply, exit 0/1
 *    --api [--json]     print the API document and exit
 *    --version  --help
 */
#pragma once
#include "svc/Service.h"

namespace arstro
{
namespace svc
{
    struct Options
    {
        std::string root;         // "" = the real machine; otherwise keep every file under here
        std::string socket;
        bool foreground = false;
        bool once = false;        // no loop will run: ticks and posts from workers may never come
    };

    using MakeService = std::function<std::shared_ptr<void>(Service &, const Options &)>;
    /** Exit codes: 0 good, 1 refused or could not start, 2 wrong options. */
    int serviceMain(int argc, char **argv, const Info &info, const MakeService &make);

    template <class T>
    int serviceMain(int argc, char **argv, const Info &info)
    {
        return serviceMain(argc, argv, info, [](Service &s, const Options &o) -> std::shared_ptr<void> { return std::make_shared<T>(s, o); });
    }
}
}
