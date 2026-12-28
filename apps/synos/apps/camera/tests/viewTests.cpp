/*
 *  synos.camera — the views measured one frame at a time (arstro.rule.animation), and the picture's own pixels, with no
 *  window: a Cairo image, and a preview file this test writes the way synos-video does.
 */
#include "../view/Gallery.h"
#include "../view/LivePicture.h"
#include "adapter/native/CairoTarget.h"
#include "Fonts.h"
#include <cstdio>

using namespace arstro;
using namespace arstro::camera;

static int gFailed = 0, gChecks = 0;
#define CHECK(c) do { ++gChecks; if (!(c)) { ++gFailed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR(a, b, d) do { ++gChecks; const double x_ = (a), y_ = (b); if (std::fabs(x_ - y_) > (d)) { ++gFailed; \
    std::printf("FAIL %s:%d  %s = %g, want %g\n", __FILE__, __LINE__, #a, x_, y_); } } while (0)

/** What synos-video keeps in shared memory, with one colour for each quarter of the frame. */
struct Preview
{
    std::string path = "/dev/shm/synos-camera-view-" + std::to_string(::getpid());
    video::PreviewHeader *h = nullptr;
    uint64_t n = 0;

    Preview()
    {
        const int fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_TRUNC, 0600);
        if (fd < 0 || ::ftruncate(fd, (off_t)video::kPreviewBytes) != 0) std::exit(2);
        h = (video::PreviewHeader *)::mmap(nullptr, video::kPreviewBytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        ::close(fd);
        std::memcpy(h->magic, "SYNOSPV1", 8);
        h->headerBytes = video::kPreviewHeaderBytes;
        h->slotBytes = video::kPreviewSlotBytes;
    }
    ~Preview() { ::munmap(h, video::kPreviewBytes); ::unlink(path.c_str()); }
    void frame(int w, int hgt)
    {
        ++n;
        video::PreviewSlot &s = h->slot[n % 3];
        s.seq.fetch_add(1);
        s.width = (uint32_t)w; s.height = (uint32_t)hgt; s.stride = (uint32_t)w * 4; s.frame = n;
        uint8_t *p = (uint8_t *)h + video::kPreviewHeaderBytes + (n % 3) * video::kPreviewSlotBytes;
        for (int y = 0; y < hgt; ++y)
            for (int x = 0; x < w; ++x, p += 4)
            {
                p[0] = x < w / 2 ? 255 : 0;    // B: the left half
                p[1] = y < hgt / 2 ? 255 : 0;  // G: the upper half
                p[2] = x < w / 2 ? 0 : 255;    // R: the right half
                p[3] = 255;
            }
        s.seq.fetch_add(1);
        h->latest.store(n);
    }
};

struct Page
{
    cairo_surface_t *image;
    int w, h;
    Page(int w, int h) : image(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h)), w(w), h(h) {}
    ~Page() { cairo_surface_destroy(image); }
    void draw(const artboard::Segment &s)
    {
        artboard::CairoTarget t;
        cairo_t *c = cairo_create(image);
        cairo_set_source_rgb(c, 1, 0, 1);
        cairo_paint(c);
        t.setContext(c);
        s.render(t, artboard::Transform::identity());
        t.setContext(nullptr);
        cairo_destroy(c);
        cairo_surface_flush(image);
    }
    uint32_t at(double x, double y) const
    {
        return *(uint32_t *)(cairo_image_surface_get_data(image) + (int)y * cairo_image_surface_get_stride(image) + (int)x * 4) & 0xffffff;
    }
};

static void picture()  // R-CAM-3
{
    Preview pre;
    LivePicture v;
    v.width.set(900);
    v.height.set(700);
    Live l;
    l.previewPath = pre.path;
    v.show(l);
    double now = 1000;
    const auto rest = [&](int frames) { for (int i = 0; i < frames; ++i) { v.advance(now += 8); } };

    CHECK(v.pump(now) == LivePicture::Pumped::Nothing);
    CHECK(pre.h->viewer.load() != 0);  // looked at: the source runs (R-CAM-4)
    pre.frame(640, 360);
    CHECK(v.pump(now) == LivePicture::Pumped::Turned);  // the first one: the veil goes
    CHECK(v.pump(now) == LivePicture::Pumped::Nothing && v.frames() == 1);  // copied once
    pre.frame(640, 360);
    CHECK(v.pump(now) == LivePicture::Pumped::Picture && v.frames() == 2);
    rest(80);

    Page page(900, 700);
    const auto fits = [&](double ratio) {
        const artboard::Rect r = v.pictureRect();
        NEAR(r.w / r.h, ratio, 0.01);                       // its own proportions
        CHECK(r.w == 900 || r.h == 700);                    // and as large as it can be
        NEAR(r.x * 2 + r.w, 900, 1.0);
        NEAR(r.y * 2 + r.h, 700, 1.0);
        page.draw(v);
        const auto colour = [&](double fx, double fy) { return page.at(r.x + r.w * fx, r.y + r.h * fy); };
        CHECK(colour(0.25, 0.25) == 0x00ffff && colour(0.75, 0.25) == 0xffff00);  // the service's bytes, unchanged
        CHECK(colour(0.25, 0.75) == 0x0000ff && colour(0.75, 0.75) == 0xff0000);
        CHECK(colour(0.49, 0.25) == 0x00ffff && colour(0.51, 0.25) == 0xffff00);  // the middle is in the middle
        if (r.y > 40) CHECK(page.at(450, r.y - 6) == 0 && page.at(450, r.y + r.h + 6) == 0);  // black beside it
        if (r.x > 40) CHECK(page.at(r.x - 6, 350) == 0);
    };
    fits(640.0 / 360);
    pre.frame(200, 400);  // a tall one
    v.pump(now);
    rest(1);
    fits(0.5);

    // The tally comes as a fade, never at once, and goes (R-CAM-6, R-CAM-18).
    l.recording = true;
    v.show(l);
    double last = v.tallyAmount(), most = 0;
    for (int i = 0; i < 60; ++i) { v.advance(now += 8); most = std::max(most, std::fabs(v.tallyAmount() - last)); last = v.tallyAmount(); }
    CHECK(last == 1.0 && most > 0 && most <= 0.08);
    page.draw(v);
    CHECK((page.at(450, 1.5) >> 16) > 150 && (page.at(450, 1.5) & 0xff) < 120);

    // No new picture for a while: the page is told once, to say so.
    CHECK(v.pump(now + 2000) == LivePicture::Pumped::Turned);
    CHECK(v.pump(now + 2010) == LivePicture::Pumped::Nothing);
}

static Row row(const std::string &id, Row::Kind kind)
{
    Row r;
    r.id = r.title = id;
    r.kind = kind;
    r.max = 100;
    return r;
}
static void rowsTravel()  // R-CAM-18
{
    PanelView p;
    double now = 1000;
    const std::vector<Row> two{row("a", Row::Kind::Switch), row("c", Row::Kind::Switch)}, three{two[0], row("b", Row::Kind::Slider), two[1]};
    p.show(two, 300, true, now);
    const double low = p.rows()[1]->y.value(), high = p.height.value();
    p.show(three, 300, false, now);
    CHECK(p.rows().size() == 2);  // not under a finger
    p.show(three, 300, true, now);
    CHECK(p.rows().size() == 3);
    const auto c = p.rows()[2], b = p.rows()[1];
    CHECK(c->y.value() == low && b->opacity.value() == 0.0);
    double last = low, step = 0;
    for (int i = 0; i < 100; ++i)
    {
        p.advance(now += 8);
        step = std::max(step, std::fabs(c->y.value() - last));
        last = c->y.value();
    }
    CHECK(last > low + 40 && step < 12.0);
    CHECK(b->opacity.value() == 1.0 && p.height.value() > high + 40);
    p.show(two, 300, true, now);
    CHECK(b->opacity.value() == 1.0);  // it leaves by fading
    p.advance(now += 80);
    CHECK(b->opacity.value() > 0.0 && b->opacity.value() < 1.0);
    for (int i = 0; i < 100; ++i) p.advance(now += 8);
    CHECK(b->isFadedOut() && p.rows()[1]->y.value() == low);
}
static void takesTravel()  // R-CAM-12, R-CAM-18
{
    GalleryList g;
    double now = 1000;
    std::vector<Take> takes(3);
    for (int i = 0; i < 3; ++i)
    {
        takes[(size_t)i].name = "T" + std::to_string(i);
        takes[(size_t)i].day = "Today";
        takes[(size_t)i].versions.push_back({"raw", "RAW", "1 MB", false});
    }
    g.show(takes, false, 800, true, now);
    const double whole = g.place(0, 1000);
    for (int i = 0; i < 60; ++i) { g.advance(now += 8); g.place(0, 1000); }
    const auto third = g.rows()[2];
    const double from = third->y.value();
    takes.erase(takes.begin() + 1);
    g.show(takes, false, 800, true, now);
    double last = from, step = 0;
    for (int i = 0; i < 120; ++i)
    {
        g.advance(now += 8);
        g.place(0, 1000);
        step = std::max(step, std::fabs(third->y.value() - last));
        last = third->y.value();
    }
    CHECK(g.rows().size() >= 2 && last < from - 50 && step < 14.0);
    CHECK(g.place(0, 1000) < whole - 50);
}

int main()
{
    kit::registerFonts();
    picture();
    rowsTravel();
    takesTravel();
    std::printf("%d checks, %d failed\n", gChecks, gFailed);
    return gFailed ? 1 : 0;
}
