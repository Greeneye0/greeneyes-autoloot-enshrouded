// The item page. The list itself is the host's (lists.h): opening the page asks for it ("/loot list"), each change is
// applied here at once and sent on in a "/loot set" line, what the player has of the rows on screen comes from
// "/loot count", and what stays because they have enough of it from "/loot full". Everything but Answer runs on the
// game's UI pass.
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include "frame.h"
#include "gametext.h"
#include "itemdb.h"
#include "kit.h"
#include "lang.h"
#include "layout_table.h"
#include "log.h"
#include "loot_items.h"
#include "picker.h"
#include "picker_model.h"
#include "text_wrap.h"

namespace picker {
namespace {

using al_layout::A;
using filters::kUnset;
using lang::Str;
using lang::T;
using picker_model::Rule;

// The categories (filters::KindOf) in the order they are offered: gear, what else is worth picking up, the rest.
constexpr int kKinds[] = {filters::kArmor, filters::kShields, filters::kRings, filters::kWeapons, filters::kAmmunition, 15, filters::kConsumables, filters::kFood,
                          filters::kBait, 9, filters::kSeedlings, filters::kTools, 5, filters::kBuilding, 4, filters::kMoney, filters::kCollectibles, 13, 16};
constexpr int kKindCount = static_cast<int>(std::size(kKinds));
const char* KindName(int kind)
{
    if (kind >= filters::kBait && kind <= filters::kFood) return T(static_cast<Str>(static_cast<int>(Str::KindBait) + kind - filters::kBait));
    return kind >= 0 && kind <= 16 ? T(static_cast<Str>(static_cast<int>(Str::Category0) + kind)) : "?";
}
// The advanced page's views, in the order they stand there: the player's own items, what is at its limit, then each category.
constexpr int kOwnView = -1, kFullView = -2, kViews = 2 + kKindCount;
int ViewAt(int category)
{
    if (category < 0) return category == kFullView ? 1 : 0;
    return 2 + static_cast<int>(std::find(std::begin(kKinds), std::end(kKinds), category) - std::begin(kKinds));
}
int CategoryAt(int view) { return view >= 2 ? kKinds[view - 2] : view ? kFullView : kOwnView; }
constexpr ULONGLONG kAnswerWaitMs = 4000;
constexpr size_t kLineBytes = 900;

struct Entry {
    uint32_t id = 0;
    int category = -1;   // filters::KindOf
    std::string name;    // as the game shows it; the game's internal name when it has none
    std::string sortKey; // LCMAP_SORTKEY of the name
    std::wstring folded; // lower case, for the search
    bool named = false;  // the game shows a name (an item without one is not for players)
    bool loot = false;   // known to come from loot
    bool currency = false; // only a limit of its own counts
};

std::vector<Entry> g_items;
std::vector<uint32_t> g_pending; // ids whose name is still to be looked up
bool g_sorted = false;

// the list
filters::Player g_rules;
int64_t g_serverLimit = filters::kDefaultLimit;
bool g_known = false, g_open = false;
ULONGLONG g_askedAt = 0;
std::vector<std::string> g_queue; // tokens not sent yet
ULONGLONG g_queuedAt = 0;
picker_model::Reader g_reader;

std::mutex g_inboxLock;
std::vector<std::string> g_inbox;

// what is shown
// advanced: the player's own items; what is at its limit; a category's usual loot; or what the search finds, among all items
int g_category = kOwnView;
std::wstring g_search;
std::vector<size_t> g_shown; // into g_items
bool g_filterDirty = true;
int g_top = 0;               // the first row on screen
int g_rows = 10;
int g_selected = -10;        // the marked row (controller, arrow keys): 0.. a list row, else one of those above the list
constexpr int kKindRow = -1, kTabsRow = -2, kTellRow = -3, kYoursRow = -4, kGearRow = -5, kModeRow = -6, kNone = -10; // (kKindRow: advanced only)
int g_kindTop = 0;           // the first category on screen
bool g_kindScrolling = false;
bool g_wasDown = false, g_scrolling = false;

// the simple page: the player's list, and what can be added to it
bool g_simple = true; // false: the advanced one. Two views of the same rules, as tabs
struct Line {
    // a whole category, an item; at its limit; with a limit of its own; and only to read: a heading, a word on an empty list
    enum What { kKind, kItem, kFull, kOwnLimit, kHead, kNote } what;
    int kind = 0;
    size_t item = 0; // into g_items
    Str text{};
    bool Solid() const { return what != kHead && what != kNote; }
};
struct Column {
    std::vector<Line> lines;
    int top = 0;
    bool scrolling = false;
} g_columns[2];                    // the list (and below it what the limits do), and what can be added to it
int g_column = 0, g_mark = kNone;  // the marked row (controller, arrow keys) and its column; above the columns as g_selected
uint32_t g_fresh = 0;              // just added: shown where it went
ULONGLONG g_freshUntil = 0;

// a limit or level being typed
enum Edit { kNoEdit, kItemEdit, kYoursEdit, kGearEdit } g_edit = kNoEdit;
uint32_t g_editItem = 0;
std::string g_editText;

bool g_searching = false;  // the search box was clicked, or typed into: it shows a cursor
ULONGLONG g_caretFrom = 0; // the last click or letter: the cursor blinks from there on, so it shows at once
bool Caret() { return (frame::Now() - g_caretFrom) / 500 % 2 == 0; }

// what the player has
std::unordered_map<uint32_t, int64_t> g_have;
std::vector<uint32_t> g_counted; // the rows last asked about
ULONGLONG g_countAskedAt = 0, g_rowsChangedAt = 0;
bool g_countUnsure = false; // the host had not finished counting
std::unordered_map<uint32_t, int64_t> g_full; // what stays because the player has enough of it, as the host last said, and how many
picker_model::Parts g_fullParts;
bool g_fullKnown = false;
ULONGLONG g_fullAskAt = 0;

std::string g_snapshot;

void ShowSimple(bool simple);

// ---- names ---------------------------------------------------------------------------------------------------------

std::wstring Wide(std::string_view s)
{
    std::wstring w(s.size(), 0);
    w.resize(s.empty() ? 0 : MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), static_cast<int>(w.size())));
    return w;
}
std::string Narrow(const std::wstring& w)
{
    std::string s(w.size() * 3, 0);
    s.resize(w.empty() ? 0 : WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), static_cast<int>(s.size()), nullptr, nullptr));
    return s;
}
std::wstring Fold(std::wstring w)
{
    if (!w.empty()) CharLowerBuffW(w.data(), static_cast<DWORD>(w.size()));
    return w;
}

void FillName(Entry& e)
{
    char name[256];
    const uint8_t* info = itemdb::Info(e.id);
    e.category = itemdb::Kind(e.id);
    e.currency = e.category == filters::kMoney;
    const bool named = info && gametext::Read(info + A.itemName, name, sizeof(name));
    e.named = named && e.category != filters::kNoItem;
    if (named || itemdb::DebugName(e.id, name, sizeof(name))) {
        e.name = name;
    } else {
        snprintf(name, sizeof(name), T(Str::UnknownItem), e.id);
        e.name = name;
    }
    const std::wstring wide = Wide(e.name);
    e.folded = Fold(wide);
    char key[1024];
    const int n = LCMapStringEx(LOCALE_NAME_USER_DEFAULT, LCMAP_SORTKEY | LINGUISTIC_IGNORECASE, wide.c_str(), static_cast<int>(wide.size()),
                                reinterpret_cast<LPWSTR>(key), sizeof(key), nullptr, nullptr, 0);
    e.sortKey.assign(key, n > 0 ? n : 0);
}

// The items of the game's database, and every one the player has a rule for, even one a game update took away.
void Collect()
{
    std::vector<uint32_t> ids;
    itemdb::All(ids);
    std::unordered_set<uint32_t> have;
    for (const Entry& e : g_items) have.insert(e.id);
    auto add = [&](uint32_t id) {
        if (id && have.insert(id).second) {
            Entry e;
            e.id = id;
            e.loot = std::binary_search(std::begin(kLootItems), std::end(kLootItems), id);
            g_items.push_back(e);
            g_pending.push_back(id);
        }
    };
    for (uint32_t id : ids) add(id);
    for (auto& [id, rule] : g_rules.items) add(id);
    for (auto& [id, rule] : g_rules.otherItems) add(id);
    if (!g_pending.empty()) g_sorted = false;
}

// Looks up names for at most three milliseconds of each frame; sorts once all are there.
void Names()
{
    if (!g_pending.empty()) {
        if (!gametext::Usable()) return;
        LARGE_INTEGER from, now, frequency;
        QueryPerformanceFrequency(&frequency);
        QueryPerformanceCounter(&from);
        std::unordered_map<uint32_t, size_t> at;
        for (size_t i = 0; i < g_items.size(); ++i)
            if (g_items[i].name.empty()) at[g_items[i].id] = i;
        do {
            const uint32_t id = g_pending.back();
            g_pending.pop_back();
            if (auto it = at.find(id); it != at.end()) FillName(g_items[it->second]);
            QueryPerformanceCounter(&now);
        } while (!g_pending.empty() && (now.QuadPart - from.QuadPart) * 1000 < frequency.QuadPart * 3);
        g_filterDirty = true;
    }
    if (g_pending.empty() && !g_sorted) {
        std::sort(g_items.begin(), g_items.end(), [](const Entry& a, const Entry& b) {
            return a.sortKey != b.sortKey ? a.sortKey < b.sortKey : a.id < b.id;
        });
        g_sorted = true;
        g_filterDirty = true;
        Log("items: %zu items in the list", g_items.size());
    }
}

// Something to come across in the world. (Building pieces are in the loot tables too, but do not lie about.)
bool Found(const Entry& e) { return e.loot && e.category != filters::kBuilding; }

bool Full(const Entry& e)
{
    const auto have = g_full.find(e.id);
    return have != g_full.end() && picker_model::AtLimit(g_rules, e.id, e.category, have->second, g_serverLimit);
}

void Refilter()
{
    if (!g_filterDirty) return;
    g_filterDirty = false;
    g_shown.clear();
    const std::wstring wanted = Fold(g_search);
    if (g_simple) {
        std::vector<Line>&list = g_columns[0].lines, &add = g_columns[1].lines;
        std::vector<Line> full, own;
        list.clear(), add.clear();
        for (int kind : kKinds)
            if (picker_model::CategoryListed(g_rules, kind)) list.push_back({Line::kKind, kind});
            else if (!wanted.empty() && Fold(Wide(KindName(kind))).find(wanted) != std::wstring::npos) add.push_back({Line::kKind, kind});
        for (size_t i = 0; i < g_items.size(); ++i) {
            const Entry& e = g_items[i];
            if (e.name.empty()) continue;
            if (picker_model::Listed(g_rules, e.id)) list.push_back({Line::kItem, 0, i});
            else if (e.named && picker_model::CanAdd(g_rules, e.id, e.category) &&
                     (wanted.empty() ? Found(e) : e.folded.find(wanted) != std::wstring::npos))
                add.push_back({Line::kItem, 0, i});
            const auto rule = g_rules.items.find(e.id);
            if (Full(e)) full.push_back({Line::kFull, 0, i});
            else if (rule != g_rules.items.end() && rule->second.limit != kUnset && filters::Wanted(g_rules, e.id, e.category)) own.push_back({Line::kOwnLimit, 0, i});
        }
        if (g_known && g_pending.empty()) {
            if (list.empty()) list.push_back({Line::kNote, 0, 0, picker_model::ListIsSkipped(g_rules) ? Str::EmptySkip : Str::EmptyOnly});
            if (add.empty()) add.push_back({Line::kNote, 0, 0, Str::NothingFound});
        }
        for (auto [lines, head] : {std::pair{&full, Str::AtLimit}, std::pair{&own, Str::OwnLimits}}) {
            if (lines->empty()) continue;
            list.push_back({Line::kHead, 0, 0, head});
            list.insert(list.end(), lines->begin(), lines->end());
        }
        return;
    }
    // a category without any usual loot shows all it has: it would look empty otherwise
    const bool usual = std::any_of(g_items.begin(), g_items.end(), [](const Entry& e) { return e.category == g_category && Found(e); });
    for (size_t i = 0; i < g_items.size(); ++i) {
        const Entry& e = g_items[i];
        if (e.name.empty() || (g_category >= 0 && e.category != g_category)) continue;
        if (g_category == kFullView) {
            if (Full(e) && e.folded.find(wanted) != std::wstring::npos) g_shown.push_back(i);
            continue;
        }
        const picker_model::Row row{g_rules.items.count(e.id) != 0, e.named, Found(e) || !usual, e.folded.find(wanted) != std::wstring::npos};
        if (picker_model::Shows(row, !wanted.empty(), g_category >= 0)) g_shown.push_back(i);
    }
}

// ---- changes -------------------------------------------------------------------------------------------------------

void Change(const std::string& token)
{
    if (token.empty() || !g_known) return;
    filters::Edit(g_rules, token, &g_serverLimit);
    g_queue.push_back(token);
    if (token[0] == 'L' || token[0] == 'M') g_fullKnown = false; // a rule for all: what is at its limit is worked out again
    if (g_simple) g_filterDirty = true; // the item goes to the other column (advanced: rows stay under the pointer until the view is opened again)
    if (!g_queuedAt) g_queuedAt = frame::Now();
}

void Toggle(const Entry& e) { Change(picker_model::SetItem(g_rules, e.id, e.category, !filters::Wanted(g_rules, e.id, e.category))); }

void ToggleKind(int kind) { Change(picker_model::SetCategory(g_rules, kind, !picker_model::Inherited(g_rules, kind))); }

void TurnList() // to the other one
{
    Change("M");
    g_filterDirty = true;
}

void SetShown(bool take)
{
    // a category is one rule rather than a rule for each item
    if (g_category >= 0 && g_search.empty()) Change(picker_model::SetCategory(g_rules, g_category, take));
    for (size_t i : g_shown) Change(picker_model::SetItem(g_rules, g_items[i].id, g_items[i].category, take));
}

void ResetShown()
{
    if (g_category >= 0 && g_search.empty() && g_rules.categories.count(g_category)) Change("C" + std::to_string(g_category) + ".");
    for (size_t i : g_shown) Change(picker_model::ResetItem(g_rules, g_items[i].id));
}

int64_t YourLimit() { return g_rules.limit != kUnset ? g_rules.limit : g_serverLimit; }

void StartEdit(Edit what, uint32_t item = 0)
{
    g_edit = what;
    g_editItem = item;
    g_editText.clear();
    g_searching = false;
    g_caretFrom = frame::Now();
}

// Takes over the number typed; an empty field goes back to the default.
void EndEdit(bool keep)
{
    const Edit what = g_edit;
    g_edit = kNoEdit;
    if (!keep || what == kNoEdit) return;
    int64_t value = kUnset;
    if (!g_editText.empty()) value = std::min<int64_t>(_strtoi64(g_editText.c_str(), nullptr, 10), filters::kMaxLimit);
    if (what == kItemEdit) Change(picker_model::SetItemLimit(g_rules, g_editItem, itemdb::Kind(g_editItem) == filters::kMoney, value, g_serverLimit));
    if (what == kYoursEdit) Change(picker_model::SetLimit(g_rules, value, g_serverLimit));
    if (what == kGearEdit) Change(picker_model::SetGearLevel(g_rules, static_cast<int>(std::clamp<int64_t>(value, 0, filters::Salvage::kMaxLevel))));
}

// ---- talking to the host ---------------------------------------------------------------------------------------------

void ReadInbox()
{
    std::vector<std::string> lines;
    {
        std::lock_guard<std::mutex> lock(g_inboxLock);
        lines.swap(g_inbox);
    }
    for (const std::string& line : lines) {
        std::string_view s = line;
        if (s.substr(0, 5) == "list ") {
            filters::Player rules;
            int64_t limit = g_serverLimit;
            if (!g_reader.Add(s.substr(5), rules, limit)) continue;
            if (!g_queue.empty()) { // changed meanwhile: asked for again once those are sent
                g_known = true;
                continue;
            }
            g_rules = rules;
            g_serverLimit = limit;
            g_known = true;
            g_filterDirty = true;
            if (g_open) Collect();
        } else if (s.substr(0, 6) == "count ") {
            s.remove_prefix(6);
            g_countUnsure = !s.empty() && s[0] == '?';
            if (!g_countUnsure) picker_model::Counts(s, [](uint32_t id, int64_t n) { g_have[id] = n; }); // (not counted yet: "...")
        } else if (s.substr(0, 5) == "full ") {
            if (!g_fullParts.Add(s.substr(5))) continue; // more to come, or "?": not counted yet
            g_full.clear();
            picker_model::Counts(g_fullParts.tokens, [](uint32_t id, int64_t n) { g_full[id] = g_have[id] = n; });
            if (g_simple || !g_fullKnown) g_filterDirty = true;
            g_fullKnown = true;
        }
    }
}

// Changes go out together, a moment after the first of them.
bool SendQueue(ULONGLONG now, Output& out)
{
    if (g_queue.empty() || now - g_queuedAt < 250) return false;
    for (std::string& line : picker_model::SetLines(g_queue, kLineBytes)) out.lines.push_back(std::move(line));
    g_queue.clear();
    g_queuedAt = 0;
    return true;
}

void Talk(Output& out)
{
    const ULONGLONG now = frame::Now();
    if (!g_askedAt) {
        g_askedAt = now;
        out.lines.push_back("/loot list");
    }
    if (SendQueue(now, out)) g_fullAskAt = 0;
    if (!g_known) return;
    if ((g_simple || g_category == kFullView) && now >= g_fullAskAt) {
        out.lines.push_back("/loot full");
        g_fullAskAt = now + (g_fullKnown ? 5000 : 1000);
    }
    if (g_simple) return; // (no other numbers there)
    std::vector<uint32_t> rows;
    for (int i = g_top; i < g_top + g_rows && i < static_cast<int>(g_shown.size()); ++i) rows.push_back(g_items[g_shown[i]].id);
    static std::vector<uint32_t> last;
    if (rows != last) last = rows, g_rowsChangedAt = now;
    const bool moved = rows != g_counted && now - g_rowsChangedAt >= 200;
    if (!rows.empty() && (moved || now - g_countAskedAt >= (g_countUnsure ? 1000u : 10000u))) {
        std::string line = "/loot count";
        for (uint32_t id : rows) line += " " + std::to_string(id);
        out.lines.push_back(line);
        g_counted = rows;
        g_countAskedAt = now;
    }
}

// ---- drawing -------------------------------------------------------------------------------------------------------

struct Pointer {
    float x = -1, y = -1;
    bool have = false, down = false, pressed = false;
    bool In(float left, float top, float w, float h) const { return have && x >= left && x < left + w && y >= top && y < top + h; }
};

Pointer ReadPointer(const float root[4], const Input& in)
{
    Pointer p;
    if (in.testPointer) {
        p.x = in.testX, p.y = in.testY, p.have = true;
        p.down = p.pressed = in.testClick;
        g_wasDown = false;
        return p;
    }
    const frame::MouseState& mouse = frame::Mouse();
    p.have = mouse.have;
    if (p.have) p.x = root[0] + mouse.x * root[2], p.y = root[1] + mouse.y * root[3];
    p.down = mouse.down;
    p.pressed = p.down && !g_wasDown;
    g_wasDown = p.down;
    return p;
}

constexpr float kCell = 46, kPageH = 1010, kButtonH = 50;
constexpr float kW = 1560, kPad = 54, kInner = kW - 2 * kPad, kBetween = 40, kHalf = (kInner - kBetween) * 0.5f, kButtonW = (kInner - 30) / 4; // both tabs
constexpr uint32_t kGreen = 0xff8fd9a8u, kRed = 0xff7f8ce0u, kGold = 0xff68cce8u; // 0xAABBGGRR
#ifdef AL_DEV
float g_searchEnd = 0;
#endif

// The search box. Letters reach it from anywhere on the page; a click shows that they do.
void SearchBox(const Pointer& p, float x, float y, float w)
{
    const bool over = p.In(x, y, w, kCell);
    if (p.pressed) {
        if (over) g_caretFrom = frame::Now();
        g_searching = over;
    }
    draw::Row(x, y, w, kCell);
    if (g_searching || over) draw::Glow(x, y, w, kCell, g_searching ? 0.45f : 0.3f);
    float end = 0;
    if (g_search.empty()) {
        draw::Say(x + 16, y + 9, w - 32, 28, T(Str::Search), draw::Left, 0.5f);
    } else {
        std::wstring shown = g_search; // its end, where the cursor is, if all of it is too long
        while (shown.size() > 1 && wrap::Width(Narrow(shown)) > w - 44) shown.erase(0, IS_HIGH_SURROGATE(shown[0]) ? 2 : 1);
        end = std::clamp(draw::Say(x + 16, y + 9, w - 24, 28, Narrow(shown)), 0.0f, w - 24);
    }
#ifdef AL_DEV
    g_searchEnd = end;
#endif
    if (g_searching && Caret()) draw::Rect(x + (end > 0 ? 17 + end : 11), y + 9, 2.5f, 28, 0xffe6f2f8u);
}

// The two views of the same list, as tabs: 0 simple, 1 advanced clicked, else -1.
constexpr float kTabW = 300;
int Tabs(const Pointer& p, float x, float y, float w, bool marked, int nudge, bool toggle)
{
    int to = -1;
    draw::Rect(x, y + kCell, w, 1, 0x907ab4d4u);
    for (int i = 0; i < 2; ++i) {
        const float left = x + w * 0.5f + (i ? 5 : -5 - kTabW);
        const bool here = (i == 0) == g_simple, over = p.In(left, y, kTabW, kCell);
        draw::Row(left, y, kTabW, kCell, here ? 1.0f : 0.6f);
        if (here || over) draw::Glow(left, y, kTabW, kCell, here ? 0.6f : 0.3f);
        if (here) draw::Rect(left, y + kCell - 2, kTabW, 3, kGold);
        if (here && marked) draw::Outline(left, y, kTabW, kCell);
        draw::Say(left, y + 9, kTabW, 28, T(i ? Str::Advanced : Str::Simple), draw::Centre, here || over ? 1.0f : 0.7f, here ? kGold : 0);
        if (over && p.pressed && !here) to = i;
    }
    if (marked && (toggle || (nudge && (nudge < 0) != g_simple))) to = g_simple ? 1 : 0;
    return to;
}

std::string ViewName(int category)
{
    return category >= 0 ? KindName(category) : T(category == kFullView ? Str::AtLimit : g_search.empty() ? Str::YourList : Str::AllCategories);
}

// A value between the game's arrows: -1, 0 or +1 clicked, 2 the text itself.
int Stepper(const Pointer& p, float x, float y, float w, const std::string& text, bool enabled, float alpha)
{
    draw::Row(x, y, w, kCell, enabled ? 1.0f : 0.5f);
    constexpr float kSide = 40;
    const bool left = enabled && p.In(x, y, kSide, kCell), right = enabled && p.In(x + w - kSide, y, kSide, kCell);
    const bool middle = enabled && !left && !right && p.In(x, y, w, kCell);
    if (left) draw::Glow(x, y, kSide, kCell);
    if (right) draw::Glow(x + w - kSide, y, kSide, kCell);
    if (middle) draw::Glow(x + kSide, y, w - 2 * kSide, kCell, 0.35f);
    draw::Arrow(x, y, kSide, kCell, true, enabled ? 1.0f : 0.3f);
    draw::Say(x + kSide, y + 9, w - 2 * kSide, 28, text, draw::Centre, alpha);
    draw::Arrow(x + w - kSide, y, kSide, kCell, false, enabled ? 1.0f : 0.3f);
    return !p.pressed ? 0 : left ? -1 : right ? 1 : middle ? 2 : 0;
}

// What to pick up: everything but the list, or only what is on it. Each has a list of its own. In the same place on both tabs.
void ModeRow(const Pointer& p, float x, float y, bool marked, int nudge, bool toggle)
{
    draw::Say(x + 8, y + 9, kHalf - 8, 28, T(Str::WhatToPick));
    if (marked) draw::Outline(x + kHalf + kBetween, y, kHalf, kCell);
    const int hit = Stepper(p, x + kHalf + kBetween, y, kHalf, T(picker_model::ListIsSkipped(g_rules) ? Str::AllExcept : Str::OnlyThese), g_known, 1.0f);
    if (hit || (marked && (toggle || nudge))) TurnList();
}

// How often the player is told that an item stays because of its limit. True: the pointer or the mark is on it.
bool TellRow(const Pointer& p, float x, float y, bool marked, int nudge, bool toggle)
{
    static constexpr Str kNames[filters::kTells] = {Str::TellAlways, Str::TellSession, Str::TellOnce, Str::Never};
    draw::Say(x + 8, y + 9, kHalf - 8, 28, T(Str::TellRow));
    if (marked) draw::Outline(x + kHalf + kBetween, y, kHalf, kCell);
    const int hit = Stepper(p, x + kHalf + kBetween, y, kHalf, T(kNames[static_cast<int>(g_rules.tell)]), g_known, 1.0f);
    if (hit == 2 || (marked && toggle)) Change(picker_model::SetTell(g_rules, 1, true));
    else if (const int by = hit ? hit : marked ? nudge : 0) Change(picker_model::SetTell(g_rules, by, false));
    return marked || p.In(x, y, kInner, kCell);
}

// A limit with - and +, or the number being typed into it. The lowest gear level too.
void LimitCell(const Pointer& p, float x, float y, float w, Edit kind, uint32_t item, int64_t value, bool own, bool enabled, int nudge,
               bool& clickedField)
{
    const bool editing = g_edit == kind && (kind != kItemEdit || g_editItem == item);
    std::string text = value ? std::to_string(value) : std::string(T(kind == kGearEdit ? Str::AnyLevel : Str::NoLimit));
    if (editing) text = g_editText + (Caret() ? "|" : " ");
    int hit = Stepper(p, x, y, w, text, enabled, editing || own ? 1.0f : 0.6f);
    if (hit == 2) {
        if (!editing) EndEdit(true), StartEdit(kind, item);
        clickedField = true;
        return;
    }
    if (hit == 0) hit = nudge;
    if (!enabled || !hit) return;
    if (editing) EndEdit(false);
    if (kind == kGearEdit) return Change(picker_model::SetGearLevel(g_rules, picker_model::StepLevel(static_cast<int>(value), hit, itemdb::TopGearLevel())));
    const int64_t to = picker_model::Step(value, hit);
    if (kind == kItemEdit) Change(picker_model::SetItemLimit(g_rules, item, itemdb::Kind(item) == filters::kMoney, to, g_serverLimit));
    if (kind == kYoursEdit) Change(picker_model::SetLimit(g_rules, to, g_serverLimit));
}

// full: wanted, but the player has enough of it, so it is not picked up either.
bool TakeCell(const Pointer& p, float x, float y, float w, bool take, bool own, bool full)
{
    const bool over = g_known && p.In(x, y, w, kCell);
    draw::Row(x, y, w, kCell);
    if (over) draw::Glow(x, y, w, kCell);
    draw::Say(x, y + 9, w, 28, T(!take ? Str::Leave : full ? Str::LimitReached : Str::Take), draw::Centre, own ? 1.0f : 0.75f, take && !full ? kGreen : kRed);
    return over && p.pressed;
}

void Move(int by) // the advanced page's mark
{
    g_searching = false;
    const int count = static_cast<int>(g_shown.size());
    if (g_selected == kNone) g_selected = count ? std::clamp(g_top, 0, count - 1) : kKindRow;
    else g_selected = std::clamp(g_selected + by, kModeRow, std::max(count - 1, kKindRow));
    if (g_selected == kTellRow && !g_reader.tells) g_selected += by < 0 ? -1 : 1;
    if (g_selected >= 0) {
        if (g_selected < g_top) g_top = g_selected;
        if (g_selected >= g_top + g_rows) g_top = g_selected - g_rows + 1;
    }
}

// The simple page's mark, up or down: past headings, and from the top of a column to what stands above both.
void MoveMark(int by)
{
    if (by || g_mark == kNone) g_searching = false;
    const std::vector<Line>& lines = g_columns[g_column].lines;
    const int count = static_cast<int>(lines.size());
    int to = g_mark == kNone ? g_columns[g_column].top : g_mark + by;
    if (g_mark >= 0 && (by < -1 || by > 1)) to = std::max(to, 0); // (a page up stops at the top)
    if (g_mark != kNone && g_mark < 0 && to == kKindRow) to = 0;  // (this page has no such row)
    if (to >= 0) {
        to = std::min(to, count - 1);
        for (int way = by < 0 ? -1 : 1, tries = by < 0 ? 1 : 2; tries; --tries, way = -1) {
            int at = to;
            while (at >= 0 && at < count && !lines[at].Solid()) at += way;
            if (at >= 0 && at < count) {
                g_mark = at;
                return;
            }
        }
        to = kTabsRow; // nothing to mark there
    }
    if (to == kTellRow && !g_reader.tells) to += by < 0 ? -1 : 1;
    g_mark = std::clamp(to, kModeRow, kTabsRow);
}

void ShowSimple(bool simple)
{
    EndEdit(true);
    const bool byMark = (g_simple ? g_mark : g_selected) == kTabsRow; // the mark stays on the tabs
    g_simple = simple;
    g_searching = false; // (what is searched for stays)
    g_top = g_columns[0].top = g_columns[1].top = 0;
    g_selected = g_mark = byMark ? kTabsRow : kNone;
    g_fullAskAt = 0;
    g_filterDirty = true;
}

// The bar beside a list: where it is in it, and dragging it.
void Scroll(const Pointer& p, float x, float y, int rows, float rowH, int count, int& top, bool& dragging)
{
    const int most = std::max(0, count - rows);
    if (!p.down || !most) dragging = false;
    if (!most) return;
    constexpr float kBarW = 20;
    const float h = rows * rowH - 4, thumb = std::max(40.0f, h * rows / count), travel = h - thumb;
    if (p.pressed && p.In(x - 4, y, kBarW + 8, h)) dragging = true;
    if (dragging && travel > 0) top = std::clamp(static_cast<int>(lroundf((p.y - y - thumb * 0.5f) / travel * most)), 0, most);
    draw::ScrollBar(x, y, kBarW, h, y + travel * top / most, thumb, dragging);
}

// What both tabs begin with: the rules that hold whatever is listed, above the tabs because both go by them, then the tabs.
// 0 or 1: over to that tab, else -1.
constexpr float kRulesTop = 98, kLimitW = 210;
float TabTop() { return kRulesTop + (g_reader.tells ? 3 : 2) * (kCell + 10) + 10; } // (an older host has no TellRow)
float UnderTabs() { return TabTop() + kCell + 18; }
bool g_onTell = false; // the foot explains that row
int Header(const Pointer& p, const Input& in, float x0, float y0, float h, int mark, int nudge, bool toggle, bool& clickedField)
{
    const float x = x0 + kPad, right = x + kHalf + kBetween, y = y0 + kRulesTop, below = y + kCell + 10;
    draw::Frame(x0, y0, kW, h);
    draw::Heading(x0 + 32, y0 + 47, kW - 64, 40, T(Str::ItemsTitle));
    ModeRow(p, x, y, mark == kModeRow, nudge, toggle);
    if (mark == kGearRow) draw::Outline(x, below, kHalf, kCell);
    draw::Say(x + 8, below + 9, kHalf - kLimitW - 12, 28, T(Str::GearLevel));
    LimitCell(p, x + kHalf - kLimitW, below, kLimitW, kGearEdit, 0, g_rules.gearLevel, g_rules.gearLevel != 0, g_known, mark == kGearRow ? nudge : 0, clickedField);
    if (mark == kYoursRow) draw::Outline(right, below, kHalf, kCell);
    draw::Say(right + 8, below + 9, kHalf - kLimitW - 12, 28, T(Str::YourLimit));
    LimitCell(p, right + kHalf - kLimitW, below, kLimitW, kYoursEdit, 0, YourLimit(), g_rules.limit != kUnset, g_known, mark == kYoursRow ? nudge : 0, clickedField);
    g_onTell = g_reader.tells && TellRow(p, x, below + kCell + 10, mark == kTellRow, nudge, toggle);
    const int tab = Tabs(p, x, y0 + TabTop(), kInner, mark == kTabsRow, nudge, toggle);
    return in.view ? g_simple : tab;
}

// Below the lists on both tabs: what happens to gear below the level, and what a limit counts.
void Foot(float x, float y, float w, draw::Align align)
{
    if (!g_known) {
        const bool waiting = !g_askedAt || frame::Now() - g_askedAt < kAnswerWaitMs;
        return draw::Lines(x, y, w, 27, T(waiting ? Str::Asking : Str::OldServer), align, 0.8f);
    }
    draw::Say(x, y, w, 27, T(!g_rules.gearLevel ? Str::GearAny : g_rules.salvage.on ? Str::GearSalvaged : Str::GearLeft), align, 0.7f);
    const bool again = g_onTell && (g_rules.tell == filters::Tell::Session || g_rules.tell == filters::Tell::Once);
    draw::Say(x, y + 27, w, 27, T(again ? Str::TellAgain : Str::Hint), align, again ? 1.0f : 0.7f);
}

// Two columns: the player's list, each item with Remove, and what can be added to it, with a search (which finds whole
// categories by their name too). Below the list, what a limit keeps lying, and the items with a limit of their own; other
// numbers than "No limit" are set on the advanced page.
void DrawSimple(const float root[4], const Input& in, int nudge, int page, bool toggle, Output& out)
{
    constexpr float kRowH = 50, kBar = 20;
    constexpr float kColumnW = kHalf, kListW = kColumnW - kBar - 8, kDoW = 160, kNumberW = 170;
    const float h = std::min(root[3] - 40, kPageH);
    const float x0 = root[0] + (root[2] - kW) * 0.5f, y0 = root[1] + (root[3] - h) * 0.5f, x = x0 + kPad;
    const Pointer p = ReadPointer(root, in);
    if (p.pressed) g_mark = kNone;
    bool clickedField = false;
    const int tab = Header(p, in, x0, y0, h, g_mark, nudge, toggle, clickedField);

    const float y = y0 + UnderTabs(), bottom = y0 + h - 124;
    const bool skipped = picker_model::ListIsSkipped(g_rules);
    float listY[2] = {}, rowsShown[2] = {};
    for (int column = 0; column < 2; ++column) {
        Column& c = g_columns[column];
        const bool add = column == 1;
        const float left = x + column * (kColumnW + kBetween);
        float at = y + 42;
        if (add) {
            SearchBox(p, left, at, kColumnW);
            at += kCell + 10;
        }
        const int count = static_cast<int>(c.lines.size());
        const int rows = std::max(1, static_cast<int>((bottom - at) / kRowH)), most = std::max(0, count - rows);
        if (in.wheel && p.In(left - 10, y, kColumnW + 20, bottom - y)) c.top -= in.wheel * 3;
        if (g_mark >= 0 && g_column == column) {
            if (page) MoveMark(page * rows);
            else MoveMark(0); // (rows may have gone)
            if (g_mark >= 0) c.top = std::clamp(c.top, g_mark - rows + 1, g_mark);
        }
        if (!add && g_fresh && frame::Now() < g_freshUntil)
            for (int i = 0; i < count && in.wheel == 0 && !c.scrolling; ++i)
                if (c.lines[i].what == Line::kItem && g_items[c.lines[i].item].id == g_fresh) c.top = std::clamp(c.top, i - rows + 1, i);
        c.top = std::clamp(c.top, 0, most);
        listY[column] = at, rowsShown[column] = static_cast<float>(rows);
        Str title = add ? Str::AddItem : skipped ? Str::ListSkip : Str::ListTake;
        for (int i = 0; i < c.top; ++i) // scrolled: the heading of what is at the top now
            if (c.lines[i].what == Line::kHead) title = c.lines[i].text;
        draw::Say(left + 8, y + 4, kColumnW - 8, 28, T(title), draw::Left, 1.0f, kGold);
        const float listTop = at;
        for (int i = c.top; i < c.top + rows && i < count; ++i, at += kRowH) {
            const Line line = c.lines[i];
            if (!line.Solid()) {
                const bool head = line.what == Line::kHead;
                draw::Say(left + 8, at + 12, kListW - 8, 28, T(line.text), draw::Left, head ? 1.0f : 0.7f, head ? kGold : 0);
                continue;
            }
            const Entry* e = line.what == Line::kKind ? nullptr : &g_items[line.item];
            const bool full = line.what == Line::kFull, number = full || line.what == Line::kOwnLimit;
            const bool over = g_known && p.In(left, at, kListW, kCell), marked = g_mark == i && g_column == column;
            draw::Row(left, at, kListW, kCell);
            if (marked) draw::Outline(left, at, kListW, kCell);
            else if (over || (e && !add && e->id == g_fresh && frame::Now() < g_freshUntil)) draw::Glow(left, at, kListW, kCell, over ? 0.6f : 0.35f);
            if (!e) {
                draw::Say(left + 16, at + 9, kListW - kDoW - 24, 28, std::string(KindName(line.kind)) + " (" + T(Str::WholeCategory) + ")");
            } else {
                if (const uint8_t* info = itemdb::Info(e->id)) draw::Item(left + 6, at + 4, 38, info, 1.0f);
                draw::Say(left + 56, at + 9, kListW - kDoW - 60 - (number ? kNumberW : 0), 28, e->name);
            }
            if (number) {
                const int64_t limit = filters::LimitOf(g_rules, e->id, e->currency, g_serverLimit);
                std::string text = limit == filters::kNoLimit ? std::string(T(Str::NoLimit)) : std::to_string(limit);
                if (full) text = std::to_string(g_full[e->id]) + " / " + text;
                draw::Say(left + kListW - kDoW - kNumberW, at + 9, kNumberW - 10, 28, text, draw::Right, 1.0f, full ? kRed : 0);
            }
            draw::Say(left + kListW - kDoW, at + 9, kDoW, 28, T(add ? Str::Add : full ? Str::NoLimit : Str::Remove), draw::Centre, over || marked ? 1.0f : 0.8f, add || full ? kGreen : kRed);
            if (!((over && p.pressed) || (marked && toggle))) continue;
            if (!e) {
                ToggleKind(line.kind);
            } else if (add) {
                g_fresh = e->id, g_freshUntil = frame::Now() + 1500;
                Change(picker_model::Add(g_rules, e->id, e->category));
            } else if (number) {
                Change(picker_model::SetItemLimit(g_rules, e->id, e->currency, full ? filters::kNoLimit : kUnset, g_serverLimit));
            } else {
                Change(picker_model::Remove(g_rules, e->id, e->category));
            }
        }
        Scroll(p, left + kColumnW - kBar, listTop, rows, kRowH, count, c.top, c.scrolling);
    }

    // ---- the foot
    const float by = y0 + h - 104, backX = x + kInner - kButtonW;
    Foot(x + 8, by - 2, backX - x - 20, draw::Left);
    const bool overBack = p.In(backX, by, kButtonW, kButtonH);
    draw::Button(backX, by, kButtonW, kButtonH, T(Str::Back), overBack);
    if (overBack && p.pressed) out.back = true;
    if (p.pressed && !clickedField && g_edit != kNoEdit) EndEdit(true);
    Talk(out);

#ifdef AL_DEV
    auto names = [&](const Column& c, int rows) {
        std::string list;
        for (int i = c.top; i < c.top + rows && i < static_cast<int>(c.lines.size()); ++i) {
            const Line& line = c.lines[i];
            std::string name;
            for (const char* s = line.what == Line::kKind ? KindName(line.kind) : line.Solid() ? g_items[line.item].name.c_str() : T(line.text); *s; ++s)
                if (*s != '"' && *s != '\\' && static_cast<unsigned char>(*s) >= 0x20) name += *s;
            list += (i > c.top ? "," : "") + std::string("{\"what\":") + std::to_string(line.what) + ",\"id\":" +
                    std::to_string(line.what == Line::kKind || !line.Solid() ? 0 : g_items[line.item].id) + ",\"name\":\"" + name + "\"}";
        }
        return list;
    };
    char head[700];
    snprintf(head, sizeof(head),
             "{\"open\":true,\"items\":true,\"simple\":true,\"known\":%s,\"pending\":%zu,\"skipped\":%s,\"full\":%zu,\"listed\":%zu,\"toAdd\":%zu,"
             "\"leftX\":%.0f,\"rightX\":%.0f,\"leftY\":%.0f,\"rightY\":%.0f,\"rowH\":%.0f,\"ruleY\":%.0f,\"footY\":%.0f,\"tabY\":%.0f,\"tabX\":%.0f,\"end\":%.1f,\"mark\":%d,\"backX\":%.0f,\"tell\":%d,\"list\":[",
             g_known ? "true" : "false", g_pending.size(), skipped ? "true" : "false", g_full.size(), g_columns[0].lines.size(),
             g_columns[1].lines.size(), x, x + kColumnW + kBetween, listY[0], listY[1], kRowH, y0 + kRulesTop, by, y0 + TabTop(), x + kInner * 0.5f, g_searchEnd, g_mark, backX, g_reader.tells ? static_cast<int>(g_rules.tell) : -1);
    g_snapshot = head + names(g_columns[0], static_cast<int>(rowsShown[0])) + "],\"add\":[" + names(g_columns[1], static_cast<int>(rowsShown[1])) + "]}";
#endif
    if (tab == 1) ShowSimple(false);
}

} // namespace

void Open()
{
    g_open = true;
    g_known = false;
    g_askedAt = 0; // asks with the first frame
    g_countAskedAt = 0;
    g_counted.clear();
    g_have.clear();
    g_selected = kNone;
    g_edit = kNoEdit;
    g_search.clear();
    g_searching = false;
    g_category = kOwnView; // opens on the player's own list
    g_fullKnown = false, g_fullAskAt = 0;
    g_full.clear();
    g_top = 0;
    g_columns[0].top = g_columns[1].top = 0;
    g_column = 0, g_mark = kNone, g_fresh = 0;
    g_filterDirty = true;
    g_wasDown = true; // the click that opened the page is not one on it
    Collect();
}

void Close(Output& out)
{
    EndEdit(true);
    for (std::string& line : picker_model::SetLines(g_queue, kLineBytes)) out.lines.push_back(std::move(line));
    g_queue.clear();
    g_queuedAt = 0;
    g_open = false;
}

void Forget()
{
    g_open = false;
    g_known = false;
    g_queue.clear();
    g_queuedAt = 0;
    g_edit = kNoEdit;
    g_rules = filters::Player{};
    g_have.clear();
    g_full.clear();
    g_fullKnown = false;
}

bool Escape()
{
    if (g_edit != kNoEdit) return EndEdit(false), true;
    if (std::exchange(g_searching, false) && g_search.empty()) return true;
    if (!g_search.empty()) return g_search.clear(), g_filterDirty = true, g_top = g_columns[1].top = 0, true;
    return false;
}

bool Answer(std::string_view line)
{
    static constexpr std::string_view kPrefix = "[Auto Loot] ";
    if (line.substr(0, kPrefix.size()) != kPrefix) return false;
    line.remove_prefix(kPrefix.size());
    if (line.substr(0, 5) != "list " && line.substr(0, 6) != "count " && line.substr(0, 5) != "full " && line.substr(0, 4) != "set ") return false;
    std::lock_guard<std::mutex> lock(g_inboxLock);
    if (g_inbox.size() < 4096) g_inbox.emplace_back(line);
    return true;
}

RemoteState Remote(const std::vector<std::string>& wishes, Output& out, std::string& text)
{
    static ULONGLONG lastAt = 0, askAt = 0, firstAskedAt = 0;
    const ULONGLONG now = frame::Now();
    if (now - lastAt > 2000) askAt = firstAskedAt = 0; // the page was opened: is the list still the same?
    lastAt = now;
    if (!g_open) { // (an open item page asks, reads and sends itself)
        ReadInbox();
        if (now >= askAt) {
            out.lines.push_back("/loot list");
            out.lines.push_back("/loot full");
            askAt = now + (g_known ? g_fullKnown ? 10000 : 1000 : kAnswerWaitMs);
            if (!firstAskedAt) firstAskedAt = now;
        }
    }
    if (g_known)
        for (const std::string& wish : wishes)
            for (const std::string& token : picker_model::Wish(g_rules, wish, g_serverLimit, [](uint32_t item) {
                     const int kind = itemdb::Kind(item);
                     return picker_model::Facts{kind, kind == filters::kMoney};
                 }))
                Change(token);
    if (!g_open && SendQueue(now, out)) askAt = now + 1000; // what the server made of it
    if (!g_known) return firstAskedAt && now - firstAskedAt >= kAnswerWaitMs ? kNoAnswer : kAsking;
    text = picker_model::Describe(g_rules, g_serverLimit, kKinds, KindName, g_full, itemdb::Kind);
    return kThere;
}

void Background(bool wanted, Output& out)
{
    static ULONGLONG askAt = 0, sentAt = 0;
    static int asked = 0;
    static bool was = false;
    if (g_open) { // the page asks, reads and sends itself
        was = false;
        return;
    }
    const ULONGLONG now = frame::Now();
    ReadInbox();
    if (wanted && !was) askAt = now, asked = 0; // just opened: is the list still the same?
    was = wanted;
    if (wanted && askAt && now >= askAt && now - sentAt >= 1000) { // (however often it is opened)
        if (asked && g_known) askAt = 0;
        else {
            sentAt = now;
            out.lines.push_back("/loot list");
            askAt = ++asked < 3 ? now + kAnswerWaitMs : 0;
        }
    }
    if (SendQueue(now, out)) askAt = now + 1000, asked = 0; // what the server made of it
}

bool Known() { return g_known; }

bool Leaves(uint32_t item) { return g_known && item && !filters::Wanted(g_rules, item, itemdb::Kind(item)); }

Mark MarkOf(uint32_t item)
{
    if (!g_known || !item) return kNoMark;
    return picker_model::ListIsSkipped(g_rules) ? Leaves(item) ? kLeftOut : kNoMark : Leaves(item) ? kNoMark : kTaken;
}

void Flip(uint32_t item)
{
    if (!g_known || !item) return;
    const int kind = itemdb::Kind(item);
    const bool take = !filters::Wanted(g_rules, item, kind);
    Change(picker_model::SetItem(g_rules, item, kind, take));
    Log("marks: auto loot %s item %u from now on", take ? "takes" : "leaves", item);
}

const std::string& KindLines()
{
    static std::string lines;
    std::vector<uint32_t> ids;
    if (lines.empty()) itemdb::All(ids);
    std::vector<std::string> kinds(filters::kMaxCategory + 1);
    for (const uint32_t item : ids)
        if (const int kind = itemdb::Kind(item); kind >= 0 && kind != itemdb::Category(item)) kinds[kind] += " " + std::to_string(item);
    for (size_t kind = 0; kind < kinds.size(); ++kind)
        if (!kinds[kind].empty()) lines += "kind " + std::to_string(kind) + kinds[kind] + "\n";
    return lines;
}

const std::string& KnownLoot()
{
    static std::string line;
    if (!line.empty() || itemdb::Kind(kLootItems[0]) < 0) return line; // the game has not told of its items yet
    line = "loot";
    for (uint32_t item : kLootItems)
        if (itemdb::Kind(item) != filters::kBuilding) line += " " + std::to_string(item);
    line += "\n";
    return line;
}

void Draw(const float root[4], const Input& in, Output& out)
{
    if (frame::First()) { // what comes in may add or take away pieces: never between two passes
        ReadInbox();
        Names();
    }
    Refilter();

    // ---- keys
    for (wchar_t c : in.typed) {
        g_caretFrom = frame::Now();
        if (g_edit != kNoEdit) {
            if (c == 8 && !g_editText.empty()) g_editText.pop_back();
            if (c >= L'0' && c <= L'9' && g_editText.size() < 7) g_editText += static_cast<char>(c);
        } else if (c == 8) {
            if (!g_search.empty()) {
                const bool pair = g_search.size() > 1 && IS_LOW_SURROGATE(g_search.back());
                g_search.resize(g_search.size() - (pair ? 2 : 1));
                g_filterDirty = true, g_top = g_columns[1].top = 0, g_selected = g_mark = kNone;
            }
        } else if (c >= 0x20 && c != 0x7f && g_search.size() < 40 && (c != L' ' || !g_search.empty())) {
            if (g_search.empty()) g_category = kOwnView; // a search begins with every item of the game; a category can narrow it then
            g_search += c;
            g_searching = true;
            g_filterDirty = true, g_top = g_columns[1].top = 0, g_selected = g_mark = kNone;
        }
    }
    int nudge = in.left ? -1 : in.right ? 1 : 0, category = in.previous ? -1 : in.next ? 1 : 0;
    bool toggle = in.toggle;
    if (g_simple) {
        int page = category;
        if (in.up) MoveMark(-1);
        if (in.down) MoveMark(1);
        for (int key : in.keys) {
            if (key == VK_RETURN && g_edit != kNoEdit) EndEdit(true);
            else if (key == VK_RETURN) toggle = true;
            else if (key == VK_UP) MoveMark(-1);
            else if (key == VK_DOWN) MoveMark(1);
            else if (key == VK_PRIOR) page = -1;
            else if (key == VK_NEXT) page = 1;
            else if (key == VK_LEFT) nudge = -1;
            else if (key == VK_RIGHT) nudge = 1;
        }
        if (page && g_mark == kNone) MoveMark(0);
        if (nudge && (g_mark >= 0 || g_mark == kNone)) { // over to the other column
            g_column = nudge > 0 ? 1 : 0;
            g_mark = kNone;
            MoveMark(0);
            nudge = 0;
        }
        Refilter();
        DrawSimple(root, in, nudge, page, toggle, out);
        return;
    }
    if (in.up) Move(-1);
    if (in.down) Move(1);
    for (int key : in.keys) {
        if (key == VK_RETURN && g_edit != kNoEdit) EndEdit(true);
        else if (key == VK_RETURN) toggle = true;
        else if (key == VK_UP) Move(-1);
        else if (key == VK_DOWN) Move(1);
        else if (key == VK_PRIOR) Move(-g_rows);
        else if (key == VK_NEXT) Move(g_rows);
        else if (key == VK_LEFT) nudge = -1;
        else if (key == VK_RIGHT) nudge = 1;
        else if (key == VK_TAB) category = GetKeyState(VK_SHIFT) < 0 ? -1 : 1;
    }
    if (g_selected == kKindRow && nudge) category = nudge;

    // ---- layout: below the header, the categories beside the items
    constexpr float kGap = 10, kRowH = 50, kBar = 20, kKindW = 424;
    const float h = std::min(root[3] - 40, kPageH);
    const float x0 = root[0] + (root[2] - kW) * 0.5f, y0 = root[1] + (root[3] - h) * 0.5f, x = x0 + kPad;
    const Pointer p = ReadPointer(root, in);
    if (p.pressed) g_selected = kNone;
    bool clickedField = false;
    const int tab = Header(p, in, x0, y0, h, g_selected, nudge, toggle, clickedField);

    float y = y0 + UnderTabs();
    const float bottom = y0 + h - 186;

    // ---- the categories: a click on one shows its items, Add and Remove put all of it on the list
    const float kindY = y + 36;
    const int kindRows = std::max(1, static_cast<int>((bottom - kindY) / kRowH));
    {
        constexpr float kListW = kKindW - kBar - 8, kDoW = 130;
        const int chosen = ViewAt(g_category), count = kViews;
        static int shown = -1; // the chosen one stays in sight when keys go through them
        if (chosen != shown) g_kindTop = std::clamp(g_kindTop, chosen - kindRows + 1, chosen), shown = chosen;
        if (in.wheel && p.In(x - 10, y, kKindW + 20, bottom - y)) g_kindTop -= in.wheel * 3;
        g_kindTop = std::clamp(g_kindTop, 0, std::max(0, count - kindRows));
        draw::Say(x + 8, y + 2, kKindW - 8, 28, T(Str::Categories), draw::Left, 1.0f, kGold);
        float at = kindY;
        for (int i = g_kindTop; i < g_kindTop + kindRows && i < count; ++i, at += kRowH) {
            const int kind = CategoryAt(i);
            const bool own = kind < 0, here = i == chosen, listed = !own && picker_model::CategoryListed(g_rules, kind);
            const bool overDo = !own && g_known && p.In(x + kListW - kDoW, at, kDoW, kCell), over = !overDo && p.In(x, at, kListW, kCell);
            draw::Row(x, at, kListW, kCell, here || listed ? 1.0f : 0.7f);
            if (here || over) draw::Glow(x, at, kListW, kCell, here ? 0.5f : 0.3f);
            if (overDo) draw::Glow(x + kListW - kDoW, at, kDoW, kCell, 0.6f);
            if (here && g_selected == kKindRow) draw::Outline(x, at, kListW, kCell);
            if (listed) draw::Rect(x, at + 2, 4, kCell - 4, kGold);
            draw::Say(x + 14, at + 9, own ? kListW - 20 : kListW - kDoW - 16, 28, ViewName(kind), draw::Left, 1.0f, listed ? kGold : 0);
            if (!own) draw::Say(x + kListW - kDoW, at + 9, kDoW - 14, 28, T(listed ? Str::Remove : Str::Add), draw::Right, overDo ? 1.0f : 0.8f, listed ? kRed : kGreen);
            if (over && p.pressed) category = i - chosen;
            if ((overDo && p.pressed) || (toggle && !own && here && g_selected == kKindRow)) ToggleKind(kind);
        }
        Scroll(p, x + kKindW - kBar, kindY, kindRows, kRowH, count, g_kindTop, g_kindScrolling);
    }

    // ---- the items
    constexpr float kItemsW = kInner - kKindW - kBetween, kListW = kItemsW - kBar - 6;
    constexpr float kTakeW = 170, kLimitX = kListW - kLimitW, kTakeX = kLimitX - kGap - kTakeW, kHaveX = kTakeX - 130;
    const float ix = x + kKindW + kBetween;
    SearchBox(p, ix, y, kItemsW);
    y += kCell + kGap;
    draw::Say(ix + 8, y, kHaveX - 12, 24, ViewName(g_category), draw::Left, 1.0f, kGold);
    if (!g_shown.empty()) {
        draw::Say(ix + kHaveX, y, 118, 24, T(Str::YouHave), draw::Right, 0.6f);
        draw::Say(ix + kLimitX, y, kLimitW, 24, T(Str::Limit), draw::Centre, 0.6f);
    }
    y += 28;
    g_rows = std::max(1, static_cast<int>((bottom - y) / kRowH));
    const int count = static_cast<int>(g_shown.size()), most = std::max(0, count - g_rows);
    if (in.wheel && !p.In(x - 10, kindY, kKindW + 20, bottom - kindY)) g_top -= in.wheel * 3;
    g_top = std::clamp(g_top, 0, most);
    if (g_selected >= count) g_selected = count ? count - 1 : kKindRow;
    const float listY = y;
    for (int i = g_top; i < g_top + g_rows && i < count; ++i, y += kRowH) {
        const Entry& e = g_items[g_shown[i]];
        const auto rule = g_rules.items.find(e.id);
        const bool own = rule != g_rules.items.end() && rule->second.rule != Rule::None;
        const bool ownLimit = rule != g_rules.items.end() && rule->second.limit != kUnset;
        const bool take = filters::Wanted(g_rules, e.id, e.category);
        const int64_t limit = filters::LimitOf(g_rules, e.id, e.currency, g_serverLimit);
        const auto have = g_have.find(e.id);
        const bool full = have != g_have.end() && limit != filters::kNoLimit && have->second >= limit;
        const float alpha = take && !full ? 1.0f : 0.55f;
        if (i == g_selected) draw::Outline(ix - 6, y, kListW + 6, kCell);
        else if (p.In(ix, y, kTakeX, kCell)) draw::Glow(ix - 6, y, kListW + 6, kCell, 0.3f);
        const uint8_t* info = itemdb::Info(e.id);
        if (info) draw::Item(ix + 6, y + 4, 38, info, alpha);
        draw::Say(ix + 56, y + 9, kHaveX - 60, 28, e.name, draw::Left, alpha);
        draw::Say(ix + kHaveX, y + 9, 118, 28, have == g_have.end() ? "..." : std::to_string(have->second), draw::Right, full ? 1.0f : alpha,
                  full ? kRed : 0);
        // the icon and the name switch the item too
        const bool named = g_known && p.pressed && p.In(ix, y, kHaveX, kCell);
        if (TakeCell(p, ix + kTakeX, y, kTakeW, take, own, full) || named || (toggle && i == g_selected)) Toggle(e);
        if (take) // (a skipped item has no use for a number)
            LimitCell(p, ix + kLimitX, y, kLimitW, kItemEdit, e.id, limit, ownLimit, g_known, i == g_selected ? nudge : 0, clickedField);
    }
    if (!count && g_known && g_pending.empty() && (g_category != kFullView || g_fullKnown))
        draw::Lines(ix, listY + 60, kListW, 32, T(g_search.empty() && g_category == kOwnView ? Str::EmptyOwn : Str::NothingFound), draw::Centre, 0.7f);
    Scroll(p, ix + kItemsW - kBar, listY, g_rows, kRowH, count, g_top, g_scrolling);

    // ---- the foot
    Foot(x, y0 + h - 180, kInner, draw::Centre);
    {
        const float by = y0 + h - 104;
        static constexpr Str kLabels[4] = {Str::TakeShown, Str::LeaveShown, Str::ResetShown, Str::Back};
        for (int i = count ? 0 : 3; i < 4; ++i) { // nothing shown: nothing to pick up, skip or reset
            const float bx = x + i * (kButtonW + kGap);
            const bool over = p.In(bx, by, kButtonW, kButtonH);
            draw::Button(bx, by, kButtonW, kButtonH, T(kLabels[i]), over);
            if (!over || !p.pressed) continue;
            if (i == 3) out.back = true;
            else if (i == 2) ResetShown();
            else SetShown(i == 0);
        }
    }
    if (p.pressed && !clickedField && g_edit != kNoEdit) EndEdit(true);
    if (category) {
        g_category = CategoryAt(((ViewAt(g_category) + category) % kViews + kViews) % kViews);
        g_fullAskAt = 0;
        g_filterDirty = true, g_top = 0, g_selected = g_selected >= 0 ? kKindRow : g_selected;
    }
    Talk(out);

#ifdef AL_DEV
    char head[900];
    snprintf(head, sizeof(head),
             "{\"open\":true,\"items\":true,\"skipped\":%s,\"gear\":%d,\"kindX\":%.0f,\"kindY\":%.0f,\"kindTop\":%d,\"kindRows\":%d,\"modeY\":%.0f,\"settingsY\":%.0f,\"known\":%s,\"total\":%zu,\"pending\":%zu,\"shown\":%d,\"top\":%d,\"category\":%d,"
             "\"yourLimit\":%lld,\"serverLimit\":%lld,\"listX\":%.0f,\"listY\":%.0f,\"rowH\":%.0f,\"takeX\":%.0f,\"limitX\":%.0f,\"footY\":%.0f,\"tabY\":%.0f,\"tabX\":%.0f,\"end\":%.1f,\"mark\":%d,\"tell\":%d,\"rows\":[",
             picker_model::ListIsSkipped(g_rules) ? "true" : "false", g_rules.gearLevel, x, kindY, g_kindTop, kindRows, y0 + kRulesTop, y0 + kRulesTop + kCell + 10,
             g_known ? "true" : "false", g_items.size(), g_pending.size(), count, g_top, g_category,
             static_cast<long long>(YourLimit()), static_cast<long long>(g_serverLimit), ix, listY, kRowH, ix + kTakeX, ix + kLimitX, y0 + h - 104,
             y0 + TabTop(), x + kInner * 0.5f, g_searchEnd, g_selected, g_reader.tells ? static_cast<int>(g_rules.tell) : -1);
    std::string snap = head;
    for (int i = g_top; i < g_top + g_rows && i < count; ++i) {
        const Entry& e = g_items[g_shown[i]];
        std::string name;
        for (char c : e.name)
            if (c != '"' && c != '\\' && static_cast<unsigned char>(c) >= 0x20) name += c;
        const auto have = g_have.find(e.id);
        snap += (i > g_top ? "," : "") + std::string("{\"id\":") + std::to_string(e.id) + ",\"name\":\"" + name + "\",\"category\":" +
                std::to_string(e.category) + ",\"take\":" + (filters::Wanted(g_rules, e.id, e.category) ? "true" : "false") + ",\"limit\":" +
                std::to_string(filters::LimitOf(g_rules, e.id, e.currency, g_serverLimit)) + ",\"have\":" +
                (have == g_have.end() ? std::string("null") : std::to_string(have->second)) + "}";
    }
    g_snapshot = snap + "]}";
#endif
    if (tab == 0) ShowSimple(true);
}

const char* CategoryName(int kind) { return KindName(kind); }

std::string NameOf(uint32_t item)
{
    Entry e;
    e.id = item;
    FillName(e);
    return e.name;
}

void RenewNames()
{
    g_pending.clear();
    for (Entry& e : g_items) e.name.clear(), g_pending.push_back(e.id);
    g_sorted = false, g_filterDirty = true;
}

std::string Snapshot() { return g_snapshot; }

} // namespace picker
