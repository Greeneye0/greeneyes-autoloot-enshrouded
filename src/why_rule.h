#pragma once
// Why auto loot leaves what lies in the corpse or chest a player has open. Only the host knows (it has the player's list,
// counts what they own and does the looting), so the player's game asks it: "/loot why <entity>", a line the chat never
// shows, and the answer is one too. The item details of the game's loot window show it. No game types here:
// tests/why_test.cpp.
#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include "filters.h"
#include "left_rule.h"

namespace why {

// Numbers in the line: only ever add to the end.
enum class Reason : uint8_t {
    None,
    Taken,     // nothing: auto loot rests while the window is open
    ServerOff, // enabled=off in the host's autoloot.ini
    Off,       // the player switched it off
    Visitor,   // the game lets them change nothing in this world
    Corpses, Chests, Halls, Bosses, Bases, Quest, Unique, // a setting of theirs
    Other,     // neither a corpse nor a world chest: auto loot never empties it
    Skipped,   // on their list of what is left
    SkippedKind, // its category is; a: which
    NotListed, // only what is on their list is taken
    Limit,     // a: how many they have, b: their limit
    Gear,      // a: its level, b: the lowest they take
    Radius,    // a: theirs, in tenths of a meter
    Full,      // it was tried, and is still there
    BasesSimilar, // as Bases: only what is harvested by hand there, and its like
    Taming,    // they tame an animal
    Count
};

struct Said {
    uint32_t item = 0; // 0: whatever is in there
    Reason reason = Reason::None;
    int64_t a = 0, b = 0;
};

// What is open, and who opened it.
struct Place {
    bool off = false, visitor = false;
    bool corpse = false, chest = false;
    bool halls = false, boss = false, inBase = false;
    bool taming = false; // it rests while they tame an animal
    left::Find find = left::Find::None;
    float away = 0; // meters
    int tries = 0;  // to take what is in there now
};

// What holds for all that is in there; Reason::None: each item has its own.
inline Reason OfPlace(const Place& p, const filters::Looting& how)
{
    const Reason open = p.taming ? Reason::Taming : Reason::None; // the last thing to say: it is over in a moment
    if (p.off) return Reason::Off;
    if (p.visitor) return Reason::Visitor;
    if (!p.corpse && !p.chest) return Reason::Other;
    if (!how.on[p.corpse ? filters::kCorpses : filters::kChests]) return p.corpse ? Reason::Corpses : Reason::Chests;
    if (p.inBase && !how.on[filters::kBases]) return how.on[filters::kSimilar] ? Reason::BasesSimilar : Reason::Bases;
    if (p.corpse) return p.boss && !how.on[filters::kBosses] ? Reason::Bosses : open;
    if (p.halls && !how.on[filters::kHalls]) return Reason::Halls;
    if (p.find != left::Find::None && !how.on[filters::kFinds]) return p.find == left::Find::Quest ? Reason::Quest : Reason::Unique;
    return open;
}

// The item's own: Reason::Taken exactly when auto loot takes it (lists::Judge::Takes).
inline Said OfItem(const filters::Player& p, uint32_t item, int kind, bool currency, int64_t have, int64_t usual, const filters::Piece& piece)
{
    if (!filters::Wanted(p, item, kind)) {
        if (const auto own = p.items.find(item); own != p.items.end() && own->second.rule == filters::Rule::Leave) return {item, Reason::Skipped};
        if (const auto own = p.categories.find(kind); own != p.categories.end() && own->second == filters::Rule::Leave) return {item, Reason::SkippedKind, kind};
        return {item, Reason::NotListed};
    }
    if (const int64_t limit = filters::LimitOf(p, item, currency, usual); limit != filters::kNoLimit && have >= limit) return {item, Reason::Limit, have, limit};
    if (filters::LeavesGear(p, kind, piece)) return {item, Reason::Gear, piece.level, p.gearLevel};
    return {item, Reason::Taken};
}

inline constexpr float kReach = 0.3f; // what lies on the edge of the radius counts as inside
inline constexpr int kTried = 2;      // the first try may still be on its way

// An item nothing speaks against, lying there.
inline Said InPlace(const Said& s, const Place& p, const filters::Looting& how)
{
    if (s.reason != Reason::Taken) return s;
    if (p.away > how.Meters() + kReach) return {s.item, Reason::Radius, how.radius};
    if (p.tries >= kTried) return {s.item, Reason::Full};
    return s;
}

inline constexpr std::string_view kAsk = "why ";              // after "/loot "
inline constexpr std::string_view kLine = "[Auto Loot] why "; // "<entity> <item>:<Reason>:<a>:<b> ..."

inline std::string Line(uint32_t entity, const std::vector<Said>& said)
{
    std::string line = std::string(kLine) + std::to_string(entity);
    for (const Said& s : said) {
        const auto number = [](int64_t v) { return std::to_string(std::clamp<int64_t>(v, 0, 9999999999)); };
        line += " " + std::to_string(s.item) + ":" + std::to_string(static_cast<int>(s.reason)) + ":" + number(s.a) + ":" + number(s.b);
    }
    return line;
}

// False: another line. A reason this version doesn't know is left out.
inline bool Read(std::string_view line, uint32_t& entity, std::vector<Said>& out)
{
    if (line.substr(0, kLine.size()) != kLine) return false;
    line.remove_prefix(kLine.size());
    entity = 0;
    for (bool first = true; !line.empty(); first = false) {
        std::string_view one = line.substr(0, line.find(' '));
        line.remove_prefix((std::min)(one.size() + 1, line.size()));
        uint64_t v[4]{};
        if (first) {
            if (filters::detail::Number(one, 0xffffffffu, v[0])) entity = static_cast<uint32_t>(v[0]);
            continue;
        }
        int n = 0;
        for (bool more = true; more && n < 4; ++n) {
            const size_t at = one.find(':');
            more = at != std::string_view::npos;
            if (!filters::detail::Number(one.substr(0, at), n ? INT64_MAX : 0xffffffffu, v[n])) break;
            one.remove_prefix(more ? at + 1 : one.size());
        }
        if (n != 4 || !one.empty() || !v[1] || v[1] >= static_cast<uint64_t>(Reason::Count)) continue;
        out.push_back({static_cast<uint32_t>(v[0]), static_cast<Reason>(v[1]), static_cast<int64_t>(v[2]), static_cast<int64_t>(v[3])});
    }
    return true;
}

// What was said of an item. Of two pieces of the same gear, the one that stays.
inline const Said* Find(const std::vector<Said>& said, uint32_t item)
{
    const Said* found = nullptr;
    for (const Said& s : said)
        if ((!s.item || s.item == item) && (!found || found->reason == Reason::Taken)) found = &s;
    return found;
}

} // namespace why
