#include "Check.h"
#include "svc/Paths.h"
#include "svc/Settings.h"
#include <atomic>
#include <sys/stat.h>
#include <thread>
using namespace arstro::svc;

static void test_kept_between_runs()
{
    TempDir t;
    const std::string path = settingsPath("rig", t.path);
    CHECK_EQ(path, t.path + "/config/synos/rig.conf");
    std::string e;
    {
        Rig r;
        CHECK(r.svc.settingsFile(path, e) && !r.saw("setting.ignored"));
        CHECK(r.svc.run("set gain=-6 label=\"a \\\"b\\\"\\nc\" source=line").ok);
        CHECK(::access(path.c_str(), F_OK) != 0);  // not at every step of a slider
        const double from = nowMs();
        while (::access(path.c_str(), F_OK) != 0 && nowMs() - from < 5000) r.svc.step(1000);
        CHECK(nowMs() - from >= 400 && nowMs() - from < 3000);
        CHECK_EQ(slurp(path), "# Written by the service. Keys that have their default value are left out.\n"
                              "gain=-6\nsource=line\nlabel=\"a \\\"b\\\"\\nc\"\n");
        CHECK(::access((path + ".new").c_str(), F_OK) != 0);
        CHECK(r.svc.run("set mute=on source=mic").ok);
    }  // the end writes what was still waiting
    Rig r;
    CHECK(r.svc.settingsFile(path, e));
    CHECK(r.svc.number("gain") == -6 && r.svc.flag("mute") && r.svc.text("source") == "mic" && r.svc.text("label") == "a \"b\"\nc");
}

static void test_a_bad_line_is_reported_and_ignored()
{
    TempDir t;
    const std::string path = t.path + "/rig.conf";
    { std::ofstream f(path); f << "# mine\n\ngain=3\nold-key=1\nsource=usb\nnonsense\nlabel=\"open\nmute=on\n"; }
    Rig r;
    std::string e;
    CHECK(r.svc.settingsFile(path, e));
    CHECK(r.svc.number("gain") == 3 && r.svc.flag("mute") && r.svc.text("source") == "mic");
    CHECK(r.saw("setting.ignored key=old-key reason=\"unknown key\""));
    CHECK(r.saw("setting.ignored key=source reason=\"source: 'usb' is not one of mic|line\""));
    CHECK(r.saw("setting.ignored key=nonsense reason=\"not a key=value line\""));
    CHECK(r.events.size() == 4 && !r.svc.lastError().empty());
}

static void test_never_half_written()
{
    TempDir t;
    const std::string path = t.path + "/x.conf";
    std::string e;
    const std::string big(20000, 'a'), other(30000, 'b');
    CHECK(saveSettings(path, {{"label", big}}, e));
    std::atomic<bool> done{false};
    std::atomic<int> torn{0}, reads{0};
    std::thread reader([&] {
        while (!done)
        {
            const std::string s = slurp(path);
            ++reads;
            if (s.empty() || s.back() != '\n' || (s.find(big) == std::string::npos && s.find(other) == std::string::npos)) ++torn;
        }
    });
    int bad = 0;
    for (int i = 0; i < 300; ++i) bad += !saveSettings(path, {{"label", i % 2 ? big : other}}, e);
    done = true;
    reader.join();
    CHECK(bad == 0 && torn == 0 && reads > 0);

    // A write that cannot finish leaves the old file alone.
    const std::string before = slurp(path);
    CHECK(::mkdir((path + ".new").c_str(), 0700) == 0);
    CHECK(!saveSettings(path, {{"label", "z"}}, e) && !e.empty());
    CHECK_EQ(slurp(path), before);
}

static void test_a_failed_save_is_said()
{
    TempDir t;
    { std::ofstream f(t.path + "/file"); }
    Rig r;
    std::string e;
    CHECK(r.svc.settingsFile(t.path + "/file/rig.conf", e));
    CHECK(r.svc.run("set gain=1").ok);
    r.svc.finish();
    CHECK(r.saw("error message=\"the settings are not saved: cannot make the directory"));
}

int main()
{
    test_kept_between_runs();
    test_a_bad_line_is_reported_and_ignored();
    test_never_half_written();
    test_a_failed_save_is_said();
    return finish();
}
