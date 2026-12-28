/*
 *  A stand-in for synos-audio, -video, -clock or -guard, for the shell's own tests: it answers the
 *  contract keys the shell reads (docs/DEVELOPING.md) and writes down what the shell sends it.
 *
 *    synos_shell_fake_service <name> <dir> [key=value …]      listens on <dir>/<name>.sock and keeps
 *                                                            the lines it was sent in <dir>/<name>.log
 *
 *  It is built on svc/ like the real ones, so the socket and the grammar are the real ones too.
 */
#include "svc/Service.h"
#include <chrono>
#include <cstdio>
#include <fstream>

using namespace arstro::svc;

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    const std::string name = argv[1], dir = argv[2];
    std::ofstream log(dir + "/" + name + ".log", std::ios::app);
    Service s({name, "0.0.1", "A stand-in for the shell's tests."});
    const auto note = [&log](const std::string &line) { log << line << std::endl; };

    bool live = false, playing = true;
    double beats = 0.0;  // when it stopped
    auto since = std::chrono::steady_clock::now();
    const auto position = [&] {
        return playing ? beats + std::chrono::duration<double>(std::chrono::steady_clock::now() - since).count() * s.number("bpm") / 60.0 : beats;
    };

    s.setting(boolean("available").def(true));
    s.setting(text("reason").def(""));
    if (name == "audio")
    {
        // As in synos-audio: what was asked for, and beside it what is in force.
        s.setting(text("rate").def("auto"));
        s.setting(text("quantum").def("auto"));
        s.field(integer("rate_now"), [] { return 48000; });
        s.field(integer("quantum_now"), [] { return 64; });
        s.setting(number("latency_ms").def(5.3));
        s.setting(integer("xruns").def(0));
        s.setting(text("output").def("alsa_output.usb"));
        s.list("nodes", {text("name"), text("description")}, "", [] {
            return std::vector<Pairs>{{{"name", "alsa_output.usb"}, {"description", "USB audio interface"}}};
        });
        s.command("volume", {text("node"), number("volume")}, "", [&](const Args &a, Reply &) { note("volume " + a.text("node") + " " + a.text("volume")); });
    }
    else if (name == "video")
    {
        s.setting(boolean("recording").def(false));
        s.setting(text("source").def("cam0"));
        s.setting(integer("width").def(3840));
        s.setting(integer("height").def(2160));
        s.setting(number("fps").def(30));
        // Transient, as in the real one: a plain `state` does not show it.
        s.field(number("elapsed_s").transient(), [&] { return 247.0; });
        s.list("sources", {text("id"), text("label")}, "", [] {
            return std::vector<Pairs>{{{"id", "cam0"}, {"label", "HDMI input"}}};
        });
    }
    else if (name == "clock")
    {
        s.setting(number("bpm").def(120));
        s.setting(text("signature").def("4/4"));
        s.field(boolean("playing"), [&] { return playing; });
        s.field(integer("bar").transient(), [&] { return (int)(position() / 4) + 1; });
        s.field(integer("beat").transient(), [&] { return (int)position() % 4 + 1; });
        s.field(number("beats_total").transient(), [&] { return position(); });
        s.event("transport.changed", {boolean("playing")}, "");
        const auto run = [&](bool on) {
            beats = position();
            since = std::chrono::steady_clock::now();
            playing = on;
            note(on ? "play" : "stop");
            s.emit("transport.changed", {{"playing", on}});
        };
        s.command("play", {}, "", [run](const Args &, Reply &) { run(true); });
        s.command("stop", {}, "", [run](const Args &, Reply &) { run(false); });
    }
    else
        s.command("live", {choice("on", {"on", "off"})}, "", [&](const Args &a, Reply &) { live = a.text("on") == "on"; note(live ? "live on" : "live off"); });

    std::string error;
    if (!s.start(error)) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
    for (int i = 3; i < argc; ++i)
    {
        const Result r = s.run(std::string("set ") + argv[i]);
        if (!r.ok) { std::fprintf(stderr, "%s: %s\n", argv[i], r.error.c_str()); return 1; }
    }
    if (!s.listen(dir + "/" + name + ".sock", error)) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
    s.serve();
    s.finish();
    return 0;
}
