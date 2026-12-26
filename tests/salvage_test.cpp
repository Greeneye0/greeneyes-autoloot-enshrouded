// Which gear auto loot may salvage (src/salvage_rule.h). No game needed: tests\run.bat.
#include <cstdio>
#include <utility>
#include <vector>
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
    { // "Backpack Too"
        Salvage all = rules;
        all.backpack = true;
        const auto gear = [](uint32_t entity, bool stowed, bool worn = false, int rarity = 0, int level = 5, uint32_t item = 500) { return Gear{entity, item, rarity, level, worn, 100 + entity, false, stowed}; };
        const auto first = [&](Tracker& w, const std::vector<Gear>& bags, uint64_t from, int looks, Turn turn = Turn::Now, const Salvage* with = nullptr) { // the first piece asked for, and when
            for (int i = 0; i < looks; ++i)
                if (const Gear* g = w.Look(kMe, bags, turn, with ? *with : all, can, from + i * 250ull)) return std::pair<uint32_t, int>{g->entity, i * 250};
            return std::pair<uint32_t, int>{0u, 0};
        };
        {
            Tracker w;
            const auto [entity, ms] = first(w, {gear(1, true)}, t, 60);
            Check(entity == 1 && ms >= 10000 && ms < 10600, "what was there before goes, ten seconds after the choice");
        }
        {
            Tracker w;
            Check(!first(w, {gear(1, true)}, t, 60, Turn::Now, &rules).first, "not without the choice");
            Salvage off = all;
            off.on = false;
            Tracker v;
            Check(!first(v, {gear(1, true)}, t, 60, Turn::Now, &off).first, "nor with salvaging off");
            Tracker x;
            Check(!first(x, {gear(1, true)}, t, 60, Turn::Never).first, "nor with auto loot off");
            Tracker y;
            Check(!first(y, {gear(1, true)}, t, 60, Turn::Wait).first, "nor while a window is open");
            Check(first(y, {gear(1, true)}, t + 15000, 3).first == 1, "but once it is closed");
            Tracker z; // the choice passed over in the settings window
            for (int round = 0; round < 6; ++round) {
                Check(!first(z, {gear(1, true)}, t + round * 10000, 36).first, "not in its first seconds");
                Check(!first(z, {gear(1, true)}, t + round * 10000 + 9000, 4, Turn::Now, &rules).first, "and those start again");
            }
        }
        {
            Tracker w;
            const std::vector<Gear> kept = {gear(1, false), gear(2, false, true), gear(3, true, true), gear(4, true, false, 2), gear(5, true, false, 0, 11), gear(6, true, false, 0, 5, kStone), gear(7, true, false, -1), gear(0, true)};
            Check(!first(w, kept, t, 200).first, "never: the action bar, what is worn, too rare, too high, not salvageable or marked, unknown");
        }
        { // one after the other, each once until the game had its time
            Tracker w;
            std::vector<Gear> bags = {gear(1, true), gear(2, true), gear(3, false)};
            uint32_t seen[8] = {};
            int asked = 0;
            for (uint64_t at = t; at < t + 20000; at += 250)
                if (const Gear* g = w.Look(kMe, bags, Turn::Now, all, can, at)) {
                    ++asked, ++seen[g->entity];
                    const uint32_t gone = g->entity;
                    std::erase_if(bags, [&](const Gear& b) { return b.entity == gone; });
                }
            Check(asked == 2 && seen[1] == 1 && seen[2] == 1, "all of them, and only them");
        }
        { // a new piece, once the choice has held for long
            Tracker w;
            first(w, {}, t, 60);
            const auto [entity, ms] = first(w, {gear(1, true)}, t + 15000, 60);
            Check(entity == 1 && ms >= 3000 && ms < 3600, "picked up or crafted: a few seconds later");
        }
        { // changed over: for a moment in the backpack, again and again
            Tracker w;
            first(w, {gear(1, false, true)}, t, 60);
            bool any = false;
            for (int i = 0; i < 200; ++i) any |= w.Look(kMe, {gear(1, i % 8 != 0, i % 8 == 0)}, Turn::Now, all, can, t + 15000 + i * 250ull) != nullptr;
            Check(!any, "only what lies there without a break");
            Tracker v;
            first(v, {gear(1, false)}, t, 60);
            v.Look(kMe, {gear(1, true)}, Turn::Now, all, can, t + 15000);
            Check(!v.Look(kMe, {gear(1, true)}, Turn::Now, all, can, t + 20000), "not looked at in between: a break too");
            Tracker x;
            first(x, {gear(1, false)}, t, 60);
            for (int i = 0; i < 11; ++i) x.Look(kMe, {gear(1, true)}, Turn::Now, all, can, t + 15000 + i * 250ull);
            x.Stored(1, t + 17800);
            Check(!first(x, {gear(1, true)}, t + 18000, 11).first, "through a chest: from the start");
        }
        { // saved at the last moment
            for (int how = 0; how < 4; ++how) {
                Tracker w;
                for (uint64_t at = t; at < t + 14000; at += 250) w.Look(kMe, {gear(1, true)}, Turn::Wait, all, can, at); // in the queue, with a window open
                Salvage now = all;
                now.backpack = how != 3;
                const Gear g = how == 0 ? gear(1, false) : how == 1 ? gear(1, false, true) : gear(1, true);
                const auto wanted = [&](uint32_t) { return how != 2; };
                bool any = false;
                for (uint64_t at = t + 14000; at < t + 20000; at += 250) any |= w.Look(kMe, {g}, Turn::Now, now, wanted, at) != nullptr;
                Check(!any, "put into the action bar, put on, marked, or the choice taken back: it stays");
            }
        }
        { // no room for the runes
            Tracker w;
            int asked = 0, later = 0;
            for (uint64_t at = t; at < t + 11 * 60000; at += 250)
                if (w.Look(kMe, {gear(1, true)}, Turn::Now, all, can, at)) ++(at < t + 9 * 60000 ? asked : later);
            Check(asked == Tracker::kTries && later > 0, "not over and over, but again after a while");
        }
        { // marked in Quick Deposit
            using keep_marks::Keep;
            const auto marked = [&](uint32_t entity, Keep kept) { Gear g = gear(entity, true); g.kept = kept; return g; };
            Tracker w;
            Check(!first(w, {marked(1, Keep::Yes), marked(2, Keep::Unsure)}, t, 80).first, "marked, or the one that could be: it stays");
            Check(first(w, {marked(1, Keep::Yes), marked(2, Keep::No)}, t + 20000, 80).first == 2, "the other one goes once that is clear");
            Tracker v; // marked while it waits for a window to be closed
            for (uint64_t at = t; at < t + 14000; at += 250) v.Look(kMe, {gear(1, true)}, Turn::Wait, all, can, at);
            Check(!first(v, {marked(1, Keep::Yes)}, t + 14000, 80).first, "marked at the last moment");
            for (Keep kept : {Keep::Yes, Keep::Unsure, Keep::No}) { // looted
                Tracker x;
                x.Look(kMe, {}, Turn::Now, rules, can, t);
                x.Taking(kMe, kSword, 9, t);
                const std::vector<Gear> bags = {marked(9, kept)};
                Check((x.Look(kMe, bags, Turn::Now, rules, can, t + 250) != nullptr) == (kept != Keep::Yes), "looted gear: only the marked copy itself stays");
            }
        }
        { // looted gear goes as before, and at once
            Tracker w;
            w.Look(kMe, {}, Turn::Now, all, can, t);
            w.Taking(kMe, kSword, 9, t);
            const std::vector<Gear> bags = {gear(9, true)};
            Check(w.Look(kMe, bags, Turn::Now, all, can, t + 250) != nullptr, "looted: without the wait");
            Tracker v;
            v.Look(kMe, {}, Turn::Now, all, can, t);
            v.Taking(kMe, kSword, 9, t);
            const std::vector<Gear> bar = {gear(9, false)};
            Check(v.Look(kMe, bar, Turn::Now, all, can, t + 250) != nullptr, "looted, and the game put it into the action bar");
        }
    }
    std::printf("%d checks, %d failed\n", g_run, g_failed);
    return g_failed != 0;
}
