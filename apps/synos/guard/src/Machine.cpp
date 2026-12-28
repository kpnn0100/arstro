#include "Machine.h"
#include <cmath>
#include <dirent.h>
#include <fcntl.h>
#include <sstream>
#include <sys/statvfs.h>
#include <unistd.h>

namespace arstro
{
namespace guard
{
    bool readFile(const std::string &path, std::string &out)
    {
        out.clear();
        const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd < 0) return false;
        char b[4096];
        ssize_t n;
        while ((n = ::read(fd, b, sizeof b)) > 0) out.append(b, (size_t)n);
        ::close(fd);
        return n == 0;   // a disabled thermal zone opens and then fails to read
    }
    std::string readLine(const std::string &path)
    {
        std::string s;
        if (!readFile(path, s)) return "";
        s = s.substr(0, s.find('\n'));
        const size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
        return a == std::string::npos ? "" : s.substr(a, b - a + 1);
    }
    std::optional<double> readNumber(const std::string &path)
    {
        const std::string s = readLine(path);
        char *end = nullptr;
        const double v = std::strtod(s.c_str(), &end);
        if (s.empty() || *end || !std::isfinite(v)) return {};
        return v;
    }
    std::vector<std::string> listDir(const std::string &path)
    {
        std::vector<std::string> o;
        if (DIR *d = ::opendir(path.c_str()))
        {
            while (const dirent *e = ::readdir(d)) if (e->d_name[0] != '.') o.push_back(e->d_name);
            ::closedir(d);
        }
        std::sort(o.begin(), o.end(), [](const std::string &a, const std::string &b) { return ::strverscmp(a.c_str(), b.c_str()) < 0; });
        return o;
    }
    std::vector<std::string> words(const std::string &line)
    {
        std::istringstream in(line);
        std::vector<std::string> o;
        for (std::string w; in >> w;) o.push_back(w);
        return o;
    }

    std::optional<double> percent(const CpuTimes &before, const CpuTimes &now)
    {
        if (now.total <= before.total || now.busy < before.busy) return {};
        return std::min(100.0, 100.0 * (double)(now.busy - before.busy) / (double)(now.total - before.total));
    }

    CpuStat Machine::cpuStat() const
    {
        CpuStat o;
        std::string all;
        readFile(path("/proc/stat"), all);
        std::istringstream in(all);
        for (std::string l; std::getline(in, l) && l.compare(0, 3, "cpu") == 0;)
        {
            const std::vector<std::string> w = words(l);
            if (w.size() < 5) continue;
            CpuTimes t;
            // user nice system idle iowait irq softirq steal; guest time is already inside user.
            for (size_t i = 1; i < w.size() && i <= 8; ++i)
            {
                const uint64_t v = std::strtoull(w[i].c_str(), nullptr, 10);
                t.total += v;
                if (i != 4 && i != 5) t.busy += v;
            }
            o[w[0] == "cpu" ? -1 : std::atoi(w[0].c_str() + 3)] = t;
        }
        return o;
    }

    std::optional<double> Machine::load() const
    {
        const std::vector<std::string> w = words(readLine(path("/proc/loadavg")));
        if (w.empty()) return {};
        return std::strtod(w[0].c_str(), nullptr);
    }

    std::optional<Memory> Machine::memory() const
    {
        std::string all;
        if (!readFile(path("/proc/meminfo"), all)) return {};
        double total = -1, available = -1;
        std::istringstream in(all);
        for (std::string l; std::getline(in, l);)
        {
            const std::vector<std::string> w = words(l);
            if (w.size() < 2) continue;
            if (w[0] == "MemTotal:") total = std::strtod(w[1].c_str(), nullptr);
            if (w[0] == "MemAvailable:") available = std::strtod(w[1].c_str(), nullptr);
        }
        if (total <= 0 || available < 0) return {};
        return Memory{(total - available) / 1024, total / 1024};
    }

    std::optional<double> Machine::diskFreeGb(const std::string &dir) const
    {
        for (std::string p = path(dir);; p = p.substr(0, p.rfind('/')))
        {
            struct statvfs s{};
            if (::statvfs(p.empty() ? "/" : p.c_str(), &s) == 0) return (double)s.f_bavail * (double)s.f_frsize / 1e9;
            if (errno != ENOENT || p.find('/') == std::string::npos || p.size() <= mRoot.size()) return {};
        }
    }

    static bool ofProcessor(const std::string &n)
    {
        for (const char *k : {"cpu", "core", "soc", "package", "pkg", "Tctl", "Tdie", "Package"}) if (n.find(k) != std::string::npos) return true;
        return false;
    }

    std::vector<Temperature> Machine::temperatures() const
    {
        std::vector<Temperature> o;
        const std::string zones = path("/sys/class/thermal/");
        for (const std::string &z : listDir(zones))
        {
            if (z.compare(0, 12, "thermal_zone") != 0) continue;
            const auto milli = readNumber(zones + z + "/temp");
            if (!milli) continue;
            Temperature t;
            t.name = readLine(zones + z + "/type");
            if (t.name.empty()) t.name = z;
            t.c = *milli / 1000;
            for (int i = 0; i < 32; ++i)
            {
                const std::string trip = zones + z + "/trip_point_" + std::to_string(i);
                const std::string type = readLine(trip + "_type");
                if (type.empty()) break;
                const auto at = readNumber(trip + "_temp");
                if ((type == "passive" || type == "hot" || type == "critical") && at && *at > 0 && (!t.limit || *at / 1000 < *t.limit)) t.limit = *at / 1000;
            }
            t.cpu = ofProcessor(t.name);
            o.push_back(t);
        }
        // A PC often has no thermal zone for the processor; its driver is a hwmon device.
        const std::string mon = path("/sys/class/hwmon/");
        for (const std::string &h : listDir(mon))
        {
            const std::string chip = readLine(mon + h + "/name");
            if (chip != "k10temp" && chip != "coretemp" && chip != "zenpower") continue;
            for (const std::string &f : listDir(mon + h))
            {
                if (f.size() < 7 || f.compare(0, 4, "temp") != 0 || f.compare(f.size() - 6, 6, "_input") != 0) continue;
                const std::string base = mon + h + "/" + f.substr(0, f.size() - 6);
                const auto milli = readNumber(base + "_input");
                if (!milli) continue;
                const std::string label = readLine(base + "_label");
                Temperature t{chip + (label.empty() ? "" : " " + label), *milli / 1000, {}, true};
                if (const auto crit = readNumber(base + "_crit")) t.limit = *crit / 1000;
                o.push_back(t);
            }
        }
        return o;
    }

    const Temperature *Machine::hottest(const std::vector<Temperature> &all)
    {
        const Temperature *best = nullptr;
        for (const Temperature &t : all)
            if (!best || (t.cpu && !best->cpu) || (t.cpu == best->cpu && t.c > best->c)) best = &t;
        return best;
    }

    std::string Machine::throttling() const
    {
        std::string why;
        const auto add = [&](const std::string &s) { if (why.find(s) == std::string::npos) why += (why.empty() ? "" : ", ") + s; };
        const std::string dir = path("/sys/class/thermal/");
        for (const std::string &d : listDir(dir))
        {
            if (d.compare(0, 14, "cooling_device") != 0) continue;
            const std::string type = readLine(dir + d + "/type");
            if (type != "Processor" && type.find("cpu") == std::string::npos) continue;
            if (readNumber(dir + d + "/cur_state").value_or(0) > 0) add("cooling " + type);
        }
        // Raspberry Pi firmware: bits 0-3 are "now", the higher ones "since the start".
        const std::string pi = readLine(path("/sys/devices/platform/soc/soc:firmware/get_throttled"));
        const unsigned long bits = std::strtoul(pi.c_str(), nullptr, 16);
        if (bits & 1) add("under-voltage");
        if (bits & 2) add("frequency capped");
        if (bits & 4) add("throttled");
        if (bits & 8) add("soft temperature limit");
        return why;
    }

    std::vector<FreqPolicy> Machine::policies() const
    {
        std::vector<FreqPolicy> o;
        const std::string dir = path("/sys/devices/system/cpu/cpufreq/");
        for (const std::string &d : listDir(dir))
        {
            if (d.compare(0, 6, "policy") != 0) continue;
            const std::string p = dir + d + "/";
            FreqPolicy f;
            f.id = d;
            f.governor = readLine(p + "scaling_governor");
            if (f.governor.empty()) continue;   // all its cores are off
            rt::CpuList cpus;
            std::string list;
            for (const std::string &w : words(readLine(p + "related_cpus"))) list += (list.empty() ? "" : ",") + w;
            f.cpus = rt::parseCpus(list, cpus) ? rt::formatCpus(cpus) : list;
            f.energy = readLine(p + "energy_performance_preference");
            f.driver = readLine(p + "scaling_driver");
            f.governors = words(readLine(p + "scaling_available_governors"));
            if (const auto k = readNumber(p + "scaling_cur_freq")) f.mhz = *k / 1000;
            if (const auto k = readNumber(p + "cpuinfo_max_freq")) f.maxMhz = *k / 1000;
            f.writable = ::access((p + "scaling_governor").c_str(), W_OK) == 0;
            o.push_back(f);
        }
        return o;
    }

    std::optional<double> Machine::coreMhz(int cpu) const
    {
        const auto k = readNumber(path("/sys/devices/system/cpu/cpu" + std::to_string(cpu) + "/cpufreq/scaling_cur_freq"));
        if (!k) return {};
        return *k / 1000;
    }

    std::string Machine::kernel() const { return readLine(path("/proc/sys/kernel/osrelease")); }

    bool Machine::realtimeKernel() const
    {
        // The file is only in patched kernels. A mainline one (6.12 and later) says it in its version text.
        return readLine(path("/sys/kernel/realtime")) == "1" || readLine(path("/proc/sys/kernel/version")).find("PREEMPT_RT") != std::string::npos;
    }

    Limits Machine::limits(int pid) const
    {
        Limits o;
        std::string all;
        if (!readFile(path("/proc/" + (pid ? std::to_string(pid) : "self") + "/limits"), all)) return o;
        o.known = true;
        std::istringstream in(all);
        const auto soft = [](const std::string &l, const char *name) { const size_t n = std::strlen(name); return l.compare(0, n, name) ? std::string() : words(l.substr(n)).empty() ? "" : words(l.substr(n))[0]; };
        for (std::string l; std::getline(in, l);)
        {
            const std::string r = soft(l, "Max realtime priority"), n = soft(l, "Max nice priority"), m = soft(l, "Max locked memory");
            if (!r.empty()) o.rtprio = r == "unlimited" ? 99 : std::atol(r.c_str());
            if (!n.empty()) o.nice = n == "unlimited" ? 40 : std::atol(n.c_str());
            if (!m.empty()) { o.memlockFree = m == "unlimited"; o.memlockKb = std::strtod(m.c_str(), nullptr) / 1024; }
        }
        return o;
    }

    bool Machine::capability(int bit) const
    {
        std::string all;
        readFile(path("/proc/self/status"), all);
        const size_t at = all.find("CapEff:");
        return at != std::string::npos && (std::strtoull(all.c_str() + at + 7, nullptr, 16) >> bit & 1);
    }

    std::string Machine::bootId() const { return readLine(path("/proc/sys/kernel/random/boot_id")); }

    std::vector<std::string> Machine::swaps() const
    {
        std::string all;
        readFile(path("/proc/swaps"), all);
        std::istringstream in(all);
        std::vector<std::string> o;
        std::string l;
        std::getline(in, l);   // the heading
        while (std::getline(in, l)) if (!words(l).empty()) o.push_back(words(l)[0]);
        return o;
    }

    std::vector<Machine::UsbAudio> Machine::usbAudio() const
    {
        std::vector<UsbAudio> o;
        const std::string dir = path("/sys/bus/usb/devices/");
        for (const std::string &d : listDir(dir))
        {
            const size_t colon = d.find(':');
            if (colon == std::string::npos || readLine(dir + d + "/bInterfaceClass") != "01") continue;
            const std::string id = d.substr(0, colon);
            if (!o.empty() && o.back().id == id) continue;
            o.push_back({id, readLine(dir + id + "/product"), readLine(dir + id + "/power/control")});
        }
        return o;
    }
}
}
