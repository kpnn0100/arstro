#include "Paths.h"
#include <climits>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>

namespace arstro
{
namespace shell
{
    static std::string env(const char *name)
    {
        const char *v = std::getenv(name);
        return v ? v : "";
    }

    /** An XDG base directory: the variable, else its default under $HOME. */
    static std::string xdg(const char *name, const char *underHome)
    {
        const std::string v = env(name), home = env("HOME");
        if (!v.empty() && v[0] == '/') return v;  // the XDG rule: a relative value is ignored
        return home.empty() ? "" : home + underHome;
    }

    std::string programDir()
    {
        char buf[PATH_MAX];
        const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof buf);
        if (n <= 0 || n == (ssize_t)sizeof buf) return "";
        const std::string path(buf, (size_t)n);
        return path.substr(0, path.rfind('/'));
    }

    std::string installedAppRoot()
    {
        const std::string dir = programDir();
        const size_t cut = dir.rfind('/');
        return cut == std::string::npos ? "" : dir.substr(0, cut) + "/lib/synos/apps";
    }

    std::string userAppRoot()
    {
        const std::string base = xdg("XDG_DATA_HOME", "/.local/share");
        return base.empty() ? "" : base + "/synos/apps";
    }

    std::string configFile()
    {
        const std::string base = xdg("XDG_CONFIG_HOME", "/.config");
        return base.empty() ? "" : base + "/synos/shell.conf";
    }

    std::string runtimeDir()
    {
        std::string dir = env("SYNOS_RUNTIME_DIR");
        bool shared = false;
        if (dir.empty())
        {
            const std::string xdgRuntime = env("XDG_RUNTIME_DIR");
            shared = xdgRuntime.empty();
            dir = shared ? "/tmp/synos-" + std::to_string(::getuid()) : xdgRuntime + "/synos";
        }
        for (size_t i = 1; i <= dir.size(); ++i)
            if (i == dir.size() || dir[i] == '/') ::mkdir(dir.substr(0, i).c_str(), 0700);
        // In /tmp somebody else may have made it first, or a link in its place: then it is not ours.
        struct stat st{};
        if ((shared ? ::lstat(dir.c_str(), &st) : ::stat(dir.c_str(), &st)) != 0) return "";
        const bool ours = S_ISDIR(st.st_mode) && st.st_uid == ::getuid();
        return ours && !(shared && (st.st_mode & 077)) ? dir : "";
    }
}
}
