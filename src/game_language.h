#pragma once
// The language Enshrouded shows its own text in. Its Language setting (Settings > Gameplay) goes over Steam's game
// language, so Steam alone does not tell it (hshemaleh, 2026-12-25). Three of the game's own words do, wherever the
// choice is kept: each reads differently in every one of its 15 languages. More than one, so a game update that rewords
// one does not end it. The map mod has the same in its src/lang.cpp.
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace greeneye::gamelang {

constexpr int kLanguages = 15; // English, German, French, Italian, Spanish, Portuguese (Brazil), Polish, Russian,
                               // Ukrainian, Turkish, Japanese, Korean, Simplified and Traditional Chinese, Thai

// The game's own text for a text id in the language it shows now; false when it has none (yet).
using ReadFn = bool (*)(uint32_t id, char* out, size_t size);

struct Word {
    uint32_t id; // fnv1a32 of the text's 16-byte reference, the same in every language
    const char* text[kLanguages];
};
inline constexpr Word kWords[] = {
    {725466433u, {"Wooden Chest", "Holztruhe", "Coffre en bois", "Cassa di legno", "Cofre de madera", "Baú de Madeira",
                  "Drewniana skrzynia", "Деревянный сундук", "Дерев'яна скриня", "Ahşap Sandık", "木製の箱", "목재 상자",
                  "木箱子", "木製箱子", "หีบไม้"}},
    {1106807260u, {"Lever", "Hebel", "Levier", "Leva", "Palanca", "Alavanca", "Dźwignia", "Рычаг", "Важель", "Kaldıraç",
                   "レバー", "레버", "拉杆", "拉桿", "คันโยก"}},
    {2105377059u, {"Rename Altar", "Altar umbenennen", "Renommer l'autel", "Rinomina altare", "Renombrar altar",
                   "Renomear Altar", "Zmień nazwę ołtarza", "Переименовать алтарь", "Перейменувати олтар",
                   "Sunağı Yeniden Adlandır", "祭壇の名前変更", "제단 이름 변경", "重命名祭坛", "重新命名祭壇",
                   "ตั้งชื่อแท่นบูชาใหม่"}},
};

// 0 to 14 in that order; -1: no text up, or none of the words is known.
inline int Language(ReadFn read)
{
    char text[96];
    for (const Word& w : kWords) {
        if (!read(w.id, text, sizeof(text)))
            continue;
        for (int i = 0; i < kLanguages; ++i)
            if (strcmp(text, w.text[i]) == 0)
                return i;
    }
    return -1;
}

} // namespace greeneye::gamelang
