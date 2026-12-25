// The generated list of one-of-a-kind finds (finds.h): in order, for the binary search, and with those players know.
#include <algorithm>
#include <cstdio>
#include <iterator>
#include "../src/finds.h"

int main()
{
    int failed = 0, checks = 0;
    const auto check = [&](bool ok, const char* what) { ++checks; if (!ok) ++failed, printf("FAILED: %s\n", what); };
    const auto listed = [](uint32_t id) { return std::binary_search(std::begin(kFinds), std::end(kFinds), id); };
    check(std::is_sorted(std::begin(kFinds), std::end(kFinds)), "sorted");
    check(std::adjacent_find(std::begin(kFinds), std::end(kFinds)) == std::end(kFinds), "each once");
    check(kFinds[0] != 0 && std::size(kFinds) > 200 && std::size(kFinds) < 1000, "about as many as counted in the game's data");
    check(listed(0x0a8a2ce3u) && listed(0x11b4c0a2u) && !listed(0) && !listed(0xffffffffu), "a fossil, a unique staff, and nothing else");
    for (uint32_t id : kFinds) check(listed(id), "found by the search");
    check(!listed(0x4b42aa8fu) && !listed(0x996deddeu) && !listed(0xc08a0f67u), "plain rings and rags are no finds, wherever they lie");
    // never salvaged
    const auto unique = [](uint32_t item) { return std::binary_search(std::begin(kUnique), std::end(kUnique), item); };
    check(std::is_sorted(std::begin(kUnique), std::end(kUnique)) && std::adjacent_find(std::begin(kUnique), std::end(kUnique)) == std::end(kUnique), "items sorted, each once");
    check(kUnique[0] != 0 && std::size(kUnique) > 250 && std::size(kUnique) < 1000, "about as many items as counted");
    check(unique(2269196323u) && unique(3357517884u) && unique(2396593895u) && unique(248650235u), "Golden War Hero Axe, Ghost Glider, Fenrig's Axe, Vorgoth's Soulbound Chest");
    check(!unique(1260813781u) && !unique(3243054964u) && !unique(1806390848u) && !unique(3026017602u) && !unique(2770415595u), "plain rings, rags, a Scavenger's axe, a plain sword");
    check(!unique(3521922296u) && !unique(1960005749u) && !unique(243404904u) && !unique(0), "what was salvaged in play: a hammer, a Ranger's legs, a Ring of Mana");
    printf("finds: %d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
