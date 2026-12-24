#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <map>
#include <mutex>
#include "greeneye.h"
#include "itemdb.h"
#include "lists.h"
#include "log.h"
#include "picker_model.h"

namespace lists {
namespace {

std::mutex g_lock;
filters::Store g_store;
std::map<uint64_t, std::shared_ptr<const filters::Player>> g_shared; // copies the looting reads without the lock
filters::Looting g_usual;   // under g_lock
std::atomic<uint32_t> g_serial{1};
FILETIME g_written{};       // the file's time as last read or written
bool g_unreadable = false;  // the file is there but could not be read: never written over
constexpr size_t kLineBytes = 900; // a chat line holds 0x400

std::string Path()
{
    return greeneye::DataPath("autoloot-items.txt");
}

bool FileTime(FILETIME& out)
{
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExA(Path().c_str(), GetFileExInfoStandard, &data)) return false;
    out = data.ftLastWriteTime;
    return true;
}

// Under g_lock.
void Read()
{
    g_unreadable = false;
    FILETIME time{};
    if (!FileTime(time)) return; // no file yet
    HANDLE file = CreateFileA(Path().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    std::string text;
    LARGE_INTEGER size{};
    bool ok = file != INVALID_HANDLE_VALUE && GetFileSizeEx(file, &size) && size.QuadPart < (16 << 20);
    if (ok) {
        text.resize(static_cast<size_t>(size.QuadPart));
        DWORD got = 0;
        ok = text.empty() || (ReadFile(file, text.data(), static_cast<DWORD>(text.size()), &got, nullptr) && got == text.size());
    }
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    if (!ok) {
        g_unreadable = true;
        Log("lists: autoloot-items.txt could not be read; changes are kept until the restart but not saved");
        return;
    }
    g_written = time;
    g_store.Parse(text);
    g_shared.clear();
    ++g_serial;
    Log("lists: %zu players have an item list", g_store.players.size());
}

// Under g_lock: next to the file first, then in its place, so a crash leaves the old or the new list, never half of one.
void Save()
{
    if (g_unreadable) return;
    const std::string text = g_store.Text([](bool category, uint32_t id) {
        char name[128];
        return !category && itemdb::DebugName(id, name, sizeof(name)) ? std::string(name) : std::string();
    });
    const std::string path = Path(), part = path + ".tmp";
    HANDLE file = CreateFileA(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD wrote = 0;
    const bool ok = file != INVALID_HANDLE_VALUE && WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &wrote, nullptr) &&
                    wrote == text.size();
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    if (!ok || !MoveFileExA(part.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        Log("lists: autoloot-items.txt could not be written (error %lu)", GetLastError());
        return;
    }
    FileTime(g_written);
}

// Under g_lock. How many tokens were not understood.
int Change(uint64_t account, std::string_view tokens)
{
    filters::Player& p = g_store.players[account];
    const int bad = filters::EditAll(p, tokens);
    if (p.Empty()) g_store.players.erase(account);
    g_shared.erase(account);
    ++g_serial;
    Log("lists: account %llX: %.*s%s", static_cast<unsigned long long>(account), static_cast<int>(tokens.size() < 200 ? tokens.size() : 200),
        tokens.data(), bad ? " (some of it not understood)" : "");
    Save();
    return bad;
}

} // namespace

void Set(uint64_t account, std::string_view tokens)
{
    if (!account) return;
    std::lock_guard<std::mutex> lock(g_lock);
    Change(account, tokens);
}

void Load()
{
    std::lock_guard<std::mutex> lock(g_lock);
    Read();
}

void Watch()
{
    static std::atomic<ULONGLONG> next{0};
    const ULONGLONG now = GetTickCount64();
    ULONGLONG due = next.load();
    if (now < due || !next.compare_exchange_strong(due, now + 5000)) return;
    std::lock_guard<std::mutex> lock(g_lock);
    FILETIME time{};
    if (FileTime(time) && CompareFileTime(&time, &g_written) != 0) Read();
}

std::shared_ptr<const filters::Player> Of(uint64_t account)
{
    static const auto kNone = std::make_shared<const filters::Player>();
    std::lock_guard<std::mutex> lock(g_lock);
    auto have = g_store.players.find(account);
    if (!account || have == g_store.players.end()) return kNone;
    auto& shared = g_shared[account];
    if (!shared) shared = std::make_shared<const filters::Player>(have->second);
    return shared;
}


void SetUsual(const filters::Looting& usual)
{
    std::lock_guard<std::mutex> lock(g_lock);
    g_usual = usual;
}

filters::Looting Usual()
{
    std::lock_guard<std::mutex> lock(g_lock);
    return g_usual;
}

int64_t Judge::Have(uint32_t item) const
{
    int64_t n = 0;
    if (bag)
        if (auto it = bag->items.find(item); it != bag->items.end()) n += it->second;
    if (bases) n += bases->InStorage(item);
    return n;
}

bool Judge::InBag(uint32_t item, uint32_t amount) const
{
    if (!bag) return false;
    const auto it = bag->items.find(item);
    return it != bag->items.end() && it->second && it->second >= amount;
}

bool Judge::Takes(uint32_t item, const filters::Piece& piece) const
{
    if (!item) return true;
    const int kind = itemdb::Kind(item);
    return filters::Takes(*rules, item, kind, kind == filters::kMoney, Have(item), limit) && !filters::LeavesGear(*rules, kind, piece);
}

std::shared_ptr<const Judge> JudgeFor(uint64_t* ctx, uint64_t account, uint32_t player)
{
    auto j = std::make_shared<Judge>();
    j->rules = Of(account);
    j->how = filters::With(j->rules->choices, Usual());
    j->bag = stock::BagOf(ctx, player, account);
    j->bases = stock::AllBases();
    j->limit = filters::kDefaultLimit;
    j->account = account;
    return j;
}

bool Command(std::string_view args, uint64_t account, std::vector<std::string>& answers)
{
    args = filters::Store::Trim(args);
    const size_t space = args.find(' ');
    const std::string_view word = args.substr(0, space), rest = space == std::string_view::npos ? std::string_view() : args.substr(space + 1);
    const bool list = word == "list", set = word == "set", count = word == "count", full = word == "full";
    if (!list && !set && !count && !full) return false;
    if (!account) {
        answers.push_back("[Auto Loot] could not tell who you are; try again in a moment.");
        return true;
    }
    if (count || full) {
        // as of the last look at the player's bags, which a question like this keeps going (SystemBody)
        stock::Ask(account);
        const auto bag = stock::LastBag(account);
        const auto bases = stock::AllBases();
        Judge j;
        j.bag = bag, j.bases = bases;
        if (full) { // everything that stays because the player has enough of it
            std::vector<std::string> pairs;
            const auto rules = Of(account);
            auto look = [&](uint32_t item) {
                const int64_t have = j.Have(item);
                if (picker_model::AtLimit(*rules, item, itemdb::Kind(item), have, filters::kDefaultLimit)) pairs.push_back(std::to_string(item) + ":" + std::to_string(have));
            };
            if (bag && bases) {
                for (const auto& [item, n] : bag->items) look(item);
                for (const auto& [item, n] : bases->items)
                    if (!bag->items.count(item)) look(item);
                answers = filters::Lines("[Auto Loot] full ", pairs, kLineBytes);
            } else {
                answers.push_back("[Auto Loot] full ?"); // not counted yet
            }
            return true;
        }
        std::string line = std::string("[Auto Loot] count ") + (bag && bases ? "ok" : "?");
        for (size_t at = 0; at < rest.size() && line.size() < kLineBytes;) {
            size_t end = rest.find(' ', at);
            if (end == std::string_view::npos) end = rest.size();
            uint64_t id = 0;
            if (filters::detail::Number(rest.substr(at, end - at), 0xffffffffu, id) && id)
                line += " " + std::to_string(id) + ":" + std::to_string(j.Have(static_cast<uint32_t>(id)));
            at = end + 1;
        }
        answers.push_back(line);
        return true;
    }
    std::lock_guard<std::mutex> lock(g_lock);
    if (set) {
        const int bad = Change(account, rest);
        answers.push_back(bad ? "[Auto Loot] set " + std::to_string(bad) + " not understood" : "[Auto Loot] set ok");
        return true;
    }
    auto it = g_store.players.find(account);
    const filters::Player none;
    char prefix[48];
    snprintf(prefix, sizeof(prefix), "[Auto Loot] list %u ", g_serial.load());
    answers = filters::Lines(prefix, filters::Tokens(it == g_store.players.end() ? none : it->second, filters::kDefaultLimit), kLineBytes);
    return true;
}

} // namespace lists
