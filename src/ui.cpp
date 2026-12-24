// The game's text input dialog (found by the Find mod; same layouts in the patched game).
//
// G = *0x14281b498. *(G + 200): UI assets and localized texts. *(**(G + 0xd0) + 0x38): the client.
//
// Text input dialog: 140cc8e30(desc) draws it for one frame (0 open, 1 cancel, 2 confirm).
//   desc (initialised by 140b12d70): +0x18 -> text {ptr, len, cap, ..},
//   +0x20 button pointers {data, count, capacity}, +0xa0 title text, +0xd0 lines shown between
//   the field and the buttons {Text* data, count, capacity}, +0x164 width.
//   button: +0x04 0x10202 (+0x07 set when clicked), +0x08 0x100, +0x10 3, +0x4c 10.0,
//   +0x50 5.0, +0x54 1.0, +0x58 1, +0x78 label text.
//
// The field keeps its own edit state, looked up every frame by 140af9040
// FieldState(field, text field id, 1): +0x1988 editing, +0x1989 on-screen keyboard open.
// (The field id was 0x64d2790860d9c7f6 before the 2026-11-02 patch.)
// The native editor also sets the UI owner's +0x2fe70 "text input active". Stopping drawing
// the dialog clears neither, so ReleaseDialogInput ends the edit as the field would.
#include <windows.h>
#include <cstring>
#include <string>
#include <vector>
#include "field_id.h"
#include "greeneye.h"
#include "layout_table.h"
#include "log.h"
#include "scan.h"
#include "ui.h"

// The UI owner's "text input active" flag: 0x2fe70 up to 11-04, 0x303c8 since the 2026-12-01 patch.

namespace ui {
namespace {

using DialogFn = int (*)(void* desc);
using DialogInitFn = void (*)(void* desc);

void** g_root = nullptr;
DialogFn g_dialog = nullptr;
DialogInitFn g_dialogInit = nullptr;
uint8_t* g_textInputOwner = nullptr;

using FieldStateFn = uint8_t* (*)(void* field, uint64_t id, uint32_t create);
using CloseKeyboardFn = void (*)(void*, uint32_t);
uint64_t g_textFieldId = 0; // read from FieldState's callers (common/field_id.h)
uint8_t* g_fieldStateAt = nullptr; // hooked when the dialog first draws
FieldStateFn g_originalFieldState = nullptr;
CloseKeyboardFn g_closeKeyboard = nullptr;
uint8_t* g_drawOwner = nullptr;    // the UI owner while our dialog draws
uint8_t* g_editState = nullptr;    // our field's edit state, and the owner it was seen under
uint8_t* g_editOwner = nullptr;

template <class T> bool Find(T& out, const char* name, const char* pattern)
{
    out = reinterpret_cast<T>(FindUnique(pattern));
    if (!out)
        Log("signature not found: %s", name);
    return out != nullptr;
}

uint8_t* FieldStateHook(void* field, uint64_t id, uint32_t create)
{
    uint8_t* state = g_originalFieldState(field, id, create);
    greeneye::Lease lease; // an older generation only calls on
    if (lease && g_drawOwner && id == g_textFieldId && state) {
        g_editState = state;
        g_editOwner = g_drawOwner;
    }
    return state;
}

// Under the Greeneye Loader (at start; a reload may not add hooks) the text dialog's own calls
// to FieldState are redirected and FieldState's code stays as it is: XHL's mod loader looks it
// up by its bytes ("textFieldState"). Find redirects the same calls; the loader chains the two.
// Standalone: hooked late, on the first draw, so a mod that hooks FieldState while the game
// starts (Find) is already there: its jump is chained instead of overwritten.
// FieldState starts "push rbx; sub rsp, 30h; mov rcx, [rcx+8]; lea r9, [rip+x]" (17 bytes); the
// trampoline runs the first three and loads r9 with the absolute address.
void HookFieldState()
{
    static bool tried = false;
    if (tried || !g_fieldStateAt)
        return;
    tried = true;
    uint8_t* start = g_fieldStateAt;
    // Only the text dialog's own calls: XHL also checks that the text widget's call still
    // leads to FieldState.
    uint8_t* all[64];
    uint8_t* calls[64];
    int found = CallsTo(start, all, 64), n = 0, redirected = 0;
    for (int i = 0; i < found; ++i)
        if (g_dialog && FunctionStart(all[i]) == reinterpret_cast<uint8_t*>(g_dialog))
            calls[n++] = all[i];
    const auto readCode = [](const void* p, void* out, size_t size) {
        if (const GreeneyeHost* host = greeneye::Host())
            host->read(p, out, size);
        else
            memcpy(out, p, size);
    };
    if (!fieldid::OfCalls(all, found, readCode, g_textFieldId))
        Log("window: the text field id was not found: the keyboard may stay taken after the radius field");
    if (greeneye::Host()) {
        for (int i = 0; i < n; ++i) {
            void* previous = RedirectCall(calls[i], reinterpret_cast<void*>(&FieldStateHook));
            if (previous && !g_originalFieldState)
                g_originalFieldState = reinterpret_cast<FieldStateFn>(previous);
            redirected += previous != nullptr;
        }
        Log("window: %d of the dialog's %d text field state calls redirected (%d in all)", redirected, n, found);
        return;
    }
    uint8_t original[17];
    if (const GreeneyeHost* host = greeneye::Host())
        host->read(start, original, sizeof(original)); // the bytes before any hook
    else
        memcpy(original, start, sizeof(original));
    if (!greeneye::Host() && IsHookPatch(start)) {
        g_originalFieldState = reinterpret_cast<FieldStateFn>(
            InstallHookChained(start, reinterpret_cast<void*>(&FieldStateHook), 17));
    } else {
        int32_t disp;
        memcpy(&disp, original + 13, 4);
        uint8_t* target = start + 17 + disp;
        uint8_t prologue[10 + 10];
        memcpy(prologue, original, 10);
        prologue[10] = 0x49; // mov r9, imm64
        prologue[11] = 0xB9;
        memcpy(prologue + 12, &target, 8);
        g_originalFieldState = reinterpret_cast<FieldStateFn>(
            InstallHook(start, reinterpret_cast<void*>(&FieldStateHook), 17, prologue, sizeof(prologue)));
    }
    Log(g_originalFieldState ? "window: text field state hooked" : "window: text field state hook failed");
}

void InitButton(uint8_t* b, const Text& label)
{
    memset(b, 0, 0x100);
    *reinterpret_cast<uint32_t*>(b + 0x04) = 0x10202;
    *reinterpret_cast<uint16_t*>(b + 0x08) = 0x100;
    *reinterpret_cast<uint32_t*>(b + 0x10) = 3;
    *reinterpret_cast<float*>(b + 0x4c) = 10.0f;
    *reinterpret_cast<float*>(b + 0x50) = 5.0f;
    *reinterpret_cast<float*>(b + 0x54) = 1.0f;
    b[0x58] = 1;
    memcpy(b + 0x78, &label, sizeof(label));
}

struct TextSlice {
    char* ptr;
    size_t len;
    size_t cap;
    void* grow;
    void* growContext;
};

} // namespace

struct Dialog {
    alignas(16) uint8_t desc[0x400];
    alignas(16) uint8_t buttons[kMaxButtons][0x100];
    uint8_t* buttonPtrs[kMaxButtons];
    std::string labelStore[kMaxButtons];
    Text labels[kMaxButtons];
    int buttonCount = 0;
    TextSlice text;
    char buffer[64];
    std::string titleStore;
    Text title;
    std::string startStore;
    Text start;
    std::string lineStore[8];
    Text lines[8];
};

Text MakeText(const char* utf8)
{
    Text t{utf8, strlen(utf8), 0xcbf29ce484222325ull};
    for (size_t i = 0; i < t.len; ++i)
        t.hash = (t.hash ^ static_cast<uint8_t>(utf8[i])) * 0x100000001b3ull;
    return t;
}

bool Init()
{
    bool ok = true;
    g_root = reinterpret_cast<void**>(ResolveRipConsensus("48 8B 05 ?? ?? ?? ?? 48 8B 88 D0 00 00 00", 3, 7));
    if (!g_root) {
        Log("signature not found: G");
        ok = false;
    }
    // TextDialog by the code after its prologue, its start from the exe's function table (2026-12-01 patch).
    if (uint8_t* body = FindUnique("48 81 EC ?? ?? 00 00 48 89 ?? 18 48 8D 51 20"))
        g_dialog = reinterpret_cast<decltype(g_dialog)>(FunctionStart(body));
    if (!g_dialog)
        Log("signature not found: TextDialog");
    ok &= g_dialog != nullptr;
    ok &= Find(g_dialogInit, "DialogInit", "48 83 EC 28 0F 10 0D ?? ?? ?? ?? 48 C7 41 30 0A 00 00 00");
    // Optional: without these, closing only clears the shared text-input flag.
    g_fieldStateAt = FindUnique("40 53 48 83 EC 30 48 8B 49 08 4C 8D 0D ?? ?? ?? ?? 44 89 44 24 20 41 B8 90 19 00 00");
    if (!g_fieldStateAt) {
        // Already hooked by another mod (Find): its 17-byte patch, then the original code.
        g_fieldStateAt = FindUnique("48 B8 ?? ?? ?? ?? ?? ?? ?? ?? FF E0 90 90 90 90 90 44 89 44 24 20 41 B8 90 19 00 00");
    }
    g_closeKeyboard = reinterpret_cast<CloseKeyboardFn>(FindUnique("48 89 5C 24 08 48 89 74 24 18 89 54 24 10 57 48 83 EC 50 0F 10 05 ?? ?? ?? ?? 8B C2 C7 44 24 20 27 00 00 00 83 E0 0F"));
    if (!g_fieldStateAt || !g_closeKeyboard)
        Log("signatures: text field state %p, close keyboard %p - closing only clears the input flag",
            g_fieldStateAt, reinterpret_cast<void*>(g_closeKeyboard));
    if (greeneye::Host())
        HookFieldState();
    return ok;
}

void* G()
{
    return g_root ? *g_root : nullptr;
}

void* Client()
{
    auto* g = g_root ? static_cast<uint8_t*>(*g_root) : nullptr;
    if (!g)
        return nullptr;
    auto** uiRoot = *reinterpret_cast<uint8_t***>(g + 0xd0);
    if (!uiRoot || !*uiRoot)
        return nullptr;
    return *reinterpret_cast<void**>(*uiRoot + 0x38);
}

uint8_t* Assets()
{
    auto* g = g_root ? static_cast<uint8_t*>(*g_root) : nullptr;
    return g ? *reinterpret_cast<uint8_t**>(g + 200) : nullptr;
}

Dialog* NewDialog(const char* title, int buttons)
{
    auto* d = new Dialog{};
    d->titleStore = title;
    d->title = MakeText(d->titleStore.c_str());
    g_dialogInit(d->desc);
    memcpy(d->desc + 0xa0, &d->title, sizeof(Text));
    *reinterpret_cast<float*>(d->desc + 0x164) = 1150.0f; // room for five buttons
    d->text = {d->buffer, 0, sizeof(d->buffer), nullptr, nullptr};
    *reinterpret_cast<TextSlice**>(d->desc + 0x18) = &d->text;
    d->buttonCount = buttons < kMaxButtons ? buttons : kMaxButtons;
    for (int i = 0; i < d->buttonCount; ++i) {
        SetButton(d, i, "");
        d->buttonPtrs[i] = d->buttons[i];
    }
    // The dialog's own button list has room for two; it is pointed at ours instead, which
    // never needs to grow (count == capacity).
    *reinterpret_cast<uint8_t***>(d->desc + 0x20) = d->buttonPtrs;
    *reinterpret_cast<uint64_t*>(d->desc + 0x28) = d->buttonCount;
    *reinterpret_cast<uint64_t*>(d->desc + 0x30) = d->buttonCount;
    return d;
}

void SetButton(Dialog* d, int index, const std::string& label)
{
    if (index < 0 || index >= d->buttonCount)
        return;
    uint8_t clicked = d->buttons[index][7];
    d->labelStore[index] = label;
    d->labels[index] = MakeText(d->labelStore[index].c_str());
    if (!d->buttons[index][4]) {
        InitButton(d->buttons[index], d->labels[index]);
    } else {
        memcpy(d->buttons[index] + 0x78, &d->labels[index], sizeof(Text));
        d->buttons[index][7] = clicked;
    }
}

int DrawDialog(Dialog* d)
{
    auto root = static_cast<uint8_t*>(G());
    auto owner = root ? *reinterpret_cast<uint8_t**>(root + 0xd0) : nullptr;
    const bool typing = al_layout::A.typing; // the UI's "a text field has the keyboard" is known
    const bool wasEditing = typing && owner && owner[al_layout::A.textInput];
    HookFieldState();
    g_drawOwner = owner;
    int r = g_dialog(d->desc);
    g_drawOwner = nullptr;
    // Claim only a text-input flag activated by our own dialog.
    if (typing && owner && !wasEditing && owner[al_layout::A.textInput]) g_textInputOwner = owner;
    int pressed = -1;
    for (int i = 0; i < d->buttonCount && pressed < 0; ++i)
        if (d->buttons[i][7])
            pressed = i;
    for (int i = 0; i < d->buttonCount; ++i)
        d->buttons[i][7] = 0;
    if (pressed < 0 && r == 1)
        pressed = d->buttonCount - 1; // Escape: the cancel button
    if (pressed < 0 && r == 2)
        pressed = d->buttonCount - 2; // Enter in the field: the button before cancel
    return pressed;
}

void ReleaseDialogInput()
{
    __try {
        auto root = static_cast<uint8_t*>(G());
        auto owner = root ? *reinterpret_cast<uint8_t**>(root + 0xd0) : nullptr;
        if (g_editState && owner && owner == g_editOwner && *reinterpret_cast<void**>(owner) &&
            g_editState[0x1988]) {
            if (g_editState[0x1989] && g_closeKeyboard) {
                g_closeKeyboard(*reinterpret_cast<void**>(g_editState),
                    *reinterpret_cast<uint32_t*>(g_editState + 8));
                g_editState[0x1989] = 0;
            }
            g_editState[0x1988] = 0;
            Log("window: ended the text field's edit");
        }
        if (owner && owner == g_textInputOwner && *reinterpret_cast<void**>(owner)) {
            Log("window: releasing owned text input (flag %u)", owner[al_layout::A.textInput]);
            owner[al_layout::A.textInput] = 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("window: text cleanup unavailable"); }
    g_textInputOwner = nullptr;
    g_editState = nullptr;
    g_editOwner = nullptr;
}

std::string DialogText(Dialog* d)
{
    size_t n = d->text.len < sizeof(d->buffer) ? d->text.len : sizeof(d->buffer) - 1;
    return std::string(d->text.ptr ? d->text.ptr : "", d->text.ptr ? n : 0);
}

void SetDialogText(Dialog* d, const std::string& text)
{
    size_t n = text.size() < sizeof(d->buffer) - 1 ? text.size() : sizeof(d->buffer) - 1;
    memcpy(d->buffer, text.data(), n);
    d->buffer[n] = 0;
    d->text.ptr = d->buffer;
    d->text.len = n;
    // The dialog also keeps a starting text (+0xb8) that it copies into the field when it
    // (re)opens; keep it the same, or the field is emptied again.
    d->startStore.assign(d->buffer, n);
    d->start = MakeText(d->startStore.c_str());
    memcpy(d->desc + 0xb8, &d->start, sizeof(Text));
}

void SetDialogLines(Dialog* d, const std::vector<std::string>& lines)
{
    size_t n = lines.size() < 8 ? lines.size() : 8;
    for (size_t i = 0; i < n; ++i) {
        d->lineStore[i] = lines[i];
        d->lines[i] = MakeText(d->lineStore[i].c_str());
    }
    *reinterpret_cast<Text**>(d->desc + 0xd0) = d->lines;
    *reinterpret_cast<uint64_t*>(d->desc + 0xd8) = n;
    *reinterpret_cast<uint64_t*>(d->desc + 0xe0) = 8;
}

} // namespace ui
