/*
 *  synos.browser — PageView: the picture of a page, and the way of the keyboard into it (R-WEB-4, R-WEB-5).
 *
 *  To the SDK it is a text field: while a field of the page has the focus this one has the keyboard, and what
 *  is typed goes to the engine. It holds no text. A finger does not come through here: the app hands the engine
 *  the finger as it is (App::finger).
 */
#pragma once
#include "TextField.h"
#include "adapter/native/CairoTarget.h"
#include "model/Pipe.h"
#include <cairo/cairo.h>

namespace arstro
{
namespace browser
{
    class PageView : public kit::TextField
    {
    public:
        std::function<void(const std::string &)> onType, onKey;
        double pixel = 1.0;  // pixels per dp

        PageView() { clearButton = false; }
        ~PageView() override { drop(); }

        /** Another page: what is there fades and the first picture of the new one comes. */
        void fresh() { mWanted = false; }
        /** A new picture; `p` gets the old one's memory. */
        void show(Picture &p)
        {
            drop();
            std::swap(mPicture, p);
            mSurface = cairo_image_surface_create_for_data(mPicture.pixels.data(), CAIRO_FORMAT_RGB24, mPicture.width, mPicture.height, mPicture.width * 4);
            mWanted = true;
            ++mCount;
        }
        unsigned count() const { return mCount; }
        double amount() const { return mSeen.value(); }
        std::pair<int, int> picture() const { return {mPicture.width, mPicture.height}; }
        /** Pixel in the middle, for a test. */
        unsigned middle() const
        {
            if (!mSurface) return 0;
            const uint8_t *p = mPicture.pixels.data() + ((size_t)(mPicture.height / 2) * (size_t)mPicture.width + (size_t)mPicture.width / 2) * 4;
            return (unsigned)p[2] << 16 | (unsigned)p[1] << 8 | p[0];
        }

        void type(const std::string &utf8) override { if (onType) onType(utf8); }
        void key(const std::string &name) override { if (onKey) onKey(name); }

        void advance(double nowMs) override
        {
            if (mWanted != mWas)
            {
                mWas = mWanted;
                mSeen.animateTo(mWanted ? 1.0 : 0.0, kit::motion::dissolve(), artboard::Easing::Linear, nowMs);
            }
            mSeen.update(nowMs);
            artboard::Segment::advance(nowMs);
        }

    protected:
        bool handleGesture(const artboard::Gesture &, const artboard::Point &) override { return false; }
        void onPaint(artboard::IRenderTarget &t) const override
        {
            auto *target = dynamic_cast<artboard::CairoTarget *>(&t);
            if (!mSurface || !target || mSeen.value() <= 0.0) return;
            // Pixel on pixel when it was made for this screen; one factor for both ways in any case.
            const double w = width.value(), h = height.value(), own = w / mPicture.width, k = std::fabs(own * pixel - 1.0) < 0.004 ? 1.0 / pixel : own;
            cairo_t *c = target->context();
            cairo_save(c);
            cairo_new_path(c);
            cairo_rectangle(c, 0, 0, w, std::min(h, mPicture.height * k));
            cairo_clip(c);
            cairo_scale(c, k, k);
            cairo_set_source_surface(c, mSurface, 0, 0);
            cairo_pattern_set_filter(cairo_get_source(c), k * pixel == 1.0 ? CAIRO_FILTER_NEAREST : CAIRO_FILTER_BILINEAR);
            cairo_pattern_set_extend(cairo_get_source(c), CAIRO_EXTEND_PAD);
            cairo_paint_with_alpha(c, mSeen.value());
            cairo_restore(c);
        }

    private:
        void drop() { if (mSurface) cairo_surface_destroy(mSurface); mSurface = nullptr; }
        Picture mPicture;
        cairo_surface_t *mSurface = nullptr;
        artboard::Property mSeen{0.0};
        bool mWanted = false, mWas = false;
        unsigned mCount = 0;
    };
}
}
