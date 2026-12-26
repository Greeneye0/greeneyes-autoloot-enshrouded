#pragma once
// Which gear may be salvaged: what auto loot itself has just picked up. Salvaged gear is gone for good, so everything a
// player already had, wears, stored or got in any other way is known here and not touched - unless they chose "Backpack
// Too" (filters::Salvage::backpack): then what lies in their backpack goes as well, never what they wear, have in the
// action bar or marked. No game code in here; tests/salvage_test.cpp covers all of it.
#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "filters.h"
#include "keep_marks.h"

namespace salvage {

struct Gear {
    uint32_t entity = 0; // the piece itself (its data entity): the same one wherever it lies
    uint32_t item = 0;
    int rarity = 0, level = 0;
    bool worn = false;
    uint64_t slot = 0; // keen::InventorySlotId
    bool newRow = false; // it lies in a row that wasn't there at the last look
    bool stowed = false; // armor, a shield, a ring or a weapon in the backpack's own rows, for certain: not worn, not in the action bar
    keep_marks::Keep kept = keep_marks::Keep::No; // marked in Quick Deposit
};

// Whether the player's gear can be salvaged at this moment.
enum class Turn {
    Now,
    Wait,  // a window is open: what auto loot took keeps its place in the queue
    Never, // auto loot is off for them: what comes in now is theirs to keep
};

class Tracker { // one per world
public:
    static constexpr uint64_t kFreshMs = 10000;   // from auto loot taking it to it being in the bags
    static constexpr uint64_t kJustMs = 1500;     // the same for a loose item with a window open: later ones come from the player's own hand
    static constexpr uint64_t kAwayMs = 5000;     // not looked at for this long: what is there then was there before
    static constexpr uint64_t kForgetMs = 30 * 60000;
    static constexpr int kTries = 6;
    static constexpr uint64_t kAgainMs[kTries] = {1000, 1000, 3000, 10000, 30000, 1000}; // after each try (the game may be busy with the player)
    static constexpr uint64_t kRestMs = 3000;     // "Backpack Too": a piece lies there this long, without a break, before it goes
    static constexpr uint64_t kGapMs = 1500;      // not seen for longer than this is a break
    static constexpr uint64_t kThinkMs = 10000;   // and the choice does nothing for this long: it may be passed over on the way to another
    static constexpr uint64_t kLaterMs = 10 * 60000; // and one the game would not salvage is tried again after this
    static constexpr uint64_t kDoneMs = 2000;     // gone this soon after a try: it was salvaged. Later: the player moved it

    // Auto loot is taking this for the player: a piece from a corpse (its entity), or a loose item (entity 0: the piece
    // is only made when it is picked up, so the next new one of that item is it). A corpse's piece also goes by its
    // item until one has been seen to arrive as the same entity: from then on only the entity itself counts.
    void Taking(uint64_t account, uint32_t item, uint32_t entity, uint64_t now)
    {
        if (entity) {
            if (known_.count(entity)) return;
            freshPieces_[entity] = {account, now + kFreshMs};
            if (sameEntity_) return;
        }
        FreshItem& fresh = freshItems_[{account, item}];
        const bool loose = !entity || (fresh.at && !fresh.corpse && now - fresh.at <= kFreshMs); // a loose one is on its way too
        fresh = {now, !loose};
    }

    // A piece in a chest: somebody put it there.
    void Stored(uint32_t entity, uint64_t now)
    {
        if (entity) known_[entity].last = now, known_[entity].stowed = 0;
        freshPieces_.erase(entity);
    }

    // Everything in a player's bags. Returns the piece to salvage now, or null; it is asked for again until it is gone,
    // kTries times at most. salvageable: the game can, and the player still wants auto loot to take that item. Until its
    // turn a piece can be saved: put on, stored, dropped, marked, or by changing the settings.
    const Gear* Look(uint64_t account, const std::vector<Gear>& bags, Turn turn, const filters::Salvage& rules,
                     const std::function<bool(uint32_t item)>& salvageable, uint64_t now)
    {
        Player& p = players_[account];
        const bool settled = p.looked && now - p.looked <= kAwayMs;
        p.looked = now ? now : 1;
        const bool on = turn != Turn::Never && rules.on && settled;
        if (!on || !rules.backpack) p.chosen = 0;
        else if (!p.chosen) p.chosen = now ? now : 1;
        const bool all = p.chosen && now - p.chosen >= kThinkMs;
        const auto spared = [&](const Gear& g) -> const char* { // null: it may go
            return g.worn ? "it is worn" : g.kept == keep_marks::Keep::Yes ? "it is marked in Quick Deposit" : !filters::Salvages(rules, g.rarity, g.level) ? "above the rarity or level set"
                 : !salvageable(g.item) ? "the game can't salvage it, it is one of a kind, or it is left on purpose" : nullptr;
        };
        // lying in the backpack is no reason to go for one that could be meant by a mark; freshly looted, it is
        const auto stows = [&](const Gear& g) { return g.stowed && g.kept == keep_marks::Keep::No; };
        stays_.clear();
        for (const Gear& g : bags) {
            if (!g.entity) continue;
            auto have = known_.find(g.entity);
            if (have != known_.end()) {
                Seen& seen = have->second;
                if (!stows(g)) seen.stowed = 0;
                else if (!seen.stowed || now - seen.last > kGapMs) seen.stowed = now;
                seen.last = now;
                if (all && seen.stowed && now - seen.stowed >= kRestMs && now >= seen.notBefore && !spared(g) &&
                    std::none_of(p.waiting.begin(), p.waiting.end(), [&](const Waiting& w) { return w.entity == g.entity; }))
                    p.waiting.push_back({g.entity, g.item, true});
                continue;
            }
            known_[g.entity] = {now, now, stows(g) ? now : 0};
            if (!on) continue;
            const char* why = IsFresh(account, g, turn, now) ? spared(g) : all && stows(g) && !spared(g) ? kLater : "not taken by auto loot";
            if (!why) p.waiting.push_back({g.entity, g.item});
            else if (!g.newRow && why != kLater) stays_.push_back({g, why});
        }
        if (!on) p.waiting.clear();
        done_.clear();
        gaveUp_ = 0;
        const Gear* next = nullptr;
        for (size_t i = 0; i < p.waiting.size();) {
            Waiting& w = p.waiting[i];
            const Gear* g = nullptr;
            for (const Gear& each : bags)
                if (each.entity == w.entity && each.item == w.item) g = &each;
            const char* saved = !g ? nullptr : w.stowed && !all ? "only looted gear is salvaged now" : w.stowed && !stows(*g) ? "it is worn, in the action bar or marked in Quick Deposit" : spared(*g);
            const bool over = g && !saved && w.tries >= kTries && now >= w.at;
            if (!g || saved || over) {
                if (saved) stays_.push_back({*g, saved});
                if (!g && w.tries && now - w.asked <= kDoneMs) done_.push_back(w.entity);
                if (over) gaveUp_ = w.entity, known_[w.entity].notBefore = now + kLaterMs;
                p.waiting.erase(p.waiting.begin() + static_cast<ptrdiff_t>(i));
                continue;
            }
            if (turn == Turn::Now && !next && now >= w.at) {
                next = g;
                w.asked = now;
                w.at = now + kAgainMs[w.tries++];
            }
            ++i;
        }
        if (now - swept_ > 60000) Sweep(now);
        return next;
    }

    struct Stay {
        Gear gear;
        const char* why;
    };
    const std::vector<Stay>& Stays() const { return stays_; }   // new in the bags at the last look, or saved from the queue: not salvaged
    const std::vector<uint32_t>& Done() const { return done_; } // pieces the last look found gone after being asked for
    uint32_t GaveUp() const { return gaveUp_; }                  // one still there after the last try (0: none)
    size_t Known() const { return known_.size(); }
    bool SameEntity() const { return sameEntity_; }

    // When a piece was first seen in anybody's bags (0: never).
    uint64_t FirstSeen(uint32_t entity) const
    {
        auto it = known_.find(entity);
        return it == known_.end() ? 0 : it->second.first;
    }

private:
    static constexpr const char* kLater = "its turn comes"; // "Backpack Too" takes it in a moment
    struct Seen {
        uint64_t first = 0, last = 0;
        uint64_t stowed = 0;    // in a backpack's rows since then (0: not there)
        uint64_t notBefore = 0; // not asked for again until then
    };
    struct Fresh {
        uint64_t account = 0, until = 0;
    };
    struct FreshItem {
        uint64_t at = 0;
        bool corpse = false;
    };
    struct Waiting {
        uint32_t entity = 0, item = 0;
        bool stowed = false; // for lying in the backpack, not for being looted
        int tries = 0;
        uint64_t asked = 0, at = 0; // the last try, the next one
    };
    struct Player {
        uint64_t looked = 0;
        uint64_t chosen = 0; // "Backpack Too" holds since then
        std::vector<Waiting> waiting;
    };
    struct Key {
        uint64_t account;
        uint32_t item;
        bool operator==(const Key&) const = default;
    };
    struct Hash {
        size_t operator()(const Key& k) const { return std::hash<uint64_t>()(k.account * 0x9e3779b97f4a7c15ull ^ k.item); }
    };

    bool IsFresh(uint64_t account, const Gear& g, Turn turn, uint64_t now)
    {
        if (auto it = freshPieces_.find(g.entity); it != freshPieces_.end() && it->second.account == account && now <= it->second.until) {
            if (!sameEntity_) std::erase_if(freshItems_, [](const auto& e) { return e.second.corpse; });
            sameEntity_ = true;
            return true;
        }
        // Only its item to go by: not when it came with its row (another backpack), and hardly while the player has a window
        // open and may be taking things out of a chest by hand.
        if (g.newRow) return false;
        auto it = freshItems_.find({account, g.item});
        return it != freshItems_.end() && now - it->second.at <= (turn == Turn::Wait ? kJustMs : kFreshMs);
    }

    void Sweep(uint64_t now)
    {
        swept_ = now;
        std::erase_if(known_, [&](const auto& e) { return now - e.second.last > kForgetMs; });
        std::erase_if(freshPieces_, [&](const auto& e) { return now > e.second.until; });
        std::erase_if(freshItems_, [&](const auto& e) { return now - e.second.at > kFreshMs; });
    }

    std::unordered_map<uint32_t, Seen> known_;
    std::unordered_map<uint32_t, Fresh> freshPieces_;
    std::unordered_map<Key, FreshItem, Hash> freshItems_;
    bool sameEntity_ = false; // a corpse's piece keeps its entity on the way into the bags
    std::unordered_map<uint64_t, Player> players_;
    std::vector<uint32_t> done_;
    std::vector<Stay> stays_;
    uint32_t gaveUp_ = 0;
    uint64_t swept_ = 0;
};

// A piece that was salvaged, for the message to its player. The host tells the player's game as
// "[Auto Loot] salvaged <item>:<rarity>:<level> ...", a line the chat never shows.
struct Done {
    uint32_t item = 0;
    int rarity = -1, level = 0; // keen::ItemRarity, -1: not known
};
inline constexpr std::string_view kDoneLine = "[Auto Loot] salvaged ";

inline std::string DoneLine(const Done* pieces, int count)
{
    std::string line(kDoneLine);
    for (int i = 0; i < count; ++i)
        line += (i ? " " : "") + std::to_string(pieces[i].item) + ":" + (pieces[i].rarity < 0 ? "?" : std::to_string(pieces[i].rarity)) + ":" + std::to_string(pieces[i].level);
    return line;
}

// False: another line. What cannot be read in it is left out.
inline bool ReadDone(std::string_view line, std::vector<Done>& out)
{
    if (line.substr(0, kDoneLine.size()) != kDoneLine) return false;
    line.remove_prefix(kDoneLine.size());
    while (!line.empty()) {
        const std::string_view piece = line.substr(0, line.find(' '));
        line.remove_prefix((std::min)(piece.size() + 1, line.size()));
        const size_t a = piece.find(':'), b = a == std::string_view::npos ? a : piece.find(':', a + 1);
        uint64_t item = 0, rarity = 0, level = 0;
        if (b == std::string_view::npos || !filters::detail::Number(piece.substr(0, a), 0xffffffffu, item) || !item ||
            !filters::detail::Number(piece.substr(b + 1), 255, level))
            continue;
        const bool known = filters::detail::Number(piece.substr(a + 1, b - a - 1), filters::Salvage::kRarities - 1, rarity);
        out.push_back({static_cast<uint32_t>(item), known ? static_cast<int>(rarity) : -1, static_cast<int>(level)});
    }
    return true;
}

} // namespace salvage
