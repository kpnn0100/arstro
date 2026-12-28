/* synos-control — MIDI devices, routes and MIDI clock (REQUIREMENTS.md). */
#include "src/ControlService.h"
#include <cstdio>
#include <cstring>

int main(int argc, char **argv)
{
    using namespace arstro;
    // The one option of our own is taken out here; svc::serviceMain knows the others.
    control::Choice choice;
    std::vector<char *> rest;
    for (int i = 0; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--backend") != 0) { rest.push_back(argv[i]); continue; }
        const std::string v = i + 1 < argc ? argv[++i] : "";
        if (v != "alsa" && v != "fake")
        {
            std::fprintf(stderr, "synos-control: --backend: '%s' is not one of alsa|fake\n", v.c_str());
            return 2;
        }
        choice.backend = v;
    }
    for (const char *a : rest)
        if (std::strcmp(a, "--help") == 0)
            std::printf("  --backend alsa|fake  the MIDI system; without it: ALSA, or the fake one when there is no sequencer\n");
    return svc::serviceMain((int)rest.size(), rest.data(), {"control", "1.0", "MIDI devices, who is connected to whom, and MIDI clock."},
                            [&](svc::Service &s, const svc::Options &o) -> std::shared_ptr<void> { return std::make_shared<control::ControlService>(s, o, choice); });
}
