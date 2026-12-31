// Offline tests of src/taming_rule.h: what counts as taming bait, and when it is in a player's hand. Run tests\run.bat.
#include <cstdio>
#include "../src/taming_rule.h"

using namespace taming;

static int g_run = 0, g_failed = 0;
static void Check(bool ok, const char* what)
{
    ++g_run;
    if (!ok) ++g_failed, std::printf("FAILED: %s\n", what);
}

int main()
{
    constexpr int kAnimalFood = 13, kAmmunition = 8;
    {
        const uint8_t bait[16] = {0x12, 0x34}, last[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}, nothing[16] = {};
        Check(IsBait(kAnimalFood, kAnimalFood, bait) && IsBait(kAnimalFood, kAnimalFood, last), "food that is thrown for an animal");
        Check(!IsBait(kAnimalFood, kAnimalFood, nothing), "food for a feeding station");
        Check(!IsBait(kAmmunition, kAnimalFood, bait) && !IsBait(-1, kAnimalFood, bait), "fishing bait, a bomb, an unknown item");
        Check(!IsBait(kAnimalFood, 14, bait), "the category is the game's own number for it");
    }
    {
        Check(InHand(0).row == 0 && InHand(0).index == 0 && InHand(7).row == 0 && InHand(7).index == 7, "the first row");
        Check(InHand(8).row == 1 && InHand(8).index == 0 && InHand(15).row == 1 && InHand(15).index == 7, "the second");
        Check(InHand(16).row < 0 && InHand(0xff).row < 0, "an empty hand");
    }
    // The clock starts at 5000 everywhere; Look counts how often it is asked.
    struct Player {
        Taming t;
        Around around;
        int asked = 0;
        bool tell = false;
        bool Rests(bool holds, uint64_t now) { return t.Rests(holds, now, [&] { return ++asked, around; }, tell); }
    };
    {
        Player p;
        Check(p.Rests(true, 5000) && !p.tell && p.Rests(true, 5999) && !p.tell, "bait in the hand: rests at once, says nothing yet");
        Check(p.Rests(true, 6000) && p.tell && p.Rests(true, 6016) && !p.tell && p.Rests(true, 900000) && !p.tell, "says so once, after a moment");
        Check(!p.asked, "nobody looks around while it is in the hand");
        Check(p.Rests(false, 901000) && p.Rests(false, 902999) && !p.Rests(false, 903000), "put away with nothing thrown: over in a moment");
        Check(!p.Rests(false, 903250) && !p.Rests(false, 999999), "and it stays over");
        Check(p.Rests(true, 1000000) && !p.tell && p.Rests(true, 1001000) && p.tell, "said again the next time");
        Player quick;
        Check(quick.Rests(true, 5000) && quick.Rests(false, 5500) && quick.Rests(true, 5900) && !quick.tell && quick.Rests(true, 6100) && !quick.tell && quick.Rests(true, 6900) && quick.tell, "the time counts from the last time it was taken");
    }
    {
        Player p;
        p.around.bait = p.around.mark = 1;
        Check(!p.Rests(false, 5000) && !p.asked, "somebody else's bait: they never had any in the hand");
        p.around = {};
        Count(p.around, false, true, 2);
        Check(!p.Rests(false, 6000) && !p.asked, "nor somebody else's animal");
    }
    {
        Player p; // the last bait of the hand, an animal to be petted twice
        p.Rests(true, 5000);
        Check(p.Rests(false, 5100), "thrown, still in the air");
        p.around = {}, Count(p.around, true, false, 0);
        Check(p.Rests(false, 9000) && p.Rests(false, 40000), "on the ground");
        Count(p.around, false, true, 0);
        Check(p.Rests(false, 60000) && p.Rests(false, 90000) && p.Rests(false, 500000), "the animal comes and eats, however long");
        p.around = {}, Count(p.around, false, false, 1);
        Check(p.Rests(false, 500300) && p.Rests(false, 600000), "petted once: it wants more bait");
        p.around = {};
        Check(!p.Rests(false, 600300), "tamed, or left behind: loots again");
        Count(p.around, false, false, 1);
        Check(!p.Rests(false, 600600), "back at an animal given up: only with bait in the hand");
    }
    {
        Player p;
        p.Rests(true, 5000);
        Count(p.around, true, false, 0);
        Check(p.Rests(false, 9000) && p.Rests(false, 9000 + Taming::kBaitMs - 1) && !p.Rests(false, 9000 + Taming::kBaitMs + Taming::kLookMs), "bait nobody comes for: over after a minute");
        Player q;
        q.Rests(true, 5000);
        Count(q.around, false, false, 1);
        Check(q.Rests(false, 9000) && q.Rests(false, 9000 + Taming::kStartedMs - 1) && !q.Rests(false, 9000 + Taming::kStartedMs + Taming::kLookMs), "an animal that gets no more: after two");
        Player r;
        r.Rests(true, 5000);
        Count(r.around, false, false, 1);
        r.Rests(false, 9000), r.around = {}, Count(r.around, false, false, 2);
        Check(r.Rests(false, 100000) && r.Rests(false, 200000), "petted again meanwhile: the time starts over");
        r.Rests(true, 200100);
        Check(r.Rests(false, 300000), "so it does with bait in the hand again");
    }
    {
        Player p;
        p.Rests(true, 5000);
        Count(p.around, true, false, 0);
        for (uint64_t t = 5016; t < 6016; t += 16) p.Rests(false, t);
        Check(p.asked >= 3 && p.asked <= 5, "looks around four times a second");
        Around a;
        Count(a, true, false, 0), Count(a, false, false, 0);
        Check(a.bait == 1 && !a.started && !a.eating, "an animal nobody petted is none of it");
    }
    std::printf("taming: %d checks, %d failed\n", g_run, g_failed);
    return g_failed != 0;
}
