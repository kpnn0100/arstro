/*
 *  synos-clock — PageWriter: the one writer of the shared page (R-CLOCK-13, R-CLOCK-15).
 *
 *  A restarted service takes over the file that is there, so a reader that mapped it before sees the new
 *  service with no work of its own. The file is locked, so there is one writer.
 */
#pragma once
#include "clock/Page.h"
#include <string>

namespace arstro
{
namespace clock
{
    class PageWriter
    {
    public:
        PageWriter() = default;
        ~PageWriter() { close(); }
        PageWriter(const PageWriter &) = delete;
        PageWriter &operator=(const PageWriter &) = delete;

        bool open(const std::string &path, std::string &error);
        bool isOpen() const { return mPage; }
        /** What a service that did not end cleanly left, when that is under kGraceNs ago. */
        bool leftBehind(int64_t now, Timeline &out) const;

        void publish(const Timeline &t);
        /** From the timing thread. */
        void heartbeat(int64_t now) { if (mPage) mPage->heartbeat.store(now, std::memory_order_release); }
        void setRunning(bool on);
        /** Forget the page without saying goodbye — what a crash does. For tests. */
        void abandon();
        void close();

    private:
        void wake();
        Page *mPage = nullptr;
        int mFd = -1;
        bool mFresh = false;
    };
}
}
