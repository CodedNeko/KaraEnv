// 일본어 독음 테스트 (일반 단어·직접 만든 문장만 사용)
//  인자로 IPADIC 폴더를 주면 실제 MeCab 으로 문절 독음까지 확인
#include "../src/japanese.h"
#include "../src/jp_mecab.h"
#include <cstdio>
using namespace kara;
int main(int argc, char** argv) {
    int fails = 0;
    auto eq = [&](const std::string& in, const std::string& want) {
        const std::string got = kanaToHangul(in);
        const bool ok = got == want; if (!ok) ++fails;
        printf("  %s %s → %s%s\n", ok ? "OK  " : "FAIL", in.c_str(), got.c_str(), ok ? "" : (" (기대 " + want + ")").c_str());
    };
    printf("[가나 → 한글]\n");
    eq("ありがとう", "아리가토우"); eq("きっと", "킷토"); eq("さんぽ", "산포"); eq("しゃしん", "샤신");
    eq("ちょっと", "춋토"); eq("コーヒー", "코-히-"); eq("ファイト", "화이토"); eq("ティッシュ", "팃슈");
    eq("つなみ", "츠나미"); eq("じゃあね", "쟈아네"); eq("きょう、あした。", "쿄우 아시타 "); eq("ん", "ㄴ");
    eq("スキダッテ", "스키닷테");

    // 분석기 흉내 (MeCab 형식: 품사 포함)
    printf("[문절 조각 — 품사 규칙]\n");
    JpAnalyzer fake = [](const std::string& t, std::vector<JpToken>& o) {
        if (t != "君は 空を見ていた") return false;
        o = {{"君", "キミ", "名詞", "代名詞"}, {"は", "ハ", "助詞", "係助詞"}, {"空", "ソラ", "名詞", "一般"}, {"を", "ヲ", "助詞", "格助詞"},
             {"見", "ミ", "動詞", "自立"}, {"て", "テ", "助詞", "接続助詞"}, {"い", "イ", "動詞", "非自立"}, {"た", "タ", "助動詞", ""}};
        return true;
    };
    {
        std::vector<JpToken> tk; fake("君は 空を見ていた", tk);
        std::vector<RubySeg> segs;
        const bool ok = phraseSegments("君は 空を見ていた", tk, segs);
        std::string joined, rubies;
        for (auto& s : segs) { joined += s.text; rubies += "[" + s.ruby + "]"; }
        printf("  조각 %zu개, 원문 \"%s\", 독음 %s, 한 줄: %s\n", segs.size(), joined.c_str(), rubies.c_str(), rubyLine(segs).c_str());
        if (!(ok && joined == "君は 空を見ていた" && rubyLine(segs) == "키미와 소라오 미테이타")) { ++fails; printf("  FAIL 문절 조각\n"); }
        else printf("  OK   문절 조각 (조사 は→와, 공백 보존, 보조동사 붙임)\n");
    }
    // 곡 단위 판별
    Lyrics L = parseLRC("[00:01.00]君は 空を見ていた\n[00:05.00]ねえ きっと\n[00:09.00]hello hello\n", 30);
    buildRuby(L, fake);
    printf("  일본어 곡 %d, 3줄(영어) 조각 %zu, 분석기 사용 %d\n", (int)L.japanese, L.lines[2].ruby.size(), (int)L.rubyFromAnalyzer);
    if (!(L.japanese && L.lines[2].ruby.empty() && L.rubyFromAnalyzer)) { ++fails; printf("  FAIL 곡 판별\n"); }
    Lyrics K = parseLRC("[00:01.00]하나 둘 셋\n[00:05.00]넷 다섯\n", 30); buildRuby(K, fake);
    if (K.japanese) { ++fails; printf("  FAIL 한국어 곡을 일본어로 판단\n"); }
    // WinRT 식 (문절 시작 표시만)
    {
        std::vector<JpToken> tk = {{"私", "わたし"}, {"は", "は"}, {"行く", "いく"}};
        tk[0].phrase = 1; tk[1].phrase = 0; tk[2].phrase = 1;
        std::vector<RubySeg> segs; phraseSegments("私は行く", tk, segs);
        printf("  문절 시작 표시 방식: %s\n", rubyLine(segs).c_str());
        if (rubyLine(segs) != "와타시와 이쿠") { ++fails; printf("  FAIL 문절 표시 방식\n"); }
    }
    // 분석기 없음 → 가나만
    Lyrics N = parseLRC("[00:01.00]君は きっと\n[00:05.00]ねえ\n", 30); buildRuby(N, nullptr);
    printf("  분석기 없을 때: %s\n", rubyLine(N.lines[0].ruby).c_str());

    if (argc > 1) {
        printf("[MeCab + IPADIC 실제 분석]\n");
        std::string err;
        if (!mecabOpen(argv[1], err)) { printf("  FAIL 사전 열기: %s\n", err.c_str()); return 1; }
        JpAnalyzer mc = [](const std::string& t, std::vector<JpToken>& o) { return mecabAnalyze(t, o); };
        auto chk = [&](const std::string& in, const std::string& want) {
            std::vector<JpToken> tk; std::vector<RubySeg> segs;
            const bool ok0 = mc(in, tk) && phraseSegments(in, tk, segs);
            std::string joined; for (auto& s : segs) joined += s.text;
            const std::string got = rubyLine(segs);
            const bool ok = ok0 && joined == in && (want.empty() || got == want);
            if (!ok) ++fails;
            std::string parts; for (auto& s : segs) parts += "[" + s.text + "|" + s.ruby + "]";
            printf("  %s %s\n       → %s%s\n       %s\n", ok ? "OK  " : "FAIL", in.c_str(), got.c_str(), (ok || want.empty()) ? "" : (" (기대 " + want + ")").c_str(), parts.c_str());
        };
        auto furiChk = [&](const std::string& in, const std::string& want) {
            std::vector<JpToken> tk; std::vector<RubySeg> segs; std::vector<Furi> fu;
            mc(in, tk); phraseSegments(in, tk, segs, &fu);
            std::string got; for (auto& f : fu) got += "[" + in.substr(f.start, f.len) + ":" + f.kana + "]";
            const bool ok = got == want; if (!ok) ++fails;
            printf("  %s 후리가나 %s → %s%s\n", ok ? "OK  " : "FAIL", in.c_str(), got.c_str(), ok ? "" : (" (기대 " + want + ")").c_str());
        };
        furiChk("真実を 解き明かす 瞳は 逸らさない", "[真実:しんじつ][解:と][明:あ][瞳:ひとみ][逸:そ]");
        furiChk("私はあなたを好きだって まだ言わない", "[私:わたし][好:す][言:い]");
        furiChk("明日へ向かって走り出す", "[明日:あした][向:む][走:はし][出:だ]");
        // 후리가나를 고치면 한글 독음도 따라 바뀜 (조사 は→와 유지)
        {
            Lyrics R = parseLRC("[00:01.00]私はあなたを好きだって まだ言わない\n[fu:{私|わたくし}はあなたを{好|す}きだって まだ{言|い}わない]\n[00:05.00]明日へ向かって\n[00:09.00]明日へ向かって\n[fu:{明日|あす}へ{向|む}かって]\n", 30);
            buildRuby(R, mc);
            applyRubyOverrides(R);
            const std::string a = rubyLine(R.lines[0].ruby), b = rubyLine(R.lines[1].ruby), c = rubyLine(R.lines[2].ruby);
            const bool ok = a == "와타쿠시와 아나타오 스키닷테 마다 이와나이" && b == "아시타에 무캇테" && c == "아스에 무캇테";
            if (!ok) ++fails;
            printf("  %s 후리가나 고침 → 독음: %s / %s / %s\n", ok ? "OK  " : "FAIL", a.c_str(), b.c_str(), c.c_str());
        }
        chk("私はあなたを好きだって まだ言わない", "와타시와 아나타오 스키닷테 마다 이와나이");
        chk("真実を 解き明かす 瞳は 逸らさない", "신지츠오 토키아카스 히토미와 소라사나이");
        chk("君の名前を書いていた", "키미노 나마에오 카이테이타");
        chk("実は好きだった", "지츠와 스키닷타");   // 実は = 한 낱말(접속사)이지만 발음은 じつわ
        chk("こんにちは世界", "콘니치와 세카이");
        chk("明日へ向かって走り出す", "아시타에 무캇테 하시리다스");
        chk("「夢」を見ていた、あの日", "");
        chk("Oh 届けたい 僕の想い", "Oh 토도케타이 보쿠노 오모이");
        chk("summer rain 響いて", "summer rain 히비이테");
        chk("Danceしよう We're ready!", "");
        chk("勉強して 好きなことを 見つけた", "");
    }
    printf(fails ? "\n실패 %d건\n" : "\n모두 통과\n", fails);
    return fails;
}
