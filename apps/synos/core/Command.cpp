#include "Command.h"
#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace arstro
{
namespace shell
{
    const std::vector<CommandSpec> &commandSpecs()
    {
        static const std::vector<CommandSpec> specs = {
            {CommandKind::AppLaunch, "app launch", ArgShape::IdPage, "<app-id> [page=<name>]", "Bring the app to the front, starting it if it is not running. page: what it should show (event app.page)."},
            {CommandKind::AppClose, "app close", ArgShape::Number, "<task>", "End a task and remove it from recents."},
            {CommandKind::AppsRescan, "apps rescan", ArgShape::None, "", "Read the installed bundles again."},
            {CommandKind::NavHome, "nav home", ArgShape::None, "", "Go to the home screen."},
            {CommandKind::NavBack, "nav back", ArgShape::None, "", "Back: closes the shade, leaves recents, or asks the front app."},
            {CommandKind::NavRecents, "nav recents", ArgShape::None, "", "Show the recent apps."},
            {CommandKind::TaskFocus, "task focus", ArgShape::Number, "<task>", "Bring a running task to the front."},
            {CommandKind::TaskConnected, "task connected", ArgShape::Number, "<task>", "Host: the task's process attached to the app socket."},
            {CommandKind::TaskExited, "task exited", ArgShape::Number, "<task>", "Host: the task's process is gone."},
            {CommandKind::TaskBackUnhandled, "task back-unhandled", ArgShape::Number, "<task>", "Host: the app did not use Back, so the shell goes home."},
            {CommandKind::ShadeOpen, "shade open", ArgShape::None, "", "Pull the quick-settings and notification shade down."},
            {CommandKind::ShadeClose, "shade close", ArgShape::None, "", "Push the shade up."},
            {CommandKind::ShadeToggle, "shade toggle", ArgShape::None, "", "Open the shade if closed, close it if open."},
            {CommandKind::Set, "set", ArgShape::Fields, "<key>=<value> ...", "Change settings. Keys and ranges: see settings."},
            {CommandKind::NotifyPost, "notify post", ArgShape::Fields, "title=<text> [body=<text>] [app=<app-id>] [show=<bool>]", "Post a notification. show=true: say it on the screen as well, for a moment, unless do not disturb is on."},
            {CommandKind::NotifyDismiss, "notify dismiss", ArgShape::Number, "<id>", "Remove one notification."},
            {CommandKind::NotifyClear, "notify clear", ArgShape::None, "", "Remove every notification."},
            {CommandKind::Touch, "touch", ArgShape::Touch, "down|move|up|cancel <x> <y> <time-ms>", "One touch sample in dp. Drives the system gestures."},
            {CommandKind::Screen, "screen", ArgShape::Size, "<width> <height>", "The screen size in dp."},
            {CommandKind::Live, "live", ArgShape::OnOff, "on|off", "Live mode: leaving an app needs a hold, notifications and toasts wait, an agent may only look."},
            {CommandKind::Lock, "lock", ArgShape::None, "", "Cover the screen with the lock screen."},
            {CommandKind::Unlock, "unlock", ArgShape::None, "", "Take the lock screen away."},
            {CommandKind::AgentAttach, "agent attach", ArgShape::None, "", "One more agent is connected. On the control socket it lasts as long as the connection that sent it."},
            {CommandKind::AgentDetach, "agent detach", ArgShape::None, "", "One agent less."},
            {CommandKind::ToastShow, "toast show", ArgShape::Fields, "text=<text> [kind=info|warning|error] [task=<n>]", "A short message at the top. task: the app that asks; it must be in front."},
            {CommandKind::DialogAsk, "dialog ask", ArgShape::Fields, "title=<text> [body=<text>] [ok=<label>] [cancel=<label>] [style=primary|danger|text] [option=<label> ...] [name=<text>] [task=<n>] [kind=plain|password|number|email|url] [value=<text>] [placeholder=<text>] [max=<n>] [enter=done|next|search|go]", "Ask the user. With option= (2 to 6 times) it is a choice, with style=text a text (kind, value, placeholder, max and enter belong to that), otherwise ok or cancel. task: the app that asks; it must be in front. name comes back in the answer."},
            {CommandKind::DialogAnswer, "dialog answer", ArgShape::Answer, "<id> ok|cancel|<option number>", "Answer a dialog. An agent may not."},
            {CommandKind::CardOpen, "card open", ArgShape::Id, "audio|video|clock", "What a tap on a Home card does: open the app for it, else the page of Settings."},
            {CommandKind::Transport, "transport", ArgShape::Id, "play|stop|toggle", "Start or stop the musical clock (synos-clock)."},
            {CommandKind::ServiceReport, "service report", ArgShape::Fields, "service=audio|video|clock|guard|net running=<bool> [<key>=<value> ...]", "Host: what a service says about itself. Keys left out keep their value; running=false forgets them all."},
            {CommandKind::DisplayReport, "display report", ArgShape::Text, "<index>:<name> <width>x<height>[|...]", "Host: the displays it found. They become the setting displays."},
            {CommandKind::BatteryReport, "battery report", ArgShape::Fields, "present=<bool> [percent=<0..100>] [state=charging|discharging|full|idle|unknown]", "Host: what the kernel says about the battery. present=false: there is none."},
            {CommandKind::ShadeExtent, "shade extent", ArgShape::Number, "<dp>", "Host: how far down the open quick panel reaches."},
            {CommandKind::Tick, "tick", ArgShape::Time, "<time-ms>", "Host: time passes, on the clock of touch. Ends a hold and a toast."},
            {CommandKind::KeyboardShow, "keyboard show", ArgShape::None, "", "Bring the keyboard up for the field that has the focus."},
            {CommandKind::KeyboardHide, "keyboard hide", ArgShape::None, "", "Take the keyboard away. The field keeps the focus."},
            {CommandKind::KeyboardKey, "keyboard key", ArgShape::Text, "<name>", "Press one key of the layer that is on: a letter or one of its other letters as it is written, or space, shift, backspace, enter, letters, symbols, more, layout, hide. Also left, right, home, end, delete, select-all and shift-left, shift-right, shift-home, shift-end, which move the caret."},
            {CommandKind::KeyboardType, "keyboard type", ArgShape::Text, "<text>", "Type a text into the field that has the focus, one letter after the other, as its keys do. Two spaces in a row need quotes."},
            {CommandKind::KeyboardLayout, "keyboard layout", ArgShape::Id, "en|vi", "Change the layout. The same as set keyboard-layout=."},
            {CommandKind::HardwareKey, "hardware key", ArgShape::Text, "<name>", "Host: a key of a real keyboard: enter, tab, backspace, delete, left, right, home, end, select-all, shift-left and so on. In a terminal also escape, up, page-up, f5, ctrl-c, alt-b."},
            {CommandKind::HardwareType, "hardware type", ArgShape::Text, "<text>", "Host: a text from a real keyboard. The one on the screen stays away until the screen is touched."},
            {CommandKind::TextFocus, "text focus", ArgShape::Fields, "task=<n> [kind=plain|password|number|email|url|terminal] [enter=done|next|search|go] [x=<dp> y=<dp> w=<dp> h=<dp>] [length=<n>] [text=<text>]", "Host: a field of this app has the focus. The app must be in front, under no dialog."},
            {CommandKind::TextBlur, "text blur", ArgShape::Number, "<task>", "Host: that field gave up the focus."},
            {CommandKind::TextReport, "text report", ArgShape::Fields, "[task=<n>] [x=<dp> y=<dp> w=<dp> h=<dp>] [length=<n>] [text=<text>]", "Host: where the field with the focus is now and what it holds. A password's text is refused."},
            {CommandKind::TextSelect, "text select", ArgShape::Size, "<anchor> <caret>", "Host: the selection in the field of the open dialog, in bytes."},
        };
        return specs;
    }

    const std::vector<EventSpec> &eventSpecs()
    {
        static const std::vector<EventSpec> specs = {
            {"nav.changed", "state=home|app|recents task=<n>", "The front of the screen changed."},
            {"task.spawn", "task=<n> app=<app-id>", "The host must start this app's process."},
            {"task.state", "task=<n> state=starting|running|paused", "A task's lifecycle state changed."},
            {"task.back", "task=<n>", "The host must ask this app to handle Back."},
            {"task.kill", "task=<n>", "The host must end this task's process."},
            {"task.closed", "task=<n> app=<app-id>", "A task left the recents list."},
            {"shade.changed", "open=true|false", "The shade opened or closed."},
            {"gesture.begin", "kind=home|back|shade-open|shade-close|leave|unlock", "A touch was claimed by the system."},
            {"gesture.end", "kind=<kind> result=cancelled|home|recents|back|shade-opened|shade-closed|unlocked", "The system gesture finished."},
            {"setting.changed", "key=<key> value=<value>", "A setting has a new value."},
            {"notify.posted", "id=<n> app=<app-id> title=<text>", "A notification arrived."},
            {"notify.dismissed", "id=<n>", "A notification was removed."},
            {"apps.changed", "count=<n>", "The list of installed apps was read again."},
            {"screen.changed", "w=<dp> h=<dp>", "The screen size changed."},
            {"text.focus", "task=<n> dialog=<n> kind=plain|password|number|email|url enter=done|next|search|go", "A text field has the focus: an app's (task) or a dialog's."},
            {"text.blur", "task=<n> dialog=<n>", "No field has it any more."},
            {"text.changed", "task=<n> dialog=<n> length=<n> [text=<text>]", "What the field holds. For a password only how long it is."},
            {"keyboard.shown", "layer=letters|symbols|more|number height=<dp>", "The keyboard has come up."},
            {"keyboard.hidden", "", "The keyboard has gone."},
            {"error", "message=<text>", "A command was rejected. Also kept in lastError."},
            {"live.changed", "on=true|false", "Live mode was switched."},
            {"live.hint", "reason=tap|swipe|back", "In Live mode something tried to leave the app without the hold; it stays."},
            {"lock.changed", "locked=true|false", "The lock screen came or went."},
            {"agent.changed", "count=<n>", "The number of connected agents changed."},
            {"agent.refused", "command=<name> reason=live|screen", "An agent was refused: Live mode is on, or only the person at the screen may do it."},
            {"notify.held", "id=<n> app=<app-id> title=<text>", "Live mode keeps this notification; notify.posted follows when it ends."},
            {"toast.shown", "id=<n> app=<app-id> kind=info|warning|error text=<text>", "A toast is on the screen."},
            {"toast.hidden", "id=<n>", "Its time is over."},
            {"toast.held", "id=<n> app=<app-id> text=<text>", "Live mode keeps this toast; toast.shown follows when it ends."},
            {"dialog.opened", "id=<n> task=<n> name=<text> title=<text>", "A dialog is waiting for an answer."},
            {"dialog.closed", "id=<n> task=<n> name=<text> answer=ok|cancel|<option number> [length=<n>] [text=<text>]", "It was answered. The app leaving the front counts as cancel. length and text: a text was asked for and OK; a password has only the length."},
            {"app.page", "task=<n> app=<app-id> page=<name>", "This app should show that page. Every app hears its own."},
            {"service.changed", "service=<name> running=true|false", "A service came or went."},
            {"battery.changed", "present=true|false percent=<0..100> state=charging|discharging|full|idle|unknown", "The battery has another charge or is used in another way."},
            {"service.send", "service=<name> line=<command>", "The host must send this line to that service."},
        };
        return specs;
    }

    const std::vector<SettingSpec> &settingSpecs()
    {
        static const std::vector<SettingSpec> specs = {
            {"brightness", "number", "1", 0.05, 1.0, "Screen brightness."},
            {"volume", "number", "0.6", 0.0, 1.0, "Media volume."},
            {"wifi", "bool", "true", 0, 0, "Wi-Fi radio."},
            {"bluetooth", "bool", "false", 0, 0, "Bluetooth radio."},
            {"dnd", "bool", "false", 0, 0, "Do not disturb: notifications arrive silently."},
            {"reduced-motion", "bool", "false", 0, 0, "Replace movement with short fades."},
            {"clock24", "bool", "true", 0, 0, "24-hour clock."},
            {"scale", "number", "1", 0.75, 2.0, "Size of everything on screen, on top of the display's own density."},
            {"accent", "color", "#4F7EF7", 0, 0, "The one accent colour, #RRGGBB."},
            {"device-name", "text", "synos", 0, 0, "The name of this device."},
            {"keyboard-layout", "choice", "en", 0, 0, "The keyboard's letters.", "en|vi"},
            {"display", "text", "auto", 0, 0, "The display synos covers: auto (the first), a number (0 is the first) or a display's name as displays gives it. A display that is not there falls back to the first."},
            {"autostart", "bool", "false", 0, 0, "Start synos full screen when this user logs in to a desktop (an autostart entry in the user's own folder)."},
            {"displays", "info", "", 0, 0, "Told by the shell, not set: the displays it found, as index:name widthxheight separated by |."},
        };
        return specs;
    }

    const std::vector<VerbSpec> &hostVerbSpecs()
    {
        static const std::vector<VerbSpec> specs = {
            {"state", "[--full]", true, "The state dump; --full adds the positions, which change by themselves."},
            {"scene", "", true, "The live eased values and every card's pose."},
            {"shot", "<file.png>", false, "Write the next frame as a picture. It replaces a file that is there."},
            {"get", "<key>", true, "One setting or model key as key=value; app, task, service and the like give one line for each."},
            {"ping", "", true, "Answer pong."},
            {"version", "", true, "The name and version of the shell."},
            {"api", "[--json]", true, "This document."},
            {"watch", "", true, "From now on send every event on this connection, as [evt] lines."},
            {"events", "", true, "The older name of watch."},
            {"tap", "<x> <y>", false, "A scripted finger, in dp."},
            {"hold", "<x> <y> <ms>", false, "A scripted finger that rests."},
            {"swipe", "<x0> <y0> <x1> <y1> <ms>", false, "A scripted finger that moves."},
            {"fingers", "<x0> <y0> <x1> <y1> <gap0> <gap1> <ms>", false, "Two scripted fingers side by side: their middle moves, and the gap between them changes."},
            {"clock", "<HH:MM> <date ...>", false, "Show this time instead of the real one, for pictures."},
            {"quit", "", false, "End the shell."},
        };
        return specs;
    }

    bool takeOrigin(std::string &line, Origin &origin, std::string &error)
    {
        const std::string key = "--origin";
        const size_t a = line.find_first_not_of(" \t");
        if (a == std::string::npos || line.compare(a, key.size(), key) != 0) return true;
        size_t p = a + key.size();
        if (p < line.size() && line[p] != ' ' && line[p] != '=') return true;  // some other word
        p = line.find_first_not_of(" =", p);
        const size_t e = p == std::string::npos ? line.size() : std::min(line.find(' ', p), line.size());
        const std::string who = p == std::string::npos ? "" : line.substr(p, e - p);
        if (who == "agent") origin = Origin::Agent;
        else if (who == "user") origin = Origin::User;
        else { error = "unknown origin '" + who + "' — usage: --origin user|agent <command>"; return false; }
        const size_t rest = line.find_first_not_of(' ', e);
        line = rest == std::string::npos ? "" : line.substr(rest);
        return true;
    }

    std::vector<std::string> splitWords(const std::string &line)
    {
        std::vector<std::string> words;
        std::string cur;
        bool inQuote = false, any = false;
        for (size_t i = 0; i < line.size(); ++i)
        {
            const char c = line[i];
            if (inQuote)
            {
                if (c == '\\' && i + 1 < line.size()) cur += line[++i];
                else if (c == '"') inQuote = false;
                else cur += c;
            }
            else if (c == '"') { inQuote = true; any = true; }
            else if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
            {
                if (any) { words.push_back(cur); cur.clear(); any = false; }
            }
            else { cur += c; any = true; }
        }
        if (any) words.push_back(cur);
        return words;
    }

    std::string quoteValue(const std::string &v)
    {
        bool need = v.empty();
        for (char c : v)
            if (c == ' ' || c == '"' || c == '\t' || c == '=') need = true;
        if (!need) return v;
        std::string out = "\"";
        for (char c : v)
        {
            if (c == '"' || c == '\\') out += '\\';
            out += c;
        }
        return out + "\"";
    }

    static bool toNumber(const std::string &s, double &out)
    {
        if (s.empty()) return false;
        char *end = nullptr;
        out = std::strtod(s.c_str(), &end);
        return end && *end == '\0';
    }

    bool parseCommand(const std::string &line, Command &out, std::string &error)
    {
        const std::vector<std::string> w = splitWords(line);
        if (w.empty()) { error = "empty command"; return false; }
        // Longest name first, so "task back-unhandled" is not read as an unknown "task".
        const CommandSpec *spec = nullptr;
        size_t used = 0;
        for (const CommandSpec &s : commandSpecs())
        {
            const std::vector<std::string> n = splitWords(s.name);
            if (n.size() > w.size() || n.size() <= used) continue;
            bool same = true;
            for (size_t i = 0; i < n.size(); ++i) same = same && n[i] == w[i];
            if (same) { spec = &s; used = n.size(); }
        }
        if (!spec) { error = "unknown command: " + line; return false; }
        out = Command{};
        out.kind = spec->kind;
        const std::vector<std::string> a(w.begin() + used, w.end());
        const std::string usage = std::string("usage: ") + spec->name + " " + spec->args;
        switch (spec->shape)
        {
        case ArgShape::None:
            if (!a.empty()) { error = "unexpected argument '" + a[0] + "' — " + usage; return false; }
            break;
        case ArgShape::Id:
            if (a.size() != 1) { error = usage; return false; }
            out.id = a[0];
            break;
        case ArgShape::IdPage:
            if (a.empty() || a.size() > 2) { error = usage; return false; }
            out.id = a[0];
            if (a.size() == 2)
            {
                if (a[1].compare(0, 5, "page=") != 0 || a[1].size() == 5) { error = "unexpected argument '" + a[1] + "' — " + usage; return false; }
                out.page = a[1].substr(5);
            }
            break;
        case ArgShape::Text:
            // The rest of the line: words that were not quoted are put together again.
            if (a.empty()) { error = usage; return false; }
            for (const std::string &t : a) out.id += (out.id.empty() ? "" : " ") + t;
            break;
        case ArgShape::OnOff:
            if (a.size() != 1 || (a[0] != "on" && a[0] != "off")) { error = usage; return false; }
            out.on = a[0] == "on";
            break;
        case ArgShape::Answer:
        {
            double n;
            if (a.size() != 2 || !toNumber(a[0], n)) { error = usage; return false; }
            out.number = (int)n;
            out.id = a[1];
            break;
        }
        case ArgShape::Time:
            if (a.size() != 1 || !toNumber(a[0], out.timeMs)) { error = usage; return false; }
            break;
        case ArgShape::Number:
        {
            double n;
            if (a.size() != 1 || !toNumber(a[0], n)) { error = usage; return false; }
            out.number = (int)n;
            break;
        }
        case ArgShape::Fields:
            if (a.empty()) { error = usage; return false; }
            for (const std::string &f : a)
            {
                const size_t eq = f.find('=');
                if (eq == std::string::npos || eq == 0) { error = "expected key=value, got '" + f + "'"; return false; }
                out.fields.emplace_back(f.substr(0, eq), f.substr(eq + 1));
            }
            break;
        case ArgShape::Touch:
        {
            if (a.size() != 4) { error = usage; return false; }
            if (a[0] == "down") out.touch.kind = TouchSample::Kind::Down;
            else if (a[0] == "move") out.touch.kind = TouchSample::Kind::Move;
            else if (a[0] == "up") out.touch.kind = TouchSample::Kind::Up;
            else if (a[0] == "cancel") out.touch.kind = TouchSample::Kind::Cancel;
            else { error = "unknown touch phase '" + a[0] + "' — " + usage; return false; }
            if (!toNumber(a[1], out.touch.x) || !toNumber(a[2], out.touch.y) || !toNumber(a[3], out.touch.tMs))
            { error = usage; return false; }
            break;
        }
        case ArgShape::Size:
            if (a.size() != 2 || !toNumber(a[0], out.w) || !toNumber(a[1], out.h)) { error = usage; return false; }
            break;
        }
        return true;
    }

    static std::string num(double v)
    {
        std::ostringstream o;
        o << v;
        return o.str();
    }

    std::string formatCommand(const Command &c)
    {
        for (const CommandSpec &s : commandSpecs())
        {
            if (s.kind != c.kind) continue;
            std::string out = s.name;
            switch (s.shape)
            {
            case ArgShape::None: break;
            case ArgShape::Id:
            case ArgShape::Text: out += " " + quoteValue(c.id); break;
            case ArgShape::IdPage: out += " " + quoteValue(c.id) + (c.page.empty() ? "" : " page=" + quoteValue(c.page)); break;
            case ArgShape::OnOff: out += c.on ? " on" : " off"; break;
            case ArgShape::Answer: out += " " + std::to_string(c.number) + " " + quoteValue(c.id); break;
            case ArgShape::Time: out += " " + num(c.timeMs); break;
            case ArgShape::Number: out += " " + std::to_string(c.number); break;
            case ArgShape::Fields:
                for (const auto &f : c.fields) out += " " + f.first + "=" + quoteValue(f.second);
                break;
            case ArgShape::Touch:
            {
                static const char *k[] = {"down", "move", "up", "cancel"};
                out += std::string(" ") + k[(int)c.touch.kind] + " " + num(c.touch.x) + " " + num(c.touch.y) + " " + num(c.touch.tMs);
                break;
            }
            case ArgShape::Size: out += " " + num(c.w) + " " + num(c.h); break;
            }
            return out;
        }
        return "";
    }

    std::string formatEvent(const Event &e)
    {
        std::string out = e.name;
        for (const auto &f : e.fields) out += " " + f.first + "=" + quoteValue(f.second);
        return out;
    }
}
}
