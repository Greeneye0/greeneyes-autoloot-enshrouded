#pragma once
// "Pause while taming": auto loot rests for a player from the moment they hold taming bait until the taming is over, and bait
// that was thrown is left for the animals. To the game thrown bait is an ordinary loose item with a Loot prompt; taken from
// under an animal that is eating it, the animal is startled and the taming starts over. No game types here:
// tests/taming_test.cpp.
#include <cstdint>
#include <cstring>

namespace taming {

// What counts as taming bait: the game's category for animal food, and it puts something into the world when it is used.
// The food for the feeding stations is of that category too, but puts nothing there. (Fishing bait is ammunition.)
inline bool IsBait(int category, int animalFood, const uint8_t placed[16])
{
    static constexpr uint8_t kNothing[16] = {};
    return category == animalFood && memcmp(placed, kNothing, sizeof(kNothing)) != 0;
}

// The place in the action bar that is in the player's hand, as the game reads its own number for it: two rows of eight.
struct Slot { int row = -1, index = 0; }; // row -1: the hand is empty
constexpr int kRowSlots = 8;
constexpr Slot InHand(uint8_t selected) { return selected < 2 * kRowSlots ? Slot{selected / kRowSlots, selected % kRowSlots} : Slot{}; }

// What a player may still be taming, around them. An animal is tamed by petting it while it eats bait, one to four times; the
// last time it is tame at once.
struct Around {
    int bait = 0;         // thrown and not eaten yet
    int started = 0;      // animals petted at least once, but not tame yet
    bool eating = false;  // an animal is on its way to a bait, or eats it: that is when it can be petted
    uint32_t mark = 0;    // changes when bait or an animal's progress does
};
inline void Count(Around& a, bool bait, bool eating, int progress)
{
    a.bait += bait, a.started += !bait && progress > 0, a.eating |= eating;
    a.mark += bait ? 1 : 0x100 * static_cast<uint32_t>(progress);
}
constexpr float kNear = 30; // meters. A startled animal runs 13 at most; farther away the player has given it up

// One player's taming, from the bait in their hand until nothing of it is left around them. Each time takes a bait,
// and while the animal eats the last one there is none in the hand.
class Taming {
public:
    static constexpr uint64_t kTellMs = 1000;      // they are told once the bait has been in the hand for a moment: going past it in the action bar is no news
    static constexpr uint64_t kThrowMs = 3000;     // out of the hand, not yet on the ground
    static constexpr uint64_t kLookMs = 250;
    static constexpr uint64_t kBaitMs = 60000;     // bait that no animal comes for
    static constexpr uint64_t kStartedMs = 120000; // an animal that gets no more

    // Whether auto loot rests. look() gives an Around; it is only asked for when nothing is in the hand. tell: say so now.
    template <class Look>
    bool Rests(bool holds, uint64_t now, Look&& look, bool& tell)
    {
        tell = false;
        if (holds) {
            if (!holds_) holds_ = true, since_ = now;
            on_ = true, held_ = active_ = now;
            tell = !told_ && now - since_ >= kTellMs && (told_ = true);
            return true;
        }
        holds_ = false;
        if (!on_) return told_ = false;
        if (now - looked_ >= kLookMs || looked_ > now) {
            looked_ = now, around_ = look();
            if (around_.eating || around_.mark != mark_) mark_ = around_.mark, active_ = now;
        }
        const uint64_t quiet = now - active_;
        on_ = now - held_ < kThrowMs || around_.eating || (around_.started && quiet < kStartedMs) || (around_.bait && quiet < kBaitMs);
        if (!on_) told_ = false, mark_ = 0, around_ = {};
        return on_;
    }

private:
    bool on_ = false, holds_ = false, told_ = false;
    uint64_t since_ = 0, held_ = 0, active_ = 0, looked_ = 0;
    Around around_;
    uint32_t mark_ = 0;
};

} // namespace taming
