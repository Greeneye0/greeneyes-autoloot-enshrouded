#pragma once

// Auto Loot's own text in every language Enshrouded supports. The language follows the game (Steam's game language), or
// language= in [window] of autoloot.ini (auto, english, german, ...).
namespace lang {

enum class Str : int {
    // the settings page
    Title, RowRadius, RowMine, RowItems, RowCorpses, RowHarvest, RowBosses, RowBases, RowChests, RowBreak, RowFinds,
    RowSalvage, RowRarity, RowLevel, AnyLevel, On, Off, ChestsOutside, ItemsButton,
    Asking, NoAnswer, ServerOff, OldSettings, OldServer,
    // beside the settings: what the one pointed at does
    Close, Current, Default, QuickTip, MarkTip,
    HelpMine, HelpRadius, HelpLoose, HelpCorpses, HelpHarvest, HelpBosses, HelpBases, HelpChests, HelpBreak, HelpFinds, HelpSalvage, HelpRarity, HelpLevel, HelpItems,
    // the simple item page
    Simple, OwnLimits, OwnLimitsHelp, EnterWorld, WhatToPick, AllExcept, OnlyThese, ListSkip, ListTake, AddItem, Add, Remove, EmptySkip, EmptyOnly, Advanced,
    // the advanced one
    ItemsTitle, Search, YourList, EmptyOwn, AllCategories, WholeCategory, Take, Leave,
    AtLimit, LimitReached, Limit, NoLimit, YourLimit, YouHave, TakeShown, LeaveShown, ResetShown, Back, NothingFound,
    UnknownItem, // %u item id
    GearLevel, Categories, AddCategory, GearAny, GearSalvaged, GearLeft, // the lowest level; what happens to gear below it
    Hint,
    // the quick on/off key
    QuickOn, QuickOff,
    // the key that marks an item in the backpack
    HintLeave, HintTake,
    // the message about salvaged gear
    Salvaged, LevelIs, // %d the level
    NotPicked, // and the one about what was left lying
    ChestUnique, ChestQuest, // a chest left shut for what is in it
    // keen::ItemCategory 0..16, in its order
    Category0, Category1, Category2, Category3, Category4, Category5, Category6, Category7, Category8, Category9,
    Category10, Category11, Category12, Category13, Category14, Category15, Category16,
    KindBait, KindRings, KindShields, KindSeedlings, KindFood, // and filters::kBait on
    Count
};

// The ini's language= value. Call before T.
void SetOverride(const char* code);

// The text in the current language, decided on the first call that finds it (the override, else Steam once it is up;
// English until then), so call it from the game's frames, not at load. The pointer stays valid.
const char* T(Str s);

bool Decided(); // T's text no longer changes

} // namespace lang
