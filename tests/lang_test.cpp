// The settings' explanations in all 15 languages: every choice of a row is explained, once and in the row's order, and all
// of it fits beside the settings, with a warning under it too as far as the choices go.
#define _CRT_SECURE_NO_WARNINGS
#include <cstdarg>
#include <cstdio>
#include "../src/lang.cpp"
#include "../src/choices.h"
#include "../src/input_binds.h"

#pragma comment(lib, "user32.lib")
void Log(const char*, ...) {}

static int checks = 0, failed = 0;
static void Check(bool ok, const char* language, const char* row, const char* what, double got)
{
    ++checks;
    if (!ok) ++failed, printf("FAILED: %s %s: %s (%.0f)\n", language, row, what, got);
}

int main()
{
    using lang::Str;
    using lang::T;
    struct Row { const char* name; Str help; const char* marks; bool values = true; Str more = Str::Count; };
    const Row rows[] = {{"Auto Loot", Str::HelpMine, "-+", true, Str::QuickTip}, {"Radius", Str::HelpRadius, ""}, {"Loose Loot", Str::HelpLoose, "-+"}, {"Corpses", Str::HelpCorpses, "-+"}, {"World Chests", Str::HelpChests, "-~+"},
                        {"Smash Objects", Str::HelpBreak, "-+"}, {"Harvestables", Str::HelpHarvest, "-+"}, {"Quest Finds", Str::HelpFinds, "-+"}, {"Bosses", Str::HelpBosses, "-+"}, {"Bases", Str::HelpBases, "-~+"},
                        {"Salvage", Str::HelpSalvage, "-+~"}, {"Rarity", Str::HelpRarity, ""}, {"Level", Str::HelpLevel, "="}, {"Items", Str::HelpItems, "", false, Str::MarkTip}};
    const Str warnings[] = {Str::Asking, Str::NoAnswer, Str::ServerOff, Str::OldSettings, Str::OldServer};
    constexpr float kWidth = 560 - 2 * 70, kHeight = 1133; // panel.cpp: Explain's own numbers, and the page with all 14 rows
    float tallest = 0, widest = 0;
    for (int l = 0; l < lang::kLangs; ++l) {
        const char* code = lang::kSteamCodes[l];
        lang::SetOverride(code);
        float warning = 0;
        for (Str s : warnings) warning = (std::max)(warning, choices::kEach * wrap::Lines(T(s), kWidth, [](const std::string&) {}));
        for (const Row& row : rows) {
            std::string marks;
            float tall = 68 + choices::kEach + 12 + 22 - choices::kGap, needed = 0;
            bool remarksLast = true, empty = false, remark = false;
            choices::ForEach(T(row.help), [&](const choices::Part& p) {
                if (p.mark) marks += p.mark, remarksLast &= !remark || p.mark == '=';
                else remark = true;
                empty |= p.text.empty();
                tall += choices::kGap + choices::Tall(p, kWidth);
                if (p.mark) needed = tall;
            });
            if (row.more != Str::Count) tall += 18 + choices::kEach * wrap::Lines(T(row.more), kWidth - 200, [](const std::string&) {});
            const float room = kHeight - 62 - (row.values ? 2 * 42 + 20 : 0);
            Check(marks == row.marks, code, row.name, "not the row's choices", static_cast<double>(marks.size()));
            Check(!empty, code, row.name, "an empty line", 0);
            Check(remarksLast, code, row.name, "the remarks come after the choices", 0);
            Check(tall <= room - 10, code, row.name, "too long by", tall - room + 10);
            Check(needed <= room - 14 - warning - 10, code, row.name, "a warning hides a choice, short of", needed - (room - 24 - warning));
            tallest = (std::max)(tallest, tall);
        }
        // the message about a chest that stays shut (panel.cpp, NewsRow): the name and what there is to say beside each other
        for (Str s : {Str::ChestUnique, Str::ChestQuest}) {
            const float wide = 16 + wrap::Width(T(s)) + 34 + wrap::Width(std::string(T(Str::RowFinds)) + " · " + T(Str::Off));
            Check(wide <= 640, code, s == Str::ChestUnique ? "ChestUnique" : "ChestQuest", "too wide by", wide - 640);
            widest = (std::max)(widest, wide);
        }
        const float head = wrap::Width(T(Str::NotPicked)); // over it, and in the item details
        Check(*T(Str::NotPicked) && head <= 620, code, "NotPicked", "too wide by", head - 620);
        // why an item stays (why.cpp): as many blanks as there are words for them, nothing else a format would take
        const struct { Str text; int blanks; } reasons[] = {{Str::WhySetTo, 2}, {Str::WhyVisitor, 0}, {Str::WhyOther, 0}, {Str::WhySkipped, 0}, {Str::WhyCategory, 1}, {Str::WhyNotListed, 0},
                                                            {Str::WhyLimit, 2}, {Str::WhyGear, 2}, {Str::WhyRadius, 1}, {Str::WhyFull, 0}, {Str::WhyTaken, 0}};
        for (const auto& r : reasons) {
            int blanks = 0, percents = 0;
            for (const char* at = T(r.text); *at; ++at) percents += *at == '%', blanks += *at == '%' && at[1] == 's';
            Check(*T(r.text) && blanks == r.blanks && percents == r.blanks, code, "why an item stays", "blanks", blanks);
        }
    }
    printf("lang: %d checks, %d failed (the longest takes %.0f of %.0f, the widest message %.0f of 640)\n", checks, failed, tallest, kHeight - 62 - 104, widest);
    return failed != 0;
}
