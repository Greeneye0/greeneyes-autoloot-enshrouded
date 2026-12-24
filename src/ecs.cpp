// Entities, components and templates as the game keeps them (moved out of arealoot.cpp; the layouts are described there).
#include <windows.h>
#include <cctype>
#include <cstring>
#include "ecs.h"
#include "layout_table.h"

namespace ecs {

using al_layout::A;

static uint16_t* Lookup(uint64_t* ctx, uint32_t hash)
{
    auto index = reinterpret_cast<uint8_t**>(ctx[A.ctxIndex]);
    if (!index || !A.lookupType) return nullptr;
    auto find = reinterpret_cast<LookupTypeFn>(A.lookupType);
    uint16_t* type = find(index[0] + A.typesA, &hash);
    if (!type) type = find(index[0] + A.typesB, &hash);
    return type && *type < A.typeLimit ? type : nullptr;
}

uint16_t TypeIndex(uint64_t* ctx, uint32_t hash)
{
    const uint16_t* type = Lookup(ctx, hash);
    return type ? *type : 0xffff;
}

// The world's own entity table (what the game looks entities up in). The spatial index's storage (index[1]) holds only a
// small subset.
bool EntitiesOf(void* world, Entities& out)
{
    auto at = static_cast<uint8_t**>(world);
    const uint8_t* storage = at && *at ? *reinterpret_cast<uint8_t**>(*at + A.worldStorage) : nullptr;
    if (!storage) return false;
    const uint8_t* map = storage + A.entityMap;
    out.bits = *reinterpret_cast<uint64_t* const*>(map + A.mapBits);
    out.capacity = *reinterpret_cast<const uint64_t*>(map + A.mapCapacity);
    out.ids = *reinterpret_cast<uint32_t* const*>(map + A.mapIds);
    out.records = *reinterpret_cast<uint8_t** const*>(map + A.mapRecords);
    out.count = *reinterpret_cast<const uint32_t*>(map + A.mapCount);
    return out.bits && out.ids && out.records && out.capacity <= (1u << 24);
}

// A component in an entity record, as the game's own lookup goes: the archetype's type bit, then
// data + offset[type] + row * stride[type].
uint8_t* ComponentOf(uint8_t* record, uint16_t type)
{
    if (!record || type >= A.typeLimit)
        return nullptr;
    auto archetype = *reinterpret_cast<uint8_t**>(record + A.recordArchetype);
    if (!archetype || !(reinterpret_cast<uint64_t*>(archetype)[type >> 6] >> (type & 63) & 1))
        return nullptr;
    uint16_t offset = *reinterpret_cast<uint16_t*>(archetype + A.archetypeOffsets + type * 2);
    uint16_t stride = StrideOf(record, type);
    uint32_t row = *reinterpret_cast<uint32_t*>(record + A.recordRow);
    return *reinterpret_cast<uint8_t**>(record + A.recordData) + offset + static_cast<uint64_t>(row) * stride;
}

uint16_t StrideOf(const uint8_t* record, uint16_t type)
{
    return *reinterpret_cast<const uint16_t*>(*reinterpret_cast<uint8_t* const*>(record + A.recordArchetype) + A.archetypeStrides + type * 2);
}

// The entity's record in the world table (open addressing; the hash is the game's, layout_core.h checks it).
uint8_t* RecordIn(void* world, uint32_t entity)
{
    __try {
        Entities all;
        if (!EntitiesOf(world, all) || !all.count || !all.capacity || (all.capacity & (all.capacity - 1)))
            return nullptr;
        uint32_t h = ((entity >> 16) ^ entity) * 0x45d9f3bu;
        h = ((h >> 16) ^ h) * 0x45d9f3bu;
        uint64_t slot = ((h >> 16) ^ h) & (all.capacity - 1);
        for (uint64_t n = 0; n < all.capacity && all.Used(slot); ++n) {
            if (all.ids[slot] == entity)
                return all.records[slot];
            slot = slot + 1 < all.capacity ? slot + 1 : 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return nullptr;
}

uint8_t* WorldRecord(uint64_t* ctx, uint32_t entity)
{
    return RecordIn(reinterpret_cast<void*>(ctx[0]), entity);
}

uint8_t* Component(uint64_t* ctx, uint32_t entity, uint32_t hash)
{
    const uint16_t* type = Lookup(ctx, hash);
    if (!type || !A.component) return nullptr;
    void* out[2]{};
    auto index = reinterpret_cast<uint8_t**>(ctx[A.ctxIndex]);
    if (auto c = static_cast<uint8_t*>(*reinterpret_cast<ComponentFn>(A.component)(out, index[1], type, entity)))
        return c;
    return ComponentOf(WorldRecord(ctx, entity), *type);
}

// The template (record + 0x28) has two lists of {u16 type number, pointer to the data}: what the live parts start with at
// +0x78, and what stays the template's at +0x88, each with its count behind it (read in the running game, 2026-12-23: the
// data is the game file's, byte for byte). Callers check what they get: nothing here says the layout is still the same.
const uint8_t* TemplatePart(const uint8_t* record, uint16_t type)
{
    struct Part {
        uint16_t type;
        const uint8_t* data;
    };
    static_assert(sizeof(Part) == 16);
    __try {
        auto from = record ? *reinterpret_cast<const uint8_t* const*>(record + A.recordTemplate) : nullptr;
        if (!from || type == 0xffff) return nullptr;
        auto parts = *reinterpret_cast<const Part* const*>(from + A.templateParts);
        const uint32_t count = *reinterpret_cast<const uint32_t*>(from + A.templateParts + 8);
        for (uint32_t i = 0; parts && count <= A.typeLimit && i < count; ++i)
            if (parts[i].type == type) return parts[i].data;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return nullptr;
}

// The template an entity was made from: record + 0x28 points at it, the template's GUID first.
bool TemplateGuid(uint64_t* ctx, uint32_t entity, uint8_t* guid)
{
    __try {
        uint8_t* record = WorldRecord(ctx, entity);
        auto from = record ? *reinterpret_cast<uint8_t**>(record + A.recordTemplate) : nullptr;
        if (!from)
            return false;
        memcpy(guid, from, 16);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The template's name: its name pointer and length follow the GUID.
bool TemplateName(uint64_t* ctx, uint32_t entity, char* name, size_t capacity)
{
    __try {
        uint8_t* record = WorldRecord(ctx, entity);
        auto from = record ? *reinterpret_cast<uint8_t**>(record + A.recordTemplate) : nullptr;
        if (!from)
            return false;
        auto text = *reinterpret_cast<const char**>(from + A.templateName);
        uint64_t length = *reinterpret_cast<uint64_t*>(from + A.templateName + 8);
        if (!text || !length || length >= capacity)
            return false;
        for (uint64_t i = 0; i < length; ++i) {
            char c = text[i];
            if (!isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-') // (some chests: ...Pickable_T0-T4)
                return false;
            name[i] = static_cast<char>(tolower(static_cast<unsigned char>(c)));
        }
        name[length] = 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // namespace ecs
