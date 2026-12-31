#pragma once
#include <vector>
#include "input_binds.h"
#include "left_rule.h"
#include "picker.h"

// The Auto Loot panel, built from the game's own UI pieces (see panel.cpp).
namespace panel {

// Finds the game's widget, image, label and slider functions. False if any is missing.
bool Init();

// What the panel shows: this player's settings as the server last reported them.
struct View {
    bool known = false;     // the server answered
    bool serverOn = true;   // auto loot is on on the server
    bool oldSettings = false; // an Auto Loot before 1.2.0 on the server, whose settings only its admins may change
    float radius = 5.0f;
    bool mine = true, items = true, corpses = true;
    bool harvestables = false;
    bool bosses = true, bases = true;
    bool similar = false, similarKnown = false; // with bases off: what is like a plant harvested there by hand is harvested too
    bool chests = false, chestsKnown = false; // chestsKnown: the server can open them
    bool smash = false, smashKnown = false; // likewise breaking barrels, crates and furniture
    bool halls = true, hallsKnown = false;  // the chests in the Hollow Halls too, if chests are on
    bool sight = false, sightKnown = false; // only those the character could see
    bool finds = false, findsKnown = false; // quest and unique finds are taken
    bool taming = true, tamingKnown = false; // it rests while the player tames an animal
    bool salvageKnown = false, salvage = false; // the server can salvage; this player has it on
    bool backpackKnown = false, backpack = false; // and all other gear in their backpack too
    int salvageRarity = 1, salvageLevel = 10;   // the most it may salvage (level 0: any)
#ifdef AL_DEV
    std::vector<uint32_t> icons;
#endif
    int topLevel = 0;       // the highest level gear comes in (0: not known)
    bool lists = false;     // the server knows item lists (1.2.0 on)
    const greeneye::input::Binding* quick = nullptr; // the key that switches auto loot while playing
    const greeneye::input::Binding* mark = nullptr;  // the one that marks an item in the backpack
    const char* status = ""; // a line under the rows ("Asking the server...", a notice)
    bool havePlayer = false; // the ring around the player at the radius shown
    float player[3] = {};    // the player's feet, world meters (y up)
};

// The client's collision world for ground rays (the ring follows the terrain), or null.
void SetCollisionWorld(void* (*get)());
void SetTerrainWorld(void* (*get)());

// What the player changed this frame.
struct Changes {
    bool radius = false; // the slider moved (value in radiusValue)
    float radiusValue = 0;
    int toggled = -1;    // 0 own switch, 1 loose loot, 2 corpses, 3 harvestables, 4 bosses, 5 bases, 6 salvaging, 7 chests, 8 smashing, 9 quest finds; the new value in toggledOn
    bool toggledOn = false;
    int mine = -1;       // set: 0 off, 1 on, 2 with taming bait in hand too
    int chests = -1;     // set: 0 none, 1 all but those in the Hollow Halls, 2 all, 3 all in sight
    int bases = -1;      // set: 0 off, 1 only what is like a plant harvested by hand, 2 on
    int salvage = -1;    // set: 0 off, 1 looted gear, 2 the backpack too
    int salvageRarity = -1, salvageLevel = -1; // set: the new value
    bool openItems = false; // "Items and Limits" was pressed
    bool close = false;
};

// Draws the panel at the left of the screen (inside the in-game UI pass), with what the row pointed at does beside it.
// Rows the player may not change are drawn dimmed and ignore input. While the radius changes only its slider shows.
// This frame's new controller presses for the panel (see window.cpp).
struct PadNav {
    bool up = false, down = false, left = false, right = false, toggle = false;
};
void SetPadNav(const PadNav& nav);

void Draw(const View& view, Changes& changes);

// The item page (picker.cpp) in the window's layer, in place of the settings.
void DrawItems(const picker::Input& in, picker::Output& out);
// A line in the middle of the screen, for the quick on/off key.
void DrawNote(const char* text, float alpha);

// The gear just salvaged, one row a piece, over the game while playing.
inline constexpr int kSalvageRows = 5;
struct SalvageRow {
    uint32_t item = 0;
    const char* name = "";
    int rarity = -1, level = 0; // -1: not known
    float alpha = 1;
};
void DrawSalvaged(const SalvageRow* rows, int count);

// In the same place: what auto loot has just left lying, and why. Fewer rows, the game shows the item pointed at below.
inline constexpr int kLeftRows = 2;
struct LeftRow {
    uint32_t item = 0; // 0: the player's list is empty, or it is a chest
    const char* name = "";
    int64_t have = 0, limit = 0;
    float alpha = 1;
    left::Find find = left::Find::None; // the chest that stays shut, for this
};
void DrawLeft(const LeftRow* rows, int count);

// The player is dragging the radius slider (send the value once this turns false).
bool Dragging();
void ResetInput();
void ClearFlames();
bool ProbeFlame(int offset,float factor);
void SetGameClient(void* (*get)());

// Dev experiment: draws the pieces at the right of the screen (inside the in-game UI pass).
void DrawTest(int maxStep);
int Step(); // how far the last DrawTest got

} // namespace panel
