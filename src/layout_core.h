#pragma once
// The loot system's own numbers (layout_table.h, the first half of Layout), read out of its code by what the instructions
// do, never by where they stand. Included by layout_table.cpp only.
#include "layout_table.h"

namespace al_layout {
namespace core {

// A function's code, read whole.
struct Code {
    uint8_t* fn = nullptr;
    std::vector<uint8_t> b;

    bool Is(size_t at, std::initializer_list<int> pattern) const // -1: any byte
    {
        if (at + pattern.size() > b.size()) return false;
        for (int want : pattern) {
            if (want >= 0 && b[at] != want) return false;
            ++at;
        }
        return true;
    }
    template <class T> T Read(size_t at) const
    {
        T v{};
        if (at + sizeof(T) <= b.size()) memcpy(&v, &b[at], sizeof(T));
        return v;
    }
};

inline Code BodyOf(const layout::Table& t, uint8_t* fn)
{
    Code c;
    if (!fn) return c;
    c.fn = fn;
    const auto& src = t.Src();
    const size_t room = (std::min)(size_t(0x4000), size_t(src.base + src.size - fn));
    const uint8_t* owner = t.FunctionOf(fn);
    size_t n = 0;
    if (!owner) n = (std::min)(room, size_t(0x100)); // a leaf without an entry in the function table
    while (owner && n < room && t.FunctionOf(fn + n) == owner) ++n;
    c.b.resize(n);
    src.read(fn, c.b.data(), n);
    return c;
}

constexpr size_t kNone = ~size_t(0);

// The one place in [from, to) that match accepts (none or several: kNone).
template <class F> size_t Only(size_t from, size_t to, F match)
{
    size_t found = kNone;
    for (size_t i = from; i < to; ++i) {
        if (!match(i)) continue;
        if (found != kNone) return kNone;
        found = i;
    }
    return found;
}
template <class F> size_t First(size_t from, size_t to, F match)
{
    for (size_t i = from; i < to; ++i)
        if (match(i)) return i;
    return kNone;
}
template <class F> size_t Last(size_t from, size_t to, F match)
{
    for (size_t i = to; i > from; --i)
        if (match(i - 1)) return i - 1;
    return kNone;
}

// A base register an operand may have when it is not the stack (rm 4 has a SIB byte, 5 is rbp).
inline bool Plain(uint8_t modrm) { return (modrm & 7) != 4 && (modrm & 7) != 5; }

// "movss xmm<reg>, [rip + d]" at i, or length 0.
inline Load LoadAt(const layout::Table& t, const Code& c, size_t i, int& reg)
{
    if (i + 9 > c.b.size() || c.b[i] != 0xF3) return {};
    size_t k = i + 1;
    int high = 0;
    if ((c.b[k] & 0xF0) == 0x40) high = c.b[k++] & 4 ? 8 : 0;
    if (c.b[k] != 0x0F || c.b[k + 1] != 0x10 || (c.b[k + 2] & 0xC7) != 5) return {};
    reg = high | (c.b[k + 2] >> 3 & 7);
    Load load{c.fn + i, uint32_t(k + 7 - i), c.Read<int32_t>(k + 3), 0};
    const uint8_t* from = load.at + load.length + load.disp;
    const auto& src = t.Src();
    if (from < src.base || from + 4 > src.base + src.size) return {};
    src.read(from, &load.vanilla, 4);
    return load;
}

// The bytes of a function that pattern matches exactly once, as At's anchor; null otherwise.
inline uint8_t* InBody(const layout::Table& t, const Code& c, const char* pattern)
{
    uint8_t* hit = nullptr;
    return c.fn && t.CountIn(c.fn, c.b.size(), pattern, &hit) == 1 ? hit : nullptr;
}

inline uint64_t InFn(layout::Table& t, const char* name, const char* features, const Code& c, const char* pattern, int index, int width,
                     uint64_t lo, uint64_t hi)
{
    return t.At(name, features, InBody(t, c, pattern), 0, pattern, index, width, lo, hi);
}

constexpr char kEntityIdOf[] = "8B 41 08 4C 8B C2 85 C0 75 ?? 89 02 48 8B C2 C3 8D 50 FF 48 8B 01 48 03 D2 48 8B 88 ?? 08 00 00 8B 04 D1";
constexpr char kAllocEvent[] = "48 83 EC 28 4C 8B D9 41 81 F8 00 01 00 00";
constexpr char kKnowledgeOps[] = "48 89 5C 24 18 48 89 7C 24 20 41 56 48 83 EC 30 4C 8B F1 41 8B D9";
// (what a player may do: record = table + (id - 1) * 0xa0; only its own when the record's id is that player's)
constexpr char kPlayerMay[] = "8D 42 FF 3D ?? ?? 00 00 77 ?? 4C 8D 0C 80 49 C1 E1 ?? 43 39 14 01 75 ?? 43 0F B6 84 01 ?? ?? 00 00";
constexpr char kComponent[] = "48 89 5C 24 08 48 89 74 24 10 44 89 4C 24 20 57 48 83 EC 20 48 8D BA ?? ?? 00 00";
constexpr char kTypeMaps[] = "48 8D 4B ?? 44 89 8D ?? ?? 00 00 E8 ?? ?? ?? ?? 48 85 C0 75 ?? 48 8D 8B ?? ?? 00 00";
// an entity's record in the world: mov rax, [world]; mov rbx, [rax + storage]; lea rcx, [rbx + map]; call find; cmp rax, [rbx + capacity]
constexpr char kGetEntity[] = "40 53 48 83 EC 20 48 8B 01 89 54 24 38 48 8D 54 24 38 48 8B 58 ?? 48 8D 8B ?? ?? 00 00 E8 ?? ?? ?? ?? 48 3B 83 ?? ?? 00 00 "
                              "73 ?? 48 8B 8B ?? ?? 00 00 48 8D 04 C1 48 85 C0 74 ?? 48 8B 00 48 83 C4 20 5B C3 33 C0 48 83 C4 20 5B C3 CC CC CC CC 40 53";

// How far it reaches, and where it decides whether an item flies in: no radius of ours without all of them.
inline void Reach(layout::Table& t, const Code& c, size_t query, size_t alloc)
{
    t.Declare("reach", "picking up loose items from farther away");
    const char* f = "reach";
    const uint8_t* base = t.Src().base;
    auto put = [&](const char* name, const Load& load, float lo, float hi, const char* why) {
        const bool ok = load.length && load.vanilla >= lo && load.vanilla <= hi;
        t.Derived(name, f, ok ? int64_t(load.at - base) : -1, why);
        t.Derived((std::string(name) + ".value").c_str(), f, ok ? int64_t(load.vanilla * 1000 + 0.5f) : -1, why); // in millimeters
        return ok ? load : Load{};
    };
    // the box of its search: the only number of 1 to 100 it loads before searching
    int reg = 0;
    const size_t box = query == kNone ? kNone : Only(0, query, [&](size_t i) {
        const Load l = LoadAt(t, c, i, reg);
        return l.length && l.vanilla >= 1 && l.vanilla <= 100;
    });
    A.box = put("loot.box", box == kNone ? Load{} : LoadAt(t, c, box, reg), 1, 100, "no single box size before the search");
    // which reach an item gets: movaps xmm, special; jmp; movaps xmm, usual; comiss
    const size_t pick = Only(0, c.b.size(), [&](size_t i) { return c.Is(i, {0x41, 0x0F, 0x28, -1, 0xEB, 0x04, 0x41, 0x0F, 0x28, -1, 0x0F, 0x2F, -1}); });
    auto into = [&](int want) {
        const size_t at = Only(0, c.b.size(), [&](size_t i) {
            int r = 0;
            return LoadAt(t, c, i, r).length && r == want;
        });
        int r = 0;
        return at == kNone ? Load{} : LoadAt(t, c, at, r);
    };
    const char* why = "the choice between the two reaches is made in another way";
    A.radiusSpecial = put("loot.radius.special", pick == kNone ? Load{} : into(8 | (c.b[pick + 3] & 7)), 0.1f, 50, why);
    A.radius = put("loot.radius", pick == kNone ? Load{} : into(8 | (c.b[pick + 9] & 7)), 0.1f, 50, why);
    // "near enough? then take it, else let it fly": the only comiss + jbe between that and the first event
    const size_t pull = pick == kNone || alloc == kNone ? kNone : Only(pick + 13, alloc, [&](size_t i) {
        return c.Is(i, {0x0F, 0x2F, -1, 0x0F, 0x86}) && c.b[i + 2] >= 0xC0;
    });
    A.pullJump = pull == kNone ? nullptr : c.fn + pull + 3;
    t.Derived("loot.pull", f, A.pullJump ? int64_t(A.pullJump - base) : -1, "no single check for flying in");
    // its one caller: call collecting; movzx edx, al; lea rcx, [rbp + n]; call the system
    uint8_t* text = nullptr;
    size_t size = 0;
    uint8_t* found = nullptr;
    int count = 0;
    if (c.fn && t.Section(".text", text, size)) {
        std::vector<uint8_t> all(size);
        t.Src().read(text, all.data(), size);
        for (size_t i = 12; i + 5 <= size; ++i) {
            if (all[i] != 0xE8) continue;
            int32_t rel;
            memcpy(&rel, &all[i + 1], 4);
            if (text + i + 5 + rel != c.fn || all[i - 12] != 0xE8) continue;
            static const uint8_t between[] = {0x0F, 0xB6, 0xD0, 0x48, 0x8D, 0x4D};
            if (memcmp(&all[i - 7], between, sizeof(between)) == 0) found = text + i - 12, ++count;
        }
    }
    A.collectCall = count == 1 ? found : nullptr;
    t.Derived("loot.collectCall", f, A.collectCall ? int64_t(A.collectCall - base) : -1, "the loot system is not called the way it was");
}

// The context's slots: which pointers it hands to the functions the mod calls itself.
inline void Slots(layout::Table& t, const Code& c, size_t query, size_t knowledge, size_t alloc)
{
    auto slot = [&](const char* name, const char* f, size_t at, const char* guard, int width) {
        const uint64_t v = t.At(name, f, at == kNone ? nullptr : c.fn + at, 0, guard, 3, width, 8, 0x4000);
        t.Check(name, v % 8 == 0, "not a pointer's place");
        return v / 8;
    };
    auto r8 = [&](size_t end) { // the last "mov r8, [context + n]" before a call: its third argument
        return end == kNone ? kNone : Last(end > 0x100 ? end - 0x100 : 0, end, [&](size_t i) {
            return i + 7 <= end && c.b[i] == 0x4C && c.b[i + 1] == 0x8B && (c.b[i + 2] & 0xF8) == 0x80 && Plain(c.b[i + 2]);
        });
    };
    constexpr char kR8[] = "4C 8B ?? ?? ?? 00 00", kRax[] = "48 8B ?? ?? ?? 00 00";
    A.ctxIndex = slot("loot.ctx.index", "world", r8(query), kR8, 4);
    A.ctxKnowledge = slot("loot.ctx.knowledge", "act", r8(knowledge), kR8, 4);
    // where the player stands: the pointer its first conversion from fixed point reads
    const size_t convert = First(0, c.b.size(), [&](size_t i) { return c.Is(i, {0xF3, 0x48, 0x0F, 0x2A}) && (c.b[i + 4] & 0xC7) != 0xC0; });
    const size_t position = convert == kNone ? kNone : Last(0, convert, [&](size_t i) {
        return c.b[i] == 0x48 && c.b[i + 1] == 0x8B && c.b[i + 2] >= 0x40 && c.b[i + 2] <= 0x47 && Plain(c.b[i + 2]);
    });
    A.ctxPosition = slot("loot.ctx.position", "world", position, "48 8B ?? ??", 1);
    // the event writer: the one pointer it fetches between letting an item fly and making its first event, and the two
    // getters it gives it to
    const size_t pull = A.pullJump ? size_t(A.pullJump - c.fn) : kNone;
    const size_t writer = pull == kNone || alloc == kNone ? kNone : Only(pull, alloc, [&](size_t i) {
        return c.b[i] == 0x48 && c.b[i + 1] == 0x8B && (c.b[i + 2] & 0xF0) == 0x80 && Plain(c.b[i + 2]);
    });
    A.ctxWriter = slot("loot.ctx.writer", "act", writer, kRax, 4);
    uint8_t *flags = nullptr, *queue = nullptr;
    int nFlags = 0, nQueue = 0;
    constexpr char kFlags[] = "0F B7 81 ?? ?? 00 00 C3", kQueue[] = "48 8B 81 ?? ?? 00 00 C3";
    for (size_t i = writer; writer != kNone && i < alloc; ++i) {
        uint8_t* to = c.b[i] == 0xE8 ? t.CallTarget(c.fn + i) : nullptr;
        if (!to || to + 8 > t.Src().base + t.Src().size) continue;
        if (t.CountIn(to, 8, kFlags) == 1) flags = to, ++nFlags;
        if (t.CountIn(to, 8, kQueue) == 1) queue = to, ++nQueue;
    }
    A.writerFlags = t.At("loot.writer.flags", "act", nFlags == 1 ? flags : nullptr, 0, kFlags, 3, 4, 8, 0x1000);
    A.writerQueue = t.At("loot.writer.queue", "act", nQueue == 1 ? queue : nullptr, 0, kQueue, 3, 4, 8, 0x1000);
    // what the search asks for: mov eax, [type]; mov [rsp + 20h], eax before the call
    A.pickupType = 0;
    const size_t type = query == kNone ? kNone : Last(query > 0x40 ? query - 0x40 : 0, query, [&](size_t i) { return c.Is(i, {0x8B, 0x05, -1, -1, -1, -1, 0x89, 0x44, 0x24, 0x20}); });
    if (type != kNone) {
        const uint8_t* from = c.fn + type + 6 + c.Read<int32_t>(type + 2);
        if (from > t.Src().base && from + 4 <= t.Src().base + t.Src().size) t.Src().read(from, &A.pickupType, 4);
    }
    t.Derived("loot.pickupType", "world", A.pickupType ? int64_t(A.pickupType) : -1, "the search's type is passed in another way");
}

// What the game itself notes about each player of the world (since the 2026-12-01 patch its loot system asks it).
inline void Permissions(layout::Table& t, const Code& c)
{
    t.Declare("permissions", "leaving visitors without loot, as the game does");
    const char* f = "permissions";
    uint8_t* may = t.Function("fn.playerMay", f, kPlayerMay);
    uint8_t* site = nullptr;
    const int calls = may && c.fn ? t.CallsIn(c.fn, may, &site, 1) : 0;
    size_t load = kNone;
    if (calls == 1) {
        const size_t end = size_t(site - c.fn);
        const size_t pass = Last(end > 0x40 ? end - 0x40 : 0, end, [&](size_t i) { return c.Is(i, {0x4C, 0x8B, 0xC3}); }); // mov r8, rbx
        if (pass != kNone) load = Last(0, pass, [&](size_t i) { return c.Is(i, {0x48, 0x8B, 0x9B, -1, -1, 0, 0}); });          // mov rbx, [context + n]
    }
    const uint64_t slot = t.At("loot.ctx.players", f, load == kNone ? nullptr : c.fn + load, 0, "48 8B 9B ?? ?? 00 00", 3, 4, 8, 0x4000);
    t.Check("loot.ctx.players", slot % 8 == 0, "not a pointer's place");
    A.ctxPlayers = slot / 8;
    const uint64_t shift = t.At("player.shift", f, may, 0, kPlayerMay, 17, 1, 1, 12);
    A.playerSize = uint64_t(5) << shift; // lea r9, [rax + rax * 4]; shl r9, shift
    A.playerMay = t.At("player.may", f, may, 0, kPlayerMay, 29, 4, 1, 0x1000);
    t.Check("player.may", A.playerMay < A.playerSize, "outside its record");
    const uint64_t bit = t.Enum("player.may.edit", f, "keen::PlayerPermissions", "CanEditWorld");
    t.Check("player.may.edit", bit < 8, "no longer in the first byte");
    A.playerMayEdit = uint64_t(1) << (bit < 8 ? bit : 0);
    t.Fixed("player.account", f, 8, "the account follows the id in a player's record; checked against the host's slots when it is read");
    A.permissions = t.On(f);
}

// Who is collecting loose loot: the player, holding the key for it, or the game's own "auto-collect loose loot". The system
// asks for both itself, as the option alone reaches less far: settings = [context + n]; [settings + flags] & option; if so,
// key(input = [context + n], AreaLoot).
inline void Collecting(layout::Table& t, const Code& c)
{
    t.Declare("held", "keeping to a player's list while the game's own auto-collect is on");
    const char* f = "held";
    constexpr char kAsks[] = "48 8B ?? ?? ?? 00 00 B9 ?? ?? 00 00 66 85 88 ?? ?? 00 00 74 ?? 48 8B ?? ?? ?? 00 00 B2 ?? E8 ?? ?? ?? ?? 84 C0 75 ?? 41 0F 28";
    uint8_t* at = InBody(t, c, kAsks);
    auto read = [&](const char* name, int index, int width, uint64_t lo, uint64_t hi) { return t.At(name, f, at, 0, kAsks, index, width, lo, hi); };
    const uint64_t settings = read("loot.ctx.settings", 3, 4, 8, 0x4000), input = read("loot.ctx.input", 24, 4, 8, 0x4000);
    t.Check("loot.ctx.settings", settings % 8 == 0, "not a pointer's place");
    t.Check("loot.ctx.input", input % 8 == 0, "not a pointer's place");
    A.ctxSettings = settings / 8;
    A.ctxInput = input / 8;
    A.settingFlags = read("player.settings.flags", 15, 4, 1, 0x4000);
    A.settingCollect = read("player.settings.collect", 8, 4, 1, 0x8000);
    A.inputAreaLoot = uint8_t(read("input.areaLoot", 29, 1, 1, 63));
    // the game's own names for the two must say the same
    const uint64_t option = t.Enum("player.settings.collect.name", f, "keen::ecs::PlayerSettingFlags", "AutoCollectLooseLoot");
    const uint64_t key = t.Enum("input.areaLoot.name", f, "keen::ecs::PlayerInputType", "AreaLoot");
    t.Check("player.settings.collect", option < 16 && A.settingCollect == uint64_t(1) << option, "the code asks for another option");
    t.Check("input.areaLoot", A.inputAreaLoot == key, "the code asks for another key");
    A.inputHeld = at ? t.CallTarget(at + 30) : nullptr;
    t.Derived("fn.inputHeld", f, A.inputHeld ? int64_t(A.inputHeld - t.Src().base) : -1, "the question for the key is not a call");
    A.held = t.On(f);
}

// How entities and their components are stored.
inline void Entities(layout::Table& t)
{
    const char* f = "world";
    uint8_t* getEntity = t.Function("fn.entityOf", f, kGetEntity);
    A.worldStorage = t.At("world.storage", f, getEntity, 18, "48 8B 58 ??", 3, 1, 8, 0x78);
    A.component = t.Function("fn.componentOf", f, kComponent);
    const Code c = BodyOf(t, A.component);
    A.entityMap = t.At("storage.entities", f, A.component, 20, "48 8D BA ?? ?? 00 00", 3, 4, 8, 0x1000);
    const uint64_t map2 = t.At("storage.entities.2", f, getEntity, 22, "48 8D 8B ?? ?? 00 00", 3, 4, 8, 0x1000);
    t.Check("storage.entities", A.entityMap == map2, "two functions disagree about where the entities are");
    constexpr char kFind[] = "49 8B F0 E8 ?? ?? ?? ?? 48 3B 47 ??";
    uint8_t* call = InBody(t, c, kFind);
    uint8_t* find = call ? t.CallTarget(call + 3) : nullptr;
    const Code m = BodyOf(t, find);
    A.mapCapacity = InFn(t, "map.capacity", f, c, kFind, 11, 1, 8, 0x78);
    A.mapRecords = InFn(t, "map.records", f, c, "48 8B 57 ?? 4C 8D 04 C2", 3, 1, 8, 0x78);
    A.mapCount = InFn(t, "map.count", f, m, "83 79 ?? 00", 2, 1, 4, 0x7c);
    A.mapBits = InFn(t, "map.bits", f, m, "49 8B 79 ??", 3, 1, 8, 0x78);
    A.mapIds = InFn(t, "map.ids", f, m, "4D 8B 51 ??", 3, 1, 8, 0x78);
    t.Check("map.capacity", InBody(t, m, "4C 8B 59 ??") && m.Read<uint8_t>(size_t(InBody(t, m, "4C 8B 59 ??") - m.fn) + 3) == A.mapCapacity,
            "two functions disagree about the map's size");
    // x = ((x >> 16) ^ x) * 45d9f3b, twice: the mod looks entities up in the same way
    const bool hash = InBody(t, m, "69 D0 3B 9F 5D 04") && InBody(t, m, "69 C0 3B 9F 5D 04");
    t.Derived("map.hash", f, hash ? 0x45d9f3b : -1, "the map hashes its ids in another way");
    A.recordArchetype = InFn(t, "record.archetype", f, c, "4D 8B 50 ??", 3, 1, 8, 0x78);
    A.recordData = InFn(t, "record.data", f, c, "49 03 48 ??", 3, 1, 8, 0x78);
    A.recordRow = InFn(t, "record.row", f, c, "41 8B 40 ??", 3, 1, 4, 0x7c);
    A.archetypeOffsets = InFn(t, "archetype.offsets", f, c, "43 0F B7 8C 4A ?? ?? 00 00", 5, 4, 8, 0x4000);
    A.archetypeStrides = InFn(t, "archetype.strides", f, c, "43 0F B7 94 4A ?? ?? 00 00", 5, 4, 8, 0x8000);
    // a type's bit lies before the offsets, its offset before the strides
    const uint64_t between = A.archetypeStrides > A.archetypeOffsets ? (A.archetypeStrides - A.archetypeOffsets) / 2 : 0;
    A.typeLimit = (std::min)(between, A.archetypeOffsets * 8);
    t.Derived("archetype.types", f, A.typeLimit >= 512 ? int64_t(A.typeLimit) : -1, "too few component types fit");
    A.typesA = t.Code1("types.a", f, kTypeMaps, 3, 1, 8, 0x78);
    A.typesB = t.Code1("types.b", f, kTypeMaps, 24, 4, 8, 0x1000);
    uint8_t* maps = t.Src().find ? t.Src().find(kTypeMaps) : nullptr;
    A.lookupType = maps ? t.CallTarget(maps + 11) : nullptr;
    t.Derived("fn.lookupType", f, A.lookupType ? int64_t(A.lookupType - t.Src().base) : -1, "the type lookup's call was not found");
    A.recordTemplate = t.Fixed("record.template", f, 0x28, "the template an entity was made from; its name must read as one (ecs.cpp)");
    A.templateName = t.Fixed("template.name", f, 0x10, "text pointer and length after the template's GUID; checked as it is read");
    A.templateParts = t.Fixed("template.parts", f, 0x88, "the parts entities share with their template, then their count; a type is looked up in it");
}

// Asking the game for a thing: the offers it makes, and the events that answer them.
inline void Interactions(layout::Table& t)
{
    const char *f = "act", *OFFER = "keen::ecs::InteractionOfferRuntime";
    A.offerVerb = t.Field("offer.verb", f, OFFER, "defaultVerbId");
    A.offerOwnVerb = t.Field("offer.ownVerb", f, OFFER, "overrideVerbLocaId");
    A.offerAcceptedBy = t.Field("offer.acceptedBy", f, OFFER, "lastAcceptData.guestId");
    A.offerAccepted = t.Field("offer.accepted", f, OFFER, "lastAcceptData.offerId");
    A.offerId = t.Field("offer.id", f, OFFER, "offerId");
    A.offerOn = t.Field("offer.on", f, OFFER, "isOffered");
    A.offerDisabled = t.Field("offer.disabled", f, OFFER, "isDisabled");
    auto event = [&](const char* id, const char* type, const char* guest, const char* host) {
        const std::string name = std::string("event.") + id;
        Event e;
        e.size = t.Size((name + ".size").c_str(), f, type);
        e.guest = t.Field((name + ".guest").c_str(), f, type, guest);
        e.host = t.Field((name + ".host").c_str(), f, type, host);
        e.offer = t.Field((name + ".offer").c_str(), f, type, "offerId");
        t.Check((name + ".size").c_str(), e.size > 8 && e.size <= 0x100, "an event may have 8 to 256 bytes");
        return e;
    };
    A.accept = event("accept", "keen::ecs::AcceptOfferedInteractionEvent", "guestEntityId", "hostEntityId");
    A.toggle = event("toggle", "keen::ecs::ToggleInteractionEvent", "guestId", "hostId");
    const char* LOOT = "keen::ecs::LootInteractionEvent";
    A.loot = event("loot", LOOT, "guestId", "hostId");
    A.lootAll = t.Field("event.loot.all", f, LOOT, "lootAll");
    A.lootKnowledge = t.Field("event.loot.knowledge", f, LOOT, "knowledgeUnlockOperations");
    A.lootBypass = t.Field("event.loot.bypass", f, LOOT, "bypassInteraction");
    // a fixed list: as many operations as fit between it and what follows
    const uint64_t operation = t.Size("knowledge.operation.size", f, "keen::KnowledgeUnlockOperation");
    const uint64_t room = A.lootBypass > A.lootKnowledge ? A.lootBypass - A.lootKnowledge : 0;
    A.lootKnowledgeCount = operation && room % operation == 0 ? room / operation : 0;
    t.Derived("event.loot.operations", f, A.lootKnowledgeCount >= 1 && A.lootKnowledgeCount <= 32 ? int64_t(A.lootKnowledgeCount) : -1,
              "the loot event's list of knowledge has another shape");
}

// The host's sixteen player slots: who plays which entity, under which handle and account.
inline void Players(layout::Table& t)
{
    t.Declare("players", "each player's own settings, and messages to the others");
    const char* f = "players";
    // slot = server + base + size * i, then its handle is compared
    constexpr char kSlot1[] = "48 69 F8 ?? ?? 00 00 48 81 C7 ?? ?? 00 00 49 03 FE 39 0F", kSlot2[] = "48 69 C8 ?? ?? 00 00 48 81 C1 ?? ?? 00 00 48 03 CF 39 11";
    A.slots = t.Code("players.slots", f, kSlot1, 10, kSlot2, 10, 8, 0x10000);
    A.playerSlotSize = t.Code("players.slot.size", f, kSlot1, 3, kSlot2, 3, 0x40, 0x4000);
    // the chat receiver: it alone turns a slot's state from 3 to 4 (imul, slot size; ...; cmp byte [slot + state], 3)
    constexpr char kState[] = "48 69 C3 ?? ?? 00 00 80 BD ?? ?? 00 00 00 0F 84 ?? ?? ?? ?? 42 80 BC ?? ?? ?? 00 00 03";
    uint8_t* state = t.Src().find ? t.Src().find(kState) : nullptr;
    uint8_t* fn = state ? t.FunctionOf(state) : nullptr;
    const bool starts = fn && t.CountIn(fn, 13, "40 55 53 56 57 41 54 41 55 41 56 41 57") == 1; // (a hook of ours replaces these pushes)
    A.receive = starts ? fn : nullptr;
    t.Derived("fn.chatReceive", f, A.receive ? int64_t(A.receive - t.Src().base) : -1, "the host's chat receiver was not found or starts in another way");
    // a player leaving: "[server + chat store]; handle = [slot]; account = [slot + n]", after "entity = [slot + n]; test; je"
    constexpr char kLeave[] = "48 8B 56 ?? 48 85 D2 74 ?? 8B 0F 4C 8D 05 ?? ?? ?? ?? 48 8B 47 ?? 4C 8D 4C 24 50";
    A.playerSlotAccount = t.Code1("players.slot.account", f, kLeave, 21, 1, 8, 0x7f);
    uint8_t *leave = t.Src().find ? t.Src().find(kLeave) : nullptr, *entity = nullptr;
    constexpr char kEntity[] = "8B 57 ?? 85 D2 74 ??";
    const bool one = leave && t.CountIn(leave - 0x40, 0x40, kEntity, &entity) == 1;
    A.playerSlotEntity = t.At("players.slot.entity", f, one ? entity : nullptr, 0, kEntity, 2, 1, 4, 0x7c);
    A.players = t.On(f);
}

} // namespace core

// Everything above. The features "world" (looking around) and "act" (using what is found) carry the rest of the host's part.
inline void Core(layout::Table& t)
{
    using namespace core;
    t.Declare("world", "looking at what lies around a player");
    t.Declare("act", "taking from corpses, chests and plants");
    t.Requires("act", "world");
    const Code c = BodyOf(t, A.system);
    A.entityIdOf = t.Function("fn.entityIdOf", "world", kEntityIdOf);
    A.allocEvent = t.Function("fn.allocEvent", "act", kAllocEvent);
    A.knowledgeOps = t.Function("fn.knowledgeOps", "act", kKnowledgeOps);
    uint8_t* site = nullptr;
    auto once = [&](uint8_t* fn) { return fn && c.fn && t.CallsIn(c.fn, fn, &site, 1) == 1 ? size_t(site - c.fn) : kNone; };
    const size_t query = once(A.query), alloc = once(A.allocEvent), knowledge = once(A.knowledgeOps);
    Reach(t, c, query, alloc);
    Slots(t, c, query, knowledge, alloc);
    Entities(t);
    Interactions(t);
    Permissions(t, c);
    Collecting(t, c);
    Players(t);
    A.reach = t.On("reach");
    A.world = t.On("world");
    A.act = t.On("act");
}

} // namespace al_layout
