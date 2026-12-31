#pragma once
// What auto loot leaves lying although the player may expect it to be taken: an item at its limit, anything at all while
// "only your list" has nothing on it, or a chest with a quest's object or a one-of-a-kind find in it. Its player is told,
// once in a while for each item or chest. What they left out on purpose (an item or a category on their list, gear below
// their level) is no news. The same way they are told that it rests while they tame an animal. How often they hear of an
// item at its limit is theirs to say (filters::Tell). No game types here: tests/left_test.cpp.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>
#include "filters.h"

namespace left {

enum class Find : uint8_t { None, Unique, Quest, Taming }; // what "Quest Finds" is about; Taming: no chest at all, but an animal they tame

struct Left {
    uint32_t item = 0;           // 0: whatever it is, the player's list is empty, or it is a chest
    int64_t have = 0, limit = 0;
    uint32_t chest = 0;          // the chest (its entity) that stays shut, and what for
    Find find = Find::None;
};

inline constexpr Left kTaming{0, 0, 0, 1, Find::Taming}; // (no chest is entity 1)
inline constexpr float kNear = 5;                            // meters: only what the player stands at
inline constexpr uint64_t kAgainMs = 10 * 60 * 1000;         // the same item again
inline constexpr uint64_t kAwayMs = 60 * 1000;               // not in the world for that long: the next time is another session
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

// So little of it that being at the limit again is news: a tenth less. Right below the limit would not do: whoever builds uses
// up a few and picks them up again all the time.
inline bool UsedUp(int64_t have, int64_t limit) { return have <= limit - (std::max<int64_t>)(1, limit / 10); }

// Who was told what, and when.
class Told {
public:
    // Whether they are told now; if so, that is remembered. how: about an item at its limit. Everything else comes back after a while.
    bool Due(uint64_t account, const Left& l, uint64_t now, filters::Tell how = filters::Tell::Always)
    {
        const bool limit = l.item != 0;
        if (limit && how == filters::Tell::Never) return false;
        std::erase_if(told_, [&](const auto& t) { return !std::get<1>(t.first) && now - t.second.at >= kAgainMs; }); // (not the items)
        const auto key = std::make_tuple(account, l.item, l.chest);
        const uint32_t session = SessionOf(account);
        if (const auto it = told_.find(key); it != told_.end() && it->second.limit == l.limit) {
            const One& o = it->second;
            const bool rested = !o.at || now - o.at >= kAgainMs;
            const bool again = !limit || how == filters::Tell::Always ? rested : (how == filters::Tell::Session && o.session != session) || (o.usedUp && rested);
            if (!again) return false;
        } else if (it == told_.end() && told_.size() >= kMost) {
            told_.erase(std::min_element(told_.begin(), told_.end(), [](const auto& x, const auto& y) { return x.second.at < y.second.at; }));
        }
        const bool keep = limit && how == filters::Tell::Once;
        told_[key] = {l.limit, now, session, false, keep};
        changed_ |= keep;
        return true;
    }

    // They are in the world (called about once a second). True: there are items to look at.
    bool Here(uint64_t account, uint64_t now)
    {
        Session& s = sessions_[account];
        if (!s.number || now - s.seen >= kAwayMs) ++s.number;
        s.seen = now;
        const auto it = told_.lower_bound(std::make_tuple(account, uint32_t(1), uint32_t(0)));
        return it != told_.end() && std::get<0>(it->first) == account;
    }

    // What became of the items they were told of. have(item): how many they have, known for sure.
    template <class Have>
    void Look(uint64_t account, filters::Tell how, Have have)
    {
        for (auto it = told_.lower_bound(std::make_tuple(account, uint32_t(1), uint32_t(0))); it != told_.end() && std::get<0>(it->first) == account; ++it) {
            One& o = it->second;
            const bool usedUp = o.usedUp || UsedUp(have(std::get<1>(it->first)), o.limit), keep = how == filters::Tell::Once && !usedUp;
            changed_ |= keep != o.keep;
            o.usedUp = usedUp, o.keep = keep;
        }
    }

    // "Only once" outlives the game: "<account> <item> <limit>" for each.
    bool Changed() { return std::exchange(changed_, false); }
    std::string Text() const
    {
        std::string out;
        for (const auto& [key, o] : told_) {
            if (!o.keep) continue;
            char line[64];
            snprintf(line, sizeof(line), "%llX %u %lld\n", static_cast<unsigned long long>(std::get<0>(key)), std::get<1>(key), static_cast<long long>(o.limit));
            out += line;
        }
        return out;
    }
    void Read(const std::string& text)
    {
        for (size_t at = 0; at < text.size() && told_.size() < kMost;) {
            const size_t end = (std::min)(text.find('\n', at), text.size());
            unsigned long long account = 0;
            unsigned item = 0;
            long long limit = 0;
            if (sscanf_s(text.substr(at, end - at).c_str(), "%llX %u %lld", &account, &item, &limit) == 3 && account && item && limit > 0)
                told_.emplace(std::make_tuple(uint64_t(account), uint32_t(item), uint32_t(0)), One{limit, 0, 0, false, true});
            at = end + 1;
        }
    }

private:
    static constexpr size_t kMost = 8192;
    struct One { int64_t limit = 0; uint64_t at = 0; uint32_t session = 0; bool usedUp = false, keep = false; }; // at 0: before the game was started
    struct Session { uint32_t number = 0; uint64_t seen = 0; };
    uint32_t SessionOf(uint64_t account) const
    {
        const auto it = sessions_.find(account);
        return it == sessions_.end() ? 0 : it->second.number;
    }
    std::map<std::tuple<uint64_t, uint32_t, uint32_t>, One> told_; // account, item, chest
    std::map<uint64_t, Session> sessions_;
    bool changed_ = false;
};

// "<item>:<have>:<limit>", or "chest:<entity>:<Find>", which versions before 1.4.0 leave out (Find::Taming: before 1.5.2).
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
            if (filters::detail::Number(one.substr(a + 1, b - a - 1), 0xffffffffu, item) && item && filters::detail::Number(one.substr(b + 1), static_cast<uint64_t>(Find::Taming), limit) && limit)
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
