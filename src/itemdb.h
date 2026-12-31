#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "greeneye.h"

// The game's item database, learned from the game's own lookups (ItemInfoLookup).
namespace itemdb {

bool Init();                             // hooks the lookup; false: no categories, no names, no item window
void UseKept(const GreeneyeHost* host);  // the databases seen before a hot reload
const uint8_t* Info(uint32_t item);      // keen::ItemInfo, or null
int Category(uint32_t item);             // keen::ItemCategory, -1 unknown
int Kind(uint32_t item);                 // filters::KindOf, -1 unknown
bool DebugName(uint32_t item, char* out, size_t size); // the game's internal name (English)
void All(std::vector<uint32_t>& out);    // every item id
bool Salvageable(uint32_t item);         // the game's menus offer Salvage for it, and it is not one of a kind (finds.h)
bool Levelled(uint32_t item);            // comes in levels, as gear does
bool TamingBait(uint32_t item);          // thrown for an animal to tame it (taming_rule.h)
int TopGearLevel();                      // the highest level salvageable gear comes in (0: not known yet)
#ifdef AL_DEV
std::string SalvageKinds();              // how many items of each category the game salvages
#endif

} // namespace itemdb
