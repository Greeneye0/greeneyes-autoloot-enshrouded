#pragma once
// The gear a player marked with K in Quick Deposit, for "Backpack Too" (salvage_rule.h) to leave alone. Their own game
// reads the marks from quick-deposit.ini and tells them to the world's host, in chat lines nobody sees:
//   /loot kept 1/2 3275567182x1@4.40 1803273188x1@4.53     item, how many of it (none: every one), which copies (rarity.level)
//   /loot kept 2/2 440470737x1@3.44
// No game code in here; tests/keep_marks_test.cpp covers all of it.
#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace keep_marks {

struct Mark {
    uint32_t item = 0, amount = 0; // 0: every one
    std::vector<uint16_t> copies;  // rarity << 8 | level; they are learned as Quick Deposit sees them, so some can be missing
    bool operator==(const Mark&) const = default;
};
using Marks = std::vector<Mark>;

constexpr std::string_view kTell = "kept";
constexpr size_t kLineMax = 400;
constexpr int kMaxParts = 64;

namespace detail {
inline bool Digits(std::string_view s, uint64_t max, uint64_t& out)
{
    if (s.empty() || s.size() > 10) return false;
    out = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        out = out * 10 + static_cast<uint64_t>(c - '0');
    }
    return out <= max;
}
inline bool Copy(std::string_view s, uint16_t& out) // "4.50"
{
    const size_t dot = s.find('.');
    uint64_t rarity = 0, level = 0;
    if (dot == s.npos || !Digits(s.substr(0, dot), 255, rarity) || !Digits(s.substr(dot + 1), 255, level)) return false;
    return out = static_cast<uint16_t>(rarity << 8 | level), true;
}
inline std::string_view Trim(std::string_view s)
{
    while (!s.empty() && static_cast<unsigned char>(s.front()) <= ' ') s.remove_prefix(1);
    while (!s.empty() && static_cast<unsigned char>(s.back()) <= ' ') s.remove_suffix(1);
    return s;
}
// The last word of s, with the blank before it taken off as well. Empty: only one word is left.
inline std::string_view LastWord(std::string_view& s)
{
    const size_t at = s.rfind(' ');
    if (at == s.npos) return {};
    const std::string_view word = s.substr(at + 1);
    s = Trim(s.substr(0, at));
    return word;
}
} // namespace detail

inline void Add(Marks& marks, Mark mark)
{
    for (Mark& have : marks)
        if (have.item == mark.item) { // two lists: what either keeps
            have.amount = have.amount && mark.amount ? have.amount + mark.amount : 0;
            have.copies.insert(have.copies.end(), mark.copies.begin(), mark.copies.end());
            return;
        }
    marks.push_back(std::move(mark));
}

// Quick Deposit's own list: "Ring of Mana #4054656787 x1 @4.50,Lockpick Scrapy". A mark without an item's number is for
// something that stacks, or from an old version and pinned to its item as soon as Quick Deposit sees it: left out.
inline void Parse(std::string_view list, Marks& out)
{
    while (!list.empty()) {
        const size_t comma = list.find(',');
        std::string_view entry = detail::Trim(list.substr(0, comma));
        list = comma == list.npos ? std::string_view() : list.substr(comma + 1);
        Mark mark;
        uint64_t number = 0;
        bool counted = false;
        while (true) {
            const std::string_view word = detail::LastWord(entry);
            if (word.empty()) break;
            uint16_t copy = 0;
            if (word[0] == '@' && detail::Copy(word.substr(1), copy)) mark.copies.insert(mark.copies.begin(), copy);
            else if ((word[0] == 'x' || word[0] == 'X') && !counted && detail::Digits(word.substr(1), 0xffffffffu, number)) mark.amount = static_cast<uint32_t>(number), counted = true;
            else {
                if (word[0] == '#' && detail::Digits(word.substr(1), 0xffffffffu, number)) mark.item = static_cast<uint32_t>(number);
                break;
            }
        }
        if (mark.item && !(counted && !mark.amount)) Add(out, std::move(mark));
    }
}

inline std::string Word(const Mark& mark)
{
    std::string s = std::to_string(mark.item);
    if (mark.amount) s += "x" + std::to_string(mark.amount);
    for (uint16_t copy : mark.copies) s += "@" + std::to_string(copy >> 8) + "." + std::to_string(copy & 0xff);
    return s;
}

// The chat lines that tell them; always at least one, for "none".
inline std::vector<std::string> Lines(const Marks& marks)
{
    std::vector<std::string> parts(1);
    for (const Mark& mark : marks) {
        const std::string word = Word(mark);
        if (!parts.back().empty() && parts.back().size() + word.size() + 1 > kLineMax) parts.emplace_back();
        parts.back() += " " + word;
    }
    for (size_t i = 0; i < parts.size(); ++i) parts[i] = "/loot " + std::string(kTell) + " " + std::to_string(i + 1) + "/" + std::to_string(parts.size()) + parts[i];
    return parts;
}

// What a player told, on the host. Told anew, the earlier marks hold until all of the new ones are there. A line that is
// missing or makes no sense: nothing is known any more.
class Told {
public:
    static constexpr uint64_t kAwayMs = 5000;

    const Marks& All() const { return marks_; }
    // For every look at the player's gear. Someone who was away can be back as another character, with other marks: what
    // was told before that no longer counts.
    bool Known(uint64_t now)
    {
        if (now - looked_ > kAwayMs) since_ = looked_;
        looked_ = now;
        return at_ > since_;
    }

    // One line, from "1/2" on. True: that was the last one.
    bool Take(std::string_view rest, uint64_t now)
    {
        if (!Next(rest)) return next_.clear(), marks_.clear(), at_ = 0, got_ = parts_ = 0, false;
        if (got_ != parts_) return false;
        marks_ = std::move(next_), next_.clear(), at_ = now, got_ = parts_ = 0;
        return true;
    }

private:
    bool Next(std::string_view rest)
    {
        rest = detail::Trim(rest);
        const size_t end = (std::min)(rest.find(' '), rest.size());
        const std::string_view head = rest.substr(0, end);
        rest = detail::Trim(rest.substr(end));
        const size_t slash = head.find('/');
        uint64_t part = 0, parts = 0;
        const bool fine = slash != head.npos && detail::Digits(head.substr(0, slash), kMaxParts, part) && detail::Digits(head.substr(slash + 1), kMaxParts, parts) && part && part <= parts;
        if (fine && part == 1) next_.clear(), got_ = 0, parts_ = static_cast<int>(parts);
        if (!fine || part != static_cast<uint64_t>(got_ + 1) || parts != static_cast<uint64_t>(parts_)) return false;
        while (!rest.empty()) {
            const size_t blank = (std::min)(rest.find(' '), rest.size());
            Mark mark;
            if (!One(rest.substr(0, blank), mark)) return false;
            Add(next_, std::move(mark));
            rest = detail::Trim(rest.substr(blank));
        }
        ++got_;
        return true;
    }
    static bool One(std::string_view word, Mark& out)
    {
        size_t at = (std::min)(word.find('@'), word.size());
        std::string_view head = word.substr(0, at);
        uint64_t number = 0;
        if (const size_t x = head.find('x'); x != head.npos) {
            if (!detail::Digits(head.substr(x + 1), 0xffffffffu, number) || !number) return false;
            out.amount = static_cast<uint32_t>(number);
            head = head.substr(0, x);
        }
        if (!detail::Digits(head, 0xffffffffu, number) || !number) return false;
        out.item = static_cast<uint32_t>(number);
        while (at < word.size()) {
            const size_t next = (std::min)(word.find('@', at + 1), word.size());
            uint16_t copy = 0;
            if (!detail::Copy(word.substr(at + 1, next - at - 1), copy)) return false;
            out.copies.push_back(copy);
            at = next;
        }
        return true;
    }
    Marks marks_, next_;
    uint64_t at_ = 0, looked_ = 0, since_ = 0; // when told, last looked, and last looked before the player was away
    int parts_ = 0, got_ = 0;
};

enum class Keep : uint8_t {
    No,
    Unsure, // its item is marked, but not all the marked copies are here to tell them apart: this one could be meant
    Yes,    // this very copy, or every one of the item
};

// Whether a piece is marked. Gear: anything with item, rarity and level; bags: everything the player carries and wears.
template <class Gear>
Keep Kept(const Marks& marks, const std::vector<Gear>& bags, const Gear& piece)
{
    for (const Mark& mark : marks) {
        if (mark.item != piece.item) continue;
        if (!mark.amount) return Keep::Yes;
        const auto meant = [&](const Gear& g) {
            return g.item == mark.item && g.rarity >= 0 && std::find(mark.copies.begin(), mark.copies.end(), static_cast<uint16_t>(g.rarity << 8 | (g.level & 0xff))) != mark.copies.end();
        };
        if (meant(piece)) return Keep::Yes;
        return static_cast<uint64_t>(std::count_if(bags.begin(), bags.end(), meant)) >= mark.amount ? Keep::No : Keep::Unsure;
    }
    return Keep::No;
}

} // namespace keep_marks
