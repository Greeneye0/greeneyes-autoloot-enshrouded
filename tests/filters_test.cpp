// cl /nologo /std:c++20 /EHsc /W4 tests\filters_test.cpp /Fe:build\filters_test.exe
#include <cstdio>
#include "../src/filters.h"
using namespace filters;

namespace {
int g_failed = 0, g_run = 0;
void Check(bool ok, const char* what)
{
    ++g_run;
    if (!ok) ++g_failed, std::printf("FAIL %s\n", what);
}
constexpr uint32_t kTwigs = 1798662696, kFiber = 3316218728, kWood = 42;
constexpr int kMaterials = 9;
} // namespace

int main()
{
    { // the default: everything, up to 1000
        Player p;
        Check(p.Empty(), "a new player has no rules");
        Check(Takes(p, kTwigs, kMaterials, false, 0, kDefaultLimit), "taken without a rule");
        Check(Takes(p, kTwigs, kMaterials, false, 999, kDefaultLimit), "taken at 999");
        Check(!Takes(p, kTwigs, kMaterials, false, 1000, kDefaultLimit), "left at 1000");
        Check(!Takes(p, kTwigs, kMaterials, false, 5000, kDefaultLimit), "left above the limit");
        Check(Takes(p, kTwigs, kMaterials, false, 5000, kNoLimit), "a server limit of 0 is no limit");
    }
    { // which limit counts
        Player p;
        p.limit = 200;
        Check(LimitOf(p, kTwigs, false, 1000) == 200, "the player's default over the server's");
        p.items[kTwigs].limit = 5000;
        Check(LimitOf(p, kTwigs, false, 1000) == 5000, "the item's over the player's");
        p.items[kTwigs].limit = kNoLimit;
        Check(Takes(p, kTwigs, kMaterials, false, 1000000, 1000), "an item without a limit never stops");
        Check(LimitOf(p, kWood, false, 1000) == 200, "other items keep the player's default");
        p.limit = kNoLimit;
        Check(Takes(p, kWood, kMaterials, false, 1000000, 1000), "a player's default of 0 is no limit");
    }
    { // runes and other currency
        Player p;
        constexpr uint32_t kRunes = 1101501148u;
        Check(LimitOf(p, kRunes, true, 1000) == kNoLimit && Takes(p, kRunes, kMaterials, true, 5000000, 1000), "the server's limit is not for currency");
        p.limit = 200;
        Check(Takes(p, kRunes, kMaterials, true, 5000000, 1000) && !Takes(p, kWood, kMaterials, false, 200, 1000), "nor is the player's limit for every item");
        p.items[kRunes].limit = 300;
        Check(Takes(p, kRunes, kMaterials, true, 299, 1000) && !Takes(p, kRunes, kMaterials, true, 300, 1000), "a limit of its own is");
        p.items[kRunes] = {Rule::Leave, kUnset};
        Check(!Takes(p, kRunes, kMaterials, true, 0, 1000), "left when told to");
        Check(IsLockpick("Lockpick_Scrapy_T0-T4") && IsLockpick("Lockpick_Ancient_T7") && !IsLockpick("Key_Bronze01") && !IsLockpick("Material_T5_Green_Essence") && !IsLockpick(""), "only lockpicks are spent on a chest");
        Check(IsCurrency(kRunes, kMaterials, "") && IsCurrency(2835143812u, -1, ""), "runes by their ids");
        Check(IsCurrency(5, kMaterials, "Material_T3_Token_WeaponUpgrade_Rune03") && IsCurrency(4071457557u, 11, "Token_SkillPoint"), "and by name or category");
        Check(!IsCurrency(kWood, kMaterials, "Material_T1_WoodLogs") && !IsCurrency(2572858337u, kMaterials, "Build_TerrainMaterial_T6_Wetlands_Gold_Coins"), "nothing else, the gold coin building block neither");
    }
    { // item over category over everything else
        Player p;
        p.categories[kMaterials] = Rule::Leave;
        Check(!Wanted(p, kTwigs, kMaterials), "a left-out category");
        Check(Wanted(p, kTwigs, 5), "other categories stay");
        Check(Wanted(p, kTwigs, -1), "an item of an unknown category stays");
        p.items[kTwigs].rule = Rule::Take;
        Check(Wanted(p, kTwigs, kMaterials), "an item wins over its category");
        Check(!Wanted(p, kFiber, kMaterials), "the rest of the category stays out");
        p.others = Rule::Leave;
        Check(!Wanted(p, 7, 3), "only what is listed");
        Check(!Wanted(p, 7, -1), "only what is listed, unknown category too");
        Check(Wanted(p, kTwigs, kMaterials), "a listed item is still taken");
        p.categories[3] = Rule::Take;
        Check(Wanted(p, 7, 3), "a listed category is taken");
        p.items[7].limit = 10; // a limit alone is no rule
        Check(Wanted(p, 7, 3) && !Takes(p, 7, 3, false, 10, 1000), "a limit alone keeps the category's rule");
    }
    { // tokens
        Player p;
        int64_t server = 1000;
        Check(EditAll(p, "I1798662696- C9- L500 O-") == 0, "a line of edits");
        Check(p.items[kTwigs].rule == Rule::Leave && p.categories[9] == Rule::Leave && p.limit == 500 && p.others == Rule::Leave, "and what they did");
        Check(Edit(p, "I1798662696+=2000") && p.items[kTwigs].rule == Rule::Take && p.items[kTwigs].limit == 2000, "rule and limit at once");
        Check(Edit(p, "I1798662696.") && p.items[kTwigs].rule == Rule::None && p.items[kTwigs].limit == 2000, "taking the rule back keeps the limit");
        Check(Edit(p, "I1798662696=.") && !p.items.count(kTwigs), "an entry with nothing left is gone");
        Check(Edit(p, "I5=0") && p.items[5].limit == kNoLimit, "0 is no limit");
        Check(Edit(p, "C9.") && !p.categories.count(9), "a category back to normal");
        Check(Edit(p, "L.") && p.limit == kUnset, "the default limit back to the server's");
        Check(!Edit(p, "D50") && server == 1000, "what holds for the others is not a player's to set");
        Check(Edit(p, "D50", &server) && server == 50, "the host's own in a list is read");
        Check(!Edit(p, "D.", &server) && server == 50, "it can't be unset");
        for (const char* bad : {"", "I", "I-", "I5", "I5=", "I5=x", "I0-", "I99999999999-", "I-5", "C", "C9", "C64-", "Cx-", "O", "O-+", "L", "Lx", "L-5",
                                "L99999999999", "X1", "Z", "i5-", "I5-=", "I5=5=5"})
            Check(!Edit(p, bad), bad);
        p.kept.push_back("future = thing");
        Check(Edit(p, "X") && p.items.empty() && p.others == Rule::None && p.kept.size() == 1, "starting over keeps lines of a newer version");
    }
    { // how often they are told of an item at its limit
        Player p;
        Check(p.tell == Tell::Session && Tokens(p, 1000)[1] == "T1" && p.Empty(), "once per session at first, and the window is told that there is a choice");
        for (int i = 0; i < kTells; ++i) {
            const std::string token = "T" + std::to_string(i);
            Check(Edit(p, token) && p.tell == static_cast<Tell>(i) && Tokens(p, 1000)[1] == token && p.Empty() == (p.tell == Tell::Session), "each of them");
            Store s;
            s.players[7] = p;
            Store r;
            r.Parse(s.Text());
            Check(r.players[7].tell == p.tell && r.players[7].kept.empty(), "in the file and back");
            Check((s.Text().find("\nlimit messages = ") != std::string::npos) == (p.tell != Tell::Session), "written unless it is as at first");
        }
        for (const char* bad : {"T", "T4", "T-", "Tx", "T1 "}) Check(!Edit(p, bad), bad);
        Check(p.tell == Tell::Never && Edit(p, "X") && p.tell == Tell::Never && Edit(p, "M") && p.tell == Tell::Never, "not part of the list");
        Store r;
        r.Parse("[7]\nlimit messages = session\n[8]\nlimit messages = sometimes\n[9]\nlimit messages = always\n[10]\nlimit = 500\n");
        Check(r.players[7].tell == Tell::Session && r.players[8].tell == Tell::Session && r.players[8].kept.size() == 1 && r.players[9].tell == Tell::Always, "by hand");
        Check(r.players[16].tell == Tell::Session && r.players[16].limit == 500, "a file from before there was a choice");
    }
    { // the list over chat lines, any length
        Player p;
        p.others = Rule::Leave;
        p.limit = 0;
        for (uint32_t i = 1; i <= 700; ++i) {
            p.items[i * 6000011u].rule = i % 3 ? Rule::Leave : Rule::Take;
            if (i % 2) p.items[i * 6000011u].limit = i * 10;
        }
        p.categories[12] = Rule::Take;
        const auto lines = Lines("[Auto Loot] list 7 ", Tokens(p, 1000), 900);
        Check(lines.size() > 5, "a long list takes several lines");
        Player q;
        int64_t server = 0;
        int bad = 0;
        for (const std::string& l : lines) {
            Check(l.size() <= 900, "none longer than asked");
            bad += EditAll(q, std::string_view(l).substr(l.find(' ', 19) + 1), &server);
        }
        Check(bad == 0 && server == 1000 && Tokens(q, 1000) == Tokens(p, 1000), "and arrives as it was");
        const auto none = Lines("[Auto Loot] list 7 ", Tokens(Player{}, 1000), 900);
        Check(none.size() == 1 && none[0] == "[Auto Loot] list 7 1/1 D1000 T1", "an empty list still says the server's limit");
    }
    { // the file
        Store s;
        Player& p = s.players[0x110000100000001ull];
        p.others = Rule::Leave, p.limit = 500, p.categories[9] = Rule::Take;
        p.items[kTwigs] = {Rule::Leave, kUnset};
        p.items[kFiber] = {Rule::Take, 2000};
        p.items[kWood] = {Rule::None, kNoLimit};
        s.players[5]; // no rules: no section
        const std::string text = s.Text([](bool c, uint32_t id) { return !c && id == kTwigs ? std::string("Twigs") : std::string(); });
        Check(text.find("item 1798662696 = leave  # Twigs\n") != std::string::npos, "with the item's name beside it");
        Check(text.find("item 42 = none\n") != std::string::npos, "no limit is written as none");
        Check(text.find("[5]") == std::string::npos, "players without rules aren't written");
        Store r;
        r.Parse(text);
        Check(r.players.size() == 1 && Tokens(r.players.begin()->second, 1) == Tokens(p, 1), "read back as written");
        Check(r.Text() == s.Text(), "and written the same again");
    }
    { // how auto loot works: the player's own over the host's
        Player p;
        Looting host;
        Check(With(p.choices, host) == Looting{} && host.radius == 50 && host.on[kLoose] && !host.on[kHarvestables] && !host.on[kChests], "as the host says, 5 m, no plants and no chests at first");
        host.radius = 80, host.on[kHarvestables] = true, host.on[kBases] = false;
        Check(With(p.choices, host) == host, "a player who set nothing follows the host's file");
        Check(EditAll(p, "WR125 WL- WC+ WH- WB. WI+") == 0 && !p.Empty(), "all of it by tokens");
        const Looting mine = With(p.choices, host);
        Check(mine.radius == 125 && !mine.on[kLoose] && mine.on[kCorpses] && !mine.on[kHarvestables] && mine.on[kBosses] && mine.on[kBases], "their own wins, the rest follows");
        Check(mine.Meters() > 12.49f && mine.Meters() < 12.51f, "in meters");
        for (const char* bad : {"W", "WR", "WR9", "WR501", "WRx", "WL", "WLx", "WL+-", "WX", "WXx", "WZ+", "WR+"}) Check(!Edit(p, bad), bad);
        Check(With(p.choices, host) == mine, "what is not understood changes nothing");
        Check(!Looting{}.on[kBreak] && Edit(p, "WS+") && With(p.choices, host).on[kBreak] && !With(p.choices, host).on[kChests], "smashing is off until the player switches it on");
        Check(Edit(p, "WS.") && !With(p.choices, host).on[kBreak], "and off again");
        Check(Looting{}.on[kHalls] && !Looting{}.on[kFinds], "chests in the halls are opened, quest and unique finds left, until the player says otherwise");
        Check(Edit(p, "WD-") && Edit(p, "WQ+") && !With(p.choices, host).on[kHalls] && With(p.choices, host).on[kFinds], "each on its own");
        Check(p.choices.on[kHarvestables] == Rule::Leave && p.choices.on[kChests] == Rule::None, "and nothing else with them");
        Check(!Looting{}.on[kSimilar] && EditAll(p, "WP+ WI-") == 0 && With(p.choices, host).on[kSimilar] && !With(p.choices, host).on[kBases], "in bases only what is like what they harvest");
        Check(Edit(p, "WI+") && With(p.choices, host).on[kSimilar] && With(p.choices, host).on[kBases], "all of it again");
        Check(Looting{}.on[kTaming] && Edit(p, "WT-") && !With(p.choices, host).on[kTaming], "it rests while they tame an animal, until they say otherwise");
        Check(!Looting{}.on[kSight] && Edit(p, "WV+") && With(p.choices, host).on[kSight], "every chest around, until they want only those in sight");
        Check(Edit(p, "WX+") && With(p.choices, host).on[kChests] && !With(p.choices, host).on[kHarvestables], "chests on, for this player alone");
        Player q;
        int64_t server = 0;
        for (const std::string& t : Tokens(p, 1000)) Check(Edit(q, t, &server), "a token of a list is understood");
        Check(q.choices == p.choices && q.choices.on[kChests] == Rule::Take, "carried in the list");
        Check(Edit(p, "X") && p.choices == q.choices, "resetting the item list keeps it");
        Store s;
        s.players[7] = p;
        s.players[8].choices.on[kBosses] = Rule::Leave;
        Store r;
        r.Parse(s.Text());
        Check(r.players[7].choices == p.choices && r.players[8].choices == s.players[8].choices && r.players[7].kept.empty(), "read back from the file, each their own");
        Check(r.Text() == s.Text(), "and written the same again");
        r.Parse("[7]\nradius = 7.5\nloose loot = off\ninside bases = on\nchests = on\nsmashing = on\nhollow halls chests = off\nharvest similar = on\npause while taming = off\nquest and unique finds = on\nchests in sight only = on\ncorpses = maybe\n[8]\nradius = 90\n[b]\nradius = 50\n[9]\nradius = 0.2\n[a]\nradius = far\n");
        Check(r.players[7].choices.radius == 75 && r.players[7].choices.on[kLoose] == Rule::Leave && r.players[7].choices.on[kBases] == Rule::Take && r.players[7].choices.on[kChests] == Rule::Take, "written by hand");
        Check(r.players[7].choices.on[kHalls] == Rule::Leave && r.players[7].choices.on[kFinds] == Rule::Take, "the halls and the finds too");
        Check(r.players[7].choices.on[kSimilar] == Rule::Take, "and harvesting similar plants");
        Check(r.players[7].choices.on[kTaming] == Rule::Leave, "and not resting for taming bait");
        Check(r.players[7].choices.on[kSight] == Rule::Take, "and only the chests in sight");
        Check(r.players[7].kept.size() == 1 && r.players[7].choices.on[kCorpses] == Rule::None, "a wrong word is kept aside");
        Check(r.players[8].choices.radius == 500 && r.players[9].choices.radius == 10 && r.players[10].choices.radius == 0 && r.players[11].choices.radius == 500, "a radius out of reach is brought back into it");
        Check(Edit(p, "WR.") && EditAll(p, "WL. WC. WH. WI. WX. WD. WQ. WP. WT. WV.") == 0 && p.Empty(), "all of it back to the host's");
        Check(Meters(75) == "7.5" && Meters(50) == "5" && Meters(200) == "20", "as text");
    }
    { // salvaging
        Player p;
        Check(p.Empty() && !p.salvage.on && p.salvage.rarity == 1 && p.salvage.level == 10, "off by default");
        Check(Edit(p, "S+") && Edit(p, "SR3") && Edit(p, "SL25") && p.salvage.on && p.salvage.rarity == 3 && p.salvage.level == 25, "on, a rarity, a level");
        Check(!p.Empty(), "worth saving");
        {
            Player b;
            Check(Edit(b, "SB+") && b.salvage.backpack && !b.salvage.on && !b.Empty(), "the backpack too");
            const auto tokens = Tokens(b, 1000);
            Check(std::find(tokens.begin(), tokens.end(), "SB+") != tokens.end(), "and it travels");
            Check(Edit(b, "SB-") && b.Empty(), "and not");
            for (const char* bad : {"SB", "SB.", "SB1", "SB++"}) Check(!Edit(b, bad), bad);
            Store kept, again;
            Edit(kept.players[7], "S+"), Edit(kept.players[7], "SB+");
            again.Parse(kept.Text());
            Check(again.players[7].salvage == kept.players[7].salvage && again.players[7].salvage.backpack, "and is kept in the file");
        }
        for (const char* bad : {"S", "S.", "SR5", "SR", "SRx", "SL256", "SL-1", "SX1"}) Check(!Edit(p, bad), bad);
        Player q;
        for (const std::string& t : Tokens(p, 1000)) {
            int64_t server = 0;
            Check(Edit(q, t, &server), "a token of a list is understood");
        }
        Check(q.salvage == p.salvage, "carried in the list");
        Check(Edit(p, "X") && p.salvage.on, "resetting the item list keeps it");
        Store s;
        s.players[7] = p;
        Store r;
        r.Parse(s.Text());
        Check(r.players[7].salvage == p.salvage && r.players[7].kept.empty(), "read back from the file");
        r.Parse("[7]\nsalvage = on\nsalvage level = any\nsalvage rarity = shiny\n");
        Check(r.players[7].salvage.on && r.players[7].salvage.level == 0 && r.players[7].salvage.rarity == 1 && r.players[7].kept.size() == 1, "any level; a wrong word is kept aside");
        Check(Edit(p, "S-") && Edit(p, "SR1") && Edit(p, "SL10") && p.Empty(), "back to the defaults: nothing to save");
    }
    { // what a player would tell apart
        const struct { int category; const char* name; int kind; } all[] = {
            {1, "Armor_T4_Mage_BattleWand_Chest_Loot", kArmor}, {1, "Ring_T1_Ring_of_Mana", kRings}, {1, "Shield_T2_DPS_Loot", kShields},
            {2, "Weapon_T6_2H_HammerEpic_01", kWeapons}, {8, "Ammo_T5_Arrow_Obsidian_lvl30", kAmmunition},
            {8, "Material_T2_Moth_FishingBait", kBait}, {13, "Food_T2_Dog_Bait", kBait}, {13, "Material_T2_Dog_Feeding", 13},
            {7, "Consumable_Potion_Mana_T5", kConsumables}, {7, "Food_T6_dish_fish_Sushi", kFood}, {7, "_Food_grilled_T4_fish_rare_01", kFood},
            {6, "T2_Seedling_Material_Flax", kSeedlings}, {6, "Prop_Decoration_Farmbed_01d", kBuilding}, {9, "Material_T7_Diamond", 9},
            {9, "Material_T1_Token_WeaponUpgrade_Rune01", kMoney}, {-1, "", -1},
            {8, "Material_T3_SteppesGrasshopper_FishingBait", kBait}, {6, "Tool_T1_Pickaxe_Scrap_Grassland", kTools}, {6, "Tool_T2_WateringCan", kTools},
            {10, "Tool_Quickbuilder_Hammer_01", kTools}, {5, "Tool_FishingRod_T1", 5}, {7, "Tool_Water_Pouch", kConsumables}, {9, "Key_Gold01", kTools},
            {3, "Lockpick_Scrapy", kTools}, {1, "Craft_Shield_T2_Lore_ShieldEpic_Ministory_17", kShields}, {6, "Consumable_Toy_Confetti_Red", kConsumables},
            {6, "Collection_paintings_01", kCollectibles}, {6, "Prop_Collection_Mannequin_01", kBuilding}, {1, "Icon_EyeColor_black", kNoItem},
            {9, "Ability_Blink_Cost", kNoItem}, {8, "Ammo_Trap_Projectile_Fire", kNoItem}, {8, "Ammo_Spell_T3_Fireball", kAmmunition},
            {10, "Blueprint_Voxel_Block_Wall", kNoItem}, {6, "Blueprint_Voxel_Debug", kNoItem}};
        for (const auto& e : all) Check(KindOf(5, e.category, e.name) == e.kind, e.name);
        Check(IsGear(kRings) && IsGear(kShields) && !IsGear(kBait) && !IsGear(-1), "what is gear");
    }
    { // the lowest gear level, and gear below it that salvaging takes care of
        Player p;
        const Piece low{10, 1, true}, high{20, 1, true}, unknown{0, 1, true};
        Check(!LeavesGear(p, kWeapons, low), "any level by default");
        Check(Edit(p, "G20") && p.gearLevel == 20 && !p.Empty(), "a level");
        Check(LeavesGear(p, kWeapons, low) && !LeavesGear(p, kWeapons, high) && !LeavesGear(p, kWeapons, unknown), "left below it");
        Check(!LeavesGear(p, kFood, low), "only gear has one");
        Edit(p, "S+"), Edit(p, "SR1"), Edit(p, "SL10");
        Check(!LeavesGear(p, kArmor, low), "taken to be salvaged");
        Check(LeavesGear(p, kArmor, {15, 1, true}) && LeavesGear(p, kArmor, {10, 2, true}) && LeavesGear(p, kArmor, {10, 1, false}), "left when salvaging would keep it");
        Edit(p, "SL0");
        Check(!LeavesGear(p, kArmor, {15, 1, true}), "salvaged at any level");
        for (const char* bad : {"G", "G-1", "G256", "Gx"}) Check(!Edit(p, bad), bad);
        Store s, r;
        s.players[7] = p;
        r.Parse(s.Text());
        Check(r.players[7].gearLevel == 20, "read back from the file");
        Check(Edit(p, "G0") && !p.gearLevel, "any again");
    }
    { // two lists, one in use
        Player p;
        Edit(p, "C9-"), Edit(p, "I42-=70"), Edit(p, "M");
        Check(p.others == Rule::Leave && p.categories.empty() && !Wanted(p, 5, 3) && p.items[42].limit == 70 && p.items[42].rule == Rule::None, "a new list, with the limits");
        Edit(p, "C32+"), Edit(p, "I7+");
        Player q;
        int64_t server = 0;
        for (const std::string& t : Tokens(p, 1000)) Check(Edit(q, t, &server), "a token of a list is understood");
        Store s, r;
        s.players[7] = p;
        r.Parse(s.Text());
        for (Player* x : {&p, &q, &r.players[7]}) {
            Check(Wanted(*x, 1, 32) && Wanted(*x, 7, 9) && !Wanted(*x, 8, 9), "the list in use");
            Edit(*x, "M");
            Check(!Wanted(*x, 1, 9) && !Wanted(*x, 42, 3) && Wanted(*x, 1, 32) && Wanted(*x, 7, 3) && x->items[42].limit == 70, "the other as it was");
        }
        Check(Tokens(p, 0) == Tokens(q, 0) && Tokens(p, 0) == Tokens(r.players[7], 0), "the same everywhere");
        for (const char* bad : {"M1", "A", "AC", "AC9", "AC99-", "AI0+", "AX9-"}) Check(!Edit(p, bad), bad);
    }
    { // what this version doesn't know survives
        Store s;
        s.Parse("\xEF\xBB\xBF# note\r\nloose line\r\n[1100001]\r\nitem 5 = leave\r\nitem 6 = sometimes\r\nspeed = 4\r\n[not an id]\r\nfuture = 1\r\n");
        Check(s.players.size() == 1 && s.players[0x1100001].items.size() == 1, "the known lines are read");
        Check(s.players[0x1100001].kept.size() == 2, "unknown lines stay with their player");
        const std::string text = s.Text();
        for (const char* kept : {"loose line", "item 6 = sometimes", "speed = 4", "[not an id]", "future = 1", "item 5 = leave"})
            Check(text.find(kept) != std::string::npos, kept);
        Store again;
        again.Parse(text);
        Check(again.Text() == text, "nothing is lost on the next save");
        Store odd;
        odd.Parse("[");
        odd.Parse("[]\n=\n");
        odd.Parse("[1]\nitem = leave\nitem 1 =\ncategory = take\n");
        Check(odd.players[1].items.empty() && odd.players[1].kept.size() == 3, "broken lines don't become rules");
    }
    { // is there anything to open a chest for?
        Player p;
        Check(WantsAnything(p), "everything, without a rule");
        p.others = Rule::Leave;
        Check(!WantsAnything(p), "only an empty list: nothing");
        p.items[kTwigs].limit = 5;
        p.categories[kMaterials] = Rule::Leave;
        Check(!WantsAnything(p), "a limit or a left category is no wish");
        p.items[kTwigs].rule = Rule::Take;
        Check(WantsAnything(p), "an item on the list");
        p.items.clear();
        p.categories[kMaterials] = Rule::Take;
        Check(WantsAnything(p), "a category on the list");
    }
    std::printf("%d checks, %d failed\n", g_run, g_failed);
    return g_failed != 0;
}
