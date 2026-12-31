// The host's "collect nearby loot" system (game build 26320373 / server 26319703, 2026-11-02):
//
// AreaLootSystem(system, bool collecting), run per player each tick:
//   candidates = entities with PickupItem in a box of +-7 m around the player
//   per candidate: d = max(0, dist - 0.5 * item size); d <= 3.5 m and line of sight, then if
//   collecting and d <= 3.5 m (1.75 m in one state): d >= 0.5 -> pull the item toward the
//   player, else -> LootInteractionEvent with bypass (the pickup).
// collecting = whether interact was held long enough, or the player has the game's own "auto-collect loose loot" on, and the
// system saw something to collect the tick before; passed in edx. (With the option alone the reach is the 1.75 m.)
//
// Each float comes from a shared constant, so instead of changing those, the box and radius
// loads in this function are redirected to our own values. The 0.5 also sizes the item, so it
// stays; instant pickup skips the branch to the pull instead.
//
// Corpses: the system is hooked; after the game's pass, the same context finds corpses with the
// spatial query 1409d11f0 (filtered by the name hash of DisableColliderModeChanges, the marker
// the game adds when an enemy turns into loot) and sends each the event the system itself
// sends for a pickup: LootInteractionEvent with lootAll and bypassInteraction.
// System context: [0] world access, [5] -> player position (int64 x, y, z, 32 fraction bits),
// [0x7f] spatial index, [0x93] knowledge, [0xaa] event writer (0xa9 before 2026-11-02).
#define NOMINMAX
#include <windows.h>
#include <climits>
#include <cctype>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "greeneye.h"
#include "arealoot.h"
#include "boss_corpses.h"
#include "break_rule.h"
#include "breakables.h"
#include "chat.h"
#include "collect_rule.h"
#include "ecs.h"
#include "crop_rule.h"
#include "finds.h"
#include "growth_data.h"
#include "itemdb.h"
#include "layout_table.h"
#include "lists.h"
#include "stock.h"
#include "log.h"
#include "plant_templates.h"
#include "salvage.h"
#include "scan.h"
#include "roll_rule.h"
#include "similar_rule.h"
#include "stuck_pickups.h"
#include "taming_rule.h"
#include "why_rule.h"

namespace arealoot {
bool LocalPlayer(uint64_t& account); // below

namespace {

using namespace ecs;
using al_layout::A;
using lists::Judge;

// The numbers of the game's loot system this mod sets for each player's pass (layout_core.h finds the instructions).
enum { kBox, kRadius, kRadiusSpecial, kSiteCount };
struct Site {
    uint8_t* at;      // "movss xmm, [rip + disp]", its disp32 last
    uint32_t length;
    int32_t original; // the game's own disp32
    float vanilla;    // and the number it loads
};
Site g_sites[kSiteCount];

// --- corpses ---------------------------------------------------------------------------------

using SystemFn = void (*)(uint64_t* ctx, char collecting);
using EntityIdOfFn = uint32_t* (*)(void* world, uint32_t* out);
using SpatialQueryFn = void (*)(void* world, void* list, void* index, const float* box, uint32_t typeHash, uint8_t flag);
using AllocEventFn = uint8_t* (*)(void* queue, uint32_t typeHash, uint32_t size, uint16_t flags);
using KnowledgeOpsFn = void (*)(void* ops, void* world, uint64_t knowledge, uint32_t host);

SystemFn g_originalSystem = nullptr;
EntityIdOfFn g_entityIdOf = nullptr;
SpatialQueryFn g_spatialQuery = nullptr;
AllocEventFn g_allocEvent = nullptr;
KnowledgeOpsFn g_knowledgeOps = nullptr;

uint32_t U32(const uint8_t* at) { return *reinterpret_cast<const uint32_t*>(at); }

// An event for the server's systems, all in it 0. Null: the queue is full.
uint8_t* EmptyEvent(uint64_t* ctx, uint32_t type, uint64_t size)
{
    auto writer = reinterpret_cast<uint8_t*>(ctx[A.ctxWriter]);
    uint8_t* at = g_allocEvent(*reinterpret_cast<void**>(writer + A.writerQueue), type, static_cast<uint32_t>(size),
                               *reinterpret_cast<uint16_t*>(writer + A.writerFlags));
    if (at) memset(at + 8, 0, size - 8); // (its first 8 bytes are the game's)
    return at;
}

// An interaction event.
uint8_t* NewEvent(uint64_t* ctx, uint32_t type, const al_layout::Event& e, uint32_t guest, uint32_t host, uint32_t offer)
{
    uint8_t* at = EmptyEvent(ctx, type, e.size);
    if (!at) return nullptr;
    *reinterpret_cast<uint32_t*>(at + e.guest) = guest;
    *reinterpret_cast<uint32_t*>(at + e.host) = host;
    *reinterpret_cast<uint32_t*>(at + e.offer) = offer;
    return at;
}

// What the game has to note for whoever takes something: quest steps, collections, map pieces. Its own function, which reads the
// object's KnowledgeTrigger (also one the scene gave it) and leaves out the steps other things count for.
void KnowledgeOf(uint64_t* ctx, uint32_t host, uint8_t* out)
{
    struct { uint8_t* ops; uint64_t count; } ops{out, A.lootKnowledgeCount};
    g_knowledgeOps(&ops, reinterpret_cast<void*>(ctx[0]), ctx[A.ctxKnowledge], host);
}

// Taking it is a step of a quest or a piece of a collection. People only offer many of the quests as long as nobody has
// what they are about: gathered in passing, the quest never comes up.
bool QuestMarked(uint64_t* ctx, uint32_t entity)
{
    alignas(8) uint8_t ops[512] = {}; // (32 of them at most, LayoutTable; 12 bytes each)
    KnowledgeOf(ctx, entity, ops);
    return std::any_of(std::begin(ops), std::end(ops), [](uint8_t b) { return b != 0; });
}

// "Loot all". Without bypass the game's lock and interaction checks still apply: it only goes to whoever it let in.
bool LootEvent(uint64_t* ctx, uint32_t guest, uint32_t host, uint32_t offer, bool bypass);

// What an entity offers to do (keen::ecs::InteractionOfferRuntime).
bool Offered(const uint8_t* offer) { return offer[A.offerOn] && !offer[A.offerDisabled]; }
uint32_t VerbOf(const uint8_t* offer)
{
    const uint32_t own = U32(offer + A.offerOwnVerb);
    return own ? own : U32(offer + A.offerVerb);
}

constexpr uint32_t kCorpseMarkerHash = 0x761cca43;   // keen::ecs::DisableColliderModeChanges
constexpr uint32_t kLootInteractionEvent = 0x730ab56d; // keen::ecs::LootInteractionEvent
constexpr uint32_t kToggleInteractionEvent = 0x3f9fe1cb; // keen::ecs::ToggleInteractionEvent
constexpr ULONGLONG kRetryMs = 500;     // per corpse: it only becomes lootable after its death animation
constexpr uint16_t kMaxTries = 6;       // then nothing more until its contents or the player's bags change

bool LootEvent(uint64_t* ctx, uint32_t guest, uint32_t host, uint32_t offer, bool bypass)
{
    uint8_t* e = NewEvent(ctx, kLootInteractionEvent, A.loot, guest, host, offer);
    if (!e) return false;
    e[A.lootAll] = 1;
    e[A.lootBypass] = bypass;
    KnowledgeOf(ctx, host, e + A.lootKnowledge);
    return true;
}

bool g_on = true; // enabled= in autoloot.ini. All else is each player's own (lists.h)
std::atomic<bool> g_harvestFaulted{false}; // no more harvesting this session
constexpr uint32_t kInteractionRuntime = 0x78ee0f23;
constexpr uint32_t kHarvestVerb = 0x5e09f8d2; // Live Harvest prompt on the hand-gathered bush.
constexpr uint32_t kPickVerb = 0x02e92eeb;    // Pick prompt on the mushroom.
constexpr uint32_t kCollectVerb = 0x9095e8bd; // Collect prompt on the plant by the base.
constexpr uint32_t kTearOutVerb = 0x2cbee107; // Tear out prompt on dried-up plants (plant fiber); seedlings offer Repot.
// An empty fruit tree says "Regrowing..." (a6de4468) until it bears again: nothing to harvest, though it is still offered.
bool ToHarvest(uint32_t verb) { return verb == kHarvestVerb || verb == kPickVerb || verb == kCollectVerb || verb == kTearOutVerb; }
constexpr uint32_t kActor = 0x009e8b34;       // keen::ecs::Actor
constexpr uint32_t kOnSurface = Id("keen::ecs::DynamicAttachToSurface"); // what barrels and furniture stand by, and only the server knows

// A world hosted in the game runs the system twice: in the server's world, and in the player's copy of it, which doesn't know
// what the scene wrote on a thing (its quest, its loot node). Only the first can tell what may be opened or gathered.
bool ServerWorld(uint64_t* ctx) { return TypeIndex(ctx, kOnSurface) != 0xffff; }

// Other offer verbs, logged once each (to find the ones still worth gathering).
void NoteVerb(uint32_t verb, uint32_t entity, float distance)
{
    static std::mutex lock;
    static uint32_t seen[64];
    static int count = 0;
    {
        std::lock_guard<std::mutex> guard(lock);
        for (int i = 0; i < count; ++i)
            if (seen[i] == verb)
                return;
        if (count == 64)
            return;
        seen[count++] = verb;
    }
    Log("arealoot: offer verb %08x (e%u, %.1f m) is not gathered", verb, entity, distance);
}

bool HostedWorld(uint64_t* ctx);
void LogLoot(uint64_t* ctx, const char* kind, uint32_t entity, uint16_t tries);
uint32_t LootContents(uint64_t* ctx, uint32_t entity, char* out, size_t size);

// True while the player is in an action (a swing): accepting an offer then interrupts it, as
// pressing E does (a grappling-hook swing drops). Actor + 0 holds the running action's id, 0
// when there is none. Read straight from the entity record, without calling into the game.
bool InAction(uint64_t* ctx, uint32_t player)
{
    uint8_t* actor = ComponentOf(WorldRecord(ctx, player), TypeIndex(ctx, kActor));
    return actor && *reinterpret_cast<uint32_t*>(actor);
}

// A ripe crop or wild plant from the list (null: not on it; see the Harvest rule at the scan).
const PlantTemplate* WildOrRipe(const uint8_t* guid)
{
    auto end = std::end(kPlantTemplates);
    auto at = std::lower_bound(std::begin(kPlantTemplates), end, guid,
        [](const PlantTemplate& t, const uint8_t* g) { return memcmp(t.guid, g, 16) < 0; });
    return at != end && memcmp(at->guid, guid, 16) == 0 ? at : nullptr;
}

// Logged once per template (and kind).
void NoteTemplate(const uint8_t* g, uint32_t entity, float distance, const char* what, uint8_t kind = 0)
{
    static std::mutex lock;
    static uint8_t seen[256][17];
    static int count = 0;
    {
        std::lock_guard<std::mutex> guard(lock);
        for (int i = 0; i < count; ++i)
            if (!memcmp(seen[i], g, 16) && seen[i][16] == kind)
                return;
        if (count == 256)
            return;
        memcpy(seen[count], g, 16);
        seen[count++][16] = kind;
    }
    Log("arealoot: template %08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x (e%u, %.1f m) %s",
        *reinterpret_cast<const uint32_t*>(g), *reinterpret_cast<const uint16_t*>(g + 4),
        *reinterpret_cast<const uint16_t*>(g + 6), g[8], g[9], g[10], g[11], g[12], g[13], g[14], g[15],
        entity, distance, what);
}

// Loot-all targets: entities found by query A (and, if B is set, also by query B).
uint32_t g_queryA = 0xb19528a9; // keen::ecs::Inventory
uint32_t g_queryB = 0x6158772c; // keen::ecs::DestroyOnLoot
std::atomic<uint32_t> g_lastFoundA{0}, g_lastFoundB{0}, g_sent{0};
// Before "loot all", accept the target's interaction offer like pressing E (rolls a corpse's
// random loot, which only exists after the first search).
bool g_acceptFirst = true;
uint32_t g_acceptOffer = 1;
constexpr uint32_t kAcceptOfferedInteractionEvent = 0x82e404b2; // keen::ecs::AcceptOfferedInteractionEvent

struct Attempt {
    uint32_t entity;
    ULONGLONG at;
    uint16_t tries;
    uint32_t contents, bags; // sums, as of the last try
};
Attempt g_attempts[512];
std::mutex g_attemptLock;

// True if it is time to try this entity (and records the try, in *tries if asked). Each try that changed nothing waits
// twice as long as the one before (0.5 s to 16 s), and after kMaxTries the entity is left until what it holds or what
// the player carries changes: with a full backpack every try made the game say "Inventory full" again.
bool Due(uint32_t entity, uint32_t contents, uint32_t bags, uint16_t* tries = nullptr)
{
    std::lock_guard<std::mutex> lock(g_attemptLock);
    ULONGLONG now = GetTickCount64();
    Attempt* oldest = &g_attempts[0];
    for (Attempt& a : g_attempts) {
        if (a.entity == entity) {
            if (a.contents != contents) { // some of it was taken, or it only now rolled its loot
                a.contents = contents;
                a.tries = 0;
            }
            if (a.tries >= kMaxTries && a.bags == bags)
                return false;
            if (now - a.at < (kRetryMs << (a.tries ? (a.tries < kMaxTries ? a.tries - 1 : kMaxTries - 1) : 0)))
                return false;
            a.at = now;
            a.bags = bags;
            if (a.tries < kMaxTries) ++a.tries;
            if (tries) *tries = a.tries;
            return true;
        }
        if (a.at < oldest->at)
            oldest = &a;
    }
    *oldest = {entity, now, 1, contents, bags};
    if (tries) *tries = 1;
    return true;
}

// --- leaving items ---------------------------------------------------------------------------
//
// "Loot all" is one event for a whole corpse. What a player does not take stays in it: the game's own "loot this
// container" (immediate_loot_action) fetches the container's Inventory with one call and skips slots without an item,
// so for the events this mod sends, that call gets a copy with the unwanted slots blank. The corpse itself is not
// touched: its prompt still offers everything, and pressing E takes it.
using InventoryOfFn = uint32_t* (*)(void* world, uint8_t* record, void* accessor);
InventoryOfFn g_inventoryOf = nullptr;
constexpr int kStacks = 8;

struct PartialLoot {
    void* world;
    uint32_t container;
    ULONGLONG until;
    uint16_t stateType; // of a piece of gear's own data; 0xffff: the player's gear level does not count here
    std::shared_ptr<const Judge> judge;
};

// How good a piece of gear in a corpse or chest is, as its own data entity says.
filters::Piece PieceOf(void* world, uint16_t stateType, uint32_t item, uint32_t piece)
{
    if (!item || !piece || stateType == 0xffff || !A.salvaging || !itemdb::Levelled(item)) return {};
    const uint8_t* state = ComponentOf(RecordIn(world, piece), stateType);
    if (!state || *reinterpret_cast<const uint32_t*>(state + A.stateItem) != item) return {};
    return {state[A.stateLevel], state[A.stateRarity], salvage::Available() && itemdb::Salvageable(item)};
}
PartialLoot g_partial[64];
std::mutex g_partialLock;
std::atomic<ULONGLONG> g_partialUntil{0}; // none is waiting after this

void TakeOnlyWanted(void* world, uint32_t container, const std::shared_ptr<const Judge>& judge, uint16_t stateType)
{
    const ULONGLONG now = GetTickCount64();
    std::lock_guard<std::mutex> lock(g_partialLock);
    PartialLoot* slot = &g_partial[0];
    for (PartialLoot& p : g_partial) {
        if (p.world == world && p.container == container) { slot = &p; break; }
        if (p.until < slot->until) slot = &p;
    }
    *slot = {world, container, now + 500, stateType, judge}; // the event is handled in this tick or the next
    g_partialUntil = now + 500;
}

uint32_t* InventoryOfHook(void* world, uint8_t* record, void* accessor)
{
    uint32_t* inventory = g_inventoryOf(world, record, accessor);
    greeneye::Lease lease;
    const ULONGLONG now = GetTickCount64();
    if (!lease || !inventory || now >= g_partialUntil.load()) return inventory;
    std::shared_ptr<const Judge> judge;
    uint16_t stateType = 0xffff;
    {
        std::lock_guard<std::mutex> lock(g_partialLock);
        for (PartialLoot& p : g_partial)
            if (p.world == world && now < p.until && RecordIn(world, p.container) == record) judge = p.judge, stateType = p.stateType;
    }
    if (!judge) return inventory;
    static thread_local uint32_t copy[kStacks * 3];
    memcpy(copy, inventory, sizeof(copy));
    for (int i = 0; i < kStacks; ++i)
        if (copy[i * 3] && !judge->Takes(copy[i * 3], PieceOf(world, stateType, copy[i * 3], copy[i * 3 + 2]))) copy[i * 3] = 0;
    return copy;
}

// The item ids and counts of an entity's Inventory; false: it has none. sum changes with the contents.
struct Stacks {
    uint32_t id[kStacks] = {}, count[kStacks] = {}, piece[kStacks] = {}; // piece: gear's own data entity
    uint32_t sum = 0;
    int filled = 0;
};
bool ReadStacks(uint64_t* ctx, uint32_t entity, Stacks& out)
{
    auto inventory = reinterpret_cast<const uint32_t*>(Component(ctx, entity, Id("keen::ecs::Inventory")));
    if (!inventory) return false;
    out.sum = 0x811c9dc5u;
    for (int i = 0; i < kStacks; ++i) {
        out.id[i] = inventory[i * 3], out.count[i] = inventory[i * 3 + 1], out.piece[i] = inventory[i * 3 + 2];
        if (!out.id[i]) continue;
        ++out.filled;
        out.sum = ((out.sum ^ out.id[i]) * 0x01000193u ^ out.count[i]) * 0x01000193u;
    }
    return true;
}

// A fruit tree (or an animal's produce) that is empty until it bears again: the game shows Harvest while something is in it.
bool Regrows(uint64_t* ctx, uint32_t entity)
{
    Stacks in;
    return Component(ctx, entity, Id("keen::ecs::DynamicInteractionLootRefill")) && ReadStacks(ctx, entity, in) &&
           std::none_of(std::begin(in.count), std::end(in.count), [](uint32_t n) { return n != 0; });
}

bool BossCorpse(uint64_t* ctx, uint32_t entity)
{
    uint8_t guid[16];
    if (TemplateGuid(ctx, entity, guid))
        for (const auto& boss : kBossCorpses)
            if (!memcmp(boss, guid, 16)) return true;
    char name[160];
    return TemplateName(ctx, entity, name, sizeof(name)) && (strstr(name, "_boss") || strstr(name, "_elite"));
}

// What a player lost by dying (Base_LootContainer_Player_LootCorpse_Tombstone), not loot.
bool LostBackpack(uint64_t* ctx, uint32_t entity)
{
    char name[160];
    return !TemplateName(ctx, entity, name, sizeof(name)) || strstr(name, "tombstone") || strstr(name, "player");
}

// Taken already (it only waits for its despawn): asking again would hand its yield out a second time.
// A wasp nest: it says Harvest, but it is a switch with nothing in it. Switched on it breaks (DestroyOnState), and its honey
// and wax fall out as loose loot. (The growths in the Shroud have a switch too, but they are looted like a bush.)
bool BreaksOpen(uint64_t* ctx, uint32_t entity)
{
    return Component(ctx, entity, Id("keen::ecs::InteractionToggle")) && Component(ctx, entity, Id("keen::ecs::DestroyOnState")) &&
           !Component(ctx, entity, Id("keen::ecs::DefaultInventory"));
}
bool AlreadyTaken(uint64_t* ctx, uint32_t entity)
{
    // Broken, and about to be gone: a second time would switch it back.
    if (BreaksOpen(ctx, entity)) {
        const uint8_t* state = Component(ctx, entity, Id("keen::ecs::ServerToggleState"));
        return !state || *state;
    }
    if (!A.taken) return false;
    const uint8_t* d = Component(ctx, entity, Id("keen::ecs::DestroyOnLoot"));
    return d && d[A.shouldDestroy];
}

// What stayed where it is although its player may expect it to be taken (left_rule.h), for a message to them.
struct LeftFor {
    uint64_t account;
    left::Left what;
    ULONGLONG at;
};
std::mutex g_leftLock;
left::Told g_leftTold;
std::vector<LeftFor> g_left;
std::atomic<bool> g_anyLeft{false};
#ifdef AL_DEV
std::atomic<float> g_near{left::kNear}; // "/loot salvage test near <meters>": the message from farther away, and every item it was about
#else
constexpr float g_near = left::kNear;
#endif

// Players with a corpse or a chest open who want to know why it isn't empty (why_rule.h), and the answers on their way.
struct WhyAsked {
    uint64_t account;
    uint32_t entity;
    ULONGLONG at;
};
struct WhySaid {
    uint64_t account;
    std::string line;
    ULONGLONG at;
};
std::mutex g_whyLock;
std::vector<WhyAsked> g_whyAsked;
std::vector<WhySaid> g_whySaid;
std::atomic<bool> g_anyWhyAsked{false}, g_anyWhySaid{false};

void SayWhy(uint64_t account, const std::string& line)
{
    std::lock_guard<std::mutex> lock(g_whyLock);
    std::erase_if(g_whySaid, [&](const WhySaid& s) { return s.account == account; });
    if (g_whySaid.size() < 32) g_whySaid.push_back({account, line, GetTickCount64()});
    g_anyWhySaid = true;
}

bool TakeWhy(uint64_t account, std::string& line)
{
    const ULONGLONG now = GetTickCount64();
    std::lock_guard<std::mutex> lock(g_whyLock);
    line.clear();
    std::erase_if(g_whySaid, [&](WhySaid& s) {
        if (s.account == account) return line = std::move(s.line), true;
        return now - s.at > 10000;
    });
    g_anyWhySaid = !g_whySaid.empty();
    return !line.empty();
}

void Note(uint64_t account, const left::Left& what, filters::Tell how = filters::Tell::Always)
{
    const ULONGLONG now = GetTickCount64();
    std::lock_guard<std::mutex> lock(g_leftLock);
    if (!account || g_left.size() >= 64 || !g_leftTold.Due(account, what, now, how)) return;
    g_left.push_back({account, what, now});
    g_anyLeft = true;
    if (what.find == left::Find::Taming) Log("loot: rests for account %llX: they tame an animal", account);
    else if (what.chest) Log("loot: account %llX is told of chest e%u: %s", account, what.chest, what.find == left::Find::Quest ? "a quest's" : "one of a kind");
    else if (what.item) Log("loot: item %u stays, %lld of it with a limit of %lld (account %llX)", what.item, what.have, what.limit, account);
    else Log("loot: nothing is taken for account %llX: only what is on their list, and it is empty", account);
}

void NoteLeft(const Judge& judge, uint32_t item)
{
    left::Left what;
    const int kind = itemdb::Kind(item);
#ifdef AL_DEV
    if (static std::vector<uint32_t> seen; g_near > left::kNear && std::find(seen.begin(), seen.end(), item) == seen.end())
        seen.push_back(item), Log("left: item %u is looked at, %lld of it", item, judge.Have(item));
#endif
    if (left::News(*judge.rules, item, kind, kind == filters::kMoney, judge.Have(item), judge.limit, what)) Note(judge.account, what, judge.rules->tell);
}

// What players were told of once and for all ("limit messages = once") outlives the game.
void LoadTold()
{
    FILE* file = _fsopen(greeneye::DataPath("autoloot-told.txt"), "rb", _SH_DENYNO);
    if (!file) return;
    std::string text(1 << 20, '\0');
    text.resize(fread(text.data(), 1, text.size(), file));
    fclose(file);
    std::lock_guard<std::mutex> lock(g_leftLock);
    g_leftTold.Read(text);
}

void SaveTold()
{
    std::string text;
    {
        std::lock_guard<std::mutex> lock(g_leftLock);
        if (!g_leftTold.Changed()) return;
        text = g_leftTold.Text();
    }
    const std::string path = greeneye::DataPath("autoloot-told.txt"), part = path + ".tmp";
    FILE* file = _fsopen(part.c_str(), "wb", _SH_DENYWR);
    if (!file) return;
    const bool ok = fwrite(text.data(), 1, text.size(), file) == text.size();
    if (fclose(file) || !ok || !MoveFileExA(part.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) Log("loot: autoloot-told.txt could not be written (error %lu)", GetLastError());
}

// Once a second for every player: they are here, and has anything they were told of been used up since?
void LookAtTold(uint64_t* ctx, uint32_t player, uint64_t account, bool counting, filters::Tell how)
{
    static ULONGLONG next[1024]; // by player entity; each one's pass has its own
    const ULONGLONG now = GetTickCount64();
    if (!player || player >= 1024 || now < next[player]) return;
    next[player] = now + 1000;
    {
        std::lock_guard<std::mutex> lock(g_leftLock);
        if (!g_leftTold.Here(account, now) || counting) return;
    }
    Judge have;
    have.bag = stock::BagOf(ctx, player, account), have.bases = stock::AllBases();
    if (!have.bag || !have.bases) return; // not known: nothing was used up for all we know
    {
        std::lock_guard<std::mutex> lock(g_leftLock);
        g_leftTold.Look(account, how, [&](uint32_t item) { return have.Have(item); });
    }
    static std::atomic<ULONGLONG> save{0}; // (a file for one item after the other would be too much)
    ULONGLONG due = save.load();
    if (now >= due && save.compare_exchange_strong(due, now + 10000)) SaveTold();
}

const int64_t* PlaceOf(uint64_t* ctx, uint32_t entity) // x, y, z, with 32 bits of fraction; null: nowhere
{
    const uint8_t* t = Component(ctx, entity, kStaticTransform);
    return reinterpret_cast<const int64_t*>(t ? t : Component(ctx, entity, kCurrentTransform));
}

// "Inside bases" is off and it lies in one. The player may stand well outside: the radius can reach in from there.
bool InBaseLeftAlone(uint64_t* ctx, const Judge& judge, uint32_t entity)
{
    if (judge.how.on[filters::kBases] || !judge.bases) return false;
    const int64_t* at = PlaceOf(ctx, entity);
    return at && judge.bases->Inside(at[0] * 2.3283064e-10f, at[1] * 2.3283064e-10f, at[2] * 2.3283064e-10f);
}

bool StandsAt(uint64_t* ctx, uint32_t entity)
{
    const int64_t *at = PlaceOf(ctx, entity), *me = reinterpret_cast<const int64_t*>(ctx[A.ctxPosition]);
    if (!at) return false;
    float sum = 0;
    for (int i = 0; i < 3; ++i) {
        const float d = (at[i] - me[i]) * 2.3283064e-10f;
        sum += d * d;
    }
    return sum <= g_near * g_near;
}

// Of a corpse or a chest the player stands at.
void NoteLeft(uint64_t* ctx, const Judge& judge, uint32_t entity, const uint32_t* items, int count)
{
    if (!StandsAt(ctx, entity)) return;
    for (int i = 0; i < count; ++i)
        if (items[i]) NoteLeft(judge, items[i]);
}

// Of a chest that stays shut because of what is in it, while nobody has opened it.
void NoteChest(uint64_t* ctx, const Judge& judge, uint32_t chest, const uint8_t* offer, left::Find find)
{
    if (U32(offer + A.offerAccepted) || Component(ctx, chest, Id("keen::ecs::RandomLootLock")) || !StandsAt(ctx, chest)) return;
    Note(judge.account, {0, 0, 0, chest, find});
}

int TakeLeft(uint64_t account, left::Left* out, int max)
{
    const ULONGLONG now = GetTickCount64();
    std::lock_guard<std::mutex> lock(g_leftLock);
    int n = 0;
    std::erase_if(g_left, [&](const LeftFor& l) {
        if (l.account == account && n < max) return out[n++] = l.what, true;
        return now - l.at > 30000;
    });
    g_anyLeft = !g_left.empty();
    return n;
}

// A corpse is searched first, as pressing E does, and looted once the game has accepted that: a
// boss's special item (the Scavenger Matron's Almanac) was lost when "loot all" came in the same
// tick, the corpse being destroyed by it.
constexpr ULONGLONG kSearchSettleMs = 500;   // from the game accepting the search to the loot
constexpr ULONGLONG kSearchTimeoutMs = 2000; // not accepted by then: loot anyway, as before
constexpr ULONGLONG kSearchForgetMs = 60000; // an entity id can come back as another corpse

struct CorpseSearch {
    void* world;
    uint32_t corpse, offer, player;
    ULONGLONG at, acceptedAt;
};
CorpseSearch g_searches[64];
std::mutex g_searchLock;

enum class SearchStep { LootNow, SendAccept, Wait };

// What to do about a corpse (offer: its interaction offer, null if none yet); *offerId is the offer to name.
SearchStep NextSearchStep(void* world, uint32_t corpse, uint32_t player, const uint8_t* offer, uint32_t* offerId)
{
    std::lock_guard<std::mutex> lock(g_searchLock);
    ULONGLONG now = GetTickCount64();
    CorpseSearch* oldest = &g_searches[0];
    for (CorpseSearch& s : g_searches) {
        if (s.world == world && s.corpse == corpse && now - s.at < kSearchForgetMs) {
            if (!s.offer) { // seen before its offer came up
                if (!offer)
                    return now - s.at >= kSearchTimeoutMs ? SearchStep::LootNow : SearchStep::Wait;
                if (Offered(offer)) {
                    s.offer = *offerId = U32(offer + A.offerId);
                    s.player = player;
                    s.at = now;
                    return SearchStep::SendAccept;
                }
                return now - s.at >= kSearchTimeoutMs ? SearchStep::LootNow : SearchStep::Wait;
            }
            *offerId = s.offer;
            if (!offer)
                return now - s.at >= kSearchTimeoutMs ? SearchStep::LootNow : SearchStep::Wait;
            if (!s.acceptedAt && U32(offer + A.offerAccepted) == s.offer)
                s.acceptedAt = now;
            if (s.acceptedAt ? now - s.acceptedAt >= kSearchSettleMs && s.player == player
                             : now - s.at >= kSearchTimeoutMs)
                return SearchStep::LootNow;
            return SearchStep::Wait;
        }
        if (s.at < oldest->at)
            oldest = &s;
    }
    // A new corpse often has no offer yet in its first ticks: wait for one (kSearchTimeoutMs), and
    // loot as before if none comes up.
    if (!offer || !Offered(offer)) {
        *oldest = {world, corpse, 0, player, now, 0};
        return SearchStep::Wait;
    }
    *offerId = U32(offer + A.offerId);
    *oldest = {world, corpse, *offerId, player, now, 0};
    return SearchStep::SendAccept;
}

// This player leaves what is in it: whoever wants some of it need not wait for the search to be forgotten.
void DropSearch(void* world, uint32_t corpse, uint32_t player)
{
    std::lock_guard<std::mutex> lock(g_searchLock);
    for (CorpseSearch& s : g_searches)
        if (s.world == world && s.corpse == corpse && s.player == player) s = {};
}

// The game has yet to make the random loot of it, as random_loot_on_interaction (40a220) decides: it does so when somebody
// searches it, and marks it then.
bool ToRoll(uint64_t* ctx, uint32_t entity)
{
    return Component(ctx, entity, Id("keen::ecs::RandomLootContainer")) && !Component(ctx, entity, Id("keen::ecs::RandomLootLock"));
}

struct QueryList {
    uint8_t* data;
    uint64_t count;
    uint64_t capacity;
    void* grow; // null: capacity is never exceeded in a 40 m box
    uint64_t reserved;
};

#ifdef AL_DEV
std::atomic<int> g_testFar{0};           // "/loot salvage test far <meters>": the radius for corpses and Harvest Similar, also beyond 50 m
std::atomic<bool> g_lookAtCorpses{false}; // "/loot salvage test corpses": everything with an inventory in that radius
std::atomic<bool> g_testUnrolled{false}; // "/loot salvage test unrolled on": corpses go by what shows before the search, as up to 1.5.0
#endif

void LootCorpses(uint64_t* ctx, const std::shared_ptr<const Judge>& judge)
{
    auto* world = reinterpret_cast<void*>(ctx[0]);
    auto* pos = reinterpret_cast<int64_t*>(ctx[A.ctxPosition]);
    void* writer = reinterpret_cast<void*>(ctx[A.ctxWriter]);
    if (!world || !pos || !writer)
        return;
    float x = pos[0] * 2.3283064e-10f, y = pos[1] * 2.3283064e-10f, z = pos[2] * 2.3283064e-10f, r = judge->how.Meters();
#ifdef AL_DEV
    if (g_testFar.load()) r = static_cast<float>(g_testFar.load());
#endif
    alignas(16) float box[8] = {x - r, y - r, z - r, 0, x + r, y + r, z + r, 0};
    static thread_local uint8_t entries[2048 * 16];
    static thread_local uint8_t entriesB[2048 * 16];
    QueryList list{entries, 0, 2048, nullptr, 0};
    g_spatialQuery(world, &list, reinterpret_cast<void*>(ctx[A.ctxIndex]), box, g_queryA, 0);
    g_lastFoundA = static_cast<uint32_t>(list.count);
    QueryList listB{entriesB, 0, 2048, nullptr, 0};
    if (g_queryB) {
        g_spatialQuery(world, &listB, reinterpret_cast<void*>(ctx[A.ctxIndex]), box, g_queryB, 0);
        g_lastFoundB = static_cast<uint32_t>(listB.count);
    }
#ifdef AL_DEV
    if (g_lookAtCorpses.load() && HostedWorld(ctx) && ServerWorld(ctx) && g_lookAtCorpses.exchange(false)) {
        Log("corpse test: %u with an inventory, %u to vanish once looted, within %.0f m", static_cast<uint32_t>(list.count), static_cast<uint32_t>(listB.count), r);
        for (uint64_t i = 0; i < list.count && i < list.capacity; ++i) {
            uint32_t e; float d2; memcpy(&e, entries + i * 16, 4), memcpy(&d2, entries + i * 16 + 4, 4);
            char contents[256]; LootContents(ctx, e, contents, sizeof(contents));
            uint8_t g[16]{}; TemplateGuid(ctx, e, g);
            const uint8_t* o = Component(ctx, e, kInteractionRuntime);
            Log("corpse test: e%u %.1f m, vanishes %d, roll %d, locked %d, offer %u offered %d accepted %u, prompt %08x, boss %d, template %08x: %s", e, sqrtf(d2), Component(ctx, e, g_queryB) != nullptr,
                Component(ctx, e, Id("keen::ecs::RandomLootContainer")) != nullptr, Component(ctx, e, Id("keen::ecs::RandomLootLock")) != nullptr,
                o ? U32(o + A.offerId) : 0, o && Offered(o), o ? U32(o + A.offerAccepted) : 0, o ? VerbOf(o) : 0, BossCorpse(ctx, e), *reinterpret_cast<const uint32_t*>(g), contents);
        }
    }
#endif
    if (!list.count)
        return;
    uint32_t idBuf = 0;
    uint32_t player = *g_entityIdOf(world, &idBuf);
    if (g_acceptFirst && InAction(ctx, player))
        return;
    for (uint64_t i = 0; i < list.count && i < list.capacity; ++i) {
        uint32_t corpse;
        float distanceSquared;
        memcpy(&corpse, entries + i * 16, 4);
        memcpy(&distanceSquared, entries + i * 16 + 4, 4);
        if (!corpse || !(distanceSquared <= r * r) || InBaseLeftAlone(ctx, *judge, corpse))
            continue;
        if (g_queryB) {
            bool inB = false;
            for (uint64_t k = 0; k < listB.count && k < listB.capacity && !inB; ++k)
                inB = memcmp(entriesB + k * 16, &corpse, 4) == 0;
            if (!inB)
                continue;
        }
        // Nothing in it for this player: not touched, so its prompt stays for picking by hand. But what it shows before it was
        // searched is not all of it (roll_rule.h).
        Stacks stacks;
        const uint8_t* offer = Component(ctx, corpse, kInteractionRuntime);
        bool wanted = true;
        const bool lost = LostBackpack(ctx, corpse); // their own gear comes back whatever its level
        const uint16_t stateType = lost ? uint16_t(0xffff) : TypeIndex(ctx, Id("keen::ecs::ItemState"));
        auto takes = [&](int k) { return stacks.id[k] && judge->Takes(stacks.id[k], PieceOf(world, stateType, stacks.id[k], stacks.piece[k])); };
        if (ReadStacks(ctx, corpse, stacks) && stacks.filled) {
            wanted = false;
            for (int k = 0; k < kStacks && !wanted; ++k) wanted = takes(k);
            NoteLeft(ctx, *judge, corpse, stacks.id, kStacks);
            bool toRoll = !lost && (!judge->rules || filters::WantsAnything(*judge->rules)) && ToRoll(ctx, corpse);
#ifdef AL_DEV
            if (g_testUnrolled.load()) toRoll = false;
#endif
            const roll::Look look = roll::At(true, wanted, toRoll, offer && U32(offer + A.offerAccepted));
            if (look == roll::Look::Leave) {
                LogLoot(ctx, "left, not wanted or at the limit:", corpse, 0);
                DropSearch(world, corpse, player);
            }
            if (look != roll::Look::GoOn) continue;
        }
        if (!judge->how.on[filters::kBosses] && BossCorpse(ctx, corpse)) {
            LogLoot(ctx, "left to the player, boss or elite:", corpse, 0);
            continue;
        }
        uint32_t offerId = 0;
        uint16_t tries = 0;
        if (g_acceptFirst) {
            SearchStep step = NextSearchStep(world, corpse, player, offer, &offerId);
            if (step == SearchStep::Wait)
                continue;
            if (step == SearchStep::SendAccept) {
                LogLoot(ctx, "search", corpse, 0);
                if (!NewEvent(ctx, kAcceptOfferedInteractionEvent, A.accept, player, corpse, offerId))
                    return;
                continue; // the loot follows once the game has accepted
            }
        }
        if (!wanted) continue; // the game did not take the search
        if (!Due(corpse, stacks.sum, judge->bag ? judge->bag->sum : 0, &tries))
            continue;
        TakeOnlyWanted(world, corpse, judge, stateType);
        if (judge->rules->salvage.on && !lost)
            for (int k = 0; k < kStacks; ++k)
                if (takes(k)) salvage::Taking(ctx, judge->account, stacks.id[k], stacks.piece[k]);
        ++g_sent;
        LogLoot(ctx, tries >= kMaxTries ? "last try on" : "loot all", corpse, tries);
        if (!LootEvent(ctx, player, corpse, offerId, true))
            return;
    }
}

// Gather through the actual offered interaction. Never issue arbitrary interaction ids,
// and never bypass disabled offers or use tool attacks.

// Harvest targets whose offer we accepted, with the offer id, until the loot is sent.
struct Accepted { uint32_t target, offer, player; ULONGLONG at; };
Accepted g_accepted[64];
struct Ours { uint32_t target, offer; };
Ours g_ours[1024]; // the last ones, looted or not: they tell a player's own harvest from Auto Loot's
size_t g_oursNext = 0;
std::mutex g_acceptedLock;

bool OurOffer(uint32_t target, uint32_t offer)
{
    std::lock_guard<std::mutex> lock(g_acceptedLock);
    return std::any_of(std::begin(g_ours), std::end(g_ours), [&](const Ours& o) { return o.target == target && o.offer == offer; });
}

// The player's targets still waiting for their loot (copied out of the lock).
int AcceptedFor(uint32_t player, Accepted* out, int max)
{
    std::lock_guard<std::mutex> lock(g_acceptedLock);
    ULONGLONG now = GetTickCount64();
    int n = 0;
    for (Accepted& a : g_accepted)
        if (a.target && a.player == player && now - a.at < 3000 && n < max)
            out[n++] = a;
    return n;
}

bool AcceptedByUs(uint32_t target)
{
    std::lock_guard<std::mutex> lock(g_acceptedLock);
    ULONGLONG now = GetTickCount64();
    for (Accepted& a : g_accepted)
        if (a.target == target && now - a.at < 3000)
            return true;
    return false;
}

void RememberAccepted(uint32_t target, uint32_t offer, uint32_t player)
{
    std::lock_guard<std::mutex> lock(g_acceptedLock);
    Accepted* slot = &g_accepted[0];
    for (Accepted& a : g_accepted) {
        if (a.target == target) { slot = &a; break; }
        if (a.at < slot->at) slot = &a;
    }
    *slot = {target, offer, player, GetTickCount64()};
    g_ours[g_oursNext++ % std::size(g_ours)] = {target, offer};
}

void ForgetAccepted(uint32_t target)
{
    std::lock_guard<std::mutex> lock(g_acceptedLock);
    for (Accepted& a : g_accepted)
        if (a.target == target) a = {};
}

// Interaction offers the spatial index may not keep: it once lacked world-placed (scene) objects such as wild
// berry bushes. Only the world that runs the interactions has them (the dedicated server, or the
// game hosting an offline or hosted world; a joined client's world has a few dynamic objects), so
// walk that world's entity map.
//
// Positions: CurrentTransform (dynamic) or StaticTransform (scene), int64 x, y, z, 32.32.

// Appends (entity, distance^2) rows for entities with an interaction offer within r of (x, y, z)
// that are not already in the list. Returns false if the walk faulted.
bool WalkOffers(uint64_t* ctx, QueryList& list, float x, float y, float z, float r)
{
    uint16_t offerType = TypeIndex(ctx, kInteractionRuntime);
    if (offerType == 0xffff)
        return true;
    uint16_t staticType = TypeIndex(ctx, kStaticTransform), currentType = TypeIndex(ctx, kCurrentTransform);
    __try {
        Entities all;
        if (!EntitiesOf(reinterpret_cast<void*>(ctx[0]), all))
            return true;
        const uint64_t have = std::min(list.count, list.capacity);
        for (uint64_t slot = 0; slot < all.capacity && list.count < list.capacity; ++slot) {
            if (!(slot & 63) && !all.bits[slot >> 6]) {
                slot += 63;
                continue;
            }
            if (!all.Used(slot))
                continue;
            uint8_t* record = all.records[slot];
            if (!record || !ComponentOf(record, offerType))
                continue;
            uint32_t entity = all.ids[slot];
            uint8_t* t = ComponentOf(record, staticType);
            if (!t) t = ComponentOf(record, currentType);
            if (!t)
                continue;
            auto p = reinterpret_cast<int64_t*>(t);
            float dx = p[0] * 2.3283064e-10f - x, dy = p[1] * 2.3283064e-10f - y, dz = p[2] * 2.3283064e-10f - z;
            float d2 = dx * dx + dy * dy + dz * dz;
            if (!(d2 <= r * r))
                continue;
            bool dup = false;
            for (uint64_t k = 0; k < have && !dup; ++k)
                dup = memcmp(list.data + k * 16, &entity, 4) == 0;
            if (dup)
                continue;
            uint8_t* row = list.data + list.count * 16;
            memset(row, 0, 16);
            memcpy(row, &entity, 4);
            memcpy(row + 4, &d2, 4);
            ++list.count;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The game's own search has all of them by now (7952 of 7952, "/loot salvage test reach", 2026-12-24) and takes a few
// microseconds, the walk milliseconds, whatever the radius. So it only looks every ten seconds whether that still holds, and
// goes along with every search again once it does not.
bool BackupWalk(uint64_t* ctx, QueryList& list, float x, float y, float z, float r, ULONGLONG now)
{
    static std::atomic<bool> needed{false};
    static std::atomic<ULONGLONG> next{0};
    ULONGLONG due = next.load();
    if (!needed && (now < due || !next.compare_exchange_strong(due, now + 10000))) return true;
    const uint64_t before = std::min(list.count, list.capacity);
    if (!WalkOffers(ctx, list, x, y, z, r)) return false;
    if (list.count > before && list.count < list.capacity && !needed.exchange(true))
        Log("arealoot: the game's search misses %llu things to interact with; walking the world for them", static_cast<unsigned long long>(list.count - before));
    return true;
}

// --- what Auto Loot goes for, in the log -------------------------------------------------------
//
// A line per target when it is first tried and whenever what it holds changes: a corpse rolls its
// loot on the first search, so its first line often reads empty. These say what the game was asked
// to do, not that the items arrived. Item ids only: their names need the item database, which only
// a hook on the lookup gives (and a hot reload can't add a hook).
constexpr uint32_t kInventoryComponent = 0xb19528a9; // keen::ecs::Inventory: 8 x {itemId, count, pide}
struct LootSeen { uint32_t entity, sum; };
LootSeen g_lootSeen[512];
size_t g_lootSeenNext = 0;
std::mutex g_lootSeenLock;

// True the first time an entity comes by, and with changes also when sum differs from last time.
bool LootIsNews(uint32_t entity, uint32_t sum, bool changes)
{
    std::lock_guard<std::mutex> lock(g_lootSeenLock);
    for (LootSeen& seen : g_lootSeen) {
        if (seen.entity != entity)
            continue;
        if (!changes || seen.sum == sum)
            return false;
        seen.sum = sum;
        return true;
    }
    g_lootSeen[g_lootSeenNext] = {entity, sum};
    g_lootSeenNext = (g_lootSeenNext + 1) % std::size(g_lootSeen);
    return true;
}

// "item id xcount, ..." for the entity's Inventory; returns a sum of it.
uint32_t LootContents(uint64_t* ctx, uint32_t entity, char* out, size_t size)
{
    uint8_t* inventory = Component(ctx, entity, kInventoryComponent);
    if (!inventory) {
        snprintf(out, size, "no inventory");
        return 1;
    }
    uint32_t sum = 0x811c9dc5;
    size_t used = 0;
    out[0] = 0;
    for (int slot = 0; slot < 8; ++slot) {
        auto stack = reinterpret_cast<const uint32_t*>(inventory + slot * 12);
        if (!stack[0])
            continue;
        sum = (sum ^ stack[0]) * 0x01000193;
        sum = (sum ^ stack[1]) * 0x01000193;
        if (used < size) {
            int n = snprintf(out + used, size - used, "%sitem %u x%u", used ? ", " : "", stack[0], stack[1]);
            used += n > 0 ? static_cast<size_t>(n) : 0;
        }
    }
    if (!out[0])
        snprintf(out, size, "empty");
    return sum;
}

void LogLootLine(uint64_t* ctx, const char* kind, uint32_t entity, uint16_t tries, const char* contents)
{
    auto me = reinterpret_cast<int64_t*>(ctx[A.ctxPosition]);
    float x = 0, y = 0, z = 0, distance = -1;
    uint8_t* t = Component(ctx, entity, kStaticTransform);
    if (!t) t = Component(ctx, entity, kCurrentTransform);
    if (t) {
        auto p = reinterpret_cast<int64_t*>(t);
        x = p[0] * 2.3283064e-10f, y = p[1] * 2.3283064e-10f, z = p[2] * 2.3283064e-10f;
        float dx = x - me[0] * 2.3283064e-10f, dy = y - me[1] * 2.3283064e-10f, dz = z - me[2] * 2.3283064e-10f;
        distance = sqrtf(dx * dx + dy * dy + dz * dz);
    }
    uint8_t g[16]{};
    TemplateGuid(ctx, entity, g);
    uint32_t idBuf = 0;
    uint32_t player = *g_entityIdOf(reinterpret_cast<void*>(ctx[0]), &idBuf);
    Log("loot: %s e%u at %.1f %.1f %.1f (%.1f m), player %u, %s, try %u, template %08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x: %s",
        kind, entity, x, y, z, distance, player, HostedWorld(ctx) ? "hosted" : "joined", tries,
        *reinterpret_cast<const uint32_t*>(g), *reinterpret_cast<const uint16_t*>(g + 4),
        *reinterpret_cast<const uint16_t*>(g + 6), g[8], g[9], g[10], g[11], g[12], g[13], g[14], g[15], contents);
}

void LogLoot(uint64_t* ctx, const char* kind, uint32_t entity, uint16_t tries)
{
    char contents[256];
    uint32_t sum = LootContents(ctx, entity, contents, sizeof(contents));
    if (LootIsNews(entity, sum, true))
        LogLootLine(ctx, kind, entity, tries, contents);
}

// Loose items in pickup range, once each, before the game's pass takes them. In range is not picked
// up: the game still wants a line of sight.
void LogPickups(uint64_t* ctx, float r)
{
    auto world = reinterpret_cast<void*>(ctx[0]);
    auto pos = reinterpret_cast<int64_t*>(ctx[A.ctxPosition]);
    if (!world || !pos)
        return;
    float x = pos[0] * 2.3283064e-10f, y = pos[1] * 2.3283064e-10f, z = pos[2] * 2.3283064e-10f;
    alignas(16) float box[8] = {x - r, y - r, z - r, 0, x + r, y + r, z + r, 0};
    static thread_local uint8_t entries[2048 * 16];
    QueryList list{entries, 0, 2048, nullptr, 0};
    g_spatialQuery(world, &list, reinterpret_cast<void*>(ctx[A.ctxIndex]), box, A.pickupType, 0);
    for (uint64_t i = 0; i < list.count && i < list.capacity; ++i) {
        uint32_t entity;
        float distanceSquared;
        memcpy(&entity, entries + i * 16, 4);
        memcpy(&distanceSquared, entries + i * 16 + 4, 4);
        if (!entity || !(distanceSquared <= r * r))
            continue;
        char contents[256];
        uint32_t sum = LootContents(ctx, entity, contents, sizeof(contents));
        if (LootIsNews(entity, sum, false))
            LogLootLine(ctx, "pickup in range", entity, 0, contents);
    }
}

// Loose items a player leaves are taken out of the list the game's own pickup works through (its one spatial query).
SpatialQueryFn g_systemQuery = nullptr; // what the loot system's call goes to
constexpr float kHandReach = 3.5f;      // the game's own reach

#ifdef AL_DEV
// collect-test.txt next to autoloot.ini, read once a second, so it can be there before the world is: words "option" (as if
// the player had the game's own auto-collect on: its bit in the world, never in the game's settings), "leave" (as if every
// loose item were left by the list), "old" (by hand = the game's own yes, as until 1.4.1), "joined" (this player's copy of
// the world runs as on somebody else's server), "key" (as if E were held), "hand <meters>" (what counts as within the game's
// own reach), "radius <meters>" (loose items only), "stand <x> <y> <z>" (the loose loot pass alone, as if the player stood
// there; nobody moves), "wanted <entity>" (with "leave": all but this one), "list" (what lies within 300 m, once).
struct CollectTest {
    std::atomic<bool> any{false}, option{false}, leave{false}, old{false}, joined{false}, key{false};
    std::atomic<float> hand{kHandReach}, radius{0};
    std::atomic<bool> stand{false}, list{false};
    std::atomic<uint32_t> wanted{0};
    int64_t place[3]{};
    std::atomic<ULONGLONG> at{0};

    void Read()
    {
        const ULONGLONG now = GetTickCount64();
        if (now - at.load() < 1000) return;
        at = now;
        char text[256] = {};
        FILE* file = _fsopen(greeneye::DataPath("collect-test.txt"), "rb", _SH_DENYNO);
        if (file) fread(text, 1, sizeof(text) - 1, file), fclose(file);
        static char last[256] = {};
        if (!strcmp(text, last)) return;
        strcpy_s(last, text);
        option = strstr(text, "option") != nullptr, leave = strstr(text, "leave") != nullptr;
        old = strstr(text, "old") != nullptr, joined = strstr(text, "joined") != nullptr;
        const char* meters = strstr(text, "hand ");
        hand = meters ? static_cast<float>(atof(meters + 5)) : kHandReach;
        const char* wide = strstr(text, "radius ");
        radius = wide ? static_cast<float>(atof(wide + 7)) : 0;
        key = strstr(text, "key") != nullptr, list = strstr(text, "list") != nullptr;
        const char* only = strstr(text, "wanted ");
        wanted = only ? strtoul(only + 7, nullptr, 10) : 0;
        const char* there = strstr(text, "stand ");
        float at3[3] = {};
        stand = false;
        if (there && sscanf_s(there + 6, "%f %f %f", &at3[0], &at3[1], &at3[2]) == 3) {
            for (int i = 0; i < 3; ++i) place[i] = static_cast<int64_t>(at3[i] * 4294967296.0);
            stand = true;
        }
        any = text[0] != 0;
        Log("collect test: '%s'", text);
    }
    void Say(bool hosted, const collect::Asked& a, const char* what, uint64_t loose, uint64_t shown) const // when it changes
    {
        static std::string last[2];
        char line[256];
        snprintf(line, sizeof(line), "%s world: the game says %d, option %d, key %d%s -> %s; %llu loose around, %llu shown to the game", hosted ? "host's" : "player's",
                 a.collecting, a.option, a.key, a.known ? "" : " (not known)", what, static_cast<unsigned long long>(loose), static_cast<unsigned long long>(shown));
        if (last[hosted] == line) return;
        last[hosted] = line;
        Log("collect test: %s", line);
    }
} g_collectTest;
float HandReach() { return g_collectTest.hand; }
float LooseRadius(const Judge& judge) { return g_collectTest.radius > 0 ? g_collectTest.radius.load() : judge.how.Meters(); }
#else
constexpr float HandReach() { return kHandReach; }
float LooseRadius(const Judge& judge) { return judge.how.Meters(); }
#endif

// The player's setting and key, both in the context the loot system runs with.
collect::Asked WhoCollects(uint64_t* ctx, char collecting)
{
    collect::Asked asked{collecting != 0, false, false, false};
    if (!A.held) return asked;
    const auto* settings = reinterpret_cast<const uint8_t*>(ctx[A.ctxSettings]);
    const void* input = reinterpret_cast<const void*>(ctx[A.ctxInput]);
    if (!settings || !input) return asked;
#ifdef AL_DEV
    static std::atomic<bool> mine{false}; // the test's bit, to be taken out again
    auto& flags = *reinterpret_cast<uint16_t*>(const_cast<uint8_t*>(settings) + A.settingFlags);
    if (g_collectTest.option && !(flags & A.settingCollect)) flags |= static_cast<uint16_t>(A.settingCollect), mine = true;
    else if (!g_collectTest.option && mine.exchange(false)) flags &= static_cast<uint16_t>(~A.settingCollect);
    if (g_collectTest.key) { // {blocked, down}, a bit for each key
        auto* keys = reinterpret_cast<uint64_t*>(ctx[A.ctxInput]);
        keys[0] &= ~(1ull << A.inputAreaLoot), keys[1] |= 1ull << A.inputAreaLoot;
    }
    // The game asked before the test had its say: its own question once more (settings, player state, keys).
    if (g_collectTest.option || g_collectTest.key) {
        int32_t rel;
        memcpy(&rel, A.collectCall + 1, 4);
        asked.collecting = reinterpret_cast<bool (*)(const void*, const void*, const void*)>(A.collectCall + 5 + rel)(settings, reinterpret_cast<const void*>(ctx[0x298 / 8]), input);
    }
#endif
    asked.option = (*reinterpret_cast<const uint16_t*>(settings + A.settingFlags) & A.settingCollect) != 0;
    asked.key = reinterpret_cast<bool (*)(const void*, uint8_t)>(A.inputHeld)(input, A.inputAreaLoot);
    asked.known = true;
#ifdef AL_DEV
    if (g_collectTest.old) asked.known = false;
#endif
    return asked;
}

struct Pass { // the loot system running for one player, with auto loot on for them
    uint64_t* ctx;
    const Judge* judge;
    bool byHand; // they hold E: what is within the game's own reach is theirs to take
    bool option; // Auto Loot itself waits: the game's own "auto-collect loose loot" at work, with the game's own reach
#ifdef AL_DEV
    collect::Asked asked;
#endif
};
thread_local const Pass* t_pass = nullptr;

// What a loose item is. The generic one (random loot, what a player dropped) carries it itself. One made for a certain
// item (honey, wax, mushrooms, fur: 484 of 532 templates) is empty there, and only its template says it.
const uint8_t* LooseData(uint64_t* ctx, uint32_t entity)
{
    if (!A.loose) return nullptr;
    auto item = [](const uint8_t* c) { return *reinterpret_cast<const uint32_t*>(c + A.pickupData + A.pickupId); };
    const uint8_t* own = Component(ctx, entity, A.pickupType);
    if (!own || item(own)) return own;
    const uint8_t* made = ecs::TemplatePart(WorldRecord(ctx, entity), TypeIndex(ctx, A.pickupType));
    return made && itemdb::Info(item(made)) ? made : own;
}

// The item a loose item entity is, 0 unknown.
uint32_t LooseItem(uint64_t* ctx, uint32_t entity)
{
    const uint8_t* c = LooseData(ctx, entity);
    return c ? *reinterpret_cast<const uint32_t*>(c + A.pickupData + A.pickupId) : 0;
}

filters::Piece LoosePiece(uint64_t* ctx, uint32_t entity, uint32_t item)
{
    const uint8_t* c = item && A.loose && A.looseGear && itemdb::Levelled(item) ? LooseData(ctx, entity) : nullptr;
    if (!c) return {};
    return {c[A.pickupLevel], c[A.pickupRarity], salvage::Available() && itemdb::Salvageable(item)};
}

// Bait thrown for an animal (taming_rule.h), not bait that was dropped.
bool ThrownBait(uint64_t* ctx, uint32_t entity)
{
    constexpr uint32_t kFoodBait = Id("keen::ecs::FoodBait");
    if (!entity) return false;
    if (Component(ctx, entity, kFoodBait)) return true;
    const uint8_t* record = WorldRecord(ctx, entity);
    const uint16_t type = TypeIndex(ctx, kFoodBait);
    return record && type != 0xffff && ecs::TemplatePart(record, type);
}

bool LooseWanted(const Judge& judge, uint64_t* ctx, uint32_t entity, uint32_t item)
{
#ifdef AL_DEV
    if (g_collectTest.leave) return entity == g_collectTest.wanted.load();
#endif
    if (A.taming && judge.how.on[filters::kTaming] && (!item || itemdb::TamingBait(item)) && ThrownBait(ctx, entity)) return false;
    return judge.Takes(item, LoosePiece(ctx, entity, item));
}

void DropUnwanted(QueryList* list, const Pass& pass)
{
    uint64_t kept = 0;
    const float radius = LooseRadius(*pass.judge);
    const uint64_t n = list->capacity && list->count > list->capacity ? list->capacity : list->count;
    for (uint64_t i = 0; i < n; ++i) {
        uint8_t* row = list->data + i * 16;
        uint32_t entity;
        float distanceSquared;
        memcpy(&entity, row, 4);
        memcpy(&distanceSquared, row + 4, 4);
        const uint32_t item = entity ? LooseItem(pass.ctx, entity) : 0;
        if (pass.option) {
            if (entity && !LooseWanted(*pass.judge, pass.ctx, entity, item)) continue;
            if (kept != i) memcpy(list->data + kept * 16, row, 16);
            ++kept;
            continue;
        }
        const bool inReach = pass.byHand && distanceSquared <= (HandReach() + 0.5f) * (HandReach() + 0.5f);
        if (!inReach && !(distanceSquared <= radius * radius)) continue; // the search is a box: its corners lie outside the circle
        if (!inReach && entity && InBaseLeftAlone(pass.ctx, *pass.judge, entity)) continue;
        const bool takes = LooseWanted(*pass.judge, pass.ctx, entity, item);
        if (item && takes && pass.judge->rules->salvage.on && distanceSquared <= radius * radius) salvage::Taking(pass.ctx, pass.judge->account, item, 0);
        if (item && !takes && distanceSquared <= g_near * g_near) NoteLeft(*pass.judge, item);
        if (!inReach && entity && !takes) continue;
        if (kept != i) memcpy(list->data + kept * 16, row, 16);
        ++kept;
    }
    list->count = kept;
#ifdef AL_DEV
    if (g_collectTest.any) g_collectTest.Say(ServerWorld(pass.ctx), pass.asked, pass.option ? "the option, by the list" : pass.byHand ? "by hand" : "by the list", n, kept);
#endif
}

void DropUnwantedGuarded(QueryList* list, const Pass& pass)
{
    __try {
        DropUnwanted(list, pass);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static std::atomic<bool> said{false};
        if (!said.exchange(true)) Log("lists: reading the loose items faulted; they are taken as before");
    }
}

void SystemQueryHook(void* world, void* list, void* index, const float* box, uint32_t typeHash, uint8_t flag)
{
    g_systemQuery(world, list, index, box, typeHash, flag);
    greeneye::Lease lease;
    if (lease && t_pass && A.loose)
        DropUnwantedGuarded(static_cast<QueryList*>(list), *t_pass);
}

// Where a guarded pass faulted: the code's module and offset, and the address it read (logged with the fault).
char g_faultWhere[160] = "";
int FaultWhere(EXCEPTION_POINTERS* e)
{
    g_faultWhere[0] = 0;
    if (!e || !e->ExceptionRecord) return EXCEPTION_EXECUTE_HANDLER;
    const auto at = reinterpret_cast<uintptr_t>(e->ExceptionRecord->ExceptionAddress);
    HMODULE owner = nullptr;
    char path[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(at), &owner))
        GetModuleFileNameA(owner, path, sizeof(path));
    const char* name = strrchr(path, '\\');
    const unsigned long long read = e->ExceptionRecord->NumberParameters >= 2 ? e->ExceptionRecord->ExceptionInformation[1] : 0;
    _snprintf_s(g_faultWhere, sizeof(g_faultWhere), _TRUNCATE, " at %s+0x%llx, address %llx", name ? name + 1 : path,
                static_cast<unsigned long long>(owner ? at - reinterpret_cast<uintptr_t>(owner) : at), read);
    return EXCEPTION_EXECUTE_HANDLER;
}

// A fault here only costs the log.
void LogPickupsGuarded(uint64_t* ctx, float radius)
{
    static std::atomic<bool> off{false};
    if (off)
        return;
    __try {
        LogPickups(ctx, radius);
    } __except (FaultWhere(GetExceptionInformation())) {
        off = true;
        Log("loot: reading the pickups faulted (0x%08X%s), no more pickup lines", GetExceptionCode(), g_faultWhere);
    }
}

// A loose item the game's pass left lying within its own reach, with its Loot prompt showing: taken
// the way that pass takes one, without its line of sight. Only within the game's reach (the larger
// Auto Loot radius still needs a line of sight), so it doesn't reach into other rooms.
constexpr uint32_t kLootVerb = 0x0af6b5cb;
constexpr float kStuckReach = 3.5f;
StuckPickups g_stuckPickups;
std::mutex g_stuckLock;
std::atomic<uint32_t> g_stuckTaken{0};

// The entities of a kind in the box around a point, the nearest first.
template <size_t N> int Around(uint64_t* ctx, const float* at, float r, uint32_t type, uint8_t (&rows)[N][16])
{
    alignas(16) float box[8] = {at[0] - r, at[1] - r, at[2] - r, 0, at[0] + r, at[1] + r, at[2] + r, 0};
    QueryList list{rows[0], 0, N, nullptr, 0};
    g_spatialQuery(reinterpret_cast<void*>(ctx[0]), &list, reinterpret_cast<void*>(ctx[A.ctxIndex]), box, type, 0);
    return static_cast<int>(std::min<uint64_t>(list.count, N));
}
uint32_t EntityIn(const uint8_t* row)
{
    uint32_t e;
    memcpy(&e, row, 4);
    return e;
}

// Nests this mod broke open a moment ago: what fell out of them is taken like a plant's yield, seen or not. Left to the
// game's pass it would lie out of sight, and be gone after the next start (it is not saved).
// The same for a barrel, a crate or furniture it smashed. What falls out of those can be anything, so there it goes by what
// was not lying there before.
struct Broken {
    uint32_t player;
    const GatherTemplate* nest; // null: something smashed
    float at[3];
    ULONGLONG when, next;
    uint32_t lay[32];
    int laying;
    ULONGLONG left; // of a smashed thing's: when something wanted was last seen there (the game's search misses a piece at times)
    bool LayThere(uint32_t entity) const { return std::find(lay, lay + laying, entity) != lay + laying; }
};
Broken g_broken[48];
std::mutex g_brokenLock;
constexpr ULONGLONG kBrokenMs = 5000;
constexpr ULONGLONG kStillThereMs = 1500;
constexpr ULONGLONG kBrokenLookMs = 200; // between two looks at what a smashed thing left
constexpr float kBrokenReach = 4.0f; // they fall a little before they are taken
struct Full { uint32_t player, bags; }; // what fell out stayed there with these bags: they are full, so nothing more is smashed
Full g_full[16];                        // (0: a free slot)

const GatherTemplate* Gather(const uint8_t* guid);

void Remember(const Broken& b)
{
    std::lock_guard<std::mutex> lock(g_brokenLock);
    Broken* oldest = &g_broken[0];
    for (Broken& each : g_broken)
        if (each.when < oldest->when) oldest = &each;
    *oldest = b;
}

void RememberBroken(uint32_t player, const GatherTemplate* nest, const int64_t* at)
{
    if (!nest || !at) return;
    Broken b{player, nest, {at[0] * 2.3283064e-10f, at[1] * 2.3283064e-10f, at[2] * 2.3283064e-10f}};
    b.when = GetTickCount64();
    Remember(b);
}

// Under g_brokenLock. The slot of a player, or a free one (null: neither).
Full* FullOf(uint32_t player)
{
    Full* free = nullptr;
    for (Full& f : g_full) {
        if (f.player == player) return &f;
        if (!f.player) free = &f;
    }
    return free;
}

#ifdef AL_DEV
float g_testNest[3]; // "/loot salvage test nest <x> <y> <z>": as if a wasp nest had just been broken there
std::atomic<bool> g_testNestSet{false};
#endif

// The loose items around a point that the game's pass doesn't take: the ones stuck at the player's feet, or what fell out of
// something broken. How many of them are wanted.
int TakePickups(uint64_t* ctx, const Judge& judge, uint32_t player, const float* at, float r, const Broken* from);

void TakeStuckPickups(uint64_t* ctx, const Judge& judge, bool stuck)
{
    auto world = reinterpret_cast<void*>(ctx[0]);
    auto pos = reinterpret_cast<int64_t*>(ctx[A.ctxPosition]);
    auto writer = reinterpret_cast<uint8_t*>(ctx[A.ctxWriter]);
    if (!world || !pos || !writer)
        return;
    uint32_t idBuf = 0;
    const uint32_t player = *g_entityIdOf(world, &idBuf);
    if (!player || InAction(ctx, player))
        return;
    if (stuck) {
        const float at[3] = {pos[0] * 2.3283064e-10f, pos[1] * 2.3283064e-10f, pos[2] * 2.3283064e-10f};
        TakePickups(ctx, judge, player, at, std::min(judge.how.Meters(), kStuckReach), nullptr);
    }
#ifdef AL_DEV
    if (g_testNestSet.exchange(false)) {
        const uint8_t wasps[16] = {0x96, 0xa6, 0xe4, 0xb2, 0x55, 0xf6, 0x38, 0x48, 0xb5, 0xa2, 0xb9, 0xf0, 0x98, 0x1e, 0x4d, 0x30};
        int64_t at[3];
        for (int i = 0; i < 3; ++i) at[i] = static_cast<int64_t>(g_testNest[i] * 4294967296.0);
        RememberBroken(player, Gather(wasps), at);
    }
#endif
    static thread_local Broken mine[std::size(g_broken)];
    int slot[std::size(g_broken)], n = 0;
    const uint32_t bags = judge.bag ? judge.bag->sum : 0;
    {
        std::lock_guard<std::mutex> lock(g_brokenLock);
        const ULONGLONG now = GetTickCount64();
        for (int i = 0; i < static_cast<int>(std::size(g_broken)); ++i) {
            Broken& b = g_broken[i];
            if (b.player != player) continue;
            if (now - b.when >= kBrokenMs) {
                if (b.left && now - b.left < kStillThereMs)
                    if (Full* f = FullOf(player)) *f = {player, bags};
                b = {};
            } else if (now >= b.next) {
                if (!b.nest) b.next = now + kBrokenLookMs;
                mine[n] = b, slot[n++] = i;
            }
        }
    }
    for (int i = 0; i < n; ++i) {
#ifdef AL_DEV
        if (!mine[i].nest) { // everything that lies there and didn't before
            static thread_local uint8_t rows[64][16];
            const int found = Around(ctx, mine[i].at, kBrokenReach, A.pickupType, rows);
            Log("smash: look after %llu ms finds %d", GetTickCount64() - mine[i].when, found);
            for (int k = 0; k < found; ++k) {
                const uint32_t e = EntityIn(rows[k]);
                const uint32_t item = LooseItem(ctx, e);
                const uint8_t* offer = Component(ctx, e, kInteractionRuntime);
                const uint8_t* place = Component(ctx, e, kCurrentTransform);
                const uint8_t* fixed = Component(ctx, e, kStaticTransform);
                int64_t p[3]{}, q[3]{};
                if (place) memcpy(p, place, sizeof(p));
                if (fixed) memcpy(q, fixed, sizeof(q));
                if (!mine[i].LayThere(e)) Log("smash: %llu ms later e%u lies there: item %u, %s, %s, now %.1f %.1f %.1f, fixed %.1f %.1f %.1f, broken %.1f %.1f %.1f", GetTickCount64() - mine[i].when, e, item, judge.Takes(item, LoosePiece(ctx, e, item)) ? "wanted" : "not wanted",
                    !offer ? "no offer" : Offered(offer) ? "offered" : "offer off", p[0] * 2.3283064e-10, p[1] * 2.3283064e-10, p[2] * 2.3283064e-10, q[0] * 2.3283064e-10, q[1] * 2.3283064e-10, q[2] * 2.3283064e-10, mine[i].at[0], mine[i].at[1], mine[i].at[2]);
            }
        }
#endif
        if (TakePickups(ctx, judge, player, mine[i].at, kBrokenReach, &mine[i]) == 0 || mine[i].nest) continue;
        std::lock_guard<std::mutex> lock(g_brokenLock);
        if (Broken& b = g_broken[slot[i]]; b.player == player && b.when == mine[i].when) b.left = GetTickCount64();
    }
}

int TakePickups(uint64_t* ctx, const Judge& judge, uint32_t player, const float* at, float r, const Broken* from)
{
    int wanted = 0;
    auto world = reinterpret_cast<void*>(ctx[0]);
    const float x = at[0], y = at[1], z = at[2];
    alignas(16) float box[8] = {x - r, y - r, z - r, 0, x + r, y + r, z + r, 0};
    static thread_local uint8_t entries[256 * 16];
    QueryList list{entries, 0, 256, nullptr, 0};
    g_spatialQuery(world, &list, reinterpret_cast<void*>(ctx[A.ctxIndex]), box, A.pickupType, 0);
    const ULONGLONG now = GetTickCount64();
    for (uint64_t i = 0; i < list.count && i < list.capacity; ++i) {
        uint32_t entity;
        memcpy(&entity, entries + i * 16, 4);
        if (!entity)
            continue;
        uint8_t* t = Component(ctx, entity, kStaticTransform);
        if (!t) t = Component(ctx, entity, kCurrentTransform);
        if (!t)
            continue;
        auto p = reinterpret_cast<int64_t*>(t);
        const float dx = p[0] * 2.3283064e-10f - x, dy = p[1] * 2.3283064e-10f - y, dz = p[2] * 2.3283064e-10f - z;
        if (dx * dx + dy * dy + dz * dz > r * r)
            continue;
        const uint8_t* offer = Component(ctx, entity, kInteractionRuntime);
        if (!offer || !Offered(offer))
            continue;
        const uint32_t verb = VerbOf(offer);
        if (verb != kLootVerb)
            continue;
        const uint32_t item = LooseItem(ctx, entity);
        if (from && from->nest) {
            const uint32_t* yields = kGatherYields + from->nest->first;
            if (std::find(yields, yields + from->nest->yields, item) == yields + from->nest->yields)
                continue; // something else that lies there
        } else if (from) {
            if (from->LayThere(entity))
                continue;
        } else {
            std::lock_guard<std::mutex> guard(g_stuckLock);
            if (!g_stuckPickups.Seen(entity, now))
                continue;
        }
        if (!LooseWanted(judge, ctx, entity, item) || AlreadyTaken(ctx, entity))
            continue;
        ++wanted;
        uint16_t tries = 0;
        if (!Due(entity, 0, judge.bag ? judge.bag->sum : 0, &tries))
            continue;
        if (item && judge.rules->salvage.on) salvage::Taking(ctx, judge.account, item, 0);
        if (!LootEvent(ctx, player, entity, U32(offer + A.offerId), true))
            return wanted;
        if (tries == 1) {
            if (!from) ++g_stuckTaken;
            char contents[256];
            if (from) sprintf_s(contents, "item %u", item);
            else LootContents(ctx, entity, contents, sizeof(contents));
            LogLootLine(ctx, !from ? "taking stuck pickup" : from->nest ? "taking from the nest" : "taking what fell out", entity, tries, contents);
        }
    }
    return wanted;
}

// --- crops -------------------------------------------------------------------------------------
//
// What may be taken is crop_rule.h's to say; this part reads what it needs. Several plants show wild plants' models while
// they grow (cattails, reed, taro, pumpkin...), some with a prompt of their own, so the look or name of the entity says
// nothing: pulling one of those up early costs the crop.
using crops::Growth;
using crops::PlantIs;

const GatherTemplate* Gather(const uint8_t* guid)
{
    auto end = std::end(kGatherTemplates);
    auto at = std::lower_bound(std::begin(kGatherTemplates), end, guid,
        [](const GatherTemplate& t, const uint8_t* g) { return memcmp(t.guid, g, 16) < 0; });
    return at != end && memcmp(at->guid, guid, 16) == 0 ? at : nullptr;
}

// The plant this entity belongs to, and the stage it is at.
void ReadPlant(uint64_t* ctx, uint32_t entity, const uint8_t* guid, crops::Facts& f)
{
    if (!A.ripe) return;
    __try {
        const uint8_t* relation = Component(ctx, entity, Id("keen::ecs::OwnerRelationship"));
        const uint32_t plant = relation ? *reinterpret_cast<const uint32_t*>(relation + A.owner) : 0;
        if (!plant) return;
        f.owned = true;
        uint8_t* record = ecs::WorldRecord(ctx, plant);
        const uint8_t* now = ecs::ComponentOf(record, TypeIndex(ctx, Id("keen::ecs::DynamicUpgrade")));
        if (!now || !ecs::ComponentOf(record, TypeIndex(ctx, Id("keen::ecs::DynamicGrowth")))) return;
        f.plant = PlantIs::Unreadable;
        const uint8_t* upgrade = ecs::TemplatePart(record, TypeIndex(ctx, Id("keen::ecs::Upgrade")));
        if (!upgrade) return;
        f.stage = *reinterpret_cast<const int32_t*>(now + A.spawnedLevel);
        f.plant = crops::ReadStage(upgrade + A.levels, {A.levelSize, A.level, A.levelEntity}, f.stage, guid, f.last);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (f.owned) f.plant = PlantIs::Unreadable;
    }
}

bool InBase(uint64_t* ctx)
{
    auto pos = reinterpret_cast<const int64_t*>(ctx[A.ctxPosition]);
    const auto bases = stock::AllBases();
    return bases && pos && bases->Inside(pos[0] * 2.3283064e-10f, pos[1] * 2.3283064e-10f, pos[2] * 2.3283064e-10f);
}

Growth GrowthOf(uint64_t* ctx, uint32_t entity, const uint8_t* guid, char* what, size_t size)
{
    char name[160] = "unnamed";
    if (!TemplateName(ctx, entity, name, sizeof(name))) { // every plant's reads as one: without it, nothing says what this is
        snprintf(what, size, "its template can't be read, left alone");
        return Growth::Growing;
    }
    crops::Facts f;
    ReadPlant(ctx, entity, guid, f);
    if (const GatherTemplate* known = Gather(guid)) f.table = known->stage;
    f.inBase = InBase(ctx);
    f.plantName = strstr(name, "plant_growth") != nullptr;
    f.listed = WildOrRipe(guid) != nullptr;
    const Growth growth = crops::Judge(f);
    const char* verdict = growth == Growth::Ripe ? "ripe" : growth == Growth::Growing ? "still growing, left alone" : f.owned ? "belongs to something that doesn't grow" : "wild";
    if (f.plant == PlantIs::Read) snprintf(what, size, "%s: stage %d of %d, %s", name, f.stage, f.last, verdict);
    else snprintf(what, size, "%s: %s%s", name, verdict, growth == Growth::Wild ? "" : f.table > 0 ? " (by its template)" : " (a plant the mod doesn't know)");
    return growth;
}

// The plants to tear out: dried-up ones that give plant fiber, none of them a stage of a planted crop. A Tear out prompt on
// anything else is left alone.
bool DriedUp(const uint8_t* guid)
{
    const GatherTemplate* known = Gather(guid);
    return known && known->stage == 0 && known->yields;
}

// Something in what a plant gives is wanted (a plant hands out all of its yield or nothing). Unknown plants are taken.
bool YieldWanted(const uint8_t* guid, const Judge& judge)
{
    const GatherTemplate* known = Gather(guid);
    if (!known || !known->yields) return true;
    for (int i = 0; i < known->yields; ++i)
        if (judge.Takes(kGatherYields[known->first + i])) return true;
    return false;
}

#ifdef AL_DEV
struct PlantRow {
    uint32_t plant, stageEntity, ownerOfStage;
    int spawned, last, first, count;
    float x, y, z;
};
// Every plant that grows (Growth and Upgrade) in the world this process runs.
int WalkPlants(uint64_t* ctx, PlantRow* out, int max)
{
    __try {
        Entities all;
        if (!EntitiesOf(reinterpret_cast<void*>(ctx[0]), all)) return -1;
        const uint16_t growth = TypeIndex(ctx, Id("keen::ecs::Growth")), upgrade = TypeIndex(ctx, Id("keen::ecs::Upgrade"));
        const uint16_t dynamic = TypeIndex(ctx, Id("keen::ecs::DynamicUpgrade")), owner = TypeIndex(ctx, Id("keen::ecs::OwnerRelationship"));
        const uint16_t staticType = TypeIndex(ctx, kStaticTransform), currentType = TypeIndex(ctx, kCurrentTransform);
        int n = 0;
        for (uint64_t slot = 0; slot < all.capacity && n < max; ++slot) {
            if (!all.Used(slot) || !all.records[slot]) continue;
            uint8_t* record = all.records[slot];
            if (!ecs::ComponentOf(record, growth)) continue;
            const uint8_t* up = ecs::TemplatePart(record, upgrade);
            if (!up) continue;
            PlantRow& r = out[n++];
            r = {};
            r.plant = all.ids[slot];
            const int32_t offset = *reinterpret_cast<const int32_t*>(up + A.levels);
            r.count = *reinterpret_cast<const int32_t*>(up + A.levels + 4);
            r.last = INT_MIN, r.first = INT_MAX;
            for (int i = 0; offset && i < r.count && i < 64; ++i) {
                const int level = *reinterpret_cast<const int32_t*>(up + A.levels + offset + i * A.levelSize + A.level);
                r.last = level > r.last ? level : r.last, r.first = level < r.first ? level : r.first;
            }
            if (const uint8_t* now = ecs::ComponentOf(record, dynamic)) {
                r.stageEntity = *reinterpret_cast<const uint32_t*>(now);
                r.spawned = *reinterpret_cast<const int32_t*>(now + A.spawnedLevel);
                if (r.stageEntity)
                    if (const uint8_t* o = Component(ctx, r.stageEntity, Id("keen::ecs::OwnerRelationship"))) r.ownerOfStage = *reinterpret_cast<const uint32_t*>(o + A.owner);
            } else r.spawned = -99;
            const uint8_t* at = ecs::ComponentOf(record, staticType);
            if (!at) at = ecs::ComponentOf(record, currentType);
            if (at) {
                auto p = reinterpret_cast<const int64_t*>(at);
                r.x = p[0] * 2.3283064e-10f, r.y = p[1] * 2.3283064e-10f, r.z = p[2] * 2.3283064e-10f;
            }
        }
        (void)owner;
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -2;
    }
}
// Whether the components the mod reads from entities are theirs: as big in the world's tables as the game's types say.
void CheckSizes(uint64_t* ctx)
{
    struct Want { const char* name; int size; };
    static constexpr Want kWant[] = {{"OwnerRelationship", 4}, {"DynamicUpgrade", 12}, {"DynamicGrowth", 16}, {"DestroyOnLoot", 104}, {"Inventory", 96},
        {"InventorySetup", 84}, {"ItemState", 20}, {"BaseIdComponent", 48}, {"TriggerShape", 56}, {"InteractionOfferRuntime", 56}, {"PickupItem", 28},
        {"RuntimePickupItem", 0}, {"PlayerInput", 0}, {"ServerConsumedPlayerInput", 0}, {"Actor", 0}, {"Upgrade", 8}, {"Growth", 40},
        {"SceneLootNodeId", 4}, {"RandomLoot", 36}, {"RandomLootLock", 1}, {"RandomLootContainer", 12}, {"InteractionLock", 256}, {"DynamicInteractionLock", 2}};
    Entities all;
    if (!EntitiesOf(reinterpret_cast<void*>(ctx[0]), all)) return;
    for (const Want& w : kWant) {
        const uint16_t type = TypeIndex(ctx, Id((std::string("keen::ecs::") + w.name).c_str()));
        int stride = -1, live = 0, shared = 0;
        for (uint64_t slot = 0; slot < all.capacity && type != 0xffff; ++slot) {
            if (!all.Used(slot) || !all.records[slot]) continue;
            if (ecs::ComponentOf(all.records[slot], type)) ++live, stride = ecs::StrideOf(all.records[slot], type);
            if (ecs::TemplatePart(all.records[slot], type)) ++shared;
        }
        Log("sizes: %-26s type %3u, %5d live of %3d bytes (its type: %3d), %5d in templates%s", w.name, type, live, stride, w.size, shared,
            w.size && stride >= 0 && stride != w.size ? "  <-- NOT THE SAME" : "");
    }
}

void LookAtPlants(uint64_t* ctx)
{
    CheckSizes(ctx);
    static PlantRow rows[8192];
    const int n = WalkPlants(ctx, rows, 8192);
    std::map<std::string, int> seen;
    int agree = 0, differ = 0, bare = 0;
    for (int i = 0; i < n; ++i) {
        const PlantRow& r = rows[i];
        char plant[160] = "?", stage[160] = "-", what[260] = "nothing stands there", line[700];
        TemplateName(ctx, r.plant, plant, sizeof(plant));
        uint8_t guid[16];
        Growth growth = Growth::Wild;
        uint32_t verb = 0;
        int offered = 0, table = -1;
        if (r.stageEntity && TemplateGuid(ctx, r.stageEntity, guid)) {
            TemplateName(ctx, r.stageEntity, stage, sizeof(stage));
            growth = GrowthOf(ctx, r.stageEntity, guid, what, sizeof(what));
            if (auto known = Gather(guid)) table = known->stage;
            if (auto offer = Component(ctx, r.stageEntity, kInteractionRuntime)) {
                verb = VerbOf(offer);
                offered = Offered(offer);
            }
            const bool ripe = r.spawned >= r.last;
            (growth == (ripe ? Growth::Ripe : Growth::Growing) && r.ownerOfStage == r.plant && (table < 0 || table == (ripe ? 2 : 1)) ? agree : differ)++;
        } else ++bare;
        snprintf(line, sizeof(line), "%s stage %d of %d..%d | %s | %s%s | prompt %08x%s | table %d", plant, r.spawned, r.first, r.last, stage,
                 growth == Growth::Ripe ? "RIPE" : growth == Growth::Growing ? "GROWING" : "WILD", r.ownerOfStage == r.plant ? "" : " OWNER DIFFERS", verb, offered ? " offered" : "", table);
        ++seen[line];
    }
    Log("plants: %d growing plants in the world, %d judged right by stage and table, %d not, %d with nothing standing", n, agree, differ, bare);
    for (auto& [line, k] : seen) Log("plants: %3d x %s", k, line.c_str());
}

// "/loot salvage test crops <meters>": what the ripe rule says about every plant around, taking none (see LookAtCrops).
std::atomic<int> g_lookAtCrops{0};
void LookAtCrops(uint64_t* ctx)
{
    const int r = g_lookAtCrops.exchange(0);
    auto pos = reinterpret_cast<int64_t*>(ctx[A.ctxPosition]);
    if (!r || !pos) return;
    const float x = pos[0] * 2.3283064e-10f, y = pos[1] * 2.3283064e-10f, z = pos[2] * 2.3283064e-10f;
    static uint8_t entries[2048 * 16];
    QueryList list{entries, 0, 2048, nullptr, 0};
    if (!WalkOffers(ctx, list, x, y, z, static_cast<float>(r))) return Log("crops: the walk faulted");
    LookAtPlants(ctx);
    std::map<std::string, int> seen;
    for (uint64_t i = 0; i < list.count && i < list.capacity; ++i) {
        uint32_t target;
        memcpy(&target, entries + i * 16, 4);
        auto offer = Component(ctx, target, kInteractionRuntime);
        uint8_t guid[16];
        if (!target || !offer || !TemplateGuid(ctx, target, guid)) continue;
        const uint32_t verb = VerbOf(offer);
        char what[260], line[340];
        const Growth growth = GrowthOf(ctx, target, guid, what, sizeof(what));
        const bool gathers = offer[0x2d] && !offer[0x2e] && (verb == kHarvestVerb || verb == kPickVerb || verb == kCollectVerb || verb == kTearOutVerb);
        const GatherTemplate* known = Gather(guid);
        if (!gathers && !(known && known->stage) && growth == Growth::Wild) continue;
        const bool take = gathers && growth != Growth::Growing && (verb != kTearOutVerb || DriedUp(guid)) && !AlreadyTaken(ctx, target);
        snprintf(line, sizeof(line), "%s | %s | prompt %08x%s", take ? "TAKE" : "LEAVE", what, verb, offer[0x2d] && !offer[0x2e] ? "" : " (not offered)");
        ++seen[line];
    }
    Log("crops: %llu offers within %d m, %zu kinds", static_cast<unsigned long long>(list.count), r, seen.size());
    for (auto& [line, n] : seen) Log("crops: %3d x %s", n, line.c_str());
}
#endif

// --- world chests ----------------------------------------------------------------------------
//
// A chest is empty until somebody opens it, but for what it always has: the game rolls the rest with the first accepted offer
// and marks it with a RandomLootLock (roll_rule.h). So it is opened, given time to fill, and then what the player wants is
// taken out of it; the rest stays.
// Any chest within the player's radius, as all other loot: the game opens whatever it is told to, however far away and
// through walls. A trapped one too: that springs its trap (spikes, enemies, water, a door), as opening it by hand does.
// What a locked one asks for the game takes out of the backpack as it opens (interaction_attempt; the lock's flags say
// Consume), and it refuses when there is too little of it. A lockpick is spent that way, if the player has one. Keys, and the
// essence a sarcophagus in the Hollow Halls asks for, are the player's own to spend.
constexpr ULONGLONG kChestAgainMs = 60000;               // an opening the game did not accept is tried again after this
constexpr ULONGLONG kChestTurnMs = 3000;                 // one player is done with a chest before the next one's turn

struct Opening {
    void* world;
    uint32_t chest, offer, player;
    ULONGLONG at, acceptedAt;
    bool lockpick = false; // it takes one
};
Opening g_openings[256];
std::mutex g_openingLock;

void Remember(const Opening& opening)
{
    std::lock_guard<std::mutex> lock(g_openingLock);
    Opening* slot = &g_openings[0];
    for (Opening& o : g_openings) {
        if (o.world == opening.world && o.chest == opening.chest) { slot = &o; break; }
        if (o.at < slot->at) slot = &o;
    }
    *slot = opening;
}

// A container the scene put there, with loot the game makes: never one a player built, and not a corpse.
bool WorldChest(uint64_t* ctx, uint32_t entity)
{
    const uint8_t* node = Component(ctx, entity, Id("keen::ecs::SceneLootNodeId"));
    return node && *reinterpret_cast<const uint32_t*>(node + A.lootNode) && Component(ctx, entity, Id("keen::ecs::RandomLoot")) &&
           Component(ctx, entity, Id("keen::ecs::Inventory")) && !Component(ctx, entity, Id("keen::ecs::DestroyOnLoot")) &&
           !Component(ctx, entity, kActor);
}

// What the game's ray wants to know (its loot system casts one to every loose item; layout_table.cpp reads where the two worlds are).
struct SightHow {
    uint8_t realm;
    void *colliders, *voxels;
    uint64_t none = 0;
    uint32_t what = 1u << 0 | 1u << 3; // the world's blocks, and what stands in it for good
    uint8_t less = 0, unknownStops = 1; // a part of the world that is not loaded: not in sight
    uint32_t ignored[2];               // the ray goes through these entities
    uint32_t rest = 0;
};
static_assert(sizeof(SightHow) == 0x38 && offsetof(SightHow, colliders) == 0x08 && offsetof(SightHow, what) == 0x20 && offsetof(SightHow, unknownStops) == 0x25 && offsetof(SightHow, ignored) == 0x28);

// What the ray between two places says, going through the two entities: 0 something is in the way, 1 to 3 not known, else clear.
int SightRay(uint64_t* ctx, const float (&from)[4], const float (&to)[4], uint32_t through, uint32_t also)
{
    using SightRayFn = uint8_t* (*)(uint8_t* out, const float* from, const float* to, const SightHow* how);
    const uint8_t* realms = *reinterpret_cast<const uint8_t* const*>(ctx[0]);
    if (!realms || !ctx[A.ctxColliders] || !ctx[A.ctxVoxels]) return 1;
    const SightHow how{.realm = realms[A.realmOf], .colliders = reinterpret_cast<void*>(ctx[A.ctxColliders]), .voxels = reinterpret_cast<void*>(ctx[A.ctxVoxels]), .ignored = {through, also}};
    alignas(16) uint8_t out[0x200] = {};
    reinterpret_cast<SightRayFn>(A.sightRay)(out, from, to, &how);
    return out[0];
}
// From a player's eyes to a point above the entity's feet.
int SightTo(uint64_t* ctx, uint32_t player, uint32_t entity, float above)
{
    const int64_t *me = reinterpret_cast<const int64_t*>(ctx[A.ctxPosition]), *at = PlaceOf(ctx, entity);
    if (!me || !at) return 1;
    constexpr float kEyes = 1.6f, kUnit = 2.3283064e-10f;
    return SightRay(ctx, {me[0] * kUnit, me[1] * kUnit + kEyes, me[2] * kUnit, 0}, {at[0] * kUnit, at[1] * kUnit + above, at[2] * kUnit, 0}, entity, player);
}
constexpr float kSightAbove[] = {0.7f, 1.1f, 0.3f}; // a chest's middle, its lid, its foot: one of them is enough

// Whether the character could see it from where it stands, whichever way it looks.
bool InSight(uint64_t* ctx, uint32_t player, uint32_t entity)
{
    for (const float above : kSightAbove)
        if (SightTo(ctx, player, entity, above) > 3) return true;
    return false;
}

// Something for the player's own hands, unless they say otherwise: a quest's object, or the only place something is found.
left::Find FindAt(uint64_t* ctx, uint32_t entity)
{
    if (const uint8_t* node = Component(ctx, entity, Id("keen::ecs::SceneLootNodeId")))
        if (std::binary_search(std::begin(kFinds), std::end(kFinds), *reinterpret_cast<const uint32_t*>(node + A.lootNode))) return left::Find::Unique;
    return QuestMarked(ctx, entity) ? left::Find::Quest : left::Find::None;
}
bool IsFind(uint64_t* ctx, uint32_t entity) { return FindAt(ctx, entity) != left::Find::None; }

// The Hollow Halls lie in a corner of the world of their own (the map mod's halls.inl draws the same line).
constexpr float kHallsMaxX = 2700, kHallsMinZ = 7900;
bool InHollowHalls(uint64_t* ctx, uint32_t entity)
{
    const uint8_t* t = Component(ctx, entity, kStaticTransform);
    if (!t) t = Component(ctx, entity, kCurrentTransform);
    if (!t) return false;
    int64_t p[3];
    memcpy(p, t, sizeof(p));
    return p[0] * 2.3283064e-10f < kHallsMaxX && p[2] * 2.3283064e-10f > kHallsMinZ;
}

// The lock itself stands in the chest's template; what has changed about it is the entity's (DynamicInteractionLock, the same
// component number: looked up on the entity, InteractionLock gives that one).
const uint8_t* LockOf(uint64_t* ctx, uint32_t entity)
{
    uint8_t* record = WorldRecord(ctx, entity);
    return record ? ecs::TemplatePart(record, TypeIndex(ctx, Id("keen::ecs::InteractionLock"))) : nullptr;
}

// Shut: it asks for something else than a lockpick, or it only opens at some hour, with some buff, or after a switch or water
// did their part. (Asked to open one of those too soon, the game plays its "locked" on the player.)
enum class Lock { None, Lockpick, Shut };
Lock LockKind(uint64_t* ctx, uint32_t entity, uint32_t& item, uint32_t& amount)
{
    item = amount = 0;
    const uint8_t* lock = LockOf(ctx, entity);
    if (!lock) return Lock::None;
    if (lock[A.lockWater] || lock[A.lockToggle] || lock[A.lockBuff] || lock[A.lockDaytime]) return Lock::Shut;
    item = *reinterpret_cast<const uint32_t*>(lock + A.lockItem);
    amount = *reinterpret_cast<const uint16_t*>(lock + A.lockAmount);
    if (!item) return Lock::None;
    const uint8_t* now = Component(ctx, entity, Id("keen::ecs::DynamicInteractionLock"));
    if (now && now[A.lockUsed]) return Lock::None;
    char name[96];
    return itemdb::DebugName(item, name, sizeof(name)) && filters::IsLockpick(name) ? Lock::Lockpick : Lock::Shut;
}

// This player's last lockpick may still be on its way out of the backpack, whose contents are known a few tenths of a second
// late: the next locked chest waits, or two would be opened with one lockpick and the game would refuse the second aloud.
constexpr ULONGLONG kLockpickTurnMs = 1500;
bool LockpickInUse(uint32_t player, ULONGLONG now)
{
    std::lock_guard<std::mutex> lock(g_openingLock);
    for (const Opening& o : g_openings)
        if (o.lockpick && o.player == player && now - o.at < kLockpickTurnMs) return true;
    return false;
}

// One step with a chest that offers to be opened. False: the game's event queue is full.
bool LootChest(uint64_t* ctx, uint32_t chest, const uint8_t* offer, uint32_t player, const std::shared_ptr<const Judge>& judge)
{
    auto* world = reinterpret_cast<void*>(ctx[0]);
    const uint32_t nextOffer = U32(offer + A.offerId), accepted = U32(offer + A.offerAccepted);
    const uint32_t acceptedBy = U32(offer + A.offerAcceptedBy);
    const bool filled = Component(ctx, chest, Id("keen::ecs::RandomLootLock")) != nullptr;
    Stacks stacks;
    ReadStacks(ctx, chest, stacks);
    const uint16_t stateType = TypeIndex(ctx, Id("keen::ecs::ItemState"));
    auto takes = [&](int k) { return stacks.id[k] && judge->Takes(stacks.id[k], PieceOf(world, stateType, stacks.id[k], stacks.piece[k])); };
    const ULONGLONG now = GetTickCount64();
    Opening mine{};
    {
        std::lock_guard<std::mutex> lock(g_openingLock);
        for (Opening& o : g_openings) {
            if (o.world != world || o.chest != chest || (!o.acceptedAt && now - o.at >= kChestAgainMs)) continue;
            if (!o.acceptedAt && accepted == o.offer && acceptedBy == o.player) o.acceptedAt = now;
            if (!o.acceptedAt || accepted == o.offer) mine = o;
            else o = {}; // opened by hand since
        }
    }
    // Opened by hand: whatever kept it shut for auto loot is dealt with, so it goes on from there for whoever opened it. (The
    // game only gives them what is in it.) For anybody else it stays theirs.
    if (accepted && !mine.chest) {
        if (acceptedBy != player) return LogLoot(ctx, "chest left, opened by hand:", chest, 0), true;
        LogLoot(ctx, "chest opened by hand:", chest, 0);
        mine = {world, chest, accepted, player, now, now};
        Remember(mine);
    }
    if (filled || stacks.filled) {
        bool wanted = false;
        for (int k = 0; k < kStacks && !wanted; ++k) wanted = takes(k);
        NoteLeft(ctx, *judge, chest, stacks.id, kStacks);
        const roll::Look look = roll::At(true, wanted, !filled, accepted != 0);
        if (look == roll::Look::Leave && stacks.filled) LogLoot(ctx, "chest left, not wanted or at the limit:", chest, 0);
        if (look != roll::Look::GoOn) return true;
    }
    if (mine.acceptedAt && mine.player != player && now - mine.at < kChestTurnMs) return true;
    const uint32_t bags = judge->bag ? judge->bag->sum : 0;
    uint16_t tries = 0;
    if (!mine.chest || (mine.acceptedAt && mine.player != player)) {
        uint32_t item = 0, amount = 0;
        const Lock kind = filled ? Lock::None : LockKind(ctx, chest, item, amount);
        if (kind == Lock::Shut) return LogLoot(ctx, "chest left, locked:", chest, 0), true;
        if (kind == Lock::Lockpick) {
            if (!judge->InBag(item, amount)) return LogLoot(ctx, "chest left, no lockpick for it:", chest, 0), true;
            if (LockpickInUse(player, now)) return true;
        }
        if (!Due(chest, stacks.sum, bags)) return true;
        LogLoot(ctx, kind == Lock::Lockpick ? "chest open with a lockpick" : "chest open", chest, 0);
        if (!NewEvent(ctx, kAcceptOfferedInteractionEvent, A.accept, player, chest, nextOffer)) return false;
        Remember({world, chest, nextOffer, player, now, 0, kind == Lock::Lockpick});
        return true;
    }
    if (!mine.acceptedAt || mine.player != player || now - mine.acceptedAt < kSearchSettleMs || !stacks.filled) return true;
    if (!Due(chest, stacks.sum, bags, &tries)) return true;
    TakeOnlyWanted(world, chest, judge, stateType);
    if (judge->rules->salvage.on)
        for (int k = 0; k < kStacks; ++k)
            if (takes(k)) salvage::Taking(ctx, judge->account, stacks.id[k], stacks.piece[k]);
    LogLoot(ctx, tries >= kMaxTries ? "chest, last try on" : "chest loot", chest, tries);
    return LootEvent(ctx, player, chest, mine.offer, false); // (what is in it goes to whoever the game let open it)
}

#ifdef AL_DEV
// "/loot salvage test chests": every world chest in the world this process runs, and what would be done with it. Opens none.
std::atomic<bool> g_lookAtChests{false};
int WalkChests(uint64_t* ctx, uint32_t* out, int max)
{
    __try {
        Entities all;
        if (!EntitiesOf(reinterpret_cast<void*>(ctx[0]), all)) return -1;
        const uint16_t node = TypeIndex(ctx, Id("keen::ecs::SceneLootNodeId"));
        int n = 0;
        for (uint64_t slot = 0; slot < all.capacity && n < max; ++slot)
            if (all.Used(slot) && all.records[slot] && ecs::ComponentOf(all.records[slot], node)) out[n++] = all.ids[slot];
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -2;
    }
}
// "/loot salvage test finds": which of all things with a prompt in the host's world are left as a quest's or unique, and what
// the rule for the Hollow Halls says. Takes nothing.
std::atomic<bool> g_lookAtFinds{false};
void LookAtFinds(uint64_t* ctx)
{
    auto pos = reinterpret_cast<int64_t*>(ctx[A.ctxPosition]);
    if (!pos || !g_lookAtFinds.exchange(false)) return;
    static uint8_t entries[16384 * 16];
    QueryList list{entries, 0, 16384, nullptr, 0};
    const float x = pos[0] * 2.3283064e-10f, y = pos[1] * 2.3283064e-10f, z = pos[2] * 2.3283064e-10f;
    if (!WalkOffers(ctx, list, x, y, z, 20000)) return;
    LARGE_INTEGER from, to, frequency;
    QueryPerformanceFrequency(&frequency);
    int quests = 0, finds = 0, halls = 0;
    std::map<std::string, int> kinds;
    QueryPerformanceCounter(&from);
    std::vector<std::pair<uint32_t, bool>> left;
    for (uint64_t i = 0; i < std::min<uint64_t>(list.count, 16384); ++i) {
        uint32_t e;
        memcpy(&e, entries + i * 16, 4);
        const bool quest = QuestMarked(ctx, e);
        quests += quest, halls += InHollowHalls(ctx, e);
        if (quest || IsFind(ctx, e)) left.push_back({e, quest}), finds += !quest;
    }
    QueryPerformanceCounter(&to);
    for (const auto& [e, quest] : left) {
        char name[160] = "?";
        TemplateName(ctx, e, name, sizeof(name));
        const auto* offer = static_cast<const uint8_t*>(Component(ctx, e, kInteractionRuntime));
        ++kinds[std::string(quest ? "quest  " : "unique ") + (offer && Offered(offer) ? "offered " : "off     ") + (WorldChest(ctx, e) ? "chest " : "      ") + name];
    }
    Log("finds: %llu things with a prompt: %d a quest's, %d unique, %d in the Hollow Halls; looked at in %.0f us", static_cast<unsigned long long>(list.count), quests, finds, halls,
        (to.QuadPart - from.QuadPart) * 1e6 / frequency.QuadPart);
    for (const auto& [line, n] : kinds) Log("finds: %3d x %s", n, line.c_str());
}
// "/loot salvage test reach": how far out the host has things to loot, and what one search costs at each radius. Takes nothing.
std::atomic<bool> g_lookAtReach{false};
void LookAtReach(uint64_t* ctx)
{
    auto pos = reinterpret_cast<int64_t*>(ctx[A.ctxPosition]);
    if (!pos || !g_lookAtReach.exchange(false)) return;
    const float x = pos[0] * 2.3283064e-10f, y = pos[1] * 2.3283064e-10f, z = pos[2] * 2.3283064e-10f;
    static uint8_t entries[16384 * 16];
    LARGE_INTEGER from, to, frequency;
    QueryPerformanceFrequency(&frequency);
    auto us = [&] { return (to.QuadPart - from.QuadPart) * 1e6 / frequency.QuadPart; };
    for (const float r : {5.f, 10.f, 20.f, 30.f, 50.f, 75.f, 100.f, 150.f, 200.f, 300.f, 500.f, 2000.f}) {
        alignas(16) float box[8] = {x - r, y - r, z - r, 0, x + r, y + r, z + r, 0};
        std::string line;
        uint64_t offers = 0;
        for (const auto& [what, type] : {std::pair{"loose", uint32_t(A.pickupType)}, std::pair{"corpses", g_queryA}, std::pair{"offers", kInteractionRuntime}}) {
            QueryList list{entries, 0, 16384, nullptr, 0};
            QueryPerformanceCounter(&from);
            g_spatialQuery(reinterpret_cast<void*>(ctx[0]), &list, reinterpret_cast<void*>(ctx[A.ctxIndex]), box, type, 0);
            QueryPerformanceCounter(&to);
            offers = list.count;
            float most = 0;
            uint64_t within = 0;
            for (uint64_t i = 0; i < std::min<uint64_t>(list.count, 16384); ++i) {
                float d2;
                memcpy(&d2, entries + i * 16 + 4, 4);
                most = std::max(most, d2), within += d2 <= r * r;
            }
            char part[128];
            snprintf(part, sizeof(part), "%s %llu (%llu within, farthest %.0f m) in %.0f us, ", what, static_cast<unsigned long long>(list.count), static_cast<unsigned long long>(within), sqrtf(most), us());
            line += part;
        }
        std::vector<uint32_t> found; // by the search for offers, which was the last one
        for (uint64_t i = 0; i < 16384; ++i) {
            uint32_t e;
            memcpy(&e, entries + i * 16, 4);
            if (i < offers) found.push_back(e);
        }
        std::sort(found.begin(), found.end());
        QueryList list{entries, 0, 16384, nullptr, 0};
        QueryPerformanceCounter(&from);
        const bool ok = WalkOffers(ctx, list, x, y, z, r);
        QueryPerformanceCounter(&to);
        int missed = 0;
        for (uint64_t i = 0; i < list.count; ++i) {
            uint32_t e;
            memcpy(&e, entries + i * 16, 4);
            if (std::binary_search(found.begin(), found.end(), e)) continue;
            char name[160] = "?";
            TemplateName(ctx, e, name, sizeof(name));
            if (++missed <= 12) Log("reach: e%u %s is not in the search", e, name);
        }
        float far2 = 0;
        for (uint64_t i = 0; i < list.count; ++i) {
            float d2;
            memcpy(&d2, entries + i * 16 + 4, 4);
            far2 = std::max(far2, d2);
        }
        Log("reach %4.0f m: %swalk %llu in %.0f us%s, farthest %.0f m, %d of them not in the search", r, line.c_str(), static_cast<unsigned long long>(list.count), us(), ok ? "" : " (faulted)", sqrtf(far2), missed);
    }
}

// The ray to a thing from eight places 3 m around it: going through the thing itself, and stopping at it.
void SeenFromAround(uint64_t* ctx, uint32_t player, uint32_t e, const char* name)
{
    const int64_t* at = PlaceOf(ctx, e);
    if (!at) return;
    constexpr float kUnit = 2.3283064e-10f;
    const float x = at[0] * kUnit, y = at[1] * kUnit, z = at[2] * kUnit;
    char through[40] = "", stop[40] = "", lid[40] = "";
    for (int i = 0; i < 8; ++i) {
        const float a = i * 0.785398f, from[4] = {x + 3 * cosf(a), y + 1.6f, z + 3 * sinf(a), 0}, to[4] = {x, y + kSightAbove[0], z, 0}, top[4] = {x, y + kSightAbove[1], z, 0};
        snprintf(through + strlen(through), 5, " %d", SightRay(ctx, from, to, e, player));
        snprintf(stop + strlen(stop), 5, " %d", SightRay(ctx, from, to, 0, player));
        snprintf(lid + strlen(lid), 5, " %d", SightRay(ctx, from, top, e, player));
    }
    Log("around: e%u at %.1f %.1f %.1f: through it%s, stopping at it%s, lid%s | %s", e, x, y, z, through, stop, lid, name);
}
// The same for everything with a prompt within 40 m, a base's own chests too, and from the player's eyes.
void LookAround(uint64_t* ctx)
{
    auto pos = reinterpret_cast<const int64_t*>(ctx[A.ctxPosition]);
    if (!pos || !A.sight) return;
    static uint8_t entries[4096 * 16];
    QueryList list{entries, 0, 4096, nullptr, 0};
    if (!WalkOffers(ctx, list, pos[0] * 2.3283064e-10f, pos[1] * 2.3283064e-10f, pos[2] * 2.3283064e-10f, 40)) return;
    uint32_t player = 0;
    g_entityIdOf(reinterpret_cast<void*>(ctx[0]), &player);
    for (uint64_t i = 0; i < std::min<uint64_t>(list.count, 4096); ++i) {
        uint32_t e = 0;
        memcpy(&e, entries + i * 16, 4);
        char name[160] = "?";
        TemplateName(ctx, e, name, sizeof(name));
        const int64_t* at = e ? PlaceOf(ctx, e) : nullptr;
        if (!at || !Component(ctx, e, Id("keen::ecs::Inventory"))) continue;
        SeenFromAround(ctx, player, e, name);
        Log("eyes: e%u at %.2f %.2f %.2f: middle %d, lid %d, foot %d", e, at[0] * 2.3283064e-10f, at[1] * 2.3283064e-10f, at[2] * 2.3283064e-10f, SightTo(ctx, player, e, kSightAbove[0]), SightTo(ctx, player, e, kSightAbove[1]), SightTo(ctx, player, e, kSightAbove[2]));
    }
}

void LookAtChests(uint64_t* ctx)
{
    if (!g_lookAtChests.exchange(false)) return;
    LookAround(ctx);
    CheckSizes(ctx);
    static uint32_t found[8192];
    const int n = WalkChests(ctx, found, 8192);
    auto me = reinterpret_cast<const int64_t*>(ctx[A.ctxPosition]);
    std::map<std::string, int> seen;
    int chests = 0;
    for (int i = 0; i < n; ++i) {
        const uint32_t e = found[i];
        char name[160] = "?", line[700];
        TemplateName(ctx, e, name, sizeof(name));
        auto offer = Component(ctx, e, kInteractionRuntime);
        const bool chest = WorldChest(ctx, e);
        chests += chest;
        const uint8_t* record = WorldRecord(ctx, e);
        auto has = [&](const char* type) {
            const uint16_t t = TypeIndex(ctx, Id((std::string("keen::ecs::") + type).c_str()));
            return std::string(ecs::ComponentOf(const_cast<uint8_t*>(record), t) ? "e" : "") + (ecs::TemplatePart(const_cast<uint8_t*>(record), t) ? "t" : "");
        };
        const uint8_t* lock = LockOf(ctx, e);
        const uint8_t* used = Component(ctx, e, Id("keen::ecs::DynamicInteractionLock"));
        Stacks stacks;
        ReadStacks(ctx, e, stacks);
        float distance = -1;
        const uint8_t* t = Component(ctx, e, kStaticTransform);
        if (!t) t = Component(ctx, e, kCurrentTransform);
        if (t && me) {
            auto p = reinterpret_cast<const int64_t*>(t);
            const float dx = (p[0] - me[0]) * 2.3283064e-10f, dy = (p[1] - me[1]) * 2.3283064e-10f, dz = (p[2] - me[2]) * 2.3283064e-10f;
            distance = sqrtf(dx * dx + dy * dy + dz * dz);
        }
        const uint32_t accepted = offer ? U32(offer + A.offerAccepted) : 0, next = offer ? U32(offer + A.offerId) : 0;
        const bool filled = Component(ctx, e, Id("keen::ecs::RandomLootLock")) != nullptr;
        uint32_t item = 0, amount = 0;
        const Lock kind = LockKind(ctx, e, item, amount);
        const char* what = !chest ? "not a chest" : !offer || !Offered(offer) ? "not offered" : accepted ? "opened by hand" : filled ? "opened earlier" :
                           kind == Lock::Shut ? "LOCKED" : kind == Lock::Lockpick ? "LOCKPICK" : "OPEN IT";
        snprintf(line, sizeof(line), "%-14s | %s | loot %s lock %s used %s inv %s destroy %s | item %08x flags %d%d%d%d used %d | next %u accepted %u stacks %d", what, name,
                 has("RandomLoot").c_str(), has("InteractionLock").c_str(), has("DynamicInteractionLock").c_str(), has("Inventory").c_str(), has("DestroyOnLoot").c_str(),
                 lock ? *reinterpret_cast<const uint32_t*>(lock + A.lockItem) : 0, lock ? lock[A.lockWater] : 0, lock ? lock[A.lockToggle] : 0, lock ? lock[A.lockBuff] : 0,
                 lock ? lock[A.lockDaytime] : 0, used ? used[A.lockUsed] : -1, next, accepted, stacks.filled);
        if (distance >= 0 && chest) {
            auto p = reinterpret_cast<const int64_t*>(t);
            Log("chests: %.1f m at %.1f %.1f %.1f: e%u %s", distance, p[0] * 2.3283064e-10f, p[1] * 2.3283064e-10f, p[2] * 2.3283064e-10f, e, line);
            uint32_t player = 0;
            g_entityIdOf(reinterpret_cast<void*>(ctx[0]), &player);
            if (A.sight) SeenFromAround(ctx, player, e, name);
            if (A.sight && distance < 80) Log("chests: e%u in sight: middle %d, lid %d, foot %d, over it %d", e, SightTo(ctx, player, e, 0.7f), SightTo(ctx, player, e, 1.1f), SightTo(ctx, player, e, 0.3f), SightTo(ctx, player, e, 1.8f));
        }
        if (chest) ++seen[line];
    }
    Log("chests: %d things with a loot node, %d chests, %zu kinds", n, chests, seen.size());
    for (auto& [line, k] : seen) Log("chests: %3d x %s", k, line.c_str());
}
#endif

// Two steps, as pressing E: accept the offer (the game then stores the accepted id
// and opens the next one), and loot with the id the game accepted. Both in one tick,
// the loot carried an id not yet accepted and was rejected. Accepted offers are checked every
// tick, so the loot follows on the tick after the game accepts. False: no more events now.
bool LootAccepted(uint64_t* ctx, uint32_t player)
{
    Accepted waiting[64];
    for(int n=AcceptedFor(player,waiting,64),k=0;k<n;++k){
        uint32_t target=waiting[k].target;
        auto offer=Component(ctx,target,kInteractionRuntime);
        if(!offer || U32(offer+A.offerAccepted)!=waiting[k].offer)continue;
        if(AlreadyTaken(ctx,target)){ForgetAccepted(target);continue;}
        // What the scene hides in it (a quest's item, a collectible) is only put there once the offer is accepted, as with
        // corpses: looted at once, it would still be empty, and the quest's step would not count.
        if(GetTickCount64()-waiting[k].at<kSearchSettleMs && Component(ctx,target,Id("keen::ecs::RandomLoot")))continue;
        if(BreaksOpen(ctx,target)){
            // As the player's own Harvest of it does (interaction_toggle_new 2ab2d0 answers it, once per event).
            if(!NewEvent(ctx,kToggleInteractionEvent,A.toggle,player,target,waiting[k].offer))return false;
            LogLoot(ctx,"break open",target,0);
            uint8_t nest[16];
            if(TemplateGuid(ctx,target,nest))RememberBroken(player,Gather(nest),PlaceOf(ctx,target));
            ForgetAccepted(target);
            continue;
        }
        if(!LootEvent(ctx,player,target,waiting[k].offer,false))return false;
        LogLoot(ctx,"harvest",target,0);
        ForgetAccepted(target);
    }
    return true;
}

// Everything with a prompt within r meters of a place, as rows of entity and squared distance. False: the search faulted.
bool OffersAround(uint64_t* ctx, QueryList& list, float x, float y, float z, float r, ULONGLONG now)
{
    alignas(16) float box[8]={x-r,y-r,z-r,0,x+r,y+r,z+r,0};
    g_spatialQuery(reinterpret_cast<void*>(ctx[0]),&list,reinterpret_cast<void*>(ctx[A.ctxIndex]),box,kInteractionRuntime,0);
    if(BackupWalk(ctx,list,x,y,z,r,now))return true;
    g_harvestFaulted=true;
    Log("arealoot: harvest scan faulted, harvestables and chests switched off");
    return false;
}

// A plant that may be harvested: asks the game for it if the player's list and limits want it.
enum class Asked { Unwanted, Waiting, Now, Failed };
Asked AskForPlant(uint64_t* ctx, const Judge& judge, uint32_t player, uint32_t target, const uint8_t* offer, const uint8_t* guid, float distanceSquared)
{
    // A mushroom is a loose item with a Pick prompt: the item itself, not a yield.
    const uint32_t loose=LooseItem(ctx,target);
    if(!(loose?judge.Takes(loose,LoosePiece(ctx,target,loose)):YieldWanted(guid,judge)) || AlreadyTaken(ctx,target))return Asked::Unwanted;
    if(!judge.how.on[filters::kFinds] && IsFind(ctx,target)){
        NoteTemplate(guid,target,sqrtf(distanceSquared),"quest or unique find, left to the player");
        return Asked::Unwanted;
    }
    if(AcceptedByUs(target) || !Due(target,0,judge.bag?judge.bag->sum:0))return Asked::Waiting;
    const uint32_t offerId=U32(offer+A.offerId);
    // Accepted by the player: the loot is only handed over to whoever accepted (the offer remembers who).
    if(!NewEvent(ctx,kAcceptOfferedInteractionEvent,A.accept,player,target,offerId))return Asked::Failed;
    RememberAccepted(target,offerId,player);
    return Asked::Now;
}

// What gives something when used: plants to gather, chests to open.
void LootInteractions(uint64_t* ctx, const std::shared_ptr<const Judge>& judged) {
    const Judge& judge = *judged;
    const bool harvest = judge.how.on[filters::kHarvestables];
    const bool chests = judge.how.on[filters::kChests] && A.chests && (!judge.rules || filters::WantsAnything(*judge.rules)); // none opened for nothing
    if ((!harvest && !chests) || g_harvestFaulted.load()) return;
    auto world = reinterpret_cast<void*>(ctx[0]);
    auto pos = reinterpret_cast<int64_t*>(ctx[A.ctxPosition]);
    auto writer = reinterpret_cast<uint8_t*>(ctx[A.ctxWriter]);
    if (!world || !pos || !writer) return;
    uint32_t player=0; g_entityIdOf(world,&player);
    if (!player || player>=1024 || !ServerWorld(ctx)) return;
    if(!LootAccepted(ctx,player))return;
    if(InAction(ctx,player))return; // held until the action (a swing) ends
    // One scan for new offers per player per 250ms, including across the host's prediction passes.
    static thread_local ULONGLONG next[1024]{};
    auto now=GetTickCount64(); if(now<next[player])return; next[player]=now+250;
    const float r=judge.how.Meters();
    static thread_local uint8_t entries[2048*16];
    QueryList list{entries,0,2048,nullptr,0};
    if(!OffersAround(ctx,list,pos[0]*2.3283064e-10f,pos[1]*2.3283064e-10f,pos[2]*2.3283064e-10f,r,now))return;
    unsigned sent=0;
    for(uint64_t i=0;i<list.count && i<list.capacity && sent<16;++i){
        auto row=entries+i*16;
        uint32_t target;float distanceSquared;memcpy(&target,row,4);memcpy(&distanceSquared,row+4,4);
        if(!target || target==player)continue;
        auto offer=Component(ctx,target,kInteractionRuntime);
        if(!(distanceSquared<=r*r) || !offer || !Offered(offer) || InBaseLeftAlone(ctx,judge,target))continue;
        if(chests && WorldChest(ctx,target)){
            if(!judge.how.on[filters::kHalls] && InHollowHalls(ctx,target))continue;
            if(judge.how.on[filters::kSight] && A.sight && !U32(offer+A.offerAccepted) && !InSight(ctx,player,target)){ // (whoever opened it by hand saw it)
                if(LootIsNews(target|0x80000000u,0,false))Log("loot: chest left, not in sight: e%u, %.1f m away",target,sqrtf(distanceSquared));
                continue;
            }
            if(const left::Find find=judge.how.on[filters::kFinds]?left::Find::None:FindAt(ctx,target);find!=left::Find::None){
                LogLoot(ctx,"chest left to the player, quest or unique find:",target,0);
                NoteChest(ctx,judge,target,offer,find);
                continue;
            }
            if(!LootChest(ctx,target,offer,player,judged))return;
            continue;
        }
        if(!harvest)continue;
        const uint32_t verb=VerbOf(offer);
        // From here on only harvestables: no other container is ever opened.
        if(!ToHarvest(verb)){
            NoteVerb(verb,target,sqrtf(distanceSquared));
            uint8_t other[16];
            if(TemplateGuid(ctx,target,other)){
                char what[96];
                snprintf(what,sizeof(what),"offers verb %08x, not gathered",verb);
                NoteTemplate(other,target,sqrtf(distanceSquared),what);
            }
            continue;
        }
        uint8_t guid[16];
        if(!TemplateGuid(ctx,target,guid))continue;
        // Seedlings and young plants offer Harvest too, and it pulls them up: only a plant at its last stage is
        // taken. Anything that isn't a stage of a plant grows wild, or is a planted tree's fruit (which refills).
        char what[260];
        const Growth growth=GrowthOf(ctx,target,guid,what,sizeof(what));
        if(growth!=Growth::Growing && verb==kTearOutVerb && !DriedUp(guid)){
            NoteTemplate(guid,target,sqrtf(distanceSquared),"offers Tear out but is no dried-up plant: left alone");
            continue;
        }
        NoteTemplate(guid,target,sqrtf(distanceSquared),what,static_cast<uint8_t>(growth));
        if(growth==Growth::Growing)continue;
        const Asked asked=AskForPlant(ctx,judge,player,target,offer,guid,distanceSquared);
        if(asked==Asked::Failed)return;
        sent+=asked==Asked::Now;
    }
}

// --- harvest similar ---------------------------------------------------------------------------
//
// Inside bases Auto Loot is off, but for one thing: what the player harvests there by hand, it harvests all of (similar_rule.h).
struct Hand { // what a player's own hands do in bases
    const void* world = nullptr;
    ULONGLONG at = 0; // of the last look
    similar::Watch seen;
    std::vector<similar::Request> requests;
};
std::mutex g_handLock;
std::map<uint32_t, Hand> g_hands; // by player entity

#ifdef AL_DEV
std::atomic<bool> g_testWild{false}; // "/loot salvage test wild on": wild animals count as tame
#endif

// A tame animal with something to collect: only then does it offer Collect, else petting. It fills up again as a fruit tree does;
// a wild one never does. The game offers it within 32 m of a player, whatever the radius.
bool TameAnimal(uint64_t* ctx, uint32_t entity)
{
#ifdef AL_DEV
    if (g_testWild.load()) return Component(ctx, entity, Id("keen::ecs::DynamicInteractionLootRefill")) && Component(ctx, entity, Id("keen::ecs::Animal"));
#endif
    return Component(ctx, entity, Id("keen::ecs::IsTame")) && Component(ctx, entity, Id("keen::ecs::DynamicInteractionLootRefill"));
}

// What plant it is, or what animal. False: none, or a plant that still grows. Beehives, growths in the Shroud, bait and the many
// other things to collect are no plants.
bool PlantAt(uint64_t* ctx, uint32_t entity, uint32_t verb, similar::Kind& k)
{
    if (!ToHarvest(verb) || !TemplateGuid(ctx, entity, k.guid)) return false;
    char what[260];
    const Growth growth = GrowthOf(ctx, entity, k.guid, what, sizeof(what));
    if (growth == Growth::Growing) return false;
    k.wild = growth == Growth::Wild;
    k.loose = LooseItem(ctx, entity);
    k.animal = k.wild && verb == kCollectVerb && TameAnimal(ctx, entity);
    if (k.wild && !k.animal && (Component(ctx, entity, Id("keen::ecs::InteractionToggle")) || (verb == kTearOutVerb && !DriedUp(k.guid)) ||
                   (verb == kCollectVerb && (k.loose || !WildOrRipe(k.guid))))) return false;
    if (const GatherTemplate* known = Gather(k.guid)) k.yields = kGatherYields + known->first, k.count = known->yields;
    return true;
}

#ifdef AL_DEV
std::atomic<int> g_testZone{0}; // "/loot salvage test zone <meters>": this far around the bases counts as base, and as within the hands' reach
bool InsideAt(const stock::Bases& bases, const int64_t* at)
{
    if (!at) return false;
    const float p[3] = {at[0] * 2.3283064e-10f, at[1] * 2.3283064e-10f, at[2] * 2.3283064e-10f}, wider = static_cast<float>(g_testZone.load());
    if (!wider) return bases.Inside(p[0], p[1], p[2]);
    return std::any_of(bases.zones.begin(), bases.zones.end(), [&](const stock::Bases::Zone& b) {
        for (int i = 0; i < 3; ++i)
            if (p[i] < b.lo[i] - wider || p[i] > b.hi[i] + wider) return false;
        return true;
    });
}
float WatchReach() { return g_testZone.load() ? static_cast<float>(g_testZone.load()) : similar::kReach; }
#else
bool InsideAt(const stock::Bases& bases, const int64_t* at) { return at && bases.Inside(at[0] * 2.3283064e-10f, at[1] * 2.3283064e-10f, at[2] * 2.3283064e-10f); }
constexpr float WatchReach() { return similar::kReach; }
#endif

// Asks for those like it around the place. How many are still there to be harvested, -1 if that can't be said.
int HarvestLike(uint64_t* ctx, const Judge& judge, const stock::Bases& bases, uint32_t player, const similar::Request& wanted, ULONGLONG now)
{
    static thread_local uint8_t entries[2048 * 16];
    QueryList list{entries, 0, 2048, nullptr, 0};
    float r = judge.how.Meters();
#ifdef AL_DEV
    if (g_testFar.load()) r = static_cast<float>(g_testFar.load());
#endif
    if (!OffersAround(ctx, list, wanted.at[0], wanted.at[1], wanted.at[2], r, now)) return -1;
    int there = 0, sent = 0;
    for (uint64_t i = 0; i < list.count && i < list.capacity && sent < 16; ++i) {
        uint32_t target;
        memcpy(&target, entries + i * 16, 4);
        const uint8_t* offer = target && target != player ? Component(ctx, target, kInteractionRuntime) : nullptr;
        const int64_t* at = offer && Offered(offer) ? PlaceOf(ctx, target) : nullptr;
        if (!at || !InsideAt(bases, at)) continue;
        float distanceSquared = 0;
        for (int k = 0; k < 3; ++k) {
            const float d = at[k] * 2.3283064e-10f - wanted.at[k];
            distanceSquared += d * d;
        }
        similar::Kind kind;
        if (distanceSquared > r * r || !PlantAt(ctx, target, VerbOf(offer), kind) || !similar::Same(kind, wanted.kind)) continue;
        const Asked asked = AskForPlant(ctx, judge, player, target, offer, kind.guid, distanceSquared);
        if (asked == Asked::Failed) return -1;
        there += asked != Asked::Unwanted;
        sent += asked == Asked::Now;
    }
    return there;
}

void HarvestSimilar(uint64_t* ctx, uint32_t player, uint64_t account, bool busy)
{
    const auto* pos = reinterpret_cast<const int64_t*>(ctx[A.ctxPosition]);
    const auto bases = stock::AllBases();
    if (!ctx[0] || !ctx[A.ctxWriter] || !pos || !bases || !player || player >= 1024 || !ServerWorld(ctx) || g_harvestFaulted.load()) return;
    const float me[3] = {pos[0] * 2.3283064e-10f, pos[1] * 2.3283064e-10f, pos[2] * 2.3283064e-10f};
    const ULONGLONG now = GetTickCount64();
    std::lock_guard<std::mutex> lock(g_handLock);
    std::erase_if(g_hands, [&](const auto& h) { return now - h.second.at > 5000; }); // (who left, or left the world)
    Hand& hand = g_hands[player];
    if (hand.world != reinterpret_cast<const void*>(ctx[0])) hand = Hand{};
    if (now - hand.at > 1000) hand.seen.Forget(); // it was off meanwhile
    hand.world = reinterpret_cast<const void*>(ctx[0]), hand.at = now;

    // Every tick: a mushroom may be gone on the next one.
    if (std::any_of(bases->zones.begin(), bases->zones.end(), [&](const stock::Bases::Zone& b) {
            for (int i = 0; i < 3; ++i)
                if (me[i] < b.lo[i] - similar::kReach || me[i] > b.hi[i] + similar::kReach) return false;
            return !b.abandoned;
        })) {
        const float r = WatchReach();
        alignas(16) float box[8] = {me[0] - r, me[1] - r, me[2] - r, 0, me[0] + r, me[1] + r, me[2] + r, 0};
        static thread_local uint8_t entries[2048 * 16];
        QueryList list{entries, 0, 2048, nullptr, 0};
        g_spatialQuery(reinterpret_cast<void*>(ctx[0]), &list, reinterpret_cast<void*>(ctx[A.ctxIndex]), box, kInteractionRuntime, 0);
        for (uint64_t i = 0; i < list.count && i < list.capacity; ++i) {
            uint32_t target;
            memcpy(&target, entries + i * 16, 4);
            const uint8_t* offer = target ? Component(ctx, target, kInteractionRuntime) : nullptr;
            if (!offer) continue;
            const uint32_t accepted = U32(offer + A.offerAccepted), verb = VerbOf(offer);
            uint32_t before = 0;
            if (!hand.seen.See(target, accepted, verb, before) || U32(offer + A.offerAcceptedBy) != player || OurOffer(target, accepted)) continue;
            similar::Request r1;
            if ((!PlantAt(ctx, target, verb, r1.kind) && !PlantAt(ctx, target, before, r1.kind)) || !InsideAt(*bases, PlaceOf(ctx, target))) continue;
            r1.first = target, r1.asked = now;
            memcpy(r1.at, me, sizeof(r1.at));
            similar::Add(hand.requests, r1);
            LogLoot(ctx, "harvested by hand:", target, 0);
        }
        hand.seen.Done();
    } else {
        hand.seen.Forget();
    }

    for (similar::Request& r : hand.requests) {
        if (r.taken) continue;
        const uint8_t* offer = Component(ctx, r.first, kInteractionRuntime);
        r.taken = similar::Harvested(offer, offer && Offered(offer), AlreadyTaken(ctx, r.first), offer && ToHarvest(VerbOf(offer)) && !Regrows(ctx, r.first));
    }
    if (!LootAccepted(ctx, player) || hand.requests.empty() || busy || InAction(ctx, player)) return;
    static thread_local ULONGLONG next[1024]{};
    if (now < next[player]) return;
    next[player] = now + 250;
    for (size_t i = 0; i < hand.requests.size();) {
        similar::Request& r = hand.requests[i];
        const similar::Step step = similar::Next(r, now);
        if (step == similar::Step::Wait) {
            ++i;
            continue;
        }
        if (step == similar::Step::Work) {
            const auto judge = lists::JudgeFor(ctx, account, player);
            Accepted waiting[1];
            if (HarvestLike(ctx, *judge, *bases, player, r, now) || AcceptedFor(player, waiting, 1)) return;
        }
        hand.requests.erase(hand.requests.begin() + i); // all done, or it took too long
    }
}

// --- barrels, crates and furniture ------------------------------------------------------------
//
// Nothing in the game offers to smash them: only a weapon's hit does, and what then falls out is the work of two of the
// server's systems that read the hits ("destructible" for the object's material, "spawn_random_loot_on_destroy" for its
// loot). They go by the target and the flag of a hit that breaks, so the mod reports such a hit, with nobody behind it: no
// damage, no noise, nobody's weapon wears, no enemy hears of it. The object's own sound and dust come with it, as in the game.
constexpr uint32_t kHitEvent = Id("keen::ecs::HitEvent");
constexpr int kBreakAtOnce = 2;       // a scan: they go one after the other
constexpr int kThings = 256;          // the nearest ones looked at
constexpr float kBeyond = 3.0f;       // meters: what stands at the edge of the radius may carry something beyond it
std::atomic<bool> g_breakFaulted{false};

const Breakable* BreakableOf(const uint8_t* guid)
{
    auto end = std::end(kBreakables);
    auto at = std::lower_bound(std::begin(kBreakables), end, guid, [](const Breakable& b, const uint8_t* g) { return memcmp(b.guid, g, 16) < 0; });
    return at != end && memcmp(at->guid, guid, 16) == 0 ? at : nullptr;
}

struct Spot { // where a thing stands
    float at[3], turn[4], scale[3];
};
bool SpotOf(uint64_t* ctx, uint32_t entity, Spot& s)
{
    const uint8_t* t = Component(ctx, entity, kCurrentTransform);
    if (!t) return false;
    int64_t p[3];
    memcpy(p, t, sizeof(p)), memcpy(s.turn, t + A.turn, sizeof(s.turn)), memcpy(s.scale, t + A.scale, sizeof(s.scale));
    for (int i = 0; i < 3; ++i) s.at[i] = p[i] * 2.3283064e-10f;
    return true;
}

// It stands there as the game made it, and can be broken: none of what makes the game's own system pass over it.
bool Breaks(uint64_t* ctx, uint32_t entity)
{
    const uint8_t* record = WorldRecord(ctx, entity);
    if (!record || !ecs::TemplatePart(record, TypeIndex(ctx, Id("keen::ecs::Destructible")))) return false;
    for (const uint32_t never : {Id("keen::ecs::DisableDestructible"), Id("keen::ecs::DynamicDissolve"), Id("keen::ecs::DynamicMiningNode"), kInteractionRuntime, kActor})
        if (Component(ctx, entity, never)) return false;
    return !QuestMarked(ctx, entity); // (none is today; a quest of tomorrow's may want one whole)
}

bool BreakEvent(uint64_t* ctx, uint32_t entity, const Breakable& kind, const breaking::Box& box, const float* me)
{
    const uint8_t* place = Component(ctx, entity, kCurrentTransform);
    if (!place) return true;
    uint8_t* e = EmptyEvent(ctx, kHitEvent, A.hit.size);
    if (!e) return false;
    float middle[3], away[3], length = 0;
    for (int i = 0; i < 3; ++i) {
        middle[i] = (box.lo[i] + box.hi[i]) / 2;
        away[i] = i == 1 ? 0 : middle[i] - me[i]; // it falls apart away from the player
        length += away[i] * away[i];
    }
    length = sqrtf(length);
    for (float& a : away) a = length > 0.01f ? a / length : 0;
    memcpy(e + A.hit.transform, place, A.transformSize);
    memcpy(e + A.hit.volumeLo, box.lo, sizeof(box.lo));
    memcpy(e + A.hit.volumeHi, box.hi, sizeof(box.hi));
    memcpy(e + A.hit.position, middle, sizeof(middle));
    memcpy(e + A.hit.direction, away, sizeof(away));
    memcpy(e + A.hit.material, &kind.sound, 4);
    memcpy(e + A.hit.target, &entity, 4);
    memcpy(e + A.hit.rootTarget, &entity, 4);
    memcpy(e + A.hit.flags, &A.hit.breaks, 4);
    e[A.hit.hasVolume] = 1;
    return true;
}

struct Smash { // what a look around found
    breaking::Thing thing[kThings];
    const Breakable* kind[kThings];
    uint32_t entity[kThings];
    float distance[kThings];
    int n = 0;
    bool all = false; // (dev) also those that give nothing wanted
};

void LookForThings(uint64_t* ctx, const Judge& judge, const float* me, float r, Smash& s)
{
    static thread_local uint8_t rows[8192][16];
    static thread_local float offers[2048 * 3];
    s.n = 0;
    bool any = false;
    for (int i = 0, n = Around(ctx, me, r + kBeyond, kOnSurface, rows); i < n && s.n < kThings; ++i) {
        const uint32_t entity = EntityIn(rows[i]);
        uint8_t guid[16];
        const Breakable* kind = TemplateGuid(ctx, entity, guid) ? BreakableOf(guid) : nullptr;
        Spot spot;
        if (!kind || !SpotOf(ctx, entity, spot) || !Breaks(ctx, entity)) continue;
        breaking::Thing& t = s.thing[s.n];
        t.box = breaking::Stands(kind->lo, kind->hi, spot.at, spot.turn, spot.scale);
        memcpy(t.at, spot.at, sizeof(t.at));
        t.wanted = kind->luck || (kind->material && judge.Takes(kind->material));
        float d2;
        memcpy(&d2, rows[i] + 4, 4);
        s.kind[s.n] = kind, s.entity[s.n] = entity, s.distance[s.n] = sqrtf(d2);
        any |= t.wanted && s.distance[s.n] <= r;
        ++s.n;
    }
    if (!any && !s.all) {
        s.n = 0;
        return;
    }
    int count = 0;
    for (int i = 0, n = Around(ctx, me, r + 2 * kBeyond, kInteractionRuntime, rows); i < n && count < 2048; ++i) {
        Spot spot;
        if (SpotOf(ctx, EntityIn(rows[i]), spot)) memcpy(offers + 3 * count++, spot.at, sizeof(spot.at));
    }
    breaking::Settle(s.thing, s.n, offers, count);
}

#ifdef AL_DEV
std::atomic<bool> g_smashAny{false}; // "smashany": also what gives nothing wanted
std::atomic<int> g_smashFar{0}; // "/loot salvage test smashfar 2": the two nearest things, up to 250 m away, all else as usual
#endif
void BreakThings(uint64_t* ctx, const Judge& judge)
{
#ifdef AL_DEV
    const bool test = g_smashFar.load() > 0;
#else
    constexpr bool test = false;
#endif
    if ((!judge.how.on[filters::kBreak] && !test) || !A.breaking || g_breakFaulted.load() || (judge.rules && !filters::WantsAnything(*judge.rules))) return;
    auto* world = reinterpret_cast<void*>(ctx[0]);
    auto pos = reinterpret_cast<const int64_t*>(ctx[A.ctxPosition]);
    if (!world || !pos || !ctx[A.ctxWriter]) return;
    uint32_t player = 0;
    g_entityIdOf(world, &player);
    if (!player || player >= 1024 || InAction(ctx, player)) return;
    static thread_local ULONGLONG next[1024]{};
    const ULONGLONG now = GetTickCount64();
    if (now < next[player]) return;
    next[player] = now + 500;
    if (!ServerWorld(ctx)) return; // (the game's search doesn't ask whether it knows the kind)
    const uint32_t bags = judge.bag ? judge.bag->sum : 0;
    {
        std::lock_guard<std::mutex> lock(g_brokenLock);
        if (Full* f = FullOf(player); f && f->player) {
            if (f->bags == bags) return;
            *f = {};
        }
    }
    const stock::Keep keep = stock::KeepOut(world);
    if (!keep.known) return;
    const float me[3] = {pos[0] * 2.3283064e-10f, pos[1] * 2.3283064e-10f, pos[2] * 2.3283064e-10f}, r = test ? 250 : judge.how.Meters();
    static thread_local Smash s;
#ifdef AL_DEV
    s.all = test && g_smashAny.load();
#endif
    LookForThings(ctx, judge, me, r, s);
    for (int i = 0, sent = 0; i < s.n && sent < (test ? 1 : kBreakAtOnce); ++i) {
        const breaking::Thing& t = s.thing[i];
#ifdef AL_DEV
        const bool wanted = t.wanted || (test && g_smashAny.load());
#else
        const bool wanted = t.wanted;
#endif
        if (!wanted || t.holds || s.distance[i] > r || keep.Near(t.at, breaking::kFromBase)) continue;
        uint16_t tries = 0;
        if (!Due(s.entity[i], 0, bags, &tries)) continue;
        Broken b{player, nullptr, {(t.box.lo[0] + t.box.hi[0]) / 2, t.box.lo[1], (t.box.lo[2] + t.box.hi[2]) / 2}};
        static thread_local uint8_t rows[std::size(Broken{}.lay)][16];
        b.laying = Around(ctx, b.at, kBrokenReach, A.pickupType, rows);
        for (int k = 0; k < b.laying; ++k) b.lay[k] = EntityIn(rows[k]);
        if (!BreakEvent(ctx, s.entity[i], *s.kind[i], t.box, me)) return;
        b.when = now;
        Remember(b);
        ++sent;
        next[player] = now + 250; // more of them, or what stood under this one
        char name[160] = "?";
        TemplateName(ctx, s.entity[i], name, sizeof(name));
        LogLootLine(ctx, "smash", s.entity[i], tries, name);
#ifdef AL_DEV
        if (test) --g_smashFar;
        Log("smash: e%u %.1f m away at %.1f %.1f %.1f, %d pickups lay there", s.entity[i], s.distance[i], t.at[0], t.at[1], t.at[2], b.laying);
#endif
    }
}

void BreakThingsGuarded(uint64_t* ctx, const Judge& judge)
{
    __try {
        BreakThings(ctx, judge);
    } __except (FaultWhere(GetExceptionInformation())) {
        g_breakFaulted = true;
        Log("arealoot: smashing faulted (0x%08X%s), switched off for this session", GetExceptionCode(), g_faultWhere);
    }
}

#ifdef AL_DEV
// "/loot salvage test smash": what stands around that could be smashed, and what holds it back. Smashes nothing.
// "/loot salvage test steady": how often the game's search misses something that is there, over 600 passes.
std::atomic<int> g_steady{0};
void Steady(uint64_t* ctx)
{
    auto pos = reinterpret_cast<const int64_t*>(ctx[A.ctxPosition]);
    if (!pos || g_steady.load() <= 0) return;
    static uint8_t rows[8192][16];
    static std::map<uint32_t, int> seen[3];
    static int passes = 0, lowest[3], highest[3];
    const uint32_t kinds[3] = {kInteractionRuntime, kOnSurface, A.pickupType};
    const float me[3] = {pos[0] * 2.3283064e-10f, pos[1] * 2.3283064e-10f, pos[2] * 2.3283064e-10f};
    if (!passes) for (int k = 0; k < 3; ++k) seen[k].clear(), lowest[k] = 1 << 30, highest[k] = 0;
    ++passes;
    for (int k = 0; k < 3; ++k) {
        const int n = Around(ctx, me, 95, kinds[k], rows);
        lowest[k] = std::min(lowest[k], n), highest[k] = std::max(highest[k], n);
        for (int i = 0; i < n; ++i) ++seen[k][EntityIn(rows[i])];
    }
    if (--g_steady > 0) return;
    const char* names[3] = {"offers", "standing on something", "loose items"};
    for (int k = 0; k < 3; ++k) {
        int still = 0, moving = 0, shown = 0;
        for (const auto& [e, times] : seen[k]) {
            if (times == passes || !WorldRecord(ctx, e)) continue;
            const bool fixed = Component(ctx, e, kStaticTransform) != nullptr;
            ++(fixed ? still : moving);
            char name[160] = "?";
            TemplateName(ctx, e, name, sizeof(name));
            if (++shown <= 12) Log("steady: %s e%u %s, found %d of %d times%s", names[k], e, name, times, passes, fixed ? ", STANDS STILL" : "");
        }
        Log("steady: %s: %zu in all, %d to %d at a time; missed at some time: %d with a fixed place, %d without", names[k], seen[k].size(), lowest[k], highest[k], still, moving);
    }
    passes = 0;
}

std::atomic<int> g_lookAtThings{0}; // passes to go: a host's two worlds each get theirs
void* g_lookedAt = nullptr;         // the world of the last of them
void LookAtThings(uint64_t* ctx, const Judge& judge)
{
    auto pos = reinterpret_cast<const int64_t*>(ctx[A.ctxPosition]);
    if (!pos || g_lookAtThings.load() <= 0) return;
    --g_lookAtThings;
    if (g_lookedAt == reinterpret_cast<void*>(ctx[0]) && g_lookAtThings.load() < 15) return;
    g_lookedAt = reinterpret_cast<void*>(ctx[0]);
    const float me[3] = {pos[0] * 2.3283064e-10f, pos[1] * 2.3283064e-10f, pos[2] * 2.3283064e-10f};
    static uint8_t rows[16384][16];
    LARGE_INTEGER from, to, frequency;
    QueryPerformanceFrequency(&frequency);
    uint32_t player = 0;
    g_entityIdOf(reinterpret_cast<void*>(ctx[0]), &player);
    Entities all;
    EntitiesOf(reinterpret_cast<void*>(ctx[0]), all);
    Log("smash: world %p, %u entities, player %u, breaking %s", reinterpret_cast<void*>(ctx[0]), all.count, player, A.breaking ? "there" : "off");
    const float reach = 250;
    std::map<uint32_t, int> listed; // the breakable ones by a walk over everything within 50 m
    std::map<std::string, int> kinds;
    for (uint64_t slot = 0; slot < all.capacity; ++slot) {
        if (!all.Used(slot) || !all.records[slot]) continue;
        uint8_t guid[16];
        Spot spot;
        if (!TemplateGuid(ctx, all.ids[slot], guid) || !BreakableOf(guid) || !SpotOf(ctx, all.ids[slot], spot)) continue;
        const float dx = spot.at[0] - me[0], dy = spot.at[1] - me[1], dz = spot.at[2] - me[2];
        if (dx * dx + dy * dy + dz * dz > 50 * 50) continue;
        listed[all.ids[slot]] = 0;
        std::string has;
        for (const char* type : {"DynamicAttachToSurface", "StaticCollider", "StaticTransform", "ServerTarget", "OnDestroy", "DynamicOnDestroy", "RandomLootContainer", "RandomLootOnDestroy", "CurrentTransform", "ClientCollider"})
            if (ecs::ComponentOf(all.records[slot], TypeIndex(ctx, Id((std::string("keen::ecs::") + type).c_str())))) has += std::string(" ") + type;
        ++kinds[has];
    }
    for (const auto& [has, n] : kinds) Log("smash: %d listed things within 50 m have%s", n, has.c_str());
    for (const char* type : {"DynamicAttachToSurface", "StaticCollider", "RandomLootOnDestroy", "InteractionOfferRuntime"}) {
        const uint32_t id = Id((std::string("keen::ecs::") + type).c_str());
        if (TypeIndex(ctx, id) == 0xffff) { Log("smash: %s is not known in this world", type); continue; }
        QueryPerformanceCounter(&from);
        const int n = Around(ctx, me, 50, id, rows);
        QueryPerformanceCounter(&to);
        int hits = 0;
        for (int i = 0; i < n; ++i) {
            hits += listed.count(EntityIn(rows[i])) != 0;
            if (strcmp(type, "RandomLootOnDestroy") || listed.count(EntityIn(rows[i]))) continue;
            char name[160] = "?";
            TemplateName(ctx, EntityIn(rows[i]), name, sizeof(name));
            Log("smash: has random loot when destroyed, not listed: e%u %s", EntityIn(rows[i]), name);
        }
        Log("smash: search by %s: %d in the 50 m box, %d of the %zu listed, %.0f us", type, n, hits, listed.size(), (to.QuadPart - from.QuadPart) * 1e6 / frequency.QuadPart);
    }
    const stock::Keep keep = stock::KeepOut(reinterpret_cast<void*>(ctx[0]));
    Log("smash: bases %s, %zu zones", keep.known ? "known" : "not known yet", keep.zones.size());
    if (!A.breaking || TypeIndex(ctx, kOnSurface) == 0xffff) return;
    for (const auto& [entity, unused] : listed) {
        char name[160] = "?";
        TemplateName(ctx, entity, name, sizeof(name));
        if (!Breaks(ctx, entity)) Log("smash: e%u %s is listed but doesn't break as it is", entity, name);
    }
    static Smash s;
    s.all = true;
    QueryPerformanceCounter(&from);
    LookForThings(ctx, judge, me, reach, s);
    QueryPerformanceCounter(&to);
    Log("smash: looked at %d things in %.0f us", s.n, (to.QuadPart - from.QuadPart) * 1e6 / frequency.QuadPart);
    for (int i = 0; i < s.n; ++i) {
        const breaking::Thing& t = s.thing[i];
        char name[160] = "?";
        TemplateName(ctx, s.entity[i], name, sizeof(name));
        Log("smash: %.1f m e%u %s at %.1f %.1f %.1f, box %.1f %.1f %.1f to %.1f %.1f %.1f: %s", s.distance[i], s.entity[i], name, t.at[0], t.at[1], t.at[2], t.box.lo[0], t.box.lo[1],
            t.box.lo[2], t.box.hi[0], t.box.hi[1], t.box.hi[2], keep.Near(t.at, breaking::kFromBase) ? "IN A BASE" : t.holds ? "carries something" : !t.wanted ? "gives nothing wanted" : "SMASH IT");
    }
}
#endif

// --- per player: who switched auto loot off for themselves -----------------------------------
//
// The host's player slots (its chat receiver gets the object they are in): connection handle first (the chat line's), the
// player's character entity, the account (the chat line's sender id).
constexpr int kPlayerSlotCount = 16;

using ChatReceiveFn = void (*)(void* server);
ChatReceiveFn g_originalReceive = nullptr;
std::atomic<uint8_t*> g_server{nullptr};

void TellNews(uint8_t* server);

void ChatReceiveHook(void* server)
{
    {
        greeneye::Lease lease; // an older generation only calls on
        if (lease)
            g_server = static_cast<uint8_t*>(server);
    }
    g_originalReceive(server);
    greeneye::Lease lease;
    if (lease && (salvage::AnyDone() || g_anyLeft.load() || g_anyWhySaid.load()))
        TellNews(static_cast<uint8_t*>(server));
}

bool SlotOf(const uint8_t* server, int i, uint32_t& handle, uint64_t& account)
{
    __try {
        const uint8_t* slot = server + A.slots + i * A.playerSlotSize;
        handle = *reinterpret_cast<const uint32_t*>(slot);
        account = *reinterpret_cast<const uint64_t*>(slot + A.playerSlotAccount);
        return handle && account;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// What was salvaged and what was left for the players who joined, each to their own game. (This game's own player:
// LocalSalvaged, LocalLeft.)
void TellNews(uint8_t* server)
{
    uint64_t local = 0;
    if (chat::InGame() && !LocalPlayer(local)) return;
    for (int i = 0; i < kPlayerSlotCount; ++i) {
        uint32_t handle;
        uint64_t account;
        if (!SlotOf(server, i, handle, account) || account == local) continue;
        salvage::Done pieces[8];
        for (int n; (n = salvage::TakeDone(account, pieces, 8)) > 0;) {
            const std::string line = salvage::DoneLine(pieces, n);
            if (!chat::Tell(server, handle, account, line.c_str(), line.size()))
                Log("salvage: account %llX could not be told", static_cast<unsigned long long>(account));
        }
        left::Left stays[8];
        for (int n; g_anyLeft.load() && (n = TakeLeft(account, stays, 8)) > 0;) {
            const std::string line = left::Line(stays, n);
            chat::Tell(server, handle, account, line.c_str(), line.size());
        }
        if (std::string line; g_anyWhySaid.load() && TakeWhy(account, line)) chat::Tell(server, handle, account, line.c_str(), line.size());
    }
}

uint64_t AccountOfEntity(uint32_t entity)
{
    uint8_t* server = g_server.load();
    if (!server || !entity)
        return 0;
    __try {
        for (int i = 0; i < kPlayerSlotCount; ++i) {
            uint8_t* slot = server + A.slots + i * A.playerSlotSize;
            if (*reinterpret_cast<uint32_t*>(slot) && *reinterpret_cast<uint32_t*>(slot + A.playerSlotEntity) == entity)
                return *reinterpret_cast<uint64_t*>(slot + A.playerSlotAccount);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return 0;
}

// The game's own record of a player, by entity id: the id, the account at +8, and what they may do on this server
// (keen::PlayerPermissions). Since the 2026-12-01 patch its loot system asks that table itself.
bool PlayerRecord(uint64_t* ctx, uint32_t player, uint64_t& account, uint8_t& may)
{
    __try {
        auto* table = A.permissions ? reinterpret_cast<const uint8_t*>(ctx[A.ctxPlayers]) : nullptr;
        if (!table || !player || player >= 1024) return false;
        const uint8_t* record = table + (player - 1) * A.playerSize;
        if (*reinterpret_cast<const uint32_t*>(record) != player) return false;
        account = *reinterpret_cast<const uint64_t*>(record + 8);
        may = record[A.playerMay];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::mutex g_optOutLock;
std::vector<uint64_t> g_optedOut; // accounts that switched auto loot off for themselves

bool OptedOut(uint64_t account)
{
    if (!account)
        return false;
    std::lock_guard<std::mutex> lock(g_optOutLock);
    for (uint64_t a : g_optedOut)
        if (a == account)
            return true;
    return false;
}

// Players with a game screen open (a station, a chest, the inventory, a menu): their game asks for
// a pause, and nothing is looted for them until it ends. Taking something for them there accepts
// its interaction in place of the station's, which ended the station's and left the game on an
// empty screen without its HUD. A pause lasts kPauseMs unless the game renews it, so a lost "off"
// cannot leave a player without auto loot.
constexpr ULONGLONG kPauseMs = 60000;
struct Pause {
    uint64_t account;
    ULONGLONG until;
};
Pause g_pauses[64];
std::mutex g_pauseLock;

bool Paused(uint64_t account)
{
    if (!account)
        return false;
    std::lock_guard<std::mutex> lock(g_pauseLock);
    const ULONGLONG now = GetTickCount64();
    for (const Pause& p : g_pauses)
        if (p.account == account)
            return now < p.until;
    return false;
}

#ifdef AL_DEV
std::atomic<uint32_t> g_testLeft{0};
std::atomic<int> g_testTaming{0}; // "/loot salvage test taming <meters>": bait and wild animals that far around, once
#endif

// Taming bait is in the player's hand (taming_rule.h). The item states' "equipped" says nothing about it: that is for gear.
bool HoldsBait(uint64_t* ctx, uint32_t player)
{
    static std::atomic<bool> faulted{false};
    if (faulted.load()) return false;
    __try {
        const uint8_t* slots = ComponentOf(WorldRecord(ctx, player), TypeIndex(ctx, Id("keen::ecs::SlotSelection")));
        const taming::Slot at = slots ? taming::InHand(slots[A.barSelected]) : taming::Slot{};
        const uint32_t row = at.row < 0 ? 0 : U32(slots + A.actionBar + at.row * 4);
        const uint8_t* stacks = row ? ComponentOf(ecs::RecordIn(reinterpret_cast<void*>(ctx[0]), row), TypeIndex(ctx, Id("keen::ecs::Inventory"))) : nullptr;
        const uint8_t* stack = stacks ? stacks + at.index * 12 : nullptr; // {item, count, its own data}
        return stack && U32(stack + 4) && itemdb::TamingBait(U32(stack));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        faulted = true;
        Log("taming: reading what a player holds faulted; auto loot goes on whatever they hold in this session");
        return false;
    }
}

// What of a taming is around the player: thrown bait, and wild animals that go for it or were petted before. Both have a prompt.
bool TamingAround(uint64_t* ctx, float r, taming::Around& around)
{
    static std::atomic<bool> faulted{false};
    if (faulted.load()) return false;
    __try {
        const int64_t* me = reinterpret_cast<const int64_t*>(ctx[A.ctxPosition]);
        if (!me) return false;
        const float x = me[0] * 2.3283064e-10f, y = me[1] * 2.3283064e-10f, z = me[2] * 2.3283064e-10f;
        alignas(16) float box[8] = {x - r, y - r, z - r, 0, x + r, y + r, z + r, 0};
        static thread_local uint8_t entries[4096 * 16];
        QueryList list{entries, 0, 4096, nullptr, 0};
        g_spatialQuery(reinterpret_cast<void*>(ctx[0]), &list, reinterpret_cast<void*>(ctx[A.ctxIndex]), box, kInteractionRuntime, 0);
        for (uint64_t i = 0; i < list.count && i < list.capacity; ++i) {
            const uint32_t entity = U32(entries + i * 16);
            float distanceSquared;
            memcpy(&distanceSquared, entries + i * 16 + 4, 4);
            if (!entity || !(distanceSquared <= r * r)) continue;
            const uint8_t* wild = Component(ctx, entity, Id("keen::ecs::DynamicWildlife"));
#ifdef AL_DEV
            if (wild && r != taming::kNear && Component(ctx, entity, Id("keen::ecs::IsTame"))) Log("taming test: e%u %.1f m: tame, state %u, progress %u", entity, sqrtf(distanceSquared), wild[A.wildState], wild[A.wildProgress]);
#endif
            if (wild ? Component(ctx, entity, Id("keen::ecs::IsTame")) != nullptr : !ThrownBait(ctx, entity)) continue;
            const uint8_t state = wild ? wild[A.wildState] : 0;
            taming::Count(around, !wild, wild && (state == A.statePursue || state == A.stateEat), wild ? wild[A.wildProgress] : 0);
#ifdef AL_DEV
            if (r != taming::kNear) Log("taming test: e%u %.1f m: %s, state %u, progress %u", entity, sqrtf(distanceSquared), wild ? "animal" : "bait", state, wild ? wild[A.wildProgress] : 0);
#endif
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        faulted = true;
        Log("taming: looking for animals faulted; auto loot rests only while bait is in the hand");
        return false;
    }
}

bool RestsForTaming(uint64_t* ctx, uint32_t player, uint64_t account)
{
    static taming::Taming players[1024]; // by player entity; each one's pass has its own
    if (!player || player >= std::size(players)) return false;
#ifdef AL_DEV
    if (const int meters = g_testTaming.exchange(0)) {
        taming::Around all;
        Log("taming test: within %d m, %s", meters, TamingAround(ctx, static_cast<float>(meters), all) ? "looked" : "not looked");
        Log("taming test: %d bait, %d animals started, %s", all.bait, all.started, all.eating ? "one goes for it" : "none goes for it");
    }
    static bool rested[1024];
#endif
    bool tell = false;
    const bool rests = players[player].Rests(HoldsBait(ctx, player), GetTickCount64(), [&] {
        taming::Around around;
        return TamingAround(ctx, taming::kNear, around) ? around : taming::Around{};
    }, tell);
#ifdef AL_DEV
    if (rested[player] != rests) Log("taming test: player %u %s", player, rests ? "rests" : "loots again"), rested[player] = rests;
#endif
    if (tell) Note(account, left::kTaming);
    return rests;
}

void SetPaused(uint64_t account, bool on)
{
    if (!account)
        return;
    static uint64_t logged[64];
    bool first = false;
    {
        std::lock_guard<std::mutex> lock(g_pauseLock);
        const ULONGLONG now = GetTickCount64();
        Pause* slot = nullptr;
        for (Pause& p : g_pauses)
            if (p.account == account) {
                slot = &p;
                break;
            }
        for (Pause& p : g_pauses)
            if (!slot && (!p.account || now >= p.until))
                slot = &p;
        if (slot)
            *slot = {account, on ? now + kPauseMs : 0};
        for (uint64_t& a : logged) {
            if (a == account)
                break;
            if (!a) {
                a = account;
                first = true;
                break;
            }
        }
    }
    if (first)
        Log("arealoot: account %llX pauses auto loot while a game screen is open", static_cast<unsigned long long>(account));
}

// First sighting of each player in the system, for the log (checks the slot layout).
void NoteEntity(uint32_t entity, uint64_t account)
{
    static uint32_t seen[32];
    static int count = 0;
    for (int i = 0; i < count; ++i)
        if (seen[i] == entity)
            return;
    if (count < 32)
        seen[count++] = entity;
    Log("arealoot: player entity %u is account %llX%s", entity, static_cast<unsigned long long>(account),
        account ? "" : " (not in the server's slots yet)");
}

std::atomic<uint64_t> g_permTable{0}; // what PlayerRecord reads
std::atomic<uint64_t> g_tables[2];     // both worlds' tables (hosted: server and client prediction)

// When this process last ran the system in a world it runs itself: that world holds the whole
// map (tens of thousands of entities); a joined client runs the system too, over a few dozen.
std::atomic<ULONGLONG> g_lastRun{0};
constexpr uint32_t kHostedWorldEntities = 1000;

bool HostedWorld(uint64_t* ctx)
{
    __try {
        Entities all;
        return EntitiesOf(reinterpret_cast<void*>(ctx[0]), all) && all.count >= kHostedWorldEntities;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool g_extrasFaulted = false; // a fault in the extra looting: none of it runs again this session

// The looting the game's system doesn't do. A fault switches all of it off for the session: the game's own pickup goes
// on. (Until 2026-12-02 only corpses and harvestables went off, so a fault in the interaction or stuck-pickup pass
// repeated every tick: 38 a second on 12-01.)
void Extras(uint64_t* ctx, const std::shared_ptr<const Judge>* judge)
{
    __try {
        LootInteractions(ctx, *judge);
        if ((*judge)->how.on[filters::kCorpses]) LootCorpses(ctx, *judge);
        BreakThingsGuarded(ctx, **judge);
        TakeStuckPickups(ctx, **judge, (*judge)->how.on[filters::kLoose]);
    } __except (FaultWhere(GetExceptionInformation())) {
        g_extrasFaulted = true;
        Log("arealoot: extended looting faulted (0x%08X%s), switched off for this session", GetExceptionCode(), g_faultWhere);
    }
}

#ifdef AL_DEV
// "/loot salvage test similar <meters>": the plants in bases around, by what counts as the same, taking none.
// "/loot salvage test hand <entity>": what pressing E at it does, without a note that it was Auto Loot's.
std::atomic<int> g_lookAtSimilar{0};
// "/loot salvage test open <entity>": the same at a chest, but what is in it stays there.
std::atomic<uint32_t> g_testHand{0};
std::atomic<bool> g_testOpen{false};
// "/loot salvage test regrow <entity>": as hand, but the plant stays there and grows back, as with a mod that makes crops do so.
std::atomic<bool> g_testRegrow{false};
// "/loot salvage test refill": everything that refills in the host's world, as this pass sees it over 100 of them. Takes nothing.
std::atomic<int> g_lookAtRefill{0};
// "/loot salvage test fill <meters>": the next item of all of them that near is due now, not in 10 minutes (wild animals never
// get any: their state pauses it), and the game offers it that far away, not only within 32 m.
std::atomic<int> g_testFill{0};
void FillNow(uint64_t* ctx)
{
    const auto* pos = reinterpret_cast<const int64_t*>(ctx[A.ctxPosition]);
    Entities all;
    if (!pos || !ServerWorld(ctx) || !HostedWorld(ctx) || !EntitiesOf(reinterpret_cast<void*>(ctx[0]), all)) return;
    const float r = static_cast<float>(g_testFill.exchange(0));
    const uint16_t type = TypeIndex(ctx, Id("keen::ecs::DynamicInteractionLootRefill"));
    int n = 0;
    for (uint64_t slot = 0; slot < all.capacity && type != 0xffff; ++slot) {
        if (!all.Used(slot) || !all.records[slot]) continue;
        auto* timer = reinterpret_cast<int64_t*>(ecs::ComponentOf(all.records[slot], type));
        const int64_t* at = timer ? PlaceOf(ctx, all.ids[slot]) : nullptr;
        float d2 = 0;
        for (int k = 0; at && k < 3; ++k) { const float d = (at[k] - pos[k]) * 2.3283064e-10f; d2 += d * d; }
        if (!at || d2 > r * r) continue;
        *timer = 1, ++n;
        auto* range = const_cast<uint8_t*>(Component(ctx, all.ids[slot], Id("keen::ecs::CheckPlayerInRange")));
        if (range) Log("refill test: e%u offered within %u m, now %d", all.ids[slot], *range, static_cast<int>(r)), *range = static_cast<uint8_t>((std::min)(r, 250.0f));
    }
    Log("refill test: %d of them are due now", n);
}
void LookAtRefill(uint64_t* ctx)
{
    struct Row { int passes = 0, offered = 0, own = 0, harvest = 0, filled = 0, both = 0; uint32_t verb = 0, plain = 0; };
    static std::map<uint32_t, Row> rows;
    if (!ServerWorld(ctx)) return;
    if (g_lookAtRefill.load() == 100) rows.clear();
    Entities all;
    if (!EntitiesOf(reinterpret_cast<void*>(ctx[0]), all)) return;
    const uint16_t type = TypeIndex(ctx, Id("keen::ecs::DynamicInteractionLootRefill"));
    for (uint64_t slot = 0; slot < all.capacity && type != 0xffff; ++slot) {
        if (!all.Used(slot) || !all.records[slot] || !ecs::ComponentOf(all.records[slot], type)) continue;
        const uint32_t e = all.ids[slot];
        const uint8_t* offer = Component(ctx, e, kInteractionRuntime);
        if (!offer) continue;
        Row& r = rows[e];
        const uint32_t own = U32(offer + A.offerOwnVerb);
        const bool filled = !Regrows(ctx, e);
        ++r.passes, r.offered += Offered(offer), r.own += own != 0, r.harvest += ToHarvest(VerbOf(offer)), r.filled += filled, r.both += filled && own;
        r.verb = own ? own : r.verb, r.plain = U32(offer + A.offerVerb);
    }
    if (--g_lookAtRefill) return;
    Log("refill test: %zu things that refill", rows.size());
    for (const auto& [e, r] : rows) {
        char name[160] = "?";
        TemplateName(ctx, e, name, sizeof(name));
        const auto* me = reinterpret_cast<const int64_t*>(ctx[A.ctxPosition]);
        const int64_t* at = PlaceOf(ctx, e);
        float d2 = 0;
        for (int k = 0; me && at && k < 3; ++k) { const float d = (at[k] - me[k]) * 2.3283064e-10f; d2 += d * d; }
        const auto* timer = reinterpret_cast<const int64_t*>(Component(ctx, e, Id("keen::ecs::DynamicInteractionLootRefill")));
        char contents[256];
        LootContents(ctx, e, contents, sizeof(contents));
        Log("refill test: e%u %.1f m, tame %d, next in %lld s: %s", e, at ? sqrtf(d2) : -1.0f, Component(ctx, e, Id("keen::ecs::IsTame")) != nullptr, timer ? static_cast<long long>(*timer / 1000000000) : -1, contents);
        char parts[400] = "";
        for (const char* c : {"Actor", "InteractionLootRefill", "InventorySetup", "InteractionOfferRuntime", "PlayerInRange", "InteractionLock", "DisabledInteraction", "Wildlife", "PausedActor", "Pacified", "Taming", "AnimalSaved"}) {
            char id[96];
            snprintf(id, sizeof(id), "keen::ecs::%s", c);
            if (Component(ctx, e, Id(id))) strcat_s(parts, " "), strcat_s(parts, c);
        }
        const uint8_t* actor = Component(ctx, e, Id("keen::ecs::Actor"));
        char hex[200] = "";
        if (actor) snprintf(hex, sizeof(hex), "states %016llx, more %016llx, less %016llx, flag %02x", *reinterpret_cast<const unsigned long long*>(actor + 0xbf8), *reinterpret_cast<const unsigned long long*>(actor + 0xbd0), *reinterpret_cast<const unsigned long long*>(actor + 0xbd8), actor[0x1b1]);
        Log("refill test: e%u has%s; timer %lld; actor %s", e, parts, timer ? static_cast<long long>(*timer) : -1, hex);
        Log("refill test: e%u %s: in %d passes offered %d, filled %d, own prompt %d (both %d), to harvest %d; own %08x, plain %08x", e, name, r.passes, r.offered, r.filled, r.own, r.both, r.harvest, r.verb, r.plain);
    }
}
void LookAtSimilar(uint64_t* ctx)
{
    const auto* pos = reinterpret_cast<const int64_t*>(ctx[A.ctxPosition]);
    const auto bases = stock::AllBases();
    uint32_t player = 0;
    g_entityIdOf(reinterpret_cast<void*>(ctx[0]), &player);
    if (!pos || !bases || !player || !ServerWorld(ctx)) return;
    if (const uint32_t e = g_testHand.load()) {
        static uint32_t offerId = 0;
        static ULONGLONG at = 0;
        const uint8_t* offer = Component(ctx, e, kInteractionRuntime);
        const ULONGLONG now = GetTickCount64();
        if (!offer || (offerId && now - at > 3000)) Log("similar test: e%u %s", e, offer ? "was not accepted" : "is gone"), offerId = 0, g_testHand = 0;
        else if (!offerId) {
            offerId = U32(offer + A.offerId), at = now;
            NewEvent(ctx, kAcceptOfferedInteractionEvent, A.accept, player, e, offerId);
            Log("similar test: player %u presses E at e%u, offer %u", player, e, offerId);
        } else if (U32(offer + A.offerAccepted) == offerId && now - at > 700) { // (the game's own takes as long as the gesture)
            if (g_testRegrow.load()) {
                auto* prompt = const_cast<uint8_t*>(offer);
                *reinterpret_cast<uint32_t*>(prompt + A.offerVerb) = 0xa6de4468, *reinterpret_cast<uint32_t*>(prompt + A.offerOwnVerb) = 0;
            } else if (!g_testOpen.load()) LootEvent(ctx, player, e, offerId, false);
            Log("similar test: accepted by %u, %s", U32(offer + A.offerAcceptedBy), g_testRegrow.load() ? "grows back" : g_testOpen.load() ? "opened" : "looted");
            offerId = 0, g_testHand = 0;
        }
    }
    const int r = g_lookAtSimilar.exchange(0);
    if (!r) return;
    const float me[3] = {pos[0] * 2.3283064e-10f, pos[1] * 2.3283064e-10f, pos[2] * 2.3283064e-10f};
    static uint8_t entries[4096 * 16];
    QueryList list{entries, 0, 4096, nullptr, 0};
    const auto start = std::chrono::steady_clock::now();
    if (!WalkOffers(ctx, list, me[0], me[1], me[2], static_cast<float>(r))) return Log("similar test: the walk faulted");
    struct Group { similar::Kind kind; std::string name, ids; int n = 0; };
    std::vector<Group> groups;
    int inBases = 0, plants = 0;
    for (uint64_t i = 0; i < list.count; ++i) {
        uint32_t e;
        float d2;
        memcpy(&e, entries + i * 16, 4), memcpy(&d2, entries + i * 16 + 4, 4);
        const uint8_t* offer = Component(ctx, e, kInteractionRuntime);
        if (!offer || !Offered(offer) || !InsideAt(*bases, PlaceOf(ctx, e))) continue;
        ++inBases;
        similar::Kind kind;
        if (!PlantAt(ctx, e, VerbOf(offer), kind)) continue;
        ++plants;
        auto g = std::find_if(groups.begin(), groups.end(), [&](const Group& x) { return similar::Same(x.kind, kind); });
        if (g == groups.end()) {
            char name[160] = "?";
            TemplateName(ctx, e, name, sizeof(name));
            groups.push_back({kind, name, {}, 0});
            g = groups.end() - 1;
        }
        if (++g->n <= 40) g->ids += " e" + std::to_string(e) + "@" + std::to_string(sqrtf(d2)).substr(0, 4) + "m";
    }
    Log("similar test: %d zones, in one now: %d; %d things with a prompt in bases within %d m, %d of them plants to harvest, %zu kinds (%lld us)", static_cast<int>(bases->zones.size()),
        InBase(ctx), inBases, r, plants, groups.size(), static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count()));
    for (const Group& g : groups) Log("similar test: %3d x item %u, %s%s:%s", g.n, g.kind.loose ? g.kind.loose : g.kind.count ? g.kind.yields[0] : 0, g.name.c_str(), g.kind.wild ? " (wild)" : "", g.ids.c_str());
}
#endif

void HarvestSimilarGuarded(uint64_t* ctx, uint32_t player, uint64_t account, bool busy)
{
    __try {
        HarvestSimilar(ctx, player, account, busy);
    } __except (FaultWhere(GetExceptionInformation())) {
        g_extrasFaulted = true;
        Log("arealoot: harvesting similar plants faulted (0x%08X%s), extended looting is off for this session", GetExceptionCode(), g_faultWhere);
    }
}

// ---- why something stays where it is ----

// How often taking what is in there now was tried.
int TriesAt(uint32_t entity, uint32_t contents)
{
    std::lock_guard<std::mutex> lock(g_attemptLock);
    for (const Attempt& a : g_attempts)
        if (a.entity == entity) return a.contents == contents ? a.tries : 0;
    return 0;
}

#ifdef AL_DEV
std::atomic<uint32_t> g_testWhy{0};
std::atomic<bool> g_testWhyBoss{false};
#endif

// The answer to a player's question about what they have open. Asked again in the next pass while the bases are not counted.
void AnswerWhy(uint64_t* ctx, uint32_t player, uint64_t account, bool visitor, bool taming)
{
    const ULONGLONG now = GetTickCount64();
    uint32_t entity = 0;
    {
        std::lock_guard<std::mutex> lock(g_whyLock);
        std::erase_if(g_whyAsked, [&](const WhyAsked& a) { return now - a.at > 5000; });
        for (const WhyAsked& a : g_whyAsked)
            if (a.account == account) entity = a.entity;
        g_anyWhyAsked = !g_whyAsked.empty();
    }
    if (!entity) return;
    const auto judge = lists::JudgeFor(ctx, account, player);
    if (A.limits && (!judge->bag || !judge->bases)) return;
    {
        std::lock_guard<std::mutex> lock(g_whyLock);
        std::erase_if(g_whyAsked, [&](const WhyAsked& a) { return a.account == account; });
        g_anyWhyAsked = !g_whyAsked.empty();
    }
#ifdef AL_DEV
    if (entity == g_testWhy.load() && entity < 1024 && judge->bag) { // the player's own backpack, looked at as if it lay in a corpse
        why::Place place;
        place.off = OptedOut(account), place.visitor = visitor, place.taming = taming, place.corpse = true, place.boss = g_testWhyBoss.load();
        std::vector<why::Said> said;
        if (const why::Reason all = why::OfPlace(place, judge->how); all != why::Reason::None) said.push_back({0, all});
        else
            for (const auto& [item, count] : judge->bag->items) {
                const int kind = itemdb::Kind(item);
                said.push_back(why::OfItem(*judge->rules, item, kind, kind == filters::kMoney, judge->Have(item), judge->limit, {}));
            }
        const std::string line = why::Line(entity, said);
        Log("why: test: %s", line.c_str());
        SayWhy(account, line);
        return;
    }
#endif
    Stacks stacks;
    if (!ReadStacks(ctx, entity, stacks)) {
        Log("why: account %llX has e%u open, which holds nothing here", static_cast<unsigned long long>(account), entity);
        return;
    }
    why::Place place;
    place.off = OptedOut(account), place.visitor = visitor, place.taming = taming;
    place.corpse = Component(ctx, entity, Id("keen::ecs::DestroyOnLoot")) != nullptr;
    place.chest = !place.corpse && WorldChest(ctx, entity);
    // what this game version or a fault keeps from working is in the log, not a choice of the player's
    if (g_extrasFaulted || !A.act || (place.chest && (!A.chests || g_harvestFaulted.load()))) return;
    place.boss = place.corpse && BossCorpse(ctx, entity);
    place.halls = place.chest && InHollowHalls(ctx, entity);
    if (place.chest) place.find = FindAt(ctx, entity);
    place.inBase = InBaseLeftAlone(ctx, *judge, entity) || (!judge->how.on[filters::kBases] && InBase(ctx));
    place.tries = TriesAt(entity, stacks.sum);
    if (const int64_t *at = PlaceOf(ctx, entity), *me = reinterpret_cast<const int64_t*>(ctx[A.ctxPosition]); at && me) {
        float sum = 0;
        for (int i = 0; i < 3; ++i) {
            const float d = (at[i] - me[i]) * 2.3283064e-10f;
            sum += d * d;
        }
        place.away = sqrtf(sum);
    }
    std::vector<why::Said> said;
    if (const why::Reason all = why::OfPlace(place, judge->how); all != why::Reason::None) {
        said.push_back({0, all});
    } else {
        const uint16_t stateType = place.corpse && LostBackpack(ctx, entity) ? uint16_t(0xffff) : TypeIndex(ctx, Id("keen::ecs::ItemState"));
        for (int k = 0; k < kStacks; ++k) {
            const uint32_t item = stacks.id[k];
            if (!item) continue;
            const int kind = itemdb::Kind(item);
            const auto piece = PieceOf(reinterpret_cast<void*>(ctx[0]), stateType, item, stacks.piece[k]);
            said.push_back(why::InPlace(why::OfItem(*judge->rules, item, kind, kind == filters::kMoney, judge->Have(item), judge->limit, piece), place, judge->how));
        }
    }
    const std::string line = why::Line(entity, said);
    static std::mutex logged;
    static std::string last;
    if (std::lock_guard<std::mutex> lock(logged); line != last) {
        last = line;
        Log("why: account %llX has e%u open, %.1f m away, tried %d times:%s", static_cast<unsigned long long>(account), entity, place.away, place.tries,
            line.c_str() + std::min(line.size(), line.find(' ', why::kLine.size())));
    }
    SayWhy(account, line);
}

void AnswerWhyGuarded(uint64_t* ctx, uint32_t player, uint64_t account, bool visitor, bool taming)
{
    static std::atomic<bool> faulted{false};
    if (faulted.load()) return;
    __try {
        AnswerWhy(ctx, player, account, visitor, taming);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        faulted = true;
        Log("why: looking at what a player has open faulted; no reasons are given in this session");
    }
}

// "why <entity>", from the player's own game. False: another command.
bool AskWhy(std::string_view args, uint64_t account)
{
    args = filters::Store::Trim(args);
    uint64_t entity = 0;
    if (!args.starts_with(why::kAsk) || !filters::detail::Number(args.substr(why::kAsk.size()), 0xffffffffu, entity) || !entity) return false;
    if (!account) return true;
    if (!g_on) {
        SayWhy(account, why::Line(static_cast<uint32_t>(entity), {{0, why::Reason::ServerOff}}));
        return true;
    }
    std::lock_guard<std::mutex> lock(g_whyLock);
    std::erase_if(g_whyAsked, [&](const WhyAsked& a) { return a.account == account; });
    if (g_whyAsked.size() < 32) g_whyAsked.push_back({account, static_cast<uint32_t>(entity), GetTickCount64()});
    g_anyWhyAsked = true;
    return true;
}

float* g_values = nullptr;   // our constants, within +-2 GiB of the game code

// How far the game's own system reaches from now on; 0: as in the game.
void SetReach(float radius)
{
    g_values[kBox] = std::max(radius, g_sites[kBox].vanilla);
    g_values[kRadius] = radius > 0 ? radius : g_sites[kRadius].vanilla;
    g_values[kRadiusSpecial] = radius > 0 ? radius : g_sites[kRadiusSpecial].vanilla;
}

// The game's own system for one player, with that player's reach. The reach is one set of numbers for everybody, so
// only one player's pass is in there at a time (a world hosted in the game runs the system for the server and for the
// prediction of its own player). It waits for the other one for kTurnMs at most, then runs with the numbers there are.
std::atomic<DWORD> g_turn{0};
constexpr ULONGLONG kTurnMs = 20;

void RunGame(uint64_t* ctx, char collecting, float radius)
{
    if (!g_values) {
        g_originalSystem(ctx, collecting);
        return;
    }
    const DWORD me = GetCurrentThreadId();
    DWORD holder = 0;
    bool mine = g_turn.compare_exchange_strong(holder, me);
    if (!mine && holder != me) {
#ifdef AL_DEV
        static std::atomic<uint32_t> met{0};
        if (++met == 1 || met % 1000 == 0) Log("arealoot: two players' passes at once, %u times", met.load());
#endif
        const ULONGLONG until = GetTickCount64() + kTurnMs;
        do {
            SwitchToThread();
            holder = 0;
            mine = g_turn.compare_exchange_strong(holder, me);
        } while (!mine && GetTickCount64() < until);
        static std::atomic<bool> said{false};
        if (!mine && !said.exchange(true)) Log("arealoot: a player's pass did not get its turn; it used another player's radius once");
    }
    if (mine) SetReach(radius);
    g_originalSystem(ctx, collecting);
    if (mine) g_turn = 0;
}

#ifdef AL_DEV
struct Cost { // how long the passes take, in the log every 10 s
    std::atomic<uint64_t> n{0}, total{0}, most{0};
    ULONGLONG at = 0;
} g_cost;
struct CostOf {
    LARGE_INTEGER from;
    CostOf() { QueryPerformanceCounter(&from); }
    ~CostOf()
    {
        LARGE_INTEGER to, frequency;
        QueryPerformanceCounter(&to), QueryPerformanceFrequency(&frequency);
        const uint64_t us = (to.QuadPart - from.QuadPart) * 1000000 / frequency.QuadPart;
        ++g_cost.n, g_cost.total += us;
        if (us > g_cost.most) g_cost.most = us;
        const ULONGLONG now = GetTickCount64();
        if (now - g_cost.at < 10000) return;
        g_cost.at = now;
        const uint64_t n = g_cost.n.exchange(0), total = g_cost.total.exchange(0), most = g_cost.most.exchange(0);
        Log("cost: %llu passes, %.1f us each, %llu us at most", static_cast<unsigned long long>(n), double(total) / n, static_cast<unsigned long long>(most));
    }
};
#endif

#ifdef AL_DEV
// "stand": nothing solid is loaded that far from the player, so the game's line of sight says "unknown" there (0) and
// leaves everything lying. For the test it is clear (4). The game of 2026-12-15 only; anything else: no hook.
using SightFn = uint8_t* (*)(uint8_t* out, void* from, void* to, void* how);
SightFn g_originalSight = nullptr;
std::atomic<DWORD> g_sightTest{0}; // the thread of the pass "as if standing there"
uint8_t* SightHook(uint8_t* out, void* from, void* to, void* how)
{
    uint8_t* result = g_originalSight(out, from, to, how);
    if (g_sightTest.load() != GetCurrentThreadId()) return result;
    static std::atomic<uint32_t> said{0};
    const uint32_t bit = 1u << (out[0] & 31);
    if (!(said.fetch_or(bit) & bit)) Log("collect test: line of sight there: %u", out[0]);
    out[0] = 4;
    return result;
}
void HookSight()
{
    if (A.system != reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)) + 0x2f4b80) return;
    uint8_t* at = A.system - 0x2f4b80 + 0xea9e20;
    static const uint8_t kStart[] = {0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x08, 0x4c, 0x89, 0x40, 0x18, 0x48, 0x89, 0x50, 0x10};
    uint8_t there[sizeof(kStart)];
    if (const GreeneyeHost* host = greeneye::Host()) host->read(at, there, sizeof(there)); // as it was before any hook
    else memcpy(there, at, sizeof(there));
    if (!memcmp(there, kStart, sizeof(kStart))) g_originalSight = reinterpret_cast<SightFn>(InstallHook(at, reinterpret_cast<void*>(&SightHook), sizeof(kStart), kStart, sizeof(kStart)));
    Log("collect test: line of sight %s", g_originalSight ? "hooked" : "not hooked");
}
void ListLoose(uint64_t* ctx)
{
    const auto* pos = reinterpret_cast<const int64_t*>(ctx[A.ctxPosition]);
    if (!pos || !g_collectTest.list.exchange(false)) return;
    const float at[3] = {pos[0] * 2.3283064e-10f, pos[1] * 2.3283064e-10f, pos[2] * 2.3283064e-10f};
    constexpr float r = 300;
    alignas(16) float box[8] = {at[0] - r, at[1] - r, at[2] - r, 0, at[0] + r, at[1] + r, at[2] + r, 0};
    static uint8_t entries[4096 * 16];
    QueryList found{entries, 0, 4096, nullptr, 0};
    g_spatialQuery(reinterpret_cast<void*>(ctx[0]), &found, reinterpret_cast<void*>(ctx[A.ctxIndex]), box, A.pickupType, 0);
    struct Thing { uint32_t entity, item; float p[3]; };
    std::vector<Thing> things;
    for (uint64_t i = 0; i < std::min<uint64_t>(found.count, 4096); ++i) {
        Thing t{};
        memcpy(&t.entity, entries + i * 16, 4);
        const int64_t* p = t.entity ? PlaceOf(ctx, t.entity) : nullptr;
        if (!p) continue;
        for (int k = 0; k < 3; ++k) t.p[k] = p[k] * 2.3283064e-10f;
        t.item = LooseItem(ctx, t.entity);
        things.push_back(t);
    }
    Log("collect test: %llu loose items within %.0f m, %zu placed", static_cast<unsigned long long>(found.count), r, things.size());
    auto away = [&](const Thing& t) { const float d[3] = {t.p[0] - at[0], t.p[1] - at[1], t.p[2] - at[2]}; return sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); };
    std::sort(things.begin(), things.end(), [&](const Thing& a, const Thing& b) { return away(a) < away(b); });
    for (size_t i = 0; i < std::min<size_t>(things.size(), 40); ++i) {
        char name[96] = "?";
        itemdb::DebugName(things[i].item, name, sizeof(name));
        Log("collect test: near %.1f m e%u item %u %s at %.2f %.2f %.2f", away(things[i]), things[i].entity, things[i].item, name, things[i].p[0], things[i].p[1], things[i].p[2]);
    }
    int said = 0;
    for (const Thing& a : things) {
        int near4 = 0;
        for (const Thing& b : things) {
            const float d[3] = {a.p[0] - b.p[0], a.p[1] - b.p[1], a.p[2] - b.p[2]};
            near4 += &a != &b && d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < 9;
        }
        char name[96] = "?";
        itemdb::DebugName(a.item, name, sizeof(name));
        if (near4 >= 2 && ++said <= 60) Log("collect test: e%u item %u %s at %.2f %.2f %.2f, %d more within 3 m", a.entity, a.item, name, a.p[0], a.p[1], a.p[2], near4);
    }
}
#endif

void SystemBody(uint64_t* ctx, char collecting)
{
#ifdef AL_DEV
    CostOf cost;
#endif
    const bool hosted = HostedWorld(ctx);
    if (hosted)
        g_lastRun = GetTickCount64();
#ifdef AL_DEV
    g_collectTest.Read();
    if (g_collectTest.any) { // the game's system goes home at once in a world of kind 1
        static std::atomic<uint32_t> kinds{0};
        const uint32_t kind = *(*reinterpret_cast<uint8_t**>(ctx[0]) + 0xa1), bit = 1u << (kind & 7) << (hosted ? 0 : 8);
        if (!(kinds.fetch_or(bit) & bit)) Log("collect test: the loot system runs in %s world, of kind %u", hosted ? "the host's" : "the player's own copy of the", kind);
    }
    if (!hosted && g_collectTest.joined) {
        WhoCollects(ctx, collecting); // (the test's bit)
        RunGame(ctx, collecting, 0);
        return;
    }
#endif
    // On somebody else's server this game only predicts what the server will do, and the server alone knows the player's
    // list, the limits and whether it runs Auto Loot at all: the game's own prediction, nothing of ours.
    if (!hosted && GetTickCount64() - g_lastRun.load() >= 2000) {
        RunGame(ctx, collecting, 0);
        return;
    }
    const uint64_t players = A.permissions ? ctx[A.ctxPlayers] : 0;
    g_permTable = players;
    if (g_tables[0].load() != players && g_tables[1].load() != players)
        (g_tables[0].load() ? g_tables[1] : g_tables[0]) = players;
    if (!g_on) {
        RunGame(ctx, collecting, 0);
        return;
    }
    if (hosted) stock::Step(ctx);
#ifdef AL_DEV
    if (hosted) ListLoose(ctx);
    struct Elsewhere { // the pass's place, put back when it is over
        uint64_t* slot = nullptr;
        uint64_t old = 0;
        ~Elsewhere() { if (slot) *slot = old, g_sightTest = 0; }
    } elsewhere;
    if (hosted && g_collectTest.stand) elsewhere.slot = &ctx[A.ctxPosition], elsewhere.old = ctx[A.ctxPosition], ctx[A.ctxPosition] = reinterpret_cast<uint64_t>(g_collectTest.place), g_sightTest = GetCurrentThreadId();
    if (hosted && g_lookAtCrops.load()) LookAtCrops(ctx);
    if (hosted) LookAtChests(ctx), LookAtReach(ctx), LookAtFinds(ctx);
    if (hosted && (g_lookAtSimilar.load() || g_testHand.load())) LookAtSimilar(ctx);
    if (hosted && g_lookAtRefill.load() > 0) LookAtRefill(ctx);
    if (hosted && g_testFill.load() > 0) FillNow(ctx);
#endif
    lists::Watch();
    uint32_t player = 0;
    g_entityIdOf(reinterpret_cast<void*>(ctx[0]), &player);
    uint64_t account = 0;
    uint8_t may = 0xff;
    const uint64_t joined = AccountOfEntity(player); // as the host's slots have it
    if (!PlayerRecord(ctx, player, account, may) || (joined && joined != account)) {
        static std::atomic<bool> said{false};
        if (account && !said.exchange(true)) Log("arealoot: the game's record of player entity %u is not the slots' player; the slots count", player);
        account = joined, may = 0xff;
    }
    NoteEntity(player, account);
    if (hosted && stock::Asked(account)) stock::BagOf(ctx, player, account);
    // The game's own rule since the 2026-12-01 patch: a player who may not edit the world (a visitor) loots nothing.
    const auto rules = lists::Of(account);
    const filters::Looting how = filters::With(rules->choices, lists::Usual());
    const bool off = OptedOut(account) || (A.permissions && !(may & A.playerMayEdit));
    const collect::Asked asked = WhoCollects(ctx, collecting);
#ifdef AL_DEV
    collecting = asked.collecting;
#endif
    const bool counting = hosted && stock::Counting(reinterpret_cast<const void*>(ctx[0]));
    const bool taming = hosted && account && !off && A.taming && how.on[filters::kTaming] && ServerWorld(ctx) && RestsForTaming(ctx, player, account);
    const bool busy = Paused(account) || counting || taming;
    if (hosted && account && ServerWorld(ctx)) LookAtTold(ctx, player, account, counting, rules->tell);
    if (hosted && account && g_anyWhyAsked.load() && !counting && ServerWorld(ctx)) AnswerWhyGuarded(ctx, player, account, A.permissions && !(may & A.playerMayEdit), taming);
    const bool wants = !off && !busy && (how.on[filters::kBases] || !InBase(ctx));
    if (hosted) salvage::Tick(ctx, player, account, off ? salvage::Turn::Never : busy ? salvage::Turn::Wait : salvage::Turn::Now, *rules);
    if (hosted && account && !off && !how.on[filters::kBases] && how.on[filters::kSimilar] && A.act && !g_extrasFaulted) HarvestSimilarGuarded(ctx, player, account, busy);
    if (!wants || !(how.on[filters::kLoose] || how.on[filters::kCorpses] || how.on[filters::kHarvestables] || how.on[filters::kChests] || how.on[filters::kBreak])) {
        // The game's own auto-collect goes on without Auto Loot; the player's list and limits hold for it all the same.
        const auto alone = off ? collect::Alone::AsEver : collect::WhileWaiting(asked, how.on[filters::kLoose], counting, taming);
        if (alone == collect::Alone::ByList) {
            const auto judge = lists::JudgeFor(ctx, account, player);
            Pass pass{ctx, judge.get(), false, true};
#ifdef AL_DEV
            pass.asked = asked;
#endif
            t_pass = &pass;
            RunGame(ctx, collecting, 0);
            t_pass = nullptr;
        } else {
            RunGame(ctx, alone == collect::Alone::Nothing ? 0 : collecting, 0);
#ifdef AL_DEV
            if (g_collectTest.any) g_collectTest.Say(hosted, asked, off ? "off: as in the game" : counting ? "counting: the option waits" : taming ? "taming: the option waits" : "waiting: as in the game", 0, 0);
#endif
        }
        return;
    }
    const auto judge = lists::JudgeFor(ctx, account, player);
#ifdef AL_DEV
    if (const uint32_t item = judge ? g_testLeft.exchange(0) : 0) NoteLeft(*judge, item);
    if (hosted) LookAtThings(ctx, *judge), Steady(ctx);
#endif
    if (judge->how.on[filters::kLoose]) {
        LogPickupsGuarded(ctx, judge->how.Meters());
        Pass pass{ctx, judge.get(), collect::ByHand(asked), false};
#ifdef AL_DEV
        pass.asked = asked;
#endif
        t_pass = &pass;
        RunGame(ctx, 1, LooseRadius(*judge));
        t_pass = nullptr;
    } else {
        RunGame(ctx, collecting, 0);
    }
#ifdef AL_DEV
    if (g_collectTest.stand) return;
#endif
    if (!g_extrasFaulted && A.act) Extras(ctx, &judge);
}

void SystemHook(uint64_t* ctx, char collecting)
{
    greeneye::Lease lease; // while it runs Auto Loot's code; an older generation calls on
    if (!lease) {
        g_originalSystem(ctx, collecting);
        return;
    }
    SystemBody(ctx, collecting);
}

uint8_t* g_collectCall = nullptr;
uint8_t g_collectOriginal[5];
uint8_t* g_pullJump = nullptr;
uint8_t g_pullOriginal[6];
bool g_ready = false;

// What the first Auto Loot of this process found and allocated, kept by the Greeneye Loader over
// a hot reload: a reloaded Auto Loot must not take the values it patched in for the game's own.
struct Kept {
    bool valid;
    float* values;
    uint8_t* collectCall;
    uint8_t collectOriginal[5];
    int32_t original[kSiteCount];
    uint8_t pullOriginal[6];
};
Kept* g_kept = nullptr;

float* AllocNear(uint8_t* target)
{
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uintptr_t step = si.dwAllocationGranularity;
    uintptr_t center = reinterpret_cast<uintptr_t>(target) & ~(step - 1);
    for (uintptr_t d = step; d < 0x70000000; d += step) {
        for (uintptr_t a : {center - d, center + d}) {
            if (void* p = VirtualAlloc(reinterpret_cast<void*>(a), step, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE))
                return static_cast<float*>(p);
        }
    }
    return nullptr;
}

bool Write(uint8_t* at, const void* bytes, size_t n)
{
    DWORD old;
    if (!VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old))
        return false;
    memcpy(at, bytes, n);
    VirtualProtect(at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, n);
    return true;
}

} // namespace

bool Init()
{
    if (!A.reach) {
        Log("arealoot: the game's loot system changed in this game version (see the lines above): nothing of it is touched");
        return false;
    }
    const bool kept = g_kept && g_kept->valid; // reloaded: the game's own bytes, not the ones we patched in
    const al_layout::Load* loads[kSiteCount] = {&A.box, &A.radius, &A.radiusSpecial};
    for (int i = 0; i < kSiteCount; ++i) {
        const al_layout::Load& l = *loads[i];
        g_sites[i] = {l.at, l.length, kept ? g_kept->original[i] : l.disp, l.vanilla};
    }
    g_pullJump = A.pullJump;
    memcpy(g_pullOriginal, kept ? g_kept->pullOriginal : g_pullJump, 6);
    if (g_pullOriginal[0] != 0x0F || g_pullOriginal[1] != 0x86) {
        Log("arealoot: the pull branch does not match");
        return false;
    }
    g_collectCall = A.collectCall;
    memcpy(g_collectOriginal, kept ? g_kept->collectOriginal : g_collectCall, 5);
    g_entityIdOf = reinterpret_cast<EntityIdOfFn>(A.entityIdOf);
    g_spatialQuery = reinterpret_cast<SpatialQueryFn>(A.query);
    g_allocEvent = reinterpret_cast<AllocEventFn>(A.allocEvent);
    g_knowledgeOps = reinterpret_cast<KnowledgeOpsFn>(A.knowledgeOps);
    if (A.world)
#ifdef AL_DEV
        HookSight();
#endif
        g_originalSystem = static_cast<SystemFn>(InstallHook(A.system, reinterpret_cast<void*>(&SystemHook), 12));
    if (!g_originalSystem)
        Log("arealoot: only the game's own pickup, with one radius for everyone: the rest is new to the mod in this game version");
    else if (!A.act)
        Log("arealoot: corpses, chests and plants stay off: using them changed in this game version");
    if (g_originalSystem) {
        if (A.loose)
            g_systemQuery = reinterpret_cast<SpatialQueryFn>(RedirectCall(A.queryCall, reinterpret_cast<void*>(&SystemQueryHook)));
        if (A.corpse)
            g_inventoryOf = reinterpret_cast<InventoryOfFn>(RedirectCall(A.inventoryCall, reinterpret_cast<void*>(&InventoryOfHook)));
        Log("lists: loose items %s, corpses %s", g_systemQuery ? "one by one" : "NOT sorted out: all are taken",
            g_inventoryOf ? "one by one" : "NOT sorted out: a corpse is taken whole");
    }
    // The server's chat receiver: the server object, for the player slots (per-player on/off).
    if (A.players)
        g_originalReceive = static_cast<ChatReceiveFn>(InstallHook(A.receive, reinterpret_cast<void*>(&ChatReceiveHook), 13));
    if (!g_originalReceive)
        Log("arealoot: player slots not found; /loot on|off for one player is unavailable");
    g_values = kept ? g_kept->values : AllocNear(A.system); // the game already points at kept values
    if (!g_values) {
        Log("arealoot: no memory near the game code");
        return false;
    }
    if (!kept)
        for (int i = 0; i < kSiteCount; ++i)
            g_values[i] = g_sites[i].vanilla;
    if (g_kept && !kept) {
        g_kept->values = g_values;
        g_kept->collectCall = g_collectCall;
        memcpy(g_kept->collectOriginal, g_collectOriginal, 5);
        memcpy(g_kept->pullOriginal, g_pullOriginal, 6);
        for (int i = 0; i < kSiteCount; ++i)
            g_kept->original[i] = g_sites[i].original;
        g_kept->valid = true;
    }
    g_ready = true;
    Log("arealoot: ready (system %p, call %p)", A.system, g_collectCall);
    return true;
}

void SetAcceptFirst(bool on, uint32_t offer)
{
    g_acceptFirst = on;
    g_acceptOffer = offer;
    Log("arealoot: accept first %s (offer %u)", on ? "on" : "off", offer);
}

void SetLootAllQuery(uint32_t a, uint32_t b)
{
    g_queryA = a;
    g_queryB = b;
    Log("arealoot: loot-all query %08x%s%08x", a, b ? " and " : "", b);
}

uint64_t PermissionTable()
{
    return g_permTable;
}

void Stats(uint32_t& foundA, uint32_t& foundB, uint32_t& sent)
{
    foundA = g_lastFoundA;
    foundB = g_lastFoundB;
    sent = g_sent;
}

bool Apply(float radius, bool instant, bool always)
{
    if (!g_ready)
        return false;
    SetReach(g_originalSystem ? 0 : radius); // each player's pass sets its own
    for (int i = 0; i < kSiteCount; ++i) {
        Site& s = g_sites[i];
        int32_t disp = static_cast<int32_t>(reinterpret_cast<uint8_t*>(&g_values[i]) - (s.at + s.length));
        if (!Write(s.at + s.length - 4, &disp, 4))
            return false;
    }
    static const uint8_t nop6[6] = {0x66, 0x0F, 0x1F, 0x44, 0x00, 0x00};
    if (!Write(g_pullJump, instant ? nop6 : g_pullOriginal, 6))
        return false;
    // Whether to pick up is decided per player in SystemHook; without the hook, for everyone at the call.
    static const uint8_t movAl1[5] = {0xB0, 0x01, 0x90, 0x90, 0x90}; // mov al, 1
    Write(g_collectCall, always && !g_originalSystem ? movAl1 : g_collectOriginal, 5);
    Log("arealoot: %s, %s", instant ? "instant" : "pull in", g_originalSystem ? "each player's own radius" : "one radius for everyone");
    return true;
}

// --- settings and chat commands -------------------------------------------------------------

namespace {

// autoloot.ini: how auto loot works for players who set nothing of their own (lists.h), and two things that are the same
// for everyone: whether it runs at all, and whether loose loot goes straight into the bag or flies there.
struct Settings {
    bool enabled = true;
    bool instant = true;
    filters::Looting usual;
};
Settings g_settings;
constexpr const char* kIniKeys[filters::kWays] = {"items", "corpses", "harvestables", "bosses", "bases", "chests", "smashing", "hallchests", "questfinds", "harvestsimilar", "pausewhiletaming", "chestsinsight"}; // as filters::Way
char g_iniPath[MAX_PATH];

// autoloot.ini in the data folder: next to the exe standalone, greeneye\auto-loot\ under the
// Greeneye Loader.
void IniPath()
{
    strcpy_s(g_iniPath, greeneye::DataPath("autoloot.ini"));
}

bool OnOff(const char* v, bool fallback)
{
    if (!_stricmp(v, "on") || !_stricmp(v, "true") || !_stricmp(v, "1") || !_stricmp(v, "yes"))
        return true;
    if (!_stricmp(v, "off") || !_stricmp(v, "false") || !_stricmp(v, "0") || !_stricmp(v, "no"))
        return false;
    return fallback;
}

void LoadSettings()
{
    IniPath();
    char v[64];
    auto get = [&](const char* key, const char* def) {
        GetPrivateProfileStringA("autoloot", key, def, v, sizeof(v), g_iniPath);
        return v;
    };
    g_settings.enabled = OnOff(get("enabled", "on"), true);
    g_settings.instant = OnOff(get("instant", "on"), true);
    filters::Looting usual;
    filters::Store::ParseRadius(get("radius", "5"), usual.radius);
    for (int i = 0; i < filters::kWays; ++i)
        usual.on[i] = OnOff(get(kIniKeys[i], usual.on[i] ? "on" : "off"), usual.on[i]);
    g_settings.usual = usual;
    lists::SetUsual(usual);

    // [players] off=<account ids, hex, comma-separated>: who switched auto loot off for themselves.
    char list[4096];
    GetPrivateProfileStringA("players", "off", "", list, sizeof(list), g_iniPath);
    std::lock_guard<std::mutex> lock(g_optOutLock);
    g_optedOut.clear();
    for (char* tok = strtok(list, ", "); tok; tok = strtok(nullptr, ", "))
        if (uint64_t id = _strtoui64(tok, nullptr, 16))
            g_optedOut.push_back(id);
}

void SaveOptedOut()
{
    std::string list;
    {
        std::lock_guard<std::mutex> lock(g_optOutLock);
        for (uint64_t id : g_optedOut) {
            char hex[20];
            sprintf_s(hex, "%llX", static_cast<unsigned long long>(id));
            list += (list.empty() ? "" : ",") + std::string(hex);
        }
    }
    WritePrivateProfileStringA("players", "off", list.c_str(), g_iniPath);
}

void SetOptedOut(uint64_t account, bool off)
{
    {
        std::lock_guard<std::mutex> lock(g_optOutLock);
        auto it = std::find(g_optedOut.begin(), g_optedOut.end(), account);
        if (off && it == g_optedOut.end())
            g_optedOut.push_back(account);
        if (!off && it != g_optedOut.end())
            g_optedOut.erase(it);
    }
    SaveOptedOut();
}

void SaveSettings()
{
    WritePrivateProfileStringA("autoloot", "enabled", g_settings.enabled ? "on" : "off", g_iniPath);
    WritePrivateProfileStringA("autoloot", "radius", filters::Meters(g_settings.usual.radius).c_str(), g_iniPath);
    for (int i = 0; i < filters::kWays; ++i)
        WritePrivateProfileStringA("autoloot", kIniKeys[i], g_settings.usual.on[i] ? "on" : "off", g_iniPath);
    WritePrivateProfileStringA("autoloot", "instant", g_settings.instant ? "on" : "off", g_iniPath);
    for (const char* gone : {"limit", "chatAccess"}) WritePrivateProfileStringA("autoloot", gone, nullptr, g_iniPath); // every player sets their own
}

void ApplySettings()
{
    const Settings& st = g_settings;
    g_on = st.enabled;
    if (st.enabled)
        Apply(st.usual.Meters(), st.instant, st.usual.on[filters::kLoose]);
    else
        Restore();
}

// What holds for a player (0: for those who set nothing of their own).
std::string Describe(uint64_t sender)
{
    const auto own = lists::Of(sender);
    const filters::Looting how = filters::With(own->choices, lists::Usual());
    auto on = [&](filters::Way way) { return how.on[way] ? "on" : "off"; };
    auto limit = [](int64_t v) { return v == filters::kNoLimit ? std::string("none") : std::to_string(v); };
    char buf[200];
    // The Auto Loot window reads these lines: keep "radius", "loose loot on|off" and
    // "corpses on|off" in them, and " off" right after the tag when switched off.
    sprintf_s(buf, "[Auto Loot] %sradius %s m, loose loot %s, corpses %s%s.", g_settings.enabled ? "" : "off (autoloot.ini on the host), ",
              filters::Meters(how.radius).c_str(), on(filters::kLoose), on(filters::kCorpses),
              how.on[filters::kLoose] && !g_settings.instant ? " (pulled in)" : "");
    std::string s = std::string(buf) + " Harvestables " + on(filters::kHarvestables) + ". Inside bases " + on(filters::kBases) + ". Bosses " +
                    on(filters::kBosses) + (A.chests ? std::string(". Chests ") + on(filters::kChests) + ". Hall chests " + on(filters::kHalls) : std::string()) +
                    (A.sight ? std::string(". Only chests in sight ") + on(filters::kSight) : std::string()) + ". Quest finds " + on(filters::kFinds) +
                    (A.act ? std::string(". Harvest similar ") + on(filters::kSimilar) : std::string()) +
                    (A.breaking ? std::string(". Smashing ") + on(filters::kBreak) : std::string()) +
                    (A.taming ? std::string(". Pause while taming ") + on(filters::kTaming) : std::string()) + ". Limit " + limit(filters::kDefaultLimit) + ".";
    s += OptedOut(sender) ? " Yours: off." : " Yours: on.";
    if (own->limit != filters::kUnset) s += " Your limit: " + limit(own->limit) + ".";
    s += std::string(" Messages at a limit: ") + filters::kTellNames[static_cast<int>(own->tell)] + ".";
    if (salvage::Available()) {
        const filters::Salvage mine = own->salvage;
        s += std::string(" Salvage: ") + (mine.on ? "on" : "off") + ", up to " + filters::kRarityNames[mine.rarity] + ", " +
             (mine.level == filters::Salvage::kAnyLevel ? std::string("any level") : "level " + std::to_string(mine.level)) + ".";
        if (A.salvageBackpack) s += std::string(" Salvage backpack: ") + (mine.backpack ? "on." : "off.");
    }
    if (A.items) s += " Lowest gear level: " + (own->gearLevel ? std::to_string(own->gearLevel) : std::string("any")) + ".";
    return s;
}

// "/loot salvage on | off | <rarity> [level] | level <number>|any | backpack on|off", for the player alone. False: not understood.
bool SetSalvage(uint64_t sender, std::string b, std::string c)
{
    auto lower = [](std::string& s) { for (char& ch : s) ch = static_cast<char>(tolower(static_cast<unsigned char>(ch))); };
    lower(b), lower(c);
    std::string tokens;
    int rarity = 0;
    if (b == "on" || b == "off") {
        if (!c.empty()) return false;
        lists::Set(sender, b == "on" ? "S+" : "S-");
        return true;
    }
    if (b == "backpack" && A.salvageBackpack) {
        if (c != "on" && c != "off") return false;
        lists::Set(sender, c == "on" ? "SB+" : "SB-");
        return true;
    }
    if (filters::ParseRarity(b, rarity)) tokens = "SR" + std::to_string(rarity);
    else if (b != "level" || c.empty()) return false;
    if (!c.empty()) {
        uint64_t level = 0;
        if (c != "any" && (!filters::detail::Number(c, filters::Salvage::kMaxLevel, level) || !level)) return false;
        tokens += " SL" + std::to_string(level);
    }
    lists::Set(sender, tokens);
    return true;
}

// Handles "/loot ..." from sender and returns the answer. Everything is the sender's own; nobody needs to be an admin.
std::string Command(const char* args, uint64_t sender)
{
    char a[32] = {}, b[32] = {}, c[32] = {};
    sscanf_s(args, "%31s %31s %31s", a, static_cast<unsigned>(sizeof(a)), b, static_cast<unsigned>(sizeof(b)), c, static_cast<unsigned>(sizeof(c)));
    if (!a[0])
        return Describe(sender);
    if (!_stricmp(a, "help"))
        return "[Auto Loot] Your own settings: /loot on|off, /loot <1-50> (radius), /loot items on|off, /loot corpses on|off, /loot harvestables on|off, "
               "/loot chests on|off, /loot halls on|off (their chests), /loot sight on|off (on: only chests you could see from where you stand), /loot quest on|off (quest and unique finds), /loot smash on|off, /loot bosses on|off, /loot bases on|off|similar (similar: harvest a crop by hand, and all of its kind around you are harvested), /loot limit <number>|none, /loot messages always|session|once|never (when an item is at its limit), /loot salvage on|off, /loot salvage <rarity> <level>, /loot salvage backpack on|off (all gear in it, not just looted), /loot gear <level>|any, /loot taming on|off (on: it rests while you tame an animal, from the bait in your hand on, and leaves bait you threw). "
               "Your item list: Shift+L.";
    if (!sender)
        return "[Auto Loot] could not tell who you are; try again in a moment.";
    auto is = [&](std::initializer_list<const char*> words) {
        for (const char* w : words)
            if (!_stricmp(a, w))
                return true;
        return false;
    };
    if (is({"on", "off"})) {
        SetOptedOut(sender, !_stricmp(a, "off"));
        Log("arealoot: account %llX switched auto loot %s for themselves", static_cast<unsigned long long>(sender), a);
        return Describe(sender);
    }
    if (is({"salvage"})) {
        if (!salvage::Available())
            return "[Auto Loot] salvaging is not available in this game version.";
#ifdef AL_DEV
        if (!_stricmp(b, "test"))
        {
            if (!_stricmp(c, "crops")) { // "salvage test crops <meters>"
                const int r = atoi(strstr(args, c) + strlen(c));
                g_lookAtCrops = r > 0 && r <= 1000 ? r : 100;
                return "[Auto Loot] looking at the crops; see autoloot.log";
            }
            if (!_stricmp(c, "similar")) {
                const int r = atoi(strstr(args, c) + strlen(c));
                g_lookAtSimilar = r > 0 && r <= 1000 ? r : 50;
                return "[Auto Loot] looking at the plants in bases; see autoloot.log";
            }
            if (!_stricmp(c, "wild")) {
                g_testWild = strstr(args, " on") != nullptr;
                return g_testWild ? "[Auto Loot] wild animals count as tame" : "[Auto Loot] only tame animals count";
            }
            if (!_stricmp(c, "fill")) {
                g_testFill = std::clamp(atoi(strstr(args, c) + strlen(c)), 1, 300);
                return "[Auto Loot] filling up; see autoloot.log";
            }
            if (!_stricmp(c, "corpses")) {
                g_lookAtCorpses = true;
                return "[Auto Loot] looking at the corpses; see autoloot.log";
            }
            if (!_stricmp(c, "unrolled")) {
                g_testUnrolled = strstr(args, " on") != nullptr;
                return g_testUnrolled ? "[Auto Loot] corpses as before the fix" : "[Auto Loot] corpses as they should be";
            }
            if (!_stricmp(c, "taming")) {
                g_testTaming = std::clamp(atoi(strstr(args, c) + strlen(c)), 0, 200);
                return "[Auto Loot] test: taming";
            }
            if (!_stricmp(c, "left")) { // "/loot salvage test left <item>": as if one of it lay at the player's feet
                g_testLeft = static_cast<uint32_t>(strtoul(strstr(args, c) + strlen(c), nullptr, 10));
                return "[Auto Loot] test: left";
            }
            if (!_stricmp(c, "far")) {
                const int r = atoi(strstr(args, c) + strlen(c));
                g_testFar = r > 0 && r <= 200 ? r : 0;
                return "[Auto Loot] test radius";
            }
            if (!_stricmp(c, "zone")) {
                const int r = atoi(strstr(args, c) + strlen(c));
                g_testZone = r > 0 && r <= 100 ? r : 0;
                return "[Auto Loot] test zone";
            }
            if (!_stricmp(c, "refill")) {
                g_lookAtRefill = 100;
                return "[Auto Loot] looking at what refills; see autoloot.log";
            }
            if (!_stricmp(c, "hand") || !_stricmp(c, "open") || !_stricmp(c, "regrow")) {
                g_testOpen = !_stricmp(c, "open"), g_testRegrow = !_stricmp(c, "regrow");
                g_testHand = static_cast<uint32_t>(strtoul(strstr(args, c) + strlen(c), nullptr, 10));
                return "[Auto Loot] test hand";
            }
            if (!_stricmp(c, "nest")) { // "salvage test nest <x> <y> <z>"
                if (sscanf_s(strstr(args, c) + strlen(c), "%f %f %f", &g_testNest[0], &g_testNest[1], &g_testNest[2]) == 3) g_testNestSet = true;
                return "[Auto Loot] test nest";
            }
            if (!_stricmp(c, "near")) {
                g_near = std::clamp(static_cast<float>(atof(strstr(args, c) + strlen(c))), left::kNear, 50.0f);
                return "[Auto Loot] test near " + std::to_string(g_near);
            }
            if (!_stricmp(c, "chest")) { // "salvage test chest <1 unique, 2 quest>": the message alone
                static uint32_t made = 0;
                Note(sender, {0, 0, 0, 0xfffff000u + ++made, atoi(strstr(args, " chest") + 6) == 2 ? left::Find::Quest : left::Find::Unique});
                return "[Auto Loot] test chest";
            }
            if (!_stricmp(c, "reach")) {
                g_lookAtReach = true;
                return "[Auto Loot] measuring; see autoloot.log";
            }
            if (!_stricmp(c, "smashfar") || !_stricmp(c, "smashany")) { // "salvage test smashfar <how many>"
                g_smashAny = !_stricmp(c, "smashany");
                g_smashFar = std::clamp(atoi(strstr(args, c) + strlen(c)), 1, 10);
                return "[Auto Loot] smashing the nearest ones; see autoloot.log";
            }
            if (!_stricmp(c, "steady")) {
                g_steady = 600;
                return "[Auto Loot] watching the search; see autoloot.log";
            }
            if (!_stricmp(c, "smash")) {
                g_lookAtThings = 16;
                return "[Auto Loot] looking at what could be smashed; see autoloot.log";
            }
            if (!_stricmp(c, "finds")) {
                g_lookAtFinds = true;
                return "[Auto Loot] looking for quest and unique finds; see autoloot.log";
            }
            if (!_stricmp(c, "chests")) {
                g_lookAtChests = true;
                return "[Auto Loot] looking at the chests; see autoloot.log";
            }
            return "[Auto Loot] test " + salvage::Test(std::string(c) + (strstr(args, c) + strlen(c)), sender);
        }
#endif
        if (b[0] && !SetSalvage(sender, b, c))
            return "[Auto Loot] /loot salvage on|off, or the most it may salvage: common, uncommon, rare, epic or legendary and a level "
                   "(/loot salvage rare 20), /loot salvage level <number>|any, or /loot salvage backpack on|off for the other gear in your backpack too.";
        return Describe(sender);
    }
    if (is({"gear"})) {
        uint64_t level = 0;
        if (_stricmp(b, "any") && !filters::detail::Number(b, filters::Salvage::kMaxLevel, level))
            return "[Auto Loot] /loot gear <level>, or any: gear below that level is left where it is, or only taken when it gets salvaged.";
        lists::Set(sender, "G" + std::to_string(level));
        return Describe(sender);
    }
    char* end = nullptr;
    const char* number = is({"radius", "range", "r"}) ? b : a;
    const double r = strtod(number, &end);
    if (end && end != number && !*end && r >= 0) {
        const int tenths = static_cast<int>(std::clamp(r * 10, double(filters::kMinRadius), double(filters::kMaxRadius)) + 0.5);
        lists::Set(sender, "WR" + std::to_string(tenths));
        return Describe(sender);
    }
    if (is({"limit"})) {
        const bool none = !_stricmp(b, "none") || !_stricmp(b, "off");
        const long long n = none ? filters::kNoLimit : strtoll(b, &end, 10);
        if (!b[0] || (!none && (end == b || *end)) || n < 0 || n > filters::kMaxLimit)
            return "[Auto Loot] /loot limit <number>, or none: how many of an item you want before auto loot stops taking it.";
        lists::Set(sender, "L" + std::to_string(n));
        return Describe(sender);
    }
    if (is({"messages", "message", "tell"})) {
        filters::Tell how{};
        for (char& ch : b) ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
        if (!filters::ParseTell(b, how))
            return "[Auto Loot] /loot messages always|session|once|never: how often you are told that an item is at its limit: every 10 minutes, once each time you play, only once, or never.";
        lists::Set(sender, "T" + std::to_string(static_cast<int>(how)));
        return Describe(sender);
    }
    if (is({"sight", "insight"}) && !A.sight) return "[Auto Loot] telling which chests are in sight is not available in this game version.";
    if (is({"bases", "base", "home"}) && !_stricmp(b, "similar")) { // the choice in between
        if (!A.act) return "[Auto Loot] harvesting is not available in this game version.";
        lists::Set(sender, "WP+ WI-");
        return Describe(sender);
    }
    if (is({"bases", "base", "home"}) && !_stricmp(b, "off")) { // off altogether, not the choice in between
        lists::Set(sender, "WP- WI-");
        return Describe(sender);
    }
    int way = -1;
    if (is({"items", "item", "loot", "drops", "drop", "loose"})) way = filters::kLoose;
    else if (is({"corpses", "corpse", "bodies", "body", "enemies"})) way = filters::kCorpses;
    else if (is({"harvestables", "harvest", "plants"})) way = filters::kHarvestables;
    else if (is({"bosses", "boss", "elites"})) way = filters::kBosses;
    else if (is({"bases", "base", "home"})) way = filters::kBases;
    else if (is({"chests", "chest", "containers"})) way = filters::kChests;
    else if (is({"smash", "smashing", "break", "barrels", "furniture"})) way = filters::kBreak;
    else if (is({"halls", "hall", "hallchests", "hollowhalls"})) way = filters::kHalls;
    else if (is({"quest", "quests", "finds", "questfinds", "unique"})) way = filters::kFinds;
    else if (is({"similar"})) way = filters::kSimilar;
    else if (is({"sight", "insight"})) way = filters::kSight;
    else if (is({"taming", "tame", "bait"})) way = filters::kTaming;
    if (way < 0)
        return "[Auto Loot] unknown command. /loot help";
    const bool now = filters::With(lists::Of(sender)->choices, lists::Usual()).on[way];
    lists::Set(sender, std::string("W") + filters::kWayNames[way].token + (OnOff(b, !now) ? "+" : "-"));
    return Describe(sender);
}

// Every command, its answers as lines.
void Answer(const char* args, uint64_t sender, std::vector<std::string>& answers)
{
    if (AskWhy(args, sender)) return; // the answer follows (AnswerWhy)
    if (const std::string_view line = filters::Store::Trim(args); line.starts_with("kept ")) return salvage::TellKept(sender, line.substr(5));
    if (!lists::Command(args, sender, answers)) answers.push_back(Command(args, sender));
}

} // namespace

bool Start()
{
    if (!Init())
        return false;
    itemdb::Init();
    salvage::Init();
    lists::Load();
    LoadTold();
    LoadSettings();
    ApplySettings();
    SaveSettings(); // writes the file with all keys on first start
    Log("arealoot: %s (ini %s)", Describe(0).c_str(), g_iniPath);
    return true;
}

bool Hosting()
{
    return g_ready && GetTickCount64() - g_lastRun.load() < 2000;
}

// The host's own player: record 1 of the permission table (the player who started the world).
bool LocalPlayer(uint64_t& account)
{
    for (auto& t : g_tables) {
        auto* table = reinterpret_cast<uint8_t*>(t.load());
        if (!table)
            continue;
        __try {
            if (*reinterpret_cast<uint32_t*>(table) == 1 && *reinterpret_cast<uint64_t*>(table + 8)) {
                account = *reinterpret_cast<uint64_t*>(table + 8);
                return true;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    return false;
}

bool LocalCommand(const char* args, std::vector<std::string>& answers)
{
    uint64_t account = 0;
    if (!Hosting() || !LocalPlayer(account))
        return false;
    Answer(args, account, answers);
    return true;
}

int LocalSalvaged(salvage::Done* out, int max)
{
    uint64_t account = 0;
    return salvage::AnyDone() && Hosting() && LocalPlayer(account) ? salvage::TakeDone(account, out, max) : 0;
}

int LocalLeft(left::Left* out, int max)
{
    uint64_t account = 0;
    return g_anyLeft.load() && Hosting() && LocalPlayer(account) ? TakeLeft(account, out, max) : 0;
}

#ifdef AL_DEV
void TestWhy(uint32_t entity, bool boss) { g_testWhy = entity, g_testWhyBoss = boss; }
#endif

bool LocalWhy(std::string& line)
{
    uint64_t account = 0;
    return g_anyWhySaid.load() && Hosting() && LocalPlayer(account) && TakeWhy(account, line);
}

bool LocalPause(bool on)
{
    uint64_t account = 0;
    if (!Hosting() || !LocalPlayer(account))
        return false;
    SetPaused(account, on);
    return true;
}

// The settings, asked for or changed by the player's game itself (Kiln's page): the answer ends in a tab, for that
// game's Auto Loot to keep out of the chat.
static bool HiddenSettings(const char* text, size_t length, uint64_t sender, std::vector<std::string>& answers)
{
    if (!HandleChat(text, length, sender, answers)) return false;
    for (std::string& answer : answers) answer += '\t';
    return true;
}

bool HandleHidden(const char* text, size_t length, uint64_t sender, std::vector<std::string>& answers)
{
    static const char kOn[] = "/loot pause on", kOff[] = "/loot pause off";
    const bool on = length == sizeof(kOn) - 1 && !memcmp(text, kOn, length);
    const bool off = length == sizeof(kOff) - 1 && !memcmp(text, kOff, length);
    if (!g_ready)
        return false;
    if (on || off) {
        SetPaused(sender, on);
        return true;
    }
    if (length < 6 || memcmp(text, "/loot ", 6)) return HiddenSettings(text, length, sender, answers);
    // The window's own questions about the player's item list.
    if (lists::Command(std::string_view(text + 6, length - 6), sender, answers)) return true;
    return HiddenSettings(text, length, sender, answers);
}

bool HandleChat(const char* text, size_t length, uint64_t sender, std::vector<std::string>& answers)
{
    if (!g_ready || length < 5 || _strnicmp(text, "/loot", 5) != 0 || (length > 5 && text[5] != ' '))
        return false;
    std::string line(text, length);
    Answer(line.c_str() + 5, sender, answers);
    return true;
}

void Restore()
{
    if (!g_ready)
        return;
    for (Site& s : g_sites)
        Write(s.at + s.length - 4, &s.original, 4);
    Write(g_collectCall, g_collectOriginal, 5);
    Write(g_pullJump, g_pullOriginal, 6);
    Log("arealoot: game values restored");
}

void UseKept(const GreeneyeHost* host)
{
    g_kept = static_cast<Kept*>(host->keep("auto-loot.arealoot.2", sizeof(Kept)));
    itemdb::UseKept(host);
}

} // namespace arealoot
