#include "svc/Settings.h"
#include "svc/Codec.h"
#include "svc/Paths.h"
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sstream>
#include <unistd.h>

namespace arstro
{
namespace svc
{
    bool loadSettings(const std::string &path, const std::vector<Field> &keys, Pairs &values,
                      std::vector<IgnoredLine> &ignored, std::string &error)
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

        std::istringstream in(all);
        for (std::string line; std::getline(in, line);)
        {
            const size_t first = line.find_first_not_of(" \t\r");
            if (first == std::string::npos || line[first] == '#') continue;
            Record r;
            if (!parseRecord(line, r) || !r.name.empty() || r.fields.size() != 1)
            {
                ignored.push_back({line, "not a key=value line"});
                continue;
            }
            const std::string &key = r.fields[0].first;
            const Field *f = nullptr;
            for (const Field &k : keys)
                if (k.name == key) f = &k;
            std::string v, bad;
            if (!f) ignored.push_back({key, "unknown key"});
            else if (!checkValue(*f, r.fields[0].second, v, bad)) ignored.push_back({key, bad});
            else values.emplace_back(key, v);
        }
        return true;
    }

    bool saveSettings(const std::string &path, const Pairs &values, std::string &error)
    {
        const size_t slash = path.rfind('/');
        const std::string dir = slash == std::string::npos ? "." : slash == 0 ? "/" : path.substr(0, slash);
        if (!makeDirs(dir, error)) return false;

        std::string out = "# Written by the service. Keys that have their default value are left out.\n";
        for (const auto &p : values) out += p.first + "=" + quoteValue(p.second.text) + "\n";

        const std::string beside = path + ".new";
        const auto failed = [&](const char *what) {
            error = std::string("cannot ") + what + " " + beside + ": " + std::strerror(errno);
            return false;
        };
        const int fd = ::open(beside.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        if (fd < 0) return failed("write");
        for (size_t at = 0; at < out.size();)
        {
            const ssize_t n = ::write(fd, out.data() + at, out.size() - at);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) { failed("write"); ::close(fd); ::unlink(beside.c_str()); return false; }
            at += (size_t)n;
        }
        // Without the sync a power cut can leave the new NAME on an empty file.
        if (::fsync(fd) != 0) { failed("sync"); ::close(fd); ::unlink(beside.c_str()); return false; }
        ::close(fd);
        if (::rename(beside.c_str(), path.c_str()) != 0) { failed("rename"); ::unlink(beside.c_str()); return false; }
        const int d = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (d >= 0) { ::fsync(d); ::close(d); }
        return true;
    }
}
}
