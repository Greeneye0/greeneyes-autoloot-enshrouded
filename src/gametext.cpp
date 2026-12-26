// (moved out of picker.cpp: the settings page shows the game's words for rarities)
#include <windows.h>
#include <cctype>
#include <cstring>
#include "filters.h"
#include "gametext.h"
#include "layout_table.h"
#include "ui.h"

namespace gametext {

using al_layout::A;

namespace {
struct GameText {
    const char* utf8;
    size_t len;
    uint64_t hash;
};
} // namespace

// The game's text lookup reads its tables through a pointer that is only set while the UI is built.
bool Usable()
{
    __try {
        return A.locaText && A.root && *A.root && *reinterpret_cast<void**>(static_cast<uint8_t*>(*A.root) + 0xd0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Read(const uint8_t* ref, char* out, size_t size)
{
    uint32_t id = 0x811c9dc5u;
    __try {
        for (size_t i = 0; i < 16; ++i) id = (id ^ ref[i]) * 0x1000193u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return ReadId(id, out, size);
}

bool ReadId(uint32_t id, char* out, size_t size)
{
    GameText t{"", 0, 0xcbf29ce484222325ull};
    __try {
        reinterpret_cast<GameText* (*)(GameText*, uint32_t)>(A.locaText)(&t, id);
        if (!t.utf8 || !t.len || t.len >= size) return false;
        memcpy(out, t.utf8, t.len);
        out[t.len] = 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    // the game marks some names for its own UI: "<lorename>Pikemead</lorename>'s Bulwark"
    char* w = out;
    for (const char* r = out; *r;) {
        if (*r == '<') {
            const char* e = r + 1;
            while (e - r < 32 && (isalpha(static_cast<unsigned char>(*e)) || *e == '/')) ++e;
            if (*e == '>' && e > r + 1) {
                r = e + 1;
                continue;
            }
        }
        *w++ = *r++;
    }
    *w = 0;
    return w != out;
}

std::string Rarity(int rarity)
{
    if (rarity < 0 || rarity > 4) return {};
    char text[64];
    const uint8_t* bundle = ui::Assets();
    if (A.rarities && bundle && Usable() && Read(bundle + A.rarityWords[rarity], text, sizeof(text))) return text;
    std::string word = filters::kRarityNames[rarity];
    word[0] = static_cast<char>(toupper(static_cast<unsigned char>(word[0])));
    return word;
}

} // namespace gametext
