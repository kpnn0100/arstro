/*
 *  synos-audio — the program. It adds two options to those every service has (svc/Main.h):
 *
 *    --backend pipewire|fake|none   what to manage; pipewire when built with it
 *    --read-only                    look, and refuse every change
 */
#include "Audio.h"
#include "FakeBackend.h"
#include <cstdio>
#include <cstring>

using namespace arstro;

int main(int argc, char **argv)
{
    std::string kind = "pipewire";
    bool readOnly = false, help = false;
    std::vector<char *> rest{argv[0]};
    for (int i = 1; i < argc; ++i)
    {
        if (!std::strcmp(argv[i], "--read-only")) readOnly = true;
        else if (!std::strcmp(argv[i], "--backend"))
        {
            kind = i + 1 < argc ? argv[++i] : "";
            if (kind != "pipewire" && kind != "fake" && kind != "none")
            {
                std::fprintf(stderr, "synos-audio: --backend: '%s' is not one of pipewire, fake, none\n", kind.c_str());
                return 2;
            }
        }
        else
        {
            help = help || !std::strcmp(argv[i], "--help");
            rest.push_back(argv[i]);
            // The word after one of these is its value, even when it looks like ours.
            for (const char *takes : {"--socket", "--root", "--once"})
                if (!std::strcmp(argv[i], takes) && i + 1 < argc) { rest.push_back(argv[++i]); break; }
        }
    }
    const int code = svc::serviceMain((int)rest.size(), rest.data(), {"audio", "1.0", "The machine's sound: devices, rate and buffer, connections, drop-outs. PipeWire carries the samples; this only manages it."},
        [&](svc::Service &s, const svc::Options &o) -> std::shared_ptr<void> {
            std::unique_ptr<audio::Backend> b;
            if (kind == "fake") b = std::make_unique<audio::FakeBackend>();
            else if (kind == "none") b = std::make_unique<audio::NoneBackend>("started with --backend none");
            else b = audio::makePipewireBackend();
            b->readOnly = readOnly;
            return std::make_shared<audio::Audio>(s, o, std::move(b));
        });
    if (help) std::printf("  --backend <b>      pipewire, fake (a small studio in memory) or none\n"
                          "  --read-only        look, and refuse every change\n");
    return code;
}
