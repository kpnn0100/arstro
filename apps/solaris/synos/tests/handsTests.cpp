// Hands (R-SYNOS-2): fingers in, the pointer and the wheel out. Times are in ms, places in dp.
#include "../Hands.h"
#include <cstdio>
#include <string>

using arstro::solaris_synos::Hands;

namespace
{
    int failed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %s:%d  %s\n   heard: %s\n", __FILE__, __LINE__, #x, r.heard.c_str()); ++failed; } } while (0)

    struct Rig
    {
        Hands h;
        std::string heard;           // d/m/u with the button and the place; w/s/z the wheel
        double up = 0, side = 0;     // dp scrolled
        int zoom = 0;
        bool page = false, live = false;
        double now = 1000;
        Rig()
        {
            h.pointer = [this](int k, double x, double y, int b, double) {
                if (k == 1 && x < 0) { heard += "leave "; return; }
                heard += std::string(k == 0 ? "d" : k == 1 ? "m" : "u") + (b == 2 ? "R" : "") + std::to_string((int)x) + "," + std::to_string((int)y) + " ";
            };
            h.wheel = [this](double, double, double dp, bool ctrl, bool sideways) { if (ctrl) zoom += dp > 0 ? 1 : -1; else (sideways ? side : up) += dp; };
            h.scrolls = [this](double, double) { return page; };
            h.direct = [this] { return live; };
        }
        void at(int phase, int id, double x, double y, double dt = 10) { now += dt; h.finger(phase, id, x, y, now); }
        void rest(double ms) { for (double t = 0; t < ms; t += 8) { now += 8; h.advance(now); } }
        void drag(double x0, double y0, double x1, double y1, int steps = 10)
        {
            at(0, 0, x0, y0);
            for (int i = 1; i <= steps; ++i) at(1, 0, x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps);
        }
        void two(double x0, double y0, double g0, double x1, double y1, double g1)
        {
            at(0, 0, x0 - g0 / 2, y0);
            at(0, 1, x0 + g0 / 2, y0, 30);
            for (int i = 1; i <= 20; ++i)
            {
                const double k = i / 20.0, x = x0 + (x1 - x0) * k, y = y0 + (y1 - y0) * k, g = g0 + (g1 - g0) * k;
                at(1, 0, x - g / 2, y);
                at(1, 1, x + g / 2, y, 0);
            }
        }
    };
}

int main()
{
    { Rig r; r.at(0, 0, 50, 60); CHECK(r.heard.empty()); r.at(1, 0, 53, 62); r.at(2, 0, 53, 62); CHECK(r.heard == "d50,60 u50,60 leave "); } // a wobble is a tap, where it landed
    { Rig r; r.drag(50, 60, 90, 60, 2); r.at(2, 0, 90, 60); CHECK(r.heard == "d50,60 m70,60 m90,60 m90,60 u90,60 leave "); }
    { Rig r; r.at(0, 0, 50, 60); r.rest(600); CHECK(r.heard == "dR50,60 uR50,60 "); r.at(1, 0, 90, 90); r.at(2, 0, 90, 90); CHECK(r.heard == "dR50,60 uR50,60 "); } // one menu, and nothing after it
    { Rig r; r.drag(50, 60, 90, 60, 2); r.rest(900); CHECK(r.heard.find('R') == std::string::npos); } // a drag that rests is a drag
    // a page: the finger scrolls it, then it runs on the same way
    { Rig r; r.page = true; r.drag(50, 300, 50, 100); CHECK(r.up == -200 && r.heard.empty()); r.at(2, 0, 50, 100); r.rest(1500); CHECK(r.up < -350); }
    { Rig r; r.page = true; r.drag(50, 300, 50, 100); r.at(2, 0, 50, 100, 300); r.rest(500); CHECK(r.up == -200); } // it had stopped
    { Rig r; r.page = true; r.drag(50, 300, 250, 300); CHECK(r.up == 0 && r.heard.find("d50,300") == 0); }          // sideways from a page is a drag out of it
    { Rig r; r.page = true; r.drag(50, 300, 50, 100); r.at(2, 0, 50, 100); r.rest(50); r.at(0, 0, 50, 100); const double was = r.up; r.rest(300); CHECK(r.up == was); } // a touch stops it
    // two fingers
    { Rig r; r.two(300, 200, 100, 300, 300, 100); CHECK(r.up > 85 && r.side == 0 && r.zoom == 0 && r.heard.empty()); r.at(2, 0, 250, 300); r.rest(1000); CHECK(r.up > 150); r.at(2, 1, 350, 300); CHECK(r.heard.empty()); }
    { Rig r; r.two(300, 200, 100, 150, 210, 100); CHECK(r.side < -130 && r.up == 0 && r.zoom == 0); }
    { Rig r; r.two(300, 200, 100, 300, 200, 300); CHECK(r.zoom == 6 && r.up == 0 && r.side == 0); r.at(2, 1, 450, 200); r.at(2, 0, 150, 200); r.rest(500); CHECK(r.up == 0 && r.side == 0); }
    { Rig r; r.two(300, 200, 300, 300, 200, 100); CHECK(r.zoom == -6); }
    { Rig r; r.drag(50, 60, 90, 60, 2); r.at(0, 1, 300, 300); r.at(1, 1, 300, 400); CHECK(r.up == 0); r.at(1, 0, 95, 60); CHECK(r.heard.find("m95,60") != std::string::npos); } // a drag is not taken over
    { Rig r; r.at(0, 0, 50, 60); r.at(0, 1, 90, 60); r.rest(800); CHECK(r.heard.empty()); } // two that rest are no right click
    // taken by the system
    { Rig r; r.drag(50, 60, 90, 60, 2); r.at(3, 0, 0, 0); CHECK(r.heard == "d50,60 m70,60 m90,60 u90,60 leave "); }
    { Rig r; r.at(0, 0, 50, 60); r.at(3, 0, 0, 0); r.rest(700); CHECK(r.heard.empty()); }
    { Rig r; r.live = true; r.at(0, 0, 50, 60); CHECK(r.heard == "d50,60 "); }
    std::printf(failed ? "%d failed\n" : "ok: hands\n", failed);
    return failed ? 1 : 0;
}
