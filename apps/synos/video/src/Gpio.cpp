#include "Gpio.h"
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <linux/gpio.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace arstro
{
namespace video
{
    bool goodGpio(const std::string &line, std::string &chip, unsigned &offset)
    {
        const size_t at = line.find(':');
        if (line.compare(0, 8, "gpiochip") != 0 || at == std::string::npos || at == 8 || at + 1 >= line.size() || line.size() > 24) return false;
        for (size_t i = 8; i < line.size(); ++i) if (i != at && !isdigit((unsigned char)line[i])) return false;
        chip = "/dev/" + line.substr(0, at);
        offset = (unsigned)std::atoi(line.c_str() + at + 1);
        return true;
    }
#ifdef GPIO_V2_GET_LINE_IOCTL
    static bool request(const std::string &line, uint64_t flags, uint32_t debounce, int &fd, std::string &error)
    {
        std::string chip;
        unsigned offset = 0;
        if (!goodGpio(line, chip, offset)) { error = "'" + line + "' is not gpiochipN:LINE"; return false; }
        const int c = ::open(chip.c_str(), O_RDWR | O_CLOEXEC);
        if (c < 0) { error = chip + ": " + std::strerror(errno); return false; }
        gpio_v2_line_request r{};
        r.offsets[0] = offset;
        r.num_lines = 1;
        std::strncpy(r.consumer, "synos-video", sizeof r.consumer - 1);
        r.config.flags = flags;
        if (debounce)
        {
            r.config.num_attrs = 1;
            r.config.attrs[0].mask = 1;
            r.config.attrs[0].attr.id = GPIO_V2_LINE_ATTR_ID_DEBOUNCE;
            r.config.attrs[0].attr.debounce_period_us = debounce;
        }
        const bool ok = ::ioctl(c, GPIO_V2_GET_LINE_IOCTL, &r) == 0;
        if (!ok) error = line + ": " + std::strerror(errno);
        ::close(c);
        fd = ok ? r.fd : -1;
        if (ok) { ::fcntl(fd, F_SETFD, FD_CLOEXEC); ::fcntl(fd, F_SETFL, O_NONBLOCK); }
        return ok;
    }
    bool openButton(const std::string &line, int &fd, std::string &error)
    { return request(line, GPIO_V2_LINE_FLAG_INPUT | GPIO_V2_LINE_FLAG_ACTIVE_LOW | GPIO_V2_LINE_FLAG_BIAS_PULL_UP | GPIO_V2_LINE_FLAG_EDGE_RISING, 10000, fd, error); }
    bool readPress(int fd)
    {
        static uint64_t last = 0;
        gpio_v2_line_event e{};
        bool press = false;
        while (::read(fd, &e, sizeof e) == (ssize_t)sizeof e)
        {
            press = press || last == 0 || e.timestamp_ns - last > 300000000ull;
            last = e.timestamp_ns;
        }
        return press;
    }
    bool openLamp(const std::string &line, int &fd, std::string &error) { return request(line, GPIO_V2_LINE_FLAG_OUTPUT, 0, fd, error); }
    void setLamp(int fd, bool on)
    {
        if (fd < 0) return;
        gpio_v2_line_values v{};
        v.mask = 1;
        v.bits = on ? 1 : 0;
        ::ioctl(fd, GPIO_V2_LINE_SET_VALUES_IOCTL, &v);
    }
#else
    bool openButton(const std::string &, int &fd, std::string &error) { fd = -1; error = "built with kernel headers older than 5.10"; return false; }
    bool readPress(int) { return false; }
    bool openLamp(const std::string &, int &fd, std::string &error) { fd = -1; error = "built with kernel headers older than 5.10"; return false; }
    void setLamp(int, bool) {}
#endif
}
}
