#pragma once
#include <cstdint>
#include <string>
#include "filters.h"
#include "salvage_rule.h"

// Salvaging the gear auto loot has just picked up, for the players who switched it on (filters::Salvage). Host side
// only. What may go at all is salvage_rule.h's to say; this part reads the bags and asks the game.
namespace salvage {

bool Init();      // hooks the server's inventory_actions system; false: no salvaging in this game version
bool Available(); // Init found everything

// Auto loot is taking this item for the player: from a corpse (piece: its data entity) or loose (0).
void Taking(uint64_t* ctx, uint64_t account, uint32_t item, uint32_t piece);
// Pieces lying in containers players own.
void Stored(void* registry, const uint32_t* pieces, int count);
// Every pass of the loot system for a player in the world this process runs.
void Tick(uint64_t* ctx, uint32_t player, uint64_t account, Turn turn, const filters::Player& rules);
// What a player marked in Quick Deposit, as their own game tells it (keep_marks.h; line: from "1/2" on). Until then
// "Backpack Too" does nothing for them: such a game also says when a window is open.
void TellKept(uint64_t account, std::string_view line);

// The pieces salvaged for this player that they have not been told of yet, each given out once. AnyDone: is there one at all?
bool AnyDone();
int TakeDone(uint64_t account, Done* out, int max);

#ifdef AL_DEV
// "go <item>": salvages the one piece of that item that came into the player's bags in the last minute.
// "loot <item>": treats the next new piece of that item as looted and runs the rule for that item alone (up to uncommon,
// level 10) for 15 s. "bag": what the bags hold. "say <item>:<rarity>:<level> ...": the message alone, nothing is salvaged.
std::string Test(const std::string& args, uint64_t account);
#endif

} // namespace salvage
