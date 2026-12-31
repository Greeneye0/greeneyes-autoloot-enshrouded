#pragma once
// Who collects the loose loot around a player right now. The game collects for two reasons: the player holds the key for
// it, or has the game's own "auto-collect loose loot" on, and its one yes or no does not say which. Holding the key takes
// everything in reach; with the option alone the player's list goes on. No game code here (tests/collect_test.cpp).

namespace arealoot::collect {

struct Asked {
    bool collecting; // the game's own answer: the key or the option, and something was in reach a moment ago
    bool known;      // the two below could be read
    bool option;     // "auto-collect loose loot" is on
    bool key;        // the key is held
};

// They hold the key: what is within the game's own reach is theirs to take, whatever the list says. Not the game's answer:
// it is no as long as nothing but unwanted things lies around, since the list has hidden those from it.
constexpr bool ByHand(const Asked& a) { return a.known ? a.key : a.collecting; }

// Nobody holds it, and the game would still collect by itself. Not the game's answer here either: it changes with what the
// list leaves over, back and forth in every tick.
constexpr bool ByOption(const Asked& a) { return a.known && a.option && !a.key; }

// What the game is let do for a player for whom Auto Loot itself is not looting (a window is open, inside a base).
enum class Alone {
    AsEver,   // nothing of ours
    ByList,   // the option collects, but only what the player's list and limits take
    Nothing,  // the option waits: what the player owns is not counted yet, or they tame an animal
};
constexpr Alone WhileWaiting(const Asked& a, bool looseLoot, bool counting, bool taming)
{
    if (!ByOption(a)) return Alone::AsEver; // the key: theirs to take
    return taming ? Alone::Nothing : !looseLoot ? Alone::AsEver : counting ? Alone::Nothing : Alone::ByList;
}

} // namespace arealoot::collect
