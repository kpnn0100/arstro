/* A Rig on its own thread behind a real socket, for tests that need the other end to be someone else. */
#pragma once
#include "Check.h"
#include "svc/Client.h"
#include "svc/Paths.h"
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <thread>

struct Live
{
    Rig rig;
    std::thread thread;
    std::string error;
    explicit Live(const std::string &name = "rig", size_t limit = 0) : rig(name)
    {
        if (limit) rig.svc.setClientLimit(limit);
        if (!rig.svc.listen("", error)) { ++gFailed; std::printf("FAIL Live: %s\n", error.c_str()); return; }
        thread = std::thread([this] { rig.svc.serve(false); rig.svc.finish(); });
    }
    ~Live()
    {
        rig.svc.stop();
        if (thread.joinable()) thread.join();
    }
};

inline int rawConnect(const std::string &path)
{
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    std::snprintf(a.sun_path, sizeof a.sun_path, "%s", path.c_str());
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (::connect(fd, (sockaddr *)&a, sizeof a) != 0) { ::close(fd); return -1; }
    return fd;
}
/** Everything until the end of the stream, or until `ms` pass with nothing new. */
inline std::string readAll(int fd, int ms = 2000)
{
    std::string o;
    std::vector<char> b(65536);
    for (pollfd p{fd, POLLIN, 0}; ::poll(&p, 1, ms) > 0;)
    {
        const ssize_t n = ::read(fd, b.data(), b.size());
        if (n <= 0) break;
        o.append(b.data(), (size_t)n);
    }
    return o;
}
inline void sendRaw(int fd, const std::string &s) { (void)!::send(fd, s.data(), s.size(), MSG_NOSIGNAL); }
