#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include "input_binds.h"
#include "ui.h"

// The game's immediate-mode widgets as panel.cpp found them, for the window's other pages.
namespace panel {

struct Kit {
    void (*begin)(void* widget, uint64_t parent);
    void (*end)(void* widget);
    void (*setSize)(void* handle, uint64_t packedSize);
    void* (*uiCtx)();
    uint32_t* (*image)(void* ctx, void* tmp, const void* ref);
    void (*drawImage)(void* widget, const float* rect, const uint32_t* image, const uint64_t* colour);
    void (*beginLabel)(uint8_t* label, const ui::Text* text, const uint8_t* style, uint8_t flag);
    void (*endLabel)(uint8_t* label);
    void* (*beginLayer)(void* layer, const ui::Text* name, uint8_t fullScreen, uint32_t order, int32_t a, uint32_t b);
    void (*endLayer)(void* layer);
    void* (*named)(void* widget, const ui::Text* name);
    void* (*opaque)(void* widget);
};
const Kit& Tools();

} // namespace panel

// Drawing in the game's look. All of it needs al_layout::A.picker.
namespace draw {

// The game knows a piece again, and where it was put, by a key and its parent's. Without a key it is "the one after the last",
// and one highlight more or less moves every piece behind it for a frame. Key: what it is and where; NewPage first.
enum Piece : uint32_t { kFrame = 1, kPicture, kGlow, kItem, kRow, kOutline, kTrack, kThumb, kArrow, kText, kButton, kButtonLit, kOption, kSlider, kNumber };
uint64_t Key(Piece piece, float x, float y, float w, float h);
void NewPage(); // the pieces of a layer begin (keys are used once in it)

enum Align : uint16_t { Left = 0x0201, Centre = 0x0202, Right = 0x0203 };

void Rect(float x, float y, float w, float h, uint32_t rgba); // 0xAABBGGRR
void Row(float x, float y, float w, float h, float alpha = 1.0f);  // the game's settings row
void Glow(float x, float y, float w, float h, float alpha = 0.6f); // its highlight
void Frame(float x, float y, float w, float h);                    // the frame of its dialogs
void Outline(float x, float y, float w, float h);                          // around the row the controller is on
void Item(float x, float y, float size, const uint8_t* info, float alpha = 1.0f); // an item's own picture, as in the bags (info: ItemInfo)
void Arrow(float x, float y, float w, float h, bool left, float alpha = 1.0f); // the game's arrow, in the middle of the area
void ScrollBar(float x, float y, float w, float h, float thumbY, float thumbH, bool lit);
uint32_t RarityColour(int rarity); // 0: none
float Say(float x, float y, float w, float h, const std::string& text, Align align = Left, float alpha = 1.0f, uint32_t rgba = 0); // how wide the letters were in the pass before
void Lines(float x, float y, float w, float each, const char* text, Align align = Left, float alpha = 1.0f); // one Say a line
void Heading(float x, float y, float w, float h, const std::string& text);
float KeyCap(float x, float y, const greeneye::input::Binding& binding); // the game's own tip for it, on the device in use; how wide
void Button(float x, float y, float w, float h, const std::string& text, bool lit); // the dialogs' stone button

} // namespace draw
