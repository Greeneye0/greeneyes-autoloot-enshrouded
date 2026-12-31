// The Auto Loot window, in a player's game: the game's own dialog, opened with a hotkey
// (Shift+L by default), showing the server's auto loot settings. It changes them by sending
// the same /loot chat lines a player could type, so the server decides who may change what.
//
// 140852760 UiDispatch(client, cmd), command 0x74 "send chat": +1 type (0 = typed text),
//   +2 text (up to 0x400 bytes), +0x402 u16 length, +0x404/+0x408 two u32 (0 for typed text).
//   It queues the line in the chat store (client + 0xf8) for the server (140e99f70).
// 140e572a0 ChatAppend(result, store, type, {text, length}, a, b, handle, sender, time): every
//   chat line shown; the server's answers ("[Auto Loot] ...") are read here.
// 140c4fc40 doPlayStateUi(self): the in-game UI, once per frame; the dialog is drawn there.
// Quick Deposit (UiDispatch, ChatAppend) and Find (doPlayStateUi) may have hooked these already,
// so each is found by its first bytes or, when patched, by the bytes after the patch.
#include "input_binds.h"
#include "window_chain.h"
#include "frame.h"
#include "kiln_controls.h"
#include "kiln_items.h"
#include "ui_commands.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <mutex>
#include <thread>
#include <string>
#include <vector>
#include "greeneye.h"
#include "log.h"
#include "scan.h"
#include "ui.h"
#include "window.h"
#include "arealoot.h"
#include "filters.h"
#include "gametext.h"
#include "itemdb.h"
#include "lang.h"
#include "layout_table.h"
#include "marks.h"
#include "picker.h"
#include "panel.h"
#include "salvage_rule.h"
#include "why.h"
#include "keep_marks.h"
#include "why_rule.h"
#ifdef AL_DEV
#include "ecsnames.h"
#endif

namespace window {
namespace {

using PlayStateFn = void (*)(void* self);
using CommandLoopFn = void (*)(void* app);
using UiDispatchFn = void (*)(void* client, uint8_t* cmd);
using ChatAppendFn = uint8_t* (*)(uint8_t* result, void* store, uint8_t type, uint64_t* text, uint32_t a,
                                  uint32_t b, uint32_t c, uint64_t d, uint64_t* time);

PlayStateFn g_originalPlayState = nullptr;
CommandLoopFn g_originalLoop = nullptr;
std::atomic<void*> g_app{nullptr};
UiDispatchFn g_dispatch = nullptr;
ChatAppendFn g_originalAppend = nullptr;

// What the game calls these is in layout_table.cpp (Client): the commands' numbers, the screens' and where they are kept.
// The in-game UI has the mouse on any screen but the playing one, so the window opens over another when it is opened while
// playing: the panel over the feeding station's, which draws nothing without a station and keeps the camera as in play, the
// old dialog over the inventory.
using al_layout::A;
constexpr size_t kChatCmdSize = 0x410; // number, type, the text (0x400 at most: layout_table.cpp), its length

// The client the UI dispatcher belongs to: *(*(app + A.appUi) + A.gameClient) (as Quick Deposit finds
// it). The UI root's client (ui::Client) is another object: commands sent to it never leave.

void* GameClient()
{
    auto* app = static_cast<uint8_t*>(g_app.load());
    if (!app || !A.window)
        return nullptr;
    auto* uiState = *reinterpret_cast<uint8_t**>(app + A.appUi);
    return uiState ? *reinterpret_cast<void**>(uiState + A.gameClient) : nullptr;
}

// The voxel world the ring's ground rays go through: the ECS world's singleton ecs::VoxelGrid, by its name. (It was read at
// a fixed place in the ECS world, which the game's updates moved: since 2026-12-01 the ring lay flat.) The object follows
// the name's hash, and has the realms with their count behind them.
void* TerrainWorld()
{
    if (!A.ring) return nullptr;
    static uint8_t *lastTable = nullptr, *lastEntry = nullptr;
    __try {
        auto* client = static_cast<uint8_t*>(GameClient());
        auto* world = client ? *reinterpret_cast<uint8_t**>(client + A.clientWorld) : nullptr;
        auto* ecs = world ? *reinterpret_cast<uint8_t**>(world + 8) : nullptr;
        auto* table = ecs ? *reinterpret_cast<uint8_t**>(ecs + A.singletons) : nullptr;
        if (!table) return nullptr;
        const uint64_t n = *reinterpret_cast<uint64_t*>(ecs + A.singletons + 8);
        constexpr uint32_t kVoxelGrid = 0xd7497a02; // FNV-1a "ecs::VoxelGrid"
        auto is = [](uint8_t* entry) { return *reinterpret_cast<uint32_t*>(entry + A.singletonHash) == kVoxelGrid; };
        if (table != lastTable || !lastEntry || !is(lastEntry)) {
            lastTable = table, lastEntry = nullptr;
            for (uint64_t i = 0; i < n && n <= 4096 && !lastEntry; ++i)
                if (is(table + i * A.singletonSize)) lastEntry = table + i * A.singletonSize;
        }
        auto* terrain = lastEntry ? *reinterpret_cast<uint8_t**>(lastEntry + A.singletonHash + 8) : nullptr;
        if (!terrain || !*reinterpret_cast<void**>(terrain + A.realms)) return nullptr;
        const uint64_t count = *reinterpret_cast<uint64_t*>(terrain + A.realms + 8);
        return count > 0 && count <= 256 ? terrain : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}

constexpr ULONGLONG kAnswerWaitMs = 4000; // no answer by then: the server has no Auto Loot (or no chat)
constexpr ULONGLONG kHideAnswersMs = 4000;

namespace inp = greeneye::input;
struct Keys {
    inp::Binding open, close, up, down, left, right, toggle;
    inp::Binding quick;                       // auto loot on or off for this player, while playing
    inp::Binding mark;                        // the item pointed at in the backpack: left, or taken again (marks.h)
    inp::Binding previous, next, view;        // the item page
} g_keys, g_fileKeys; // g_fileKeys: as in the ini, before Kiln's own keys
inp::SharedBinding g_openPad, g_quickPad, g_markPad;
std::atomic<ULONGLONG> g_padPlayUntil{0};  // the chord can open the window (the play screen)
std::atomic<ULONGLONG> g_padMarkUntil{0};  // the chord can mark an item (the backpack, a chest)
std::atomic<ULONGLONG> g_padPanelUntil{0}; // the panel has the pad: the game sees it idle
inp::PadPresses g_padNav;

// This player's settings, as the server last said they are.
struct Status {
    bool known = false;
    bool enabled = true;
    float radius = 5.0f;
    bool items = true;
    bool corpses = true;
    bool harvestables = false;
    bool mine = true;       // this player's own switch
    bool oldSettings = false; // an Auto Loot before 1.2.0 on the server: only its admins may change what is not "mine"
    bool bosses = true, bases = true;
    bool similar = false, similarKnown = false; // with bases off: what is like a plant harvested there by hand is harvested too
    bool chests = false, chestsKnown = false; // chestsKnown: the server can open world chests
    bool smash = false, smashKnown = false;   // likewise breaking barrels, crates and furniture
    bool halls = true, hallsKnown = false;    // of the chests, those in the Hollow Halls too (1.4.0 on)
    bool sight = false, sightKnown = false;   // of the chests, only those in sight (1.5.2 on)
    int tell = -1;                            // filters::Tell; -1: a server that knows only one way (before 1.5.2)
    bool finds = false, findsKnown = false;   // quest and unique finds (1.4.0 on)
    bool taming = true, tamingKnown = false;  // it rests while they tame an animal (1.5.2 on)
    bool salvageKnown = false, salvage = false; // the server can salvage; it is on for this player
    bool backpackKnown = false, backpack = false; // and the other gear in the backpack too
    int salvageRarity = 1, salvageLevel = 10;   // level 0: any
    int gearLevel = -1;                         // the lowest that is picked up, 0: any; -1: the server knows none
    int64_t yourLimit = filters::kUnset, serverLimit = filters::kDefaultLimit; // filters.h: kUnset, kNoLimit
    bool lists = false;     // the server knows item lists (its answer names a limit: 1.2.0 on)
};

std::mutex g_lock; // the chat hook and the UI may run on different threads
Status g_status;
bool g_statusChanged = false; // by the window itself: shown from the next UI pass on (TickPanel)
std::string g_notice;
std::atomic<ULONGLONG> g_keptHideUntil{0}; // an older server's "unknown command" to TellKept's lines, likewise
ULONGLONG g_hideUntil = 0; // answers to the window's own lines stay out of the chat until then

ui::Dialog* g_dialog = nullptr;
bool g_open = false;
uint8_t g_openedScreen = 0; // the screen the window opened behind itself (closed again with it)
bool g_panelReady = false;  // the settings-style panel (panel.cpp); else the text dialog
std::atomic<bool> g_itemsPage{false}; // the item page (picker.cpp) is up instead of the settings; it has the keyboard
std::atomic<int> g_wheel{0};          // wheel movement not used yet, 120 a notch
std::mutex g_typedLock;
std::wstring g_typed;                 // characters and navigation keys for the item page
std::vector<int> g_navKeys;
bool g_quickWanted = false;           // the quick key was pressed; waiting for the server's answer
ULONGLONG g_quickAt = 0;
std::string g_note;                   // shown for a moment after the quick key
ULONGLONG g_noteAt = 0;
std::vector<salvage::Done> g_salvaged; // the host's news of salvaged gear, not shown yet (g_lock)
std::vector<left::Left> g_leftLying;    // and of what was left lying
int g_pendingLevel = -1;    // dragged salvage level, sent the same way
float g_pendingRadius = 0;  // dragged radius, sent once the drag ends
bool g_escapeWasDown = false;
ULONGLONG g_returnToWorldUntil = 0; // retry deferred panel-screen dismissal
ULONGLONG g_escapeCaptureUntil = 0;
bool g_openPending = false;
bool g_keyWasDown = false;
bool g_radiusTyped = false; // the player edited the field: answers no longer overwrite it
std::string g_lastField;
ULONGLONG g_askedAt = 0;

#ifdef AL_DEV
// Dev build only: the bridge drives the window through AutoLootTest (below). Requests are
// picked up by the next frame's Tick.
std::atomic<bool> g_testOpen{false}, g_testClose{false}, g_testQuick{false};
std::atomic<uint32_t> g_testLootTarget{0}, g_testLootOffer{0};
std::atomic<bool> g_testLootBypass{false};
std::atomic<int> g_testPress{-1};
std::atomic<int64_t> g_testWhyOpen{-1}; // show this entity in the loot window; 0: close it
std::atomic<uint32_t> g_testWhy{0};
std::atomic<int> g_testScreen{-1}; // switch to this HUD screen on the next frame
std::atomic<int> g_testPanel{0}; // draw panel::DrawTest(n) every frame (0: off)
bool g_testHasText = false;
std::string g_testPage; // under g_lock: "items ..." commands for the item page
std::string g_testIcons;   // under g_lock: item ids to draw large on black (for pictures), while the window is open
std::string g_testCommand; // queued bridge command, consumed on UI thread
std::string g_testText;     // under g_lock
std::string g_testSnapshot; // under g_lock: what the window shows, as JSON
std::atomic<void*> g_testUiClient{nullptr}; // ui::Client() as seen inside the UI pass

std::string JsonString(const std::string& s)
{
    std::string out = "\"";
    for (char ch : s) {
        if (ch == '"' || ch == '\\')
            out += '\\';
        if (static_cast<unsigned char>(ch) >= 0x20)
            out += ch;
    }
    return out + "\"";
}
#endif

enum { kButtonMine, kButtonItems, kButtonCorpses, kButtonApply, kButtonClose, kButtonCount };

// Both as of the frame's first UI pass (frame.h).
bool GameFocused()
{
    return frame::Focused();
}

bool Held(int vk)
{
    return frame::Held(vk);
}

std::string FormatRadius(float r)
{
    char buf[16];
    sprintf_s(buf, "%g", r);
    return buf;
}

// Sends a chat line as if typed (the server answers /loot lines itself; they never reach the
// other players).
bool ParseAnswer(const char* text, size_t len);

// A "/loot ..." line straight to this game's own host part, when it hosts the world (an offline
// world has no chat at all); the answer is read as if it had come back through chat.
bool HostRoute(const std::string& text)
{
    if (text.compare(0, 5, "/loot") != 0)
        return false;
    const char* args = text.c_str() + 5;
    std::vector<std::string> answers;
    if (!arealoot::LocalCommand(args, answers))
        return false;
    for (const std::string& answer : answers)
        ParseAnswer(answer.c_str(), answer.size());
    if (text != "/loot" && text.compare(0, 11, "/loot count") != 0 && text != "/loot full" && text.compare(0, 10, "/loot why ") != 0 && text.compare(0, 11, "/loot kept ") != 0) // (asked or told again and again)
        Log("window: '%.200s' to this game's host part", text.c_str());
#ifdef AL_DEV
    if (text.find("salvage test") != std::string::npos)
        for (const std::string& answer : answers)
            for (size_t i = 0; i < answer.size(); i += 900) Log("  %s", answer.substr(i, 900).c_str());
#endif
    return true;
}

// A chat line of the given type to the server. With enableTextChat false the game drops every line before it leaves, and
// this window's /loot lines with them, so "the server allows text chat" is lifted around this one send.
bool SendLine(uint8_t type, const char* text, size_t length)
{
    auto* cl = static_cast<uint8_t*>(GameClient());
    if (!cl || !g_dispatch || !A.ask)
        return false;
    alignas(8) uint8_t cmd[kChatCmdSize] = {};
    const size_t n = (std::min)(length, size_t(A.chatText));
    cmd[0] = A.cmdSendChat;
    cmd[1] = type;
    memcpy(cmd + 2, text, n);
    *reinterpret_cast<uint16_t*>(cmd + 2 + A.chatText) = static_cast<uint16_t>(n);
    uint8_t& allowed = cl[A.chatAllowed];
    const uint8_t saved = allowed;
    allowed = 1;
    g_dispatch(cl, cmd);
    allowed = saved;
    return true;
}

bool SendChat(const std::string& text)
{
    if (HostRoute(text))
        return true;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        g_hideUntil = GetTickCount64() + kHideAnswersMs;
    }
    if (!SendLine(0, text.data(), text.size()))
        return false;
    Log("window: sent '%s'", text.c_str());
    return true;
}

// Auto loot pauses for this player while a game screen is open (a station, a chest, the
// inventory, a menu): looting something for them there accepts its interaction in place of the
// station's, which ended the station's and left the game on an empty screen without its HUD. The
// pause goes to the server as a hidden line (type 255: relayed unseen by servers without Auto
// Loot); the server drops a pause after a minute, so it is renewed while the screen stays open.
constexpr uint8_t kTypeHiddenLine = 255;
constexpr ULONGLONG kPauseRenewMs = 20000;
bool g_paused = false;
ULONGLONG g_pauseSentAt = 0;

bool SendHidden(const char* text)
{
    return SendLine(kTypeHiddenLine, text, strlen(text));
}

// The item page's lines: unseen by everyone, answered unseen (picker::Answer).
void SendListLines(const picker::Output& out)
{
    for (const std::string& line : out.lines)
        if (!HostRoute(line)) SendHidden(line.c_str());
}

// Quick Deposit's settings on this PC, "" without it: in the folder beside ours (Greeneye, Kiln), or in the game's.
std::string QuickDepositIni()
{
    std::string own = greeneye::DataPath("");
    while (!own.empty() && (own.back() == '\\' || own.back() == '/')) own.pop_back();
    wchar_t dir[MAX_PATH];
    greeneye::GameDir(dir, MAX_PATH);
    char game[MAX_PATH * 3] = "";
    WideCharToMultiByte(CP_ACP, 0, dir, -1, game, sizeof(game), nullptr, nullptr);
    const std::string file = "quick-deposit.ini";
    for (const std::string& path : {own.substr(0, own.find_last_of("\\/") + 1) + "quick-deposit\\" + file, game + ("greeneye\\quick-deposit\\" + file), game + file})
        if (GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES) return path;
    return {};
}

// The gear marked with K there, for the world's host to leave alone (salvage.h): once in every world, whenever it changes,
// and now and then while "Backpack Too" is on (the host drops it when it loses sight of the player: keep_marks::Told).
// now: at once, before the host hears that a window is closed.
bool g_keptTold = false; // this world's host has them
#ifdef AL_DEV
std::string g_keptExtra; // a mark more, as Quick Deposit would write it
std::atomic<bool> g_keptAgain{false};
#endif
void TellKept(bool now)
{
    static ULONGLONG lookAt = 0, sentAt = 0;
    static FILETIME seen{};
    static std::vector<std::string> lines = keep_marks::Lines({});
    const ULONGLONG time = GetTickCount64();
    if (!now && time < lookAt && g_keptTold) return;
    if (!g_keptTold && time < sentAt + 1000) return; // it could not be sent just now
    lookAt = time + 2000;
    static bool needed = false;
    const bool before = needed;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        needed = g_status.known && g_status.salvage && g_status.backpack;
    }
    if (needed && (!before || time > sentAt + 60000)) g_keptTold = false;
    static std::string path;
    if (path.empty()) path = QuickDepositIni();
    WIN32_FILE_ATTRIBUTE_DATA info{};
#ifdef AL_DEV
    if (g_keptAgain.exchange(false)) seen = {};
#endif
    if (!path.empty() && GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &info) && CompareFileTime(&info.ftLastWriteTime, &seen)) {
        seen = info.ftLastWriteTime;
        static char list[32768];
        char id[64] = "";
        keep_marks::Marks all, gear;
        GetPrivateProfileStringA("QuickDeposit", "lastCharacter", "", id, sizeof(id), path.c_str()); // the one being played
        GetPrivateProfileStringA(("Keep." + std::string(id)).c_str(), "keepItems", "<none>", list, sizeof(list), path.c_str());
        if (!strcmp(list, "<none>")) GetPrivateProfileStringA("QuickDeposit", "keepItems", "", list, sizeof(list), path.c_str()); // no list of its own yet
        keep_marks::Parse(list, all);
#ifdef AL_DEV
        keep_marks::Parse(g_keptExtra, all);
#endif
        for (keep_marks::Mark& mark : all)
            if (const int kind = itemdb::Kind(mark.item); kind < 0 || filters::IsGear(kind)) gear.push_back(std::move(mark));
        std::vector<std::string> next = keep_marks::Lines(gear);
        if (next != lines) lines = std::move(next), g_keptTold = false;
        Log("window: %d kinds of gear marked in Quick Deposit", static_cast<int>(gear.size()));
    }
    if (g_keptTold) return;
    sentAt = time;
    for (const std::string& line : lines) {
        if (HostRoute(line)) continue;
        g_keptHideUntil = time + 5000;
        if (!SendHidden(line.c_str())) return;
    }
    g_keptTold = true;
}

void UpdatePause(int screen)
{
    if (screen <= 0) { // no world (the main menu): nothing to send; the server's pause runs out
        g_paused = g_keptTold = false;
        return;
    }
    const bool want = screen != A.screenPlaying;
    const ULONGLONG now = GetTickCount64();
    if (frame::First()) TellKept(g_paused && !want);
    if (want == g_paused && (!want || now - g_pauseSentAt < kPauseRenewMs))
        return;
    if (!arealoot::LocalPause(want) && !SendHidden(want ? "/loot pause on" : "/loot pause off"))
        return;
    g_paused = want;
    g_pauseSentAt = now;
}

// Kiln's settings page (optional; tools/kiln/projects.py names the fields in this order). It changes this player's
// settings with the same commands as the window, as lines the chat never shows.
constexpr int kKilnNoLimit = 100000; // in its limit
ULONGLONG g_kilnAskAt = 0;
int g_kilnAsked = 0; // without an answer

bool KilnCompanion()
{
    char name[96];
    sprintf_s(name, "Local\\Greeneye.auto-loot.Controls.1.%lu", GetCurrentProcessId());
    HANDLE h = OpenFileMappingA(FILE_MAP_READ, FALSE, name);
    if (h) CloseHandle(h);
    return h != nullptr;
}

// Which of the three choices of Inside Bases it is, as "/loot bases" takes it.
const char* BasesWord(const Status& st) { return st.bases ? "on" : st.similar && st.similarKnown ? "similar" : "off"; }

void KilnControls(int screen)
{
    if (!GetModuleHandleW(L"kiln-core.dll")) return;
    auto& link = kiln_controls::link;
    const ULONGLONG now = GetTickCount64();
    Status st;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (screen <= 0) g_status.known = false; // the next world has its own settings
        st = g_status;
    }
    if (screen <= 0) {
        g_kilnAskAt = 0, g_kilnAsked = 0;
        return;
    }
    auto send = [](const std::string& line) {
        if (!HostRoute(line)) SendHidden(line.c_str());
    };
    if (now >= g_kilnAskAt && !g_open) { // and again later on: they may have been changed by a chat command, or in the file
        g_kilnAsked = st.known ? 0 : g_kilnAsked + 1;
        g_kilnAskAt = now + (st.known ? 30000 : g_kilnAsked <= 3 ? 10000 : 300000); // no answer: the server has no Auto Loot
        if (KilnCompanion()) send("/loot");
    }
    if (!st.known || !link.Poll("auto-loot")) return;
    const bool own = !st.oldSettings;
    std::vector<std::string> lines;
    auto flag = [&](int field, bool Status::* what, const char* command, bool allowed) {
        bool value = st.*what;
        if (!link.Field(field, value) || !allowed) return; // not allowed: the page goes back to what is set
        lines.push_back(std::string(command) + (value ? "on" : "off"));
        st.*what = value;
    };
    flag(1, &Status::mine, "/loot ", true);
    float radius = st.radius;
    if (link.Field(2, radius, filters::kMinRadius, filters::kMaxRadius, 10) && own) {
        st.radius = radius;
        lines.push_back("/loot radius " + FormatRadius(radius));
    }
    flag(3, &Status::items, "/loot items ", own);
    flag(4, &Status::corpses, "/loot corpses ", own);
    flag(5, &Status::harvestables, "/loot harvestables ", own);
    flag(6, &Status::bosses, "/loot bosses ", own);
    const int64_t limit = st.yourLimit != filters::kUnset ? st.yourLimit : st.serverLimit;
    int most = limit == filters::kNoLimit ? kKilnNoLimit : static_cast<int>(std::min<int64_t>(limit, kKilnNoLimit - 1));
    if (link.Field(8, most, 1, kKilnNoLimit) && st.lists) {
        st.yourLimit = most == kKilnNoLimit ? filters::kNoLimit : most;
        lines.push_back("/loot limit " + (st.yourLimit ? std::to_string(st.yourLimit) : std::string("none")));
    }
    // 9 was the server's limit: left empty, so that an older page of Kiln's never changes another setting
    flag(10, &Status::salvage, "/loot salvage ", st.salvageKnown);
    if (link.Field(11, st.salvageRarity, 0, filters::Salvage::kRarities - 1) && st.salvageKnown)
        lines.push_back(std::string("/loot salvage ") + filters::kRarityNames[st.salvageRarity]);
    if (link.Field(12, st.salvageLevel, 0, filters::Salvage::kMaxLevel) && st.salvageKnown)
        lines.push_back("/loot salvage level " + (st.salvageLevel ? std::to_string(st.salvageLevel) : std::string("any")));
    flag(18, &Status::backpack, "/loot salvage backpack ", st.backpackKnown);
    flag(13, &Status::chests, "/loot chests ", st.chestsKnown);
    int gear = st.gearLevel < 0 ? 0 : st.gearLevel;
    if (link.Field(14, gear, 0, filters::Salvage::kMaxLevel) && st.gearLevel >= 0) {
        st.gearLevel = gear;
        lines.push_back("/loot gear " + (gear ? std::to_string(gear) : std::string("any")));
    }
    flag(15, &Status::smash, "/loot smash ", st.smashKnown);
    flag(16, &Status::halls, "/loot halls ", st.hallsKnown);
    flag(21, &Status::sight, "/loot sight ", st.sightKnown);
    int tell = (std::max)(st.tell, 0);
    if (link.Field(22, tell, 0, filters::kTells - 1) && st.tell >= 0) {
        st.tell = tell;
        lines.push_back(std::string("/loot messages ") + filters::kTellNames[tell]);
    }
    flag(17, &Status::finds, "/loot quest ", st.findsKnown);
    flag(20, &Status::taming, "/loot taming ", st.tamingKnown);
    // Two switches there, three choices here: "bases off" takes both off, so with Harvest Similar on it has to be "similar".
    bool bases = st.bases, similar = st.similar;
    const bool basesNew = link.Field(7, bases) && own, similarNew = link.Field(19, similar) && st.similarKnown;
    if (similarNew) st.similar = similar;
    if (basesNew) st.bases = bases;
    if (basesNew) lines.push_back(std::string("/loot bases ") + BasesWord(st));
    if (similarNew && (!basesNew || bases)) lines.push_back(std::string("/loot similar ") + (similar ? "on" : "off"));
    link.Key(0, g_fileKeys.open, g_keys.open);
    link.Key(1, g_fileKeys.quick, g_keys.quick);
    link.Key(2, g_fileKeys.mark, g_keys.mark);
    link.Done();
    if (lines.empty()) return;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        g_status = st; // so the page keeps showing the change until the server has answered
    }
    for (const std::string& line : lines) send(line);
    g_kilnAskAt = now + 1000; // what the server made of it
}

void SafeUpdatePause(int screen)
{
    __try {
        UpdatePause(screen);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// Camera lock while the panel is open: the game's window object (GetWindowLongPtrW(hwnd, 0),
// whose +0x08 is the hwnd) scales raw mouse movement by a float before posting it as
// a "mouse moved" event (raw input handler 140f8ae20), which turns the camera. That factor is 0
// while the panel is open. Keys (raw input, another branch) and the UI's cursor and clicks
// (WM_MOUSEMOVE, button messages) are not touched. (The menu-loop counter at +0x6c would stop
// the camera too, but it also drops the keyboard and the buttons.)
uint8_t* g_lockedWindow = nullptr;
float g_savedMouseScale = 1.0f;
HWND g_inputWindow = nullptr;
LRESULT CALLBACK PanelWindowProc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp);
greeneye::WindowChain g_windowChain{&PanelWindowProc}; // (kept while another mod's procedure is in front of ours)
std::atomic<bool> g_capturePanelButtons{false};
std::atomic<bool> g_captureEscape{false}, g_panelEscapePressed{false};

LRESULT CALLBACK PanelMessages(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    // Keyboard gameplay arrives through RAWINPUT as well as ordinary key messages.
    // Consume Escape only while this panel owns input; never retain capture after close.
    if (g_capturePanelButtons.load()) {
        if (message == WM_INPUT) {
            RAWINPUT input{}; UINT bytes=sizeof(input);
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp),RID_INPUT,&input,&bytes,sizeof(RAWINPUTHEADER)) != UINT(-1) &&
                input.header.dwType == RIM_TYPEKEYBOARD && input.data.keyboard.VKey == VK_ESCAPE) {
                bool down=(input.data.keyboard.Flags & RI_KEY_BREAK)==0;
                if (down && g_capturePanelButtons.load()) g_panelEscapePressed=true;
                if(!down && !g_capturePanelButtons.load()) {
                    g_captureEscape=false;
                    return CallWindowProcW(g_windowChain.Next(), hwnd,message,wp,lp);
                }
                g_captureEscape=down;
                return DefWindowProcW(hwnd,message,wp,lp); // required raw-input cleanup
            }
        }
        if ((message==WM_KEYDOWN || message==WM_KEYUP || message==WM_SYSKEYDOWN || message==WM_SYSKEYUP) && wp==VK_ESCAPE) {
            bool down=message==WM_KEYDOWN || message==WM_SYSKEYDOWN;
            if(down && g_capturePanelButtons.load())g_panelEscapePressed=true;
            if(!down && !g_capturePanelButtons.load()) {
                g_captureEscape=false;
                return CallWindowProcW(g_windowChain.Next(), hwnd,message,wp,lp);
            }
            g_captureEscape=down;
            return 0;
        }
    }
    // The item page has the keyboard: letters go to its search, and no key press reaches the game (it reads the keyboard
    // as raw input). Releases go through, so no key stays held down.
    if (g_capturePanelButtons.load() && g_itemsPage.load()) {
        if (message == WM_INPUT) {
            RAWINPUT input{}; UINT bytes = sizeof(input);
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &input, &bytes, sizeof(RAWINPUTHEADER)) != UINT(-1) &&
                input.header.dwType == RIM_TYPEKEYBOARD && !(input.data.keyboard.Flags & RI_KEY_BREAK))
                return DefWindowProcW(hwnd, message, wp, lp);
        }
        if (message == WM_CHAR) {
            std::lock_guard<std::mutex> lock(g_typedLock);
            if (g_typed.size() < 256) g_typed += static_cast<wchar_t>(wp);
            return 0;
        }
        if (message == WM_KEYDOWN) {
            switch (wp) {
            case VK_UP: case VK_DOWN: case VK_LEFT: case VK_RIGHT: case VK_PRIOR: case VK_NEXT: case VK_RETURN: case VK_TAB: {
                std::lock_guard<std::mutex> lock(g_typedLock);
                if (g_navKeys.size() < 64) g_navKeys.push_back(static_cast<int>(wp));
            }
            }
            return 0;
        }
        if (message == WM_MOUSEWHEEL) {
            g_wheel += GET_WHEEL_DELTA_WPARAM(wp);
            return 0;
        }
    }
    // Consume gameplay mouse buttons at the window boundary. The panel reads the physical
    // cursor/buttons itself; native widget drawing cannot forward a click into an attack.
    if (g_capturePanelButtons.load()) {
        switch (message) {
        case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK:
        case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_MBUTTONDBLCLK:
        case WM_XBUTTONDOWN: case WM_XBUTTONUP: case WM_XBUTTONDBLCLK:
        case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL:
            return 0;
        }
    }
    return CallWindowProcW(g_windowChain.Next(), hwnd, message, wp, lp);
}

LRESULT CALLBACK PanelWindowProc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    return g_windowChain.Handle(hwnd, message, wp, lp, &PanelMessages);
}

void RestoreInputFilter()
{
    g_windowChain.Leave(); // (behind another mod's it stays, and Tick tries again)
    g_inputWindow = g_windowChain.Window();
}


HWND GameWindow()
{
    struct Find {
        DWORD pid;
        HWND best;
        LONG area;
    } f{GetCurrentProcessId(), nullptr, 0};
    EnumWindows(
        [](HWND w, LPARAM p) -> BOOL {
            auto* f = reinterpret_cast<Find*>(p);
            DWORD pid = 0;
            GetWindowThreadProcessId(w, &pid);
            RECT r;
            if (pid == f->pid && IsWindowVisible(w) && GetClientRect(w, &r) && (r.right - r.left) * (r.bottom - r.top) > f->area) {
                f->area = (r.right - r.left) * (r.bottom - r.top);
                f->best = w;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&f));
    return f.best;
}

void LockCamera(bool lock)
{
    if (lock == (g_lockedWindow != nullptr))
        return;
    if (lock) {
        HWND hwnd = GameWindow();
        auto* object = hwnd ? reinterpret_cast<uint8_t*>(GetWindowLongPtrW(hwnd, 0)) : nullptr;
        if (!object || *reinterpret_cast<HWND*>(object + 8) != hwnd) {
            Log("window: camera lock unavailable (window object not found)");
            return;
        }
        float& scale = *reinterpret_cast<float*>(object + A.mouseScale);
        if (!(scale > 0.0f && scale < 100.0f)) {
            Log("window: camera lock unavailable (unexpected mouse scale %g)", scale);
            return;
        }
        if (g_windowChain.Join(hwnd)) g_capturePanelButtons = true;
        else Log("window: mouse button filter installation failed (%lu)", GetLastError());
        g_inputWindow = g_windowChain.Window();
        g_savedMouseScale = scale;
        scale = 0.0f;
        g_lockedWindow = object;
    } else {
        g_capturePanelButtons = false;
        if (!g_captureEscape.load()) RestoreInputFilter();
        *reinterpret_cast<float*>(g_lockedWindow + A.mouseScale) = g_savedMouseScale;
        g_lockedWindow = nullptr;
    }
}

// SEH-safe release (from SafeTick's handler).
void ReleaseCamera()
{
    __try {
        LockCamera(false);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_lockedWindow = nullptr;
    }
}

int Screen()
{
    auto* uc = static_cast<uint8_t*>(ui::Client());
    return uc && A.window ? uc[A.uiScreen] : -1;
}

void OpenScreen(uint8_t screen)
{
    void* cl = GameClient();
    if (!cl || !g_dispatch)
        return;
    alignas(8) uint8_t cmd[kChatCmdSize] = {};
    cmd[0] = A.cmdOpenScreen;
    cmd[1] = screen;
    g_dispatch(cl, cmd);
}

// The game's "a text field has the keyboard" byte: its own keys rest while it is set.
void SetTextInput(bool on)
{
    __try {
        if (!A.typing || !A.root || !*A.root) return;
        auto* owner = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(*A.root) + 0xd0);
        if (owner && *reinterpret_cast<void**>(owner)) owner[A.textInput] = on ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// A text field of the game's has the keyboard.
bool GameTyping()
{
    __try {
        if (!A.typing || !A.root || !*A.root) return false;
        auto* owner = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(*A.root) + 0xd0);
        return owner && *reinterpret_cast<void**>(owner) && owner[A.textInput];
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Marking items in the backpack and in chests. Only with a host that keeps item lists: asked once such a screen is open.
void Marks(int screen)
{
    static bool inWorld = false;
    static ULONGLONG askAt = 0;
    static int asked = 0;
    marks::State state;
    state.screen = screen, state.window = g_open, state.typing = GameTyping() || inp::SomeoneTyping(), state.key = &g_keys.mark;
    bool known;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (screen <= 0 && inWorld) g_status.known = false; // the next world's host is another one
        known = g_status.known, state.lists = known && g_status.lists;
    }
    if (screen <= 0) {
        if (inWorld && !g_open) picker::Forget();
        askAt = 0, asked = 0;
    }
    inWorld = screen > 0;
    if (frame::First() && !known && !g_open && (marks::Screen(screen) || (A.why && screen == A.screenLootChest)) && frame::Now() >= askAt) { // no answer: the server has no Auto Loot
        askAt = frame::Now() + (++asked <= 3 ? 10000 : 300000);
        if (!HostRoute("/loot")) SendHidden("/loot");
    }
    picker::Output out;
    marks::Tick(state, out);
    SendListLines(out);
    g_markPad.Set(g_keys.mark);
    if (marks::Active()) g_padMarkUntil = GetTickCount64() + 250;
}

void EnterItems()
{
    {
        std::lock_guard<std::mutex> lock(g_typedLock);
        g_typed.clear();
        g_navKeys.clear();
    }
    g_wheel = 0;
    picker::Open();
    g_itemsPage = true;
    Log("window: item page");
}

void LeaveItems()
{
    if (!g_itemsPage.exchange(false)) return;
    SetTextInput(false);
    picker::Output out;
    picker::Close(out);
    SendListLines(out);
    panel::ResetInput();
}

void Close(const char* why)
{
    panel::ClearFlames();
    LeaveItems();
    g_open = false;
    g_capturePanelButtons=false;
    g_captureEscape=false;
    g_panelEscapePressed=false;
    g_escapeCaptureUntil=0;
    ui::ReleaseDialogInput();
    LockCamera(false);
    if (!g_captureEscape.load()) RestoreInputFilter();
    if (g_openedScreen && Screen() == g_openedScreen) {
        g_returnToWorldUntil = frame::Now() + 750;
        OpenScreen(A.screenPlaying);
    }
    g_openedScreen = 0;
    Log("window: closed%s", why);
}

// "[Auto Loot] radius 5 m, loose loot on, corpses on. Harvestables off. ... Yours: on. ..."
// "[Auto Loot] off (autoloot.ini on the host), radius 5 m, ..." Before 1.2.0 also "Settings: admins only." and
// "[Auto Loot] only admins can change the settings. ...".
bool ParseAnswer(const char* text, size_t len)
{
    static const char kPrefix[] = "[Auto Loot]";
    if (len < sizeof(kPrefix) - 1 || memcmp(text, kPrefix, sizeof(kPrefix) - 1) != 0)
        return false;
    if (std::vector<salvage::Done> pieces; salvage::ReadDone(std::string_view(text, len), pieces)) {
        std::lock_guard<std::mutex> lock(g_lock);
        if (g_salvaged.size() < 64) g_salvaged.insert(g_salvaged.end(), pieces.begin(), pieces.end());
        return true;
    }
    if (std::vector<left::Left> items; left::Read(std::string_view(text, len), items)) {
        std::lock_guard<std::mutex> lock(g_lock);
        if (g_leftLying.size() < 64) g_leftLying.insert(g_leftLying.end(), items.begin(), items.end());
        return true;
    }
    if (picker::Answer(std::string_view(text, len)) || why::Answer(std::string_view(text, len)))
        return true;
    std::string s(text, len);
    std::lock_guard<std::mutex> lock(g_lock);
    if (s.find("only admins can change") != std::string::npos)
        g_notice = lang::T(lang::Str::OldSettings);
    if (s.find("unknown command") != std::string::npos) why::NotUnderstood();
    size_t r = s.find("radius ");
    if (r == std::string::npos)
        return true; // help or an unknown command: nothing to show
    Status st;
    st.known = true;
    st.enabled = s.compare(sizeof(kPrefix) - 1, 4, " off") != 0;
    st.radius = static_cast<float>(atof(s.c_str() + r + 7));
    st.items = s.find("loose loot off") == std::string::npos;
    st.corpses = s.find("corpses off") == std::string::npos;
    st.harvestables = s.find("Harvestables on") != std::string::npos;
    st.mine = s.find("Yours: off") == std::string::npos;
    st.oldSettings = s.find("admins only") != std::string::npos;
    st.bases = s.find("Inside bases off") == std::string::npos;
    st.bosses = s.find("Bosses off") == std::string::npos;
    st.chests = s.find("Chests on") != std::string::npos;
    st.chestsKnown = st.chests || s.find("Chests off") != std::string::npos;
    st.smash = s.find("Smashing on") != std::string::npos;
    st.smashKnown = st.smash || s.find("Smashing off") != std::string::npos;
    st.halls = s.find("Hall chests off") == std::string::npos;
    st.hallsKnown = !st.halls || s.find("Hall chests on") != std::string::npos;
    st.sight = s.find("Only chests in sight on") != std::string::npos;
    st.sightKnown = st.sight || s.find("Only chests in sight off") != std::string::npos;
    if (const size_t at = s.find(" Messages at a limit: "); at != std::string::npos) {
        const size_t word = at + 22;
        filters::Tell how{};
        if (filters::ParseTell(std::string_view(s).substr(word, s.find('.', word) - word), how)) st.tell = static_cast<int>(how);
    }
    st.finds = s.find("Quest finds on") != std::string::npos;
    st.findsKnown = st.finds || s.find("Quest finds off") != std::string::npos;
    st.similar = s.find("Harvest similar on") != std::string::npos;
    st.similarKnown = st.similar || s.find("Harvest similar off") != std::string::npos;
    st.taming = s.find("Pause while taming off") == std::string::npos;
    st.tamingKnown = !st.taming || s.find("Pause while taming on") != std::string::npos;
    auto limitAt = [&s](const char* before, int64_t& out) {
        const size_t at = s.find(before);
        if (at == std::string::npos) return false;
        const char* v = s.c_str() + at + strlen(before);
        if (!strncmp(v, "none", 4)) out = filters::kNoLimit;
        else if (isdigit(static_cast<unsigned char>(*v))) out = _strtoi64(v, nullptr, 10);
        return true;
    };
    st.lists = limitAt(" Limit ", st.serverLimit);
    limitAt(" Your limit: ", st.yourLimit);
    if (const size_t at = s.find(" Lowest gear level: "); at != std::string::npos) st.gearLevel = atoi(s.c_str() + at + 20); // "any": 0
    // "Salvage: on, up to uncommon, level 10." or "..., any level."
    if (const size_t at = s.find(" Salvage: "); at != std::string::npos) {
        const std::string words = s.substr(at + 10, s.find('.', at) - at - 10);
        st.salvageKnown = true;
        st.salvage = words.compare(0, 3, "on,") == 0;
        for (int i = 0; i < filters::Salvage::kRarities; ++i)
            if (words.find(std::string("up to ") + filters::kRarityNames[i] + ",") != std::string::npos) st.salvageRarity = i;
        const size_t level = words.rfind("level ");
        st.salvageLevel = level == std::string::npos ? 0 : atoi(words.c_str() + level + 6);
    }
    st.backpack = s.find("Salvage backpack: on") != std::string::npos;
    st.backpackKnown = st.backpack || s.find("Salvage backpack: off") != std::string::npos;
    g_status = st;
    return true;
}

// What to do with a chat line arriving in this player's own chat.
enum Answer { kPass, kHide, kShow };
constexpr uint8_t kTypeHidden = 255; // a line the chat window never draws

// The server answers /loot as a hidden line stamped with the asking player's handle, so only
// that player's Auto Loot sees it: read it, and show it in the chat unless the window asked.
// (An older server answers as a typed line; those are only hidden while the window waits.)
Answer Classify(void* store, uint8_t type, const uint64_t* text, uint32_t handle)
{
    if (!text || !text[0])
        return kPass;
    void* cl = GameClient();
    if (!cl || !A.ask || store != *reinterpret_cast<void**>(static_cast<uint8_t*>(cl) + A.clientChat))
        return kPass;
    bool own = handle == *reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(cl) + A.clientHandle);
    if (type == kTypeHidden && !own)
        return kPass; // another player's answer: never drawn
    const std::string_view line(reinterpret_cast<const char*>(text[0]), static_cast<size_t>(text[1]));
    if (!ParseAnswer(line.data(), line.size()))
        return kPass;
    if (line.starts_with("[Auto Loot] list ") || line.starts_with("[Auto Loot] count ") || line.starts_with("[Auto Loot] full ") || line.starts_with("[Auto Loot] set ") ||
        line.starts_with(salvage::kDoneLine) || line.starts_with(left::kLine) || line.starts_with(why::kLine) || line.ends_with('\t'))
        return kHide; // the item page's, Kiln's, or shown in another way (ShowNews)
    std::lock_guard<std::mutex> lock(g_lock);
    if (GetTickCount64() < g_hideUntil || (GetTickCount64() < g_keptHideUntil && line.find("unknown command") != line.npos))
        return kHide;
    return type == kTypeHidden ? kShow : kPass;
}

Answer SafeClassify(void* store, uint8_t type, const uint64_t* text, uint32_t handle)
{
    __try {
        return Classify(store, type, text, handle);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kPass;
    }
}

uint8_t* ChatAppendHook(uint8_t* result, void* store, uint8_t type, uint64_t* text, uint32_t a, uint32_t b,
                        uint32_t c, uint64_t d, uint64_t* time)
{
    greeneye::Lease lease; // an older generation only calls on
    Answer answer = lease ? SafeClassify(store, type, text, c) : kPass;
    if (answer == kHide) {
        memset(result, 0, 8); // "ok", as the append would answer
        return result;
    }
    if (answer == kShow)
        type = 0; // as a typed line, so the chat draws it
    return g_originalAppend(result, store, type, text, a, b, c, d, time);
}

void Refresh()
{
    Status st;
    std::string notice;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        st = g_status;
        notice = g_notice;
    }
    std::vector<std::string> lines;
    if (!st.known) {
        if (frame::Now() - g_askedAt < kAnswerWaitMs)
            lines.push_back("Asking the server for its settings...");
        else
            lines.push_back("No answer from the server. It may not run Greeneye's Autoloot, or its text chat is off.");
    } else if (!st.enabled) {
        lines.push_back("Auto loot is switched off on this server.");
    } else {
        lines.push_back(st.mine ? "Auto loot is on for you." : "Auto loot is off for you.");
    }
    // The field keeps its own edit text once drawn (the game only reads ours when it creates
    // it), so the current radius is a line, and the field is only for typing a new one.
    std::string radius = st.known ? "Pickup radius: " + FormatRadius(st.radius) + " m." : "Pickup radius: ...";
    lines.push_back(st.oldSettings ? radius + " This server has an older Greeneye's Autoloot: yours works once it is updated."
                                 : radius + " Type a new one (1 to 50) and press Apply.");
    if (!notice.empty())
        lines.push_back(notice);
    ui::SetDialogLines(g_dialog, lines);
    const std::string labels[kButtonCount] = {std::string("Auto Loot: ") + (st.mine ? "On" : "Off"),
                                              std::string("Loose Loot: ") + (st.items ? "On" : "Off"),
                                              std::string("Corpses: ") + (st.corpses ? "On" : "Off"), "Apply",
                                              "Close"};
    for (int i = 0; i < kButtonApply; ++i)
        ui::SetButton(g_dialog, i, labels[i]);
#ifdef AL_DEV
    std::string snap = "{\"open\":true,\"field\":" + JsonString(ui::DialogText(g_dialog)) + ",\"lines\":[";
    for (size_t i = 0; i < lines.size(); ++i)
        snap += (i ? "," : "") + JsonString(lines[i]);
    snap += "],\"buttons\":[";
    for (int i = 0; i < kButtonCount; ++i)
        snap += (i ? "," : "") + JsonString(labels[i]);
    char extra[160];
    sprintf_s(extra, "],\"known\":%s,\"radiusTyped\":%s}", st.known ? "true" : "false", g_radiusTyped ? "true" : "false");
    snap += extra;
    std::lock_guard<std::mutex> lock(g_lock);
    g_testSnapshot = snap;
#endif
}

void Open()
{
    if (Screen() != A.screenPlaying) {
        Log("window: open ignored while another menu is active (%d)", Screen());
        return;
    }
    g_panelEscapePressed=false;
    g_escapeWasDown = inp::KeysHeld(g_keys.close, Held) || inp::PadHeld(g_keys.close, frame::Pad());
    g_returnToWorldUntil = 0;
    g_escapeCaptureUntil = 0;

    if (!g_dialog && !g_panelReady) {
        g_dialog = ui::NewDialog("Greeneye's Autoloot", kButtonCount);
        ui::SetButton(g_dialog, kButtonApply, "Apply");
        ui::SetButton(g_dialog, kButtonClose, "Close");
    }
    {
        std::lock_guard<std::mutex> lock(g_lock);
        g_status = Status{};
        g_notice.clear();
        g_statusChanged = true;
    }
    if (g_dialog)
        ui::SetDialogText(g_dialog, "");
    g_lastField.clear();
    g_pendingRadius = 0;
    g_pendingLevel = -1;
    panel::ResetInput();
    g_radiusTyped = false;
    g_askedAt = frame::Now();
    g_open = true;
    // While playing the mouse turns the camera: put a screen with a mouse behind the window
    // (the panel: an empty one, so the world stays in view; the old dialog: the inventory).
    g_openedScreen = Screen() == A.screenPlaying ? (g_panelReady ? A.screenPanel : A.screenInventory) : 0;
    if (g_openedScreen)
        OpenScreen(g_openedScreen);
    if (g_panelReady)
        LockCamera(true);
    SendChat("/loot");
    if (!g_panelReady)
        Refresh();
    Log("window: opened");
}

void Apply()
{
    std::string field = ui::DialogText(g_dialog);
    char* end = nullptr;
    double r = strtod(field.c_str(), &end);
    while (end && *end == ' ')
        ++end;
    if (field.empty() || !end || *end || !(r * 10 >= filters::kMinRadius && r * 10 <= filters::kMaxRadius)) {
        std::lock_guard<std::mutex> lock(g_lock);
        g_notice = "Enter a radius from 1 to 50 meters.";
        return;
    }
    {
        std::lock_guard<std::mutex> lock(g_lock);
        g_notice.clear();
    }
    SendChat("/loot " + FormatRadius(static_cast<float>(r)));
    g_radiusTyped = false;
}

#ifdef AL_DEV
std::atomic<bool> g_testItems{false};
// "click x y" | "type text" | "key vk" | "wheel n" | "back": input for the item page without the focus (dev).
void TestPage(picker::Input& in)
{
    std::string c;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        c.swap(g_testPage);
    }
    if (c.empty()) return;
    if (sscanf_s(c.c_str(), "click %f %f", &in.testX, &in.testY) == 2) in.testPointer = in.testClick = true;
    else if (!c.compare(0, 5, "type ")) for (size_t i = 5; i < c.size(); ++i) in.typed += static_cast<wchar_t>(static_cast<unsigned char>(c[i]));
    else if (!c.compare(0, 4, "key ")) in.keys.push_back(atoi(c.c_str() + 4));
    else if (!c.compare(0, 6, "wheel ")) in.wheel = atoi(c.c_str() + 6);
}
#endif

// One frame of the settings-style panel: shows the server's settings, sends what the player
// changes as /loot commands (the radius once the slider is let go).
void TickPanel()
{
    // The answers come from another thread: taken between frames, and after a change made here.
    static Status st;
    static std::string notice;
    if (frame::First() || g_statusChanged) {
        g_statusChanged = false;
        std::lock_guard<std::mutex> lock(g_lock);
        st = g_status;
        notice = g_notice;
    }
    using lang::Str;
    using lang::T;
    std::string status;
    if (!st.known)
        status = T(frame::Now() - g_askedAt < kAnswerWaitMs ? Str::Asking : Str::NoAnswer);
    else if (!notice.empty())
        status = notice;
    else if (!st.enabled)
        status = T(Str::ServerOff);
    else if (!st.lists)
        status = T(Str::OldServer);
    panel::View view;
    view.known = st.known;
    view.serverOn = st.enabled;
    view.oldSettings = st.oldSettings;
    view.radius = st.radius;
    view.mine = st.mine;
    view.items = st.items;
    view.corpses = st.corpses;
    view.harvestables = st.harvestables;
    view.bosses = st.bosses;
    view.bases = st.bases;
    view.similar = st.similar;
    view.similarKnown = st.similarKnown;
    view.chests = st.chests;
    view.chestsKnown = st.chestsKnown;
    view.smash = st.smash;
    view.smashKnown = st.smashKnown;
    view.halls = st.halls;
    view.hallsKnown = st.hallsKnown;
    view.sight = st.sight;
    view.sightKnown = st.sightKnown;
    view.finds = st.finds;
    view.findsKnown = st.findsKnown;
    view.taming = st.taming;
    view.tamingKnown = st.tamingKnown;
    view.lists = st.lists;
    view.salvageKnown = st.salvageKnown;
    view.salvage = st.salvage;
    view.backpackKnown = st.backpackKnown;
    view.backpack = st.backpack;
    view.salvageRarity = st.salvageRarity;
    view.salvageLevel = g_pendingLevel >= 0 ? g_pendingLevel : st.salvageLevel;
    view.topLevel = itemdb::TopGearLevel();
    view.status = status.c_str();
    view.quick = &g_keys.quick;
    view.mark = A.marks && st.lists ? &g_keys.mark : nullptr;
    // The player's feet: int64 x, y, z with 32 fraction bits, in the client's world.
    if (auto* client = A.feet ? static_cast<uint8_t*>(GameClient()) : nullptr) {
        if (auto* world = *reinterpret_cast<uint8_t**>(client + A.clientWorld)) {
            for (int i = 0; i < 3; ++i)
                view.player[i] = static_cast<float>(*reinterpret_cast<int64_t*>(world + A.playerPosition + 8 * i)) * 2.3283064e-10f;
            view.havePlayer = true;
        }
    }
    // Camera: still while the panel is open, except with the right button held (look around)
    // Left-button UI drags must never restore camera input.
    if (g_lockedWindow) {
        bool free = Held(VK_RBUTTON) && !Held(VK_LBUTTON) && !panel::Dragging();
        *reinterpret_cast<float*>(g_lockedWindow + A.mouseScale) = free ? g_savedMouseScale : 0.0f;
    }
    // The controller: Up and Down pick a row, Left and Right change it, the toggle key switches it.
    const inp::PadState& pad = frame::Pad();
    const uint16_t pressed = g_padNav.Update(pad.buttons, frame::Now());
    auto newly = [&](const inp::Binding& b, int edge, bool repeats = false) {
        static bool was[8] = {};
        static ULONGLONG since[8] = {}, again[8] = {};
        const ULONGLONG now = frame::Now();
        const bool held = GameFocused() && inp::KeysHeld(b, Held);
        const bool down = held || (GameFocused() && inp::PadHeld(b, pad));
        const bool fresh = held && !was[edge];
        was[edge] = held;
        if (!down) since[edge] = 0;
        else if (!since[edge]) since[edge] = now, again[edge] = now + 400;
        else if (repeats && now >= again[edge]) return again[edge] = now + 60, true; // held: it runs on
        return fresh || (GameFocused() && inp::PadPressed(b, pressed, pad));
    };
    panel::PadNav nav;
    const bool items = g_itemsPage.load();
    nav.up = newly(g_keys.up, 0, items);
    nav.down = newly(g_keys.down, 1, items);
    nav.left = newly(g_keys.left, 2, items);
    nav.right = newly(g_keys.right, 3, items);
    nav.toggle = newly(g_keys.toggle, 4);
    const bool previous = newly(g_keys.previous, 5), next = newly(g_keys.next, 6), nextView = newly(g_keys.view, 7);
    g_padPanelUntil = GetTickCount64() + 250;
    if (items) {
        picker::Input in;
        if (frame::First()) {
            const int wheel = g_wheel.load();
            in.wheel = wheel / WHEEL_DELTA;
            g_wheel -= in.wheel * WHEEL_DELTA;
            std::lock_guard<std::mutex> lock(g_typedLock);
            in.typed.swap(g_typed);
            in.keys.swap(g_navKeys);
        }
        in.up = nav.up, in.down = nav.down, in.left = nav.left, in.right = nav.right, in.toggle = nav.toggle;
        in.previous = previous, in.next = next, in.view = nextView;
#ifdef AL_DEV
        if (frame::First()) TestPage(in);
#endif
        SetTextInput(true);
        inp::NoteTyping(); // every mod's own keys rest too
        picker::Output out;
        panel::DrawItems(in, out);
        SendListLines(out);
        if (out.back) LeaveItems();
#ifdef AL_DEV
        std::lock_guard<std::mutex> lock(g_lock);
        g_testSnapshot = picker::Snapshot();
#endif
        return;
    }
    panel::SetPadNav(nav);
    panel::Changes changes;
#ifdef AL_DEV
    {
        std::lock_guard<std::mutex> lock(g_lock);
        for (const char* c = g_testIcons.c_str(); *c;) {
            char* end = nullptr;
            const unsigned long id = strtoul(c, &end, 10);
            if (end == c) break;
            view.icons.push_back(id);
            c = end;
        }
    }
#endif
    panel::Draw(view, changes);
    if (changes.radius)
        g_pendingRadius = changes.radiusValue;
    if (g_pendingRadius > 0 && !panel::Dragging()) {
        SendChat("/loot " + FormatRadius(g_pendingRadius));
        std::lock_guard<std::mutex> lock(g_lock);
        g_status.radius = g_pendingRadius; // until the server's answer
        g_statusChanged = true;
        g_pendingRadius = 0;
    }
    if (changes.salvageLevel >= 0)
        g_pendingLevel = changes.salvageLevel;
    if (g_pendingLevel >= 0 && !panel::Dragging()) {
        SendChat("/loot salvage level " + (g_pendingLevel ? std::to_string(g_pendingLevel) : std::string("any")));
        std::lock_guard<std::mutex> lock(g_lock);
        g_status.salvageLevel = g_pendingLevel;
        g_statusChanged = true;
        g_pendingLevel = -1;
    }
    if (changes.salvageRarity >= 0) {
        SendChat(std::string("/loot salvage ") + filters::kRarityNames[changes.salvageRarity]);
        std::lock_guard<std::mutex> lock(g_lock);
        g_status.salvageRarity = changes.salvageRarity;
        g_statusChanged = true;
    }
#ifdef AL_DEV
    if (frame::First() && g_testItems.exchange(false)) changes.openItems = true;
#endif
    if (changes.openItems) EnterItems();
    if (changes.close) Close(" (its button)");
    if (changes.toggled >= 0 && changes.toggled < 10) {
        static const char* const kCommands[10] = {"/loot ", "/loot items ", "/loot corpses ", "/loot harvestables ", "/loot bosses ", "/loot bases ", "/loot salvage ", "/loot chests ", "/loot smash ", "/loot quest "};
        SendChat(std::string(kCommands[changes.toggled]) + (changes.toggledOn ? "on" : "off"));
        std::lock_guard<std::mutex> lock(g_lock);
        bool* field[10] = {&g_status.mine, &g_status.items, &g_status.corpses, &g_status.harvestables, &g_status.bosses, &g_status.bases, &g_status.salvage, &g_status.chests, &g_status.smash, &g_status.finds};
        *field[changes.toggled] = changes.toggledOn;
        g_statusChanged = true;
    }
    if (changes.mine >= 0) {
        const bool on = changes.mine > 0, taming = changes.mine != 2;
        if (on && taming != st.taming) SendChat(std::string("/loot taming ") + (taming ? "on" : "off")); // first: nothing is taken in between
        if (on != st.mine) SendChat(std::string("/loot ") + (on ? "on" : "off"));
        std::lock_guard<std::mutex> lock(g_lock);
        g_status.mine = on;
        if (on) g_status.taming = taming;
        g_statusChanged = true;
    }
    if (changes.salvage >= 0) {
        const bool on = changes.salvage > 0, backpack = changes.salvage == 2;
        if (on && backpack != st.backpack) SendChat(std::string("/loot salvage backpack ") + (backpack ? "on" : "off")); // first: nothing in it is salvaged in between
        if (on != st.salvage) SendChat(std::string("/loot salvage ") + (on ? "on" : "off"));
        std::lock_guard<std::mutex> lock(g_lock);
        g_status.salvage = on;
        if (on) g_status.backpack = backpack;
        g_statusChanged = true;
    }
    if (changes.bases >= 0) {
        st.bases = changes.bases == 2;
        if (!st.bases) st.similar = changes.bases == 1;
        SendChat(std::string("/loot bases ") + BasesWord(st));
        std::lock_guard<std::mutex> lock(g_lock);
        g_status.bases = st.bases, g_status.similar = st.similar;
        g_statusChanged = true;
    }
    if (changes.chests >= 0) {
        const bool open = changes.chests > 0, halls = changes.chests >= 2, sight = changes.chests == 3;
        // first what is opened less, then what is opened more: none is opened in between that shouldn't be
        if (open && sight && !st.sight) SendChat("/loot sight on");
        if (open && halls != st.halls) SendChat(std::string("/loot halls ") + (halls ? "on" : "off"));
        if (open && !sight && st.sight) SendChat("/loot sight off");
        if (open != st.chests) SendChat(std::string("/loot chests ") + (open ? "on" : "off"));
        std::lock_guard<std::mutex> lock(g_lock);
        g_status.chests = open;
        if (open) g_status.halls = halls, g_status.sight = sight;
        g_statusChanged = true;
    }
#ifdef AL_DEV
    char snap[800];
    sprintf_s(snap, "{\"open\":true,\"panel\":true,\"known\":%s,\"lists\":%d,\"bosses\":%d,\"bases\":%d,\"similar\":%d,\"radius\":%g,\"mine\":%d,\"items\":%d,\"corpses\":%d,\"harvestables\":%d,\"chests\":%d,\"halls\":%d,\"sight\":%d,\"finds\":%d,\"taming\":%d,\"smash\":%d,\"salvageKnown\":%d,\"salvage\":%d,\"backpack\":%d,\"rarity\":%d,\"level\":%d,\"top\":%d,\"status\":%s}",
              st.known ? "true" : "false", st.lists, st.bosses, st.bases, st.similarKnown ? st.similar : -1, st.radius, st.mine, st.items, st.corpses, st.harvestables, st.chestsKnown ? st.chests : -1, st.hallsKnown ? st.halls : -1, st.sightKnown ? st.sight : -1, st.findsKnown ? st.finds : -1, st.tamingKnown ? st.taming : -1, st.smashKnown ? st.smash : -1, st.salvageKnown, st.salvage, st.backpackKnown ? st.backpack : -1, st.salvageRarity, st.salvageLevel, view.topLevel, JsonString(status).c_str());
    std::lock_guard<std::mutex> lock(g_lock);
    g_testSnapshot = snap;
#endif
}

#ifdef AL_DEV
// One-shot bridge diagnostic using the client's native outgoing event queue.
using DiagnosticAllocate=uint8_t*(*)(void*,uint32_t,uint32_t,uint16_t);
void TestLootEvent(uint32_t target,uint32_t offer,bool bypass, DiagnosticAllocate alloc) {
    __try {
        auto client=static_cast<uint8_t*>(GameClient()); if(!client||!alloc||!A.ask||!A.feet)return;
        auto holder=*reinterpret_cast<uint8_t**>(client+A.clientWorld);if(!holder)return;
        auto world=*reinterpret_cast<uint8_t**>(holder+8);if(!world)return;
        auto queue=*reinterpret_cast<void**>(world+0x15d18b0);if(!queue)return;
        uint32_t h=*reinterpret_cast<uint32_t*>(client+A.clientHandle);if(!h)return;
        auto event=alloc(queue,0x730ab56d,0x80,0);if(!event)return;
        memset(event+8,0,0x78);memcpy(event,client+A.clientWorld-0x18,8);
        *reinterpret_cast<uint32_t*>(event+8)=(h&0x3f)+1;
        *reinterpret_cast<uint32_t*>(event+12)=target;
        *reinterpret_cast<uint32_t*>(event+16)=offer;
        event[0x14]=1;event[0x78]=bypass?1:0;
        Log("bridge loot diagnostic: target=%u offer=%u bypass=%d",target,offer,bypass);
    } __except(EXCEPTION_EXECUTE_HANDLER){Log("bridge loot diagnostic fault");}
}
#endif

// What the game reads from a pad: nothing while the panel has it, the opening chord's button once its
// modifier is held on the play screen; hidden until released, so closing with B opens no menu.
void AutoLootPadFilter(XINPUT_GAMEPAD& pad, DWORD user)
{
    static inp::PadHide hide;
    const ULONGLONG now = GetTickCount64(); // (called whenever the game reads a pad, not in a UI pass)
    if (now < g_padPanelUntil.load()) {
        pad.wButtons = hide.Apply(pad.wButtons, user, 0xFFFF);
        pad.bLeftTrigger = pad.bRightTrigger = 0;
        pad.sThumbLX = pad.sThumbLY = pad.sThumbRX = pad.sThumbRY = 0;
        return;
    }
    uint16_t mask = 0;
    if (now < g_padPlayUntil.load()) {
        const inp::PadState state{pad.wButtons, pad.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD, pad.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD};
        mask = inp::PadHideMask(g_openPad.Get(), state) | inp::PadHideMask(g_quickPad.Get(), state);
    }
    if (now < g_padMarkUntil.load()) {
        const inp::PadState state{pad.wButtons, pad.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD, pad.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD};
        mask |= inp::PadHideMask(g_markPad.Get(), state);
    }
    pad.wButtons = hide.Apply(pad.wButtons, user, mask);
}

// The quick key: auto loot on or off for this player, without the window. A line on the screen says which.
void QuickKey(bool focused, const inp::PadState& pad, int screen)
{
    static bool was = false;
    const bool down = focused && !g_open && screen == A.screenPlaying && (inp::KeysHeld(g_keys.quick, Held) || inp::PadHeld(g_keys.quick, pad));
    bool pressed = down && !was;
    was = down;
#ifdef AL_DEV
    if (g_testQuick.exchange(false)) pressed = screen == A.screenPlaying && !g_open;
#endif
    const ULONGLONG now = frame::Now();
    if (pressed && !g_quickWanted) {
        {
            std::lock_guard<std::mutex> lock(g_lock);
            g_status = Status{}; // as it is now: it may have changed from the chat
        }
        g_quickWanted = true;
        g_quickAt = now;
        if (!SendChat("/loot")) g_quickWanted = false;
    }
    if (g_quickWanted) {
        bool known, mine;
        {
            std::lock_guard<std::mutex> lock(g_lock);
            known = g_status.known, mine = g_status.mine;
        }
        if (known) {
            g_quickWanted = false;
            SendChat(mine ? "/loot off" : "/loot on");
            std::lock_guard<std::mutex> lock(g_lock);
            g_status.mine = !mine;
            g_note = lang::T(mine ? lang::Str::QuickOff : lang::Str::QuickOn);
            g_noteAt = now;
        } else if (now - g_quickAt > kAnswerWaitMs) {
            g_quickWanted = false;
            g_note = lang::T(lang::Str::NoAnswer);
            g_noteAt = now;
        }
    }
    if (!g_note.empty() && g_panelReady) {
        const ULONGLONG age = now - g_noteAt;
        if (age > 2000 || screen != A.screenPlaying) g_note.clear();
        else panel::DrawNote(g_note.c_str(), age < 1600 ? 1.0f : (2000 - age) / 400.0f);
    }
}

// Messages at the right of the screen, each for a few seconds. With a game screen or the window open they wait, so nothing
// is missed.
template <class Piece>
struct News {
    static constexpr float kShowMs = 6000, kSoonerMs = 2500, kFadeMs = 300; // sooner: when more are waiting
    struct Shown {
        Piece piece;
        std::string name;
        float age = 0;
        float Alpha() const { return std::clamp((std::min)(age, kShowMs - age) / kFadeMs, 0.0f, 1.0f); }
        const char* Name() { return name.empty() && piece.item ? (name = picker::NameOf(piece.item)).c_str() : name.c_str(); }
    };
    std::vector<Shown> list;

    void Add(const Piece* pieces, size_t count)
    {
        for (size_t i = 0; i < count; ++i) list.push_back({pieces[i], {}, 0});
    }
    void Pass(float ms, size_t rows)
    {
        const float stay = list.size() > rows ? kSoonerMs : kShowMs;
        for (size_t i = 0; i < list.size() && i < rows; ++i) {
            list[i].age += ms;
            if (list[i].age < stay - kFadeMs || stay == kShowMs) continue;
            list[i].age = (std::max)(list[i].age, kShowMs - kFadeMs); // fades out now
        }
        std::erase_if(list, [](const Shown& s) { return s.age >= kShowMs; });
    }
};

// What was just salvaged (picture, name, rarity, level), and after it what auto loot left lying and why.
void ShowNews(int screen)
{
    static News<salvage::Done> gone;
    static News<left::Left> stays;
    static ULONGLONG last = 0;
    const bool free = screen == A.screenPlaying && !g_open;
    if (frame::First()) {
        const ULONGLONG now = frame::Now();
        const float passed = static_cast<float>((std::min<ULONGLONG>)(now - last, 100));
        last = now;
        if (screen <= 0) gone.list.clear(), stays.list.clear();
        salvage::Done mine[16];
        gone.Add(mine, arealoot::LocalSalvaged(mine, 16));
        left::Left lying[16];
        stays.Add(lying, arealoot::LocalLeft(lying, 16));
        {
            std::lock_guard<std::mutex> lock(g_lock);
            gone.Add(g_salvaged.data(), g_salvaged.size());
            stays.Add(g_leftLying.data(), g_leftLying.size());
            g_salvaged.clear(), g_leftLying.clear();
        }
        if (free && !gone.list.empty()) gone.Pass(passed, panel::kSalvageRows);
        else if (free) stays.Pass(passed, panel::kLeftRows);
    }
    if (!free || !g_panelReady) return;
    int count = 0;
    if (!gone.list.empty()) {
        panel::SalvageRow rows[panel::kSalvageRows];
        for (auto& s : gone.list) {
            if (count == panel::kSalvageRows) break;
            rows[count++] = {s.piece.item, s.Name(), s.piece.rarity, s.piece.level, s.Alpha()};
        }
        panel::DrawSalvaged(rows, count);
        return;
    }
    panel::LeftRow rows[panel::kLeftRows];
    for (auto& s : stays.list) {
        if (count == panel::kLeftRows) break;
        rows[count++] = {s.piece.item, s.Name(), s.piece.have, s.piece.limit, s.Alpha(), s.piece.find};
    }
    panel::DrawLeft(rows, count);
}

// Why auto loot left what is in the corpse or chest that is open.
void ShowWhy(int screen)
{
    if (std::string line; frame::First() && arealoot::LocalWhy(line)) ParseAnswer(line.data(), line.size());
    bool known;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        known = g_status.known && g_status.lists; // (marks::Screen's question was answered)
    }
    why::Tick(screen, known, [](const std::string& line) { if (!HostRoute(line)) SendHidden(line.c_str()); });
}

void Tick()
{
    frame::Next();
    if (frame::First()) {
        static inp::FileWatch watch;
        char ini[MAX_PATH * 3];
        strcpy_s(ini, greeneye::DataPath("autoloot.ini"));
        if (watch.Changed(ini)) {
            LoadKeys();
            kiln_controls::link.next = 0;
        }
        if (gametext::Usable() && lang::FollowGameText(&gametext::ReadId)) picker::RenewNames();
    }
    // Never leave a menu swallowing Escape after a missed key-release event.
    if (!g_open && g_captureEscape.load() && frame::Now()>=g_escapeCaptureUntil)
        g_captureEscape=false;
    if (!g_open && !g_lockedWindow && g_inputWindow && !g_captureEscape.load()) RestoreInputFilter();
    if (!g_open && g_returnToWorldUntil) {
        int current=Screen();
        if (current==A.screenPanel && frame::Now()<g_returnToWorldUntil)
            OpenScreen(A.screenPlaying);
        else g_returnToWorldUntil=0;
    }
    SafeUpdatePause(Screen());
    KilnControls(Screen());
    if (GetModuleHandleW(L"kiln-core.dll")) {
        bool known, lists;
        { std::lock_guard<std::mutex> lock(g_lock); known = g_status.known, lists = g_status.lists; }
        kiln_items::Poll(Screen(), known, lists, [](const std::string& line) { if (!HostRoute(line)) SendHidden(line.c_str()); });
    }
#ifdef AL_DEV
    g_testUiClient = ui::Client();
#endif
    bool focused = GameFocused();
    const inp::PadState& padNow = frame::Pad();
    bool down = focused && (inp::KeysHeld(g_keys.open, Held) || inp::PadHeld(g_keys.open, padNow));
    bool pressed = down && !g_keyWasDown;
    g_keyWasDown = down;
    // Only from normal play or the inventory: on any other screen (chat, a chest, a sign's
    // text...) the keys may be typing.
    int screen = Screen();
    static bool looked = false;
    if (!looked && frame::First() && ui::Client() && GameClient()) { // (the client is known a frame or two after loading)
        looked = true;
        if (GetEnvironmentVariableW(L"AUTOLOOT_SCREEN", nullptr, 0)) {
            SetEnvironmentVariableW(L"AUTOLOOT_SCREEN", nullptr);
            if (screen == A.screenPanel) OpenScreen(A.screenPlaying);
        }
    }
    g_openPad.Set(g_keys.open);
    g_quickPad.Set(g_keys.quick);
    QuickKey(focused, padNow, screen);
    Marks(screen);
    ShowNews(screen);
    ShowWhy(screen);
    if (screen == A.screenPlaying) g_padPlayUntil = GetTickCount64() + 250;
    if (pressed && !g_open && screen == A.screenPlaying)
        g_openPending = true;
    // Open when the key comes up, so its letter has already gone to the game, not the field.
    if (g_openPending && !inp::PartsHeld(g_keys.open, Held, padNow)) {
        g_openPending = false;
        if (ui::Client())
            Open();
        return;
    }
#ifdef AL_DEV
    {
        std::string command;
        { std::lock_guard<std::mutex> lock(g_lock); command.swap(g_testCommand); }
        if (!command.empty()) HostRoute("/loot " + command);
    }
    if(auto target=g_testLootTarget.exchange(0)) TestLootEvent(target,g_testLootOffer.load(),g_testLootBypass.load(),reinterpret_cast<DiagnosticAllocate>(FindUnique("48 83 EC 28 4C 8B D9 41 81 F8 00 01 00 00")));
    if (g_testPanel && g_panelReady && ui::Client()) {
        panel::DrawTest(g_testPanel);
        if (panel::Step() < 0) {
            Log("panel test: stopped at step %d", panel::Step());
            g_testPanel = 0;
        }
    }
    // The loot window only shows what the player stands at, and the game writes that once a frame. For the test a thread keeps
    // the player's own number there for up to half a minute, so the window lists the backpack.
    if (int64_t wanted = g_testWhyOpen.exchange(-1); wanted >= 0) {
        g_testWhy = static_cast<uint32_t>(wanted);
        if (wanted) {
            std::thread([client = static_cast<uint8_t*>(ui::Client())] {
                for (const ULONGLONG until = GetTickCount64() + 30000; g_testWhy.load() && GetTickCount64() < until;)
                    for (int i = 0; i < 1000; ++i) *reinterpret_cast<volatile uint32_t*>(client + A.looted) = g_testWhy.load() ? g_testWhy.load() : *reinterpret_cast<volatile uint32_t*>(client + A.looted), _mm_pause();
                g_testWhy = 0, g_testScreen = A.screenPlaying;
            }).detach();
        }
    }
    if (g_testWhy.load() && frame::First() && Screen() == A.screenPlaying) OpenScreen(A.screenLootChest);
    if (int wanted = g_testScreen.exchange(-1); wanted >= 0) {
        OpenScreen(static_cast<uint8_t>(wanted));
        Log("window: screen %d requested (bridge)", wanted);
    }
    if (frame::First() && g_testOpen.exchange(false) && !g_open && ui::Client()) {
        Open();
        return;
    }
    if (g_testClose.exchange(false))
        Close(" (bridge)");
#endif
    if (!g_open) {
#ifdef AL_DEV
        std::lock_guard<std::mutex> lock(g_lock);
        g_testSnapshot = "{\"open\":false}";
#endif
        return;
    }
    if (!ui::Client()) {
        g_openedScreen = 0;
        picker::Forget();
        g_itemsPage = false;
        Close(" (world left)");
        return;
    }
    // Escape closes the window. On the screen it opened the game takes Escape as "open the
    // system menu": that menu is closed again.
    ULONGLONG now = frame::Now();
    bool escape = GameFocused() && (inp::KeysHeld(g_keys.close, Held) || inp::PadHeld(g_keys.close, padNow));
    // Let the native text field process cancellation before abandoning its dialog.
    int dialogButton = !g_panelReady ? ui::DrawDialog(g_dialog) : -1;
    // (only in a frame's first pass: the pass that takes it draws no window)
    if (frame::First() && (g_panelEscapePressed.exchange(false) || (escape && !g_escapeWasDown))) {
        g_escapeWasDown = true;
        if (escape) g_captureEscape=true;
        if (g_itemsPage) { // one step back: the number being typed, the search, the page
            if (!picker::Escape()) LeaveItems();
            return;
        }
        if (g_openedScreen && Screen() == A.screenMenu)
            OpenScreen(A.screenPlaying);
        Close(" (Escape)");
        return;
    }
    g_escapeWasDown = escape;
    if (g_openedScreen && now - g_askedAt > 500 && Screen() != g_openedScreen) {
        // The player left the screen the window opened (Escape, or another screen's key).
        g_openedScreen = 0;
        Close(" (screen changed)");
        return;
    }
    if (g_panelReady) {
        TickPanel();
        return;
    }
#ifdef AL_DEV
    {
        std::string text;
        bool has;
        {
            std::lock_guard<std::mutex> lock(g_lock);
            has = g_testHasText;
            text = g_testText;
            g_testHasText = false;
        }
        if (has)
            ui::SetDialogText(g_dialog, text);
    }
#endif
    int button = dialogButton;
#ifdef AL_DEV
    if (int p = g_testPress.exchange(-1); p >= 0 && button < 0) {
        button = p;
        Log("window: button %d pressed (bridge)", p);
    }
#endif
    std::string field = ui::DialogText(g_dialog);
    if (field != g_lastField) {
        g_lastField = field;
        g_radiusTyped = true;
    }
    Status st;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        st = g_status;
    }
    switch (button) {
    case kButtonMine:
        SendChat(st.mine ? "/loot off" : "/loot on");
        break;
    case kButtonItems:
        SendChat(std::string("/loot items ") + (st.items ? "off" : "on"));
        break;
    case kButtonCorpses:
        SendChat(std::string("/loot corpses ") + (st.corpses ? "off" : "on"));
        break;
    case kButtonApply:
        Apply();
        break;
    case kButtonClose:
        Close("");
        return;
    default:
        break;
    }
    Refresh();
}

// Where the last fault happened (dev log): the instruction (module offset if in the game) and,
// for an access violation, the address it tried to use.
uintptr_t g_faultAt = 0, g_faultData = 0;
char g_faultStack[400];

int NoteFault(EXCEPTION_POINTERS* info)
{
    // The game's frames on the stack at the fault, as disassembly addresses.
    {
        uintptr_t gameBase = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        void* frames[48];
        USHORT n = RtlCaptureStackBackTrace(0, 48, frames, nullptr);
        int len = 0, shown = 0;
        g_faultStack[0] = 0;
        for (USHORT i = 0; i < n && shown < 18; ++i) {
            uintptr_t f = reinterpret_cast<uintptr_t>(frames[i]);
            if (f > gameBase && f < gameBase + 0x4000000) {
                len += sprintf_s(g_faultStack + len, sizeof(g_faultStack) - len, " %llx",
                                 static_cast<unsigned long long>(f - gameBase + 0x140000000));
                ++shown;
            }
        }
    }
    uintptr_t game = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    g_faultAt = reinterpret_cast<uintptr_t>(info->ExceptionRecord->ExceptionAddress);
    if (g_faultAt > game && g_faultAt < game + 0x4000000)
        g_faultAt = g_faultAt - game + 0x140000000; // as in the disassembly
    g_faultData = info->ExceptionRecord->NumberParameters >= 2 ? info->ExceptionRecord->ExceptionInformation[1] : 0;
    return EXCEPTION_EXECUTE_HANDLER;
}

void SafeTick()
{
    __try {
        Tick();
    } __except (NoteFault(GetExceptionInformation())) {
        g_open = false;
        if (g_itemsPage.exchange(false)) SetTextInput(false);
        g_capturePanelButtons=false;
        g_captureEscape=false;
        g_panelEscapePressed=false;
        ui::ReleaseDialogInput();
        ReleaseCamera();
        RestoreInputFilter();
#ifdef AL_DEV
        if (g_testPanel) {
            Log("panel test: fault (0x%08X) at step %d, switched off (at %llx, address %llx) stack:%s", GetExceptionCode(),
                panel::Step(), static_cast<unsigned long long>(g_faultAt), static_cast<unsigned long long>(g_faultData),
                g_faultStack);
            g_testPanel = 0;
            return;
        }
#endif
        Log("window: fault (0x%08X), closed", GetExceptionCode());
    }
}

// UiCommandLoop(app), every frame: remembers the app for GameClient.
void CommandLoopHook(void* app)
{
    {
        greeneye::Lease lease;
        if (lease)
            g_app = app;
    }
    g_originalLoop(app);
}

void PlayStateHook(void* self)
{
    g_originalPlayState(self);
    greeneye::Lease lease; // an older generation draws nothing
    if (lease)
        SafeTick();
}

// A function by its first bytes, or (when another mod's 12-byte jump is there) by the bytes
// that follow its patched prologue.
uint8_t* FindFunction(const char* name, const char* start, const char* after, size_t afterOffset)
{
    uint8_t* fn = FindUnique(start);
    if (!fn) {
        uint8_t* tail = FindUnique(after);
        if (tail && IsHookPatch(tail - afterOffset))
            fn = tail - afterOffset;
    }
    if (!fn)
        Log("signature not found: %s", name);
    return fn;
}

} // namespace

bool Init()
{
    if (!A.window) {
        Log("window: this game version is new to the mod (see the lines above) - no window");
        return false;
    }
    if (!ui::Init())
        return false;
    uint8_t* append = FindFunction("ChatAppend", "40 55 56 41 54 41 55 41 57 48 83 EC 30 49 8B 41 08 33 ED",
                                   "49 8B 41 08 33 ED 4D 8B F9 45 0F B6 E0 48 8B F2", 13);
    uint8_t* playState = FindFunction("doPlayStateUi", "4C 8B DC 55 49 8D AB E8 FD FF FF 48 81 EC 10 03 00 00",
                                      "48 8B 05 ?? ?? ?? ?? 48 8B 88 D0 00 00 00 48 8B 01 48 85 C0 0F 84 ?? ?? ?? ?? 4D 89 73 C8 4C 8B 70 38",
                                      18);
    // UiCommandLoop: by the code after its prologue, its start from the exe's function table (the 2026-12-01 patch
    // reordered its pushes and added a frame pointer; its first 13 bytes, which Quick Deposit patches, are still 8 pushes).
    uint8_t* loop = FindUnique("48 81 EC ?? ?? 00 00 48 8D 81 ?? ?? 03 00 48 8B F9 48 8B C8");
    if (loop)
        loop = FunctionStart(loop);
    if (!loop)
        Log("signature not found: UiCommandLoop");
    if (!append || !playState || !loop)
        return false;
    g_dispatch = reinterpret_cast<UiDispatchFn>(A.dispatch);
    if (!A.ask) Log("window: the game's chat changed in this game version: settings on another host's world can't be asked for");
    g_panelReady = panel::Init();
    panel::SetTerrainWorld(&TerrainWorld);
    panel::SetGameClient(&GameClient);
    Log("window: %s", g_panelReady ? "settings panel" : "panel unavailable, text dialog instead");
    // ChatAppend: push rbp/rsi/r12/r13/r15; sub rsp, 30h (13 bytes).
    g_originalAppend = reinterpret_cast<ChatAppendFn>(InstallHookChained(append, reinterpret_cast<void*>(&ChatAppendHook), 13));
    // doPlayStateUi: mov r11, rsp; push rbp; lea rbp, [r11-218h]; sub rsp, 310h (18 bytes).
    g_originalPlayState = reinterpret_cast<PlayStateFn>(InstallHookChained(playState, reinterpret_cast<void*>(&PlayStateHook), 18));
    if (greeneye::Host() && !inp::InstallPadFilter(greeneye::Host(), &AutoLootPadFilter))
        Log("XInput is not as expected; the game also sees the controller's Auto Loot buttons");
    // UiCommandLoop: push rbx/rbp/rsi/rdi/r12/r13/r14/r15 (13 bytes).
    g_originalLoop = reinterpret_cast<CommandLoopFn>(InstallHookChained(loop, reinterpret_cast<void*>(&CommandLoopHook), 13));
    if (g_panelReady) marks::Init(), why::Init();
    if (!g_originalAppend || !g_originalPlayState || !g_originalLoop) {
        Log("hooks: could not patch the game");
        return false;
    }
    return true;
}

void LoadKeys()
{
    // [window] in autoloot.ini, in the data folder (next to the game, or
    // greeneye\\auto-loot\\ under the Greeneye Loader).
    char ini[MAX_PATH * 3];
    strcpy_s(ini, greeneye::DataPath("autoloot.ini"));
    static void (*const log)(const char*) = [](const char* line) { Log("%s", line); };
    g_keys.open = inp::ReadIniBinding(ini, "window", "hotkey", "Shift+L, Pad:LB+B", log);
    g_keys.close = inp::ReadIniBinding(ini, "window", "close", "Esc, Pad:B", log);
    g_keys.up = inp::ReadIniBinding(ini, "window", "select_up", "NoKeys, Pad:Up", log);
    g_keys.down = inp::ReadIniBinding(ini, "window", "select_down", "NoKeys, Pad:Down", log);
    g_keys.left = inp::ReadIniBinding(ini, "window", "change_left", "NoKeys, Pad:Left", log);
    g_keys.right = inp::ReadIniBinding(ini, "window", "change_right", "NoKeys, Pad:Right", log);
    g_keys.toggle = inp::ReadIniBinding(ini, "window", "toggle", "NoKeys, Pad:A", log);
    g_keys.quick = inp::ReadIniBinding(ini, "window", "quick_toggle", "Alt+L, Pad:LB+RS", log);
    g_keys.mark = inp::ReadIniBinding(ini, "window", "mark_item", "U, Pad:LT+Y", log);
    g_keys.previous = inp::ReadIniBinding(ini, "window", "previous_category", "NoKeys, Pad:LB", log);
    g_keys.next = inp::ReadIniBinding(ini, "window", "next_category", "NoKeys, Pad:RB", log);
    g_keys.view = inp::ReadIniBinding(ini, "window", "next_view", "NoKeys, Pad:Y", log);
    g_fileKeys = g_keys;
    char language[32];
    GetPrivateProfileStringA("window", "language", "auto", language, sizeof(language), ini);
    lang::SetOverride(language);
    static std::string logged; // the file changes with every setting, the keys hardly ever
    const std::string keys = inp::BindingToText(g_keys.open) + " opens the settings window, " + inp::BindingToText(g_keys.quick) + " switches auto loot on or off, " + inp::BindingToText(g_keys.mark) + " marks an item in the backpack";
    if (keys != logged) Log("%s", (logged = keys).c_str());
}

void* CurrentClient()
{
    return GameClient();
}

void PrepareReload()
{
    // The window's empty screen is closed by a command the game takes with its next frame; one sent from here can get
    // lost, and the player would be left on it. The next generation looks after it.
    if (g_open && g_openedScreen) SetEnvironmentVariableW(L"AUTOLOOT_SCREEN", L"1");
    if (g_open)
        Close(" (reload)");
    g_openPending = false;
    g_captureEscape = false;
    RestoreInputFilter(); // the window procedure is in this generation's code
}

} // namespace window

#ifdef AL_DEV
// Dev bridge entry (called by Quick Deposit's dev bridge through GetProcAddress; in the hot
// reload build the loader exports it and forwards here):
//   "state" | "open" | "close" | "press <0-4>" | "text <radius field text>"
// Writes the window's state as JSON to out. Returns 1 if the command was understood.
extern "C" __declspec(dllexport) int AutoLootTest(const char* cmd, char* out, int size)
{
    using namespace window;
    int ok = 1;
    if (!strcmp(cmd, "free")) { // back to play from the window's own empty screen, left open by a reload
        if (!g_open && Screen() == A.screenPanel) OpenScreen(A.screenPlaying);
    } else if (!strcmp(cmd, "open"))
        g_testOpen = true;
    else if (!strcmp(cmd, "close"))
        g_testClose = true;
    else if (!strcmp(cmd, "items"))
        g_testItems = true;
    else if (!strncmp(cmd, "flicker ", 8)) {
        int every = 0, numbered = 0, sweep = 0;
        ok = sscanf_s(cmd + 8, "%d %d %d", &every, &numbered, &sweep) == 3;
        if (ok) frame::Test(every != 0, numbered != 0, sweep != 0);
    }
    else if (!strncmp(cmd, "mouse ", 6)) {
        float x = -1, y = 0;
        int frames = 0;
        ok = sscanf_s(cmd + 6, "%f %f %d", &x, &y, &frames) >= 1;
        if (ok) frame::TestMouse(x, y, frames);
    }
    else if (!strncmp(cmd, "lang ", 5)) // a language to look at, "lang auto" back
        lang::SetOverride(cmd + 5);
    else if (!strcmp(cmd, "quick"))
        g_testQuick = true;
    else if (!strncmp(cmd, "kiln", 4)) { // "kiln <path of an empty kiln-core.dll>", "kiln" alone lets go of it
        static HMODULE stand;
        if (stand) FreeLibrary(stand), stand = nullptr;
        if (cmd[4]) stand = LoadLibraryA(cmd + 5);
        Log("window: stand-in for Kiln %s", stand ? "loaded" : "gone");
    }
    else if (!strncmp(cmd, "icons", 5)) {
        std::lock_guard<std::mutex> lock(g_lock);
        g_testIcons = cmd + 5;
    }
    else if (!strncmp(cmd, "marks", 5)) { // "marks": what is marked and pointed at; "marks press": the key
        if (strstr(cmd, "press")) marks::TestPress();
        const std::string report = marks::Report();
        if (out && size > 0) strncpy_s(out, size, report.c_str(), _TRUNCATE);
        return 1;
    }
    else if (!strncmp(cmd, "whyopen ", 8)) { // "whyopen <player's entity> <1: a boss's>"; "whyopen 0" closes it
        unsigned entity = 0, boss = 0;
        ok = sscanf_s(cmd + 8, "%u %u", &entity, &boss) >= 1;
        if (ok) arealoot::TestWhy(entity, boss != 0), g_testWhyOpen = entity;
    }
    else if (!strncmp(cmd, "kept", 4)) { // "kept Bronze Sword #1125155603 x1": as if marked in Quick Deposit; "kept": no longer
        g_keptExtra = cmd[4] ? cmd + 5 : "";
        g_keptAgain = true;
    }
    else if (!strcmp(cmd, "why")) { // what keeps the things in the open loot window
        const std::string report = why::Report();
        if (out && size > 0) strncpy_s(out, size, report.c_str(), _TRUNCATE);
        return 1;
    }
    else if (!strncmp(cmd, "items ", 6)) {
        std::lock_guard<std::mutex> lock(g_lock);
        g_testPage = cmd + 6;
    }
    else if (!strncmp(cmd,"testloot ",9)) {
        unsigned target=0,offer=0,bypass=0;
        ok=sscanf_s(cmd+9,"%u %u %u",&target,&offer,&bypass)==3 && target>1023 && bypass<=1;
        if(ok){g_testLootOffer=offer;g_testLootBypass=bypass!=0;g_testLootTarget=target;}
    }
    else if (!strncmp(cmd,"command ",8)) {
        std::lock_guard<std::mutex> lock(g_lock); g_testCommand=cmd+8;
    }
    else if (!strncmp(cmd,"flameprobe ",11)) {
        int offset=-1;float factor=1;
        ok=sscanf_s(cmd+11,"%d %f",&offset,&factor)==2 && panel::ProbeFlame(offset,factor);
    }
    else if (!strncmp(cmd, "panel", 5))
        g_testPanel = atoi(cmd + 5); // "panel 3": up to step 3; "panel" or "panel 0": off
    else if (!strncmp(cmd, "names ", 6)) {
        // "names <registry hex> <type> <type> ...": component type names (dev).
        char* end = nullptr;
        void* registry = reinterpret_cast<void*>(_strtoui64(cmd + 6, &end, 16));
        std::string list = "{\"names\":{";
        bool first = true;
        while (end && *end) {
            char* next = nullptr;
            long t = strtol(end, &next, 10);
            if (next == end)
                break;
            end = next;
            char name[96] = "?";
            ecs::Name(registry, static_cast<uint16_t>(t), name, sizeof(name));
            char item[140];
            sprintf_s(item, "%s\"%ld\":\"%s\"", first ? "" : ",", t, name);
            list += item;
            first = false;
        }
        list += "}}";
        if (out && size > 0)
            strncpy_s(out, size, list.c_str(), _TRUNCATE);
        return 1;
    } else if (!strncmp(cmd, "screen ", 7))
        g_testScreen = atoi(cmd + 7);
    else if (!strncmp(cmd, "press ", 6))
        g_testPress = atoi(cmd + 6);
    else if (!strncmp(cmd, "text ", 5)) {
        std::lock_guard<std::mutex> lock(g_lock);
        g_testText = cmd + 5;
        g_testHasText = true;
    } else if (strcmp(cmd, "state") != 0)
        ok = 0;
    std::string snap;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        snap = g_testSnapshot.empty() ? "{\"open\":false}" : g_testSnapshot;
    }
    // Also where the UI client and the dispatcher's client are (for the bridge's mem/watch ops).
    char where[200];
    auto* uc = static_cast<uint8_t*>(g_testUiClient.load());
    sprintf_s(where, ",\"uiClient\":\"%p\",\"gameClient\":\"%p\",\"screen\":%d}", uc, GameClient(),
              uc && A.window ? uc[A.uiScreen] : -1);
    if (!snap.empty() && snap.back() == '}')
        snap.pop_back();
    snap += frame::Report();
    snap += where;
    if (out && size > 0)
        strncpy_s(out, size, snap.c_str(), _TRUNCATE);
    return ok;
}
#endif

