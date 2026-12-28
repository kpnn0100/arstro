/* What the service shows, does and refuses, on the fake graph. */
#include "Rig.h"

static void enumeration()
{
    Rig r;
    CHECK_EQ(r.get("backend"), "fake");
    CHECK_EQ(r.get("available"), "true");
    CHECK_EQ(r.get("reason"), "");
    CHECK_EQ(r.get("notice"), "");
    CHECK_EQ(r.get("output"), "alsa_output.scarlett");
    CHECK_EQ(r.get("input"), "alsa_input.scarlett");
    const auto devices = r.rows("devices"), nodes = r.rows("nodes"), ports = r.rows("ports");
    CHECK(devices.size() == 2 && devices[0].text("name") == "alsa_card.scarlett" && devices[0].text("profile") == "duplex");
    CHECK(nodes.size() == 8);
    CHECK(nodes[0].text("name") == "alsa_output.scarlett" && nodes[0].text("kind") == "sink" && nodes[0].text("device") == "alsa_card.scarlett");
    // A sink's monitor ports are not its outputs.
    CHECK(nodes[0].number("inputs") == 2 && nodes[0].number("outputs") == 0 && nodes[0].text("volume") == "1");
    CHECK(nodes[3].text("kind") == "source" && nodes[3].number("outputs") == 1);
    CHECK(nodes[5].text("name") == "fx" && nodes[5].text("kind") == "filter" && nodes[5].text("volume").empty());
    CHECK(ports.size() == 4 + 2 + 4 + 1 + 2 + 4 + 4 + 2);
    CHECK(ports[2].text("name") == "alsa_output.scarlett:monitor_FL" && ports[2].flag("monitor") && ports[2].text("direction") == "out");
    CHECK(r.rows("profiles").size() == 6);
    CHECK(r.rows("links").empty());
    // Looking changes nothing (R-AUDIO-4), and twice the same.
    CHECK(r.fake->asked.empty());
    CHECK_EQ(r.svc.run("state").text(), r.svc.run("state").text());
    CHECK_EQ(r.svc.lastError(), "");
}

static void linking()
{
    Rig r;
    CHECK_EQ(r.run("link synth alsa_output.scarlett"), "");
    CHECK_EQ(r.links(), "synth:output_FL>alsa_output.scarlett:playback_FL synth:output_FR>alsa_output.scarlett:playback_FR");
    CHECK_EQ(r.last("link.added").substr(r.last("link.added").find(" from")), " from=synth:output_FR to=alsa_output.scarlett:playback_FR");
    CHECK_EQ(r.run("link synth alsa_output.scarlett"), "'synth' and 'alsa_output.scarlett' are already linked");
    // The half that is missing is added.
    CHECK_EQ(r.run("unlink synth:output_FL alsa_output.scarlett"), "");
    CHECK(r.saw("link.removed") == 1);
    CHECK_EQ(r.links(), "synth:output_FR>alsa_output.scarlett:playback_FR");
    CHECK_EQ(r.run("link synth alsa_output.scarlett"), "");
    CHECK(r.rows("links").size() == 2);
    CHECK_EQ(r.run("unlink synth alsa_output.scarlett"), "");
    CHECK_EQ(r.links(), "");
    CHECK_EQ(r.run("unlink synth alsa_output.scarlett"), "'synth' and 'alsa_output.scarlett' are not linked");
    // Monitoring: one microphone is heard on both sides.
    CHECK_EQ(r.run("link alsa_input.codec alsa_output.scarlett"), "");
    CHECK_EQ(r.links(), "alsa_input.codec:capture_MONO>alsa_output.scarlett:playback_FL alsa_input.codec:capture_MONO>alsa_output.scarlett:playback_FR");
    // Crossed on purpose, by port.
    CHECK_EQ(r.run("link synth:output_FL recorder:input_FR"), "");
    CHECK(r.links().find("synth:output_FL>recorder:input_FR") != std::string::npos);
    // The sound of an output can be recorded from its monitor ports, and a node goes by its id too.
    CHECK_EQ(r.run("link " + r.rows("nodes")[2].text("id") + " recorder"), "");
    CHECK(r.links().find("alsa_output.codec:monitor_FL>recorder:input_FL") != std::string::npos);
}

static void loops()
{
    Rig r;
    CHECK_EQ(r.run("link fx fx"), "that would make a loop: fx -> fx");
    CHECK_EQ(r.run("link fx verb"), "");
    CHECK_EQ(r.run("link verb fx"), "that would make a loop: verb -> fx -> verb");
    CHECK_EQ(r.run("link verb:output_FL fx:input_FR"), "that would make a loop: verb -> fx -> verb");
    // Through an output and its monitor.
    CHECK_EQ(r.run("link verb alsa_output.codec"), "");
    CHECK_EQ(r.run("link alsa_output.codec fx"), "that would make a loop: alsa_output.codec -> fx -> verb -> alsa_output.codec");
    CHECK(r.rows("links").size() == 4);
    CHECK_EQ(r.get("lastError"), "that would make a loop: alsa_output.codec -> fx -> verb -> alsa_output.codec");
    CHECK(r.saw("rejected") == 4);
    // Not a loop: the same end twice, side by side.
    CHECK_EQ(r.run("link fx alsa_output.codec"), "");
    // Two nodes of one program that are connected inside it.
    r.fake->addNode("chain.in", "Stream/Input/Audio", 2, 0, "chain-1");
    r.fake->addNode("chain.out", "Stream/Output/Audio", 0, 2, "chain-1");
    CHECK_EQ(r.run("link chain.out chain.in"), "that would make a loop: chain.out -> chain.in -> chain.out");

    // A connection that is asked for but not there yet counts.
    Rig slow;
    slow.fake->deaf = true;
    CHECK_EQ(slow.run("link fx verb"), "");
    CHECK_EQ(slow.links(), "");
    CHECK_EQ(slow.run("link verb fx"), "that would make a loop: verb -> fx -> verb");
}

static void refusals()
{
    Rig r;
    const auto before = r.svc.run("state").text();
    const auto expect = [&](const std::string &line, const std::string &why) { CHECK_EQ(r.run(line), why); };
    expect("link nobody fx", "there is no node or port 'nobody'");
    expect("link synth nobody:in", "there is no node or port 'nobody:in'");
    expect("link synth:output_9 fx", "there is no port 'output_9' on 'synth'");
    expect("link recorder fx", "'recorder' has no outputs");
    expect("link synth alsa_input.codec", "'alsa_input.codec' has no inputs");
    expect("link fx:input_FL verb", "'fx:input_FL' is not an output");
    expect("link synth fx:output_FL", "'fx:output_FL' is not an input");
    expect("output nobody", "there is no node 'nobody'");
    expect("output alsa_input.codec", "'alsa_input.codec' is a source, not an output");
    expect("input alsa_output.codec", "'alsa_output.codec' is a sink, not an input");
    expect("output synth", "'synth' is a filter, not an output");
    expect("volume fx 0.5", "'fx' has no volume of its own");
    expect("mute fx on", "'fx' has no volume of its own");
    expect("volume nobody 0.5", "there is no node 'nobody'");
    expect("profile nobody off", "there is no device 'nobody'");
    expect("profile alsa_card.codec loud", "'alsa_card.codec' has no profile 'loud'; it has off, duplex, surround");
    expect("profile alsa_card.codec surround", "the profile 'surround' of 'alsa_card.codec' is not available now");
    for (const char *line : {"volume alsa_output.codec 1.5", "volume alsa_output.codec loud", "mute alsa_output.codec maybe", "set rate=44000", "set quantum=100", "set quantum=4096",
                             "set quantum=16", "set buffer=64", "measure seconds=61", "link synth", "routes", "play"})
    {
        const std::string why = r.run(line);
        CHECK(!why.empty());
        std::string word(line);
        word = word.substr(word.rfind(' ') + 1);
        if (word.find('=') != std::string::npos) word = word.substr(0, word.find('='));
        if (word != "synth" && word != "routes" && why.find(word) == std::string::npos) CHECK_EQ(why, "something naming " + word);
    }
    CHECK_EQ(r.run("set rate=44000").substr(0, 24), "rate: '44000' is not one");
    r.run("ping");
    CHECK(r.fake->asked.empty());
    // Only lastError tells of all this.
    std::string after = r.svc.run("state").text();
    const size_t at = after.find("lastError="), was = before.find("lastError=");
    CHECK_EQ(after.erase(at, after.find('\n', at) - at), std::string(before).erase(was, before.find('\n', was) - was));

    // Two programs with one name.
    r.fake->addNode("synth", "", 0, 2);
    CHECK_EQ(r.run("link synth fx").substr(0, 31), "'synth' is 2 nodes; use an id: ");
}

static void clocks()
{
    Rig r;
    CHECK_EQ(r.get("rate"), "auto");
    CHECK_EQ(r.get("rate_now") + "/" + r.get("quantum_now") + " " + r.get("clock_from"), "48000/1024 settings");
    CHECK_EQ(r.get("block_ms"), "21.33");           // 1024 / 48000
    CHECK_EQ(r.get("latency_ms"), "22.33");         // (1024 + the device's 48) / 48000
    CHECK_EQ(r.get("latency_from"), "device");
    CHECK_EQ(r.get("round_trip_ms"), "43.66");
    CHECK_EQ(r.run("set rate=96000 quantum=64"), "");
    CHECK(r.fake->graph().clock.forcedRate == 96000 && r.fake->graph().clock.forcedQuantum == 64);
    CHECK_EQ(r.get("rate_now") + "/" + r.get("quantum_now"), "96000/64");
    CHECK_EQ(r.get("block_ms"), "0.67");
    CHECK_EQ(r.get("latency_ms"), "1.17");          // (64 + 48) / 96000
    CHECK_EQ(r.last("clock.changed"), "clock.changed rate=96000 quantum=64 latency_ms=1.17 from=settings");
    for (const char *v : {"44100", "48000", "88200", "96000", "192000"})
    {
        CHECK_EQ(r.run(std::string("set rate=") + v), "");
        CHECK(r.fake->graph().clock.forcedRate == std::atoi(v));
    }
    for (int q = 32; q <= 2048; q *= 2)
    {
        CHECK_EQ(r.run("set quantum=" + std::to_string(q)), "");
        CHECK(r.fake->graph().clock.forcedQuantum == q);
    }
    CHECK_EQ(r.run("set quantum=auto"), "");
    CHECK(r.fake->graph().clock.forcedQuantum == 0 && r.fake->graph().clock.forcedRate == 192000);
    CHECK_EQ(r.get("quantum_now"), "1024");
    CHECK_EQ(r.run("set rate=auto"), "");
    CHECK(r.fake->graph().clock.forcedRate == 0);

    // An output that says nothing about itself: one block, called an estimate.
    r.fake->addNode("plain", "Audio/Sink", 0, 0);
    CHECK_EQ(r.run("output plain"), "");
    CHECK_EQ(r.last("output.changed"), "output.changed node=plain");
    CHECK_EQ(r.get("latency_ms") + " " + r.get("latency_from"), "21.33 estimate");

    // What runs wins over what the settings say.
    r.run("output alsa_output.scarlett");
    r.fake->edit().clock.quantum = 512;
    r.fake->run(1);
    r.fake->edit().clock.quantum = 1024;
    r.fake->tell();
    CHECK_EQ(r.get("quantum_now") + " " + r.get("clock_from"), "512 running");
    CHECK_EQ(r.get("load_percent"), "25");
    CHECK(r.until([&] { return r.get("clock_from") == "settings"; }));   // it stopped
    CHECK_EQ(r.get("quantum_now"), "1024");
}

static void xruns()
{
    Rig r;
    CHECK_EQ(r.get("xruns") + r.get("xruns_measured"), "0true");
    r.fake->run(1, 7);                              // from before our time: only where counting starts
    CHECK_EQ(r.get("xruns"), "0");
    r.fake->run(10);
    r.fake->run(5, 1, {"synth"});
    CHECK_EQ(r.last("xrun"), "xrun node=synth driver=alsa_output.scarlett count=1 total=1");
    CHECK_EQ(r.get("last_xrun_node"), "synth");
    CHECK(r.get("last_xrun").size() == 19);
    r.fake->run(1, 0, {"fx", "verb"});              // the device did not run dry, but a block is broken all the same
    r.until([] { return false; }, 300);
    CHECK_EQ(r.last("xrun"), "xrun node=fx,verb driver=alsa_output.scarlett count=1 total=2");
    // A storm is a few events that still add up.
    for (int i = 0; i < 50; ++i) r.fake->run(1, 2);
    CHECK_EQ(r.get("xruns"), "102");
    CHECK(r.until([&] { return r.last("xrun").find("total=102") != std::string::npos; }));
    CHECK(r.saw("xrun") <= 4);
    CHECK_EQ(r.get("last_xrun_node"), "alsa_output.scarlett");   // everybody had finished: the device itself
    // A driver that begins again at 0 is not minus something.
    r.fake->die("gone");
    r.fake->revive();
    r.fake->run(2, 0);
    CHECK_EQ(r.get("xruns"), "102");
    // Nobody looks: say so.
    CHECK_EQ(r.run("set watch_xruns=off"), "");
    CHECK(!r.fake->watching);
    CHECK_EQ(r.get("xruns_measured"), "false");
    r.run("set watch_xruns=on");
    r.fake->run(1, 3);
    CHECK_EQ(r.get("xruns"), "102");
    r.fake->edit().countsXruns = false;
    r.fake->tell();
    CHECK_EQ(r.get("xruns_measured"), "false");
    CHECK(r.get("notice").find("profiler") != std::string::npos);
}

static void volumesAndProfiles()
{
    Rig r;
    CHECK_EQ(r.run("volume alsa_output.scarlett 0.4"), "");
    CHECK_EQ(r.last("volume.changed"), "volume.changed node=alsa_output.scarlett volume=0.4 mute=false");
    CHECK_EQ(r.run("mute alsa_output.scarlett on"), "");
    CHECK_EQ(r.last("volume.changed"), "volume.changed node=alsa_output.scarlett volume=0.4 mute=true");
    CHECK(r.rows("nodes")[0].text("volume") == "0.4" && r.rows("nodes")[0].flag("mute"));
    CHECK_EQ(r.run("input alsa_input.codec"), "");
    CHECK_EQ(r.last("input.changed"), "input.changed node=alsa_input.codec");
    CHECK_EQ(r.run("profile alsa_card.codec off"), "");
    CHECK_EQ(r.last("profile.changed"), "profile.changed device=alsa_card.codec profile=off");
    CHECK(r.saw("node.removed") == 2 && r.rows("nodes").size() == 6);
    CHECK_EQ(r.run("profile alsa_card.codec duplex"), "");
    CHECK(r.rows("nodes").size() == 8);
}

static void lateAnswers()
{
    Rig r;
    r.audio->confirmMs = 100;
    r.fake->refuse = "Operation not permitted";
    CHECK_EQ(r.run("link synth:output_FL fx:input_FL"), "");
    CHECK(r.until([&] { return r.saw("request.failed"); }));
    CHECK_EQ(r.last("request.failed"), "request.failed what=\"link synth:output_FL fx:input_FL\" reason=\"Operation not permitted\"");
    r.fake->deaf = true;
    CHECK_EQ(r.run("set quantum=64"), "");
    CHECK(r.until([&] { return r.saw("request.failed") == 2; }));
    CHECK_EQ(r.last("request.failed"), "request.failed what=\"set quantum\" reason=\"not confirmed in 100 ms\"");
    CHECK_EQ(r.get("quantum_now"), "1024");         // the model does not claim it
    // A slider: only the last wish counts, and one that is there already is no wish.
    for (const char *v : {"0.1", "0.2", "0.3", "1"}) CHECK_EQ(r.run(std::string("volume alsa_output.codec ") + v), "");
    r.until([] { return false; }, 500);
    CHECK(r.saw("request.failed") == 2);
}

static void absence()
{
    Rig r("", [](audio::FakeBackend &f) { f.die("cannot connect"); });
    CHECK_EQ(r.get("available") + " " + r.get("reason"), "false cannot connect");
    CHECK_EQ(r.get("xruns_measured"), "false");
    for (const char *line : {"link synth fx", "output x", "volume x 1", "set rate=48000", "routes save", "routes restore", "measure"})
        CHECK_EQ(r.run(line), "there is no sound graph: cannot connect");
    CHECK_EQ(r.get("rate"), "auto");
    r.fake->revive();
    CHECK_EQ(r.last("available.changed"), "available.changed available=true reason=\"\"");
    CHECK_EQ(r.run("link synth fx"), "");
    // A new PipeWire has forgotten the rate; it is asked again.
    CHECK_EQ(r.run("set rate=96000"), "");
    r.fake->die("PipeWire went away");
    CHECK_EQ(r.get("available") + " " + r.get("reason"), "false PipeWire went away");
    r.fake->revive();
    CHECK(r.fake->graph().clock.forcedRate == 96000);
    CHECK(r.fake->graph().clock.forcedQuantum == 0);

    audio::NoneBackend none("no reason");
    CHECK(!none.graph().available);
}

static void readOnly()
{
    TempDir dir;
    { Rig r(dir.path); r.run("link synth fx"); r.run("routes save"); r.run("set quantum=64"); }
    Rig r(dir.path, {}, true);
    CHECK_EQ(r.get("read_only"), "true");
    for (const char *line : {"link synth fx", "output alsa_output.codec", "input alsa_input.codec", "volume alsa_output.codec 0.5", "mute alsa_output.codec on",
                             "profile alsa_card.codec off", "set rate=48000", "set quantum=auto", "routes restore"})
        CHECK_EQ(r.run(line), "synos-audio runs with --read-only");
    // Neither the kept buffer nor the kept routes were applied at the start.
    CHECK(r.fake->asked.empty());
    CHECK_EQ(r.links(), "");
}

static void measuring()
{
    Rig r;
    CHECK(r.svc.spec().command("measure")->query && !r.svc.spec().command("link")->query);
    const svc::Result now = r.svc.run("measure seconds=0");
    CHECK(now.ok && now.lines.size() == 5);
    CHECK_EQ(r.get("measuring"), "false");
    CHECK_EQ(now.lines[0], "measurements name=block kind=estimate value=21.33 unit=ms how=\"1024 frames / 48000 Hz, from PipeWire's settings; nothing runs\"");
    CHECK_EQ(now.lines[1], "measurements name=output kind=reported value=22.33 unit=ms how=\"the main output's driver\"");
    CHECK(now.lines[4].find("cable kind=unknown unit") != std::string::npos);

    r.fake->run(1);
    CHECK_EQ(r.run("measure seconds=1"), "");
    CHECK_EQ(r.run("measure"), "a measure is already running");
    r.fake->run(100, 2);
    CHECK(r.until([&] { return r.saw("measure.done"); }));
    CHECK(r.fake->asked.empty());                   // it changed nothing
    CHECK(r.last("measure.done").find("blocks=100 xruns=2 busy_max_ms=2") != std::string::npos);
    std::string all;
    for (const auto &m : r.rows("measurements")) all += m.text("name") + ":" + m.text("kind") + ":" + m.text("value") + " ";
    CHECK_EQ(all, "block:estimate:21.33 output:reported:22.33 input:reported:21.33 round_trip:estimate:43.66 cable:unknown: "
                  "blocks:measured:100 xruns:measured:2 busy_mean:measured:1.01 busy_max:measured:2 ");
    // Nothing ran: no figure is made up.
    CHECK(r.until([&] { return r.get("clock_from") == "settings"; }));
    CHECK_EQ(r.run("measure seconds=1"), "");
    CHECK(r.until([&] { return r.saw("measure.done") == 2; }));
    CHECK(r.last("measure.done").find("xruns") == std::string::npos);
    CHECK_EQ(r.rows("measurements")[6].text("kind"), "unknown");
}

int main()
{
    enumeration();
    linking();
    loops();
    refusals();
    clocks();
    xruns();
    volumesAndProfiles();
    lateAnswers();
    absence();
    readOnly();
    measuring();
    return finish();
}
