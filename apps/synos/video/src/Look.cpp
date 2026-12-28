#include "Look.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <locale>
#include <sstream>

namespace arstro
{
namespace video
{
    // ── .cube ────────────────────────────────────────────────────────────────────────────────
    bool parseCube(const std::string &text, Cube &out, std::string &error)
    {
        out = Cube();
        std::istringstream in(text);
        std::string line;
        int n = 0;
        while (std::getline(in, line))
        {
            ++n;
            std::istringstream w(line);
            w.imbue(std::locale::classic());
            std::string key;
            if (!(w >> key) || key[0] == '#') continue;
            const auto bad = [&](const std::string &why) { error = "line " + std::to_string(n) + ": " + why; return false; };
            if (key == "LUT_1D_SIZE") return bad("a 1D LUT is not supported, only LUT_3D_SIZE");
            if (key == "LUT_3D_SIZE")
            {
                if (!(w >> out.size) || out.size < 2 || out.size > 129) return bad("LUT_3D_SIZE must be 2..129");
                out.data.reserve((size_t)out.size * (size_t)out.size * (size_t)out.size * 3);
            }
            else if (key == "DOMAIN_MIN" || key == "DOMAIN_MAX")
            {
                float *d = key == "DOMAIN_MIN" ? out.lo : out.hi;
                if (!(w >> d[0] >> d[1] >> d[2])) return bad(key + " needs three numbers");
            }
            else if (key == "TITLE" || key == "LUT_3D_INPUT_RANGE") continue;
            else
            {
                std::istringstream v(line);
                v.imbue(std::locale::classic());
                float r, g, b;
                std::string rest;
                if (!(v >> r >> g >> b) || (v >> rest)) return bad("not a .cube line: " + line.substr(0, 40));
                if (!std::isfinite(r) || !std::isfinite(g) || !std::isfinite(b)) return bad("not a number");
                if (out.data.size() >= 129u * 129 * 129 * 3) return bad("too many rows");
                out.data.insert(out.data.end(), {r, g, b});
            }
        }
        if (!out.size) { error = "there is no LUT_3D_SIZE line"; return false; }
        const size_t want = (size_t)out.size * (size_t)out.size * (size_t)out.size;
        if (out.data.size() != want * 3) { error = "LUT_3D_SIZE " + std::to_string(out.size) + " needs " + std::to_string(want) + " rows, the file has " + std::to_string(out.data.size() / 3); return false; }
        for (int c = 0; c < 3; ++c) if (!(out.hi[c] > out.lo[c])) { error = "DOMAIN_MAX must be over DOMAIN_MIN"; return false; }
        return true;
    }
    void Cube::apply(const float in[3], float out[3]) const
    {
        int i[3];
        float f[3];
        for (int c = 0; c < 3; ++c)
        {
            const float x = std::min(1.f, std::max(0.f, (in[c] - lo[c]) / (hi[c] - lo[c]))) * (float)(size - 1);
            i[c] = std::min((int)x, size - 2);
            f[c] = x - (float)i[c];
        }
        const size_t n = (size_t)size;
        const float *p = &data[(((size_t)i[2] * n + (size_t)i[1]) * n + (size_t)i[0]) * 3];
        const size_t dg = n * 3, db = n * n * 3;
        for (size_t c = 0; c < 3; ++c)
        {
            const auto lerp = [](float a, float b, float t) { return a + (b - a) * t; };
            const float a = lerp(lerp(p[c], p[c + 3], f[0]), lerp(p[c + dg], p[c + dg + 3], f[0]), f[1]);
            const float b = lerp(lerp(p[c + db], p[c + db + 3], f[0]), lerp(p[c + db + dg], p[c + db + dg + 3], f[0]), f[1]);
            out[c] = lerp(a, b, f[2]);
        }
    }

    // ── the built-in approximations: the controller's curves (monitor.py) ────────────────────
    static double display(double x)  // scene linear -> Rec.709 signal, with a soft shoulder
    {
        const double t = 0.75;
        if (x > t) x = t + (1 - t) * (1 - std::exp(-(x - t) / (1 - t)));
        x = std::min(1.0, std::max(0.0, x));
        return x < 0.018 ? 4.5 * x : 1.099 * std::pow(x, 0.45) - 0.099;
    }
    static double slog3(double cv) { return cv >= 171.2102946929 ? std::pow(10.0, (cv - 420.0) / 261.5) * 0.19 - 0.01 : (cv - 95.0) * 0.01125 / (171.2102946929 - 95.0); }
    static double vlog(double cv)
    {
        const double v = (cv - 64) / 876;
        return v < 0.181 ? (v - 0.125) / 5.6 : std::pow(10.0, (v - 0.598206) / 0.241514) - 0.00873;
    }
    static double hlg(double cv)
    {
        const double v = std::min(1.0, std::max(0.0, (cv - 64) / 876)), a = 0.17883277, b = 0.28466892, c = 0.55991073;
        return (v <= 0.5 ? v * v / 3 : (std::exp((v - c) / a) + b) / 12) / 0.265 * 0.9;
    }
    static const struct { const char *id, *name; double (*linear)(double); double chroma; } kBuiltin[] = {
        {"slog3", "S-Log3 to Rec.709 (approximation)", slog3, 1.55},
        {"vlog", "V-Log to Rec.709 (approximation)", vlog, 1.5},
        {"hlg", "HLG to Rec.709 (approximation)", hlg, 1.15}};
    std::string builtinLutName(const std::string &id)
    {
        for (const auto &b : kBuiltin) if (id == b.id) return b.name;
        return "";
    }
    std::vector<std::string> builtinLuts()
    {
        std::vector<std::string> v;
        for (const auto &b : kBuiltin) v.push_back(b.id);
        return v;
    }

    static constexpr int kSteps = 1024;
    static float table(const std::vector<float> &t, float x)
    {
        x = std::min(1.f, std::max(0.f, x)) * (kSteps - 1);
        const int i = std::min((int)x, kSteps - 2);
        return t[(size_t)i] + (t[(size_t)i + 1] - t[(size_t)i]) * (x - (float)i);
    }
    Look::Look(const LookPlan &plan, std::shared_ptr<const Cube> cube) : mPlan(plan), mCube(std::move(cube))
    {
        for (const auto &b : kBuiltin)
            if (plan.lut == b.id)
            {
                mChroma = (float)b.chroma;
                for (int i = 0; i < kSteps; ++i)
                    mCurve.push_back((float)display(std::max(0.0, b.linear(64 + 876.0 * i / (kSteps - 1)))));  // full scale -> 10-bit code value
            }
        const double pivot = std::pow(0.18, 1 / 2.2);  // middle grey stays where it is
        const double balance[3] = {std::exp2(plan.temperature / 200 + plan.tint / 400), std::exp2(-plan.tint / 200), std::exp2(-plan.temperature / 200 + plan.tint / 400)};
        for (int c = 0; c < 3; ++c)
            for (int i = 0; i < kSteps; ++i)
            {
                const double lin = std::pow((double)i / (kSteps - 1), 2.2) * std::exp2(plan.exposure) * balance[c];
                const double v = (std::pow(lin, 1 / 2.2) - pivot) * plan.contrast + pivot;
                mGain[c].push_back((float)v);
            }
    }
    void Look::apply(const float in[3], float out[3]) const
    {
        const auto luma = [](const float *v) { return 0.2126f * v[0] + 0.7152f * v[1] + 0.0722f * v[2]; };
        float v[3] = {in[0], in[1], in[2]};
        if (mCube) mCube->apply(in, v);
        else if (!mCurve.empty())
        {
            const float l = luma(in), m = table(mCurve, l);
            for (int c = 0; c < 3; ++c) v[c] = m + (in[c] - l) * mChroma;
        }
        for (int c = 0; c < 3; ++c) v[c] = table(mGain[c], v[c]);
        const float l = luma(v), s = (float)mPlan.saturation;
        for (int c = 0; c < 3; ++c) out[c] = std::min(1.f, std::max(0.f, l + (v[c] - l) * s));
    }
    void Look::apply(Picture &p) const
    {
        if (mPlan.plain()) return;
        for (size_t i = 0; i + 3 < p.bgra.size(); i += 4)
        {
            uint8_t *o = &p.bgra[i];
            const float in[3] = {(float)o[2] / 255.f, (float)o[1] / 255.f, (float)o[0] / 255.f};
            float v[3];
            apply(in, v);
            o[2] = (uint8_t)(v[0] * 255.f + 0.5f); o[1] = (uint8_t)(v[1] * 255.f + 0.5f); o[0] = (uint8_t)(v[2] * 255.f + 0.5f);
        }
    }
    std::string Look::cubeText(int size) const
    {
        std::string o = "TITLE \"synos look\"\nLUT_3D_SIZE " + std::to_string(size) + "\n";
        std::ostringstream n;
        n.imbue(std::locale::classic());
        n.setf(std::ios::fixed);
        n.precision(6);
        for (int b = 0; b < size; ++b) for (int g = 0; g < size; ++g) for (int r = 0; r < size; ++r)
        {
            const float k = 1.f / (float)(size - 1), in[3] = {(float)r * k, (float)g * k, (float)b * k};
            float v[3];
            apply(in, v);
            n << v[0] << ' ' << v[1] << ' ' << v[2] << '\n';
        }
        return o + n.str();
    }
}
}
