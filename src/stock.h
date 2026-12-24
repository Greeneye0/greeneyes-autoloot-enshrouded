#pragma once
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

// What players already have: their own bags, and the storage of every base in the world. Host side only.
namespace stock {

using Counts = std::unordered_map<uint32_t, uint32_t>;

struct Bag {
    Counts items;
    uint32_t sum = 0; // changes with the contents
};

// The bags of a player (their entity id), at most a few tenths of a second old. Worn gear is not counted.
std::shared_ptr<const Bag> BagOf(uint64_t* ctx, uint32_t player, uint64_t account);
// The same player's bags as last read, by account (for a question that comes outside the looting); may be null.
std::shared_ptr<const Bag> LastBag(uint64_t account);
// The player's window asks what they have: for the next 15 s their bags are read although auto loot waits for them.
void Ask(uint64_t account);
bool Asked(uint64_t account);

// One slice of the walk over the world that adds up all bases' storage and finds the bases (call on every pass of the
// loot system in a world this process runs).
void Step(uint64_t* ctx);
// Its first walk over this world is still on its way: what the bases hold is not known yet, so nothing can be said about
// a limit. For 20 s at most; false where there is no counting.
bool Counting(const void* world);

struct Bases {
    struct Zone {
        float lo[3], hi[3];
        bool abandoned = false; // its altar is still there, but it no longer is anybody's base
    };
    Counts items;           // in all storage chests
    std::vector<Zone> zones; // the building zones
    uint32_t chests = 0;
    uint32_t InStorage(uint32_t item) const
    {
        auto it = items.find(item);
        return it == items.end() ? 0 : it->second;
    }
    bool Inside(float x, float y, float z) const
    {
        for (const Zone& b : zones)
            if (!b.abandoned && x >= b.lo[0] && x <= b.hi[0] && y >= b.lo[1] && y <= b.hi[1] && z >= b.lo[2] && z <= b.hi[2]) return true;
        return false;
    }
};

// Where nothing may be broken: every building zone there is or was since the world was loaded, in either of a host's two
// worlds. Abandoned ones count, and so does one whose altar was taken away a moment ago: what stands there may be somebody's.
struct Keep {
    bool known = false; // the zones have been looked for often enough to be sure of them; until then nothing may be broken
    std::vector<Bases::Zone> zones;
    bool Near(const float at[3], float margin) const
    {
        for (const Bases::Zone& b : zones) {
            bool in = true;
            for (int i = 0; i < 3 && in; ++i) in = at[i] >= b.lo[i] - margin && at[i] <= b.hi[i] + margin;
            if (in) return true;
        }
        return false;
    }
};
Keep KeepOut(const void* world);
// The last finished walk; null until the first one is done.
std::shared_ptr<const Bases> AllBases();

} // namespace stock
