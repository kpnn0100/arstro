#include "Screen.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
namespace camera
{
    Layout placePlayer(const Screen &s)
    {
        using namespace measure;
        Screen live = s;
        live.player = false;
        live.sheet = Sheet::None;
        Layout l = place(live);  // what leaves, leaves from where it stands
        for (Place &p : l.at) p.shown = p.press = false;
        const auto put = [&](Part p, double x, double y, double w, double h, bool shown, bool press = false) {
            shown = shown && !s.clean;
            l.at[(int)p] = {{x, y, w, h}, shown, shown && press};
        };
        const double low = s.h - s.bottom - 8.0, right = s.w - kEdge, y = s.top + 4.0, beside = kEdge + kPress + kGap;
        put(Part::Back, kEdge, y, kPress, kPress, true, true);
        const double version = std::max(kPress, s.version);
        put(Part::Version, right - version, y, version, kPress, s.version > 0, true);
        put(Part::Title, beside, y + (kPress - kPill) * 0.5, std::min(s.title, right - beside - (s.version > 0 ? version + kGap : 0.0)), kPill, s.title > 0);
        // the bar beside the buttons, or over them where that would leave a finger too little of it
        const double buttons = 3 * kPress + 2 * kGap;
        const bool two = s.w - 2 * kEdge - buttons - kGap < 360.0;
        const double row = low - kPress, bar = two ? row - kGap - kPress : row, from = two ? kEdge : kEdge + buttons + kGap, first = two ? (s.w - buttons) * 0.5 : kEdge;
        put(Part::StepBack, first, row, kPress, kPress, !s.photo, true);
        put(Part::Play, first + kPress + kGap, row, kPress, kPress, !s.photo, true);
        put(Part::StepOn, first + 2 * (kPress + kGap), row, kPress, kPress, !s.photo, true);
        put(Part::Bar, from, bar, right - from, kPress, !s.photo, true);
        put(Part::Note, kEdge, (s.photo ? low : bar - kGap) - kPill, std::min(s.note, right - kEdge), kPill, s.note > 0);
        l.left = kEdge;
        l.right = right;
        l.under = y + kPress + 8.0;
        return l;
    }

    Layout place(const Screen &s)
    {
        using namespace measure;
        if (s.player) return placePlayer(s);
        Layout l;
        const bool open = s.sheet != Sheet::None, take = s.recording || s.finishing, tight = small(s);
        const auto put = [&](Part p, double x, double y, double w, double h, bool shown, bool press = false) {
            l.at[(int)p] = {{x, y, w, h}, shown, shown && press};
        };
        const double low = s.h - s.bottom;

        // ── the right side: three modes, the large button, the gallery ──
        const double shut = shutter(s), column = std::max(shut, 76.0), cx = s.w - kEdge - column * 0.5;
        const double modes = 3 * kPress + 8.0, solid = modes + shut + kPress, room = low - s.top - 8.0;
        const double gap = std::clamp((room - solid) * 0.5, 4.0, 22.0), all = solid + 2 * gap;
        double y = std::clamp((s.h - all) * 0.5, s.top + 4.0, std::max(s.top + 4.0, low - 4.0 - all));
        const Part mode[3] = {Part::Photo, Part::Video, Part::Raw};
        for (int i = 0; i < 3; ++i) put(mode[i], cx - 34.0, y + 4.0 + kPress * i, 68.0, kPress, !s.clean, !take);
        y += modes + gap;
        put(Part::Record, cx - shut * 0.5, y, shut, shut, true, !s.finishing);
        l.right = s.w - kEdge - column - 12.0;
        const double markerW = std::max(kPress, s.marker);
        put(Part::Marker, l.right - markerW, y + (shut - kPress) * 0.5, markerW, kPress, s.recording && !s.clean, true);
        y += shut + gap;
        put(Part::Gallery, cx - kPress * 0.5, y, kPress, kPress, !s.clean, true);

        // ── the left side; an open sheet stands over it ──
        const double four = 4 * kPress + 3 * kGap;
        y = (s.h - four) * 0.5;
        for (Part p : {Part::Look, Part::Monitor, Part::Settings, Part::Fit})
        {
            put(p, kEdge, y, kPress, kPress, !s.clean && !open, true);
            y += kPress + kGap;
        }
        put(Part::Sheet, 0, 0, sheet(s), s.h, open, true);
        l.left = open ? sheet(s) + 12.0 : kEdge + kPress + 12.0;

        // ── the top strip: what does not fit is said shorter, the time of the take never ──
        const double from = open ? l.left : kEdge, wide = l.right - from, takeW = take ? s.take + 8.0 : 0.0, stripY = s.top + 4.0;
        const auto fits = [&](int a, int b) { return (open ? 0.0 : s.source[a] + 8.0) + takeW + s.room[b] <= wide; };
        const int tries[5][2] = {{0, 0}, {0, 1}, {0, 2}, {1, 1}, {1, 2}};
        l.sourceForm = 1;
        l.roomForm = 2;
        for (const auto &t : tries) if (fits(t[0], t[1])) { l.sourceForm = t[0]; l.roomForm = t[1]; break; }
        const double roomW = std::min(s.room[l.roomForm], std::max(0.0, wide - takeW)), sourceW = std::min(s.source[l.sourceForm], std::max(0.0, wide - takeW - roomW - 8.0));
        put(Part::Source, kEdge, stripY, sourceW, kPill, !s.clean && !open);
        put(Part::Room, l.right - roomW, stripY, roomW, kPill, !s.clean);
        const double a = open ? from : from + sourceW + 8.0, b = l.right - roomW - 8.0;
        put(Part::Take, open ? a : a + std::max(0.0, b - a - s.take) * 0.5, stripY, s.take, kPill, take);
        l.under = stripY + kPill + 8.0;

        // ── the lower edge ──
        const double floor = low - 8.0, sw = (tight ? 132.0 : 168.0) + 2 * kScopePad, sh = (tight ? 56.0 : 72.0) + 2 * kScopePad;
        double x = l.left;
        put(Part::Histogram, x, floor - sh, sw, sh, s.histogram && !s.clean);
        if (s.histogram) x += sw + kGap;
        put(Part::Waveform, x, floor - sh, sw, sh, s.waveform && !s.clean);
        const double meter = tight ? 84.0 : 120.0;
        put(Part::Sound, s.w - 124.0 - 21.0, floor - meter, 21.0, meter, s.sound && !s.clean);
        const bool scopes = s.histogram || s.waveform;
        const double end = scopes ? l.right - 21.0 - 40.0 : s.w - 124.0 - 21.0 - 12.0;
        put(Part::LookWords, l.left, floor - (scopes ? sh + 8.0 : 0.0) - kPill, std::min(s.lookWords, end - l.left), kPill, s.look && !s.clean);
        put(Part::Legend, l.left, l.under, 140.0, 118.0, s.legend && !s.clean);
        return l;
    }

    artboard::Rect pictureRect(double w, double h, double picW, double picH, double whole)
    {
        if (picW <= 0 || picH <= 0) return {0, 0, w, h};
        const double fill = std::max(w / picW, h / picH), all = std::min(w / picW, h / picH), k = fill + (all - fill) * whole;
        const double pw = std::round(picW * k), ph = std::round(picH * k);
        return {std::floor((w - pw) * 0.5), std::floor((h - ph) * 0.5), pw, ph};
    }

    bool bare(const Layout &l, double x, double y)
    {
        for (const Place &p : l.at)
            if (p.shown && p.r.contains({x, y})) return false;
        return true;
    }

    Tap tapOnPicture(const Screen &s, const Layout &l, double x, double y)
    {
        if (!bare(l, x, y)) return Tap::Nothing;
        if (s.sheet != Sheet::None) return Tap::CloseSheet;
        return s.clean ? Tap::Show : Tap::Hide;
    }

    double blink(double ms)
    {
        return artboard::reducedMotion() ? 1.0 : 0.625 + 0.375 * std::cos(2.0 * M_PI * ms / 1200.0);
    }
}
}
