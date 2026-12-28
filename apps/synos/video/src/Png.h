/* synos-video — Png: write a Picture as an RGB PNG (R-VIDEO-13). zlib when it was there at build time. */
#pragma once
#include "Frame.h"
namespace arstro
{
namespace video
{
    std::vector<uint8_t> encodePng(const Picture &p);
    /** Written beside and renamed. */
    bool writePng(const std::string &path, const Picture &p, std::string &error);
}
}
