// The item page's rules (picker_model.h): what a click changes, the limits' steps, and the list as it arrives in parts.
#define _CRT_SECURE_NO_WARNINGS
#include <cstdio>
#include <map>
#include "../src/picker_model.h"

using namespace picker_model;
static int checks = 0, failed = 0;
#define CHECK(what) (++checks, (what) ? (void)0 : (void)(++failed, printf("FAILED line %d: %s\n", __LINE__, #what)))

static Player Do(Player p, const std::string& token)
{
    if (!token.empty()) CHECK(filters::Edit(p, token));
    return p;
}

int main()
{
    // a click and a click back leave no rule behind
    Player p;
    p = Do(p, SetItem(p, 5, 9, false));
    CHECK(!filters::Wanted(p, 5, 9) && p.items.size() == 1);
    p = Do(p, SetItem(p, 5, 9, true));
    CHECK(filters::Wanted(p, 5, 9) && p.Empty());
    CHECK(SetItem(p, 5, 9, true).empty());

    // the key in the backpack (marks.cpp): whatever the list says of the item now, turned around, and back again
    const auto flip = [](const Player& of, uint32_t item, int category) { return Do(of, SetItem(of, item, category, !filters::Wanted(of, item, category))); };
    for (const char* list : {"", "O-", "C9-", "O- C9+", "I5-", "M I5+", "I5=50"}) {
        Player q;
        CHECK(filters::EditAll(q, list) == 0);
        const bool taken = filters::Wanted(q, 5, 9), other = filters::Wanted(q, 6, 9);
        Player once = flip(q, 5, 9), twice = flip(once, 5, 9);
        CHECK(filters::Wanted(once, 5, 9) != taken && filters::Wanted(twice, 5, 9) == taken);
        CHECK(filters::Wanted(once, 6, 9) == other && filters::Wanted(twice, 6, 9) == other);
        const auto had = q.items.find(5), has = once.items.find(5);
        CHECK((had == q.items.end() ? filters::kUnset : had->second.limit) == (has == once.items.end() ? filters::kUnset : has->second.limit));
    }

    // a category left behind, one item of it still taken
    p = Do(p, SetCategory(p, 9, false));
    CHECK(!filters::Wanted(p, 5, 9) && filters::Wanted(p, 5, 7));
    p = Do(p, SetItem(p, 5, 9, true));
    CHECK(filters::Wanted(p, 5, 9) && !filters::Wanted(p, 6, 9));
    p = Do(p, SetCategory(p, 9, true));
    CHECK(filters::Wanted(p, 6, 9) && p.categories.empty());

    // only what is listed
    Player q = Do(Player{}, "M");
    CHECK(!filters::Wanted(q, 1, 2));
    q = Do(q, SetCategory(q, 11, true));
    CHECK(filters::Wanted(q, 1, 11) && !filters::Wanted(q, 1, 9));
    q = Do(q, "M");
    CHECK(filters::Wanted(q, 1, 9) && q.others == Rule::None && filters::Wanted(q, 1, 11));
    q = Do(q, "M"); // what was on the other list is still there
    CHECK(filters::Wanted(q, 1, 11) && !filters::Wanted(q, 1, 9));

    // an item's limit does not touch its rule; the default leaves none behind
    Player r = Do(Player{}, SetItem(Player{}, 7, 1, false));
    r = Do(r, SetItemLimit(r, 7, false, 250, 1000));
    CHECK(filters::LimitOf(r, 7, false, 1000) == 250 && !filters::Wanted(r, 7, 1));
    r = Do(r, SetItemLimit(r, 7, false, 1000, 1000));
    CHECK(r.items[7].limit == filters::kUnset);
    r = Do(r, SetItemLimit(r, 7, false, filters::kNoLimit, 1000));
    CHECK(filters::LimitOf(r, 7, false, 1000) == filters::kNoLimit);
    r = Do(r, ResetItem(r, 7));
    CHECK(r.Empty() && ResetItem(r, 7).empty());
    r = Do(r, SetLimit(r, 500, 1000));
    CHECK(filters::LimitOf(r, 7, false, 1000) == 500);
    CHECK(SetItemLimit(r, 7, false, 500, 1000).empty());
    // currency: no limit until it gets its own, and "no limit" leaves nothing behind
    CHECK(SetItemLimit(r, 8, true, filters::kNoLimit, 1000).empty());
    r = Do(r, SetItemLimit(r, 8, true, 1000, 1000));
    CHECK(filters::LimitOf(r, 8, true, 1000) == 1000);
    r = Do(r, SetItemLimit(r, 8, true, filters::kNoLimit, 1000));
    CHECK(r.items.count(8) == 0 && filters::LimitOf(r, 8, true, 1000) == filters::kNoLimit);
    r = Do(r, SetLimit(r, 1000, 1000));
    CHECK(r.Empty());

    // steps
    CHECK(Step(1000, 1) == 1500 && Step(1000, -1) == 500);
    CHECK(Step(777, 1) == 1000 && Step(777, -1) == 500);
    CHECK(Step(20000, 1) == filters::kNoLimit && Step(filters::kNoLimit, 1) == filters::kNoLimit);
    CHECK(Step(filters::kNoLimit, -1) == 20000 && Step(1, -1) == 1);

    // the simple page: one list, skipped or the only things picked up
    Player l;
    CHECK(ListIsSkipped(l) && !Listed(l, 7) && CanAdd(l, 7, 3));
    CHECK(Remove(l, 7, 3).empty());
    l = Do(l, Add(l, 7, 3));
    CHECK(Listed(l, 7) && !CanAdd(l, 7, 3) && !filters::Wanted(l, 7, 3) && filters::Wanted(l, 8, 3));
    CHECK(Add(l, 7, 3).empty());
    l = Do(l, SetItemLimit(l, 7, false, 50, 1000)); // its limit stays its own
    const auto before = filters::Tokens(l, 0);
    l = Do(l, "M"); // now only the list, which has nothing on it yet
    CHECK(!ListIsSkipped(l) && !Listed(l, 7) && !filters::Wanted(l, 7, 3) && !filters::Wanted(l, 8, 3) && CanAdd(l, 7, 3) && CanAdd(l, 8, 3));
    CHECK(filters::LimitOf(l, 7, false, 1000) == 50);
    l = Do(l, Add(l, 8, 3));
    CHECK(Listed(l, 8) && filters::Wanted(l, 8, 3) && !CanAdd(l, 8, 3) && !filters::Wanted(l, 7, 3));
    l = Do(l, "M"); // and back: the other list as it was, this one kept
    CHECK(ListIsSkipped(l) && Listed(l, 7) && !Listed(l, 8) && filters::Wanted(l, 8, 3) && filters::LimitOf(l, 7, false, 1000) == 50);
    l = Do(l, "M");
    CHECK(Listed(l, 8) && !Listed(l, 7));
    l = Do(l, Remove(l, 8, 3));
    l = Do(l, "M");
    CHECK(ListIsSkipped(l) && filters::Tokens(l, 0) == before);
    Player mixed;
    mixed.categories[5] = Rule::Leave, mixed.items[1].rule = Rule::Take, mixed.items[2].rule = Rule::Leave;
    CHECK(filters::Tokens(Do(Do(mixed, "M"), "M"), 0) == filters::Tokens(mixed, 0));
    CHECK(!CategoryListed(Do(mixed, "M"), 5) && !filters::Wanted(Do(mixed, "M"), 1, 5));
    l = Do(l, Remove(l, 7, 3));
    CHECK(!Listed(l, 7) && filters::Wanted(l, 7, 3) && filters::LimitOf(l, 7, false, 1000) == 50);
    // a whole category from the advanced page: one row of the list
    l = Do(l, SetCategory(l, 5, false));
    CHECK(CategoryListed(l, 5) && !CategoryListed(l, 3) && !CanAdd(l, 9, 5) && !Listed(l, 9));
    l = Do(l, SetCategory(l, 5, ListIsSkipped(l)));
    CHECK(!CategoryListed(l, 5) && CanAdd(l, 9, 5));

    // there and back in lines
    Player big;
    for (uint32_t i = 1; i <= 700; ++i) big.items[4000000000u + i] = {i & 1 ? Rule::Leave : Rule::Take, i % 3 ? filters::kUnset : int64_t(i)};
    big.others = Rule::Leave, big.limit = 300, big.categories[9] = Rule::Take, big.gearLevel = 20;
    big.otherItems[77] = Rule::Leave, big.otherCategories[filters::kBait] = Rule::Leave;
    const auto lines = filters::Lines("7 ", filters::Tokens(big, 2000), 800);
    CHECK(lines.size() > 5);
    Reader reader;
    Player got;
    int64_t limit = 1000;
    for (size_t i = 0; i < lines.size(); ++i) CHECK(reader.Add(lines[i], got, limit) == (i + 1 == lines.size()));
    CHECK(limit == 2000 && filters::Tokens(got, 0) == filters::Tokens(big, 0));
    // how often limits are told of: a step at a time, and an older host has no such choice
    CHECK(reader.tells && got.tell == filters::Tell::Session && SetTell(got, -1, false) == "T0" && SetTell(got, 1, false) == "T2");
    got.tell = filters::Tell::Always;
    CHECK(SetTell(got, -1, false).empty() && SetTell(got, -1, true) == "T3" && SetTell(got, 1, false) == "T1");
    got.tell = filters::Tell::Never;
    CHECK(SetTell(got, 1, false).empty() && SetTell(got, 1, true) == "T0" && SetTell(got, -1, false) == "T2");
    CHECK(reader.Add("8 1/1 D1000 L50", got, limit) && !reader.tells && reader.Add("9 1/1 D1000 T2", got, limit) && reader.tells && got.tell == filters::Tell::Once);
    // a lost part: nothing is taken over, and the next whole list is
    Player none;
    for (size_t i = 0; i < lines.size(); ++i)
        if (i != 2) CHECK(!reader.Add(lines[i], none, limit));
    CHECK(none.Empty());
    for (size_t i = 0; i < lines.size(); ++i) reader.Add(lines[i], none, limit);
    CHECK(none.items.size() == 700);
    CHECK(!reader.Add("7 0/0", none, limit) && !reader.Add("7", none, limit) && !reader.Add("7 1", none, limit));

    // what is sent
    const auto set = SetLines(filters::Tokens(big, 2000), 900);
    Player sent;
    for (const std::string& line : set) {
        CHECK(line.size() <= 900 && line.substr(0, 10) == "/loot set ");
        int64_t server = 0;
        CHECK(filters::EditAll(sent, line.substr(10), &server) == 0);
    }
    CHECK(filters::Tokens(sent, 0) == filters::Tokens(big, 0));
    CHECK(SetLines({}, 900).empty());

    // Kiln's page: the same changes as lines, and the list as it shows it
    {
        Player k;
        auto facts = [](uint32_t item) { return Facts{item < 100 ? 3 : 9, item == 500}; };
        auto name = [](int c) { return c == 3 ? "Tools" : "Materials"; };
        const int kinds[] = {9, 3};
        const std::string free = "free 9 Materials\nfree 3 Tools\n";
        std::map<uint32_t, int64_t> full;
        auto kindOf = [&](uint32_t item) { return facts(item).category; };
        auto wish = [&](const char* line) {
            const auto tokens = Wish(k, line, 1000, facts);
            for (const std::string& t : tokens) CHECK(filters::Edit(k, t));
            return tokens.size();
        };
        CHECK(Describe(k, 1000, kinds, name, full, kindOf) == "mode skip\n" + free + "default 1000\n");
        CHECK(wish("add 200") == 1 && wish("add 200") == 0 && !filters::Wanted(k, 200, 9) && filters::Wanted(k, 201, 9));
        CHECK(wish("limit 201 500") == 1 && wish("limit 200 0") == 1 && wish("limit 202 1000") == 0);
        CHECK(Describe(k, 1000, kinds, name, full, kindOf) == "mode skip\n" + free + "item 200\nlimit 200 0\nlimit 201 500\ndefault 1000\n");
        CHECK(wish("turn") == 1 && !filters::Wanted(k, 200, 9) && wish("add 201") == 1 && filters::Wanted(k, 201, 9));
        CHECK(Describe(k, 1000, kinds, name, full, kindOf)== "mode only\n" + free + "limit 200 0\nitem 201\nlimit 201 500\ndefault 1000\n" && wish("remove 201") == 1);
        CHECK(wish("turn") == 1 && !filters::Wanted(k, 200, 9) && wish("remove 200") == 1 && filters::Wanted(k, 200, 9));
        CHECK(wish("reset 200") == 1 && wish("reset 201") == 1 && wish("reset 201") == 0 && k.Empty());
        CHECK(wish("limit 500 0") == 0 && wish("limit 500 70") == 1 && wish("reset 500") == 1); // currency: no limit is its default
        CHECK(filters::Edit(k, "C3-") && !filters::Wanted(k, 7, 3) && wish("remove 7") == 1 && filters::Wanted(k, 7, 3));
        CHECK(Describe(k, 1000, kinds, name, full, kindOf) == "mode skip\nfree 9 Materials\ncategory 3 Tools\nexcept 7\ndefault 1000\n");
        CHECK(wish("category 3") == 1 && filters::Wanted(k, 8, 3) && wish("category 9") == 1 && !filters::Wanted(k, 201, 9) && wish("category 9") == 1);
        CHECK(filters::Edit(k, "L300") && Describe(k, 1000, kinds, name, full, kindOf).find("default 300\n") != std::string::npos);
        for (const char* bad : {"", "add", "add 0", "add x", "add 5 6 7", "limit 5", "limit 5 x", "limit 5 99999999999", "category 400", "drop 5"}) CHECK(wish(bad) == 0);
    }

    // what stays because the player has enough of it
    {
        Player m;
        CHECK(AtLimit(m, 200, 9, 1000, 1000) && AtLimit(m, 200, 9, 1295, 1000) && !AtLimit(m, 200, 9, 999, 1000));
        CHECK(!AtLimit(m, 300, filters::kMoney, 90000, 1000)); // currency has no limit
        m = Do(m, Add(m, 200, 9));
        CHECK(!AtLimit(m, 200, 9, 1295, 1000)); // on the list: that is why it stays
        m = Do(m, SetItemLimit(m, 201, false, 50, 1000));
        CHECK(AtLimit(m, 201, 9, 50, 1000) && !AtLimit(Do(m, SetItemLimit(m, 201, false, filters::kNoLimit, 1000)), 201, 9, 50, 1000));
        const std::map<uint32_t, int64_t> full{{200, 1295}, {201, 60}, {202, 1100}, {203, 5}};
        const int kinds[] = {9};
        const std::string text = Describe(m, 1000, kinds, [](int) { return "Materials"; }, full, [](uint32_t) { return 9; });
        CHECK(text.find("full 201 60 50\nfull 202 1100 1000\ndefault 1000\n") != std::string::npos && text.find("full 200") == std::string::npos && text.find("full 203") == std::string::npos);
        // the host's answer, in parts
        std::vector<std::string> pairs;
        for (uint32_t i = 1; i <= 300; ++i) pairs.push_back(std::to_string(4000000000u + i) + ":" + std::to_string(1000 + i));
        Parts all;
        const auto answer = filters::Lines("", pairs, 900);
        CHECK(answer.size() > 3);
        for (size_t i = 0; i < answer.size(); ++i) CHECK(all.Add(answer[i]) == (i + 1 == answer.size()));
        int n = 0;
        int64_t sum = 0;
        Counts(all.tokens, [&](uint32_t, int64_t have) { ++n, sum += have; });
        CHECK(n == 300 && sum == 300 * 1000 + 300 * 301 / 2);
        CHECK(all.Add(filters::Lines("", {}, 900)[0]) && (Counts(all.tokens, [&](uint32_t, int64_t) { ++n; }), n == 300)); // nothing is at its limit
        CHECK(!all.Add("?")); // the host has not counted yet
        Counts("ok 5:7 x:1 6: :3 8:9", [&](uint32_t, int64_t) { ++n; });
        CHECK(n == 302);
    }

    // the gear level in steps of 5, up to the highest there is
    CHECK(StepLevel(0, 1, 47) == 5 && StepLevel(5, 1, 47) == 10 && StepLevel(12, 1, 47) == 15 && StepLevel(45, 1, 47) == 47 && StepLevel(47, 1, 47) == 47);
    CHECK(StepLevel(47, -1, 47) == 45 && StepLevel(12, -1, 47) == 10 && StepLevel(5, -1, 47) == 0 && StepLevel(3, -1, 47) == 0 && StepLevel(0, -1, 47) == 0);

    // the advanced list {own, named, usual, found}: the player's own as it opens, a category's usual loot, what a search finds
    CHECK(Shows({true, true, true, true}, false, false) && Shows({true, false, false, false}, false, false)); // own ones always
    CHECK(!Shows({false, true, true, true}, false, false) && !Shows({false, true, false, true}, false, false)); // nothing else before a search
    CHECK(Shows({false, true, true, true}, false, true) && !Shows({false, true, false, true}, false, true) && !Shows({false, false, true, true}, false, true));
    CHECK(Shows({false, true, false, true}, true, false) && Shows({false, true, false, true}, true, true)); // a search finds any item with a name
    CHECK(!Shows({true, true, true, false}, true, false) && !Shows({false, false, true, true}, true, false));

    printf("picker: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
