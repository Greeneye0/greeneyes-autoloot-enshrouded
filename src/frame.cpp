#include "frame.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "layout_table.h"

namespace frame {
namespace {

namespace inp = greeneye::input;
using al_layout::A;

bool g_first = true, g_drew = true; // the pass before this one was the one that draws
ULONGLONG g_drewAt = 0, g_now = 0;
bool g_focused = false;
inp::PadState g_pad;
MouseState g_mouse;
int8_t g_held[256]; // -1: not asked for in this frame

#ifdef AL_DEV
bool g_everyPass = false, g_numbered = false, g_sweep = false, g_drawing = false;
float g_originX = 0, g_originY = 0;
std::atomic<float> g_testX{-1}, g_testY{0};
std::atomic<int> g_testPress{0};
unsigned g_passes = 0, g_frames = 0, g_pieces = 0, g_wrong = 0, g_wrongFrames = 0, g_wrongNow = 0;
#endif

// Whether this pass is the one whose drawing reaches the screen. Without the layout every pass counts as a frame.
bool Draws()
{
    if (!A.frames || !A.root) return true;
    __try {
        auto* root = static_cast<uint8_t*>(*A.root);
        auto* context = root ? *reinterpret_cast<uint8_t**>(root + A.uiContext) : nullptr;
        return !context || *reinterpret_cast<uint32_t*>(context + A.uiPass) == A.uiDrawPass;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return true;
    }
}

// The UI is at least 1920 x 1080 units, the other side as the window's shape makes it (3840 x 1080 at 32:9, 1920 x 1200 at 16:10).
void InUnits(const RECT& client)
{
    const float each = (std::max)(1920.0f / client.right, 1080.0f / client.bottom);
    g_mouse.unitsX = g_mouse.x * client.right * each;
    g_mouse.unitsY = g_mouse.y * client.bottom * each;
}

void Read()
{
    g_now = GetTickCount64();
    g_focused = inp::GameHasFocus();
    g_pad = inp::ReadPad();
    memset(g_held, -1, sizeof(g_held));
    g_mouse = MouseState{};
    HWND window = g_focused ? GetForegroundWindow() : nullptr;
    POINT cursor{};
    RECT client{};
    if (window && GetCursorPos(&cursor) && ScreenToClient(window, &cursor) && GetClientRect(window, &client) && client.right > 0 && client.bottom > 0) {
        g_mouse.have = true;
        g_mouse.x = static_cast<float>(cursor.x) / client.right;
        g_mouse.y = static_cast<float>(cursor.y) / client.bottom;
        InUnits(client);
    }
    g_mouse.down = g_focused && Held(VK_LBUTTON);
#ifdef AL_DEV
    static POINT was{};
    DWORD front = 0;
    if (window) GetWindowThreadProcessId(window, &front);
    if (front != GetCurrentProcessId()) g_mouse.have = false; // tools/inputtest.py: focused without being in front, the mouse is elsewhere
    if (g_mouse.have && (abs(cursor.x - was.x) > 3 || abs(cursor.y - was.y) > 3)) g_testX = -1; // the player's own mouse comes first
    if (g_mouse.have) was = cursor;
    if (g_testX >= 0) {
        const bool press = g_testPress > 0;
        if (press) --g_testPress;
        g_mouse = MouseState{true, g_testX, g_testY};
        g_mouse.down = press;
        struct Largest { RECT client{}; } largest; // the game's window, in front or not
        EnumWindows([](HWND w, LPARAM data) -> BOOL {
            DWORD owner = 0;
            RECT r{};
            RECT& best = reinterpret_cast<Largest*>(data)->client;
            if (GetWindowThreadProcessId(w, &owner); owner == GetCurrentProcessId() && GetClientRect(w, &r) && r.right * r.bottom > best.right * best.bottom) best = r;
            return TRUE;
        }, reinterpret_cast<LPARAM>(&largest));
        if (largest.client.right > 0 && largest.client.bottom > 0) InUnits(largest.client);
    }
    if (g_sweep) { // a mouse that never rests, for tests without the focus; it presses nothing
        LARGE_INTEGER at, each;
        QueryPerformanceCounter(&at), QueryPerformanceFrequency(&each);
        const double t = static_cast<double>(at.QuadPart) / each.QuadPart;
        g_mouse = {true, static_cast<float>(0.36 + 0.33 * sin(t * 2.3)), static_cast<float>(0.5 + 0.34 * sin(t * 3.7))};
    }
#endif
}

} // namespace

void Next()
{
    const bool draws = Draws();
    const ULONGLONG now = GetTickCount64();
    // (no drawing pass for this long: the passes are not what they were, or the UI rested)
    g_first = g_drew || now - g_drewAt > 250;
    g_drew = draws;
    if (draws) g_drewAt = now;
#ifdef AL_DEV
    ++g_passes;
    if (g_first && g_wrongNow) ++g_wrongFrames;
    if (g_first) ++g_frames, g_wrongNow = 0;
    g_drawing = draws;
    g_originX = g_originY = 0;
    if (g_everyPass) g_first = true;
#endif
    if (g_first) Read();
}

bool First() { return g_first; }
bool Last() { return g_drew; }
ULONGLONG Now() { return g_now; }
bool Focused() { return g_focused; }
bool Held(int vk)
{
    if (vk < 0 || vk > 255) return inp::KeyDown(vk);
    if (g_held[vk] < 0) g_held[vk] = inp::KeyDown(vk) ? 1 : 0;
    return g_held[vk] == 1;
}
const inp::PadState& Pad() { return g_pad; }
const MouseState& Mouse() { return g_mouse; }

#ifdef AL_DEV
void Test(bool everyPass, bool numbered, bool sweep)
{
    g_everyPass = everyPass, g_numbered = numbered, g_sweep = sweep;
    g_passes = g_frames = g_pieces = g_wrong = g_wrongFrames = g_wrongNow = 0;
}
bool Numbered() { return g_numbered; }
void TestMouse(float x, float y, int frames) { g_testY = y, g_testX = x, g_testPress = frames; }
void Origin(float x, float y) { g_originX = x, g_originY = y; }
void Check(const float* rect, float x, float y, float w, float h)
{
    if (!g_drawing) return;
    ++g_pieces;
    const float want[4] = {x + g_originX, y + g_originY, w, h};
    for (int i = 0; i < 4; ++i)
        if (!(fabsf(rect[i] - want[i]) < 1.5f)) {
            ++g_wrong, ++g_wrongNow;
            return;
        }
}
const char* Report()
{
    static char text[200];
    sprintf_s(text, ",\"passes\":%u,\"frames\":%u,\"pieces\":%u,\"wrong\":%u,\"wrongFrames\":%u", g_passes, g_frames, g_pieces, g_wrong, g_wrongFrames);
    return text;
}
#endif

} // namespace frame
