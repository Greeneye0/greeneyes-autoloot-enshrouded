// The game draws the loot window's item details with one call of its item view (doItemDetailView, by its front that every
// caller uses), and that builds a column of texts and ends it. Both calls are taken: the first one says which item it is,
// and before the column ends two more texts go into it, made as the game makes its own there (an item's description and
// its red "you can't use this" notes): the style from the bundle, as wide as the column, wrapped by the game.
#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <utility>
#include <vector>
#include "frame.h"
#include "greeneye.h"
#include "kit.h"
#include "lang.h"
#include "layout_table.h"
#include "log.h"
#include "picker.h"
#include "scan.h"
#include "ui.h"
#include "why.h"
#include "why_rule.h"

namespace why {
namespace {

using al_layout::A;
using lang::Str;
using lang::T;

using ViewFn = uint64_t (*)(void* request, uint64_t b, uint64_t c, uint64_t d);
using EndFn = void (*)(void* widget);
ViewFn g_originalView = nullptr;
EndFn g_originalEnd = nullptr;
thread_local uint32_t t_item = 0; // the loot window shows its details right now

std::mutex g_lock; // the answers come from the game's chat
uint32_t g_answeredOf = 0;
std::vector<Said> g_answered;
bool g_new = false;
std::atomic<bool> g_older{false};       // the host doesn't know the question
std::atomic<ULONGLONG> g_askedAt{0};

std::vector<Said> g_shown; // the same for all passes of a frame
uint32_t g_shownOf = 0;
uint32_t g_open = 0;       // the container; 0: none
ULONGLONG g_nextAsk = 0;
int g_unanswered = 0;

constexpr ULONGLONG kAskAgainMs = 10000, kNoAnswerMs = 1500;
constexpr int kMostUnanswered = 4;

// ---- the texts ---------------------------------------------------------------------------------------------------

std::string With(Str format, const char* a, const char* b = "")
{
    char text[600];
    snprintf(text, sizeof(text), T(format), a, b);
    return text;
}
std::string With(Str format, long long a, long long b = 0) { return With(format, std::to_string(a).c_str(), std::to_string(b).c_str()); }

std::string TextOf(const Said& s)
{
    const auto off = [](Str setting) { return With(Str::WhySetTo, T(setting), T(Str::Off)); };
    switch (s.reason) {
    case Reason::Taken: return T(Str::WhyTaken);
    case Reason::ServerOff: return T(Str::ServerOff);
    case Reason::Off: return off(Str::RowMine);
    case Reason::Visitor: return T(Str::WhyVisitor);
    case Reason::Corpses: return off(Str::RowCorpses);
    case Reason::Chests: return off(Str::RowChests);
    case Reason::Halls: return With(Str::WhySetTo, T(Str::RowChests), T(Str::ChestsOutside));
    case Reason::Bosses: return off(Str::RowBosses);
    case Reason::Bases: return off(Str::RowBases);
    case Reason::BasesSimilar: return With(Str::WhySetTo, T(Str::RowBases), T(Str::BasesSimilar));
    case Reason::Quest:
    case Reason::Unique: return off(Str::RowFinds);
    case Reason::Other: return T(Str::WhyOther);
    case Reason::Skipped: return T(Str::WhySkipped);
    case Reason::SkippedKind: return With(Str::WhyCategory, picker::CategoryName(static_cast<int>(s.a)));
    case Reason::NotListed: return T(Str::WhyNotListed);
    case Reason::Limit: return With(Str::WhyLimit, s.a, s.b);
    case Reason::Gear: return With(Str::WhyGear, s.a, s.b);
    case Reason::Radius: return With(Str::WhyRadius, filters::Meters(static_cast<int>(s.a)).c_str());
    case Reason::Full: return T(Str::WhyFull);
    case Reason::Taming: return T(Str::WhyTaming);
    default: return {};
    }
}

// ---- in the item details -----------------------------------------------------------------------------------------

// One text at the end of the column that is being built. rgba 0: the style's own color.
void Text(const std::string& text, float above, uint32_t rgba)
{
    uint8_t* bundle = ui::Assets();
    if (!bundle || text.empty()) return;
    const panel::Kit& kit = panel::Tools();
    const ui::Text t = ui::MakeText(text.c_str());
    constexpr uint16_t kTopLeft = 0x0101;
    alignas(16) uint8_t label[0x400] = {};
    kit.beginLabel(label, &t, bundle + A.viewText, 1);
    if (uint8_t* node = *reinterpret_cast<uint8_t**>(label + 8)) {
        const float size[2] = {1, 0}, margins[4] = {0, above, 0, 0}; // all of the width, as high as its lines
        memcpy(node + 0x6c, &kTopLeft, sizeof(kTopLeft));
        memcpy(node + 0x90, size, sizeof(size));
        memcpy(node + 0x98, margins, sizeof(margins));
    }
    memcpy(label + 0x38, &kTopLeft, sizeof(kTopLeft));
    label[0x3d] = 1; // shown
    label[0x3e] = 1; // in as many lines as it takes
    if (rgba) {
        const struct { uint32_t rgba; float brightness; } colour{rgba, 1.0f};
        memcpy(label + 0xb0, &colour, sizeof(colour));
        label[0xd4] |= 1;
        *reinterpret_cast<uint16_t*>(label + 0x90) |= 0x40;
        *reinterpret_cast<uint16_t*>(label + 0x92) = 0;
    }
    kit.endLabel(label);
}

void Draw(uint32_t item)
{
    const Said* said = Find(g_shown, item);
    if (!said) return;
    const std::string text = TextOf(*said);
    if (text.empty()) return;
    Text(T(said->reason == Reason::Taken ? Str::RowMine : Str::NotPicked), 14, 0xff68cce8u); // as over the other messages
    if (said->reason == Reason::Quest || said->reason == Reason::Unique) Text(T(said->reason == Reason::Quest ? Str::ChestQuest : Str::ChestUnique), 2, 0);
    Text(text, 2, 0);
}

uint32_t ItemOf(const void* request)
{
    __try {
        return *reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(request) + A.viewItem);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

uint64_t ViewHook(void* request, uint64_t b, uint64_t c, uint64_t d)
{
    greeneye::Lease lease;
    t_item = lease && request && !g_shown.empty() ? ItemOf(request) : 0;
    const uint64_t result = g_originalView(request, b, c, d);
    t_item = 0;
    return result;
}

void ViewEndHook(void* widget)
{
    if (t_item) { // (never without the lease)
        const uint32_t item = t_item;
        t_item = 0;
        Draw(item);
    }
    g_originalEnd(widget);
}

uint32_t Looted(int screen)
{
    if (screen != A.screenLootChest) return 0;
    __try {
        const auto* client = static_cast<const uint8_t*>(ui::Client());
        return client ? *reinterpret_cast<const uint32_t*>(client + A.looted) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

} // namespace

bool Answer(std::string_view line)
{
    uint32_t entity = 0;
    std::vector<Said> said;
    if (!Read(line, entity, said)) return false;
    std::lock_guard<std::mutex> lock(g_lock);
    g_answeredOf = entity, g_answered = std::move(said), g_new = true;
    return true;
}

void NotUnderstood()
{
    if (GetTickCount64() - g_askedAt.load() < 5000) g_older = true;
}

void Tick(int screen, bool known, void (*ask)(const std::string& line))
{
    if (!g_originalEnd) return;
    if (screen <= 0) g_older = false; // the next world's host is another one
    if (frame::First()) {
        const uint32_t open = Looted(screen);
        if (open != g_open) g_open = open, g_nextAsk = 0, g_unanswered = 0;
        if (open && known && !g_older.load() && g_unanswered < kMostUnanswered && frame::Now() >= g_nextAsk) {
            ++g_unanswered;
            g_nextAsk = frame::Now() + kNoAnswerMs;
            g_askedAt = GetTickCount64();
            ask("/loot " + std::string(kAsk) + std::to_string(open));
        }
    }
    if (!frame::Last()) return; // all passes of a frame show the same
    if (g_shownOf != g_open) g_shown.clear(), g_shownOf = g_open;
    std::lock_guard<std::mutex> lock(g_lock);
    if (!std::exchange(g_new, false) || g_answeredOf != g_open || !g_open) return;
    g_shown = std::move(g_answered);
    g_unanswered = 0, g_nextAsk = frame::Now() + kAskAgainMs;
}

void Init()
{
    if (!A.why) {
        Log("why: this game version is new to the mod (see the lines above) - the loot window doesn't say why an item stays");
        return;
    }
    g_originalView = reinterpret_cast<ViewFn>(RedirectCall(A.lootView, reinterpret_cast<void*>(&ViewHook)));
    if (g_originalView) g_originalEnd = reinterpret_cast<EndFn>(RedirectCall(A.viewEnd, reinterpret_cast<void*>(&ViewEndHook)));
    if (!g_originalEnd) Log("why: could not patch the game's item details");
}

#ifdef AL_DEV
std::string Report()
{
    std::string text = "{\"hooks\":" + std::to_string(!!g_originalView + !!g_originalEnd * 2) + ",\"open\":" + std::to_string(g_open) + ",\"older\":" + (g_older ? "true" : "false") + ",\"said\":[";
    for (size_t i = 0; i < g_shown.size(); ++i)
        text += std::string(i ? "," : "") + "[" + std::to_string(g_shown[i].item) + "," + std::to_string(static_cast<int>(g_shown[i].reason)) + "," + std::to_string(g_shown[i].a) + "," + std::to_string(g_shown[i].b) + "]";
    return text + "]}";
}
#endif

} // namespace why
