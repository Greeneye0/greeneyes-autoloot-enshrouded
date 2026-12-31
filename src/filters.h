#pragma once
// How auto loot works for a player, which items it takes for them, and how many: all of it the player's own. No game
// code in here, so tests/filters_test.cpp covers all of it.
//
// What a player never set is as autoloot.ini on the host says (Looting, limit=).
//
// An item's own rule decides first, then its category's, then the player's rule for everything else (taken unless
// they say otherwise). So a player has a list of what is left, or, when everything else is left, of the only things that
// are taken: two lists, of which the one not in use is kept for later. A limit stops an item once the player has that many in the backpack and in all bases' storage
// together: the item's own limit, else the player's default, else limit= in autoloot.ini (1000).
// 0 is no limit.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace filters {

enum class Rule : uint8_t { None, Take, Leave };

constexpr int64_t kUnset = -1;
constexpr int64_t kNoLimit = 0;
constexpr int64_t kDefaultLimit = 1000;
constexpr int64_t kMaxLimit = 9999999;
constexpr int kMaxCategory = 63;

struct ItemRule {
    Rule rule = Rule::None;
    int64_t limit = kUnset;
    bool Empty() const { return rule == Rule::None && limit == kUnset; }
};

// Salvaging the gear auto loot picks up: only up to this rarity (keen::ItemRarity) and up to this level.
struct Salvage {
    static constexpr int kRarities = 5;
    static constexpr int kMaxLevel = 255, kAnyLevel = 0;
    bool on = false;
    int rarity = 1; // uncommon
    int level = 10;
    bool backpack = false; // and all other gear in the backpack that fits both, however it got there
    bool operator==(const Salvage&) const = default;
};
inline constexpr const char* kRarityNames[Salvage::kRarities] = {"common", "uncommon", "rare", "epic", "legendary"};

inline bool ParseRarity(std::string_view s, int& out)
{
    for (int i = 0; i < Salvage::kRarities; ++i)
        if (s == kRarityNames[i]) return out = i, true;
    return false;
}

inline bool Salvages(const Salvage& s, int rarity, int level)
{
    return s.on && rarity >= 0 && rarity <= s.rarity && (s.level == Salvage::kAnyLevel || level <= s.level);
}

// What auto loot does, and how far it reaches.
// kHalls: of the chests, those in the Hollow Halls too. kFinds: what a quest asks for and what is found nowhere else, wherever
// it stands or lies; off: it is left for the player's own hands. kSimilar: with kBases off, a plant harvested there by hand
// brings in the others like it, and so does a tame animal (similar_rule.h). kTaming: it rests while they tame an animal, and
// leaves thrown bait (taming_rule.h). kSight: of the chests, only those the character could see from where it stands.
enum Way { kLoose, kCorpses, kHarvestables, kBosses, kBases, kChests, kBreak, kHalls, kFinds, kSimilar, kTaming, kSight, kWays };
struct WayName { char token; const char* line; }; // in a token, and in the file
inline constexpr WayName kWayNames[kWays] = {{'L', "loose loot"}, {'C', "corpses"}, {'H', "harvestables"}, {'B', "bosses"}, {'I', "inside bases"}, {'X', "chests"}, {'S', "smashing"}, {'D', "hollow halls chests"}, {'Q', "quest and unique finds"}, {'P', "harvest similar"}, {'T', "pause while taming"}, {'V', "chests in sight only"}};
constexpr int kMinRadius = 10, kMaxRadius = 500; // in tenths of a meter, as everywhere here

struct Looting {
    int radius = 50;
    bool on[kWays] = {true, true, false, true, true, false, false, true, false, false, true, false};
    float Meters() const { return radius * 0.1f; }
    bool operator==(const Looting&) const = default;
};

// A player's own choices of it. Unset ones follow the host's.
struct Choices {
    int radius = 0;                      // 0: unset
    Rule on[kWays] = {};                 // Take: on, Leave: off, None: unset
    bool operator==(const Choices&) const = default;
};

inline Looting With(const Choices& own, Looting usual)
{
    if (own.radius) usual.radius = own.radius;
    for (int i = 0; i < kWays; ++i)
        if (own.on[i] != Rule::None) usual.on[i] = own.on[i] == Rule::Take;
    return usual;
}

inline std::string Meters(int radius)
{
    return std::to_string(radius / 10) + (radius % 10 ? "." + std::to_string(radius % 10) : std::string());
}

// How often a player is told that an item stays because they have enough of it: each item once in ten minutes, once from
// entering the world to leaving it, only once, or not at all. The two in the middle start over for an item the player has
// used up a good part of since (left_rule.h).
enum class Tell : uint8_t { Always, Session, Once, Never };
constexpr int kTells = 4;
constexpr Tell kUsualTell = Tell::Session; // for whoever has not chosen (up to 1.5.1 everybody had Always)
inline constexpr const char* kTellNames[kTells] = {"always", "session", "once", "never"};

inline bool ParseTell(std::string_view s, Tell& out)
{
    for (int i = 0; i < kTells; ++i)
        if (s == kTellNames[i]) return out = static_cast<Tell>(i), true;
    return false;
}

struct Player {
    std::map<uint32_t, ItemRule> items;
    std::map<int, Rule> categories;
    std::map<uint32_t, Rule> otherItems; // the list not in use: of what is left while only what is listed is taken, or the other way round
    std::map<int, Rule> otherCategories;
    Rule others = Rule::None;
    int64_t limit = kUnset;
    int gearLevel = 0;             // gear below it is left, or only taken to be salvaged; 0: any
    Salvage salvage;
    Choices choices;
    Tell tell = kUsualTell;        // about items at their limit
    std::vector<std::string> kept; // lines of their section this version doesn't know: written back as they are

    bool Empty() const { return items.empty() && categories.empty() && otherItems.empty() && otherCategories.empty() && others == Rule::None && limit == kUnset && !gearLevel && salvage == Salvage{} && choices == Choices{} && tell == kUsualTell && kept.empty(); }
};

inline bool Wanted(const Player& p, uint32_t item, int category)
{
    if (auto it = p.items.find(item); it != p.items.end() && it->second.rule != Rule::None)
        return it->second.rule == Rule::Take;
    if (auto it = p.categories.find(category); it != p.categories.end() && it->second != Rule::None)
        return it->second == Rule::Take;
    return p.others != Rule::Leave;
}

// False: whatever the item, it is left ("only your list", with nothing on it).
inline bool WantsAnything(const Player& p)
{
    if (p.others != Rule::Leave) return true;
    for (const auto& [item, own] : p.items)
        if (own.rule == Rule::Take) return true;
    for (const auto& [category, rule] : p.categories)
        if (rule == Rule::Take) return true;
    return false;
}

// Whether an item is a currency, by its id or the game's name for it. The game files runes under materials and only the
// skill point under its category Currency; what the three share is "Token" in their names.
inline bool IsCurrency(uint32_t item, int category, std::string_view name)
{
    constexpr uint32_t kRunes = 1101501148u, kLegendaryRunes = 2835143812u;
    constexpr int kCurrency = 11; // keen::ItemCategory
    return item == kRunes || item == kLegendaryRunes || category == kCurrency || name.starts_with("Token_") || name.find("_Token_") != name.npos;
}

// By what the game calls it inside ("Lockpick_Scrapy_T0-T4", "Lockpick_Ancient_T7").
inline bool IsLockpick(std::string_view name) { return name.starts_with("Lockpick_") || name.starts_with("_Lockpick_"); }

// What an item counts as in a player's rules: keen::ItemCategory, except where the game throws things together that a
// player would tell apart. Those have numbers of their own, by what the game calls the items.
enum Kind { kNoItem = 0, kArmor = 1, kWeapons = 2, kTools = 3, kBuilding = 6, kConsumables = 7, kAmmunition = 8, kMoney = 11, kCollectibles = 12, kBait = 32, kRings, kShields, kSeedlings, kFood };

inline int KindOf(uint32_t item, int category, std::string_view name)
{
    if (name.starts_with("_")) name.remove_prefix(1); // (items the game no longer uses)
    auto has = [&](std::string_view word) { return name.find(word) != name.npos; };
    auto starts = [&](std::initializer_list<std::string_view> words) {
        return std::any_of(words.begin(), words.end(), [&](std::string_view w) { return name.starts_with(w); });
    };
    if (IsCurrency(item, category, name)) return kMoney; // (runes are materials to the game)
    if (has("FishingBait") || has("_Bait")) return kBait; // (for fish it is ammunition, for animals their food)
    // in the game's item table, but nothing a player ever holds: looks from the barber, moves, what enemies and traps shoot,
    // the shapes the construction hammer builds
    if (starts({"Icon_", "Ability_", "Ammo_Enemy_", "Ammo_Trap_", "Ammo_Consumable_", "Weapon_Unarmed_", "BuildTool_Block_Remove", "quest_reward_icon"})) return kNoItem;
    const bool blueprint = category == 10, building = category == kBuilding;
    if (starts({"Key_", "Lockpick_"}) || (starts({"Tool_"}) && (category == kWeapons || building || blueprint))) return kTools; // (pickaxes, rakes, the hammer)
    if (blueprint || starts({"Blueprint_"})) return kNoItem;
    if (starts({"Consumable_"}) && (category == kWeapons || building)) return kConsumables; // (what is thrown or set off)
    if (category == kArmor) return starts({"Ring_"}) ? kRings : starts({"Shield_", "Craft_Shield_"}) ? kShields : kArmor;
    if (building) return has("Seedling_") ? kSeedlings : starts({"Collection_"}) ? kCollectibles : kBuilding;
    if (category == kConsumables && starts({"Food_"})) return kFood;
    return category;
}
inline bool IsGear(int kind) { return kind == kArmor || kind == kWeapons || kind == kRings || kind == kShields; }

// A piece of gear as it lies there. Level 0: not known, or it has none.
struct Piece {
    int level = 0, rarity = -1;
    bool salvageable = false; // and there is salvaging in this game
};

// Too low for the player: left, unless salvaging takes care of it.
inline bool LeavesGear(const Player& p, int kind, const Piece& piece)
{
    if (!p.gearLevel || piece.level <= 0 || piece.level >= p.gearLevel || !IsGear(kind)) return false;
    return !(piece.salvageable && Salvages(p.salvage, piece.rarity, piece.level));
}

// The limit of an item that has none of its own. Runes and other currency never stop at a limit meant for everything.
inline int64_t StandardLimit(const Player& p, bool currency, int64_t serverLimit)
{
    if (currency) return kNoLimit;
    return p.limit != kUnset ? p.limit : serverLimit;
}

inline int64_t LimitOf(const Player& p, uint32_t item, bool currency, int64_t serverLimit)
{
    if (auto it = p.items.find(item); it != p.items.end() && it->second.limit != kUnset)
        return it->second.limit;
    return StandardLimit(p, currency, serverLimit);
}

inline bool Takes(const Player& p, uint32_t item, int category, bool currency, int64_t have, int64_t serverLimit)
{
    if (!Wanted(p, item, category))
        return false;
    const int64_t limit = LimitOf(p, item, currency, serverLimit);
    return limit == kNoLimit || have < limit;
}

// ---- edits and the list as it travels in chat lines ----------------------------------------------------------------
//
//   O- O+ O.              everything else: leave, take, no rule
//   M                     the other list (what is left, or the only things taken); this one is kept as it is
//   AC9- AI123+           the list not in use, as C and I
//   G20 G0                gear below this level is left, or only taken to be salvaged (0: any level)
//   L500 L0 L.            the player's default limit (0: none), or the host's again
//   C9- C9+ C9.           a category
//   I123- I123+ I123.     an item (. also clears nothing else: its limit stays)
//   I123=500 I123=0 I123=.  an item's limit
//   S+ S- SR2 SL10 SL0    salvaging looted gear: on, off, the highest rarity (0..4) and level (0: any)
//   SB+ SB-               and what else is in the backpack: too, or not
//   WR75 WR.              how auto loot works: the radius in tenths of a meter, or the host's again
//   WL+ WL- WL.           loose loot on, off, the host's; WC corpses, WH harvestables, WB bosses, WI inside bases, WX chests,
//                         WS smashing barrels, crates and furniture, WD chests in the Hollow Halls, WQ quest and unique finds,
//                         WP harvesting what is like a plant harvested by hand in a base, while WI is off
//                         WT resting while they tame an animal, WV only the chests in sight
//   T0 .. T3              how often they are told of an item at its limit (Tell). Always in a list: so the window knows that the host
//                         can do it
//   D1000                 what the limit is for players who set none (only in a list: the host's to say)
//   X                     forget everything (the player's list starts over)

namespace detail {
inline bool Number(std::string_view s, uint64_t max, uint64_t& out)
{
    if (s.empty() || s.size() > 10) return false;
    uint64_t v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        v = v * 10 + static_cast<uint64_t>(c - '0');
    }
    if (v > max) return false;
    out = v;
    return true;
}
inline bool Sign(char c, Rule& out)
{
    if (c == '+') return out = Rule::Take, true;
    if (c == '-') return out = Rule::Leave, true;
    if (c == '.') return out = Rule::None, true;
    return false;
}
inline bool Limit(std::string_view s, int64_t& out)
{
    if (s == ".") return out = kUnset, true;
    uint64_t v = 0;
    if (!Number(s, static_cast<uint64_t>(kMaxLimit), v)) return false;
    return out = static_cast<int64_t>(v), true;
}
inline char SignOf(Rule r) { return r == Rule::Take ? '+' : r == Rule::Leave ? '-' : '.'; }
} // namespace detail

// What was left is taken and the other way round, each with its own list. Limits belong to neither.
inline void Turn(Player& p)
{
    std::map<uint32_t, Rule> now;
    for (auto it = p.items.begin(); it != p.items.end();) {
        if (it->second.rule != Rule::None) now[it->first] = it->second.rule;
        it->second.rule = Rule::None;
        it = it->second.Empty() ? p.items.erase(it) : std::next(it);
    }
    for (const auto& [id, rule] : p.otherItems) p.items[id].rule = rule;
    p.otherItems = std::move(now);
    std::swap(p.categories, p.otherCategories);
    p.others = p.others == Rule::Leave ? Rule::None : Rule::Leave;
}

// Applies one token. serverLimit: where a D token of a list goes, null for a player's edits. False: not understood.
inline bool Edit(Player& p, std::string_view t, int64_t* serverLimit = nullptr)
{
    if (t.empty()) return false;
    const char kind = t[0];
    const std::string_view rest = t.substr(1);
    if (kind == 'X' && rest.empty()) {
        const auto kept = p.kept;
        const Salvage salvage = p.salvage; // none of these is part of the item list
        const Choices choices = p.choices;
        const int gearLevel = p.gearLevel;
        const Tell tell = p.tell;
        p = Player{};
        p.kept = kept;
        p.salvage = salvage;
        p.choices = choices;
        p.gearLevel = gearLevel;
        p.tell = tell;
        return true;
    }
    if (kind == 'M') return rest.empty() && (Turn(p), true);
    if (kind == 'G') {
        uint64_t v = 0;
        return detail::Number(rest, Salvage::kMaxLevel, v) && (p.gearLevel = static_cast<int>(v), true);
    }
    if (kind == 'T') {
        uint64_t v = 0;
        return detail::Number(rest, kTells - 1, v) && (p.tell = static_cast<Tell>(v), true);
    }
    if (kind == 'A') {
        uint64_t id = 0;
        Rule r{};
        if (rest.size() < 3 || !detail::Sign(rest.back(), r)) return false;
        const std::string_view number = rest.substr(1, rest.size() - 2);
        auto keep = [r](auto& list, auto key) { return r == Rule::None ? (void)list.erase(key) : (void)(list[key] = r), true; };
        if (rest[0] == 'C') return detail::Number(number, kMaxCategory, id) && keep(p.otherCategories, static_cast<int>(id));
        return rest[0] == 'I' && detail::Number(number, 0xffffffffu, id) && id && keep(p.otherItems, static_cast<uint32_t>(id));
    }
    if (kind == 'O') return rest.size() == 1 && detail::Sign(rest[0], p.others);
    if (kind == 'L') return detail::Limit(rest, p.limit);
    if (kind == 'D') {
        int64_t v = 0;
        if (!serverLimit || !detail::Limit(rest, v) || v == kUnset) return false;
        return *serverLimit = v, true;
    }
    if (kind == 'W') {
        if (rest.empty()) return false;
        if (rest[0] == 'R') {
            if (rest == "R.") return p.choices.radius = 0, true;
            uint64_t v = 0;
            if (!detail::Number(rest.substr(1), kMaxRadius, v) || v < kMinRadius) return false;
            return p.choices.radius = static_cast<int>(v), true;
        }
        for (int i = 0; i < kWays; ++i)
            if (rest[0] == kWayNames[i].token) return rest.size() == 2 && detail::Sign(rest[1], p.choices.on[i]);
        return false;
    }
    if (kind == 'S') {
        if (rest == "+" || rest == "-") return p.salvage.on = rest == "+", true;
        if (rest == "B+" || rest == "B-") return p.salvage.backpack = rest == "B+", true;
        uint64_t v = 0;
        const bool rarity = !rest.empty() && rest[0] == 'R', level = !rest.empty() && rest[0] == 'L';
        if ((!rarity && !level) || !detail::Number(rest.substr(1), rarity ? Salvage::kRarities - 1 : Salvage::kMaxLevel, v)) return false;
        (rarity ? p.salvage.rarity : p.salvage.level) = static_cast<int>(v);
        return true;
    }
    if (kind == 'C') {
        uint64_t id = 0;
        Rule r{};
        if (rest.size() < 2 || !detail::Number(rest.substr(0, rest.size() - 1), kMaxCategory, id) || !detail::Sign(rest.back(), r)) return false;
        if (r == Rule::None) p.categories.erase(static_cast<int>(id));
        else p.categories[static_cast<int>(id)] = r;
        return true;
    }
    if (kind == 'I') {
        const size_t eq = rest.find('=');
        std::string_view head = rest.substr(0, eq == std::string_view::npos ? rest.size() : eq);
        Rule r{};
        const bool sign = !head.empty() && detail::Sign(head.back(), r);
        if (sign) head.remove_suffix(1);
        uint64_t id = 0;
        int64_t limit = kUnset;
        if ((!sign && eq == std::string_view::npos) || !detail::Number(head, 0xffffffffu, id) || !id) return false;
        if (eq != std::string_view::npos && !detail::Limit(rest.substr(eq + 1), limit)) return false;
        ItemRule& rule = p.items[static_cast<uint32_t>(id)];
        if (sign) rule.rule = r;
        if (eq != std::string_view::npos) rule.limit = limit;
        if (rule.Empty()) p.items.erase(static_cast<uint32_t>(id));
        return true;
    }
    return false;
}

// Every token of a line separated by spaces; returns how many were not understood.
inline int EditAll(Player& p, std::string_view line, int64_t* serverLimit = nullptr)
{
    int bad = 0;
    for (size_t at = 0; at < line.size();) {
        while (at < line.size() && line[at] == ' ') ++at;
        size_t end = line.find(' ', at);
        if (end == std::string_view::npos) end = line.size();
        if (end > at && !Edit(p, line.substr(at, end - at), serverLimit)) ++bad;
        at = end;
    }
    return bad;
}

inline std::vector<std::string> Tokens(const Player& p, int64_t serverLimit)
{
    std::vector<std::string> out;
    out.push_back("D" + std::to_string(serverLimit));
    out.push_back("T" + std::to_string(static_cast<int>(p.tell)));
    if (p.limit != kUnset) out.push_back("L" + std::to_string(p.limit));
    if (p.others != Rule::None) out.push_back(std::string("O") + detail::SignOf(p.others));
    if (p.gearLevel) out.push_back("G" + std::to_string(p.gearLevel));
    const Salvage usual;
    if (p.salvage.on != usual.on) out.push_back(p.salvage.on ? "S+" : "S-");
    if (p.salvage.rarity != usual.rarity) out.push_back("SR" + std::to_string(p.salvage.rarity));
    if (p.salvage.level != usual.level) out.push_back("SL" + std::to_string(p.salvage.level));
    if (p.salvage.backpack != usual.backpack) out.push_back(p.salvage.backpack ? "SB+" : "SB-");
    if (p.choices.radius) out.push_back("WR" + std::to_string(p.choices.radius));
    for (int i = 0; i < kWays; ++i)
        if (p.choices.on[i] != Rule::None) out.push_back(std::string("W") + kWayNames[i].token + detail::SignOf(p.choices.on[i]));
    for (auto& [id, r] : p.categories) out.push_back("C" + std::to_string(id) + detail::SignOf(r));
    for (auto& [id, r] : p.items) {
        std::string t = "I" + std::to_string(id);
        if (r.rule != Rule::None) t += detail::SignOf(r.rule);
        if (r.limit != kUnset) t += "=" + std::to_string(r.limit);
        out.push_back(t);
    }
    for (auto& [id, r] : p.otherCategories) out.push_back("AC" + std::to_string(id) + detail::SignOf(r));
    for (auto& [id, r] : p.otherItems) out.push_back("AI" + std::to_string(id) + detail::SignOf(r));
    return out;
}

// The tokens in lines of at most size bytes each, "<part>/<parts> <tokens>" after the prefix.
inline std::vector<std::string> Lines(const std::string& prefix, const std::vector<std::string>& tokens, size_t size)
{
    std::vector<std::string> bodies(1);
    const size_t room = size > prefix.size() + 24 ? size - prefix.size() - 24 : 32;
    for (const std::string& t : tokens) {
        if (!bodies.back().empty() && bodies.back().size() + 1 + t.size() > room) bodies.emplace_back();
        if (!bodies.back().empty()) bodies.back() += ' ';
        bodies.back() += t;
    }
    std::vector<std::string> out;
    for (size_t i = 0; i < bodies.size(); ++i)
        out.push_back(prefix + std::to_string(i + 1) + "/" + std::to_string(bodies.size()) + " " + bodies[i]);
    return out;
}

// ---- the file: one section per player ------------------------------------------------------------------------------

struct Store {
    std::map<uint64_t, Player> players;
    std::vector<std::string> foreign; // sections and lines outside a player's section that this version doesn't know

    static std::string_view Trim(std::string_view s)
    {
        while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
        while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
        return s;
    }

    static bool ParseRule(std::string_view s, Rule& out)
    {
        if (s == "take") return out = Rule::Take, true;
        if (s == "leave") return out = Rule::Leave, true;
        return false;
    }
    static bool ParseLimit(std::string_view s, int64_t& out)
    {
        if (s == "none") return out = kNoLimit, true;
        return s != "." && detail::Limit(s, out);
    }

    // "7.5": meters. Out of reach is brought back into it.
    static bool ParseRadius(std::string_view s, int& out)
    {
        const std::string text(s);
        char* end = nullptr;
        const double m = strtod(text.c_str(), &end);
        if (text.empty() || *end || !(m > 0 && m < 1000)) return false;
        const int v = static_cast<int>(m * 10 + 0.5);
        return out = v < kMinRadius ? kMinRadius : v > kMaxRadius ? kMaxRadius : v, true;
    }

    static bool ParseLine(Player& p, std::string_view line)
    {
        if (size_t note = line.find('#'); note != std::string_view::npos) line = Trim(line.substr(0, note));
        const size_t eq = line.find('=');
        if (eq == std::string_view::npos) return false;
        std::string_view key = Trim(line.substr(0, eq)), value = Trim(line.substr(eq + 1));
        if (key == "others") return ParseRule(value, p.others);
        if (key == "limit") return ParseLimit(value, p.limit);
        if (key == "limit messages") return ParseTell(value, p.tell);
        if (key == "salvage") {
            if (value != "on" && value != "off") return false;
            return p.salvage.on = value == "on", true;
        }
        for (int i = 0; i < kWays; ++i)
            if (key == kWayNames[i].line) {
                if (value != "on" && value != "off") return false;
                return p.choices.on[i] = value == "on" ? Rule::Take : Rule::Leave, true;
            }
        if (key == "radius") return ParseRadius(value, p.choices.radius);
        if (key == "salvage rarity") return ParseRarity(value, p.salvage.rarity);
        if (key == "salvage backpack") {
            if (value != "on" && value != "off") return false;
            return p.salvage.backpack = value == "on", true;
        }
        uint64_t id = 0;
        if (key == "gear level") {
            if (value == "any") return p.gearLevel = 0, true;
            return detail::Number(value, Salvage::kMaxLevel, id) && (p.gearLevel = static_cast<int>(id), true);
        }
        if (key == "salvage level") {
            if (value == "any") return p.salvage.level = Salvage::kAnyLevel, true;
            if (!detail::Number(value, Salvage::kMaxLevel, id)) return false;
            return p.salvage.level = static_cast<int>(id), true;
        }
        const bool other = key.substr(0, 11) == "other list ";
        if (other) key.remove_prefix(11);
        if (key.substr(0, 9) == "category ") {
            Rule r{};
            if (!detail::Number(Trim(key.substr(9)), kMaxCategory, id) || !ParseRule(value, r)) return false;
            (other ? p.otherCategories : p.categories)[static_cast<int>(id)] = r;
            return true;
        }
        if (key.substr(0, 5) != "item " || !detail::Number(Trim(key.substr(5)), 0xffffffffu, id) || !id) return false;
        ItemRule rule;
        if (other) return ParseRule(value, rule.rule) && (p.otherItems[static_cast<uint32_t>(id)] = rule.rule, true);
        for (size_t at = 0; at <= value.size();) {
            size_t end = value.find(',', at);
            if (end == std::string_view::npos) end = value.size();
            const std::string_view word = Trim(value.substr(at, end - at));
            if (!ParseRule(word, rule.rule) && !ParseLimit(word, rule.limit)) return false;
            at = end + 1;
        }
        p.items[static_cast<uint32_t>(id)] = rule;
        return true;
    }

    void Parse(std::string_view text)
    {
        players.clear();
        foreign.clear();
        Player* p = nullptr;
        if (text.substr(0, 3) == "\xEF\xBB\xBF") text.remove_prefix(3);
        for (size_t at = 0; at < text.size();) {
            size_t end = text.find('\n', at);
            if (end == std::string_view::npos) end = text.size();
            const std::string_view line = Trim(text.substr(at, end - at));
            at = end + 1;
            if (line.empty() || line[0] == '#') continue; // our own notes; written again
            if (line[0] == '[') {
                p = nullptr;
                const std::string id(line.substr(1, line.size() > 1 ? line.size() - 2 : 0));
                char* stop = nullptr;
                const uint64_t account = line.back() == ']' && !id.empty() ? _strtoui64(id.c_str(), &stop, 16) : 0;
                if (account && stop && !*stop) p = &players[account];
                else foreign.emplace_back(line);
                continue;
            }
            if (!p) foreign.emplace_back(line);
            else if (!ParseLine(*p, line)) p->kept.emplace_back(line);
        }
    }

    // note: a word about an item or category for the reader of the file ("" for none).
    std::string Text(const std::function<std::string(bool category, uint32_t id)>& note = {}) const
    {
        std::string out =
            "# Greeneye's Autoloot: every player's own settings, which items it takes for them, and how many. Its window (Shift+L) writes\n"
            "# this file.\n"
            "#   radius = 7.5               how far it reaches, 1 to 50 meters\n"
            "#   loose loot = on            and corpses, harvestables, bosses (elites too), inside bases, chests, hollow halls chests,\n"
            "#                              chests in sight only, smashing, quest and unique finds, harvest similar (in bases, while\n"
            "#                              inside bases is off): on or off\n"
            "#   others = leave             take only what is listed\n"
            "#   limit = 500                stop each item at 500 (backpack and all bases' storage together); none: no limit.\n"
            "#                              Runes and other currency have no limit, except one of their own: item <id> = 5000\n"
            "#   limit messages = once      say that an item is at its limit only once, until a tenth of it is used up; session (as\n"
            "#                              without this line): once each time they play; always: every 10 minutes; never\n"
            "#   category 9 = leave         a whole category\n"
            "#   other list item 1798662696 = take   the list not in use, kept for when it is (also: other list category 9)\n"
            "#   gear level = 20            leave gear below this level, or take it only to salvage it\n"
            "#   salvage = on               salvage the gear auto loot picks up, for its runes (off without this line)\n"
            "#   salvage rarity = uncommon  only up to this: common, uncommon, rare, epic, legendary\n"
            "#   salvage level = 10         and only up to this level; any: every level\n"
            "#   salvage backpack = on      and all other gear in the backpack up to those two, but nothing worn, in the action bar or\n"
            "#                              marked (off without this line)\n"
            "#   item 1798662696 = leave    one item; take, 2000 takes it up to 2000\n"
            "# Without a line it is as autoloot.ini says; each item is taken up to 1000.\n";
        // before the players' sections: after one, a loose line would belong to that player when read again
        if (!foreign.empty()) {
            out += "\n";
            for (const std::string& line : foreign) out += line + "\n";
        }
        auto word = [](Rule r) { return r == Rule::Take ? "take" : "leave"; };
        auto number = [](int64_t v) { return v == kNoLimit ? std::string("none") : std::to_string(v); };
        auto tail = [&](bool category, uint32_t id) {
            const std::string n = note ? note(category, id) : std::string();
            return n.empty() ? std::string("\n") : "  # " + n + "\n";
        };
        for (auto& [account, p] : players) {
            if (p.Empty()) continue;
            char head[32];
            snprintf(head, sizeof(head), "\n[%llX]\n", static_cast<unsigned long long>(account));
            out += head;
            if (p.choices.radius) out += "radius = " + Meters(p.choices.radius) + "\n";
            for (int i = 0; i < kWays; ++i)
                if (p.choices.on[i] != Rule::None) out += std::string(kWayNames[i].line) + " = " + (p.choices.on[i] == Rule::Take ? "on" : "off") + "\n";
            if (p.others != Rule::None) out += std::string("others = ") + word(p.others) + "\n";
            if (p.limit != kUnset) out += "limit = " + number(p.limit) + "\n";
            if (p.tell != kUsualTell) out += std::string("limit messages = ") + kTellNames[static_cast<int>(p.tell)] + "\n";
            if (p.gearLevel) out += "gear level = " + std::to_string(p.gearLevel) + "\n";
            if (!(p.salvage == Salvage{})) {
                out += std::string("salvage = ") + (p.salvage.on ? "on" : "off") + "\n";
                out += std::string("salvage rarity = ") + kRarityNames[p.salvage.rarity] + "\n";
                out += "salvage level = " + (p.salvage.level == Salvage::kAnyLevel ? std::string("any") : std::to_string(p.salvage.level)) + "\n";
                if (p.salvage.backpack) out += "salvage backpack = on\n";
            }
            for (auto& [id, r] : p.categories) out += "category " + std::to_string(id) + " = " + word(r) + tail(true, static_cast<uint32_t>(id));
            for (auto& [id, r] : p.items) {
                out += "item " + std::to_string(id) + " = ";
                if (r.rule != Rule::None) out += word(r.rule);
                if (r.limit != kUnset) out += (r.rule != Rule::None ? ", " : "") + number(r.limit);
                out += tail(false, id);
            }
            for (auto& [id, r] : p.otherCategories) out += "other list category " + std::to_string(id) + " = " + word(r) + tail(true, static_cast<uint32_t>(id));
            for (auto& [id, r] : p.otherItems) out += "other list item " + std::to_string(id) + " = " + word(r) + tail(false, id);
            for (const std::string& line : p.kept) out += line + "\n";
        }
        return out;
    }
};

} // namespace filters
