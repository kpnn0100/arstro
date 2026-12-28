/*
 *  The machine's own PipeWire, READ ONLY. The back end is locked with readOnly, so no request can leave it; the test
 *  proves the lock first. It compares what we list with what PipeWire's own tools list, and checks that the settings
 *  are as before. Skipped (77) when there is no PipeWire.
 */
#include "Audio.h"
#include "Check.h"
#include "svc/Client.h"
#include <set>

using namespace arstro;

static std::string output(const char *command)
{
    std::string o;
    FILE *p = ::popen(command, "r");
    char b[4096];
    while (p)
    {
        const size_t n = std::fread(b, 1, sizeof b, p);
        if (!n) break;
        o.append(b, n);
    }
    if (p) ::pclose(p);
    return o;
}

int main()
{
    const char *settings = "pw-metadata -n settings 2>/dev/null";
    const std::string before = output(settings);

    svc::Service s({"audio", "test", "A test."});
    auto made = audio::makePipewireBackend();
    audio::Backend *b = made.get();
    b->readOnly = true;
    std::string e;
    CHECK(!b->link("", 1, 2, e) && !b->unlink("", 1, e) && !b->setDefault("", true, "x", e) && !b->setClock("", 48000, 64, e)
          && !b->setVolume("", 1, 0.5, e) && !b->setMute("", 1, true, e) && !b->setProfile("", 1, 0, e));
    CHECK_EQ(e, "synos-audio runs with --read-only");
    if (gFailed) return finish();  // not one step nearer to the machine

    svc::Options o;
    o.once = true;
    audio::Audio audio(s, o, std::move(made));
    CHECK(s.start(e));
    const svc::State state(s.run("state --full").lines);
    if (!state.flag("available"))
    {
        std::printf("SKIPPED: %s\n", state.text("reason").c_str());
        s.finish();
        return 77;
    }
    std::printf("available, rate_now=%s quantum_now=%s clock_from=%s output='%s' input='%s'\nnotice: %s\n", state.text("rate_now").c_str(), state.text("quantum_now").c_str(),
                state.text("clock_from").c_str(), state.text("output").c_str(), state.text("input").c_str(), state.text("notice").c_str());
    for (const char *list : {"devices", "nodes", "ports", "links"}) std::printf("%s: %zu\n", list, state.rows(list).size());
    for (const auto &n : state.rows("nodes")) std::printf("  %s\n", svc::formatRecord(n).c_str());
    CHECK(state.number("rate_now") > 0 && state.number("quantum_now") > 0);
    CHECK(!s.run("set rate=48000").ok);

    // PipeWire's own tool, asked the same thing.
    const std::string dump = output("pw-cli ls Node 2>/dev/null");
    if (dump.empty()) std::printf("pw-cli is not here; the list is not compared\n");
    else
    {
        std::set<std::string> theirs, ours;
        std::string name;
        bool sound = false;
        const auto take = [&] { if (sound && !name.empty()) theirs.insert(name); name.clear(); sound = false; };
        for (size_t at = 0; at < dump.size();)
        {
            size_t end = dump.find('\n', at);
            if (end == std::string::npos) end = dump.size();
            const std::string line = dump.substr(at, end - at);
            at = end + 1;
            if (line.find(", type ") != std::string::npos) take();
            const size_t q = line.find('"');
            const std::string v = q == std::string::npos ? "" : line.substr(q + 1, line.rfind('"') - q - 1);
            if (line.find(" node.name = ") != std::string::npos) name = v;
            if (line.find(" media.class = ") != std::string::npos) sound = v.find("Audio") != std::string::npos;
        }
        take();
        for (const auto &n : state.rows("nodes"))
            if (n.text("class").find("Audio") != std::string::npos) ours.insert(n.text("name"));
        CHECK(ours == theirs);
        std::printf("audio nodes: pw-cli %zu, synos-audio %zu\n", theirs.size(), ours.size());
    }
    s.finish();
    CHECK_EQ(output(settings), before);
    return finish();
}
