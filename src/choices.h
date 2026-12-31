#pragma once
// The explanation of a settings row (lang.cpp, Help...): one line for each choice, begun with its mark, then what holds
// whatever is chosen. No game code in here (tests/lang_test.cpp).
//   -  Off    ~  the third choice (Not in Halls, Harvest Similar, Backpack Too)    *  a fourth (In Sight)    +  On
//   =  the end of a slider that stands for any level
#include <string>
#include "text_wrap.h"

namespace choices {

constexpr float kEach = 34;    // a line of text
constexpr float kIndent = 20;  // of a choice, beside the mark on the one that is set
constexpr float kGap = 14;     // between two of them

struct Part {
    char mark; // 0: not a choice
    std::string text;
};

inline float Tall(const Part& part, float width)
{
    return kEach * ((part.mark ? 1 : 0) + wrap::Lines(part.text, width - (part.mark ? kIndent : 0), [](const std::string&) {}));
}

template <class Each>
void ForEach(const char* help, Each each)
{
    for (const char* at = help; *at;) {
        const char* end = at;
        while (*end && *end != '\n') ++end;
        const bool choice = *at == '-' || *at == '~' || *at == '*' || *at == '+' || *at == '=';
        each(Part{choice ? *at : '\0', std::string(at + choice, end)});
        at = *end ? end + 1 : end;
    }
}

} // namespace choices
