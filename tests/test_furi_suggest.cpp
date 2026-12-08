// 후리가나 후보 테스트: g++ -std=c++17 tests/test_furi_suggest.cpp src/jp_mecab.cpp libmecab.a -lpthread && ./a.out <ipadic> <kanji_readings.tsv>
#include <cstdio>
#include <fstream>
#include <sstream>
#include "../src/furi_suggest.h"
#include "../src/jp_mecab.h"
using namespace kara;
static int fails = 0;
static void show(const char* run, const char* after, const char* autoK, std::vector<std::string> must) {
    auto c = furiCandidates(run, after, autoK, [](const std::string& t, std::vector<JpToken>& o) { return mecabEntriesAt(t, o); });
    printf("%s|%s →", run, after);
    for (auto& x : c) printf(" %s(%s)[%s]", x.kana.c_str(), kanaToHangul(x.kana).c_str(), x.note.c_str());
    printf("\n");
    for (auto& m : must) { bool ok = false; for (auto& x : c) ok |= x.kana == m; if (!ok) { printf("  FAIL: %s 없음\n", m.c_str()); ++fails; } }
}
int main(int argc, char** argv) {
    std::string err;
    if (!mecabOpen(argv[1], err)) { printf("mecab: %s\n", err.c_str()); return 1; }
    std::ifstream in(argv[2]); std::stringstream ss; ss << in.rdbuf();
    if (!kanjiTableLoadText(ss.str())) { printf("표 없음\n"); return 1; }
    show("生", "きる", "い", {"い", "なま", "せい", "しょう"});
    show("生", "", "なま", {"なま", "せい", "しょう", "い"});
    show("今日", "は", "きょう", {"きょう", "こんにち"});
    show("明日", "", "あした", {"あした", "あす", "みょうにち"});
    show("歌", "う", "うた", {"うた"});
    show("想", "い", "おも", {"おも", "そう"});
    show("星", "", "ほし", {"ほし", "せい"});
    printf(fails ? "실패 %d\n" : "모두 통과\n", fails);
    return fails ? 1 : 0;
}
