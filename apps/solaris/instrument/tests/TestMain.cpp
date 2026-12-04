// The instruments' test executables: MiniTest's runner and the counting allocator their "nothing allocated while it
// plays" checks read (the DSP library's unittest/instrumentTests.cpp keeps its own for its own tests).
#include "MiniTest.h"
#include <atomic>
#include <cstdlib>
#include <new>

std::atomic<long> gAllocs{0};
std::atomic<bool> gCounting{false};
void *operator new(size_t n)
{
    if (gCounting.load(std::memory_order_relaxed)) gAllocs.fetch_add(1, std::memory_order_relaxed);
    if (void *p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void *p) noexcept { std::free(p); }
void operator delete(void *p, size_t) noexcept { std::free(p); }

int main() { return mini::runAll(); }
