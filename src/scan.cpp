#include <windows.h>
#include <cstring>
#include <vector>
#include "log.h"
#include "scan.h"
#include "jumppatch.h"
#include "greeneye.h"

static bool TextSection(void* module, uint8_t*& start, size_t& size)
{
    auto base = static_cast<uint8_t*>(module ? module : GetModuleHandleW(nullptr));
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (memcmp(sec->Name, ".text", 5) == 0) {
            start = base + sec->VirtualAddress;
            size = sec->Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

static std::vector<int> ParsePattern(const char* pattern)
{
    std::vector<int> bytes; // -1 = wildcard
    for (const char* p = pattern; *p;) {
        if (*p == ' ') { ++p; continue; }
        if (p[0] == '?') { bytes.push_back(-1); p += (p[1] == '?') ? 2 : 1; continue; }
        bytes.push_back(static_cast<int>(strtoul(p, nullptr, 16)));
        p += 2;
    }
    return bytes;
}

// Calls onMatch for every match; stops early when it returns false.
template <class F> static bool ForEachMatch(const char* pattern, void* module, F onMatch)
{
    std::vector<int> bytes = ParsePattern(pattern);
    uint8_t* text;
    size_t size;
    if (bytes.empty() || bytes[0] < 0 || !TextSection(module, text, size))
        return false;
    const uint8_t first = static_cast<uint8_t>(bytes[0]);
    const size_t n = bytes.size();
    for (uint8_t* p = text; p + n <= text + size; ++p) {
        p = static_cast<uint8_t*>(memchr(p, first, (text + size) - p - n + 1));
        if (!p)
            break;
        size_t i = 1;
        while (i < n && (bytes[i] < 0 || p[i] == bytes[i]))
            ++i;
        if (i == n && !onMatch(p))
            return true;
    }
    return true;
}

// A function whose first instructions another mod's hook replaced (see jumppatch.h).
static uint8_t* FindBehindHook(const char* pattern, void* module)
{
    std::vector<int> bytes = ParsePattern(pattern);
    uint8_t* text;
    size_t size;
    if (bytes.empty() || !TextSection(module, text, size))
        return nullptr;
    return jumppatch::FindBehindHook(text, size, bytes.data(), bytes.size());
}

uint8_t* FindUnique(const char* pattern, void* module)
{
    // Under the Greeneye Loader: the code as it was before the loader's hooks, so a reloaded
    // Auto Loot finds the functions it hooked the first time.
    if (const GreeneyeHost* host = greeneye::Host(); host && !module)
        return host->find(pattern, nullptr);
    uint8_t* found = nullptr;
    bool unique = true;
    ForEachMatch(pattern, module, [&](uint8_t* p) {
        if (found) {
            unique = false;
            return false;
        }
        found = p;
        return true;
    });
    if (!found)
        found = FindBehindHook(pattern, module);
    return unique ? found : nullptr;
}

uint8_t* ResolveRipConsensus(const char* pattern, int dispOffset, int insEnd)
{
    uint8_t* target = nullptr;
    bool agree = true;
    ForEachMatch(pattern, nullptr, [&](uint8_t* p) {
        int32_t disp;
        memcpy(&disp, p + dispOffset, 4);
        uint8_t* t = p + insEnd + disp;
        if (target && t != target) {
            agree = false;
            return false;
        }
        target = t;
        return true;
    });
    return agree ? target : nullptr;
}

uint8_t* ResolveLea(uint8_t* addr)
{
    if ((addr[0] != 0x48 && addr[0] != 0x4C) || addr[1] != 0x8D || (addr[2] & 0xC7) != 0x05)
        return nullptr;
    int32_t disp;
    memcpy(&disp, addr + 3, 4);
    return addr + 7 + disp;
}

static void WriteAbsJump(uint8_t* at, const void* to)
{
    at[0] = 0x48; at[1] = 0xB8; // mov rax, imm64
    memcpy(at + 2, &to, 8);
    at[10] = 0xFF; at[11] = 0xE0; // jmp rax
}

// Jump that leaves every register alone (14 bytes), for the trampoline's way back: the copied
// prologue may already have set rax (e.g. "mov rax, rsp" before "lea rbp, [rax-x]").
static void WriteAbsJumpNoRegs(uint8_t* at, const void* to)
{
    at[0] = 0xFF; at[1] = 0x25; // jmp qword ptr [rip+0]
    memset(at + 2, 0, 4);
    memcpy(at + 6, &to, 8);
}

void* InstallHook(uint8_t* target, void* detour, size_t length)
{
    return InstallHook(target, detour, length, target, length);
}

void* InstallHook(uint8_t* target, void* detour, size_t length, const uint8_t* prologue, size_t prologueLength)
{
    // Under the Greeneye Loader (API 2) the loader owns the hook (hot reload); it copies the
    // original bytes itself unless we pass a relocated prologue.
    if (const GreeneyeHost* host = greeneye::Host())
        return host->hook(target, detour, length, prologue == target ? nullptr : prologue,
                          prologue == target ? 0 : prologueLength);
    // Another mod's jump is already here (its prologue is gone): point it at detour and call on
    // through that mod.
    if (IsHookPatch(target))
        return jumppatch::Chain(target, detour);
    if (length < 12 || length > 32 || prologueLength > 48)
        return nullptr;
    auto tramp = static_cast<uint8_t*>(VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!tramp)
        return nullptr;
    memcpy(tramp, prologue, prologueLength);
    WriteAbsJumpNoRegs(tramp + prologueLength, target + length);

    DWORD old;
    if (!VirtualProtect(target, length, PAGE_EXECUTE_READWRITE, &old))
        return nullptr;
    WriteAbsJump(target, detour);
    memset(target + 12, 0x90, length - 12); // nop out the rest of the overwritten instructions
    VirtualProtect(target, length, old, &old);
    FlushInstructionCache(GetCurrentProcess(), target, length);
    return tramp;
}

bool IsAbsJumpPatch(const uint8_t* target)
{
    return jumppatch::KindOf(target) == jumppatch::MovRax;
}

bool IsHookPatch(const uint8_t* target)
{
    return jumppatch::KindOf(target) != jumppatch::None;
}

void* RedirectCall(uint8_t* call, void* detour)
{
    if (const GreeneyeHost* host = greeneye::Host())
        return host->redirectCall(call, detour);
    return jumppatch::RedirectCall(call, detour);
}

// The start of the function that contains code (one of its chunks), from the exe's unwind
// table: chained chunks lead back to the function's first chunk.
uint8_t* FunctionStart(const uint8_t* code)
{
    DWORD64 image = 0;
    const RUNTIME_FUNCTION* fn = RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(code), &image, nullptr);
    for (int guard = 0; fn && guard < 16; ++guard) {
        auto* unwind = reinterpret_cast<const uint8_t*>(image + fn->UnwindInfoAddress);
        if (!(unwind[0] >> 3 & 0x4)) // UNW_FLAG_CHAININFO
            return reinterpret_cast<uint8_t*>(image + fn->BeginAddress);
        uint8_t codes = unwind[2];
        size_t at = 4 + ((codes + 1) & ~1u) * 2; // the chained RUNTIME_FUNCTION after the codes
        fn = reinterpret_cast<const RUNTIME_FUNCTION*>(unwind + at);
    }
    return nullptr;
}

int CallsTo(const uint8_t* target, uint8_t** out, int max)
{
    uint8_t* text;
    size_t size;
    if (!TextSection(nullptr, text, size) || size < 5)
        return 0;
    std::vector<uint8_t> code(size);
    if (const GreeneyeHost* host = greeneye::Host())
        host->read(text, code.data(), size); // as it was before the loader's hooks
    else
        memcpy(code.data(), text, size);
    int n = 0;
    for (size_t i = 0; i + 5 <= size && n < max; ++i) {
        if (code[i] != 0xE8)
            continue;
        int32_t d;
        memcpy(&d, &code[i + 1], 4);
        if (text + i + 5 + d == target)
            out[n++] = text + i;
    }
    return n;
}

void* InstallHookChained(uint8_t* target, void* detour, size_t length)
{
    return InstallHook(target, detour, length);
}

// ItemInfoLookup starts with "mov [rsp+8], ecx; sub rsp, 28h; test ecx, ecx; jz short X": the
// short jump is relocated by hand into the trampoline.
void* InstallItemLookupHook(uint8_t* fn, void* detour)
{
    static const uint8_t prologue[] = {0x89, 0x4C, 0x24, 0x08, 0x48, 0x83, 0xEC, 0x28, 0x85, 0xC9, 0x74};
    if (const GreeneyeHost* host = greeneye::Host()) {
        // The loader appends "jump back to fn + 12" after this code: the first 10 bytes, then
        // "jnz" over a jump to the jz target (taken when ecx was 0) to that jump back.
        uint8_t original[12];
        host->read(fn, original, sizeof(original));
        // Another mod may have hooked this function first: Kiln's ItemRegistryFind IS
        // ItemInfoLookup, and host->read shows that mod's jump, not the prologue (the
        // loader only reverts its own hooks). FindUnique already identified the function,
        // behind the jump if needed, and host->hook chains onto a recognized jump — so a
        // hook patch here is a chain, not a failure. The jz displacement is read from
        // behind the jump when visible; the trampoline code below is unused when the
        // loader chains, so a covered displacement (0) is harmless there.
        int8_t jzDisp = 0;
        if (memcmp(original, prologue, sizeof(prologue)) == 0) {
            jzDisp = static_cast<int8_t>(original[11]);
        } else if (jumppatch::Kind kind = jumppatch::KindOf(original); kind != jumppatch::None) {
            size_t i = jumppatch::Length(kind);
            while (i < sizeof(prologue) && (original[i] == 0xCC || original[i] == 0x90))
                ++i; // the hook's padding after its jump
            for (; i < sizeof(prologue); ++i)
                if (original[i] != prologue[i])
                    return nullptr;
            if (i <= 11)
                jzDisp = static_cast<int8_t>(original[11]);
            Log("ItemInfoLookup already hooked by another mod; chaining onto its jump");
        } else {
            return nullptr;
        }
        uint8_t* jzTarget = fn + 12 + jzDisp;
        uint8_t code[26];
        memcpy(code, original, 10);
        code[10] = 0x75; // jnz +14 -> the loader's jump back
        code[11] = 0x0E;
        code[12] = 0xFF; // jmp [rip+0]; jzTarget
        code[13] = 0x25;
        memset(code + 14, 0, 4);
        memcpy(code + 18, &jzTarget, 8);
        return host->hook(fn, detour, 12, code, sizeof(code));
    }
    if (IsHookPatch(fn))
        return jumppatch::Chain(fn, detour);
    if (memcmp(fn, prologue, sizeof(prologue)) != 0)
        return nullptr;
    uint8_t* jzTarget = fn + 12 + static_cast<int8_t>(fn[11]);
    auto* t = static_cast<uint8_t*>(VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!t)
        return nullptr;
    memcpy(t, fn, 10);     // up to and including test ecx, ecx
    t[10] = 0x74;          // jz +12 -> second stub
    t[11] = 0x0C;
    auto absJump = [](uint8_t* at, const void* to) {
        at[0] = 0x48; at[1] = 0xB8;
        memcpy(at + 2, &to, 8);
        at[10] = 0xFF; at[11] = 0xE0;
    };
    absJump(t + 12, fn + 12);  // fall through: rest of the original
    absJump(t + 24, jzTarget); // taken branch
    FlushInstructionCache(GetCurrentProcess(), t, 64);

    DWORD old;
    if (!VirtualProtect(fn, 12, PAGE_EXECUTE_READWRITE, &old))
        return nullptr;
    absJump(fn, detour);
    VirtualProtect(fn, 12, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, 12);
    return t;
}
