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
        Check(told.Due(1, kTaming, 2000) && !told.Due(1, kTaming, 3000) && told.Due(1, kTaming, 2000 + kAgainMs), "taming bait in hand: once in a while");
        for (uint32_t i = 1; i < 5000; ++i) told.Due(3, {i, 1, 1}, 5000 + kAgainMs);
        Check(!told.Due(3, {4999, 1, 1}, 5000 + kAgainMs), "many items");
    }
    { // how often they want to hear of an item at its limit
        using filters::Tell;
        constexpr uint64_t kMinute = 60 * 1000;
        const Left scraps{kScraps, 1000, 1000}, wood{17, 1000, 1000}, more{kScraps, 2000, 2000}, chest{0, 0, 0, 77, Find::Unique}, empty{};
        int have = 1000;
        const auto count = [&](uint32_t) { return int64_t(have); };
        // the player is there from one time to another, looked at every second
        auto stay = [&](Told& t, uint64_t from, uint64_t to, Tell how) {
            for (uint64_t now = from; now < to; now += 1000)
                if (t.Here(1, now)) t.Look(1, how, count);
        };
        Told never;
        never.Here(1, 1000);
        Check(!never.Due(1, scraps, 1000, Tell::Never) && never.Due(1, chest, 1000, Tell::Never) && never.Due(1, empty, 1000, Tell::Never), "never: only about limits");
        Check(never.Due(1, scraps, 2000, Tell::Once), "never leaves nothing behind");

        Told session;
        stay(session, 1000, 2000, Tell::Session);
        Check(session.Due(1, scraps, 2000, Tell::Session) && session.Due(1, wood, 2000, Tell::Session), "session: each item");
        stay(session, 2000, 300 * kMinute, Tell::Session);
        Check(!session.Due(1, scraps, 300 * kMinute, Tell::Session), "session: once, however long it is");
        stay(session, 300 * kMinute + 50 * 1000, 301 * kMinute, Tell::Session);
        Check(!session.Due(1, scraps, 301 * kMinute, Tell::Session), "session: away for less than a minute is the same one");
        stay(session, 320 * kMinute, 321 * kMinute, Tell::Session);
        Check(session.Due(1, scraps, 321 * kMinute, Tell::Session) && !session.Due(1, scraps, 321 * kMinute, Tell::Session), "session: again in the next one");
        have = 901, stay(session, 321 * kMinute, 340 * kMinute, Tell::Session), have = 1000;
        Check(!session.Due(1, scraps, 340 * kMinute, Tell::Session), "session: a few used up are no news");
        have = 900, stay(session, 340 * kMinute, 341 * kMinute, Tell::Session), have = 1000;
        stay(session, 341 * kMinute, 342 * kMinute, Tell::Session);
        Check(session.Due(1, scraps, 342 * kMinute, Tell::Session) && !session.Due(1, scraps, 343 * kMinute, Tell::Session), "session: again after a tenth was used up");
        have = 900, stay(session, 342 * kMinute, 344 * kMinute, Tell::Session), have = 1000;
        stay(session, 344 * kMinute, 345 * kMinute, Tell::Session);
        Check(!session.Due(1, scraps, 345 * kMinute, Tell::Session) && session.Due(1, scraps, 352 * kMinute, Tell::Session), "session: never more often than every ten minutes");
        Check(session.Due(1, more, 353 * kMinute, Tell::Session), "session: another limit");
        Check(!session.Changed() && session.Text().empty(), "session: nothing to keep");

        Told once;
        stay(once, 1000, 2000, Tell::Once);
        Check(once.Due(1, scraps, 2000, Tell::Once) && once.Changed() && !once.Changed(), "once: the first time, to be kept");
        Check(once.Text() == "1 132545371 1000\n", "once: the file");
        stay(once, 1000 * kMinute, 1001 * kMinute, Tell::Once);
        Check(!once.Due(1, scraps, 1001 * kMinute, Tell::Once) && !once.Changed(), "once: not in the next session");
        Told later;
        later.Read(once.Text() + "x\n2 0 5\n2 17 0\n");
        stay(later, 1000, 2000, Tell::Once);
        Check(!later.Due(1, scraps, 2000, Tell::Once) && later.Due(1, wood, 2000, Tell::Once) && later.Due(2, scraps, 2000, Tell::Once), "once: not after the game was closed either");
        Check(later.Text() == "1 17 1000\n1 132545371 1000\n2 132545371 1000\n", "once: what cannot be read is left out");
        later.Changed();
        have = 900, stay(later, 2000, 4000, Tell::Once), have = 1000;
        Check(later.Changed() && later.Text() == "2 132545371 1000\n", "once: used up, so not kept any more");
        Check(later.Due(1, scraps, 5000, Tell::Once), "once: and told again, although the game was only just started");
        Told other;
        other.Read(once.Text());
        stay(other, 1000, 2000, Tell::Session);
        Check(other.Due(1, scraps, 2000, Tell::Session), "from once to once per session: this one has not heard it yet");
        Told change;
        stay(change, 1000, 2000, Tell::Session);
        change.Due(1, scraps, 2000, Tell::Session);
        stay(change, 2000, 4000, Tell::Once);
        Check(change.Changed() && change.Text() == "1 132545371 1000\n" && !change.Due(1, scraps, 30 * kMinute, Tell::Once), "from once per session to once: what was said counts");
        Check(change.Due(1, scraps, 31 * kMinute, Tell::Always), "always: after ten minutes, whatever was before");
        Check(UsedUp(4, 5) && !UsedUp(5, 5) && UsedUp(0, 1) && !UsedUp(1, 1) && UsedUp(900, 1000) && !UsedUp(901, 1000), "a tenth, one at least");
        Told many;
        for (uint32_t i = 1; i <= 9000; ++i) many.Due(1, {i, 1, 1}, i, Tell::Once);
        Check(!many.Due(1, {9000, 1, 1}, 9001, Tell::Once) && many.Due(1, {1, 1, 1}, 9001, Tell::Once), "the oldest make room");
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
        Check(Read("[Auto Loot] left chest:0:1 chest:5:0 chest:5:4 chest:x:1 chest:5 chest", back) && back.empty(), "chests that cannot be read");
        back.clear();
        Check(Line(&kTaming, 1) == "[Auto Loot] left chest:1:3" && Read(Line(&kTaming, 1), back) && back.size() == 1 && back[0].find == Find::Taming && !back[0].item, "that it rests for taming bait, which 1.5.1 skips");
        Check(!Read("[Auto Loot] salvaged 1:2:3", back) && !Read("[Auto Loot] left", back) && !Read("", back), "other lines");
    }
    std::printf("%d checks, %d failed\n", g_run, g_failed);
    return g_failed != 0;
}
