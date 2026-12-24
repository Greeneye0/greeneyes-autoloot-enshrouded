#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// Which barrels, crates and furniture are broken for a player. What can be broken at all is breakables.h's list; this is what
// has to hold where one stands. Nothing here touches the game (tests/break_test.cpp).
namespace breaking {

struct Box {
    float lo[3], hi[3];
    bool Around(const float p[3], float side, float below, float above) const
    {
        return p[0] >= lo[0] - side && p[0] <= hi[0] + side && p[2] >= lo[2] - side && p[2] <= hi[2] + side && p[1] >= lo[1] - below && p[1] <= hi[1] + above;
    }
};

// The box around an object as it stands in the world: its own box (centimeters), scaled, turned (x, y, z, w) and moved.
inline Box Stands(const int16_t lo[3], const int16_t hi[3], const float at[3], const float turn[4], const float scale[3])
{
    const float x = turn[0], y = turn[1], z = turn[2], w = turn[3];
    const float m[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
                           {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
                           {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};
    Box box{};
    for (int a = 0; a < 3; ++a) {
        float middle = at[a], half = 0;
        for (int b = 0; b < 3; ++b) {
            middle += m[a][b] * (lo[b] + hi[b]) * 0.005f * scale[b];
            half += std::fabs(m[a][b] * (hi[b] - lo[b]) * 0.005f * scale[b]);
        }
        box.lo[a] = middle - half, box.hi[a] = middle + half;
    }
    return box;
}

struct Thing {
    Box box;
    float at[3];
    bool wanted; // it gives something this player's auto loot picks up
    bool holds;  // something that must not fall or vanish with it stands on it
};

// Breaking what something stands on drops it, or takes it away with it (AttachToSurface): a chest, a page to read, a plant in
// a pot. So whatever offers something to do holds back what it stands on.
inline bool Carries(const Box& box, const float p[3]) { return box.Around(p, 0.15f, 0.1f, 0.6f); }

// offers: the places of everything with a prompt, 3 numbers each.
inline void Settle(Thing* things, int n, const float* offers, int offerCount)
{
    for (int i = 0; i < n; ++i) {
        things[i].holds = false;
        for (int k = 0; k < offerCount && !things[i].holds; ++k) things[i].holds = Carries(things[i].box, offers + k * 3);
    }
    // From the top down: a jar on a shelf goes first (its own loot would be lost with the shelf), and a crate under a crate
    // with a chest on it stays with them.
    for (bool changed = true; changed;) {
        changed = false;
        for (int i = 0; i < n; ++i)
            for (int k = 0; k < n && !things[i].holds; ++k)
                if (k != i && (things[k].wanted || things[k].holds) && things[k].at[1] > things[i].at[1] + 0.1f && Carries(things[i].box, things[k].at))
                    things[i].holds = changed = true;
    }
}

// Players' own furniture is made of the same objects as the world's. It stands inside a base's building zone, and nothing in
// or near one is ever broken, whatever "Inside Bases" says.
constexpr float kFromBase = 2.0f; // meters

} // namespace breaking
