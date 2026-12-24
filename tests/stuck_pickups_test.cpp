// cl /nologo /std:c++20 /EHsc /W4 tests\stuck_pickups_test.cpp /Fe:build\stuck_pickups_test.exe
#include <cstdio>
#include "../src/stuck_pickups.h"

using arealoot::StuckPickups;

namespace {
int g_failed = 0;
void Check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_failed;
}
} // namespace

int main() {
    {
        StuckPickups s;
        Check(!s.Seen(7, 1000), "a new item isn't stuck");
        Check(!s.Seen(7, 1999), "nor just before the wait is over");
        Check(s.Seen(7, 2000), "it is once the wait is over");
        Check(s.Seen(7, 2016), "and stays stuck");
    }
    {
        // Walking away and back starts the wait over, so a passing visit doesn't take it.
        StuckPickups s;
        s.Seen(7, 1000);
        s.Seen(7, 1500);
        Check(!s.Seen(7, 3500), "back after the forget time: the wait starts over");
        Check(!s.Seen(7, 4400), "still waiting");
        Check(s.Seen(7, 4500), "then stuck");
    }
    {
        // A short gap is the same visit.
        StuckPickups s;
        s.Seen(7, 1000);
        Check(s.Seen(7, 2900), "a gap under the forget time keeps the wait");
    }
    {
        // Items don't share a wait.
        StuckPickups s;
        s.Seen(7, 1000);
        Check(!s.Seen(8, 2000), "another item waits on its own");
        Check(s.Seen(7, 2000), "the first is unaffected");
    }
    {
        // A full table replaces the item seen longest ago, and never reports it stuck by mistake.
        StuckPickups s;
        for (uint32_t e = 1; e <= 128; ++e) s.Seen(e, 1000 + e);
        s.Seen(1000, 5000);
        Check(!s.Seen(1, 5001), "a replaced item starts over");
        Check(s.Seen(1000, 6000), "the newcomer got a slot");
    }
    {
        // Entity 0 and tick 0 aren't special.
        StuckPickups s;
        Check(!s.Seen(9, 0), "first seen at tick 0");
        Check(s.Seen(9, 1000), "still counted");
    }
    if (g_failed) std::printf("%d failed\n", g_failed);
    else std::printf("Stuck pickup tests passed\n");
    return g_failed ? 1 : 0;
}
