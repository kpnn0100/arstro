/* synos-net — the service on the fake back end: what it lists, asks for, refuses and tells. */
#include "NetService.h"
#include <cstdio>
#include <unistd.h>
using namespace arstro::svc;
using namespace arstro::net;

static int gFailed = 0, gChecks = 0;
#define CHECK(cond) do { ++gChecks; if (!(cond)) { ++gFailed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

struct Rig
{
    Service svc{{"net", "1", ""}};
    NetService net{svc, Options{}, Choice{"fake"}};
    std::string events;
    Rig()
    {
        svc.subscribe([this](const Event &e) { events += formatRecord(e) + "\n"; });
        std::string error;
        CHECK(svc.start(error));
        svc.step(0);
    }
    ~Rig() { svc.finish(); }
    bool saw(const std::string &s) const { return events.find(s) != std::string::npos; }
    bool until(const std::string &line)
    {
        for (int i = 0; i < 80; ++i) { if (svc.run("state").text().find(line) != std::string::npos) return true; svc.step(50); }
        return false;
    }
    Record row(const char *list, const std::string &name)
    {
        Record found;
        for (const std::string &l : svc.run(std::string("get ") + list).lines) { Record r; if (parseRecord(l, r) && r.text("name") == name) found = r; }
        return found;
    }
};

static void test_wifi()
{
    Rig r;
    CHECK(r.until("wifi_network=Studio\n") && !r.saw("wifi.connected"));  // it was so before
    CHECK(r.row("network", "Studio").flag("connected") && r.row("network", "Studio").text("signal") == "Strong");
    CHECK(!r.svc.run("wifi connect \"Rehearsal Room\"").ok);               // it needs a password
    CHECK(!r.svc.run("wifi connect \"Rehearsal Room\" password=short").ok);
    CHECK(!r.svc.run("wifi connect Office").ok && !r.svc.run("wifi connect Nowhere").ok);
    CHECK(r.svc.run("wifi connect \"Rehearsal Room\" password=\"wrong horse\"").ok);
    CHECK(r.row("network", "Rehearsal Room").text("doing") == "connecting");
    CHECK(r.until("error=\"The password is wrong.\" retry=true"));
    CHECK(r.saw("failed what=wifi.connect target=\"Rehearsal Room\" reason=\"The password is wrong.\"") && !r.saw("wrong horse"));
    CHECK(r.svc.run("wifi connect \"Rehearsal Room\" password=\"correct horse\"").ok && r.until("wifi_network=\"Rehearsal Room\""));
    CHECK(r.saw("wifi.disconnected network=Studio") && r.saw("wifi.connected network=\"Rehearsal Room\"") && r.row("network", "Rehearsal Room").text("error").empty());
    CHECK(r.svc.run("wifi join Backstage password=\"correct horse\"").ok && r.until("wifi_network=Backstage"));
    CHECK(r.svc.run("wifi join Nobody").ok && !r.svc.run("wifi join \"\"").ok);
    for (int i = 0; i < 10; ++i) r.svc.step(100);
    CHECK(r.saw("failed what=wifi.connect target=Nobody"));
    CHECK(r.svc.run("wifi connect Studio").ok && r.until("wifi_network=Studio"));  // a known one needs none
    CHECK(r.svc.run("wifi forget \"Rehearsal Room\"").ok);
    for (int i = 0; i < 10; ++i) r.svc.step(100);
    CHECK(!r.row("network", "Rehearsal Room").flag("saved") && !r.svc.run("wifi forget Cafe").ok);
    CHECK(r.svc.run("wifi disconnect").ok && r.until("wifi_network=\"\"") && !r.svc.run("wifi disconnect").ok);
    CHECK(r.svc.run("wifi off").ok && r.until("wifi=false") && r.svc.run("get network").lines.empty() && !r.svc.run("wifi scan").ok);
    CHECK(r.svc.run("wifi on").ok && r.until("wifi=true") && r.svc.run("wifi scan").ok && r.until("wifi_scanning=true") && r.until("wifi_scanning=false"));
    CHECK(r.svc.lastError().find("horse") == std::string::npos && !r.saw("error message"));
}

static void test_bluetooth()
{
    Rig r;
    CHECK(!r.svc.run("bluetooth scan on").ok);
    CHECK(r.svc.run("bluetooth on").ok && r.until("bluetooth=true") && r.svc.run("bluetooth scan on").ok && r.until("name=Headphones"));
    CHECK(!r.svc.run("bluetooth connect Headphones").ok && r.svc.run("bluetooth pair Headphones").ok);
    CHECK(r.row("device", "Headphones").text("doing") == "pairing");
    CHECK(r.until("name=Headphones kind=Audio paired=true connected=true") && r.saw("bluetooth.connected id=00:11:22:33:44:02 name=Headphones kind=Audio"));
    // One that wants to know whether the code is the same.
    CHECK(!r.svc.run("bluetooth answer yes").ok && r.svc.run("bluetooth pair \"Keys Air\"").ok && r.until("pairing_kind=confirm\npairing_code=482913"));
    CHECK(r.svc.run("bluetooth answer off").ok && r.until("error=\"Pairing was cancelled.\"") && r.until("pairing_kind=none"));
    r.svc.run("bluetooth pair \"Keys Air\"");
    CHECK(r.until("pairing_kind=confirm") && r.svc.run("bluetooth answer on").ok && r.until("name=\"Keys Air\" kind=MIDI paired=true connected=true"));
    // One that wants the code typed on itself.
    r.svc.run("bluetooth pair \"Typing Board\"");
    CHECK(r.until("pairing_kind=show") && r.until("name=\"Typing Board\" kind=Keyboard paired=true"));
    CHECK(r.svc.run("bluetooth connect \"Old Speaker\"").ok && r.until("error=\"The device does not answer."));
    CHECK(r.svc.run("bluetooth disconnect Headphones").ok && r.until("name=Headphones kind=Audio paired=true connected=false") && r.saw("bluetooth.disconnected"));
    CHECK(r.svc.run("bluetooth remove Headphones").ok);
    for (int i = 0; i < 10; ++i) r.svc.step(100);
    CHECK(r.row("device", "Headphones").name.empty() && !r.saw("error message"));
}

int main()
{
    test_wifi();
    test_bluetooth();
    std::printf("%d checks, %d failed\n", gChecks, gFailed);
    return gFailed != 0;
}
