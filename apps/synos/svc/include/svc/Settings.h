/*
 *  synos_svc — Settings: the settable keys as a text file, never half written (R-SVC-18).
 *  Service uses these by itself (settingsFile()); they are here for a program that is not a Service.
 */
#pragma once
#include "svc/Spec.h"

namespace arstro
{
namespace svc
{
    struct IgnoredLine { std::string key, reason; };

    /** Read `key=value` lines. Only legal values of declared keys land in `values`; the rest is
     *  listed in `ignored`. No file is not an error. False only when the file cannot be read. */
    bool loadSettings(const std::string &path, const std::vector<Field> &keys, Pairs &values,
                      std::vector<IgnoredLine> &ignored, std::string &error);
    /** Write beside, fsync, rename. The directory is made when missing. */
    bool saveSettings(const std::string &path, const Pairs &values, std::string &error);
}
}
