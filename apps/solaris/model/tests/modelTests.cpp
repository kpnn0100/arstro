// solaris_model tests — the .slp document (R-FMT-1…4, R-MIX-3/4, R-CLIP-2).
//
// The cheapest test in the project and the one that catches most format regressions: canonical
// text parses and serializes back to the same bytes. Then what is refused (structure) and what
// is repaired (numbers), each named the way a user will read it.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../Format.h"
#include "../Project.h"
#include "../Versions.h"
#include "../Merge.h"
#include <algorithm>
#include <cassert>
#include <functional>
#include <cstdio>
#include <string>
#include <vector>

using namespace arstro::solaris;

namespace
{
    int passed = 0;
    void pass(const char *name)
    {
        std::printf("[PASS] %s\n", name);
        ++passed;
    }
    bool contains(const std::string &s, const std::string &part) { return s.find(part) != std::string::npos; }

    // A canonical document using every node type, unknown keys, an unknown node and comments.
    const char *kCanonical =
        "arstro-project = 1\n"
        "app        = solaris\n"
        "id         = prj_1\n"
        "name       = \"Night Drive\"\n"
        "timebase   = beats\n"
        "bpm        = 128.0\n"
        "sig        = 4/4\n"
        "ppq        = 960\n"
        "sampleRate = 48000\n"
        "masterGain = -1.5\n"
        "masterOut  = prt_1,prt_2\n"
        "tracks     = on\n"
        "autoclips  = on\n"
        "futureKey  = kept\n"
        "; a note to myself\n"
        "\n"
        "#aport id=prt_1 name=Main dir=out channels=2 order=0\n"
        "#aport id=prt_2 name=Phones dir=out channels=2 order=1\n"
        "\n"
        "#amixer id=mx_1 name=Sources order=0\n"
        "#amixer id=mx_2 name=Buses order=1\n"
        "\n"
        "#atrack id=ch_1 name=Main kind=bus mixer=mx_2 order=0 gain=0.0 pan=0.0\n"
        "#atrack id=ch_2 name=kick kind=audio mixer=mx_1 order=0 gain=-3.0 pan=0.0 out=ch_1 colour=2\n"
        "#atrack id=ch_3 name=Lead kind=instrument mixer=mx_1 order=1 gain=0.0 pan=-0.25 mute=true out=ch_1  ; the hook\n"
        "; lead is muted while I mix the drums\n"
        "#atrack id=ch_4 name=Verb kind=bus mixer=mx_2 order=1 gain=0.0 pan=0.0 out=prt_1 shiny=yes\n"
        "\n"
        "#asend id=sd_1 from=ch_3 to=ch_4 gain=-12.0 pre=false\n"
        "#asend id=sd_2 from=ch_2 to=prt_2 gain=0.0 pre=true\n"
        "\n"
        "#arack track=ch_3\n"
        "  #aeffect id=dv_1 type=synth osc1.wave=saw filter.cutoff=1200.0\n"
        "  #aeffect id=dv_2 type=reverb bypass=true mix=0.2\n"
        "#arack track=master\n"
        "  #aeffect id=dv_3 type=compressor threshold=-12.0\n"
        "\n"
        "#alane id=ln_1 name=Drums order=0 colour=3\n"
        "#alane id=ln_2 name=\"Lead line\" track=ch_3 order=1\n"

        "\n"
        "#apattern id=pt_1 name=hook length=4.0\n"
        "  #note pitch=60 at=0.0 length=0.5 vel=100\n"
        "  #note pitch=64 at=0.0 length=0.5 vel=90\n"
        "  #note pitch=67 at=1.5 length=0.25 vel=127\n"
        "\n"
        "#aclip id=ac_1 name=kick track=ch_2 lane=ln_1 src=\"samples/kick 01.wav\" at=0.0 in=0.0 out=0.512 gain=-2.0 fadeOut=0.125\n"
        "#aclip id=ac_2 name=hook track=ch_3 lane=ln_2 pattern=pt_1 at=4.0 length=16.0\n"
        "#aclip id=ac_3 track=ch_3 pattern=pt_1 at=20.0\n"

        "\n"
        "#aauto id=au_1 name=\"Lead · Cutoff\" unit=Hz min=20.0 max=20000.0 from=dv_1.filter.cutoff length=4.0 rest=400.0\n"
        "  #point at=0.0 value=400.0\n"
        "  #point at=4.0 value=1600.0 shape=smooth\n"
        "\n"
        "#abind address=dv_1.filter.cutoff formula=\"=au_1 * 2\"\n"
        "\n"
        "#xfuture id=xf_1 colour=7\n"
        "  detail=\"kept as written\"\n";
}

static void test_canonical_numbers_times_and_strings()
{
    assert(canonicalNumber(0.0) == "0.0");
    assert(canonicalNumber(-0.0) == "0.0");
    assert(canonicalNumber(1.0) == "1.0");
    assert(canonicalNumber(-3.5) == "-3.5");
    assert(canonicalNumber(0.1) == "0.1");
    assert(canonicalNumber(1.0 / 3.0) == "0.3333333333333333");
    assert(canonicalNumber(1e-9) == "1e-09");
    assert(canonicalBeats(0.5) == "0.5");
    assert(canonicalBeats(1.0 / 960.0) == "0.001");          // one tick: 0.001·960 = 0.96 → rounds back to 1
    assert(canonicalBeats(1.00001) == "1.0");                // rounded to the tick
    assert(canonicalBeats(2.0 / 3.0) == "0.667");            // 640 ticks
    assert(canonicalSeconds(0.5123456789) == "0.512346");
    assert(toTick(0.0010001) == 1.0 / 960.0);
    assert(quoteIfNeeded("kick") == "kick");
    assert(quoteIfNeeded("kick 01") == "\"kick 01\"");
    assert(quoteIfNeeded("") == "\"\"");
    assert(quoteIfNeeded("a\"b") == "\"a'b\"");              // no escapes in the format: a quote becomes '
    double d = 0;
    assert(parseNumber("1.5", d) && d == 1.5);
    assert(!parseNumber("1.5x", d) && !parseNumber("", d));
    bool b = false;
    assert(parseBool("1", b) && b && parseBool("false", b) && !b && !parseBool("yes", b));
    const LineTokens t = tokenizeLine("#aclip id=ac_1 name=\"a b; c\" lone ; trailing note");
    assert(t.type == "aclip" && t.fields.size() == 2 && t.fields[1].second == "a b; c");
    assert(t.bare.size() == 1 && t.comment == "trailing note");
    pass("canonical numbers, ticks, seconds and quoting");
}

static void test_canonical_text_is_a_fixed_point()
{
    Project p;
    std::string err;
    ParseReport rep;
    assert(parseProject(kCanonical, p, err, &rep));
    assert(err.empty() && rep.repaired == 0);
    const std::string out = serializeProject(p);
    if (out != kCanonical) std::printf("--- got:\n%s\n--- want:\n%s\n", out.c_str(), kCanonical);
    assert(out == kCanonical);
    // what was read
    assert(p.header.name == "Night Drive" && p.header.bpm == 128.0 && p.header.masterGain == -1.5);
    assert(p.header.masterOut.size() == 2 && p.header.unknown.size() == 1);
    assert(p.strips.size() == 4 && p.strip("ch_3")->mute && p.strip("ch_3")->pan == -0.25);
    assert(p.strip("ch_3")->remarks.inlineComment == "the hook" && p.strip("ch_3")->remarks.after.size() == 1);
    assert(p.strip("ch_4")->unknown.size() == 1 && p.strip("ch_4")->unknown[0].first == "shiny");
    assert(p.rack("ch_3")->devices.size() == 2 && p.rack("ch_3")->devices[1].bypass);
    assert(p.rack("ch_3")->devices[0].params.size() == 2 && p.rack("ch_3")->devices[0].params[1].second == "1200.0");
    assert(p.rack("master") && p.device("dv_3"));
    assert(p.pattern("pt_1")->notes.size() == 3);
    assert(p.clip("ac_1")->src == "samples/kick 01.wav" && p.clip("ac_1")->out == 0.512);
    assert(p.clip("ac_1")->fadeOut == 0.125 && p.clip("ac_1")->isAudio() && !p.clip("ac_2")->isAudio());
    assert(p.raw.size() == 1 && p.raw[0].lines.size() == 2); // an unknown node, kept verbatim
    assert(p.automations.size() == 1 && p.automation("au_1")->points.size() == 2 && p.automation("au_1")->points[1].shape == "smooth");
    assert(p.automation("au_1")->max == 20000.0 && p.binding("dv_1.filter.cutoff")->formula == "=au_1 * 2");
    pass("canonical text: parse -> serialize is a byte-exact fixed point (every node, unknowns, comments)");
}

static void test_automation_sketch_and_binding_refusals()
{
    // the suite schema's sketch — indented `<beats> = <value>` lines — reads as points, once
    const char *sketch =
        "arstro-project = 1\napp = solaris\nid = prj_3\n"
        "#amixer id=mx_1 name=Sources order=0\n"
        "#atrack id=ch_1 name=Lead kind=instrument mixer=mx_1\n"
        "#arack track=ch_1\n"
        "  #aeffect id=dv_1 type=synth\n"
        "#aauto id=au_1 node=dv_1 param=filter.cutoff interp=hold\n"
        "  0.000 = 400\n"
        "  4.000 = 1600\n";
    Project p;
    std::string err;
    ParseReport rep;
    assert(parseProject(sketch, p, err, &rep));
    const Automation *a = p.automation("au_1");
    assert(a && a->from == "dv_1.filter.cutoff" && a->points.size() == 2 && a->points[1].value == 1600.0 && a->points[0].shape == "hold");
    assert(a->unknown.empty() && rep.notes.size() == 2); // the sketch normalised, and (R-AUTO-14) adopted as a clip
    Project q;
    assert(parseProject(serializeProject(p), q, err) && serializeProject(q) == serializeProject(p)); // normalised once
    // one binding per address, a formula starts with `=`, and it drives something that exists
    p.bindings.push_back(Binding{"dv_1.filter.cutoff", "=au_1", {}, {}});
    assert(validateProject(p).empty());
    p.bindings.push_back(Binding{"dv_1.filter.cutoff", "=500", {}, {}});
    p.bindings.push_back(Binding{"ch_9.gain", "=0", {}, {}});
    p.bindings.push_back(Binding{"ch_1.pan", "0.5", {}, {}});
    const auto e = validateProject(p);
    bool two = false, nowhere = false, notFormula = false;
    for (const auto &x : e)
    {
        two |= contains(x, "two bindings drive dv_1.filter.cutoff");
        nowhere |= contains(x, "`ch_9.gain`, which is no strip");
        notFormula |= contains(x, "ch_1.pan's binding `0.5` is not a formula");
    }
    assert(two && nowhere && notFormula);
    pass("#aauto + #point and #abind: the schema sketch normalises once; one binding per address, on something real (R-AUTO-1/4)");
}

static void test_automation_clips_in_the_slp()
{
    // R-AUTO-14: `#aclip auto=` places an automation, `#alane auto=` is its track, `#aauto of=` a clip's own curve — a
    // fixed point; refused: a clip on an instrument's track or another automation's, audio on an automation's track, a
    // copy of a copy, a track that is a copy's, a length of nothing, a rest outside the range; a song from before is
    // adopted: each automation a track and a clip at 0 (as long as its points reach, whole bars), a loop a clip over its span
    const std::string head =
        "arstro-project = 1\napp        = solaris\nid         = prj_8\ntimebase   = beats\nbpm        = 120.0\nsig        = 4/4\n"
        "ppq        = 960\nsampleRate = 48000\nmasterGain = 0.0\ntracks     = on\nautoclips  = on\n\n"
        "#amixer id=mx_1 name=Sources order=0\n\n"
        "#atrack id=ch_1 name=Main kind=bus mixer=mx_1 order=0 gain=0.0 pan=0.0\n"
        "#atrack id=ch_2 name=Lead kind=instrument mixer=mx_1 order=1 gain=0.0 pan=0.0\n\n";
    const std::string text = head +
        "#alane id=ln_1 name=\"\" track=ch_2 order=0\n"
        "#alane id=ln_2 name=\"\" auto=au_1 order=1\n"
        "#alane id=ln_3 name=Plain order=2\n\n"
        "#aclip id=ac_1 auto=au_1 lane=ln_2 at=0.0\n"
        "#aclip id=ac_2 auto=au_2 lane=ln_2 at=8.0 length=2.0\n"
        "#aclip id=ac_3 auto=au_1 lane=ln_3 at=12.0 length=4.0\n\n"
        "#aauto id=au_1 name=Pump unit=dB min=-60.0 max=6.0 from=ch_1.gain length=1.0 rest=0.0\n"
        "  #point at=0.0 value=-18.0 shape=smooth\n"
        "  #point at=0.5 value=0.0\n"
        "#aauto id=au_2 name=\"Pump 2\" unit=dB min=-60.0 max=6.0 from=ch_1.gain of=au_1 length=1.0 rest=0.0\n"
        "  #point at=0.0 value=-30.0\n";
    Project p;
    std::string err;
    ParseReport rep;
    if (!parseProject(text, p, err, &rep)) std::printf("    %s\n", err.c_str());
    assert(parseProject(text, p, err, &rep) && rep.repaired == 0 && rep.notes.empty());
    if (serializeProject(p) != text) std::printf("--- got:\n%s\n--- want:\n%s\n", serializeProject(p).c_str(), text.c_str());
    assert(serializeProject(p) == text);
    assert(p.clip("ac_2")->isAuto() && !p.clip("ac_2")->isNotes() && p.lane("ln_2")->automation == "au_1" && automationRoot(p, "au_2") == "au_1");
    assert(laneTitle(p, *p.lane("ln_2")) == "Pump");
    auto refused = [&](std::function<void(Project &)> edit, const std::string &why) {
        Project q = p;
        edit(q);
        bool found = false;
        for (const auto &x : validateProject(q)) found |= contains(x, why);
        if (!found) for (const auto &x : validateProject(q)) std::printf("    %s\n", x.c_str());
        assert(found);
    };
    refused([](Project &q) { q.clip("ac_3")->lane = "ln_1"; }, "an instrument's track holds notes");
    refused([](Project &q) { q.lanes.push_back(Lane{"ln_4", "", "", "au_2", "", 3, -1, {}, {}}); }, "a copy — a track is the first's (au_1)");
    refused([](Project &q) { Automation c = *q.automation("au_2"); c.id = "au_3"; c.of = "au_2"; q.automations.push_back(c); }, "itself a copy");
    refused([](Project &q) { q.automation("au_1")->length = 0.0; }, "length is beats > 0");
    refused([](Project &q) { q.automation("au_1")->rest = 99.0; }, "outside its range");
    refused([](Project &q) { q.clip("ac_1")->track = "ch_2"; }, "plays through no strip");
    refused([](Project &q) { q.lane("ln_1")->automation = "au_1"; }, "one or the other");
    {
        Project q = p;
        Clip c;
        c.id = "ac_9";
        c.track = "ch_2";
        c.pattern = "pt_9";
        c.lane = "ln_2";
        q.clips.push_back(c);
        bool found = false;
        for (const auto &x : validateProject(q)) found |= contains(x, "an automation's track holds its clips");
        assert(found);
    }
    // a song from before automation clips: adopted when read
    const std::string old =
        "arstro-project = 1\napp = solaris\nid = prj_7\nsig = 4/4\ntracks = on\n"
        "#amixer id=mx_1 name=Sources order=0\n#atrack id=ch_1 name=Main kind=bus mixer=mx_1 order=0\n"
        "#alane id=ln_1 name=A order=0\n"
        "#aauto id=au_1 name=Sweep unit=dB min=-60.0 max=6.0 from=ch_1.gain\n  #point at=0.0 value=-60.0\n  #point at=9.0 value=0.0\n"
        "#aauto id=au_2 name=Pump unit=dB min=-60.0 max=6.0 from=ch_1.gain loop=1.0 at=4.0 length=8.0\n  #point at=0.0 value=-18.0\n  #point at=0.5 value=0.0\n";
    Project o;
    ParseReport orep;
    assert(parseProject(old, o, err, &orep) && orep.notes.size() == 2);
    const Automation *sweep = o.automation("au_1"), *pump = o.automation("au_2");
    assert(sweep->length == 12.0 && sweep->rest == -60.0 && pump->length == 1.0 && pump->rest == 0.0 && pump->loop == 0.0 && pump->at == 0.0);
    int adopted = 0;
    for (const auto &c : o.clips)
    {
        if (c.automation == "au_1") { assert(c.at == 0.0 && c.length == 0.0 && o.lane(c.lane)->automation == "au_1"); ++adopted; }
        if (c.automation == "au_2") { assert(c.at == 4.0 && c.length == 8.0 && o.lane(c.lane)->automation == "au_2"); ++adopted; }
    }
    assert(adopted == 2 && contains(serializeProject(o), "autoclips"));
    Project oo;
    assert(parseProject(serializeProject(o), oo, err) && serializeProject(oo) == serializeProject(o)); // adopted once
    pass("automation clips in the .slp (R-AUTO-14): #aclip auto=, #alane auto=, #aauto of= length= rest= a fixed point; misplaced clips, a copy's track, a copy of a copy, no length, a rest out of range, a track of both kinds refused; an older song adopted once — a curve a clip at 0 in whole bars, a loop a clip over its span");
}

static void test_bezier_points_round_trip_and_old_shapes_stay_byte_identical()
{
    // R-AUTO-10: a bezier point carries Interstellar's handles (speed per beat, influence %), written
    // only for a bezier point — so a file of linear / hold / smooth points reads and writes exactly
    // as it did before bezier existed.
    const std::string head =
        "arstro-project = 1\napp        = solaris\nid         = prj_9\ntimebase   = beats\nbpm        = 120.0\nsig        = 4/4\n"
        "ppq        = 960\nsampleRate = 48000\nmasterGain = 0.0\ntracks     = on\nautoclips  = on\n\n"
        "#amixer id=mx_1 name=Sources order=0\n\n"
        "#atrack id=ch_1 name=Main kind=bus mixer=mx_1 order=0 gain=0.0 pan=0.0\n\n";
    const std::string old = head +
        "#aauto id=au_1 name=Sweep unit=dB min=-60.0 max=6.0 from=ch_1.gain length=8.0 rest=-60.0\n"
        "  #point at=0.0 value=-60.0\n"
        "  #point at=2.0 value=-12.0 shape=hold\n"
        "  #point at=4.0 value=0.0 shape=smooth\n"
        "  #point at=8.0 value=-6.0\n";
    Project p;
    std::string err;
    ParseReport rep;
    assert(parseProject(old, p, err, &rep) && rep.repaired == 0);
    if (serializeProject(p) != old) std::printf("--- got:\n%s\n--- want:\n%s\n", serializeProject(p).c_str(), old.c_str());
    assert(serializeProject(p) == old);                                    // the old shapes: byte for byte
    const std::string bez = head +
        "#aauto id=au_1 name=Sweep unit=dB min=-60.0 max=6.0 from=ch_1.gain length=8.0 rest=-60.0\n"
        "  #point at=0.0 value=-60.0\n"
        "  #point at=2.0 value=-12.0 shape=bezier speedIn=-4.5 inflIn=62.5 speedOut=12.0 inflOut=20.0\n"
        "  #point at=4.0 value=0.0 shape=bezier speedIn=0.0 inflIn=33.333 speedOut=0.0 inflOut=33.333 future=kept\n"
        "  #point at=8.0 value=-6.0 shape=smooth\n";
    Project q;
    assert(parseProject(bez, q, err, &rep) && rep.repaired == 0 && validateProject(q).empty());
    if (serializeProject(q) != bez) std::printf("--- got:\n%s\n--- want:\n%s\n", serializeProject(q).c_str(), bez.c_str());
    assert(serializeProject(q) == bez);                                    // a fixed point, unknown keys kept
    const AutoPoint &b = q.automation("au_1")->points[1];
    assert(b.shape == "bezier" && b.speedIn == -4.5 && b.inflIn == 62.5 && b.speedOut == 12.0 && b.inflOut == 20.0);
    assert(q.automation("au_1")->points[2].unknown.size() == 1);
    // a point turned linear again drops its handles from the file
    q.automations[0].points[1].shape = "linear";
    assert(!contains(serializeProject(q), "speedIn=-4.5"));
    // an influence outside 0 < x ≤ 100 %, a bad shape: refused, named
    q.automations[0].points[1].shape = "bezier";
    q.automations[0].points[1].inflOut = 140.0;
    q.automations[0].points[2].shape = "bounce";
    bool infl = false, shape = false;
    for (const auto &x : validateProject(q))
    {
        infl |= contains(x, "au_1's bezier point at beat 2.0 has an influence outside 0 < x");
        shape |= contains(x, "shape `bounce` (linear | hold | smooth | bezier)");
    }
    assert(infl && shape);
    pass("#point: a bezier point's handles (speedIn/inflIn/speedOut/inflOut, Interstellar's spelling) round-trip byte-exact; linear/hold/smooth files unchanged; bad influence refused (R-AUTO-10)");
}

static void test_a_new_project_has_the_default_mixers()
{
    const Project p = newProject("prj_9", "Song", 124.0, "4/4", 48000);
    assert(p.mixers.size() == 2 && p.mixers[0].name == "Sources" && p.mixers[1].name == "Buses");
    assert(p.strips.size() == 1 && p.strips[0].name == "Main" && p.strips[0].kind == "bus" && p.strips[0].mixer == "mx_2");
    assert(p.strips[0].out.empty());                         // Main feeds the master
    assert(p.ports.size() == 1 && p.header.masterOut == std::vector<std::string>{"prt_1"});
    assert(validateProject(p).empty());
    Project q;
    std::string err;
    const std::string text = serializeProject(p);
    assert(parseProject(text, q, err));
    assert(serializeProject(q) == text);
    pass("a new project: Sources, Buses with Main → master, port Main (R-MIX-3)");
}

static void test_hand_written_text_normalises_once()
{
    // aligned spacing, a continuation line, 1/0 booleans, inline notes on a clip, an un-ticked time
    const char *hand =
        "arstro-project = 1\napp = solaris\nid = prj_2\n"
        "#amixer   id=mx_1   name=Sources   order=0\n"
        "#amixer id=mx_2 name=Buses order=1\n"
        "#atrack id=ch_1 name=Main kind=bus mixer=mx_2\n"
        "#atrack id=ch_2 name=Bass kind=instrument mixer=mx_1 out=ch_1\n"
        "    mute=1 gain=-6\n"
        "#aclip id=ac_1 name=bassline track=ch_2 at=0.00104 length=8\n"
        "  #note pitch=36 at=0.0 length=0.5 vel=100\n"
        "  #note pitch=43 at=2.0 length=1.0 vel=90\n";
    Project p;
    std::string err;
    ParseReport rep;
    assert(parseProject(hand, p, err, &rep));
    assert(p.strip("ch_2")->mute && p.strip("ch_2")->gain == -6.0);
    assert(p.clip("ac_1")->at == 1.0 / 960.0);                  // rounded to the tick
    assert(p.clip("ac_1")->pattern == "pt_1" && p.pattern("pt_1")->notes.size() == 2);
    assert(p.pattern("pt_1")->length == 8.0);
    assert(rep.notes.size() == 1 && contains(rep.notes[0], "became pattern pt_1"));
    const std::string once = serializeProject(p);
    Project q;
    assert(parseProject(once, q, err));
    assert(serializeProject(q) == once);                         // canonical from then on
    assert(contains(once, "#atrack id=ch_2 name=Bass kind=instrument mixer=mx_1 order=0 gain=-6.0 pan=0.0 mute=true out=ch_1"));
    pass("hand-written text: spacing, continuations, inline notes → a pattern, then canonical");
}

static void test_routing_only_goes_forward()
{
    Project p = newProject("prj", "x", 120, "4/4", 48000);
    Strip a;
    a.id = "ch_2"; a.name = "kick"; a.kind = "audio"; a.mixer = "mx_1"; a.out = "ch_1";
    p.strips.push_back(a);
    assert(validateProject(p).empty());                          // Sources → Buses: forward
    // a bus on Buses feeding a strip on Sources: backward
    p.strip("ch_1")->out = "ch_2";
    auto e = validateProject(p);
    assert(e.size() == 1 && contains(e[0], "ch_1 (Main, on Buses) output → ch_2 (kick, on Sources)") && contains(e[0], "R-MIX-4"));
    // R-MIX-4 amended (audit, 2026-10-09): forward is LATER IN PROCESSING ORDER — on its own mixer too, by
    // strip order (a tie by the file's order) — so a strip may feed one after it on Sources, never one before
    p.strip("ch_1")->out.clear();
    Strip b = a;
    b.id = "ch_3"; b.name = "snare"; b.order = 1; b.out = "ch_2";
    p.strips.push_back(b);
    e = validateProject(p);
    assert(e.size() == 1 && contains(e[0], "ch_3 (snare, on Sources) output → ch_2 (kick, on Sources)") &&
           contains(e[0], "LATER in processing order"));
    p.strip("ch_3")->out = "ch_1";
    p.strip("ch_2")->out = "ch_3";                               // kick → snare: after it on Sources
    assert(validateProject(p).empty() && feedsForward(p, *p.strip("ch_2"), *p.strip("ch_3")));
    assert(!feedsForward(p, *p.strip("ch_3"), *p.strip("ch_2")) && !feedsForward(p, *p.strip("ch_2"), *p.strip("ch_2")));
    p.strip("ch_3")->order = 0;                                  // a tie: the file's order decides
    assert(feedsForward(p, *p.strip("ch_2"), *p.strip("ch_3")) && !feedsForward(p, *p.strip("ch_3"), *p.strip("ch_2")));
    p.strip("ch_3")->order = 1;
    assert(targetsOf(p, *p.strip("ch_2")) == std::vector<std::string>({"ch_3", "ch_1", "master", "prt_1"}));
    assert(keyTargetsOf(p, *p.strip("ch_2")) == std::vector<std::string>({"ch_3", "ch_1"}));
    // R-MIX-9: the matrix's columns — every strip a route may or does reach, master, the out ports
    assert(matrixColumnsOf(p) == std::vector<std::string>({"ch_3", "ch_1", "master", "prt_1"}));
    p.strip("ch_2")->out = "ch_1";
    p.strip("ch_3")->out = "ch_3";
    assert(contains(validateProject(p)[0], "goes to itself"));
    p.strip("ch_3")->out = "master";
    assert(validateProject(p).empty());
    // a send obeys the same rule, and may go straight to a port
    p.sends.push_back(Send{"sd_1", "ch_1", "ch_2", -6.0, false, {}, {}});
    e = validateProject(p);
    assert(e.size() == 1 && contains(e[0], "send sd_1"));
    p.sends[0].to = "prt_1";
    assert(validateProject(p).empty());
    // and a file that routes backward is refused on load, naming both ends
    p.strip("ch_1")->out = "ch_2";
    Project q;
    std::string err;
    assert(!parseProject(serializeProject(p), q, err));
    assert(contains(err, "ch_1 (Main, on Buses)") && contains(err, "R-MIX-4"));
    pass("routing only goes forward — later in processing order, its own mixer included; back refused naming both ends; targets, key targets and the matrix's columns published (R-MIX-4 amended, R-MIX-9)");
}

static void test_structural_errors_are_refused_with_names()
{
    auto refuse = [](const std::string &body, const std::string &want) {
        Project p;
        std::string err;
        const std::string text = "arstro-project = 1\napp = solaris\nid = prj\n"
                                 "#amixer id=mx_1 name=Sources order=0\n#amixer id=mx_2 name=Buses order=1\n" + body;
        const bool ok = parseProject(text, p, err);
        if (ok || !contains(err, want)) std::printf("    want `%s`, got `%s`\n", want.c_str(), err.c_str());
        assert(!ok && contains(err, want));
    };
    refuse("#atrack id=ch_1 name=a kind=audio\n#aclip id=ch_1 track=ch_1 src=a.wav in=0 out=1\n", "two nodes share the id `ch_1`");
    refuse("#atrack id=master name=a kind=bus\n", "`master` is reserved");
    refuse("#atrack id=ch_1 name=a kind=synth\n", "kind `synth`");
    refuse("#atrack id=ch_1 name=a kind=audio mixer=mx_9\n", "mixer `mx_9`");
    refuse("#atrack id=ch_1 name=a kind=audio out=nowhere\n", "`nowhere`, which is no strip");
    refuse("#atrack id=ch_1 name=a kind=instrument\n#aclip id=ac_1 track=ch_1 src=a.wav in=0 out=1\n", "needs an audio strip");
    refuse("#atrack id=ch_1 name=a kind=audio\n#apattern id=pt_1 length=4\n#aclip id=ac_1 track=ch_1 pattern=pt_1\n", "needs an instrument strip");
    refuse("#atrack id=ch_1 name=a kind=instrument\n#aclip id=ac_1 track=ch_1 pattern=pt_7\n", "pattern `pt_7`, which does not exist");
    refuse("#atrack id=ch_1 name=a kind=instrument\n#aclip id=ac_1 track=ch_1\n", "neither a src nor a pattern");
    refuse("#atrack id=ch_1 name=a kind=audio\n#aclip id=ac_1 track=ch_1 src=a.wav in=2 out=1\n", "≥ out");
    refuse("#atrack id=ch_1 name=a kind=audio\n#aclip id=ac_1 track=ch_1 lane=ln_4 src=a.wav in=0 out=1\n", "lane `ln_4`");
    refuse("#atrack id=ch_1 name=a kind=audio\n#aclip id=ac_1 track=ch_1 src=a.wav at=-1 in=0 out=1\n", "starts before the song");
    refuse("#aclip id=ac_1 track=ch_9 src=a.wav in=0 out=1\n", "`ch_9`, which is no strip");
    refuse("#arack track=ch_5\n  #aeffect id=dv_1 type=eq\n", "a rack belongs to `ch_5`");
    refuse("#atrack id=ch_1 name=a kind=bus\n#arack track=ch_1\n#arack track=ch_1\n", "two racks belong to `ch_1`");
    refuse("#arack track=master\n  #aeffect id=dv_1\n", "device dv_1 has no type");
    refuse("#aeffect id=dv_1 type=eq\n", "#aeffect outside an #arack");
    refuse("#note pitch=60\n", "#note outside");
    refuse("#aport id=prt_1 name=In dir=in channels=2\n#atrack id=ch_1 name=a kind=bus out=prt_1\n", "an INPUT port");
    refuse("#aport id=prt_1 name=X dir=sideways\n", "dir `sideways`");
    refuse("#aport id=prt_1 name=X channels=0\n", "0 channels");
    refuse("#asend id=sd_1 from=ch_8 to=master\n", "sends from `ch_8`");
    refuse("#apattern id=pt_1 length=0\n", "pattern pt_1 has no length");
    refuse("this is not a line\n", "cannot read");
    // R-LANE-3: a track belongs to an instrument, and what is on it plays through it
    refuse("#alane id=ln_1 name=a track=ch_9 order=0\n", "lane ln_1 is the track of `ch_9`, which is no strip");
    refuse("#atrack id=ch_1 name=a kind=bus\n#alane id=ln_1 name=a track=ch_1 order=0\n", "a bus strip — a track belongs to an instrument");
    refuse("#atrack id=ch_1 name=a kind=instrument\n#atrack id=ch_2 name=b kind=instrument\n#apattern id=pt_1 length=4\n"
           "#alane id=ln_1 name=a track=ch_1 order=0\n#aclip id=ac_1 track=ch_2 lane=ln_1 pattern=pt_1\n",
           "note clip ac_1 is on ln_1, the track of ch_1 — but plays through ch_2");
    refuse("#atrack id=ch_1 name=a kind=instrument\n#atrack id=ch_2 name=b kind=audio\n"
           "#alane id=ln_1 name=a track=ch_1 order=0\n#aclip id=ac_1 track=ch_2 lane=ln_1 src=a.wav in=0 out=1\n",
           "audio clip ac_1 is on ln_1, the track of ch_1 — audio cannot play through an instrument");

    Project p;
    std::string err;
    assert(!parseProject("arstro-project = 1\napp = interstellar\n", p, err) && contains(err, "`interstellar` project"));
    assert(!parseProject("arstro-project = 1\napp = solaris\ntimebase = seconds\n", p, err) && contains(err, "counts in beats"));
    assert(!parseProject("arstro-project = 1\napp = solaris\nppq = 480\n", p, err) && contains(err, "960 ticks"));
    assert(!parseProject("arstro-project = 2\n", p, err) && contains(err, "unsupported"));
    assert(!parseProject("app = solaris\n", p, err) && contains(err, "not an arstro project"));
    assert(!parseProject("arstro-project = 1\nbogus header\n", p, err) && contains(err, "key = value"));
    assert(!parseProject("arstro-project = 1\nmasterOut = prt_9\n", p, err) && contains(err, "`prt_9`, which is no port"));
    assert(!parseProject("arstro-project = 1\napp = solaris\ntracks = maybe\n", p, err) && contains(err, "tracks `maybe`"));
    // a song from before tracks says so (the service adopts its lanes); one with the line, or new, does not
    assert(parseProject("arstro-project = 1\napp = solaris\nid = prj\n", p, err) && !p.header.tracks);
    assert(parseProject("arstro-project = 1\napp = solaris\nid = prj\ntracks = on\n", p, err) && p.header.tracks);
    assert(newProject("prj", "n", 120, "4/4", 48000).header.tracks);
    pass("structural errors are refused, each naming what and where (R-FMT-4); a track's owner and what is on it checked (R-LANE-3)");
}

static void test_numeric_corruption_is_repaired_and_counted()
{
    const char *text =
        "arstro-project = 1\napp = solaris\nid = prj\nbpm = nan\n"
        "#atrack id=ch_1 name=a kind=instrument gain=inf pan=5 mute=maybe\n"
        "#apattern id=pt_1 length=4\n"
        "  #note pitch=300 at=0 length=1 vel=0\n"
        "#aclip id=ac_1 track=ch_1 pattern=pt_1 at=abc\n";
    Project p;
    std::string err;
    ParseReport rep;
    assert(parseProject(text, p, err, &rep));
    assert(p.header.bpm == 120.0);                               // nan → the default
    assert(p.strip("ch_1")->gain == 0.0 && !p.strip("ch_1")->mute);
    assert(p.strip("ch_1")->pan == 1.0);                         // out of range: clamped
    assert(p.pattern("pt_1")->notes[0].pitch == 127 && p.pattern("pt_1")->notes[0].vel == 1);
    assert(p.clip("ac_1")->at == 0.0);
    assert(rep.repaired == 4);                                   // bpm, gain, mute, at
    pass("numeric corruption is repaired to the default and counted, never refused (R-FMT-4)");
}

static void test_ids_order_and_lookups()
{
    Project p = newProject("prj", "x", 120, "4/4", 48000);
    assert(p.nextId("ch") == "ch_2" && p.nextId("ac") == "ac_1" && p.nextId("mx") == "mx_3");
    Strip s;
    s.id = "ch_7"; s.name = "x"; s.mixer = "mx_1";
    p.strips.push_back(s);
    assert(p.nextId("ch") == "ch_8");                            // never reuses a number
    Strip t = s;
    t.id = "ch_x"; t.order = -1;
    p.strips.push_back(t);
    assert(p.nextId("ch") == "ch_8");                            // a non-numeric tail is ignored
    const auto order = p.stripsInOrder();
    assert(order[0]->id == "ch_x" && order[1]->id == "ch_7" && order[2]->id == "ch_1"); // mixer order, then strip order
    assert(p.rankOf(*p.strip("ch_1")) == std::make_pair(1, 0));
    Strip loose;
    loose.id = "ch_9";
    assert(p.mixerOf(loose)->id == "mx_1");                       // no mixer = the first
    assert(!p.clip("nope") && !p.device("nope") && !p.rack("nope") && !p.send("nope"));
    Project empty;
    assert(empty.mixerOf(loose) == nullptr && empty.rankOf(loose) == std::make_pair(0, 0));
    pass("ids never reuse a number; processing order is mixer order then strip order");
}

static void test_expression_lanes_round_trip_and_are_checked()
{
    // R-MIDI-3: #expr points under an #apattern — read, written back in place, `mod` read as cc1; a lane we do not
    // know or a value out of its range refused, naming it; exprAt is linear between points and holds at the ends
    const std::string head = "arstro-project = 1\napp = solaris\nid = prj\n#amixer id=mx_1 name=Sources order=0\n";
    Project p;
    std::string err;
    assert(parseProject(head + "#apattern id=pt_1 length=4.0\n  #note pitch=60 at=0.0 length=1.0 vel=100\n"
                               "  #expr lane=bend at=0.0 value=-0.5\n  #expr lane=bend at=2.0 value=0.5\n  #expr lane=mod at=1.0 value=1\n", p, err));
    assert(p.patterns[0].expr.size() == 3 && p.patterns[0].expr[2].lane == "cc1" && p.patterns[0].notes.size() == 1);
    const std::string text = serializeProject(p);
    assert(contains(text, "  #expr lane=bend at=2.0 value=0.5\n") && contains(text, "  #expr lane=cc1 at=1.0 value=1"));
    Project q;
    assert(parseProject(text, q, err) && serializeProject(q) == text); // a fixed point
    const auto &e = p.patterns[0].expr;
    assert(exprAt(e, "bend", 1.0) == 0.0 && exprAt(e, "bend", -1.0) == -0.5 && exprAt(e, "bend", 3.0) == 0.5);
    assert(exprAt(e, "cc1", 0.0) == 1.0 && exprAt(e, "cc74", 1.0, 0.25) == 0.25);
    std::string canon;
    assert(exprLane("cc127", canon) && canon == "cc127" && !exprLane("cc128", canon) && !exprLane("pan", canon) && !exprLane("cc", canon));
    Project bad;
    assert(!parseProject(head + "#apattern id=pt_1 length=4.0\n  #expr lane=bend at=0.0 value=2\n", bad, err) && contains(err, "out of range"));
    assert(!parseProject(head + "#apattern id=pt_1 length=4.0\n  #expr lane=pan at=0.0 value=0\n", bad, err) && contains(err, "expression lane `pan`"));
    assert(!parseProject(head + "#expr lane=bend at=0.0 value=0\n", bad, err) && contains(err, "#expr outside an #apattern"));
    pass("expression lanes in the .slp (R-MIDI-3): #expr read and written back in place, a fixed point; mod is cc1; exprAt linear and held; a lane or value out of its range refused, naming it");
}

static void test_note_chance_and_scales_round_trip_and_are_checked()
{
    // R-ROLL-11: a note's chance and a pattern's scale — read, written only when set, a fixed point; a scale we do not
    // know refused naming it; the snap rules; the chance roll pure, at its odds, and apart per clip and repetition
    const std::string head = "arstro-project = 1\napp = solaris\nid = prj\n#amixer id=mx_1 name=Sources order=0\n";
    Project p;
    std::string err;
    assert(parseProject(head + "#apattern id=pt_1 length=4.0 scale=\"Bb minor\"\n  #note pitch=60 at=0.0 length=1.0 vel=100 chance=0.25\n"
                               "  #note pitch=62 at=1.0 length=1.0 vel=100\n", p, err));
    assert(p.patterns[0].scale == "Bb minor" && p.patterns[0].notes[0].chance == 0.25 && p.patterns[0].notes[1].chance == 1.0);
    const std::string text = serializeProject(p);
    assert(contains(text, "length=4.0 scale=\"Bb minor\"") && contains(text, "vel=100 chance=0.25\n") && contains(text, "pitch=62 at=1.0 length=1.0 vel=100\n"));
    Project q;
    assert(parseProject(text, q, err) && serializeProject(q) == text); // a fixed point
    Project bad;
    assert(!parseProject(head + "#apattern id=pt_1 length=4.0 scale=\"H major\"\n", bad, err) && contains(err, "`H` is not a key"));
    assert(!parseProject(head + "#apattern id=pt_1 length=4.0 scale=\"C bebop\"\n", bad, err) && contains(err, "`bebop` is not a scale") && contains(err, "dorian"));
    std::string canon;
    int mask = 0;
    assert(parseScale("Bb minor", canon, mask, err) && canon == "A# minor");
    assert(parseScale("c MAJOR", canon, mask, err) && canon == "C major" && mask == 0xAB5); // C D E F G A B
    assert(snapToScale(61, mask, 0) == 60 && snapToScale(63, mask, 0) == 62 && snapToScale(66, mask, 0) == 65); // ties go down
    assert(snapToScale(61, mask, +1) == 62 && snapToScale(64, mask, +1) == 64 && snapToScale(66, mask, -1) == 65);
    assert(snapToScale(127, mask, +1) == 127 && snapToScale(61, 0, 0) == 61); // G9 is in C major; no scale keeps it
    assert(parseScale("E major", canon, mask, err) && snapToScale(127, mask, +1) == 126); // G9 not in E major: the other way, F#9
    // a major triad stamped on each degree of C major snaps to that degree's own triad
    assert(parseScale("C major", canon, mask, err));
    const int triad[3] = {0, 4, 7};
    const char *want[7] = {"0 4 7", "2 5 9", "4 7 11", "5 9 12", "7 11 14", "9 12 16", "11 14 17"};
    const int degree[7] = {0, 2, 4, 5, 7, 9, 11};
    for (int d = 0; d < 7; ++d)
    {
        std::string got;
        for (int k : triad) got += (got.empty() ? "" : " ") + std::to_string(snapToScale(60 + degree[d] + k, mask, 0) - 60);
        assert(got == want[d]);
    }
    // the chance roll: always at 1, never at 0, the same answer twice, near its odds over many passes, apart per clip
    Note n;
    n.chance = 1.0;
    assert(noteSounds(n, "ac_1", 7));
    n.chance = 0.0;
    assert(!noteSounds(n, "ac_1", 7));
    n.chance = 0.3;
    int a = 0, same = 0;
    for (long long r = 0; r < 4000; ++r)
    {
        const bool x = noteSounds(n, "ac_1", r);
        assert(x == noteSounds(n, "ac_1", r));
        a += x;
        same += x == noteSounds(n, "ac_2", r);
    }
    assert(a > 1100 && a < 1300 && same < 3000);
    pass("note chance and scales in the .slp (R-ROLL-11): written only when set, a fixed point; a key or scale we do not know refused naming it; nearest with ties down (a major chord on each degree its own triad), up and down, the keyboard's end; the chance roll pure, at its odds, apart per clip");
}

static void test_markers_round_trip_and_name_their_sections()
{
    // R-ARR-1: #amarker — Interstellar's marker in beats, `length` a section; written back in place (a fixed point), its
    // id in the id space; a point's section runs to the next marker, else the song's end; nameless or negative refused
    const std::string head = "arstro-project = 1\napp = solaris\nid = prj\n#amixer id=mx_1 name=Sources order=0\n";
    Project p;
    std::string err;
    assert(parseProject(head + "#amarker id=mk_1 name=Intro at=0.0\n#amarker id=mk_2 name=Chorus at=16.0 length=8.0 note=\"big\"\n"
                               "#amarker id=mk_3 name=Outro at=32.0\n", p, err));
    assert(p.markers.size() == 3 && p.markers[1].name == "Chorus" && p.markers[1].length == 8.0 && p.markers[1].note == "big");
    const std::string text = serializeProject(p);
    assert(contains(text, "#amarker id=mk_2 name=Chorus at=16.0 length=8.0 note=big\n") && contains(text, "#amarker id=mk_1 name=Intro at=0.0\n"));
    Project q;
    assert(parseProject(text, q, err) && serializeProject(q) == text);
    assert(p.nextId("mk") == "mk_4" && p.marker("mk_3") && !p.marker("mk_9"));
    assert(p.sectionEnd(p.markers[0], 40.0) == 16.0 && p.sectionEnd(p.markers[1], 40.0) == 24.0 && p.sectionEnd(p.markers[2], 40.0) == 40.0);
    assert(p.sectionEnd(p.markers[2], 20.0) == 32.0); // a song ending before it: no section, never backwards
    Project bad;
    assert(!parseProject(head + "#amarker id=mk_1 at=4.0\n", bad, err) && contains(err, "marker mk_1 has no name"));
    assert(!parseProject(head + "#amarker id=mk_1 name=A at=4.0\n#amarker id=mk_1 name=B at=8.0\n", bad, err) && contains(err, "share the id `mk_1`"));
    pass("markers in the .slp (R-ARR-1): #amarker read and written back in place, a fixed point; mk_ ids; a section's end — its length, else the next marker, else the song's end; nameless or doubled refused");
}

static void test_chords_round_trip_and_are_checked()
{
    // R-ASSIST-1: #achord — a span of beats, named as a musician writes it (a sharp read bare, written quoted);
    // written back after the markers, a fixed point; cd_ ids in the id space; nameless, empty, overlapping or out of
    // order refused
    const std::string head = "arstro-project = 1\napp = solaris\nid = prj\n#amixer id=mx_1 name=Sources order=0\n";
    Project p;
    std::string err;
    assert(parseProject(head + "#achord id=cd_1 name=F# at=0.0 length=4.0\n#achord id=cd_2 name=Bbm at=4.0 length=2.5\n#amarker id=mk_1 name=Intro at=0.0\n", p, err));
    assert(p.chords.size() == 2 && p.chords[0].name == "F#" && p.chords[1].name == "Bbm" && p.chords[1].length == 2.5);
    const std::string text = serializeProject(p);
    assert(contains(text, "#achord id=cd_1 name=\"F#\" at=0.0 length=4.0\n#achord id=cd_2 name=Bbm at=4.0 length=2.5\n"));
    assert(text.find("#amarker") < text.find("#achord"));
    Project q;
    assert(parseProject(text, q, err) && serializeProject(q) == text);
    assert(p.nextId("cd") == "cd_3" && p.chord("cd_2") && !p.chord("cd_9"));
    Project bad;
    assert(!parseProject(head + "#achord id=cd_1 at=0.0 length=4.0\n", bad, err) && contains(err, "chord cd_1 has no name"));
    assert(!parseProject(head + "#achord id=cd_1 name=C at=0.0 length=0.0\n", bad, err) && contains(err, "lasts nothing"));
    assert(!parseProject(head + "#achord id=cd_1 name=C at=0.0 length=4.0\n#achord id=cd_2 name=G at=3.0 length=4.0\n", bad, err) && contains(err, "cd_2 overlaps cd_1"));
    assert(!parseProject(head + "#achord id=cd_1 name=C at=8.0 length=4.0\n#achord id=cd_2 name=G at=0.0 length=4.0\n", bad, err) && contains(err, "kept in time order"));
    assert(!parseProject(head + "#achord id=cd_1 name=C at=0.0 length=4.0\n#amarker id=cd_1 name=A at=8.0\n", bad, err) && contains(err, "share the id `cd_1`"));
    pass("chords in the .slp (R-ASSIST-1): #achord read and written back after the markers, a fixed point, F# kept (quoted); cd_ ids; nameless, empty, overlapping, out of order or doubled refused");
}

static void test_tempo_changes_round_trip_and_are_checked()
{
    // R-TEMPO-1: #atempo — a change from a beat on, `ramp` written only when on; written back in place, tp_ ids; at beat
    // 0, out of order or out of range refused
    const std::string head = "arstro-project = 1\napp = solaris\nid = prj\n#amixer id=mx_1 name=Sources order=0\n";
    Project p;
    std::string err;
    assert(parseProject(head + "#atempo id=tp_1 at=16.0 bpm=140.0\n#atempo id=tp_2 at=32.0 bpm=90.5 ramp=true\n", p, err));
    assert(p.tempos.size() == 2 && p.tempos[1].ramp && !p.tempos[0].ramp && p.tempos[1].bpm == 90.5);
    const std::string text = serializeProject(p);
    assert(contains(text, "#atempo id=tp_1 at=16.0 bpm=140.0\n#atempo id=tp_2 at=32.0 bpm=90.5 ramp=true\n"));
    Project q;
    assert(parseProject(text, q, err) && serializeProject(q) == text && p.nextId("tp") == "tp_3" && p.tempo("tp_2"));
    Project bad;
    assert(!parseProject(head + "#atempo id=tp_1 at=0.0 bpm=100.0\n", bad, err) && contains(err, "the tempo at the start is the song's bpm"));
    assert(!parseProject(head + "#atempo id=tp_1 at=8.0 bpm=100.0\n#atempo id=tp_2 at=4.0 bpm=90.0\n", bad, err) && contains(err, "is not after tp_1"));
    assert(!parseProject(head + "#atempo id=tp_1 at=8.0 bpm=5.0\n", bad, err) && contains(err, "(20 … 999)"));
    pass("tempo changes in the .slp (R-TEMPO-1): #atempo read and written back in place, ramp only when on; tp_ ids; at the start, out of order or out of range refused");
}

static void test_lane_groups_round_trip_and_are_checked()
{
    // R-ARR-3: #alanegroup before the lanes naming it, `folded` written only when on; a lane's group must exist
    const std::string head = "arstro-project = 1\napp = solaris\nid = prj\n#amixer id=mx_1 name=Sources order=0\n";
    Project p;
    std::string err;
    assert(parseProject(head + "#alanegroup id=lg_1 name=Drums folded=on\n#alane id=ln_1 name=Kick group=lg_1 order=0\n#alane id=ln_2 name=Hats group=lg_1 order=1\n"
                               "#alane id=ln_3 name=Bass order=2\n", p, err));
    assert(p.groups.size() == 1 && p.groups[0].folded && p.lanes[0].group == "lg_1" && p.lanes[2].group.empty());
    const std::string text = serializeProject(p);
    assert(contains(text, "#alanegroup id=lg_1 name=Drums folded=on\n") && contains(text, "#alane id=ln_2 name=Hats group=lg_1 order=1\n"));
    assert(text.find("#alanegroup") < text.find("#alane id=ln_1"));
    Project q;
    assert(parseProject(text, q, err) && serializeProject(q) == text);
    assert(p.nextId("lg") == "lg_2" && p.group("lg_1") && !p.group("lg_2"));
    p.groups[0].folded = false;
    assert(!contains(serializeProject(p), "folded"));
    Project bad;
    assert(!parseProject(head + "#alane id=ln_1 name=Kick group=lg_9 order=0\n", bad, err) && contains(err, "in group `lg_9`"));
    pass("lane groups in the .slp (R-ARR-3): #alanegroup before its lanes, folded only when on, a fixed point; lg_ ids; a lane naming a group the song lacks refused");
}

static void test_takes_and_their_comp_round_trip()
{
    // R-REC-2: #take and #comp under their #aclip, written back in place; takeAt — the comp's range (the latest written
    // where they meet), else the last take; a comp naming a take the clip lacks, refused
    const std::string head = "arstro-project = 1\napp = solaris\nid = prj\n#amixer id=mx_1 name=Sources order=0\n"
                             "#atrack id=ch_2 name=Vox kind=audio mixer=mx_1 order=0 gain=0.0 pan=0.0\n";
    const std::string clip = "#aclip id=ac_1 track=ch_2 src=\"Recordings/Vox 3.wav\" at=4.0 in=0.0 out=2.0 length=4.0\n"
                             "  #take src=\"Recordings/Vox 1.wav\"\n  #take src=\"Recordings/Vox 2.wav\"\n  #take src=\"Recordings/Vox 3.wav\"\n";
    Project p;
    std::string err;
    assert(parseProject(head + clip + "  #comp take=1 from=4.0 to=6.0\n  #comp take=2 from=5.0 to=5.5\n", p, err));
    const Clip &c = p.clips[0];
    assert(c.takes.size() == 3 && c.comp.size() == 2 && c.takes[1].src == "Recordings/Vox 2.wav");
    assert(c.takeAt(4.5) == 1 && c.takeAt(5.25) == 2 && c.takeAt(5.75) == 1 && c.takeAt(7.0) == 3); // the latest range wins; else the last
    const std::string text = serializeProject(p);
    assert(contains(text, "  #take src=\"Recordings/Vox 1.wav\"\n") && contains(text, "  #comp take=2 from=5.0 to=5.5\n"));
    Project q;
    assert(parseProject(text, q, err) && serializeProject(q) == text);
    Project bad;
    assert(!parseProject(head + clip + "  #comp take=4 from=4.0 to=5.0\n", bad, err) && contains(err, "names take 4") && contains(err, "it has 3"));
    assert(!parseProject(head + "#take src=a.wav\n", bad, err) && contains(err, "#take outside an #aclip"));
    pass("takes and their comp in the .slp (R-REC-2): #take / #comp under the clip, a fixed point; the comp's range plays (the latest where they meet), else the last take; a take the clip lacks refused");
}


// ── R-VER: versions of a song ─────────────────────────────────────────────────────────────────────────────────────

namespace
{
    Project versioned()
    {
        Project p;
        std::string err;
        const bool ok = parseProject(kCanonical, p, err);
        assert(ok);
        return p;
    }
    bool hasLine(const std::vector<std::string> &v, const std::string &l) { return std::find(v.begin(), v.end(), l) != v.end(); }
    std::string firstError(const Project &p)
    {
        const auto e = validateProject(p);
        assert(!e.empty());
        return e.front();
    }
    Project resolved(const Project &p, const std::string &id, std::vector<std::string> *dangling = nullptr)
    {
        std::string text, err;
        const bool ok = resolveVersion(p, id, text, err, dangling);
        assert(ok);
        Project q;
        const bool parsed = parseProject(text, q, err);
        assert(parsed);
        return q;
    }
}

static void test_a_version_stores_what_it_changes_and_inherits_the_rest()
{
    // R-VER-1/2: a version is its base plus deltas — an edit on it stores ONE #vset, never a copy; main's text is
    // untouched; the file is a fixed point; a base edit arrives where the version does not override; an override wins
    Project p = versioned();
    const std::string main = songText(p);
    std::string err;
    const std::string vr = newVersion(p, "Instrumental", "", err);
    assert(vr == "vr_1");
    assert(openVersion(p, "Instrumental", err) && p.version == "vr_1" && p.mainText == main);
    assert(songText(p) == main); // nothing changed yet: the version is the song
    p.strip("ch_2")->mute = true;
    p.strip("ch_2")->gain = -1.5;
    recordVersion(p);
    assert(versionLines(p, "vr_1") == std::vector<std::string>{"#vset node=ch_2 gain=-1.5 mute=true"});
    const std::string text = serializeProject(p);
    assert(text.rfind(main, 0) == 0); // main first, as it was
    assert(contains(text, "\n#aversion id=vr_1 name=Instrumental\n  #vset node=ch_2 gain=-1.5 mute=true\n"));
    Project q;
    assert(parseProject(text, q, err) && q.version.empty() && !q.strip("ch_2")->mute && serializeProject(q) == text);

    // main moves on: its pan arrives in the version, its gain does not (the version's own wins)
    q.strip("ch_2")->pan = 0.5;
    q.strip("ch_2")->gain = -6.0;
    const Project v = resolved(q, "vr_1");
    assert(v.strip("ch_2")->pan == 0.5 && v.strip("ch_2")->gain == -1.5 && v.strip("ch_2")->mute);

    // a field edited back to its base's value inherits again
    assert(openVersion(q, "vr_1", err));
    q.strip("ch_2")->gain = -6.0;
    recordVersion(q);
    assert(versionLines(q, "vr_1") == std::vector<std::string>{"#vset node=ch_2 mute=true"});
    pass("a version stores what it changes (R-VER-1/2): one #vset, never a copy; main untouched; a fixed point; the base's pan arrives, its gain does not; edited back, a field inherits again");
}

static void test_every_kind_of_change_resolves_to_the_song_it_was()
{
    // R-VER-2: a drop, a field gone back to its default, a pattern's notes, a rack's order, devices and clips of its
    // own, the header — the deltas worked out, and resolved (in memory and through the file) to exactly that song
    Project p = versioned();
    std::string err;
    newVersion(p, "Extended", "", err);
    assert(openVersion(p, "Extended", err));
    p.clips.erase(std::remove_if(p.clips.begin(), p.clips.end(), [](const Clip &c) { return c.id == "ac_3"; }), p.clips.end());
    p.strip("ch_3")->mute = false;
    p.pattern("pt_1")->notes.push_back(Note{72, 80, 2.0, 0.5});
    Rack *rk = p.rack("ch_3");
    std::swap(rk->devices[0], rk->devices[1]);
    DeviceNode extra;
    extra.id = p.nextId("dv");
    extra.type = "delay";
    rk->devices.push_back(extra);
    Clip c;
    c.id = p.nextId("ac");
    c.track = "ch_2";
    c.lane = "ln_1";
    c.src = "samples/snare.wav";
    c.at = 8.0;
    c.out = 0.25;
    p.clips.push_back(c);
    p.header.bpm = 132.0;
    assert(validateProject(p).empty());
    recordVersion(p);
    const std::string edited = songText(p);
    const auto lines = versionLines(p, "Extended");
    assert(hasLine(lines, "#vdrop node=ac_3") && hasLine(lines, "#vunset node=ch_3 mute") && hasLine(lines, "#vset node=project bpm=132.0"));
    assert(hasLine(lines, "#vbody node=pt_1") && hasLine(lines, "  #note pitch=72 at=2.0 length=0.5 vel=80"));
    assert(hasLine(lines, "#vorder node=rack:ch_3 children=dv_2,dv_1,dv_4") && hasLine(lines, "#aeffect id=dv_4 type=delay"));
    assert(std::any_of(lines.begin(), lines.end(), [&](const std::string &l) { return l.rfind("#aclip id=" + c.id + " ", 0) == 0; }));
    for (const auto &l : lines) assert(!contains(l, "ch_4") && !contains(l, "sd_1") && !contains(l, "au_1")); // untouched: nothing stored
    assert(songText(resolved(p, "Extended")) == edited);
    Project q;
    assert(parseProject(serializeProject(p), q, err) && serializeProject(q) == serializeProject(p));
    assert(openVersion(q, "Extended", err) && songText(q) == edited);
    assert(openVersion(q, "main", err) && q.version.empty() && songText(q) == songText(versioned()));
    pass("every kind of change (R-VER-2): a drop, a field back to its default, a pattern's notes, a rack's order, its own device and clip, the header — resolved, in memory and through the file, to exactly the song it was");
}

static void test_inherit_live_override_wins_dangling_kept_until_rebase()
{
    // R-VER-3: the base's edits arrive live — a device's parameter, a pattern's length — except where the version owns
    // the field (a pattern's notes, a rack's devices); a delta whose node the base dropped is dangling: ignored, kept
    // through an edit, named by a dry-run rebase, pruned by a rebase
    Project p = versioned();
    std::string err;
    newVersion(p, "Alt", "", err);
    assert(openVersion(p, "Alt", err));
    p.pattern("pt_1")->notes.pop_back();
    p.clip("ac_2")->at = 8.0;
    recordVersion(p);
    assert(openVersion(p, "main", err));
    p.pattern("pt_1")->length = 8.0;
    p.pattern("pt_1")->notes[0].vel = 50;
    p.device("dv_1")->params.push_back({"filter.res", "0.5"});
    p.clips.erase(std::remove_if(p.clips.begin(), p.clips.end(), [](const Clip &c) { return c.id == "ac_2"; }), p.clips.end());
    std::vector<std::string> dangling;
    Project v = resolved(p, "Alt", &dangling);
    assert(v.pattern("pt_1")->length == 8.0 && v.pattern("pt_1")->notes.size() == 2 && v.pattern("pt_1")->notes[0].vel == 100);
    assert(v.device("dv_1")->params.back().first == "filter.res" && !v.clip("ac_2"));
    assert(dangling == std::vector<std::string>{"#vset node=ac_2 at=8.0"} && versionFacts(p, "Alt").dangling == 1);
    assert(openVersion(p, "Alt", err));
    p.strip("ch_4")->gain = -3.0;
    recordVersion(p);
    assert(hasLine(versionLines(p, "Alt"), "#vset node=ac_2 at=8.0")); // kept through an edit: never dropped unsaid
    std::vector<std::string> report;
    assert(rebaseVersion(p, "Alt", true, report, err) && report == std::vector<std::string>{"dangling: #vset node=ac_2 at=8.0"});
    assert(hasLine(versionLines(p, "Alt"), "#vset node=ac_2 at=8.0"));
    report.clear();
    assert(rebaseVersion(p, "Alt", false, report, err) && report.size() == 1 && !hasLine(versionLines(p, "Alt"), "#vset node=ac_2 at=8.0"));
    assert(versionFacts(p, "Alt").dangling == 0 && hasLine(versionLines(p, "Alt"), "#vset node=ch_4 gain=-3.0"));
    pass("inherit live (R-VER-3): the base's parameter and length arrive, the version's own notes win; a delta on a node the base dropped is dangling — ignored, kept through an edit, named by a dry run, pruned by rebase");
}

static void test_freeze_thaw_and_rebase_a_frozen_version()
{
    // R-VER-3: frozen, a version reads its snapshot — the base's later work does not reach it; the file keeps it; thawed,
    // its deltas are live again; a frozen version rebased advances to its base's present state, its deltas on top
    Project p = versioned();
    std::string err;
    newVersion(p, "Radio edit", "", err);
    assert(openVersion(p, "Radio edit", err));
    p.strip("ch_2")->mute = true;
    recordVersion(p);
    assert(freezeVersion(p, "Radio edit", err) && p.versionOf("vr_1")->frozen && hasLine(p.versionOf("vr_1")->lines, "#vsnapshot"));
    assert(!freezeVersion(p, "Radio edit", err) && contains(err, "already frozen"));
    assert(openVersion(p, "main", err));
    p.strip("ch_2")->gain = -9.0;
    assert(resolved(p, "vr_1").strip("ch_2")->gain == -3.0 && resolved(p, "vr_1").strip("ch_2")->mute);
    Project q;
    assert(parseProject(serializeProject(p), q, err) && serializeProject(q) == serializeProject(p) && q.versions[0].frozen);
    assert(resolved(q, "vr_1").strip("ch_2")->gain == -3.0);
    std::vector<std::string> report;
    assert(rebaseVersion(q, "vr_1", false, report, err) && q.versionOf("vr_1")->frozen);
    assert(resolved(q, "vr_1").strip("ch_2")->gain == -9.0 && resolved(q, "vr_1").strip("ch_2")->mute);
    p.strip("ch_2")->pan = 0.25;
    assert(thawVersion(p, "vr_1", err) && !p.versionOf("vr_1")->frozen && !hasLine(p.versionOf("vr_1")->lines, "#vsnapshot"));
    assert(resolved(p, "vr_1").strip("ch_2")->gain == -9.0 && resolved(p, "vr_1").strip("ch_2")->pan == 0.25 && resolved(p, "vr_1").strip("ch_2")->mute);
    assert(!thawVersion(p, "vr_1", err) && contains(err, "not frozen"));
    pass("freeze (R-VER-3): a frozen version reads its snapshot — the base's later gain does not reach it, the file keeps it; rebased, it advances with its mute on top; thawed, its deltas are live again");
}

static void test_versions_chain_are_checked_and_never_reuse_an_id()
{
    // R-VER-1: a version of a version stacks both; a base is main or an EARLIER version; names are one each and never
    // `main`; a frozen version holds its snapshot; a base cannot be deleted from under another; an id a version holds
    // is never given again; a version its base broke is reported and cannot be opened; revert drops an override
    Project p = versioned();
    std::string err;
    newVersion(p, "A", "", err);
    assert(openVersion(p, "A", err));
    p.strip("ch_2")->mute = true;
    p.strip("ch_2")->pan = -0.5;
    Clip c;
    c.id = p.nextId("ac");
    c.track = "ch_2";
    c.src = "samples/hat.wav";
    c.out = 0.1;
    p.clips.push_back(c);
    recordVersion(p);
    assert(newVersion(p, "B", "A", err) == "vr_2" && openVersion(p, "B", err));
    p.strip("ch_4")->gain = -4.0;
    recordVersion(p);
    assert(versionLines(p, "B") == std::vector<std::string>{"#vset node=ch_4 gain=-4.0"});
    const Project b = resolved(p, "B");
    assert(b.strip("ch_2")->mute && b.strip("ch_4")->gain == -4.0 && b.clip("ac_4"));
    assert(newVersion(p, "C", "nope", err).empty() && contains(err, "no version `nope`") && contains(err, "main, A, B"));

    Project bad = p;
    bad.versions[0].base = "vr_2";
    assert(contains(firstError(bad), "is no version before it"));
    bad = p;
    bad.versions[1].name = "A";
    assert(contains(firstError(bad), "two versions are called `A`"));
    bad.versions[1].name = "main";
    assert(contains(firstError(bad), "cannot be called `main`"));
    bad = p;
    bad.versions[0].frozen = true;
    assert(contains(firstError(bad), "frozen but holds no #vsnapshot"));
    assert(!deleteVersion(p, "A", err) && contains(err, "the base of B"));

    assert(openVersion(p, "main", err) && !p.clip("ac_4"));
    assert(p.nextId("ac") == "ac_5"); // ac_4 is A's own: never given again
    assert(p.nextId("vr") == "vr_3");

    // revert: one field, then the node; refused on main, where nothing is overridden, on a node of its own
    assert(!revertVersion(p, "ch_2", "pan", err) && contains(err, "main is the song itself"));
    assert(openVersion(p, "A", err) && revertVersion(p, "ch_2", "pan", err));
    assert(p.strip("ch_2")->pan == 0.0 && p.strip("ch_2")->mute && hasLine(versionLines(p, "A"), "#vset node=ch_2 mute=true"));
    assert(!revertVersion(p, "ch_2", "pan", err) && contains(err, "no override on `ch_2.pan`"));
    assert(!revertVersion(p, "ac_4", "", err) && contains(err, "A's own"));
    assert(revertVersion(p, "ch_2", "", err) && !p.strip("ch_2")->mute);

    // broken by its base: main deletes the strip A's own clip plays through
    assert(openVersion(p, "main", err));
    p.strips.erase(std::remove_if(p.strips.begin(), p.strips.end(), [](const Strip &s) { return s.id == "ch_2"; }), p.strips.end());
    p.clips.erase(std::remove_if(p.clips.begin(), p.clips.end(), [](const Clip &x) { return x.track == "ch_2"; }), p.clips.end());
    p.sends.erase(std::remove_if(p.sends.begin(), p.sends.end(), [](const Send &x) { return x.from == "ch_2"; }), p.sends.end());
    assert(validateProject(p).empty());
    assert(contains(versionFacts(p, "A").problem, "ch_2") && !openVersion(p, "A", err) && contains(err, "version A does not stand"));
    assert(deleteVersion(p, "B", err) && deleteVersion(p, "A", err) && p.versions.empty());
    pass("versions checked (R-VER-1): B on A stacks both; a base must come first, names are one each and never main, a frozen one holds its snapshot; a base is not deleted from under B; A's own id never given again; revert by field and node; a version its base broke is named and cannot be opened");
}

static void test_scenes_and_slots_round_trip_and_are_checked()
{
    // R-LAUNCH-1: #ascene / #aslot after the arrangement, a fixed point; launchQuantize written only when not a bar; a
    // slot in no scene, for no strip, of the wrong kind, of both or neither, or in a full cell refused, naming it
    const std::string head = "arstro-project = 1\napp = solaris\nid = prj\nlaunchQuantize = beat\n#amixer id=mx_1 name=Sources order=0\n"
                             "#atrack id=ch_1 name=Lead kind=instrument mixer=mx_1 order=0 gain=0.0 pan=0.0\n"
                             "#atrack id=ch_2 name=Loop kind=audio mixer=mx_1 order=1 gain=0.0 pan=0.0\n"
                             "#atrack id=ch_3 name=Bus kind=bus mixer=mx_1 order=2 gain=0.0 pan=0.0\n"
                             "#apattern id=pt_1 name=hook length=4.0\n  #note pitch=60 at=0.0 length=0.5 vel=100\n";
    const std::string grid = "#ascene id=sc_1 name=Verse order=0\n#ascene id=sc_2 name=Chorus order=1\n"
                             "#aslot id=sl_1 scene=sc_1 strip=ch_1 pattern=pt_1\n"
                             "#aslot id=sl_2 name=\"Drum loop\" scene=sc_2 strip=ch_2 src=loops/beat.wav out=2.0 length=8.0 gain=-3.0\n";
    Project p;
    std::string err;
    assert(parseProject(head + grid, p, err));
    assert(p.header.launchQuantize == "beat" && p.scenes.size() == 2 && p.slots.size() == 2 && p.slot("sl_2")->length == 8.0);
    assert(p.scenesInOrder()[1]->name == "Chorus" && p.nextId("sl") == "sl_3" && p.nextId("sc") == "sc_3");
    const std::string text = serializeProject(p);
    assert(contains(text, "launchQuantize = beat\n") && contains(text, "#aslot id=sl_2 name=\"Drum loop\" scene=sc_2 strip=ch_2 src=loops/beat.wav out=2.0 length=8.0 gain=-3.0\n"));
    Project q;
    assert(parseProject(text, q, err) && serializeProject(q) == text);
    q.header.launchQuantize = "bar";
    assert(!contains(serializeProject(q), "launchQuantize")); // the default: not written
    auto refused = [&](const std::string &extra, const std::string &why) {
        Project b;
        std::string e;
        const bool ok = parseProject(head + grid + extra, b, e);
        if (ok || !contains(e, why)) std::printf("    expected a refusal naming `%s`, got `%s`\n", why.c_str(), e.c_str());
        assert(!ok && contains(e, why));
    };
    refused("#aslot id=sl_3 scene=sc_9 strip=ch_1 pattern=pt_1\n", "which is no scene");
    refused("#aslot id=sl_3 scene=sc_2 strip=ch_9 pattern=pt_1\n", "which is no strip");
    refused("#aslot id=sl_3 scene=sc_2 strip=ch_3 pattern=pt_1\n", "ch_3 is a bus strip");
    refused("#aslot id=sl_3 scene=sc_2 strip=ch_1 src=a.wav\n", "plays a file, but ch_1 is an instrument strip");
    refused("#aslot id=sl_3 scene=sc_2 strip=ch_1 pattern=pt_1 src=a.wav\n", "a pattern or a file — one of them");
    refused("#aslot id=sl_3 scene=sc_1 strip=ch_1 pattern=pt_1\n", "a cell holds one");
    refused("#aslot id=sl_3 scene=sc_2 strip=ch_1 pattern=pt_9\n", "which is no pattern");
    Project bad;
    assert(!parseProject("arstro-project = 1\napp = solaris\nid = prj\nlaunchQuantize = sometimes\n", bad, err) && contains(err, "bar, beat or none"));
    // a note clip may start into its pattern (what a recorded launch cuts); an audio clip starts into its file with `in`
    Project cut;
    assert(parseProject(head + "#aclip id=ac_1 track=ch_1 pattern=pt_1 at=8.0 length=24.0 offset=8.0\n", cut, err) && cut.clip("ac_1")->offset == 8.0);
    assert(contains(serializeProject(cut), "#aclip id=ac_1 track=ch_1 pattern=pt_1 at=8.0 length=24.0 offset=8.0\n"));
    refused("#aclip id=ac_9 track=ch_2 src=a.wav at=0.0 in=0.0 out=1.0 offset=1.0\n", "offset is a note clip's");
    pass("scenes and slots in the .slp (R-LAUNCH-1): #ascene / #aslot after the arrangement, a fixed point; launchQuantize only when not a bar; a slot in no scene, for no strip or the wrong kind, of both or neither, in a full cell refused by name; a note clip's offset written back, an audio clip's refused");
}

static void test_the_picture_round_trips_and_is_checked()
{
    // R-VIDEO-1: #avideo after the session grid, a fixed point (a quoted file, a negative offset, a key it does not know
    // kept); its id counted with the rest; a second picture, or one naming no file, refused
    const std::string head = "arstro-project = 1\napp = solaris\nid = prj\n#amixer id=mx_1 name=Sources order=0\n";
    const std::string pic = "#avideo id=vd_1 src=\"film/cut 3.mp4\" offset=-2.5 tint=sepia\n";
    Project p;
    std::string err;
    assert(parseProject(head + pic, p, err));
    assert(p.videos.size() == 1 && p.videos[0].id == "vd_1" && p.videos[0].src == "film/cut 3.mp4" && p.videos[0].offset == -2.5);
    assert(p.nextId("vd") == "vd_2");
    const std::string text = serializeProject(p);
    assert(contains(text, pic));
    Project q;
    assert(parseProject(text, q, err) && serializeProject(q) == text);
    Project two;
    assert(!parseProject(head + pic + "#avideo id=vd_2 src=b.mp4 offset=0.0\n", two, err) && contains(err, "one picture a song"));
    Project none;
    assert(!parseProject(head + "#avideo id=vd_1 offset=1.0\n", none, err) && contains(err, "video vd_1 names no file"));
    pass("the picture in the .slp (R-VIDEO-1): #avideo, a fixed point — a quoted file, a negative offset, an unknown key kept; its id counted; a second, or one naming no file, refused");
}

static void test_two_peoples_edits_merge_node_by_node()
{
    // R-COLLAB-1 (Round 19, part 1): base, mine and theirs merged node by node — one side's change taken, the same change
    // once, both sides' differently a conflict kept as mine, removed against changed a conflict, the same new ids on both
    // sides renumbered on mine with every reference; the result a song; a conflict answered "theirs"
    const std::string head = "arstro-project = 1\napp        = solaris\nid         = prj_m\nname       = m\nbpm        = 120.0\nsig        = 4/4\n"
                             "masterOut  = prt_1\n\n#aport id=prt_1 name=Main dir=out channels=2 order=0\n\n#amixer id=mx_1 name=Sources order=0\n\n";
    auto song = [&](const std::string &hdrBpm, const std::string &sig, const std::string &body) {
        std::string h = head;
        h.replace(h.find("bpm        = 120.0"), 18, "bpm        = " + hdrBpm);
        h.replace(h.find("sig        = 4/4"), 16, "sig        = " + sig);
        return h + body;
    };
    const std::string strips = "#atrack id=ch_1 name=Drums kind=instrument mixer=mx_1 order=0 gain=0.0 pan=0.0\n"
                               "#atrack id=ch_2 name=Bass kind=instrument mixer=mx_1 order=1 gain=0.0 pan=0.0\n";
    const std::string racks = "#arack track=ch_1\n  #aeffect id=dv_1 type=synth\n#arack track=ch_2\n  #aeffect id=dv_2 type=synth\n  #aeffect id=dv_3 type=eq\n";
    const std::string lanes = "#alane id=ln_1 name=\"\" track=ch_1 order=0\n#alane id=ln_2 name=\"\" track=ch_2 order=1\n";
    const std::string pt1 = "#apattern id=pt_1 name=Beat length=4.0\n  #note pitch=36 at=0.0 length=0.25 vel=100\n";
    const std::string pt2 = "#apattern id=pt_2 name=Line length=4.0\n  #note pitch=40 at=0.0 length=1.0 vel=100\n";
    const std::string clips = "#aclip id=ac_1 name=Beat track=ch_1 lane=ln_1 pattern=pt_1 at=0.0 length=4.0\n"
                              "#aclip id=ac_2 name=Line track=ch_2 lane=ln_2 pattern=pt_2 at=0.0 length=4.0\n";
    const std::string base = song("120.0", "4/4", strips + "\n" + racks + "\n" + lanes + "\n" + pt1 + pt2 + "\n" + clips);
    Project p;
    std::string err;
    assert(parseProject(base, p, err));
    // mine: the drums down and their synth turned, a Pad (ch_3 … of its own, named "ch_3 pad"), the bass's eq swapped for
    // a compressor, the line's notes, formulas naming the Pad (and ch_30, another strip), 128 bpm, 3/4
    std::string mine = song("128.0", "3/4",
        "#atrack id=ch_1 name=Drums kind=instrument mixer=mx_1 order=0 gain=-3.0 pan=0.0\n"
        "#atrack id=ch_2 name=Bass kind=instrument mixer=mx_1 order=1 gain=0.0 pan=0.0\n"
        "#atrack id=ch_3 name=\"ch_3 pad\" kind=instrument mixer=mx_1 order=2 gain=0.0 pan=0.0\n\n"
        "#arack track=ch_1\n  #aeffect id=dv_1 type=synth cutoff=800.0\n#arack track=ch_2\n  #aeffect id=dv_2 type=synth\n  #aeffect id=dv_4 type=compressor\n"
        "#arack track=ch_3\n  #aeffect id=dv_5 type=synth\n\n" + lanes + "#alane id=ln_3 name=\"\" track=ch_3 order=2\n\n" + pt1 +
        "#apattern id=pt_2 name=Line length=4.0\n  #note pitch=40 at=0.0 length=1.0 vel=100\n  #note pitch=43 at=1.0 length=1.0 vel=100\n\n" + clips +
        "#aclip id=ac_3 name=Pad track=ch_3 lane=ln_3 pattern=pt_1 at=4.0 length=4.0\n"
        "#abind address=ch_3.gain formula=\"=ch_1.gain - 6\"\n#abind address=ch_1.pan formula=\"=ch_3.pan + ch_30.pan\"\n");
    // theirs: the drums gone (strip, rack, lane, clip), the bass down, its eq turned, a gate after it, a Lead (the same
    // new ids), the line's pattern and clip gone, 128, 6/8
    std::string theirs = song("128.0", "6/8",
        "#atrack id=ch_2 name=Bass kind=instrument mixer=mx_1 order=1 gain=-6.0 pan=0.0\n"
        "#atrack id=ch_3 name=Lead kind=instrument mixer=mx_1 order=2 gain=0.0 pan=0.0\n\n"
        "#arack track=ch_2\n  #aeffect id=dv_2 type=synth\n  #aeffect id=dv_3 type=eq low=2.0\n  #aeffect id=dv_9 type=gate\n"
        "#arack track=ch_3\n  #aeffect id=dv_4 type=synth\n\n#alane id=ln_2 name=\"\" track=ch_2 order=1\n#alane id=ln_3 name=Lead track=ch_3 order=2\n\n" + pt1 + "\n" +
        "#aclip id=ac_3 name=Lead track=ch_3 lane=ln_3 pattern=pt_1 at=8.0 length=4.0\n");
    assert(parseProject(mine, p, err) && parseProject(theirs, p, err));
    const MergeResult r = mergeSongs(base, mine, theirs);
    std::printf("    merged (%d of theirs, %d of mine; %zu renamed, %zu conflicts):\n%s", r.fromTheirs, r.fromMine, r.renamed.size(), r.conflicts.size(), r.text.c_str());
    Project q;
    assert(parseProject(r.text, q, err));
    // one side's change taken; the same once
    assert(q.strip("ch_1")->gain == -3.0 && q.strip("ch_2")->gain == -6.0 && q.header.bpm == 128.0);
    // the same new ids on both sides: theirs keep them, mine renumbered — references with them
    assert(r.renamed.size() == 4); // ac_3, ch_3, dv_4 (my compressor: their Lead's synth has it — next free past their dv_9), ln_3
    assert(q.strip("ch_3")->name == "Lead" && q.strip("ch_4")->name == "ch_3 pad" && q.clip("ac_3")->track == "ch_3" && q.clip("ac_4")->track == "ch_4"); // a name is no reference
    assert(q.clip("ac_4")->lane == "ln_4" && contains(r.text, "#arack track=ch_4\n  #aeffect id=dv_5 type=synth\n"));
    // a formula's address and what it reads, renamed with it — the drums', not
    assert(contains(r.text, "#abind address=ch_4.gain formula=\"=ch_1.gain - 6\"\n") && contains(r.text, "#abind address=ch_1.pan formula=\"=ch_4.pan + ch_30.pan\"\n")); // ch_30 is not ch_3
    // both changed the bass's rack: their gate kept, my compressor after its neighbour (renamed: their Lead's has dv_4);
    // the eq I took out and they turned — asked, out until answered
    assert(contains(r.text, "#arack track=ch_2\n  #aeffect id=dv_2 type=synth\n  #aeffect id=dv_10 type=compressor\n  #aeffect id=dv_9 type=gate\n"));
    // both new strips took the mixer's next place: made 0…n−1 again, the earlier in the file first
    assert(q.strip("ch_4")->order == 2 && q.strip("ch_3")->order == 2 && tidyOrders(q) && q.strip("ch_4")->order == 2 && q.strip("ch_3")->order == 3);
    assert(!tidyOrders(q));
    // removed there, untouched here: gone; changed here, removed there: kept, asked; both changed differently: mine, asked
    assert(!q.clip("ac_1") && !q.clip("ac_2") && !q.lane("ln_1") && q.pattern("pt_2") && q.pattern("pt_2")->notes.size() == 2 && q.header.sig == "3/4");
    // the drums: removed there, changed here — the strip and its synth kept and asked; their rack, untouched here, stays
    // with its synth and is asked too
    assert(q.strip("ch_1") && contains(r.text, "#arack track=ch_1\n  #aeffect id=dv_1 type=synth cutoff=800.0\n"));
    assert(r.conflicts.size() == 6);
    const MergeConflict *sig = nullptr, *line = nullptr, *rack = nullptr, *eq = nullptr;
    for (const auto &c : r.conflicts)
    {
        if (c.node == "project:sig") sig = &c;
        if (c.node == "pt_2") line = &c;
        if (c.node == "rack:ch_1") rack = &c;
        if (c.node == "dv_3") eq = &c;
    }
    assert(eq && eq->how == "removed here, changed there" && eq->mine.empty() && contains(eq->theirs, "low=2.0"));
    assert(rack && rack->how == "changed here, removed there" && rack->what == "rack of ch_1");
    assert(sig && sig->how == "both changed" && sig->what == "the song's sig" && sig->mine == "sig = 3/4" && sig->theirs == "sig = 6/8");
    assert(line && line->how == "changed here, removed there" && line->what == "pattern Line" && contains(line->mine, "pitch=43") && line->theirs.empty());
    // answered "theirs": the pattern goes, the meter is theirs
    std::string answered = r.text;
    assert(takeTheirs(answered, theirs, "pt_2", err) && takeTheirs(answered, theirs, "project:sig", err) && takeTheirs(answered, theirs, "dv_3", err));
    Project a;
    assert(parseProject(answered, a, err) && !a.pattern("pt_2") && a.header.sig == "6/8");
    assert(contains(answered, "#arack track=ch_2\n  #aeffect id=dv_2 type=synth\n  #aeffect id=dv_3 type=eq low=2.0\n  #aeffect id=dv_10 type=compressor\n")); // back after its neighbour
    // nothing changed here: theirs exactly; nothing there: mine exactly (as songs — the table writes no blank lines)
    auto canon = [](const std::string &text) {
        Project c;
        std::string e;
        const bool ok = parseProject(text, c, e);
        assert(ok);
        return serializeProject(c);
    };
    assert(canon(mergeSongs(base, base, theirs).text) == canon(theirs) && mergeSongs(base, base, theirs).conflicts.empty());
    assert(canon(mergeSongs(base, mine, base).text) == canon(mine) && mergeSongs(base, mine, base).renamed.empty());
    pass("two people's edits merge node by node (R-COLLAB-1): one side's change taken, the same once; the same new ids renumbered on mine with every reference; removed against untouched gone; changed against removed, and changed both ways, kept as mine and asked; answered theirs; nothing on one side is the other exactly");
}

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    test_canonical_numbers_times_and_strings();
    test_canonical_text_is_a_fixed_point();
    test_automation_sketch_and_binding_refusals();
    test_automation_clips_in_the_slp();
    test_bezier_points_round_trip_and_old_shapes_stay_byte_identical();
    test_a_new_project_has_the_default_mixers();
    test_hand_written_text_normalises_once();
    test_routing_only_goes_forward();
    test_structural_errors_are_refused_with_names();
    test_numeric_corruption_is_repaired_and_counted();
    test_ids_order_and_lookups();
    test_expression_lanes_round_trip_and_are_checked();
    test_note_chance_and_scales_round_trip_and_are_checked();
    test_markers_round_trip_and_name_their_sections();
    test_chords_round_trip_and_are_checked();
    test_tempo_changes_round_trip_and_are_checked();
    test_lane_groups_round_trip_and_are_checked();
    test_takes_and_their_comp_round_trip();
    test_a_version_stores_what_it_changes_and_inherits_the_rest();
    test_every_kind_of_change_resolves_to_the_song_it_was();
    test_inherit_live_override_wins_dangling_kept_until_rebase();
    test_freeze_thaw_and_rebase_a_frozen_version();
    test_versions_chain_are_checked_and_never_reuse_an_id();
    test_scenes_and_slots_round_trip_and_are_checked();
    test_the_picture_round_trips_and_is_checked();
    test_two_peoples_edits_merge_node_by_node();
    std::printf("\n%d passed, 0 failed\n", passed);
    return 0;
}
