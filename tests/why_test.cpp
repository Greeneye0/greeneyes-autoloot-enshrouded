// Offline tests of src/why_rule.h: what the loot window says about an item auto loot left. Run tests\run.bat.
#include <cstdio>
#include <random>
#include "../src/why_rule.h"

using namespace why;
using filters::Looting;
using filters::Piece;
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
    constexpr uint32_t kCloth = 722268629;
    constexpr int kMaterials = 9;
    const auto item = [&](const Player& p, int64_t have, int kind = 9, Piece piece = {}, bool currency = false) { return OfItem(p, kCloth, kind, currency, have, 1000, piece); };
    {
        Player p;
        Check(item(p, 999).reason == Reason::Taken, "below the limit nothing keeps it");
        const Said s = item(p, 2673);
        Check(s.item == kCloth && s.reason == Reason::Limit && s.a == 2673 && s.b == 1000, "at the usual limit");
        Check(item(p, 2673, kMaterials, {}, true).reason == Reason::Taken, "currency has no limit");
        p.items[kCloth].limit = 5;
        Check(item(p, 5).b == 5, "a limit of its own");
        p.categories[kMaterials] = Rule::Leave;
        Check(item(p, 0).reason == Reason::SkippedKind && item(p, 0).a == kMaterials, "its category is on the list");
        p.items[kCloth].rule = Rule::Take;
        Check(item(p, 0).reason == Reason::Taken, "but the item itself is wanted");
        p.items[kCloth].rule = Rule::Leave;
        Check(item(p, 2673).reason == Reason::Skipped, "on the list, whatever the limit");
    }
    {
        Player p;
        p.others = Rule::Leave;
        Check(item(p, 0).reason == Reason::NotListed, "only the list, and it is empty");
        p.items[1].rule = Rule::Take;
        Check(item(p, 0).reason == Reason::NotListed, "only the list, with something else on it");
    }
    {
        Player p;
        p.gearLevel = 20;
        const Said s = item(p, 0, filters::kWeapons, {12, 1, true});
        Check(s.reason == Reason::Gear && s.a == 12 && s.b == 20, "gear that is too low");
        p.salvage.on = true, p.salvage.level = 15;
        Check(item(p, 0, filters::kWeapons, {12, 1, true}).reason == Reason::Taken, "unless it is to be salvaged");
    }
    { // never another answer than the looting itself
        std::mt19937 random(1);
        const auto pick = [&](int n) { return static_cast<int>(random() % n); };
        bool same = true;
        for (int i = 0; i < 200000; ++i) {
            Player p;
            const int kinds[] = {kMaterials, filters::kWeapons, filters::kMoney};
            const int kind = kinds[pick(3)];
            p.others = static_cast<Rule>(pick(3));
            if (pick(2)) p.items[kCloth].rule = static_cast<Rule>(pick(3));
            if (pick(3) == 0) p.items[kCloth].limit = pick(4) * 5;
            if (pick(2)) p.categories[kind] = static_cast<Rule>(pick(3));
            if (pick(3) == 0) p.limit = pick(4) * 5;
            p.gearLevel = pick(3) * 10;
            p.salvage = {pick(2) == 0, pick(5), pick(3) * 10};
            const Piece piece{pick(4) * 10, pick(6) - 1, pick(2) == 0};
            const int64_t have = pick(20);
            const bool money = kind == filters::kMoney, takes = filters::Takes(p, kCloth, kind, money, have, 10) && !filters::LeavesGear(p, kind, piece);
            same &= (OfItem(p, kCloth, kind, money, have, 10, piece).reason == Reason::Taken) == takes;
        }
        Check(same, "'nothing keeps it' exactly when it is taken");
    }
    {
        Looting how;
        Place p;
        p.corpse = true;
        Check(OfPlace(p, how) == Reason::None, "a corpse");
        p.boss = p.inBase = p.halls = true;
        p.find = left::Find::Quest;
        Check(OfPlace(p, how) == Reason::None, "all on: neither boss nor base matter, and what is a chest's doesn't");
        p.taming = true;
        Check(OfPlace(p, how) == Reason::Taming, "taming an animal");
        how.on[filters::kBosses] = false;
        Check(OfPlace(p, how) == Reason::Bosses, "a boss: what lasts comes before the bait in hand");
        how.on[filters::kBases] = false;
        Check(OfPlace(p, how) == Reason::Bases, "in a base");
        how.on[filters::kSimilar] = true;
        Check(OfPlace(p, how) == Reason::BasesSimilar, "in a base, where only similar plants are harvested");
        how.on[filters::kCorpses] = false;
        Check(OfPlace(p, how) == Reason::Corpses, "corpses are off");
        p.visitor = true;
        Check(OfPlace(p, how) == Reason::Visitor, "a visitor");
        p.off = true;
        Check(OfPlace(p, how) == Reason::Off, "switched off");
        p = Place{};
        Check(OfPlace(p, how) == Reason::Other, "something else that opens");
    }
    {
        Looting how;
        Place p;
        p.chest = p.halls = p.boss = true;
        p.find = left::Find::Unique;
        how.on[filters::kChests] = false;
        Check(OfPlace(p, how) == Reason::Chests, "chests are off (as they are at first)");
        how.on[filters::kChests] = true, how.on[filters::kHalls] = false;
        Check(OfPlace(p, how) == Reason::Halls, "not in the halls");
        how.on[filters::kHalls] = true;
        Check(OfPlace(p, how) == Reason::Unique, "a unique find");
        p.find = left::Find::Quest;
        Check(OfPlace(p, how) == Reason::Quest, "a quest's");
        how.on[filters::kFinds] = true;
        Check(OfPlace(p, how) == Reason::None, "quest finds are on; a boss is none of a chest's");
        p.taming = true;
        Check(OfPlace(p, how) == Reason::Taming, "a chest, while taming an animal");
    }
    {
        Looting how; // 5 m
        Place p;
        p.away = 5.2f;
        Check(InPlace({kCloth, Reason::Taken}, p, how).reason == Reason::Taken, "at the edge");
        p.away = 6;
        Check(InPlace({kCloth, Reason::Taken}, p, how).reason == Reason::Radius && InPlace({kCloth, Reason::Taken}, p, how).a == 50, "too far");
        Check(InPlace({kCloth, Reason::Limit, 5, 5}, p, how).reason == Reason::Limit, "its own reason comes first");
        p.away = 1, p.tries = 1;
        Check(InPlace({kCloth, Reason::Taken}, p, how).reason == Reason::Taken, "the first try may be on its way");
        p.tries = 2;
        Check(InPlace({kCloth, Reason::Taken}, p, how).reason == Reason::Full, "tried again, and still there");
    }
    {
        std::vector<Said> out;
        uint32_t entity = 0;
        const std::string line = Line(3684958660u, {{kCloth, Reason::Limit, 2673, 1000}, {4294967295u, Reason::Taken}, {7, Reason::Limit, 99999999999, -5}});
        Check(line == "[Auto Loot] why 3684958660 722268629:16:2673:1000 4294967295:1:0:0 7:16:9999999999:0", "the line");
        Check(Read(line, entity, out) && entity == 3684958660u && out.size() == 3 && out[0].item == kCloth && out[0].reason == Reason::Limit && out[0].a == 2673 && out[0].b == 1000 && out[1].item == 4294967295u, "read again");
        Check(Find(out, 7) == &out[2] && !Find(out, 8), "of one item");
        out.clear();
        Check(!Read("[Auto Loot] left 1:2:3", entity, out) && !Read("[Auto Loot] wh", entity, out), "another line");
        Check(Read("[Auto Loot] why 5 0:3:0:0", entity, out) && out.size() == 1 && Find(out, 8) == &out[0], "one reason for all of it");
        out.clear();
        Check(Read("[Auto Loot] why 5 1:99:0:0 1:0:0:0 x:1:0:0 1:1:0 1:1:0:0:0 1:1:0:y  2:1:0:0", entity, out) && out.size() == 1 && out[0].item == 2, "a newer version's reasons, and nonsense");
        out.clear();
        Check(Read("[Auto Loot] why 5", entity, out) && entity == 5 && out.empty() && Read("[Auto Loot] why ", entity, out) && !entity, "nothing to say");
        out = {{9, Reason::Taken}, {9, Reason::Gear, 5, 10}};
        Check(Find(out, 9)->reason == Reason::Gear, "of two pieces, the one that stays");
        std::vector<Said> most(8, {4294967295u, Reason::Limit, 9999999999, 9999999999});
        Check(Line(4294967295u, most).size() < 900, "a full container fits into a chat line");
    }
    std::printf("why: %d checks, %d failed\n", g_run, g_failed);
    return g_failed != 0;
}
