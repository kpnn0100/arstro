/*
 *  synos-video — Process: helper programs under supervision (R-VIDEO-8). A child dies with the thread
 *  that started it (PR_SET_PDEATHSIG), so spawn from a thread that lives as long as the child should:
 *  the service's own thread, or a worker process's main thread.
 */
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <sys/types.h>
#include <thread>
#include <vector>

namespace arstro
{
namespace video
{
    using Argv = std::vector<std::string>;

    struct Child
    {
        pid_t pid = -1;
        int in = -1, out = -1, err = -1, extra = -1;  // our ends; extra is the child's descriptor 3 (it reads)
        void closeAll();
    };
    struct SpawnPlan
    {
        bool in = false, out = false, err = false, extra = false;  // a pipe, else /dev/null (err: ours)
        bool group = false;                                        // its own process group: killGroup() takes its children too
        int nice = 0;
    };
    bool spawn(const Argv &argv, const SpawnPlan &plan, Child &c, std::string &error);

    /** Wait at most `ms` (-1: for ever). True when it ended; `code` is the exit code, or 128 + signal. */
    bool waitChild(pid_t pid, int ms, int &code);
    /** TERM, half a second, KILL, and reap. */
    void endChild(pid_t pid, bool group);
    std::string exitText(int code);

    /** The whole block, or false: the reader went away, or took nothing for `idleMs`. */
    bool writeFull(int fd, const uint8_t *data, size_t n, int idleMs);
    /** Bytes read: fewer than `n` only at the end of the stream. -1: nothing came for `idleMs`. */
    ssize_t readFull(int fd, uint8_t *data, size_t n, int idleMs);

    /** Run to the end and collect what it prints. False when it cannot start, fails or takes too long. */
    bool capture(const Argv &argv, int ms, std::string &out);

    /** Keeps the last lines of a child's error stream. */
    class ErrorTail
    {
    public:
        ~ErrorTail() { finish(); }
        void start(int fd);
        std::string finish();   // waits for the stream's end
    private:
        std::thread mThread;
        std::string mText;
    };

    /** The program to run for "ffmpeg", "ffprobe", "gst-launch-1.0", "gst-inspect-1.0": $SYNOS_FFMPEG,
     *  $SYNOS_FFPROBE, $SYNOS_GST_LAUNCH, $SYNOS_GST_INSPECT when set, else found in $PATH. */
    std::string tool(const std::string &name);
}
}
