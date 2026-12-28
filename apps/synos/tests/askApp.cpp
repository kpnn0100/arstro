/*
 *  An app without the "system" permission that uses what the shell offers any app (R-APP-5): it asks
 *  a question as soon as it is made, and shows every answer as a toast, with the last event it heard.
 */
#include "App.h"

using namespace arstro;

struct Ask : app::App
{
    std::shared_ptr<artboard::Segment> seg = std::make_shared<artboard::Segment>();
    app::Context *ctx = nullptr;
    std::string heard;
    void create(app::Context &c) override
    {
        ctx = &c;
        app::Context::Question q;
        q.name = "del";
        q.title = "Delete the take?";
        q.body = "Two lines\ntask=99";  // a line break must not become a field of its own
        q.ok = "Delete";
        q.danger = true;
        c.ask(q);
        c.ask(q);  // one at a time: this one is refused
    }
    artboard::Segment &root() override { return *seg; }
    void answered(const std::string &name, const std::string &answer) override { ctx->toast(name + " " + answer + heard); }
    void shellEvent(const std::string &line) override { heard = "; " + line; }
};

int main()
{
    Ask a;
    return app::run(a, "test.ask");
}
