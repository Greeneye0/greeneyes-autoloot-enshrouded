#pragma once

// The Auto Loot window in a player's game (see window.cpp).
namespace window {

// The keys from autoloot.ini ([window]: hotkey and the window's own; common/input_binds.h), written with
// their defaults when missing and read again when the file changes.
void LoadKeys();

// Finds and hooks the game's UI and chat. False if this game version doesn't match.
bool Init();

// The game's client (the one its UI dispatcher belongs to), or null outside a world.
void* CurrentClient();

// Hot reload (Greeneye Loader): closes the window and gives the game window its own input back.
void PrepareReload();

} // namespace window
