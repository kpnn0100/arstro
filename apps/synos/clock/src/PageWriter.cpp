#include "PageWriter.h"
#include <cerrno>
#include <climits>
#include <cstdio>
#include <fcntl.h>
#include <linux/futex.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace arstro
{
namespace clock
{
    bool PageWriter::open(const std::string &path, std::string &error)
    {
        close();
        const auto failed = [&](const std::string &why) {
            error = why;
            if (mFd >= 0) ::close(mFd);
            mFd = -1;
            return false;
        };
        const auto sys = [&](const std::string &what) { return failed(what + ": " + std::strerror(errno)); };
        const auto map = [&]() -> Page * {
            void *m = ::mmap(nullptr, kPageBytes, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_POPULATE, mFd, 0);
            return m == MAP_FAILED ? nullptr : static_cast<Page *>(m);
        };

        mFd = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
        if (mFd < 0) return sys("cannot open " + path);
        if (::flock(mFd, LOCK_EX | LOCK_NB) != 0)
            return errno == EWOULDBLOCK ? failed("another synos-clock writes " + path) : sys("cannot lock " + path);
        struct stat st{};
        if (::fstat(mFd, &st) != 0) return sys("cannot read " + path);

        Page *p = nullptr;
        if (st.st_size == (off_t)kPageBytes)
        {
            p = map();
            if (!p) return sys("cannot map " + path);
            if (p->magic.load() != kMagic || p->version.load() != kVersion || p->bytes.load() != kPageBytes) { ::munmap(p, kPageBytes); p = nullptr; }
        }
        mFresh = !p;
        if (p) repairPage(*p);
        else
        {
            // Never change the size or the meaning of a file that a reader may have mapped: make another
            // one beside it and rename. A reader finds the new one with its next open().
            const std::string beside = path + ".new";
            ::unlink(beside.c_str());
            const int fd = ::open(beside.c_str(), O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
            if (fd < 0) return sys("cannot make " + beside);
            ::close(mFd);
            mFd = fd;
            if (::flock(mFd, LOCK_EX | LOCK_NB) != 0 || ::ftruncate(mFd, kPageBytes) != 0) return sys("cannot make " + beside);
            p = map();
            if (!p) return sys("cannot map " + beside);
            p->version.store(kVersion);
            p->bytes.store(kPageBytes);
            writePage(*p, Timeline{});
            p->magic.store(kMagic, std::memory_order_release);
            if (::rename(beside.c_str(), path.c_str()) != 0)
            {
                const int why = errno;
                ::munmap(p, kPageBytes);
                ::unlink(beside.c_str());
                errno = why;
                return sys("cannot make " + path);
            }
        }
        (void)::mlock(p, kPageBytes);
        p->pid.store((uint32_t)::getpid());
        mPage = p;
        return true;
    }

    bool PageWriter::leftBehind(int64_t now, Timeline &out) const
    {
        if (!mPage || mFresh || mPage->life.load() != 1) return false;
        const int64_t age = now - mPage->heartbeat.load();
        // Under zero: the page is from before a reboot.
        return age >= 0 && age < kGraceNs && readPage(*mPage, out);
    }

    void PageWriter::wake()
    {
        ::syscall(SYS_futex, reinterpret_cast<uint32_t *>(&mPage->seq), FUTEX_WAKE, INT_MAX, nullptr, nullptr, 0);
    }
    void PageWriter::publish(const Timeline &t)
    {
        if (!mPage) return;
        writePage(*mPage, t);
        wake();
    }
    void PageWriter::setRunning(bool on)
    {
        if (!mPage) return;
        mPage->life.store(on ? 1 : 0, std::memory_order_release);
        wake();
    }
    void PageWriter::abandon()
    {
        if (mPage) ::munmap(mPage, kPageBytes);
        if (mFd >= 0) ::close(mFd);
        mPage = nullptr;
        mFd = -1;
    }
    void PageWriter::close()
    {
        if (mPage) setRunning(false);
        abandon();
    }
}
}
