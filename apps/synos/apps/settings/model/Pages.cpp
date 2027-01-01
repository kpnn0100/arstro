#include "Pages.h"
#include <map>
#include <set>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <sstream>

namespace arstro
{
namespace settings
{
    namespace
    {
        using Kind = Row::Kind;
        using Labels = std::map<std::string, std::string>;

        // ── small builders ──────────────────────────────────────────────────────────────────
        Row plain(const std::string &id, const std::string &title, const std::string &sub = "", const std::string &value = "", const std::string &icon = "")
        {
            Row r;
            r.id = id;
            r.title = title;
            r.sub = sub;
            r.value = value;
            r.icon = icon;
            return r;
        }
        /** Nothing is behind it: it says why (R-SET-10). */
        Row missing(Kind kind, const std::string &id, const std::string &title, const std::string &why, const std::string &icon = "")
        {
            Row r = plain(id, title, why, "", icon);
            r.kind = kind;
            r.enabled = false;
            return r;
        }
        Row toggle(const std::string &id, const std::string &title, const std::string &sub, bool on, const std::string &to, const std::string &line, const std::string &lineOff = "")
        {
            Row r = plain(id, title, sub);
            r.kind = Kind::Switch;
            r.on = on;
            r.to = to;
            r.line = line;
            r.lineOff = lineOff;
            return r;
        }
        Row button(const std::string &id, const std::string &title, const std::string &sub, const std::string &label, const std::string &to, const std::string &line)
        {
            Row r = plain(id, title, sub, label);
            r.kind = Kind::Button;
            r.to = to;
            r.line = line;
            return r;
        }
        /** A text somebody types: the shell's dialog asks for it, with the keyboard. */
        Row typed(const std::string &id, const std::string &title, const std::string &sub, const std::string &text, const std::string &hint, const std::string &to, const std::string &line)
        {
            Row r = button(id, title, sub, "Change", to, line);
            r.typed = true;
            r.text = text;
            r.hint = hint;
            return r;
        }
        Row radio(const std::string &id, const std::string &title, const std::string &sub, const std::string &icon, bool on, const std::string &to, const std::string &line)
        {
            Row r = plain(id, title, sub, "", icon);
            r.kind = Kind::Radio;
            r.on = on;
            r.to = to;
            r.line = line;
            return r;
        }
        Row text(const std::string &id, const std::string &words)
        {
            Row r = plain(id, "", words);
            r.kind = Kind::Text;
            return r;
        }
        Row statRow(const std::string &id, std::vector<std::pair<std::string, std::string>> stats)
        {
            Row r = plain(id, "");
            r.kind = Kind::Stats;
            r.stats = std::move(stats);
            return r;
        }

        std::string count(long n, const std::string &one, const std::string &many) { return std::to_string(n) + " " + (n == 1 ? one : many); }
        std::string num(double v, int decimals) { return formatNumber(v, decimals); }
        std::string commaList(std::string s)
        {
            for (size_t i = 0; (i = s.find(',', i)) != std::string::npos; i += 2)
                if (i + 1 < s.size() && s[i + 1] != ' ') s.insert(i + 1, " ");
            return s;
        }
        std::vector<std::string> split(const std::string &s, char sep)
        {
            std::vector<std::string> out;
            std::string cur;
            std::istringstream in(s);
            while (std::getline(in, cur, sep))
            {
                while (!cur.empty() && cur.front() == ' ') cur.erase(0, 1);
                if (!cur.empty()) out.push_back(cur);
            }
            return out;
        }

        // ── a service's own setting ─────────────────────────────────────────────────────────
        std::string shortHz(const std::string &hz)
        {
            const double k = std::atof(hz.c_str()) / 1000.0;
            return num(k, k == std::floor(k) ? 0 : 1) + " kHz";
        }
        /** A settable key of a service as a row. Its legal values are the service's (R-SET-9); `labels`
         *  only names those that have a better name. */
        Row keyRow(Kind kind, const Service &s, const std::string &service, const std::string &id, const std::string &key,
                   const std::string &title, const std::string &sub, const Labels &labels = {})
        {
            const Setting *k = s.api.find(key);
            if (!k) return missing(kind == Kind::Choice || kind == Kind::Chips ? Kind::Value : kind, id, title, "This synos-" + service + " has no setting '" + key + "'.");
            Row r = plain(id, title, sub);
            r.kind = kind;
            r.to = service;
            r.line = "set " + key + "={}";
            if (kind == Kind::Switch) r.on = s.state.flag(key);
            else if (kind == Kind::Slider || kind == Kind::Stepper)
            {
                r.min = k->min;
                r.max = k->max;
                r.number = s.state.number(key);
                r.decimals = k->type == "int" ? 0 : 1;
                r.step = 1;
            }
            else
            {
                r.current = s.state.text(key);
                for (const std::string &v : k->values)
                {
                    const auto l = labels.find(v);
                    r.options.push_back({v, l == labels.end() ? v : l->second});
                }
            }
            return r;
        }
        void offer(Row &r, const std::string &value, const std::string &label)
        {
            for (const Option &o : r.options)
                if (o.value == value) return;
            r.options.push_back({value, label});
        }

        // ── a service that is not there ─────────────────────────────────────────────────────
        /** True when there is nothing more to say about this service than why it cannot help. */
        bool absent(Page &p, const Service &s, const std::string &service, const std::string &what, const std::string &icon)
        {
            const std::string trouble = s.trouble();
            if (s.running && trouble.empty()) return false;
            Row r = s.running ? plain("absent." + service, what + " cannot be used", trouble, "", icon)
                              : plain("absent." + service, what + " is not running", "synos-" + service + " is not there. This fills by itself when it starts.", "", icon);
            p.groups.push_back({"absent." + service, "", {r}});
            return true;
        }


        void openApp(Group &g, const World &w, const std::string &id, const std::string &name, const std::string &sub)
        {
            const std::string bundle = "synos." + id;
            if (w.installed(bundle)) g.rows.push_back(button("open." + id, name, sub, "Open", "shell", "app launch " + bundle));
            else if (w.shellSocket) g.rows.push_back(missing(Kind::Button, "open." + id, name, name + " is not installed."));
            else g.rows.push_back(missing(Kind::Button, "open." + id, name, "The shell does not answer, so nobody knows whether " + name + " is installed."));
            g.rows.back().value = "Open";
        }

        // ── Audio ───────────────────────────────────────────────────────────────────────────
        std::string describe(const Service &a, const svc::Record &node, bool output)
        {
            const int n = (int)node.number(output ? "inputs" : "outputs");
            std::string s = count(n, "channel", "channels") + (output ? " out" : " in");
            for (const svc::Record &d : a.state.rows("devices"))
                if (!node.text("device").empty() && d.text("name") == node.text("device")) s = d.text("description") + " \xC2\xB7 " + s;
            if (!node.text("error").empty()) s += " \xC2\xB7 " + node.text("error");
            return s;
        }
        std::string deviceIcon(const std::string &name, bool output)
        {
            if (name.find("hdmi") != std::string::npos) return "hdmi";
            if (name.find("usb") != std::string::npos) return "usb";
            return output ? "speaker" : "mic";
        }

        Page audioPage(const World &w)
        {
            Page p{"audio", "Audio", "One engine for the whole machine. Every app's sound passes through it.", {}};
            const Service &a = w.audio;
            if (absent(p, a, "audio", "The sound service", "speaker")) return p;
            const svc::State &s = a.state;

            Group engine{"engine", "Engine", {}};
            const auto asked = [&](const char *key, const std::string &now) {
                // The page shows both when they differ (R-SET-6): what was asked, and what the graph runs at.
                const std::string v = s.text(key);
                return v != "auto" && v != now;
            };
            Labels rates{{"auto", "Auto"}};
            if (const Setting *k = a.api.find("rate"))
                for (const std::string &v : k->values)
                    if (v != "auto") rates[v] = shortHz(v);
            Row rate = keyRow(Kind::Choice, a, "audio", "rate", "rate", "Sample rate",
                              asked("rate", s.text("rate_now")) ? "Asked for " + shortHz(s.text("rate")) + ". The value at the right is in force." : "", rates);
            rate.value = shortHz(s.text("rate_now"));
            Row buffer = keyRow(Kind::Choice, a, "audio", "buffer", "quantum", "Buffer",
                                asked("quantum", s.text("quantum_now")) ? "Asked for " + s.text("quantum") + ". The value at the right is in force."
                                                                        : "Smaller answers faster and needs more processor.", {{"auto", "Auto"}});
            // PulseAudio says its buffer only while it plays: not known is not 0.
            const bool known = s.number("quantum_now") > 0;
            buffer.value = known ? s.text("quantum_now") + " frames" : "\xE2\x80\x94";
            rate.mono = buffer.mono = rate.asks = buffer.asks = true;
            const long total = (long)s.number("xruns"), since = total >= w.xrunMark ? total - w.xrunMark : total;
            const bool counted = s.flag("xruns_measured");
            engine.rows = {rate, buffer,
                           statRow("engine.stats", {{known ? num(s.number("latency_ms"), 1) + " ms" : "\xE2\x80\x94", s.text("latency_from") == "device" ? "output delay" : "output delay, at least"},
                                                    {known ? num(s.number("round_trip_ms"), 1) + " ms" : "\xE2\x80\x94", "in to out"},
                                                    {num(s.number("load_percent"), 0) + " %", "engine load"},
                                                    {counted ? std::to_string(since) : "\xE2\x80\x94", "drop-outs"}})};
            std::string drops = !counted ? "Nobody is counting them now."
                                : s.text("last_xrun").empty() ? "None since the service started."
                                                              : "The last one at " + s.text("last_xrun") + (s.text("last_xrun_node").empty() ? "" : ", in " + s.text("last_xrun_node")) + ".";
            if (counted && w.xrunMark > 0 && total >= w.xrunMark) drops += " " + std::to_string(total) + " in all.";
            engine.rows.push_back(button("xruns", "Count drop-outs from now", drops, "Reset", "app", "xruns mark"));
            if (!s.text("notice").empty()) engine.rows.push_back(text("notice", s.text("notice")));
            p.groups.push_back(engine);

            for (const bool output : {true, false})
            {
                Group g{output ? "output" : "input", output ? "Main output" : "Main input", {}};
                for (const svc::Record &n : s.rows("nodes"))
                {
                    const std::string kind = n.text("kind");
                    if (kind != "duplex" && kind != (output ? "sink" : "source")) continue;
                    const std::string name = n.text("name"), said = n.text("description");
                    Row r = radio(g.id + "." + name, said.empty() ? name : said, describe(a, n, output), deviceIcon(name, output),
                                  name == s.text(g.id), "audio", g.id + " " + svc::quoteValue(name));
                    r.asks = true;
                    g.rows.push_back(r);
                }
                if (g.rows.empty()) g.rows.push_back(plain(g.id + ".none", output ? "No output device" : "No input device", "Plug one in: it appears here."));
                p.groups.push_back(g);
            }

            Group cards{"cards", "Sound cards", {}};
            for (const svc::Record &d : s.rows("devices"))
            {
                Row r = plain("card." + d.text("name"), d.text("description").empty() ? d.text("name") : d.text("description"), "How this card is used.");
                r.kind = Kind::Chips;
                r.to = "audio";
                r.line = "profile " + svc::quoteValue(d.text("name")) + " {}";
                r.asks = true;
                r.current = d.text("profile");
                for (const svc::Record &f : s.rows("profiles"))
                    if (f.text("device") == d.text("name"))
                    {
                        r.options.push_back({f.text("name"), f.text("description").empty() ? f.text("name") : f.text("description"), f.flag("available")});
                        if (f.flag("active")) r.current = f.text("name");
                    }
                if (!r.options.empty()) cards.rows.push_back(r);
            }
            if (!cards.rows.empty()) p.groups.push_back(cards);

            Group system{"system", "System", {}};
            const svc::Record *out = nullptr;
            const std::vector<svc::Record> nodes = s.rows("nodes");
            for (const svc::Record &n : nodes)
                if (n.text("name") == s.text("output")) out = &n;
            if (out && out->has("volume"))
            {
                // The shell holds the slider everybody shares (the quick panel has it too) and passes it to
                // synos-audio; the value shown is the device's own.
                Row v = plain("volume", "System volume");
                v.kind = Kind::Slider;
                v.icon = "speaker";
                v.number = out->number("volume");
                v.decimals = 2;
                v.value = num(v.number * 100, 0) + " %";
                v.mono = true;
                v.to = "shell";
                v.line = "set volume={}";
                system.rows.push_back(v);
                Row m = toggle("mute", "Silence the main output", "", out->flag("mute"), "audio", "mute " + svc::quoteValue(out->text("name")) + " {}");
                m.asks = true;
                system.rows.push_back(m);
            }
            else system.rows.push_back(missing(Kind::Value, "volume", "System volume", "The main output has no volume of its own."));
            system.rows.push_back(missing(Kind::Switch, "sysoff", "Keep system sounds off the main output", "The system makes no sounds yet."));
            system.rows.push_back(missing(Kind::Switch, "btaudio", "Bluetooth audio", "Nothing in synos speaks to Bluetooth yet."));
            openApp(system, w, "patchbay", "Patchbay", "Every source and every destination, and who is connected to whom.");
            p.groups.push_back(system);
            return p;
        }

        // ── Video ───────────────────────────────────────────────────────────────────────────
        Page videoPage(const World &w)
        {
            Page p{"video", "Video", "Capture, encode, decode and screens.", {}};
            const Service &v = w.video;
            if (absent(p, v, "video", "The video service", "cam")) return p;
            const svc::State &s = v.state;

            Group in{"inputs", "Inputs", {}};
            svc::Record used;
            for (const svc::Record &r : s.rows("sources"))
            {
                const bool on = r.text("id") == s.text("source"), ok = r.flag("available");
                if (on) used = r;
                std::string sub = ok ? (on ? s.text("width") + " \xC3\x97 " + s.text("height") + " \xC2\xB7 " + s.text("fps") + " fps \xC2\xB7 " + s.text("format")
                                           : count((long)split(r.text("sizes"), ',').size(), "size", "sizes") + (r.text("microphone").empty() ? "" : " \xC2\xB7 with a microphone"))
                                     : r.text("reason");
                Row row = radio("source." + r.text("id"), r.text("name"), sub, r.text("kind") == "pattern" ? "display" : r.text("kind") == "hdmi" ? "hdmi" : "cam", on, "video",
                                "source " + svc::quoteValue(r.text("id")));
                row.enabled = ok;
                in.rows.push_back(row);
            }
            if (in.rows.empty()) in.rows.push_back(plain("source.none", "No source", "Plug in a camera: it appears here."));
            p.groups.push_back(in);

            // size and rate are free text to the service; what is legal is what the source in use offers.
            Group fmt{"format", "Picture", {}};
            const struct { const char *key, *list, *title, *sub; } parts[] = {{"size", "sizes", "Size", ""}, {"rate", "rates", "Frames per second", ""},
                                                                              {"pixels", "pixels", "Pixel format", "Auto is right for almost everybody."}};
            for (const auto &part : parts)
            {
                Row r = keyRow(Kind::Chips, v, "video", part.key, part.key, part.title, part.sub);
                if (r.enabled)
                {
                    r.options = {{"auto", "Auto"}};
                    for (const std::string &x : split(used.text(part.list), ','))
                    {
                        std::string label = x;
                        const size_t by = label.find('x');
                        if (std::string(part.key) == "size" && by != std::string::npos) label.replace(by, 1, " \xC3\x97 ");
                        r.options.push_back({x, label});
                    }
                    if (!r.current.empty()) offer(r, r.current, r.current);
                }
                fmt.rows.push_back(r);
            }
            p.groups.push_back(fmt);

            Group enc{"encoder", "Encoder", {}};
            enc.rows.push_back(keyRow(Kind::Choice, v, "video", "codec", "codec", "Format", "", {{"auto", "Auto"}, {"h264", "H.264"}, {"h265", "H.265"}}));
            Row coder = keyRow(Kind::Choice, v, "video", "coder", "coder", "Encode with", "Hardware uses the video chip and leaves the processor for sound.",
                               {{"auto", "Auto"}, {"rockchip", "Hardware"}, {"software", "Software"}});
            for (Option &o : coder.options)
            {
                // An engine with no coder that works here cannot be chosen; its reason is the service's.
                bool any = o.value == "auto", known = false;
                std::string why;
                for (const svc::Record &c : s.rows("coders"))
                    if (c.text("engine") == o.value && c.text("codec").compare(0, 3, "h26") == 0)
                    {
                        known = true;
                        if (c.flag("available")) any = true;
                        else why = c.text("reason");
                    }
                if (known && !any)
                {
                    o.enabled = false;
                    coder.sub = o.label + ": " + why + ".";
                }
            }
            enc.rows.push_back(coder);
            Row bits = keyRow(Kind::Slider, v, "video", "bitrate", "bitrate", "Bitrate", "");
            bits.decimals = 0;
            bits.value = num(bits.number, 0) + " Mbit/s";
            bits.mono = true;
            enc.rows.push_back(bits);
            enc.rows.push_back(keyRow(Kind::Choice, v, "video", "container", "container", "File", "MOV and MKV keep the sound as it is, MP4 packs it.", {{"mov", "MOV"}, {"mkv", "MKV"}, {"mp4", "MP4"}}));
            p.groups.push_back(enc);

            Group raw{"raw", "Raw takes", {}};
            raw.rows.push_back(keyRow(Kind::Choice, v, "video", "lossless", "lossless", "Lossless copy", "MagicYUV is 3 to 4 times faster to make and to play than FFV1, and about 20 % bigger.",
                                      {{"off", "Off"}, {"magicyuv", "MagicYUV"}, {"ffv1", "FFV1"}}));
            Row when = keyRow(Kind::Choice, v, "video", "lossless_when", "lossless_when", "Make it", "", {{"during", "While recording"}, {"after", "Afterwards"}});
            Row drop = keyRow(Kind::Switch, v, "video", "raw_remove", "raw_remove", "Delete raw when checked", "After every frame and sample of the copy is compared.");
            if (s.text("lossless") == "off")
                for (Row *r : {&when, &drop})
                {
                    r->enabled = false;
                    r->sub = "Only with a lossless copy.";
                }
            raw.rows.push_back(when);
            raw.rows.push_back(drop);
            p.groups.push_back(raw);

            Group look{"look", "Look", {}};
            Row lut = keyRow(Kind::Chips, v, "video", "lut", "lut", "LUT", "");
            if (lut.enabled)
            {
                lut.options = {{"none", "None"}};
                for (const svc::Record &l : s.rows("luts"))
                    lut.options.push_back({l.text("id"), l.text("name")});
                offer(lut, lut.current, lut.current);
            }
            look.rows.push_back(lut);
            const struct { const char *key, *title, *unit; int decimals; } corrections[] = {
                {"exposure", "Exposure", " EV", 1}, {"contrast", "Contrast", "", 2}, {"saturation", "Saturation", "", 2}, {"temperature", "Temperature", "", 0}, {"tint", "Tint", "", 0}};
            for (const auto &c : corrections)
            {
                Row r = keyRow(Kind::Slider, v, "video", c.key, c.key, c.title, "");
                r.decimals = c.decimals;
                r.value = (r.number > 0 && r.min < 0 ? "+" : "") + num(r.number, c.decimals) + c.unit;
                r.mono = true;
                look.rows.push_back(r);
            }
            look.rows.push_back(keyRow(Kind::Switch, v, "video", "look_burn", "look_burn", "Record the look too", "Off: it is only on the screen. A raw take is never changed."));
            p.groups.push_back(look);

            p.groups.push_back({"screens", "Screens", {missing(Kind::Value, "stage", "Stage output on a second screen", "The shell draws one screen today.", "hdmi")}});
            return p;
        }

        // ── Live and real time ──────────────────────────────────────────────────────────────
        Page livePage(const World &w)
        {
            Page p{"live", "Live and real time", "What protects a show, and how the processor is shared.", {}};
            p.groups.push_back({"live", "", {toggle("live", "Live mode", "For a show. Also in the quick panel.", w.live, "shell", "live on", "live off")}});
            p.groups.push_back({"during", "While Live mode is on", {plain("holdleave", "Hold to leave an app", "The bottom bar needs a 0.6 s hold.", "Always"),
                                                                    plain("holdntf", "Hold notifications", "They arrive when Live mode ends.", "Always"),
                                                                    plain("agentlive", "Agents may only look", "They read and measure, and change nothing.", "Always"),
                                                                    missing(Kind::Switch, "awake", "Keep the screen on", "The screen never sleeps yet, so there is nothing to hold.")}});
            const Service &g = w.guard;
            if (absent(p, g, "guard", "The real-time guard", "live")) return p;
            const svc::State &s = g.state;

            const svc::Record *rtprio = nullptr;
            for (const svc::Record &c : g.checks)
                if (c.name == "check" && c.text("name") == "rtprio") rtprio = &c;

            Group cpu{"processor", "Processor", {}};
            Row speed = keyRow(Kind::Choice, g, "guard", "speed", "speed", "Speed", s.text("speed_reason").empty() ? "In Live mode it is always full speed." : s.text("speed_reason"),
                               {{"system", "As the system"}, {"balanced", "Balanced"}, {"full", "Full speed"}});
            speed.value = commaList(s.text("governor"));
            cpu.rows.push_back(speed);

            std::string kept;
            for (const svc::Record &c : s.rows("cores"))
                if (c.flag("audio")) kept += (kept.empty() ? "" : ", ") + c.text("id");
            const std::string cores = s.text("audio_cores");
            Row keep = toggle("cores", "Keep fast cores for audio", "", cores != "none", "guard", "set audio_cores=auto", "set audio_cores=none");
            keep.sub = cores == "none" ? "Sound shares every core with everything else."
                       : kept.empty()  ? "This machine has no cores that stand out, so none is kept."
                                       : "Cores " + kept + ". Nothing else of synos runs on them.";
            cpu.rows.push_back(keep);
            if (!s.text("focus").empty())
            {
                const std::string doing = s.text("doing");
                const std::string mine = s.text("ui_cores"), sound = s.text("sound_cores"), camera = s.text("camera_cores");
                const std::string now = doing == "audio" ? "Now for sound: cores " + sound + "."
                                        : doing == "video" ? "Now for the camera: cores " + camera + "."
                                        : doing == "audio+video" ? "Now for both: sound " + sound + ", camera " + camera + "."
                                                                 : "While you play they go to sound, while the camera is on to the picture.";
                cpu.rows.push_back(keyRow(Kind::Choice, g, "guard", "focus", "focus", "Fast cores follow what you do", now + (mine.empty() ? "" : " The screen keeps core " + mine + "."),
                                          {{"auto", "Automatic"}, {"off", "Off"}, {"audio", "Always sound"}, {"video", "Always camera"}}));
            }
            const auto known = [&](const char *key, const std::string &shown) { return s.text(key).empty() ? std::string("\xE2\x80\x94") : shown; };
            cpu.rows.push_back(statRow("cpu.stats", {{s.flag("kernel_rt") ? "RT on" : "RT off", "kernel"},
                                                     {known("temp_c", num(s.number("temp_c"), 0) + " \xC2\xB0" "C"), s.flag("throttled") ? "too hot, slowed" : "processor"},
                                                     {known("cpu_percent", num(s.number("cpu_percent"), 0) + " %"), "in use"},
                                                     {known("mem_used_mb", num(s.number("mem_used_mb") / 1024.0, 1) + " GB"), "memory used"}}));
            p.groups.push_back(cpu);

            Group rt{"rt", "Real time", {}};
            Row granted = plain("rt", s.flag("rt_granted") ? "Real-time priority is granted" : "Real-time priority is not granted",
                                s.flag("rt_granted") ? "Sound comes before everything else on this machine." : s.text("rt_reason"));
            granted.kind = Kind::Check;
            granted.tone = s.flag("rt_granted") ? Tone::Good : Tone::Bad;
            if (granted.tone == Tone::Bad && rtprio && !rtprio->text("fix").empty()) granted.sub += "\nTo mend it: " + rtprio->text("fix");
            rt.rows.push_back(granted);
            p.groups.push_back(rt);

            // A step that worked needs no line of its own; one that did not says why.
            Group steps{"steps", "The last switch of Live mode", {}};
            int done = 0;
            static const std::map<std::string, std::string> stepNames{{"governor", "Full speed"}, {"threads", "Raising threads"}, {"idle_states", "Deep sleep of cores"}, {"background", "Background work"}, {"sampling", "Measuring less often"}};
            for (const svc::Record &r : s.rows("live_steps"))
            {
                if (r.flag("granted")) { ++done; continue; }
                Row c = plain("step." + r.text("step"), stepNames.count(r.text("step")) ? stepNames.at(r.text("step")) : r.text("step"), r.text("reason"));
                c.kind = Kind::Check;
                c.tone = Tone::Warn;
                steps.rows.push_back(c);
            }
            if (done)
            {
                Row c = plain("step.done", count(done, "step done", "steps done"));
                c.kind = Kind::Check;
                c.tone = Tone::Good;
                steps.rows.insert(steps.rows.begin(), c);
            }
            if (!steps.rows.empty()) p.groups.push_back(steps);

            static const Labels names{{"kernel_rt", "Kernel"}, {"rtprio", "Real-time priority"}, {"memlock", "Locked memory"}, {"nice", "Raising threads"}, {"governor", "Full speed"},
                                      {"thermal", "Heat"}, {"swap", "Swap"}, {"isolated_cores", "Cores for audio"}, {"usb_autosuspend", "USB sound stays awake"}, {"idle_states", "Deep sleep of cores"}};
            Group doctor{"doctor", "Is this machine ready?", {}};
            std::string sum = "Not looked yet.";
            for (const svc::Record &c : g.checks)
            {
                if (c.name == "summary")
                    sum = c.text("pass") + " good, " + c.text("warn") + " could be better, " + c.text("fail") + " wrong" + (c.number("unknown") > 0 ? ", " + c.text("unknown") + " not known" : "") + ".";
                if (c.name != "check") continue;
                const auto n = names.find(c.text("name"));
                Row r = plain("check." + c.text("name"), n == names.end() ? c.text("name") : n->second, c.text("reason"));
                r.kind = Kind::Check;
                const std::string res = c.text("result");
                r.tone = res == "pass" ? Tone::Good : res == "warn" ? Tone::Warn : res == "fail" ? Tone::Bad : Tone::Unknown;
                if (!c.text("fix").empty()) r.sub += "\nTo mend it: " + c.text("fix");
                doctor.rows.push_back(r);
            }
            doctor.rows.insert(doctor.rows.begin(), button("check", "Doctor", sum, "Check again", "guard", "check"));
            openApp(doctor, w, "monitor", "Monitor", "Every core, every thread, and the heat, as they are now.");
            p.groups.push_back(doctor);
            return p;
        }

        // ── MIDI and control ────────────────────────────────────────────────────────────────
        void clockGroup(Page &p, const World &w)
        {
            const Service &c = w.clock;
            if (absent(p, c, "clock", "The clock", "clock")) return;
            const svc::State &s = c.state;
            Group g{"clock", "Clock", {}};
            const bool midi = s.text("source") == "midi";
            g.rows.push_back(keyRow(Kind::Choice, c, "clock", "source", "source", "Tempo comes from", !midi ? "" : s.flag("midi_locked") ? "Following MIDI clock." : "Waiting for MIDI clock.",
                                    {{"internal", "This device"}, {"midi", "MIDI in"}}));
            Row bpm = keyRow(Kind::Stepper, c, "clock", "bpm", "bpm", "Tempo", midi ? "It follows the incoming clock." : "Beats per minute.");
            if (midi) bpm.enabled = false;
            g.rows.push_back(bpm);
            g.rows.push_back(button("tap", "Tap the tempo", "Two taps or more, in time.", "Tap", "clock", "tap"));
            if (midi) g.rows.back().enabled = false;
            // The service takes any bar of 1 to 32 beats and publishes no list; these are the usual ones.
            Row sig = keyRow(Kind::Chips, c, "clock", "signature", "signature", "Signature", "");
            for (const char *v : {"2/4", "3/4", "4/4", "5/4", "6/8", "7/8", "12/8"}) offer(sig, v, v);
            offer(sig, sig.current, sig.current);
            g.rows.push_back(sig);
            g.rows.push_back(button("transport", s.flag("playing") ? "Playing" : "Stopped", "Every app that follows the clock starts and stops with it.", s.flag("playing") ? "Stop" : "Play", "clock",
                                    s.flag("playing") ? "stop" : "play"));
            p.groups.push_back(g);
        }

        Page midiPage(const World &w)
        {
            Page p{"midi", "MIDI and control", "Keyboards, controllers and the clock they follow.", {}};
            const Service &c = w.control;
            if (!absent(p, c, "control", "The MIDI service", "midi"))
            {
                const svc::State &s = c.state;
                const std::vector<svc::Record> ports = s.rows("ports");
                Group dev{"devices", "Devices", {}};
                Row from = plain("link.from", "From"), to = plain("link.to", "To");
                from.kind = to.kind = Kind::Chips;
                from.to = to.to = "app";
                from.line = "link from {}";
                to.line = "link to {}";
                from.current = w.linkFrom;
                to.current = w.linkTo;
                Group out{"clockout", "Send MIDI clock to", {}}, in{"clockin", "Take MIDI clock from", {}};
                const std::vector<std::string> sending = split(s.text("clock_out"), ',');
                for (const svc::Record &r : ports)
                {
                    const std::string name = r.text("name"), way = r.text("direction");
                    dev.rows.push_back(plain("port." + name, name, way == "both" ? "Gives and takes MIDI" : way == "in" ? "Gives MIDI" : "Takes MIDI", "Connected", way == "out" ? "midi" : "keys"));
                    if (way != "out")
                    {
                        from.options.push_back({name, name});
                        in.rows.push_back(radio("clockin." + name, name, "", "", name == s.text("clock_in"), "control", "clock in set " + svc::quoteValue(name)));
                    }
                    if (way != "in")
                    {
                        to.options.push_back({name, name});
                        out.rows.push_back(toggle("clockout." + name, name, "", std::find(sending.begin(), sending.end(), name) != sending.end(), "control",
                                                  "clock out add " + svc::quoteValue(name), "clock out remove " + svc::quoteValue(name)));
                    }
                }
                if (dev.rows.empty()) dev.rows.push_back(plain("port.none", "No MIDI device", "Plug one in: it appears here.", "", "keys"));
                dev.rows.push_back(missing(Kind::Switch, "osc", "OSC", "synos-control does not speak OSC yet.", "net"));
                dev.rows.push_back(plain("btmidi", "Bluetooth MIDI", "Pair it in Network. It then appears here, when the system's BlueZ was built with MIDI.", "", "bluetooth"));
                p.groups.push_back(dev);

                Group links{"routes", "Connections", {}};
                for (const svc::Record &r : s.rows("routes"))
                {
                    const std::string a = r.text("from"), b = r.text("to"), id = "route." + a + " > " + b, title = a + " to " + b;
                    const std::string sub = !r.flag("active") ? (r.text("reason").empty() ? "Not connected now." : r.text("reason")) : r.flag("mine") ? "" : "Made by another program.";
                    if (r.flag("mine")) links.rows.push_back(button(id, title, sub, "Remove", "control", "route remove " + svc::quoteValue(a) + " " + svc::quoteValue(b)));
                    else links.rows.push_back(plain(id, title, sub, "Connected"));
                }
                if (!from.options.empty() && !to.options.empty())
                {
                    links.rows.push_back(from);
                    links.rows.push_back(to);
                    Row add = button("link.add", "New connection", "", "Connect", "control", "route add " + svc::quoteValue(w.linkFrom) + " " + svc::quoteValue(w.linkTo));
                    add.enabled = !w.linkFrom.empty() && !w.linkTo.empty();
                    add.sub = add.enabled ? w.linkFrom + " to " + w.linkTo : "Choose where it comes from and where it goes.";
                    links.rows.push_back(add);
                }
                if (links.rows.empty()) links.rows.push_back(plain("route.none", "Nothing to connect", "It takes a device that gives MIDI and one that takes it."));
                p.groups.push_back(links);

                if (!out.rows.empty()) p.groups.push_back(out);
                if (!in.rows.empty())
                {
                    in.rows.insert(in.rows.begin(), radio("clockin", "None", "", "", s.text("clock_in").empty(), "control", "clock in clear"));
                    // Why nothing comes, when a port was chosen and nothing does.
                    if (!s.text("clock_in").empty() && !s.text("clock_in_reason").empty())
                        for (Row &r : in.rows)
                            if (r.on) r.sub = s.text("clock_in_reason");
                    p.groups.push_back(in);
                }
            }
            clockGroup(p, w);
            return p;
        }

        // ── one MIDI device: what it is doing now, and what it is joined to ─────────────────
        svc::Record openPort(const World &w)
        {
            const std::vector<svc::Record> ports = w.control.state.rows("ports");
            for (const svc::Record &r : ports) if (r.text("name") == w.midiPort) return r;
            for (const svc::Record &r : ports) if (r.text("direction") != "out") return r;
            return ports.empty() ? svc::Record{} : ports[0];
        }

        Page devicesPage(const World &w)
        {
            Page p{"devices", "MIDI devices", "Which key is down and where every wheel, knob and pedal stands.", {}};
            const Service &c = w.control;
            if (absent(p, c, "control", "The MIDI service", "midi")) return p;
            const svc::State &s = c.state;
            const std::vector<svc::Record> ports = s.rows("ports");
            const svc::Record open = openPort(w);
            const std::string name = open.text("name"), way = open.text("direction"), q = svc::quoteValue(name);
            Group list{"list", "Devices", {}};
            for (const svc::Record &r : ports)
            {
                const std::string n = r.text("name"), d = r.text("direction");
                list.rows.push_back(radio("dev." + n, n, d == "both" ? "Gives and takes MIDI" : d == "in" ? "Gives MIDI" : "Takes MIDI", d == "out" ? "midi" : "keys", n == name, "app", "midi device " + svc::quoteValue(n)));
            }
            if (ports.empty())
            {
                list.rows.push_back(plain("dev.none", "No MIDI device", "Plug one in: it appears here.", "", "keys"));
                p.groups.push_back(list);
                return p;
            }
            p.groups.push_back(list);

            if (way != "out")
            {
                Row keys = plain("keys", "No key is down");
                keys.kind = Kind::Keys;
                std::string down;
                for (const svc::Record &r : s.rows("playing"))
                {
                    if (r.text("port") != name) continue;
                    keys.notes.push_back({(int)r.number("note"), (int)r.number("velocity")});
                    down += (down.empty() ? "" : "  ") + r.text("name");
                }
                if (!keys.notes.empty())
                {
                    keys.title = down;
                    keys.value = keys.notes.size() == 1 ? "velocity " + std::to_string(keys.notes[0].second) : count((long)keys.notes.size(), "key", "keys");
                }
                p.groups.push_back({"playing", "Playing now", {keys}});

                Group moved{"controls", "Controls", {}};
                std::set<int> channels;
                for (const svc::Record &r : s.rows("controls")) if (r.text("port") == name) channels.insert((int)r.number("channel"));
                for (const svc::Record &r : s.rows("controls"))
                {
                    if (r.text("port") != name) continue;
                    const std::string type = r.text("type"), channel = r.text("channel"), number = r.text("number"), called = r.text("name");
                    // The number stands beside a name; "Controller 21" says it already. The channel only when there are two.
                    std::string title = called + (type == "cc" && called.compare(0, 10, "Controller") != 0 ? " \xC2\xB7 CC " + number : "") + (channels.size() > 1 ? " \xC2\xB7 channel " + channel : "");
                    Row b = plain("ctl." + channel + "." + type + "." + number, title, "", r.text("value"));
                    b.kind = Kind::Bar;
                    b.mono = b.lively = true;
                    b.centred = type == "bend";
                    b.number = (r.number("value") - r.number("min")) / std::max(1.0, r.number("max") - r.number("min"));
                    moved.rows.push_back(b);
                }
                if (moved.rows.empty()) moved.rows.push_back(plain("ctl.none", "Nothing was moved yet", "Move a wheel, a knob or a pedal: it appears here with its value."));
                p.groups.push_back(moved);
            }

            Group use{"use", name, {}};
            const std::vector<svc::Record> routes = s.rows("routes");
            for (const svc::Record &r : ports)
            {
                const std::string other = r.text("name"), o = svc::quoteValue(other);
                if (way == "out" || r.text("direction") == "in" || other == name) continue;
                bool on = false, mine = true;
                for (const svc::Record &x : routes) if (x.text("from") == name && x.text("to") == other) { on = true; mine = x.flag("mine"); }
                Row t = toggle("to." + other, "Plays " + other, mine ? "" : "Connected by another program.", on, "control", "route add " + q + " " + o, "route remove " + q + " " + o);
                t.enabled = mine;
                use.rows.push_back(t);
            }
            if (way != "in")
            {
                const std::vector<std::string> sending = split(s.text("clock_out"), ',');
                use.rows.push_back(toggle("clockto", "Gets MIDI clock", "The tempo of synos.", std::find(sending.begin(), sending.end(), name) != sending.end(), "control", "clock out add " + q, "clock out remove " + q));
            }
            if (way != "out") use.rows.push_back(toggle("clockfrom", "Gives MIDI clock", "synos follows it when the tempo comes from MIDI in.", s.text("clock_in") == name, "control", "clock in set " + q, "clock in clear"));
            if (way != "in") use.rows.push_back(button("test", "Test note", "Plays C4 for a third of a second.", "Play", "control", "send note " + q + " 60 length=300"));
            p.groups.push_back(use);
            return p;
        }

        // ── the shell's own settings ────────────────────────────────────────────────────────
        std::string shellValue(const World &w, const std::string &key, const std::string &otherwise)
        {
            const auto i = w.shell.find(key);
            return i == w.shell.end() ? otherwise : i->second;
        }
        bool shellFlag(const World &w, const std::string &key, bool otherwise) { return shellValue(w, key, otherwise ? "true" : "false") == "true"; }

        Page displayPage(const World &w)
        {
            Page p{"display", "Display", "", {}};
            Row b = plain("brightness", "Brightness", "A dim drawn over the picture. The panel's own light is not driven yet.");
            b.kind = Kind::Slider;
            b.icon = "brightness";
            b.min = 0.05;  // the shell refuses a black screen
            b.decimals = 2;
            b.number = std::atof(shellValue(w, "brightness", "1").c_str());
            b.value = num(b.number * 100, 0) + " %";
            b.mono = true;
            b.to = "shell";
            b.line = "set brightness={}";
            Row a = plain("accent", "Accent colour");
            a.kind = Kind::Swatches;
            a.current = shellValue(w, "accent", "");
            a.to = "shell";
            a.line = "set accent={}";
            Row z = plain("scale", "Size of everything");
            z.kind = Kind::Choice;
            z.to = "shell";
            z.line = "set scale={}";
            z.options = {{"0.85", "Small"}, {"1", "Default"}, {"1.15", "Large"}, {"1.3", "Larger"}};
            const double scale = std::atof(shellValue(w, "scale", "1").c_str());
            for (const Option &o : z.options)
                if (std::fabs(std::atof(o.value.c_str()) - scale) < 0.005) z.current = o.value;
            if (z.current.empty()) z.sub = "Set to " + num(scale, 2) + " from elsewhere.";
            // Which screen synos covers, and whether it starts by itself: the shell carries both out.
            // The shell tells its displays as "index:name widthxheight|…" in the setting `displays`.
            Row d = plain("screen", "Screen synos covers", "Full screen on this one. It moves at once, and starts there next time.");
            d.kind = Kind::Choice;
            d.to = "shell";
            d.line = "set display={}";
            d.options = {{"auto", "First"}};
            const std::string found = shellValue(w, "displays", ""), wanted = shellValue(w, "display", "auto");
            for (size_t i = 0; i < found.size();)
            {
                const size_t bar = std::min(found.find('|', i), found.size());
                const std::string one = found.substr(i, bar - i);
                i = bar + 1;
                const size_t colon = one.find(':'), space = one.rfind(' ');
                if (colon == std::string::npos || space == std::string::npos || space <= colon) continue;
                const std::string index = one.substr(0, colon), name = one.substr(colon + 1, space - colon - 1);
                // A name is kept, since it stays true when a cable moves; two screens of one name go by number.
                const bool twice = found.find(":" + name + " ") != found.rfind(":" + name + " ") ||
                                   name.find_first_not_of("0123456789") == std::string::npos;  // a name of digits would read as a number
                d.options.push_back({twice ? index : name, name + " \xC2\xB7 " + one.substr(space + 1)});
            }
            for (const Option &o : d.options)
                if (o.value == wanted) d.current = o.value;
            if (found.empty()) d.sub = "The shell has not told which screens there are.";
            else if (d.current.empty()) d.sub = "Set to \"" + wanted + "\", which is not connected. The first screen is used until it is.";
            Row s = toggle("autostart", "Start when I log in",
                           "Full screen, on the screen above, when this user logs in to a desktop. A board with no desktop uses synos-setup kiosk.",
                           shellFlag(w, "autostart", false), "shell", "set autostart={}");
            p.groups.push_back({"screen", "Screen", {d, s}});
            p.groups.push_back({"display", "", {b, a, z, toggle("motion", "Reduce motion", "Things fade. Nothing travels.", shellFlag(w, "reduced-motion", false), "shell", "set reduced-motion={}"),
                                                missing(Kind::Value, "rotation", "Rotation", "The shell cannot turn the picture yet."),
                                                missing(Kind::Value, "sleep", "Sleep after", "The screen never sleeps yet.")}});
            return p;
        }

        /** The second, small button of a row, which takes something away after a question. */
        void removes(Row &r, const std::string &line, const std::string &title, const std::string &body, const std::string &ok)
        {
            r.moreLine = line;
            r.moreTitle = title;
            r.moreBody = body;
            r.moreOk = ok;
        }

        void wifiGroup(Page &p, const svc::State &s)
        {
            Group g{"wifi", "Wi-Fi", {}};
            if (!s.flag("wifi_available"))
            {
                g.rows.push_back(missing(Kind::Switch, "wifi", "Wi-Fi", s.text("wifi_reason"), "wifi"));
                p.groups.push_back(g);
                return;
            }
            const bool on = s.flag("wifi");
            Row sw = toggle("wifi", "Wi-Fi", !on ? "Off" : s.text("wifi_network").empty() ? "Not connected" : "Connected to " + s.text("wifi_network") + (s.text("wifi_address").empty() ? "" : " \xC2\xB7 " + s.text("wifi_address")), on, "net", "wifi {}");
            sw.icon = "wifi";
            sw.asks = true;
            g.rows.push_back(sw);
            for (const svc::Record &r : s.rows("network"))
            {
                if (!on) break;
                const std::string name = r.text("name"), q = svc::quoteValue(name), how = r.text("security"), doing = r.text("doing");
                const bool here = r.flag("connected"), saved = r.flag("saved");
                std::string sub = here ? "Connected" : saved ? "Known" : how == "none" ? "Open to everybody" : how == "enterprise" ? "Wants a user name" : "Wants a password";
                sub += " \xC2\xB7 " + r.text("signal") + " signal";
                Row n = button("net." + name, name, sub, here ? "Disconnect" : "Connect", "net", here ? "wifi disconnect" : "wifi connect " + q);
                n.icon = "wifi";
                if (how == "enterprise" && !saved)
                {
                    n.enabled = false;
                    n.sub = "It wants a user name and certificates. synos cannot set that up yet.";
                }
                else if (!here && how == "password" && (!saved || r.flag("retry")))
                {
                    n.typed = n.secret = true;
                    n.hint = "Password";
                    n.line = "wifi connect " + q + " password={}";
                }
                if (saved) removes(n, "wifi forget " + q, "Forget " + name + "?", here ? "This device disconnects, and asks for the password next time." : "This device asks for the password next time.", "Forget");
                if (!r.text("error").empty()) n.error = r.text("error");
                if (!doing.empty())
                {
                    n.error.clear();
                    n.enabled = false;
                    n.sub = doing == "connecting" ? "Connecting\xE2\x80\xA6" : doing == "forgetting" ? "Forgetting\xE2\x80\xA6" : "Disconnecting\xE2\x80\xA6";
                }
                g.rows.push_back(n);
            }
            if (on)
            {
                const bool looking = s.flag("wifi_scanning");
                Row again = button("wifi.scan", looking ? "Looking for networks\xE2\x80\xA6" : "Look for networks", "", "Look", "net", "wifi scan");
                if (looking) { again.enabled = false; again.sub = "This takes a few seconds."; }
                g.rows.push_back(again);
            }
            p.groups.push_back(g);
        }
        void hiddenRows(Page &p, const World &w)
        {
            if (!w.net.state.flag("wifi")) return;
            Row name = typed("hidden", "A network that hides its name", "", w.hiddenNetwork, "Its name, exactly", "app", "hidden name {}");
            name.value = "Add";
            Group g{"hidden", "", {name}};
            if (!w.hiddenNetwork.empty())
            {
                Row pass = typed("hidden.password", "Password of " + w.hiddenNetwork, "Leave it empty when it has none.", "", "Password", "net", "wifi join " + svc::quoteValue(w.hiddenNetwork) + " password={}");
                pass.secret = true;
                pass.value = "Connect";
                g.rows.push_back(pass);
            }
            p.groups.push_back(g);
        }

        void bluetoothGroup(Page &p, const svc::State &s)
        {
            Group g{"bluetooth", "Bluetooth", {}};
            if (!s.flag("bluetooth_available"))
            {
                g.rows.push_back(missing(Kind::Switch, "bluetooth", "Bluetooth", s.text("bluetooth_reason"), "bluetooth"));
                p.groups.push_back(g);
                return;
            }
            const bool on = s.flag("bluetooth");
            Row sw = toggle("bluetooth", "Bluetooth", on ? "On" : "Off", on, "net", "bluetooth {}");
            sw.icon = "bluetooth";
            sw.asks = true;
            g.rows.push_back(sw);
            for (const svc::Record &r : s.rows("device"))
            {
                if (!on) break;
                const std::string id = r.text("id"), name = r.text("name"), kind = r.text("kind"), doing = r.text("doing");
                const bool here = r.flag("connected"), paired = r.flag("paired");
                Row d = button("bt." + id, name, (kind.empty() ? "" : kind + " \xC2\xB7 ") + (here ? "Connected" : paired ? "Paired" : "Not paired"), here ? "Disconnect" : paired ? "Connect" : "Pair", "net",
                               std::string("bluetooth ") + (here ? "disconnect " : paired ? "connect " : "pair ") + id);
                d.icon = kind == "Audio" ? "speaker" : kind == "MIDI" ? "keys" : "bluetooth";
                if (paired) removes(d, "bluetooth remove " + id, "Remove " + name + "?", "It has to be paired again before it can connect.", "Remove");
                d.error = r.text("error");
                if (!doing.empty())
                {
                    d.error.clear();
                    d.enabled = false;
                    d.sub = doing == "pairing" ? "Pairing\xE2\x80\xA6" : doing == "connecting" ? "Connecting\xE2\x80\xA6" : doing == "removing" ? "Removing\xE2\x80\xA6" : "Disconnecting\xE2\x80\xA6";
                }
                g.rows.push_back(d);
                if (s.text("pairing") != id) continue;
                // What the device asks stands right under it.
                const std::string ask = s.text("pairing_kind"), code = s.text("pairing_code");
                Row c = plain("pair.code", ask == "show" ? "Type this on " + name : "Does " + name + " show this?", ask == "show" ? "Then press Enter on it." : "", code);
                c.mono = true;
                if (ask != "type") g.rows.push_back(c);
                if (ask == "confirm") g.rows.push_back(button("pair.yes", "It is the same", "", "Pair", "net", "bluetooth answer on"));
                if (ask == "type")
                {
                    Row t = typed("pair.type", "Type what " + name + " shows", "", "", "Code", "net", "bluetooth answer on code={}");
                    t.value = "Type";
                    g.rows.push_back(t);
                }
                g.rows.push_back(button("pair.no", ask == "confirm" ? "It is not the same" : "Do not pair", "", "Cancel", "net", "bluetooth answer off"));
            }
            if (on)
            {
                const bool looking = s.flag("bluetooth_scanning");
                g.rows.push_back(button("bt.scan", looking ? "Looking for devices\xE2\x80\xA6" : "Look for devices", looking ? "Put the device in pairing mode." : "Headphones, keyboards, controllers.", looking ? "Stop" : "Look", "net",
                                        looking ? "bluetooth scan off" : "bluetooth scan on"));
            }
            p.groups.push_back(g);
        }

        Page networkPage(const World &w)
        {
            Page p{"network", "Network", "", {}};
            if (!absent(p, w.net, "net", "The network service", "net"))
            {
                wifiGroup(p, w.net.state);
                hiddenRows(p, w);
                bluetoothGroup(p, w.net.state);
            }
            else if (w.net.running)
            {
                // Neither radio: two reasons say more than one.
                p.groups.clear();
                wifiGroup(p, w.net.state);
                bluetoothGroup(p, w.net.state);
            }
            const std::string name = shellValue(w, "device-name", "synos");
            Group nets{"interfaces", "This machine", {}};
            nets.rows.push_back(typed("devicename", "Device name", name, name, "synos", "shell", "set device-name={}"));
            for (const Facts::Net &n : w.facts.nets)
                nets.rows.push_back(plain("if." + n.name, n.name, std::string(n.wireless ? "Wireless" : "Cable") + (n.mbit > 0 ? " \xC2\xB7 " + (n.mbit >= 1000 ? num(n.mbit / 1000.0, n.mbit % 1000 ? 1 : 0) + " Gbit/s" : std::to_string(n.mbit) + " Mbit/s") : ""),
                                          n.state == "up" ? "Connected" : "Not connected", n.wireless ? "wifi" : "net"));
            if (w.facts.nets.empty()) nets.rows.push_back(plain("if.none", "No network device", ""));
            p.groups.push_back(nets);
            p.groups.push_back({"remote", "Remote", {missing(Kind::Switch, "ssh", "Remote shell (SSH)", "Settings may not start or stop system services. The machine's own ssh is used as it is.", "terminal")}});
            return p;
        }

        Page storagePage(const World &w)
        {
            Page p{"storage", "Storage", "", {}};
            Row bar = plain("disk", "This device" + (w.facts.diskGb > 0 ? " \xC2\xB7 " + num(w.facts.diskGb, 0) + " GB" : ""), num(w.facts.diskFreeGb, 0) + " GB free");
            bar.kind = Kind::Bar;
            bar.number = w.facts.diskGb > 0 ? 1.0 - w.facts.diskFreeGb / w.facts.diskGb : 0.0;
            p.groups.push_back({"disk", "", {bar}});
            const Service &v = w.video;
            if (absent(p, v, "video", "The video service", "cam")) return p;
            const svc::State &s = v.state;
            Group g{"takes", "Recordings", {}};
            g.rows.push_back(typed("storage", "Record to", s.text("takes_path"), s.text("storage"), "Empty: the folder Videos/synos", "video", "set storage={}"));
            const double left = s.number("time_left_s");
            g.rows.push_back(statRow("takes.stats", {{num(s.number("disk_free_gb"), 0) + " GB", "free there"},
                                                     {left >= 5400 ? num(left / 3600.0, 1) + " h" : num(left / 60.0, 0) + " min", "recording time left"},
                                                     {num(s.number("data_rate_mb"), 0) + " MB/s", "at this format"},
                                                     {s.number("disk_speed_mb") > 0 ? num(s.number("disk_speed_mb"), 0) + " MB/s" : "\xE2\x80\x94", "write speed"}}));
            g.rows.push_back(button("disktest", "Measure the write speed", "Writes a test file there and removes it.", "Measure", "video", "disk test"));
            p.groups.push_back(g);
            return p;
        }

        Page appsPage(const World &w)
        {
            Page p{"apps", "Apps", "", {}};
            Group g{"apps", "Installed", {}};
            for (const InstalledApp &a : w.apps) g.rows.push_back(plain("app." + a.id, a.name, std::string(a.system ? "system" : "app") + " \xC2\xB7 " + a.version, a.id, "apps"));
            if (g.rows.empty()) g.rows.push_back(plain("app.none", "The list is not known", "The shell has no control socket, so it cannot be asked.", "", "apps"));
            p.groups.push_back(g);
            Row install = missing(Kind::Button, "install", "Install from a file", "Files, which picks the package, is not built yet. In a shell: synos-pm install <file.synos>");
            install.value = "Install";
            p.groups.push_back({"install", "", {install}});
            return p;
        }

        // ── Agent ───────────────────────────────────────────────────────────────────────────
        Page agentPage(const World &w)
        {
            Page p{"agent", "Agent", "An agent can run this device through its built-in MCP server. It can do what the screen can do, and nothing more.", {}};
            Row now = plain("attached", w.agents < 0 ? "Attached agents are not known" : w.agents == 0 ? "No agent is attached" : count(w.agents, "agent is attached", "agents are attached"),
                            w.agents < 0 ? "The shell has no control socket, so it cannot be asked." : "Each one that runs synos-cc mcp counts while it is connected.", w.agents > 0 ? std::to_string(w.agents) : "", "agent");
            now.mono = true;
            Row live = plain("readonly", "In Live mode", "It can look and measure, and change nothing.", w.live ? "Read only now" : "Read only");
            p.groups.push_back({"agents", "", {now, live}});
            p.groups.push_back({"limits", "Limits", {missing(Kind::Switch, "allow", "Let an agent use this device", "There is no switch yet: whoever may run synos-cc on this device may connect."),
                                                     missing(Kind::Switch, "askfirst", "Ask on screen first", "Not built yet: only Live mode and the limit of 30 changes a second hold an agent back."),
                                                     missing(Kind::Switch, "pair", "Paired computers", "Not built yet: over the network an agent comes through ssh, with a key.")}});
            Group log{"log", "What agents did last", {}};
            Row lines = plain("log", "");
            lines.kind = Kind::Code;
            lines.lines = w.agentLog;
            if (w.agentLog.empty()) log.rows.push_back(plain("log.none", "Nothing yet", "Every line an agent sends that changes something is kept here."));
            else log.rows.push_back(lines);
            p.groups.push_back(log);
            Row here = plain("connect.here", "Claude Code, on this device");
            Row there = plain("connect.ssh", "Any client, from another computer over ssh");
            here.kind = there.kind = Kind::Code;
            here.lines = connectOnDevice();
            there.lines = connectOverSsh();
            p.groups.push_back({"connect", "How to connect one", {here, there, text("connect.note", "Log in as the user the shell runs as, with a key: there is nobody to type a password.")}});
            return p;
        }

        Page systemPage(const World &w)
        {
            Page p{"system", "System", "", {}};
            const Facts &f = w.facts;
            p.groups.push_back({"about", "About", {plain("synos", "synos", "Version 0.1 \xC2\xB7 by arstro"),
                                                   plain("board", "Board", (f.board.empty() ? "Not known" : f.board) + (f.memoryGb > 0 ? " \xC2\xB7 " + num(f.memoryGb, 0) + " GB" : "")),
                                                   plain("kernel", "Kernel", f.kernel.empty() ? "Not known" : "Linux " + f.kernel),
                                                   missing(Kind::Button, "update", "Update", "There is no update server yet.")}});
            p.groups.back().rows.back().value = "Check";
            p.groups.push_back({"time", "Time and notifications", {toggle("clock24", "24-hour clock", "13:00 instead of 1:00 pm", shellFlag(w, "clock24", true), "shell", "set clock24={}"),
                                                                   toggle("dnd", "Do not disturb", "Notifications arrive silently.", shellFlag(w, "dnd", false), "shell", "set dnd={}")}});
            p.groups.push_back({"developer", "Developer", {missing(Kind::Switch, "devmode", "Developer mode", "Not built yet.")}});
            Row lock = button("lock", "Lock the screen", "", "Lock", "shell", "lock");
            Row off = missing(Kind::Button, "power", "Restart and shut down", "Settings may not switch the machine off yet.");
            off.value = "Shut down";
            p.groups.push_back({"power", "Power", {lock, off}});
            return p;
        }

        const struct { PageInfo info; Page (*make)(const World &); } kPages[] = {
            {{"audio", "Audio", "speaker", "audio"}, audioPage},
            {{"video", "Video", "cam", "video"}, videoPage},
            {{"live", "Live and real time", "live", "guard"}, livePage},
            {{"midi", "MIDI and control", "midi", "control clock"}, midiPage},
            {{"devices", "MIDI devices", "keys", "control"}, devicesPage},
            {{"display", "Display", "display", ""}, displayPage},
            {{"network", "Network", "net", "net"}, networkPage},
            {{"storage", "Storage", "disk", "video"}, storagePage},
            {{"apps", "Apps", "apps", "shell"}, appsPage},
            {{"agent", "Agent", "agent", "shell"}, agentPage},
            {{"system", "System", "info", ""}, systemPage},
        };
    }

    const std::vector<PageInfo> &pageList()
    {
        static const std::vector<PageInfo> all = [] {
            std::vector<PageInfo> v;
            for (const auto &p : kPages) v.push_back(p.info);
            return v;
        }();
        return all;
    }

    std::string pageNamed(const std::string &name)
    {
        for (const PageInfo &p : pageList())
            if (name == p.id) return p.id;
        static const Labels others{{"sound", "audio"}, {"camera", "video"}, {"performance", "live"}, {"guard", "live"}, {"control", "midi"}, {"clock", "midi"}, {"keyboard", "devices"}, {"wifi", "network"}, {"bluetooth", "network"}, {"about", "system"}};
        const auto i = others.find(name);
        return i == others.end() ? "" : i->second;
    }

    std::string watchedPort(const World &w)
    {
        const svc::Record r = w.control.running ? openPort(w) : svc::Record{};
        return r.text("direction") == "out" ? "" : r.text("name");
    }

    Page makePage(const std::string &id, const World &w)
    {
        for (const auto &p : kPages)
            if (id == p.info.id) return p.make(w);
        return {};
    }

    std::vector<std::string> agentLogLines(const std::string &logText, size_t count)
    {
        std::vector<std::string> out;
        std::istringstream in(logText);
        std::string l;
        while (std::getline(in, l))
        {
            // 2026-12-28T13:05:09+0700 agent.command service=audio line="set quantum=128" result=ok
            const size_t space = l.find(' '), t = l.find('T');
            svc::Record r;
            if (space == std::string::npos || t == std::string::npos || t + 9 > space || !svc::parseRecord(l.substr(space + 1), r) || r.name.compare(0, 6, "agent.") != 0) continue;
            out.push_back(l.substr(t + 1, 8) + "  " + r.text("service") + " " + r.text("line") + (r.text("result") == "ok" ? "" : "  \xE2\x86\x92 " + r.text("result")));
        }
        if (out.size() > count) out.erase(out.begin(), out.end() - (long)count);
        return out;
    }

    const std::vector<std::string> &connectOnDevice()
    {
        static const std::vector<std::string> l{"claude mcp add synos -- synos-cc mcp"};
        return l;
    }
    const std::vector<std::string> &connectOverSsh()
    {
        static const std::vector<std::string> l{"{ \"mcpServers\": { \"synos\": { \"command\": \"ssh\", \"args\": [\"-T\", \"me@device\", \"synos-cc\", \"mcp\"] } } }"};
        return l;
    }
}
}
