#include "ShellService.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace arstro
{
namespace shell
{
    ShellService::ShellService()
    {
        for (const SettingSpec &s : settingSpecs()) mModel.settings[s.key] = s.def;
        mModel.keyboard = mKeyboard.model();
    }

    void ShellService::emit(const std::string &name, Fields fields)
    {
        Event e{name, std::move(fields)};
        for (const Sink &s : mSinks) s(e);
    }

    bool ShellService::reject(const std::string &why)
    {
        // A rejection is observable twice over: on the stream for whoever is listening, and in
        // the model for a front end that looks afterwards (arstro.rule §5).
        mModel.lastError = why;
        changed();
        emit("error", {{"message", why}});
        return false;
    }

    Task *ShellService::task(int id)
    {
        for (Task &t : mModel.tasks)
            if (t.id == id) return &t;
        return nullptr;
    }

    void ShellService::syncTaskStates()
    {
        // One rule for every path that can change who is in front: a task is running only while
        // it is the focused task AND the screen is showing it. Recents shows snapshots, so the
        // app behind a recents card is paused too — it must not burn a Pi's CPU drawing frames
        // nobody composites at full size.
        for (Task &t : mModel.tasks)
        {
            TaskState want = TaskState::Starting;
            if (t.connected)
                want = (mModel.nav == NavState::App && !mModel.locked && t.id == mModel.focusedTask) ? TaskState::Running
                                                                                     : TaskState::Paused;
            if (want != t.state)
            {
                t.state = want;
                emit("task.state", {{"task", std::to_string(t.id)}, {"state", taskStateName(want)}});
            }
        }
    }

    void ShellService::setNav(NavState nav, int focused)
    {
        if (nav == NavState::App && !task(focused)) nav = NavState::Home;
        const bool same = nav == mModel.nav && focused == mModel.focusedTask;
        mModel.nav = nav;
        mModel.focusedTask = focused;
        if (nav == NavState::App)
        {
            // Most recently used first: the focused task moves to the front of recents.
            auto it = std::find_if(mModel.tasks.begin(), mModel.tasks.end(),
                                   [&](const Task &t) { return t.id == focused; });
            if (it != mModel.tasks.end()) std::rotate(mModel.tasks.begin(), it, it + 1);
        }
        syncTaskStates();
        if (!same)
        {
            changed();
            if (mModel.field.task && !(nav == NavState::App && mModel.field.task == focused)) dropField(true);
            dropDialogsNotInFront();
            emit("nav.changed", {{"state", navName(nav)}, {"task", std::to_string(focused)}});
        }
    }

    void ShellService::setShade(bool open)
    {
        if (mModel.shadeOpen == open) return;
        mModel.shadeOpen = open;
        changed();
        emit("shade.changed", {{"open", open ? "true" : "false"}});
    }

    // ── Live mode, the lock, agents (R-LIVE, R-LOCK, R-AGENT) ────────────────────────────────

    static std::string str(int n) { return std::to_string(n); }

    /** Text from an app goes into line-based events and one-line labels: no control characters. */
    static std::string plain(std::string s)
    {
        for (char &c : s)
            if ((unsigned char)c < 0x20 || c == 0x7f) c = ' ';
        return s;
    }

    bool ShellService::refuseAgent(const std::string &name, const char *reason)
    {
        emit("agent.refused", {{"command", name}, {"reason", reason}});
        return reject(name + " refused reason=" + reason +
                      (std::string(reason) == "live" ? " (Live mode is on: an agent may read, not change)"
                                                     : " (only the person at the screen may do this)"));
    }

    bool ShellService::allowVerb(const std::string &name, Origin origin)
    {
        if (origin != Origin::Agent) return true;
        for (const VerbSpec &v : hostVerbSpecs())
            if (name == v.name && !v.query)
            {
                if (mModel.live) return refuseAgent(name, "live");
                // A scripted finger could press the dialog's button: the same thing as answering it.
                const bool finger = name == "tap" || name == "hold" || name == "swipe" || name == "fingers";
                if (finger && !mModel.dialogs.empty()) return refuseAgent(name, "screen");
            }
        return true;
    }

    void ShellService::setLive(bool on)
    {
        if (mModel.live == on) return;
        mModel.live = on;
        changed();
        emit("live.changed", {{"on", on ? "true" : "false"}});
        // With the panel open its own tile already shows the change.
        if (!mModel.shadeOpen)
            ownToast("info", on ? "Live mode is on. Notifications are held." : "Live mode is off.");
        if (on) return;
        std::vector<Notification> notes;
        std::vector<Toast> toasts;
        notes.swap(mModel.held);
        toasts.swap(mModel.heldToasts);
        for (Notification &n : notes) postNotification(std::move(n));
        for (Toast &t : toasts) queueToast(std::move(t));
    }

    void ShellService::setLocked(bool on)
    {
        if (mModel.locked == on) return;
        if (on) setShade(false);
        mModel.locked = on;
        // An app behind the lock is paused, so its field lets go; a dialog's is only covered.
        if (on && mModel.field.task) dropField(true);
        else if (on) mKeyboard.hide();
        else if (mModel.field.dialog) showKeyboard();
        keysChanged();
        changed();
        syncTaskStates();
        emit("lock.changed", {{"locked", on ? "true" : "false"}});
    }

    void ShellService::hint(const char *reason)
    {
        emit("live.hint", {{"reason", reason}});
        ownToast("warning", "Live mode is on. Hold the bottom bar to leave.");
    }

    // ── notifications and toasts ─────────────────────────────────────────────────────────────

    void ShellService::postNotification(Notification n)
    {
        const Fields f = {{"id", str(n.id)}, {"app", n.app}, {"title", n.title}};
        if (mModel.live) mModel.held.push_back(std::move(n));
        else mModel.notifications.insert(mModel.notifications.begin(), std::move(n));
        changed();
        emit(mModel.live ? "notify.held" : "notify.posted", f);
    }

    void ShellService::queueToast(Toast t)
    {
        // One waiting toast per app: the newest words replace the ones nobody has read yet, so an
        // app cannot fill the queue.
        const auto wait = [&](std::vector<Toast> &list) {
            for (Toast &w : list)
                if (!t.app.empty() && w.app == t.app) { w = t; return; }
            list.push_back(t);
        };
        if (mModel.live)
        {
            wait(mModel.heldToasts);
            emit("toast.held", {{"id", str(t.id)}, {"app", t.app}, {"text", t.text}});
        }
        else wait(mModel.toastQueue);
        changed();
    }

    void ShellService::ownToast(const std::string &kind, const std::string &text)
    {
        if (mModel.toast.text == text && mModel.toast.id) { mToastSince = -1.0; return; }  // say it once, for longer
        for (const Toast &w : mModel.toastQueue)
            if (w.text == text) return;
        Toast t;
        t.id = mNextToast++;
        t.kind = kind;
        t.text = text;
        mModel.toastQueue.insert(mModel.toastQueue.begin(), t);
        changed();
    }

    void ShellService::pumpToasts(double tMs)
    {
        if (mModel.toast.id)
        {
            if (mToastSince < 0.0) mToastSince = tMs;
            const double hold = mModel.toastQueue.empty() ? kToastHoldMs : kToastShortMs;
            if (tMs - mToastSince < hold) return;
            const int id = mModel.toast.id;
            mModel.toast = Toast{};
            mToastFreeAt = tMs + kToastGapMs;
            changed();
            emit("toast.hidden", {{"id", str(id)}});
            return;
        }
        if (mModel.toastQueue.empty() || mModel.locked || tMs < mToastFreeAt) return;
        mModel.toast = mModel.toastQueue.front();
        mModel.toastQueue.erase(mModel.toastQueue.begin());
        mToastSince = tMs;
        changed();
        emit("toast.shown", {{"id", str(mModel.toast.id)}, {"app", mModel.toast.app}, {"kind", mModel.toast.kind}, {"text", mModel.toast.text}});
    }

    bool ShellService::needsTick() const
    {
        return mModel.toast.id || (!mModel.toastQueue.empty() && !mModel.locked) || mNavigator.gesture().kind == GestureKind::Leave ||
               mKeyboard.needsTick();
    }

    // ── dialogs ──────────────────────────────────────────────────────────────────────────────

    bool ShellService::frontTask(const std::string &value, int &task, std::string &error) const
    {
        task = std::atoi(value.c_str());
        if (!mModel.task(task)) { error = "no such task " + value; return false; }
        if (mModel.nav == NavState::App && mModel.focusedTask == task) return true;
        error = "task " + value + " is not in front: post a notification instead";
        return false;
    }

    bool ShellService::askDialog(const Command &c)
    {
        Dialog d;
        std::string error, value, only;
        for (const auto &f : c.fields)
        {
            const std::string v = plain(f.second);
            if (f.first == "title") d.title = v;
            else if (f.first == "body") d.body = v;
            else if (f.first == "ok") d.ok = v;
            else if (f.first == "cancel") d.cancel = v;
            else if (f.first == "name") d.name = v;
            else if (f.first == "option") d.options.push_back(v);
            else if (f.first == "style")
            {
                if (v != "primary" && v != "danger" && v != "text") return reject("style must be primary, danger or text, got '" + v + "'");
                d.danger = v == "danger";
                d.asksText = v == "text";
            }
            else if (f.first == "kind") { only = f.first; if (!text::kindFrom(v, d.edit.kind) || d.edit.kind == text::Kind::Terminal) return reject("kind must be plain, password, number, email or url, got '" + v + "'"); }
            else if (f.first == "enter") { only = f.first; if (!text::enterFrom(v, d.enter)) return reject("enter must be done, next, search or go, got '" + v + "'"); }
            else if (f.first == "value") { only = f.first; value = f.second; }
            else if (f.first == "placeholder") { only = f.first; d.placeholder = v; }
            else if (f.first == "max")
            {
                only = f.first;
                d.edit.maxLength = std::atoi(v.c_str());
                if (d.edit.maxLength <= 0) return reject("max must be a number above 0, got '" + v + "'");
            }
            else if (f.first == "task") { if (!frontTask(v, d.task, error)) return reject(error); }
            else return reject("unknown dialog field '" + f.first + "'");
        }
        if (d.title.empty()) return reject("a dialog needs a title");
        if (d.ok.empty() || d.cancel.empty()) return reject("a dialog button needs a label");
        if (!d.asksText && !only.empty()) return reject(only + " belongs to style=text");
        if (d.asksText && !d.options.empty()) return reject("a dialog asks for a text or for a choice, not both");
        d.edit.set(value);
        if (d.options.size() == 1 || d.options.size() > 6) return reject("a choice has 2 to 6 options");
        for (const Dialog &o : mModel.dialogs)
            if (d.task && o.task == d.task) return reject("task " + str(d.task) + " is already asking");
        if (mModel.dialogs.size() >= 4) return reject("too many dialogs are waiting");
        d.id = mNextDialog++;
        mModel.dialogs.push_back(d);
        changed();
        emit("dialog.opened", {{"id", str(d.id)}, {"task", str(d.task)}, {"name", d.name}, {"title", d.title}});
        syncDialogField();
        return true;
    }

    void ShellService::closeDialog(size_t index, const std::string &answer)
    {
        const Dialog d = mModel.dialogs[index];
        mModel.dialogs.erase(mModel.dialogs.begin() + (long)index);
        changed();
        Fields f = {{"id", str(d.id)}, {"task", str(d.task)}, {"name", d.name}, {"answer", answer}};
        if (d.asksText && answer == "ok")
        {
            mAnswerText = d.edit.text;
            f.push_back({"length", str(d.edit.length())});
            if (d.edit.kind != text::Kind::Password) f.push_back({"text", d.edit.text});
        }
        emit("dialog.closed", f);
        mAnswerText.clear();
        syncDialogField();
    }

    void ShellService::dropDialogsNotInFront()
    {
        for (size_t i = mModel.dialogs.size(); i-- > 0;)
        {
            const int t = mModel.dialogs[i].task;
            if (t && !(mModel.nav == NavState::App && mModel.focusedTask == t)) closeDialog(i, "cancel");
        }
    }

    // ── the text field and the keyboard (R-TEXT, R-KEYB) ─────────────────────────────────────

    void ShellService::keysChanged()
    {
        mModel.keyboard = mKeyboard.model();
        changed();
    }

    void ShellService::showKeyboard()
    {
        if (!mModel.field.focused() || mModel.locked || mKeysAway || mModel.keyboard.hardware) return;
        mKeyboard.show();
        keysChanged();
    }

    void ShellService::dropField(bool tell)
    {
        if (!mModel.field.focused()) return;
        const FieldModel f = mModel.field;
        mModel.field = FieldModel{};
        mKeyboard.hide();
        keysChanged();
        if (tell && f.task && mTextSink) mTextSink(f.task, "blur", "");
        emit("text.blur", {{"task", str(f.task)}, {"dialog", str(f.dialog)}});
    }

    void ShellService::syncDialogField()
    {
        const Dialog *d = mModel.dialogs.empty() ? nullptr : &mModel.dialogs.front();
        const int want = d && d->asksText ? d->id : 0;
        if (!d && !mModel.field.dialog) return;            // no dialog: the focus is an app's, or nobody's
        if (want && mModel.field.dialog == want) return;
        // From one field to the next the keyboard stays where it is.
        if (!want) { dropField(true); return; }
        if (mModel.field.task && mTextSink) mTextSink(mModel.field.task, "blur", "");
        FieldModel f;
        f.dialog = want;
        f.kind = d->edit.kind;
        f.enter = d->enter;
        f.length = d->edit.length();
        if (f.kind != text::Kind::Password) f.value = d->edit.text;
        mModel.field = f;
        mKeysAway = false;
        mKeyboard.setField(f.kind, f.enter);
        keysChanged();
        emit("text.focus", {{"task", "0"}, {"dialog", str(want)}, {"kind", text::kindName(f.kind)}, {"enter", text::enterName(f.enter)}});
        showKeyboard();
    }

    /** x, y, w, h, length and text of a field, as `text focus` and `text report` have them. */
    static bool fieldPart(FieldModel &f, const Fields::value_type &v, std::string &error)
    {
        double *const place = v.first == "x" ? &f.x : v.first == "y" ? &f.y : v.first == "w" ? &f.w : v.first == "h" ? &f.h : nullptr;
        if (place || v.first == "length")
        {
            char *end = nullptr;
            const double n = std::strtod(v.second.c_str(), &end);
            if (v.second.empty() || *end || !std::isfinite(n)) { error = "the field's " + v.first + " must be a number"; return false; }
            if (place) *place = n;
            else f.length = (int)std::clamp(n, 0.0, 1e9);
            return true;
        }
        if (v.first == "text") { f.value = text::clean(v.second); return true; }
        error = "unknown text field key '" + v.first + "'";
        return false;
    }

    bool ShellService::focusField(const Command &c)
    {
        FieldModel f;
        std::string error;
        for (const auto &v : c.fields)
        {
            if (v.first == "task") { if (!frontTask(v.second, f.task, error)) return reject(error); }
            else if (v.first == "kind") { if (!text::kindFrom(v.second, f.kind)) return reject("kind must be plain, password, number, email, url or terminal, got '" + v.second + "'"); }
            else if (v.first == "enter") { if (!text::enterFrom(v.second, f.enter)) return reject("enter must be done, next, search or go, got '" + v.second + "'"); }
            else if (!fieldPart(f, v, error)) return reject(error);
        }
        if (!f.task) return reject("text focus needs a task");
        if (!mModel.dialogs.empty()) return reject("a dialog is open");
        if (mModel.locked) return reject("the screen is locked");
        if (f.kind == text::Kind::Password) f.value.clear();
        const bool same = mModel.field.task == f.task && mModel.field.kind == f.kind && mModel.field.enter == f.enter && mModel.field.x == f.x &&
                          mModel.field.y == f.y && mModel.keyboard.up();
        mModel.field = f;
        mKeysAway = false;
        // Tapping about in one field must not throw its shift or its symbols away.
        if (!same) mKeyboard.setField(f.kind, f.enter);
        keysChanged();
        emit("text.focus", {{"task", str(f.task)}, {"dialog", "0"}, {"kind", text::kindName(f.kind)}, {"enter", text::enterName(f.enter)}});
        showKeyboard();
        return true;
    }

    bool ShellService::reportField(const Command &c)
    {
        FieldModel f = mModel.field;
        std::string error;
        int task = 0;
        bool holds = false;
        for (const auto &v : c.fields)
        {
            if (v.first == "task") { task = std::atoi(v.second.c_str()); continue; }
            if (v.first == "text" && f.kind == text::Kind::Password) return reject("a password's text is not for the shell");
            holds = holds || v.first == "length" || v.first == "text";
            if (!fieldPart(f, v, error)) return reject(error);
        }
        if (!mModel.field.focused() || task != mModel.field.task) return reject("task " + str(task) + " has no text field with the focus");
        // A dialog's text is the service's own; only its place comes from the host.
        if (holds && f.dialog) return reject("the text of a dialog is typed, not reported");
        const bool other = f.length != mModel.field.length || f.value != mModel.field.value;
        mModel.field = f;
        changed();
        if (holds && other) fieldChanged();
        return true;
    }

    void ShellService::fieldChanged()
    {
        const FieldModel &f = mModel.field;
        Fields out = {{"task", str(f.task)}, {"dialog", str(f.dialog)}, {"length", str(f.length)}};
        if (f.kind != text::Kind::Password) out.push_back({"text", f.value});
        emit("text.changed", out);
    }

    bool ShellService::insertText(const std::string &given)
    {
        const std::string s = text::clean(given);
        if (s.empty()) return true;
        if (mModel.field.task) { if (mTextSink) mTextSink(mModel.field.task, "insert", s); return true; }
        if (!mModel.field.dialog) return false;
        text::TextEdit &e = mModel.dialogs.front().edit;
        if (!e.insert(s)) return false;
        mModel.field.length = e.length();
        if (e.kind != text::Kind::Password) mModel.field.value = e.text;
        changed();
        fieldChanged();
        return true;
    }

    bool ShellService::editKey(const std::string &name)
    {
        bool known = name == "enter" || name == "tab";
        text::TextEdit probe;
        if (mModel.field.kind == text::Kind::Terminal) known = text::isTerminalKey(name);
        else if (!known) probe.key(name, known);
        if (!known) return false;
        if (mModel.field.task) { if (mTextSink) mTextSink(mModel.field.task, "key", name); return true; }
        if (!mModel.field.dialog || name == "tab") return true;
        if (name == "enter") { closeDialog(0, "ok"); return true; }
        text::TextEdit &e = mModel.dialogs.front().edit;
        const bool other = e.key(name, known);
        mModel.field.length = e.length();
        if (e.kind != text::Kind::Password) mModel.field.value = e.text;
        changed();
        if (other) fieldChanged();
        return true;
    }

    void ShellService::apply(const std::vector<KeyAct> &acts)
    {
        keysChanged();
        for (const KeyAct &a : acts)
        {
            // Enter may close the field; what came after it was meant for that field too.
            if (!mModel.field.focused()) return;
            switch (a.role)
            {
            case KeyRole::Char:
            case KeyRole::Space: insertText(a.text); break;
            case KeyRole::Backspace: editKey("backspace"); break;
            case KeyRole::Enter: editKey("enter"); break;
            case KeyRole::Hide: mKeysAway = true; mKeyboard.hide(); keysChanged(); break;
            case KeyRole::Layout:
            {
                const std::vector<KeyLayout> &all = keyLayouts();
                size_t i = 0;
                while (i < all.size() && std::string(mKeyboard.layout()) != all[i].id) ++i;
                std::string error;
                applySetting("keyboard-layout", all[(i + 1) % all.size()].id, error);
                break;
            }
            default: break;
            }
        }
    }

    // ── apps and the media cards ─────────────────────────────────────────────────────────────

    void ShellService::tellPage(Task &t)
    {
        if (t.page.empty() || !t.connected) return;
        const std::string page = t.page;
        t.page.clear();
        emit("app.page", {{"task", str(t.id)}, {"app", t.appId}, {"page", page}});
    }

    bool ShellService::launch(const std::string &appId, const std::string &page)
    {
        if (!mModel.app(appId)) return reject("no such app '" + appId + "'");
        setShade(false);
        for (Task &t : mModel.tasks)
            if (t.appId == appId)
            {
                const int id = t.id;
                t.page = page;
                setNav(NavState::App, id);  // reorders the tasks: look it up again
                if (Task *now = task(id)) tellPage(*now);
                return true;
            }
        Task t;
        t.id = mNextTask++;
        t.appId = appId;
        t.page = page;
        mModel.tasks.insert(mModel.tasks.begin(), t);
        changed();
        emit("task.spawn", {{"task", str(t.id)}, {"app", appId}});
        setNav(NavState::App, t.id);
        return true;
    }

    bool ShellService::openCard(const std::string &name)
    {
        static const struct { const char *card, *app, *page; } kCards[] = {
            {"audio", "synos.patchbay", "audio"}, {"video", "synos.camera", "video"}, {"clock", "", "midi"}};
        for (const auto &c : kCards)
        {
            if (name != c.card) continue;
            if (mModel.app(c.app)) return launch(c.app, "");
            if (mModel.app("synos.settings")) return launch("synos.settings", c.page);
            return reject("nothing is installed that shows " + name);
        }
        return reject("no such card '" + name + "' — audio, video or clock");
    }

    bool ShellService::serviceReport(const Command &c)
    {
        AudioState audio = mModel.audio;
        VideoState video = mModel.video;
        ClockState clock = mModel.clock;
        ServiceState guard = mModel.guard;
        NetState net = mModel.net;
        std::string service, error;
        const std::string *running = nullptr;
        for (const auto &f : c.fields)
        {
            if (f.first == "service") service = f.second;
            if (f.first == "running") running = &f.second;
        }
        ServiceState *base = service == "audio" ? &audio : service == "video" ? &video : service == "clock" ? (ServiceState *)&clock
                             : service == "guard" ? &guard : service == "net" ? (ServiceState *)&net : nullptr;
        if (!base) return reject("unknown service '" + service + "' — audio, video, clock, guard or net");
        const bool was = base->running;
        if (running && *running == "false")
        {
            // What a stopped service last said is not a fact any more.
            if (base == &audio) audio = AudioState{};
            else if (base == &video) video = VideoState{};
            else if (base == &clock) clock = ClockState{};
            else if (base == &net) net = NetState{};
            else guard = ServiceState{};
        }
        const auto number = [&](const Fields::value_type &f, double &out) {
            char *end = nullptr;
            const double n = std::strtod(f.second.c_str(), &end);
            if (f.second.empty() || *end || !std::isfinite(n)) { error = service + "." + f.first + " must be a number, got '" + f.second + "'"; return; }
            out = n;
        };
        const auto whole = [&](const Fields::value_type &f, int &out) {
            double n = 0;
            number(f, n);
            if (error.empty()) out = (int)std::clamp(n, -1e9, 1e9);
        };
        const auto flag = [&](const Fields::value_type &f, bool &out) {
            if (f.second != "true" && f.second != "false") error = service + "." + f.first + " must be true or false, got '" + f.second + "'";
            else out = f.second == "true";
        };
        for (const auto &f : c.fields)
        {
            const std::string &k = f.first;
            if (k == "service") continue;
            else if (k == "running") flag(f, base->running);
            else if (k == "available") flag(f, base->available);
            else if (k == "reason") base->reason = plain(f.second);
            else if (base == &audio && k == "rate") number(f, audio.rate);
            else if (base == &audio && k == "quantum") number(f, audio.quantum);
            else if (base == &audio && k == "latency_ms") number(f, audio.latencyMs);
            else if (base == &audio && k == "xruns") whole(f, audio.xruns);
            else if (base == &audio && k == "output") audio.output = plain(f.second);
            else if (base == &video && k == "recording") flag(f, video.recording);
            else if (base == &video && k == "source") video.source = plain(f.second);
            else if (base == &video && k == "width") whole(f, video.width);
            else if (base == &video && k == "height") whole(f, video.height);
            else if (base == &video && k == "fps") number(f, video.fps);
            else if (base == &video && k == "elapsed_s") number(f, video.elapsedS);
            else if (base == &clock && k == "bpm") number(f, clock.bpm);
            else if (base == &clock && k == "playing") flag(f, clock.playing);
            else if (base == &clock && k == "bar") whole(f, clock.bar);
            else if (base == &clock && k == "beat") whole(f, clock.beat);
            else if (base == &clock && k == "signature") clock.signature = plain(f.second);
            else if (base == &net && k == "wifi") net.wifi = plain(f.second);
            else if (base == &net && k == "bluetooth") net.bluetooth = plain(f.second);
            else error = "unknown key '" + k + "' for service " + service;
            if (!error.empty()) return reject(error);
        }
        const bool is = base->running;
        mModel.audio = audio;
        mModel.video = video;
        mModel.clock = clock;
        mModel.guard = guard;
        mModel.net = net;
        changed();
        if (was != is) emit("service.changed", {{"service", service}, {"running", is ? "true" : "false"}});
        return true;
    }

    SystemState ShellService::systemState() const
    {
        SystemState s;
        s.nav = mModel.nav;
        s.shadeOpen = mModel.shadeOpen;
        s.live = mModel.live;
        s.locked = mModel.locked;
        s.modal = !mModel.dialogs.empty();
        s.held = mModel.keyboard.popup.open;
        s.shadeExtent = mModel.shadeExtent;
        s.w = mModel.screenW;
        s.h = mModel.screenH;
        return s;
    }

    void ShellService::back()
    {
        if (mModel.locked) return;
        if (mModel.keyboard.up() && !mModel.shadeOpen) { apply({{KeyRole::Hide, ""}}); return; }
        if (!mModel.dialogs.empty()) { closeDialog(0, "cancel"); return; }
        if (mModel.shadeOpen) { setShade(false); return; }
        if (mModel.nav == NavState::Recents)
        {
            setNav(task(mModel.focusedTask) ? NavState::App : NavState::Home, mModel.focusedTask);
            return;
        }
        if (mModel.nav == NavState::App)
        {
            const Task *t = task(mModel.focusedTask);
            // An app that has not attached yet cannot answer, so Back cannot wait on it.
            if (t && t->connected) emit("task.back", {{"task", std::to_string(t->id)}});
            else if (mModel.live) hint("back");
            else setNav(NavState::Home, mModel.focusedTask);
        }
    }

    bool ShellService::applySetting(const std::string &key, const std::string &value, std::string &error)
    {
        for (const SettingSpec &s : settingSpecs())
        {
            if (key != s.key) continue;
            std::string v = value;
            const std::string type = s.type;
            if (type == "info") { error = key + " is told by the shell and cannot be set"; return false; }
            if (key == "display" && v.empty()) { error = "display must be auto, a number or a display's name"; return false; }
            if (type == "bool")
            {
                if (v == "on" || v == "1") v = "true";
                if (v == "off" || v == "0") v = "false";
                if (v != "true" && v != "false") { error = key + " must be true or false, got '" + value + "'"; return false; }
            }
            else if (type == "number")
            {
                char *end = nullptr;
                const double n = std::strtod(v.c_str(), &end);
                if (v.empty() || !end || *end) { error = key + " must be a number, got '" + value + "'"; return false; }
                if (n < s.min || n > s.max)
                {
                    std::ostringstream o;
                    o << key << " must be between " << s.min << " and " << s.max << ", got " << value;
                    error = o.str();
                    return false;
                }
                std::ostringstream o;
                o << n;
                v = o.str();
            }
            else if (type == "color")
            {
                bool ok = v.size() == 7 && v[0] == '#';
                for (size_t i = 1; ok && i < v.size(); ++i) ok = std::isxdigit((unsigned char)v[i]) != 0;
                if (!ok) { error = key + " must be #RRGGBB, got '" + value + "'"; return false; }
            }
            else if (type == "choice" && (v.empty() || v.find('|') != std::string::npos ||
                                          ("|" + std::string(s.choices) + "|").find("|" + v + "|") == std::string::npos))
            {
                error = key + " must be one of " + s.choices + ", got '" + value + "'";
                return false;
            }
            if (mModel.settings[key] != v)
            {
                mModel.settings[key] = v;
                changed();
                if (key == "keyboard-layout") { mKeyboard.setLayout(v); keysChanged(); }
                emit("setting.changed", {{"key", key}, {"value", v}});
            }
            return true;
        }
        // An unknown key is an error naming the key — never a quiet success (cosmo D-59).
        error = "unknown setting '" + key + "'";
        return false;
    }

    void ShellService::applyGesture(GestureKind kind, GestureResult result)
    {
        switch (result)
        {
        case GestureResult::Home: setNav(NavState::Home, mModel.focusedTask); break;
        case GestureResult::Recents: setNav(NavState::Recents, mModel.focusedTask); break;
        case GestureResult::Back: back(); break;
        case GestureResult::ShadeOpened: setShade(true); break;
        case GestureResult::ShadeClosed: setShade(false); break;
        case GestureResult::Unlocked: setLocked(false); break;
        case GestureResult::Cancelled: break;
        }
        (void)kind;
    }

    bool ShellService::run(const std::string &text)
    {
        Command c;
        std::string error, line = text;
        Origin origin = Origin::User;
        if (!takeOrigin(line, origin, error) || !parseCommand(line, c, error)) return reject(error);
        c.origin = origin;
        return dispatch(c);
    }

    /** What the Navigator made of a sample, or of time passing, becomes model and events. */
    void ShellService::afterTouch(GestureKind before)
    {
        if (mLastTouch.claimedNow)
        {
            emit("gesture.begin", {{"kind", gestureName(mNavigator.gesture().kind)}});
            // The app is about to shrink or go; a keyboard left standing over that would belong to nothing.
            if (mNavigator.gesture().kind == GestureKind::Home && mModel.keyboard.up()) apply({{KeyRole::Hide, ""}});
        }
        if (mLastTouch.ended)
        {
            // Clear the live gesture BEFORE applying its result, so the nav.changed a view
            // hears already describes a model with no finger on it.
            mModel.gesture = GestureModel{};
            changed();
            emit("gesture.end", {{"kind", gestureName(before)}, {"result", resultName(mLastTouch.result)}});
            applyGesture(before, mLastTouch.result);
        }
        else if (mNavigator.active())
        {
            mModel.gesture = mNavigator.gesture();
            changed();
        }
    }

    bool ShellService::dispatch(const Command &c)
    {
        const auto name = [&] {
            for (const CommandSpec &s : commandSpecs())
                if (s.kind == c.kind) return std::string(s.name);
            return std::string();
        };
        if (c.origin == Origin::Agent)
        {
            const bool mark = c.kind == CommandKind::AgentAttach || c.kind == CommandKind::AgentDetach;
            if (mModel.live && !mark) return refuseAgent(name(), "live");
            if (c.kind == CommandKind::DialogAnswer) return refuseAgent(name(), "screen");
            const bool types = c.kind == CommandKind::KeyboardKey || c.kind == CommandKind::KeyboardType || c.kind == CommandKind::HardwareKey ||
                               c.kind == CommandKind::HardwareType || c.kind == CommandKind::TextSelect || c.kind == CommandKind::TextReport;
            if ((types || c.kind == CommandKind::Touch) && !mModel.dialogs.empty()) return refuseAgent(name(), "screen");
        }
        // A touch sample, the time and a service's report are not user-level commands; they must not
        // clear the error a previous command left for whoever comes to read it.
        if (c.kind != CommandKind::Touch && c.kind != CommandKind::Tick && c.kind != CommandKind::ServiceReport &&
            c.kind != CommandKind::DisplayReport && c.kind != CommandKind::BatteryReport && c.kind != CommandKind::ShadeExtent && !mModel.lastError.empty())
        {
            mModel.lastError.clear();
            changed();
        }
        switch (c.kind)
        {
        case CommandKind::AppLaunch: return launch(c.id, c.page);
        case CommandKind::AppClose:
        case CommandKind::TaskExited:
        {
            Task *t = task(c.number);
            if (!t) return reject("no such task " + std::to_string(c.number));
            const std::string app = t->appId;
            const int id = t->id;
            if (c.kind == CommandKind::AppClose) emit("task.kill", {{"task", std::to_string(id)}});
            mModel.tasks.erase(mModel.tasks.begin() + (t - mModel.tasks.data()));
            changed();
            emit("task.closed", {{"task", std::to_string(id)}, {"app", app}});
            for (size_t i = mModel.dialogs.size(); i-- > 0;)
                if (mModel.dialogs[i].task == id) closeDialog(i, "cancel");
            if (mModel.focusedTask == id)
            {
                // Closing the front card in recents keeps the user in recents while cards remain.
                const int next = mModel.tasks.empty() ? 0 : mModel.tasks.front().id;
                if (mModel.nav == NavState::Recents && next) setNav(NavState::Recents, next);
                else setNav(NavState::Home, 0);
            }
            return true;
        }
        case CommandKind::AppsRescan:
            if (mScanner)
            {
                mModel.apps = mScanner();
                std::sort(mModel.apps.begin(), mModel.apps.end(),
                          [](const AppInfo &a, const AppInfo &b) { return a.name < b.name; });
                changed();
            }
            emit("apps.changed", {{"count", std::to_string(mModel.apps.size())}});
            return true;
        case CommandKind::NavHome:
            setShade(false);
            setNav(NavState::Home, mModel.focusedTask);
            return true;
        case CommandKind::NavBack:
            back();
            return true;
        case CommandKind::NavRecents:
            setShade(false);
            setNav(NavState::Recents, mModel.focusedTask);
            return true;
        case CommandKind::TaskFocus:
            if (!task(c.number)) return reject("no such task " + std::to_string(c.number));
            setShade(false);
            setNav(NavState::App, c.number);
            return true;
        case CommandKind::TaskConnected:
        {
            Task *t = task(c.number);
            if (!t) return reject("no such task " + std::to_string(c.number));
            t->connected = true;
            changed();
            syncTaskStates();
            tellPage(*t);
            return true;
        }
        case CommandKind::TaskBackUnhandled:
            if (!task(c.number)) return reject("no such task " + std::to_string(c.number));
            if (mModel.nav == NavState::App && mModel.focusedTask == c.number)
            {
                if (mModel.live) hint("back");
                else setNav(NavState::Home, c.number);
            }
            return true;
        case CommandKind::ShadeClose: setShade(false); return true;
        case CommandKind::ShadeOpen:
        case CommandKind::ShadeToggle:
            if (mModel.locked) return reject("the screen is locked");
            setShade(c.kind == CommandKind::ShadeOpen || !mModel.shadeOpen);
            return true;
        case CommandKind::ShadeExtent:
            mModel.shadeExtent = std::max(0, c.number);
            return true;
        case CommandKind::Live: setLive(c.on); return true;
        case CommandKind::Lock: setLocked(true); return true;
        case CommandKind::Unlock: setLocked(false); return true;
        case CommandKind::AgentAttach:
        case CommandKind::AgentDetach:
            if (c.kind == CommandKind::AgentDetach && mModel.agents == 0) return reject("no agent is attached");
            mModel.agents += c.kind == CommandKind::AgentAttach ? 1 : -1;
            changed();
            emit("agent.changed", {{"count", std::to_string(mModel.agents)}});
            return true;
        case CommandKind::ToastShow:
        {
            Toast t;
            std::string error;
            for (const auto &f : c.fields)
            {
                int task = 0;
                if (f.first == "text") t.text = plain(f.second);
                else if (f.first == "kind") t.kind = f.second;
                else if (f.first == "task")
                {
                    if (!frontTask(f.second, task, error)) return reject(error);
                    t.app = mModel.task(task)->appId;
                }
                else return reject("unknown toast field '" + f.first + "'");
            }
            if (t.text.empty()) return reject("a toast needs a text");
            if (t.kind != "info" && t.kind != "warning" && t.kind != "error")
                return reject("kind must be info, warning or error, got '" + t.kind + "'");
            t.id = mNextToast++;
            queueToast(std::move(t));
            return true;
        }
        case CommandKind::DialogAsk: return askDialog(c);
        case CommandKind::DialogAnswer:
            for (size_t i = 0; i < mModel.dialogs.size(); ++i)
            {
                const Dialog &d = mModel.dialogs[i];
                if (d.id != c.number) continue;
                const int n = std::atoi(c.id.c_str());
                const bool option = n >= 1 && n <= (int)d.options.size() && c.id == std::to_string(n);
                if (c.id != "cancel" && !option && !(c.id == "ok" && d.options.empty()))
                    return reject("dialog " + std::to_string(d.id) + " has no answer '" + c.id + "'");
                closeDialog(i, c.id);
                return true;
            }
            return reject("no such dialog " + std::to_string(c.number));
        case CommandKind::CardOpen: return openCard(c.id);
        case CommandKind::Transport:
        {
            if (c.id != "play" && c.id != "stop" && c.id != "toggle") return reject("transport must be play, stop or toggle, got '" + c.id + "'");
            if (!mModel.clock.running) return reject("synos-clock is not running");
            emit("service.send", {{"service", "clock"}, {"line", c.id != "toggle" ? c.id : mModel.clock.playing ? "stop" : "play"}});
            return true;
        }
        case CommandKind::ServiceReport: return serviceReport(c);
        case CommandKind::DisplayReport:
            // The host's own knowledge, kept with the settings so that apps hear it the same way.
            if (mModel.settings["displays"] != c.id)
            {
                mModel.settings["displays"] = c.id;
                changed();
                emit("setting.changed", {{"key", "displays"}, {"value", c.id}});
            }
            return true;
        case CommandKind::BatteryReport:
        {
            BatteryState b;
            for (const auto &f : c.fields)
            {
                char *end = nullptr;
                const double n = std::strtod(f.second.c_str(), &end);
                if (f.first == "present" && (f.second == "true" || f.second == "false")) b.present = f.second == "true";
                else if (f.first == "percent" && !f.second.empty() && !*end && n >= 0 && n <= 100) b.percent = (int)std::lround(n);
                else if (f.first == "state" && (f.second == "charging" || f.second == "discharging" || f.second == "full" || f.second == "idle" || f.second == "unknown")) b.state = f.second;
                else return reject("battery: " + f.first + "=" + f.second + " is not a value it can have");
            }
            if (!b.present) b = BatteryState{};
            const BatteryState &was = mModel.battery;
            if (b.present == was.present && b.percent == was.percent && b.state == was.state) return true;
            mModel.battery = b;
            changed();
            emit("battery.changed", {{"present", b.present ? "true" : "false"}, {"percent", str(b.percent)}, {"state", b.state}});
            return true;
        }
        case CommandKind::Tick:
        {
            mNowMs = c.timeMs;
            const KeyboardPhase phase = mModel.keyboard.phase;
            std::vector<KeyAct> acts;
            if (mKeyboard.needsTick() && mKeyboard.tick(c.timeMs, acts)) apply(acts);
            if (mModel.keyboard.phase != phase && mModel.keyboard.phase == KeyboardPhase::Shown)
                emit("keyboard.shown", {{"layer", layerName(mModel.keyboard.layer)}, {"height", str((int)mModel.keyboard.height)}});
            if (mModel.keyboard.phase != phase && mModel.keyboard.phase == KeyboardPhase::Hidden) emit("keyboard.hidden");
            const GestureKind before = mNavigator.gesture().kind;
            if (before == GestureKind::Leave)
            {
                const Navigator::Feed kept = mLastTouch;
                mLastTouch = mNavigator.tick(c.timeMs);
                afterTouch(before);
                mLastTouch = kept;  // the host reads this one about its own last sample
            }
            pumpToasts(c.timeMs);
            return true;
        }
        case CommandKind::Set:
        {
            // All or nothing: validate every pair before applying any, so a typo in the second
            // key cannot leave the first one half-applied behind a "rejected".
            std::string error;
            for (const auto &f : c.fields)
            {
                bool known = false;
                for (const SettingSpec &s : settingSpecs()) known = known || f.first == s.key;
                if (!known) return reject("unknown setting '" + f.first + "'");
            }
            const std::map<std::string, std::string> before = mModel.settings;
            std::vector<Sink> held;
            held.swap(mSinks);  // hold events until the whole line is known to be valid
            bool ok = true;
            for (const auto &f : c.fields) ok = ok && applySetting(f.first, f.second, error);
            mSinks.swap(held);
            if (!ok)
            {
                mModel.settings = before;
                mKeyboard.setLayout(before.at("keyboard-layout"));
                keysChanged();
                return reject(error);
            }
            for (const auto &kv : mModel.settings)
                if (before.at(kv.first) != kv.second)
                    emit("setting.changed", {{"key", kv.first}, {"value", kv.second}});
            return true;
        }
        case CommandKind::NotifyPost:
        {
            Notification n;
            bool show = false;
            for (const auto &f : c.fields)
            {
                if (f.first == "title") n.title = plain(f.second);
                else if (f.first == "body") n.body = plain(f.second);
                else if (f.first == "app") n.app = plain(f.second);
                else if (f.first == "show" && (f.second == "true" || f.second == "false")) show = f.second == "true";
                else return reject("unknown notification field '" + f.first + "'");
            }
            if (n.title.empty()) return reject("a notification needs a title");
            n.id = mNextNotification++;
            // In Live mode the notification itself waits; there is no need to say it twice when it ends.
            if (show && !mModel.live && mModel.settings["dnd"] != "true") ownToast("info", n.body.empty() ? n.title : n.title + " \xC2\xB7 " + n.body);
            postNotification(std::move(n));
            return true;
        }
        case CommandKind::NotifyDismiss:
        {
            auto it = std::find_if(mModel.notifications.begin(), mModel.notifications.end(),
                                   [&](const Notification &n) { return n.id == c.number; });
            if (it == mModel.notifications.end()) return reject("no such notification " + std::to_string(c.number));
            mModel.notifications.erase(it);
            changed();
            emit("notify.dismissed", {{"id", std::to_string(c.number)}});
            return true;
        }
        case CommandKind::NotifyClear:
        {
            const std::vector<Notification> gone = mModel.notifications;
            mModel.notifications.clear();
            changed();
            for (const Notification &n : gone) emit("notify.dismissed", {{"id", std::to_string(n.id)}});
            return true;
        }
        case CommandKind::Touch:
        {
            GestureKind before = mNavigator.gesture().kind;
            mNowMs = c.touch.tMs;
            const bool down = c.touch.kind == TouchSample::Kind::Down;
            if (down)
            {
                mKeyboard.setHardware(false);
                // A keyboard on its way out still takes the finger, or a second tap on Done would
                // press what has just come out from under it.
                mOnKeys = mModel.keyboard.phase != KeyboardPhase::Hidden && !mModel.locked && !mModel.shadeOpen &&
                          c.touch.y >= mModel.screenH - mModel.keyboard.height;
                keysChanged();
            }
            mLastTouch = mNavigator.feed(c.touch, systemState());
            if (mLastTouch.claimedNow) before = mNavigator.gesture().kind;
            const bool swipe = std::hypot(mModel.gesture.dx, mModel.gesture.dy) > gesture::kSlop;
            if (mOnKeys)
            {
                std::vector<KeyAct> acts;
                if (mLastTouch.consumed || c.touch.kind == TouchSample::Kind::Cancel) mKeyboard.cancel();
                else if (down) { if (mModel.keyboard.up()) mKeyboard.down(c.touch.x, c.touch.y, c.touch.tMs, acts); }
                else if (c.touch.kind == TouchSample::Kind::Move) mKeyboard.move(c.touch.x, c.touch.y, c.touch.tMs);
                else mKeyboard.up(c.touch.x, c.touch.y, c.touch.tMs, acts);
                apply(acts);
            }
            afterTouch(before);
            // The bar was let go too early, or swiped: say what does work.
            if (mLastTouch.ended && before == GestureKind::Leave && mLastTouch.result == GestureResult::Cancelled &&
                c.touch.kind == TouchSample::Kind::Up)
                hint(swipe ? "swipe" : "tap");
            return true;
        }
        case CommandKind::Screen:
            if (c.w < 200 || c.h < 200) return reject("screen must be at least 200 by 200");
            mModel.screenW = c.w;
            mModel.screenH = c.h;
            mKeyboard.setScreen(c.w, c.h);
            keysChanged();
            emit("screen.changed", {{"w", std::to_string((int)c.w)}, {"h", std::to_string((int)c.h)}});
            return true;
        case CommandKind::KeyboardShow:
            if (!mModel.field.focused()) return reject("no text field has the focus");
            if (mModel.locked) return reject("the screen is locked");
            mKeysAway = false;
            mKeyboard.setHardware(false);
            keysChanged();
            showKeyboard();
            return true;
        case CommandKind::KeyboardHide:
            mKeysAway = mModel.field.focused();
            mKeyboard.hide();
            keysChanged();
            return true;
        case CommandKind::KeyboardLayout:
        {
            std::string error;
            return applySetting("keyboard-layout", c.id, error) || reject(error);
        }
        case CommandKind::KeyboardKey:
        case CommandKind::KeyboardType:
        case CommandKind::HardwareKey:
        case CommandKind::HardwareType:
        {
            if (!mModel.field.focused() || mModel.locked) return reject("no text field has the focus");
            if (c.kind == CommandKind::HardwareKey || c.kind == CommandKind::HardwareType)
            {
                mKeyboard.setHardware(true);
                mKeyboard.hide();
                keysChanged();
                // Named, not typed: a rejection must not repeat what may be a password.
                if (c.kind == CommandKind::HardwareKey) return editKey(c.id) || reject("no such key '" + c.id + "'");
                insertText(c.id);
                return true;
            }
            if (c.kind == CommandKind::KeyboardKey)
            {
                std::vector<KeyAct> acts;
                if (mKeyboard.press(c.id, mNowMs, acts)) { apply(acts); return true; }
                if (c.id != "tab" && editKey(c.id)) return true;
                return reject(std::string("no such key") + (mModel.field.kind == text::Kind::Password ? "" : " '" + c.id + "'") + " on the " +
                              layerName(mModel.keyboard.layer) + " layer");
            }
            for (size_t i = 0; i < c.id.size() && mModel.field.focused();)
            {
                const size_t e = text::stepAfter(c.id, i);
                if (!insertText(c.id.substr(i, e - i))) return reject("this field does not take that text");
                i = e;
            }
            return true;
        }
        case CommandKind::TextFocus: return focusField(c);
        case CommandKind::TextBlur:
            if (mModel.field.task == c.number && c.number) dropField(false);
            return true;
        case CommandKind::TextReport: return reportField(c);
        case CommandKind::TextSelect:
            if (!mModel.field.dialog) return reject("no dialog asks for a text");
            mModel.dialogs.front().edit.select((size_t)std::max(0.0, c.w), (size_t)std::max(0.0, c.h));
            changed();
            return true;
        }
        return reject("unhandled command");
    }

    std::string ShellService::settingsText() const
    {
        std::string out;
        for (const SettingSpec &s : settingSpecs())
            if (std::string(s.type) != "info")  // what the host tells is not a choice to remember
                out += std::string(s.key) + "=" + quoteValue(mModel.settings.at(s.key)) + "\n";
        return out;
    }

    std::string ShellService::dump(bool full) const
    {
        std::ostringstream o;
        o << "screen " << mModel.screenW << " " << mModel.screenH << "\n";
        o << "nav " << navName(mModel.nav) << " task=" << mModel.focusedTask << "\n";
        o << "shade " << (mModel.shadeOpen ? "open" : "closed") << "\n";
        // The model keys other programs read, spelled as every synos service spells them.
        const auto yes = [](bool b) { return b ? "true" : "false"; };
        o << "live=" << yes(mModel.live) << "\nlocked=" << yes(mModel.locked) << "\nagent=" << mModel.agents << "\n";
        for (const AppInfo &a : mModel.apps)
            o << "app " << a.id << " name=" << quoteValue(a.name) << " version=" << quoteValue(a.version)
              << " category=" << categoryName(a.category) << (a.system ? " system" : "") << "\n";
        for (const Task &t : mModel.tasks)
            o << "task " << t.id << " app=" << t.appId << " state=" << taskStateName(t.state) << "\n";
        for (const Notification &n : mModel.notifications)
            o << "notification " << n.id << " app=" << quoteValue(n.app) << " title=" << quoteValue(n.title)
              << " body=" << quoteValue(n.body) << "\n";
        for (const Notification &n : mModel.held)
            o << "held id=" << n.id << " app=" << quoteValue(n.app) << " title=" << quoteValue(n.title)
              << " body=" << quoteValue(n.body) << "\n";
        const auto toast = [&](const char *where, const Toast &t) {
            o << "toast id=" << t.id << " where=" << where << " app=" << quoteValue(t.app) << " kind=" << t.kind << " text=" << quoteValue(t.text) << "\n";
        };
        if (mModel.toast.id) toast("shown", mModel.toast);
        for (const Toast &t : mModel.toastQueue) toast("waiting", t);
        for (const Toast &t : mModel.heldToasts) toast("held", t);
        for (const Dialog &d : mModel.dialogs)
        {
            o << "dialog id=" << d.id << " task=" << d.task << " name=" << quoteValue(d.name) << " title=" << quoteValue(d.title)
              << " body=" << quoteValue(d.body) << " ok=" << quoteValue(d.ok) << " cancel=" << quoteValue(d.cancel) << " danger=" << yes(d.danger);
            if (d.asksText) o << " style=text kind=" << text::kindName(d.edit.kind);
            for (const std::string &v : d.options) o << " option=" << quoteValue(v);
            o << "\n";
        }
        const FieldModel &f = mModel.field;
        const KeyboardModel &kb = mModel.keyboard;
        o << "keyboard=" << phaseName(kb.phase) << "\nkeyboard.layer=" << layerName(kb.layer) << "\nkeyboard.shift=" << shiftName(kb.shift)
          << "\nkeyboard.layout=" << mKeyboard.layout() << "\nkeyboard.hardware=" << yes(kb.hardware) << "\n";
        o << "text.task=" << f.task << "\ntext.dialog=" << f.dialog << "\ntext.kind=" << (f.focused() ? text::kindName(f.kind) : "none") << "\n";
        if (f.focused())
        {
            o << "text.enter=" << text::enterName(f.enter) << "\ntext.length=" << f.length << "\n";
            if (f.kind != text::Kind::Password) o << "text.value=" << quoteValue(f.value) << "\n";
            if (full) o << "text.rect=\"" << f.x << " " << f.y << " " << f.w << " " << f.h << "\"\n";
        }
        if (full) o << "keyboard.height=" << kb.height << "\n";
        // Positions depend on when you look, so only the full form has them.
        const auto service = [&](const char *name, const ServiceState &s, const std::string &rest) {
            o << "service name=" << name << " running=" << yes(s.running);
            if (s.running) o << " available=" << yes(s.available) << " reason=" << quoteValue(s.reason) << rest;
            o << "\n";
        };
        std::ostringstream a, v, c;
        a << " rate=" << mModel.audio.rate << " quantum=" << mModel.audio.quantum << " latency_ms=" << mModel.audio.latencyMs
          << " xruns=" << mModel.audio.xruns << " output=" << quoteValue(mModel.audio.output);
        v << " recording=" << yes(mModel.video.recording) << " source=" << quoteValue(mModel.video.source) << " width=" << mModel.video.width
          << " height=" << mModel.video.height << " fps=" << mModel.video.fps;
        c << " bpm=" << mModel.clock.bpm << " playing=" << yes(mModel.clock.playing) << " signature=" << quoteValue(mModel.clock.signature);
        if (full)
        {
            v << " elapsed_s=" << mModel.video.elapsedS;
            c << " bar=" << mModel.clock.bar << " beat=" << mModel.clock.beat;
        }
        service("audio", mModel.audio, a.str());
        service("video", mModel.video, v.str());
        service("clock", mModel.clock, c.str());
        service("guard", mModel.guard, "");
        service("net", mModel.net, " wifi=" + quoteValue(mModel.net.wifi) + " bluetooth=" + quoteValue(mModel.net.bluetooth));
        o << "battery present=" << yes(mModel.battery.present);
        if (mModel.battery.present) o << " percent=" << mModel.battery.percent << " state=" << mModel.battery.state;
        o << "\n";
        for (const SettingSpec &s : settingSpecs())
            o << "setting " << s.key << "=" << quoteValue(mModel.settings.at(s.key)) << "\n";
        if (!mModel.lastError.empty()) o << "error " << quoteValue(mModel.lastError) << "\n";
        return o.str();
    }

    std::string ShellService::get(const std::string &key) const
    {
        const auto setting = mModel.settings.find(key);
        if (setting != mModel.settings.end()) return key + "=" + quoteValue(setting->second) + "\n";
        std::istringstream in(dump(true));
        std::string out;
        for (std::string l; std::getline(in, l);)
            if (!key.empty() && l.compare(0, key.size(), key) == 0 && l.size() > key.size() && (l[key.size()] == ' ' || l[key.size()] == '=')) out += l + "\n";
        return out;
    }

    // ── the API document ─────────────────────────────────────────────────────────────────────

    static std::string jsonStr(const std::string &s)
    {
        std::string o = "\"";
        for (char c : s)
        {
            if (c == '"' || c == '\\') o += '\\';
            if (c == '\n') { o += "\\n"; continue; }
            o += c;
        }
        return o + "\"";
    }

    std::string apiJson()
    {
        std::ostringstream o;
        o << "{\n  \"app\": \"synos-shell\",\n  \"commands\": [\n";
        const auto &cs = commandSpecs();
        for (size_t i = 0; i < cs.size(); ++i)
            o << "    {\"name\": " << jsonStr(cs[i].name) << ", \"args\": " << jsonStr(cs[i].args)
              << ", \"readsOnly\": false, \"help\": " << jsonStr(cs[i].help) << "}" << (i + 1 < cs.size() ? "," : "") << "\n";
        o << "  ],\n  \"verbs\": [\n";
        const auto &vs = hostVerbSpecs();
        for (size_t i = 0; i < vs.size(); ++i)
            o << "    {\"name\": " << jsonStr(vs[i].name) << ", \"args\": " << jsonStr(vs[i].args) << ", \"readsOnly\": " << (vs[i].query ? "true" : "false")
              << ", \"help\": " << jsonStr(vs[i].help) << "}" << (i + 1 < vs.size() ? "," : "") << "\n";
        o << "  ],\n  \"origin\": {\"marker\": \"--origin agent\", \"refusal\": \"error: <command> refused reason=live|screen (<why>)\"},\n";
        o << "  \"events\": [\n";
        const auto &es = eventSpecs();
        for (size_t i = 0; i < es.size(); ++i)
            o << "    {\"name\": " << jsonStr(es[i].name) << ", \"fields\": " << jsonStr(es[i].fields)
              << ", \"help\": " << jsonStr(es[i].help) << "}" << (i + 1 < es.size() ? "," : "") << "\n";
        o << "  ],\n  \"settings\": [\n";
        const auto &ss = settingSpecs();
        for (size_t i = 0; i < ss.size(); ++i)
        {
            o << "    {\"key\": " << jsonStr(ss[i].key) << ", \"type\": " << jsonStr(ss[i].type)
              << ", \"default\": " << jsonStr(ss[i].def);
            if (std::string(ss[i].type) == "number") o << ", \"min\": " << ss[i].min << ", \"max\": " << ss[i].max;
            if (ss[i].choices[0]) o << ", \"choices\": " << jsonStr(ss[i].choices);
            o << ", \"help\": " << jsonStr(ss[i].help) << "}" << (i + 1 < ss.size() ? "," : "") << "\n";
        }
        o << "  ],\n  \"gestures\": {\"unit\": \"dp\", \"bottomZone\": " << gesture::kBottomZone
          << ", \"sideZone\": " << gesture::kSideZone << ", \"topZone\": " << gesture::kTopZone
          << ", \"shadeCloseZone\": " << gesture::kShadeCloseZone << ", \"slop\": " << gesture::kSlop
          << ", \"backCommit\": " << gesture::kBackCommit << ", \"minTravel\": " << gesture::kMinTravel
          << ", \"flingSpeed\": " << gesture::kFlingSpeed << ", \"recentsFraction\": " << gesture::kRecentsFraction
          << ", \"homeFraction\": " << gesture::kHomeFraction
          << ", \"leaveHoldMs\": " << gesture::kLeaveHoldMs << ", \"leaveDrift\": " << gesture::kLeaveDrift
          << ", \"unlockCommit\": " << gesture::kUnlockCommit << ", \"shadeHandle\": " << gesture::kShadeHandle << "},\n";
        o << "  \"dump\": [\"screen\", \"nav\", \"shade\", \"app\", \"task\", \"notification\", \"live\", \"locked\", \"agent\", \"held\", \"toast\", \"dialog\", \"keyboard\", \"keyboard.layer\", \"keyboard.shift\", \"keyboard.layout\", \"keyboard.hardware\", \"text.task\", \"text.dialog\", \"text.kind\", \"text.enter\", \"text.length\", \"text.value\", \"service\", \"setting\", \"error\"],\n";
        o << "  \"excludedFromDump\": [\"revision\", \"gesture\", \"video.elapsed_s\", \"clock.bar\", \"clock.beat\", \"text.rect\", \"keyboard.height\"]\n}\n";
        return o.str();
    }

    std::string apiMarkdown()
    {
        std::ostringstream o;
        o << "# synos-shell API\n\nGenerated by `synos-cc shell api`. Do not edit: a test regenerates and compares it.\n\n";
        o << "Lengths are dp. One command per line; a value with a space is written `key=\"two words\"`.\n\n";
        o << "## Commands\n\n| Command | Arguments | What it does |\n|---|---|---|\n";
        for (const CommandSpec &c : commandSpecs())
            o << "| `" << c.name << "` | " << (c.args[0] ? "`" + std::string(c.args) + "`" : "") << " | " << c.help << " |\n";
        o << "\n## Verbs of a running shell\n\nThe control socket and `--script` take these too. They act on the host, so `synos-cc run` does not have them. "
             "A query only looks.\n\n| Verb | Arguments | Query | What it does |\n|---|---|---|---|\n";
        for (const VerbSpec &v : hostVerbSpecs())
            o << "| `" << v.name << "` | " << (v.args[0] ? "`" + std::string(v.args) + "`" : "") << " | " << (v.query ? "yes" : "no") << " | " << v.help << " |\n";
        o << "\n## An agent's lines\n\nA program that acts for an agent puts `--origin agent ` in front of **every** line it sends: "
             "`--origin agent app launch synos.clock`. The mark belongs to the line, not to the connection, so it survives a reconnect. "
             "While `live=true` every line so marked is refused, except the queries above, `agent attach` / `agent detach`, and a `shot` "
             "to a new file inside the runtime directory (so an agent can look, and cannot overwrite anything). "
             "At any time an agent may not send `dialog answer`, nor type, touch or use a scripted finger while a dialog is open. "
             "It may type into an app's field.\n\n"
             "The refusal is one line, and an `agent.refused` event:\n\n"
             "```\nerror: app launch refused reason=live (Live mode is on: an agent may read, not change)\n"
             "error: dialog answer refused reason=screen (only the person at the screen may do this)\n```\n\n"
             "`agent attach` on the control socket counts as long as that connection is open; attach again after a reconnect.\n";
        o << "\n## Events\n\n| Event | Fields | When |\n|---|---|---|\n";
        for (const EventSpec &e : eventSpecs())
            o << "| `" << e.name << "` | `" << e.fields << "` | " << e.help << " |\n";
        o << "\n## Settings\n\n| Key | Type | Default | Range | Meaning |\n|---|---|---|---|---|\n";
        for (const SettingSpec &s : settingSpecs())
        {
            o << "| `" << s.key << "` | " << s.type << " | `" << s.def << "` | ";
            if (std::string(s.type) == "number") o << s.min << " to " << s.max;
            for (const char *p = s.choices; *p; ++p) o << (*p == '|' ? std::string(" or ") : std::string(1, *p));
            o << " | " << s.help << " |\n";
        }
        o << "\n## System gestures\n\n| Threshold | Value |\n|---|---|\n"
          << "| Bottom edge zone (Home, Recents) | " << gesture::kBottomZone << " dp |\n"
          << "| Side edge zone (Back, inside an app) | " << gesture::kSideZone << " dp |\n"
          << "| Top edge zone (shade) | " << gesture::kTopZone << " dp |\n"
          << "| Zone that closes an open shade | bottom " << gesture::kShadeCloseZone << " dp |\n"
          << "| Travel before the system claims the touch | " << gesture::kSlop << " dp |\n"
          << "| Sideways travel that means Back | " << gesture::kBackCommit << " dp |\n"
          << "| Upward speed that means Home | " << gesture::kFlingSpeed << " dp/s |\n"
          << "| Height that means Recents when released slowly | " << gesture::kRecentsFraction << " of the screen |\n"
          << "| Height that means Home at any speed | " << gesture::kHomeFraction << " of the screen |\n"
          << "| Live mode: rest on the bottom bar to leave an app | " << gesture::kLeaveHoldMs << " ms |\n"
          << "| ... without moving more than | " << gesture::kLeaveDrift << " dp |\n"
          << "| Height that lifts the lock screen | " << gesture::kUnlockCommit << " of the screen, or a tap |\n"
          << "| Strip at the panel's lower end that pushes it up | " << gesture::kShadeHandle << " dp |\n";
        o << "\n## State dump\n\n`synos-cc run` ends with it and `state` on a running shell's control socket replies with it, one line per fact: `screen`, `nav`, `shade`, `app`, `task`, "
             "`notification`, `live=`, `locked=`, `agent=`, `held`, `toast`, `dialog`, `keyboard=hidden|rising|shown|leaving`, `keyboard.layer=`, "
             "`keyboard.shift=off|once|locked`, `keyboard.layout=`, `keyboard.hardware=`, `text.task=`, `text.dialog=`, `text.kind=` (`none` when no field has the focus), "
             "`service`, `setting`, `error`. A field with the focus adds `text.enter=`, `text.length=` and `text.value=`; **a password has no `text.value`**. "
             "The revision counter, a gesture in flight and positions (video `elapsed_s`, clock `bar` and `beat`, `text.rect`, `keyboard.height`) are left out, so two dumps "
             "of the same state are identical.\n";
        return o.str();
    }
}
}
