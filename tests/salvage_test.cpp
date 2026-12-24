// Which gear auto loot may salvage (src/salvage_rule.h). No game needed: tests\run.bat.
#include <cstdio>
#include "../src/salvage_rule.h"

using filters::Salvage;
using salvage::Gear;
using salvage::Tracker;

static int g_run = 0, g_failed = 0;
static void Check(bool ok, const char* what)
{
    ++g_run;
    if (!ok) ++g_failed, std::printf("FAILED: %s\n", what);
}

int main()
{
    constexpr uint64_t kMe = 0x110000100000001ull, kOther = 0x110000100000002ull;
    constexpr uint32_t kSword = 500, kBow = 501, kStone = 502;
    const auto can = [](uint32_t item) { return item != kStone; };
    Salvage rules;
    rules.on = true, rules.rarity = 1, rules.level = 10;
    const Gear old{1, kSword, 0, 5, false, 11}, corpse{2, kSword, 1, 10, false, 12}, loose{3, kBow, 0, 3, false, 13};
    uint64_t t = 1000000;

    { // the limits
        Check(Salvages(rules, 0, 1) && Salvages(rules, 1, 10), "up to the rarity and the level");
        Check(!Salvages(rules, 2, 1) && !Salvages(rules, 0, 11), "either one above its limit keeps it");
        Salvage any = rules;
        any.level = Salvage::kAnyLevel;
        Check(Salvages(any, 1, 200) && !Salvages(any, 2, 1), "any level still minds the rarity");
        Check(!Salvages(Salvage{}, 0, 0), "off unless switched on");
        Check(!Salvages(rules, -1, 1), "an unknown rarity is kept");
    }
    { // what was there before
        Tracker w;
        w.Taking(kMe, kSword, 0, t);
        Check(!w.Look(kMe, {old}, true, rules, can, t), "nothing at the first look, fresh or not");
        Check(!w.Look(kMe, {old}, true, rules, can, t += 300), "nor later");
        w.Taking(kMe, kSword, 1, t);
        Check(!w.Look(kMe, {old}, true, rules, can, t += 300), "a piece already known never becomes fresh");
    }
    { // from a corpse: that very piece
        Tracker w;
        w.Look(kMe, {old}, true, rules, can, t);
        Check(!w.Look(kMe, {old, corpse}, true, rules, can, t += 300), "gear auto loot didn't take is kept");
        Tracker v;
        v.Look(kMe, {old}, true, rules, can, t);
        v.Taking(kMe, kSword, 2, t);
        const Gear* g = v.Look(kMe, {old, corpse}, true, rules, can, t += 300);
        Check(g && g->entity == 2 && g->slot == 12, "the looted piece is salvaged, not the old one of the same kind");
        Check(!v.Look(kMe, {old, corpse}, true, rules, can, t += 300), "asked for once at a time");
        Check(!v.Look(kMe, {old}, true, rules, can, t += 300) && v.Done().size() == 1 && v.Done()[0] == 2, "gone: done");
        Check(!v.Look(kMe, {old}, true, rules, can, t += 5000) && v.Done().empty(), "and forgotten");
    }
    { // loose
        Tracker w;
        w.Look(kMe, {}, true, rules, can, t);
        w.Taking(kMe, kBow, 0, t);
        Check(!w.Look(kOther, {loose}, true, rules, can, t + 1), "not for somebody else");
        Tracker v;
        v.Look(kMe, {}, true, rules, can, t);
        v.Taking(kMe, kBow, 0, t);
        const Gear* g = v.Look(kMe, {loose}, true, rules, can, t += 300);
        Check(g && g->entity == 3, "the next new one of that item is salvaged");
        Tracker late;
        late.Look(kMe, {}, true, rules, can, t);
        late.Taking(kMe, kBow, 0, t);
        for (int i = 0; i < 4; ++i) late.Look(kMe, {}, true, rules, can, t += 3000);
        Check(!late.Look(kMe, {loose}, true, rules, can, t += 300), "but not long after");
    }
    { // limits, worn, not salvageable, off, a window open
        auto first = [&](Gear g, Salvage r, bool may) {
            Tracker w;
            w.Look(kMe, {}, may, r, can, t);
            w.Taking(kMe, g.item, g.entity, t);
            const bool now = w.Look(kMe, {g}, may, r, can, t += 300) != nullptr;
            return now || w.Look(kMe, {g}, true, rules, can, t += 300) != nullptr; // nor once it is on again
        };
        Check(first(corpse, rules, true), "(the case itself)");
        Check(!first({2, kSword, 2, 10, false, 12}, rules, true), "too rare: kept for good");
        Check(!first({2, kSword, 1, 11, false, 12}, rules, true), "level too high: kept for good");
        Check(!first({2, kSword, 1, 10, true, 12}, rules, true), "worn: kept for good");
        Check(!first({2, kStone, 1, 10, false, 12}, rules, true), "the game can't salvage it");
        Salvage off = rules;
        off.on = false;
        Check(!first(corpse, off, true), "picked up while off: kept for good");
        Check(!first(corpse, rules, false), "came while a window was open: kept for good");
    }
    { // equipped or a window opened before its turn
        Tracker w;
        const Gear second{4, kSword, 0, 1, false, 14};
        w.Look(kMe, {}, true, rules, can, t);
        w.Taking(kMe, kSword, 2, t), w.Taking(kMe, kSword, 4, t);
        Check(w.Look(kMe, {corpse, second}, true, rules, can, t += 300), "one of two");
        Gear worn = second;
        worn.worn = true;
        Check(!w.Look(kMe, {corpse, worn}, true, rules, can, t += 300), "the other was put on: kept");
        Tracker v;
        v.Look(kMe, {}, true, rules, can, t);
        v.Taking(kMe, kSword, 2, t), v.Taking(kMe, kSword, 4, t);
        v.Look(kMe, {corpse, second}, true, rules, can, t += 300);
        Check(!v.Look(kMe, {corpse, second}, false, rules, can, t += 2000), "a window opened: everything there is kept");
        Check(!v.Look(kMe, {corpse, second}, true, rules, can, t += 2000), "also afterwards");
    }
    { // it doesn't go (no room for the runes)
        Tracker w;
        w.Look(kMe, {}, true, rules, can, t);
        w.Taking(kMe, kSword, 2, t);
        int asked = 0;
        uint32_t left = 0;
        for (int i = 0; i < 40; ++i) {
            asked += w.Look(kMe, {corpse}, true, rules, can, t += 300) != nullptr;
            if (w.GaveUp()) left = w.GaveUp();
        }
        Check(asked == Tracker::kTries && left == 2, "asked three times, then left alone");
    }
    { // away and back, and what lay in a chest
        Tracker w;
        w.Look(kMe, {}, true, rules, can, t);
        w.Taking(kMe, kSword, 0, t);
        Check(!w.Look(kMe, {corpse}, true, rules, can, t += Tracker::kAwayMs + 1), "back after a while: all there is known");
        Tracker v;
        v.Look(kMe, {}, true, rules, can, t);
        v.Stored(2, t);
        v.Taking(kMe, kSword, 2, t); // the chest was torn down and its loot bag looted
        Check(!v.Look(kMe, {corpse}, true, rules, can, t += 300), "a stored piece is never salvaged");
        Tracker u;
        u.Look(kMe, {}, true, rules, can, t);
        u.Taking(kMe, kSword, 2, t);
        u.Stored(2, t);
        Check(!u.Look(kMe, {corpse}, true, rules, can, t += 300), "in either order");
    }
    { // a corpse's piece: by its item until one kept its entity on the way, then only the very piece
        const Gear other{9, kSword, 1, 5}, third{10, kSword, 1, 5};
        Tracker w;
        w.Look(kMe, {}, true, rules, can, t);
        w.Taking(kMe, kSword, 2, t);
        const Gear* g = w.Look(kMe, {other}, true, rules, can, t += 300);
        Check(g && g->entity == 9 && !w.SameEntity(), "arrived as another entity: still found by its item");
        Tracker v;
        v.Look(kMe, {}, true, rules, can, t);
        v.Taking(kMe, kSword, 2, t);
        Check(v.Look(kMe, {corpse}, true, rules, can, t += 300) && v.SameEntity(), "arrived as itself");
        Check(!v.Look(kMe, {other}, true, rules, can, t += 300), "another one right after is not from the corpse: kept");
        v.Taking(kMe, kSword, 11, t);
        Check(!v.Look(kMe, {other, third}, true, rules, can, t += 300), "nor while the next corpse is looted");
        v.Taking(kMe, kSword, 0, t);
        const Gear loose{12, kSword, 1, 5};
        Check(v.Look(kMe, {other, third, loose}, true, rules, can, t += 300) != nullptr, "loose ones still go by their item");
    }
    { // the message to the player: there and back
        const salvage::Done pieces[] = {{3419190942u, 2, 3}, {4294967295u, 4, 255}, {7, -1, 0}};
        const std::string line = salvage::DoneLine(pieces, 3);
        std::vector<salvage::Done> read;
        Check(line == "[Auto Loot] salvaged 3419190942:2:3 4294967295:4:255 7:?:0", "the line");
        Check(salvage::ReadDone(line, read) && read.size() == 3, "all pieces arrive");
        for (int i = 0; i < 3 && read.size() == 3; ++i)
            Check(read[i].item == pieces[i].item && read[i].rarity == pieces[i].rarity && read[i].level == pieces[i].level, "as they were");
        read.clear();
        Check(!salvage::ReadDone("[Auto Loot] radius 5 m", read) && !salvage::ReadDone("salvaged 7:1:1", read) && read.empty(), "other lines are not it");
        Check(salvage::ReadDone("[Auto Loot] salvaged  x:1:1 7 7:1 0:1:1 7:1:300 8:9:4 9:1:2 ", read) && read.size() == 2 && read[0].item == 8 &&
                  read[0].rarity == -1 && read[1].item == 9 && read[1].rarity == 1 && read[1].level == 2,
              "what cannot be read is left out");
        salvage::Done many[8];
        for (auto& m : many) m = {4294967295u, 4, 255};
        Check(salvage::DoneLine(many, 8).size() <= 160, "a full line is short enough for every mod's hidden lines");
    }
    std::printf("%d checks, %d failed\n", g_run, g_failed);
    return g_failed != 0;
}
