#pragma once
// The game builds its UI several times for every frame it shows (measured: three passes that only lay out and take input,
// then the one that draws; re/atlas/ui-framework.md). A pass draws each piece where the pass before it put it. So whatever
// the window shows has to be the same in all of them: a highlight that comes or goes just before the last pass has no place
// yet. Mouse, keys, controller and clock are therefore read once, in a frame's first pass, and stay for the others.
#include <windows.h>
#include "input_binds.h"

namespace frame {

struct MouseState {
    bool have = false; // the game has the focus, and this is where the mouse is in its window (0 to 1)
    float x = 0, y = 0;
    float unitsX = 0, unitsY = 0; // the same in the UI's units, as a widget's place is
    bool down = false; // the left button
};

void Next();  // a UI pass begins (window::Tick)
bool First(); // it is its frame's first one: only this one takes what was typed, the wheel, the host's answers
bool Last();  // its frame's last one, which draws: what the game's own windows show of ours changes after it

ULONGLONG Now(); // GetTickCount64 as of the first pass
bool Focused();
bool Held(int vk);
const greeneye::input::PadState& Pad();
const MouseState& Mouse();

#ifdef AL_DEV
// "flicker <input every pass> <pieces numbered as they come> <sweep the pointer>": 1 1 1 is how it was until 2026-12-23.
void Test(bool everyPass, bool numbered, bool sweep);
bool Numbered();
void Origin(float x, float y);                               // where the pieces' parent is
void Check(const float* rect, float x, float y, float w, float h); // a piece's place as drawn, and where it should be
const char* Report();
void TestMouse(float x, float y, int frames); // "mouse x y n": there (0 to 1), pressed for n frames; off when x is negative
#endif

} // namespace frame
