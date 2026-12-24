#pragma once

namespace chat {

// Hooks the chat so "/loot ..." commands are answered by the host. False if not found.
bool Init();

// In the game (offline or hosted world): its client, whose own chat log the host part leaves
// alone (lines there are what this player sees, not what the host receives).
void SetGameClient(void* (*get)());

// The host puts a line into its chat that only this player's Auto Loot takes (type 255, stamped with their handle), as its
// answers to "/loot" are. From the chat receiver, with its object.
bool Tell(uint8_t* server, uint32_t handle, uint64_t account, const char* text, size_t length);
bool InGame(); // the game itself, not a dedicated server

} // namespace chat
