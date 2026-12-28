#include "Guard.h"

int main(int argc, char **argv)
{
    return arstro::svc::serviceMain<arstro::guard::Guard>(argc, argv,
        {"guard", "0.1", "The real-time guard: priorities, cores, processor speed, heat, and the machine's side of Live mode."});
}
