/* arstro::audio without PipeWire's help: what it refuses, and that a missing server is only a reason. */
#include "Check.h"
#include "audio/Stream.h"

using namespace arstro::audio;

int main()
{
    // Nobody listens there; the machine's own PipeWire is out of reach.
    TempDir dir;
    ::setenv("PIPEWIRE_RUNTIME_DIR", dir.path.c_str(), 1);
    ::setenv("XDG_RUNTIME_DIR", dir.path.c_str(), 1);
    ::setenv("PIPEWIRE_REMOTE", "synos-test-nobody", 1);
    const Callback nothing = [](const Block &) {};
    const auto refused = [&](const Config &c, const Callback &f) {
        Stream s;
        std::string error;
        CHECK(!s.open(c, f, error));
        CHECK(!s.isOpen() && s.blocks() == 0 && s.rate() == 0 && !s.realtime());
        s.close();
        return error;
    };
    CHECK_EQ(refused({"", 0, 2}, nothing), "a stream needs a name");
    CHECK_EQ(refused({"a:b", 0, 2}, nothing), "a stream's name has no ':', quote or line break: 'a:b'");
    CHECK_EQ(refused({"x", 0, 0}, nothing), "a stream needs an input or an output");
    CHECK_EQ(refused({"x", 65, 0}, nothing), "inputs and outputs are from 0 to 64");
    CHECK_EQ(refused({"x", 0, 2, 8}, nothing), "quantum: from 16 to 8192, or 0");
    CHECK_EQ(refused({"x", 0, 2}, nullptr), "a stream needs a callback");
    const std::string why = refused({"x", 0, 2, 64}, nothing);
    CHECK(why.find("PipeWire") != std::string::npos);
    std::printf("no server: %s\n", why.c_str());
    return finish();
}
