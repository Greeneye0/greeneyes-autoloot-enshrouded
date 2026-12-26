#pragma once
#include <string>
#include <string_view>
#include <vector>

// The item page of the Auto Loot window: which items auto loot takes for this player, and how many. It shows the list
// the server keeps (lists.h) and sends what the player changes as "/loot set ..." lines.
namespace picker {

struct Input {
    int wheel = 0;            // notches since the last frame, up positive
    std::wstring typed;       // characters typed since then (0x08 backspace)
    std::vector<int> keys;    // navigation keys pressed since then (VK_UP, VK_RETURN, ...)
    bool up = false, down = false, left = false, right = false; // the controller
    bool toggle = false, previous = false, next = false, view = false;
    // dev: a pointer for tests without the focus, in UI units
    bool testPointer = false, testClick = false;
    float testX = 0, testY = 0;
};

struct Output {
    std::vector<std::string> lines; // "/loot ..." lines to send to the host, unseen
    bool back = false;              // the player wants the settings page
};

void Open();   // asks for the list
void Close(Output& out); // what was changed last goes out with it
bool Escape();           // true: it ended something on the page (a number being typed, the search)
void Forget();           // the world was left: the list is another server's next time

// The host's "[Auto Loot] list|count|full|set ..." lines, from any thread. False: another line.
bool Answer(std::string_view line);

// Draws the page inside the in-game UI pass, in the current layer; root: the screen's rect.
void Draw(const float root[4], const Input& in, Output& out);

// Kiln's settings page shows and changes the same list (kiln_items.cpp). Called while somebody looks at it: does what was
// wished for there (picker_model::Wish) and describes the list as it is then (picker_model::Describe).
enum RemoteState { kAsking = 2, kThere = 3, kNoAnswer = 4 };
RemoteState Remote(const std::vector<std::string>& wishes, Output& out, std::string& text);
const std::string& KindLines(); // "kind 32 17 18 ...": the items that count as another category than the game's
const std::string& KnownLoot(); // "loot 17 18 ...": items known to come from loot, what is offered before a search

// Marking items in the backpack (marks.cpp) changes the same list, while neither page is up.
enum Mark { kNoMark, kLeftOut, kTaken };     // on the player's list, of what is left or of all that is taken
void Background(bool wanted, Output& out);   // once a frame; wanted: such a screen is open
bool Known();                                // the list is there
Mark MarkOf(uint32_t item);
bool Leaves(uint32_t item);                  // auto loot leaves it (its limit aside)
void Flip(uint32_t item);

std::string NameOf(uint32_t item); // as the game calls it, while the UI is built
const char* CategoryName(int kind); // filters::KindOf
void RenewNames();                 // the game shows another language: they are looked up again

std::string Snapshot(); // dev: what the page shows, as JSON

} // namespace picker
