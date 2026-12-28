/*
 *  synos-guard — Machine: everything the guard reads, from <root>/proc, /sys and /dev
 *  (R-GUARD-1, R-GUARD-2, R-GUARD-4). Nothing here writes. A missing source gives an empty
 *  std::optional or an empty list, never a zero.
 */
#pragma once
#include "rt/Rt.h"
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace arstro
{
namespace guard
{
    /** The whole file; false when it cannot be read. */
    bool readFile(const std::string &path, std::string &out);
    /** The first line without the spaces around it; "" when there is none. */
    std::string readLine(const std::string &path);
    std::optional<double> readNumber(const std::string &path);
    std::vector<std::string> listDir(const std::string &path);   // sorted by name, numbers by value
    std::vector<std::string> words(const std::string &line);

    struct CpuTimes { uint64_t busy = 0, total = 0; };
    /** Core number -> times; -1 is all of them together. */
    using CpuStat = std::map<int, CpuTimes>;
    /** 0..100, or empty when no time passed or the counters went back. */
    std::optional<double> percent(const CpuTimes &before, const CpuTimes &now);

    struct FreqPolicy
    {
        std::string id, cpus, governor, energy, driver;
        std::vector<std::string> governors;     // what the kernel offers; empty = it does not say
        std::optional<double> mhz, maxMhz;
        bool writable = false;
    };

    struct Temperature { std::string name; double c = 0; std::optional<double> limit; bool cpu = false; };

    struct Limits { long rtprio = 0, nice = 0; double memlockKb = 0; bool memlockFree = false; bool known = false; };

    struct Memory { double usedMb = 0, totalMb = 0; };

    class Machine
    {
    public:
        explicit Machine(std::string root) : mRoot(std::move(root)) {}
        const std::string &root() const { return mRoot; }
        std::string path(const std::string &p) const { return mRoot + p; }

        CpuStat cpuStat() const;
        std::optional<double> load() const;
        std::optional<Memory> memory() const;
        /** Free for a normal user, 1 GB = 10^9 bytes. A directory not made yet: where it would be. */
        std::optional<double> diskFreeGb(const std::string &dir) const;
        std::vector<Temperature> temperatures() const;
        /** The processor: the hottest sensor that belongs to it, else the hottest there is. */
        static const Temperature *hottest(const std::vector<Temperature> &t);
        /** "" when the processor is not slowed down for heat or power, else what says so. */
        std::string throttling() const;
        std::vector<FreqPolicy> policies() const;
        std::optional<double> coreMhz(int cpu) const;
        std::string kernel() const;
        bool realtimeKernel() const;
        /** Of a process; 0 = this one. */
        Limits limits(int pid = 0) const;
        /** An effective capability of this process, by its bit. */
        bool capability(int bit) const;
        std::string bootId() const;
        std::vector<std::string> swaps() const;
        struct UsbAudio { std::string id, name, control; };
        std::vector<UsbAudio> usbAudio() const;
        std::string idleLatencyFile() const { return path("/dev/cpu_dma_latency"); }

    private:
        std::string mRoot;
    };
    enum { kCapIpcLock = 14, kCapSysNice = 23 };
}
}
