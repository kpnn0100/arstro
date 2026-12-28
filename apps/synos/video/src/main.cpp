/* synos-video — the program: the service, or, started by itself with --worker, one job (Worker.h). */
#include "Video.h"
#include "Worker.h"

int main(int argc, char **argv)
{
    int code = 0;
    if (arstro::video::workerMain(argc, argv, code)) return code;
    return arstro::svc::serviceMain(argc, argv, {"video", "1.0", "Sources, capture, raw and coded takes, jobs and the shared preview."},
                                    [](arstro::svc::Service &s, const arstro::svc::Options &o) -> std::shared_ptr<void> { return std::make_shared<arstro::video::Video>(s, o); });
}
