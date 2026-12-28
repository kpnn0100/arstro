/*
 *  synos-video — Gpio: a record button and a tally lamp on GPIO lines (R-VIDEO-21), through the kernel's
 *  character device. Nothing is opened until a line is configured. Written without hardware: UNVERIFIED.
 */
#pragma once
#include <string>

namespace arstro
{
namespace video
{
    /** "gpiochip1:5", or "" for none. */
    bool goodGpio(const std::string &line, std::string &chip, unsigned &offset);
    /** A button to ground with the pull-up on. `fd` gets POLLIN at every press. */
    bool openButton(const std::string &line, int &fd, std::string &error);
    /** One press is waiting. Contact bounce is filtered by the kernel (10 ms) and by time (300 ms). */
    bool readPress(int fd);
    bool openLamp(const std::string &line, int &fd, std::string &error);
    void setLamp(int fd, bool on);
}
}
