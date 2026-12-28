/* The real service on the fake graph, without a socket. */
#pragma once
#include "Audio.h"
#include "Check.h"
#include "FakeBackend.h"
#include "svc/Client.h"
#include <thread>

using namespace arstro;

struct Rig
{
    svc::Service svc{{"audio", "test", "A test."}};
    audio::FakeBackend *fake;
    std::unique_ptr<audio::Audio> audio;
    std::vector<std::string> events;

    explicit Rig(const std::string &root = "", const std::function<void(audio::FakeBackend &)> &before = {}, bool readOnly = false)
    {
        auto b = std::make_unique<audio::FakeBackend>();
        fake = b.get();
        fake->readOnly = readOnly;
        if (before) before(*fake);
        svc::Options o;
        o.root = root;
        o.once = root.empty();
        audio = std::make_unique<audio::Audio>(svc, o, std::move(b));
        svc.subscribe([this](const svc::Event &e) { events.push_back(svc::formatRecord(e)); });
        std::string error;
        if (!root.empty() && !svc.settingsFile(root + "/config/synos/audio.conf", error)) std::printf("settings: %s\n", error.c_str());
        CHECK(svc.start(error));
        CHECK_EQ(error, "");
    }
    ~Rig() { svc.finish(); }

    /** "" when it was obeyed. */
    std::string run(const std::string &line) { const svc::Result r = svc.run(line); return r.ok ? "" : r.error.empty() ? "(no reason)" : r.error; }
    std::string get(const std::string &key) { const svc::Result r = svc.run("get " + key); return r.ok && !r.lines.empty() ? svc::State(r.lines).text(key) : r.error; }
    std::vector<svc::Record> rows(const std::string &list) { return svc::State(svc.run("state --full").lines).rows(list); }
    /** The links as "a>b c>d", in the order of their ids. */
    std::string links()
    {
        std::string o;
        for (const auto &l : rows("links")) o += (o.empty() ? "" : " ") + l.text("from") + ">" + l.text("to");
        return o;
    }
    int saw(const std::string &prefix) const
    {
        int n = 0;
        for (const std::string &e : events) n += e.compare(0, prefix.size(), prefix) == 0;
        return n;
    }
    /** The last event that starts like this, or "". */
    std::string last(const std::string &prefix) const
    {
        for (size_t i = events.size(); i-- > 0;)
            if (events[i].compare(0, prefix.size(), prefix) == 0) return events[i];
        return "";
    }
    template <class F> bool until(F done, int ms = 5000)
    {
        for (const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms); !done();)
        {
            if (std::chrono::steady_clock::now() > end) return false;
            svc.step(20);
        }
        return true;
    }
};
