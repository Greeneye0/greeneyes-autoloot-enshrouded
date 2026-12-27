#pragma once
// "Harvest Similar" (Inside Bases): a player harvests a plant in a base with their own hands, and the ripe ones like it within
// their radius are harvested too. The same with a tame animal they collect milk, eggs or wool from. What counts as like it, how their own harvest is told from Auto Loot's, and how long it
// goes on. No game code in here (tests/similar_test.cpp).
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace similar {

constexpr float kReach = 6;             // meters around the player: whatever they can press E for is well inside
constexpr uint64_t kHarvestMs = 6000;   // for the player's own harvest to be over; else they broke it off
constexpr uint64_t kWorkMs = 15000;     // then for the others: what is still there has no room in the backpack, or is out of reach
constexpr size_t kAtOnce = 4;           // different plants a player can have going

struct Kind {
    uint8_t guid[16] = {};            // its template
    bool wild = false;                // no stage of a planted crop: such plants have several looks, each a template of its own
    bool animal = false;              // one the player tamed and one they put down are different templates, too
    uint32_t loose = 0;               // the item itself, with a prompt (mushrooms)
    const uint32_t* yields = nullptr; // what it gives (growth_data.h)
    int count = 0;
};

// A planted crop is the same as its template: cattails, reeds and papyrus all give the same thing. Wild plants and animals go
// by what they give, but no bird brings in a plant.
inline bool Same(const Kind& a, const Kind& b)
{
    if (!memcmp(a.guid, b.guid, sizeof(a.guid))) return true;
    if (!a.wild || !b.wild || a.animal != b.animal || a.loose != b.loose) return false;
    return a.loose || (a.count && a.count == b.count && std::equal(a.yields, a.yields + a.count, b.yields));
}

// What stands near a player and which use of it the game accepted last, from one look to the next.
class Watch {
public:
    // True: another use of it was accepted since the last look, which had it too. The first look at a thing says nothing: its
    // last use may be long ago (a fruit tree). prompt: what it offers now; before: what it offered at the last look, since a
    // fruit tree says something else as soon as it is empty.
    bool See(uint32_t entity, uint32_t accepted, uint32_t prompt, uint32_t& before)
    {
        now_.push_back({entity, accepted, prompt});
        const auto it = std::lower_bound(was_.begin(), was_.end(), entity, [](const Seen& s, uint32_t e) { return s.entity < e; });
        if (it == was_.end() || it->entity != entity) return false;
        before = it->prompt;
        return accepted && it->accepted != accepted;
    }
    void Done() // with this look
    {
        std::sort(now_.begin(), now_.end(), [](const Seen& a, const Seen& b) { return a.entity < b.entity; });
        std::swap(was_, now_);
        now_.clear();
    }
    void Forget() { was_.clear(), now_.clear(); }

private:
    struct Seen { uint32_t entity, accepted, prompt; };
    std::vector<Seen> was_, now_;
};

struct Request {
    Kind kind;
    uint32_t first = 0;     // the one harvested by hand
    float at[3] = {};       // where the player stood: the radius goes around it, wherever they walk meanwhile
    uint64_t asked = 0, began = 0;
    bool taken = false;     // the first one is harvested; noted at once, since it may bear fruit again before the others are due
};

// Whether a plant harvested by hand is done with. Most are gone then, or about to be. A planted fruit tree (and any crop, with
// a mod that makes them grow back) stays, still offered, with "Regrowing..." for a prompt instead of one to harvest; an animal
// with the one for petting it.
inline bool Harvested(bool there, bool offered, bool aboutToGo, bool toHarvest) { return !there || !offered || aboutToGo || !toHarvest; }

enum class Step { Wait, Work, Drop };
// Until the first one is harvested nothing else is touched, and if it never is, nothing will be.
inline Step Next(Request& r, uint64_t now)
{
    if (!r.began && r.taken) r.began = now ? now : 1;
    if (!r.began) return now - r.asked > kHarvestMs ? Step::Drop : Step::Wait;
    return now - r.began > kWorkMs ? Step::Drop : Step::Work;
}

// The player harvested another one. The same plant again: from the new place on, and what is left at the old one is left.
inline void Add(std::vector<Request>& all, const Request& r)
{
    std::erase_if(all, [&](const Request& old) { return Same(old.kind, r.kind); });
    if (all.size() >= kAtOnce) all.erase(all.begin());
    all.push_back(r);
}

} // namespace similar
