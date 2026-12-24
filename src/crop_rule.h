#pragma once
// Whether a plant may be taken. A planted crop is a plant entity that grows, and an entity for the stage it is at, which is
// what stands there and offers "Harvest"; young ones offer it too, and it pulls them up. Upgrade.levels, in the plant's
// template, lists the stages with the template of each, in every growing plant of the game with the ripe one last, and
// nothing goes past it or spoils. No game code in here; tests/crops_test.cpp runs it over every plant and stage there is.
#include <climits>
#include <cstdint>
#include <cstring>

namespace crops {

enum class Growth { Wild, Ripe, Growing };
enum class PlantIs { None, Read, Unreadable }; // no growing plant's; stage and last are known; a plant's, but which stage isn't

struct Layout {
    size_t size, level, entity; // keen::ecs::UpgradeData: its size, and where the stage's number and template are
};

// levels: the plant's list (keen::BlobArray: an offset from itself, and a count). spawned: the stage standing there by the
// live plant. guid: the template of the entity in question, which the list has to name for that stage: anything else
// (another game version's layout, a stage just being replaced by the next) is unreadable, never a guess.
inline PlantIs ReadStage(const uint8_t* levels, const Layout& at, int spawned, const uint8_t* guid, int& last)
{
    int32_t offset;
    uint32_t count;
    memcpy(&offset, levels, 4);
    memcpy(&count, levels + 4, 4);
    if (!offset || !count || count > 64) return PlantIs::Unreadable;
    const uint8_t* ripe = nullptr;
    bool named = false;
    last = INT_MIN;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t* each = levels + offset + i * at.size;
        int32_t level;
        memcpy(&level, each + at.level, 4);
        if (level > last) last = level, ripe = each;
        if (level == spawned && !memcmp(each + at.entity, guid, 16)) named = true;
    }
    return named && (spawned < last || !memcmp(ripe + at.entity, guid, 16)) ? PlantIs::Read : PlantIs::Unreadable;
}

struct Facts {
    PlantIs plant = PlantIs::None;
    int stage = 0, last = 0;       // when read
    int table = -1;                // growth_data.h: -1 not in it, 0 no stage of a plant, 1 an early one, 2 the ripe one
    bool owned = false;            // it belongs to another entity
    bool inBase = false;
    bool plantName = false;        // "Plant_Growth": what every planted crop's templates are called
    bool listed = false;           // on the list of ripe and wild plants (plant_templates.h)
};

inline Growth Judge(const Facts& f)
{
    if (f.plant == PlantIs::Read) return f.stage >= f.last ? Growth::Ripe : Growth::Growing;
    if (f.table == 2) return Growth::Ripe;
    // An early stage's template also stands in the wild; in a base, or with an owner, it is somebody's crop.
    if (f.table == 1 && (f.owned || f.inBase)) return Growth::Growing;
    // A growing plant the table doesn't know, or a planted crop from a game update.
    if (f.plant == PlantIs::Unreadable || (f.table < 0 && f.plantName && !f.listed)) return Growth::Growing;
    return Growth::Wild;
}

} // namespace crops
