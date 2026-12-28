/* synos-cc over several services (R-MCP-1…3), driven as a person types it. */
#include "Fakes.h"
#include <sys/socket.h>
#include <sys/un.h>

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    Place place;
    const std::string program = argv[1], err = place.dir + "/err.txt";
    const auto run = [&](const std::vector<std::string> &a) { return cc(program, a, err); };

    // Nothing runs: said so, and the shell's document is there all the same.
    CHECK(run({"services"}).out.empty());
    Ran r = run({"audio", "ping"});
    CHECK(r.code == 1);
    HAS(r.err, "error: no service 'audio' is running (running: none)");
    HAS(run({"api"}).out, "# synos-shell API");
    HAS(run({"shell", "api", "--json"}).out, "{\n  \"app\": \"synos-shell\"");

    FakeAudio audio;
    r = run({"services"});
    CHECK(r.code == 0);
    HAS(r.out, "service name=audio answers=true version=3.1\n");

    // One line, its reply and its exit code.
    r = run({"audio", "set", "quantum=128"});
    CHECK(r.code == 0 && audio.changes == 1);
    HAS(run({"audio", "get", "quantum"}).out, "quantum=128");
    r = run({"audio", "set", "quantun=64"});
    CHECK(r.code == 1 && audio.changes == 1);
    HAS(r.err, "error: unknown key 'quantun'");
    // Quoting: several arguments are quoted for the grammar, one is the line itself.
    run({"audio", "set", "label=two words"});
    HAS(run({"audio", "get", "label"}).out, "label=\"two words\"");
    run({"audio", "set label=\"three small words\""});
    HAS(run({"audio", "get", "label"}).out, "label=\"three small words\"");

    // A service that starts later appears by itself, in every merged answer.
    HASNOT(run({"services"}).out, "zither");
    struct Later : Fake { Later() : Fake("zither") { svc.field(integer("strings"), [] { return 32; }); go(); } } later;
    HAS(run({"services"}).out, "service name=zither answers=true");
    r = run({"state"});
    CHECK(r.code == 0);
    HAS(r.out, "audio setting quantum=128\n");
    HAS(r.out, "zither strings=32\n");
    HASNOT(r.out, "level=");
    HAS(run({"state", "--full"}).out, "audio level=-12.5\n");
    HAS(run({"api"}).out, "# synos-zither API");
    std::string bad;
    const Json doc = Json::parse(run({"api", "--json"}).out, bad);
    CHECK(bad.empty());
    CHECK(doc["services"]["audio"]["running"].asBool());
    CHECK(doc["services"]["zither"]["api"]["app"].asString() == "synos-zither");
    CHECK(!doc["services"]["shell"]["running"].asBool(true));
    CHECK(doc["services"]["shell"]["api"]["commands"].size() > 10);

    // A socket nobody answers on is shown, and does not hide the others or hold them up.
    {
        const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        sockaddr_un a{};
        a.sun_family = AF_UNIX;
        std::snprintf(a.sun_path, sizeof a.sun_path, "%s", socketPath("deaf").c_str());
        CHECK(::bind(fd, (sockaddr *)&a, sizeof a) == 0 && ::listen(fd, 4) == 0);
        std::ofstream(socketPath("notasocket")) << "x";
        const double t = nowMs();
        r = run({"services"});
        CHECK(nowMs() - t < 2500);
        HAS(r.out, "service name=deaf answers=false reason=\"deaf: no answer in time");
        HAS(r.out, "name=audio answers=true");
        HASNOT(r.out, "notasocket");
        r = run({"state"});
        CHECK(r.code == 1);
        HAS(r.out, "deaf error: ");
        HAS(r.out, "zither strings=32\n");
        ::close(fd);
        ::unlink(a.sun_path);
    }
    // The shell's frame socket for apps lies in the same directory and is not spoken to.
    {
        std::filesystem::create_symlink(socketPath("audio"), runtimeDir() + "/x");  // only sockets count, by name
        struct Apps : Fake { Apps() : Fake("shell-apps-77") { go(); } } apps;
        HASNOT(run({"services"}).out, "shell-apps");
    }

    // watch, one and merged.
    const std::string one = place.dir + "/one.txt", all = place.dir + "/all.txt";
    const std::string q = "'" + program + "'";
    (void)!std::system(("timeout 1.5 " + q + " audio watch > " + one + " 2>&1 & timeout 1.5 " + q + " watch > " + all + " 2>&1 & sleep 0.6; " + q +
                        " audio set quantum=512; wait").c_str());
    HAS(slurp(one), "setting.changed key=quantum value=512\n");
    HASNOT(slurp(one), "audio setting");
    HAS(slurp(all), "audio setting.changed key=quantum value=512\n");

    CHECK(run({}).code == 2);
    CHECK(run({"audio"}).code == 2);
    CHECK(run({"mcp", "--bogus"}).code == 2);
    CHECK(run({"mcp", "--rate", "x"}).code == 2);
    return finish();
}
