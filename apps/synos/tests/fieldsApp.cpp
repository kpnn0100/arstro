/*
 *  An app that is nothing but text fields, one of every kind, on a page longer than the screen: for the
 *  test of the whole way from a key to an app's text and back (tests/keyboard.py), and the shortest
 *  example of the kit's TextField. What it heard it says on its standard output, one line each.
 */
#include "App.h"
#include "TextField.h"
#include <cstdio>

using namespace arstro;

struct Fields : app::App
{
    struct Page : artboard::Segment
    {
        std::vector<std::string> labels;
        std::vector<std::shared_ptr<kit::TextField>> fields;
        static constexpr double kStep = 96.0;
        void onPaint(artboard::IRenderTarget &t) const override
        {
            for (size_t i = 0; i < labels.size(); ++i)
                kit::drawLabel(t, labels[i], fields[i]->x.value(), i * kStep + 12.0, 300, kit::type::label(), kit::font::sansMedium(),
                               kit::palette::secondaryForeground());
        }
    };
    struct Root : artboard::Segment
    {
        void onPaint(artboard::IRenderTarget &t) const override { kit::fillRounded(t, localBounds(), 0, kit::surface::appBackground()); }
    };

    std::shared_ptr<Root> mRoot = std::make_shared<Root>();
    std::shared_ptr<kit::TouchScroll> mScroll = std::make_shared<kit::TouchScroll>();
    std::shared_ptr<Page> mPage = std::make_shared<Page>();
    app::Context *mCtx = nullptr;

    static void say(const std::string &s)
    {
        std::printf("%s\n", s.c_str());
        std::fflush(stdout);
    }

    void add(const std::string &label, const std::string &placeholder, kit::TextField::Kind kind, kit::TextField::Enter enter)
    {
        auto f = std::make_shared<kit::TextField>();
        f->placeholder = placeholder;
        f->setKind(kind);
        f->enter = enter;
        f->onChange = [label](const std::string &s) { say("change " + label + " " + s); };
        f->onEnter = [label] { say("enter " + label); };
        f->onFocus = [label](bool on) { say(std::string(on ? "focus " : "blur ") + label); };
        if (!mPage->fields.empty()) mPage->fields.back()->next = f;
        mPage->labels.push_back(label);
        mPage->fields.push_back(f);
        mPage->addChild(f);
    }

    void create(app::Context &c) override
    {
        using K = kit::TextField::Kind;
        using E = kit::TextField::Enter;
        mCtx = &c;
        add("Name", "Your name", K::Plain, E::Next);
        add("Email", "name@example.com", K::Email, E::Next);
        add("Tempo", "120", K::Number, E::Done);
        add("Password", "At least 8 letters", K::Password, E::Go);
        add("Address", "synos.local", K::Url, E::Go);
        add("Search", "Search songs", K::Plain, E::Search);
        mPage->fields[2]->setMaxLength(6);
        mScroll->setContent(mPage);
        mRoot->addChild(mScroll);
    }

    artboard::Segment &root() override { return *mRoot; }

    void layout(app::Context &c) override
    {
        const double w = std::min(kit::metric::contentMax(), c.width - 2 * kit::space::margin());
        mScroll->y.set(c.insetTop);
        mScroll->width.set(c.width);
        mScroll->height.set(c.height - c.insetTop);
        mPage->width.set(c.width);
        for (size_t i = 0; i < mPage->fields.size(); ++i)
        {
            mPage->fields[i]->x.set((c.width - w) * 0.5);
            mPage->fields[i]->y.set(i * Page::kStep + 28.0);
            mPage->fields[i]->width.set(w);
        }
        mPage->height.set(mPage->fields.size() * Page::kStep + 8.0);
        mScroll->setContentHeight(mPage->height.value());
    }

    void shellEvent(const std::string &line) override
    {
        // Opened at page=wifi it asks the shell for a password instead (R-TEXT-7).
        if (line.find("page=wifi") == std::string::npos) return;
        app::Context::Question q;
        q.name = "wifi";
        q.title = "Studio 5G";
        q.body = "Enter the password for this network.";
        q.ok = "Join";
        q.asksText = true;
        q.kind = text::Kind::Password;
        q.placeholder = "Password";
        q.enter = text::Enter::Go;
        mCtx->ask(q);
    }
    void answered(const std::string &name, const std::string &answer) override { say("answer " + name + " " + answer); }
    void answeredText(const std::string &name, const std::string &text) override { say("text " + name + " " + text); }
};

int main()
{
    Fields a;
    return app::run(a, "test.fields");
}
