/*
 *  synos-echo — the example service of ../../README.md. It repeats what it is told, and shows one
 *  of each thing a service can declare. Copy it, then replace everything between the lines.
 */
#include "svc/Main.h"
#include <chrono>
#include <thread>

using namespace arstro::svc;

struct Echo
{
    Service &svc;
    std::vector<std::string> said;
    int tenths = 0;
    std::thread worker;
    bool waiting = false;   // touched on the service's thread only

    Echo(Service &s, const Options &) : svc(s)
    {
        // ── declare: no device, no file, no thread here ──────────────────────────────────────
        s.setting(integer("repeat").range(1, 5).def(1).help("How many times say answers."));
        s.setting(choice("mode", {"plain", "loud"}).def("plain").help("loud adds an exclamation mark."));
        s.setting(number("gain").unit("dB").range(-60, 12).def(0).help("Only here to show a unit."));

        s.field(integer("count").help("How many texts are remembered."), [this] { return said.size(); });
        s.field(number("uptime").unit("s").transient().help("Time since the start."), [this] { return tenths / 10.0; });
        s.list("text", {integer("id"), arstro::svc::text("said")}, "What was said, oldest first.", [this] {
            std::vector<Pairs> rows;
            for (size_t i = 0; i < said.size(); ++i) rows.push_back({{"id", i + 1}, {"said", said[i]}});
            return rows;
        });

        s.event("said", {integer("id"), arstro::svc::text("text")}, "Something was said.");

        s.command("say", {arstro::svc::text("word").many().help("The words to repeat.")}, "Repeat the words.",
                  [this](const Args &a, Reply &r) { say(a.list("word"), r); });
        s.command("say later", {arstro::svc::text("text"), integer("after").key().unit("ms").range(0, 1000).def(50)},
                  "The same from a worker thread, after a time.", [this](const Args &a, Reply &r) { later(a, r); });
        s.command("forget", {integer("id").atLeast(1).optional().help("Which one; all when left out.")}, "Forget one text or all.",
                  [this](const Args &a, Reply &r) { forget(a, r); });

        // ── what happens around the commands ─────────────────────────────────────────────────
        s.onSet([](const Args &changes, std::string &error) {
            // Apply the changes to the device here. This rule crosses two keys, so no table has it.
            if (changes.text("mode") == "loud" && changes.number("gain") > 6) { error = "loud with a gain over 6 dB is too much"; return false; }
            return true;
        });
        s.onStart([this](std::string &) { svc.every(100, [this] { ++tenths; }); return true; });
        s.onStop([this] { if (worker.joinable()) worker.join(); });
    }
    ~Echo() { if (worker.joinable()) worker.join(); }

    void remember(const std::string &t)
    {
        said.push_back(t);
        svc.emit("said", {{"id", said.size()}, {"text", t}});
    }
    void say(const std::vector<std::string> &words, Reply &r)
    {
        std::string t;
        for (const std::string &w : words) t += (t.empty() ? "" : " ") + w;
        if (svc.text("mode") == "loud") t += "!";
        for (int64_t i = 0; i < svc.integer("repeat"); ++i) r.line(t);
        remember(t);
    }
    void later(const Args &a, Reply &r)
    {
        // Never wait for a worker in a handler: every client would wait with it.
        if (waiting) { r.fail("one text is already waiting"); return; }
        if (worker.joinable()) worker.join();  // it has finished, so this does not wait
        waiting = true;
        worker = std::thread([this, t = a.text("text"), ms = a.integer("after")] {
            std::this_thread::sleep_for(std::chrono::milliseconds(ms));
            svc.post([this, t] { waiting = false; remember(t); });  // back on the service's thread: no lock needed
        });
    }
    void forget(const Args &a, Reply &r)
    {
        if (!a.has("id")) { said.clear(); return; }
        const size_t id = (size_t)a.integer("id");
        if (id > said.size()) { r.fail("id: there is no text " + a.text("id")); return; }
        said.erase(said.begin() + (long)(id - 1));
    }
};

int main(int argc, char **argv) { return serviceMain<Echo>(argc, argv, {"echo", "1.0", "Repeats what it is told."}); }
