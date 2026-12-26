// The gear marked with K in Quick Deposit (src/keep_marks.h). No game needed: tests\run.bat.
#include <cstdio>
#include "../src/keep_marks.h"

using namespace keep_marks;

static int g_run = 0, g_failed = 0;
static void Check(bool ok, const char* what)
{
    ++g_run;
    if (!ok) ++g_failed, std::printf("FAILED: %s\n", what);
}
struct Piece {
    uint32_t item;
    int rarity, level;
};
static Marks Read(std::string_view list)
{
    Marks m;
    Parse(list, m);
    return m;
}
static uint16_t C(int rarity, int level) { return static_cast<uint16_t>(rarity << 8 | level); }

int main()
{
    { // as Quick Deposit 1.3.36 writes it (a real list, 2026-12-17)
        const Marks m = Read("Token Weapon Upgrade Rune02,Wand Epic Fire #3116439516 x1,Staff Epic #1803273188 x1 @4.53,Lockpick Scrapy,Token Weapon Upgrade Rune01,Ring of Health #2015512989 x1,"
                             "Green Essence #4005698976,Spell Bone Channel #4222822690,Mage Wizard Boots #3431311873 x1,Ring of Mana #3275567182 x1 @4.40,dish fish Sushi #3529288638,"
                             "Unique Water Flippers Boots #577163032 x1 @3.44,Ring of Mana #4054656787 x1 @4.50,Unique Water Diving Mask Helmet #440470737 x1 @3.44,Wand Epic Ice #3657930477 x1 @3.50");
        Check(m.size() == 12, "every mark with a number, and only those");
        Check(m[0] == Mark{3116439516u, 1, {}} && m[1] == Mark{1803273188u, 1, {C(4, 53)}} && m[3] == Mark{4005698976u, 0, {}}, "item, amount, copy");
        Check(m.back() == Mark{3657930477u, 1, {C(3, 50)}}, "the last one too");
    }
    Check(Read("").empty() && Read(" , ,").empty() && Read("x3").empty() && Read("#5").empty(), "nothing there, or no name before the number");
    Check(Read("A #5 x2 @4.50 @2.45") == Marks{{5, 2, {C(4, 50), C(2, 45)}}}, "two copies, in their order");
    Check(Read("A #5 x0").empty(), "an amount of none is no mark");
    Check(Read("A #5 @999.1 x1").empty() && Read("A #99999999999").empty() && Read("A #x").empty(), "not a mark");
    Check(Read("A x20 #5") == Marks{{5, 0, {}}}, "a name that ends like an amount");
    Check(Read("A #5 x1 @4.50,B #5 x1 @3.10") == Marks{{5, 2, {C(4, 50), C(3, 10)}}}, "the same item twice: both");
    Check(Read("A #5 x1 @4.50,B #5") == Marks{{5, 0, {C(4, 50)}}}, "and every one stays every one");

    { // there and back
        for (size_t n : {size_t(0), size_t(1), size_t(7), size_t(300)}) {
            Marks m;
            for (size_t i = 0; i < n; ++i) m.push_back({static_cast<uint32_t>(4000000000u + i), static_cast<uint32_t>(i % 3), i % 2 ? std::vector<uint16_t>{C(4, 50), C(static_cast<int>(i % 5), 7)} : std::vector<uint16_t>{}});
            Told t;
            Check(!t.Known(100), "not known before it is told");
            const auto lines = Lines(m);
            const auto tell = [&](Told& to, size_t i, uint64_t now) { return to.Take(std::string_view(lines[i]).substr(11), now); };
            bool fits = true, early = false, done = false;
            for (size_t i = 0; i < lines.size(); ++i) {
                fits &= lines[i].size() <= kLineMax + 24 && lines[i].starts_with("/loot kept ");
                early |= done || t.Known(200);
                done = tell(t, i, 200);
            }
            Check(fits, "short enough for the chat");
            Check(!early && done && t.Known(200) && t.All() == m, "the host has the same, once all of it is there");
            if (lines.size() > 1) {
                Told gap;
                tell(gap, 0, 200), tell(gap, 2, 200);
                Check(!gap.Known(200), "a line is missing");
                for (size_t i = 0; i < lines.size(); ++i) tell(gap, i, 300);
                Check(gap.Known(300) && gap.All() == m, "told again");
                gap.Take("1/2 5x1", 400);
                Check(gap.Known(400) && gap.All() == m, "while it is told anew the earlier marks hold");
                gap.Take("2/2 6", 500);
                Check(gap.Known(500) && gap.All() == Marks{{5, 1, {}}, {6, 0, {}}}, "then the new ones");
                Check(gap.Take("1/1", 600) && gap.Known(600) && gap.All().empty(), "none any more");
            }
        }
        for (const char* bad : {"", "1", "0/1", "2/1", "1/0", "a/b", "1/1 5x", "1/1 5x0", "1/1 5@4", "1/1 5@4.", "1/1 0", "1/1 5x1@4.50@", "1/1 5 y", "1/99"}) {
            Told t;
            Check(t.Take("1/1 5x1", 100) && t.Known(100), "a good one first");
            Check(!t.Take(bad, 200) && !t.Known(200) && t.All().empty(), bad);
        }
    }

    { // away and back, maybe as another character
        Told t;
        t.Take("1/1 5x1", 1000); // told before the host first looks at the player
        bool known = true;
        for (uint64_t at = 2000; at < 60000; at += 250) known &= t.Known(at);
        Check(known, "known as long as the player is there");
        Check(t.Known(60000 + Told::kAwayMs - 250), "a short break is none");
        const uint64_t back = 200000;
        Check(!t.Known(back) && !t.Known(back + 250) && !t.Known(back + 30000), "back: the old marks don't count");
        t.Take("1/1 6x1", back + 31000);
        Check(t.Known(back + 31000) && t.All() == Marks{{6, 1, {}}}, "until told again");
        Told u;
        u.Take("1/1 5x1", 1000), u.Known(1250);
        u.Take("1/1 6x1", back - 500); // the new marks are there before the host sees the player
        Check(u.Known(back) && u.Known(back + 250), "told on the way in");
    }

    { // which pieces
        const Marks one = Read("Ring #7 x1 @4.50"), every = Read("Ring #7"), learned = Read("Ring #7 x1"), two = Read("Ring #7 x2 @4.50 @4.40");
        const Piece best{7, 4, 50}, other{7, 4, 40}, low{7, 1, 10}, else_{8, 4, 50};
        const std::vector<Piece> both = {best, low, else_}, gone = {low, other};
        Check(Kept(one, both, best) == Keep::Yes && Kept(one, both, low) == Keep::No && Kept(one, both, else_) == Keep::No, "the marked copy, not the other one");
        Check(Kept(one, gone, low) == Keep::Unsure && Kept(one, gone, other) == Keep::Unsure, "upgraded since, or put away: none of that item goes");
        Check(Kept(every, both, best) == Keep::Yes && Kept(every, both, low) == Keep::Yes, "every one");
        Check(Kept(learned, both, best) == Keep::Unsure && Kept(learned, both, low) == Keep::Unsure, "the copy not known yet");
        Check(Kept(two, {best, other, low}, other) == Keep::Yes && Kept(two, {best, other, low}, low) == Keep::No && Kept(two, {best, low}, low) == Keep::Unsure, "two of them");
        Check(Kept(one, std::vector<Piece>{{7, -1, 50}}, Piece{7, -1, 50}) == Keep::Unsure, "a rarity that can't be read");
        Check(Kept(Marks{}, both, best) == Keep::No, "nothing marked");
    }
    std::printf("keep_marks: %d checks, %d failed\n", g_run, g_failed);
    return g_failed != 0;
}
