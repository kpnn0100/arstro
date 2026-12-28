#include "clock/Clock.h"
#include "svc/Paths.h"
#include <cerrno>
#include <climits>
#include <fcntl.h>
#include <linux/futex.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace arstro
{
namespace clock
{
    std::string pagePath() { return svc::runtimeDir() + "/clock.page"; }

    Clock::~Clock()
    {
        for (const Page *p : mMapped) ::munmap(const_cast<Page *>(p), kPageBytes);
    }

    bool Clock::open(const std::string &wanted)
    {
        const std::string path = wanted.empty() ? pagePath() : wanted;
        if (wanted.empty() && !svc::trustRuntimeDir(mError)) return false;
        const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
        if (fd < 0)
        {
            mError = errno == ENOENT ? "synos-clock is not running (there is no " + path + ")" : "cannot open " + path + ": " + std::strerror(errno);
            return false;
        }
        struct stat st{};
        const bool good = ::fstat(fd, &st) == 0;
        if (good && mPage.load() && mDev == (uint64_t)st.st_dev && mIno == (uint64_t)st.st_ino) { ::close(fd); mError.clear(); return true; }
        // Shorter than a page: it is being made, or it is not a page. Reading past the end would kill us.
        void *m = good && st.st_size >= (off_t)kPageBytes ? ::mmap(nullptr, kPageBytes, PROT_READ, MAP_SHARED | MAP_POPULATE, fd, 0) : MAP_FAILED;
        ::close(fd);
        if (m == MAP_FAILED) { mError = path + " is not a clock page"; return false; }
        const Page *p = static_cast<const Page *>(m);
        if (p->magic.load(std::memory_order_acquire) != kMagic || p->version.load() != kVersion || p->bytes.load() != kPageBytes)
        {
            mError = p->magic.load() != kMagic ? path + " is not a clock page"
                                               : path + " has version " + std::to_string(p->version.load()) + " and this program reads version " + std::to_string(kVersion);
            ::munmap(m, kPageBytes);
            return false;
        }
        (void)::mlock(m, kPageBytes);  // so it is never paged out; without the right to, it is only likely
        mMapped.push_back(p);
        mDev = (uint64_t)st.st_dev;
        mIno = (uint64_t)st.st_ino;
        mPage.store(p, std::memory_order_release);
        mError.clear();
        return true;
    }

    void Clock::waitChange(uint32_t seenSeq, int64_t untilNs) const
    {
        const Page *p = mPage.load(std::memory_order_acquire);
        const timespec t{(time_t)(untilNs / 1000000000), (long)(untilNs % 1000000000)};
        if (!p) { ::clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, nullptr); return; }
        // WAIT_BITSET takes an absolute time on CLOCK_MONOTONIC. It works on a read-only mapping.
        ::syscall(SYS_futex, reinterpret_cast<const uint32_t *>(&p->seq), FUTEX_WAIT_BITSET, seenSeq, &t, nullptr, FUTEX_BITSET_MATCH_ANY);
    }
}
}
