#include "Routes.h"
#include "svc/Codec.h"
#include "svc/Paths.h"
#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>

namespace arstro
{
namespace audio
{
    static const char *kFile = "/synos/audio/routes";

    std::string routesPath(const std::string &root)
    {
        if (!root.empty()) return root + "/state" + kFile;
        const char *state = std::getenv("XDG_STATE_HOME"), *home = std::getenv("HOME");
        if (state && *state) return std::string(state) + kFile;
        return std::string(home ? home : "") + "/.local/state" + kFile;
    }

    bool loadRoutes(const std::string &path, std::vector<Route> &routes, std::vector<std::string> &bad, std::string &error)
    {
        const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd < 0)
        {
            if (errno == ENOENT || errno == ENOTDIR) return true;
            error = "cannot read " + path + ": " + std::strerror(errno);
            return false;
        }
        std::string all;
        char buf[4096];
        ssize_t n;
        while ((n = ::read(fd, buf, sizeof buf)) > 0 || (n < 0 && errno == EINTR))
            if (n > 0) all.append(buf, (size_t)n);
        const int why = errno;
        ::close(fd);
        if (n < 0) { error = "cannot read " + path + ": " + std::strerror(why); return false; }

        int number = 0;
        for (size_t at = 0; at < all.size();)
        {
            size_t end = all.find('\n', at);
            if (end == std::string::npos) end = all.size();
            const std::string line = all.substr(at, end - at);
            at = end + 1;
            ++number;
            if (line.empty() || line[0] == '#') continue;
            svc::Record r;
            const Route route = svc::parseRecord(line, r) ? Route{r.text("from"), r.text("to")} : Route{};
            if (r.name != "route" || route.from.empty() || route.to.empty()) bad.push_back("line " + std::to_string(number) + " is not a route");
            else if (std::find(routes.begin(), routes.end(), route) == routes.end()) routes.push_back(route);
        }
        return true;
    }

    bool saveRoutes(const std::string &path, const std::vector<Route> &routes, std::string &error)
    {
        const std::string dir = path.substr(0, path.rfind('/')), beside = path + ".new";
        if (!svc::makeDirs(dir, error)) return false;
        std::string out = "# Written by synos-audio (routes save).\n";
        for (const Route &r : routes) out += svc::formatRecord({"route", {{"from", r.from}, {"to", r.to}}}) + "\n";

        const int fd = ::open(beside.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        bool good = fd >= 0;
        for (size_t at = 0; good && at < out.size();)
        {
            const ssize_t n = ::write(fd, out.data() + at, out.size() - at);
            if (n > 0) at += (size_t)n;
            else good = n < 0 && errno == EINTR;
        }
        // Without the sync a power cut can leave the new name on an empty file.
        good = good && ::fsync(fd) == 0;
        good = good && ::rename(beside.c_str(), path.c_str()) == 0;
        if (!good) error = "cannot write " + path + ": " + std::strerror(errno);
        if (fd >= 0) ::close(fd);
        if (!good && fd >= 0) ::unlink(beside.c_str());
        const int d = good ? ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC) : -1;
        if (d >= 0) { ::fsync(d); ::close(d); }
        return good;
    }
}
}
