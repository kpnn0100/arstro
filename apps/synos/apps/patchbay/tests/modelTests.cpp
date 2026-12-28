/*
 *  synos.patchbay — the model against lines the real services wrote (tests/dumps, made by the real programs on
 *  their fake back ends), with no window and no socket: the test is the service.
 *
 *    synos_patchbay_model_tests <dumps dir>
 */
#include "PatchModel.h"
#include <cstdio>
#include <fstream>

using namespace arstro;
using namespace arstro::patchbay;

static int gFailed = 0, gChecks = 0;
#define CHECK(c) do { ++gChecks; if (!(c)) { ++gFailed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_EQ(a, b) do { ++gChecks; const std::string x_ = (a), y_ = (b); if (x_ != y_) { ++gFailed; \
    std::printf("FAIL %s:%d  %s\n  got  '%s'\n  want '%s'\n", __FILE__, __LINE__, #a, x_.c_str(), y_.c_str()); } } while (0)

static std::string gDumps;
using Mark = Cell::Mark;

static std::vector<std::string> dump(const std::string &name)
{
    std::ifstream in(gDumps + "/" + name);
    std::vector<std::string> out;
    for (std::string l; std::getline(in, l);) out.push_back(l);
    if (out.empty()) { std::printf("no dump %s\n", name.c_str()); std::exit(2); }
    return out;
}
static svc::Result ok(std::vector<std::string> lines = {}) { svc::Result r; r.ok = true; r.lines = std::move(lines); return r; }
static svc::Result no(const std::string &why) { svc::Result r; r.error = why; return r; }

struct Bench
{
    PatchModel m;
    std::string asked()
    {
        std::string s;
        for (const feed::Ask &a : m.take()) s += (s.empty() ? "" : " | ") + a.service + ": " + a.line;
        return s;
    }
    void event(const std::string &service, const std::string &line)
    {
        svc::Event e;
        CHECK(svc::parseRecord(line, e));
        m.event(service, e);
    }
    void serve(const std::string &service, std::vector<std::string> lines)
    {
        m.opened(service);
        CHECK_EQ(asked(), service + ": state");
        m.reply(service, "state", ok(std::move(lines)));
    }
    Cell cell(Tab t, const std::string &row, const std::string &col)
    {
        const Page p = m.page(t);
        for (size_t r = 0; r < p.rows.size(); ++r)
            for (size_t c = 0; c < p.cols.size(); ++c)
                if (p.rows[r].key == row && p.cols[c].key == col) return p.at(r, c);
        std::printf("no square %s x %s\n", row.c_str(), col.c_str());
        ++gFailed;
        return {};
    }
    std::string names(Tab t, bool rows)
    {
        const Page p = m.page(t);
        std::string s;
        for (const Line &l : rows ? p.rows : p.cols) s += (s.empty() ? "" : ", ") + std::string(l.channel ? "  " : "") + l.name + (l.away ? "?" : "");
        return s;
    }
};

static void lifeOfAPage()
{
    Bench b;
    CHECK(b.m.page(Tab::Audio).body == Page::Body::Waiting);      // nothing is claimed before anybody looked
    b.m.missing("audio");
    CHECK(b.m.page(Tab::Audio).body == Page::Body::Message);
    CHECK_EQ(b.m.page(Tab::Audio).title, "synos-audio is not running");
    CHECK(b.m.page(Tab::Midi).body == Page::Body::Waiting);       // the other tabs are not touched
    b.serve("audio", dump("audio-empty.txt"));
    CHECK(b.m.page(Tab::Audio).body == Page::Body::Matrix);       // it filled by itself
    const unsigned before = b.m.revision();
    b.m.missing("audio");
    CHECK(b.m.revision() != before);
    CHECK(b.m.page(Tab::Audio).body == Page::Body::Message);
    b.serve("audio", {"available=false", "reason=\"the PipeWire daemon is not running\""});
    CHECK_EQ(b.m.page(Tab::Audio).text, "the PipeWire daemon is not running");
}

static void audioRead()
{
    Bench b;
    b.serve("audio", dump("audio-links.txt"));
    CHECK_EQ(b.names(Tab::Audio, true), "Scarlett 2i2 input, Built-in codec input, synth, fx, verb, Scarlett 2i2 output, Built-in codec output");
    CHECK_EQ(b.names(Tab::Audio, false), "Scarlett 2i2 output, Built-in codec output, fx, verb, recorder");
    CHECK(b.cell(Tab::Audio, "synth", "fx").mark == Mark::On);
    CHECK(b.cell(Tab::Audio, "alsa_input.codec", "recorder").mark == Mark::On);        // one channel to both
    CHECK(b.cell(Tab::Audio, "alsa_input.scarlett", "recorder").mark == Mark::Part);   // left only
    CHECK(b.cell(Tab::Audio, "fx", "alsa_output.scarlett").mark == Mark::Kept);        // remembered, not connected
    CHECK(b.cell(Tab::Audio, "fx", "fx").mark == Mark::Off);                           // not crossed out by guesswork
    CHECK(!b.cell(Tab::Audio, "fx", "fx").refused);
    CHECK(b.m.page(Tab::Audio).saves);
}

static void channels()
{
    Bench b;
    b.serve("audio", dump("audio-links.txt"));
    b.m.toggle(Tab::Audio, true, "alsa_input.scarlett");
    b.m.toggle(Tab::Audio, false, "recorder");
    CHECK_EQ(b.names(Tab::Audio, true).substr(0, 41), "Scarlett 2i2 input,   Left,   Right, Buil");
    const std::string l = "alsa_input.scarlett:capture_FL", r = "alsa_input.scarlett:capture_FR";
    CHECK(b.cell(Tab::Audio, l, "recorder:input_FL").mark == Mark::On);
    CHECK(b.cell(Tab::Audio, r, "recorder:input_FR").mark == Mark::Off);
    CHECK(b.cell(Tab::Audio, l, "recorder").mark == Mark::Part);   // to one of its two channels
    b.m.tap(Tab::Audio, r, "recorder:input_FR");
    CHECK_EQ(b.asked(), "audio: link alsa_input.scarlett:capture_FR recorder:input_FR");
    b.m.tap(Tab::Audio, "synth", "recorder:input_FL");
    CHECK_EQ(b.asked(), "audio: link synth recorder:input_FL");
    b.m.toggle(Tab::Audio, true, "alsa_input.scarlett");
    CHECK(b.names(Tab::Audio, true).find("Left") == std::string::npos);
}

static void linkIsPendingUntilTheServiceSaysSo()
{
    Bench b;
    std::vector<std::string> s = dump("audio-links.txt");
    b.serve("audio", s);
    b.m.tap(Tab::Audio, "synth", "verb");
    CHECK_EQ(b.asked(), "audio: link synth verb");
    Cell c = b.cell(Tab::Audio, "synth", "verb");
    CHECK(c.pending && c.mark == Mark::Off);
    b.m.tap(Tab::Audio, "synth", "verb");          // a second tap while it waits asks nothing
    CHECK_EQ(b.asked(), "");
    b.m.reply("audio", "link synth verb", ok());   // ok means asked, not done
    c = b.cell(Tab::Audio, "synth", "verb");
    CHECK(c.pending && c.mark == Mark::Off);
    CHECK_EQ(b.asked(), "audio: state");
    b.m.reply("audio", "state", ok(s));            // still not
    CHECK(b.cell(Tab::Audio, "synth", "verb").pending);
    b.event("audio", "link.added id=80 from=synth:output_FL to=verb:input_FL");
    b.event("audio", "link.added id=81 from=synth:output_FR to=verb:input_FR");
    CHECK_EQ(b.asked(), "audio: state");           // two events, one reading
    s.push_back("links id=80 from=synth:output_FL to=verb:input_FL");
    b.m.reply("audio", "state", ok(s));
    c = b.cell(Tab::Audio, "synth", "verb");
    CHECK(!c.pending && c.mark == Mark::Part);
    CHECK_EQ(b.asked(), "audio: state");           // the second event came while that one was on its way
    s.push_back("links id=81 from=synth:output_FR to=verb:input_FR");
    b.m.reply("audio", "state", ok(s));
    CHECK(b.cell(Tab::Audio, "synth", "verb").mark == Mark::On);
    CHECK_EQ(b.asked(), "");

    b.m.tap(Tab::Audio, "synth", "verb");
    CHECK_EQ(b.asked(), "audio: unlink synth verb");
    c = b.cell(Tab::Audio, "synth", "verb");
    CHECK(c.pending && c.mark == Mark::On);
    s.resize(s.size() - 2);
    b.event("audio", "link.removed id=80 from=synth:output_FL to=verb:input_FL");
    b.asked();
    b.m.reply("audio", "state", ok(s));
    c = b.cell(Tab::Audio, "synth", "verb");
    CHECK(!c.pending && c.mark == Mark::Off);
}

static void aLoopIsRefusedInTheServicesWords()
{
    Bench b;
    b.serve("audio", dump("audio-links.txt"));
    b.m.notices();
    b.m.tap(Tab::Audio, "fx", "fx");
    CHECK_EQ(b.asked(), "audio: link fx fx");
    CHECK(!b.cell(Tab::Audio, "fx", "fx").refused);
    b.m.reply("audio", "link fx fx", no("that would make a loop: fx -> fx"));
    const Cell c = b.cell(Tab::Audio, "fx", "fx");
    CHECK(c.refused && !c.pending && c.mark == Mark::Off);
    CHECK_EQ(b.m.page(Tab::Audio).note, "that would make a loop: fx -> fx");
    CHECK(b.m.page(Tab::Audio).warning);
    const auto n = b.m.notices();
    CHECK(n.size() == 1 && n[0].warning && n[0].text == "that would make a loop: fx -> fx");
    CHECK(b.m.notices().empty());                                   // said once
    b.event("audio", "link.added id=1 from=a:b to=c:d");
    CHECK(b.cell(Tab::Audio, "fx", "fx").refused);                  // one more connection opens no loop
    b.event("audio", "link.removed id=1 from=a:b to=c:d");
    CHECK(!b.cell(Tab::Audio, "fx", "fx").refused);
    b.m.tap(Tab::Audio, "fx", "fx");                                // and it may be asked again
    b.m.reply("audio", "state", ok(dump("audio-links.txt")));
    CHECK(b.asked().find("audio: link fx fx") != std::string::npos);
}

static void failures()
{
    Bench b;
    b.serve("audio", dump("audio-links.txt"));
    // PipeWire said no, after the service had said yes.
    b.m.tap(Tab::Audio, "synth", "verb");
    b.m.reply("audio", "link synth verb", ok());
    b.event("audio", "request.failed what=\"link other:x verb:input_FL\" reason=nothing");
    CHECK(b.cell(Tab::Audio, "synth", "verb").pending);             // that was somebody else's
    b.event("audio", "request.failed what=\"link synth:output_FR verb:input_FR\" reason=\"not confirmed in 2000 ms\"");
    CHECK(!b.cell(Tab::Audio, "synth", "verb").pending);
    CHECK(!b.cell(Tab::Audio, "synth", "verb").refused);            // it failed; it was not refused
    CHECK_EQ(b.m.page(Tab::Audio).note, "That did not happen: not confirmed in 2000 ms");
    // The connection broke: not a refusal either.
    b.m.tap(Tab::Audio, "synth", "verb");
    b.m.reply("audio", "link synth verb", no("audio: the connection was lost"));
    CHECK(!b.cell(Tab::Audio, "synth", "verb").refused && !b.cell(Tab::Audio, "synth", "verb").pending);
    // Nobody says anything.
    b.m.tap(Tab::Audio, "synth", "verb");
    b.m.tick(1000);
    b.m.tick(4900);
    CHECK(b.cell(Tab::Audio, "synth", "verb").pending);
    b.m.tick(5100);
    CHECK(!b.cell(Tab::Audio, "synth", "verb").pending);
    CHECK_EQ(b.m.page(Tab::Audio).note, "synos-audio did not confirm it.");
    // The service went while it was asked.
    b.m.tap(Tab::Audio, "synth", "verb");
    b.m.missing("audio");
    b.asked();
    b.serve("audio", dump("audio-links.txt"));
    CHECK(!b.cell(Tab::Audio, "synth", "verb").pending);
}

static void awayAndTwins()
{
    Bench b;
    std::vector<std::string> s = dump("audio-links.txt");
    s.push_back("routes from=drums:out_1 to=fx:input_FL status=absent");
    s.push_back("nodes id=90 name=synth description=\"Second synth\" kind=filter inputs=0 outputs=2");
    b.serve("audio", s);
    CHECK(b.names(Tab::Audio, true).find("drums?") != std::string::npos);
    CHECK(b.cell(Tab::Audio, "drums", "fx").mark == Mark::Kept);
    b.m.tap(Tab::Audio, "drums", "fx");
    CHECK_EQ(b.asked(), "");                                        // nothing to ask of what is not here
    CHECK_EQ(b.m.page(Tab::Audio).note, "drums is away. This connection comes back with it.");
    b.m.tap(Tab::Audio, "90", "verb");                              // two nodes named synth: by number
    CHECK_EQ(b.asked(), "audio: link 90 verb");
    b.m.tap(Tab::Audio, "fx", "alsa_output.scarlett");              // a remembered one whose ends are here
    CHECK_EQ(b.asked(), "audio: link fx alsa_output.scarlett");
}

static void saveAndRestore()
{
    Bench b;
    b.serve("audio", dump("audio-links.txt"));
    b.m.save();
    CHECK_EQ(b.asked(), "audio: routes save");
    b.m.reply("audio", "routes save", ok({"saved=7 kept_absent=1"}));
    CHECK_EQ(b.m.page(Tab::Audio).note, "7 connections are remembered. Also kept: 1 whose device or program is away.");
    b.asked();
    b.m.restore();
    CHECK_EQ(b.asked(), "audio: routes restore");
    b.m.reply("audio", "routes restore", ok({"asked a:1 -> b:1", "skipped fx:o -> fx:i: that would make a loop: fx -> fx"}));
    CHECK_EQ(b.m.page(Tab::Audio).note, "Not restored: fx:o -> fx:i: that would make a loop: fx -> fx");
    b.serve("control", dump("control.txt"));
    CHECK(!b.m.page(Tab::Midi).saves);                              // synos-control keeps its routes by itself
}

static void midi()
{
    Bench b;
    b.serve("control", dump("control.txt"));
    CHECK_EQ(b.names(Tab::Midi, true), "Launchkey, Blofeld, desk, Drum?, synos clock");
    CHECK_EQ(b.names(Tab::Midi, false), "Blofeld, desk, Drum?, synos clock");
    CHECK(b.cell(Tab::Midi, "Launchkey", "Blofeld, desk").mark == Mark::On);
    CHECK(b.cell(Tab::Midi, "Drum", "Blofeld, desk").mark == Mark::Kept);
    CHECK(b.cell(Tab::Midi, kClockKey, "Blofeld, desk").mark == Mark::On);     // a name with a comma in it
    CHECK(b.cell(Tab::Midi, kClockKey, "Drum").mark == Mark::Kept);
    CHECK(b.cell(Tab::Midi, "Launchkey", kClockKey).mark == Mark::On);
    CHECK(b.cell(Tab::Midi, kClockKey, kClockKey).mark == Mark::None);
    b.m.tap(Tab::Midi, "Launchkey", "Blofeld, desk");
    CHECK_EQ(b.asked(), "control: route remove Launchkey \"Blofeld, desk\"");
    b.m.tap(Tab::Midi, "Drum", "Blofeld, desk");
    CHECK_EQ(b.asked(), "control: route remove Drum \"Blofeld, desk\"");
    b.event("control", "routes.changed");
    b.asked();
    b.m.reply("control", "state", ok(dump("control.txt")));
    CHECK(b.cell(Tab::Midi, "Drum", "Blofeld, desk").pending);                  // it rests, it is not forgotten
    b.m.tap(Tab::Midi, "Launchkey", kClockKey);
    CHECK_EQ(b.asked(), "control: clock in clear");
    b.m.tap(Tab::Midi, "Blofeld, desk", kClockKey);
    CHECK_EQ(b.asked(), "control: clock in set \"Blofeld, desk\"");
    b.m.tap(Tab::Midi, kClockKey, "Blofeld, desk");
    CHECK_EQ(b.asked(), "control: clock out remove \"Blofeld, desk\"");
    b.m.tap(Tab::Midi, "Blofeld, desk", "Blofeld, desk");
    CHECK_EQ(b.asked(), "control: route add \"Blofeld, desk\" \"Blofeld, desk\"");
    b.m.reply("control", "route add \"Blofeld, desk\" \"Blofeld, desk\"", no("that would make a loop: Blofeld, desk -> Blofeld, desk"));
    CHECK(b.cell(Tab::Midi, "Blofeld, desk", "Blofeld, desk").refused);
    // One that another program made cannot be taken away here; the service says so and it stays.
    b.serve("control", {"available=true", "clock_out=\"\"", "clock_in=\"\"", "ports id=1:0 name=A direction=in", "ports id=2:0 name=B direction=out",
                        "routes from=A to=B active=true mine=false"});
    CHECK(b.cell(Tab::Midi, "A", "B").foreign);
    b.m.tap(Tab::Midi, "A", "B");
    b.m.reply("control", "route remove A B", no("another program made this connection"));
    CHECK(b.cell(Tab::Midi, "A", "B").mark == Mark::On && !b.cell(Tab::Midi, "A", "B").refused);
    b.asked();
    b.serve("control", {"available=true", "clock_out=\"\"", "clock_in=\"\""});
    CHECK_EQ(b.m.page(Tab::Midi).title, "Nothing to connect");
}

static void video()
{
    Bench b;
    b.serve("video", dump("video.txt"));
    CHECK_EQ(b.names(Tab::Video, true), "USB camera, Test pattern");
    CHECK(b.cell(Tab::Video, "test", "capture").mark == Mark::On);
    b.m.tap(Tab::Video, "test", "capture");
    CHECK_EQ(b.asked(), "");                                        // there is always one source
    CHECK(b.m.page(Tab::Video).note.find("always has one source") != std::string::npos);
    b.m.tap(Tab::Video, "video0", "capture");
    CHECK_EQ(b.asked(), "video: set source=video0");
    CHECK(b.cell(Tab::Video, "video0", "capture").pending);
    b.event("video", "setting.changed key=source value=video0");
    std::vector<std::string> s = dump("video.txt");
    for (std::string &l : s)
        if (l == "setting source=test") l = "setting source=video0";
    b.asked();
    b.m.reply("video", "state", ok(s));
    CHECK(b.cell(Tab::Video, "video0", "capture").mark == Mark::On && !b.cell(Tab::Video, "video0", "capture").pending);
    CHECK(b.cell(Tab::Video, "test", "capture").mark == Mark::Off);
    b.event("video", "job.progress job=1 take=a phase=copy progress=0.5 fps=60");
    CHECK_EQ(b.asked(), "");                                        // not about sources: not read again
}

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    gDumps = argv[1];
    lifeOfAPage();
    audioRead();
    channels();
    linkIsPendingUntilTheServiceSaysSo();
    aLoopIsRefusedInTheServicesWords();
    failures();
    awayAndTwins();
    saveAndRestore();
    midi();
    video();
    std::printf("%d checks, %d failed\n", gChecks, gFailed);
    return gFailed ? 1 : 0;
}
