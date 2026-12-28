/* synos-clock — one tempo and transport for the whole machine (REQUIREMENTS.md). */
#include "src/ClockService.h"

int main(int argc, char **argv)
{
    return arstro::svc::serviceMain<arstro::clock::ClockService>(argc, argv, {"clock", "1.0", "One tempo and one transport for every program on this machine."});
}
