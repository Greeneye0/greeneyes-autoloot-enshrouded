#pragma once
#include <string>
#include <string_view>

// In the game's own loot window (a corpse or a chest opened by hand): why auto loot left the item its details are shown of,
// as the last lines of those details. The host knows why (why_rule.h) and is asked while the window is open.
namespace why {

void Init(); // after panel::Init: hooks the window's item details; without its layout values nothing happens

// Every UI pass, after the game's own UI was built. known: the host has an Auto Loot, so it can be asked.
void Tick(int screen, bool known, void (*ask)(const std::string& line));

bool Answer(std::string_view line); // "[Auto Loot] why ...", from any thread. False: another line
void NotUnderstood();               // the host doesn't know a command: if it was the question, it is an older Auto Loot

#ifdef AL_DEV
std::string Report(); // JSON
#endif

} // namespace why
