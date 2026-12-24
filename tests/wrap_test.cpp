#include <cstdio>
#include <initializer_list>
#include <vector>
#include "../src/text_wrap.h"

static int checks = 0, failed = 0;
static void Check(bool ok, const char* what)
{
    ++checks;
    if (!ok) ++failed, printf("FAILED: %s\n", what);
}
static std::vector<std::string> Of(const std::string& s, float w)
{
    std::vector<std::string> out;
    const int n = wrap::Lines(s, w, [&](const std::string& l) { out.push_back(l); });
    Check(n == static_cast<int>(out.size()), "as many lines as it says");
    return out;
}

int main()
{
    using V = std::vector<std::string>;
    Check(Of("", 100).empty(), "nothing is no line");
    Check(Of("one", 100) == V{"one"}, "a short text is one line");
    Check(Of("aaa bbb ccc", 100) == V({"aaa bbb", "ccc"}), "whole words");
    Check(Of("aaa\nbbb", 1000) == V({"aaa", "bbb"}), "a line break of the text's own");
    Check(Of("aaaaaaaaaa", 70) == V({"aaaaa", "aaaaa"}), "a word wider than the line is cut");
    Check(Of("aaaaa bb", 70) == V({"aaaaa", "bb"}), "the space that no longer fits is dropped");
    // Japanese: between letters, but never a line that begins with a full stop
    Check(Of("\xE8\x87\xAA\xE5\x8B\x95\xE5\x9B\x9E\xE5\x8F\x8E", 60) == V({"\xE8\x87\xAA\xE5\x8B\x95", "\xE5\x9B\x9E\xE5\x8F\x8E"}), "Japanese between letters");
    Check(Of("\xE8\x87\xAA\xE5\x8B\x95\xE3\x80\x82", 50) == V({"\xE8\x87\xAA", "\xE5\x8B\x95\xE3\x80\x82"}), "no full stop at a line's start");
    // Korean and Thai: at spaces
    Check(Of("\xEC\x9E\x90\xEB\x8F\x99 \xED\x9A\x8D\xEB\x93\x9D", 80) == V({"\xEC\x9E\x90\xEB\x8F\x99", "\xED\x9A\x8D\xEB\x93\x9D"}), "Korean at spaces");
    Check(Of("aaaa\xE2\x80\x8B" "bbbb", 70) == V({"aaaa", "bbbb"}), "a mark for a line's end ends it");
    Check(Of("aa\xE2\x80\x8B" "bb", 100) == V{"aabb"}, "and is not drawn otherwise");
    Check(wrap::Width(std::string("\xE0\xB8\x97\xE0\xB8\xB5\xE0\xB9\x88")) == 13, "Thai signs over a letter take no room");
    for (float w : {30.0f, 80.0f, 200.0f, 448.0f})
        for (const char* s : {"Wild plants, and your crops once they are fully grown.", "\xE9\x87\x8E\xE7\x94\x9F\xE3\x81\xAE\xE6\xA4\x8D\xE7\x89\xA9\xE3\x81\xA8\xE3\x80\x81 E \xE3\x82\x92", "\xE0\xB9\x80\xE0\xB8\x81\xE0\xB9\x87\xE0\xB8\x9A\xE0\xB8\x82\xE0\xB8\xAD\xE0\xB8\x87"}) {
            std::string all, want;
            for (const std::string& l : Of(s, w)) all += l;
            for (const char* c = s; *c; ++c) if (*c != ' ') want += *c;
            std::erase(all, ' ');
            Check(all == want, "nothing is lost");
        }
    printf("wrap: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
