#include "Timecode.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace arstro
{
namespace video
{
    int Timecode::base() const { return std::max(1, (int)std::lround((double)fpsN / fpsD)); }
    bool Timecode::drop() const { return fpsD == 1001 && (base() == 30 || base() == 60); }
    static int64_t count(int64_t h, int64_t m, int64_t s, int64_t f, int64_t base, int64_t dropn)
    {
        const int64_t minutes = h * 60 + m;
        return (minutes * 60 + s) * base + f - dropn * (minutes - minutes / 10);
    }
    std::string Timecode::label() const
    {
        const int64_t b = base(), dropn = drop() ? (b == 30 ? 2 : 4) : 0;
        const int64_t day = b * 86400 - dropn * (1440 - 144);
        int64_t c = ((frames % day) + day) % day;
        if (dropn)
        {
            const int64_t ten = b * 600 - dropn * 9, per = b * 60 - dropn, d = c / ten, m = c % ten;
            c += dropn * 9 * d + (m > dropn ? dropn * ((m - dropn) / per) : 0);
        }
        char o[40];
        std::snprintf(o, sizeof o, "%02d:%02d:%02d%c%02d", (int)(c / (b * 3600) % 24), (int)(c / (b * 60) % 60), (int)(c / b % 60), dropn ? ';' : ':', (int)(c % b));
        return o;
    }
    Json Timecode::json(double wall) const
    {
        const std::time_t t = (std::time_t)wall;
        std::tm tm{};
        ::localtime_r(&t, &tm);
        char w[40], ms[50];
        std::strftime(w, sizeof w, "%Y-%m-%dT%H:%M:%S", &tm);
        std::snprintf(ms, sizeof ms, "%s.%03d", w, (int)((wall - (double)t) * 1000));
        Json j = Json::object();
        j.set("tc", label()).set("frames", frames).set("rate", std::to_string(fpsN) + "/" + std::to_string(fpsD)).set("base", base()).set("drop", drop()).set("wallclock", std::string(ms));
        return j;
    }
    bool Timecode::fromJson(const Json &j, Timecode &out)
    {
        int n = 0, d = 0;
        if (std::sscanf(j["rate"].text().c_str(), "%d/%d", &n, &d) != 2 || n < 1 || d < 1) return false;
        out = {j["frames"].integer(), n, d};
        return true;
    }
    bool Timecode::parse(const std::string &label, int fpsN, int fpsD, Timecode &out, std::string &error)
    {
        int h, m, s, f, used = 0;
        char sep = 0;
        out = {0, fpsN, fpsD};
        if (std::sscanf(label.c_str(), "%2d:%2d:%2d%c%2d%n", &h, &m, &s, &sep, &f, &used) != 5 || (size_t)used != label.size() || (sep != ':' && sep != ';') ||
            h < 0 || h > 23 || m < 0 || m > 59 || s < 0 || s > 59 || f < 0 || f >= out.base())
        {
            error = "'" + label + "' is not a timecode HH:MM:SS:FF with FF under " + std::to_string(out.base());
            return false;
        }
        const int64_t dropn = out.drop() ? (out.base() == 30 ? 2 : 4) : 0;
        if (dropn && m % 10 && s == 0 && f < dropn) { error = "'" + label + "' does not exist in drop frame timecode"; return false; }
        out.frames = count(h, m, s, f, out.base(), dropn);
        return true;
    }
    Timecode Timecode::ofDay(double wall, int fpsN, int fpsD)
    {
        const std::time_t t = (std::time_t)wall;
        std::tm tm{};
        ::localtime_r(&t, &tm);
        Timecode c{0, fpsN, fpsD};
        const int64_t dropn = c.drop() ? (c.base() == 30 ? 2 : 4) : 0;
        int64_t f = std::min<int64_t>(c.base() - 1, (int64_t)((wall - (double)t) * c.base()));
        if (dropn && tm.tm_min % 10 && tm.tm_sec == 0 && f < dropn) f = dropn;  // that label does not exist
        c.frames = count(tm.tm_hour, tm.tm_min, std::min(tm.tm_sec, 59), f, c.base(), dropn);
        return c;
    }

    bool parseRate(const std::string &text, int &n, int &d)
    {
        char *end = nullptr;
        const double v = std::strtod(text.c_str(), &end);
        if (end == text.c_str() || *end || !(v >= 1 && v <= 480)) return false;
        const long whole = std::lround(v);
        if (std::fabs(v - (double)whole) < 0.0005) { n = (int)whole; d = 1; return true; }
        const long up = (long)std::ceil(v);
        if (std::fabs(v - (double)up * 1000 / 1001) < 0.006) { n = (int)up * 1000; d = 1001; return true; }
        n = (int)std::lround(v * 1000); d = 1000;
        return true;
    }
    std::string rateText(int n, int d)
    {
        char b[32];
        std::snprintf(b, sizeof b, "%.3f", (double)n / d);
        std::string s = b;
        while (s.back() == '0') s.pop_back();
        if (s.back() == '.') s.pop_back();
        if (d == 1001 && s != "23.976") { std::snprintf(b, sizeof b, "%.2f", (double)n / d); s = b; }
        return s;
    }
}
}
