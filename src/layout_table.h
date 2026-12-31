#pragma once
// The game layout behind Auto Loot's item lists, limits and crop rule, found in the running build by layout::Table
// (layout.h; tools/patchsim/DESIGN.md). The same Resolve runs in the game and in the offline replay
// (tools/patchsim/replay). A value that is not found is missing (never a stale number) and only its feature is off.
#include "layout.h"

namespace al_layout {

// "movss xmm, [rip + disp]" in the loot system: length bytes, the disp32 last; vanilla: the number the game loads.
struct Load {
    uint8_t* at;
    uint32_t length;
    int32_t disp;
    float vanilla;
};

// An interaction event of the game: its bytes, and where who does it, to what, and which offer go.
struct Event {
    uint64_t size, guest, host, offer;
};

// The game's word that something was hit (keen::ecs::HitEvent), as far as breaking an object needs it.
struct Hit {
    uint64_t size, transform, volumeLo, volumeHi, material, position, direction, target, flags, hasVolume, rootTarget;
    uint32_t breaks; // the flags of a hit that breaks, without a number on the screen
};

struct Layout {
    // ---- the game's loot system: it runs for every player in every tick, over a context of pointers ----
    Load box, radius, radiusSpecial;    // the search box's half size, the reach, the reach in a special state
    uint8_t *pullJump, *collectCall;    // the branch that lets an item fly in; the caller's "collecting" question
    uint32_t pickupType;                // what its own search asks the spatial index for
    uint64_t ctxPosition, ctxIndex, ctxKnowledge, ctxWriter, ctxPlayers; // slots of the context (0 is the world)
    uint64_t writerFlags, writerQueue;  // the event writer: tick flags, the queue events go into
    uint8_t *entityIdOf, *allocEvent, *knowledgeOps, *component, *lookupType;
    uint64_t ctxSettings, ctxInput, settingFlags, settingCollect; // the player's settings and keys; "auto-collect loose loot" in the first
    uint8_t* inputHeld;                 // bool(input, key): is it held
    uint8_t inputAreaLoot;              // the key that collects loose loot
    uint64_t playerSize, playerMay, playerMayEdit; // ctxPlayers: a record per player id, what they may do, the bit to change the world
    // ---- entities: world -> storage -> a hash map of records; a record's archetype says where its components are ----
    uint64_t worldStorage, entityMap, mapCount, mapBits, mapCapacity, mapIds, mapRecords;
    uint64_t recordArchetype, recordData, recordRow, recordTemplate, archetypeOffsets, archetypeStrides, typeLimit;
    uint64_t typesA, typesB;            // the two maps from a component's id to its number, in what ctxIndex points at
    uint64_t templateName, templateParts; // each followed by its length / count
    // ---- interactions: keen::ecs::InteractionOfferRuntime and the events that answer one ----
    uint64_t offerVerb, offerOwnVerb, offerAcceptedBy, offerAccepted, offerId, offerOn, offerDisabled;
    Event accept, toggle, loot;
    uint64_t lootAll, lootKnowledge, lootKnowledgeCount, lootBypass;
    // ---- the host's player slots ----
    uint8_t* receive;                   // the host's chat receiver: it is handed the server
    uint64_t slots, playerSlotSize, playerSlotEntity, playerSlotAccount;
    bool reach, world, act, players, permissions, held;

    // ---- items ----
    uint8_t* itemLookup;                                                      // ItemInfoLookup(id, database)
    uint64_t itemId, itemCategory, itemName, itemIcon, itemDebugName, itemMaxStack; // keen::ItemInfo
    // ---- leaving items: a corpse's slots and loose items ----
    uint8_t *lootAction, *inventoryCall; // "loot this container", and its call that fetches the container's Inventory
    uint8_t *system, *query, *queryCall; // the loot system, the spatial query and the system's call of it
    uint64_t pickupData, pickupId;       // RuntimePickupItem -> PickupItemData -> item id
    // ---- counting ----
    uint64_t links, linkCategories, inventoryFlags; // keen::ecs::InventorySetup
    // ---- bases: the altar's keen::ecs::TriggerShape is the building zone ----
    uint64_t zoneShape, zoneBox, zoneRange, zoneOffsetLocal, zoneOffsetWorld, zoneOffsetTurn; // the ranges are half extents
    uint64_t abandoned, orientation;                // BaseIdComponent.wasAbandoned, WorldTransform.orientation
    // ---- breaking barrels, crates and furniture ----
    Hit hit;
    uint64_t transformSize, turn, scale;            // keen::WorldTransform and in it
    // ---- salvage: the server's "inventory_actions" system and the request it runs ----
    uint8_t* inventoryActions;
    uint64_t inputAction, consumedAction;                           // keen::ecs::PlayerInput / ServerConsumedPlayerInput
    uint64_t actionSlot, actionSecond, actionVersion, actionType;   // keen::ecs::ItemAction
    uint64_t slotEntity, slotIndex, slotSize;                       // keen::InventorySlotId
    uint64_t salvage;                                               // ItemActionType.Trash
    uint64_t itemFlags, flagSalvageable, flagTwitch, itemMaxLevel;  // ItemInfo
    uint64_t stateSlot, stateItem, stateMask, stateRarity, stateLevel, stateEquipped; // keen::ecs::ItemState
    uint64_t actionBar; // keen::ecs::SlotSelection: the action bar's two rows
    // ---- what is in sight: the game's own ray through the world's blocks and what stands in it, as its loot system casts it ----
    uint8_t* sightRay;
    uint64_t ctxColliders, ctxVoxels, realmOf; // slots of the context; the world's realm, behind the pointer in slot 0
    // ---- taming bait (taming_rule.h) ----
    uint64_t wildState, wildProgress, statePursue, stateEat; // keen::ecs::DynamicWildlife: what the animal does, baits eaten; on its way to one, eating it
    uint64_t itemPlaced, animalFood, barSelected; // ItemInfo: what using it puts into the world; its category; SlotSelection: the place in the bar that is in hand
    uint64_t pickupLevel, pickupRarity;                             // PickupItemData
    uint64_t chatStore;                                             // the chat receiver's object -> the host's chat log
    uint64_t itemMap, itemMapBits, itemMapCapacity, itemMapIds;     // the item database's map of its items
    // ---- crops ----
    uint64_t owner, levels, levelSize, levelEntity, level, spawnedLevel, shouldDestroy, lootNode, lockItem, lockAmount, lockUsed, lockWater, lockToggle, lockBuff, lockDaytime;
    // ---- a player's game: its client, commands and screens ----
    uint8_t* dispatch;                  // UiDispatch(client, command)
    uint64_t appUi, gameClient;         // app -> the UI's state -> the game's client
    uint64_t clientHandle, clientChat, playerPosition; // the player's handle, its chat log; in its world: the player's feet
    uint8_t cmdSendChat, cmdOpenScreen;
    uint64_t chatText, chatAllowed;     // a chat line's length limit; the server's "text chat is allowed" byte in the client
    uint64_t uiScreen, cameraView, cameraProjection; // of the UI root's client: the screen shown, the camera's two matrices
    uint8_t screenPlaying, screenInventory, screenMenu, screenPanel;
    // ---- marking items in the backpack (marks.cpp) ----
    uint8_t *itemSlot, *drawImageReal, *hintBar, *hintEntry; // doItemSlot, DrawImage behind its stub, doActionHints, doActionHint
    uint64_t uiBindings, hintEntrySize, hintOwnText;    // the actions' bindings; a hint, and its byte "has a text of its own"
    uint64_t slotItem, slotKey, slotSelected;           // a slot's data -> its item's id; the slot -> the key shown on it (an action bar slot's number); its style -> a controller is on it
    uint64_t iconForbidden, iconCheck;
    uint8_t actionTip, actionSort, actionTutorial, actionBack, screenLootChest, screenStorage;
    bool marks, tips;
    // ---- what keeps an item, in the loot window (why.cpp) ----
    uint8_t *lootView, *viewEnd;         // in doLootHud: call doItemDetailView's front; in doItemDetailView: the end of its text column
    uint64_t looted, viewItem, viewText; // the UI root's client -> the container looted; the view's request -> its item; the bundle's text style
    bool why;
    uint64_t hintList, hintCount;       // the UI owner's key hints; the count's place after the list
    uint64_t realms;                    // the voxel world's realms, their count behind them
    uint64_t mouseScale;                // of the game's window object: how far the mouse turns the camera
    bool window, ask, feet, camera;
    // ---- the item window (game only) ----
    void** root;  // G
    uint64_t uiContext, uiPass, uiDrawPass; // G -> the UI context -> the pass it is in; the one that draws (frame.h)
    uint8_t *locaText, *nineSlice, *fancyBox, *doButton;
    uint8_t *itemPicture, *turnedImage, *imageShape; // DrawItemIcon, an image with its corners swapped, width / height
    uint64_t fill, flame;         // a plain picture, icons.flameIcon
    uint64_t outline; // the menus' highlight outline (a nine slice)
    uint64_t arrow, barThumb, barTrack, barTint, rarityColours[5], rarityWords[5];
    bool oldButton;
    uint64_t heading, highlight, gradient, rowBackground, rowColour, nineSliceBorder, styleDefault, styleColour, textInput;

    // features: true when every value they need was found
    bool items, corpse, loose, limits, zones, ripe, taken, salvaging, salvageBackpack, looseGear, chests, breaking, tell, taming, sight;
    // ---- the ring: the game client -> its world -> the ECS world's singletons (name hash, object), for ecs::VoxelGrid ----
    uint64_t clientWorld, singletons, singletonSize, singletonHash;
    bool ring;
    bool panel, picker, frame, button, typing, icons, arrows, bar, rarities, trim, frames;
};

extern Layout A;

void ResolveServer(layout::Table& t); // the host's part (a dedicated server)
void ResolveClient(layout::Table& t); // a player's game: the host's part and the window

} // namespace al_layout
