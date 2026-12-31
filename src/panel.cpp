// The Auto Loot panel, drawn with the game's own UI pieces (immediate mode, once per frame
// inside the in-game UI pass).
//
// Widgets (patched game): 140a301f0 BeginWidget(widget, parent) (handle at widget + 8; handle
//   +0x70 position, +0x114 rect after sizing), 1411b32e0 SetSize(handle, packed size),
//   140a336a0 EndWidget(widget).
// Images: 140a3ddf0 UiContext(), Image(ctx, &tmp, &assetRef) -> image id, 140a3c1f0
//   DrawImage(widget, rect, &image, &colour{u32 rgba, float alpha}).
//   FbUiPrimitives at assets + 0xd250: circle +0x00, circleOutline +0x10, circleSoftGlow +0x20,
//   ringSoftGlow +0x30, triangle +0x50, gradients +0xa0.
// Labels: 140b0e280 BeginLabel(label, &text, style, 0), 140b15a60 EndLabel(label); small text
//   style at assets + 0x10a0c.
// Setting slider: 140c9f3f0 doSettingSlider(config, float* value, int* state): a whole settings
//   row (label + slider). config: +0x00 label text, +0x30 min, +0x34 max, +0x38 interactive, +0x39/+0x3a/+0x3b flags, +0x3d,
//   +0x40 step count, +0x44 width factor, +0x4c value format (0 none; 1 image at +0x70, new in
//   build 26320373), +0x80 mode (0 even steps, 1 value list +0x88/+0x90; +0x70/+0x78/+0x80 before).
// Layers: 140a32b50 BeginLayer(layer, &name, fullScreen, order, -1, 0), 140a330b0 EndLayer(layer);
//   inside it a named root widget, 140a30130 BeginNamedWidget(widget, &name) and 140a3d000
//   (opacity 1), closed with EndWidget. Widgets need a layer: outside one the UI context has no
//   current parent (BeginWidget faults). doPlayStateUi uses order 2, the text dialog 0x16.
// Setting selector (‹ value › row), the bool copy of doSettingOptionWidget<T>: 140ade400
//   (its prologue is shared by every copy; found through a caller's call). (desc, uint8_t* value)
//   -> changed. desc: choices of 0x30 bytes from +0x00 (+0x00 value, +0x08 label text), count
//   byte at +0xc00, row label text at +0xc08, description text at +0xc20, +0xc3a arrows, +0xc3c interactive
//   (else dimmed), +0xc3d take focus, +0xc3f no row label.
// Projection: 140a45ab0 Project(G, float out[8], ui::Client() + 0x1d20 view, + 0x1d60 projection,
//   const float world[3], clamp{4 floats, u8 enabled at +0x10}) -> in front of the camera; out[0..1]
//   is the point in UI units (as Find's world markers use it).
// Key hints: a hovered setting row adds an entry ("drag to adjust" ...) to the hint bar's list at
//   *(G + 0xd0) + 0x32e30, count byte at +0x480, room for 16; menu screens draw and empty it
//   every frame. Our screens have no hint bar, so the panel drops its own entries again (it
//   would otherwise assert "SmallDynamicArray is out of elements" after 16 hovered frames).
// Find hooks Image and EndWidget (15 bytes): those are found by the bytes after the patch.
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <string>
#include "greeneye.h"
#include "gametext.h"
#include "itemdb.h"
#include "log.h"
#include "frame.h"
#include "kit.h"
#include "lang.h"
#include "layout_table.h"
#include "panel.h"
#include "scan.h"
#include "filters.h"
#include "ui.h"
#include "choices.h"
#include "nativeflame.h"

namespace panel {
namespace {

using BeginWidgetFn = void (*)(void* widget, uint64_t parent);
using EndWidgetFn = void (*)(void* widget);
using SetSizeFn = void (*)(void* handle, uint64_t packedSize);
using UiCtxFn = void* (*)();
using ImageFn = uint32_t* (*)(void* ctx, void* tmp, const void* ref);
using DrawImageFn = void (*)(void* widget, const float* rect, const uint32_t* image, const uint64_t* colour);
using BeginLabelFn = void (*)(uint8_t* label, const ui::Text* text, const uint8_t* style, uint8_t flag);
using EndLabelFn = void (*)(uint8_t* label);
using SliderFn = uint64_t (*)(void* config, float* value, int* state);
using OptionFn = bool (*)(void* desc, uint8_t* value);
using ProjectFn = bool (*)(void* g, float* out, const void* view, const void* proj, const float* pos, const void* clamp);
using BeginLayerFn = void* (*)(void* layer, const ui::Text* name, uint8_t fullScreen, uint32_t order, int32_t a, uint32_t b);
using EndLayerFn = void (*)(void* layer);
using NamedWidgetFn = void* (*)(void* widget, const ui::Text* name);
using OpaqueFn = void* (*)(void* widget);

BeginWidgetFn g_begin = nullptr;
EndWidgetFn g_end = nullptr;
SetSizeFn g_setSize = nullptr;
UiCtxFn g_uiCtx = nullptr;
ImageFn g_image = nullptr;
DrawImageFn g_drawImage = nullptr;
BeginLabelFn g_beginLabel = nullptr;
EndLabelFn g_endLabel = nullptr;
SliderFn g_slider = nullptr;
OptionFn g_option = nullptr;
ProjectFn g_project = nullptr;
using MakeRayFn = void* (*)(void* ray, const float* from, const float* to);
using RayQueryFn = void (*)(uint8_t* result, void* world, void* ray, uint32_t ignore, uint64_t a, uint32_t layers,
                            uint64_t b, uint64_t c);
using TerrainRayFn = void* (*)(void* out, void* terrain, const float* from, const float* to, const uint8_t* options);
TerrainRayFn g_terrainRay = nullptr;
void* (*g_terrainWorld)() = nullptr;
MakeRayFn g_makeRay = nullptr;
RayQueryFn g_rayQuery = nullptr;
void* (*g_collisionWorld)() = nullptr;
BeginLayerFn g_beginLayer = nullptr;
EndLayerFn g_endLayer = nullptr;
NamedWidgetFn g_named = nullptr;
OpaqueFn g_opaque = nullptr;
constexpr uint32_t kLayerOrder = 0x16; // as the game's text dialog

struct Widget {
    alignas(16) uint8_t raw[0x80] = {};
    uint8_t* Handle() { return *reinterpret_cast<uint8_t**>(raw + 8); }
};

uint64_t Pack(float x, float y)
{
    uint64_t v;
    float xy[2] = {x, y};
    memcpy(&v, xy, 8);
    return v;
}

template <class T> bool Find(T& out, const char* name, const char* start, const char* after = nullptr, size_t offset = 0)
{
    uint8_t* fn = FindUnique(start);
    if (!fn && after) {
        uint8_t* tail = FindUnique(after);
        if (tail && IsHookPatch(tail - offset))
            fn = tail - offset;
    }
    out = reinterpret_cast<T>(fn);
    if (!fn)
        Log("panel: signature not found: %s", name);
    return fn != nullptr;
}

// A positioned child of the current widget, of the given size; returns its rect.
struct Box {
    Widget w;
    float rect[4];
    Box(float x, float y, float width, float height, uint64_t key = 0) // key: draw::Key's, or a number of its own (kit.h)
    {
        g_begin(w.raw, key);
        g_setSize(w.Handle(), Pack(width, height));
        *reinterpret_cast<uint64_t*>(w.Handle() + 0x70) = Pack(x, y);
        memcpy(rect, w.Handle() + 0x114, sizeof(rect));
    }
    ~Box() { g_end(w.raw); }
};

void Fill(Box& b, size_t asset, uint32_t rgba, float alpha, float brightness = 1.0f)
{
    uint8_t* assets = ui::Assets();
    if (!assets)
        return;
    // Native UI colour stores opacity in packed RGBA; the float is brightness.
    struct {
        uint32_t rgba;
        float brightness;
    } c{(rgba & 0x00ffffffu) | (static_cast<uint32_t>((rgba >> 24) * fmaxf(0.0f, fminf(1.0f, alpha)) + 0.5f) << 24), brightness};
    uint64_t packed;
    memcpy(&packed, &c, 8);
    alignas(16) uint8_t tmp[16];
    g_drawImage(b.w.raw, b.rect, g_image(g_uiCtx(), tmp, assets + asset), &packed);
}

void Label(const char* utf8, uint32_t rgba = 0xffffffff, float alpha = 1.0f)
{
    uint8_t* assets = ui::Assets();
    if (!assets)
        return;
    ui::Text text = ui::MakeText(utf8);
    alignas(16) uint8_t label[0x400] = {};
    g_beginLabel(label, &text, assets + al_layout::A.styleDefault, 0);
    label[0x3d] = 1;
    *reinterpret_cast<uint32_t*>(label + 0xb0) = rgba;
    *reinterpret_cast<float*>(label + 0xb4) = alpha;
    g_endLabel(label);
}

// A slider's value as doSettingSlider prints it (the bold number at the right of Field Of
// View's row): variant 3, aligned {3, 2} (handle + 0x6c, 1411b3200), full size (handle +
// 0x90, 1411b37f0), the style's own colour (+0xb0 zero) and its flag bits.
void ValueLabel(const char* utf8, bool enabled = true)
{
    uint8_t* assets = ui::Assets();
    if (!assets)
        return;
    ui::Text text = ui::MakeText(utf8);
    alignas(16) uint8_t label[0x400] = {};
    g_beginLabel(label, &text, assets + al_layout::A.styleDefault, 3);
    if (uint8_t* handle = *reinterpret_cast<uint8_t**>(label + 8)) {
        *reinterpret_cast<uint16_t*>(handle + 0x6c) = 0x0203;
        *reinterpret_cast<uint64_t*>(handle + 0x90) = Pack(1.0f, 0.0f);
    }
    label[0x3d] = 1;
    *reinterpret_cast<uint16_t*>(label + 0x38) = 0x203;
    *reinterpret_cast<uint16_t*>(label + 0x90) |= 0x42;
    *reinterpret_cast<uint16_t*>(label + 0x92) = 0;
    label[0x96] |= 1;
    // the style's colour, written out (0 there drew the number invisible on the 2026-12-01 build), full alpha
    uint32_t rgba = 0xffffffffu;
    memcpy(&rgba, assets + al_layout::A.styleDefault + al_layout::A.styleColour, sizeof(rgba)); // UiCharacterStyle.color
    if (!enabled) rgba = (rgba & 0x00ffffffu) | 0x4c000000u; // as the game's own rows
    *reinterpret_cast<uint32_t*>(label + 0xb0) = rgba;
    *reinterpret_cast<float*>(label + 0xb4) = 1.0f;
    label[0xd4] |= 1;
    g_endLabel(label);
}

alignas(16) uint8_t g_sliderConfig[0x100];
float g_value = 5.0f;
int g_state = 0;
std::string g_sliderName = "Pickup Radius"; // the row's label (doSettingSlider draws the whole row)

} // namespace

bool Init()
{
    bool ok = al_layout::A.panel;
    ok &= Find(g_begin, "BeginWidget", "40 53 48 83 EC 20 48 8B 05 ?? ?? ?? ?? 48 8B D9 45 33 C0");
    ok &= Find(g_end, "EndWidget", "48 89 5C 24 18 48 89 74 24 20 57 48 83 EC 60 80 79 20 00",
               "80 79 20 00 48 8B D9 74 6A 48", 15);
    ok &= Find(g_setSize, "SetSize", "48 89 54 24 08 0F 57 C0 F3 0F 10 54 24 08");
    ok &= Find(g_uiCtx, "UiContext", "48 8B 05 ?? ?? ?? ?? C3 CC CC CC CC CC CC CC CC 4C 8B 41 28");
    // In game build 1273043 a near twin of Image shares its first 40 bytes; this (Find's)
    // pattern runs on to where they differ.
    ok &= Find(g_image, "Image",
               "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 60 41 0F 10 10 33 C0 C7 44 24 30 97 69 E8 F9 48 89 44 24 34 48 8B D9 49 8B 48 08 48 8B FA 89 44 24 3C 66 48 0F 7E D0 48 0B C8 0F 10 44 24 30 0F 11 54 24 40 0F 11 44 24 50 75 ?? 48 83 C3 10 EB ?? 48 8B 43 10 48 8D 54 24 40 48 83 C3 10 45 33 C0",
               "41 0F 10 10 33 C0 C7 44 24 30 97 69 E8 F9 48 89 44 24 34 48 8B D9 49 8B 48 08 48 8B FA 89 44 24 3C 66 48 0F 7E D0 48 0B C8 0F 10 44 24 30 0F 11 54 24 40 0F 11 44 24 50 75 ?? 48 83 C3 10 EB ?? 48 8B 43 10 48 8D 54 24 40 48 83 C3 10 45 33 C0", 15);
    ok &= Find(g_drawImage, "DrawImage", "4D 8B 09 45 8B 00 E9 ?? ?? ?? ?? CC");
    ok &= Find(g_beginLabel, "BeginLabel", "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 41 56 48 83 EC 50 48 8B DA 41 0F B6 F9");
    ok &= Find(g_endLabel, "EndLabel", "40 55 56 57 48 8D 6C 24 B9 48 81 EC F0 00 00 00 0F 29 BC 24 B0 00 00 00");
    ok &= Find(g_slider, "doSettingSlider", "40 55 53 56 57 41 55 41 56 48 8D AC 24 ?? FA FF FF 48 81 EC ?? 06 00 00");
    ok &= Find(g_beginLayer, "BeginLayer", "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 50 48 8B 05 ?? ?? ?? ?? 45 8B D9 44 8B 8C 24 80 00 00 00 41 0F B6 D8");
    ok &= Find(g_endLayer, "EndLayer", "40 53 48 83 EC 20 48 89 74 24 38 48 8B D9 48 8B 35 ?? ?? ?? ?? 48 89 7C 24 40 48 8B 79 10 48 8B 09 E8");
    ok &= Find(g_named, "BeginNamedWidget", "48 89 5C 24 08 57 48 83 EC 20 48 8B 05 ?? ?? ?? ?? 48 8B F9 48 8B DA 45 33 C0 48 8B 52 10 48 8B 48 18 48 89 0F 48 C7 47");
    ok &= Find(g_opaque, "Opaque", "40 53 48 83 EC 20 F3 0F 10 0D ?? ?? ?? ?? 48 8B D9 48 8B 49 08 0F 28 C1 0F 14 C1 66 48 0F 7E C2 E8");
    Find(g_terrainRay, "TerrainRay", "48 8B C4 48 89 50 10 55 53 57 41 54 48 8D A8 58 FF FF FF 48 81 EC 88 01 00 00 41 0F 28 08 48 8B F9");
    Find(g_makeRay, "MakeRay", "0F 28 02 48 8B C1 0F 11 01 41 0F 28 00 0F 11 41 10 C3 CC");
    Find(g_rayQuery, "RayQuery", "40 53 48 81 EC B0 00 00 00 48 8B D9 48 8B 8A A0 01 00 00 48 85 C9 74 6C 48 8B 84 24 F8 00 00 00");
    if (!Find(g_project, "Project", "4C 8B DC 53 48 81 EC 10 01 00 00 F3 0F 10 2D ?? ?? ?? ??"))
        Log("panel: no ring around the player");
    // A settings screen's call (its frame offsets and register changed in build 26320373); the
    // stores after it (flags to +0x14/+0x15) tell it from the other callers.
    if (uint8_t* call = FindUnique("48 8D 8D ?? ?? 00 00 E8 ?? ?? ?? ?? 0F B6 8D ?? ?? 00 00 44 0A ?? 8B C1 80 E1 01 D1 E8 24 01 41 88 4E 15"))
        g_option = reinterpret_cast<OptionFn>(call + 12 + *reinterpret_cast<int32_t*>(call + 8));
    else
        ok = false, Log("panel: signature not found: doSettingOptionWidget<bool>");
    // Slider config: interactive, its range is set for each slider (PanelInit). Its even-steps mode keeps the step marks in a list of
    // 16 (more asserts "SmallDynamicArray is out of elements"), so it gets one step (smooth
    // dragging) and the panel rounds the value to tenths of a meter.
    memset(g_sliderConfig, 0, sizeof(g_sliderConfig));
    ui::Text id = ui::MakeText(g_sliderName.c_str());
    memcpy(g_sliderConfig, &id, sizeof(id));
    *reinterpret_cast<float*>(g_sliderConfig + 0x30) = 1.0f;
    *reinterpret_cast<float*>(g_sliderConfig + 0x34) = 20.0f;
    g_sliderConfig[0x38] = 1;
    *reinterpret_cast<uint32_t*>(g_sliderConfig + 0x40) = 1;
    *reinterpret_cast<float*>(g_sliderConfig + 0x44) = 0.4f;
    g_sliderConfig[0x3d] = 1;
    return ok;
}

const Kit& Tools()
{
    static const Kit kit{g_begin, g_end, g_setSize, g_uiCtx, g_image, g_drawImage, g_beginLabel, g_endLabel,
                         g_beginLayer, g_endLayer, g_named, g_opaque}; // first used after Init
    return kit;
}

int g_step = 0; // dev: how far DrawTest got (reported on a fault)

int Step()
{
    return g_step;
}

namespace {

// The hint bar's entry count, or null.
uint8_t* HintCount()
{
    auto* g = al_layout::A.hintCount ? static_cast<uint8_t*>(ui::G()) : nullptr;
    auto* ui = g ? *reinterpret_cast<uint8_t**>(g + 0xd0) : nullptr;
    return ui && *reinterpret_cast<void**>(ui) ? ui + al_layout::A.hintList + al_layout::A.hintCount : nullptr;
}

// An On/Off selector row.
struct OptionRow {
    alignas(16) uint8_t desc[0xd00] = {};
    std::string label;
    void Init(const char* text, const char* off = "Off", const char* on = "On")
    {
        const ui::Text kOff = ui::MakeText(off), kOn = ui::MakeText(on);
        label = text;
        ui::Text t = ui::MakeText(label.c_str());
        *reinterpret_cast<uint32_t*>(desc + 0x00) = 0;
        memcpy(desc + 0x08, &kOff, sizeof(ui::Text));
        *reinterpret_cast<uint32_t*>(desc + 0x30) = 1;
        memcpy(desc + 0x38, &kOn, sizeof(ui::Text));
        desc[0xc00] = 2;
        memcpy(desc + 0xc08, &t, sizeof(ui::Text));
        desc[0xc3a] = 1; // the ‹ › arrows
        desc[0xc3c] = 1;
    }
};

OptionRow g_rows[3];
uint8_t g_values[3] = {1, 1, 1};
bool g_rowsReady = false;

} // namespace

void DrawTestBody(int maxStep);

// Dev experiment: the panel's rows at the right of the screen, up to maxStep, in a layer of
// their own.
void DrawTest(int maxStep)
{
    g_step = 1;
    uint8_t* hints = HintCount();
    // Nothing empties the list on the screens the panel uses: left over entries (from frames
    // before this fix, or any other source) are dropped once it is half full.
    if (hints && *hints >= 8)
        *hints = 0;
    uint8_t hintsBefore = hints ? *hints : 0;
    static const ui::Text name = ui::MakeText("autoLootPanel");
    alignas(16) uint8_t layer[0x400] = {};
    g_beginLayer(layer, &name, 1, kLayerOrder, -1, 0);
    {
        Widget root;
        g_named(root.raw, &name);
        g_opaque(root.raw);
        if (maxStep >= 2)
            DrawTestBody(maxStep);
        g_end(root.raw);
    }
    g_endLayer(layer);
    if (hints)
        *hints = hintsBefore;
    if (g_step > 0)
        g_step = 100;
}

void DrawTestBody(int maxStep)
{
    g_step = 2;
    if (!g_rowsReady) {
        g_rows[0].Init("Auto Loot");
        g_rows[1].Init("Loose Loot");
        g_rows[2].Init("Corpses");
        g_rowsReady = true;
    }
    Widget anchor;
    g_begin(anchor.raw, 0);
    if (!anchor.Handle()) {
        g_step = -2;
        return;
    }
    *reinterpret_cast<uint64_t*>(anchor.Handle() + 0x70) = Pack(1300.0f, 250.0f);
    g_step = 3;
    {
        Box bg(0, 0, 560, 260);
        Fill(bg, al_layout::A.fill, 0x99000000u, 1.0f);
    }
    g_step = 4;
    if (maxStep >= 4) {
        Box row(10, 10, 540, 50);
        g_slider(g_sliderConfig, &g_value, &g_state);
        g_value = static_cast<float>(static_cast<int>(g_value + 0.5f));
    }
    g_step = 5;
    for (int i = 0; i < 3 && maxStep >= 5; ++i) {
        Box row(10, 70.0f + i * 60.0f, 540, 50);
        g_option(g_rows[i].desc, &g_values[i]);
    }
    g_step = 6;
    if (maxStep >= 6) {
        char text[96];
        sprintf_s(text, "radius %.0f, auto %u, loose %u, corpses %u", g_value, g_values[0], g_values[1], g_values[2]);
        Box row(10, 250, 540, 30);
        Label(text, 0xffffffff, 0.6f);
    }
    g_end(anchor.raw);
}

namespace {

constexpr int kSwitches = 10;
constexpr float kNewsSide = 40, kNewsTop = 0.46f, kNewsW = 640, kNewsEach = 50, kNewsRow = 46; // the messages: at the right under the map; the game's own pickups are at the left
constexpr float kTrackEnd = 0.84f, kEndGap = 51.5f, kStartInset = 1.3f; // the native slider's track (DrawRows)
OptionRow g_panelRows[kSwitches], g_rarityRow, g_mineRow, g_chestsRow, g_basesRow, g_salvageRow; // the last four: with a third choice
OptionRow g_sightRow; // World Chests with all four of its choices
struct Slider {
    alignas(16) uint8_t config[0x100] = {};
    float shown = 5.0f;
};
Slider g_radiusSlider, g_levelSlider;
float g_anyLevel = 0; // the level slider's last step
bool g_panelReady = false;
constexpr int kNoRow = -1;
int g_dragged = kNoRow; // the slider being dragged
bool g_leftWasDown = false;
bool g_clickHandled = false; // this mouse click already toggled a row

// The slider's "print the text at +0x58" value format: 2 up to the 11-04 build, 1 since the 2026-12-01 patch (it dropped
// format 1, an image, and moved every later one down). With it the slider keeps a value column, and the number is
// printed into that column (ValueLabel); with format 0 (no value) the 12-01 slider leaves no room and the number did
// not show (2026-12-02). Read from doSettingSlider's switch on +0x4c, as Radiance does (native_panel.h ReadTextFormat).
uint32_t ReadTextFormat()
{
    const GreeneyeHost* host = greeneye::Host();
    auto* fn = reinterpret_cast<const uint8_t*>(g_slider);
    if (!host || !fn) return 0;
    static uint8_t code[0x2400];
    host->read(fn, code, sizeof(code));
    static const uint8_t site[] = {0xFF, 0xE1, 0x41, 0x0F, 0x10, 0x46, 0x58}; // jmp rcx; movups xmm0, [r14+0x58]
    size_t siteAt = 0;
    int found = 0;
    for (size_t i = 48; i + sizeof(site) <= sizeof(code); ++i)
        if (!memcmp(code + i, site, sizeof(site))) siteAt = i, ++found;
    if (found != 1) return 0;
    int bias = -1;
    int32_t table = 0;
    for (size_t i = siteAt - 48; i < siteAt; ++i) {
        if (code[i] == 0x83 && code[i + 1] == 0xC0) bias = -static_cast<int8_t>(code[i + 2]);
        if (code[i] == 0xFF && code[i + 1] == 0xC8) bias = 1;
        if (code[i] == 0x8B && code[i + 1] == 0x8C && code[i + 2] == 0x82) memcpy(&table, code + i + 3, 4);
    }
    if (bias < 0 || bias > 4 || table <= 0) return 0;
    auto* base = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    const uint8_t* target = fn + siteAt + 2;
    for (int k = 0; k < 8; ++k) {
        int32_t entry = 0;
        host->read(base + table + 4 * k, &entry, 4);
        if (base + entry == target) return static_cast<uint32_t>(k + bias);
    }
    return 0;
}

void PanelInit()
{
    using lang::Str;
    static constexpr Str kNames[kSwitches] = {Str::RowMine, Str::RowItems, Str::RowCorpses, Str::RowHarvest, Str::RowBosses, Str::RowBases, Str::RowSalvage, Str::RowChests, Str::RowBreak, Str::RowFinds};
    for (int i = 0; i < kSwitches; ++i) g_panelRows[i].Init(lang::T(kNames[i]), lang::T(Str::Off), lang::T(Str::On));
    auto three = [](OptionRow& row, Str name, Str second, Str third) {
        row.Init(lang::T(name), lang::T(Str::Off), lang::T(second));
        const ui::Text last = ui::MakeText(lang::T(third));
        *reinterpret_cast<uint32_t*>(row.desc + 0x60) = 2;
        memcpy(row.desc + 0x68, &last, sizeof(last));
        row.desc[0xc00] = 3;
    };
    three(g_mineRow, Str::RowMine, Str::On, Str::TamingToo);
    three(g_chestsRow, Str::RowChests, Str::ChestsOutside, Str::On);
    three(g_sightRow, Str::RowChests, Str::ChestsSight, Str::ChestsOutside);
    const ui::Text all = ui::MakeText(lang::T(Str::On));
    *reinterpret_cast<uint32_t*>(g_sightRow.desc + 0x90) = 3; // a fourth choice, after the third
    memcpy(g_sightRow.desc + 0x98, &all, sizeof(all));
    g_sightRow.desc[0xc00] = 4;
    three(g_basesRow, Str::RowBases, Str::BasesSimilar, Str::On);
    three(g_salvageRow, Str::RowSalvage, Str::On, Str::SalvageAll);
    // the two limits belong to the switch above them: their names stand further in (the row places the text itself)
    static std::string rarityName, levelName; // (the slider keeps a pointer to its name)
    const std::string inset = "     ";
    rarityName = inset + lang::T(Str::RowRarity), levelName = inset + lang::T(Str::RowLevel);
    g_rarityRow.Init(rarityName.c_str());
    static std::string words[5]; // the row keeps pointers to them
    for (int i = 0; i < 5; ++i) {
        words[i] = gametext::Rarity(i);
#ifdef AL_DEV
        std::string hex;
        for (unsigned char ch : words[i]) { char two[4]; sprintf_s(two, "%02x ", ch); hex += two; }
        Log("window: rarity %d is '%s' (%s)", i, words[i].c_str(), hex.c_str());
#endif
        const ui::Text word = ui::MakeText(words[i].c_str());
        *reinterpret_cast<uint32_t*>(g_rarityRow.desc + i * 0x30) = static_cast<uint32_t>(i);
        memcpy(g_rarityRow.desc + i * 0x30 + 0x08, &word, sizeof(word));
    }
    g_rarityRow.desc[0xc00] = 5;
    const uint32_t format = ReadTextFormat();
    auto init = [&](Slider& s, const char* name, float low, float high) {
        memcpy(s.config, g_sliderConfig, sizeof(s.config));
        const ui::Text label = ui::MakeText(name);
        memcpy(s.config, &label, sizeof(label));
        *reinterpret_cast<float*>(s.config + 0x30) = low;
        *reinterpret_cast<float*>(s.config + 0x34) = high;
        // Track from half way, 0.505 of the row (with a value column the slider box is the whole row).
        *reinterpret_cast<float*>(s.config + 0x44) = 1.0f - (0.505f * 610.0f - kStartInset) / (format ? 610.0f : kTrackEnd * 610.0f + kEndGap);
        // a value column (the text format with an empty text: the column stays, the game prints nothing in it)
        if (!format) return;
        *reinterpret_cast<uint32_t*>(s.config + 0x4c) = format;
        static const ui::Text kEmpty = ui::MakeText("");
        memcpy(s.config + 0x58, &kEmpty, sizeof(kEmpty));
    };
    init(g_radiusSlider, lang::T(Str::RowRadius), filters::kMinRadius * 0.1f, filters::kMaxRadius * 0.1f);
    init(g_levelSlider, levelName.c_str(), 1, 51);
    Log(format ? "window: slider value column (text format %u)" : "window: the slider's text format was not found; values show without a column", format);
    g_panelReady = true;
}

// The loot radius on the ground: a ring of ghost flames around the player's feet (as the
// V Rising Autoloot's range ring): each flame is a soft glow stretched from its projected base
// to its projected tip, so it scales with distance; height and sway flicker per flame. Grey and
// low while auto loot is off for the player.
bool Project(const float world[3], float& x, float& y)
{
    auto* client = static_cast<uint8_t*>(ui::Client());
    if (!g_project || !al_layout::A.camera || !client)
        return false;
    alignas(16) float out[8] = {};
    alignas(16) uint8_t clamp[0x20] = {};
    if (!g_project(ui::G(), out, client + al_layout::A.cameraView, client + al_layout::A.cameraProjection, world, clamp))
        return false;
    x = out[0];
    y = out[1];
    return x != 0.0f || y != 0.0f;
}

// Ground under the ring (as the V Rising Autoloot's range ring): for each flame, walk out from
// the player's feet in ~2 m steps, dropping a ray from 2.1 m above the last height, so the ring
// follows slopes and steps instead of floating. Rays: 140f4c960 MakeRay(ray, &from, &to) and
// 1409fff60 RayQuery(result, collisionWorld, ray, ignoreEntity, 0, layers 8, 0, 0) (as the feet
// IK casts them); result[0] == 0 on a hit, the point at +0x14. Resampled 8 times a second while
// the player moves, 2 when still.

bool TerrainGround(void* terrain, float x, float fromY, float z, float& y, uint8_t realm = 0)
{
    alignas(16) float from[4] = {x, fromY + 2.1f, z, 0};
    alignas(16) float to[4] = {x, fromY - 6.0f, z, 0};
    alignas(16) uint8_t hit[0x40] = {};
    // Overworld slot 0; native terrain filter excludes liquids and non-solid voxels.
    const uint8_t options[4] = {realm, 0, 0, 1};
    __try {
        g_terrainRay(hit, terrain, from, to, options);
        if (!hit[0x13]) return false;
        float ground = *reinterpret_cast<float*>(hit + 4);
        if (!std::isfinite(ground) || ground < fromY - 6.1f || ground > fromY + 2.2f) return false;
        y = ground;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

bool Ground(void* world, float x, float fromY, float z, float& y)
{
    alignas(16) float from[4] = {x, fromY + 2.1f, z, 0};
    alignas(16) float to[4] = {x, fromY - 6.0f, z, 0};
    alignas(16) uint8_t ray[0x40] = {};
    alignas(16) uint8_t result[0x100] = {};
    __try {
        g_makeRay(ray, from, to);
        g_rayQuery(result, world, ray, 0, 0, 8, 0, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (result[0] != 0)
        return false;
    y = *reinterpret_cast<float*>(result + 0x18);
    return y > fromY - 6.5f && y < fromY + 2.6f;
}

constexpr int kMaxFlames = 128;
struct RingSample {
    float center[3] = {};
    float radius = -1;
    int count = 0;
    ULONGLONG at = 0;
    float height[kMaxFlames];
    bool valid[kMaxFlames];
} g_sample;

// Nested angular slots keep existing flames fixed when density changes. Only the
// interleaved slots fade in/out; no flame is renumbered or rotated around the ring.
float FlameWeight(int slot, float radius)
{
    float desired = fmaxf(8.0f, fminf(128.0f, 6.2831853f * radius / 0.7f));
    int low = 8;
    while (low < 64 && desired >= low * 2) low *= 2;
    int stride = kMaxFlames / low;
    if (slot % stride == 0) return 1.0f;
    if (slot % (stride / 2) != 0) return 0.0f;
    float t = fmaxf(0.0f, fminf(1.0f, (desired - low) / low));
    return t * t * (3.0f - 2.0f * t);
}

void SampleGround(const float player[3], float radius, int count)
{
    ULONGLONG now = GetTickCount64();
    float dx = player[0] - g_sample.center[0], dz = player[2] - g_sample.center[2], dy = player[1] - g_sample.center[1];
    bool moved = dx * dx + dy * dy + dz * dz > 0.0025f;
    bool reset = radius != g_sample.radius || count != g_sample.count || dx * dx + dz * dz > 25.0f;
    if (!reset && now - g_sample.at < (moved ? 125u : 500u))
        return;
#ifdef AL_DEV
    LARGE_INTEGER from, to, frequency;
    QueryPerformanceCounter(&from);
#endif
    void* world = g_collisionWorld && g_makeRay && g_rayQuery ? g_collisionWorld() : nullptr;
    void* terrain = g_terrainWorld && g_terrainRay ? g_terrainWorld() : nullptr;
    int steps = static_cast<int>(ceilf(radius / 2.0f));
    if (steps < 1)
        steps = 1;
    for (int i = 0; i < count; ++i) {
        if (FlameWeight(i, radius) < 0.005f) {
            g_sample.valid[i] = false;
            continue;
        }
        float a = 6.2831853f * i / count;
        float h = player[1];
        bool ok = terrain || world;
        // A step without ground (a gap, a rock's flank) keeps the height so far: only the flame's own place must have some.
        for (int step = 1; (terrain || world) && step <= steps; ++step) {
            float r = radius * step / steps;
            ok = terrain ? TerrainGround(terrain, player[0] + r * cosf(a), h, player[2] + r * sinf(a), h)
                         : Ground(world, player[0] + r * cosf(a), h, player[2] + r * sinf(a), h);
        }
        g_sample.valid[i] = ok || (!terrain && !world); // explicit fallback only while both native sources are unavailable
        g_sample.height[i] = ok ? h : player[1];
    }
    memcpy(g_sample.center, player, sizeof(g_sample.center));
    g_sample.radius = radius;
    g_sample.count = count;
    g_sample.at = now;
#ifdef AL_DEV
    static ULONGLONG lastLog = 0;
    if (now - lastLog >= 5000) {
        int hits = 0;
        float low = player[1], high = player[1];
        for (int i = 0; i < count; ++i) {
            if (!g_sample.valid[i]) continue;
            ++hits;
            if (g_sample.height[i] < low) low = g_sample.height[i];
            if (g_sample.height[i] > high) high = g_sample.height[i];
        }
        QueryPerformanceCounter(&to), QueryPerformanceFrequency(&frequency);
        Log("ring: world=%p terrain=%p rays=%d valid=%d/%d playerY=%.3f ground=%.3f..%.3f, radius %.1f in %.0f us", world, terrain,
            g_makeRay && g_rayQuery, hits, count, player[1], low, high, radius, (to.QuadPart - from.QuadPart) * 1e6 / frequency.QuadPart);
        if (terrain) {
            uint64_t realms = *reinterpret_cast<uint64_t*>(static_cast<uint8_t*>(terrain) + al_layout::A.realms + 8);
            for (uint8_t realm = 0; realm < realms && realm < 8; ++realm) {
                float testY = player[1];
                bool hit = TerrainGround(terrain, player[0], player[1], player[2], testY, realm);
                Log("ring probe: realm=%u hit=%d y=%.3f", realm, hit, testY);
            }
        }
        lastLog = now;
    }
#endif
}

// Interim fire (until the game's own flame effect is placed): per flame a smoky dark layer and
// white tongues of the game's flame art rising from it, narrowing, drifting and fading, each
// restarting as the last dies away. White fire with black accents.
struct Rgb {
    float r, g, b;
};

uint32_t Colour(Rgb c)
{
    auto ch = [](float v) { return static_cast<uint32_t>((v < 0 ? 0 : v > 1 ? 1 : v) * 255.0f + 0.5f); };
    return 0xff000000u | ch(c.b) << 16 | ch(c.g) << 8 | ch(c.r); // 0xAABBGGRR
}

Rgb Mix(Rgb a, Rgb b, float t)
{
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

float Hash(int i)
{
    uint32_t h = static_cast<uint32_t>(i) * 2654435761u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return (h & 0xffff) / 65535.0f;
}

bool CameraPosition(float camera[3])
{
    auto* client = static_cast<uint8_t*>(ui::Client());
    if (!client || !al_layout::A.camera) return false;
    float v[16];
    memcpy(v, client + al_layout::A.cameraView, sizeof(v));
    for (int i = 0; i < 3; ++i) {
        camera[i] = -(v[i*4]*v[12] + v[i*4+1]*v[13] + v[i*4+2]*v[14]);
        if (!std::isfinite(camera[i])) return false;
    }
    return true;
}

bool TerrainObscures(void* terrain, const float camera[3], const float target[3])
{
    alignas(16) float from[4] = {camera[0], camera[1], camera[2], 0};
    alignas(16) float to[4] = {target[0], target[1], target[2], 0};
    alignas(16) uint8_t hit[0x40] = {};
    const uint8_t options[4] = {0, 0, 0, 1};
    __try {
        g_terrainRay(hit, terrain, from, to, options);
        if (!hit[0x13]) return false;
        auto* p = reinterpret_cast<float*>(hit);
        float remaining = 0;
        for (int i=0; i<3; ++i) remaining += (p[i]-target[i])*(p[i]-target[i]);
        // Avoid treating the flame's own supporting ground as an obstruction.
        return remaining > 0.12f * 0.12f;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

#ifdef AL_DEV
struct RingCost { // of drawing the ring, in the log every 5 s
    LARGE_INTEGER from;
    RingCost() { QueryPerformanceCounter(&from); }
    ~RingCost()
    {
        static uint64_t n = 0, total = 0, most = 0;
        static ULONGLONG at = 0;
        LARGE_INTEGER to, f;
        QueryPerformanceCounter(&to), QueryPerformanceFrequency(&f);
        const uint64_t us = (to.QuadPart - from.QuadPart) * 1000000 / f.QuadPart;
        ++n, total += us, most = std::max(most, us);
        if (GetTickCount64() - at < 5000) return;
        Log("ring cost: %llu frames, %llu us each, %llu at most", n, total / n, most);
        n = total = most = 0, at = GetTickCount64();
    }
};
#endif

void DrawRing(const float player[3], float radius, bool on)
{
#ifdef AL_DEV
    RingCost cost;
#endif
    if (!g_project || !al_layout::A.camera || radius <= 0)
        return;
    if (!on) nativeflame::Clear();
    int count = kMaxFlames;
    SampleGround(player, radius, count);
    constexpr int kTongues = 4;
    float time = static_cast<float>(frame::Now() % 3600000) / 1000.0f;
    const Rgb white = on ? Rgb{1.0f, 1.0f, 1.0f} : Rgb{0.6f, 0.6f, 0.6f};
    const Rgb ash = on ? Rgb{0.92f, 0.97f, 1.0f} : Rgb{0.4f, 0.4f, 0.4f};
    const float tall = on ? 0.8f : 0.3f;
    static bool obscured[kMaxFlames] = {};
    static float occlusionBlend[kMaxFlames] = {};
    static ULONGLONG lastVisibility = 0, lastFrame = 0;
    ULONGLONG now = frame::Now();
    float blendStep = fminf(1.0f, (now-lastFrame)/120.0f);
    lastFrame = now;
    bool refreshVisibility = now-lastVisibility >= 50;
    float camera[3] = {};
    void* terrain = g_terrainWorld && g_terrainRay ? g_terrainWorld() : nullptr;
    bool haveCamera = CameraPosition(camera);
    bool canTrace = terrain && haveCamera;
    if (refreshVisibility) lastVisibility = now;
    for (int i = 0; i < count; ++i) {
        float weight = FlameWeight(i, radius);
        if (!g_sample.valid[i] || weight < 0.005f) {
            nativeflame::ClearSlot(i);
            continue;
        }
        float a = 6.2831853f * i / count;
        float base[3] = {player[0] + radius * cosf(a), g_sample.height[i] + 0.02f, player[2] + radius * sinf(a)};
        float cameraDistance=10.0f;
        if(haveCamera) {
            float dx=base[0]-camera[0],dy=base[1]-camera[1],dz=base[2]-camera[2];
            cameraDistance=sqrtf(dx*dx+dy*dy+dz*dz);
        }
        bool native = on && nativeflame::Draw(i,base,cameraDistance);
        float top[3] = {base[0], base[1] + tall, base[2]};
        float bx, by, tx, ty;
        if (!Project(base, bx, by) || !Project(top, tx, ty))
            continue;
        float h = by - ty;
        if (h < 3.0f || h > 700.0f)
            continue;
        if (refreshVisibility && canTrace) {
            float target[3] = {base[0], base[1] + tall * 0.45f, base[2]};
            obscured[i] = TerrainObscures(terrain, camera, target);
        }
        if (!canTrace) obscured[i] = false;
        float desired = obscured[i] ? 1.0f : 0.0f;
        occlusionBlend[i] += fmaxf(-blendStep, fminf(blendStep, desired-occlusionBlend[i]));
        // Preserve the same soft flame behind terrain, with a smooth opacity change.
        weight *= native ? 0.24f * occlusionBlend[i] : 1.0f - 0.76f * occlusionBlend[i];
        if (weight < 0.005f) continue;
        float speed = 1.2f + 0.6f * Hash(i * 7 + 1);
        float seed = Hash(i * 7 + 2) * 6.2831853f;
        for (int j = 0; j < kTongues; ++j) {
            float life = time * speed + static_cast<float>(j) / kTongues + Hash(i * 7 + 3 + j);
            float t = life - floorf(life);
            int generation = static_cast<int>(floorf(life));
            float jitter = Hash(i * 131 + j * 17 + generation * 7);
            float rise = (1.0f - (1.0f - t) * (1.0f - t)) * 0.55f;
            float size = 1.0f - t * 0.7f;
            float alpha = sinf(3.1415927f * powf(t, 0.6f)) * (0.7f + 0.3f * jitter);
            float drift = sinf(time * 4.0f + seed + j * 1.7f) * 0.10f * t + (jitter - 0.5f) * 0.08f * t;
            float th = h * 0.7f * size * (0.85f + 0.3f * jitter);
            float tw = th * 0.6f;
            float cx = bx + drift * h;
            float cy = by - rise * h;
            Box tongue(cx - tw * 0.5f, cy - th, tw, th, static_cast<uint64_t>(i) * kTongues + j + 1); // the same flame, whichever others show
            Rgb c = Mix(white, ash, t);
            Fill(tongue, al_layout::A.flame, Colour(c), weight * alpha * (on ? 0.95f : 0.6f), on ? 1.6f : 1.0f);
        }
    }
}

PadNav g_padNav;
int g_padRow = 0;
bool g_padShown = false;

// The page. All of it is the player's own.
enum RowId { kMineRow, kRadiusRow, kLooseRow, kCorpsesRow, kChestsRow, kBreakRow, kHarvestRow, kFindsRow, kBossesRow, kBasesRow, kSalvageRow, kRarityRow, kLevelRow, kItemsRow, kRowCount };
int g_explained = kMineRow;   // the row the pane beside the page is about: the last one pointed at
ULONGLONG g_aloneUntil = 0;   // the radius was just changed with the controller

std::string RadiusText(float at)
{
    char text[16];
    sprintf_s(text, fabsf(at - roundf(at)) < 0.05f ? "%.0f m" : "%.1f m", at);
    return text;
}

// Beside the page, as large: what the row does, what it is set to and what it was at first.
void Explain(int row, const View& v, float x, float y, float w, float h)
{
    using lang::Str;
    using lang::T;
    struct About { Str name, help; };
    static constexpr About kAbout[kRowCount] = {
        {Str::RowMine, Str::HelpMine}, {Str::RowRadius, Str::HelpRadius}, {Str::RowItems, Str::HelpLoose}, {Str::RowCorpses, Str::HelpCorpses}, {Str::RowChests, Str::HelpChests}, {Str::RowBreak, Str::HelpBreak},
        {Str::RowHarvest, Str::HelpHarvest}, {Str::RowFinds, Str::HelpFinds}, {Str::RowBosses, Str::HelpBosses}, {Str::RowBases, Str::HelpBases}, {Str::RowSalvage, Str::HelpSalvage},
        {Str::RowRarity, Str::HelpRarity}, {Str::RowLevel, Str::HelpLevel}, {Str::ItemsButton, Str::HelpItems}};
    using choices::kEach, choices::kGap, choices::kIndent;
    constexpr float kPad = 70; // clear of the frame's corners
    constexpr uint32_t kAccent = 0xff68cce8u, kBody = 0xffe1d8cfu, kRule = 0x907ab4d4u;
    draw::Frame(x, y, w, h);
    const float left = x + kPad, width = w - 2 * kPad;
    float at = y + 68;
    auto paragraph = [&](const char* text, uint32_t colour, float indent = 0) {
        at += kEach * wrap::Lines(text, width - indent, [&, line = 0](const std::string& words) mutable {
            draw::Say(left + indent, at + kEach * line++, width - indent, 28, words, draw::Left, 1.0f, colour);
        });
    };
    // what it is set to and what it was at first, and which of its choices that is (choices.h)
    const filters::Looting usual;
    const filters::Salvage usualSalvage;
    std::string now, first;
    char set = 0;
    auto onOff = [](bool on) { return std::string(T(on ? Str::On : Str::Off)); };
    auto level = [](int l) { return l ? std::to_string(l) : std::string(T(Str::AnyLevel)); };
    // the third choice some rows have, and whether the server's Auto Loot knows it (an older one doesn't)
    const Str third = row == kMineRow ? Str::TamingToo : row == kSalvageRow ? Str::SalvageAll : row == kBasesRow ? Str::BasesSimilar : Str::ChestsOutside;
    const bool thirdKnown = row == kMineRow ? v.tamingKnown : row == kSalvageRow ? v.backpackKnown : row == kBasesRow ? v.similarKnown : v.hallsKnown;
    auto choice = [&](bool on, bool usually) { now = onOff(on), first = onOff(usually), set = on ? '+' : '-'; };
    switch (row) {
    case kMineRow:
        choice(v.mine, true);
        if (v.mine && thirdKnown && !v.taming) now = T(third), set = '~';
        break;
    case kRadiusRow: now = RadiusText(g_radiusSlider.shown), first = RadiusText(usual.Meters()); break;
    case kLooseRow: choice(v.items, usual.on[filters::kLoose]); break;
    case kCorpsesRow: choice(v.corpses, usual.on[filters::kCorpses]); break;
    case kChestsRow:
        choice(v.chests, usual.on[filters::kChests]);
        if (v.chests && v.sightKnown && v.sight) now = T(Str::ChestsSight), set = '*';
        else if (v.chests && thirdKnown && !v.halls) now = T(third), set = '~';
        break;
    case kFindsRow: choice(v.finds, usual.on[filters::kFinds]); break;
    case kBreakRow: choice(v.smash, usual.on[filters::kBreak]); break;
    case kHarvestRow: choice(v.harvestables, usual.on[filters::kHarvestables]); break;
    case kBossesRow: choice(v.bosses, usual.on[filters::kBosses]); break;
    case kBasesRow:
        choice(v.bases, usual.on[filters::kBases]);
        if (!v.bases && thirdKnown && v.similar) now = T(third), set = '~';
        break;
    case kSalvageRow:
        choice(v.salvage, usualSalvage.on);
        if (v.salvage && thirdKnown && v.backpack) now = T(third), set = '~';
        break;
    case kRarityRow: now = gametext::Rarity(std::clamp(v.salvageRarity, 0, 4)), first = gametext::Rarity(usualSalvage.rarity); break;
    case kLevelRow: now = level(v.salvageLevel), first = level(usualSalvage.level), set = v.salvageLevel ? 0 : '='; break;
    }
    if (!v.known) now = "...", set = 0;
    // from the bottom up: the values, a line, and what is wrong: no answer yet, or the server's Auto Loot is an old one
    const bool values = row != kItemsRow;
    float foot = y + h - 62 - (values ? 2 * 42.0f : 0.0f);
    if (values) {
        for (int i = 0; i < 2; ++i) {
            draw::Say(left, foot + 42 * i, width * 0.55f, 28, T(i ? Str::Default : Str::Current), draw::Left, 1.0f, kBody);
            draw::Say(left + width * 0.45f, foot + 42 * i, width * 0.55f, 28, i ? first : now, draw::Right);
        }
        foot -= 20;
        draw::Rect(left, foot, width, 1, kRule);
    }
    const char* note = v.status && *v.status ? v.status : v.oldSettings ? T(Str::OldSettings) : nullptr;
    const float noteTop = note ? foot - 14 - kEach * wrap::Lines(note, width, [](const std::string&) {}) : foot;
    // from the top down: its name, its choices with the one that is set marked, and what holds for all of them
    const bool part = row == kRarityRow || row == kLevelRow; // of salvaging
    paragraph(part ? (std::string(T(Str::RowSalvage)) + ": " + T(kAbout[row].name)).c_str() : T(kAbout[row].name), kAccent);
    at += 12;
    draw::Rect(left, at, width, 1, kRule);
    at += 22 - kGap;
    std::string help = T(kAbout[row].help);
    if (row == kMineRow && thirdKnown) help += std::string("\n") + T(Str::HelpTaming);
    if (row == kChestsRow && v.sightKnown) help.insert(help.find('\n'), std::string("\n") + T(Str::HelpSight)); // in the order of the choices
    choices::ForEach(help.c_str(), [&](const choices::Part& p) {
        if (p.mark == '~' && !thirdKnown) return;
        if (at + kGap + choices::Tall(p, width) > noteTop - 10) return; // no room left beside a warning: the remarks come last
        at += kGap;
        if (!p.mark) return paragraph(p.text.c_str(), kBody);
        const float top = at;
        const bool is = p.mark == set;
        paragraph(p.mark == '-' ? T(Str::Off) : p.mark == '+' ? T(Str::On) : p.mark == '~' ? T(third) : p.mark == '*' ? T(Str::ChestsSight) : T(Str::AnyLevel), is ? kAccent : 0, kIndent);
        paragraph(p.text.c_str(), kBody, kIndent);
        if (is) draw::Rect(left, top + 2, 3, at - top - 8, kAccent);
    });
    const greeneye::input::Binding* key = row == kMineRow ? v.quick : row == kItemsRow ? v.mark : nullptr;
    if (key && !key->Unbound()) {
        at += 18;
        const float cap = draw::KeyCap(left, at, *key);
        paragraph(T(row == kMineRow ? Str::QuickTip : Str::MarkTip), kBody, cap + 14);
    }
    if (!note || noteTop < at + 10) return; // no room left for it
    at = noteTop;
    paragraph(note, kAccent);
}

void DrawRows(const View& v, Changes& c, const float rootRect[4])
{
    using lang::Str;
    using lang::T;
    const float rootWidth = rootRect[2];
    // The game's own rows are 67 tall whatever box they get (measured in game). Closer together they lie over each other: two
    // light up at once, and the upper one takes the lower one's clicks.
    constexpr float kInner = 610, kPadX = 46, kWidth = kInner + 2 * kPadX, kRow = 67;
    constexpr float kFrame = 32; // around it: nothing of the frame is drawn there
    constexpr float kTop = 104, kFoot = 48, kText = 50; // kText: a number's or the stone button's own box
    constexpr float kButton = 78, kButtonGap = 10, kButtonDown = 8.6f, kClose = 190; // the game's button is taller than its box
    const bool itemsPage = al_layout::A.picker, salvageRows = v.salvageKnown;
    int rows[kRowCount], count = 0;
    for (int i = 0; i < kRowCount; ++i)
        if (i == kChestsRow ? v.chestsKnown : i == kBreakRow ? v.smashKnown : i == kFindsRow ? v.findsKnown : (i != kSalvageRow && i != kRarityRow && i != kLevelRow) || salvageRows) rows[count++] = i;
    const float kGap = count > 13 ? 0.0f : 2.0f, kGroup = count > 13 ? 11.0f : 14.0f; // all of them still fit a 16:9 screen's 1080
    const float height = kTop + count * (kRow + kGap) + kButton + kButtonGap - kRow + (salvageRows ? 2 * kGroup : 0) + kFoot;
    Widget anchor;
    g_begin(anchor.raw, 0);
    if (!anchor.Handle())
        return;
    const float x = fmaxf(24.0f, (rootWidth - rootRect[3] * 21.0f / 9.0f) * 0.5f + 24.0f), panelY = fmaxf(8.0f - kFrame, (rootRect[3] - height) * 0.5f);
    *reinterpret_cast<uint64_t*>(anchor.Handle() + 0x70) = Pack(x, panelY);
    // One pointer for all rows and all passes of the frame (frame.h).
    const frame::MouseState& mouse = frame::Mouse();
    const bool haveCursor = mouse.have, down = mouse.down, pressed = down && !g_leftWasDown;
    // the pointer inside the page
    const float mx = haveCursor ? rootRect[0] + mouse.x * rootWidth - x - kPadX : -10000;
    const float my = haveCursor ? rootRect[1] + mouse.y * rootRect[3] - panelY : -10000;
#ifdef AL_DEV
    frame::Origin(rootRect[0] + x, rootRect[1] + panelY);
#endif
    if (!down) g_dragged = kNoRow;

    // The controller: a marked row, as the mouse uses no mark. A mouse click takes the mark away.
    const PadNav nav = g_padNav;
    g_padNav = PadNav{};
    if (nav.up || nav.down || nav.left || nav.right || nav.toggle) {
        if (g_padShown && (nav.up || nav.down)) g_padRow += nav.down ? 1 : count - 1;
        g_padShown = true;
    }
    static float wasX = 0, wasY = 0;
    if (pressed || (haveCursor && fabsf(mouse.x - wasX) + fabsf(mouse.y - wasY) > 0.002f)) g_padShown = false; // the mouse is in use again
    if (haveCursor) wasX = mouse.x, wasY = mouse.y;
    g_padRow %= count;

    // While the radius changes, the ring around the player is what to look at: all that covers it goes, and only the
    // slider stays, where it was.
    const bool alone = g_dragged == kRadiusRow || (g_padShown && rows[g_padRow] == kRadiusRow && frame::Now() < g_aloneUntil);
    if (!alone) {
        draw::Frame(0, 0, kWidth, height);
        draw::Heading(kPadX, 47, kInner, 40, T(Str::Title));
    }

    const bool editable = v.known && !v.oldSettings; // (oldSettings: an Auto Loot before 1.2.0 on the server)
    float y = kTop;
    // Laid out as the game's Field Of View row: the track starts at the selectors' arrows (half way), 1.3 units into
    // doSettingSlider's slider box, and stops 51.5 short of the row's end, or that plus the 110 wide value column
    // (measured in game).
    constexpr float kValueX = kInner * kTrackEnd, kColumn = 110, kValueDown = 8; // the number sits level with the row's name
    auto slider = [&](int row, Slider& s, bool editable, bool marked, float now, float step, const std::string& (*words)(float), float& to) {
        if (g_dragged != row) s.shown = now;
        const bool column = *reinterpret_cast<uint32_t*>(s.config + 0x4c) != 0;
        const float width = column ? kInner : kValueX + kEndGap, factor = *reinterpret_cast<float*>(s.config + 0x44);
        const float low = *reinterpret_cast<float*>(s.config + 0x30), high = *reinterpret_cast<float*>(s.config + 0x34);
        s.config[0x38] = editable ? 1 : 0;
        float value = s.shown;
        if (marked && editable && nav.left != nav.right) {
            value += nav.right ? step : -step;
            if (row == kRadiusRow) g_aloneUntil = frame::Now() + 1500;
        }
        // Raw mouse scaling also freezes the native slider's relative cursor: read the actual client cursor for drags
        // and leave the camera's input suppressed. A drag goes on outside the track until the button is let go.
        const float left = width * (1.0f - factor) + kStartInset, right = width - kEndGap - (column ? kColumn : 0);
        if (editable && pressed && mx >= left - 10 && mx <= right + 10 && my >= y && my <= y + kRow) g_dragged = row;
        if (g_dragged == row && editable && down && right > left) value = low + (high - low) * fmaxf(0.0f, fminf(1.0f, (mx - left) / (right - left)));
        const float grain = row == kRadiusRow ? 10.0f : 1.0f;
        value = fmaxf(low, fminf(high, floorf(value * grain + 0.5f) / grain));
        const bool changed = editable && fabsf(value - s.shown) >= 0.049f;
        if (changed) s.shown = to = value;
        if (alone) draw::Row(kPadX, y, kInner, kRow, 1.0f); // (over the world now, not over the page)
        {
            Box box(kPadX, y, width, kRow, draw::Key(draw::kSlider, kPadX, y, width, kRow));
            float shown = s.shown;
            int state = 0;
            g_slider(s.config, &shown, &state);
        }
        const float at = column ? kPadX + kInner - kEndGap - kColumn : kPadX + kValueX, wide = column ? kColumn : kInner - kValueX;
        Box number(at, y + kValueDown, wide, kText, draw::Key(draw::kNumber, at, y, wide, kText));
        ValueLabel(words(s.shown).c_str(), editable);
        return changed;
    };
    // A native selector row. It may take a click on its arrows itself; otherwise the left half of its value goes back
    // and the right half on (an On/Off row: anywhere switches it). One click, one step.
    auto option = [&](OptionRow& r, int choices, bool editable, bool marked, int now) {
        r.desc[0xc3c] = editable ? 1 : 0;
        uint8_t value = static_cast<uint8_t>(now);
        {
            Box box(kPadX, y, kInner, kRow, draw::Key(draw::kOption, kPadX, y, kInner, kRow));
            g_option(r.desc, &value);
        }
        if (!editable) return now;
        const bool over = haveCursor && mx >= kInner * 0.47f && mx <= kInner && my >= y && my <= y + kRow;
        int to = now;
        if (value != now && !g_clickHandled) to = value;
        else if (over && pressed && !g_clickHandled) to = choices == 2 ? !now : now + (mx > kInner * 0.735f ? 1 : -1);
        else if (marked && (nav.left || nav.right || nav.toggle)) return choices == 2 ? !now : nav.toggle ? (now + 1) % choices : std::clamp(now + (nav.right ? 1 : -1), 0, choices - 1);
        else return now;
        g_clickHandled = true;
        return std::clamp(to, 0, choices - 1);
    };

    int pointed = -1;
    for (int i = 0; i < count; ++i) {
        const int row = rows[i];
        if (salvageRows && (row == kSalvageRow || row == kItemsRow)) { // salvaging is a group of its own: a line above it, room below
            if (row == kSalvageRow && !alone) draw::Rect(kPadX, y + kGroup * 0.5f - 1.5f, kInner, 1, 0xb07ab4d4u);
            y += kGroup;
        }
        const float tall = row == kItemsRow ? kButton + kButtonGap : kRow;
        if (haveCursor && mx >= 0 && mx <= kInner && my >= y && my < y + tall) pointed = row;
        if (alone && row != kRadiusRow) {
            y += tall + kGap;
            continue;
        }
        const bool marked = g_padShown && g_padRow == i;
        auto onOff = [&](OptionRow& r, int which, bool now, bool can) {
            const int to = option(r, 2, can, marked, now);
            if (to != static_cast<int>(now)) c.toggled = which, c.toggledOn = to != 0;
        };
        float to = 0;
        switch (row) {
        case kMineRow: {
            if (!v.tamingKnown) { // a server before this choice
                onOff(g_panelRows[0], 0, v.mine, v.known);
                break;
            }
            const int which = !v.mine ? 0 : v.taming ? 1 : 2, to3 = option(g_mineRow, 3, v.known, marked, which);
            if (to3 != which) c.mine = to3;
            break;
        }
        case kRadiusRow: {
            static std::string words;
            const float step = v.radius + (nav.left ? -0.1f : 0.1f) > 10.0f ? 1.0f : 0.5f; // half meters up to 10, then whole ones
            if (slider(row, g_radiusSlider, editable, marked, v.radius, step,
                       +[](float at) -> const std::string& { return words = RadiusText(at); }, to))
                c.radius = true, c.radiusValue = to;
            break;
        }
        case kLooseRow: onOff(g_panelRows[1], 1, v.items, editable); break;
        case kCorpsesRow: onOff(g_panelRows[2], 2, v.corpses, editable); break;
        case kChestsRow: {
            if (!v.hallsKnown) { // a server before 1.4.0
                onOff(g_panelRows[7], 7, v.chests, v.known);
                break;
            }
            if (v.sightKnown) {
                static constexpr int kSet[] = {0, 3, 1, 2}; // Changes::chests, as the choices stand there: more and more of them
                const int at = !v.chests ? 0 : v.sight ? 1 : v.halls ? 3 : 2, to4 = option(g_sightRow, 4, v.known, marked, at);
                if (to4 != at) c.chests = kSet[to4];
                break;
            }
            const int which = !v.chests ? 0 : v.halls ? 2 : 1, to3 = option(g_chestsRow, 3, v.known, marked, which); // a server before 1.5.2
            if (to3 != which) c.chests = to3;
            break;
        }
        case kFindsRow: onOff(g_panelRows[9], 9, v.finds, v.known); break;
        case kBreakRow: onOff(g_panelRows[8], 8, v.smash, v.known); break;
        case kHarvestRow: onOff(g_panelRows[3], 3, v.harvestables, editable); break;
        case kBossesRow: onOff(g_panelRows[4], 4, v.bosses, editable && v.lists); break;
        case kBasesRow: {
            if (!v.similarKnown) { // a server before this choice
                onOff(g_panelRows[5], 5, v.bases, editable && v.lists);
                break;
            }
            const int which = v.bases ? 2 : v.similar ? 1 : 0, to3 = option(g_basesRow, 3, editable && v.lists, marked, which);
            if (to3 != which) c.bases = to3;
            break;
        }
        case kSalvageRow: {
            if (!v.backpackKnown) { // a server before this choice
                onOff(g_panelRows[6], 6, v.salvage, v.known);
                break;
            }
            const int which = !v.salvage ? 0 : v.backpack ? 2 : 1, to3 = option(g_salvageRow, 3, v.known, marked, which);
            if (to3 != which) c.salvage = to3;
            break;
        }
        case kRarityRow: {
            const int rarity = option(g_rarityRow, 5, v.known && v.salvage, marked, std::clamp(v.salvageRarity, 0, 4));
            if (rarity != v.salvageRarity) c.salvageRarity = rarity;
            break;
        }
        case kLevelRow: {
            const float top = static_cast<float>(v.topLevel > 0 ? v.topLevel : 50) + 1; // the last step: any level
            *reinterpret_cast<float*>(g_levelSlider.config + 0x34) = top;
            g_anyLevel = top;
            static std::string words;
            const float now = v.salvageLevel <= 0 || v.salvageLevel >= top ? top : static_cast<float>(v.salvageLevel);
            if (slider(row, g_levelSlider, v.known && v.salvage, marked, now, 1.0f,
                       +[](float at) -> const std::string& { return words = at >= g_anyLevel ? T(Str::AnyLevel) : std::to_string(static_cast<int>(at + 0.5f)); }, to))
                c.salvageLevel = to >= top ? 0 : static_cast<int>(to + 0.5f);
            break;
        }
        case kItemsRow: { // two buttons side by side: the item page, and Close
            const bool open = itemsPage && v.known && v.lists;
            const float items = kInner - kClose - 10, by = y + (kButton - kText) * 0.5f + kButtonDown;
            const bool in = haveCursor && my >= y && my <= y + kButton;
            const bool overItems = open && in && mx >= 0 && mx <= items, overClose = in && mx >= items + 10 && mx <= kInner;
            if (itemsPage) draw::Button(kPadX, by, items, kText, T(Str::ItemsButton), overItems || marked);
            draw::Button(kPadX + items + 10, by, kClose, kText, T(Str::Close), overClose);
            if (open && ((overItems && pressed && !g_clickHandled) || (marked && nav.toggle))) g_clickHandled = c.openItems = true;
            else if (overClose && pressed && !g_clickHandled) g_clickHandled = c.close = true;
            break;
        }
        }
        if (row == kLevelRow && !alone) draw::Rect(kPadX + 16, y - kRow - kGap + 6, 3, 2 * kRow + kGap - 12, v.salvage ? 0xff68cce8u : 0x6068cce8u); // ties both limits to the switch
        if (marked && row != kItemsRow) draw::Outline(kPadX - 4, y - 1, kInner + 8, tall + 2);
        y += tall + kGap;
    }
    // Free again one frame after the button is released.
    if (frame::First() && !down && !g_leftWasDown)
        g_clickHandled = false;
    g_explained = g_dragged != kNoRow ? g_dragged : g_padShown ? rows[g_padRow] : pointed >= 0 ? pointed : g_explained;
    if (!alone) {
        const float side = fminf(rootWidth - x - kWidth - 12 - 24, 560);
        if (side >= 420) Explain(g_explained, v, kWidth + 12, 0, side, height);
        else draw::Say(kPadX, y + 4, kInner, 28, v.status ? v.status : "", draw::Centre, 0.75f); // no room beside the page
    }
    g_leftWasDown = down;
    g_end(anchor.raw);
}

} // namespace

void SetPadNav(const PadNav& nav)
{
    g_padNav = nav;
}

void Draw(const View& view, Changes& changes)
{
    static unsigned words = 0; // the rows keep their texts: made again in another language
    if (!g_panelReady || words != lang::Version()) {
        words = lang::Version();
        PanelInit();
    }
    uint8_t* hints = HintCount();
    if (hints && *hints >= 8)
        *hints = 0;
    uint8_t hintsBefore = hints ? *hints : 0;
    static const ui::Text name = ui::MakeText("autoLootPanel");
    alignas(16) uint8_t layer[0x400] = {};
    g_beginLayer(layer, &name, 1, kLayerOrder, -1, 0);
    {
        Widget root;
        g_named(root.raw, &name);
        g_opaque(root.raw);
        float rect[4] = {};
        if (root.Handle())
            memcpy(rect, root.Handle() + 0x114, sizeof(rect));
        // Stable named subtrees: changing visible flame count must never renumber controls. The ring first: it runs under
        // the page.
        {
            static const ui::Text ringName = ui::MakeText("autoLootRangeFlames");
            Widget ring;
            g_named(ring.raw, &ringName);
            if (view.havePlayer)
                DrawRing(view.player, g_dragged == kRadiusRow ? g_radiusSlider.shown : view.radius, view.known && view.serverOn && view.mine);
            else nativeflame::Clear();
            g_end(ring.raw);
        }
        {
            static const ui::Text controlsName = ui::MakeText("autoLootControls");
            Widget controls;
            g_named(controls.raw, &controlsName);
            draw::NewPage();
            DrawRows(view, changes, rect);
#ifdef AL_DEV
            if (!view.icons.empty()) { // items drawn large on a plain ground, for pictures
                draw::Rect(0, 0, rect[2], rect[3], 0xff000000u);
                for (size_t i = 0; i < view.icons.size(); ++i)
                    if (const uint8_t* info = itemdb::Info(view.icons[i])) draw::Item(40.0f + (i % 6) * 310.0f, 40.0f + (i / 6) * 310.0f, 290, info);
            }
#endif
            g_end(controls.raw);
        }
        g_end(root.raw);
    }
    g_endLayer(layer);
    if (hints)
        *hints = hintsBefore;
    // The drag is over once the mouse button is up (the value is sent then).
    if (!frame::Mouse().down)
        g_dragged = kNoRow;
}

namespace {

// A layer of its own over the screen with one named root, as every page of the window has.
template <class Fn> void InLayer(const ui::Text& name, Fn&& body)
{
    uint8_t* hints = HintCount();
    const uint8_t hintsBefore = hints ? (*hints >= 8 ? 0 : *hints) : 0;
    alignas(16) uint8_t layer[0x400] = {};
    g_beginLayer(layer, &name, 1, kLayerOrder, -1, 0);
    {
        Widget root;
        g_named(root.raw, &name);
        g_opaque(root.raw);
        float rect[4] = {};
        if (root.Handle()) memcpy(rect, root.Handle() + 0x114, sizeof(rect));
        draw::NewPage();
        if (rect[2] > 0 && rect[3] > 0) body(rect);
        g_end(root.raw);
    }
    g_endLayer(layer);
    if (hints) *hints = hintsBefore;
}

} // namespace

void DrawItems(const picker::Input& in, picker::Output& out)
{
    static const ui::Text kName = ui::MakeText("autoLootItems");
    nativeflame::Clear();
    g_dragged = kNoRow;
    InLayer(kName, [&](const float* root) { picker::Draw(root, in, out); });
}

void DrawNote(const char* text, float alpha)
{
    if (!al_layout::A.picker) return;
    static const ui::Text kName = ui::MakeText("autoLootNote");
    InLayer(kName, [&](const float* root) {
        const float w = 460, h = 52, x = root[0] + (root[2] - w) * 0.5f, y = root[1] + root[3] * 0.72f;
        draw::Row(x, y, w, h, alpha);
        draw::Say(x, y + 12, w, 28, text, draw::Centre, alpha);
    });
}

namespace {
// One row of a message at the right: a picture (null: none), a name, and what there is to say about it.
void NewsRow(float x, float y, const uint8_t* info, const char* name, uint32_t colour, const std::string& facts, float alpha)
{
    draw::Rect(x, y, kNewsW, kNewsRow, static_cast<uint32_t>(0x90 * alpha) << 24); // readable in front of a bright sky too
    draw::Row(x, y, kNewsW, kNewsRow, alpha);
    if (info) draw::Item(x + 8, y + 4, 38, info, alpha);
    const float wide = wrap::Width(facts), from = info ? 58.0f : 16.0f;
    draw::Say(x + from, y + 9, kNewsW - from - wide - 34, 28, name, draw::Left, alpha, colour);
    draw::Say(x + kNewsW - wide - 34, y + 9, wide + 20, 28, facts, draw::Right, alpha);
}
} // namespace

// "Salvaged", and below it each piece: its picture, its name in the color of its rarity, and rarity and level at the right.
void DrawSalvaged(const SalvageRow* rows, int count)
{
    if (!al_layout::A.picker || count <= 0) return;
    static const ui::Text kName = ui::MakeText("autoLootSalvaged");
    InLayer(kName, [&](const float* root) {
        const float x = root[0] + root[2] - kNewsW - kNewsSide, top = root[1] + root[3] * kNewsTop;
        float head = 0;
        for (int i = 0; i < count; ++i) head = std::max(head, rows[i].alpha);
        draw::Say(x + 10, top, kNewsW - 20, 28, lang::T(lang::Str::Salvaged), draw::Left, head, 0xff68cce8u);
        for (int i = 0; i < count; ++i) {
            const SalvageRow& r = rows[i];
            char level[48];
            sprintf_s(level, lang::T(lang::Str::LevelIs), r.level);
            std::string facts = r.rarity >= 0 ? gametext::Rarity(r.rarity) : std::string();
            if (r.level > 0) facts += (facts.empty() ? "" : ", ") + std::string(level);
            NewsRow(x, top + 36 + i * kNewsEach, itemdb::Info(r.item), r.name, draw::RarityColour(r.rarity), facts, r.alpha);
        }
    });
}

// "Not autolooted", and below it each item: its picture, its name, and "You have 1283 · Limit 1000" at the right. Of a chest:
// "Chest with a one-of-a-kind find" and "Quest Finds · Off". That it rests stands below "Auto Loot".
void DrawLeft(const LeftRow* rows, int count)
{
    if (!al_layout::A.picker || count <= 0) return;
    static const ui::Text kName = ui::MakeText("autoLootLeft");
    InLayer(kName, [&](const float* root) {
        const float x = root[0] + root[2] - kNewsW - kNewsSide, top = root[1] + root[3] * kNewsTop;
        float head = 0;
        for (int i = 0; i < count; ++i) head = std::max(head, rows[i].alpha);
        draw::Say(x + 10, top, kNewsW - 20, 28, lang::T(rows[0].find == left::Find::Taming ? lang::Str::RowMine : lang::Str::NotPicked), draw::Left, head, 0xff68cce8u);
        for (int i = 0; i < count; ++i) {
            const LeftRow& r = rows[i];
            const float y = top + 36 + i * kNewsEach;
            if (r.item)
                NewsRow(x, y, itemdb::Info(r.item), r.name, 0, std::string(lang::T(lang::Str::YouHave)) + " " + std::to_string(r.have) + " · " + lang::T(lang::Str::Limit) + " " + std::to_string(r.limit), r.alpha);
            else if (r.find == left::Find::Taming)
                NewsRow(x, y, nullptr, lang::T(lang::Str::WhyTaming), 0, {}, r.alpha);
            else if (r.find != left::Find::None) // why it stays shut, and the setting that says so
                NewsRow(x, y, nullptr, lang::T(r.find == left::Find::Quest ? lang::Str::ChestQuest : lang::Str::ChestUnique), 0,
                        std::string(lang::T(lang::Str::RowFinds)) + " · " + lang::T(lang::Str::Off), r.alpha);
            else
                NewsRow(x, y, nullptr, lang::T(lang::Str::OnlyThese), 0, lang::T(lang::Str::EmptyOnly), r.alpha);
        }
    });
}

void SetCollisionWorld(void* (*get)())
{
    g_collisionWorld = get;
}

bool ProbeFlame(int offset,float factor) {
    if(offset!=-1 && offset!=0 && offset!=4 && offset!=8 && offset!=12 && offset!=16 && offset!=52)return false;
    if(!std::isfinite(factor)||factor<0||factor>1)return false;
    nativeflame::probeFactor=factor;nativeflame::probeOffset=offset;return true;
}
void ClearFlames() { nativeflame::Clear(); }
void SetGameClient(void* (*get)()) { nativeflame::client=get; }

void ResetInput()
{
    g_dragged = kNoRow;
    g_explained = kMineRow;
    g_aloneUntil = 0;
    g_leftWasDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
}

void SetTerrainWorld(void* (*get)())
{
    g_terrainWorld = get;
}

bool Dragging()
{
    return g_dragged != kNoRow;
}

} // namespace panel
