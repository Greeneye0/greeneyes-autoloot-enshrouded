#pragma once
// Breaking a text into lines for the game's small text, whose letters have no widths we can ask for: about how wide each
// is, in UI units. Whole words where there are spaces; between any two letters where there are none (Chinese, Japanese).
// Thai has no spaces between words: \u200b in a text is a place where a line may end, and is not drawn.
// No game code in here (AutoLoot/tests/wrap_test.cpp).
#include <cstring>
#include <string>

namespace wrap {

inline unsigned Letter(const std::string& s, size_t& at) // reads one, at moves on
{
    const auto c = static_cast<unsigned char>(s[at++]);
    int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    unsigned v = more == 3 ? c & 7u : more == 2 ? c & 15u : more == 1 ? c & 31u : c;
    for (; more && at < s.size() && (static_cast<unsigned char>(s[at]) & 0xc0) == 0x80; --more) v = v << 6 | (static_cast<unsigned char>(s[at++]) & 63u);
    return v;
}

inline bool Thai(unsigned c) { return c >= 0xe00 && c < 0xe80; }
inline bool OnTop(unsigned c) { return c == 0xe31 || (c >= 0xe34 && c <= 0xe3a) || (c >= 0xe47 && c <= 0xe4e); } // Thai signs above or below a letter

inline float Width(unsigned c)
{
    if (OnTop(c) || c == 0x200b) return 0;
    if (Thai(c)) return 13;
    if (c >= 0x1100) return 25;
    if (c >= 0x80) return 15;
    if (c && strchr(" ilI.,'ft", static_cast<int>(c))) return 8;
    if (c && strchr("MWwm", static_cast<int>(c))) return 21;
    return 14;
}

inline float Width(const std::string& s)
{
    float w = 0;
    for (size_t at = 0; at < s.size();) w += Width(Letter(s, at));
    return w;
}

// May a line end before this letter, where there is no space? Not before what closes a phrase, nor inside a word that
// is written with spaces or a Thai one.
inline bool BreaksBefore(unsigned before, unsigned c)
{
    auto wide = [](unsigned v) { return v >= 0x2e80 && !(v >= 0xac00 && v < 0xd7b0); }; // Chinese and Japanese, not Korean
    if (!wide(before) && !wide(c)) return false;
    for (unsigned closing : {0x3001u, 0x3002u, 0xff0cu, 0xff1au, 0xff1bu, 0xff01u, 0xff1fu, 0xff09u, 0x300du, 0x30fcu, 0x30c3u, 0x3063u}) // 、。，：；！？）」ーッっ
        if (c == closing) return false;
    return true;
}

inline std::string Shown(std::string s) // without the marks for a line's end
{
    for (size_t at; (at = s.find("\xe2\x80\x8b")) != std::string::npos;) s.erase(at, 3);
    return s;
}

// Calls emit(line) for every line; returns how many.
template <class Emit>
int Lines(const std::string& text, float width, Emit emit)
{
    int lines = 0;
    size_t start = 0;
    while (start < text.size()) {
        size_t at = start, end = start, next = start; // the last place to break: the line's end, and where the next begins
        float used = 0;
        unsigned before = 0;
        bool whole = true;
        while (at < text.size()) {
            size_t after = at;
            const unsigned c = Letter(text, after);
            if (c == ' ' || c == '\n' || c == 0x200b) end = at, next = after;
            else if (before && before != ' ' && BreaksBefore(before, c)) end = next = at;
            if (c == '\n') {
                whole = false;
                break;
            }
            if (used + Width(c) > width && at > start && c != ' ') {
                if (end == start) end = next = at; // one word wider than the line
                whole = false;
                break;
            }
            used += Width(c);
            before = c;
            at = after;
        }
        if (whole) end = next = text.size();
        emit(Shown(text.substr(start, end - start)));
        ++lines;
        start = next;
        while (start < text.size() && text[start] == ' ') ++start;
    }
    return lines;
}

} // namespace wrap
