/*
 *  synos-shell — the observable model (R-CORE-1).
 *
 *  Plain data only: no pixels, no toolkit types, no file handles. Every front end (the SDL
 *  host, the CLI, a test) reads this and nothing else, so a behaviour that is not visible here
 *  is not observable at all (arstro.rule §5).
 *
 *  All lengths are LOGICAL units (dp): the host divides the display scale out at the input
 *  entry point, so a gesture threshold means the same finger travel on a 5" and a 10" panel.
 */
#pragma once
#include "Keyboard.h"
#include <map>
#include <string>
#include <vector>

namespace arstro
{
namespace shell
{
    /** Where an app stands on Home (R-HOME-6). */
    enum class Category { Sound, Picture, System };

    /** An installed application, as its manifest describes it (R-PKG-1). */
    struct AppInfo
    {
        std::string id;       // reverse-dns, the stable key ("synos.settings")
        std::string name;     // shown under the icon
        std::string version;
        std::string exec;     // absolute path of the executable
        std::string icon;     // absolute path of a PNG, or empty for the monogram tile
        std::string accent;   // "#RRGGBB" tint of the monogram tile / splash, or empty
        std::string dir;      // the bundle directory
        Category category = Category::System;
        bool system = false;  // may send service commands (permission "system")
    };

    enum class TaskState { Starting, Running, Paused };

    /** One running application instance. `id` is never reused within a session. */
    struct Task
    {
        int id = 0;
        std::string appId;
        TaskState state = TaskState::Starting;
        bool connected = false;  // its process has said hello on the app socket
        std::string page;        // what it was asked to show and has not been told yet
    };

    enum class NavState { Home, App, Recents };

    enum class GestureKind { None, Home, Back, ShadeOpen, ShadeClose, Leave, Unlock };

    /** What letting go right now would do — the view morphs toward it while the finger is down. */
    enum class GestureResult { Cancelled, Home, Recents, Back, ShadeOpened, ShadeClosed, Unlocked };

    /** The system gesture in flight. Live values: excluded from the stable dump. */
    struct GestureModel
    {
        GestureKind kind = GestureKind::None;
        double dx = 0.0, dy = 0.0;      // finger travel since the press, dp
        double startX = 0.0, startY = 0.0;
        double progress = 0.0;          // 0..1, the gesture's own measure of completion
        int edge = 0;                   // Back: -1 from the left edge, +1 from the right
        GestureResult hint = GestureResult::Cancelled;
    };

    struct Notification
    {
        int id = 0;
        std::string app, title, body;
    };

    /** One short message at the top of the screen (R-TOAST). id 0 = none. */
    struct Toast
    {
        int id = 0;
        std::string app, kind = "info", text;
    };

    /** A question on the screen (R-DIALOG). With options it is a choice, else ok or cancel. */
    struct Dialog
    {
        int id = 0;
        int task = 0;          // the app that asks; 0 = the system
        std::string name;      // the asker's own word for it, returned with the answer
        std::string title, body, ok = "OK", cancel = "Cancel";
        bool danger = false;
        std::vector<std::string> options;
        // a question for a text (R-TEXT-7)
        bool asksText = false;
        std::string placeholder;
        text::Enter enter = text::Enter::Done;
        text::TextEdit edit;   // what stands in its field; never shown when edit.kind is Password
    };

    /** The one text field that has the focus (R-TEXT-2): an app's, a dialog's, or none. */
    struct FieldModel
    {
        int task = 0, dialog = 0;
        text::Kind kind = text::Kind::Plain;
        text::Enter enter = text::Enter::Done;
        double x = 0, y = 0, w = 0, h = 0;  // on the screen
        int length = 0;
        std::string value;                  // always empty for a password
        bool focused() const { return task || dialog; }
    };

    // ── what the media services say about themselves (the contract keys, docs/DEVELOPING.md) ──
    struct ServiceState
    {
        bool running = false;    // its socket answers
        bool available = true;   // it runs and has what it needs; if not, `reason` says why
        std::string reason;
    };
    struct AudioState : ServiceState
    {
        double rate = 0, quantum = 0, latencyMs = 0;
        int xruns = 0;
        std::string output;
    };
    struct VideoState : ServiceState
    {
        bool recording = false;
        std::string source;
        int width = 0, height = 0;
        double fps = 0, elapsedS = 0;
    };
    struct ClockState : ServiceState
    {
        double bpm = 0;
        bool playing = false;
        int bar = 0, beat = 0;
        std::string signature = "4/4";
    };

    struct NetState : ServiceState
    {
        std::string wifi;        // the network it is connected to; "" = none
        std::string bluetooth;   // the connected devices, ", " between them
    };
    /** The device's own battery (R-BAR-6), as the kernel tells it. */
    struct BatteryState
    {
        bool present = false;
        int percent = 0;
        std::string state = "unknown";  // charging | discharging | full | idle | unknown
        bool charging() const { return state == "charging"; }
        /** Little is left and nothing fills it. */
        bool low() const { return present && state == "discharging" && percent <= 15; }
    };

    struct Model
    {
        double screenW = 1280.0, screenH = 800.0;  // dp
        std::vector<AppInfo> apps;                 // sorted by name
        std::vector<Task> tasks;                   // most recently used first
        NavState nav = NavState::Home;
        int focusedTask = 0;                       // 0 = none
        bool shadeOpen = false;
        GestureModel gesture;
        std::map<std::string, std::string> settings;  // every key in settingSpecs(), always present
        std::vector<Notification> notifications;       // newest first
        bool live = false;                             // Live mode (R-LIVE); this shell owns it
        bool locked = false;
        int agents = 0;                                // connected agents (R-AGENT)
        std::vector<Notification> held;                // kept back by Live mode, oldest first
        Toast toast;                                   // the one on the screen
        std::vector<Toast> toastQueue;                 // waiting their turn
        std::vector<Toast> heldToasts;                 // kept back by Live mode
        std::vector<Dialog> dialogs;                   // the first is on the screen
        FieldModel field;                              // the text field that has the focus
        KeyboardModel keyboard;
        double shadeExtent = 0;                        // dp the open quick panel reaches; 0 = all
        AudioState audio;
        VideoState video;
        ClockState clock;
        ServiceState guard;
        NetState net;
        BatteryState battery;
        std::string lastError;                         // the last rejected command, "" when none
        unsigned revision = 0;                         // bumped on every change; excluded from the dump

        const AppInfo *app(const std::string &id) const
        {
            for (const AppInfo &a : apps)
                if (a.id == id) return &a;
            return nullptr;
        }
        const Task *task(int id) const
        {
            for (const Task &t : tasks)
                if (t.id == id) return &t;
            return nullptr;
        }
    };

    inline const char *navName(NavState n)
    {
        return n == NavState::Home ? "home" : n == NavState::App ? "app" : "recents";
    }
    inline const char *categoryName(Category c)
    {
        return c == Category::Sound ? "sound" : c == Category::Picture ? "picture" : "system";
    }
    inline const char *taskStateName(TaskState s)
    {
        return s == TaskState::Starting ? "starting" : s == TaskState::Running ? "running" : "paused";
    }
    inline const char *gestureName(GestureKind k)
    {
        switch (k)
        {
        case GestureKind::Home: return "home";
        case GestureKind::Back: return "back";
        case GestureKind::ShadeOpen: return "shade-open";
        case GestureKind::ShadeClose: return "shade-close";
        case GestureKind::Leave: return "leave";
        case GestureKind::Unlock: return "unlock";
        default: return "none";
        }
    }
    inline const char *resultName(GestureResult r)
    {
        switch (r)
        {
        case GestureResult::Home: return "home";
        case GestureResult::Recents: return "recents";
        case GestureResult::Back: return "back";
        case GestureResult::ShadeOpened: return "shade-opened";
        case GestureResult::ShadeClosed: return "shade-closed";
        case GestureResult::Unlocked: return "unlocked";
        default: return "cancelled";
        }
    }
}
}
