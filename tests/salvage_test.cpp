// Which gear auto loot may salvage (src/salvage_rule.h). No game needed: tests\run.bat.
#include <cstdio>
#include "../src/salvage_rule.h"

using filters::Salvage;
using salvage::Gear;
using salvage::Tracker;
using salvage::Turn;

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
        Check(!w.Look(kMe, {old}, Turn::Now, rules, can, t), "nothing at the first look, fresh or not");
        Check(!w.Look(kMe, {old}, Turn::Now, rules, can, t += 300), "nor later");
        w.Taking(kMe, kSword, 1, t);
        Check(!w.Look(kMe, {old}, Turn::Now, rules, can, t += 300), "a piece already known never becomes fresh");
    }
    { // from a corpse: that very piece
        Tracker w;
        w.Look(kMe, {old}, Turn::Now, rules, can, t);
        Check(!w.Look(kMe, {old, corpse}, Turn::Now, rules, can, t += 300), "gear auto loot didn't take is kept");
        Tracker v;
        v.Look(kMe, {old}, Turn::Now, rules, can, t);
        v.Taking(kMe, kSword, 2, t);
        const std::vector<Gear> bags = {old, corpse};
        const Gear* g = v.Look(kMe, bags, Turn::Now, rules, can, t += 300);
        Check(g && g->entity == 2 && g->slot == 12, "the looted piece is salvaged, not the old one of the same kind");
        Check(!v.Look(kMe, {old, corpse}, Turn::Now, rules, can, t += 300), "asked for once at a time");
        Check(!v.Look(kMe, {old}, Turn::Now, rules, can, t += 300) && v.Done().size() == 1 && v.Done()[0] == 2, "gone: done");
        Check(!v.Look(kMe, {old}, Turn::Now, rules, can, t += 5000) && v.Done().empty(), "and forgotten");
    }
    { // loose
        Tracker w;
        w.Look(kMe, {}, Turn::Now, rules, can, t);
        w.Taking(kMe, kBow, 0, t);
        Check(!w.Look(kOther, {loose}, Turn::Now, rules, can, t + 1), "not for somebody else");
        Tracker v;
        v.Look(kMe, {}, Turn::Now, rules, can, t);
        v.Taking(kMe, kBow, 0, t);
        const std::vector<Gear> bags = {loose};
        const Gear* g = v.Look(kMe, bags, Turn::Now, rules, can, t += 300);
        Check(g && g->entity == 3, "the next new one of that item is salvaged");
        Tracker late;
        late.Look(kMe, {}, Turn::Now, rules, can, t);
        late.Taking(kMe, kBow, 0, t);
        for (int i = 0; i < 4; ++i) late.Look(kMe, {}, Turn::Now, rules, can, t += 3000);
        Check(!late.Look(kMe, {loose}, Turn::Now, rules, can, t += 300), "but not long after");
    }
    { // limits, worn, not salvageable, off, a window open
        auto first = [&](Gear g, Salvage r, Turn turn) {
            Tracker w;
            w.Look(kMe, {}, turn, r, can, t);
            w.Taking(kMe, g.item, g.entity, t);
            const bool now = w.Look(kMe, {g}, turn, r, can, t += 300) != nullptr;
            return now || w.Look(kMe, {g}, Turn::Now, rules, can, t += 300) != nullptr; // nor once it is on again
        };
        Check(first(corpse, rules, Turn::Now), "(the case itself)");
        Check(!first({2, kSword, 2, 10, false, 12}, rules, Turn::Now), "too rare: kept for good");
        Check(!first({2, kSword, 1, 11, false, 12}, rules, Turn::Now), "level too high: kept for good");
        Check(!first({2, kSword, 1, 10, true, 12}, rules, Turn::Now), "worn: kept for good");
        Check(!first({2, kStone, 1, 10, false, 12}, rules, Turn::Now), "the game can't salvage it");
        Salvage off = rules;
        off.on = false;
        Check(!first(corpse, off, Turn::Now), "picked up while off: kept for good");
        Check(!first(corpse, rules, Turn::Never), "came while auto loot was off for them: kept for good");
        Check(first(corpse, rules, Turn::Wait), "came while a window was open: its turn comes afterwards");
    }
    { // put on before its turn, or auto loot switched off
        Tracker w;
        const Gear second{4, kSword, 0, 1, false, 14};
        w.Look(kMe, {}, Turn::Now, rules, can, t);
        w.Taking(kMe, kSword, 2, t), w.Taking(kMe, kSword, 4, t);
        Check(w.Look(kMe, {corpse, second}, Turn::Now, rules, can, t += 300), "one of two");
        Gear worn = second;
        worn.worn = true;
        Check(!w.Look(kMe, {corpse, worn}, Turn::Now, rules, can, t += 300), "the other was put on: kept");
        Tracker v;
        v.Look(kMe, {}, Turn::Now, rules, can, t);
        v.Taking(kMe, kSword, 2, t), v.Taking(kMe, kSword, 4, t);
        v.Look(kMe, {corpse, second}, Turn::Now, rules, can, t += 300);
        Check(!v.Look(kMe, {corpse, second}, Turn::Never, rules, can, t += 2000), "switched off: everything there is kept");
        Check(!v.Look(kMe, {corpse, second}, Turn::Now, rules, can, t += 2000), "also afterwards");
    }
    { // a window open: what auto loot took waits, and the player can still save it
        const Gear second{4, kSword, 0, 1, false, 14}, third{5, kBow, 1, 9, false, 15};
        auto queue = [&](Tracker& w) { // three pieces taken, the first asked for, then a window opens
            w.Look(kMe, {}, Turn::Now, rules, can, t);
            for (const Gear& g : {corpse, second, third}) w.Taking(kMe, g.item, g.entity, t);
            const std::vector<Gear> bags = {corpse, second, third}; // (what Look returns lies in it)
            const Gear* g = w.Look(kMe, bags, Turn::Now, rules, can, t += 300);
            return g && g->entity == 2 && !w.Look(kMe, {second, third}, Turn::Wait, rules, can, t += 300) && w.Done().size() == 1;
        };
        auto rest = [&](Tracker& w, std::vector<Gear> bags, const Salvage& r) { // the window is closed: what goes now
            std::vector<uint32_t> went;
            for (int i = 0; i < 20; ++i)
                if (const Gear* g = w.Look(kMe, bags, Turn::Now, r, can, t += 300)) {
                    went.push_back(g->entity);
                    const uint32_t gone = g->entity;
                    std::erase_if(bags, [&](const Gear& each) { return each.entity == gone; });
                }
            return went;
        };
        auto open = [&](Tracker& w, const std::vector<Gear>& bags, int looks) {
            for (int i = 0; i < looks; ++i)
                if (w.Look(kMe, bags, Turn::Wait, rules, can, t += 300)) return false;
            return true;
        };
        Tracker w;
        Check(queue(w) && open(w, {second, third}, 2000), "nothing goes while the window is open, ten minutes long");
        Check(rest(w, {second, third}, rules) == std::vector<uint32_t>({4, 5}), "closed: the others follow");
        Tracker put;
        Gear worn = second;
        worn.worn = true;
        Check(queue(put) && open(put, {worn, third}, 1) && rest(put, {second, third}, rules) == std::vector<uint32_t>{5}, "put on in between: kept, also when taken off again");
        Tracker chest;
        Check(queue(chest) && open(chest, {third}, 1), "(one is stored)");
        chest.Stored(4, t);
        Check(rest(chest, {second, third}, rules) == std::vector<uint32_t>{5} , "stored and taken out again: kept");
        Tracker told;
        Check(queue(told) && open(told, {third}, 1) && told.Done().empty(), "what the player moved is not reported as salvaged");
        Tracker marked;
        Check(queue(marked) && open(marked, {second, third}, 3), "(one is marked)");
        Check(!marked.Look(kMe, {second, third}, Turn::Wait, rules, [](uint32_t item) { return item != kBow; }, t += 300) && marked.Stays().size() == 1 && marked.Stays()[0].gear.entity == 5, "marked in the backpack: said to stay");
        Check(rest(marked, {second, third}, rules) == std::vector<uint32_t>{4}, "and kept");
        Tracker less;
        Salvage lower = rules;
        lower.level = 5;
        Check(queue(less) && rest(less, {second, third}, lower) == std::vector<uint32_t>{4}, "the level set lower in between counts");
        Tracker relog;
        Check(queue(relog), "(they leave)");
        t += Tracker::kAwayMs + 1;
        Check(rest(relog, {second, third}, rules).empty(), "back after a while: what they have is theirs");
        Tracker reused;
        Check(queue(reused) && rest(reused, {{4, kStone, 0, 1}, {5, kSword, 0, 1}}, rules).empty(), "another thing under the same number is not it");
    }
    { // taken out of a chest by hand while the window is open
        Tracker w;
        w.Look(kMe, {}, Turn::Now, rules, can, t);
        w.Taking(kMe, kBow, 0, t);
        Check(!w.Look(kMe, {}, Turn::Wait, rules, can, t += Tracker::kJustMs + 1), "(the loose one didn't come)");
        Check(!w.Look(kMe, {loose}, Turn::Wait, rules, can, t += 1) && !w.Look(kMe, {loose}, Turn::Now, rules, can, t += 300), "one of the same item, later: the player's own");
        Tracker v;
        v.Look(kMe, {}, Turn::Now, rules, can, t);
        v.Taking(kMe, kBow, 0, t);
        Check(!v.Look(kMe, {loose}, Turn::Wait, rules, can, t += 300) && v.Look(kMe, {loose}, Turn::Now, rules, can, t += 300), "arriving just as the window opens: salvaged after");
    }
    { // rows that appear: another backpack
        Gear inside = loose, same = corpse;
        inside.newRow = same.newRow = true;
        Tracker w;
        w.Look(kMe, {}, Turn::Now, rules, can, t);
        w.Taking(kMe, kBow, 0, t);
        Check(!w.Look(kMe, {inside}, Turn::Now, rules, can, t += 300) && w.Stays().empty(), "what came with its row was theirs already");
        Tracker v;
        v.Look(kMe, {}, Turn::Now, rules, can, t);
        v.Taking(kMe, kSword, 2, t);
        Check(v.Look(kMe, {same}, Turn::Now, rules, can, t += 300), "the very piece taken from a corpse is salvaged there too");
    }
    { // a corpse's piece noted while a loose one of the same item is on its way
        Tracker w;
        w.Look(kMe, {}, Turn::Now, rules, can, t);
        w.Taking(kMe, kSword, 0, t), w.Taking(kMe, kSword, 2, t);
        Check(w.Look(kMe, {corpse}, Turn::Now, rules, can, t += 300) && w.SameEntity(), "the corpse's");
        Check(w.Look(kMe, {{20, kSword, 0, 1}}, Turn::Now, rules, can, t += 300), "and the loose one");
    }
    { // why a piece stays
        Tracker w;
        w.Look(kMe, {}, Turn::Now, rules, can, t);
        w.Taking(kMe, kSword, 2, t);
        w.Look(kMe, {{2, kSword, 2, 10}, {3, kBow, 0, 1}}, Turn::Now, rules, can, t += 300);
        Check(w.Stays().size() == 2 && w.Stays()[0].why != w.Stays()[1].why, "too good, and not auto loot's: each with its reason");
        w.Look(kMe, {{2, kSword, 2, 10}, {3, kBow, 0, 1}}, Turn::Now, rules, can, t += 300);
        Check(w.Stays().empty(), "said once");
    }
    { // it doesn't go (no room for the runes)
        Tracker w;
        w.Look(kMe, {}, Turn::Now, rules, can, t);
        w.Taking(kMe, kSword, 2, t);
        int asked = 0;
        uint32_t left = 0;
        for (int i = 0; i < 400; ++i) {
            asked += w.Look(kMe, {corpse}, Turn::Now, rules, can, t += 300) != nullptr;
            if (w.GaveUp()) left = w.GaveUp();
        }
        Check(asked == Tracker::kTries && left == 2, "asked for a while, then left alone");
    }
    { // away and back, and what lay in a chest
        Tracker w;
        w.Look(kMe, {}, Turn::Now, rules, can, t);
        w.Taking(kMe, kSword, 0, t);
        Check(!w.Look(kMe, {corpse}, Turn::Now, rules, can, t += Tracker::kAwayMs + 1), "back after a while: all there is known");
        Tracker v;
        v.Look(kMe, {}, Turn::Now, rules, can, t);
        v.Stored(2, t);
        v.Taking(kMe, kSword, 2, t); // the chest was torn down and its loot bag looted
        Check(!v.Look(kMe, {corpse}, Turn::Now, rules, can, t += 300), "a stored piece is never salvaged");
        Tracker u;
        u.Look(kMe, {}, Turn::Now, rules, can, t);
        u.Taking(kMe, kSword, 2, t);
        u.Stored(2, t);
        Check(!u.Look(kMe, {corpse}, Turn::Now, rules, can, t += 300), "in either order");
    }
    { // a corpse's piece: by its item until one kept its entity on the way, then only the very piece
        const Gear other{9, kSword, 1, 5}, third{10, kSword, 1, 5};
        Tracker w;
        w.Look(kMe, {}, Turn::Now, rules, can, t);
        w.Taking(kMe, kSword, 2, t);
        const std::vector<Gear> bags = {other};
        const Gear* g = w.Look(kMe, bags, Turn::Now, rules, can, t += 300);
        Check(g && g->entity == 9 && !w.SameEntity(), "arrived as another entity: still found by its item");
        Tracker v;
        v.Look(kMe, {}, Turn::Now, rules, can, t);
        v.Taking(kMe, kSword, 2, t);
        Check(v.Look(kMe, {corpse}, Turn::Now, rules, can, t += 300) && v.SameEntity(), "arrived as itself");
        Check(!v.Look(kMe, {other}, Turn::Now, rules, can, t += 300), "another one right after is not from the corpse: kept");
        v.Taking(kMe, kSword, 11, t);
        Check(!v.Look(kMe, {other, third}, Turn::Now, rules, can, t += 300), "nor while the next corpse is looted");
        v.Taking(kMe, kSword, 0, t);
        const Gear dropped{12, kSword, 1, 5};
        Check(v.Look(kMe, {other, third, dropped}, Turn::Now, rules, can, t += 300) != nullptr, "loose ones still go by their item");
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
