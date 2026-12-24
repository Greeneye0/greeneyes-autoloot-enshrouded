#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// The game's own text input dialog (the one used to name chests and enter server passwords),
// as the Auto Loot window needs it.
namespace ui {

// The game's text type: utf8 pointer, length, fnv1a64 of the text.
struct Text {
    const char* utf8;
    size_t len;
    uint64_t hash;
};
Text MakeText(const char* utf8);

bool Init();

void* G();      // the UI root (*0x14281e498 in the patched game), only inside the UI pass
void* Client(); // the game client (*(**(G + 0xd0) + 0x38)), or null outside a world
uint8_t* Assets(); // *(G + 200): UI assets and texts (only inside the UI pass)

constexpr int kMaxButtons = 5;

struct Dialog;
// buttons: labels left to right; the last one is the cancel button.
Dialog* NewDialog(const char* title, int buttons);
// Changes a button's label (kept until changed again).
void SetButton(Dialog* d, int index, const std::string& label);
// Draws the dialog for this frame. Returns -1 while nothing was pressed, else the index of
// the button pressed this frame (Escape counts as the last button). The dialog stays usable.
int DrawDialog(Dialog* d);
void ReleaseDialogInput();
std::string DialogText(Dialog* d);
void SetDialogText(Dialog* d, const std::string& text);
// Lines of text shown between the field and the buttons (at most 8).
void SetDialogLines(Dialog* d, const std::vector<std::string>& lines);

} // namespace ui
