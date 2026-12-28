/* synos-audio tests — plain asserts, as in the rest of the suite. */
#pragma once
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <unistd.h>

static int gFailed = 0, gChecks = 0;
#define CHECK(cond) do { ++gChecks; if (!(cond)) { ++gFailed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { ++gChecks; const std::string x_ = (a), y_ = (b); if (x_ != y_) { ++gFailed; \
    std::printf("FAIL %s:%d  %s\n  got  '%s'\n  want '%s'\n", __FILE__, __LINE__, #a, x_.c_str(), y_.c_str()); } } while (0)

inline int finish()
{
    std::printf("%d checks, %d failed\n", gChecks, gFailed);
    return gFailed ? 1 : 0;
}

/** A private place for files, gone at the end. */
struct TempDir
{
    std::string path;
    TempDir()
    {
        char a[] = "/dev/shm/synos-audio-XXXXXX", b[] = "/tmp/synos-audio-XXXXXX";
        const char *p = ::mkdtemp(a);
        if (!p) p = ::mkdtemp(b);
        if (!p) { std::perror("mkdtemp"); std::exit(1); }
        path = p;
    }
    ~TempDir() { std::error_code ignored; std::filesystem::remove_all(path, ignored); }
};
