#ifndef SWORDFISH_TEST_DEADLINE_H
#define SWORDFISH_TEST_DEADLINE_H

#include <chrono>
#include <cstdio>
#include <cstdlib>

inline int testTimeoutScale()
{
    const char* scale = std::getenv("SWORDFISH_TEST_TIMEOUT_SCALE");
    return scale ? std::atoi(scale) : 1;
}

class TestDeadline
{
    using Clock = std::chrono::steady_clock;
    Clock::time_point end;

public:
    explicit TestDeadline(int milliseconds) :
        end(Clock::now() + std::chrono::milliseconds(milliseconds) * testTimeoutScale()) {}

    bool expired() const { return Clock::now() >= end; }

    void check(const char* waitingFor) const
    {
        if (!expired()) return;
        std::fprintf(stderr, "Timed out waiting for %s\n", waitingFor);
        std::abort();
    }
};

#endif
