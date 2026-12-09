// katakana.h — 한국어·영어 가사 위에 붙일 가타카나 읽기 (일본어 화면용)
//  · 한글: 음절을 초성·중성·종성으로 나눠 가나로 (연음: 받침 + ㅇ 은 뒤 음절로 넘김)  덤디 → ドムディ, 사랑해 → サランヘ
//  · 영어: CMUdict 발음(ARPAbet)을 가나로  amazing → アメイジング, summer → サマー
//    사전: dic/cmudict.txt (Carnegie Mellon University, BSD-2-Clause) — 처음 쓸 때 한 번 읽음
#pragma once
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "lyrics.h"   // u8next

namespace kara {
namespace kata {

// 자음 줄 × 모음(a i u e o)
struct Row { const char* key; const char* k[5]; };
inline const Row* rowOf(const std::string& key) {
    static const Row rows[] = {
        {"", {"ア", "イ", "ウ", "エ", "オ"}},       {"k", {"カ", "キ", "ク", "ケ", "コ"}},     {"g", {"ガ", "ギ", "グ", "ゲ", "ゴ"}},
        {"s", {"サ", "シ", "ス", "セ", "ソ"}},       {"z", {"ザ", "ジ", "ズ", "ゼ", "ゾ"}},     {"j", {"ジャ", "ジ", "ジュ", "ジェ", "ジョ"}},
        {"ch", {"チャ", "チ", "チュ", "チェ", "チョ"}}, {"sh", {"シャ", "シ", "シュ", "シェ", "ショ"}}, {"t", {"タ", "ティ", "トゥ", "テ", "ト"}},
        {"d", {"ダ", "ディ", "ドゥ", "デ", "ド"}},     {"n", {"ナ", "ニ", "ヌ", "ネ", "ノ"}},     {"h", {"ハ", "ヒ", "フ", "ヘ", "ホ"}},
        {"f", {"ファ", "フィ", "フ", "フェ", "フォ"}}, {"b", {"バ", "ビ", "ブ", "ベ", "ボ"}},     {"p", {"パ", "ピ", "プ", "ペ", "ポ"}},
        {"m", {"マ", "ミ", "ム", "メ", "モ"}},       {"r", {"ラ", "リ", "ル", "レ", "ロ"}},     {"w", {"ワ", "ウィ", "ウ", "ウェ", "ウォ"}},
        {"y", {"ヤ", "イ", "ユ", "イェ", "ヨ"}},     {"v", {"バ", "ビ", "ブ", "ベ", "ボ"}},
    };
    for (const Row& r : rows) if (key == r.key) return &r;
    return &rows[0];
}
inline std::string cv(const std::string& c, int v) { return rowOf(c)->k[v]; }
// 요음 (자음 + y + 모음): キャ キュ キョ, 모음 e 는 ケ 처럼 그냥
inline std::string cyv(const std::string& c, int v) {
    if (c.empty()) return rowOf("y")->k[v];
    if (v == 1 || v == 3) return cv(c, v);
    static const char* small[5] = {"ャ", "", "ュ", "", "ョ"};
    if (c == "j" || c == "ch" || c == "sh") return cv(c, v);
    if (c == "t") return std::string("テ") + small[v];
    if (c == "d") return std::string("デ") + small[v];
    if (c == "w") return cv("w", v);
    return cv(c, 1) + small[v];
}
// 합음 (자음 + w + 모음): グァ クォ ファ
inline std::string cwv(const std::string& c, int v) {
    if (c.empty() || c == "w") return rowOf("w")->k[v];
    static const char* small[5] = {"ァ", "ィ", "", "ェ", "ォ"};
    if (v == 2) return cv(c, 2);
    if (c == "h" || c == "f") return cv("f", v);
    if (c == "j" || c == "ch") return cv(c, v);
    if ((c == "t" || c == "d") && v == 3) return cv(c, 4) + small[v];   // 되 → ドェ (ドゥェ 보다 읽기 쉽게)
    return cv(c, 2) + small[v];
}

// ---------------------------------------------------------------- 한글 → 가타카나
inline std::string hangulWord(const std::string& w) {
    // 초성 19 · 중성 21 · 종성 28
    static const char* L[19] = {"g", "k", "n", "d", "t", "r", "m", "b", "p", "s", "s", "", "j", "j", "ch", "k", "t", "p", "h"};
    // 중성: 모음(a0 i1 u2 e3 o4), 반모음(0 없음, 1 y, 2 w)
    static const int Vv[21] = {0, 3, 0, 3, 4, 3, 4, 3, 4, 0, 3, 3, 4, 2, 4, 3, 1, 2, 2, 1, 1};
    static const int Vg[21] = {0, 0, 1, 1, 0, 0, 1, 1, 0, 2, 2, 2, 1, 0, 2, 2, 2, 1, 0, 2, 0};
    // 종성 → 소리 무리: 0 없음, 1 ㄱ(k), 2 ㄴ(n), 3 ㄷ(t), 4 ㄹ(l), 5 ㅁ(m), 6 ㅂ(p), 7 ㅇ(ng)
    static const int Tg[28] = {0, 1, 1, 1, 2, 2, 2, 3, 4, 1, 5, 6, 4, 4, 6, 4, 5, 6, 6, 3, 3, 7, 3, 3, 1, 3, 6, 3};
    // 연음으로 넘어갈 때의 초성
    static const char* Tl[28] = {"", "g", "k", "s", "n", "j", "n", "d", "r", "g", "m", "b", "s", "t", "p", "r", "m", "b", "s", "s", "s", "", "j", "ch", "k", "t", "p", ""};
    struct Syl { std::string on; int v, gl, fin; };
    std::vector<Syl> sy;
    std::string out;
    size_t i = 0;
    while (i < w.size()) {
        const uint32_t c = u8next(w, i);
        if (c < 0xAC00 || c > 0xD7A3) continue;
        const int s = (int)c - 0xAC00, l = s / 588, v = (s % 588) / 28, t = s % 28;
        sy.push_back({L[l], Vv[v], Vg[v], t});
        if (v == 19 && L[l][0]) { sy.back().v = 1; sy.back().gl = 0; }   // 희 → ヒ (자음 + ㅢ 는 이)
    }
    for (size_t k = 0; k < sy.size(); ++k) {
        Syl& s = sy[k];
        // 연음: 받침 + ㅇ 초성 → 받침을 다음 음절 초성으로 (ㅇ·ㅎ 받침은 그대로/탈락)
        if (s.fin && k + 1 < sy.size() && sy[k + 1].on.empty() && s.fin != 21) {
            if (s.fin != 27) {
                std::string on = Tl[s.fin];
                const bool i_ = sy[k + 1].v == 1 && sy[k + 1].gl == 0;
                if (i_ && on == "t") on = "ch"; else if (i_ && on == "d") on = "j";   // 구개음화: 같이 → カチ, 굳이 → クジ
                sy[k + 1].on = on;
            }
            // 겹받침은 앞 자음이 남음 (없어 → 업서 → オプソ, 읽어 → 일거 → イルゴ)
            static const int remain[28] = {0, 0, 0, 1, 0, 4, 0, 0, 0, 8, 8, 8, 8, 8, 8, 0, 0, 0, 17, 0, 0, 0, 0, 0, 0, 0, 0, 0};
            s.fin = remain[s.fin];
        }
        if (k == 0) {   // 낱말 첫소리 ㄱ·ㄷ·ㅂ·ㅈ 는 맑게 (보고 싶어 → ポゴシポ, 좋아 → チョア)
            if (s.on == "g") s.on = "k"; else if (s.on == "d") s.on = "t"; else if (s.on == "b") s.on = "p"; else if (s.on == "j") s.on = "ch";
        }
        out += s.gl == 1 ? cyv(s.on, s.v) : s.gl == 2 ? cwv(s.on, s.v) : cv(s.on, s.v);
        int gfin = Tg[s.fin];
        if (k + 1 < sy.size() && (sy[k + 1].on == "n" || sy[k + 1].on == "m")) {   // 비음화: 합니다 → 함니다, 작년 → 장년
            if (gfin == 1) gfin = 7; else if (gfin == 3) gfin = 2; else if (gfin == 6) gfin = 5;
        }
        // 받침 ㄱ·ㄷ·ㅂ 뒤의 예사소리는 된소리처럼 (학교 → ハッキョ)
        if ((gfin == 1 || gfin == 3 || gfin == 6) && k + 1 < sy.size()) {
            std::string& n = sy[k + 1].on;
            if (n == "g") n = "k"; else if (n == "d") n = "t"; else if (n == "b") n = "p"; else if (n == "j") n = "ch";
        }
        const std::string nextOn2 = k + 1 < sy.size() ? sy[k + 1].on : std::string("-");
        switch (gfin) {
            case 1: out += (nextOn2 == "k") ? "ッ" : "ク"; break;
            case 2: out += "ン"; break;
            case 3: out += "ッ"; break;
            case 4: out += "ル"; break;
            case 5: out += "ム"; break;
            case 6: out += (nextOn2 == "p") ? "ッ" : "プ"; break;
            case 7: out += "ン"; break;
            default: break;
        }
    }
    return out;
}

// ---------------------------------------------------------------- 영어 → 가타카나 (CMUdict)
inline std::unordered_map<std::string, std::string>& cmuTable() { static std::unordered_map<std::string, std::string> t; return t; }
inline std::filesystem::path& cmuPath() { static std::filesystem::path p; return p; }
inline bool cmuLoad() {
    static std::once_flag once; static bool ok = false;
    std::call_once(once, [] {
        std::ifstream f(cmuPath(), std::ios::binary);
        if (!f) return;
        auto& t = cmuTable(); t.reserve(140000);
        std::string line;
        while (std::getline(f, line)) {
            if (line.empty() || line[0] == '#') continue;
            if (line.back() == '\r') line.pop_back();
            const size_t sp = line.find(' ');
            if (sp == std::string::npos) continue;
            t.emplace(line.substr(0, sp), line.substr(sp + 1));
        }
        ok = !t.empty();
    });
    return ok;
}
// ARPAbet 한 낱말 → 가타카나
//  spell: 영어 철자 (소문자). 약한 모음(AH0)은 철자의 모음 글자로, 'o' 로 쓰는 AA 는 オ 로 (hot → ホット)
inline std::string arpaToKana(const std::string& phones, const std::string& spell = std::string()) {
    struct P { std::string p; int stress; bool vowel; char letter = 0; };
    std::vector<P> ps;
    { std::string cur; for (char c : phones + " ") { if (c == ' ') { if (!cur.empty()) { P x; x.stress = -1; if (std::isdigit((unsigned char)cur.back())) { x.stress = cur.back() - '0'; cur.pop_back(); } x.p = cur; x.vowel = x.stress >= 0; ps.push_back(x); } cur.clear(); } else cur += c; } }
    // 철자의 모음 덩어리 (a e i o u y) 를 발음 모음과 차례로 맞춰 봄 — 수가 같을 때만 (끝의 묵음 e 는 뺌)
    const bool hasO = spell.find('o') != std::string::npos, hasA = spell.find('a') != std::string::npos;
    {
        auto isV = [](char c) { return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u' || c == 'y'; };
        std::vector<char> groups;
        for (size_t i = 0; i < spell.size(); ++i) {
            if (!isV(spell[i]) || (spell[i] == 'y' && i == 0)) continue;
            groups.push_back(spell[i]);
            while (i + 1 < spell.size() && isV(spell[i + 1])) ++i;
        }
        const size_t n = spell.size();
        const bool leEnd = n >= 3 && spell.compare(n - 2, 2, "le") == 0 && !isV(spell[n - 3]);   // little, apple
        if (!groups.empty() && n >= 2 && spell[n - 1] == 'e' && !isV(spell[n - 2]) && !leEnd) groups.pop_back();
        int nv = 0; for (auto& x : ps) if (x.vowel) ++nv;
        if ((int)groups.size() == nv) { int k = 0; for (auto& x : ps) if (x.vowel) x.letter = groups[k++]; }
        if (leEnd && ps.size() >= 2 && ps.back().p == "L" && ps[ps.size() - 2].p == "AH" && ps[ps.size() - 2].stress == 0)   // -le: 약한 모음 없이 자음만 (リトル)
            ps.erase(ps.end() - 2);
    }
    auto cons = [](const std::string& p) -> std::string {
        static const std::pair<const char*, const char*> m[] = {{"B", "b"}, {"CH", "ch"}, {"D", "d"}, {"DH", "z"}, {"F", "f"}, {"G", "g"}, {"HH", "h"}, {"JH", "j"}, {"K", "k"}, {"L", "r"},
                                                                {"M", "m"}, {"N", "n"}, {"P", "p"}, {"R", "r"}, {"S", "s"}, {"SH", "sh"}, {"T", "t"}, {"TH", "s"}, {"V", "v"}, {"W", "w"}, {"Y", "y"}, {"Z", "z"}, {"ZH", "j"}};
        for (auto& x : m) if (p == x.first) return x.second;
        return "";
    };
    // 모음: 가나 모음 줄(a0 i1 u2 e3 o4) + 꼬리
    auto vowRaw = [](const std::string& p, int& v, std::string& tail) {
        tail.clear();
        if (p == "AA" || p == "AE" || p == "AH") v = 0;
        else if (p == "AO") { v = 4; tail = "ー"; }
        else if (p == "AW") { v = 0; tail = "ウ"; }
        else if (p == "AY") { v = 0; tail = "イ"; }
        else if (p == "EH") v = 3;
        else if (p == "ER") { v = 0; tail = "ー"; }
        else if (p == "EY") { v = 3; tail = "イ"; }
        else if (p == "IH") v = 1;
        else if (p == "IY") { v = 1; tail = "ー"; }
        else if (p == "OW") { v = 4; tail = "ー"; }
        else if (p == "OY") { v = 4; tail = "イ"; }
        else if (p == "UH") v = 2;
        else if (p == "UW") { v = 2; tail = "ー"; }
        else v = 0;
    };
    // 모음 하나 (앞뒤를 보고): 철자 · 위치에 따라 고침
    auto vowAt = [&](size_t i, int& v, std::string& tail) {
        const P& x = ps[i];
        vowRaw(x.p, v, tail);
        if (x.p == "AA" && hasO && (!hasA || x.letter == 'o')) { v = 4; }   // hot · on · body
        if (x.p == "AH" && x.stress == 0 && x.letter) {                  // 약한 모음: 철자대로 (tonight → トナイト, beautiful → ビューティフル)
            const char c = x.letter;
            v = c == 'a' ? 0 : c == 'e' ? 3 : c == 'i' || c == 'y' ? 1 : c == 'o' ? 4 : c == 'u' ? 2 : 0;
        }
        if (x.p == "IY" && x.stress == 0 && i + 1 < ps.size()) tail.clear();   // 낱말 가운데의 약한 i 는 짧게 (everything → エブリシング)
        if (x.p == "OW" && i + 2 < ps.size() && ps[i + 1].p == "N" && !ps[i + 2].vowel) tail.clear();   // only · don't → オンリー · ドント
    };
    auto bare = [](const std::string& p) -> std::string {   // 모음 없이 끝나는 자음
        static const std::pair<const char*, const char*> m[] = {{"B", "ブ"}, {"CH", "チ"}, {"D", "ド"}, {"DH", "ズ"}, {"F", "フ"}, {"G", "グ"}, {"HH", "フ"}, {"JH", "ジ"}, {"K", "ク"}, {"L", "ル"},
                                                                {"M", "ム"}, {"N", "ン"}, {"NG", "ング"}, {"P", "プ"}, {"S", "ス"}, {"SH", "シュ"}, {"T", "ト"}, {"TH", "ス"}, {"V", "ブ"}, {"W", "ウ"}, {"Y", "イ"},
                                                                {"Z", "ズ"}, {"ZH", "ジュ"}};
        for (auto& x : m) if (p == x.first) return x.second;
        return "";
    };
    std::string out;
    std::string lastTail;
    bool lastShortStressed = false;
    for (size_t i = 0; i < ps.size(); ++i) {
        const P& p = ps[i];
        if (p.vowel) {
            int v; std::string tail; vowAt(i, v, tail);
            out += cv("", v) + tail;
            lastTail = tail; lastShortStressed = tail.empty() && p.stress >= 1;
            continue;
        }
        const bool nextVowel = i + 1 < ps.size() && ps[i + 1].vowel;
        // 자음 + y + 모음 → 요음 (キュー)
        if (!p.vowel && p.p != "Y" && i + 2 < ps.size() && ps[i + 1].p == "Y" && ps[i + 2].vowel && p.p != "NG") {
            int v; std::string tail; vowAt(i + 2, v, tail);
            out += cyv(cons(p.p), v) + tail;
            lastTail = tail; lastShortStressed = tail.empty() && ps[i + 2].stress >= 1;
            i += 2; continue;
        }
        if (nextVowel) {
            int v; std::string tail; vowAt(i + 1, v, tail);
            std::string k;
            if (p.p == "P" && lastShortStressed && spell.find("pp") != std::string::npos) out += "ッ";   // happy → ハッピー
            if (p.p == "NG") k = "ン" + cv("g", v);
            else if ((p.p == "K" || p.p == "G") && ps[i + 1].p == "AE") k = cyv(cons(p.p), 0);   // cat → キャ
            else k = cv(cons(p.p), v);
            out += k + tail;
            lastTail = tail; lastShortStressed = tail.empty() && ps[i + 1].stress >= 1;
            ++i; continue;
        }
        // 모음 없이 오는 자음
        if (p.p == "R") {   // r 받침: 앞 모음을 길게 (car → カー)
            if (!out.empty() && lastTail.empty() && i > 0 && ps[i - 1].vowel) out += "ー";
            lastTail = "ー"; lastShortStressed = false;
            continue;
        }
        if (p.p == "T" && i + 1 < ps.size() && ps[i + 1].p == "S" && (i + 2 == ps.size() || !ps[i + 2].vowel)) {   // ts → ツ (lights → ライツ)
            if (lastShortStressed && i > 0 && ps[i - 1].vowel) out += "ッ";
            out += "ツ"; ++i; lastTail = ""; lastShortStressed = false; continue;
        }
        if (p.p == "M" && i + 1 < ps.size() && (ps[i + 1].p == "B" || ps[i + 1].p == "P")) { out += "ン"; lastTail = ""; lastShortStressed = false; continue; }   // remember → リメンバー
        const bool stop = p.p == "P" || p.p == "T" || p.p == "K" || p.p == "CH" || p.p == "SH" || p.p == "JH" || p.p == "D" || p.p == "G";
        const bool wordEnd = i + 1 == ps.size();
        const bool leTail = i + 2 == ps.size() && ps[i + 1].p == "L" && p.p != "P" && p.p != "K";   // -tle 은 ッ 없이 (リトル), -pple/-ckle 은 ッ (アップル)
        if (stop && !leTail && i > 0 && ps[i - 1].vowel && (lastShortStressed || (wordEnd && lastTail.empty() && p.p != "D" && p.p != "G" && p.p != "JH"))) out += "ッ";   // up → アップ, cat → キャット, music → ミュージック
        out += bare(p.p);
        lastTail = ""; lastShortStressed = false;
    }
    return out;
}
inline std::string englishWord(std::string w) {
    for (char& c : w) c = (char)std::tolower((unsigned char)c);
    while (!w.empty() && !std::isalnum((unsigned char)w.back()) && w.back() != '\'') w.pop_back();
    if (w.empty()) return "";
    // 노래에 자주 나오고 사전 발음대로 옮기면 어색한 낱말
    static const std::pair<const char*, const char*> fixed[] = {
        {"yeah", "イェー"}, {"oh", "オー"}, {"ooh", "ウー"}, {"whoa", "ウォー"}, {"i", "アイ"}, {"a", "ア"}, {"to", "トゥ"}, {"do", "ドゥ"}, {"more", "モア"},
        {"boy", "ボーイ"}, {"want", "ウォント"}, {"won't", "ウォント"}, {"sorry", "ソーリー"}, {"your", "ユア"}, {"you're", "ユア"}, {"you'll", "ユール"},
        {"it's", "イッツ"}, {"let's", "レッツ"}, {"that's", "ザッツ"}, {"what's", "ワッツ"}, {"together", "トゥゲザー"}, {"forever", "フォーエバー"},
        {"energy", "エナジー"}, {"chocolate", "チョコレート"}, {"okay", "オーケー"}, {"ok", "オーケー"}, {"yes", "イエス"}, {"lady", "レディー"},
        {"body", "ボディ"}, {"everybody", "エブリバディ"}, {"somebody", "サムバディ"}, {"city", "シティ"}, {"pretty", "プリティ"}, {"baby", "ベイビー"},
        {"girl", "ガール"}, {"hello", "ハロー"}, {"freedom", "フリーダム"}, {"little", "リトル"}, {"world", "ワールド"}, {"la", "ラ"}, {"na", "ナ"}};
    for (auto& f : fixed) if (w == f.first) return f.second;
    if (!cmuLoad()) return "";
    auto& t = cmuTable();
    auto it = t.find(w);
    if (it == t.end() && w.size() > 2 && w.compare(w.size() - 2, 2, "in") == 0) it = t.find(w + "g");   // singin → singing
    if (it == t.end()) {   // 사전에 없는 짧은 약어는 알파벳 이름으로 (OMG → オーエムジー)
        if (w.size() > 5) return "";
        static const char* nm[26] = {"エー", "ビー", "シー", "ディー", "イー", "エフ", "ジー", "エイチ", "アイ", "ジェー", "ケー", "エル", "エム",
                                     "エヌ", "オー", "ピー", "キュー", "アール", "エス", "ティー", "ユー", "ブイ", "ダブリュー", "エックス", "ワイ", "ゼット"};
        std::string r;
        for (char c : w) { if (c < 'a' || c > 'z') return ""; r += nm[c - 'a']; }
        return r;
    }
    return arpaToKana(it->second, w);
}

// ---------------------------------------------------------------- 한 줄: 한글·영어 낱말마다 가타카나 (바이트 위치)
struct Over { uint32_t start, len; std::string kana; };
inline std::vector<Over> lineReadings(const std::string& s) {
    std::vector<Over> out;
    size_t i = 0;
    while (i < s.size()) {
        const size_t st = i;
        const uint32_t c = u8next(s, i);
        if (c >= 0xAC00 && c <= 0xD7A3) {
            size_t e = i;
            while (e < s.size()) { size_t q = e; const uint32_t d = u8next(s, q); if (d < 0xAC00 || d > 0xD7A3) break; e = q; }
            const std::string k = hangulWord(s.substr(st, e - st));
            if (!k.empty()) out.push_back({(uint32_t)st, (uint32_t)(e - st), k});
            i = e;
        } else if (c < 0x80 && std::isalpha((int)c)) {
            size_t e = i;
            while (e < s.size() && (unsigned char)s[e] < 0x80 && (std::isalpha((unsigned char)s[e]) || s[e] == '\'')) ++e;
            const std::string k = englishWord(s.substr(st, e - st));
            if (!k.empty()) out.push_back({(uint32_t)st, (uint32_t)(e - st), k});
            i = e;
        }
    }
    return out;
}

}  // namespace kata
}  // namespace kara
