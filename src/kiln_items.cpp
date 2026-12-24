#include "kiln_items.h"
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <vector>
#include "frame.h"
#include "lang.h"
#include "picker.h"

namespace kiln_items {
namespace {

constexpr DWORD kBytes = 65536, kWishes = 64, kText = 4096;
struct Header {                   // the ints at the start, each written by one side only
    volatile LONG ready;          // the page's: 1
    volatile LONG looking;        // the page's: GetTickCount64's low half, each time it is drawn
    volatile LONG wish;           // the page's: counts what the player did
    volatile LONG wishBytes;      // the page's
    volatile LONG done;           // ours: the last wish seen to
    volatile LONG serial;         // ours: odd while the text is being written
    volatile LONG state;          // ours: 1 no world, picker::RemoteState, 5 an older Auto Loot on the server
    volatile LONG textBytes;      // ours
};
enum { kNoWorld = 1, kOldServer = 5 };

// The page's words, in the mod's 15 languages.
std::string Words()
{
    using lang::Str;
    static constexpr struct { const char* key; Str text; } kWords[] = {
        {"title", Str::ItemsButton}, {"pick", Str::WhatToPick}, {"skip", Str::AllExcept}, {"only", Str::OnlyThese}, {"skiplist", Str::ListSkip},
        {"onlylist", Str::ListTake}, {"full", Str::AtLimit}, {"search", Str::Search}, {"nothing", Str::NothingFound}, {"add", Str::AddItem}, {"addkind", Str::AddCategory}, {"remove", Str::Remove}, {"emptyskip", Str::EmptySkip}, {"emptyonly", Str::EmptyOnly},
        {"limits", Str::OwnLimits}, {"limithelp", Str::OwnLimitsHelp}, {"none", Str::NoLimit}, {"default", Str::Default}, {"noworld", Str::EnterWorld},
        {"asking", Str::Asking}, {"noanswer", Str::NoAnswer}, {"old", Str::OldServer}};
    std::string out;
    for (const auto& w : kWords) out += std::string("text ") + w.key + " " + lang::T(w.text) + "\n";
    return out;
}

} // namespace

void Poll(int screen, bool serverKnown, bool lists, void (*send)(const std::string& line))
{
    static bool inWorld = false;
    if (screen <= 0 && inWorld) picker::Forget(); // the next world's list is another one
    inWorld = screen > 0;
    static ULONGLONG next = 0;
    const ULONGLONG now = frame::Now();
    if (!frame::First() || now < next) return;
    next = now + 250;
    char name[96];
    sprintf_s(name, "Local\\Greeneye.auto-loot.Items.1.%lu", GetCurrentProcessId());
    HANDLE map = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, name);
    if (!map) {
        next = now + 1000;
        return;
    }
    if (auto* bytes = static_cast<char*>(MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, kBytes))) {
        auto* h = reinterpret_cast<Header*>(bytes);
        const LONG wish = h->wish;
        const bool looking = h->ready == 1 && static_cast<DWORD>(GetTickCount64()) - static_cast<DWORD>(h->looking) < 1500;
        if (looking || (h->ready == 1 && wish != h->done)) {
            next = now + 40;
            std::vector<std::string> wishes;
            if (wish != h->done) {
                const LONG size = h->wishBytes;
                std::string all(bytes + kWishes, size > 0 && size <= static_cast<LONG>(kText - kWishes) ? size : 0);
                for (size_t at = 0; at < all.size();) {
                    const size_t end = std::min(all.find('\n', at), all.size());
                    if (end > at) wishes.push_back(all.substr(at, end - at));
                    at = end + 1;
                }
            }
            LONG state = kNoWorld;
            std::string list;
            if (screen > 0 && serverKnown && !lists) state = kOldServer;
            else if (screen > 0) {
                picker::Output out;
                state = picker::Remote(wishes, out, list);
                for (const std::string& line : out.lines) send(line);
            }
            static std::string text, shown;
            text = Words() + list;
            if (state == picker::kThere) text += picker::KindLines() + picker::KnownLoot(); // last: what does not fit is only a suggestion
            if (text.size() > kBytes - kText) text.resize(text.rfind('\n', kBytes - kText - 1) + 1);
            if (h->serial == 0 || h->state != state || text != shown) {
                InterlockedIncrement(&h->serial);
                memcpy(bytes + kText, text.data(), text.size());
                h->textBytes = static_cast<LONG>(text.size());
                h->state = state;
                InterlockedIncrement(&h->serial);
                shown = text;
            }
            InterlockedExchange(&h->done, wish);
        }
        UnmapViewOfFile(bytes);
    }
    CloseHandle(map);
}

} // namespace kiln_items
