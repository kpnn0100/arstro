#include "Services.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace arstro
{
namespace shell
{
    namespace
    {
        std::string num(double v)
        {
            char b[32];
            std::snprintf(b, sizeof b, "%.6g", v);
            return b;
        }
        std::string pair(const char *key, const std::string &value) { return std::string(" ") + key + "=" + quoteValue(value); }
    }

    ServiceLink::ServiceLink(const std::string &dir, Run run) : mRun(std::move(run))
    {
        for (const char *name : {"audio", "video", "clock", "guard", "net"})
        {
            auto l = std::make_unique<Link>();
            l->name = name;
            l->client = std::make_unique<svc::Client>(name, dir + "/" + name + ".sock");
            Link *p = l.get();
            l->client->watch([this, p](const svc::Event &e) {
                p->stale = true;
                // Headphones and keyboards without a cable: the kernel shows no sound card for them.
                if (e.name == "bluetooth.connected") arrived(e.text("name") + " connected", e.text("kind").empty() ? "Bluetooth" : e.text("kind") + " over Bluetooth");
            });
            mLinks.push_back(std::move(l));
        }
    }

    ServiceLink::Link *ServiceLink::link(const std::string &name)
    {
        for (auto &l : mLinks)
            if (l->name == name) return l.get();
        return nullptr;
    }

    void ServiceLink::report(Link &l, const std::string &fields)
    {
        if (fields == l.said) return;
        l.said = fields;
        mRun("service report service=" + l.name + fields);
    }

    void ServiceLink::read(Link &l, const svc::State &s, double nowMs)
    {
        // `--full`: a position or a recording's length is a transient field, which a plain state leaves out.
        // Only what is there is passed on: a service that has no `reason`, or an older one that
        // lacks a key, is not an error.
        std::string f = " running=true";
        // One value the model will not take would cost the whole report, so a figure must be one.
        const auto figure = [&](const char *key, const char *from) {
            const std::string v = s.text(from);
            char *end = nullptr;
            if (v.empty() || (std::strtod(v.c_str(), &end), *end)) return false;
            f += pair(key, v);
            return true;
        };
        if (s.has("available")) f += std::string(" available=") + (s.flag("available") ? "true" : "false");
        f += pair("reason", s.text("reason"));
        if (l.name == "audio")
        {
            // `rate` and `quantum` are what was asked for, perhaps "auto"; `_now` is what is in force.
            for (const char *k : {"rate", "quantum"}) figure(k, (std::string(k) + "_now").c_str()) || figure(k, k);
            for (const char *k : {"latency_ms", "xruns"}) figure(k, k);
            // People know a sound card by its description; the name is PipeWire's.
            mOutput = s.text("output");
            std::string shown = mOutput;
            for (const char *list : {"nodes", "node", "devices", "device"})
                for (const svc::Record &r : s.rows(list))
                    if ((r.text("name") == mOutput || r.text("id") == mOutput) && !mOutput.empty())
                        for (const char *k : {"description", "desc", "label"})
                            if (shown == mOutput && !r.text(k).empty()) shown = r.text(k);
            f += pair("output", shown);
        }
        else if (l.name == "video")
        {
            for (const char *k : {"width", "height", "fps", "elapsed_s"}) figure(k, k);
            if (s.has("recording")) f += std::string(" recording=") + (s.flag("recording") ? "true" : "false");
            const std::string source = s.text("source");
            std::string shown = source;
            for (const char *list : {"sources", "source"})
                for (const svc::Record &r : s.rows(list))
                    if ((r.text("id") == source || r.text("name") == source) && !source.empty())
                        for (const char *k : {"label", "description", "name"})
                            if (shown == source && !r.text(k).empty()) shown = r.text(k);
            f += pair("source", shown);
            // A cable with a picture in it, or a camera: the kernel shows no new device for the first.
            std::map<std::string, std::string> now;
            for (const svc::Record &r : s.rows("sources"))
                if (r.text("kind") == "hdmi" && r.text("reason").empty()) now[r.text("id")] = r.text("name");
            if (!s.rows("sources").empty())
            {
                for (const auto &n : now)
                    if (mSignalsKnown && !mSignals.count(n.first)) arrived((n.second.empty() ? std::string("HDMI input") : n.second) + " connected", "Video");
                mSignals = now;
                mSignalsKnown = true;
            }
        }
        else if (l.name == "clock")
        {
            figure("bpm", "bpm");
            if (s.has("signature")) f += pair("signature", s.text("signature"));
            mPlaying = s.flag("playing");
            f += std::string(" playing=") + (mPlaying ? "true" : "false");
            mBeat.atMs = nowMs;
            mBeat.bar = (int)s.number("bar", 1);
            mBeat.beat = (int)s.number("beat", 1);
            mBeat.quarters = s.number("beats_total", 0);
            // Without the exact position a beat cannot be carried forward, only read again.
            mBeat.bpm = s.has("beats_total") ? s.number("bpm") : 0.0;
            if (s.has("signature")) mBeat.signature = s.text("signature");
            mBar = mBeatNo = 0;  // say the position again
        }
        else if (l.name == "net")
        {
            f += pair("wifi", s.text("wifi_network"));
            std::string devices;
            for (const svc::Record &r : s.rows("device"))
                if (r.flag("connected")) devices += (devices.empty() ? "" : ", ") + r.text("name");
            f += pair("bluetooth", devices);
            // The switches in the quick panel show the radios as they are, whoever switched them.
            for (const char *key : {"wifi", "bluetooth"})
            {
                Radio &r = mRadios[key];
                const bool on = s.flag(key) && s.flag(std::string(key) + "_available");
                // The shell has just asked for the other value: until it is there, the old one is no news.
                if (r.asked && on != r.on && nowMs - r.askedAt < 4000.0) continue;
                const bool changed = !r.known || on != r.on || r.asked;
                r.known = true;
                r.asked = false;
                r.on = on;
                if (changed) mRun(std::string("set ") + key + "=" + (on ? "true" : "false"));
            }
        }
        report(l, f);
    }

    void ServiceLink::arrived(const std::string &title, const std::string &body)
    {
        mRun("notify post title=" + quoteValue(title) + " body=" + quoteValue(body) + " show=true");
    }

    void ServiceLink::radio(const std::string &key, bool on)
    {
        Radio &r = mRadios[key];
        Link *n = link("net");
        if (!n || !n->client->connected() || !r.known || r.on == on) return;  // it is what synos-net said itself
        r.on = on;
        r.asked = true;
        r.askedAt = mNow;
        send("net", key + (on ? " on" : " off"));
    }

    void ServiceLink::ask(Link &l, double nowMs)
    {
        l.asked = true;
        l.stale = false;
        l.askedAt = nowMs;
        l.client->send("state --full", [this, &l](const svc::Result &r) {
            l.asked = false;
            if (r.ok) read(l, svc::State(r.lines), mNow);
        });
    }

    void ServiceLink::poll(const Model &m, double nowMs)
    {
        (void)m;
        mNow = nowMs;
        for (auto &p : mLinks)
        {
            Link &l = *p;
            l.client->poll();
            const bool up = l.client->connected();
            if (up && l.client->connections() != l.seen)
            {
                l.seen = l.client->connections();
                l.stale = true;
                l.asked = false;
                l.askedAt = -1e9;
                if (l.name == "guard") l.client->send(mLive ? "live on" : "live off");
            }
            if (!up && l.up)
            {
                l.said.clear();
                report(l, " running=false");
                if (l.name == "clock") mPlaying = false;
                if (l.name == "net") mRadios.clear();
                if (l.name == "video") mSignalsKnown = false;
            }
            l.up = up;
            // Soon after an event, and now and then without one, because a position or a recording's
            // length changes with no event. Never more than ten times a second.
            const double since = nowMs - l.askedAt;
            if (up && !l.asked && ((l.stale && since > 100.0) || since > 500.0)) ask(l, nowMs);
        }
        if (mPlaying)
        {
            int bar = 0, beat = 0;
            beatAt(mBeat, nowMs, bar, beat);
            if (bar != mBar || beat != mBeatNo)
            {
                mBar = bar;
                mBeatNo = beat;
                mRun("service report service=clock bar=" + std::to_string(bar) + " beat=" + std::to_string(beat));
            }
        }
        // A dragged slider makes sixty values a second; the service gets the newest, one at a time.
        Link &audio = *mLinks[0];
        if (mVolume >= 0.0 && !mVolumeBusy && audio.up && !mOutput.empty() && nowMs - mVolumeSentAt > 30.0)
        {
            const double v = mVolume;
            mVolume = -1.0;
            mVolumeBusy = true;
            mVolumeSentAt = nowMs;
            audio.client->send("volume " + quoteValue(mOutput) + " " + num(v), [this](const svc::Result &) { mVolumeBusy = false; });
        }
    }

    void ServiceLink::live(bool on)
    {
        mLive = on;
        if (Link *g = link("guard"))
            if (g->client->connected()) g->client->send(on ? "live on" : "live off");
    }

    void ServiceLink::send(const std::string &service, const std::string &line)
    {
        Link *l = link(service);
        if (!l) return;
        l->client->send(line, [this, service](const svc::Result &r) {
            if (!r.ok) mRun("toast show kind=error text=" + quoteValue("synos-" + service + ": " + r.error));
        });
        l->stale = true;
    }
}
}
