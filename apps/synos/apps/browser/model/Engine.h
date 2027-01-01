/*
 *  synos.browser — Engine: Chromium without a window, steered over its DevTools protocol (R-WEB-1, R-WEB-2).
 *
 *  It holds the tabs and what each of them is. Every call returns at once; what came of it is there after a
 *  later poll(). One tab is shown, and only that one sends pictures, and only while the app is in front.
 *  Every page is stopped before its first line, until the script of PageScript.h is beside it.
 */
#pragma once
#include "Pipe.h"
#include "ntwb/Json.h"
#include <functional>
#include <map>
#include <memory>

namespace arstro
{
namespace browser
{
    struct Tab
    {
        int id = 0;
        std::string url, title;   // "" = a tab that was never sent anywhere
        std::string target, session;
        bool loading = false, canBack = false, canForward = false, full = false, crashed = false, desktop = false;
        std::string error;        // why the page is not there, in the engine's words
        bool touchedHttp = false; // https failed and http is being tried
        bool guessed = false;
        bool asleep = false;      // of the last time: it loads when it is looked at
        bool blank() const { return url.empty(); }
    };

    struct Option { int index = 0; std::string text; bool off = false; };

    class Engine
    {
    public:
        struct Finger { int id; double x, y; };

        /** What happened. All optional. */
        std::function<void(Tab &)> onWent;                                   // a page is there
        std::function<void(Tab &)> onTitle;
        std::function<void(const std::string &kind, const std::string &enter)> onField;
        std::function<void()> onNoField;
        std::function<void(const std::string &title, const std::vector<Option> &, int at)> onSelect;
        std::function<void(const std::string &url, const std::string &text)> onLink;
        std::function<void(const std::string &type, const std::string &message, const std::string &value, const std::string &host)> onAsks;
        std::function<void(const std::string &name, const std::string &state)> onDownload;  // began, done, failed
        std::function<void()> onFileWanted;

        /** The newest engine there is for this user; "" = none. */
        static std::string find(const std::string &data);

        bool start(const std::string &program, const std::string &profile, const std::string &downloads, double scale);
        void stop();
        bool running() const { return mPipe.running(); }
        /** It was running and has ended by itself. */
        bool ended() const { return mStarted && !mPipe.running(); }
        int fd() const { return mPipe.fd(); }
        const std::string &version() const { return mVersion; }

        /** Take in what came. True when something to show has changed. */
        bool poll();
        bool takePicture(Picture &p);

        const std::vector<std::unique_ptr<Tab>> &tabs() const { return mTabs; }
        Tab *shown() { return tab(mShown); }
        Tab *tab(int id);
        Tab &add(const std::string &url, bool asleep = false);
        void show(int id);
        void close(int id);
        void go(Tab &t, const std::string &url, bool guessed = false);
        void step(Tab &t, int by);  // back and forward
        void reload(Tab &t);
        void halt(Tab &t);
        void setDesktop(Tab &t, bool on);
        void leaveFull(Tab &t);

        void size(double w, double h);  // dp
        void front(bool on);
        /** `phase`: touchStart, touchMove, touchEnd or touchCancel; the fingers that are on the page after it. */
        /** `timeMs` is the finger's own time. The engine takes the speed of a scroll from it, so that a busy moment on the way does not. */
        void touch(const char *phase, const std::vector<Finger> &down, double timeMs = -1);
        /** A finger that rests: what a right button asks for. Cancels the touch. */
        void hold(double x, double y);
        void type(const std::string &utf8);
        void key(const std::string &name);
        void pick(int option);
        void answer(bool ok, const std::string &text);

    private:
        using Json = ntwb::Json;
        using Then = std::function<void(const Json &result, const std::string &error)>;
        void send(const std::string &session, const std::string &method, Json params = Json::object(), Then then = nullptr);
        void heard(const Json &m);
        void attached(const Json &p, const std::string &parent);
        void told(const Json &p, const std::string &session);
        void wakeTab(Tab &t);
        void dress(Tab &t);      // size, touch, name
        void history(Tab &t);
        void cast();             // pictures from the shown one and no other
        void drop(const std::string &session);
        Tab *bySession(const std::string &s);
        Tab *byTarget(const std::string &s);

        Pipe mPipe;
        std::vector<std::unique_ptr<Tab>> mTabs;
        std::map<long long, Then> mThen;
        std::map<std::string, int> mOwner;  // a session, of a page or of a frame inside it → its tab
        long long mId = 0;
        int mNextTab = 0, mShown = 0;
        bool mStarted = false, mFront = true, mChanged = false;
        double mW = 0, mH = 0, mScale = 1, mEpoch = 0;
        std::string mVersion, mAgent, mCasting, mListSession, mAskSession;
        long long mListWorld = 0;
        std::map<std::string, std::string> mDownloads;
    };
}
}
