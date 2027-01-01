#include "Engine.h"
#include "Address.h"
#include "PageScript.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <unistd.h>

namespace arstro
{
namespace browser
{
    static ntwb::Json object(std::initializer_list<std::pair<const char *, ntwb::Json>> l)
    {
        ntwb::Json o = ntwb::Json::object();
        for (const auto &p : l) o.set(p.first, p.second);
        return o;
    }

    std::string Engine::find(const std::string &data)
    {
        const char *given = std::getenv("SYNOS_BROWSER_ENGINE");
        if (given) return ::access(given, X_OK) == 0 ? given : "";  // a name that is wrong is said, not passed over
        for (const std::string &p : {data + "/engine/current/usr/lib/chromium/chromium", std::string("/usr/lib/chromium/chromium"), std::string("/usr/lib64/chromium-browser/chromium-browser"),
                                     std::string("/usr/lib/chromium-browser/chromium-browser"), std::string("/opt/google/chrome/chrome")})
            if (::access(p.c_str(), X_OK) == 0) return p;
        return "";
    }

    bool Engine::start(const std::string &program, const std::string &profile, const std::string &downloads, double scale)
    {
        stop();
        std::error_code e;
        std::filesystem::create_directories(profile, e);
        std::filesystem::permissions(profile, std::filesystem::perms::owner_all, e);
        mScale = scale;
        char k[32];
        std::snprintf(k, sizeof k, "%.4f", scale);
        // A pipe and no port (R-WEB-3). No decoder of the chip (R-WEB-10). Its sandbox is left as it is.
        if (!mPipe.start(program, {"--headless=new", "--remote-debugging-pipe", "--user-data-dir=" + profile, "--no-first-run", "--no-default-browser-check", "--no-startup-window",
                                   "--disable-accelerated-video-decode", "--disable-gpu", "--password-store=basic", "--window-size=1280,1000", std::string("--force-device-scale-factor=") + k}))
            return false;
        mStarted = true;
        send("", "Browser.getVersion", Json::object(), [this](const Json &r, const std::string &) {
            mVersion = r["product"].asString();
            mAgent = r["userAgent"].asString();
            const size_t at = mAgent.find("HeadlessChrome");  // sites know the browser by its plain name
            if (at != std::string::npos) mAgent.erase(at, 8);
            mVersion = mVersion.substr(mVersion.find('/') + 1);
        });
        send("", "Browser.setDownloadBehavior", object({{"behavior", "allow"}, {"downloadPath", downloads}, {"eventsEnabled", true}}));
        send("", "Target.setDiscoverTargets", object({{"discover", true}}));
        send("", "Target.setAutoAttach", object({{"autoAttach", true}, {"waitForDebuggerOnStart", true}, {"flatten", true}}));
        for (auto &t : mTabs) { t->target.clear(); t->session.clear(); t->loading = t->crashed = t->canBack = t->canForward = t->full = false; t->asleep = !t->blank(); }
        if (Tab *t = shown()) wakeTab(*t);
        return true;
    }

    void Engine::stop()
    {
        mPipe.stop(2000);
        mStarted = false;
        mThen.clear();
        mOwner.clear();
        mCasting.clear();
        mListSession.clear();
        mAskSession.clear();
        mDownloads.clear();
    }

    void Engine::send(const std::string &session, const std::string &method, Json params, Then then)
    {
        if (!mPipe.running()) return;
        Json m = object({{"id", ++mId}, {"method", method}, {"params", std::move(params)}});
        if (!session.empty()) m.set("sessionId", session);
        if (then) mThen[mId] = std::move(then);
        mPipe.send(m.dump());
    }

    bool Engine::poll()
    {
        mChanged = false;
        for (const std::string &s : mPipe.take())
        {
            std::string why;
            const Json m = Json::parse(s, why);
            if (!m.isObject()) continue;
            if (m.has("id"))
            {
                const auto i = mThen.find(m["id"].asInt());
                if (i == mThen.end()) continue;
                const Then then = std::move(i->second);
                mThen.erase(i);
                then(m["result"], m["error"]["message"].asString());
            }
            else heard(m);
        }
        return mChanged;
    }

    bool Engine::takePicture(Picture &p)
    {
        Tab *t = shown();
        return mPipe.takePicture(p) && t && !t->session.empty() && p.session == t->session;
    }

    Tab *Engine::tab(int id)
    {
        for (auto &t : mTabs) if (t->id == id) return t.get();
        return nullptr;
    }
    Tab *Engine::bySession(const std::string &s)
    {
        const auto i = mOwner.find(s);
        return i == mOwner.end() ? nullptr : tab(i->second);
    }
    Tab *Engine::byTarget(const std::string &s)
    {
        for (auto &t : mTabs) if (!s.empty() && t->target == s) return t.get();
        return nullptr;
    }

    // ── tabs ─────────────────────────────────────────────────────────────────────────────────

    Tab &Engine::add(const std::string &url, bool asleep)
    {
        mTabs.push_back(std::make_unique<Tab>());
        Tab &t = *mTabs.back();
        t.id = ++mNextTab;
        t.url = url;
        t.asleep = asleep && !url.empty();
        if (!asleep) wakeTab(t);
        return t;
    }

    /** Give it a page in the engine. The page comes attached and stopped; attached() sends it on its way. */
    void Engine::wakeTab(Tab &t)
    {
        if (!t.target.empty() || !mPipe.running()) return;
        t.asleep = false;
        t.target = "?";
        t.loading = !t.blank();
        const int id = t.id;
        send("", "Target.createTarget", object({{"url", "about:blank"}, {"background", t.id != mShown}}), [this, id](const Json &r, const std::string &) {
            Tab *t = tab(id);
            const std::string target = r["targetId"].asString();
            if (!t) { if (!target.empty()) send("", "Target.closeTarget", object({{"targetId", target}})); return; }
            if (!t->session.empty()) return;
            t->target = target;
        });
    }

    void Engine::show(int id)
    {
        Tab *t = tab(id);
        if (!t) return;
        mShown = id;
        if (t->target.empty()) wakeTab(*t);
        cast();
        mChanged = true;
    }

    void Engine::close(int id)
    {
        const auto i = std::find_if(mTabs.begin(), mTabs.end(), [&](const std::unique_ptr<Tab> &t) { return t->id == id; });
        if (i == mTabs.end()) return;
        const std::string target = (*i)->target, session = (*i)->session;
        const size_t at = (size_t)(i - mTabs.begin());
        mTabs.erase(i);
        for (auto o = mOwner.begin(); o != mOwner.end();) o = o->second == id ? mOwner.erase(o) : std::next(o);
        if (mCasting == session) mCasting.clear();
        if (target.size() > 1) send("", "Target.closeTarget", object({{"targetId", target}}));
        if (mTabs.empty()) add("");
        if (mShown == id) show(mTabs[std::min(at, mTabs.size() - 1)]->id);
        mChanged = true;
    }

    void Engine::go(Tab &t, const std::string &url, bool guessed)
    {
        if (!isWeb(url)) return;
        t.url = url;
        t.title.clear();
        t.error.clear();
        t.guessed = guessed;
        t.loading = true;
        mChanged = true;
        if (t.crashed) { const std::string old = t.target; drop(t.session); t.crashed = false; t.target.clear(); t.session.clear(); send("", "Target.closeTarget", object({{"targetId", old}})); }
        if (t.session.empty()) { wakeTab(t); return; }
        const int id = t.id;
        send(t.session, "Page.navigate", object({{"url", url}}), [this, id, url](const Json &r, const std::string &e) {
            Tab *t = tab(id);
            const std::string why = e.empty() ? r["errorText"].asString() : e;
            if (!t || why.empty() || t->url != url) return;
            mChanged = true;
            if (why == "net::ERR_ABORTED") { t->loading = false; history(*t); return; }  // stopped, or it became a download
            if (t->guessed && url.rfind("https://", 0) == 0 && (why.find("CONNECTION") != std::string::npos || why.find("SSL") != std::string::npos))
            {
                go(*t, "http://" + url.substr(8));
                return;
            }
            t->error = why;
            t->loading = false;
        });
    }

    void Engine::history(Tab &t)
    {
        const int id = t.id;
        send(t.session, "Page.getNavigationHistory", Json::object(), [this, id](const Json &r, const std::string &e) {
            Tab *t = tab(id);
            if (!t || !e.empty()) return;
            const long long at = r["currentIndex"].asInt();
            const Json &all = r["entries"];
            t->canBack = at > 0;
            t->canForward = at + 1 < (long long)all.size();
            if (at >= 0 && at < (long long)all.size() && t->error.empty())
            {
                const std::string u = all.at((size_t)at)["url"].asString();
                if (!t->loading || u == "about:blank") t->url = u == "about:blank" ? "" : u;
                if (t->title.empty() && u == t->url) t->title = all.at((size_t)at)["title"].asString();  // one that came back as it was says nothing
            }
            mChanged = true;
        });
    }

    void Engine::step(Tab &t, int by)
    {
        const int id = t.id;
        send(t.session, "Page.getNavigationHistory", Json::object(), [this, id, by](const Json &r, const std::string &) {
            Tab *t = tab(id);
            const long long to = r["currentIndex"].asInt() + by;
            if (!t || to < 0 || to >= (long long)r["entries"].size()) return;
            t->error.clear();
            t->loading = true;
            t->url = r["entries"].at((size_t)to)["url"].asString();
            if (t->url == "about:blank") t->url.clear();
            send(t->session, "Page.navigateToHistoryEntry", object({{"entryId", r["entries"].at((size_t)to)["id"]}}));
            mChanged = true;
        });
    }

    void Engine::reload(Tab &t)
    {
        if (t.crashed || !t.error.empty() || t.session.empty()) { go(t, t.url, t.guessed); return; }
        t.loading = true;
        mChanged = true;
        send(t.session, "Page.reload");
    }
    void Engine::halt(Tab &t) { send(t.session, "Page.stopLoading"); t.loading = false; mChanged = true; }
    void Engine::leaveFull(Tab &t) { send(t.session, "Runtime.evaluate", object({{"expression", "document.exitFullscreen()"}})); }
    void Engine::setDesktop(Tab &t, bool on)
    {
        t.desktop = on;
        dress(t);
        if (!t.blank()) reload(t);
    }

    // ── what the page looks like, and the picture of it ──────────────────────────────────────

    void Engine::size(double w, double h)
    {
        if (w == mW && h == mH) return;
        mW = w;
        mH = h;
        for (auto &t : mTabs) if (!t->session.empty()) dress(*t);
        if (Tab *t = shown()) if (!t->session.empty()) { mCasting.clear(); cast(); }
    }

    void Engine::dress(Tab &t)
    {
        if (mW < 1 || mH < 1 || t.session.empty()) return;
        // A site made for a desk gets the width of one, and is shown smaller.
        const double w = t.desktop ? std::max(1180.0, mW) : mW;
        send(t.session, "Emulation.setDeviceMetricsOverride", object({{"width", (long long)(w + 0.5)}, {"height", (long long)(mH * w / mW + 0.5)}, {"deviceScaleFactor", mScale * mW / w}, {"mobile", !t.desktop}}));
    }

    void Engine::front(bool on) { if (on != mFront) { mFront = on; cast(); } }

    void Engine::cast()
    {
        Tab *t = shown();
        const std::string want = mFront && t && !t->blank() && !t->crashed ? t->session : "";
        if (want == mCasting || mW < 1) return;
        if (!mCasting.empty()) send(mCasting, "Page.stopScreencast");
        mCasting = want;
        if (want.empty()) return;
        send(want, "Page.bringToFront");
        send(want, "Page.startScreencast", object({{"format", "jpeg"}, {"quality", 85}, {"maxWidth", 4096}, {"maxHeight", 4096}, {"everyNthFrame", 1}}), [this, want](const Json &, const std::string &e) {
            if (!e.empty() && mCasting == want) mCasting.clear();  // too early: the next thing that happens to the page asks again
        });
    }

    // ── a finger and the keyboard ────────────────────────────────────────────────────────────

    void Engine::touch(const char *phase, const std::vector<Finger> &down, double timeMs)
    {
        Tab *t = shown();
        if (!t || t->session.empty()) return;
        const double k = t->desktop ? std::max(1180.0, mW) / std::max(1.0, mW) : 1.0;
        Json points = Json::array();
        for (const Finger &f : down) points.push(object({{"x", f.x * k}, {"y", f.y * k}, {"id", f.id}}));
        Json say = object({{"type", phase}, {"touchPoints", points}});
        if (timeMs >= 0)
        {
            // Its clock counts from 1970, ours from anywhere: the two are laid together where a touch begins.
            if (down.size() == 1 && std::string(phase) == "touchStart")
                mEpoch = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count() - timeMs / 1000.0;
            say.set("timestamp", mEpoch + timeMs / 1000.0);
        }
        send(t->session, "Input.dispatchTouchEvent", say);
    }

    void Engine::hold(double x, double y)
    {
        Tab *t = shown();
        if (!t || t->session.empty()) return;
        touch("touchCancel", {});
        const double k = t->desktop ? std::max(1180.0, mW) / std::max(1.0, mW) : 1.0;
        for (const char *what : {"mousePressed", "mouseReleased"})
            send(t->session, "Input.dispatchMouseEvent", object({{"type", what}, {"x", x * k}, {"y", y * k}, {"button", "right"}, {"clickCount", 1}}));
    }

    void Engine::type(const std::string &s)
    {
        Tab *t = shown();
        if (!t || t->session.empty() || s.empty()) return;
        const unsigned char c = (unsigned char)s[0];
        if (s.size() > 1 || c < 32 || c > 126) { send(t->session, "Input.insertText", object({{"text", s}})); return; }
        // A page may listen for the key, so a plain letter comes as one.
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'), digit = c >= '0' && c <= '9';
        const int code = letter ? c & ~32 : digit || c == ' ' ? c : 0;
        const std::string name = letter ? std::string("Key") + (char)code : digit ? "Digit" + s : c == ' ' ? "Space" : "";
        Json p = object({{"type", "keyDown"}, {"text", s}, {"key", s}, {"code", name}, {"windowsVirtualKeyCode", code}, {"modifiers", c >= 'A' && c <= 'Z' ? 8 : 0}});
        send(t->session, "Input.dispatchKeyEvent", p);
        p.set("type", "keyUp");
        p.erase("text");
        send(t->session, "Input.dispatchKeyEvent", p);
    }

    void Engine::key(const std::string &given)
    {
        Tab *t = shown();
        if (!t || t->session.empty()) return;
        static const std::map<std::string, std::pair<const char *, int>> all = {
            {"enter", {"Enter", 13}}, {"backspace", {"Backspace", 8}}, {"delete", {"Delete", 46}}, {"tab", {"Tab", 9}}, {"escape", {"Escape", 27}}, {"left", {"ArrowLeft", 37}},
            {"up", {"ArrowUp", 38}}, {"right", {"ArrowRight", 39}}, {"down", {"ArrowDown", 40}}, {"home", {"Home", 36}}, {"end", {"End", 35}}, {"page-up", {"PageUp", 33}}, {"page-down", {"PageDown", 34}}};
        std::string name = given;
        const bool shift = name.rfind("shift-", 0) == 0;
        if (shift) name.erase(0, 6);
        Json p = object({{"type", "rawKeyDown"}, {"modifiers", shift ? 8 : 0}});
        if (given == "select-all")
        {
            Json c = Json::array();
            c.push("selectAll");
            p.set("commands", c);
            p.set("key", "a");
            p.set("code", "KeyA");
            p.set("modifiers", 2);
        }
        else
        {
            const auto i = all.find(name);
            if (i == all.end()) return;
            p.set("key", i->second.first);
            p.set("code", i->second.first);
            p.set("windowsVirtualKeyCode", i->second.second);
            if (name == "enter") { p.set("type", "keyDown"); p.set("text", "\r"); }
        }
        send(t->session, "Input.dispatchKeyEvent", p);
        p.set("type", "keyUp");
        p.erase("text");
        p.erase("commands");
        send(t->session, "Input.dispatchKeyEvent", p);
    }

    void Engine::pick(int option)
    {
        if (!mListSession.empty() && option >= 0)
            send(mListSession, "Runtime.evaluate", object({{"expression", "synosPick(" + std::to_string(option) + ")"}, {"contextId", mListWorld}}));
        mListSession.clear();
    }

    void Engine::answer(bool ok, const std::string &text)
    {
        if (!mAskSession.empty()) send(mAskSession, "Page.handleJavaScriptDialog", object({{"accept", ok}, {"promptText", text}}));
        mAskSession.clear();
    }

    // ── what the engine says ─────────────────────────────────────────────────────────────────

    void Engine::attached(const Json &p, const std::string &parent)
    {
        const std::string session = p["sessionId"].asString(), type = p["targetInfo"]["type"].asString(), target = p["targetInfo"]["targetId"].asString(), opener = p["targetInfo"]["openerId"].asString();
        const auto run = [&] { send(session, "Runtime.runIfWaitingForDebugger"); };
        Tab *t = nullptr;
        if (type == "page")
        {
            t = byTarget(target);
            if (!t && opener.empty())
                for (auto &x : mTabs) if (!t && x->target == "?") t = x.get();
            const bool popup = !t && !opener.empty();
            if (popup)
            {
                mTabs.push_back(std::make_unique<Tab>());
                t = mTabs.back().get();
                t->id = ++mNextTab;
                t->url = p["targetInfo"]["url"].asString();
                if (!isWeb(t->url)) t->url.clear();
                t->loading = true;
            }
            if (!t) { run(); send("", "Target.closeTarget", object({{"targetId", target}})); return; }  // nobody asked for it
            t->target = target;
            t->session = session;
            mOwner[session] = t->id;
        }
        else if (type == "iframe" && (t = bySession(parent))) mOwner[session] = t->id;
        else { run(); return; }

        send(session, "Page.enable");
        send(session, "Runtime.enable");
        send(session, "Runtime.addBinding", object({{"name", "synosTell"}, {"executionContextName", "synos"}}));
        send(session, "Page.addScriptToEvaluateOnNewDocument", object({{"source", pageScript()}, {"worldName", "synos"}, {"runImmediately", true}}));
        send(session, "Target.setAutoAttach", object({{"autoAttach", true}, {"waitForDebuggerOnStart", true}, {"flatten", true}}));
        send(session, "Emulation.setTouchEmulationEnabled", object({{"enabled", true}, {"maxTouchPoints", 2}}));
        if (!mAgent.empty()) send(session, "Emulation.setUserAgentOverride", object({{"userAgent", mAgent}}));
        send(session, "Page.setInterceptFileChooserDialog", object({{"enabled", true}}));
        if (type == "page") dress(*t);
        run();
        if (type != "page") return;
        if (!opener.empty()) { if (Tab *from = byTarget(opener)) if (from->id == mShown) show(t->id); }
        else if (!t->blank()) go(*t, t->url, t->guessed);
        cast();
        mChanged = true;
    }

    void Engine::drop(const std::string &session)
    {
        mOwner.erase(session);
        if (mCasting == session) mCasting.clear();
        if (mListSession == session) mListSession.clear();
        if (mAskSession == session) mAskSession.clear();
    }

    void Engine::told(const Json &p, const std::string &session)
    {
        std::string why;
        const Json m = Json::parse(p["payload"].asString(), why);
        const std::string what = m["t"].asString();
        Tab *t = bySession(session);
        if (!t || p["name"].asString() != "synosTell") return;
        if (what == "full") { t->full = m["on"].asBool(); mChanged = true; }
        if (what == "title" && t->session == session && !t->blank())
        {
            t->title = m["text"].asString();
            mChanged = true;
            if (onTitle) onTitle(*t);
        }
        if (t->id != mShown) return;
        if (what == "field" && onField) onField(m["kind"].asString(), m["enter"].asString());
        else if (what == "nofield" && onNoField) onNoField();
        else if (what == "link" && onLink && isWeb(m["url"].asString())) onLink(m["url"].asString(), m["text"].asString());
        else if (what == "select" && onSelect)
        {
            std::vector<Option> v;
            for (const Json &o : m["options"].items()) v.push_back({(int)o["i"].asInt(), o["text"].asString(), o["off"].asBool()});
            mListSession = session;
            mListWorld = p["executionContextId"].asInt();
            onSelect(m["title"].asString(), v, (int)m["at"].asInt());
        }
    }

    void Engine::heard(const Json &m)
    {
        const std::string what = m["method"].asString(), session = m["sessionId"].asString();
        const Json &p = m["params"];
        if (what == "Target.attachedToTarget") { attached(p, session); return; }
        if (what == "Runtime.bindingCalled") { told(p, session); return; }
        if (what == "Target.detachedFromTarget") { drop(p["sessionId"].asString()); return; }
        if (what == "Target.targetDestroyed") { if (Tab *t = byTarget(p["targetId"].asString())) { t->target.clear(); close(t->id); } return; }
        if (what == "Target.targetCrashed")
        {
            if (Tab *t = byTarget(p["targetId"].asString())) { t->crashed = true; t->loading = false; cast(); mChanged = true; }
            return;
        }
        if (what == "Browser.downloadWillBegin")
        {
            mDownloads[p["guid"].asString()] = p["suggestedFilename"].asString();
            if (onDownload) onDownload(p["suggestedFilename"].asString(), "began");
            return;
        }
        if (what == "Browser.downloadProgress")
        {
            const std::string state = p["state"].asString();
            const auto i = mDownloads.find(p["guid"].asString());
            if (i == mDownloads.end() || state == "inProgress") return;
            if (onDownload) onDownload(i->second, state == "completed" ? "done" : "failed");
            mDownloads.erase(i);
            return;
        }
        Tab *t = bySession(session);
        if (!t) return;
        if (what == "Page.javascriptDialogOpening")
        {
            mAskSession = session;
            if (!onAsks || t->id != mShown) { answer(p["type"].asString() == "beforeunload", ""); return; }
            onAsks(p["type"].asString(), p["message"].asString(), p["defaultPrompt"].asString(), hostOf(p["url"].asString()));
            return;
        }
        if (what == "Page.fileChooserOpened") { if (onFileWanted) onFileWanted(); return; }
        if (t->session != session) return;  // a frame inside: the rest is about the whole page
        if (what == "Page.frameNavigated" && !p["frame"].has("parentId"))
        {
            const std::string url = p["frame"]["url"].asString(), failed = p["frame"]["unreachableUrl"].asString();
            t->full = false;
            if (!failed.empty()) { t->url = failed; if (t->error.empty()) t->error = "failed"; }
            else
            {
                t->url = isWeb(url) ? url : "";
                t->error.clear();
                t->title.clear();
                if (isWeb(url) && onWent) onWent(*t);
            }
            if (t->id == mShown && onNoField) onNoField();
            history(*t);
            cast();
            mChanged = true;
        }
        else if (what == "Page.navigatedWithinDocument" && p["frameId"].asString() == t->target)
        {
            if (isWeb(p["url"].asString())) t->url = p["url"].asString();
            history(*t);
            mChanged = true;
        }
        else if ((what == "Page.frameStartedLoading" || what == "Page.frameStoppedLoading") && p["frameId"].asString() == t->target)
        {
            t->loading = what == "Page.frameStartedLoading" && !t->blank();
            if (!t->loading) history(*t);
            cast();
            mChanged = true;
        }
    }
}
}
