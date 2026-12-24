#pragma once
#include <cstddef>
#include <cstdint>

// Reading the game's entities from the loot system's context (ctx[0] world, ctx[A.ctxIndex] spatial index). Where
// everything lies is layout_core.h's to find: nothing here may be called unless A.world.
namespace ecs {

using LookupTypeFn = uint16_t* (*)(void*, const uint32_t*);
using ComponentFn = void** (*)(void*, void*, const uint16_t*, uint32_t);

// The world's entities: slot i is used when its bit is set, and holds entity ids[i] with records[i].
struct Entities {
    const uint64_t* bits;
    uint64_t capacity;
    const uint32_t* ids;
    uint8_t** records;
    uint32_t count;
    bool Used(uint64_t slot) const { return bits[slot >> 6] >> (slot & 63) & 1; }
};
bool EntitiesOf(void* world, Entities& out); // false: none there. (May fault on a world that isn't one.)

constexpr uint32_t kCurrentTransform = 0x027ac564; // keen::ecs::CurrentTransform
constexpr uint32_t kStaticTransform = 0x5458e4a3;  // keen::ecs::StaticTransform

// A component's id: FNV-1a 32 of its type name.
constexpr uint32_t Id(const char* name)
{
    uint32_t h = 0x811c9dc5u;
    for (; *name; ++name) h = (h ^ static_cast<uint8_t>(*name)) * 0x01000193u;
    return h;
}
static_assert(Id("keen::ecs::OwnerRelationship") == 0xd7361788u);

uint16_t TypeIndex(uint64_t* ctx, uint32_t hash);                  // 0xffff: not in this world
uint8_t* WorldRecord(uint64_t* ctx, uint32_t entity);
uint8_t* RecordIn(void* world, uint32_t entity);                   // the same from the world itself
uint8_t* ComponentOf(uint8_t* record, uint16_t type);
uint16_t StrideOf(const uint8_t* record, uint16_t type);          // only of a component it has
uint8_t* Component(uint64_t* ctx, uint32_t entity, uint32_t hash); // null: the entity hasn't got it
// Some components are the template's, the same for every entity made from it (Upgrade: a plant's stages). An entity's record
// has nothing of them, and their type number is that of the live part (DynamicUpgrade), so ComponentOf returns that one.
const uint8_t* TemplatePart(const uint8_t* record, uint16_t type); // null: its template hasn't got it
bool TemplateGuid(uint64_t* ctx, uint32_t entity, uint8_t* guid);
bool TemplateName(uint64_t* ctx, uint32_t entity, char* name, size_t capacity); // lower case

} // namespace ecs
