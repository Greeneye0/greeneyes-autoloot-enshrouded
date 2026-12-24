// What is smashed and what is left standing (break_rule.h), and the list of what can be (breakables.h).
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>
#include "../src/break_rule.h"
#include "../src/breakables.h"
#include "../src/stock.h"

using namespace breaking;
static int g_run, g_failed;
static void Check(bool ok, const char* what)
{
    ++g_run;
    if (!ok) ++g_failed, printf("FAILED: %s\n", what);
}
static bool Near(float a, float b) { return std::fabs(a - b) < 0.02f; }

static const float kUp[4] = {0, 0, 0, 1}, kOne[3] = {1, 1, 1};
static Thing At(float x, float y, float z, bool wanted = true, float size = 1) // a crate, size x size x size
{
    const int16_t h = static_cast<int16_t>(size * 50), lo[3] = {static_cast<int16_t>(-h), 0, static_cast<int16_t>(-h)}, hi[3] = {h, static_cast<int16_t>(2 * h), h};
    const float at[3] = {x, y, z};
    Thing t{Stands(lo, hi, at, kUp, kOne), {x, y, z}, wanted, false};
    return t;
}
static std::string Held(std::vector<Thing> things, const std::vector<float>& offers = {})
{
    Settle(things.data(), static_cast<int>(things.size()), offers.data(), static_cast<int>(offers.size() / 3));
    std::string s;
    for (const Thing& t : things) s += t.holds ? 'x' : '-';
    return s;
}

int main()
{
    { // the box around an object
        const int16_t lo[3] = {-50, 0, -10}, hi[3] = {50, 200, 10};
        const float at[3] = {100, 20, -30}, quarter[4] = {0, 0.70710678f, 0, 0.70710678f}, twice[3] = {2, 1, 1};
        Box b = Stands(lo, hi, at, kUp, kOne);
        Check(Near(b.lo[0], 99.5f) && Near(b.hi[0], 100.5f) && Near(b.lo[1], 20) && Near(b.hi[1], 22) && Near(b.lo[2], -30.1f) && Near(b.hi[2], -29.9f), "as it is");
        b = Stands(lo, hi, at, quarter, kOne);
        Check(Near(b.lo[0], 99.9f) && Near(b.hi[0], 100.1f) && Near(b.lo[2], -30.5f) && Near(b.hi[2], -29.5f), "turned by a quarter");
        b = Stands(lo, hi, at, quarter, twice);
        Check(Near(b.lo[0], 99.9f) && Near(b.lo[2], -31) && Near(b.hi[2], -29) && Near(b.hi[1], 22), "scaled, then turned");
        const float lying[4] = {0.70710678f, 0, 0, 0.70710678f};
        b = Stands(lo, hi, at, lying, kOne);
        Check(Near(b.lo[1], 19.9f) && Near(b.hi[1], 20.1f) && Near(b.lo[2], -30) && Near(b.hi[2], -28), "lying on its side");
    }
    { // what stands on what
        Check(Held({At(0, 0, 0)}) == "-", "a crate alone");
        Check(Held({At(0, 0, 0)}, {0, 1, 0}) == "x", "a chest on it");
        Check(Held({At(0, 0, 0)}, {0.2f, 0.4f, 0.1f}) == "x", "something to take inside it, as on a shelf");
        Check(Held({At(0, 0, 0)}, {1.2f, 0, 0}) == "-", "a chest beside it");
        Check(Held({At(0, 0, 0)}, {0, 2.5f, 0}) == "-", "a chest on the floor above");
        Check(Held({At(0, 0, 0), At(0.1f, 1, 0)}) == "x-", "two crates: the upper one first");
        Check(Held({At(0, 0, 0), At(0, 1, 0), At(0, 2, 0)}) == "xx-", "three crates");
        Check(Held({At(0, 0, 0), At(0, 1, 0), At(0, 2, 0)}, {0, 3, 0}) == "xxx", "with a chest on top all three stay");
        Check(Held({At(0, 0, 0), At(0, 1, 0, false)}) == "--", "one that gives nothing wanted holds nothing back");
        Check(Held({At(0, 0, 0), At(0, 1, 0, false)}, {0, 2, 0}) == "xx", "but it does with a chest on it");
        Check(Held({At(0, 0, 0), At(1, 0, 0), At(0, 0, 1)}) == "---", "crates side by side don't wait for each other");
        Check(Held({At(0, 0, 0), At(0, 0.05f, 0)}) == "--", "nor two in the same place");
        Check(Held({At(5000, 300, -7000)}, {5000, 301, -7000}) == "x", "far out in the world");
    }
    { // bases
        stock::Keep keep;
        stock::Bases::Zone zone{{-20, 0, -20}, {20, 40, 20}};
        const float in[3] = {5, 5, 5}, edge[3] = {21.5f, 5, 0}, out[3] = {23, 5, 0}, below[3] = {0, -3, 0};
        keep.zones = {zone};
        Check(keep.Near(in, kFromBase) && keep.Near(edge, kFromBase) && !keep.Near(out, kFromBase) && !keep.Near(below, kFromBase), "in a base and two meters around it");
        keep.zones[0].abandoned = true;
        Check(keep.Near(in, kFromBase), "an abandoned base too");
        stock::Bases bases;
        bases.zones = {zone};
        Check(bases.Inside(5, 5, 5) && !bases.Inside(23, 5, 0), "inside, for the looting");
        bases.zones[0].abandoned = true;
        Check(!bases.Inside(5, 5, 5), "an abandoned base is no base for the looting");
    }
    { // the list
        bool sorted = true, gives = true, boxes = true, sounds = true;
        for (size_t i = 0; i < std::size(kBreakables); ++i) {
            const Breakable& b = kBreakables[i];
            if (i) sorted &= memcmp(kBreakables[i - 1].guid, b.guid, 16) < 0;
            gives &= b.luck || b.material;
            sounds &= b.sound != 0;
            for (int a = 0; a < 3; ++a) boxes &= b.lo[a] < b.hi[a] && b.lo[a] > -700 && b.hi[a] < 700;
        }
        Check(sorted, "sorted, none twice");
        Check(gives, "each of them gives something");
        Check(boxes, "each has a box");
        Check(sounds, "each has a sound");
    }
    printf("break: %d checks, %d failed\n", g_run, g_failed);
    return g_failed != 0;
}
