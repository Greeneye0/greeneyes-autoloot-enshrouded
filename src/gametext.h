#pragma once
#include <cstdint>
#include <string>

// The game's own texts in its current language, by a text reference (keen::UiLocaTagReference, ItemInfo.name: 16 bytes).
namespace gametext {

bool Usable();                                       // only while the UI is built
bool Read(const uint8_t* ref, char* out, size_t size); // without the game's own markup
bool ReadId(uint32_t id, char* out, size_t size);      // the same by the reference's id (its fnv1a32)
std::string Rarity(int rarity);                      // keen::ItemRarity 0..4, as the game calls it

} // namespace gametext
