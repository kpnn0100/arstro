/* synos_svc tests — plain asserts, as in the rest of the suite. */
#pragma once
#include "svc/Service.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unistd.h>

static int gFailed = 0, gChecks = 0;
#define CHECK(cond) do { ++gChecks; if (!(cond)) { ++gFailed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { ++gChecks; const std::string x_ = (a), y_ = (b); if (x_ != y_) { ++gFailed; \
    std::printf("FAIL %s:%d  %s\n  got  '%s'\n  want '%s'\n", __FILE__, __LINE__, #a, x_.c_str(), y_.c_str()); } } while (0)

/** A private place for sockets and files, gone at the end. */
struct TempDir
{
    std::string path;
    TempDir()
    {
        char a[] = "/dev/shm/synos-svc-XXXXXX", b[] = "/tmp/synos-svc-XXXXXX";
        const char *p = ::mkdtemp(a);
        if (!p) p = ::mkdtemp(b);
        if (!p) { std::perror("mkdtemp"); std::exit(1); }
        path = p;
    }
    ~TempDir() { std::error_code ignored; std::filesystem::remove_all(path, ignored); }
};

inline std::string slurp(const std::string &path)
{
    std::ifstream in(path);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

inline double nowMs()
{
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

/** A small service with one of each thing. */
struct Rig
{
    arstro::svc::Service svc;
    std::vector<std::string> events;
    int runs = 0, position = 0;
    explicit Rig(const std::string &name = "rig") : svc({name, "1.2", "A test."})
    {
        using namespace arstro::svc;
        svc.command("go", {number("bpm").unit("bpm").range(20, 300), choice("mode", {"internal", "midi"}).key().def("internal"),
                           text("note").key().optional(), flag("fast")},
                    "Go.", [this](const Args &a, Reply &r) { ++runs; r.line("bpm=" + Value(a.number("bpm")).text + " mode=" + a.text("mode")); });
        svc.command("go back", {}, "Go back.", [this](const Args &, Reply &) { ++runs; });
        svc.command("open", {text("path")}, "Open.", [](const Args &a, Reply &r) { r.fail("cannot open " + a.text("path")); });
        svc.query("echo", {text("t").many()}, "Print each word on a line.", [](const Args &a, Reply &r) { for (auto &l : a.list("t")) r.line(l); });
        svc.query("big", {integer("n")}, "Many lines.", [](const Args &a, Reply &r) { for (int64_t i = 0; i < a.integer("n"); ++i) r.line(std::string(99, 'x')); });
        svc.command("burst", {integer("n")}, "Many events.", [this](const Args &a, Reply &) { for (int64_t i = 0; i < a.integer("n"); ++i) svc.emit("tick", {{"n", i}}); });
        svc.event("tick", {integer("n"), text("why").optional()}, "A tick.");
        svc.field(integer("position").transient(), [this] { return ++position; });
        svc.field(number("rate").unit("Hz"), [] { return 48000.0; });
        svc.list("device", {integer("id"), text("name"), number("load").transient()}, "A device.",
                 [] { return std::vector<Pairs>{{{"id", 1}, {"name", "Big Mic"}, {"load", 0.5}}, {{"id", 2}, {"name", "x"}, {"load", 1}}}; });
        svc.setting(number("gain").unit("dB").range(-60, 12).def(0));
        svc.setting(choice("source", {"mic", "line"}).def("mic"));
        svc.setting(boolean("mute").def(false));
        svc.setting(text("label").def(""));
        svc.subscribe([this](const Event &e) { events.push_back(formatRecord(e)); });
    }
    bool saw(const std::string &prefix) const
    {
        for (const std::string &e : events)
            if (e.compare(0, prefix.size(), prefix) == 0) return true;
        return false;
    }
};

inline int finish()
{
    std::printf("%d checks, %d failed\n", gChecks, gFailed);
    return gFailed ? 1 : 0;
}
