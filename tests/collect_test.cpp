// cl /nologo /std:c++20 /EHsc /W4 tests\collect_test.cpp /Fe:build\collect_test.exe
#include <cstdio>
#include "../src/collect_rule.h"

using namespace arealoot::collect;

namespace {
int g_failed = 0, g_checks = 0;
void Check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) std::printf("FAIL %s\n", what), ++g_failed;
}
} // namespace

int main() {
    // {the game's answer, known, option, key}
    Check(!ByHand({true, true, true, false}), "the option alone is not the player's hand (Felup's report)");
    Check(ByHand({true, true, true, true}), "the key is, with the option on");
    Check(ByHand({true, true, false, true}), "and with it off");
    Check(!ByHand({false, true, false, false}), "neither: nobody collects");
    Check(!ByHand({false, true, true, false}), "the option with nothing in reach: not by hand");
    Check(ByHand({false, true, false, true}), "the key counts when only unwanted things lie there, which the game was not shown");
    Check(ByHand({true, false, false, false}), "not readable: the game's answer, as before");
    Check(!ByHand({false, false, false, false}), "not readable and the game says no");

    Check(ByOption({true, true, true, false}), "the option collects");
    Check(ByOption({false, true, true, false}), "it does so in the ticks between, too");
    Check(!ByOption({true, true, true, true}), "not while the key is held");
    Check(!ByOption({true, true, false, true}), "nor when it is off");
    Check(!ByOption({true, false, true, false}), "nor when it can't be told");

    // Auto Loot waits (a window is open) or does not loot here (Inside Bases off)
    Check(WhileWaiting({true, true, true, false}, true, false, false) == Alone::ByList, "waiting: the option keeps to the list");
    Check(WhileWaiting({false, true, true, false}, true, false, false) == Alone::ByList, "the same in every tick, whatever the game's answer was");
    Check(WhileWaiting({true, true, true, false}, true, true, false) == Alone::Nothing, "not counted yet: the option waits, or it would go over a limit");
    Check(WhileWaiting({true, true, true, true}, true, false, false) == Alone::AsEver, "the key held: as in the game");
    Check(WhileWaiting({true, true, true, true}, true, true, false) == Alone::AsEver, "also before the count");
    Check(WhileWaiting({true, true, true, false}, false, false, false) == Alone::AsEver, "Loose Loot off: the game's option is the player's own business");
    Check(WhileWaiting({true, true, true, false}, false, true, false) == Alone::AsEver, "also before the count");
    Check(WhileWaiting({true, true, false, false}, true, false, false) == Alone::AsEver, "the option off: as in the game");
    Check(WhileWaiting({true, false, false, false}, true, false, false) == Alone::AsEver, "not readable: as before");
    Check(WhileWaiting({true, true, true, false}, true, false, true) == Alone::Nothing && WhileWaiting({true, true, true, false}, false, false, true) == Alone::Nothing, "taming an animal: the option takes nothing at all");
    Check(WhileWaiting({true, true, true, true}, true, false, true) == Alone::AsEver, "but the key does");
    std::printf("collect: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
