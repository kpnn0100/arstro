#include "Facts.h"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace arstro
{
namespace settings
{
    namespace
    {
        namespace fs = std::filesystem;

        std::string firstLine(const std::string &path)
        {
            std::ifstream f(path);
            std::string l;
            std::getline(f, l);
            while (!l.empty() && (l.back() == '\0' || l.back() == ' ' || l.back() == '\r')) l.pop_back();
            return l;
        }
        std::string env(const char *name)
        {
            const char *v = std::getenv(name);
            return v ? v : "";
        }
    }

    Facts readFacts(const std::string &root)
    {
        Facts f;
        f.board = firstLine(root + "/proc/device-tree/model");  // a board
        if (f.board.empty())                                    // a PC
        {
            const std::string vendor = firstLine(root + "/sys/class/dmi/id/board_vendor"), name = firstLine(root + "/sys/class/dmi/id/board_name");
            f.board = vendor + (vendor.empty() || name.empty() ? "" : " ") + name;
        }
        f.kernel = firstLine(root + "/proc/sys/kernel/osrelease");
        std::ifstream mem(root + "/proc/meminfo");
        std::string key;
        double kb = 0;
        if (mem >> key >> kb) f.memoryGb = kb / 1048576.0;

        std::error_code e;
        const std::string home = root.empty() ? env("HOME") : root;
        const fs::space_info s = fs::space(home.empty() ? "/" : home, e);
        if (!e)
        {
            f.diskGb = (double)s.capacity / 1e9;
            f.diskFreeGb = (double)s.available / 1e9;
        }
        for (const fs::directory_entry &d : fs::directory_iterator(root + "/sys/class/net", e))
        {
            const std::string dir = d.path().string();
            std::error_code none;
            // Real devices only: a bridge, a tunnel or a container's end has no device behind it.
            if (!fs::exists(dir + "/device", none)) continue;
            Facts::Net n;
            n.name = d.path().filename().string();
            n.state = firstLine(dir + "/operstate");
            n.wireless = fs::exists(dir + "/wireless", none) || fs::exists(dir + "/phy80211", none);
            n.mbit = n.state == "up" ? std::max(0, std::atoi(firstLine(dir + "/speed").c_str())) : 0;
            f.nets.push_back(n);
        }
        std::sort(f.nets.begin(), f.nets.end(), [](const Facts::Net &a, const Facts::Net &b) { return a.name < b.name; });
        return f;
    }

    std::string agentLogPath()
    {
        const std::string state = env("XDG_STATE_HOME"), home = env("HOME");
        if (state.empty() && home.empty()) return "";
        return (state.empty() ? home + "/.local/state" : state) + "/synos/agent/agent.log";
    }

    std::string fileTail(const std::string &path, size_t bytes)
    {
        std::ifstream f(path, std::ios::binary | std::ios::ate);
        if (!f) return "";
        const std::streamoff size = f.tellg(), from = std::max<std::streamoff>(0, size - (std::streamoff)bytes);
        f.seekg(from);
        std::string s((size_t)(size - from), '\0');
        f.read(&s[0], (std::streamsize)s.size());
        s.resize((size_t)f.gcount());
        if (from > 0) s.erase(0, s.find('\n') == std::string::npos ? s.size() : s.find('\n') + 1);
        return s;
    }
}
}
