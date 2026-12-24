#pragma once
// A loose item the game's own pickup pass leaves lying: that pass wants a line of sight, so a drop
// under a bench or behind a wall stays, with its Loot prompt showing. An item counts as stuck once
// it has stayed within reach for this long. No locks and no game code here (tests/stuck_pickups_test.cpp).
#include <cstddef>
#include <cstdint>

namespace arealoot {

class StuckPickups {
public:
    static constexpr uint64_t kStuckAfterMs = 1000; // the game's pass takes everything in sight long before this
    static constexpr uint64_t kForgetAfterMs = 2000; // out of reach this long: the wait starts over

    // Call for each item in reach, each pass. True once it has stayed that long.
    bool Seen(uint32_t entity, uint64_t now) {
        Entry* oldest = &entries_[0];
        for (Entry& e : entries_) {
            if (e.entity == entity) {
                if (now - e.last >= kForgetAfterMs) e.first = now;
                e.last = now;
                return now - e.first >= kStuckAfterMs;
            }
            if (e.last < oldest->last) oldest = &e;
        }
        *oldest = {entity, now, now};
        return false;
    }

private:
    struct Entry {
        uint32_t entity = 0;
        uint64_t first = 0, last = 0;
    };
    Entry entries_[128]{};
};

} // namespace arealoot
