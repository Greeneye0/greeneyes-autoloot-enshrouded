// Offline tests of src/left_rule.h: when a player is told that something was left. Run tests\run.bat.
#include <cstdio>
#include "../src/left_rule.h"

using namespace left;
using filters::Player;
using filters::Rule;

static int g_run = 0, g_failed = 0;
static void Check(bool ok, const char* what)
{
    ++g_run;
    if (!ok) ++g_failed, std::printf("FAILED: %s\n", what);
}

int main()
{
    constexpr uint32_t kScraps = 132545371;
    constexpr int kMaterials = 9;
    Left l;
    {
        Player p;
        Check(!News(p, kScraps, kMaterials, false, 999, 1000, l), "below the limit it is taken");
        Check(News(p, kScraps, kMaterials, false, 1283, 1000, l) && l.item == kScraps && l.have == 1283 && l.limit == 1000, "at the usual limit");
        Check(!News(p, kScraps, kMaterials, true, 1283, 1000, l), "currency has no limit");
        Check(!News(p, 0, kMaterials, false, 1283, 1000, l), "an item that is not known");
        p.items[kScraps].limit = 2000;
        Check(!News(p, kScraps, kMaterials, false, 1283, 1000, l), "a higher limit of its own");
        p.items[kScraps].limit = filters::kNoLimit;
        Check(!News(p, kScraps, kMaterials, false, 1283, 1000, l), "no limit");
        p.items[kScraps].limit = 5;
        Check(News(p, kScraps, kMaterials, false, 1283, 1000, l) && l.limit == 5, "a lower limit of its own");
        p.items[kScraps].rule = Rule::Leave;
        Check(!News(p, kScraps, kMaterials, false, 1283, 1000, l), "left on purpose: no news");
    }
    {
        Player p;
        p.others = Rule::Leave;
        Check(News(p, kScraps, kMaterials, false, 0, 1000, l) && !l.item, "only an empty list");
        p.items[1].rule = Rule::Take;
        Check(!News(p, kScraps, kMaterials, false, 0, 1000, l), "not on the list: on purpose");
        p.categories[kMaterials] = Rule::Take;
        Check(News(p, kScraps, kMaterials, false, 1000, 1000, l) && l.item == kScraps, "its category is on the list, at the limit");
    }
    {
        Told told;
        const Left scraps{kScraps, 1283, 1000}, more{kScraps, 2001, 2000}, empty{};
        Check(told.Due(1, scraps, 1000), "the first time");
        Check(!told.Due(1, scraps, 2000) && !told.Due(1, scraps, 1000 + kAgainMs - 1), "not again soon");
        Check(told.Due(2, scraps, 2000), "another player");
        Check(told.Due(1, more, 2000), "another limit");
        Check(told.Due(1, empty, 2000) && !told.Due(1, empty, 3000), "the empty list");
        Check(told.Due(1, scraps, 1000 + kAgainMs), "again later");
        const Left chest{0, 0, 0, 77, Find::Unique}, other{0, 0, 0, 78, Find::Quest};
        Check(told.Due(1, chest, 2000) && !told.Due(1, chest, 3000) && told.Due(1, other, 3000) && told.Due(2, chest, 3000), "each chest once, to each player");
        for (uint32_t i = 1; i < 5000; ++i) told.Due(3, {i, 1, 1}, 5000 + kAgainMs);
        Check(!told.Due(3, {4999, 1, 1}, 5000 + kAgainMs), "many items");
    }
    {
        const Left two[] = {{kScraps, 1283, 1000}, {0, 0, 0}};
        std::vector<Left> back;
        Check(Read(Line(two, 2), back) && back.size() == 2 && back[0].item == kScraps && back[0].have == 1283 && back[0].limit == 1000 && !back[1].item, "there and back");
        back.clear();
        Check(Read("[Auto Loot] left x:1:2 5 7:8 9:1:2 10:-1:2 ", back) && back.size() == 1 && back[0].item == 9, "what cannot be read is left out");
        const Left mixed[] = {{0, 0, 0, 4294963201u, Find::Quest}, {kScraps, 1283, 1000}, {0, 0, 0, 77, Find::Unique}};
        back.clear();
        Check(Line(mixed, 3) == "[Auto Loot] left chest:4294963201:2 132545371:1283:1000 chest:77:1", "a chest's line, which 1.3.0 skips");
        Check(Read(Line(mixed, 3), back) && back.size() == 3 && back[0].chest == 4294963201u && back[0].find == Find::Quest && !back[0].item &&
                  back[1].item == kScraps && !back[1].chest && back[1].find == Find::None && back[2].chest == 77 && back[2].find == Find::Unique, "chests there and back");
        back.clear();
        Check(Read("[Auto Loot] left chest:0:1 chest:5:0 chest:5:3 chest:x:1 chest:5 chest", back) && back.empty(), "chests that cannot be read");
        Check(!Read("[Auto Loot] salvaged 1:2:3", back) && !Read("[Auto Loot] left", back) && !Read("", back), "other lines");
    }
    std::printf("%d checks, %d failed\n", g_run, g_failed);
    return g_failed != 0;
}
