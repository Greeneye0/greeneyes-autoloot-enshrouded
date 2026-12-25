#pragma once
#include "input_binds.h"
#include "picker.h"

// Marking an item right where it lies: point at it in the backpack or in an open chest and press the key, and auto loot
// leaves that item from then on; again, and it takes it. The same list as the item page's (picker.h), kept by the server.
namespace marks {

void Init(); // after panel::Init: hooks the item slots and the key hints; without its layout values nothing happens

struct State {
    int screen = 0;        // the one shown (keen::HudScreenType)
    bool window = false;   // the mod's own window is open
    bool typing = false;   // letters go to a text field
    bool lists = false;    // the host keeps item lists
    const greeneye::input::Binding* key = nullptr;
};
// Every UI pass, after the game's own UI was built. What is to be sent to the host goes to out.
void Tick(const State& s, picker::Output& out);

bool Screen(int screen);   // one of those with items to mark
bool Active();             // the key acts now: its controller button is kept from the game
#ifdef AL_DEV
void TestPress();
std::string Report();      // JSON
#endif

} // namespace marks
