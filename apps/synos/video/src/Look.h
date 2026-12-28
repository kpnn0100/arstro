/*
 *  synos-video — Look: a LUT and basic correction for the preview, photos and coded files (R-VIDEO-16).
 *  It works on a Picture (a converted copy). It has no way to reach a raw frame.
 *
 *  Order: the LUT first (log -> Rec.709), then the correction on the display signal:
 *  exposure and white balance as gains in linear light (gamma 2.2), contrast around middle grey,
 *  saturation around Rec.709 luma.
 */
#pragma once
#include "Frame.h"

namespace arstro
{
namespace video
{
    /** A 3D LUT, red fastest, as in a .cube file. */
    struct Cube
    {
        int size = 0;
        float lo[3] = {0, 0, 0}, hi[3] = {1, 1, 1};
        std::vector<float> data;  // size^3 * 3
        void apply(const float in[3], float out[3]) const;  // trilinear
    };
    bool parseCube(const std::string &text, Cube &out, std::string &error);

    struct LookPlan
    {
        std::string lut = "none";   // none | slog3 | vlog | hlg | cube:<name>
        double exposure = 0;        // stops
        double contrast = 1, saturation = 1;
        double temperature = 0, tint = 0;  // -100..100: warm is positive, magenta is positive
        bool plain() const { return lut == "none" && exposure == 0 && contrast == 1 && saturation == 1 && temperature == 0 && tint == 0; }
        bool operator==(const LookPlan &o) const
        { return lut == o.lut && exposure == o.exposure && contrast == o.contrast && saturation == o.saturation && temperature == o.temperature && tint == o.tint; }
    };

    class Look
    {
    public:
        /** `cube` is the file's LUT when plan.lut names one. */
        Look(const LookPlan &plan, std::shared_ptr<const Cube> cube);
        const LookPlan &plan() const { return mPlan; }
        void apply(const float in[3], float out[3]) const;  // R G B, 0..1
        void apply(Picture &p) const;
        /** The whole look as a .cube file, for FFmpeg's lut3d. */
        std::string cubeText(int size = 33) const;

    private:
        LookPlan mPlan;
        std::shared_ptr<const Cube> mCube;
        std::vector<float> mCurve;                 // built-in: the luma curve, 1024 steps
        float mChroma = 1;
        std::vector<float> mGain[3];               // exposure, balance and contrast in one, 1024 steps
    };
    /** "S-Log3 to Rec.709 (approximation)", or "" when it is not a built-in. */
    std::string builtinLutName(const std::string &id);
    std::vector<std::string> builtinLuts();
}
}
