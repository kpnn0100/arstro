#include "Doctor.h"
#include <cmath>
#include <unistd.h>

namespace arstro
{
namespace guard
{
    static const char *kGroup = "add yourself to the group synos (sudo usermod -aG synos $USER), then log out and in";

    rt::Grant realtimeAllowed(const Machine &m, const std::function<rt::Grant()> &trial)
    {
        const int need = rt::spec(rt::Role::Audio).priority;
        const Limits l = m.limits();
        if (!l.known) return {false, "the limits of this process cannot be read"};
        if (l.rtprio < need && !m.capability(kCapSysNice)) return {false, rt::needFifo(l.rtprio, need)};
        return trial ? trial() : rt::Grant{true, ""};
    }

    std::vector<Finding> examine(const Machine &m, const rt::Cores &cores, const rt::Grant &realtime)
    {
        std::vector<Finding> o;
        const auto add = [&](const char *name, const char *result, std::string reason, std::string fix = "") { o.push_back({name, result, std::move(reason), std::move(fix)}); };
        const Limits l = m.limits();
        const std::string kernel = m.kernel();

        if (m.realtimeKernel()) add("kernel_rt", "pass", kernel + " is PREEMPT_RT");
        else if (kernel.empty()) add("kernel_rt", "unknown", "the kernel's version cannot be read");
        else add("kernel_rt", "fail", kernel + " is not PREEMPT_RT, so a driver can hold up an audio thread",
                 "install a PREEMPT_RT kernel (Debian: linux-image-rt-<arch>); without one use a larger buffer");

        if (realtime.granted) add("rtprio", "pass", "real-time priority " + std::to_string(rt::spec(rt::Role::Audio).priority) + " is granted");
        else add("rtprio", l.known ? "fail" : "unknown", realtime.reason, realtime.reason.find("RT_GROUP_SCHED") != std::string::npos ? "add rt_group_sched=0 to the kernel's command line (Linux 6.16 and later)" : kGroup);

        const bool lock = l.memlockFree || m.capability(kCapIpcLock);
        const std::vector<std::string> swaps = m.swaps();
        if (!l.known) add("memlock", "unknown", "the limits of this process cannot be read");
        else if (lock) add("memlock", "pass", "memory can be locked in RAM");
        else add("memlock", "fail", "RLIMIT_MEMLOCK is " + std::to_string((long)l.memlockKb) + " KiB; it must be unlimited to lock a whole program safely", kGroup);

        const int nice = 20 - rt::spec(rt::Role::Video).nice;
        if (!l.known) add("nice", "unknown", "the limits of this process cannot be read");
        else if (l.nice >= nice || m.capability(kCapSysNice)) add("nice", "pass", "video threads can be raised, and background ones brought back");
        else add("nice", "warn", "RLIMIT_NICE is " + std::to_string(l.nice) + " and the video role needs " + std::to_string(nice), kGroup);

        const std::vector<FreqPolicy> policies = m.policies();
        std::string locked, lacking;
        for (const FreqPolicy &p : policies)
        {
            if (!p.writable) locked += (locked.empty() ? "" : " ") + p.id;
            if (!p.governors.empty() && std::find(p.governors.begin(), p.governors.end(), "performance") == p.governors.end()) lacking += (lacking.empty() ? "" : " ") + p.id;
        }
        if (policies.empty()) add("governor", "unknown", "the kernel offers no frequency scaling here (a virtual machine, or no cpufreq driver)");
        else if (!lacking.empty()) add("governor", "fail", "no 'performance' governor on " + lacking, "use a kernel with CONFIG_CPU_FREQ_GOV_PERFORMANCE");
        else if (!locked.empty()) add("governor", "fail", "scaling_governor is not writable for this user on " + std::to_string(policies.size()) + " policies, so Live mode cannot hold full speed",
                                      std::string(kGroup) + "; the package's tmpfiles.d/synos-cpufreq.conf gives the group the right at boot");
        else add("governor", "pass", "Live mode can set full speed");

        const std::vector<Temperature> temps = m.temperatures();
        const Temperature *t = Machine::hottest(temps);
        const std::string slow = m.throttling();
        const auto deg = [](double c) { return std::to_string((int)std::lround(c)) + " °C"; };
        if (!slow.empty()) add("thermal", "fail", "the processor is slowed down now: " + slow, "cool it better, and check the power supply");
        else if (!t) add("thermal", "unknown", "there is no temperature sensor");
        else if (!t->limit) add("thermal", "unknown", t->name + " is " + deg(t->c) + " and the kernel does not say at what temperature it slows down");
        else if (*t->limit - t->c < 10) add("thermal", "warn", t->name + " is " + deg(t->c) + " and slows down at " + deg(*t->limit), "add a heat sink or a fan");
        else add("thermal", "pass", t->name + " is " + deg(t->c) + ", " + deg(*t->limit - t->c) + " below where it slows down");

        if (swaps.empty()) add("swap", "pass", "no swap is in use");
        else if (lock) add("swap", "pass", "swap is on (" + swaps[0] + "), and real-time programs can lock their memory");
        else add("swap", "warn", "swap is on (" + swaps[0] + ") and memory cannot be locked, so an audio thread may wait for the disk", "fix memlock, or turn swap off");

        if (!cores.isolated.empty()) add("isolated_cores", "pass", "cores " + rt::formatCpus(cores.isolated) + " are isolated and kept for audio");
        else if (cores.kept) add("isolated_cores", "warn", "cores " + rt::formatCpus(cores.audio) + " are kept for audio by synos programs only; anything else may still run there",
                                 "add isolcpus=" + rt::formatCpus(cores.audio) + " to the kernel's command line");
        else add("isolated_cores", "warn", "no core is kept for audio", "for very small buffers, isolate one or two cores with isolcpus= on the kernel's command line");

        std::string asleep;
        const std::vector<Machine::UsbAudio> usb = m.usbAudio();
        for (const auto &u : usb) if (u.control == "auto") asleep += (asleep.empty() ? "" : ", ") + (u.name.empty() ? u.id : u.name);
        if (!asleep.empty()) add("usb_autosuspend", "warn", "the kernel may put this sound device to sleep: " + asleep, "the package's udev rule 90-synos.rules keeps it awake; plug the device in again");
        else add("usb_autosuspend", "pass", usb.empty() ? "no USB sound device is connected" : "no USB sound device is put to sleep");

        const std::string idle = m.idleLatencyFile();
        if (::access(idle.c_str(), F_OK) != 0) add("idle_states", "unknown", "there is no /dev/cpu_dma_latency");
        else if (::access(idle.c_str(), W_OK) != 0) add("idle_states", "warn", "/dev/cpu_dma_latency is not writable for this user, so a sleeping core may wake late in Live mode", std::string(kGroup) + "; the package's udev rule 90-synos.rules gives the group the right");
        else add("idle_states", "pass", "Live mode can hold off deep idle states");
        return o;
    }
}
}
