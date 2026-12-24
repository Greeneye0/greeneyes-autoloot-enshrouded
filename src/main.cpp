// Auto Loot for Enshrouded: the Greeneye Loader's greeneye\auto-loot\auto-loot.dll, or standalone as
// a dinput8.dll proxy.
//   Next to enshrouded_server.exe (the dedicated server): retunes the server's own nearby-loot
//   system so every player picks up loot (and optionally searches corpses) within a set radius;
//   settings in autoloot.ini and the /loot chat command.
//   Next to enshrouded.exe (a player's game): the Auto Loot window (Shift+L), which shows and
//   changes the server's settings through the same /loot commands.
#include <windows.h>
#include <cstring>
#include "input_binds.h"
#include "game_hints.h"
#include "arealoot.h"
#include "chat.h"
#include "kiln_controls.h"
#include "layout_table.h"
#include "log.h"
#include "scan.h"
#include "window.h"
#include "greeneye.h"

#define AL_VERSION "1.3.0"

bool LoadProxyTargets();

static int g_side = 0;

// Where the mod reads the game: through the loader, or (standalone) the running exe itself.
static void ResolveLayout(bool server)
{
    static auto log = [](const char* line) { Log("%s", line); };
    layout::Source source;
    if (const GreeneyeHost* host = greeneye::Host()) {
        source = layout::GameSource(host, log);
    } else {
        source.base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(source.base + reinterpret_cast<IMAGE_DOS_HEADER*>(source.base)->e_lfanew);
        source.size = nt->OptionalHeader.SizeOfImage;
        source.find = [](const char* pattern) { return FindUnique(pattern); };
        source.read = [](const void* p, void* out, size_t n) { memcpy(out, p, n); };
        source.log = log;
    }
    layout::Table table(source, "Auto Loot");
    server ? al_layout::ResolveServer(table) : al_layout::ResolveClient(table);
}

static void StartServer()
{
    Log("Greeneye's Autoloot " AL_VERSION " loaded (server)");
    ResolveLayout(true);
    // Patch now, before the server's code runs, so it never races a running frame.
    if (!arealoot::Start()) {
        Log("inactive: this server version is not supported");
        return;
    }
    if (!chat::Init())
        Log("chat commands unavailable; edit autoloot.ini instead");
    Log("ready");
}


static void StartGame()
{
    Log("Greeneye's Autoloot " AL_VERSION " loaded (game)");
    ResolveLayout(false);
    // The host part as on a dedicated server: it only acts while this game hosts the world
    // (offline or hosted); on someone else's server the game runs no server code.
    if (arealoot::Start()) {
        chat::SetGameClient(&window::CurrentClient);
        if (!chat::Init())
            Log("chat commands unavailable in a hosted world");
    } else {
        Log("host part inactive: this game version is not supported");
    }
    greeneye::hints::Init(greeneye::Host()); // the game's key tips, for the window
    window::LoadKeys();
    if (!window::Init())
        Log("window inactive: this game version is not supported");
}

// Starts Auto Loot once per process: the standalone dinput8.dll and the Greeneye Loader's copy
// may both be installed, and the first to start wins. A hot reload (Greeneye Loader) belongs to
// the copy that already claimed it.
static bool StartAutoLoot(int side, const GreeneyeHost* host = nullptr)
{
    if (!greeneye::ClaimProcess(L"AutoLoot", host))
        return false;
    const bool reload = host && greeneye::HostHasHooks(host) && host->generation > 1;
    LogInit(reload);
    if (reload)
        Log("hot reload: generation %u", host->generation);
    if (side == kGreeneyeServer)
        StartServer();
    else
        StartGame();
    return true;
}

// Greeneye Loader (greeneye\auto-loot\auto-loot.dll, on the dedicated server and in the game):
// autoloot.ini and autoloot.log live in that folder; an existing autoloot.ini moves there from
// the exe's folder once.
GREENEYE_MOD_START
{
    if (!greeneye::HostOk(host))
        return false;
    greeneye::UseHost(host); // API 2: hooks through the loader, so it can reload Auto Loot
    if (greeneye::Host())
        arealoot::UseKept(host);
    // Kiln runs the DLL from its versioned library: the settings and the players' item lists stay beside the game.
    greeneye::SetDataDir(kiln_controls::Storage(host->modDir, "auto-loot"));
    greeneye::Migrate("autoloot.ini");
    kiln_controls::Import(L"autoloot.ini");
    kiln_controls::Import(L"autoloot-items.txt");
    g_side = host->side;
    return StartAutoLoot(host->side, host);
}

// Hot reload: the game closes the window first; the server has nothing to put away.
static bool HotPrepare()
{
    if (g_side == kGreeneyeClient)
        window::PrepareReload();
    return true;
}
static bool HotReady()
{
    return true;
}
static void HotResume() {}
static const GreeneyeHot kHot = {sizeof(GreeneyeHot), &HotPrepare, &HotReady, &HotResume};
GREENEYE_MOD_HOT
{
    return &kHot;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID)
{
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    DisableThreadLibraryCalls(instance);
    // Under any other name this is the Greeneye Loader's copy, started by GreeneyeModStart.
    if (!greeneye::LoadedAs(instance, L"dinput8.dll"))
        return TRUE;
    if (!LoadProxyTargets())
        return FALSE;

    // Only act inside the server or the game, not tools that happen to load dinput8.dll here.
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    _wcslwr_s(exe);
    greeneye::UseGameDirForData();
    if (wcsstr(exe, L"\\enshrouded_server.exe"))
        StartAutoLoot(kGreeneyeServer);
    else if (wcsstr(exe, L"\\enshrouded.exe"))
        StartAutoLoot(kGreeneyeClient);
    return TRUE;
}
