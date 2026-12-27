// "Harvest Similar" (similar_rule.h): what counts as the same plant, over every template that can be gathered; how a player's
// own harvest is noticed; and how long it goes on.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <set>
#include <string>
#include "../src/growth_data.h"
#include "../src/similar_rule.h"
#include "crops_data.h"

using namespace similar;
static int g_run, g_failed;
static void Check(bool ok, const std::string& what)
{
    ++g_run;
    if (!ok) ++g_failed, printf("FAILED: %s\n", what.c_str());
}

static Kind Of(const GatherTemplate& t)
{
    Kind k;
    memcpy(k.guid, t.guid, 16);
    k.wild = t.stage == 0, k.yields = kGatherYields + t.first, k.count = t.yields;
    return k;
}
static const GatherTemplate* Named(const char* name) // a stage of a planted crop
{
    for (const auto& r : kPlantStages)
        if (!strcmp(r.name, name))
            for (const auto& t : kGatherTemplates)
                if (!memcmp(t.guid, r.guid, 16)) return &t;
    return nullptr;
}

int main()
{
    { // planted crops: each only like itself
        int ripe = 0, others = 0;
        for (const auto& a : kGatherTemplates) {
            if (a.stage != 2) continue;
            ++ripe;
            Check(Same(Of(a), Of(a)), "a crop is like itself");
            for (const auto& b : kGatherTemplates)
                if (&a != &b && Same(Of(a), Of(b))) ++others;
        }
        Check(ripe > 40 && others == 0, "no crop is like another plant, wild or planted: " + std::to_string(others));
        const auto *cattail = Named("Scatter_Loot_Grassland_Cattails_01_b"), *reed = Named("Scatter_Loot_Grassland_Reed_01_d");
        Check(cattail && reed && cattail->first == reed->first && !Same(Of(*cattail), Of(*reed)), "cattails and reeds give the same, and are not the same");
        const auto *corn = Named("T1_Plant_Growth_Corn_2_harvest"), *flax = Named("T3_Plant_Growth_Flax_Seedling_2_harvest");
        Check(corn && flax && !Same(Of(*corn), Of(*flax)), "corn is no flax");
    }
    { // wild ones
        const uint32_t twigs[] = {1, 2}, fiber[] = {2, 1}, one[] = {1};
        auto wild = [](uint8_t id, const uint32_t* yields, int n, uint32_t loose = 0) {
            Kind k;
            k.guid[0] = id, k.wild = true, k.yields = yields, k.count = n, k.loose = loose;
            return k;
        };
        Check(Same(wild(1, twigs, 2), wild(2, twigs, 2)), "two looks of a bush");
        Check(!Same(wild(1, twigs, 2), wild(2, fiber, 2)) && !Same(wild(1, twigs, 2), wild(2, one, 1)), "it gives something else");
        Check(!Same(wild(1, nullptr, 0), wild(2, nullptr, 0)) && Same(wild(1, nullptr, 0), wild(1, nullptr, 0)), "of unknown ones, only the very same");
        Check(Same(wild(1, nullptr, 0, 9), wild(2, nullptr, 0, 9)) && !Same(wild(1, nullptr, 0, 9), wild(2, nullptr, 0, 8)) && !Same(wild(1, one, 1, 1), wild(2, one, 1)), "mushrooms by the item");
        auto animal = [&](uint8_t id, const uint32_t* yields) {
            Kind k = wild(id, yields, 1);
            k.animal = true;
            return k;
        };
        const uint32_t milk[] = {7}, eggs[] = {8}, feathers[] = {9};
        Check(Same(animal(1, milk), animal(2, milk)), "a goat tamed out there and one put down in the base");
        Check(!Same(animal(1, milk), animal(3, eggs)), "a goat brings in no turkey");
        Check(!Same(animal(4, feathers), wild(5, feathers, 1)) && !Same(wild(5, feathers, 1), animal(4, feathers)), "a bird no feathers that lie about, nor the other way round");
        Kind planted = wild(3, twigs, 2);
        planted.wild = false;
        Check(!Same(planted, wild(1, twigs, 2)) && !Same(wild(1, twigs, 2), planted), "a planted shrub brings in no wild bush, nor the other way round");
    }
    { // whose harvest
        Watch w;
        auto look = [&](std::initializer_list<std::pair<uint32_t, uint32_t>> things) {
            std::set<uint32_t> news;
            uint32_t before = 0;
            for (const auto& [entity, accepted] : things)
                if (w.See(entity, accepted, 1, before)) news.insert(entity);
            w.Done();
            return news;
        };
        Check(look({{30, 0}, {10, 7}, {20, 0}}).empty(), "the first look says nothing, not even of one used long ago");
        Check(look({{10, 7}, {20, 0}, {30, 0}}).empty(), "nothing happened");
        Check(look({{20, 1}, {30, 0}, {10, 7}}) == std::set<uint32_t>{20}, "one was used");
        Check(look({{20, 1}, {30, 0}, {10, 7}}).empty(), "said once");
        Check(look({{10, 8}, {20, 1}}) == std::set<uint32_t>{10}, "a fruit tree again");
        Check(look({{10, 8}, {30, 5}}).empty(), "one that was out of sight comes back used");
        Check(look({{30, 0}}).empty() && look({{30, 6}}) == std::set<uint32_t>{30}, "a new thing with the old number");
        w.Forget();
        Check(look({{30, 9}}).empty(), "after a break");
        uint32_t before = 0;
        Check(w.See(30, 10, 2, before) && before == 1, "a tree that is empty in the same moment: what it offered before");
        w.Done();
        Check(!w.See(40, 1, 5, before = 0) && before == 0, "nothing is known of a new one");
    }
    { // how long
        Request r;
        r.asked = 1000;
        Check(Next(r, 1100) == Step::Wait && !r.began, "their own first");
        Check(Next(r, 1000 + kHarvestMs) == Step::Wait && Next(r, 1001 + kHarvestMs) == Step::Drop, "broken off: nothing else is touched");
        r.taken = true;
        Check(Next(r, 3000) == Step::Work && Next(r, 3000 + kWorkMs) == Step::Work && Next(r, 3001 + kWorkMs) == Step::Drop, "then the others, for a while");
        Request late;
        late.asked = 1000, late.taken = true;
        Check(Next(late, 60000) == Step::Work, "a window was open meanwhile");
    }
    { // when their own is harvested (there, offered, about to go, with something to harvest)
        Check(!Harvested(true, true, false, true), "it stands there as before");
        Check(Harvested(false, false, false, false) && Harvested(true, false, false, true) && Harvested(true, true, true, true), "a crop: gone, no longer offered, or about to go");
        Check(Harvested(true, true, false, false), "a fruit tree stays, still offered, and says Regrowing; an animal can be petted again");
    }
    { // several
        std::vector<Request> all;
        auto of = [](uint8_t id, uint32_t first) {
            Request r;
            r.kind.guid[0] = id, r.first = first;
            return r;
        };
        for (uint8_t i = 1; i <= 4; ++i) Add(all, of(i, i));
        Check(all.size() == 4, "four plants");
        Add(all, of(2, 22));
        Check(all.size() == 4 && all.back().first == 22 && std::count_if(all.begin(), all.end(), [](const Request& r) { return r.kind.guid[0] == 2; }) == 1, "the same again: from there on");
        Add(all, of(5, 5));
        Check(all.size() == kAtOnce && all.front().first == 3 && all.back().first == 5, "a fifth: the oldest goes");
    }
    printf("similar: %d checks, %d failed\n", g_run, g_failed);
    return g_failed != 0;
}
