/*
 *  synos app SDK — what an application is, to the touch stack (R-APP-1..6, R-SDK-1..4).
 *
 *  An app is an Artboard Segment tree plus five moments in its life. It never opens a window,
 *  never reads an input device and never knows what is drawing it: `arstro::app::run` connects to
 *  the shell, hands the app its size and density, turns touches into Artboard gestures and puts
 *  the app's frames on screen. That is the whole reason an app written for this stack is the same
 *  binary on a Pi and on a desktop — and why a Windows port changes this library, not the apps.
 *
 *  All sizes an app sees are dp. The SDK multiplies by the display's scale when it draws.
 */
#pragma once
#include "artboard/artboard.h"
#include "../core/TextEdit.h"
#include <string>
#include <vector>

namespace arstro
{
namespace app
{
    /** What the shell told the app about where it lives. Read it in `layout()` every frame. */
    struct Context
    {
        double width = 0, height = 0;          // dp
        double scale = 1;                      // pixels per dp
        double insetTop = 0, insetBottom = 0;  // dp the shell draws over: keep controls out of them
        artboard::Color accent;
        double nowMs = 0;
        /** dp of the screen's lower edge under the keyboard, eased as the keyboard moves; 0 = no keyboard.
         *  A kit::TouchScroll allows for it by itself; read this only to move something that does not scroll. */
        double keyboard = 0;

        /** Ask for a frame. Input and the half second after it are drawn anyway; call this when
         *  something changed on its own (a clock ticked, a download finished). */
        void invalidate();
        /** Keep drawing every frame (a running animation) until turned off again. */
        void setContinuous(bool on);
        /** Call App::tick() every `ms` (4 or more; 0 = stop), WITHOUT drawing: for an app that looks at
         *  something by itself. While the app is not in front it is called at most once a second. */
        void wakeEvery(double ms);
        /** Call App::tick() as soon as this descriptor can be read (a socket, a pipe); while the app is not
         *  in front, at most once a second. The descriptor stays the app's: unwatch it, then close it. */
        void watchFd(int fd);
        void unwatchFd(int fd);
        /** Close this app. */
        void finish();
        /** Post a notification to the shade. */
        void notify(const std::string &title, const std::string &body = "");
        /** One short line at the top of the screen for a few seconds. Only while this app is in front;
         *  from behind use notify(). `kind`: info, warning or error. */
        void toast(const std::string &text, const std::string &kind = "info");
        /** Ask the user. The shell draws it over the app and the answer comes to App::answered()
         *  under the `name` given here. With `options` (2 to 6) it is a choice. One at a time. */
        struct Question
        {
            std::string name, title, body;
            std::string ok = "OK", cancel = "Cancel";
            bool danger = false;               // the OK button is red: it destroys something
            std::vector<std::string> options;
            /** One text field instead (a Wi-Fi password). OK answers App::answeredText(). */
            bool asksText = false;
            text::Kind kind = text::Kind::Plain;
            std::string value, placeholder;
            int maxLength = 0;                 // 0 = no limit
            text::Enter enter = text::Enter::Done;
        };
        void ask(const Question &q);
        /** Send one shell command line ("set brightness=0.4"). Only apps whose manifest has
         *  `permissions = system` are listened to; the answer arrives as shell events. */
        void request(const std::string &line);
    };

    class App
    {
    public:
        virtual ~App() = default;
        /** Build the tree once. The context's size is already valid. */
        virtual void create(Context &ctx) = 0;
        /** The root segment; the SDK sizes it to the screen before `layout()`. */
        virtual artboard::Segment &root() = 0;
        /** Every frame, after advance and before render: place children from LIVE values. */
        virtual void layout(Context &ctx) { (void)ctx; }
        /** The beat asked for with ctx.wakeEvery(), or a descriptor from ctx.watchFd() with something to
         *  read. Nothing is drawn for it: call ctx.invalidate() when what is on the screen has changed.
         *  Read all there is, without blocking; a descriptor left unread calls again. */
        virtual void tick(Context &ctx) { (void)ctx; }
        /** The user went back. Return true if the app used it (closed a page); false lets the
         *  shell go home. */
        virtual bool back() { return false; }
        /** Every sample of the first two fingers, before anything is made of it (R-GEST-7). Return true if
         *  the app takes it as it is; false makes gestures of the FIRST finger for root(), which is what an
         *  app wants that does not override this. A Cancel has no place: the system took the finger. */
        struct Finger
        {
            enum class Phase { Down, Move, Up, Cancel };
            Phase phase;
            int id;          // 0 the first, 1 the second
            double x, y;     // dp
            double timeMs;   // when the finger was there, on Context::nowMs's clock
        };
        virtual bool finger(const Finger &) { return false; }
        virtual void paused() {}
        virtual void resumed() {}
        /** The answer to ctx.ask(): "ok", "cancel", the number of the option from "1", or "refused"
         *  when it was not shown (the app was not in front, or already asks something). Leaving the
         *  app answers "cancel". */
        virtual void answered(const std::string &name, const std::string &answer) { (void)name; (void)answer; }
        /** What was typed into a Question with `asksText`, after OK. Cancel comes to answered(). */
        virtual void answeredText(const std::string &name, const std::string &text) { (void)text; answered(name, "ok"); }
        /** One shell event line ("setting.changed key=volume value=0.5") — system apps only, except
         *  `app.page … page=<name>`: whoever opened this app asks for that page of it. */
        virtual void shellEvent(const std::string &line) { (void)line; }
    };

    /** Run the app until the shell stops it. Returns the process exit code. */
    int run(App &app, const std::string &appId);
}
}
