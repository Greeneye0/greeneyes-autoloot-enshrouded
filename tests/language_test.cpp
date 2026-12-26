// The language the mod's own text is in: named in the ini, else the one the game shows its text in (its own Language setting),
// else Steam's, and followed when it changes.
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>

// Steam, as lang.cpp finds it: null while it is not up.
static const char* g_steam = nullptr;
static void* SteamApps() { return &g_steam; }
static const char* SteamLanguage(void*) { return g_steam; }
static FARPROC SteamProc(const char* name)
{
    if (!strcmp(name, "SteamAPI_SteamApps_v009")) return reinterpret_cast<FARPROC>(&SteamApps);
    if (!strcmp(name, "SteamAPI_ISteamApps_GetCurrentGameLanguage")) return reinterpret_cast<FARPROC>(&SteamLanguage);
    return nullptr;
}
#undef GetModuleHandleW
#define GetModuleHandleW(name) (g_steam ? reinterpret_cast<HMODULE>(&g_steam) : nullptr)
#define GetProcAddress(module, name) SteamProc(name)
#include "../src/lang.cpp"

static std::string g_log;
static int g_logged = 0;
void Log(const char* format, ...)
{
    char line[256];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    g_log = line, ++g_logged;
}

// The game's words as its files have them (content tables of the 2026-12-15 update), by Steam's name for the language.
struct GameWords {
    const char* code;
    const char* text[3]; // 725466433, 1106807260, 2105377059
};
static const GameWords kGame[] = {
    {"english", {"Wooden Chest", "Lever", "Rename Altar"}},
    {"german", {"Holztruhe", "Hebel", "Altar umbenennen"}},
    {"french", {"Coffre en bois", "Levier", "Renommer l'autel"}},
    {"italian", {"Cassa di legno", "Leva", "Rinomina altare"}},
    {"spanish", {"Cofre de madera", "Palanca", "Renombrar altar"}},
    {"brazilian", {"Baú de Madeira", "Alavanca", "Renomear Altar"}},
    {"polish", {"Drewniana skrzynia", "Dźwignia", "Zmień nazwę ołtarza"}},
    {"russian", {"Деревянный сундук", "Рычаг", "Переименовать алтарь"}},
    {"ukrainian", {"Дерев'яна скриня", "Важель", "Перейменувати олтар"}},
    {"turkish", {"Ahşap Sandık", "Kaldıraç", "Sunağı Yeniden Adlandır"}},
    {"japanese", {"木製の箱", "レバー", "祭壇の名前変更"}},
    {"koreana", {"목재 상자", "레버", "제단 이름 변경"}},
    {"schinese", {"木箱子", "拉杆", "重命名祭坛"}},
    {"tchinese", {"木製箱子", "拉桿", "重新命名祭壇"}},
    {"thai", {"หีบไม้", "คันโยก", "ตั้งชื่อแท่นบูชาใหม่"}},
};
static const char* g_shows = nullptr; // the language the game shows its text in; null: no text up
static int g_known = 7;               // which of the three words still read as they did (bits)
static bool GameText(uint32_t id, char* out, size_t size)
{
    static const uint32_t kIds[] = {725466433u, 1106807260u, 2105377059u};
    for (const GameWords& g : kGame)
        for (int w = 0; g_shows && !strcmp(g.code, g_shows) && w < 3; ++w)
            if (kIds[w] == id) return snprintf(out, size, "%s", g_known >> w & 1 ? g.text[w] : "reworded") > 0;
    return false;
}

static int checks = 0, failed = 0;
#define CHECK(x) do { ++checks; if (!(x)) ++failed, printf("FAILED line %d: %s (%s; %s)\n", __LINE__, #x, g_shows ? g_shows : "-", g_log.c_str()); } while (0)

static bool Look() { return lang::g_lookAt = 0, lang::FollowGameText(&GameText); }
static bool Is(const char* code) { return lang::Version(), !strcmp(lang::kSteamCodes[lang::g_lang], code); }
static void Fresh(const char* ini, const char* game, const char* steam)
{
    lang::g_gameLang = -1, lang::g_lang = 0, lang::g_decided = false;
    g_shows = game, g_steam = steam, g_known = 7;
    lang::SetOverride(ini);
}

int main()
{
    SetConsoleOutputCP(CP_UTF8);
    static_assert(sizeof(kGame) / sizeof(kGame[0]) == lang::kLangs);

    // nothing up yet: English, and not decided
    Fresh("auto", nullptr, nullptr);
    CHECK(!Look() && Is("english") && !lang::g_decided && g_logged == 0);

    // each language by the game's text, over Steam's, and still with only one of the words as it was
    for (int i = 0; i < lang::kLangs; ++i) {
        const char* other = kGame[(i + 1) % lang::kLangs].code;
        for (int known : {7, 1, 2, 4}) {
            Fresh("auto", kGame[i].code, other);
            g_known = known;
            CHECK(!Look() && Is(kGame[i].code));
            CHECK(g_log == std::string("language: ") + kGame[i].code + " (the game's text)");
            CHECK(lang::T(lang::Str{}) == lang::kTable[0][i]);
        }
        // the ini goes over both
        Fresh(kGame[i].code, other, other);
        CHECK(!Look() && Is(kGame[i].code) && g_log.find(".ini)") != std::string::npos);
        // Steam only while the game's text can't be read, or none of the words is known
        Fresh("auto", nullptr, kGame[i].code);
        CHECK(!Look() && Is(kGame[i].code) && g_log == std::string("language: ") + kGame[i].code + " (Steam: " + kGame[i].code + ")");
        Fresh("auto", other, kGame[i].code);
        g_known = 0;
        CHECK(!Look() && Is(kGame[i].code));
    }
    // Steam's languages the game has no text for; an ini value that is no language
    Fresh("auto", nullptr, "latam");
    CHECK(Is("spanish"));
    Fresh("auto", nullptr, "portuguese");
    CHECK(Is("brazilian"));
    Fresh("auto", nullptr, "danish");
    CHECK(Is("english"));
    Fresh("klingon", "thai", "german");
    CHECK(!Look() && Is("thai"));

    // Steam first, then the game's text comes up in another language: texts kept from before are made again
    Fresh("auto", nullptr, "german");
    CHECK(!Look() && Is("german"));
    unsigned version = lang::Version();
    g_shows = "french";
    CHECK(!Look() && Is("french") && lang::Version() != version);
    // the same again: nothing new, nothing logged
    version = lang::Version();
    const int logged = g_logged;
    CHECK(!Look() && Is("french") && lang::Version() == version && g_logged == logged);
    // the setting is changed while the game runs; it is looked at every two seconds, not all the time
    g_shows = "japanese";
    CHECK(!lang::FollowGameText(&GameText) && Is("french"));
    CHECK(Look() && Is("japanese") && lang::Version() != version);
    // no text up for a while: kept, Steam does not come back
    version = lang::Version(), g_shows = nullptr;
    CHECK(!Look() && Is("japanese") && lang::Version() == version);
    // named in the ini: it stays, but the game's own words among the mod's are read again
    Fresh("polish", "english", "english");
    CHECK(!Look() && Is("polish"));
    version = lang::Version(), g_shows = "turkish";
    CHECK(Look() && Is("polish") && lang::Version() != version);
    // autoloot.ini is read again whenever it was saved: "auto" goes back to the game's, and the same value changes nothing
    lang::SetOverride("auto");
    CHECK(Is("turkish"));
    version = lang::Version();
    lang::SetOverride("auto");
    CHECK(Is("turkish") && lang::Version() == version);
    printf("language: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
