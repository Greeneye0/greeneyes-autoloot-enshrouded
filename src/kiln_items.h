#pragma once
#include <string>

// The item list on Kiln's settings page (optional; drawn by tools/kiln/ItemsPage.cs.in), through a section of shared memory
// that page owns: 64 bytes of ints, what the player did there at 64, what the list is now at 4096 (picker_model::Wish and
// Describe). Never retain a view between polls (unload destroys it).
namespace kiln_items {

// On every UI pass, in the main menu too (screen 0). serverKnown, lists: what the server said of itself. send: a "/loot ..."
// line to it, unseen.
void Poll(int screen, bool serverKnown, bool lists, void (*send)(const std::string& line));

} // namespace kiln_items
