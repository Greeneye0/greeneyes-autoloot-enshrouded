// The mark on the items auto loot leaves, its key, and the key's hint (marks.h).
//
// The game draws every item slot with doItemSlot(slot, style, badge) (re/atlas/ui-framework.md): *slot is the slot's
// data, with the item in it; a flag of the style is set for the slot a controller is on; an action bar slot has its number
// in the upper left corner, from the key the slot points at (layout_table.cpp finds all three). The first picture drawn inside is the slot's background: the slot's own place.
// The sign goes over the finished slot into the corner the game keeps free, in the slot's own widget: a widget more in
// the grid would move the slots behind it, and the controller's way through them.
//
// The key's hint: doActionHints(span {entries, count}, options) draws a bar of them, at the foot of the screen and on the
// card of the item pointed at, with doActionHint(entry, params) for each. Ours is drawn by a call of our own between two of
// the game's. (Quick Deposit hands on entries of its own there and knows them again by their address: the list is never
// copied here.) The key comes from the binding of the hint's action, so for that one call the binding of an action of the
// server list, unused here, says ours (game_hints.h).
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "frame.h"
#include "game_hints.h"
#include "greeneye.h"
#include "kit.h"
#include "lang.h"
#include "layout_table.h"
#include "log.h"
#include "marks.h"
#include "scan.h"
#include "ui.h"

namespace marks {
namespace {

namespace inp = greeneye::input;
using al_layout::A;

using SlotFn = void (*)(uint8_t** slot, void* style, void* badge);
using DrawRealFn = void (*)(void* widget, const float* rect, uint32_t picture, uint64_t colour);
struct Span {
    uint8_t* data;
    uint64_t count;
};
using BarFn = void (*)(Span* span, uint8_t* options);
using HintFn = bool (*)(uint8_t* entry, void* params); // was it drawn
SlotFn g_originalSlot = nullptr;
DrawRealFn g_originalDraw = nullptr;
BarFn g_originalBar = nullptr;
HintFn g_originalHint = nullptr;

bool g_on = false;        // a screen with items to mark is up, and the player's list is known
bool g_pad = false;       // the game shows controller buttons
inp::Binding g_key;
uint32_t g_pointed = 0;   // the item pointed at

// ---- the slots ---------------------------------------------------------------------------------------------------

struct Slot { // being drawn
    uint32_t item = 0;
    bool selected = false, numbered = false;
    uint8_t* node = nullptr; // of its widget, from its first picture on
    float rect[4] = {};
} g_slot;
struct Seen {
    uint32_t item;
    bool selected;
    float rect[4];
};
constexpr size_t kMostSlots = 512;
std::vector<Seen> g_drawing, g_seen; // of the pass being built, and of the one before it

uint32_t ReadSlot(uint8_t** slot, const uint8_t* style, bool& selected, bool& numbered)
{
    __try {
        const uint8_t* data = slot ? *slot : nullptr;
        if (!data) return 0;
        selected = style && style[A.slotSelected];
        numbered = slot[A.slotKey / 8] != nullptr;
        return *reinterpret_cast<const uint32_t*>(data + A.slotItem);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// The list says so: a "no" on what auto loot leaves, or, if the list names all it takes, a check mark on those.
void DrawSign(const Slot& s)
{
    const picker::Mark mark = picker::MarkOf(s.item);
    uint8_t* bundle = mark == picker::kNoMark ? nullptr : ui::Assets();
    const float w = s.rect[2], h = s.rect[3], side = std::min(w, h);
    if (!bundle || !(side > 16) || w > 400 || h > 400) return;
    __try {
        alignas(16) uint8_t widget[0x80] = {};
        *reinterpret_cast<uint8_t**>(widget + 8) = s.node;
        const float box = side * 0.22f, edge = side * 0.055f, in = box * 0.08f; // as the game's own in the other corner
        const float back[4] = {s.rect[0] + edge, s.rect[1] + edge + (s.numbered ? side * 0.24f : 0), box, box}; // under an action bar slot's number
        const float sign[4] = {back[0] + in, back[1] + in, box - 2 * in, box - 2 * in};
        const uint32_t plain = 0;
        const auto colour = [](uint32_t rgba) { return uint64_t(rgba) | uint64_t(0x3f800000u) << 32; };
        const uint64_t dark = colour(0xd0141018u), lit = colour(mark == picker::kLeftOut ? 0xff6f80ffu : 0xff8fe0a0u); // 0xAABBGGRR
        const panel::Kit& kit = panel::Tools();
        kit.drawImage(widget, back, &plain, &dark);
        alignas(16) uint8_t tmp[16];
        kit.drawImage(widget, sign, kit.image(kit.uiCtx(), tmp, bundle + (mark == picker::kLeftOut ? A.iconForbidden : A.iconCheck)), &lit);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void DrawHook(void* widget, const float* rect, uint32_t picture, uint64_t colour)
{
    greeneye::Lease lease;
    if (lease && g_slot.item && !g_slot.node && widget && rect) {
        g_slot.node = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(widget) + 8);
        memcpy(g_slot.rect, rect, sizeof(g_slot.rect));
    }
    g_originalDraw(widget, rect, picture, colour);
}

void SlotHook(uint8_t** slot, void* style, void* badge)
{
    greeneye::Lease lease;
    const Slot outer = g_slot;
    g_slot = Slot{};
    if (lease && g_on) g_slot.item = ReadSlot(slot, static_cast<const uint8_t*>(style), g_slot.selected, g_slot.numbered);
    g_originalSlot(slot, style, badge);
    const Slot done = g_slot;
    g_slot = outer;
    if (!done.item || !done.node) return;
    if (g_drawing.size() < kMostSlots) {
        Seen s{done.item, done.selected, {}};
        memcpy(s.rect, done.rect, sizeof(s.rect));
        g_drawing.push_back(s);
    }
    DrawSign(done);
}

uint32_t Pointed()
{
    const frame::MouseState& mouse = frame::Mouse();
    for (size_t i = g_seen.size(); i-- > 0;) { // the last drawn lies on top
        const Seen& s = g_seen[i];
        if (g_pad ? s.selected : mouse.have && mouse.unitsX >= s.rect[0] && mouse.unitsX < s.rect[0] + s.rect[2] && mouse.unitsY >= s.rect[1] && mouse.unitsY < s.rect[1] + s.rect[3])
            return s.item;
    }
    return 0;
}

// ---- the hint ----------------------------------------------------------------------------------------------------

// The bar at the foot of a screen is one row that grows to the left. With other mods' hints in it, or in a language of longer
// words, ours would push the first ones off the screen: then it only shows on the item's card, which has more than one row.
struct Room {
    bool show = true;
    bool drawn = false;   // the bar, since the frame before
    int same = 0;         // frames with the same hints
    float left = -10000;  // where the bar begins, as the pass before laid it out; -10000: not known yet
    float shownLeft = 0;  // where it began with ours
    float width = 0;      // so much ours takes
};
constexpr float kEdge = 20;
std::map<int, Room> g_rooms; // by screen
int g_screen = 0;

void Decide(Room& r)
{
    if (!r.drawn) return;
    r.drawn = false;
    if (r.left < -9000 || ++r.same < 4) return;
    if (r.show) {
        if (r.left >= kEdge) return;
        r.show = false, r.shownLeft = r.left, r.width = 0, r.same = 0;
    } else if (r.width == 0) {
        r.width = std::max(r.left - r.shownLeft, 1.0f);
    } else if (r.left - r.width >= kEdge + 10) { // fewer hints than before
        r.show = true, r.same = 0;
    }
}

constexpr size_t kMostEntry = 0x80;
struct Tip { // where ours goes in the bar being drawn
    bool wanted = false, before = false, spaced = false;
    Room* room = nullptr; // still to be measured
    uint8_t beside[kMostEntry] = {}; // the game's hint it goes before or behind, known by what is in it: another mod may have copied it
} g_tip;

uint8_t* Record(uint8_t action)
{
    auto* g = static_cast<uint8_t*>(ui::G());
    uint8_t* owner = g ? *reinterpret_cast<uint8_t**>(g + 0xd0) : nullptr;
    return owner && *reinterpret_cast<void**>(owner) ? owner + 0x10 + A.uiBindings + action * greeneye::hints::kRecordSize : nullptr;
}

bool DrawTip(void* params)
{
    uint8_t* record = Record(A.actionTip);
    if (!record) return false;
    alignas(16) uint8_t entry[kMostEntry];
    memcpy(entry, g_tip.beside, sizeof(entry));
    entry[0] = A.actionTip;
    entry[1] = 1;                       // enabled
    memset(entry + 8, 0, 8);            // no switch of its own
    entry[0x1a] = 7;                    // shown, everywhere
    memset(entry + 0x38, 0, sizeof(entry) - 0x38);
    entry[A.hintOwnText] = 1;
    const lang::Str words = picker::Leaves(g_pointed) ? lang::Str::HintTake : lang::Str::HintLeave;
    const greeneye::hints::Text text = greeneye::hints::MakeText(lang::T(words));
    memcpy(entry + 0x20, &text, sizeof(text));
    uint8_t saved[greeneye::hints::kRecordSize];
    memcpy(saved, record, sizeof(saved));
    greeneye::hints::WriteRecord(record, g_key);
    const bool drawn = g_originalHint(entry, params);
    memcpy(record, saved, sizeof(saved));
    return drawn;
}

// An empty piece in the row, under a key of its own (the game counts the others). Where it was in the pass before.
const float* Empty(uint64_t key, float width, float height)
{
    static float rect[4];
    alignas(16) uint8_t widget[0x80] = {};
    const float size[2] = {width, height};
    uint64_t packed;
    memcpy(&packed, size, sizeof(packed));
    panel::Tools().begin(widget, key);
    uint8_t* node = *reinterpret_cast<uint8_t**>(widget + 8);
    if (node) memcpy(rect, node + 0x114, sizeof(rect)), panel::Tools().setSize(node, packed);
    else memset(rect, 0, sizeof(rect));
    panel::Tools().end(widget);
    return rect;
}

// The room the bar leaves between two of its hints.
void Space()
{
    if (g_tip.spaced) Empty(0x4c414d61726b0001ull, 30, 30);
}

bool HintHook(uint8_t* entry, void* params)
{
    greeneye::Lease lease;
    if (lease && g_tip.room) { // before the first one
        const float* at = Empty(0x4c414d61726b0002ull, 0, 1);
        g_tip.room->left = at[3] == 1 ? at[0] : -10000;
        g_tip.room = nullptr;
    }
    if (!lease || !g_tip.wanted || !entry || memcmp(entry, g_tip.beside, A.hintEntrySize) != 0) return g_originalHint(entry, params);
    g_tip.wanted = false; // once
    if (g_tip.before) {
        if (DrawTip(params)) Space();
        return g_originalHint(entry, params);
    }
    const bool drawn = g_originalHint(entry, params);
    if (drawn) Space();
    return DrawTip(params) || drawn;
}

void BarHook(Span* span, uint8_t* options)
{
    greeneye::Lease lease;
    const Tip outer = g_tip;
    g_tip = Tip{};
    if (lease && g_on && span && span->data && span->count && span->count <= 32 && options && greeneye::hints::ShowsOn(g_key, g_pad)) {
        const uint8_t *before = nullptr, *last = nullptr;
        bool backpack = false; // the bar at the foot of the backpack: it can sort
        for (uint64_t i = 0; i < span->count; ++i) {
            const uint8_t* e = span->data + i * A.hintEntrySize;
            if (!(e[0x1a] & 4)) continue;
            backpack |= e[0] == A.actionSort;
            if (!before && (e[0] == A.actionTutorial || e[0] == A.actionBack)) before = e; // those two always come last
            last = e;
        }
        if (last && (backpack || g_pointed)) { // any other bar (the item's card, a chest's): only with an item to mark
            g_tip.wanted = true;
            g_tip.before = before != nullptr;
            g_tip.spaced = options[0] && !options[1];
            if (g_tip.spaced) {
                g_tip.room = &g_rooms[g_screen];
                g_tip.room->drawn = true;
                g_tip.wanted = g_tip.room->show;
            }
            memcpy(g_tip.beside, before ? before : last, A.hintEntrySize);
        }
    }
    g_originalBar(span, options);
    g_tip = outer;
}

bool g_testPress = false;

} // namespace

bool Screen(int screen) { return A.marks && (screen == A.screenInventory || screen == A.screenLootChest || screen == A.screenStorage); }

bool Active() { return g_on; }

void Tick(const State& s, picker::Output& out)
{
    if (!g_originalSlot) return;
    g_seen.swap(g_drawing);
    g_drawing.clear();
    const bool here = Screen(s.screen) && !s.window;
    if (frame::First()) picker::Background(here && s.lists, out);
    g_on = here && picker::Known();
    g_pad = greeneye::hints::PadInUse();
    if (s.key) g_key = *s.key;
    g_pointed = g_on ? Pointed() : 0;
    g_screen = s.screen;
    if (!frame::First()) return;
    Decide(g_rooms[g_screen]);
    static bool was = false; // a key that is already down when an item comes under the pointer does nothing
    const bool down = frame::Focused() && !s.typing && (inp::KeysHeld(g_key, frame::Held) || inp::PadHeld(g_key, frame::Pad()));
    const bool pressed = (down && !was) || g_testPress;
    was = down;
    g_testPress = false;
    if (pressed && g_pointed) picker::Flip(g_pointed);
}

void Init()
{
    if (!A.marks) {
        Log("marks: this game version is new to the mod (see the lines above) - no marking in the backpack");
        return;
    }
    // doItemSlot: mov rax, rsp; push rbp/r15; lea rbp, [rax-228h] (13 bytes). DrawImageReal: 12.
    g_originalDraw = static_cast<DrawRealFn>(InstallHook(A.drawImageReal, reinterpret_cast<void*>(&DrawHook), 12));
    if (g_originalDraw) g_originalSlot = static_cast<SlotFn>(InstallHook(A.itemSlot, reinterpret_cast<void*>(&SlotHook), 13));
    if (!g_originalSlot) {
        Log("marks: could not patch the game");
        return;
    }
    if (!A.tips) {
        Log("marks: no key hint in this game version (see the lines above)");
        return;
    }
    // doActionHint: push rbp/rbx/rsi/rdi; lea rbp, [rsp-1f8h] (13). doActionHints: mov [rsp+20h], rbx; push rbp/rsi/rdi/r12/r13 (12).
    g_originalHint = static_cast<HintFn>(InstallHook(A.hintEntry, reinterpret_cast<void*>(&HintHook), 13));
    if (g_originalHint) g_originalBar = static_cast<BarFn>(InstallHook(A.hintBar, reinterpret_cast<void*>(&BarHook), 12));
    if (!g_originalBar) Log("marks: could not patch the game's key hints");
}

#ifdef AL_DEV
void TestPress() { g_testPress = true; }
std::string Report()
{
    std::string text = "{\"on\":" + std::string(g_on ? "true" : "false") + ",\"known\":" + (picker::Known() ? "true" : "false") + ",\"hooks\":" + std::to_string(!!g_originalSlot + !!g_originalBar * 2) +
                       ",\"pointed\":" + std::to_string(g_pointed) + ",\"room\":[" + std::to_string(g_rooms[g_screen].show) + "," + std::to_string(g_rooms[g_screen].left) + "," + std::to_string(g_rooms[g_screen].width) + "],\"slots\":[";
    for (size_t i = 0; i < g_seen.size() && i < 40; ++i) {
        char one[120];
        sprintf_s(one, "%s[%u,%d,%d,%.0f,%.0f,%.0f]", i ? "," : "", g_seen[i].item, static_cast<int>(picker::MarkOf(g_seen[i].item)), g_seen[i].selected, g_seen[i].rect[0], g_seen[i].rect[1], g_seen[i].rect[2]);
        text += one;
    }
    return text + "]}";
}
#endif

} // namespace marks
