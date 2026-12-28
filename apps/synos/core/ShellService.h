/*
 *  synos-shell — ShellService: THE application (R-CORE-1..5).
 *
 *  Commands in, a plain-data Model and an Event stream out. It decides everything a second front
 *  end would otherwise have to decide again: which task is in front, what a gesture means, when a
 *  task is paused, whether a setting's value is legal. It draws nothing, opens no file, starts no
 *  process — when a process must start it says so with an event (`task.spawn`) and the host does it.
 *
 *  Single-threaded: every call comes from the host's one loop.
 */
#pragma once
#include "Command.h"
#include <functional>

namespace arstro
{
namespace shell
{
    constexpr const char *kShellVersion = SYNOS_VERSION;  // apps/synos/VERSION

    class ShellService
    {
    public:
        using Sink = std::function<void(const Event &)>;
        /** Reads the installed bundles. Injected because reading a disk is the host's job. */
        using Scanner = std::function<std::vector<AppInfo>()>;

        ShellService();

        const Model &model() const { return mModel; }
        void subscribe(Sink sink) { mSinks.push_back(std::move(sink)); }
        void setScanner(Scanner s) { mScanner = std::move(s); }

        /** Apply one command. False = rejected: nothing changed, `lastError` says why. */
        bool dispatch(const Command &c);
        /** Parse and apply one text line; an unparseable line is rejected like any other. A leading
         *  `--origin agent` marks it as an agent's (R-LIVE-6). */
        bool run(const std::string &line);

        /** What the Navigator made of the last `touch` command — the host needs it to know
         *  whether to deliver that sample to the app or cancel the touch there. */
        const Navigator::Feed &lastTouch() const { return mLastTouch; }

        /** Did the keyboard take the last `touch`? Then the host delivers it to nobody. */
        bool touchOnKeyboard() const { return mOnKeys; }

        /** Where typed text goes when the field with the focus is an app's: to that app and nowhere
         *  else. It is not an event, because every listener would read a password there (R-TEXT-4).
         *  `what`: insert (data is UTF-8), key (data is its name) or blur (the focus is taken away). */
        using TextSink = std::function<void(int task, const std::string &what, const std::string &data)>;
        void setTextSink(TextSink s) { mTextSink = std::move(s); }
        /** While `dialog.closed` is being told: the text that was answered, a password too. */
        const std::string &answerText() const { return mAnswerText; }

        /** May this origin use a host verb (hostVerbSpecs)? False = refused, like a command. */
        bool allowVerb(const std::string &name, Origin origin);

        /** True while something ends by itself: the host then sends `tick` every frame. */
        bool needsTick() const;

        /** The model as text, stable across runs: no revision counter, no gesture in flight.
         *  `full` adds the positions, which are different every time (bar, beat, elapsed_s). */
        std::string dump(bool full = false) const;
        /** One key of the full dump: a setting, a `key=value` fact, or every line of a list. "" = unknown. */
        std::string get(const std::string &key) const;
        /** `key=value` lines for every setting — what the host writes to disk. */
        std::string settingsText() const;

    private:
        bool reject(const std::string &why);
        void emit(const std::string &name, Fields fields = {});
        void changed() { ++mModel.revision; }
        Task *task(int id);
        void setNav(NavState nav, int focused);
        void syncTaskStates();
        void setShade(bool open);
        bool applySetting(const std::string &key, const std::string &value, std::string &error);
        void applyGesture(GestureKind kind, GestureResult result);
        SystemState systemState() const;
        void afterTouch(GestureKind before);
        /** Is `name` refused to an agent now? Then it has been rejected, with `agent.refused`. */
        bool refuseAgent(const std::string &name, const char *reason);
        /** The task named by a `task=` field may put something on the screen only from the front. */
        bool frontTask(const std::string &value, int &task, std::string &error) const;
        void setLive(bool on);
        void setLocked(bool on);
        void hint(const char *reason);
        void postNotification(Notification n);
        /** The shell's own words about Live mode are shown in Live mode; everybody else's wait. */
        void queueToast(Toast t);
        void ownToast(const std::string &kind, const std::string &text);
        void pumpToasts(double tMs);
        bool askDialog(const Command &c);
        void closeDialog(size_t index, const std::string &answer);
        void dropDialogsNotInFront();
        bool openCard(const std::string &name);
        bool serviceReport(const Command &c);
        bool launch(const std::string &appId, const std::string &page);
        void tellPage(Task &t);
        void back();
        void showKeyboard();
        /** Give the focus up. `tell`: the app does not know yet. */
        void dropField(bool tell);
        /** The dialog in front decides who has the focus while one is open. */
        void syncDialogField();
        bool focusField(const Command &c);
        bool reportField(const Command &c);
        void fieldChanged();
        bool insertText(const std::string &s);
        bool editKey(const std::string &name);
        void apply(const std::vector<KeyAct> &acts);
        void keysChanged();

        Model mModel;
        Navigator mNavigator;
        Navigator::Feed mLastTouch;
        Keyboard mKeyboard;
        bool mOnKeys = false;       // the finger that is down landed on the keyboard
        bool mKeysAway = false;     // it was sent away; the field keeps the focus
        double mNowMs = 0;          // of the last touch or tick
        TextSink mTextSink;
        std::string mAnswerText;
        std::vector<Sink> mSinks;
        Scanner mScanner;
        int mNextTask = 1;
        int mNextNotification = 1;
        int mNextToast = 1, mNextDialog = 1;
        double mToastSince = -1.0;  // on the clock of tick; < 0 = its first tick has not come
        double mToastFreeAt = 0.0;  // the next toast waits until the last one has left the screen
    };

    /** How long a toast stays: alone, and when another one is waiting (ms). */
    constexpr double kToastHoldMs = 3200.0, kToastShortMs = 1400.0, kToastGapMs = 260.0;

    /** The API document, generated from the same tables the parser uses. */
    std::string apiMarkdown();
    std::string apiJson();
}
}
