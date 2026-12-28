/*
 *  synos.monitor — the cards drawn into a Cairo image, one frame at a time: a graph has a gap where nothing was
 *  received, a level glides, a calm card shows no figure, and no text ends the drawing.
 */
#include "Cards.h"
#include "adapter/native/CairoTarget.h"
#include "Fonts.h"
#include <cairo/cairo.h>
#include <cstdio>

using namespace arstro;
using namespace arstro::monitor;

static int gFailed = 0, gChecks = 0;
#define CHECK(c) do { ++gChecks; if (!(c)) { ++gFailed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

struct Sheet
{
    int w, h;
    cairo_surface_t *image;
    cairo_status_t status = CAIRO_STATUS_SUCCESS;
    Sheet(int w, int h) : w(w), h(h), image(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h)) {}
    ~Sheet() { cairo_surface_destroy(image); }
    template <class F> void draw(F &&f)
    {
        cairo_t *c = cairo_create(image);
        cairo_set_source_rgb(c, 0, 0, 0);
        cairo_paint(c);
        artboard::CairoTarget t;
        t.setContext(c);
        f(t);
        t.setContext(nullptr);
        status = cairo_status(c);
        cairo_destroy(c);
        cairo_surface_flush(image);
    }
    int lit(int x, int y) const
    {
        const unsigned char *p = cairo_image_surface_get_data(image) + y * cairo_image_surface_get_stride(image) + x * 4;
        return p[0] + p[1] + p[2];
    }
    /** How many pixels of a box are brighter than `than`. */
    int count(int x0, int y0, int x1, int y1, int than) const
    {
        int n = 0;
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) n += lit(x, y) > than;
        return n;
    }
};

static MonitorModel::View full()
{
    MonitorModel::View v;
    Guard &g = v.guard;
    g.life = Life::Here;
    g.available = true;
    g.temp = 52.3;
    g.tempLimit = 85;
    g.governor = "schedutil,ondemand";
    g.load = 1.25;
    g.cpu = 40;
    for (int i = 0; i < 8; ++i) g.cores.push_back({i, "small", i > 5, 50.0, 1000.0});
    v.now = 100000;
    return v;
}

int main()
{
    kit::registerFonts();
    // R-MON-3: 60 s of samples, 60 s of nothing, 60 s of samples; 34 px of axis beside 480 px for 4 minutes.
    {
        History h;
        for (int s = 0; s <= 60; s += 2) h.add(s * 1000.0 + 1, 50);
        for (int s = 120; s <= 180; s += 2) h.add(s * 1000.0 + 1, 50);
        Graph g;
        g.set(h);
        g.advance(0);
        g.advance(1000);
        Sheet s(514, 116);
        s.draw([&](artboard::IRenderTarget &t) { g.paint(t, {0, 0, 514, 116}, palette::primary()); });
        const auto column = [&](int x) { return s.count(x, 60, x + 1, 98, 20); };    // the area under the line
        CHECK(column(180) > 30 && column(420) > 30);
        CHECK(column(300) == 0 && column(60) == 0);
        // Said to be unknown: a break even between close samples.
        History k;
        for (int i = 0; i < 40; ++i) k.add(i * 2000.0 + 1, i == 20 ? Number() : Number(50));
        Graph b;
        b.set(k);
        b.advance(0);
        s.draw([&](artboard::IRenderTarget &t) { b.paint(t, {0, 0, 514, 116}, palette::primary()); });
        CHECK(s.count(480 - 77, 60, 480 - 75, 98, 20) == 0 && s.count(480 - 90, 60, 480 - 88, 98, 20) > 60);
    }
    // A level glides, and one that is not known any more goes down to nothing.
    {
        Level l;
        l.set(0.8);
        double last = 0, most = 0;
        for (int i = 0; i < 100; ++i) { l.advance(i * 8.0); most = std::max(most, l.value() - last); last = l.value(); }
        CHECK(std::fabs(last - 0.8) < 1e-9 && most > 0 && most < 0.1);
        l.set({});
        for (int i = 100; i < 200; ++i) l.advance(i * 8.0);
        CHECK(l.value() == 0.0);
    }
    // A narrow card: "slows at 85 °C" does not fit, and the last figure of the row is still there.
    for (int width : {620, 378, 300, 260, 230, 200, 170})
    {
        ProcessorCard c;
        c.width.set(width);
        c.height.set(c.wants(width));
        MonitorModel::View v = full();
        c.show(v);
        for (int i = 0; i < 100; ++i) c.advance(i * 8.0);
        Sheet s(width, (int)c.wants(width));
        s.draw([&](artboard::IRenderTarget &t) { c.render(t); });
        CHECK(s.status == CAIRO_STATUS_SUCCESS);
        const double third = (width - 2 * kPad) / 3.0;
        CHECK(s.count((int)(kPad + 2 * third), (int)(kHead + kGraphH + 14), width - 8, (int)(kHead + kGraphH + 38), 400) > 10);
    }
    // R-MON-12: with its service gone the card fades to its reason and shows no figure.
    {
        CoresCard c;
        c.width.set(400);
        c.height.set(c.wants(400));
        MonitorModel::View v = full();
        c.show(v);
        double now = 0;
        for (int i = 0; i < 100; ++i) c.advance(now += 8);
        Sheet s(400, (int)c.wants(400));
        const auto draw = [&] { s.draw([&](artboard::IRenderTarget &t) { c.render(t); }); };
        draw();
        CHECK(s.lit(30, 145) > 300);                   // a bar, half full
        CHECK(s.lit(400 - 18, 145) > 300 && s.lit(400 - 14, 145) < 150);   // the last one ends at the card's edge of text
        v.guard = Guard();
        v.guard.life = Life::Missing;
        c.show(v);
        for (int i = 0; i < 5; ++i) c.advance(now += 8);
        draw();
        CHECK(s.lit(30, 145) > 150);                   // still leaving
        for (int i = 0; i < 100; ++i) c.advance(now += 8);
        draw();
        CHECK(s.lit(30, 145) < 150);
        CHECK(s.count(100, 100, 300, 160, 300) > 50);  // "synos-guard is not running"
    }
    std::printf("%d checks, %d failed\n", gChecks, gFailed);
    return gFailed ? 1 : 0;
}
