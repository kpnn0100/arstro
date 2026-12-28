/*
 *  synos.patchbay — the matrix measured one frame at a time (arstro.rule.animation): lanes that open and leave,
 *  a square that is touched, a pan both ways, a touch that stops a fling. No window: a Cairo image.
 */
#include "MatrixView.h"
#include "adapter/native/CairoTarget.h"
#include "Fonts.h"
#include <cairo/cairo.h>
#include <cstdio>

using namespace arstro;
using namespace arstro::patchbay;

static int gFailed = 0, gChecks = 0;
#define CHECK(c) do { ++gChecks; if (!(c)) { ++gFailed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static bool wholeCharacters(const std::string &s)
{
    for (size_t i = 0; i < s.size();)
    {
        const unsigned char c = (unsigned char)s[i];
        const size_t n = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
        if (!n || i + n > s.size()) return false;
        for (size_t k = 1; k < n; ++k)
            if (((unsigned char)s[i + k] & 0xC0) != 0x80) return false;
        i += n;
    }
    return true;
}

struct Stage
{
    MatrixView v;
    artboard::GestureRecognizer finger;
    cairo_surface_t *image = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 800, 400);
    double now = 1000;
    std::string tapped;

    Stage()
    {
        kit::registerFonts();
        v.width.set(800);
        v.height.set(400);
        v.side = 16;
        v.head = 52;
        v.tint = signal::audio();
        v.onCell = [this](const std::string &r, const std::string &c) { tapped += r + ">" + c + " "; };
        v.onName = [this](bool row, const std::string &k) { tapped += (row ? "row:" : "col:") + k + " "; };
        finger.setDragThreshold(8.0);
        finger.setDoubleClickMs(0.0);
        finger.setSink([this](const artboard::Gesture &g) { v.onGesture(g); });
    }
    ~Stage() { cairo_surface_destroy(image); }
    void frame(double ms = 8)
    {
        now += ms;
        finger.advance(now);
        v.advance(now);
    }
    void touch(artboard::RawPointer::Kind k, double x, double y)
    {
        artboard::RawPointer p{};
        p.touch = true;
        p.kind = k;
        p.timeMs = now;
        p.pos = {x, y};
        finger.feed(p);
    }
    void tap(double x, double y)
    {
        touch(artboard::RawPointer::Kind::Down, x, y);
        frame();
        touch(artboard::RawPointer::Kind::Up, x, y);
        frame();
    }
    /** The brightness of one pixel, drawn now. */
    int lit(int x, int y)
    {
        cairo_t *c = cairo_create(image);
        cairo_set_source_rgb(c, 0, 0, 0);
        cairo_paint(c);
        artboard::CairoTarget t;
        t.setContext(c);
        v.render(t);
        t.setContext(nullptr);
        cairo_destroy(c);
        cairo_surface_flush(image);
        const unsigned char *p = cairo_image_surface_get_data(image) + y * cairo_image_surface_get_stride(image) + x * 4;
        return p[0] + p[1] + p[2];
    }
};

static Page grid(int rows, int cols, int open = -1)
{
    Page p;
    p.body = Page::Body::Matrix;
    for (int r = 0; r < rows; ++r)
    {
        const std::string k = "r" + std::to_string(r);
        p.rows.push_back({k, k, "app", false, true, r == open, false});
        if (r == open)
            for (const char *c : {":L", ":R"}) p.rows.push_back({k + c, c, "", true, false, false, false});
    }
    for (int c = 0; c < cols; ++c) p.cols.push_back({"c" + std::to_string(c), "c", "", false, c == 0, false, false});
    p.cells.assign(p.rows.size() * p.cols.size(), Cell{});
    return p;
}

int main()
{
    // 800 wide, 16 side, 160 names: the squares begin at 176 and 52; three columns of 200 and a gap of 4.
    {
        Stage s;
        s.v.sync(grid(3, 3), s.now);
        s.frame();
        s.tap(200, 60);
        s.tap(200 + 204, 60 + 56);
        CHECK(s.tapped == "r0>c0 r1>c1 ");
        s.tapped.clear();
        s.tap(200, 105.0);                        // in the gap: the nearer neighbour, never nothing
        CHECK(s.tapped == "r0>c0 ");
        s.tapped.clear();
        s.tap(40, 60);
        s.tap(200, 20);
        s.tap(404, 20);                           // a column with one channel does not open
        CHECK(s.tapped == "row:r0 col:c0 ");
    }
    // A mark grows in: never full in one frame, and at the end it is there.
    {
        Stage s;
        Page p = grid(2, 2);
        s.v.sync(p, s.now);
        s.frame(400);
        const int x = 276, y = 78;
        const int off = s.lit(x, y);
        p.cells[0].mark = Cell::Mark::On;
        s.v.sync(p, s.now);
        int last = off, most = 0, mid = 0;
        for (int i = 0; i < 60; ++i)
        {
            s.frame();
            const int v = s.lit(x, y);
            most = std::max(most, std::abs(v - last));
            if (i == 10) mid = v;
            last = v;
        }
        CHECK(last > off + 200);
        CHECK(mid > off && mid < last);
        CHECK(most < (last - off) / 6);
        CHECK(!s.v.animating());
        p.cells[1].pending = true;
        s.v.sync(p, s.now);
        CHECK(s.v.animating());                   // it breathes until it is answered
    }
    // A node opens: its channels come from under it, the rows below make room, nothing jumps.
    {
        Stage s;
        s.v.sync(grid(3, 2), s.now);
        s.frame(400);
        const double shut = s.v.contentBottom();
        s.v.sync(grid(3, 2, 0), s.now);
        double last = shut, most = 0;
        for (int i = 0; i < 60; ++i)
        {
            s.frame();
            most = std::max(most, std::fabs(s.v.contentBottom() - last));
            last = s.v.contentBottom();
        }
        CHECK(std::fabs(last - (shut + 2 * 56)) < 0.01);
        CHECK(most > 0 && most < 16);
        s.v.sync(grid(3, 2), s.now);
        s.frame(100);
        CHECK(s.v.contentBottom() > shut + 1 && s.v.contentBottom() < last - 1);
        s.tapped.clear();
        s.tap(200, 60 + 56);                      // a square of a row that is leaving cannot be hit
        CHECK(s.tapped.find(":L") == std::string::npos && s.tapped.find(":R") == std::string::npos);
        s.frame(600);
        s.frame();
        s.tapped.clear();
        s.tap(200, 60 + 56);
        CHECK(s.tapped == "r1>c0 ");
    }
    // Big: pans both ways at once under the finger, exactly, and stops at the ends.
    {
        Stage s;
        s.v.sync(grid(20, 20), s.now);
        s.frame();
        using K = artboard::RawPointer::Kind;
        s.touch(K::Down, 600, 300);
        s.frame();
        for (int i = 1; i <= 20; ++i) { s.touch(K::Move, 600 - i * 9.6, 300 - i * 5.6); s.frame(40); }
        s.touch(K::Up, 408, 188);
        s.frame(40);
        CHECK(s.tapped.empty());                  // a drag is not a tap
        for (int i = 0; i < 400; ++i) s.frame();
        s.tap(180, 60);                           // 192 = two columns of 96, 112 = two rows of 56
        CHECK(s.tapped == "r2>c2 ");
        // A fling goes on; the touch that stops it does nothing else.
        s.tapped.clear();
        s.touch(K::Down, 600, 380);
        for (int i = 1; i <= 6; ++i) { s.frame(); s.touch(K::Move, 600, 380 - i * 30); }
        s.touch(K::Up, 600, 200);
        s.frame();
        CHECK(s.v.animating());
        s.tap(300, 200);
        CHECK(s.tapped.empty());
        for (int i = 0; i < 100; ++i) s.frame();
        CHECK(!s.v.animating());
        s.tap(300, 200);
        CHECK(!s.tapped.empty());
        // Far past the end it comes back to the last row.
        for (int n = 0; n < 12; ++n)
        {
            s.touch(K::Down, 600, 380);
            for (int i = 1; i <= 6; ++i) { s.frame(); s.touch(K::Move, 600, 380 - i * 55); }
            s.touch(K::Up, 600, 50);
            for (int i = 0; i < 60; ++i) s.frame();
        }
        for (int i = 0; i < 300; ++i) s.frame();
        s.tapped.clear();
        s.tap(180, 390);
        CHECK(s.tapped == "r19>c2 ");
    }
    // Names with two-byte letters, at every width: always whole characters, and what comes after is still drawn.
    {
        Stage s;
        cairo_t *c = cairo_create(s.image);
        artboard::CairoTarget t;
        t.setContext(c);
        const std::string name = "Đầu ra é°é°é° ngoài";
        bool whole = true, narrow = true, cut = false;
        for (double w = 0; w < 160; w += 1)
        {
            std::vector<std::string> got = wrapped(t, name, w, 13, font::sans(), 2);
            got.push_back(fitted(t, name, w, 13, font::sans()));
            for (const std::string &l : got)
            {
                whole = whole && wholeCharacters(l);
                narrow = narrow && t.measureText(l, 13, font::sans()) <= w;
                cut = cut || l.size() > 3;
            }
            words(t, name, 0, 20, w, 13, font::sans(), palette::white());
        }
        CHECK(whole && narrow && cut);
        CHECK(cairo_status(c) == CAIRO_STATUS_SUCCESS);
        CHECK(wrapped(t, "Built-in codec output", 90, 13, font::sans(), 2).size() == 2);
        t.setContext(nullptr);
        cairo_destroy(c);
    }
    std::printf("%d checks, %d failed\n", gChecks, gFailed);
    return gFailed ? 1 : 0;
}
