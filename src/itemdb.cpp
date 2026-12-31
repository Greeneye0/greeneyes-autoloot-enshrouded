// ItemInfoLookup(item id, database) -> keen::ItemInfo*. The database is only known from the lookup's calls, so the
// lookup is hooked and every database it is asked for is remembered. Its items are a hash map: occupancy
// bits, capacity, ids (u32), ItemInfo* (layout_table.cpp finds them).
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <iterator>
#include "filters.h"
#include "finds.h"
#include "itemdb.h"
#include "layout_table.h"
#include "log.h"
#include "scan.h"
#include "taming_rule.h"

namespace itemdb {
namespace {

using al_layout::A;
using LookupFn = uint8_t* (*)(uint32_t item, void* db);
LookupFn g_original = nullptr;

constexpr int kMaxDbs = 8;
std::atomic<void*> g_dbsLocal[kMaxDbs];
std::atomic<void*>* g_dbs = g_dbsLocal;

uint8_t* LookupHook(uint32_t item, void* db)
{
    uint8_t* info = g_original(item, db);
    greeneye::Lease lease; // an older generation only calls on
    if (lease && info && db) {
        for (int i = 0; i < kMaxDbs; ++i) {
            void* seen = g_dbs[i].load(std::memory_order_relaxed);
            if (seen == db) break;
            if (!seen) {
                void* expected = nullptr;
                if (g_dbs[i].compare_exchange_strong(expected, db) || expected == db) break;
            }
        }
    }
    return info;
}

const uint8_t* LookupIn(uint32_t item, void* db)
{
    __try {
        const uint8_t* info = g_original(item, db);
        return info && *reinterpret_cast<const uint32_t*>(info + A.itemId) == item ? info : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// The ids of one database into out (at most max); how many there are.
size_t Ids(void* db, uint32_t* out, size_t max)
{
    size_t n = 0;
    __try {
        auto map = static_cast<uint8_t*>(db) + A.itemMap;
        auto bits = *reinterpret_cast<uint64_t**>(map + A.itemMapBits);
        const uint64_t capacity = *reinterpret_cast<uint64_t*>(map + A.itemMapCapacity);
        auto keys = *reinterpret_cast<uint32_t**>(map + A.itemMapIds);
        if (!bits || !keys || capacity > (1u << 20) || (capacity & (capacity - 1))) return 0;
        for (uint64_t slot = 0; slot < capacity && n < max; ++slot)
            if ((bits[slot >> 6] >> (slot & 63) & 1) && keys[slot]) out[n++] = keys[slot];
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
    return n;
}

} // namespace

void UseKept(const GreeneyeHost* host)
{
    if (void* kept = host->keep("auto-loot.itemdbs", sizeof(g_dbsLocal)))
        g_dbs = static_cast<std::atomic<void*>*>(kept);
}

bool Init()
{
    if (!A.items) return false;
    g_original = reinterpret_cast<LookupFn>(InstallItemLookupHook(A.itemLookup, reinterpret_cast<void*>(&LookupHook)));
    Log(g_original ? "items: database lookup hooked" : "items: the lookup could not be hooked; no item categories or names");
    return g_original != nullptr;
}

const uint8_t* Info(uint32_t item)
{
    if (!item || !g_original) return nullptr;
    for (int i = 0; i < kMaxDbs; ++i) {
        void* db = g_dbs[i].load(std::memory_order_relaxed);
        if (!db) break;
        if (const uint8_t* info = LookupIn(item, db)) return info;
    }
    return nullptr;
}

int Category(uint32_t item)
{
    const uint8_t* info = Info(item);
    if (!info) return -1;
    __try {
        return info[A.itemCategory];
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool DebugName(uint32_t item, char* out, size_t size)
{
    const uint8_t* info = Info(item);
    if (!info || !size) return false;
    __try {
        // keen::BlobString: an offset from the field itself, and a length
        const uint8_t* at = info + A.itemDebugName;
        const int32_t offset = *reinterpret_cast<const int32_t*>(at);
        const uint32_t length = *reinterpret_cast<const uint32_t*>(at + 4);
        if (!offset || !length || length >= size) return false;
        memcpy(out, at + offset, length);
        out[length] = 0;
        for (uint32_t i = 0; i < length; ++i)
            if (static_cast<unsigned char>(out[i]) < 0x20) return false;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int Kind(uint32_t item)
{
    char name[256];
    return filters::KindOf(item, Category(item), DebugName(item, name, sizeof(name)) ? std::string_view(name) : std::string_view());
}

// Flags and level range of an item, guarded.
bool SalvageFacts(const uint8_t* info, bool& can, int& level)
{
    __try {
        const uint32_t flags = *reinterpret_cast<const uint32_t*>(info + A.itemFlags);
        can = (flags >> A.flagSalvageable & 1) && !(flags >> A.flagTwitch & 1);
        const uint32_t top = *reinterpret_cast<const uint32_t*>(info + A.itemMaxLevel);
        level = top <= 255 ? static_cast<int>(top) : 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Salvageable(uint32_t item)
{
    if (std::binary_search(std::begin(kUnique), std::end(kUnique), item)) return false; // gone for good, and there is no second one
    const uint8_t* info = A.salvaging ? Info(item) : nullptr;
    bool can = false;
    int level = 0;
    return info && SalvageFacts(info, can, level) && can;
}

bool Levelled(uint32_t item)
{
    const uint8_t* info = A.salvaging ? Info(item) : nullptr;
    bool can = false;
    int level = 0;
    return info && SalvageFacts(info, can, level) && level > 1;
}

bool TamingBait(uint32_t item)
{
    const uint8_t* info = A.taming ? Info(item) : nullptr;
    if (!info) return false;
    __try {
        return taming::IsBait(info[A.itemCategory], static_cast<int>(A.animalFood), info + A.itemPlaced);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int TopGearLevel()
{
    static int top = 0;
    static size_t from = 0;
    std::vector<uint32_t> ids;
    if (!A.salvaging) return 0;
    if (top) return top;
    All(ids);
    if (ids.empty() || ids.size() == from) return top;
    from = ids.size();
    for (uint32_t id : ids) {
        const uint8_t* info = Info(id);
        bool can = false;
        int level = 0;
        if (info && SalvageFacts(info, can, level) && can && level > top) top = level;
    }
    if (top) Log("items: salvageable gear goes up to level %d", top);
    return top;
}

#ifdef AL_DEV
std::string SalvageKinds()
{
    std::vector<uint32_t> ids;
    All(ids);
    int can[18] = {}, all[18] = {}, levels[18] = {};
    for (uint32_t id : ids) {
        const uint8_t* info = Info(id);
        bool yes = false;
        int level = 0, c = Category(id);
        if (!info || !SalvageFacts(info, yes, level)) continue;
        if (c < 0 || c > 16) c = 17;
        ++all[c], can[c] += yes;
        if (yes && level > levels[c]) levels[c] = level;
    }
    std::string out;
    for (int c = 0; c < 18; ++c)
        if (all[c]) out += "category " + std::to_string(c) + ": " + std::to_string(can[c]) + " of " + std::to_string(all[c]) + ", top level " + std::to_string(levels[c]) + "; ";
    return out;
}
#endif

void All(std::vector<uint32_t>& out)
{
    out.clear();
    std::vector<uint32_t> ids(1u << 16);
    for (int i = 0; i < kMaxDbs; ++i) {
        void* db = g_dbs[i].load();
        if (!db) break;
        const size_t n = Ids(db, ids.data(), ids.size());
        if (n > out.size()) out.assign(ids.begin(), ids.begin() + n);
    }
}

} // namespace itemdb
