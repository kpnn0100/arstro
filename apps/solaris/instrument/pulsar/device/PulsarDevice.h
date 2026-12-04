#pragma once
/*
 *  Pulsar as a device: its type (the catalog offers it) and its analog voice, a part of it that tests and the
 *  sound lab reach on its own.
 */
#include "device/Device.h"

namespace arstro
{
    namespace instrument
    {
        DeviceType pulsar();
        /** The analog voice (REQ-analog-6): Pulsar's first part — never offered by the catalog. */
        const DeviceType &analogPart();
    }
}
