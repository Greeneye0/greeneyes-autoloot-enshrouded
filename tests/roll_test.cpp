// cl /nologo /std:c++20 /EHsc /W4 tests\roll_test.cpp /Fe:build\roll_test.exe
#include <algorithm>
#include <cstdio>
#include <set>
#include <vector>
#include "../src/roll_rule.h"

using roll::At;
using roll::Look;

namespace {
int g_failed = 0, g_checks = 0;
void Check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) std::printf("FAIL %s\n", what), ++g_failed;
}

// A corpse as the game keeps it: some of it from the start, the rest rolled a tick after somebody searches it.
struct Corpse {
    std::vector<int> in, rolled;
    bool rolls = true, locked = false, accepted = false;
    int searches = 0;
    void Tick() {
        if (accepted && rolls && !locked) in.insert(in.end(), rolled.begin(), rolled.end()), locked = true;
    }
};
// What a player with these wishes takes, over enough ticks, as LootCorpses goes about it.
std::vector<int> Loot(Corpse& c, const std::set<int>& wants) {
    std::vector<int> bag;
    for (int tick = 0; tick < 20; ++tick, c.Tick()) {
        const bool filled = !c.in.empty();
        const bool wanted = std::any_of(c.in.begin(), c.in.end(), [&](int i) { return wants.count(i) != 0; });
        if (filled && At(true, wanted, c.rolls && !c.locked, c.accepted) != Look::GoOn) continue;
        if (!c.accepted) { c.accepted = true, ++c.searches; continue; }
        if (c.rolls && !c.locked) continue; // (half a second passes)
        for (int i : c.in) if (wants.count(i)) bag.push_back(i);
        std::erase_if(c.in, [&](int i) { return wants.count(i) != 0; });
    }
    return bag;
}
} // namespace

int main() {
    enum { cloth, bones, runes, leather };

    Check(At(false, false, true, false) == Look::GoOn, "nothing in it yet: searched, as always");
    Check(At(true, true, true, false) == Look::GoOn, "something wanted shows already");
    Check(At(true, true, false, true) == Look::GoOn, "or shows after the search");
    Check(At(true, false, true, false) == Look::GoOn, "only unwanted things show, but not all of it is there: searched");
    Check(At(true, false, true, true) == Look::Wait, "searched, the rest not made yet: neither left nor searched again");
    Check(At(true, false, false, true) == Look::Leave, "all of it known and unwanted: left");
    Check(At(true, false, false, false) == Look::Leave, "a container the game rolls nothing for: left, not even searched");

    // sneh0nja's report: torn cloth at its limit in the first slot, runes to the right of it.
    Corpse fell{{cloth}, {runes, leather}};
    Check(Loot(fell, {runes, leather}) == std::vector<int>{runes, leather}, "what lies behind torn cloth at its limit is taken");
    Check(fell.in == std::vector<int>{cloth}, "the cloth stays");
    Check(fell.searches == 1, "one search");

    Corpse nothing{{cloth}, {bones}};
    Check(Loot(nothing, {runes}).empty() && nothing.in.size() == 2 && nothing.searches == 1, "nothing wanted turns up: searched once, all of it stays");
    Corpse fixed{{cloth}, {}, false};
    Check(Loot(fixed, {runes}).empty() && fixed.searches == 0, "no roll to come: not touched");
    Corpse whole{{cloth}, {runes}};
    Check(Loot(whole, {cloth, runes}) == std::vector<int>{cloth, runes}, "all of it wanted: all of it taken, the rolled loot too");

    std::printf("roll: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
