#include "App.h"
#include "../kit/Fonts.h"
#include "../kit/TextField.h"
#include "../kit/Theme.h"
#include "../kit/Touch.h"
#include "../core/Keyboard.h"
#include "../protocol/Channel.h"
#include "adapter/native/CairoTarget.h"
#include <algorithm>
#include <cairo/cairo.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <poll.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

namespace arstro
{
namespace app
{
    namespace
    {
        double monotonicMs()
        {
            timespec ts;
            clock_gettime(CLOCK_MONOTONIC, &ts);
            return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
        }

        /** How long after the last reason to draw the SDK keeps drawing: longer than the longest
         *  tween in the kit, so an animation a tap started always plays to its end. */
        constexpr double kTailMs = 700.0;

        struct Runtime
        {
            wire::Channel channel;
            Context ctx;
            bool configured = false, resumed = false, awaitingDone = false, running = true, continuous = false;
            double drawUntil = 0.0;
            // the shared pixel buffer
            int shmFd = -1;
            uint8_t *pixels = nullptr;
            size_t mapped = 0;
            int pxW = 0, pxH = 0, stride = 0;
            cairo_surface_t *surface = nullptr;
            // what the shell was last told about the text field that has the focus
            const artboard::Segment *toldField = nullptr;
            unsigned toldAsked = 0;
            artboard::Rect toldRect;
            std::string toldText;
            artboard::Property keyboard{0.0};
            int keyboardPx = 0;

            // App::tick: a beat and descriptors, neither of which draws (R-SDK-6)
            static constexpr double kTickFloorMs = 4.0;    // an app that leaves a descriptor unread must not spin
            static constexpr double kPausedBeatMs = 1000.0;
            double beatMs = 0.0, nextBeat = 0.0, lastTick = -1e9;
            std::vector<int> watched;

            bool ticks() const { return beatMs > 0.0 || !watched.empty(); }
            /** ms until tick() may be called again by the clock alone; < 0 = never by the clock. */
            double untilBeat(double now) const
            {
                if (!ticks()) return -1.0;
                if (!resumed) return std::max(0.0, lastTick + std::max(kPausedBeatMs, beatMs) - now);
                return beatMs > 0.0 ? std::max(0.0, nextBeat - now) : -1.0;
            }
            /** Is a tick due now? `readable`: a watched descriptor has something. */
            bool takeTick(double now, bool listened, bool readable)
            {
                const double left = untilBeat(now);
                const bool beat = left == 0.0;
                if (resumed ? !beat && !readable : !beat) return false;  // behind the screen only the slow beat counts
                // Only descriptors, and nothing in them. Not looked at yet: that is the next turn's.
                if (beatMs <= 0.0 && !readable) { if (listened) lastTick = now; return false; }
                lastTick = now;
                if (beat) nextBeat = std::max(nextBeat + beatMs, now + 0.5 * beatMs);  // late beats are not made up for
                return true;
            }

            static kit::TextField *field() { return static_cast<kit::TextField *>(kit::InputFocus::get().field); }

            void releaseField()
            {
                if (kit::TextField *f = field()) f->blur();
                toldField = nullptr;
                toldAsked = kit::InputFocus::get().asked;
            }

            static std::string holds(const kit::TextField &f)
            {
                // A password never leaves this process: the shell needs only its length (R-TEXT-4).
                const std::string n = std::to_string(f.edit().length());
                return f.kind() == text::Kind::Password ? n : n + "\n" + f.text();
            }

            /** Tell the shell what changed about the field since the last time, if anything did. */
            void tellField()
            {
                kit::TextField *f = field();
                if (!resumed || (f && !f->drawn())) return;
                if (!f)
                {
                    if (toldField) channel.send(wire::Msg::FieldBlur);
                    toldField = nullptr;
                    return;
                }
                const artboard::Rect r = f->screenRect();
                const wire::FieldRect w{(float)r.x, (float)r.y, (float)r.w, (float)r.h};
                const std::string now = holds(*f);
                const unsigned asked = kit::InputFocus::get().asked;
                const bool fresh = f != toldField || asked != toldAsked;
                if (fresh) channel.send(wire::Msg::FieldFocus, wire::FieldFocus{(int32_t)f->kind(), (int32_t)f->enter, w, f->edit().length()});
                else if (std::fabs(r.x - toldRect.x) + std::fabs(r.y - toldRect.y) + std::fabs(r.w - toldRect.w) + std::fabs(r.h - toldRect.h) > 0.5)
                    channel.send(wire::Msg::FieldMoved, w);
                if (f != toldField || now != toldText) channel.sendText(wire::Msg::FieldChanged, now);
                toldField = f;
                toldAsked = asked;
                toldRect = r;
                toldText = now;
            }

            void dropBuffer()
            {
                if (surface) cairo_surface_destroy(surface);
                if (pixels) munmap(pixels, mapped);
                if (shmFd >= 0) close(shmFd);
                surface = nullptr;
                pixels = nullptr;
                shmFd = -1;
            }

            bool makeBuffer(int w, int h)
            {
                dropBuffer();
                pxW = w;
                pxH = h;
                stride = cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32, w);
                mapped = (size_t)stride * h;
                shmFd = wire::createShm(mapped);
                if (shmFd < 0) return false;
                pixels = (uint8_t *)mmap(nullptr, mapped, PROT_READ | PROT_WRITE, MAP_SHARED, shmFd, 0);
                if (pixels == MAP_FAILED) { pixels = nullptr; return false; }
                surface = cairo_image_surface_create_for_data(pixels, CAIRO_FORMAT_ARGB32, w, h, stride);
                wire::BufferInfo info{w, h, stride};
                return channel.send(wire::Msg::Buffer, info, shmFd);
            }
        };

        Runtime *gRuntime = nullptr;
    }

    void Context::invalidate() { if (gRuntime) gRuntime->drawUntil = monotonicMs() + kTailMs; }
    void Context::wakeEvery(double ms)
    {
        if (!gRuntime) return;
        gRuntime->beatMs = ms > 0.0 ? std::max(ms, Runtime::kTickFloorMs) : 0.0;
        gRuntime->nextBeat = monotonicMs() + gRuntime->beatMs;
    }
    void Context::watchFd(int fd)
    {
        if (gRuntime && fd >= 0 && std::find(gRuntime->watched.begin(), gRuntime->watched.end(), fd) == gRuntime->watched.end())
            gRuntime->watched.push_back(fd);
    }
    void Context::unwatchFd(int fd)
    {
        if (gRuntime) gRuntime->watched.erase(std::remove(gRuntime->watched.begin(), gRuntime->watched.end(), fd), gRuntime->watched.end());
    }
    void Context::setContinuous(bool on) { if (gRuntime) { gRuntime->continuous = on; invalidate(); } }
    void Context::finish() { if (gRuntime) gRuntime->channel.send(wire::Msg::Finish); }
    void Context::notify(const std::string &title, const std::string &body)
    {
        if (gRuntime) gRuntime->channel.sendText(wire::Msg::Notify, title + "\n" + body);
    }
    /** One field, one line. */
    static std::string fieldLine(const char *key, std::string value)
    {
        for (char &c : value)
            if (c == '\n' || c == '\r') c = ' ';
        return std::string(key) + "=" + value + "\n";
    }
    void Context::toast(const std::string &text, const std::string &kind)
    {
        if (gRuntime) gRuntime->channel.sendText(wire::Msg::Toast, fieldLine("text", text) + fieldLine("kind", kind));
    }
    void Context::ask(const Question &q)
    {
        std::string s = fieldLine("name", q.name) + fieldLine("title", q.title) + fieldLine("body", q.body) + fieldLine("ok", q.ok) +
                        fieldLine("cancel", q.cancel) + fieldLine("style", q.asksText ? "text" : q.danger ? "danger" : "primary");
        if (q.asksText)
        {
            s += fieldLine("kind", text::kindName(q.kind)) + fieldLine("value", q.value) + fieldLine("placeholder", q.placeholder) +
                 fieldLine("enter", text::enterName(q.enter));
            if (q.maxLength > 0) s += fieldLine("max", std::to_string(q.maxLength));
        }
        for (const std::string &o : q.options) s += fieldLine("option", o);
        if (gRuntime) gRuntime->channel.sendText(wire::Msg::Dialog, s);
    }
    void Context::request(const std::string &line)
    {
        if (gRuntime) gRuntime->channel.sendText(wire::Msg::Request, line);
    }

    int run(App &app, const std::string &appId)
    {
        const char *sock = std::getenv("SYNOS_SHELL_SOCKET");
        if (!sock || !*sock)
        {
            std::fprintf(stderr, "%s: this is a synos app. Start it from the shell (synos-shell); "
                                 "SYNOS_SHELL_SOCKET is not set.\n", appId.c_str());
            return 2;
        }
        Runtime rt;
        gRuntime = &rt;
        rt.channel = wire::Channel(wire::connectTo(sock));
        if (!rt.channel.open())
        {
            std::fprintf(stderr, "%s: cannot reach the shell at %s\n", appId.c_str(), sock);
            return 2;
        }
        wire::Hello hello{};
        hello.version = wire::kVersion;
        hello.task = std::getenv("SYNOS_TASK") ? std::atoi(std::getenv("SYNOS_TASK")) : 0;
        std::snprintf(hello.appId, sizeof hello.appId, "%s", appId.c_str());
        rt.channel.send(wire::Msg::Hello, hello);

        kit::registerFonts();
        artboard::CairoTarget target;
        kit::TouchInput recognizer;
        double touchClock = 0.0;  // from the shell's clock to this one, for the finger that is down
        bool created = false;
        recognizer.setSink([&](const artboard::Gesture &g) { if (created) app.root().onGesture(g); });

        std::vector<wire::Message> inbox;
        while (rt.running)
        {
            // Sleep until there is something to do. While a frame is owed the wait is short, and
            // while one is in flight the shell's FrameDone is what wakes us — that message IS the
            // frame clock, so the app never draws faster than the screen shows.
            const double now0 = monotonicMs();
            const bool wantsFrame = rt.configured && rt.resumed && (rt.continuous || rt.drawUntil > now0);
            double sleep = wantsFrame ? (rt.awaitingDone ? 100 : 0) : 500;
            const double beat = created ? rt.untilBeat(now0) : -1.0;
            if (beat >= 0.0) sleep = std::min(sleep, std::ceil(beat));
            // Descriptors wake a running app only; behind the screen they are looked at on the slow beat.
            const double floor = rt.lastTick + Runtime::kTickFloorMs - now0;
            const bool listen = created && !rt.watched.empty() && (rt.resumed ? floor <= 0.0 : beat == 0.0);
            if (created && !rt.watched.empty() && rt.resumed && floor > 0.0) sleep = std::min(sleep, std::ceil(floor));
            std::vector<pollfd> fds{{rt.channel.fd(), POLLIN, 0}};
            if (listen)
                for (int fd : rt.watched) fds.push_back({fd, POLLIN, 0});
            const int ready = ::poll(fds.data(), fds.size(), (int)sleep);
            bool readable = false;
            for (size_t i = 1; ready > 0 && i < fds.size(); ++i)
            {
                readable = readable || fds[i].revents;
                if (fds[i].revents & POLLNVAL) rt.ctx.unwatchFd(fds[i].fd);  // closed without a word
            }

            inbox.clear();
            const bool alive = rt.channel.pump(inbox);
            for (const wire::Message &m : inbox)
            {
                switch (m.type)
                {
                case wire::Msg::Configure:
                {
                    wire::Configure c;
                    if (!m.as(c) || c.width <= 0 || c.height <= 0 || c.scale <= 0) break;
                    rt.ctx.scale = c.scale;
                    rt.ctx.width = c.width / c.scale;
                    rt.ctx.height = c.height / c.scale;
                    rt.ctx.insetTop = c.insetTop / c.scale;
                    rt.ctx.insetBottom = c.insetBottom / c.scale;
                    rt.ctx.accent = artboard::Color::hex(c.accent);
                    kit::palette::setAccent(rt.ctx.accent);
                    artboard::setReducedMotion(c.reducedMotion != 0);
                    if (c.width != rt.pxW || c.height != rt.pxH)
                    {
                        if (!rt.makeBuffer(c.width, c.height)) { rt.running = false; break; }
                        rt.awaitingDone = false;
                    }
                    // A new size moves the edge the keyboard stands on.
                    if (kit::InputFocus::get().keyboardTop < kit::InputFocus::kNone)
                        kit::InputFocus::get().keyboardTop = rt.pxH - rt.keyboardPx;
                    rt.configured = true;
                    if (!created)
                    {
                        rt.ctx.nowMs = monotonicMs();
                        app.create(rt.ctx);
                        created = true;
                    }
                    rt.ctx.invalidate();
                    break;
                }
                case wire::Msg::FrameDone: rt.awaitingDone = false; break;
                case wire::Msg::Touch:
                {
                    wire::TouchEvent e;
                    if (!m.as(e) || e.id < 0 || e.id > 1) break;
                    artboard::RawPointer p{};
                    p.touch = true;
                    // When the finger was there, not when the message was read: several samples are often
                    // read at once, and their speed would come out as nonsense.
                    const double read = monotonicMs();
                    if ((e.phase == wire::TouchPhase::Down && e.id == 0) || e.timeMs + touchClock > read) touchClock = read - e.timeMs;
                    p.timeMs = e.phase == wire::TouchPhase::Cancel ? read : e.timeMs + touchClock;
                    p.pos = artboard::Point{e.x / rt.ctx.scale, e.y / rt.ctx.scale};
                    rt.ctx.invalidate();
                    rt.ctx.nowMs = read;
                    if (created && app.finger({(App::Finger::Phase)e.phase, e.id, p.pos.x, p.pos.y, p.timeMs})) break;
                    if (e.id != 0) break;  // Artboard's gestures are one finger's
                    if (e.phase == wire::TouchPhase::Down) p.kind = artboard::RawPointer::Kind::Down;
                    else if (e.phase == wire::TouchPhase::Move) p.kind = artboard::RawPointer::Kind::Move;
                    else
                    {
                        p.kind = artboard::RawPointer::Kind::Up;
                        // A cancelled touch was taken by the system: release far outside, so the
                        // control un-presses and nothing under the finger is clicked.
                        if (e.phase == wire::TouchPhase::Cancel) p.pos = artboard::Point{-1e7, -1e7};
                    }
                    recognizer.feed(p);
                    rt.ctx.invalidate();
                    break;
                }
                case wire::Msg::Lifecycle:
                {
                    wire::Lifecycle l;
                    if (!m.as(l)) break;
                    if (l.state == wire::LifecycleState::Resume && !rt.resumed)
                    {
                        rt.resumed = true;
                        if (created) app.resumed();
                        rt.ctx.invalidate();
                    }
                    else if (l.state == wire::LifecycleState::Pause && rt.resumed)
                    {
                        rt.resumed = false;
                        rt.releaseField();
                        if (created) app.paused();
                    }
                    else if (l.state == wire::LifecycleState::Stop)
                        rt.running = false;
                    break;
                }
                case wire::Msg::Back:
                {
                    wire::BackResult r{created && app.back() ? 1 : 0};
                    rt.channel.send(wire::Msg::BackResult, r);
                    rt.ctx.invalidate();
                    break;
                }
                case wire::Msg::ShellEvent:
                    if (created) app.shellEvent(m.text());
                    rt.ctx.invalidate();
                    break;
                case wire::Msg::DialogAnswer:
                {
                    const std::string t = m.text();
                    const size_t nl = t.find('\n');
                    const size_t more = nl == std::string::npos ? nl : t.find('\n', nl + 1);
                    if (!created || nl == std::string::npos) break;
                    if (more != std::string::npos) app.answeredText(t.substr(0, nl), t.substr(more + 1));
                    else app.answered(t.substr(0, nl), t.substr(nl + 1));
                    rt.ctx.invalidate();
                    break;
                }
                case wire::Msg::TextInsert:
                    if (kit::TextField *f = rt.field()) f->type(m.text());
                    rt.ctx.invalidate();
                    break;
                case wire::Msg::TextKey:
                    if (kit::TextField *f = rt.field()) f->key(m.text());
                    rt.ctx.invalidate();
                    break;
                case wire::Msg::FieldRelease:
                    rt.releaseField();
                    rt.ctx.invalidate();
                    break;
                case wire::Msg::Keyboard:
                {
                    wire::KeyboardArea k;
                    if (!m.as(k)) break;
                    kit::InputFocus &f = kit::InputFocus::get();
                    f.keyboardTop = k.height > 0 ? rt.pxH - k.height : kit::InputFocus::kNone;
                    rt.keyboardPx = k.height;
                    ++f.reveal;
                    // On the keyboard's own curve, so what an app places by ctx.keyboard moves with it.
                    rt.keyboard.animateTo(k.height / rt.ctx.scale, k.height > 0 ? shell::keyb::kRiseMs : shell::keyb::kLeaveMs,
                                          k.height > 0 ? artboard::Easing::EaseOutCubic : artboard::Easing::EaseInCubic, monotonicMs());
                    rt.ctx.invalidate();
                    break;
                }
                case wire::Msg::Ping: rt.channel.send(wire::Msg::Pong); break;
                default: break;
                }
            }
            if (!alive) break;  // the shell is gone: an app has no reason to outlive it

            const double now = monotonicMs();
            if (created && rt.running && rt.takeTick(now, listen, readable))
            {
                rt.ctx.nowMs = now;
                app.tick(rt.ctx);
            }
            if (created) rt.tellField();
            // The caret beats for a while after the last key, then stays lit and costs nothing.
            if (kit::TextField *f = rt.field())
                if (f->animating(now)) rt.drawUntil = std::max(rt.drawUntil, now + 50.0);
            if (!created || !rt.configured || !rt.resumed || rt.awaitingDone || !rt.surface) continue;
            if (!rt.continuous && rt.drawUntil <= now) continue;

            rt.ctx.nowMs = now;
            rt.keyboard.update(now);
            rt.ctx.keyboard = rt.keyboard.value();
            artboard::Segment &root = app.root();
            root.width.set(rt.ctx.width);
            root.height.set(rt.ctx.height);
            recognizer.advance(now);
            root.advance(now);
            if (kit::Momentum::drawing(now)) rt.drawUntil = std::max(rt.drawUntil, now + 50.0);  // a list still runs on
            app.layout(rt.ctx);

            cairo_t *cr = cairo_create(rt.surface);
            target.setContext(cr);
            const artboard::Transform dp = artboard::Transform::scaling(rt.ctx.scale, rt.ctx.scale);
            root.render(target, dp);
            root.renderOverlay(target, dp);
            target.setContext(nullptr);
            cairo_destroy(cr);
            cairo_surface_flush(rt.surface);
            rt.channel.send(wire::Msg::Commit);
            rt.awaitingDone = true;
        }
        rt.dropBuffer();
        gRuntime = nullptr;
        return 0;
    }
}
}
