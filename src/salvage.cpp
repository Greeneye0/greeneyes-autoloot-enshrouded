// Salvaging as the game does it: the player's game puts an ItemAction {slot, type Trash, a new version} into its
// PlayerInput, and the server's "inventory_actions" system runs it once, when the version differs from the one in
// ServerConsumedPlayerInput. It works out the runes from the piece's level, rarity and perks and swaps the piece for
// them in one transaction (no room for the runes: nothing happens). This hook puts such a request there for the length
// of one run, only while the player has none of their own waiting, and puts their last one back afterwards.
#include <windows.h>
#include <atomic>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include "bag_pages.h"
#include "ecs.h"
#include "itemdb.h"
#include "layout_table.h"
#include "log.h"
#include "salvage.h"
#include "salvage_rule.h"
#include "scan.h"

namespace salvage {
namespace {

using al_layout::A;
using SystemFn = void (*)(void* world, void* a, void* b, void* c);
SystemFn g_original = nullptr;

constexpr uint32_t kInventory = ecs::Id("keen::ecs::Inventory"), kInventorySetup = ecs::Id("keen::ecs::InventorySetup");
constexpr uint32_t kItemState = ecs::Id("keen::ecs::ItemState"), kPlayerInput = ecs::Id("keen::ecs::PlayerInput");
constexpr uint32_t kConsumed = ecs::Id("keen::ecs::ServerConsumedPlayerInput"), kSlots = ecs::Id("keen::ecs::SlotSelection");
constexpr int kStacks = 8, kActionSize = 24;
enum : uint8_t { kCustomization = 1, kEquipment = 2, kCurrency = 3, kGeneric = 4 }; // keen::InventoryCategory
constexpr ULONGLONG kLookMs = 250;

struct Request {
    void* registry = nullptr; // the world it is for; null: none
    uint32_t player = 0, piece = 0, item = 0;
    uint64_t slot = 0;
    uint16_t stateType = 0xffff, inputType = 0xffff, consumedType = 0xffff;
    ULONGLONG until = 0;
};
Request g_requests[16];
std::atomic<int> g_waiting{0};
std::mutex g_requestLock;

struct World {
    Tracker tracker;
    ULONGLONG usedAt = 0;
    std::map<uint64_t, ULONGLONG> nextLook, firstLook;
    std::map<uint64_t, bag_pages::List> pages; // of a player at the last look
    std::map<uint32_t, Gear> asked; // what was asked for, for the log and the message
};
std::map<void*, std::unique_ptr<World>> g_worlds;
std::mutex g_worldLock;
std::atomic<bool> g_faulted{false};

// what players are still to be told of
struct Untold {
    uint64_t account;
    Done piece;
    ULONGLONG at;
};
std::vector<Untold> g_untold;
std::mutex g_untoldLock;
std::atomic<bool> g_anyUntold{false};
constexpr ULONGLONG kTellWithinMs = 30000; // nobody there to tell any more

void Tell(uint64_t account, const Done& piece, ULONGLONG now)
{
    std::lock_guard<std::mutex> lock(g_untoldLock);
    std::erase_if(g_untold, [&](const Untold& u) { return now - u.at > kTellWithinMs; });
    if (g_untold.size() < 256) g_untold.push_back({account, piece, now});
    g_anyUntold = true;
}

std::mutex g_toldLock;
std::map<uint64_t, keep_marks::Told> g_told; // by account
#ifdef AL_DEV
struct {
    uint64_t account = 0;
    uint32_t item = 0;
    ULONGLONG until = 0;
} g_test;
struct {
    uint64_t account = 0;
    uint32_t item = 0;
    ULONGLONG until = 0;
    bool stowed = false; // "Backpack Too"
} g_auto; // the automatic rule for one item only, whatever the player's own setting is
bool OnlyTestItem(uint32_t item) { return item == g_auto.item && itemdb::Salvageable(item); }
std::map<uint64_t, std::string> g_bags;
#endif

World& WorldOf(void* registry, ULONGLONG now) // under g_worldLock
{
    for (auto it = g_worlds.begin(); it != g_worlds.end();)
        it = it->first != registry && now - it->second->usedAt > 60000 ? g_worlds.erase(it) : std::next(it);
    auto& w = g_worlds[registry];
    if (!w) w = std::make_unique<World>();
    w->usedAt = now;
    return *w;
}

// The gear in a player's bags, and what they wear. -1: not readable.
// before: the rows at the last look; pages: now.
int ReadGear(uint64_t* ctx, uint32_t player, Gear* out, int max, const bag_pages::List& before, bag_pages::List& pages)
{
    __try {
        auto* world = reinterpret_cast<void*>(ctx[0]);
        const uint16_t setupType = ecs::TypeIndex(ctx, kInventorySetup);
        const uint8_t* setup = ecs::ComponentOf(ecs::WorldRecord(ctx, player), setupType);
        const uint16_t inventoryType = ecs::TypeIndex(ctx, kInventory), stateType = ecs::TypeIndex(ctx, kItemState);
        if (!setup || inventoryType == 0xffff || stateType == 0xffff) return -1;
        // the two rows of the action bar; while they are not known, nothing counts as lying in the backpack
        uint32_t bar[2] = {};
        if (const uint8_t* slots = A.salvageBackpack ? ecs::ComponentOf(ecs::WorldRecord(ctx, player), ecs::TypeIndex(ctx, kSlots)) : nullptr) memcpy(bar, slots + A.actionBar, sizeof(bar));
        bag_pages::Collect(setup, A.links, A.linkCategories, [&](uint32_t e) { return ecs::ComponentOf(ecs::RecordIn(world, e), setupType); }, pages);
        bool barKnown = bar[0] && bar[1] && bar[0] != bar[1];
        for (const uint32_t row : bar) {
            bool there = false;
            for (int i = 0; i < pages.count; ++i) there |= pages.at[i].entity == row;
            barKnown &= there;
        }
        int n = 0;
        for (int i = 0; i < pages.count; ++i) {
            const auto [entity, category] = pages.at[i];
            if (category == kCustomization || category == kCurrency) continue;
            const uint8_t* page = ecs::ComponentOf(ecs::RecordIn(world, entity), inventoryType);
            bool newRow = true;
            for (int k = 0; k < before.count && newRow; ++k) newRow = before.at[k].entity != entity;
            for (int s = 0; page && s < kStacks && n < max; ++s) {
                auto stack = reinterpret_cast<const uint32_t*>(page + s * 12);
                if (!stack[0] || !stack[1] || !stack[2]) continue;
                const uint8_t* state = ecs::ComponentOf(ecs::RecordIn(world, stack[2]), stateType);
                if (!state || *reinterpret_cast<const uint32_t*>(state + A.stateItem) != stack[0]) continue;
                Gear& g = out[n++];
                g.entity = stack[2], g.item = stack[0], g.newRow = newRow;
                g.rarity = state[A.stateRarity], g.level = state[A.stateLevel];
                const uint16_t mask = *reinterpret_cast<const uint16_t*>(state + A.stateMask);
                g.worn = category == kEquipment || (mask >> A.stateEquipped & 1);
                memcpy(&g.slot, state + A.stateSlot, sizeof(g.slot));
                // the piece has to say it lies in just this slot
                uint32_t holder;
                memcpy(&holder, state + A.stateSlot + A.slotEntity, 4);
                if (state[A.stateSlot + A.slotIndex] != i * kStacks + s && holder != entity) g.worn = true;
                g.stowed = barKnown && !g.worn && category == kGeneric && entity != bar[0] && entity != bar[1] && filters::IsGear(itemdb::Kind(g.item));
            }
        }
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

struct Swapped {
    uint8_t action[kActionSize];
    uint32_t consumed, version;
    Request request;
    bool ran;
};

uint8_t* Part(void* world, uint32_t entity, uint16_t type) { return ecs::ComponentOf(ecs::RecordIn(world, entity), type); }

// Puts the request into the player's input. 0: not now (their own is waiting), -1: the piece is no longer there.
int PutIn(void* world, const Request& r, Swapped& out)
{
    __try {
        uint8_t* input = Part(world, r.player, r.inputType);
        uint8_t* consumed = Part(world, r.player, r.consumedType);
        const uint8_t* state = Part(world, r.piece, r.stateType);
        if (!input || !consumed || !state) return -1;
        if (*reinterpret_cast<const uint32_t*>(state + A.stateItem) != r.item || memcmp(state + A.stateSlot, &r.slot, sizeof(r.slot)) != 0 ||
            (*reinterpret_cast<const uint16_t*>(state + A.stateMask) >> A.stateEquipped & 1))
            return -1;
        uint8_t* action = input + A.inputAction;
        const uint32_t version = *reinterpret_cast<const uint32_t*>(action + A.actionVersion);
        out.consumed = *reinterpret_cast<const uint32_t*>(consumed + A.consumedAction);
        if (version != out.consumed) return 0;
        memcpy(out.action, action, kActionSize);
        out.version = version ^ 0x40000000u;
        out.request = r;
        out.ran = false;
        memset(action + A.actionSecond, 0, A.slotSize);
        memcpy(action + A.actionSlot, &r.slot, sizeof(r.slot));
        action[A.actionType] = static_cast<uint8_t>(A.salvage);
        *reinterpret_cast<uint32_t*>(action + A.actionVersion) = out.version;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return -1;
    }
}

void PutBack(void* world, Swapped& s)
{
    __try {
        if (uint8_t* input = Part(world, s.request.player, s.request.inputType)) {
            uint8_t* action = input + A.inputAction;
            if (*reinterpret_cast<const uint32_t*>(action + A.actionVersion) == s.version) memcpy(action, s.action, kActionSize);
        }
        if (uint8_t* consumed = Part(world, s.request.player, s.request.consumedType)) {
            auto* version = reinterpret_cast<uint32_t*>(consumed + A.consumedAction);
            if (*version == s.version) *version = s.consumed, s.ran = true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
    }
}

int TakeRequests(void* world, Swapped* out, int max)
{
    void* registry = *static_cast<void**>(world);
    const ULONGLONG now = GetTickCount64();
    std::lock_guard<std::mutex> lock(g_requestLock);
    int n = 0, left = 0;
    for (Request& r : g_requests) {
        if (!r.registry) continue;
        if (r.registry == registry && n < max && now <= r.until) {
            const int put = PutIn(world, r, out[n]);
            n += put == 1;
            if (put != 0) r = Request{};
        } else if (now > r.until) {
            r = Request{};
        }
        left += r.registry != nullptr;
    }
    g_waiting = left;
    return n;
}

void RunWithRequests(void* world, void* a, void* b, void* c)
{
    Swapped swapped[4];
    const int n = TakeRequests(world, swapped, 4);
    g_original(world, a, b, c);
    for (int i = 0; i < n; ++i) {
        PutBack(world, swapped[i]);
        if (!swapped[i].ran) Log("salvage: the game did not run the request for piece e%u", swapped[i].request.piece);
    }
}

void ActionsHook(void* world, void* a, void* b, void* c)
{
    greeneye::Lease lease;
    if (!lease || !g_waiting.load() || g_faulted.load() || !world) {
        g_original(world, a, b, c);
        return;
    }
    RunWithRequests(world, a, b, c);
}

std::string Describe(const Gear& g)
{
    char name[128] = "", line[220];
    if (!itemdb::DebugName(g.item, name, sizeof(name))) name[0] = 0;
    snprintf(line, sizeof(line), "%s (item %u, %s, level %d)", name[0] ? name : "gear", g.item,
             g.rarity >= 0 && g.rarity < filters::Salvage::kRarities ? filters::kRarityNames[g.rarity] : "unknown rarity", g.level);
    return line;
}

void Ask(uint64_t* ctx, uint32_t player, const Gear& g, ULONGLONG now)
{
    Request r;
    r.registry = *reinterpret_cast<void**>(ctx[0]);
    r.player = player, r.piece = g.entity, r.item = g.item, r.slot = g.slot;
    r.stateType = ecs::TypeIndex(ctx, kItemState), r.inputType = ecs::TypeIndex(ctx, kPlayerInput), r.consumedType = ecs::TypeIndex(ctx, kConsumed);
    r.until = now + 900;
    if (r.stateType == 0xffff || r.inputType == 0xffff || r.consumedType == 0xffff) return;
    std::lock_guard<std::mutex> lock(g_requestLock);
    Request* free = nullptr;
    for (Request& each : g_requests) {
        if (each.registry == r.registry && each.player == player) {
            free = &each;
            break;
        }
        if (!free && (!each.registry || now > each.until)) free = &each;
    }
    if (!free) return;
    *free = r;
    int count = 0;
    for (const Request& each : g_requests) count += each.registry != nullptr;
    g_waiting = count;
}

} // namespace

bool Init()
{
    if (!A.salvaging) return false;
    g_original = reinterpret_cast<SystemFn>(InstallHook(A.inventoryActions, reinterpret_cast<void*>(&ActionsHook), 12));
    Log(g_original ? "salvage: ready" : "salvage: the game's inventory system could not be hooked; no salvaging");
    return g_original != nullptr;
}

bool Available() { return g_original && !g_faulted.load(); }

void Taking(uint64_t* ctx, uint64_t account, uint32_t item, uint32_t piece)
{
    if (!Available() || !account || !itemdb::Salvageable(item)) return;
    const ULONGLONG now = GetTickCount64();
    std::lock_guard<std::mutex> lock(g_worldLock);
    WorldOf(*reinterpret_cast<void**>(ctx[0]), now).tracker.Taking(account, item, piece, now);
}

void Stored(void* registry, const uint32_t* pieces, int count)
{
    if (!Available() || !count) return;
    const ULONGLONG now = GetTickCount64();
    std::lock_guard<std::mutex> lock(g_worldLock);
    Tracker& tracker = WorldOf(registry, now).tracker;
    for (int i = 0; i < count; ++i) tracker.Stored(pieces[i], now);
}

void TellKept(uint64_t account, std::string_view line)
{
    if (!account) return;
    std::lock_guard<std::mutex> lock(g_toldLock);
    keep_marks::Told& told = g_told[account];
    const keep_marks::Marks before = told.All();
    if (told.Take(line, GetTickCount64()) && told.All() != before) Log("salvage: account %llX has %d kinds of gear marked in Quick Deposit", static_cast<unsigned long long>(account), static_cast<int>(told.All().size()));
}

namespace {
// Which of the pieces are marked. False: this player's game has not told it.
bool MarkKept(uint64_t account, std::vector<Gear>& bags, uint64_t now)
{
    std::lock_guard<std::mutex> lock(g_toldLock);
    keep_marks::Told& told = g_told[account];
    if (!told.Known(now)) return false;
    for (Gear& g : bags) g.kept = keep_marks::Kept(told.All(), bags, g);
    return true;
}
} // namespace

void Tick(uint64_t* ctx, uint32_t player, uint64_t account, Turn turn, const filters::Player& rules)
{
    if (!Available() || !account || !player) return;
    const ULONGLONG now = GetTickCount64();
    std::lock_guard<std::mutex> lock(g_worldLock);
    World& w = WorldOf(*reinterpret_cast<void**>(ctx[0]), now);
    ULONGLONG& next = w.nextLook[account];
    if (now < next) return;
    next = now + kLookMs;
    static Gear gear[bag_pages::kMaxPages * kStacks]; // under g_worldLock
    // rows that just appeared (another backpack put on, a player still arriving) hold what they already had
    bag_pages::List& before = w.pages[account];
    bag_pages::List pages;
    const int n = ReadGear(ctx, player, gear, bag_pages::kMaxPages * kStacks, before, pages);
    if (n < 0) return;
    before = pages;
    std::vector<Gear> bags(gear, gear + n);
    const bool told = MarkKept(account, bags, now); // the marks hold for looted gear too
    w.firstLook.emplace(account, now);
    const Gear* piece = nullptr;
#ifdef AL_DEV
    if (g_auto.account == account && now < g_auto.until)
        piece = w.tracker.Look(account, bags, turn, g_auto.stowed && told ? filters::Salvage{true, filters::Salvage::kRarities - 1, filters::Salvage::kAnyLevel, true} : filters::Salvage{true, 1, 10}, OnlyTestItem, now);
    else
#endif
    {
        filters::Salvage wanted = rules.salvage;
        wanted.backpack &= told;
        piece = w.tracker.Look(account, bags, turn, wanted, [&](uint32_t item) { return itemdb::Salvageable(item) && filters::Wanted(rules, item, itemdb::Kind(item)); }, now);
    }
    for (const Tracker::Stay& stay : w.tracker.Stays()) {
        Log("salvage: account %llX: %s stays: %s", static_cast<unsigned long long>(account), Describe(stay.gear).c_str(), stay.why);
        w.asked.erase(stay.gear.entity);
    }
    for (uint32_t done : w.tracker.Done())
        if (auto it = w.asked.find(done); it != w.asked.end()) {
            Log("salvage: account %llX: %s is salvaged", static_cast<unsigned long long>(account), Describe(it->second).c_str());
            Tell(account, {it->second.item, it->second.rarity, it->second.level}, now);
            w.asked.erase(it);
        }
    if (const uint32_t left = w.tracker.GaveUp()) {
        Log("salvage: account %llX: %s stays; the game did not salvage it (no room for the runes?)", static_cast<unsigned long long>(account),
            Describe(w.asked[left]).c_str());
        w.asked.erase(left);
    }
#ifdef AL_DEV
    std::string seen;
    for (const Gear& g : bags) {
        char slot[64];
        snprintf(slot, sizeof(slot), "e%u slot %llx%s%s ", g.entity, static_cast<unsigned long long>(g.slot), g.worn ? " worn" : "",
                 itemdb::Salvageable(g.item) ? g.stowed ? " salvageable stowed" : " salvageable" : g.stowed ? " stowed" : "");
        seen += g.kept == keep_marks::Keep::Yes ? std::string(slot) + "marked " : g.kept == keep_marks::Keep::Unsure ? std::string(slot) + "marked? " : slot;
        seen += Describe(g) + "; ";
    }
    g_bags[account] = seen;
    if (!piece && g_test.account == account && now < g_test.until) {
        int found = 0;
        for (const Gear& g : bags) {
            const uint64_t first = w.tracker.FirstSeen(g.entity);
            if (g.item != g_test.item || g.worn || now - first > 60000 || first < w.firstLook[account] + 3000) continue;
            piece = &g;
            ++found;
        }
        if (found != 1) piece = nullptr;
        Log("salvage: test of item %u: %d new pieces", g_test.item, found);
        g_test.until = 0;
    }
#endif
    if (!piece) return;
    if (!w.asked.count(piece->entity)) Log("salvage: account %llX: asking for %s", static_cast<unsigned long long>(account), Describe(*piece).c_str());
    w.asked[piece->entity] = *piece;
    Ask(ctx, player, *piece, now);
}

bool AnyDone() { return g_anyUntold.load(); }

int TakeDone(uint64_t account, Done* out, int max)
{
    if (!g_anyUntold.load()) return 0;
    const ULONGLONG now = GetTickCount64();
    std::lock_guard<std::mutex> lock(g_untoldLock);
    int n = 0;
    std::erase_if(g_untold, [&](const Untold& u) {
        if (u.account == account && n < max) return out[n++] = u.piece, true;
        return now - u.at > kTellWithinMs;
    });
    g_anyUntold = !g_untold.empty();
    return n;
}

#ifdef AL_DEV
std::string Test(const std::string& args, uint64_t account)
{
    unsigned item = 0;
    std::lock_guard<std::mutex> lock(g_worldLock);
    if (sscanf_s(args.c_str(), "go %u", &item) == 1) {
        g_test.account = account, g_test.item = item, g_test.until = GetTickCount64() + 2000;
        return "asked";
    }
    if (sscanf_s(args.c_str(), "loot %u", &item) == 1) {
        const ULONGLONG now = GetTickCount64();
        for (auto& [registry, w] : g_worlds) w->tracker.Taking(account, item, 0, now);
        g_auto.account = account, g_auto.item = item, g_auto.until = now + 15000, g_auto.stowed = false;
        return itemdb::Salvageable(item) ? "marked" : "marked, but not salvageable";
    }
    if (sscanf_s(args.c_str(), "stow %u", &item) == 1) { // "Backpack Too" for a minute, for this item alone
        g_auto.account = account, g_auto.item = item, g_auto.until = GetTickCount64() + 60000, g_auto.stowed = true;
        return itemdb::Salvageable(item) ? "a minute" : "a minute, but not salvageable";
    }
    if (args.starts_with("say ")) {
        std::vector<Done> pieces;
        ReadDone(std::string(kDoneLine) + args.substr(4), pieces);
        for (const Done& piece : pieces) Tell(account, piece, GetTickCount64());
        return "said";
    }
    if (args == "kinds") return itemdb::SalvageKinds();
    int n = 0; // too long for a line of chat: into the log
    for (size_t at = 0, end; (end = g_bags[account].find("; ", at)) != std::string::npos; at = end + 2, ++n) Log("salvage: bag: %s", g_bags[account].substr(at, end - at).c_str());
    return std::to_string(n) + " pieces, see autoloot.log";
}
#endif

} // namespace salvage
