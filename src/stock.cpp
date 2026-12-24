// Counting items on the host. Everything a player or a chest holds sits in "page" entities: the player's or chest's
// InventorySetup links up to 16 of them, each with an Inventory of 8 stacks {item id, count, instance}. The rows of the
// backpack a player wears are linked by the backpack (bag_pages.h).
//
// Which containers are the players' storage: InventorySetup.inventoryFlags has 0x04 and 0x08 (all the storage chests a
// player can build, the magic ones too), or 0x04 on one of the old chests, whose template is named "...Storage...".
// 0x08 alone are production stations, feeders and showcases; world chests, corpses and lost backpacks have none.
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include "bag_pages.h"
#include "ecs.h"
#include "layout_table.h"
#include "log.h"
#include "salvage.h"
#include "stock.h"

namespace stock {
namespace {

using al_layout::A;
constexpr uint32_t kInventory = ecs::Id("keen::ecs::Inventory");
constexpr uint32_t kInventorySetup = ecs::Id("keen::ecs::InventorySetup");
constexpr uint32_t kBaseId = ecs::Id("keen::ecs::BaseIdComponent");
constexpr uint32_t kPlayerInput = ecs::Id("keen::ecs::PlayerInput");
constexpr uint32_t kTriggerShape = ecs::Id("keen::ecs::TriggerShape");
constexpr int kLinks = 16, kStacks = 8;
enum : uint8_t { kCustomization = 1, kEquipment = 2 }; // keen::InventoryCategory: worn, not carried

constexpr ULONGLONG kBagMs = 400;       // a player's bags are read again after this
constexpr ULONGLONG kRestMs = 3000;     // between two walks over the world
constexpr uint64_t kSliceSlots = 4096;  // entity slots a pass looks at

struct Found {
    uint32_t item, count;
};

// The stacks of one page into out[n...]. Fault guarded by the callers.
int ReadPage(void* world, uint32_t entity, uint16_t inventoryType, Found* out, int n, int max)
{
    const uint8_t* page = ecs::ComponentOf(ecs::RecordIn(world, entity), inventoryType);
    for (int s = 0; page && s < kStacks; ++s) {
        auto stack = reinterpret_cast<const uint32_t*>(page + s * 12);
        if (stack[0] && stack[1] && stack[1] < 100000000 && n < max) out[n++] = {stack[0], stack[1]};
    }
    return n;
}

// The stacks of a chest's pages into out (at most max). Fault guarded by the callers.
int ReadPages(void* world, const uint8_t* setup, uint16_t inventoryType, Found* out, int max)
{
    int n = 0;
    auto links = reinterpret_cast<const uint32_t*>(setup + A.links);
    for (int i = 0; i < kLinks; ++i)
        if (links[i]) n = ReadPage(world, links[i], inventoryType, out, n, max);
    return n;
}

int ReadBag(uint64_t* ctx, uint32_t player, Found* out, int max)
{
    __try {
        const uint16_t setupType = ecs::TypeIndex(ctx, kInventorySetup), inventoryType = ecs::TypeIndex(ctx, kInventory);
        const uint8_t* setup = ecs::ComponentOf(ecs::WorldRecord(ctx, player), setupType);
        if (!setup) return -1;
        auto* world = reinterpret_cast<void*>(ctx[0]);
        bag_pages::List pages;
        bag_pages::Collect(setup, A.links, A.linkCategories, [&](uint32_t e) { return ecs::ComponentOf(ecs::RecordIn(world, e), setupType); }, pages);
        int n = 0;
        for (int i = 0; i < pages.count; ++i)
            if (pages.at[i].category != kCustomization && pages.at[i].category != kEquipment)
                n = ReadPage(world, pages.at[i].entity, inventoryType, out, n, max);
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

struct BagSlot {
    uint32_t player = 0;
    uint64_t account = 0;
    ULONGLONG at = 0;
    std::shared_ptr<const Bag> bag;
};
BagSlot g_bags[32];
struct AskSlot {
    uint64_t account = 0;
    ULONGLONG until = 0;
};
AskSlot g_asked[16];
std::atomic<ULONGLONG> g_askedUntil{0};
std::mutex g_bagLock;

// A walk over one world's entity table, a slice at a time. A game that hosts runs two worlds (the server's and its own
// prediction), so two walks; the one that found more chests is the one that counts.
struct Walk {
    void* world = nullptr;
    uint64_t capacity = 0, slot = 0;
    ULONGLONG doneAt = 0, usedAt = 0;
    std::shared_ptr<Bases> building;
    std::shared_ptr<const Bases> done;
    uint32_t loggedChests = UINT32_MAX;
    size_t loggedZones = 0;
    ULONGLONG loggedAt = 0;
    int finished = 0;                    // how many walks over this world came to their end
    std::vector<Bases::Zone> everyZone;  // of all of them
};
Walk g_walks[2];
constexpr int kSureOfZones = 3;          // walks, about 3 s apart: a world that is still loading may lack an altar at first
constexpr ULONGLONG kOtherWorldMs = 10000; // not walked for this long: the next world may lie at the same address
std::mutex g_walkLock;
std::shared_ptr<const Bases> g_latest;
std::mutex g_latestLock;
std::atomic<int> g_faults{0};

// The data entities of what a container's pages hold (only gear has one). Fault guarded by the callers.
int ReadPieces(void* world, const uint8_t* setup, uint16_t inventoryType, uint32_t* out, int max)
{
    int n = 0;
    auto links = reinterpret_cast<const uint32_t*>(setup + A.links);
    for (int i = 0; i < kLinks; ++i) {
        const uint8_t* page = links[i] ? ecs::ComponentOf(ecs::RecordIn(world, links[i]), inventoryType) : nullptr;
        for (int s = 0; page && s < kStacks; ++s) {
            auto stack = reinterpret_cast<const uint32_t*>(page + s * 12);
            if (stack[0] && stack[1] && stack[2] && n < max) out[n++] = stack[2];
        }
    }
    return n;
}

bool NamedStorage(const uint8_t* record)
{
    auto from = *reinterpret_cast<uint8_t* const*>(record + A.recordTemplate); // the template: GUID, then its name
    if (!from) return false;
    auto text = *reinterpret_cast<const char* const*>(from + A.templateName);
    const uint64_t length = *reinterpret_cast<const uint64_t*>(from + A.templateName + 8);
    static constexpr char kWord[] = "storage";
    if (!text || length < 7 || length > 200) return false;
    for (uint64_t i = 0; i + 7 <= length; ++i) {
        int k = 0;
        while (k < 7 && (text[i + k] | 0x20) == kWord[k]) ++k;
        if (k == 7) return true;
    }
    return false;
}

struct Slice {
    static constexpr int kMax = 4096;
    Found items[kMax];
    int itemCount;
    uint32_t pieces[kMax]; // gear lying in anything players own (chests, showcases, stations, their bags)
    int pieceCount;
    Bases::Zone zones[64];
    int zoneCount;
    uint32_t chests;
    uint64_t next;     // the slot to go on from
    uint64_t capacity; // the table's size now
};

void Turn(const float q[4], const float v[3], float out[3]) // v turned by the quaternion x, y, z, w
{
    const float tx = 2 * (q[1] * v[2] - q[2] * v[1]), ty = 2 * (q[2] * v[0] - q[0] * v[2]), tz = 2 * (q[0] * v[1] - q[1] * v[0]);
    out[0] = v[0] + q[3] * tx + q[1] * tz - q[2] * ty;
    out[1] = v[1] + q[3] * ty + q[2] * tx - q[0] * tz;
    out[2] = v[2] + q[3] * tz + q[0] * ty - q[1] * tx;
}

// A base's building zone, as the game's add_buildzones_server works it out: the altar's TriggerShape (its ranges are
// half the size) around the altar's place, a quarter of a meter in on x and z; the box around it once turned.
bool ZoneOf(const uint8_t* shape, const uint8_t* transform, Bases::Zone& out)
{
    float half[3], q[4], turn[4], local[3], world[3];
    memcpy(half, shape + A.zoneRange, sizeof(half));
    memcpy(local, shape + A.zoneOffsetLocal, sizeof(local));
    memcpy(world, shape + A.zoneOffsetWorld, sizeof(world));
    memcpy(turn, shape + A.zoneOffsetTurn, sizeof(turn));
    memcpy(q, transform + A.orientation, sizeof(q));
    if (shape[A.zoneShape] != A.zoneBox) half[1] = half[2] = half[0]; // a sphere
    for (float h : half)
        if (!(h > 1 && h < 1000)) return false;
    const float inset[3] = {0.25f + local[0], local[1], 0.25f + local[2]};
    float centre[3], size[3] = {};
    Turn(q, inset, centre);
    for (int axis = 0; axis < 3; ++axis) {
        float edge[3] = {}, a[3], b[3];
        edge[axis] = half[axis];
        Turn(turn, edge, a);
        Turn(q, a, b);
        for (int i = 0; i < 3; ++i) size[i] += b[i] < 0 ? -b[i] : b[i];
    }
    auto p = reinterpret_cast<const int64_t*>(transform);
    for (int i = 0; i < 3; ++i) {
        const float at = static_cast<float>(p[i] * 2.3283064365386963e-10) + centre[i] + world[i];
        out.lo[i] = at - size[i];
        out.hi[i] = at + size[i];
    }
    return size[0] > 1 && size[1] > 1 && size[2] > 1;
}

// Looks at slots [from, from + kSliceSlots) into out; false when it faulted. Plain data only (no unwinding here).
bool ReadSlice(uint64_t* ctx, uint64_t from, Slice& out)
{
    out.itemCount = out.zoneCount = out.pieceCount = 0;
    out.chests = 0;
    out.next = from;
    out.capacity = 0;
    __try {
        ecs::Entities all;
        if (!ecs::EntitiesOf(reinterpret_cast<void*>(ctx[0]), all)) return false;
        const uint16_t setupType = ecs::TypeIndex(ctx, kInventorySetup), inventoryType = ecs::TypeIndex(ctx, kInventory);
        const uint16_t baseType = A.zones ? ecs::TypeIndex(ctx, kBaseId) : uint16_t(0xffff);
        const uint16_t playerType = ecs::TypeIndex(ctx, kPlayerInput);
        const uint16_t shapeType = ecs::TypeIndex(ctx, kTriggerShape), transformType = ecs::TypeIndex(ctx, ecs::kCurrentTransform);
        const uint64_t capacity = out.capacity = all.capacity;
        const uint64_t end = from + kSliceSlots < capacity ? from + kSliceSlots : capacity;
        uint64_t slot = from;
        for (; slot < end; ++slot) {
            if (!(slot & 63) && !all.bits[slot >> 6]) {
                slot += 63;
                continue;
            }
            if (!all.Used(slot)) continue;
            uint8_t* record = all.records[slot];
            if (!record) continue;
            if (out.zoneCount == static_cast<int>(std::size(out.zones))) break; // full: this slot is first next time
            if (const uint8_t* setup = ecs::ComponentOf(record, setupType)) {
                const uint8_t flags = setup[A.inventoryFlags];
                if (out.pieceCount > Slice::kMax - kLinks * kStacks) break; // full: this slot is first next time
                if ((flags & 0x0c) == 0x0c || ((flags & 0x04) && NamedStorage(record))) {
                    if (out.itemCount > Slice::kMax - kLinks * kStacks) break; // full: this slot is first next time
                    out.itemCount += ReadPages(reinterpret_cast<void*>(ctx[0]), setup, inventoryType, out.items + out.itemCount,
                                               Slice::kMax - out.itemCount);
                    ++out.chests;
                }
                // what lies in there is somebody's (corpses and world chests have no flags; a player's bags are salvage.cpp's)
                if (flags && !ecs::ComponentOf(record, playerType)) {
                    out.pieceCount += ReadPieces(reinterpret_cast<void*>(ctx[0]), setup, inventoryType, out.pieces + out.pieceCount,
                                                 Slice::kMax - out.pieceCount);
                }
            }
            const uint8_t* base = ecs::ComponentOf(record, baseType);
            if (!base) continue;
            const uint8_t* shape = ecs::ComponentOf(record, shapeType);
            const uint8_t* transform = ecs::ComponentOf(record, transformType);
            if (shape && transform && ZoneOf(shape, transform, out.zones[out.zoneCount])) out.zones[out.zoneCount++].abandoned = base[A.abandoned] != 0;
        }
        out.next = slot < capacity ? slot : capacity;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The worlds whose first walk is not done yet (until: 0 once it is), for Counting on any player's pass.
struct FirstWalk {
    std::atomic<const void*> world{nullptr};
    std::atomic<ULONGLONG> until{0};
};
FirstWalk g_first[2]; // as g_walks

void Publish(Walk& w, ULONGLONG now)
{
    g_first[&w - &g_walks[0]].until = 0;
    w.done = w.building;
    w.building.reset();
    w.slot = 0;
    w.doneAt = now;
    ++w.finished;
    for (const Bases::Zone& z : w.done->zones)
        if (std::none_of(w.everyZone.begin(), w.everyZone.end(), [&](const Bases::Zone& old) { return !memcmp(old.lo, z.lo, sizeof(z.lo)) && !memcmp(old.hi, z.hi, sizeof(z.hi)); }))
            w.everyZone.push_back(z);
    // the first look, and later ones that found more or fewer (at most once a minute: a world loads bit by bit)
    if ((w.done->chests != w.loggedChests || w.done->zones.size() != w.loggedZones) &&
        (now - w.loggedAt >= 60000 || (w.loggedChests == 0 && w.done->chests))) {
        w.loggedChests = w.done->chests;
        w.loggedZones = w.done->zones.size();
        w.loggedAt = now;
        uint64_t total = 0;
        for (auto& [id, count] : w.done->items) total += count;
        Log("count: world %p has %u storage chests with %llu items of %zu kinds, %zu bases", w.world, w.done->chests,
            static_cast<unsigned long long>(total), w.done->items.size(), w.done->zones.size());
#ifdef AL_DEV
        for (const Bases::Zone& z : w.done->zones)
            Log("count: base zone %.1f %.1f %.1f to %.1f %.1f %.1f", z.lo[0], z.lo[1], z.lo[2], z.hi[0], z.hi[1], z.hi[2]);
#endif
    }
    const Walk* best = &w;
    for (const Walk& other : g_walks)
        if (other.done && now - other.usedAt < 10000 && other.done->chests > best->done->chests) best = &other;
    std::lock_guard<std::mutex> lock(g_latestLock);
    g_latest = best->done;
}

} // namespace

std::shared_ptr<const Bases> AllBases()
{
    std::lock_guard<std::mutex> lock(g_latestLock);
    return g_latest;
}

Keep KeepOut(const void* world)
{
    Keep keep;
    if (!A.zones) return keep;
    std::lock_guard<std::mutex> lock(g_walkLock);
    const ULONGLONG now = GetTickCount64();
    for (const Walk& w : g_walks) {
        if (!w.world || now - w.usedAt > kOtherWorldMs) continue;
        if (w.finished < kSureOfZones) return Keep{};
        keep.known |= w.world == world;
        keep.zones.insert(keep.zones.end(), w.everyZone.begin(), w.everyZone.end());
    }
    return keep;
}

void Step(uint64_t* ctx)
{
    if (!A.limits || g_faults.load() >= 3 || !A.world) return;
    std::unique_lock<std::mutex> lock(g_walkLock, std::try_to_lock);
    if (!lock) return; // another player's pass is at it
    const ULONGLONG now = GetTickCount64();
    void* world = reinterpret_cast<void*>(ctx[0]);
    Walk* w = nullptr;
    for (Walk& each : g_walks)
        if (each.world == world) w = &each;
    if (!w || now - w->usedAt > kOtherWorldMs) {
        if (!w) w = g_walks[0].usedAt <= g_walks[1].usedAt ? &g_walks[0] : &g_walks[1];
        *w = Walk{};
        w->world = world;
        g_first[w - &g_walks[0]].until = now + 20000;
        g_first[w - &g_walks[0]].world = world;
    }
    w->usedAt = now;
    if (!w->building) {
        if (w->done && now - w->doneAt < kRestMs) return;
        w->building = std::make_shared<Bases>();
        w->slot = 0;
        w->capacity = 0;
    }
    static Slice slice; // under g_walkLock
    if (!ReadSlice(ctx, w->slot, slice)) {
        w->building.reset();
        w->doneAt = now;
        if (++g_faults == 3) Log("count: reading the bases' storage failed; limits count the backpack only");
        return;
    }
    if (w->capacity && slice.capacity != w->capacity) { // the table grew: every entity moved
        w->building.reset();
        return;
    }
    w->capacity = slice.capacity;
    w->slot = slice.next;
    for (int i = 0; i < slice.itemCount; ++i) w->building->items[slice.items[i].item] += slice.items[i].count;
    w->building->zones.insert(w->building->zones.end(), slice.zones, slice.zones + slice.zoneCount);
    w->building->chests += slice.chests;
    salvage::Stored(*static_cast<void**>(world), slice.pieces, slice.pieceCount);
    if (w->slot >= w->capacity) Publish(*w, now);
}

bool Counting(const void* world)
{
    if (!A.limits || g_faults.load() >= 3 || !A.world) return false;
    for (const FirstWalk& f : g_first)
        if (f.world.load() == world) return GetTickCount64() < f.until.load();
    return true; // another world's walk had the turn: this one's begins with the next pass
}

void Ask(uint64_t account)
{
    std::lock_guard<std::mutex> lock(g_bagLock);
    AskSlot* slot = &g_asked[0];
    for (AskSlot& a : g_asked) {
        if (a.account == account) {
            slot = &a;
            break;
        }
        if (a.until < slot->until) slot = &a;
    }
    *slot = {account, GetTickCount64() + 15000};
    g_askedUntil = slot->until;
}

bool Asked(uint64_t account)
{
    const ULONGLONG now = GetTickCount64();
    if (now >= g_askedUntil.load()) return false;
    std::lock_guard<std::mutex> lock(g_bagLock);
    for (const AskSlot& a : g_asked)
        if (a.account == account && now < a.until) return true;
    return false;
}

std::shared_ptr<const Bag> LastBag(uint64_t account)
{
    std::lock_guard<std::mutex> lock(g_bagLock);
    for (const BagSlot& s : g_bags)
        if (account && s.account == account) return s.bag;
    return nullptr;
}

std::shared_ptr<const Bag> BagOf(uint64_t* ctx, uint32_t player, uint64_t account)
{
    static const auto kNone = std::make_shared<const Bag>();
    if (!A.limits || !player || !A.world) return kNone;
    const ULONGLONG now = GetTickCount64();
    {
        std::lock_guard<std::mutex> lock(g_bagLock);
        for (BagSlot& s : g_bags)
            if (s.player == player && s.account == account && s.bag && now - s.at < kBagMs) return s.bag;
    }
    Found found[bag_pages::kMaxPages * kStacks];
    const int n = ReadBag(ctx, player, found, bag_pages::kMaxPages * kStacks);
    auto bag = std::make_shared<Bag>();
    bag->sum = 0x811c9dc5u;
    for (int i = 0; i < n; ++i) {
        bag->items[found[i].item] += found[i].count;
        bag->sum = ((bag->sum ^ found[i].item) * 0x01000193u ^ found[i].count) * 0x01000193u;
    }
    std::lock_guard<std::mutex> lock(g_bagLock);
    BagSlot* slot = &g_bags[0];
    for (BagSlot& s : g_bags) {
        if (s.player == player || (account && s.account == account)) {
            slot = &s;
            break;
        }
        if (s.at < slot->at) slot = &s;
    }
    *slot = {player, account, now, bag};
    return bag;
}

} // namespace stock
