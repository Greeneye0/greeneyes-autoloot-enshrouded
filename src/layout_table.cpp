// Auto Loot's game layout (see layout_table.h). Only the exe's code and data are read here, so this file also builds
// into the offline replay (tools/patchsim/replay).
#include "layout_core.h"

namespace al_layout {

Layout A{};

namespace {

constexpr char kItemLookupAfter[] = "48 8D 54 24 30 E8 ?? ?? ?? ?? 48 85 C0 74 ?? 48 8B 00 48 83 C4 28 C3";
constexpr char kLocaAfter[] = "48 8D AC 24 F0 F8 FF FF 48 81 EC 10 08 00 00 4C 8B F1 48 C7 85 F0 00 00 00 40 00 00 00";
constexpr char kLootAction[] = "48 89 4C 24 08 55 56 41 54 48 8D AC 24 ?? ?? FF FF B8 ?? ?? 00 00 E8 ?? ?? ?? ?? 48 2B E0";
// in it: call InventoryOf(world, entity record, accessor); mov r8, [rbp+n]; lea rcx, [rbp+n]
constexpr char kInventoryCall[] = "E8 ?? ?? ?? ?? 4C 8B 85 ?? ?? 00 00 48 8D 8D ?? ?? 00 00";
constexpr char kInventoryOf[] = "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 40";
constexpr char kSystem[] = "88 54 24 10 48 89 4C 24 08 55 53 57";
constexpr char kQuery[] = "40 53 0F B6 44 24 38 4D 8B D1 44 8B 4C 24 30";
constexpr char kButtonOld[] = "48 8B C4 48 89 58 18 55 56 57 48 8D A8 08 FD FF FF 48 81 EC E0 03 00 00";
constexpr char kButtonNew[] = "48 8B C4 55 53 48 8D A8 ?? ?? FF FF 48 81 EC ?? ?? 00 00 48 89 70 18 48 8B D9 48 89 78 20 48 8B F2";

// G: every "mov rax, [rip+d]; mov rcx, [rax+0xd0]" loads the same pointer (two at least).
void** FindRoot(const layout::Table& t)
{
    uint8_t* text = nullptr;
    size_t size = 0;
    if (!t.Section(".text", text, size)) return nullptr;
    std::vector<uint8_t> code(size);
    t.Src().read(text, code.data(), size);
    static const uint8_t kTail[] = {0x48, 0x8B, 0x88, 0xD0, 0x00, 0x00, 0x00};
    uint8_t* found = nullptr;
    int matches = 0;
    for (size_t i = 0; i + 14 <= code.size(); ++i) {
        if (code[i] != 0x48 || code[i + 1] != 0x8B || code[i + 2] != 0x05 || memcmp(&code[i + 7], kTail, sizeof(kTail)) != 0) continue;
        int32_t disp;
        memcpy(&disp, &code[i + 3], 4);
        uint8_t* target = text + i + 7 + disp;
        if (found && target != found) return nullptr;
        found = target;
        ++matches;
    }
    return matches >= 2 ? reinterpret_cast<void**>(found) : nullptr;
}

// The loot system leaves what lies behind a wall: once, before an item flies in, it casts a ray from it to the player. What the
// ray needs is read from there.
constexpr char kSightRay[] = "48 8B C4 48 89 58 08 4C 89 40 18 48 89 50 10 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 90 48 81 EC 70 01 00 00 45 33 FF";
// mov rax, [context + colliders]; mov rcx, [world]; mov [how + 8], rax; mov rax, [context + voxels]; mov [how + 10h], rax;
// mov word [how + 24h], 100h; mov [how + 28h], r8; mov [how + 30h], r8d; call realm
constexpr char kSightHow[] = "48 8B 83 ?? ?? 00 00 48 8B 4C 24 ?? 48 89 45 ?? 48 8B 83 ?? ?? 00 00 48 89 45 ?? 66 C7 45 ?? 00 01 4C 89 45 ?? 44 89 45 ?? E8 ?? ?? ?? ??";
constexpr char kRealm[] = "48 8B 01 0F B6 80 ?? ?? 00 00 C3";

void Sight(layout::Table& t)
{
    const char* f = "sight";
    A.sightRay = t.Function("fn.sightRay", f, kSightRay);
    const core::Code c = core::BodyOf(t, A.system);
    uint8_t *how = core::InBody(t, c, kSightHow), *site = nullptr;
    const bool once = A.sightRay && c.fn && t.CallsIn(c.fn, A.sightRay, &site, 1) == 1 && how && site > how && site < how + 0xc0;
    t.Derived("sight.call", f, once ? int64_t(site - t.Src().base) : -1, "the loot system no longer casts its ray right after preparing it");
    auto slot = [&](const char* name, int at) {
        const uint64_t v = t.At(name, f, how, 0, kSightHow, at, 4, 8, 0x4000);
        t.Check(name, v % 8 == 0, "not a pointer's place");
        return v / 8;
    };
    A.ctxColliders = slot("sight.ctx.colliders", 3);
    A.ctxVoxels = slot("sight.ctx.voxels", 19);
    // the request is the 34h bytes SightHow (arealoot.cpp) says: the same distances between the places written there
    uint8_t at[5] = {};
    constexpr int kAt[5] = {15, 26, 30, 36, 40};
    for (int i = 0; how && i < 5; ++i) t.Src().read(how + kAt[i], &at[i], 1);
    const bool same = how && at[1] - at[0] == 8 && at[2] - at[0] == 0x1c && at[3] - at[0] == 0x20 && at[4] - at[0] == 0x28;
    t.Derived("sight.request", f, same ? 0x34 : -1, "the ray's request has another shape");
    uint8_t* realm = how ? t.CallTarget(how + 41) : nullptr;
    A.realmOf = t.At("sight.realm", f, realm && t.CountIn(realm, 11, kRealm) == 1 ? realm : nullptr, 0, kRealm, 6, 4, 0, 0x1000);
}

// A server system by the name the game registers it under: {char* name, u64 length, function} in .rdata.
constexpr char kSystemStart[] = "40 55 41 55 48 8D AC 24 ?? ?? ?? ?? B8";
uint8_t* FindSystem(const layout::Table& t, const char* name)
{
    uint8_t* data = nullptr;
    size_t size = 0;
    if (!t.Section(".rdata", data, size)) return nullptr;
    const uint8_t* image = t.Src().base;
    const uint64_t length = strlen(name);
    std::vector<uint8_t> bytes(size);
    t.Src().read(data, bytes.data(), size);
    const uint64_t lo = uint64_t(data), first = uint64_t(image), last = first + t.Src().size;
    uint8_t* found = nullptr;
    for (size_t i = 0; i + 24 <= size; i += 8) {
        uint64_t v[3];
        memcpy(v, &bytes[i], sizeof(v));
        if (v[1] != length || v[0] < lo || v[0] + length >= lo + size || v[2] <= first || v[2] >= last) continue;
        if (memcmp(&bytes[v[0] - lo], name, length + 1) != 0) continue;
        if (found && uint64_t(found) != v[2]) return nullptr;
        found = reinterpret_cast<uint8_t*>(v[2]);
    }
    return found && t.CountIn(found, layout::Table::PatternLength(kSystemStart), kSystemStart) == 1 ? found : nullptr;
}

void Host(layout::Table& t)
{
    t.Declare("items", "item categories");
    t.Declare("corpse", "leaving single items in a corpse");
    t.Declare("loose", "leaving loose items");
    t.Declare("limits", "counting what players have and store");
    t.Declare("zones", "auto loot off inside bases");
    t.Declare("ripe", "crops only when ripe (read from the plant)");
    t.Declare("taken", "never the same plant twice");
    t.Declare("chests", "opening world chests");
    t.Requires("chests", "corpse"); // what is not wanted stays in them
    t.Declare("break", "smashing barrels, crates and furniture");
    t.Requires("break", "act,limits,zones"); // never without knowing where the bases are
    t.Declare("salvage", "salvaging looted gear");
    t.Declare("backpack", "salvaging the other gear in the backpack");
    t.Declare("taming", "resting while a player tames an animal");
    t.Declare("sight", "telling which chests are in sight");
    t.Declare("looseGear", "how good gear lying on the ground is");
    t.Declare("tell", "telling the other players in the world what was salvaged");
    t.Requires("salvage", "items");
    t.Requires("backpack", "salvage");
    t.Requires("taming", "items,world");
    t.Requires("sight", "chests,world");
    t.Requires("salvage", "limits");
    // what only works on top of looking around, or of using what is found
    for (const char* f : {"loose", "limits", "zones", "ripe", "taken", "looseGear"}) t.Requires(f, "world");
    for (const char* f : {"corpse", "salvage"}) t.Requires(f, "act");
    t.Requires("tell", "players");
    A.system = t.Function("fn.lootSystem", "reach,world,act,loose", kSystem);
    A.query = t.Function("fn.spatialQuery", "reach,world,act,loose", kQuery);
    Core(t);

    const char* INFO = "keen::ItemInfo";
    A.itemLookup = t.Function("fn.ItemInfoLookup", "items", kItemLookupAfter, -16);
    {
        // "lea rcx, [database + map]; ...; call find": every item's number is read from that map once, for the item page
        uint8_t* call = A.itemLookup ? A.itemLookup + 21 : nullptr;
        const core::Code find = core::BodyOf(t, call ? t.CallTarget(call) : nullptr);
        A.itemMap = t.At("items.map", "items", A.itemLookup, 12, "48 8D 4A ??", 3, 1, 8, 0x78);
        A.itemMapCapacity = core::InFn(t, "items.map.capacity", "items", find, "48 8B 59 ??", 3, 1, 8, 0x78);
        A.itemMapBits = core::InFn(t, "items.map.bits", "items", find, "48 8B 79 ??", 3, 1, 8, 0x78);
        A.itemMapIds = core::InFn(t, "items.map.ids", "items", find, "4D 8B 51 ??", 3, 1, 8, 0x78);
    }
    A.itemId = t.Field("item.itemId", "items", INFO, "itemId");
    A.itemCategory = t.Field("item.category", "items", INFO, "category");
    A.itemDebugName = t.Field("item.debugName", "items", INFO, "debugName");
    A.itemMaxStack = t.Field("item.maxStackSize", "items", INFO, "maxStackSize");

    A.lootAction = t.Function("fn.lootAction", "corpse", kLootAction);
    uint8_t* call = nullptr;
    const int calls = A.lootAction ? t.CountIn(A.lootAction, 0x600, kInventoryCall, &call) : 0;
    uint8_t* callee = calls == 1 ? t.CallTarget(call) : nullptr;
    const bool right = callee && t.CountIn(callee, layout::Table::PatternLength(kInventoryOf), kInventoryOf) == 1;
    A.inventoryCall = right ? call : nullptr;
    t.Derived("loot.inventoryCall", "corpse", right ? int64_t(call - t.Src().base) : -1, "the loot action's Inventory call is not where it was");
    const uint64_t stacks = t.Size("ecs.inventory.size", "corpse,limits,taming", "keen::ecs::Inventory");
    t.Check("ecs.inventory.size", stacks == 96, "an inventory page is no longer 8 stacks of 12 bytes");
    const uint64_t stackId = t.Field("item.stack.id", "corpse,limits,taming", "keen::ItemStack", "id");
    t.Check("item.stack.id", stackId == 0, "a stack no longer starts with its item id");

    uint8_t* sites[4]{};
    const int n = A.system && A.query ? t.CallsIn(A.system, A.query, sites, 4) : 0;
    A.queryCall = n == 1 ? sites[0] : nullptr;
    t.Derived("loot.queryCall", "loose", n == 1 ? int64_t(sites[0] - t.Src().base) : -1, "the loot system does not call the query exactly once");
    A.pickupData = t.Field("ecs.pickup.data", "loose", "keen::ecs::RuntimePickupItem", "data");
    A.pickupId = t.Field("ecs.pickup.itemId", "loose", "keen::ecs::PickupItemData", "itemId");

    const char* SETUP = "keen::ecs::InventorySetup";
    A.links = t.Field("ecs.setup.links", "limits", SETUP, "linksEntities");
    A.linkCategories = t.Field("ecs.setup.categories", "limits", SETUP, "linksCategories");
    A.inventoryFlags = t.Field("ecs.setup.flags", "limits", SETUP, "inventoryFlags");
    const char* SHAPE = "keen::ecs::TriggerShape";
    A.zoneShape = t.Field("ecs.trigger.shape", "zones", SHAPE, "shape");
    A.zoneBox = t.Enum("ecs.trigger.box", "zones", "keen::ecs::TriggerShapeType", "Box");
    A.zoneRange = t.Field("ecs.trigger.rangeX", "zones", SHAPE, "rangeX");
    const uint64_t rangeY = t.Field("ecs.trigger.rangeY", "zones", SHAPE, "rangeY"), rangeZ = t.Field("ecs.trigger.rangeZ", "zones", SHAPE, "rangeZ");
    t.Check("ecs.trigger.rangeY", rangeY == A.zoneRange + 4 && rangeZ == A.zoneRange + 8, "a trigger's three ranges no longer follow each other");
    A.zoneOffsetLocal = t.Field("ecs.trigger.localOffset", "zones", SHAPE, "offset.localOffset");
    A.zoneOffsetWorld = t.Field("ecs.trigger.worldOffset", "zones", SHAPE, "offset.worldOffset");
    A.zoneOffsetTurn = t.Field("ecs.trigger.turn", "zones", SHAPE, "offset.orientationOffset");
    A.abandoned = t.Field("ecs.base.wasAbandoned", "zones", "keen::ecs::BaseIdComponent", "wasAbandoned");
    A.orientation = t.Field("ecs.transform.orientation", "zones", "keen::ecs::CurrentTransform", "transform.orientation");

    {
        const char *f = "break", *BASE = "keen::ecs::BaseHitEvent", *HIT = "keen::ecs::HitEvent", *PLACE = "keen::ecs::CurrentTransform";
        Hit& h = A.hit;
        h.size = t.Size("event.hit.size", f, HIT);
        const uint64_t base = t.Size("event.hit.baseSize", f, BASE);
        h.rootTarget = t.Field("event.hit.rootTarget", f, HIT, "rootTargetId");
        h.transform = t.Field("event.hit.transform", f, BASE, "targetTransform");
        h.volumeLo = t.Field("event.hit.volumeMin", f, BASE, "volumeMin");
        h.volumeHi = t.Field("event.hit.volumeMax", f, BASE, "volumeMax");
        h.material = t.Field("event.hit.material", f, BASE, "materialB");
        h.position = t.Field("event.hit.position", f, BASE, "position");
        h.direction = t.Field("event.hit.direction", f, BASE, "hitDirection");
        h.target = t.Field("event.hit.target", f, BASE, "targetId");
        h.flags = t.Field("event.hit.flags", f, BASE, "flags");
        h.hasVolume = t.Field("event.hit.hasVolume", f, BASE, "hasVolume");
        const uint64_t bit = t.Enum("event.hit.killingBlow", f, "keen::ecs::HitEventFlags", "WasKillingBlow");
        const uint64_t quiet = t.Enum("event.hit.noNumber", f, "keen::ecs::HitEventFlags", "HideEffective");
        h.breaks = 1u << (bit & 31) | 1u << (quiet & 31);
        t.Check("event.hit.killingBlow", bit < 32 && quiet < 32, "the flags no longer fit their field");
        A.transformSize = t.Size("transform.size", f, "keen::WorldTransform");
        A.turn = t.Field("transform.turn", f, PLACE, "transform.orientation");
        A.scale = t.Field("transform.scale", f, PLACE, "transform.scale");
        t.Check("event.hit.size", h.size > 8 && h.size <= 0xff, "an event may have 8 to 255 bytes");
        t.Check("event.hit.rootTarget", h.rootTarget >= base && h.rootTarget + 4 <= h.size, "a hit no longer starts with what all hits share");
        t.Check("transform.size", h.transform + A.transformSize <= base && A.turn + 16 <= A.transformSize && A.scale + 12 <= A.transformSize, "a place has another shape");
    }

    A.owner = t.Field("ecs.owner", "ripe", "keen::ecs::OwnerRelationship", "ownerEntityId");
    A.levels = t.Field("ecs.upgrade.levels", "ripe", "keen::ecs::Upgrade", "levels");
    A.levelSize = t.Size("ecs.upgradeData.size", "ripe", "keen::ecs::UpgradeData");
    A.levelEntity = t.Field("ecs.upgradeData.entity", "ripe", "keen::ecs::UpgradeData", "upgradeEntity");
    A.level = t.Field("ecs.upgradeData.level", "ripe", "keen::ecs::UpgradeData", "level");
    A.spawnedLevel = t.Field("ecs.dynamicUpgrade.spawnedLevel", "ripe", "keen::ecs::DynamicUpgrade", "spawnedLevel");
    A.shouldDestroy = t.Field("ecs.destroyOnLoot.shouldDestroy", "taken", "keen::ecs::DestroyOnLoot", "shouldDestroy");
    A.lootNode = t.Field("ecs.sceneLootNodeId.id", "chests", "keen::ecs::SceneLootNodeId", "id");
    A.lockItem = t.Field("ecs.interactionLock.requiredItem", "chests", "keen::ecs::InteractionLock", "requiredItem");
    A.lockAmount = t.Field("ecs.interactionLock.requiredItemAmount", "chests", "keen::ecs::InteractionLock", "requiredItemAmount");
    A.lockWater = t.Field("ecs.interactionLock.enableWaterLock", "chests", "keen::ecs::InteractionLock", "enableWaterLock");
    A.lockToggle = t.Field("ecs.interactionLock.enableToggleLock", "chests", "keen::ecs::InteractionLock", "enableToggleLock");
    A.lockBuff = t.Field("ecs.interactionLock.enableBuffLock", "chests", "keen::ecs::InteractionLock", "enableBuffLock");
    A.lockDaytime = t.Field("ecs.interactionLock.enableDaytimeLock", "chests", "keen::ecs::InteractionLock", "enableDaytimeLock");
    A.lockUsed = t.Field("ecs.dynamicInteractionLock.itemUsed", "chests", "keen::ecs::DynamicInteractionLock", "itemUsed");

    A.inventoryActions = FindSystem(t, "inventory_actions");
    t.Derived("fn.inventoryActions", "salvage", A.inventoryActions ? int64_t(A.inventoryActions - t.Src().base) : -1,
              "the server's inventory_actions system was not found by its name, or starts in another way");
    A.inputAction = t.Field("ecs.input.itemAction", "salvage", "keen::ecs::PlayerInput", "fromClient.itemAction");
    A.consumedAction = t.Field("ecs.consumed.itemAction", "salvage", "keen::ecs::ServerConsumedPlayerInput", "consumedItemAction");
    const char* ACTION = "keen::ecs::ItemAction";
    A.actionSlot = t.Field("ecs.itemAction.slot", "salvage", ACTION, "inventorySlotId");
    A.actionSecond = t.Field("ecs.itemAction.second", "salvage", ACTION, "secondarySlotId");
    A.actionVersion = t.Field("ecs.itemAction.version", "salvage", ACTION, "versionData");
    A.actionType = t.Field("ecs.itemAction.type", "salvage", ACTION, "type");
    const uint64_t actionSize = t.Size("ecs.itemAction.size", "salvage", ACTION), version = t.Size("ecs.version.size", "salvage", "keen::VersionedData");
    t.Check("ecs.itemAction.size", actionSize == 24, "an item request is no longer 24 bytes");
    t.Check("ecs.version.size", version == 4, "a request's version is no longer a 32-bit number");
    A.slotEntity = t.Field("ecs.slot.entity", "salvage", "keen::InventorySlotId", "entityId");
    A.slotIndex = t.Field("ecs.slot.index", "salvage", "keen::InventorySlotId", "slotIndex");
    A.slotSize = t.Size("ecs.slot.size", "salvage", "keen::InventorySlotId");
    t.Check("ecs.slot.size", A.slotSize == 8, "a slot's id is no longer 8 bytes");
    A.salvage = t.Enum("ecs.itemAction.trash", "salvage", "keen::ecs::ItemActionType", "Trash");
    A.itemFlags = t.Field("item.flags", "salvage", INFO, "flags");
    A.flagSalvageable = t.Enum("item.flag.salvageable", "salvage", "keen::ItemFlag", "IsSalvageable");
    A.flagTwitch = t.Enum("item.flag.twitch", "salvage", "keen::ItemFlag", "TwitchDrop");
    A.itemMaxLevel = t.Field("item.levelRange.max", "salvage", INFO, "itemLevelRange.maxLevel");
    const char* STATE = "keen::ecs::ItemState";
    A.stateSlot = t.Field("ecs.itemState.slot", "salvage", STATE, "containedInSlotId");
    A.stateItem = t.Field("ecs.itemState.itemId", "salvage", STATE, "itemId");
    A.stateMask = t.Field("ecs.itemState.mask", "salvage", STATE, "itemState");
    A.stateRarity = t.Field("ecs.itemState.rarity", "salvage", STATE, "itemRarityUi");
    A.stateLevel = t.Field("ecs.itemState.level", "salvage", STATE, "itemLevelUi");
    A.stateEquipped = t.Enum("item.state.equipped", "salvage", "keen::ItemStateFlag", "IsEquipped");
    A.pickupLevel = t.Field("ecs.pickup.level", "looseGear", "keen::ecs::RuntimePickupItem", "data.level");
    A.pickupRarity = t.Field("ecs.pickup.rarity", "looseGear", "keen::ecs::RuntimePickupItem", "data.rarity");
    t.Check("ecs.pickup.rarity", A.pickupRarity == A.pickupLevel + 1, "a loose item's level is no longer a single byte");

    // a player leaving: mov rdx, [server+n]; test rdx, rdx; je; mov ecx, [slot]; lea r8, text; mov rax, [slot+account]; lea r9, ..: the
    // host's own line in the chat, from this player
    A.chatStore = t.Code1("chat.store", "tell", "48 8B 56 ?? 48 85 D2 74 ?? 8B 0F 4C 8D 05 ?? ?? ?? ?? 48 8B 47 ?? 4C 8D 4C 24 50", 3, 1, 8, 0x7f);

    A.items = t.On("items");
    A.tell = t.On("tell");
    A.salvaging = t.On("salvage");
    A.actionBar = t.Field("ecs.slots.actionBar", "backpack,taming", "keen::ecs::SlotSelection", "actionbarEntityIds");
    A.barSelected = t.Field("ecs.slots.selected", "taming", "keen::ecs::SlotSelection", "actionbarSlotSelection.index");
    const uint64_t selected = t.Size("ecs.slots.selected.size", "taming", "keen::ActionbarSlotSelection");
    t.Check("ecs.slots.selected.size", selected == 1, "the selected place in the action bar is no longer a single byte");
    A.itemPlaced = t.Field("item.placedEntity", "taming", INFO, "equipment.placedEntity");
    A.animalFood = t.Enum("item.category.animalFood", "taming", "keen::ItemCategory", "AnimalFood");
    t.Size("ecs.foodBait.size", "taming", "keen::ecs::FoodBait"); // thrown bait is told by this part of it
    A.wildState = t.Field("ecs.wildlife.state", "taming", "keen::ecs::DynamicWildlife", "state");
    A.wildProgress = t.Field("ecs.wildlife.progress", "taming", "keen::ecs::DynamicWildlife", "tamingProgress");
    A.statePursue = t.Enum("wildlife.state.pursue", "taming", "keen::wildlife::State", "FoodBaitPursue");
    A.stateEat = t.Enum("wildlife.state.eat", "taming", "keen::wildlife::State", "FoodBaitEat");
    A.taming = t.On("taming");
    Sight(t);
    A.sight = t.On("sight");
    A.salvageBackpack = t.On("backpack");
    A.looseGear = t.On("looseGear");
    A.corpse = t.On("corpse");
    A.loose = t.On("loose");
    A.limits = t.On("limits");
    A.zones = t.On("zones");
    A.ripe = t.On("ripe");
    A.taken = t.On("taken");
    A.chests = t.On("chests");
    A.breaking = t.On("break");
}

// UiDispatch's jump table (as Quick Deposit reads it): "dec eax; mov rdi, rcx; cmp eax, last; ja; ... movzx eax, byte
// [rcx+rax+bytes]; mov r8d, [rcx+rax*4+targets]". Each command number's case, or nothing when it has another shape.
struct Cases {
    uint32_t last = 0;
    int32_t bytes = 0, targets = 0;
    uint8_t* Case(const layout::Table& t, uint32_t id) const // id 1..last+1
    {
        const auto& s = t.Src();
        if (!id || id - 1 > last) return nullptr;
        uint8_t entry = 0;
        s.read(s.base + bytes + (id - 1), &entry, 1);
        int32_t target = 0;
        s.read(s.base + targets + 4 * size_t(entry), &target, 4);
        return target > 0 && uint64_t(target) + 0x100 < s.size ? s.base + target : nullptr;
    }
};

bool ReadCases(const layout::Table& t, uint8_t* dispatch, Cases& out)
{
    if (!dispatch) return false;
    const auto& s = t.Src();
    uint8_t head[0x60]{};
    s.read(dispatch, head, sizeof(head));
    if (head[0x1a] != 0xFF || head[0x1b] != 0xC8 || head[0x1c] != 0x48 || head[0x1d] != 0x8B || head[0x1e] != 0xF9 || head[0x1f] != 0x3D)
        return false;
    memcpy(&out.last, head + 0x20, 4);
    for (size_t i = 0x25; i + 8 <= sizeof(head); ++i) {
        if (!out.bytes && head[i] == 0x0F && head[i + 1] == 0xB6 && head[i + 2] == 0x84) memcpy(&out.bytes, head + i + 4, 4);
        if (!out.targets && head[i] == 0x8B && head[i + 1] == 0x84 && (head[i - 1] & 0xF0) == 0x40) memcpy(&out.targets, head + i + 3, 4);
    }
    return out.last > 0 && out.last < 0x200 && out.bytes > 0 && out.targets > 0 && uint64_t(out.bytes) + out.last < s.size;
}

// The one command number whose case does what match says, or -1 (none, or several).
template <class Match> int CommandWith(layout::Table& t, const Cases& cases, Match match)
{
    int hit = -1, hits = 0;
    for (uint32_t id = 1; id <= cases.last + 1; ++id)
        if (uint8_t* c = cases.Case(t, id); c && match(c)) hit = int(id), ++hits;
    return hits == 1 ? hit : -1;
}

constexpr uint32_t Fnv(const char* name)
{
    uint32_t h = 0x811c9dc5u;
    for (; *name; ++name) h = (h ^ uint8_t(*name)) * 0x01000193u;
    return h;
}

// The player's own client: what the window sends and reads, where the ring lies, what the camera sees.
void Client(layout::Table& t)
{
    t.Declare("window", "the settings window, and asking the host");
    t.Declare("ask", "settings on somebody else's server");
    t.Declare("feet", "the ring around the player's feet");
    t.Declare("camera", "drawing the ring where it lies");
    const char *w = "window", *a = "ask";
    t.Requires(a, w);
    const auto& s = t.Src();
    A.dispatch = t.Function("fn.UiDispatch", w, "48 81 EC ?? ?? 00 00 0F B6 02 48 8B F2 FF C8 48 8B F9", -13);
    constexpr char kAppUi[] = "48 83 EC 28 48 8B 81 ?? ?? ?? ?? 4C 8B C2 4C 8B C9 48 85 C0 74 ?? 80 78 20 00 74 ?? 4C 8B 90 ?? ?? ?? ?? 4D 85 D2";
    A.appUi = t.Code("app.ui", w, kAppUi, 7, "8B B7 ?? ?? ?? ?? 48 8B D8 48 89 45 67", 2, 0x10000, 0x100000);
    A.gameClient = t.Code1("ui.gameClient", w, kAppUi, 0x1f, 4, 0x10, 0x1000);
    A.clientHandle = t.Code("client.playerHandle", a, "39 BF ?? ?? ?? ?? 75 ?? 4C 39 7C 24 58", 2, "8D 8F ?? ?? ?? ?? E8 ?? ?? ?? ?? 89 43 10", 2, 0x10000, 0x1000000);

    Cases cases;
    const bool have = ReadCases(t, A.dispatch, cases);
    t.Derived("uicmd.cases", w, have ? int64_t(cases.bytes) - 1 : -1, "no dispatcher cases"); // command 0's byte-table entry (patch simulator)
    t.Derived("uicmd.casesLast", w, have ? int64_t(cases.last) + 1 : -1, "no dispatcher cases");
    const char* why = have ? "no case or several cases do it" : A.dispatch ? "the dispatcher has another shape" : "no dispatcher";
    auto starts = [&](uint8_t* c, const char* pattern) { return t.CountIn(c, layout::Table::PatternLength(pattern), pattern) == 1; };
    // send chat: "cmp byte [client + allowed], 0; jne; cmp byte [command + 1], 4" (text chat off: only type 4 goes)
    constexpr char kChatCase[] = "80 BF ?? ?? ?? 00 00 75 ?? 80 7A 01 04";
    A.cmdSendChat = t.Byte("uicmd.sendChat", a, have ? CommandWith(t, cases, [&](uint8_t* c) { return starts(c, kChatCase); }) : -1, why);
    {
        uint8_t* c = have && A.cmdSendChat ? cases.Case(t, A.cmdSendChat) : nullptr;
        A.chatAllowed = t.At("chat.allowed", a, c, 0, kChatCase, 2, 4, 1, 0x800000);
        // it reads the text's length behind the text (command + 2), and the client's chat log
        constexpr char kLength[] = "0F B7 92 ?? ?? 00 00", kStore[] = "48 8B 97 ?? ?? 00 00";
        uint8_t *length = nullptr, *store = nullptr;
        if (c && t.CountIn(c, 0x70, kLength, &length) != 1) length = nullptr;
        if (c && t.CountIn(c, 0x70, kStore, &store) != 1) store = nullptr;
        A.chatText = t.At("cmd.chat.text", a, length, 0, kLength, 3, 4, 0x80, 0x400);
        A.clientChat = t.At("client.chat", a, store, 0, kStore, 3, 4, 0x10, 0x1000);
    }
    // open a screen: takes the byte after the command's number and sends a keen::ecs::OpenHudScreenEvent
    constexpr char kOpenCase[] = "48 8B 87 ?? ?? 00 00 48 85 C0 0F 84 ?? ?? ?? ?? 48 83 78 ?? 00 0F 84 ?? ?? ?? ?? 48 83 BF ?? ?? ?? ?? 00 0F B6 72 01";
    A.cmdOpenScreen = t.Byte("uicmd.openScreen", w, have ? CommandWith(t, cases, [&](uint8_t* c) {
        uint8_t* type = nullptr;
        if (!starts(c, kOpenCase) || t.CountIn(c, 0x90, "41 B8 ?? 00 00 00 8B 15 ?? ?? ?? ??", &type) != 1) return false;
        int32_t rel = 0;
        uint32_t id = 0;
        s.read(type + 8, &rel, 4);
        uint8_t* from = type + 12 + rel;
        if (from < s.base || from + 4 > s.base + s.size) return false;
        s.read(from, &id, 4);
        return id == Fnv("keen::ecs::OpenHudScreenEvent");
    }) : -1, why);
    const char* SCREEN = "keen::HudScreenType";
    A.screenPlaying = uint8_t(t.Enum("screen.InGame", w, SCREEN, "InGame"));
    A.screenInventory = uint8_t(t.Enum("screen.Backpack", w, SCREEN, "Backpack"));
    A.screenMenu = uint8_t(t.Enum("screen.SystemMenu", w, SCREEN, "SystemMenu"));
    A.screenPanel = uint8_t(t.Enum("screen.FeedingStation", w, SCREEN, "FeedingStation"));
    A.uiScreen = t.Code("ui.screen", w, "80 BB ?? ?? ?? ?? 30 74 ?? 45 32 F6", 2, "80 BF ?? ?? ?? ?? 01 75 ?? 4D 85 C0", 2, 0x100, 0x100000);

    A.playerPosition = t.Code("world.playerPos", "feet", "11 8F ?? ?? ?? ?? 4D 89 AF ?? ?? ?? ??", 2,
                              "89 BB ?? ?? ?? ?? 48 89 BB ?? ?? ?? ?? 48 89 BB ?? ?? ?? ?? C7 83 ?? ?? ?? ?? 00 00 80 3F", 2, 0x100, 0x100000);
    // both matrices go to Project together: "lea r8, [client + view]; ...; lea r9, [r8 + size]"
    constexpr char kCamera[] = "4D 8D 81 ?? ?? 00 00 0F 57 C0 66 89 44 24 51 0F B6 44 24 73 4D 8D 48 ??";
    A.cameraView = t.Code1("camera.view", "camera", kCamera, 3, 4, 0x100, 0x100000);
    A.cameraProjection = A.cameraView + t.Code1("camera.view.size", "camera", kCamera, 23, 1, 0x40, 0x40);
    const uint8_t* project = t.Function("fn.Project", "camera", "4C 8B DC 53 48 81 EC 10 01 00 00 F3 0F 10 2D ?? ?? ?? ??");
    uint8_t *use = s.find ? s.find(kCamera) : nullptr, *site = nullptr;
    const bool projects = use && project && t.CallsIn(t.FunctionOf(use), project, &site, 1) >= 1;
    t.Check("camera.view", projects, "those two matrices are not used for drawing in the world");
}

} // namespace

void ResolveServer(layout::Table& t)
{
    Host(t);
}

void ResolveClient(layout::Table& t)
{
    Host(t);
    Client(t);
    t.Declare("ring", "the window's ring follows the ground (it lies flat without this)");
    t.Declare("panel", "the settings window's look");
    t.Declare("picker", "the item window");
    t.Declare("trim", "section headers and outlines in the window");
    t.Declare("frame", "the item window's dialog frame");
    t.Declare("button", "the item window's stone buttons");
    t.Declare("typing", "searching in the item window");
    t.Declare("icons", "the items' own pictures in the item window");
    t.Declare("arrows", "the game's arrows in the item window");
    t.Declare("bar", "the game's scroll bar in the item window");
    t.Declare("rarities", "the game's words and colors for rarities");
    t.Declare("frames", "the window's input read once a frame");
    t.Declare("marks", "marking items in the backpack for auto loot to leave");
    t.Declare("tips", "the key hint for marking an item");
    t.Declare("why", "why an item stays, in the loot window's item details");
    t.Requires("marks", "window");
    t.Requires("marks", "picker");
    t.Requires("tips", "marks");
    t.Requires("why", "window,picker,frames");
    t.Requires("picker", "items,panel");
    const char* INFO = "keen::ItemInfo";
    A.itemName = t.Field("item.name", "picker", INFO, "name");
    A.itemIcon = t.Field("item.iconImage", "picker", INFO, "iconImage");
    A.locaText = t.Function("fn.LocaText", "picker", kLocaAfter, -18);
    A.root = FindRoot(t);
    t.Derived("ui.root", "picker,typing,frames", A.root ? int64_t(reinterpret_cast<uint8_t*>(A.root) - t.Src().base) : -1,
              "the UI root's loads disagree or were not found");
    // BeginWidget loads the context from the root; drawing an image does nothing unless the context is in the drawing pass
    A.uiContext = t.Code1("ui.root.context", "frames", "40 53 48 83 EC 20 48 8B 05 ?? ?? ?? ?? 48 8B D9 45 33 C0 48 8B 48 ??", 22, 1, 8, 0x7f);
    uint8_t* image = t.Function("fn.DrawImage", "frames,marks", "4D 8B 09 45 8B 00 E9 ?? ?? ?? ?? CC");
    uint8_t* target = nullptr;
    if (image) {
        int32_t rel = 0;
        t.Src().read(image + 7, &rel, 4);
        target = image + 11 + rel;
        if (target < t.Src().base || target + 0x40 > t.Src().base + t.Src().size) target = nullptr;
    }
    constexpr char kDraws[] = "48 8B 41 08 48 8B 48 50 48 8B 49 18 48 85 C9 74 ?? 83 79 ?? ?? 75 ??";
    A.uiPass = t.At("ui.context.pass", "frames", target, 0, kDraws, 19, 1, 1, 0x7f);
    A.uiDrawPass = t.At("ui.pass.draw", "frames", target, 0, kDraws, 20, 1, 1, 16);
    A.drawImageReal = target;
    t.Derived("fn.DrawImageReal", "marks", target && t.CountIn(target, layout::Table::PatternLength(kDraws), kDraws) == 1 ? int64_t(target - t.Src().base) : -1, "DrawImage's stub leads to other code");
    const char* B = "keen::FbUiBundle";

    // ---- marking items in the backpack ----
    A.itemSlot = t.Function("fn.ItemSlot", "marks", "48 8B C4 55 41 57 48 8D A8 D8 FD FF FF");
    // A number read at the one place inside a found function whose code looks like this.
    const auto inside = [&](const char* name, const char* feature, uint8_t* fn, size_t length, const char* code, int index, int width, uint64_t lo, uint64_t hi) {
        uint8_t* at = nullptr;
        if (!fn || t.CountIn(fn, length, code, &at) != 1) at = nullptr;
        return t.At(name, feature, at, 0, code, index, width, lo, hi);
    };
    A.slotItem = inside("ui.itemSlot.item", "marks", A.itemSlot, 0x400, "49 8B 07 44 39 70 ?? 0F 85", 6, 1, 4, 0x40);                          // is it empty
    A.slotKey = inside("ui.itemSlot.key", "marks", A.itemSlot, 0x1600, "48 8B 4F ?? 45 33 E4 48 85 C9 74 ?? E8", 3, 1, 4, 0x40);               // is there a key to show on it
    A.slotSelected = inside("ui.itemSlot.selected", "marks", A.itemSlot, 0x1200, "45 38 B5 ?? ?? ?? ?? 0F 84 ?? ?? ?? ?? B2 04", 3, 4, 0x40, 0x200); // a controller is on it: its glow
    A.iconForbidden = t.FieldIn("bundle.forbidden", "marks", B, "keen::FbUiGenericIcons", "forbidden");
    A.iconCheck = t.FieldIn("bundle.checkmark", "marks", B, "keen::FbUiGenericIcons", "checkmark");
    A.screenLootChest = uint8_t(t.Enum("screen.ReadOnlyLootChest", "marks,why", "keen::HudScreenType", "ReadOnlyLootChest"));
    A.screenStorage = uint8_t(t.Enum("screen.StorageChest", "marks", "keen::HudScreenType", "StorageChest"));
    constexpr char kBarOptions[] = "44 38 03 74 ?? C7 45 ?? 00 00 20 41 44 38 43 01 74"; // a row (+0), and a filled one (+1), which spaces its hints itself
    A.hintBar = t.Function("fn.HintBar", "tips", "48 89 5C 24 20 55 56 57 41 54 41 55 48 8D 6C 24 C9 48 81 EC B0 00 00 00");
    t.Check("fn.HintBar", A.hintBar && t.CountIn(A.hintBar, 0xa0, kBarOptions) == 1, "its options are read differently");
    {
        uint8_t* body = t.Src().find ? t.Src().find("48 81 EC ?? ?? 00 00 F6 41 1A 04") : nullptr;
        A.hintEntry = body ? t.FunctionOf(body) : nullptr;
        t.Derived("fn.HintEntry", "tips", A.hintEntry ? int64_t(A.hintEntry - t.Src().base) : -1, body ? "no function entry" : "signature not found");
        A.hintOwnText = inside("hint.ownText", "tips", A.hintEntry, 0x200, "38 5F ?? 74 0C 0F 11 65 ?? 88 5D", 2, 1, 0x38, 0x7f);
    }
    A.uiBindings = t.Code("ui.bindings", "tips", "8D 82 ?? ?? ?? ?? 0F 10 00 48 8D 54 24 40", 2, "8D 81 ?? ?? ?? ?? 0F 10 00 48 8D 4C 24 20", 2, 0x1000, 0x100000);
    const uint64_t record = t.Code1("hint.record", "tips", "48 69 C8 ?? ?? 00 00 49 8D 40 10 48 03 C1 49 83 38 00 48 0F 45 C8 48 8D 81", 3, 4, 0x40, 0x1000);
    t.Check("hint.record", record == 0xc4, "an action's binding is laid out differently (game_hints.h)");
    const char* ACTION = "keen::input_mapping::runtime::UiActionId";
    A.actionTip = uint8_t(t.Enum("action.OpenServerFilter", "tips", ACTION, "OpenServerFilter")); // (does nothing in a world)
    A.actionSort = uint8_t(t.Enum("action.SortBackpack", "tips", ACTION, "SortBackpack"));
    A.actionTutorial = uint8_t(t.Enum("action.ShowTutorial", "tips", ACTION, "ShowTutorial"));
    A.actionBack = uint8_t(t.Enum("action.Back", "tips", ACTION, "Back"));

    // ---- why an item stays, in the loot window's item details ----
    {
        // doLootHud goes home unless its screen is up and something is looted: cmp byte [client + screen], ReadOnlyLootChest; ...;
        // lea rax, [client + looted]; cmp dword [rax], 0
        constexpr char kLooted[] = "80 BE ?? ?? 00 00 ?? 48 89 B5 ?? ?? 00 00 75 ?? 48 8D 86 ?? ?? 00 00 44 39 38 0F 84";
        A.looted = t.Code1("ui.looted", "why", kLooted, 19, 4, 0x100, 0x100000);
        uint8_t* at = t.Src().find ? t.Src().find(kLooted) : nullptr;
        uint8_t* hud = at ? t.FunctionOf(at) : nullptr;
        uint32_t screen = 0;
        uint8_t shown = 0;
        if (at) t.Src().read(at + 2, &screen, 4), t.Src().read(at + 6, &shown, 1);
        t.Check("ui.looted", at && screen == A.uiScreen && shown == A.screenLootChest, "the loot window's own check reads another screen");
        // the two ends of doItemDetailView: its text column, then the column around it
        constexpr char kViewEnd[] = "E8 ?? ?? ?? ?? 48 8D 8D ?? ?? 00 00 E8 ?? ?? ?? ?? 80 BE ?? ?? 00 00 00 74 ?? 48 8B 05";
        uint8_t* end = t.Src().find ? t.Src().find(kViewEnd) : nullptr;
        uint8_t* view = end && t.CallTarget(end) && t.CallTarget(end) == t.CallTarget(end + 12) ? t.FunctionOf(end) : nullptr;
        A.viewEnd = view ? end : nullptr;
        t.Derived("itemView.end", "why", view ? int64_t(end - t.Src().base) : -1, end ? "not two widgets that end" : "signature not found");
        // doLootHud's one call to a function that calls doItemDetailView
        uint8_t *front = nullptr, *site = nullptr;
        int fronts = 0;
        const core::Code body = core::BodyOf(t, view ? hud : nullptr);
        for (size_t i = 0; i + 5 <= body.b.size(); ++i) {
            uint8_t* callee = body.b[i] == 0xe8 ? t.CallTarget(body.fn + i) : nullptr;
            if (!callee || t.FunctionOf(callee) != callee || t.CallsIn(callee, view, nullptr, 0) != 1) continue;
            ++fronts, front = callee, site = body.fn + i;
        }
        A.lootView = fronts == 1 ? site : nullptr;
        t.Derived("loot.itemView", "why", fronts == 1 ? int64_t(site - t.Src().base) : -1, "the loot window does not show its item once");
        A.viewItem = core::InFn(t, "itemView.item", "why", core::BodyOf(t, fronts == 1 ? front : nullptr), "8B 4B ?? E8 ?? ?? ?? ?? 48 8B D0", 2, 1, 4, 0x40);
        A.viewText = t.FieldIn("bundle.secondaryText", "why", B, "keen::FbUiCharacterStyles", "secondaryText");
    }

    A.fill = t.FieldIn("bundle.fill", "panel", B, "keen::FbUiGradients", "whiteToBlackTest");
    A.flame = t.FieldIn("bundle.flameIcon", "panel", B, "keen::FbUiIcons", "flameIcon");
    A.outline = t.FieldIn("bundle.outline", "trim", B, "keen::FbUiMenu", "basicWidgetHighlightOutline");
    A.styleDefault = t.FieldIn("bundle.defaultStyle", "panel,picker", B, "keen::FbUiCharacterStyles", "defaultStyle");
    A.styleColour = t.Field("ui.style.color", "panel,picker", "keen::UiCharacterStyle", "color");
    A.heading = t.FieldIn("bundle.header1", "picker", B, "keen::FbUiMenuCharacterStyles", "header1");
    A.highlight = t.FieldIn("bundle.highlight", "picker", B, "keen::FbUiMenu", "basicWidgetColorHighlighted");
    A.gradient = t.FieldIn("bundle.gradient", "picker", B, "keen::FbUiGradients", "alphaToLeftRight");
    A.rowBackground = t.FieldIn("bundle.row.background", "picker", B, "keen::FbUiMenu", "basicWidgetBackground");
    A.rowColour = t.FieldIn("bundle.row.color", "picker", B, "keen::FbUiMenu", "basicWidgetColor");
    A.nineSliceBorder = t.FieldIn("ui.nineSlice.border", "picker", "keen::UiNineSliceTexture", "keen::UiNineSliceTexture", "border");
    A.nineSlice = t.Function("ui.nineSlice", "picker", "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 20 57 48 83 EC 30 48 8B F2");
    A.fancyBox = t.Function("ui.fancyBox", "frame", "48 8B C4 55 41 56 48 8D A8 B8 FE FF FF 48 81 EC 38 02 00 00 48 89 58 20");
    // the text editor's "a field has the keyboard" byte of the UI owner (the game's own keys rest while it is set)
    A.textInput = t.Code("ui.owner.textInput", "typing", "8D 83 ?? ?? ?? ?? 0F 10 81 ?? ?? ?? ??", 2, "8D 81 ?? ?? ?? ?? 48 0F 45 D0 40 38 32", 2);
    A.oldButton = t.Src().find && t.Src().find(kButtonOld);
    A.doButton = t.FunctionAny("ui.doButton", "button", {kButtonOld, kButtonNew});
    A.itemPicture = t.Function("fn.DrawItemIcon", "icons", "48 89 5C 24 10 48 89 6C 24 20 57 48 83 EC 50 49 8B D9 49 8B F8 48 8B E9 4D 85 C0 75 12 32 C0");
    A.turnedImage = t.Function("ui.turnedImage", "arrows", "48 8B 44 24 30 4D 8B 09 45 8B 00 4C 8B 10 48 8B 44 24 28 4C 89 54 24 30 F2 0F 10 00 F2 0F 11 44 24 28 E9");
    A.imageShape = t.Function("ui.imageShape", "arrows", "48 83 EC 68 0F 10 02 48 8B 49 10 48 8D 54 24 40 33 C0 C7 44 24 30 ?? ?? ?? ?? 0F 11 44 24 40 48 89 44 24 34");
    A.arrow = t.FieldIn("bundle.arrowRight", "arrows", B, "keen::FbUiGenericIcons", "arrowRight");
    A.barThumb = t.FieldIn("bundle.scrollbar.slider", "bar", B, "keen::FbUiMenuScrollbar", "slider");
    A.barTrack = t.FieldIn("bundle.scrollbar.range", "bar", B, "keen::FbUiMenuScrollbar", "range");
    A.barTint = t.FieldIn("bundle.scrollbar.rangeTint", "bar", B, "keen::FbUiMenuScrollbar", "rangeTint");
    static constexpr const char* kColours[5] = {"common", "uncommon", "rare", "epic", "legendary"};
    static constexpr const char* kWords[5] = {"rarityCommon", "rarityUncommon", "rarityRare", "rarityEpic", "rarityLegendary"};
    static constexpr const char* kColourNames[5] = {"bundle.rarity.common", "bundle.rarity.uncommon", "bundle.rarity.rare", "bundle.rarity.epic", "bundle.rarity.legendary"};
    static constexpr const char* kWordNames[5] = {"loca.rarity.common", "loca.rarity.uncommon", "loca.rarity.rare", "loca.rarity.epic", "loca.rarity.legendary"};
    for (int i = 0; i < 5; ++i) {
        A.rarityColours[i] = t.FieldIn(kColourNames[i], "rarities", B, "keen::FbUiRarityColors", kColours[i]);
        A.rarityWords[i] = t.FieldIn(kWordNames[i], "rarities", B, "keen::FbUiLocaRpgTerms", kWords[i]);
    }
    // The registration of a singleton: "singletons[i].<+0xbc> = n" in its loop, and "&singletons[i].hash" for its name.
    t.Fixed("ui.owner", "window,panel,picker", 0xd0, "root +0xd0 the UI's owner (FindRoot matches it), +0xc8 its pictures and styles; owner -> +0x38 the UI root's client");
    t.Fixed("ui.widget", "panel,picker", 0x114, "a widget's position +0x70, sort +0x6c, rect +0x114; a label's alignment +0x38; an option row's label +0xc08, count +0xc00, arrows +0xc3a");
    A.mouseScale = t.Fixed("window.mouseScale", "panel", 0x68, "of the object behind the game's window, whose +8 must be that window; only used when it reads as a sensible factor");
    t.Fixed("ui.slider", "panel", 0x30, "a slider's range +0x30, live +0x38, step +0x40, label share +0x44, focus +0x3d");
    constexpr char kSingletons1[] = "48 8B 87 ?? ?? ?? ?? 89 B4 03 BC 00 00 00 48 FF C6 48 81 C3 ?? ?? ?? ?? 48 3B B7";
    constexpr char kSingletons2[] = "4C 8B B7 ?? ?? ?? ?? 48 8D 8F ?? ?? ?? ?? 49 8D 96 ?? ?? ?? ?? 48 03 D3";
    A.clientWorld = t.Code("client.world", "ring,feet", "8B 8F ?? ?? ?? ?? 33 DB 0F 10 72 04", 2, "83 B9 ?? ?? ?? ?? 00 8B FA 48 8B D9", 2, 0x10000, 0x1000000);
    A.singletons = t.Code("world.singletons", "ring", kSingletons1, 3, kSingletons2, 3, 0x10000, 0x2000000);
    A.singletonSize = t.Code1("singleton.size", "ring", kSingletons1, 20, 4, 0x20, 0x1000);
    A.singletonHash = t.Code1("singleton.hash", "ring", kSingletons2, 17, 4, 8, 0x1000);

    // the ground's rays go into one realm of the voxel world: add rcx, [terrain + realms]
    const core::Code ray = core::BodyOf(t, t.Function("fn.TerrainRay", "ring", "48 8B C4 48 89 50 10 55 53 57 41 54 48 8D A8 58 FF FF FF 48 81 EC 88 01 00 00 41 0F 28 08 48 8B F9"));
    A.realms = core::InFn(t, "terrain.realms", "ring", ray, "48 03 8A ?? ?? 00 00", 3, 4, 0x100, 0x100000);

    // a hovered setting adds a key hint to the UI owner's list of 16, which only the screens with a hint bar empty: the
    // window drops its own again. Without this the list runs over, so no such window then.
    const uint64_t entry = t.Code1("ui.hint.entry", "panel,tips", "48 FF C6 49 83 C6 ?? 49 3B 74 24 08", 6, 1, 0x40, 0x80);
    A.hintList = t.Code1("ui.hint.list", "panel", "8D ?? ?? ?? ?? ?? 48 05 ?? ?? 01 00 4C 89", 2);
    const uint64_t count = t.Code("ui.hint.count", "panel", "8D 86 ?? ?? ?? ?? 4D 85 FF 48 0F 45 C8", 2, "8D 81 ?? ?? ?? ?? 48 0F 45 D0 44 88 2A", 2);
    t.Check("ui.hint.count", count == A.hintList + 16 * entry, "the count byte is not after 16 entries");
    A.hintCount = count - A.hintList;
    A.hintEntrySize = entry;
    t.Check("hint.ownText", A.hintOwnText < entry, "behind the hint's end");

    A.ring = t.On("ring");
    A.window = t.On("window");
    A.ask = t.On("ask");
    A.feet = t.On("feet");
    A.camera = t.On("camera");
    A.panel = t.On("panel");
    A.trim = t.On("trim");
    A.icons = t.On("icons");
    A.arrows = t.On("arrows");
    A.bar = t.On("bar");
    A.rarities = t.On("rarities");
    A.picker = t.On("picker");
    A.frame = t.On("frame");
    A.button = t.On("button");
    A.typing = t.On("typing");
    A.frames = t.On("frames");
    A.marks = t.On("marks");
    A.tips = t.On("tips");
    A.why = t.On("why");
}

} // namespace al_layout
