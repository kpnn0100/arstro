#include "Backend.h"

namespace arstro
{
namespace audio
{
    std::unique_ptr<Backend> makePulseBackend() { return std::make_unique<NoneBackend>("this build has no PulseAudio"); }
}
}
