/* Plugging, unplugging, and what is remembered. */
#include "Rig.h"
#include <fstream>
#include <sstream>
#include <sys/stat.h>

static std::string slurp(const std::string &path)
{
    std::ifstream in(path);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}
static const char *kBoth = "synth:output_FL>alsa_output.scarlett:playback_FL synth:output_FR>alsa_output.scarlett:playback_FR";

static void hotplug()
{
    TempDir dir;
    const std::string file = dir.path + "/state/synos/audio/routes";
    Rig r(dir.path);
    r.run("link synth alsa_output.scarlett");
    CHECK_EQ(r.svc.run("routes save").text(), "saved=2 kept_absent=0\n");
    CHECK_EQ(slurp(file), "# Written by synos-audio (routes save).\nroute from=synth:output_FL to=alsa_output.scarlett:playback_FL\n"
                          "route from=synth:output_FR to=alsa_output.scarlett:playback_FR\n");
    const std::string id = r.rows("devices")[0].text("id");
    r.fake->unplug("alsa_card.scarlett");
    CHECK_EQ(r.last("device.removed"), "device.removed id=" + id + " name=alsa_card.scarlett");
    CHECK(r.saw("link.removed") == 2 && r.saw("node.removed") == 2);
    CHECK_EQ(r.links(), "");
    CHECK_EQ(r.rows("routes")[0].text("status"), "absent");
    // Saving now must not lose the device that is away (R-AUDIO-15).
    r.run("link fx alsa_output.codec");
    CHECK_EQ(r.svc.run("routes save").text(), "saved=2 kept_absent=2\n");
    r.run("unlink fx alsa_output.codec");

    r.fake->plug("alsa_card.scarlett");
    CHECK(r.saw("device.added") == 1);
    CHECK(r.rows("devices").back().text("id") != id);      // a new id, the same name
    CHECK_EQ(r.links(), kBoth);                            // and only what came back: the unlinked one was a person's choice
    CHECK(r.saw("route.restored") == 2);
    CHECK_EQ(r.last("route.restored"), "route.restored from=synth:output_FR to=alsa_output.scarlett:playback_FR");
    CHECK_EQ(r.rows("routes")[2].text("status"), "ready");
    CHECK_EQ(r.svc.run("routes restore").text(), "asked fx:output_FL -> alsa_output.codec:playback_FL\nasked fx:output_FR -> alsa_output.codec:playback_FR\n");

    // Not when it was told not to; a program that returns counts like a device.
    r.run("set routes_auto=off");
    r.fake->removeNode("synth");
    r.fake->addNode("synth", "", 0, 2);
    CHECK(r.links().find("synth") == std::string::npos);
    r.run("set routes_auto=on");
    r.fake->removeNode("synth");
    r.fake->addNode("synth", "", 0, 2);
    CHECK(r.links().find(kBoth) != std::string::npos);

    CHECK_EQ(r.run("routes clear"), "");
    CHECK(r.rows("routes").empty() && !r.links().empty());
    CHECK_EQ(slurp(file), "# Written by synos-audio (routes save).\n");
}

static void reusedId()
{
    // PipeWire gives a dead node's id to the next one, both between two looks of ours.
    Rig r;
    audio::Graph &g = r.fake->edit();
    const uint32_t id = (uint32_t)r.rows("nodes")[4].number("id");
    g.nodes[id].name = "other";
    g.nodes[id].birth = 99;
    r.fake->tell();
    CHECK_EQ(r.last("node.removed"), "node.removed id=" + std::to_string(id) + " name=synth");
    CHECK_EQ(r.last("node.added"), "node.added id=" + std::to_string(id) + " name=other");
}

static void loopInFile()
{
    TempDir dir;
    { Rig r(dir.path); r.run("link fx verb"); r.run("routes save"); }
    {
        std::ofstream out(dir.path + "/state/synos/audio/routes", std::ios::app);
        out << "route from=verb:output_FL to=fx:input_FL\nrubbish here\nroute from=x\n";
    }
    Rig r(dir.path);
    CHECK_EQ(r.links(), "fx:output_FL>verb:input_FL fx:output_FR>verb:input_FR");
    CHECK_EQ(r.last("route.skipped"), "route.skipped from=verb:output_FL to=fx:input_FL reason=\"that would make a loop: verb -> fx -> verb\"");
    CHECK(r.saw("error") == 2);
    CHECK(r.last("error").find("line 6 is not a route") != std::string::npos);
}

static void persistence()
{
    TempDir dir;
    {
        Rig r(dir.path);
        r.run("link synth alsa_output.scarlett");
        r.run("routes save");
        r.run("set rate=96000 quantum=128 watch_xruns=off");
        r.run("set rate=auto");
    }
    Rig r(dir.path);
    CHECK_EQ(r.get("rate") + " " + r.get("quantum") + " " + r.get("watch_xruns"), "auto 128 false");
    CHECK(r.fake->graph().clock.forcedQuantum == 128 && r.fake->graph().clock.forcedRate == 0);
    CHECK_EQ(r.links(), kBoth);
    CHECK(!r.fake->watching);
    CHECK(::access((dir.path + "/state/synos/audio/routes.new").c_str(), F_OK) != 0);

    // A file that cannot be written: refused, and what was remembered stays.
    r.run("link fx verb");
    const std::string folder = dir.path + "/state/synos/audio";
    std::filesystem::remove_all(folder);
    { std::ofstream block(folder); }
    CHECK(!r.run("routes save").empty());
    CHECK(r.rows("routes").size() == 2);
    CHECK(!r.run("routes clear").empty());
    CHECK(r.rows("routes").size() == 2);

    // One that cannot be read is not written over.
    std::filesystem::remove(folder);
    std::filesystem::create_directories(folder + "/routes");
    Rig broken(dir.path);
    CHECK(broken.last("error").find("cannot read") != std::string::npos);
    CHECK(broken.run("routes save").find("no file to keep routes in") != std::string::npos);

    Rig once;   // --once without --root
    CHECK(once.run("routes save").find("--once") != std::string::npos);
}

int main()
{
    hotplug();
    reusedId();
    loopInFile();
    persistence();
    return finish();
}
