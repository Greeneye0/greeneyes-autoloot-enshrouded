#pragma once
#include "game_language.h"

// Auto Loot's own text in every language Enshrouded supports: the one named by language= in [window] of autoloot.ini
// (english, german, ...), else (auto) the one the game shows its own text in, else, while that can't be read, Steam's
// game language.
namespace lang {

enum class Str : int {
    // the settings page
    Title, RowRadius, RowMine, RowItems, RowCorpses, RowHarvest, RowBosses, RowBases, RowChests, RowBreak, RowFinds,
    RowSalvage, RowRarity, RowLevel, AnyLevel, On, Off, ChestsOutside, ChestsSight, BasesSimilar, SalvageAll, TamingToo, ItemsButton,
    Asking, NoAnswer, ServerOff, OldSettings, OldServer,
    // beside the settings: what the one pointed at does
    Close, Current, Default, QuickTip, MarkTip,
    HelpMine, HelpRadius, HelpLoose, HelpCorpses, HelpHarvest, HelpBosses, HelpBases, HelpChests, HelpBreak, HelpFinds, HelpSalvage, HelpRarity, HelpLevel, HelpItems,
    HelpTaming, // goes on after HelpMine
    HelpSight,  // goes into HelpChests, after its first line
    // the simple item page
    Simple, OwnLimits, OwnLimitsHelp, EnterWorld, WhatToPick, AllExcept, OnlyThese, ListSkip, ListTake, AddItem, Add, Remove, EmptySkip, EmptyOnly, Advanced,
    // the advanced one
    ItemsTitle, Search, YourList, EmptyOwn, AllCategories, WholeCategory, Take, Leave,
    AtLimit, LimitReached, Limit, NoLimit, YourLimit, YouHave, TakeShown, LeaveShown, ResetShown, Back, NothingFound,
    UnknownItem, // %u item id
    GearLevel, Categories, AddCategory, GearAny, GearSalvaged, GearLeft, // the lowest level; what happens to gear below it
    Hint,
    TellRow, TellAlways, TellSession, TellOnce, Never, TellAgain, // the message that an item is at its limit: how often (filters::Tell)
    // the quick on/off key
    QuickOn, QuickOff,
    // the key that marks an item in the backpack
    HintLeave, HintTake,
    // the message about salvaged gear
    Salvaged, LevelIs, // %d the level
    NotPicked, // and the one about what was left lying
    ChestUnique, ChestQuest, // a chest left shut for what is in it
    // why an item stays, in the loot window (why.cpp)
    WhySetTo, WhyVisitor, WhyOther, WhySkipped, WhyCategory, WhyNotListed,
    WhyLimit, WhyGear, WhyRadius, WhyFull, WhyTaken, WhyTaming, // the last one also as a message
    // keen::ItemCategory 0..16, in its order
    Category0, Category1, Category2, Category3, Category4, Category5, Category6, Category7, Category8, Category9,
    Category10, Category11, Category12, Category13, Category14, Category15, Category16,
    KindBait, KindRings, KindShields, KindSeedlings, KindFood, // and filters::kBait on
    Count
};

// The ini's language= value. Call before T.
void SetOverride(const char* code);

// Looks which language the game shows its own text in, at most every two seconds, so a language picked in its settings is
// followed while it runs. Call it while the UI is built (the game's text can be read then), in a frame's first pass. True
// when that language changed: what was read of the game's text before is out of date.
bool FollowGameText(greeneye::gamelang::ReadFn read);

// The text in the current language (English until the game's text or Steam is up), so call it from the game's frames, not
// at load. The pointer stays valid.
const char* T(Str s);

unsigned Version(); // another number whenever the language changed: texts kept from T are to be made again

} // namespace lang
