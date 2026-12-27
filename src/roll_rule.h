#pragma once
// A corpse or a chest can show some loot before the rest of it exists: what this enemy always carries (torn cloth, bones) is
// there at once, and the game only rolls the rest, to the right of it, when somebody searches it. So what shows before that
// says nothing about what is in it. No game types here: tests/roll_test.cpp.

namespace roll {

enum class Look {
    GoOn,  // search it, or loot it if that is done
    Wait,  // searched, and the roll is still to come
    Leave, // all of it is known, and none of it wanted
};

// filled: something is in it; wanted: some of that; toRoll: the game still has loot to make for it; searched: somebody
// opened it already.
constexpr Look At(bool filled, bool wanted, bool toRoll, bool searched)
{
    if (!filled || wanted) return Look::GoOn;
    if (!toRoll) return Look::Leave;
    return searched ? Look::Wait : Look::GoOn;
}

} // namespace roll
