/* What this machine really has. Each device is asked what it can do; none is configured and none streams. */
#include "Check.h"
int main()
{
    ::unsetenv("SYNOS_VIDEO_DEVICES");
    struct AskOnly : av::V4l2Sys
    {
        int refused = 0;
        void *mmap(size_t, int, int64_t) override { ++refused; return nullptr; }
        int poll(pollfd *, int) override { ++refused; return 0; }
    } sys;
    const auto all = av::scanSources(sys);
    CHECK(!all.empty() && all.back().id == "test");
    CHECK_EQ(sys.refused, 0);
    if (all.size() == 1) { std::printf("SKIP: this machine has no /dev/video* that captures\n"); return 77; }
    int usable = 0;
    for (const auto &s : all)
    {
        if (s.kind == "pattern") continue;
        usable += s.reason.empty();
        CHECK(!s.reason.empty() || !s.modes.empty());
        std::printf("%s kind=%s modes=%zu unusable=%zu microphone=%s reason='%s'\n", s.id.c_str(), s.kind.c_str(), s.modes.size(), s.unusable.size(), s.microphone.c_str(), s.reason.c_str());
    }
    std::printf("%d usable\n", usable);
    return finish();
}
