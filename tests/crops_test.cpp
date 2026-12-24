// The ripe rule (crop_rule.h) over every plant of the game and every stage it has, from the game's own data
// (tests/crops_data.h and src/growth_data.h, both made by tools/gen_growth_data.py).
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <map>
#include <string>
#include <vector>
#include "../src/crop_rule.h"
#include "../src/growth_data.h"
#include "crops_data.h"

using namespace crops;
static int g_checks, g_failed;
static void Check(bool ok, const std::string& what)
{
    ++g_checks;
    if (!ok) ++g_failed, printf("FAILED: %s\n", what.c_str());
}

constexpr Layout kAt{0x68, 0x10, 0};
struct Blob { // Upgrade.levels as it lies in a template
    std::vector<uint8_t> bytes;
    explicit Blob(const std::vector<const PlantStageRow*>& rows) : bytes(8 + rows.size() * kAt.size, 0xcd)
    {
        const int32_t offset = 8, count = static_cast<int32_t>(rows.size());
        memcpy(&bytes[0], &offset, 4), memcpy(&bytes[4], &count, 4);
        for (size_t i = 0; i < rows.size(); ++i) {
            memcpy(&bytes[8 + i * kAt.size + kAt.entity], rows[i]->guid, 16);
            memcpy(&bytes[8 + i * kAt.size + kAt.level], &rows[i]->level, 4);
        }
    }
};
static int Table(const uint8_t* guid)
{
    for (const auto& t : kGatherTemplates)
        if (!memcmp(t.guid, guid, 16)) return t.stage;
    return -1;
}

int main()
{
    std::map<std::string, std::vector<const PlantStageRow*>> plants;
    for (const auto& r : kPlantStages) plants[r.plant].push_back(&r);
    int stages = 0;
    for (auto& [name, rows] : plants) {
        const Blob blob(rows);
        const int top = (*std::max_element(rows.begin(), rows.end(), [](auto* a, auto* b) { return a->level < b->level; }))->level;
        for (const PlantStageRow* r : rows) {
            ++stages;
            const std::string id = name + " stage " + std::to_string(r->level);
            const Growth right = r->level == top ? Growth::Ripe : Growth::Growing;
            Facts f;
            f.owned = true, f.stage = r->level, f.table = Table(r->guid);
            f.plantName = std::string(r->name).find("Plant_Growth") != std::string::npos;
            f.plant = ReadStage(blob.bytes.data(), kAt, r->level, r->guid, f.last);
            Check(f.plant == PlantIs::Read && f.last == top && Judge(f) == right, id + " read from the plant");
            // the plant has just grown and the one before still stands there: never ripe
            for (const PlantStageRow* old : rows)
                if (old->level < r->level && memcmp(old->guid, r->guid, 16)) {
                    Facts g = f;
                    g.table = Table(old->guid);
                    g.plant = ReadStage(blob.bytes.data(), kAt, r->level, old->guid, g.last);
                    Check(g.plant == PlantIs::Unreadable && Judge(g) == Growth::Growing, id + " with stage " + std::to_string(old->level) + " still there");
                }
            // the plant can't be read: what can be taken by hand is still judged right, by the table
            f.plant = PlantIs::Unreadable;
            if (r->prompt) Check(Judge(f) == right, id + " by the table");
            else Check(Judge(f) == Growth::Growing, id + " unreadable and without a prompt");
        }
        // what the mod read before 2026-12-23 in the moment of growing: the live part {stage entity, 1, stage}
        std::vector<uint8_t> wrong(16384, 0);
        const int32_t live[3] = {0xc6b, 1, rows[0]->level};
        memcpy(wrong.data(), live, 12);
        Facts f;
        f.owned = true, f.stage = rows[0]->level, f.table = Table(rows[0]->guid);
        f.plant = ReadStage(wrong.data(), kAt, f.stage, rows[0]->guid, f.last);
        Check(f.plant == PlantIs::Unreadable && Judge(f) == Growth::Growing, name + " with the wrong record");
    }
    Check(plants.size() >= 60, "the data is there");
    // the wild, and what an update may bring
    Facts wild;
    Check(Judge(wild) == Growth::Wild, "a wild plant");
    wild.table = 1;
    Check(Judge(wild) == Growth::Wild, "an early stage's look in the wild");
    wild.inBase = true;
    Check(Judge(wild) == Growth::Growing, "the same in a base");
    Facts fresh;
    fresh.plantName = true;
    Check(Judge(fresh) == Growth::Growing, "a planted crop from an update that can't be read");
    fresh.plant = PlantIs::Read, fresh.stage = 3, fresh.last = 3;
    Check(Judge(fresh) == Growth::Ripe, "one that can");
    fresh.stage = 2;
    Check(Judge(fresh) == Growth::Growing, "one that can, still growing");
    // a wasp nest is broken open for what falls out of it, if any of that is wanted
    const uint8_t nest[16] = {0x96, 0xa6, 0xe4, 0xb2, 0x55, 0xf6, 0x38, 0x48, 0xb5, 0xa2, 0xb9, 0xf0, 0x98, 0x1e, 0x4d, 0x30};
    const auto known = std::find_if(std::begin(kGatherTemplates), std::end(kGatherTemplates), [&](const GatherTemplate& t) { return !memcmp(t.guid, nest, 16); });
    Check(known != std::end(kGatherTemplates) && !known->stage && known->yields == 2, "a wasp nest is known");
    if (known != std::end(kGatherTemplates)) {
        const uint32_t* y = kGatherYields + known->first;
        Check(std::count(y, y + known->yields, 227143323u) == 1 && std::count(y, y + known->yields, 1451410091u) == 1, "its honey and wax");
    }
    printf("crops: %zu plants, %d stages, %d checks, %d failed\n", plants.size(), stages, g_checks, g_failed);
    return g_failed != 0;
}
