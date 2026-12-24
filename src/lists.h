#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "filters.h"
#include "stock.h"

// Every player's own settings and item list on the host (filters.h), kept in autoloot-items.txt in the data folder.
namespace lists {

void Load();
std::shared_ptr<const filters::Player> Of(uint64_t account); // never null
// The file as edited by hand while running: read again when it changed (call now and then).
void Watch();

// autoloot.ini on the host: what holds for players who set nothing of their own.
void SetUsual(const filters::Looting& usual);
filters::Looting Usual();

// What a player takes right now: their list, their bags and the bases' storage.
struct Judge {
    std::shared_ptr<const filters::Player> rules;
    std::shared_ptr<const stock::Bag> bag;
    std::shared_ptr<const stock::Bases> bases;
    filters::Looting how;
    int64_t limit = filters::kDefaultLimit;
    uint64_t account = 0;

    int64_t Have(uint32_t item) const;
    bool InBag(uint32_t item, uint32_t amount) const; // carried, not in storage
    // piece: how good it is, for gear that says so. An unknown item (0) is taken.
    bool Takes(uint32_t item, const filters::Piece& piece = {}) const;
};
std::shared_ptr<const Judge> JudgeFor(uint64_t* ctx, uint64_t account, uint32_t player);

// Applies tokens (filters.h) to a player's settings and list, and saves them.
void Set(uint64_t account, std::string_view tokens);
// "/loot list | set <tokens> | count <ids>" from a player; the answers are "[Auto Loot] ..." lines. False: another
// command.
bool Command(std::string_view args, uint64_t account, std::vector<std::string>& answers);

} // namespace lists
