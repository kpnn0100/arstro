/*
 *  synos-shell — Machine tests: the battery and what is plugged in, read from a tree laid out as the kernel's.
 */
#include "../host/Machine.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <unistd.h>
using namespace arstro::shell;
namespace fs = std::filesystem;

static int gFailed = 0, gChecks = 0;
#define CHECK(cond) do { ++gChecks; if (!(cond)) { ++gFailed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

struct Tree
{
    std::string root;
    Tree() { char b[] = "/tmp/synos-machine-XXXXXX"; root = ::mkdtemp(b); fs::create_directories(root + "/sys/class/power_supply"); fs::create_directories(root + "/sys/class/sound"); }
    ~Tree() { std::error_code e; fs::remove_all(root, e); }
    void put(const std::string &path, const std::string &text)
    {
        fs::create_directories(fs::path(root + path).parent_path());
        std::ofstream(root + path) << text << "\n";
    }
    void battery(const std::string &n, std::vector<std::pair<std::string, std::string>> f)
    {
        put("/sys/class/power_supply/" + n + "/type", "Battery");
        for (auto &x : f) put("/sys/class/power_supply/" + n + "/" + x.first, x.second);
    }
    /** A part of a device: `where` is under /sys/devices. */
    void part(const std::string &cls, const std::string &n, const std::string &where)
    {
        fs::create_directories(root + "/sys/devices/" + where);
        fs::create_directories(root + "/sys/class/" + cls + "/" + n);
        fs::create_directory_symlink(root + "/sys/devices/" + where, root + "/sys/class/" + cls + "/" + n + "/device");
    }
};

static void test_battery()
{
    Tree t;
    CHECK(!readBattery(t.root).present);
    t.put("/sys/class/power_supply/AC0/type", "Mains");
    t.put("/sys/class/power_supply/AC0/online", "1");
    CHECK(!readBattery(t.root).present);  // a plug is not a battery
    t.battery("hid-mouse", {{"scope", "Device"}, {"capacity", "3"}, {"status", "Discharging"}});
    CHECK(!readBattery(t.root).present);  // and a mouse's is not ours
    t.battery("BAT0", {{"scope", "System"}, {"present", "1"}, {"capacity", "42"}, {"status", "Discharging"}});
    BatteryState b = readBattery(t.root);
    CHECK(b.present && b.percent == 42 && b.state == "discharging" && !b.low());
    for (const auto &s : std::vector<std::pair<std::string, std::string>>{{"Charging", "charging"}, {"Full", "full"}, {"Not charging", "idle"}, {"Unknown", "unknown"}})
    {
        t.battery("BAT0", {{"status", s.first}});
        CHECK(readBattery(t.root).state == s.second);
    }
    // A driver that gives no percent, only what it holds.
    fs::remove(t.root + "/sys/class/power_supply/BAT0/capacity");
    t.battery("BAT0", {{"charge_now", "650000"}, {"charge_full", "1300000"}});
    CHECK(readBattery(t.root).percent == 50);
    // Two: the larger one counts for more.
    t.battery("BAT0", {{"capacity", "100"}, {"energy_now", "30"}, {"energy_full", "30"}, {"status", "Full"}});
    t.battery("BAT1", {{"capacity", "0"}, {"energy_now", "0"}, {"energy_full", "10"}, {"status", "Charging"}});
    b = readBattery(t.root);
    CHECK(b.percent == 75 && b.state == "charging");
    t.battery("BAT0", {{"present", "0"}});
    CHECK(readBattery(t.root).percent == 0);
}

static void test_plugged()
{
    Tree t;
    PlugWatch w;
    double now = 0;
    const auto look = [&](double ms) { now += ms; return w.look(readPlugged(t.root), now); };
    t.put("/proc/asound/cards", " 0 [dp0            ]: rockchip_dp0 - rockchip,dp0\n                      x\n 1 [Mini           ]: USB-Audio - Mini Keys");
    t.part("sound", "card0", "platform/dp0");
    t.put("/sys/class/sound/card0/pcmC0D0p/dev", "1");
    CHECK(look(0).empty() && look(5000).empty());  // it was there before us
    // A keyboard: a card with MIDI and no sound.
    t.put("/sys/devices/usb1/1-1/idVendor", "0944");
    t.put("/sys/devices/usb1/1-1/product", "microKEY2");
    t.part("sound", "card1", "usb1/1-1/1-1:1.0");
    CHECK(look(100).empty());                      // no part of it is ready yet
    t.put("/sys/class/sound/card1/midiC1D0/dev", "1");
    CHECK(look(500).empty() && look(500).empty());
    auto n = look(500);
    CHECK(n.size() == 1 && n[0].name == "microKEY2" && n[0].what() == "MIDI");
    CHECK(look(500).empty() && look(5000).empty()); // said once
    // A camera with a microphone, whose parts come one after another: one device.
    t.put("/sys/devices/usb1/1-2/idVendor", "046d");
    t.put("/sys/devices/usb1/1-2/product", "HD Webcam");
    t.part("video4linux", "video5", "usb1/1-2/1-2:1.0");
    t.part("video4linux", "video6", "usb1/1-2/1-2:1.0");
    CHECK(look(100).empty() && look(500).empty());
    t.part("sound", "card2", "usb1/1-2/1-2:1.2");
    t.put("/sys/class/sound/card2/pcmC2D0c/dev", "1");
    CHECK(look(300).empty() && look(400).empty());
    n = look(400);
    CHECK(n.size() == 1 && n[0].name == "HD Webcam" && n[0].what() == "Video and audio");
    // Out and in again is news again.
    fs::remove_all(t.root + "/sys/class/sound/card1");
    CHECK(look(500).empty());
    t.part("sound", "card1", "usb1/1-1/1-1:1.0");
    t.put("/sys/class/sound/card1/midiC1D0/dev", "1");
    look(500);
    CHECK(look(1000).size() == 1);
}

int main()
{
    test_battery();
    test_plugged();
    std::printf("%d checks, %d failed\n", gChecks, gFailed);
    return gFailed != 0;
}
