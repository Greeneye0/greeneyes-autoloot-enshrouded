// The pages of a player's backpack (bag_pages.h): the rows of the worn backpack hang off the backpack, not the player.
#include <cstdio>
#include <map>
#include "../src/bag_pages.h"

static int g_checks, g_failed;
#define CHECK(x) (++g_checks, (x) ? void() : (++g_failed, void(printf("FAILED line %d: %s\n", __LINE__, #x))))

struct Setup {
    uint8_t bytes[96] = {};
    Setup(std::initializer_list<bag_pages::Page> pages)
    {
        int i = 0;
        for (auto& p : pages) memcpy(bytes + 4 + i * 4, &p.entity, 4), bytes[70 + i++] = p.category;
    }
};

int main()
{
    std::map<uint32_t, Setup> world;
    auto of = [&](uint32_t e) -> const uint8_t* { auto it = world.find(e); return it == world.end() ? nullptr : it->second.bytes; };
    // as read from the game on 2026-12-23: the player is their own first page, 9197 the worn backpack
    world.emplace(1, Setup{{1, 2}, {9198, 2}, {9214, 4}, {9215, 4}, {9216, 4}, {9217, 4}, {9218, 4}, {9197, 5}, {9222, 3}});
    bag_pages::List list;
    bag_pages::Collect(of(1), 4, 70, of, list);
    CHECK(list.count == 9 && list.at[0].entity == 1 && list.at[8].entity == 9222);
    world.emplace(9197, Setup{{9219, 4}, {9220, 4}, {9221, 4}});
    bag_pages::Collect(of(1), 4, 70, of, list);
    CHECK(list.count == 12 && list.at[9].entity == 9219 && list.at[10].entity == 9220 && list.at[11].entity == 9221 && list.at[10].category == 4);
    // the backpack's own first row (2026-12-25): the player says virtual (5), the backpack itself ordinary (4)
    CHECK(list.at[7].entity == 9197 && list.at[7].category == 5);
    world.erase(9197);
    world.emplace(9197, Setup{{9197, 4}, {9219, 4}, {9220, 4}, {9221, 4}});
    bag_pages::Collect(of(1), 4, 70, of, list);
    CHECK(list.count == 12 && list.at[7].entity == 9197 && list.at[7].category == 4 && list.at[0].category == 2);
    // links in a circle end, and every page is there once
    world.emplace(9220, Setup{{9197, 5}, {1, 2}, {9214, 4}, {77, 4}});
    bag_pages::Collect(of(1), 4, 70, of, list);
    CHECK(list.count == 13 && list.at[12].entity == 77);
    // never more than fit
    for (uint32_t e = 100; e < 200; ++e) world.emplace(e, Setup{{e + 1, 4}});
    world.emplace(50, Setup{{100, 4}});
    bag_pages::Collect(of(50), 4, 70, of, list);
    CHECK(list.count == bag_pages::kMaxPages);
    bag_pages::Collect(nullptr, 4, 70, of, list);
    CHECK(list.count == 0);
    printf("pages: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
