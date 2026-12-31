/*
 *  An app that is woken by a beat and by a pipe and draws only when it says so (R-SDK-6). It writes one
 *  line for each tick on its standard output: how many ticks, how many frames, what the pipe gave.
 */
#include "App.h"
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>

using namespace arstro;

struct Wake : app::App
{
    std::shared_ptr<artboard::Segment> seg = std::make_shared<artboard::Segment>();
    int fifo = -1, ticks = 0, frames = 0;
    void create(app::Context &c) override
    {
        fifo = ::open(std::getenv("SYNOS_TEST_FIFO"), O_RDWR | O_NONBLOCK);
        c.watchFd(fifo);
        c.watchFd(fifo);  // twice is once
        c.wakeEvery(50);
    }
    artboard::Segment &root() override { return *seg; }
    void layout(app::Context &) override { ++frames; }
    void tick(app::Context &c) override
    {
        char b[256];
        const ssize_t n = ::read(fifo, b, sizeof b);
        const std::string got = n > 0 ? std::string(b, (size_t)n) : "";
        if (got == "draw") c.invalidate();
        if (got == "slow") c.wakeEvery(0);
        if (got == "deaf") c.unwatchFd(fifo);
        if (got == "hang") ::sleep(12);
        if (got == "work")
            for (const time_t end = ::time(nullptr) + 8; ::time(nullptr) < end;) {}
        std::printf("tick %d frames %d got %s\n", ++ticks, frames, got.c_str());
        std::fflush(stdout);
    }
};

int main()
{
    Wake w;
    return app::run(w, "test.wake");
}
