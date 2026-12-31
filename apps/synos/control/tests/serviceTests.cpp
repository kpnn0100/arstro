/* The service by its lines, on the fake backend: ports, routes, loops, what is remembered, refusals. */
#include "../../svc/tests/Check.h"
#include "ControlService.h"
#include <memory>

using namespace arstro::control;
using namespace arstro::svc;

struct Bench
{
    Service svc{{"control", "1.0", ""}};
    std::unique_ptr<ControlService> c;
    std::vector<std::string> events;
    std::string error;
    explicit Bench(const std::string &root, const std::vector<std::string> &there = {})
    {
        Options o;
        o.root = root;
        c = std::make_unique<ControlService>(svc, o, Choice{"fake"});
        svc.subscribe([this](const Event &e) { events.push_back(formatRecord(e)); });
        CHECK(svc.start(error));
        for (const std::string &p : there) CHECK(svc.run("fake plug " + p).ok);
    }
    ~Bench() { svc.finish(); }
    std::string run(const std::string &line)
    {
        const Result r = svc.run(line);
        c->fake()->pump();  // what a sequencer's descriptor would do
        return r.ok ? r.text() : "error: " + r.error;
    }
    std::string get(const std::string &k) { return svc.run("get " + k).text(); }
    int saw(const std::string &e) const
    {
        int n = 0;
        for (const std::string &x : events) n += x.compare(0, e.size(), e) == 0;
        return n;
    }
    std::string idOf(const std::string &name)
    {
        for (const Record &r : State(svc.run("state").lines).rows("ports"))
            if (r.text("name") == name) return r.text("id");
        return "";
    }
};

static const std::vector<std::string> kDevices{"keys in", "synth out", "looper both", "\"Drum Box\" both"};

static void routes(const TempDir &dir)
{
    Bench b(dir.path + "/routes", kDevices);
    CHECK_EQ(b.get("available"), "available=true\n");
    CHECK_EQ(b.get("backend"), "backend=fake\n");
    CHECK_EQ(b.get("ports"), "ports id=128:0 name=keys direction=in\nports id=129:0 name=synth direction=out\n"
                             "ports id=130:0 name=looper direction=both\nports id=131:0 name=\"Drum Box\" direction=both\n");
    CHECK_EQ(b.run("route add keys looper"), "");
    CHECK_EQ(b.run("route add 130:0 \"Drum Box\""), "");       // an id and a name
    CHECK_EQ(b.run("route add \"Drum Box\" synth"), "");
    CHECK_EQ(b.get("routes"), "routes from=keys to=looper active=true mine=true\nroutes from=looper to=\"Drum Box\" active=true mine=true\n"
                              "routes from=\"Drum Box\" to=synth active=true mine=true\n");
    CHECK(b.saw("route.added from=keys to=looper") == 1);
    CHECK(b.svc.state() == b.svc.state());

    // Loops, each by name.
    CHECK_EQ(b.run("route add \"Drum Box\" looper"), "error: that would make a loop: Drum Box -> looper -> Drum Box");
    CHECK_EQ(b.run("route add looper looper"), "error: that would make a loop: looper -> looper");
    CHECK_EQ(b.run("fake plug fx both"), "id=132:0\n");
    CHECK_EQ(b.run("route add \"Drum Box\" fx"), "");
    CHECK_EQ(b.run("route add fx looper"), "error: that would make a loop: fx -> looper -> Drum Box -> fx");
    CHECK_EQ(b.run("route add keys synth"), "");                    // two ways to one place is no loop

    // The other refusals.
    CHECK_EQ(b.run("route add keys looper"), "error: there is already a route keys -> looper");
    CHECK_EQ(b.run("route add piano synth"), "error: from: there is no port 'piano' — see get ports");
    CHECK_EQ(b.run("route add keys piano"), "error: to: there is no port 'piano' — see get ports");
    CHECK_EQ(b.run("route add synth looper"), "error: from: 'synth' does not give MIDI");
    CHECK_EQ(b.run("route add looper keys"), "error: to: 'keys' does not take MIDI");
    CHECK_EQ(b.run("route remove looper synth"), "error: there is no route looper -> synth");
    CHECK(b.run("route add keys").find("error: missing <to>") == 0);
    CHECK_EQ(b.run("route bend"), "error: unknown command 'route bend' — there is route add, route remove, route clear");

    // Another program's connection: shown, counted for loops, never changed.
    std::string error;
    CHECK(b.c->fake()->connect(b.idOf("fx"), b.idOf("synth"), error));
    b.c->fake()->pump();
    CHECK(b.saw("routes.changed") == 1);
    CHECK(b.get("routes").find("routes from=fx to=synth active=true mine=false") != std::string::npos);
    CHECK_EQ(b.run("route remove fx synth"), "error: another program connected fx -> synth; synos-control does not change it");
    CHECK_EQ(b.run("route add fx synth"), "error: another program has connected fx -> synth already");
    b.run("fake plug a both");
    b.run("fake plug b both");
    CHECK(b.c->fake()->connect(b.idOf("a"), b.idOf("b"), error));
    b.c->fake()->pump();
    CHECK_EQ(b.run("route add b a"), "error: that would make a loop: b -> a -> b");

    // Messages go along a route, and on.
    CHECK_EQ(b.run("fake play keys note_on number=60 value=90 channel=3"), "");
    CHECK(b.run("fake heard synth last=1").find(" type=note_on channel=3 number=60 value=90") != std::string::npos);

    CHECK_EQ(b.run("route remove keys synth"), "");
    CHECK(b.saw("route.removed from=keys to=synth") == 1);
    CHECK_EQ(b.run("route clear"), "");
    CHECK_EQ(b.get("routes"), "routes from=fx to=synth active=true mine=false\nroutes from=a to=b active=true mine=false\n");
    CHECK(b.saw("error ") == 0);
}

static void remembered(const TempDir &dir)
{
    const std::string root = dir.path + "/remember", file = root + "/state/synos/control/routes";
    {
        Bench b(root, kDevices);
        b.run("route add keys looper");
        b.run("route add looper \"Drum Box\"");
        b.run("clock out add synth");
        b.run("clock in set keys");
        CHECK(slurp(file).find("route from=looper to=\"Drum Box\"\n") != std::string::npos);
        CHECK(!std::filesystem::exists(file + ".new"));

        // Unplugged and back: the route is there again, on another id.
        CHECK_EQ(b.run("fake unplug looper"), "");
        CHECK(b.saw("port.removed id=130:0 name=looper") == 1);
        CHECK(b.saw("route.down from=keys to=looper reason=\"'looper' is not there\"") == 1);
        CHECK_EQ(b.get("routes"), "routes from=keys to=looper active=false mine=true reason=\"'looper' is not there\"\n"
                                  "routes from=looper to=\"Drum Box\" active=false mine=true reason=\"'looper' is not there\"\n");
        CHECK_EQ(b.run("route add \"Drum Box\" keys"), "error: to: 'keys' does not take MIDI");
        b.run("fake plug other both");
        CHECK_EQ(b.run("fake plug looper both"), "id=132:0\n");
        CHECK(b.saw("route.up from=keys to=looper") == 1);
        CHECK(b.saw("route.up from=looper to=\"Drum Box\"") == 1);
        CHECK(b.c->fake()->links().size() == 2);

        // So quickly that the list looks the same afterwards.
        const std::string id = b.idOf("looper");
        b.c->fake()->unplug(id);
        CHECK(b.c->fake()->plug("looper", true, true) == id);
        b.c->fake()->pump();
        CHECK(b.saw("route.up from=keys to=looper") == 2);
        CHECK(b.c->fake()->links().size() == 2);
        // What listens to a device and what sends it the clock comes back in the same way.
        b.run("monitor on keys");
        for (const char *name : {"keys", "synth"})
        {
            const std::string was = b.idOf(name);
            b.c->fake()->unplug(was);
            CHECK(b.c->fake()->plug(name, name[0] == 'k', name[0] == 's') == was);
            b.c->fake()->pump();
        }
        b.run("fake play keys start");
        CHECK(b.saw("monitor port=keys type=start") == 1);
        b.c->backend()->sendClock({Kind::Clock, 0, -1, -1});
        CHECK(b.c->fake()->heard(b.idOf("synth")).size() == 1);

        // Another program takes one away: it stays away, until the device was away.
        std::string error;
        CHECK(b.c->fake()->disconnect(b.idOf("keys"), b.idOf("looper"), error));
        b.c->fake()->pump();
        CHECK(b.saw("route.down from=keys to=looper reason=\"another program disconnected it\"") == 1);
        CHECK(b.saw("routes.changed") == 0);
        b.run("fake plug more in");
        CHECK(b.c->fake()->links().size() == 1);
        CHECK_EQ(b.run("route add keys looper"), "");
        CHECK(b.c->fake()->links().size() == 2);
    }
    {
        // The next run, with the devices coming one by one.
        Bench b(root);
        CHECK_EQ(b.get("clock_out") + b.get("clock_in"), "clock_out=synth\nclock_in=keys\n");
        CHECK(b.c->fake()->links().empty());
        b.run("fake plug looper both");
        b.run("fake plug \"Drum Box\" both");
        b.run("fake plug keys in");
        CHECK(b.c->fake()->links().size() == 2);
        // A second one like it gets another name and none of the routes; pulling the first leaves the second its name.
        CHECK_EQ(b.run("fake plug keys in"), "id=131:0\n");
        CHECK(b.get("ports").find("id=131:0 name=\"keys #2\"") != std::string::npos);
        CHECK(b.c->fake()->links().size() == 2);
        b.run("fake unplug keys");
        CHECK(b.get("ports").find("id=131:0 name=\"keys #2\"") != std::string::npos);
        b.run("route clear");
        CHECK(slurp(file).find("route ") == std::string::npos);
    }
    {
        std::ofstream(file) << "route from=a to=b\nroute from=b to=a\nroute from=a\nwhat is this\nroute from=a to=c\n";
        Bench b(root, {"a both", "b both", "c out"});
        CHECK(b.saw("error message=\"" + file + " line 3 is not understood") == 1);
        CHECK(b.saw("error message=\"" + file + " line 4 is not understood") == 1);
        CHECK(b.get("routes").find("routes from=b to=a active=false mine=true reason=\"it would make a loop: b -> a -> b\"") != std::string::npos);
        CHECK(b.c->fake()->links().size() == 1);
    }
}

static void clockPorts(const TempDir &dir)
{
    Bench b(dir.path + "/clock", kDevices);
    CHECK_EQ(b.get("clock_out"), "clock_out=\"\"\n");
    CHECK_EQ(b.run("clock out add synth"), "");
    CHECK_EQ(b.run("clock out add \"Drum Box\""), "");
    CHECK_EQ(b.get("clock_out"), "clock_out=\"synth, Drum Box\"\n");
    CHECK_EQ(b.run("clock out add synth"), "error: port: 'synth' gets MIDI clock already");
    CHECK_EQ(b.run("clock out add keys"), "error: port: 'keys' does not take MIDI");
    CHECK_EQ(b.run("clock out remove looper"), "error: port: 'looper' does not get MIDI clock — these do: synth, Drum Box");
    CHECK_EQ(b.run("clock in set synth"), "error: port: 'synth' does not give MIDI");
    // The clock goes round, directly and by a route.
    CHECK_EQ(b.run("clock in set \"Drum Box\""), "error: port: that would make a loop: Drum Box -> synos-clock -> Drum Box");
    CHECK_EQ(b.run("clock in set looper"), "");
    CHECK_EQ(b.run("route add \"Drum Box\" looper"), "error: that would make a loop: Drum Box -> looper -> synos-clock -> Drum Box");
    CHECK_EQ(b.run("clock out add looper"), "error: port: that would make a loop: synos-clock -> looper -> synos-clock");
    CHECK(b.saw("clock.changed clock_out=\"synth, Drum Box\" clock_in=looper") == 1);
    CHECK_EQ(b.get("clock_in_reason"), "clock_in_reason=\"'looper' sends no MIDI clock\"\n");
    CHECK_EQ(b.run("fake play looper clock"), "");
    CHECK_EQ(b.get("clock_in_reason"), "clock_in_reason=\"synos-clock is not running\"\n");
    CHECK_EQ(b.run("clock in clear"), "");
    CHECK_EQ(b.get("clock_in_reason"), "clock_in_reason=\"no port is chosen (clock in set)\"\n");
    CHECK_EQ(b.run("clock out remove synth"), "");
    CHECK_EQ(b.run("clock out remove 131:0"), "");
    CHECK_EQ(b.get("clock_out"), "clock_out=\"\"\n");
}

static void watching(const TempDir &dir)
{
    Bench b(dir.path + "/watch", kDevices);
    b.run("fake play keys note_on number=60 value=90");
    CHECK(b.saw("monitor") == 0);
    CHECK_EQ(b.run("monitor on synth"), "error: port: 'synth' does not give MIDI");
    CHECK_EQ(b.run("monitor on keys"), "");
    b.run("fake play keys note_on number=60 value=90 channel=2");
    b.run("fake play keys cc number=7 value=100");
    b.run("fake play keys bend value=-8192");
    b.run("fake play keys program number=5");
    b.run("fake play keys start");
    b.run("fake play keys clock");
    b.run("fake play looper start");
    CHECK(b.saw("monitor port=keys type=note_on channel=2 number=60 value=90") == 1);
    CHECK(b.saw("monitor port=keys type=cc channel=1 number=7 value=100") == 1);
    CHECK(b.saw("monitor port=keys type=bend channel=1 value=-8192") == 1);
    CHECK(b.saw("monitor port=keys type=program channel=1 number=5") == 1);
    CHECK(b.saw("monitor port=keys type=start") == 1);
    CHECK(b.saw("monitor ") == 5);
    // What is held and where everything stands, also of the messages that no event told.
    const std::string rows = b.run("get controls");
    CHECK(rows.find("controls port=keys channel=1 type=cc number=7 name=Volume value=100 min=0 max=127") != std::string::npos);
    CHECK(rows.find("type=program number=0 name=Program value=5") != std::string::npos && rows.find("type=bend number=0 name=\"Pitch bend\" value=-8192 min=-8192 max=8191") != std::string::npos);
    CHECK(b.run("get playing").find("playing port=keys channel=2 note=60 name=C4 velocity=90") != std::string::npos);
    b.run("fake play keys note_on number=61 value=1 channel=2");
    b.run("fake play keys note_on number=60 value=0 channel=2");
    CHECK(b.run("get playing").find("note=60") == std::string::npos && b.run("get playing").find("name=C#4") != std::string::npos);
    b.run("fake play keys cc number=123 value=0 channel=1");
    CHECK(b.run("get playing").find("C#4") != std::string::npos);  // another channel
    b.run("fake play keys cc number=123 value=0 channel=2");
    CHECK(b.run("get playing").find("playing ") == std::string::npos);
    CHECK_EQ(b.run("monitor on"), "");
    CHECK(b.run("get controls").find("controls ") == std::string::npos);
    b.events.clear();
    b.run("fake play keys start");
    CHECK_EQ(b.get("monitor_port"), "monitor_port=all\n");
    for (int i = 0; i < 500; ++i) b.run("fake play looper cc number=1 value=" + std::to_string(i % 128));
    const int shown = b.saw("monitor port=looper");
    CHECK(b.run("get controls").find("port=looper channel=1 type=cc number=1 name=Modulation value=" + std::to_string(499 % 128)) != std::string::npos);
    CHECK(shown <= 40);  // 20 in 200 ms, and no tick ran in between
    for (const double end = nowMs() + 250; nowMs() < end;) b.svc.step(10);
    int skipped = 0;
    for (const std::string &e : b.events) if (e.find("monitor.skipped count=") == 0) skipped += std::atoi(e.c_str() + 22);
    CHECK(shown + skipped == 500);
    b.run("monitor off");
    b.run("fake play looper start");
    CHECK(b.saw("monitor port=looper type=start") == 0);

    // send
    CHECK_EQ(b.run("send note synth 64 velocity=80 channel=10 length=30"), "");
    CHECK_EQ(b.run("send cc synth 74 127"), "");
    CHECK(b.c->fake()->heard(b.idOf("synth")).size() == 2);
    for (const double end = nowMs() + 2000; nowMs() < end && b.c->fake()->heard(b.idOf("synth")).size() < 3;) b.svc.step(10);
    const auto h = b.c->fake()->heard(b.idOf("synth"));
    CHECK(h.size() == 3 && h[2].message.kind == Kind::NoteOff && h[2].message.number == 64 && h[2].message.channel == 10);
    CHECK(h.size() == 3 && h[2].ns - h[0].ns >= 30000000);
    CHECK_EQ(b.run("send note keys 64"), "error: port: 'keys' does not take MIDI");
    CHECK_EQ(b.run("send note synth 128"), "error: note: '128' is outside 0 to 127");
    CHECK_EQ(b.run("send cc synth 1 200"), "error: value: '200' is outside 0 to 127");
    CHECK_EQ(b.run("send note synth 1 channel=17"), "error: channel: '17' is outside 1 to 16");
    CHECK_EQ(b.run("send sysex synth"), "error: unknown command 'send sysex synth' — there is send note, send cc");
    b.run("send note synth 65 length=10000");
    const std::string id = b.idOf("synth");
    b.svc.finish();                     // the end of the service ends the note
    CHECK(b.c->fake()->heard(id).back().message.kind == Kind::NoteOff);
    CHECK(b.saw("error ") == 0);
}

int main()
{
    TempDir dir;
    ::setenv("SYNOS_RUNTIME_DIR", (dir.path + "/run").c_str(), 1);
    routes(dir);
    remembered(dir);
    clockPorts(dir);
    watching(dir);
    return finish();
}
