/*
 *  synos.camera — the views measured one frame at a time (arstro.rule.animation), and the picture's own pixels, with no
 *  window: a Cairo image, and a preview file this test writes the way synos-video does.
 */
#include "../view/Glass.h"
#include "../view/LivePicture.h"
#include "../view/PlayBar.h"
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
    // It fills the screen: the middle of each half is where it should be, and there is no black.
    {
        const artboard::Rect r = v.pictureRect();
        CHECK(r.h == 700 && r.w > 1200 && v.covers());
        page.draw(v);
        CHECK(page.at(5, 5) == 0x00ffff && page.at(894, 694) == 0xff0000 && page.at(445, 100) == 0x00ffff && page.at(455, 100) == 0xffff00);
    }
    // To the whole frame it travels, with one scale at every moment (R-CAM-24).
    v.setFit(Fit::Whole);
    double wide = v.pictureRect().w, step = 0;
    int between = 0;
    for (int i = 0; i < 60; ++i)
    {
        rest(1);
        const artboard::Rect r = v.pictureRect();
        step = std::max(step, wide - r.w);
        CHECK(r.w <= wide && std::fabs(r.w / r.h - 640.0 / 360) < 0.01);
        between += r.w < 1240 && r.w > 905;
        wide = r.w;
    }
    CHECK(between > 10 && step < 45 && !v.covers());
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

/** One finger's tap in the middle of `r`. */
static void tap(artboard::Segment &root, double x, double y)
{
    using T = artboard::Gesture::Type;
    for (T t : {T::Down, T::Up, T::Click})
    {
        artboard::Gesture g{};
        g.type = t;
        g.pos = g.start = {x, y};
        root.onGesture(g);
    }
}
static void lockedIsStillAControl()  // R-CAM-25, R-CAM-6
{
    auto root = std::make_shared<artboard::Segment>();
    auto pic = std::make_shared<LivePicture>();
    auto modes = std::make_shared<ModeColumn>();
    auto shut = std::make_shared<Shutter>();
    for (artboard::Segment *s : {root.get(), (artboard::Segment *)pic.get()}) { s->width.set(800); s->height.set(480); }
    modes->x.set(708); modes->y.set(64); modes->width.set(76); modes->height.set(176);
    shut->x.set(708); shut->y.set(262); shut->width.set(76); shut->height.set(76);
    for (std::shared_ptr<artboard::Segment> s : {std::shared_ptr<artboard::Segment>(pic), std::shared_ptr<artboard::Segment>(modes), std::shared_ptr<artboard::Segment>(shut)}) root->addChild(s);
    int bare = 0, picked = -1, pressed = 0;
    pic->onTouch = [&](double, double) { ++bare; };
    modes->onPick = [&](int i) { picked = i; };
    shut->onTap = [&] { ++pressed; };
    tap(*root, 400, 240);
    CHECK(bare == 1);
    tap(*root, 746, 64 + 4 + 56 * 2 + 28);
    CHECK(picked == 2 && bare == 1);
    modes->locked = true;
    picked = -1;
    tap(*root, 746, 96);
    CHECK(picked == -1 && bare == 1);
    tap(*root, 746, 300);
    CHECK(pressed == 1);
    shut->show(true, false, false);
    tap(*root, 746, 300);
    CHECK(pressed == 1 && bare == 1);
}
static void sheetTravels()  // R-CAM-26, arstro.rule.animation 2 and 3
{
    SheetView s("Look");
    double now = 1000;
    s.arrange(330, 480, 28, 20, 14, 600);
    s.advance(now);
    s.setOpen(true, now);
    double lastX = s.x.value(), lastA = s.opacity.value(), mostA = 0;
    CHECK(lastX == -36.0 && lastA == 0.0 && s.enabled);
    const auto step = [&] {
        s.advance(now += 8);
        mostA = std::max(mostA, std::fabs(s.opacity.value() - lastA));
        lastX = s.x.value();
        lastA = s.opacity.value();
    };
    for (int i = 0; i < 8; ++i) step();
    CHECK(lastX > -36.0 && lastX < 0.0 && lastA > 0.0 && lastA < 1.0);  // on its way
    for (int i = 0; i < 40; ++i) step();
    CHECK(lastX == 0.0 && lastA == 1.0);
    s.setOpen(false, now);
    CHECK(!s.enabled);
    bool goneBefore = false;
    double first = 0;
    for (int i = 0; i < 40; ++i)
    {
        const double x0 = lastX, a0 = lastA;
        step();
        if (i == 0) first = std::fabs(lastX - x0);
        if (a0 > 0.0 && lastA == 0.0) goneBefore = lastX > -36.0 || x0 > -36.0;  // it still moved when it went
    }
    CHECK(goneBefore && lastX == -36.0 && lastA == 0.0);
    CHECK(first < 0.5);     // it starts slowly
    CHECK(mostA <= 0.06);   // and nothing pops
}

static double light(const artboard::Color &c)
{
    const auto f = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * f(c.r) + 0.7152 * f(c.g) + 0.0722 * f(c.b);
}
static artboard::Color over(const artboard::Color &c, const artboard::Color &under)
{
    return {c.r * c.a + under.r * (1 - c.a), c.g * c.a + under.g * (1 - c.a), c.b * c.a + under.b * (1 - c.a), 1.0};
}
static void readableOverWhite()  // R-CAM-28
{
    const artboard::Color white{1, 1, 1, 1}, glass = over(look::glass(), white), sheet = over(look::sheet(), white);
    const auto ratio = [&](const artboard::Color &a, const artboard::Color &b) { const double x = light(a), y = light(b); return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05); };
    CHECK(ratio(palette::white(), glass) >= 4.5 && ratio(look::onGlass(), glass) >= 4.5);
    CHECK(ratio(palette::white(), over(palette::whiteAlpha(0.16), glass)) >= 4.5);  // the chosen mode
    CHECK(ratio(palette::warning(), glass) >= 4.5);
    CHECK(ratio(palette::foreground(), sheet) >= 4.5 && ratio(look::small(), sheet) >= 4.5 && ratio(look::onGlass(), sheet) >= 4.5);
    CHECK(ratio(look::onGlass(), over(palette::whiteAlpha(0.08), sheet)) >= 4.5);   // a chip
}

static void nothingIsSmall()  // R-CAM-27, inside the sheets
{
    for (const double w : {302.0, 332.0})  // 5 and 7 inch
    {
        std::vector<Row> rows{row("choice", Row::Kind::Choice), row("chips", Row::Kind::Chips), row("slider", Row::Kind::Slider), row("switch", Row::Kind::Switch), row("button", Row::Kind::Button), row("field", Row::Kind::Field)};
        rows[0].options = {{"a", "Off"}, {"b", "2.39"}, {"c", "16:9"}, {"d", "1:1"}};
        rows[1].options = {{"a", "1"}, {"b", "3840 \xC3\x97 2160"}, {"c", "1920 \xC3\x97 1080"}, {"d", "1280 \xC3\x97 720"}, {"e", "A camera with a very long name that does not end"}};
        PanelView p;
        p.show(rows, w, true, 1000);
        p.advance(1008);
        p.advance(1016);
        for (const auto &r : p.rows())
        {
            CHECK(r->height.value() >= 64);
            if (r->row().kind == Row::Kind::Switch || r->row().kind == Row::Kind::Button) continue;  // the whole row is touched
            CHECK(r->childCount() == 1);
            const auto *c = static_cast<const Control *>(r->children()[0].get());
            for (size_t i = 0; i < std::max<size_t>(1, r->row().options.size()); ++i)
            {
                const artboard::Rect a = c->part(i);
                CHECK(a.w >= 56 && a.h >= 56 && a.x >= 0 && a.x + a.w <= w + 0.01 && c->y.value() + a.y + a.h <= r->height.value());
                for (size_t k = 0; k < i; ++k)
                {
                    const artboard::Rect b = c->part(k);
                    CHECK(a.x >= b.x + b.w - 0.01 || b.x >= a.x + a.w - 0.01 || a.y >= b.y + b.h - 0.01 || b.y >= a.y + a.h - 0.01);
                }
            }
            for (const auto &inner : c->children()) CHECK(inner->height.value() >= 56);  // the line, the text field
        }

        Take t;
        t.name = "S12A_SH3_T01_20261228_141630";
        t.canCopy = true;
        t.note = "The bell is late, and the second half is a little soft";
        t.versions = {{"magicyuv", "MagicYUV", "1.9 GB", true}, {"raw", "RAW", "5.1 GB", false}, {"h264", "H.264 1080p", "80 MB", false}};
        JobLine j;
        j.id = 7; j.failed = true;
        j.text = "FFV1 copy failed: /dev/shm/a/very/long/path/without/a/space/S12A_SH3_T01_20261228_141630/S12A_SH3_T01.FFV1.mkv: No space left";
        t.jobs = {j};
        TakeRow r(t);
        r.open = true;
        r.show(t, false);
        r.arrange(w);
        r.width.set(w);
        r.height.set(r.target);
        std::vector<artboard::Rect> all;
        for (const auto &c : r.children()) all.push_back({c->x.value(), c->y.value(), c->width.value(), c->height.value()});
        CHECK(all.size() == 10);
        for (size_t i = 0; i < all.size(); ++i)
        {
            const artboard::Rect &a = all[i];
            CHECK(a.w >= 56 && a.h >= 56 && a.x >= 0 && a.x + a.w <= w + 0.01 && a.y + a.h <= r.target + 0.01);
            for (size_t k = 0; k < i; ++k)
            {
                const artboard::Rect &b = all[k];
                CHECK(a.x >= b.x + b.w - 0.01 || b.x >= a.x + a.w - 0.01 || a.y >= b.y + b.h - 0.01 || b.y >= a.y + a.h - 0.01);
            }
        }
    }
    // A reason is whole, also when one word of it is wider than the line (R-CAM-11).
    const std::string why = "ffmpeg: /dev/shm/a/very/long/path/without/a/space/S12A_SH3_T01_20261228_141630.mkv: No such file";
    std::string back;
    for (const std::string &l : linesOf(why, 160, look::subSize())) { CHECK(ruler().measureText(l, look::subSize(), font::sans()) <= 160.5); back += l; }
    std::string want;
    for (char c : why) if (c != ' ') want += c;
    back.erase(std::remove(back.begin(), back.end(), ' '), back.end());
    CHECK(back == want);
}

/** The bar goes with the pictures, and a finger outranks them until its own picture has come (R-CAM-30). */
static void barFollowsFinger()
{
    using T = artboard::Gesture::Type;
    std::vector<std::pair<CameraModel::Scrub, double>> told;
    PlayBar b;
    b.onScrub = [&](CameraModel::Scrub p, double s) { told.push_back({p, s}); };
    b.width.set(600);
    b.height.set(56);
    b.show(2.0, 10.0, 0.04, 1000);
    CHECK(b.seconds() == 2.0);
    const artboard::Rect r = b.track();
    CHECK(r.w > 300 && r.x > 50);
    const auto touch = [&](T t, double part) { artboard::Gesture g{}; g.type = t; g.pos = g.start = {r.x + r.w * part, 28.0}; b.onGesture(g); };
    touch(T::Down, 0.5); touch(T::DragStart, 0.5);
    b.show(2.0, 10.0, 0.04, 1100);
    NEAR(b.seconds(), 5.0, 0.01);
    touch(T::Drag, 0.7); touch(T::Drag, 9.0);
    NEAR(b.seconds(), 10.0, 0.01);
    touch(T::Drag, 0.25); touch(T::Up, 0.25);
    CHECK(told.size() == 5 && told.front().first == CameraModel::Scrub::Begin && told.back().first == CameraModel::Scrub::End);
    NEAR(told.back().second, 2.5, 0.01);
    b.show(9.9, 10.0, 0.04, 1200);
    NEAR(b.seconds(), 2.5, 0.01);  // an older picture does not throw it back
    b.show(2.52, 10.0, 0.04, 1300);
    b.show(2.56, 10.0, 0.04, 1340);
    NEAR(b.seconds(), 2.56, 0.001);
    told.clear();
    touch(T::Down, 0.8); touch(T::Click, 0.8);
    CHECK(told.size() == 2 && told[1].first == CameraModel::Scrub::End);
    b.show(3.0, 10.0, 0.04, 4000);  // it never came
    NEAR(b.seconds(), 3.0, 0.001);
    CHECK(placeText(7.42) == "0:07.4" && placeText(59.96) == "1:00.0" && placeText(3723) == "1:02:03.0");
}

int main()
{
    kit::registerFonts();
    picture();
    rowsTravel();
    takesTravel();
    lockedIsStillAControl();
    sheetTravels();
    readableOverWhite();
    nothingIsSmall();
    barFollowsFinger();
    std::printf("%d checks, %d failed\n", gChecks, gFailed);
    return gFailed ? 1 : 0;
}
