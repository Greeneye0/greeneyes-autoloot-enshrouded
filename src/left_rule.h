#pragma once
// What auto loot leaves lying although the player may expect it to be taken: an item at its limit, anything at all while
// "only your list" has nothing on it, or a chest with a quest's object or a one-of-a-kind find in it. Its player is told,
// once in a while for each item or chest. What they left out on purpose (an item or a category on their list, gear below
// their level) is no news. No game types here: tests/left_test.cpp.
#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include "filters.h"

namespace left {

enum class Find : uint8_t { None, Unique, Quest }; // what "Quest Finds" is about

struct Left {
    uint32_t item = 0;           // 0: whatever it is, the player's list is empty, or it is a chest
    int64_t have = 0, limit = 0;
    uint32_t chest = 0;          // the chest (its entity) that stays shut, and what for
    Find find = Find::None;
};

inline constexpr float kNear = 5;                            // meters: only what the player stands at
inline constexpr uint64_t kAgainMs = 10 * 60 * 1000;         // the same item again
inline constexpr std::string_view kLine = "[Auto Loot] left "; // to a player who joined; a line the chat never shows

// Whether leaving this item is news for the player.
inline bool News(const filters::Player& p, uint32_t item, int category, bool currency, int64_t have, int64_t serverLimit, Left& out)
{
    if (!item) return false;
    if (!filters::WantsAnything(p)) return out = {}, true;
    if (!filters::Wanted(p, item, category)) return false;
    const int64_t limit = filters::LimitOf(p, item, currency, serverLimit);
    if (limit == filters::kNoLimit || have < limit) return false;
    return out = {item, have, limit}, true;
}

// Who was told what, and when.
class Told {
public:
    bool Due(uint64_t account, const Left& l, uint64_t now)
    {
        std::erase_if(told_, [&](const One& o) { return now - o.at >= kAgainMs; });
        for (const One& o : told_)
            if (o.account == account && o.item == l.item && o.limit == l.limit && o.chest == l.chest) return false;
        if (told_.size() >= 1024) told_.erase(told_.begin());
        told_.push_back({account, l.item, l.limit, l.chest, now});
        return true;
    }

private:
    struct One { uint64_t account; uint32_t item; int64_t limit; uint32_t chest; uint64_t at; };
    std::vector<One> told_;
};

// "<item>:<have>:<limit>", or "chest:<entity>:<Find>", which versions before 1.4.0 leave out.
inline std::string Line(const Left* items, int count)
{
    std::string line(kLine);
    for (int i = 0; i < count; ++i) {
        const Left& l = items[i];
        line += i ? " " : "";
        if (l.chest) line += "chest:" + std::to_string(l.chest) + ":" + std::to_string(static_cast<int>(l.find));
        else line += std::to_string(l.item) + ":" + std::to_string(l.have) + ":" + std::to_string(l.limit);
    }
    return line;
}

// False: another line. What cannot be read in it is left out.
inline bool Read(std::string_view line, std::vector<Left>& out)
{
    if (line.substr(0, kLine.size()) != kLine) return false;
    line.remove_prefix(kLine.size());
    while (!line.empty()) {
        const std::string_view one = line.substr(0, line.find(' '));
        line.remove_prefix((std::min)(one.size() + 1, line.size()));
        const size_t a = one.find(':'), b = a == std::string_view::npos ? a : one.find(':', a + 1);
        uint64_t item = 0, have = 0, limit = 0;
        if (b != std::string_view::npos && one.substr(0, a) == "chest") {
            if (filters::detail::Number(one.substr(a + 1, b - a - 1), 0xffffffffu, item) && item && filters::detail::Number(one.substr(b + 1), 2, limit) && limit)
                out.push_back({0, 0, 0, static_cast<uint32_t>(item), static_cast<Find>(limit)});
            continue;
        }
        if (b == std::string_view::npos || !filters::detail::Number(one.substr(0, a), 0xffffffffu, item) ||
            !filters::detail::Number(one.substr(a + 1, b - a - 1), INT64_MAX, have) || !filters::detail::Number(one.substr(b + 1), INT64_MAX, limit))
            continue;
        out.push_back({static_cast<uint32_t>(item), static_cast<int64_t>(have), static_cast<int64_t>(limit)});
    }
    return true;
}

} // namespace left
