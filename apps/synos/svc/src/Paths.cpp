#include "svc/Paths.h"
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

namespace arstro
{
namespace svc
{
    static std::string env(const char *name)
    {
        const char *v = std::getenv(name);
        return v ? v : "";
    }
    static std::string fallbackDir() { return "/tmp/synos-" + std::to_string(::getuid()); }

    std::string runtimeDir()
    {
        const std::string own = env("SYNOS_RUNTIME_DIR"), xdg = env("XDG_RUNTIME_DIR");
        return !own.empty() ? own : !xdg.empty() ? xdg + "/synos" : fallbackDir();
    }
    std::string socketPath(const std::string &name) { return runtimeDir() + "/" + name + ".sock"; }

    std::string settingsPath(const std::string &name)
    {
        const std::string xdg = env("XDG_CONFIG_HOME");
        return (xdg.empty() ? env("HOME") + "/.config" : xdg) + "/synos/" + name + ".conf";
    }
    std::string settingsPath(const std::string &name, const std::string &root)
    {
        return root + "/config/synos/" + name + ".conf";
    }

    bool makeDirs(const std::string &dir, std::string &error)
    {
        for (size_t at = 1; at <= dir.size(); ++at)
        {
            if (at != dir.size() && dir[at] != '/') continue;
            const std::string part = dir.substr(0, at);
            if (::mkdir(part.c_str(), 0700) == 0) continue;
            const int why = errno;  // a parent on a read-only mount says EROFS although it is there
            struct stat st{};
            if (::stat(part.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) continue;
            error = "cannot make the directory " + part + ": " + std::strerror(why);
            return false;
        }
        return true;
    }

    bool trustRuntimeDir(std::string &error)
    {
        const std::string dir = runtimeDir();
        struct stat st{};
        if (dir != fallbackDir() || ::lstat(dir.c_str(), &st) != 0) return true;
        if (S_ISDIR(st.st_mode) && st.st_uid == ::getuid() && (st.st_mode & 077) == 0) return true;
        error = dir + " is not a private directory of this user";
        return false;
    }
}
}
