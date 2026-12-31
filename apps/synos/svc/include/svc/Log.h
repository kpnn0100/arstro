/*
 *  synos_svc — Log: one log for the whole of synos, that cannot fill the disk (R-LOG-1..6).
 *
 *  A directory of numbered files. Every program appends whole lines to the newest; when that one is full
 *  the next begins and the oldest is removed, so what is kept is always the last 512 MB. There is no
 *  daemon: a lock file orders the few moments when a file is added, and the kernel orders the lines.
 *
 *      <time> <source> <text>        2026-12-29T23:01:02.123+0700 net wifi.changed state=connected
 */
#pragma once
#include <cstdint>
#include <string>
#include <sys/types.h>
#include <vector>

namespace arstro
{
namespace svc
{
    class Log
    {
    public:
        static constexpr uint64_t kMost = 512ull << 20;  // bytes, all files together
        static constexpr int kFiles = 32;

        explicit Log(std::string dir, uint64_t most = kMost);
        ~Log();
        Log(const Log &) = delete;
        Log &operator=(const Log &) = delete;
        /** Each line of `text` as one line of the log. Never throws and never waits for a disk's space:
         *  a line that cannot be written is lost. */
        void write(const std::string &source, const std::string &text);

        /** `$SYNOS_LOG_DIR`, else `$XDG_STATE_HOME/synos/log`, else `~/.local/state/synos/log`. "" = no log: a
         *  synos with a runtime directory of its own (a test) is not the device's, unless it names one. */
        static std::string directory();
        /** The files of a log, oldest first. */
        static std::vector<std::string> files(const std::string &dir);
        /** The last `count` lines, oldest first; `source` "" = of everybody. */
        static std::vector<std::string> tail(const std::string &dir, size_t count, const std::string &source = "");

    private:
        void open();
        std::string mDir;
        uint64_t mMost, mEach;
        int mFd = -1;
    };

    /** `password=...` in a command line as `password=***`: a secret is in no log and no event. */
    std::string maskSecrets(const std::string &line);

    // ── this process ──
    /** From here on note() writes, as `source`. Nothing happens when there is no log directory. */
    void openLog(const std::string &source);
    bool logging();
    void note(const std::string &text);
    /** An event or the like that may come in storms: at most ten of one kind in a second, then how many were left out. */
    void noteOften(const std::string &kind, const std::string &text);
    /** What this process prints on stderr (and stdout) goes to the log too. The reader is a process of its
     *  own, so the last words of one that crashes are kept. `helper` is a program that runs as
     *  `helper log write <source>`; "" = the reader is a copy of this process. */
    void captureOutput(const std::string &source, bool alsoStdout = false, const std::string &helper = "");
    /** Read lines from `fd` until it ends, log them, and repeat them on `echo` when that is not -1. */
    void logFrom(int fd, const std::string &source, int echo);
}
}
