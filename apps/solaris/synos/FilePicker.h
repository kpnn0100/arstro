/*
 *  FilePicker — a file to open, a file to write or a folder, chosen with a finger (R-SYNOS-4). synos has no file
 *  dialog of its own yet; this is a page in the kit's look over the whole app.
 */
#pragma once
#include "App.h"
#include "TextField.h"
#include "Widgets.h"
#include <algorithm>
#include <filesystem>

namespace arstro
{
namespace solaris_synos
{
    class FilePicker : public artboard::Segment
    {
    public:
        enum class Mode { Open, Save, Folder };
        using Done = std::function<void(const std::string &)>;
        std::function<void(const std::string &file, std::function<void()> yes)> onReplace; // "replace it?"

        FilePicker()
        {
            opacity.set(0.0);
            visible = enabled = false;
            mBack = std::make_shared<kit::IconButton>(kit::icons::kClose);
            mBack->onTap = [this] { close(); };
            mUp = std::make_shared<kit::IconButton>(kit::icons::kBackArrow);
            mUp->onTap = [this] { up(); };
            mName = std::make_shared<kit::TextField>();
            mName->placeholder = "File name";
            mName->onEnter = [this] { choose(); };
            mGo = std::make_shared<kit::PushButton>();
            mGo->look = kit::PushButton::Look::Primary;
            mGo->onTap = [this] { choose(); };
            mScroll = std::make_shared<kit::TouchScroll>();
            for (const std::shared_ptr<artboard::Segment> &s : std::initializer_list<std::shared_ptr<artboard::Segment>>{mScroll, mBack, mUp, mName, mGo}) addChild(s);
        }

        bool isOpen() const { return mOpen; }
        const std::string &folder() const { return mDir; }
        std::vector<std::string> names() const { return mNames; }

        /** `at`: a folder, or a file whose folder and name it starts with. `ending`: only these files ("" all). */
        void open(Mode mode, const std::string &title, const std::string &at, const std::string &ending, Done done)
        {
            namespace fs = std::filesystem;
            mMode = mode;
            mTitle = title;
            mEnding = ending;
            mDone = std::move(done);
            std::error_code ec;
            fs::path p(at);
            if (mode == Mode::Save) { mName->setText(p.filename().string()); p = p.parent_path(); }
            while (!p.empty() && !fs::is_directory(p, ec) && p != p.parent_path()) p = p.parent_path();
            const char *home = std::getenv("HOME");
            show(p.empty() ? std::string(home ? home : "/") : p.string());
            mGo->label = mode == Mode::Save ? "Save" : "Use this folder";
            mName->visible = mName->enabled = mode == Mode::Save;
            mGo->visible = mGo->enabled = mode != Mode::Open;
            mOpen = visible = enabled = true;
        }
        void close()
        {
            mOpen = enabled = false;
            mName->blur();
            mDone = nullptr;
        }

        void place(const app::Context &c)
        {
            width.set(c.width);
            height.set(c.height);
            const double pad = kit::space::pad(), top = c.insetTop, foot = mMode == Mode::Open ? 0.0 : 64.0;
            const double low = c.height - std::max(c.keyboard, c.insetBottom);
            const auto put = [](artboard::Segment &s, double x, double y, double w, double h) { s.x.set(x); s.y.set(y); s.width.set(w); s.height.set(h); };
            put(*mUp, 4.0, top + 4.0, 48.0, 48.0);
            put(*mBack, c.width - 52.0, top + 4.0, 48.0, 48.0);
            mHeadY = top + 28.0;
            const double go = 168.0;
            put(*mName, pad, low - foot + 8.0, c.width - 3.0 * pad - go, 48.0);
            put(*mGo, c.width - pad - go, low - foot + 8.0, go, 48.0);
            put(*mScroll, 0.0, top + 56.0, c.width, std::max(48.0, low - foot - top - 56.0));
            if (mList)
            {
                double y = 0.0;
                for (const auto &r : mList->children()) { put(*r, 0.0, y, c.width, 56.0); y += 56.0; }
                mList->width.set(c.width);
                mList->height.set(y);
                mScroll->setContentHeight(y);
            }
        }

        void advance(double nowMs) override
        {
            if (mOpen != mWas) { mWas = mOpen; opacity.animateTo(mOpen ? 1.0 : 0.0, kit::motion::fade(), artboard::Easing::EaseInOutSine, nowMs); }
            artboard::Segment::advance(nowMs);
            if (!mOpen && opacity.value() <= 0.0) visible = false;
        }

    protected:
        bool hitTestSelf(const artboard::Point &) const override { return mOpen; }
        void onPaint(artboard::IRenderTarget &t) const override
        {
            kit::fillRounded(t, localBounds(), 0.0, kit::surface::appBackground());
            const double w = width.value() - 120.0;
            kit::drawLabel(t, mTitle, 60.0, mHeadY - 10.0, w, kit::type::body(), kit::font::sansSemiBold(), kit::palette::foreground());
            kit::drawLabel(t, mDir, 60.0, mHeadY + 11.0, w, kit::type::caption(), kit::font::sans(), kit::palette::mutedForeground());
            if (mNames.empty())
                kit::drawLabel(t, mEnding.empty() ? "Nothing here" : "No songs here", 0.0, height.value() * 0.45, width.value(), kit::type::body(), kit::font::sans(),
                               kit::palette::mutedForeground(), kit::Align::Center);
        }

    private:
        void up()
        {
            const std::filesystem::path p(mDir);
            if (p != p.parent_path()) show(p.parent_path().string());
        }
        void show(const std::string &dir)
        {
            namespace fs = std::filesystem;
            mDir = dir;
            std::vector<std::pair<bool, std::string>> found; // a file?, its name: folders first
            std::error_code ec;
            for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec))
            {
                const std::string n = it->path().filename().string();
                std::error_code e;
                const bool folder = it->is_directory(e);
                if (n.empty() || n[0] == '.') continue;
                if (!folder && (mMode == Mode::Folder || (!mEnding.empty() && it->path().extension() != mEnding))) continue;
                found.push_back({!folder, n});
            }
            std::sort(found.begin(), found.end());
            auto list = std::make_shared<artboard::Segment>();
            mNames.clear();
            for (const auto &f : found)
            {
                auto row = std::make_shared<kit::ListRow>(f.second, f.first ? kit::ListRow::Trailing::None : kit::ListRow::Trailing::Chevron);
                const std::string path = (fs::path(dir) / f.second).string(), name = f.second;
                // Not at once: the list whose row was tapped is still on the stack.
                if (!f.first) row->onTap = [this, path] { mNext = [this, path] { show(path); }; };
                else if (mMode == Mode::Save) row->onTap = [this, name] { mName->setText(name); };
                else row->onTap = [this, path] { mNext = [this, path] { finish(path); }; };
                list->addChild(row);
                mNames.push_back(f.second);
            }
            mList = list;
            mScroll->setContent(list);
            mScroll->resetToTop();
        }
        void choose()
        {
            if (mMode == Mode::Folder) { finish(mDir); return; }
            std::string n = mName->text();
            if (n.empty() || n.find('/') != std::string::npos) return;
            const std::string path = (std::filesystem::path(mDir) / n).string();
            std::error_code ec;
            if (std::filesystem::exists(path, ec) && onReplace) onReplace(n, [this, path] { finish(path); });
            else finish(path);
        }
        void finish(const std::string &path)
        {
            const Done done = mDone;
            close();
            if (done) done(path);
        }

    public:
        /** After the finger's gesture is over. */
        void settle()
        {
            if (!mNext) return;
            const auto next = std::move(mNext);
            mNext = nullptr;
            next();
        }

    private:
        Mode mMode = Mode::Open;
        std::string mTitle, mDir, mEnding;
        std::vector<std::string> mNames;
        Done mDone;
        std::function<void()> mNext;
        bool mOpen = false, mWas = false;
        double mHeadY = 28.0;
        std::shared_ptr<kit::IconButton> mBack, mUp;
        std::shared_ptr<kit::TextField> mName;
        std::shared_ptr<kit::PushButton> mGo;
        std::shared_ptr<kit::TouchScroll> mScroll;
        std::shared_ptr<artboard::Segment> mList;
    };
}
}
