#pragma once
// The item page's rules without any game code (tests/picker_test.cpp): what a click on an item, a category or a
// limit changes, and the reading of the host's answers.
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>
#include "filters.h"

namespace picker_model {

using filters::Player;
using filters::Rule;

// The limits the - and + of a stepper go through; "no limit" is above the highest.
inline constexpr int64_t kSteps[] = {1, 5, 10, 25, 50, 100, 200, 300, 500, 1000, 1500, 2000, 3000, 5000, 10000, 20000};

inline int64_t Step(int64_t from, int direction)
{
    constexpr int n = static_cast<int>(sizeof(kSteps) / sizeof(kSteps[0]));
    if (from == filters::kNoLimit) return direction < 0 ? kSteps[n - 1] : filters::kNoLimit;
    if (direction > 0) {
        for (int64_t s : kSteps)
            if (s > from) return s;
        return filters::kNoLimit;
    }
    for (int i = n - 1; i >= 0; --i)
        if (kSteps[i] < from) return kSteps[i];
    return kSteps[0];
}

// What an item would be without a rule of its own.
inline bool Inherited(const Player& p, int category)
{
    if (auto it = p.categories.find(category); it != p.categories.end() && it->second != Rule::None) return it->second == Rule::Take;
    return p.others != Rule::Leave;
}

// Each returns the token that makes the change ("" none needed); the caller applies it with filters::Edit.
inline std::string SetItem(const Player& p, uint32_t item, int category, bool take)
{
    if (filters::Wanted(p, item, category) == take) return {};
    return "I" + std::to_string(item) + (Inherited(p, category) == take ? "." : take ? "+" : "-");
}
inline std::string SetCategory(const Player& p, int category, bool take)
{
    if (Inherited(p, category) == take) return {};
    return "C" + std::to_string(category) + ((p.others != Rule::Leave) == take ? "." : take ? "+" : "-");
}

// One list, of what is not picked up (everything else is), or of the only things that are. "M" goes over to the other.
inline bool ListIsSkipped(const Player& p) { return p.others != Rule::Leave; }
inline bool Listed(const Player& p, uint32_t item)
{
    const auto it = p.items.find(item);
    return it != p.items.end() && it->second.rule == (ListIsSkipped(p) ? Rule::Leave : Rule::Take);
}
inline bool CategoryListed(const Player& p, int category)
{
    const auto it = p.categories.find(category);
    return it != p.categories.end() && it->second == (ListIsSkipped(p) ? Rule::Leave : Rule::Take);
}
// Can it still be added? (Not what is on the list, itself or with its whole category.)
inline bool CanAdd(const Player& p, uint32_t item, int category) { return filters::Wanted(p, item, category) == ListIsSkipped(p); }
inline std::string Add(const Player& p, uint32_t item, int category) { return SetItem(p, item, category, !ListIsSkipped(p)); }
inline std::string Remove(const Player& p, uint32_t item, int category) { return SetItem(p, item, category, ListIsSkipped(p)); }

// The advanced page's list. As it opens: only the player's own items, never the whole game's. A category: its usual loot.
// A search: whatever it finds, among all items of the game (in the category, if one is chosen then).
struct Row {
    bool own, named, usual, found; // has a rule or limit of its own; players know it by a name; usual loot; the search finds it
};
inline bool Shows(const Row& r, bool searching, bool category)
{
    if (searching) return r.found && (r.named || r.own);
    return r.own || (category && r.named && r.usual);
}

// The gear levels the - and + go through; 0 (any) is below the lowest.
inline int StepLevel(int from, int direction, int top)
{
    const int to = direction > 0 ? from / 5 * 5 + 5 : (from - 1) / 5 * 5;
    return from <= 0 && direction < 0 ? 0 : std::min(to, std::max(top, from));
}
inline std::string SetGearLevel(const Player& p, int level) { return level == p.gearLevel ? std::string() : "G" + std::to_string(level); }

// limit: kUnset goes back to the default.
inline std::string SetItemLimit(const Player& p, uint32_t item, bool currency, int64_t limit, int64_t serverLimit)
{
    auto it = p.items.find(item);
    const int64_t own = it == p.items.end() ? filters::kUnset : it->second.limit;
    const int64_t standard = filters::StandardLimit(p, currency, serverLimit);
    if (limit == standard) limit = filters::kUnset;
    if (limit == own) return {};
    return "I" + std::to_string(item) + "=" + (limit == filters::kUnset ? std::string(".") : std::to_string(limit));
}
inline std::string SetLimit(const Player& p, int64_t limit, int64_t serverLimit)
{
    if (limit == serverLimit) limit = filters::kUnset;
    if (limit == p.limit) return {};
    return "L" + (limit == filters::kUnset ? std::string(".") : std::to_string(limit));
}
// One step along filters::Tell; around: after the last one the first.
inline std::string SetTell(const Player& p, int by, bool around)
{
    const int now = static_cast<int>(p.tell), to = around ? (now + by + filters::kTells) % filters::kTells : std::clamp(now + by, 0, filters::kTells - 1);
    return to == now ? std::string() : "T" + std::to_string(to);
}
inline std::string ResetItem(const Player& p, uint32_t item)
{
    return p.items.count(item) ? "I" + std::to_string(item) + ".=." : std::string();
}

// Left because the player has enough of it, though it is wanted.
inline bool AtLimit(const Player& p, uint32_t item, int category, int64_t have, int64_t serverLimit)
{
    const bool currency = category == filters::kMoney;
    return filters::Wanted(p, item, category) && !filters::Takes(p, item, category, currency, have, serverLimit);
}

// The same list on Kiln's settings page (kiln_items.cpp; drawn by tools/kiln/ItemsPage.cs.in): what the player does there comes
// as lines, "add 17", "remove 17", "category 3" (on the list, or off it again), "turn" (to the other list), "limit 17 500"
// (0: no limit), "reset 17" (the default limit again). Returns the tokens that do it, one after the other. facts(item): its category, is it currency.
struct Facts { int category = -1; bool currency = false; };
template <class FactsOf>
inline std::vector<std::string> Wish(const Player& p, std::string_view wish, int64_t serverLimit, FactsOf facts)
{
    auto word = [&wish] {
        const size_t end = std::min(wish.find(' '), wish.size());
        const std::string_view w = wish.substr(0, end);
        wish.remove_prefix(std::min(end + 1, wish.size()));
        return w;
    };
    const std::string_view what = word(), which = word(), much = word();
    uint64_t id = 0, n = 0;
    std::vector<std::string> out;
    if (what == "turn") return {"M"};
    if (!filters::detail::Number(which, 0xffffffffu, id) || !wish.empty()) return out;
    const uint32_t item = static_cast<uint32_t>(id);
    if (what == "category") {
        if (id <= filters::kMaxCategory) out.push_back(SetCategory(p, static_cast<int>(id), !picker_model::Inherited(p, static_cast<int>(id))));
    } else if (item) {
        const Facts f = facts(item);
        if (what == "add") out.push_back(Add(p, item, f.category));
        else if (what == "remove") out.push_back(Remove(p, item, f.category));
        else if (what == "reset") out.push_back(SetItemLimit(p, item, f.currency, filters::kUnset, serverLimit));
        else if (what == "limit" && filters::detail::Number(much, static_cast<uint64_t>(filters::kMaxLimit), n))
            out.push_back(SetItemLimit(p, item, f.currency, static_cast<int64_t>(n), serverLimit));
    }
    std::erase(out, std::string());
    return out;
}

// And what the page shows, a line each: "mode skip" (everything is picked up but the list) or "mode only" (nothing but the
// list), "category 3 Tools" and "item 17" are on the list, "free 5 Rings" is a category
// that is not, "except 18" is not though its category is, "limit 17 500" has a limit of its own, "default 1000" for the rest,
// "full 17 1295 1000" is left because the player has 1295 of it and its limit is 1000 (full: what the host said they have).
template <class Kinds, class NameOf, class Full, class CategoryOf>
inline std::string Describe(const Player& p, int64_t serverLimit, const Kinds& kinds, NameOf categoryName, const Full& full, CategoryOf categoryOf)
{
    std::string out = ListIsSkipped(p) ? "mode skip\n" : "mode only\n";
    for (const int kind : kinds) out += (CategoryListed(p, kind) ? "category " : "free ") + std::to_string(kind) + " " + categoryName(kind) + "\n";
    for (const auto& [item, own] : p.items) {
        const std::string id = std::to_string(item);
        if (own.rule != Rule::None) out += (Listed(p, item) ? "item " : "except ") + id + "\n";
        if (own.limit != filters::kUnset) out += "limit " + id + " " + std::to_string(own.limit) + "\n";
    }
    for (const auto& [item, have] : full)
        if (const int c = categoryOf(item); AtLimit(p, item, c, have, serverLimit))
            out += "full " + std::to_string(item) + " " + std::to_string(have) + " " + std::to_string(filters::LimitOf(p, item, c == filters::kMoney, serverLimit)) + "\n";
    return out + "default " + std::to_string(filters::StandardLimit(p, false, serverLimit)) + "\n";
}

// An answer arriving in parts ("<part>/<parts> <tokens>"). True once it is complete: tokens has all of it.
struct Parts {
    int parts = 0, next = 1;
    std::string tokens;
    bool Add(std::string_view body)
    {
        const size_t end = body.find(' ');
        const std::string_view head = body.substr(0, end);
        const size_t slash = head.find('/');
        uint64_t part = 0, count = 0;
        if (slash == std::string_view::npos || !filters::detail::Number(head.substr(0, slash), 100000, part) ||
            !filters::detail::Number(head.substr(slash + 1), 100000, count) || !part || part > count)
            return false;
        if (part == 1) parts = static_cast<int>(count), next = 1, tokens.clear();
        if (static_cast<int>(part) != next || static_cast<int>(count) != parts) return parts = 0, next = 1, false; // a part is missing
        if (end != std::string_view::npos) tokens += ' ', tokens += body.substr(end + 1);
        if (next++ < parts) return false;
        parts = 0, next = 1;
        return true;
    }
};

// The list ("<serial>", then its parts). True once it is complete: player and server limit set.
struct Reader {
    Parts all;
    bool tells = true; // the host can be told how often it says that an item is at its limit (from 1.5.2 on)
    bool Add(std::string_view body, Player& player, int64_t& serverLimit)
    {
        const size_t space = body.find(' ');
        if (space == std::string_view::npos || !all.Add(body.substr(space + 1))) return false;
        Player fresh;
        int64_t limit = serverLimit;
        filters::EditAll(fresh, all.tokens, &limit);
        player = fresh;
        serverLimit = limit;
        tells = all.tokens.find(" T") != std::string::npos;
        return true;
    }
};

// "17:1295 18:3": how many the player has of each item.
template <class Each>
inline void Counts(std::string_view s, Each each)
{
    for (size_t at = 0; at < s.size();) {
        const size_t end = std::min(s.find(' ', at), s.size());
        const std::string_view pair = s.substr(at, end - at);
        const size_t colon = pair.find(':');
        uint64_t id = 0, n = 0;
        if (colon != std::string_view::npos && filters::detail::Number(pair.substr(0, colon), 0xffffffffu, id) &&
            filters::detail::Number(pair.substr(colon + 1), 0xffffffffu, n))
            each(static_cast<uint32_t>(id), static_cast<int64_t>(n));
        at = end + 1;
    }
}

// Tokens packed into "/loot set ..." lines of at most size bytes.
inline std::vector<std::string> SetLines(const std::vector<std::string>& tokens, size_t size)
{
    std::vector<std::string> out;
    for (const std::string& t : tokens) {
        if (out.empty() || out.back().size() + 1 + t.size() > size) out.emplace_back("/loot set");
        out.back() += ' ';
        out.back() += t;
    }
    return out;
}

} // namespace picker_model
