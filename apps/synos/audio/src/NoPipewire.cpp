#include "Backend.h"

namespace arstro
{
namespace audio
{
    std::unique_ptr<Backend> makePipewireBackend() { return std::make_unique<NoneBackend>("this build has no PipeWire"); }
}
}
