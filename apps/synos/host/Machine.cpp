#include "Machine.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <dirent.h>
#include <fstream>
#include <sys/stat.h>

namespace arstro
{
namespace shell
{
    namespace
    {
        std::string word(const std::string &path)
        {
            std::ifstream in(path);
            std::string s;
            std::getline(in, s);
            while (!s.empty() && (unsigned char)s.back() <= ' ') s.pop_back();
            return s;
        }
        double figure(const std::string &path)
        {
            const std::string s = word(path);
            char *end = nullptr;
            const double v = std::strtod(s.c_str(), &end);
            return s.empty() || *end ? -1.0 : v;
        }
        std::vector<std::string> names(const std::string &dir)
        {
            std::vector<std::string> v;
            if (DIR *d = ::opendir(dir.c_str()))
            {
                while (const dirent *e = ::readdir(d))
                    if (e->d_name[0] != '.') v.push_back(e->d_name);
                ::closedir(d);
            }
            std::sort(v.begin(), v.end());
            return v;
        }
        std::string real(const std::string &path)
        {
            char b[PATH_MAX];
            return ::realpath(path.c_str(), b) ? b : "";
        }
        bool starts(const std::string &s, const char *with) { return s.compare(0, std::string(with).size(), with) == 0; }

        /** The USB device a part belongs to, or the part's own device when it is on no USB. */
        std::string holder(const std::string &device)
        {
            struct stat st{};
            for (std::string d = device; d.size() > 1; d.resize(d.rfind('/')))
            {
                if (::stat((d + "/idVendor").c_str(), &st) == 0) return d;
                if (d.rfind('/') == 0 || d.rfind('/') == std::string::npos) break;
            }
            return device;
        }
        /** ` 5 [Mini           ]: USB-Audio - Launchkey Mini` in /proc/asound/cards. */
        std::string cardName(const std::string &root, const std::string &number)
        {
            std::ifstream in(root + "/proc/asound/cards");
            for (std::string l; std::getline(in, l);)
            {
                const size_t a = l.find_first_not_of(' '), b = l.find(" [", a), dash = l.find(" - ");
                if (a != std::string::npos && b != std::string::npos && dash != std::string::npos && l.substr(a, b - a) == number) return l.substr(dash + 3);
            }
            return "";
        }
    }

    BatteryState readBattery(const std::string &root)
    {
        const std::string base = root + "/sys/class/power_supply/";
        BatteryState b;
        double have = 0, full = 0, percents = 0;
        int count = 0, measured = 0;
        bool charging = false, discharging = false, allFull = true;
        for (const std::string &n : names(base))
        {
            const std::string d = base + n + "/";
            if (word(d + "type") != "Battery" || word(d + "scope") == "Device" || word(d + "present") == "0") continue;
            // Energy where it is told, else charge: only their ratio matters, and only between batteries that tell the same.
            double now = figure(d + "energy_now"), most = figure(d + "energy_full");
            if (now < 0 || most <= 0) { now = figure(d + "charge_now"); most = figure(d + "charge_full"); }
            double percent = figure(d + "capacity");
            if (percent < 0 && now >= 0 && most > 0) percent = now / most * 100.0;
            if (percent < 0) continue;
            ++count;
            percents += percent;
            if (now >= 0 && most > 0) { ++measured; have += percent * most; full += most; }
            const std::string s = word(d + "status");
            charging = charging || s == "Charging";
            discharging = discharging || s == "Discharging";
            allFull = allFull && s == "Full";
            if (s == "Not charging" && b.state == "unknown") b.state = "idle";
        }
        if (!count) return BatteryState{};
        b.present = true;
        b.percent = std::clamp((int)std::lround(measured == count && full > 0 ? have / full : percents / count), 0, 100);
        if (charging) b.state = "charging";
        else if (discharging) b.state = "discharging";
        else if (allFull) b.state = "full";
        return b;
    }

    std::string Plugged::what() const
    {
        std::vector<std::string> w;
        if (picture) w.push_back("video");
        if (sound) w.push_back("audio");
        if (midi) w.push_back("MIDI");
        std::string s;
        for (size_t i = 0; i < w.size(); ++i) s += (i == 0 ? "" : i + 1 == w.size() ? " and " : ", ") + w[i];
        if (!s.empty() && s[0] >= 'a') s[0] = (char)(s[0] - 32);
        return s;
    }

    std::vector<Plugged> readPlugged(const std::string &root)
    {
        std::map<std::string, Plugged> all;
        const auto part = [&](const std::string &link) -> Plugged * {
            const std::string device = real(link + "/device");
            if (device.empty()) return nullptr;
            const std::string key = holder(device);
            Plugged &p = all[key];
            p.key = key;
            if (p.name.empty()) p.name = word(key + "/product");
            return &p;
        };
        const std::string sound = root + "/sys/class/sound/", video = root + "/sys/class/video4linux/";
        for (const std::string &n : names(sound))
        {
            if (!starts(n, "card")) continue;
            Plugged *p = part(sound + n);
            if (!p) continue;
            const std::string number = n.substr(4);
            for (const std::string &f : names(sound + n))
            {
                if (starts(f, "pcmC")) p->sound = true;
                if (starts(f, "midiC")) p->midi = true;
            }
            if (p->name.empty()) p->name = cardName(root, number);
            if (p->name.empty()) p->name = word(sound + n + "/id");
        }
        for (const std::string &n : names(video))
        {
            Plugged *p = part(video + n);
            if (!p) continue;
            p->picture = true;
            if (p->name.empty()) p->name = word(video + n + "/name");
        }
        std::vector<Plugged> out;
        for (auto &kv : all)
            if (kv.second.sound || kv.second.midi || kv.second.picture) out.push_back(kv.second);
        return out;
    }

    std::vector<Plugged> PlugWatch::look(const std::vector<Plugged> &now, double nowMs)
    {
        std::vector<Plugged> news;
        std::map<std::string, Plugged> there;
        for (const Plugged &p : now) there[p.key] = p;
        if (!mStarted)
        {
            mStarted = true;
            mKnown = there;
            return news;
        }
        for (auto k = mKnown.begin(); k != mKnown.end();) k = there.count(k->first) ? std::next(k) : mKnown.erase(k);
        for (auto f = mFresh.begin(); f != mFresh.end();) f = there.count(f->first) ? std::next(f) : mFresh.erase(f);
        for (const auto &t : there)
        {
            if (mKnown.count(t.first)) continue;
            const auto f = mFresh.find(t.first);
            if (f == mFresh.end() || f->second.seen.what() != t.second.what() || f->second.seen.name != t.second.name) mFresh[t.first] = {t.second, nowMs};
            else if (nowMs - f->second.since >= kSettleMs)
            {
                news.push_back(t.second);
                mKnown[t.first] = t.second;
                mFresh.erase(f);
            }
        }
        return news;
    }
}
}
