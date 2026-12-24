// The game-look drawing the item page and the settings page share. The pieces are the ones Radiance's menu uses
// (Radiance/src/native_panel.h has the field notes): the fancy box, the nine-slice row background, the menu heading
// style, the highlight gradient and the stone button, each found by name or signature (layout_table.cpp).
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cmath>
#include "game_hints.h"
#include "frame.h"
#include "kit.h"
#include "layout_table.h"

namespace draw {
namespace {

using al_layout::A;

uint64_t Pack(float x, float y)
{
    uint64_t v;
    const float xy[2] = {x, y};
    memcpy(&v, xy, 8);
    return v;
}

struct Box {
    alignas(16) uint8_t raw[0x80] = {};
    uint8_t* Handle() { return *reinterpret_cast<uint8_t**>(raw + 8); }
    const float* Rect() { return reinterpret_cast<const float*>(Handle() + 0x114); }
    Box(Piece piece, float x, float y, float w, float h) : Box(Key(piece, x, y, w, h), x, y, w, h) {}
    Box(uint64_t key, float x, float y, float w, float h)
    {
        panel::Tools().begin(raw, key);
        panel::Tools().setSize(Handle(), Pack(w, h));
        *reinterpret_cast<uint64_t*>(Handle() + 0x70) = Pack(x, y);
#ifdef AL_DEV
        frame::Check(Rect(), x, y, w, h);
#endif
    }
    ~Box() { panel::Tools().end(raw); }
    Box(const Box&) = delete;
};

uint64_t Colour(uint32_t rgba, float brightness = 1.0f)
{
    struct {
        uint32_t rgba;
        float brightness;
    } c{rgba, brightness};
    uint64_t packed;
    memcpy(&packed, &c, 8);
    return packed;
}

uint32_t Fade(uint32_t rgba, float alpha)
{
    alpha = alpha < 0 ? 0 : alpha > 1 ? 1 : alpha;
    return (rgba & 0x00ffffffu) | static_cast<uint32_t>((rgba >> 24) * alpha + 0.5f) << 24;
}

uint64_t BundleColour(const uint8_t* bundle, uint64_t field, float alpha)
{
    uint32_t rgba;
    float brightness;
    memcpy(&rgba, bundle + field, 4);
    memcpy(&brightness, bundle + field + 4, 4);
    return Colour(Fade(rgba, alpha), brightness);
}

void Picture(Piece piece, float x, float y, float w, float h, const void* ref, uint64_t colour)
{
    Box box(piece, x, y, w, h);
    alignas(16) uint8_t tmp[16];
    panel::Tools().drawImage(box.raw, box.Rect(), panel::Tools().image(panel::Tools().uiCtx(), tmp, ref), &colour);
}

float Styled(float x, float y, float w, float h, const std::string& text, const uint8_t* style, Align align, float alpha, uint32_t rgba)
{
    if (text.empty()) return 0;
    Box box(kText, x, y, w, h);
    const ui::Text t = ui::MakeText(text.c_str());
    alignas(16) uint8_t label[0x400] = {};
    panel::Tools().beginLabel(label, &t, style, 0); // the style is only pointed at, never copied
    float wide = 0;
    if (const uint8_t* handle = *reinterpret_cast<uint8_t**>(label + 8)) memcpy(&wide, handle + 0x11c, sizeof(wide));
    if (align != Left)
        if (uint8_t* handle = *reinterpret_cast<uint8_t**>(label + 8)) {
            *reinterpret_cast<uint16_t*>(handle + 0x6c) = align;
            *reinterpret_cast<uint64_t*>(handle + 0x90) = Pack(1.0f, 0.0f);
        }
    label[0x3d] = 1;
    if (align == Right) { // as the game's own number beside a slider: the letters inside their box as well
        *reinterpret_cast<uint16_t*>(label + 0x38) = Right;
        label[0x96] |= 1;
    }
    if (!rgba) memcpy(&rgba, style + A.styleColour, 4);
    // the color with its opacity, and the flag that it is set (without it the text is drawn in the style's own)
    *reinterpret_cast<uint64_t*>(label + 0xb0) = Colour(Fade(rgba, alpha));
    label[0xd4] |= 1;
    *reinterpret_cast<uint16_t*>(label + 0x90) |= 0x40; // as every colored text of the game: +0x92 (0) counts too
    *reinterpret_cast<uint16_t*>(label + 0x92) = 0;
    panel::Tools().endLabel(label);
    return wide;
}

void NineSlice(uint64_t key, float x, float y, float w, float h, const uint8_t* ref, uint64_t colour)
{
    using NineSliceFn = void (*)(void* widget, const float* rect, const void* ref, const float* borders, uint64_t colour);
    Box box(key, x, y, w, h);
    float borders[4];
    memcpy(borders, ref + A.nineSliceBorder, sizeof(borders));
    const float most = (w < h ? w : h) * 0.5f;
    for (float& b : borders) b = !(b > 0) ? 0 : b > most ? most : b;
    reinterpret_cast<NineSliceFn>(A.nineSlice)(box.raw, box.Rect(), ref, borders, colour);
}
void NineSlice(Piece piece, float x, float y, float w, float h, const uint8_t* ref, uint64_t colour) { NineSlice(Key(piece, x, y, w, h), x, y, w, h, ref, colour); }

struct Used {
    uint64_t key;
    uint32_t page;
} g_used[1024];
uint32_t g_page = 1;

} // namespace

void NewPage() { ++g_page; }

uint64_t Key(Piece piece, float x, float y, float w, float h)
{
#ifdef AL_DEV
    if (frame::Numbered()) return 0;
#endif
    constexpr uint64_t kPrime = 0x100000001b3ull;
    uint64_t key = (0xcbf29ce484222325ull ^ piece) * kPrime;
    for (float v : {x, y, w, h}) key = (key ^ static_cast<uint32_t>(lroundf(v * 8))) * kPrime;
    for (int again = 0; again < 64; ++again) { // two alike in one place: each its own
        key &= 0x7fffffffffffffffull;
        if (!key) key = 1;
        size_t at = static_cast<size_t>((key ^ key >> 29) & 1023);
        for (int i = 0; i < 1024 && g_used[at].page == g_page && g_used[at].key != key; ++i) at = (at + 1) & 1023;
        if (g_used[at].page != g_page) {
            g_used[at] = {key, g_page};
            return key;
        }
        key = (key ^ 0x9e3779b97f4a7c15ull) * kPrime;
    }
    return key;
}

void Rect(float x, float y, float w, float h, uint32_t rgba)
{
    Box box(kPicture, x, y, w, h);
    const uint32_t plain = 0; // no picture: the color alone
    const uint64_t colour = Colour(rgba);
    panel::Tools().drawImage(box.raw, box.Rect(), &plain, &colour);
}

void Row(float x, float y, float w, float h, float alpha)
{
    if (uint8_t* bundle = ui::Assets()) NineSlice(kRow, x, y, w, h, bundle + A.rowBackground, BundleColour(bundle, A.rowColour, alpha));
}

void Outline(float x, float y, float w, float h)
{
    uint8_t* bundle = ui::Assets();
    if (!bundle) return;
    if (A.trim) NineSlice(kOutline, x, y, w, h, bundle + A.outline, BundleColour(bundle, A.highlight, 1.0f));
    else Glow(x, y, w, h);
}

void Item(float x, float y, float size, const uint8_t* info, float alpha)
{
    const uint64_t colour = Colour(Fade(0xffffffffu, alpha));
    if (!A.icons) {
        Picture(kItem, x, y, size, size, info + A.itemIcon, colour);
        return;
    }
    Box box(kItem, x, y, size, size);
    alignas(16) float rect[4];
    memcpy(rect, box.Rect(), sizeof(rect));
    reinterpret_cast<uint8_t (*)(void*, const float*, const void*, uint64_t)>(A.itemPicture)(ui::G(), rect, info, colour);
}

void Arrow(float x, float y, float w, float h, bool left, float alpha)
{
    uint8_t* bundle = ui::Assets();
    if (!bundle) return;
    if (!A.arrows) {
        Styled(x, y + (h - 28) * 0.5f, w, 28, left ? "\xE2\x80\xB9" : "\xE2\x80\xBA", bundle + A.styleDefault, Centre, alpha, 0);
        return;
    }
    const uint8_t* ref = bundle + A.arrow;
    float shape = reinterpret_cast<float (*)(void*, const void*)>(A.imageShape)(ui::G(), ref);
    if (!(shape > 0.2f && shape < 5)) shape = 1;
    constexpr float kTall = 24;
    Box box(kArrow, x + (w - kTall * shape) * 0.5f, y + (h - kTall) * 0.5f, kTall * shape, kTall);
    alignas(16) uint8_t tmp[16];
    const float from[2] = {left ? 1.0f : 0.0f, 0.0f}, to[2] = {left ? 0.0f : 1.0f, 1.0f}; // the picture's corners: it points right
    const uint64_t colour = Colour(Fade(0xffffffffu, alpha));
    using TurnedFn = void (*)(void* widget, const float* rect, const uint32_t* image, const float* from, const float* to, const uint64_t* colour);
    reinterpret_cast<TurnedFn>(A.turnedImage)(box.raw, box.Rect(), panel::Tools().image(panel::Tools().uiCtx(), tmp, ref), from, to, &colour);
}

void ScrollBar(float x, float y, float w, float h, float thumbY, float thumbH, bool lit)
{
    uint8_t* bundle = ui::Assets();
    if (!bundle) return;
    if (!A.bar) {
        Rect(x + w * 0.3f, y, w * 0.4f, h, 0x40ffffffu);
        Rect(x, thumbY, w, thumbH, 0xb0c8d8e0u);
        return;
    }
    NineSlice(kTrack, x, y, w, h, bundle + A.barTrack, BundleColour(bundle, A.barTint, 1.0f));
    NineSlice(Key(kThumb, x, y, w, h), x, thumbY, w, thumbH, bundle + A.barThumb, Colour(0xffffffffu, lit ? 1.3f : 1.0f));
}

uint32_t RarityColour(int rarity)
{
    const uint8_t* bundle = ui::Assets();
    if (!bundle || !A.rarities || rarity < 0 || rarity > 4) return 0;
    uint32_t rgba = 0;
    memcpy(&rgba, bundle + A.rarityColours[rarity], 4);
    return rgba | 0xff000000u;
}

void Glow(float x, float y, float w, float h, float alpha)
{
    if (uint8_t* bundle = ui::Assets()) Picture(kGlow, x, y, w, h, bundle + A.gradient, BundleColour(bundle, A.highlight, alpha));
}

void Frame(float x, float y, float w, float h)
{
    if (!A.frame) {
        Rect(x, y, w, h, 0xe6101418u);
        return;
    }
    Box box(kFrame, x, y, w, h);
    alignas(16) uint8_t params[0xc0] = {};
    *reinterpret_cast<uint32_t*>(params) = 8; // the full frame over the patterned background
    *reinterpret_cast<float*>(params + 4) = 1.0f;
    reinterpret_cast<void (*)(void*, const void*)>(A.fancyBox)(box.raw, params);
}

float Say(float x, float y, float w, float h, const std::string& text, Align align, float alpha, uint32_t rgba)
{
    uint8_t* bundle = ui::Assets();
    return bundle ? Styled(x, y, w, h, text, bundle + A.styleDefault, align, alpha, rgba) : 0;
}

void Lines(float x, float y, float w, float each, const char* text, Align align, float alpha)
{
    for (; *text; y += each) {
        const char* end = strchr(text, '\n');
        const size_t n = end ? static_cast<size_t>(end - text) : strlen(text);
        Say(x, y, w, each, std::string(text, n), align, alpha);
        text += n + (end ? 1 : 0);
    }
}

void Heading(float x, float y, float w, float h, const std::string& text)
{
    if (uint8_t* bundle = ui::Assets()) Styled(x, y, w, h, text, bundle + A.heading, Centre, 1.0f, 0);
}

float KeyCap(float x, float y, const greeneye::input::Binding& binding)
{
    namespace hints = greeneye::hints;
    namespace input = greeneye::input;
    const bool pad = hints::PadInUse() && binding.padCount;
    input::Binding b = binding; // one key, or one button with what is held to it
    b.keyCount = pad ? 0 : std::min(b.keyCount, 1);
    b.padCount = pad ? 1 : 0;
    if (b.Unbound()) return 0;
    std::string name = input::BindingToText(b);
    if (const size_t at = name.find("Pad:"); at != std::string::npos) name = name.substr(at + 4);
    name = name.substr(0, name.find(',')); // (", NoPad")
    const auto& game = hints::Game();
    if (!game.row || !game.styleInit) {
        Say(x, y, 220, 28, name, Left, 1.0f, 0xff68cce8u);
        return 14.0f * name.size();
    }
    float width = -19; // each key's cap, and a plus between two (measured in game)
    for (size_t at = 0; at <= name.size();) {
        const size_t plus = std::min(name.find('+', at), name.size());
        width += 19 + (pad ? 28.0f : std::max(23.0f, 10.5f * (plus - at) + 6));
        at = plus + 1;
    }
    static const ui::Text kName = ui::MakeText("autoLootKeyCap");
    alignas(16) uint8_t tip[0x80] = {}, style[0x78] = {}, record[hints::kRecordSize] = {};
    panel::Tools().named(tip, &kName);
    if (auto* node = *reinterpret_cast<uint8_t**>(tip + 8)) {
        *reinterpret_cast<uint16_t*>(node + 0x6e) = 0x0101;
        *reinterpret_cast<uint64_t*>(node + 0x70) = Pack(x, y);
    }
    game.styleInit(style, true);
    style[0x2f] = 0, style[0x4c] = 1;
    *reinterpret_cast<float*>(style + 0x3c) = 1;
    *reinterpret_cast<float*>(style + 0x54) = 25;
    const hints::Text none = hints::MakeText("");
    memcpy(style + 0x58, &none, sizeof(none));
    hints::WriteRecord(record, b);
    game.row(record, style);
    panel::Tools().end(tip);
    return width;
}

void Button(float x, float y, float w, float h, const std::string& text, bool lit)
{
    if (!A.button) {
        Row(x, y, w, h);
        if (lit) Glow(x, y, w, h);
        Say(x, y + (h - 28) * 0.5f, w, 28, text, Centre);
        return;
    }
    const ui::Text label = ui::MakeText(text.c_str());
    alignas(16) uint8_t b[0x100] = {};
    *reinterpret_cast<uint32_t*>(b + 0x04) = 0x10202;
    *reinterpret_cast<uint16_t*>(b + 0x08) = 0x100;
    b[0x0b] = lit ? 1 : 0; // takes the focus, which lights it: the game's own hover never sees the window's cursor
    *reinterpret_cast<uint32_t*>(b + 0x10) = 3;
    *reinterpret_cast<float*>(b + 0x4c) = 10.0f;
    *reinterpret_cast<float*>(b + 0x50) = 5.0f;
    *reinterpret_cast<float*>(b + 0x54) = 1.0f;
    b[0x58] = 1;
    memcpy(b + 0x78, &label, sizeof(label));
    // The focus stays where it was put, and so did the light after the pointer had left: the lit button is a piece of its
    // own, gone with the pointer.
    Box box(lit ? kButtonLit : kButton, x, y, w, h);
    reinterpret_cast<bool (*)(void*, const void*)>(A.doButton)(b, b + 0x78);
}

} // namespace draw
