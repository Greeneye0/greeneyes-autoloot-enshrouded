// Host side of the chat: a "/loot ..." line a player sends is answered in its place, so the
// command itself never reaches the other players. The answer goes out as a hidden line (type
// 255, never drawn) still stamped with the sender's handle: only the sender's Auto Loot takes it
// (window.cpp), so other players don't see someone else's settings changes. A player's game also
// sends "/loot pause on|off" as a hidden line while a game screen is open, and the item window its questions
// ("/loot list", "/loot set ...", "/loot count ...", "/loot full"); they are taken here, a long list answered in several lines.
#include <windows.h>
#include <cstring>
#include <string>
#include <vector>
#include "arealoot.h"
#include "layout_table.h"
#include "log.h"
#include "scan.h"

namespace chat {
namespace {

// 140e546e0 (game) / 14090b330 (server) ChatAppend(result, store, type, {text, length}, a, b,
// handle, sender id, time): adds one line to a chat store. The host's receive path calls it for
// every line a player sends.
using ChatAppendFn = uint8_t* (*)(uint8_t* result, void* store, uint8_t type, uint64_t* text, uint32_t a,
                                  uint32_t b, uint32_t c, uint64_t d, uint64_t* time);

ChatAppendFn g_originalAppend = nullptr;
void* (*g_gameClient)() = nullptr; // in the game: lines in its own chat log are not the host's
constexpr uint8_t kTypePlayerText = 0; // measured: a typed message arrives as type 0
constexpr uint8_t kTypeHidden = 255;   // relayed by every server, drawn by no chat window

bool HostCommand(uint8_t* result, void* store, uint8_t type, uint64_t* text, uint32_t a, uint32_t b, uint32_t c,
                 uint64_t d, uint64_t* time)
{
    if (!text || !text[0] || text[1] < 5)
        return false;
    std::vector<std::string> answers;
    const char* line = reinterpret_cast<const char*>(text[0]);
    const size_t length = static_cast<size_t>(text[1]);
    if (type == kTypeHidden) { // the window's: a pause (no answer) or the player's item list
        if (!arealoot::HandleHidden(line, length, d, answers))
            return false;
    } else if (type != kTypePlayerText || !arealoot::HandleChat(line, length, d, answers)) {
        return false;
    }
    memset(result, 0, 8); // "ok", as the append would answer
    for (const std::string& answer : answers) {
        uint64_t str[2] = {reinterpret_cast<uint64_t>(answer.c_str()), answer.size()};
        g_originalAppend(result, store, kTypeHidden, str, a, b, c, d, time);
    }
    return true;
}

bool SafeHostCommand(uint8_t* result, void* store, uint8_t type, uint64_t* text, uint32_t a, uint32_t b,
                     uint32_t c, uint64_t d, uint64_t* time)
{
    __try {
        return HostCommand(result, store, type, text, a, b, c, d, time);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool OwnChat(void* store)
{
    bool own = false;
    if (g_gameClient && !al_layout::A.ask) return true; // the two can't be told apart: no commands by chat then
    if (g_gameClient) {
        __try {
            void* cl = g_gameClient();
            own = cl && store == *reinterpret_cast<void**>(static_cast<uint8_t*>(cl) + al_layout::A.clientChat);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    return own;
}

uint8_t* ChatAppendHook(uint8_t* result, void* store, uint8_t type, uint64_t* text, uint32_t a, uint32_t b,
                        uint32_t c, uint64_t d, uint64_t* time)
{
    greeneye::Lease lease; // an older generation only calls on
    if (lease && !OwnChat(store) && SafeHostCommand(result, store, type, text, a, b, c, d, time))
        return result;
    return g_originalAppend(result, store, type, text, a, b, c, d, time);
}

} // namespace

void SetGameClient(void* (*get)())
{
    g_gameClient = get;
}

bool InGame() { return g_gameClient != nullptr; }

// As the host's own "has left" line: no answer of a function, no time.
bool Tell(uint8_t* server, uint32_t handle, uint64_t account, const char* text, size_t length)
{
    if (!g_originalAppend || !al_layout::A.tell || !server || !handle) return false;
    __try {
        void* store = *reinterpret_cast<void**>(server + al_layout::A.chatStore);
        if (!store) return false;
        uint8_t result[16] = {};
        uint64_t line[2] = {reinterpret_cast<uint64_t>(text), length}, time[2] = {};
        g_originalAppend(result, store, kTypeHidden, line, 0, 0, handle, account, time);
        return result[0] == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Init()
{
    // The function by its first bytes, or (patched by Quick Deposit) by the bytes after them.
    uint8_t* fn = FindUnique("40 55 56 41 54 41 55 41 57 48 83 EC 30 49 8B 41 08 33 ED");
    if (!fn) {
        uint8_t* tail = FindUnique("49 8B 41 08 33 ED 4D 8B F9 45 0F B6 E0 48 8B F2");
        if (tail && IsHookPatch(tail - 13))
            fn = tail - 13;
    }
    if (!fn) {
        Log("signature not found: ChatAppend");
        return false;
    }
    g_originalAppend = static_cast<ChatAppendFn>(InstallHookChained(fn, reinterpret_cast<void*>(&ChatAppendHook), 13));
    return g_originalAppend != nullptr;
}

} // namespace chat
