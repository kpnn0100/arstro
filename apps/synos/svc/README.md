# synos_svc — how to write a synos service

You write tables and handlers. The library does the parsing, the refusals, the model dump, the API
document, the control socket, the settings file, the program options and the client.
Why: [`REQUIREMENTS.md`](REQUIREMENTS.md). What it does exactly: [`docs/requirements.md`](docs/requirements.md).

| header | for |
|---|---|
| `svc/Main.h` | `serviceMain<T>(argc, argv, {name, version, help})` — a service's whole `main` |
| `svc/Service.h` | `Service`, `Reply`, `Result`, `Info` |
| `svc/Spec.h` | `Field` and its makers: `text integer number boolean choice flag`; `Value`, `Pairs` |
| `svc/Codec.h` | `Args`, `Record`/`Event`, `parseRecord`, the wire functions |
| `svc/Client.h` | `Client`, `available(name)`, `State` — the CLI, the MCP server, the shell, apps |
| `svc/Paths.h` `svc/Settings.h` | where things live; the settings file by itself |

## A new service in four steps

1. `<unit>/REQUIREMENTS.md` first (R-SYNOS-10, `arstro.rule` §2).
2. `<unit>/CMakeLists.txt`. The lines before `synos_add_service` let the unit build alone.

   ```cmake
   cmake_minimum_required(VERSION 3.16)
   if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
     project(synos_clock CXX)
     set(CMAKE_CXX_STANDARD 17)
     enable_testing()
   endif()
   if(NOT TARGET synos_svc)
     add_subdirectory(../svc ${CMAKE_BINARY_DIR}/svc)
   endif()
   synos_add_service(clock SOURCES main.cpp Clock.cpp LIBS m)   # program synos-clock, installed, COMPONENT synos
   synos_add_api_doc_test(synos-clock docs)                     # ctest synos_clock_api_doc
   ```
3. `main.cpp`: copy the example below.
4. `cmake --build <build> --target synos-clock-api-doc` writes `docs/API.md` and `docs/api.json`. Commit
   them. From then on the test fails when they and the program differ.

## The example: `synos-echo`

This is [`tests/echo/main.cpp`](tests/echo/main.cpp), built and tested; a test compares the two copies.
Its document is [`tests/echo/docs/API.md`](tests/echo/docs/API.md).

```cpp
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
```

### Rules that are easy to miss

- **The constructor only declares.** `synos-x --api` runs it on a build machine with no device. Open
  devices in `onStart`. A missing device is not a reason to return false: add a model field that says
  why (R-SYNOS-9).
- **A handler must not wait.** Every client waits with it. Give long work to a thread, answer at once,
  and let the thread `post()` the result, which you then `emit()` as an event.
- **`post()` and `stop()` are the only calls allowed from another thread.** Join your threads in
  `onStop` and in the destructor.
- **`r.fail(why)` means nothing changed.** Check first, then act.
- **`command` or `query`.** A `query` only reads, so it does not clear `lastError`.
- **`transient()`** marks a field that depends on *when* you look (a position, a level, a load, a
  counter). `state` must be the same twice in a row.
- **A setting is held by the library.** Read it with `svc.number("gain")`. Refuse a combination, or apply
  it to the device, in `onSet`; there `changes.has(key)` tells what changes and the old values still stand.
- An argument is required unless it has `.def(v)` or `.optional()`. `.key()` makes it `name=value`.
  `.many()` lets the last one repeat. `.range(lo, hi)` and `.atLeast(lo)` limit a number.
- An event or a list row that does not match its table becomes an `error` event. Look for them in tests.
- In a class with a member named `text`, write `arstro::svc::text(...)`.

### The loop

`serve()` is the whole loop. `every(ms, fn)` adds a tick, `addFd(fd, POLLIN, fn)` a descriptor (an ALSA
sequencer, a timer). If another library owns the loop, wait on `svc.fds()` for at most `svc.timeoutMs()`
and then call `svc.step(0)`. This thread is for control. Do not make sound or time on it: it also writes
the settings file, which can take a while on an SD card.

## The wire

A unix stream socket, `<dir>/<name>.sock`, where `<dir>` is `$SYNOS_RUNTIME_DIR`, else
`$XDG_RUNTIME_DIR/synos`, else `/tmp/synos-<uid>`. Text, UTF-8, lines ended by `\n` (a `\r` before it is dropped).

```
client:   <one command line>
service:  <payload line>          zero or more
          ok                      the end, it worked
     or   error: <message>        the end, it was refused (payload lines may come before it)
```

- **The end is a line that is exactly `ok`, or that starts with `error:`.** The shell's socket ends the same way.
- **Events:** after `watch`, lines `[evt] <name> key=value ...` come on that connection. They come between
  replies and never inside one. The events a command causes come **before** its reply. The same connection
  can still send commands.
- **Escape:** a payload line that is `ok`, or starts with `error:`, `[evt] ` or `\`, is sent with one `\` in
  front. The client takes one leading `\` off every payload line.
- Commands may be sent without waiting. Replies come in the same order.
- Limits: a command line is at most 64 KiB; 64 clients. A client that asks and does not read is no longer
  read from until it does. A watcher with more than 256 KiB unread is closed, and the others get
  `[evt] client.dropped client=<n> reason=stalled`.
- When the client closes its writing side, whole lines are still answered; a cut-off last line is never run.
- A lock file `<name>.sock.lock` stays beside the socket. It is what makes "already running" certain.

By hand: `printf 'say hello\nstate\n' | nc -UN $XDG_RUNTIME_DIR/synos/echo.sock`

**The grammar.** `verb words positional key=value --flag`. Quote a value that holds a space, `=` or `"`:
`key="two words"`. Inside quotes: `\"`, `\\`, `\n`, `\r`, `\t`. A `bool` also takes `on|off|1|0`.

**`state`** prints `name=value` for each model field, `list key=value ...` for each row of a list, and
`setting key=value` for each settable key. `parseRecord` reads all of them, and events too.

## The client

```cpp
Client c("clock");
Result r = c.run("transport start");          // waits, 2 s at most; r.ok, r.lines, r.error
State s(c.run("state").lines);                // s.number("tempo"), s.rows("device")

// In a frame loop. None of these waits.
c.watch([&](const Event &e) { if (e.name == "tempo.changed") tempo = e.number("bpm"); });
c.send("set tempo=128", [&](const Result &r) { if (!r.ok) toast(r.error); });
c.poll();                                     // every frame
if (c.connections() != seen) { seen = c.connections(); c.send("state", readAll); }  // it (re)connected
```

It connects by itself, tries again every 250 ms after a restart, and sends `watch` again. It never sends a
command twice: when the connection breaks or the time runs out, the result is `ok=false` and the command
**may still have run**. For the MCP server, `runLine` is one `run()` and `takeEvents` drains what `watch` gave.

## Tests

Without a socket (most tests — fast, one thread):

```cpp
Service svc({"clock", "1.0", ""});
Clock clock(svc, Options{});
std::vector<std::string> events;
svc.subscribe([&](const Event &e) { events.push_back(formatRecord(e)); });
CHECK(!svc.run("set tempo=9999").ok);         // Result: ok, lines, error, text()
CHECK(svc.run("state").text() == "...");
svc.step(10);                                 // posts, ticks, descriptors
```

From a shell: `synos-clock --root "$dir" --once "transport start"` runs one line in a fresh instance.
`--foreground` prints the events too. With `--root` the settings are kept in `$dir/config/synos/clock.conf`;
with `--once` and no `--root` no file is read or written.

With the socket: set `SYNOS_RUNTIME_DIR` to a `mkdtemp` directory (a socket path has 107 bytes at most).
**`--root` does not move the socket.** `tests/Live.h` runs a service on a thread behind a real socket.

Build and test this library alone:

```
cmake -S apps/synos/svc -B /dev/shm/synos-svc -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS_DEBUG="-O2 -g"
cmake --build /dev/shm/synos-svc && DISPLAY= ctest --test-dir /dev/shm/synos-svc --output-on-failure
```

## Log

Every service writes its events to the one log of synos by itself (`svc/Log.h`, R-SYNOS-14): at most 512 MB together, oldest first out.
Read it with `synos-cc log`. An argument named `password` is written as `***`.
