#pragma once
#include <cstdint>

// Finds a unique byte pattern ("48 8B ?? 05", ?? = any byte) in the game's .text section.
// Returns nullptr if the pattern is missing or occurs more than once. A function another mod
// hooked first is still found, by the bytes behind its jump.
uint8_t* FindUnique(const char* pattern, void* module = nullptr);

// Finds every match of pattern (as FindUnique) and resolves the rip-relative operand whose
// 32-bit displacement starts dispOffset bytes into the match, the instruction ending at
// insEnd. Returns the target only if all matches agree on it.
uint8_t* ResolveRipConsensus(const char* pattern, int dispOffset, int insEnd);

// Resolves the target of a rip-relative "lea r64, [rip+disp32]" (7 bytes, 48/4C 8D) at addr.
uint8_t* ResolveLea(uint8_t* addr);

// Redirects the function at target to detour by overwriting its first length bytes (at least
// 12) with "mov rax, imm64; jmp rax" plus padding. Those bytes must be whole,
// position-independent instructions. Returns a callable trampoline for the original
// function, or nullptr on failure. If another mod already hooked target (IsHookPatch), its
// jump is pointed at detour instead and its previous destination returned
// (common/jumppatch.h); both overloads do this.
void* InstallHook(uint8_t* target, void* detour, size_t length = 12);

// As above, for a prologue that cannot be copied as is (e.g. a rip-relative load): the
// trampoline runs prologue (prologueLength bytes, equivalent to the first length bytes of
// target) and then continues at target + length.
void* InstallHook(uint8_t* target, void* detour, size_t length, const uint8_t* prologue, size_t prologueLength);

// True if target starts with a "mov rax, imm64; jmp rax" patch (another mod's hook).
bool IsAbsJumpPatch(const uint8_t* target);

// True if target starts with any hook jump another mod is known to write: the above, or
// safetyhook's "jmp rel32" / "jmp [rip+disp32]" (Creative Mode).
bool IsHookPatch(const uint8_t* target);

// Under the Greeneye Loader: the "call rel32" at call goes to detour instead; returns what it
// called before (the game's function, or another mod's stub for the same call). The called
// function's own code is left as it is, for mods that look it up by its bytes (XHL).
void* RedirectCall(uint8_t* call, void* detour);

// The start of the function whose code includes code (any of its chunks), or null.
uint8_t* FunctionStart(const uint8_t* code);

// Every "call rel32" in the game's .text that calls target, as the code was before any of the
// loader's hooks. Returns how many were written.
int CallsTo(const uint8_t* target, uint8_t** out, int max);

// Same as InstallHook, which now chains onto another mod's hook by itself.
void* InstallHookChained(uint8_t* target, void* detour, size_t length = 12);

// Hooks ItemInfoLookup, whose first bytes hold a short jump (from Quick Deposit); chains onto another mod's hook.
void* InstallItemLookupHook(uint8_t* fn, void* detour);
