#pragma once
#include "greeneye.h"
#include "left_rule.h"
#include "salvage_rule.h"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Server-side auto loot: retunes the host's own "collect nearby loot" system (what holding E
// does) so it runs all the time, for every player as they set it (lists.h), in a larger radius,
// and optionally picks items up at once instead of pulling them in. Only has an effect where this process is the
// host (a hosted world or a dedicated server).
namespace arealoot {

// Finds the system and its patch sites (game build 1269579). False if anything doesn't match.
bool Init();

// instant: pick up at once instead of pulling in. radius in meters and always (without the player
// holding E): only where the system can't be hooked, for everyone; else each player's own.
bool Apply(float radius, bool instant, bool always);

// Dev: which entities get "loot all": found by a spatial query for type name hash a (low 32 bits),
// and also by one for b if b != 0. Default: the corpse marker alone.
void SetLootAllQuery(uint32_t a, uint32_t b);
void Stats(uint32_t& foundA, uint32_t& foundB, uint32_t& sent);
void SetAcceptFirst(bool on, uint32_t offer);
uint64_t PermissionTable();

// Init, then load autoloot.ini (next to the game; created with defaults: 5 m, loose loot and
// corpses on), which holds for players who set nothing of their own, and apply it.
bool Start();

// A chat line arriving at the host: "/loot ..." commands are handled (true; the answers filled in,
// one or more lines) and should not be passed on to the other players.
bool HandleChat(const char* text, size_t length, uint64_t sender, std::vector<std::string>& answers);

// A hidden (type 255) chat line arriving at the host: "/loot pause on|off" and the window's item
// list commands ("/loot list|set|count ...", answered) from a player's game are handled (true) and
// should be dropped, not relayed.
bool HandleHidden(const char* text, size_t length, uint64_t sender, std::vector<std::string>& answers);

// This process hosts a world right now (the game in an offline or hosted world, or a server).
bool Hosting();

// Pause on or off for this game's own player, without chat: only while hosting. False if not
// hosting.
bool LocalPause(bool on);

// "/loot <args>" for this game's own player, without chat (an offline world has none): only
// while hosting. False if not hosting.
bool LocalCommand(const char* args, std::vector<std::string>& answers);

// What was salvaged for this game's own player since the last call, while hosting: 0 to max pieces.
int LocalSalvaged(salvage::Done* out, int max);
// What was left lying for them since then, and why (left_rule.h).
int LocalLeft(left::Left* out, int max);
// The answer to their "/loot why <entity>" (why_rule.h), a pass of the looting later.
bool LocalWhy(std::string& line);
#ifdef AL_DEV
void TestWhy(uint32_t entity, bool boss); // the player themself: their backpack is answered as if it lay in a (boss) corpse
#endif

// Back to the game's own values.
void Restore();

// Under the Greeneye Loader: keep the game's original values and our value memory over a hot
// reload (call before Start).
void UseKept(const GreeneyeHost* host);

} // namespace arealoot
