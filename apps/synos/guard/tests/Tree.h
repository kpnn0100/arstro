/* Fake machines for the tests: a directory with proc/, sys/ and dev/ (R-GUARD-4). */
#pragma once
#include "../../svc/tests/Check.h"
#include <sys/stat.h>

struct Tree
{
    std::string root;
    explicit Tree(std::string r) : root(std::move(r)) {}

    void put(const std::string &path, const std::string &text, int mode = 0644) const
    {
        const std::string p = root + path;
        std::filesystem::create_directories(p.substr(0, p.rfind('/')));
        ::chmod(p.c_str(), 0644);
        std::ofstream(p) << text;
        ::chmod(p.c_str(), (mode_t)mode);
    }
    std::string get(const std::string &path) const { return slurp(root + path); }
    void drop(const std::string &path) const { std::filesystem::remove_all(root + path); }

    /** cpu line, then one for each core: busy and idle ticks. */
    void stat(const std::vector<std::pair<long, long>> &cores) const
    {
        long busy = 0, idle = 0;
        std::string s;
        for (size_t i = 0; i < cores.size(); ++i)
        {
            busy += cores[i].first;
            idle += cores[i].second;
            s += "cpu" + std::to_string(i) + " " + std::to_string(cores[i].first) + " 0 0 " + std::to_string(cores[i].second) + " 0 0 0 0 0 0\n";
        }
        put("/proc/stat", "cpu  " + std::to_string(busy) + " 0 0 " + std::to_string(idle) + " 0 0 0 0 0 0\n" + s + "intr 1 2 3\nctxt 9\n");
    }
    void limits(int rtprio, int nice, const std::string &memlock, int pid = 0) const
    {
        put("/proc/" + (pid ? std::to_string(pid) : std::string("self")) + "/limits",
            "Limit                     Soft Limit           Hard Limit           Units     \n"
            "Max locked memory         " + memlock + "           " + memlock + "           bytes     \n"
            "Max nice priority         " + std::to_string(nice) + "                    " + std::to_string(nice) + "                    \n"
            "Max realtime priority     " + std::to_string(rtprio) + "                    " + std::to_string(rtprio) + "                    \n");
    }
    void policy(int id, const std::string &cpus, const std::string &governor, const std::string &offered, bool writable, const std::string &energy = "") const
    {
        const std::string d = "/sys/devices/system/cpu/cpufreq/policy" + std::to_string(id) + "/";
        put(d + "scaling_governor", governor + "\n", writable ? 0644 : 0444);
        put(d + "scaling_available_governors", offered + " \n");
        put(d + "related_cpus", cpus + "\n");
        put(d + "scaling_driver", "fake\n");
        put(d + "scaling_cur_freq", "1200000\n");
        put(d + "cpuinfo_max_freq", "2400000\n");
        if (!energy.empty()) put(d + "energy_performance_preference", energy + "\n", writable ? 0644 : 0444);
    }
    void thread(int pid, int tid, const std::string &cmd, const std::string &name, int policy, int priority, int nice, const std::string &cpus, long started = 5000) const
    {
        const std::string p = "/proc/" + std::to_string(pid), t = p + "/task/" + std::to_string(tid);
        if (pid == tid) { put(p + "/cmdline", cmd.empty() ? "" : cmd + std::string("\0--x\0", 5)); put(p + "/comm", name + "\n"); }
        std::string s = std::to_string(tid) + " (" + name + ") S 1 1 1 0 -1 4194304 1 0 0 0 1 1 0 0 20 " + std::to_string(nice) + " 1 0 " + std::to_string(started);
        for (int f = 23; f <= 38; ++f) s += " 0";
        s += " 3 " + std::to_string(priority) + " " + std::to_string(policy) + " 0 0 0 0 0 0 0 0 0 0 0\n";
        put(t + "/stat", s);
        put(t + "/status", "Name:\t" + name + "\nCpus_allowed:\tff\nCpus_allowed_list:\t" + cpus + "\nMems_allowed_list:\t0\n");
    }

    void common(const std::string &release, const std::string &version) const
    {
        put("/proc/loadavg", "1.25 0.80 0.60 2/900 4242\n");
        put("/proc/meminfo", "MemTotal:        8192000 kB\nMemFree:          100000 kB\nMemAvailable:    6144000 kB\nBuffers: 1 kB\n");
        put("/proc/sys/kernel/osrelease", release + "\n");
        put("/proc/sys/kernel/version", version + "\n");
        put("/proc/sys/kernel/random/boot_id", "boot-one\n");
        put("/proc/self/status", "Name:\tx\nCapEff:\t0000000000000000\n");
    }

    /** An RK3588: four small cores, four fast ones in two pairs, PREEMPT_RT, all rights given. */
    void board() const
    {
        common("6.12.0-rt", "#1 SMP PREEMPT_RT Mon Dec 1 00:00:00 UTC 2026");
        stat(std::vector<std::pair<long, long>>(8, {1000, 9000}));
        const std::string cpu = "/sys/devices/system/cpu/";
        put(cpu + "online", "0-7\n");
        put(cpu + "isolated", "\n");
        for (int i = 0; i < 8; ++i)
        {
            put(cpu + "cpu" + std::to_string(i) + "/cpu_capacity", i < 4 ? "530\n" : "1024\n");
            put(cpu + "cpu" + std::to_string(i) + "/cpufreq/scaling_cur_freq", i < 4 ? "1008000\n" : "2208000\n");
        }
        const std::string offered = "conservative ondemand userspace powersave performance schedutil";
        policy(0, "0 1 2 3", "schedutil", offered, true);
        policy(4, "4 5", "ondemand", offered, true);
        policy(6, "6 7", "schedutil", offered, true);
        const std::string z = "/sys/class/thermal/";
        put(z + "thermal_zone0/type", "package-thermal\n"); put(z + "thermal_zone0/temp", "48500\n");
        put(z + "thermal_zone1/type", "bigcore0-thermal\n"); put(z + "thermal_zone1/temp", "52300\n");
        put(z + "thermal_zone1/trip_point_0_type", "active\n"); put(z + "thermal_zone1/trip_point_0_temp", "40000\n");
        put(z + "thermal_zone1/trip_point_1_type", "passive\n"); put(z + "thermal_zone1/trip_point_1_temp", "85000\n");
        put(z + "thermal_zone1/trip_point_2_type", "critical\n"); put(z + "thermal_zone1/trip_point_2_temp", "115000\n");
        put(z + "thermal_zone2/type", "gpu-thermal\n"); put(z + "thermal_zone2/temp", "61000\n");
        put(z + "thermal_zone10/type", "cpu-broken\n");   // a disabled zone: no reading
        put(z + "cooling_device0/type", "cpufreq-cpu4\n"); put(z + "cooling_device0/cur_state", "0\n");
        put("/proc/swaps", "Filename Type Size Used Priority\n");
        put("/dev/cpu_dma_latency", "");
        limits(89, 31, "unlimited");
        // synos-clock is ready for its role, the shell is a normal program, one thread nobody knows.
        limits(89, 31, "unlimited", 100);
        thread(100, 100, "/usr/bin/synos-clock", "synos-clock", 0, 0, 0, "0-7");
        thread(100, 101, "", "clock", 0, 0, 0, "0-7");
        limits(89, 31, "unlimited", 200);
        thread(200, 200, "/usr/bin/synos-shell", "synos-shell", 0, 0, 0, "0-7");
        limits(89, 31, "unlimited", 300);
        thread(300, 300, "/usr/bin/synos-video", "synos-video", 0, 0, 0, "0-7");
        thread(300, 301, "", "video:cam0", 0, 0, 5, "0-7");
        thread(300, 302, "", "background:enc", 0, 0, 0, "0-7");
        thread(400, 400, "/usr/bin/firefox", "audio", 0, 0, 0, "0-7");   // not ours, whatever it is called
        thread(50, 50, "", "irq/57-xhci-hcd", 1, 50, 0, "0-7");
        thread(51, 51, "", "irq/9-acpi", 1, 50, 0, "0-7");
    }

    /** A PC: equal cores, a normal kernel, and no right to anything. */
    void desktop() const
    {
        common("6.8.0-generic", "#1 SMP PREEMPT_DYNAMIC Sat Jun 20 2026");
        stat(std::vector<std::pair<long, long>>(4, {500, 500}));
        put("/sys/devices/system/cpu/online", "0-3\n");
        put("/sys/devices/system/cpu/isolated", "\n");
        for (int i = 0; i < 4; ++i) policy(i, std::to_string(i), "powersave", "performance powersave", false, "balance_performance");
        put("/sys/class/hwmon/hwmon0/name", "nvme\n"); put("/sys/class/hwmon/hwmon0/temp1_input", "71000\n");
        put("/sys/class/hwmon/hwmon1/name", "k10temp\n"); put("/sys/class/hwmon/hwmon1/temp1_input", "44125\n"); put("/sys/class/hwmon/hwmon1/temp1_label", "Tctl\n");
        put("/sys/class/thermal/cooling_device0/type", "Processor\n"); put("/sys/class/thermal/cooling_device0/cur_state", "0\n");
        put("/proc/swaps", "Filename Type Size Used Priority\n/swapfile file 100 0 -2\n");
        put("/dev/cpu_dma_latency", "", 0444);
        limits(0, 0, "8388608");
        limits(0, 0, "8388608", 100);
        thread(100, 100, "/usr/bin/synos-clock", "synos-clock", 0, 0, 0, "0-3");
        thread(100, 101, "", "clock", 0, 0, 0, "0-3");
        thread(100, 102, "", "background:x", 0, 0, 0, "0-3");
        const std::string u = "/sys/bus/usb/devices/";
        put(u + "1-5/product", "Scarlett 2i2\n"); put(u + "1-5/power/control", "auto\n");
        put(u + "1-5:1.0/bInterfaceClass", "01\n"); put(u + "1-5:1.1/bInterfaceClass", "01\n");
        put(u + "1-6/power/control", "auto\n"); put(u + "1-6:1.0/bInterfaceClass", "03\n");
    }
};
