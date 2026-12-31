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

// The widest piece of a text in which a line can't end: a word, or Thai up to the next mark for a line's end.
static float Longest(const std::string& text)
{
    float most = 0, now = 0;
    unsigned before = 0;
    for (size_t at = 0; at < text.size();) {
        const unsigned c = wrap::Letter(text, at);
        if (c == ' ' || c == 0x200b || c == '\n' || wrap::BreaksBefore(before, c)) now = 0;
        if (c != ' ') now += wrap::Width(c);
        most = (std::max)(most, now), before = c;
    }
    return most;
}

int main()
{
    using lang::Str;
    using lang::T;
    struct Row { const char* name; Str help; const char* marks; bool values = true; Str more = Str::Count, goesOn = Str::Count, second = Str::Count; };
    const Row rows[] = {{"Auto Loot", Str::HelpMine, "-+~", true, Str::QuickTip, Str::HelpTaming}, {"Auto Loot, older server", Str::HelpMine, "-+", true, Str::QuickTip}, {"Radius", Str::HelpRadius, ""}, {"Loose Loot", Str::HelpLoose, "-+"}, {"Corpses", Str::HelpCorpses, "-+"}, {"World Chests", Str::HelpChests, "-*~+", true, Str::Count, Str::Count, Str::HelpSight}, {"World Chests, older server", Str::HelpChests, "-~+"},
                        {"Smash Objects", Str::HelpBreak, "-+"}, {"Harvestables", Str::HelpHarvest, "-+"}, {"Quest Finds", Str::HelpFinds, "-+"}, {"Bosses", Str::HelpBosses, "-+"}, {"Bases", Str::HelpBases, "-~+"},
                        {"Salvage", Str::HelpSalvage, "-+~"}, {"Rarity", Str::HelpRarity, ""}, {"Level", Str::HelpLevel, "="}, {"Items", Str::HelpItems, "", false, Str::MarkTip}};
    const Str warnings[] = {Str::Asking, Str::NoAnswer, Str::ServerOff, Str::OldSettings, Str::OldServer};
    constexpr float kWidth = 560 - 2 * 70, kHeight = 1133; // panel.cpp: Explain's own numbers, and the page with all 14 rows
    float tallest = 0, widest = 0;
    for (int l = 0; l < lang::kLangs; ++l) {
        const char* code = lang::kSteamCodes[l];
        lang::SetOverride(code);
        float warning = 0;
        for (Str s : warnings) Check(Longest(T(s)) <= kWidth, code, "a warning", "a word is cut, too wide by", Longest(T(s)) - kWidth);
        for (const Row& row : rows)
            if (row.more != Str::Count) Check(Longest(T(row.more)) <= kWidth - 200, code, row.name, "a word of its key's text is cut, too wide by", Longest(T(row.more)) - kWidth + 200);
        for (Str s : warnings) warning = (std::max)(warning, choices::kEach * wrap::Lines(T(s), kWidth, [](const std::string&) {}));
        for (const Row& row : rows) {
            std::string marks;
            float tall = 68 + choices::kEach + 12 + 22 - choices::kGap, needed = 0;
            bool remarksLast = true, empty = false, remark = false;
            std::string help = T(row.help) + (row.goesOn == Str::Count ? std::string() : std::string("\n") + T(row.goesOn));
            if (row.second != Str::Count) help.insert(help.find('\n'), std::string("\n") + T(row.second));
            choices::ForEach(help.c_str(), [&](const choices::Part& p) {
                if (p.mark) marks += p.mark, remarksLast &= !remark || p.mark == '=';
                else remark = true;
                empty |= p.text.empty();
                const float line = kWidth - (p.mark ? choices::kIndent : 0);
                Check(Longest(p.text) <= line, code, row.name, "a word is cut, too wide by", Longest(p.text) - line);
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
        const float rests = 16 + wrap::Width(T(Str::WhyTaming)) + 34; // the message that it rests, with nothing at its right
        Check(rests <= 640, code, "WhyTaming", "too wide by", rests - 640);
        widest = (std::max)(widest, rests);
        // the third choice of a row has the room between the selector's arrows; the ones seen in game set the measure
        float room = 0;
        for (Str s : {Str::ChestsOutside, Str::BasesSimilar, Str::SalvageAll}) room = (std::max)(room, wrap::Width(T(s)));
        if (wrap::Width(T(Str::TamingToo)) > room) printf("note: %s: \"%s\" is %.0f wide, the other rows' choices up to %.0f\n", code, T(Str::TamingToo), wrap::Width(T(Str::TamingToo)), room);
        if (wrap::Width(T(Str::ChestsSight)) > room) printf("note: %s: \"%s\" is %.0f wide, the other rows' choices up to %.0f\n", code, T(Str::ChestsSight), wrap::Width(T(Str::ChestsSight)), room);
        // the item page: the row about messages has a half for its name and one for its choices, and the foot is as wide as that and a bit
        constexpr float kHalf = (1452 - 40) / 2.0f, kFoot = 1452 - 355.5f - 20;
        Check(wrap::Width(T(Str::TellRow)) <= kHalf - 8, code, "TellRow", "too wide by", wrap::Width(T(Str::TellRow)) - kHalf + 8);
        for (Str s : {Str::TellAlways, Str::TellSession, Str::TellOnce, Str::Never}) Check(*T(s) && wrap::Width(T(s)) <= kHalf - 80, code, "how often", "too wide by", wrap::Width(T(s)) - kHalf + 80);
        Check(wrap::Width(T(Str::TellAgain)) <= kFoot, code, "TellAgain", "too wide by", wrap::Width(T(Str::TellAgain)) - kFoot);
        const float head = wrap::Width(T(Str::NotPicked)); // over it, and in the item details
        Check(*T(Str::NotPicked) && head <= 620, code, "NotPicked", "too wide by", head - 620);
        // why an item stays (why.cpp): as many blanks as there are words for them, nothing else a format would take
        const struct { Str text; int blanks; } reasons[] = {{Str::WhySetTo, 2}, {Str::WhyVisitor, 0}, {Str::WhyOther, 0}, {Str::WhySkipped, 0}, {Str::WhyCategory, 1}, {Str::WhyNotListed, 0},
                                                            {Str::WhyLimit, 2}, {Str::WhyGear, 2}, {Str::WhyRadius, 1}, {Str::WhyFull, 0}, {Str::WhyTaken, 0}, {Str::WhyTaming, 0}};
        for (const auto& r : reasons) {
            int blanks = 0, percents = 0;
            for (const char* at = T(r.text); *at; ++at) percents += *at == '%', blanks += *at == '%' && at[1] == 's';
            Check(*T(r.text) && blanks == r.blanks && percents == r.blanks, code, "why an item stays", "blanks", blanks);
        }
    }
    printf("lang: %d checks, %d failed (the longest takes %.0f of %.0f, the widest message %.0f of 640)\n", checks, failed, tallest, kHeight - 62 - 104, widest);
    return failed != 0;
}
