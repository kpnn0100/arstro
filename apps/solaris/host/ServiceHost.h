#pragma once
// The service's host on this machine (codecs, audio and MIDI devices, the machine's paths, plugins) — shared by the GTK
// window and the browser face, so both are the same Solaris.
#include "SolarisService.h"

namespace arstro
{
namespace solaris_host
{
    solaris::SolarisService::Host desktopServiceHost();
}
}
