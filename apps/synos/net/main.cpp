/* synos-net — Wi-Fi and Bluetooth for synos (REQUIREMENTS.md). `--backend fake` is a world in memory. */
#include "NetService.h"
#include <cstdio>
#include <cstring>

int main(int argc, char **argv)
{
    arstro::net::Choice choice;
    int n = 0;
    for (int i = 0; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--backend") != 0) { argv[n++] = argv[i]; continue; }
        choice.backend = i + 1 < argc ? argv[++i] : "";
        if (choice.backend != "auto" && choice.backend != "fake") { std::fprintf(stderr, "synos-net: --backend is auto or fake\n"); return 2; }
    }
    return arstro::svc::serviceMain(n, argv, {"net", "1.0", "Wi-Fi and Bluetooth: what is in reach, and connecting to it."},
                                    [&](arstro::svc::Service &s, const arstro::svc::Options &o) -> std::shared_ptr<void> { return std::make_shared<arstro::net::NetService>(s, o, choice); });
}
