// japanese.h — 일본어 가사 → 한글 독음 (노래방식 루비)
//  * 가나 → 한글: 노래방 독음 관례 (か=카, つ=츠, っ=ㅅ받침, ん=ㄴ받침, 요음 캬/샤/챠…, は(조사)=와)
//  * 한자의 읽기는 형태소 분석기(동봉한 MeCab + IPADIC, 없으면 윈도우 JapanesePhoneticAnalyzer)로 구하고
//    어절(문절) 단위로 묶어 '와타시와 아나타오 스키닷테' 처럼 한 줄 독음을 만든다
//  * 분석기를 쓸 수 없으면 가나 부분만 독음
#pragma once
#include <cstring>
#include <algorithm>
#include <cctype>
#include <functional>
#include <string>
#include <vector>

#include "lyrics.h"

namespace kara {

inline bool isKana(uint32_t c) { return (c >= 0x3041 && c <= 0x309F) || (c >= 0x30A0 && c <= 0x30FF) || (c >= 0x31F0 && c <= 0x31FF) || (c >= 0xFF66 && c <= 0xFF9D); }
inline bool isKanji(uint32_t c) { return (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0x3400 && c <= 0x4DBF) || c == 0x3005 || (c >= 0xF900 && c <= 0xFAFF); }
inline bool hasKana(const std::string& s) { size_t i = 0; while (i < s.size()) if (isKana(u8next(s, i))) return true; return false; }
inline bool hasJapaneseScript(const std::string& s) { size_t i = 0; while (i < s.size()) { const uint32_t c = u8next(s, i); if (isKana(c) || isKanji(c)) return true; } return false; }

// 히라가나/가타카나 문자열 → 한글
inline std::string kanaToHangul(const std::string& kana) {
    // 가타카나 → 히라가나로 통일
    std::vector<uint32_t> cs; size_t i = 0;
    while (i < kana.size()) { uint32_t c = u8next(kana, i); if (c >= 0x30A1 && c <= 0x30F6) c -= 0x60; cs.push_back(c); }
    struct M { const char* k; const char* h; };
    static const M two[] = {  // 요음·외래음 (두 글자)
        {"きゃ", "캬"}, {"きゅ", "큐"}, {"きょ", "쿄"}, {"ぎゃ", "갸"}, {"ぎゅ", "규"}, {"ぎょ", "교"},
        {"しゃ", "샤"}, {"しゅ", "슈"}, {"しょ", "쇼"}, {"しぇ", "셰"}, {"じゃ", "쟈"}, {"じゅ", "쥬"}, {"じょ", "죠"}, {"じぇ", "제"},
        {"ちゃ", "챠"}, {"ちゅ", "츄"}, {"ちょ", "쵸"}, {"ちぇ", "체"}, {"ぢゃ", "쟈"}, {"ぢゅ", "쥬"}, {"ぢょ", "죠"},
        {"にゃ", "냐"}, {"にゅ", "뉴"}, {"にょ", "뇨"}, {"ひゃ", "햐"}, {"ひゅ", "휴"}, {"ひょ", "효"},
        {"びゃ", "뱌"}, {"びゅ", "뷰"}, {"びょ", "뵤"}, {"ぴゃ", "퍄"}, {"ぴゅ", "퓨"}, {"ぴょ", "표"},
        {"みゃ", "먀"}, {"みゅ", "뮤"}, {"みょ", "묘"}, {"りゃ", "랴"}, {"りゅ", "류"}, {"りょ", "료"},
        {"ふぁ", "화"}, {"ふぃ", "휘"}, {"ふぇ", "훼"}, {"ふぉ", "훠"}, {"ふゅ", "휴"},
        {"てぃ", "티"}, {"でぃ", "디"}, {"てゅ", "튜"}, {"でゅ", "듀"}, {"とぅ", "투"}, {"どぅ", "두"},
        {"うぃ", "위"}, {"うぇ", "웨"}, {"うぉ", "워"}, {"ゔぁ", "바"}, {"ゔぃ", "비"}, {"ゔぇ", "베"}, {"ゔぉ", "보"},
        {"つぁ", "차"}, {"つぃ", "치"}, {"つぇ", "체"}, {"つぉ", "초"}, {"いぇ", "예"}, {"くぁ", "콰"}, {"ぐぁ", "과"}};
    static const M one[] = {
        {"あ", "아"}, {"い", "이"}, {"う", "우"}, {"え", "에"}, {"お", "오"}, {"ぁ", "아"}, {"ぃ", "이"}, {"ぅ", "우"}, {"ぇ", "에"}, {"ぉ", "오"},
        {"か", "카"}, {"き", "키"}, {"く", "쿠"}, {"け", "케"}, {"こ", "코"}, {"が", "가"}, {"ぎ", "기"}, {"ぐ", "구"}, {"げ", "게"}, {"ご", "고"},
        {"さ", "사"}, {"し", "시"}, {"す", "스"}, {"せ", "세"}, {"そ", "소"}, {"ざ", "자"}, {"じ", "지"}, {"ず", "즈"}, {"ぜ", "제"}, {"ぞ", "조"},
        {"た", "타"}, {"ち", "치"}, {"つ", "츠"}, {"て", "테"}, {"と", "토"}, {"だ", "다"}, {"ぢ", "지"}, {"づ", "즈"}, {"で", "데"}, {"ど", "도"},
        {"な", "나"}, {"に", "니"}, {"ぬ", "누"}, {"ね", "네"}, {"の", "노"},
        {"は", "하"}, {"ひ", "히"}, {"ふ", "후"}, {"へ", "헤"}, {"ほ", "호"}, {"ば", "바"}, {"び", "비"}, {"ぶ", "부"}, {"べ", "베"}, {"ぼ", "보"},
        {"ぱ", "파"}, {"ぴ", "피"}, {"ぷ", "푸"}, {"ぺ", "페"}, {"ぽ", "포"},
        {"ま", "마"}, {"み", "미"}, {"む", "무"}, {"め", "메"}, {"も", "모"}, {"や", "야"}, {"ゆ", "유"}, {"よ", "요"}, {"ゃ", "야"}, {"ゅ", "유"}, {"ょ", "요"},
        {"ら", "라"}, {"り", "리"}, {"る", "루"}, {"れ", "레"}, {"ろ", "로"}, {"わ", "와"}, {"ゎ", "와"}, {"ゐ", "이"}, {"ゑ", "에"}, {"を", "오"}, {"ゔ", "부"},
        {"ゕ", "카"}, {"ゖ", "케"}};
    auto cpOf = [](const char* s) { std::vector<uint32_t> v; std::string t(s); size_t k = 0; while (k < t.size()) v.push_back(u8next(t, k)); return v; };
    static std::vector<std::pair<std::vector<uint32_t>, std::string>> twoT, oneT;
    if (twoT.empty()) { for (auto& m : two) twoT.push_back({cpOf(m.k), m.h}); for (auto& m : one) oneT.push_back({cpOf(m.k), m.h}); }

    std::vector<uint32_t> out;  // 한글 음절 코드포인트 (또는 그대로 둘 문자)
    auto addFinal = [&](int jong) -> bool {  // 마지막 음절에 받침 추가 (가능하면)
        if (out.empty()) return false;
        uint32_t& c = out.back();
        if (c < 0xAC00 || c > 0xD7A3 || (c - 0xAC00) % 28 != 0) return false;
        c += jong; return true;
    };
    for (size_t k = 0; k < cs.size(); ++k) {
        const uint32_t c = cs[k];
        if (c == 0x3063 /*っ*/) { if (k + 1 < cs.size() && !addFinal(19)) out.push_back(0x3145 /*ㅅ*/); continue; }
        if (c == 0x3093 /*ん*/) { if (!addFinal(4)) out.push_back(0x3134 /*ㄴ*/); continue; }
        if (c == 0x30FC /*ー*/) { out.push_back('-'); continue; }
        bool done = false;
        if (k + 1 < cs.size())
            for (auto& m : twoT) if (m.first[0] == c && m.first[1] == cs[k + 1]) {
                size_t q = 0; out.push_back(u8next(m.second, q)); ++k; done = true; break;
            }
        if (done) continue;
        for (auto& m : oneT) if (m.first[0] == c) { size_t q = 0; out.push_back(u8next(m.second, q)); done = true; break; }
        if (done) continue;
        if (c == 0x3001 || c == 0x3002 || c == 0x30FB || c == 0x3000) { out.push_back(' '); continue; }  // 、。・
        out.push_back(c);  // 그 밖의 문자(영문 등)는 그대로
    }
    std::string s; for (uint32_t c : out) u8append(s, c);
    return s;
}

// 형태소 하나 (MeCab: 표층형·읽기·품사, WinRT: 표층형·읽기·문절 시작)
struct JpToken {
    std::string surface, reading, pos1, pos2, base;
    std::string pron;   // 발음 (IPADIC 9번째 칸: 実は → ジツワ). 없으면 비움
    int phrase = -1;   // 1 문절 시작 / 0 앞 문절에 붙음 / -1 품사로 판단
};
// 분석기: text → 형태소들 (실패 시 false)
using JpAnalyzer = std::function<bool(const std::string& text, std::vector<JpToken>& out)>;

inline bool isAsciiAlnumStr(const std::string& s) {
    bool any = false;
    for (unsigned char c : s) { if (c >= 0x80) return false; if (std::isalnum(c)) any = true; }
    return any;
}
inline bool isSymbolToken(const JpToken& t) {
    if (t.pos1 == "記号") return true;
    if (hasJapaneseScript(t.surface)) {
        // 'ー', '々' 만으로 된 토큰 등은 일본어 취급
        return false;
    }
    return !isAsciiAlnumStr(t.surface) && t.pos1 != "名詞";
}
// t 가 새 문절(어절)을 시작하는가
inline bool startsPhrase(const JpToken& t, const JpToken& p) {
    if (t.phrase >= 0) return t.phrase == 1;
    const std::string& a = t.pos1;
    if (a == "助詞" || a == "助動詞") return false;
    if (p.pos1 == "接頭詞") return false;                                  // お + 願い
    if (t.pos2 == "接尾") return false;                                      // 〜さん, 〜たち, 〜的
    if (t.pos2 == "非自立") {
        if (a == "名詞" && t.surface != "の" && t.surface != "ん") return true;  // 형식명사 こと·もの·とき 는 띄움
        return false;                                                        // 見て いる → 見ている, ほしい
    }
    if (a == "名詞" && p.pos1 == "名詞" && p.pos2 != "代名詞" && t.pos2 != "代名詞") return false;  // 복합명사는 붙임
    if (a == "動詞" && p.pos1 == "名詞" && p.pos2 == "サ変接続" && (t.base == "する" || t.base == "できる" || t.base == "出来る")) return false;
    return true;
}
// 읽기(가나) — 조사 は/へ 는 わ/え, 읽기를 모르면 가나만
inline std::string tokenReading(const JpToken& t, bool particle) {
    if (particle) {
        if (t.surface == "は" || t.surface == "ハ") return "わ";
        if (t.surface == "へ" || t.surface == "ヘ") return "え";
    }
    if (!t.reading.empty() && t.reading != "*") {
        // 実は · こんにちは · では · または 처럼 조사 は 가 붙어 굳은 한 낱말: 사전 읽기는 ~ハ, 발음은 ~ワ → 발음대로 '와'
        auto endsWith = [](const std::string& a, const char* b) { const size_t n = strlen(b); return a.size() >= n && a.compare(a.size() - n, n, b) == 0; };
        if (endsWith(t.surface, "は") && endsWith(t.reading, "ハ") && endsWith(t.pron, "ワ"))
            return t.reading.substr(0, t.reading.size() - strlen("ハ")) + "ワ";
        return t.reading;
    }
    // 읽기가 없는 단어(사전 밖): 가나·장음만 있으면 그대로, 한자가 섞였으면 가나 부분만
    std::string r; size_t i = 0;
    while (i < t.surface.size()) { const size_t st = i; const uint32_t c = u8next(t.surface, i); if (isKana(c)) r += t.surface.substr(st, i - st); }
    return r;
}

// 가타카나 → 히라가나
inline std::string toHiragana(const std::string& s) {
    std::string o; size_t i = 0;
    while (i < s.size()) { uint32_t c = u8next(s, i); if (c >= 0x30A1 && c <= 0x30F6) c -= 0x60; u8append(o, c); }
    return o;
}
// 한 단어의 후리가나: 한자 덩어리마다 읽기를 나눠 붙임 (送り仮名는 빼고). 解き明かす(トキアカス) → 解=と, 明=あ
inline void furiForToken(const std::string& surface, const std::string& reading, uint32_t base, std::vector<Furi>& out) {
    if (reading.empty() || reading == "*") return;
    struct Run { size_t b, e; bool kanji; std::vector<uint32_t> cps; };
    std::vector<Run> runs;
    bool anyKanji = false;
    for (size_t i = 0; i < surface.size();) {
        const size_t st = i; const uint32_t c = u8next(surface, i);
        const bool k = isKanji(c) || c == 0x30F6 /*ヶ*/;
        anyKanji |= k;
        uint32_t h = c; if (h >= 0x30A1 && h <= 0x30F6 && !k) h -= 0x60;
        if (runs.empty() || runs.back().kanji != k) runs.push_back({st, i, k, {}});
        runs.back().e = i; runs.back().cps.push_back(h);
    }
    if (!anyKanji) return;
    std::vector<uint32_t> r;
    { const std::string h = toHiragana(reading); size_t i = 0; while (i < h.size()) r.push_back(u8next(h, i)); }
    std::vector<std::pair<size_t, size_t>> assign(runs.size(), {0, 0});   // 한자 덩어리의 읽기 [시작, 끝)
    std::function<bool(size_t, size_t)> match = [&](size_t ri, size_t rp) -> bool {
        if (ri == runs.size()) return rp == r.size();
        const Run& u = runs[ri];
        if (!u.kanji) {
            if (rp + u.cps.size() > r.size()) return false;
            for (size_t k = 0; k < u.cps.size(); ++k) if (u.cps[k] != r[rp + k] && !(u.cps[k] == 0x30FC)) return false;   // ー 는 아무 모음
            return match(ri + 1, rp + u.cps.size());
        }
        for (size_t len = 1; rp + len <= r.size(); ++len) { assign[ri] = {rp, rp + len}; if (match(ri + 1, rp + len)) return true; }
        return false;
    };
    auto kanaOf = [&](size_t a, size_t b) { std::string o; for (size_t k = a; k < b; ++k) u8append(o, r[k]); return o; };
    if (match(0, 0)) {
        for (size_t ri = 0; ri < runs.size(); ++ri)
            if (runs[ri].kanji) out.push_back({base + (uint32_t)runs[ri].b, (uint32_t)(runs[ri].e - runs[ri].b), kanaOf(assign[ri].first, assign[ri].second)});
    } else {   // 읽기가 글자와 맞지 않으면(당て字 등) 단어 전체 위에
        out.push_back({base, (uint32_t)surface.size(), kanaOf(0, r.size())});
    }
}

// 형태소들을 원문에 맞춰 문절 조각으로: 원문은 그대로 보존(공백·기호·영문은 독음 없는 조각)
inline bool phraseSegments(const std::string& text, const std::vector<JpToken>& toks, std::vector<RubySeg>& segs, std::vector<Furi>* furi = nullptr) {
    segs.clear();
    if (furi) furi->clear();
    size_t pos = 0;
    size_t curStart = std::string::npos, curEnd = 0;
    std::string curKana;
    std::vector<Furi> curPieces;   // 이 문절의 형태소들 (원문 바이트 위치, 가나 읽기)
    bool lastAscii = false;        // 바로 앞 조각이 영어(ASCII) 낱말인가
    bool curGlue = false;
    const JpToken* prev = nullptr;
    auto flush = [&] {
        if (curStart == std::string::npos) return;
        std::string h = kanaToHangul(curKana);
        while (!h.empty() && h.back() == ' ') h.pop_back();
        size_t a = 0; while (a < h.size() && h[a] == ' ') ++a;
        RubySeg sg{text.substr(curStart, curEnd - curStart), h.substr(a), curGlue, {}};
        for (auto& pc : curPieces) sg.pieces.push_back({pc.start - (uint32_t)curStart, pc.len, pc.kana});
        segs.push_back(std::move(sg));
        curStart = std::string::npos; curKana.clear(); curGlue = false; curPieces.clear();
    };
    for (const JpToken& t : toks) {
        if (t.surface.empty()) continue;
        const size_t f = text.find(t.surface, pos);
        if (f == std::string::npos || f - pos > 24) return false;
        if (f > pos) { flush(); segs.push_back({text.substr(pos, f - pos), ""}); prev = nullptr; lastAscii = false; }   // 공백 등 → 문절 끊김
        const bool sym = isSymbolToken(t), latin = !hasJapaneseScript(t.surface);
        // 영어(ASCII) 낱말은 한글 독음 줄에도 그대로: summer rain 響いて → summer rain 히비이테
        bool ascii = true; for (unsigned char ch : t.surface) if (ch >= 0x80) { ascii = false; break; }
        bool hasAlnum = false; for (unsigned char ch : t.surface) if (std::isalnum(ch)) hasAlnum = true;
        if ((sym || latin) && ascii && (hasAlnum || (lastAscii && f == pos))) {
            if (lastAscii && f == pos && curStart == std::string::npos && !segs.empty()) { segs.back().text += t.surface; segs.back().ruby += t.surface; }   // don ' t → don't
            else { flush(); segs.push_back({t.surface, t.surface}); }
            lastAscii = true;
            prev = nullptr;
        } else if (sym || latin) {
            flush();
            segs.push_back({t.surface, ""});
            prev = nullptr;
            lastAscii = false;
        } else {
            lastAscii = false;
            const bool start = curStart == std::string::npos || !prev || startsPhrase(t, *prev);
            if (start) {
                flush(); curStart = f;
                // 「夢」を 처럼 기호 뒤에 조사·조동사로 시작하는 조각은 독음 줄에서 앞에 붙여 씀
                curGlue = !prev && t.phrase < 0 && (t.pos1 == "助詞" || t.pos1 == "助動詞") && !segs.empty() && !hasJapaneseScript(segs.back().text) && segs.back().text.find(' ') == std::string::npos;
            }
            const bool particle = t.phrase >= 0 ? (t.phrase == 0 && !start) : (t.pos1 == "助詞");
            const std::string tr = tokenReading(t, particle);
            curKana += tr;
            curPieces.push_back({(uint32_t)f, (uint32_t)t.surface.size(), tr});
            if (furi) furiForToken(t.surface, t.reading, (uint32_t)f, *furi);
            curEnd = f + t.surface.size();
            prev = &t;
        }
        pos = f + t.surface.size();
    }
    flush();
    if (pos < text.size()) segs.push_back({text.substr(pos), ""});
    // 인접한 독음 없는 조각(공백·기호)을 합쳐 둔다
    std::vector<RubySeg> m;
    for (auto& s : segs) {
        if (!m.empty() && s.ruby.empty() && m.back().ruby.empty() && !hasJapaneseScript(s.text) && !hasJapaneseScript(m.back().text)) m.back().text += s.text;
        else m.push_back(s);
    }
    segs.swap(m);
    return true;
}

// 분석기가 없을 때: 공백으로 나뉜 덩어리마다 가나 부분만 독음
inline void fallbackSegments(const std::string& text, std::vector<RubySeg>& segs) {
    segs.clear();
    size_t i = 0; std::string cur, kana, out, allKana; bool sp = false, latin = false;
    auto kflush = [&] { if (!kana.empty()) { out += kanaToHangul(kana); kana.clear(); } };
    auto flush = [&] {
        if (cur.empty()) return;
        kflush();
        std::string h = sp ? std::string() : latin ? out : kanaToHangul(allKana);
        while (!h.empty() && h.back() == ' ') h.pop_back();
        segs.push_back({cur, h}); cur.clear(); out.clear(); allKana.clear(); latin = false;
    };
    while (i < text.size()) {
        const size_t st = i; const uint32_t c = u8next(text, i);
        const bool isSp = c == ' ' || c == 0x3000;
        if (cur.empty()) sp = isSp; else if (isSp != sp) { flush(); sp = isSp; }
        cur += text.substr(st, i - st);
        if (isKana(c)) { kana += text.substr(st, i - st); allKana += text.substr(st, i - st); }
        else if (c < 0x80 && !isSp) { kflush(); out += (char)c; if (std::isalnum((int)c)) latin = true; }   // 영어는 독음 줄에도 그대로
    }
    flush();
}

// 한 줄의 독음 문자열 (문절 사이 띄어쓰기)
inline std::string rubyLine(const std::vector<RubySeg>& segs) {
    std::string s;
    for (auto& g : segs) if (!g.ruby.empty()) { if (!s.empty() && !g.glue) s += ' '; s += g.ruby; }
    return s;
}

// 곡 전체: 일본어 곡이면 줄마다 문절 조각과 독음을 만든다
inline void buildRuby(Lyrics& L, const JpAnalyzer& analyzer) {
    int textLines = 0, kanaLines = 0;
    for (auto& l : L.lines) if (!l.text.empty()) { ++textLines; if (hasKana(l.text)) ++kanaLines; }
    L.japanese = kanaLines >= 2 && kanaLines * 5 >= textLines;   // 20% 이상 가나 줄 → 일본어 곡
    L.rubyFromAnalyzer = false;
    if (!L.japanese) return;
    bool anyAnalyzer = false;
    for (auto& l : L.lines) {
        l.ruby.clear(); l.furi.clear(); l.japanese = false;
        if (l.text.empty()) continue;
        std::string disp;
        if (!l.words.empty()) { for (auto& w : l.words) disp += w.text; size_t a = 0; while (a < disp.size() && disp[a] == ' ') ++a; disp = disp.substr(a); }
        else disp = l.text;
        if (!hasJapaneseScript(disp)) continue;
        l.japanese = true;
        std::vector<JpToken> toks;
        if (analyzer && analyzer(disp, toks) && phraseSegments(disp, toks, l.ruby, &l.furi)) { anyAnalyzer = true; continue; }
        l.furi.clear();
        fallbackSegments(disp, l.ruby);
    }
    L.rubyFromAnalyzer = anyAnalyzer;
}

// 후리가나 표기 {漢字|かな} ↔ (본문, 후리가나 목록)
inline std::string plainFromAnnotated(const std::string& a, std::vector<Furi>* furi = nullptr) {
    std::string plain;
    for (size_t i = 0; i < a.size();) {
        if (a[i] == '{') {
            const size_t bar = a.find('|', i), close = a.find('}', i);
            if (bar != std::string::npos && close != std::string::npos && bar < close) {
                const std::string base = a.substr(i + 1, bar - i - 1), kana = trim(a.substr(bar + 1, close - bar - 1));
                if (furi && !kana.empty() && !base.empty()) furi->push_back({(uint32_t)plain.size(), (uint32_t)base.size(), kana});
                plain += base; i = close + 1; continue;
            }
        }
        plain += a[i++];
    }
    return plain;
}
inline std::string annotate(const std::string& text, std::vector<Furi> furi) {
    std::sort(furi.begin(), furi.end(), [](const Furi& a, const Furi& b) { return a.start < b.start; });
    std::string o; size_t p = 0;
    for (const Furi& f : furi) {
        if (f.start < p || f.start + f.len > text.size()) continue;
        o += text.substr(p, f.start - p);
        o += "{" + text.substr(f.start, f.len) + "|" + f.kana + "}";
        p = f.start + f.len;
    }
    return o + text.substr(p);
}
// 한자 덩어리(연속한 한자)의 바이트 범위들
inline std::vector<std::pair<uint32_t, uint32_t>> kanjiRuns(const std::string& text) {
    std::vector<std::pair<uint32_t, uint32_t>> r;
    for (size_t i = 0; i < text.size();) {
        const size_t st = i; const uint32_t c = u8next(text, i);
        if (!(isKanji(c) || c == 0x30F6)) continue;
        if (!r.empty() && r.back().first + r.back().second == st) r.back().second = (uint32_t)(i - r.back().first);
        else r.push_back({(uint32_t)st, (uint32_t)(i - st)});
    }
    return r;
}

// 후리가나를 고친 문절의 한글 독음 다시 만들기
//  형태소에 한자가 없으면 원래 읽기 그대로(조사 は→わ 등 유지), 한자가 있으면 고친 후리가나(없으면 자동 후리가나) + 가나로 다시 읽음
inline void rebuildReadingFromFuri(LyLine& l, const std::vector<Furi>& autoFuri) {
    auto covering = [](const std::vector<Furi>& fs, uint32_t pos) -> const Furi* {
        for (const Furi& f : fs) if (pos >= f.start && pos < f.start + f.len) return &f;
        return nullptr;
    };
    uint32_t segPos = 0;
    for (RubySeg& sg : l.ruby) {
        const uint32_t s0 = segPos, s1 = segPos + (uint32_t)sg.text.size();
        segPos = s1;
        if (sg.ruby.empty()) continue;
        // 이 문절에 바뀐 후리가나가 있는가 (자동과 다른 것)
        bool touched = false;
        for (const Furi& f : l.furi) if (f.start < s1 && f.start + f.len > s0) {
            const Furi* a = covering(autoFuri, f.start);
            if (!a || a->start != f.start || a->len != f.len || a->kana != f.kana) touched = true;
        }
        for (const Furi& a : autoFuri) if (a.start < s1 && a.start + a.len > s0 && !covering(l.furi, a.start)) touched = true;   // 후리가나를 지운 한자
        if (!touched) continue;
        std::vector<Furi> pieces = sg.pieces;
        if (pieces.empty()) pieces.push_back({0, (uint32_t)sg.text.size(), std::string()});
        std::string kana;
        for (const Furi& pc : pieces) {
            const std::string surf = sg.text.substr(pc.start, pc.len);
            bool hasK = false; { size_t i = 0; while (i < surf.size()) if (isKanji(u8next(surf, i))) hasK = true; }
            if (!hasK && !pc.kana.empty()) { kana += pc.kana; continue; }
            // 한자가 든 형태소: 글자마다 — 후리가나 범위 첫 글자에서 그 읽기, 나머지 한자는 건너뜀, 가나는 그대로
            const uint32_t base = s0 + pc.start;
            (void)base;
            for (size_t i = 0; i < surf.size();) {
                const size_t st = i; const uint32_t c = u8next(surf, i);
                const uint32_t pos = base + (uint32_t)st;
                const std::string ch = surf.substr(st, i - st);
                if (const Furi* f = covering(l.furi, pos)) { if (f->start == pos) kana += f->kana; continue; }
                if (const Furi* a = covering(autoFuri, pos)) {
                    if (covering(l.furi, a->start)) { if (isKana(c)) kana += ch; continue; }   // 자동 읽기가 고친 후리가나에 덮임
                    if (a->start == pos) kana += a->kana;
                    continue;
                }
                if (isKana(c)) kana += ch;
            }
        }
        std::string h = kanaToHangul(kana);
        while (!h.empty() && h.back() == ' ') h.pop_back();
        size_t a = 0; while (a < h.size() && h[a] == ' ') ++a;
        if (!h.substr(a).empty()) sg.ruby = h.substr(a);
    }
}

// 사용자가 고친 독음 적용: 띄어쓰기로 나눈 수가 문절 수와 같으면 문절마다, 아니면 줄 전체에 한 덩어리로
inline void applyRubyOverrides(Lyrics& L) {
    for (auto& l : L.lines) {
        // 고친 후리가나: 표기에서 뺀 본문이 화면 글과 같을 때만. 한글 독음을 직접 고치지 않았으면 고친 후리가나대로 다시 만듦
        if (!l.furiOverride.empty()) {
            std::string disp;
            if (!l.words.empty()) { for (auto& w : l.words) disp += w.text; size_t a = 0; while (a < disp.size() && disp[a] == ' ') ++a; disp = disp.substr(a); }
            else disp = l.text;
            std::vector<Furi> fu;
            if (plainFromAnnotated(l.furiOverride, &fu) == disp) {
                const std::vector<Furi> autoFuri = l.furi;
                l.furi = fu;
                if (hasJapaneseScript(l.text)) l.japanese = true;
                if (l.rubyOverride.empty()) rebuildReadingFromFuri(l, autoFuri);
            }
        }
        if (l.rubyOverride.empty() || l.text.empty()) continue;
        std::vector<std::string> parts; std::string cur;
        for (char c : l.rubyOverride) { if (c == ' ') { if (!cur.empty()) parts.push_back(cur); cur.clear(); } else cur += c; }
        if (!cur.empty()) parts.push_back(cur);
        if (parts.empty()) continue;
        std::vector<size_t> idx;
        for (size_t i = 0; i < l.ruby.size(); ++i) if (!l.ruby[i].ruby.empty()) idx.push_back(i);
        if (idx.size() != parts.size()) {   // 예전 독음(영어 낱말 없이 저장된 것)도 맞춰 줌
            std::vector<size_t> jp;
            for (size_t i : idx) if (l.ruby[i].ruby != l.ruby[i].text) jp.push_back(i);
            if (jp.size() == parts.size()) idx = jp;
        }
        if (!idx.empty() && idx.size() == parts.size()) {
            for (size_t k = 0; k < idx.size(); ++k) { l.ruby[idx[k]].ruby = parts[k]; l.ruby[idx[k]].glue = false; }
        } else {
            std::string disp;
            if (!l.words.empty()) { for (auto& w : l.words) disp += w.text; size_t a = 0; while (a < disp.size() && disp[a] == ' ') ++a; disp = disp.substr(a); }
            else disp = l.text;
            l.ruby.clear();
            l.ruby.push_back({disp, l.rubyOverride, false});
        }
        if (hasJapaneseScript(l.text)) l.japanese = true;
    }
}

}  // namespace kara
