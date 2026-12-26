#pragma once
// The pages a player carries things in. Their InventorySetup links up to 16 entities; the backpack they wear is one of
// them and links its own rows in a setup of its own, so those rows are only found by following it (a player with six
// rows links just some of them directly). The backpack is a row itself: "virtual" for the player, an ordinary one in its
// own setup, which is what counts. No game code in here; tests/pages_test.cpp covers it.
#include <cstdint>
#include <cstring>

namespace bag_pages {

constexpr int kLinks = 16, kMaxPages = 48;

struct Page {
    uint32_t entity;
    uint8_t category; // keen::InventoryCategory
};
struct List {
    Page at[kMaxPages];
    int count;
};

// setup: the player's InventorySetup; links and categories: where its two arrays are. setupOf(entity) gives that entity's
// own InventorySetup or null. Every page once, the directly linked ones first. The callers guard against faults.
template <class SetupOf>
void Collect(const uint8_t* setup, size_t links, size_t categories, SetupOf&& setupOf, List& out)
{
    out.count = 0;
    for (int from = -1; from < out.count; ++from) {
        const uint8_t* at = from < 0 ? setup : setupOf(out.at[from].entity);
        if (!at) continue;
        for (int i = 0; i < kLinks && out.count < kMaxPages; ++i) {
            uint32_t entity;
            memcpy(&entity, at + links + i * 4, 4);
            bool known = !entity;
            for (int k = 0; k < out.count && !known; ++k) {
                known = out.at[k].entity == entity;
                if (known && k == from) out.at[k].category = at[categories + i];
            }
            if (known) continue;
            out.at[out.count++] = {entity, at[categories + i]};
        }
    }
}

} // namespace bag_pages
