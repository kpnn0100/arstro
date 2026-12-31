#include "Check.h"
#include "svc/Log.h"
#include <algorithm>
#include <fcntl.h>
#include <sys/wait.h>
#include <thread>
using namespace arstro::svc;

static uint64_t sizeOf(const std::string &dir)
{
    uint64_t n = 0;
    for (const std::string &f : Log::files(dir)) n += std::filesystem::file_size(f);
    return n;
}

static void test_the_oldest_makes_room()
{
    TempDir t;
    const uint64_t most = 64 * 1024;
    Log log(t.path + "/log", most);
    for (int i = 0; i < 5000; ++i) log.write("a", "line number " + std::to_string(i));
    const auto files = Log::files(t.path + "/log");
    CHECK((int)files.size() == Log::kFiles);
    CHECK(sizeOf(t.path + "/log") <= most + Log::kFiles * 100 && sizeOf(t.path + "/log") > most * 9 / 10);
    // What is left is the end, whole and in order.
    const auto all = Log::tail(t.path + "/log", 100000);
    CHECK(all.size() > 500 && all.size() < 5000);
    for (size_t i = 0; i < all.size(); ++i) CHECK(all[i].find(" a line number " + std::to_string(5000 - all.size() + i)) != std::string::npos);
    CHECK(Log::kMost == 512ull * 1024 * 1024);
}

static void test_several_programs_and_one_that_slept()
{
    TempDir t;
    const std::string dir = t.path + "/log";
    Log sleeper(dir, 32 * 1024);
    sleeper.write("sleeper", "first");
    std::vector<pid_t> kids;
    for (int k = 0; k < 4; ++k)
    {
        const pid_t p = ::fork();
        if (p == 0)
        {
            Log mine(dir, 32 * 1024);
            for (int i = 0; i < 1500; ++i) mine.write("p" + std::to_string(k), "0123456789 " + std::to_string(i) + " end");
            ::_exit(0);
        }
        kids.push_back(p);
    }
    for (pid_t p : kids) { int st = 1; ::waitpid(p, &st, 0); CHECK(st == 0); }
    CHECK((int)Log::files(dir).size() <= Log::kFiles && sizeOf(dir) < 40 * 1024);
    for (const std::string &l : Log::tail(dir, 100000)) CHECK(l.size() > 34 && l.compare(l.size() - 4, 4, " end") == 0 && l[4] == '-' && l[10] == 'T');  // no line is torn
    // Its own file is long gone: it goes on in the newest one.
    sleeper.write("sleeper", "again");
    const auto last = Log::tail(dir, 1, "sleeper");
    CHECK(last.size() == 1 && last[0].find(" sleeper again") != std::string::npos);
    CHECK(Log::tail(dir, 3).size() == 3);
}

static void test_what_a_program_prints_is_kept_even_when_it_crashes()
{
    TempDir t;
    ::setenv("SYNOS_LOG_DIR", (t.path + "/log").c_str(), 1);
    const pid_t p = ::fork();
    if (p == 0)
    {
        ::dup2(::open("/dev/null", O_WRONLY), 2);
        captureOutput("crasher");
        std::fprintf(stderr, "last words password=\"my secret\" done\nand no line end");
        ::abort();
    }
    int st = 0;
    ::waitpid(p, &st, 0);
    CHECK(WIFSIGNALED(st));
    std::vector<std::string> l;
    for (int i = 0; i < 300 && l.size() < 2; ++i) { l = Log::tail(t.path + "/log", 9, "crasher"); ::usleep(10000); }
    CHECK(l.size() == 2);
    if (l.size() == 2) CHECK(l[0].find("last words password=*** done") != std::string::npos && l[1].find("and no line end") != std::string::npos);
    ::unsetenv("SYNOS_LOG_DIR");
}

static void test_where_and_what_is_left_out()
{
    ::setenv("SYNOS_RUNTIME_DIR", "/tmp/x", 1);
    CHECK_EQ(Log::directory(), "");
    ::setenv("SYNOS_LOG_DIR", "/tmp/y", 1);
    CHECK_EQ(Log::directory(), "/tmp/y");
    ::unsetenv("SYNOS_RUNTIME_DIR");
    ::unsetenv("SYNOS_LOG_DIR");
    ::setenv("XDG_STATE_HOME", "/tmp/s", 1);
    CHECK_EQ(Log::directory(), "/tmp/s/synos/log");
    CHECK_EQ(maskSecrets("wifi connect ssid=\"a b\" password=\"q\\\" w\" hidden=true"), "wifi connect ssid=\"a b\" password=*** hidden=true");
    CHECK_EQ(maskSecrets("x password=abc"), "x password=***");
    CHECK_EQ(maskSecrets("x"), "x");
    // A refused line is told to every watcher: without the password.
    Service s({"rig", "1", ""});
    std::string seen;
    s.subscribe([&](const Event &e) { seen += formatRecord(e); });
    CHECK(!s.run("nonsense password=hunter2").ok);
    CHECK(seen.find("hunter2") == std::string::npos && seen.find("***") != std::string::npos);
}

static void test_a_storm_is_counted_not_written()
{
    TempDir t;
    ::setenv("SYNOS_LOG_DIR", t.path.c_str(), 1);
    openLog("me");
    CHECK(logging());
    for (int i = 0; i < 500; ++i) noteOften("level", "event level " + std::to_string(i));
    std::this_thread::sleep_for(std::chrono::milliseconds(1050));
    noteOften("level", "event level after");
    const auto l = Log::tail(t.path, 1000);
    CHECK(l.size() >= 12 && l.size() <= 22);
    CHECK(l.size() > 2 && l[l.size() - 2].find("more in that second") != std::string::npos);
    ::unsetenv("SYNOS_LOG_DIR");
}

int main()
{
    test_the_oldest_makes_room();
    test_several_programs_and_one_that_slept();
    test_what_a_program_prints_is_kept_even_when_it_crashes();
    test_where_and_what_is_left_out();
    test_a_storm_is_counted_not_written();
    std::printf("%d checks, %d failed\n", gChecks, gFailed);
    return gFailed != 0;
}
