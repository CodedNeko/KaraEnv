// lyrics.h — 가사 엔진 (플랫폼 독립)
//  * 파서: LRC(줄/단어 타임스탬프, [offset:]), WebVTT(유튜브 자막, 자동자막 단어 타이밍), LRCLIB Lyricsfile(YAML 단어 싱크)
//  * 최소 JSON 파서 (LRCLIB 응답용)
//  * 유튜브 제목 → 가수/제목 후보, LRCLIB 결과 고르기
//  * 자동 싱크: 음원에서 '목소리가 있는 구간'을 추정해 가사 타이밍과 맞는 오프셋을 찾음
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "dsp/core.h"

namespace kara {

// ====================================================================== 데이터
struct LyWord { double t = 0, end = 0; std::string text; };
struct Furi { uint32_t start = 0, len = 0; std::string kana; };   // 한자 위 후리가나: 화면 텍스트의 바이트 범위 + 읽기(히라가나)
// 원문 조각(문절) + 한글 독음(없으면 빈 문자열), glue: 독음 줄에서 앞 문절에 붙여 씀
//  pieces: 문절 안 형태소마다 (조각 안 바이트 범위, 그 형태소의 가나 읽기 — 조사 は→わ 반영). 후리가나를 고치면 이걸로 한글 독음을 다시 만듦
struct RubySeg { std::string text, ruby; bool glue = false; std::vector<Furi> pieces; };
struct LyLine {
    double t = 0, end = -1, wipeEnd = 0;   // 시작, 다음 줄 시작(또는 명시된 끝), 와이프 끝
    std::string text;
    std::vector<RubySeg> ruby;            // 일본어 줄일 때만 채워짐 (조각을 이으면 화면 표시 텍스트와 같음)
    bool japanese = false;
    std::vector<LyWord> words;            // 항상 채워짐 (단어 싱크가 없으면 음절 수로 나눈 추정치)
    bool realWords = false;
    std::string rubyOverride;             // 사용자가 직접 고친 독음 한 줄 (가사 편집, LRC 의 [kr:…])
    std::vector<Furi> furi;               // 일본어 줄의 한자 후리가나
    std::string furiOverride;             // 사용자가 고친 후리가나: {漢字|かな} 표기 (LRC 의 [fu:…])
    double userEnd = -1;                  // 사용자가 정한 줄 끝 시각 (와이프가 여기서 끝남, -1 = 자동)
    std::string unitPron;                 // 가사 편집의 싱크용 발음 "단어번호|한글;…" (화면엔 안 나옴, LRC 의 [kp:…])
};
struct Lyrics {
    std::vector<LyLine> lines;
    bool synced = false, wordSync = false, japanese = false, rubyFromAnalyzer = false;
    std::string source, trackName, artistName, plain;
    double duration = 0;
    bool empty() const { return lines.empty() && plain.empty(); }
    // 시간 t의 현재 줄 (없으면 -1)
    int lineAt(double t) const {
        int lo = 0, hi = (int)lines.size() - 1, r = -1;
        while (lo <= hi) { const int m = (lo + hi) / 2; if (lines[m].t <= t) { r = m; lo = m + 1; } else hi = m - 1; }
        return r;
    }
    int nextTextLine(int from) const {
        for (int i = std::max(0, from); i < (int)lines.size(); ++i) if (!lines[i].text.empty()) return i;
        return -1;
    }
};

// ====================================================================== UTF-8 / 문자열 유틸
inline uint32_t u8next(const std::string& s, size_t& i) {
    const unsigned char c = (unsigned char)s[i];
    uint32_t cp; int n;
    if (c < 0x80) { cp = c; n = 1; } else if ((c >> 5) == 6) { cp = c & 0x1F; n = 2; } else if ((c >> 4) == 14) { cp = c & 0x0F; n = 3; } else { cp = c & 0x07; n = 4; }
    for (int k = 1; k < n && i + k < s.size(); ++k) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
    i += n; return cp;
}
inline void u8append(std::string& s, uint32_t cp) {
    if (cp < 0x80) s += (char)cp;
    else if (cp < 0x800) { s += (char)(0xC0 | (cp >> 6)); s += (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { s += (char)(0xE0 | (cp >> 12)); s += (char)(0x80 | ((cp >> 6) & 0x3F)); s += (char)(0x80 | (cp & 0x3F)); }
    else { s += (char)(0xF0 | (cp >> 18)); s += (char)(0x80 | ((cp >> 12) & 0x3F)); s += (char)(0x80 | ((cp >> 6) & 0x3F)); s += (char)(0x80 | (cp & 0x3F)); }
}
inline std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') ++a;
    while (b > a && (unsigned char)s[b - 1] <= ' ') --b;
    return s.substr(a, b - a);
}
inline std::string lowerAscii(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a'); return s; }
inline std::vector<std::string> splitLines(const std::string& s) {
    std::vector<std::string> out; std::string cur;
    for (char c : s) { if (c == '\n') { if (!cur.empty() && cur.back() == '\r') cur.pop_back(); out.push_back(cur); cur.clear(); } else cur += c; }
    if (!cur.empty()) { if (cur.back() == '\r') cur.pop_back(); out.push_back(cur); }
    return out;
}
// 노래 부르는 데 걸리는 대략의 음절 수 (와이프 속도 추정용)
inline float syllables(const std::string& s) {
    float n = 0; size_t i = 0; bool inVowel = false, inWord = false; int wordVowels = 0;
    auto endWord = [&] { if (inWord) n += std::max(1, wordVowels); inWord = false; wordVowels = 0; inVowel = false; };
    while (i < s.size()) {
        const uint32_t cp = u8next(s, i);
        if ((cp >= 0xAC00 && cp <= 0xD7A3) || (cp >= 0x3040 && cp <= 0x30FF) || (cp >= 0x4E00 && cp <= 0x9FFF)) { endWord(); n += 1; continue; }
        const bool letter = (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') || (cp >= 0xC0 && cp < 0x250);
        if (!letter) { endWord(); continue; }
        inWord = true;
        const char c = (char)((cp < 128) ? (cp | 0x20) : 'x');
        const bool v = strchr("aeiouy", c) != nullptr;
        if (v && !inVowel) ++wordVowels;
        inVowel = v;
    }
    endWord();
    return n;
}

// ====================================================================== 마무리: 끝 시간·와이프·단어
inline void finalizeLyrics(Lyrics& L, double songLen) {
    std::stable_sort(L.lines.begin(), L.lines.end(), [](const LyLine& a, const LyLine& b) { return a.t < b.t; });
    // 같은 시간·같은 텍스트 중복 제거
    std::vector<LyLine> out;
    for (auto& l : L.lines) {
        if (!out.empty() && std::fabs(out.back().t - l.t) < 0.02 && out.back().text == l.text) continue;
        out.push_back(l);
    }
    L.lines.swap(out);
    L.wordSync = false;
    for (size_t i = 0; i < L.lines.size(); ++i) {
        LyLine& l = L.lines[i];
        const double next = i + 1 < L.lines.size() ? L.lines[i + 1].t : (songLen > 0 ? songLen : l.t + 8.0);
        if (l.end <= l.t) l.end = next;
        l.end = std::min(l.end, std::max(next, l.t + 0.3));
        if (l.text.empty()) { l.wipeEnd = l.t; l.words.clear(); continue; }
        const bool hasEnd = l.userEnd > l.t + 0.05;
        if (l.realWords && !l.words.empty()) {
            L.wordSync = true;
            for (size_t k = 0; k < l.words.size(); ++k)
                l.words[k].end = k + 1 < l.words.size() ? l.words[k + 1].t : (hasEnd ? std::max(l.words[k].t + 0.05, l.userEnd) : std::max(l.words[k].t + 0.2, l.end));
            l.wipeEnd = l.words.back().end;
        } else {
            // 음절 수로 추정: 한 음절 0.3초 정도, 다음 줄 전에는 끝남 (끝 시각을 정했으면 그때까지)
            const float syl = std::max(1.0f, syllables(l.text));
            const double est = std::clamp((double)syl * 0.30, 1.0, 12.0);
            l.wipeEnd = hasEnd ? l.userEnd : l.t + std::min(est, std::max(0.4, (l.end - l.t) - 0.15));
            // 공백 기준으로 단어를 나누고 음절 비율로 시간 배분
            l.words.clear();
            std::vector<std::string> parts; std::string cur;
            for (char c : l.text) { cur += c; if (c == ' ') { parts.push_back(cur); cur.clear(); } }
            if (!cur.empty()) parts.push_back(cur);
            double total = 0; std::vector<double> w;
            for (auto& p : parts) { const double sy = std::max(0.5f, syllables(p)); w.push_back(sy); total += sy; }
            double t = l.t;
            for (size_t k = 0; k < parts.size(); ++k) {
                const double d = (l.wipeEnd - l.t) * w[k] / total;
                l.words.push_back({t, t + d, parts[k]}); t += d;
            }
        }
    }
    L.synced = !L.lines.empty();
    if (L.duration <= 0) L.duration = songLen;
}

// 시간 t에서 줄 l의 와이프 진행: 단어 k까지 완료 + 단어 k 안에서 frac
inline void wipeState(const LyLine& l, double t, int& word, float& frac) {
    word = -1; frac = 0;
    if (l.words.empty() || t < l.t) return;
    for (size_t k = 0; k < l.words.size(); ++k) {
        const LyWord& w = l.words[k];
        if (t < w.t) { word = (int)k - 1; frac = 1; return; }
        if (t < w.end) { word = (int)k; frac = (float)std::clamp((t - w.t) / std::max(0.05, w.end - w.t), 0.0, 1.0); return; }
    }
    word = (int)l.words.size() - 1; frac = 1;
}

// ====================================================================== 파서: LRC
inline bool parseTimeTag(const std::string& s, double& t) {  // "mm:ss.xx" / "mm:ss" / "h:mm:ss.xxx"
    int parts[3] = {0, 0, 0}; int np = 0; double frac = 0; size_t i = 0;
    if (s.empty() || !isdigit((unsigned char)s[0])) return false;
    while (i < s.size() && np < 3) {
        int v = 0; size_t st = i;
        while (i < s.size() && isdigit((unsigned char)s[i])) v = v * 10 + (s[i++] - '0');
        if (i == st) return false;
        parts[np++] = v;
        if (i < s.size() && s[i] == ':') { ++i; continue; }
        if (i < s.size() && (s[i] == '.' || s[i] == ',')) {
            ++i; double m = 0.1;
            while (i < s.size() && isdigit((unsigned char)s[i])) { frac += (s[i++] - '0') * m; m *= 0.1; }
        }
        break;
    }
    if (i != s.size() || np < 2) return false;
    t = np == 3 ? parts[0] * 3600.0 + parts[1] * 60.0 + parts[2] : parts[0] * 60.0 + parts[1];
    t += frac;
    return true;
}

inline Lyrics parseLRC(const std::string& src, double songLen = 0) {
    Lyrics L; L.source = "LRC";
    double offset = 0;
    size_t lastFirst = 0, lastCount = 0;   // 바로 앞 가사 줄로 추가된 줄들 ([kr:] 독음을 붙일 대상)
    for (const std::string& raw : splitLines(src)) {
        std::string line = trim(raw);
        std::vector<double> times;
        size_t p = 0;
        while (p < line.size() && line[p] == '[') {
            const size_t q = line.find(']', p);
            if (q == std::string::npos) break;
            const std::string tag = line.substr(p + 1, q - p - 1);
            double t;
            if (parseTimeTag(tag, t)) times.push_back(t);
            else {
                const size_t c = tag.find(':');
                if (c != std::string::npos) {
                    const std::string k = lowerAscii(trim(tag.substr(0, c))), v = trim(tag.substr(c + 1));
                    if (k == "offset") offset = std::atof(v.c_str()) / 1000.0;
                    else if (k == "ti") L.trackName = v;
                    else if (k == "ar") L.artistName = v;
                    else if (k == "kr") for (size_t j = lastFirst; j < lastFirst + lastCount && j < L.lines.size(); ++j) L.lines[j].rubyOverride = v;
                    else if (k == "fu") for (size_t j = lastFirst; j < lastFirst + lastCount && j < L.lines.size(); ++j) L.lines[j].furiOverride = v;
                    else if (k == "kp") for (size_t j = lastFirst; j < lastFirst + lastCount && j < L.lines.size(); ++j) L.lines[j].unitPron = v;
                }
            }
            p = q + 1;
        }
        if (times.empty()) continue;
        std::string rest = line.substr(p);
        // 확장 LRC: <mm:ss.xx>단어
        LyLine base;
        std::string text;
        size_t i = 0; double wt = -1; std::string wtext;
        bool hasWordTags = false;
        while (i < rest.size()) {
            if (rest[i] == '<') {
                const size_t q = rest.find('>', i);
                double t;
                if (q != std::string::npos && parseTimeTag(rest.substr(i + 1, q - i - 1), t)) {
                    if (wt >= 0 && !wtext.empty()) base.words.push_back({wt, 0, wtext});
                    wtext.clear(); wt = t; hasWordTags = true; i = q + 1; continue;
                }
            }
            wtext += rest[i]; text += rest[i]; ++i;
        }
        if (hasWordTags && wt >= 0 && !trim(wtext).empty()) base.words.push_back({wt, 0, wtext});
        else if (hasWordTags && wt >= 0) base.userEnd = wt;   // 끝에 붙은 <mm:ss.xx> = 줄 끝 시각
        base.text = trim(text);
        base.realWords = hasWordTags && !base.words.empty();
        lastFirst = L.lines.size(); lastCount = times.size();
        for (double t : times) {
            LyLine l = base; l.t = t - offset;
            for (auto& w : l.words) w.t -= offset;
            if (l.userEnd >= 0) l.userEnd -= offset;
            if (times.size() > 1 && (l.realWords || l.userEnd >= 0)) {  // 여러 시각에 반복되는 줄의 단어 타이밍은 첫 시각 기준 → 상대 이동
                const double d = t - times[0];
                for (auto& w : l.words) w.t += d;
                if (l.userEnd >= 0) l.userEnd += d;
            }
            L.lines.push_back(l);
        }
    }
    finalizeLyrics(L, songLen);
    return L;
}

// ====================================================================== LRC 로 쓰기 (가사 편집 저장)
inline std::string lrcTime(double t) {
    t = std::max(0.0, t);
    const int cs = (int)std::lround(t * 100.0);
    char b[32]; snprintf(b, sizeof b, "%02d:%02d.%02d", cs / 6000, (cs / 100) % 60, cs % 100);
    return b;
}
// 단어 싱크가 있으면 확장 LRC(<mm:ss.xx>), 고친 독음은 줄 다음에 [kr:…]
inline std::string lyricsToLRC(const Lyrics& L, double shift = 0) {
    std::string o;
    if (!L.trackName.empty()) o += "[ti:" + L.trackName + "]\n";
    if (!L.artistName.empty()) o += "[ar:" + L.artistName + "]\n";
    for (const auto& l : L.lines) {
        o += "[" + lrcTime(l.t + shift) + "]";
        if (l.realWords && !l.words.empty()) for (const auto& w : l.words) o += "<" + lrcTime(w.t + shift) + ">" + w.text;
        else o += l.text;
        if (l.userEnd > l.t + 0.05 && !l.text.empty()) o += "<" + lrcTime(l.userEnd + shift) + ">";   // 줄 끝 시각
        o += "\n";
        if (!l.rubyOverride.empty()) o += "[kr:" + l.rubyOverride + "]\n";
        if (!l.furiOverride.empty()) o += "[fu:" + l.furiOverride + "]\n";
        if (!l.unitPron.empty() && l.realWords) o += "[kp:" + l.unitPron + "]\n";
    }
    return o;
}

// ====================================================================== 파서: WebVTT (유튜브 자막)
inline std::string stripTagsAndEntities(const std::string& s) {
    std::string o; bool tag = false;
    for (char c : s) { if (c == '<') tag = true; else if (c == '>') tag = false; else if (!tag) o += c; }
    auto rep = [&](const char* a, const char* b) { size_t p; while ((p = o.find(a)) != std::string::npos) o.replace(p, strlen(a), b); };
    rep("&amp;", "&"); rep("&lt;", "<"); rep("&gt;", ">"); rep("&nbsp;", " "); rep("&#39;", "'"); rep("&quot;", "\"");
    return o;
}
inline bool isNoiseCaption(const std::string& t) {
    const std::string s = lowerAscii(trim(t));
    if (s.empty()) return true;
    static const char* noise[] = {"[music]", "[음악]", "[音楽]", "[applause]", "[박수]", "♪", "♪♪", "[instrumental]", "(music)"};
    for (auto n : noise) if (s == n) return true;
    std::string x; size_t i = 0;
    while (i < s.size()) { const uint32_t cp = u8next(s, i); if (cp != 0x266A && cp != 0x266B && cp != ' ') u8append(x, cp); }
    return x.empty();
}
inline Lyrics parseVTT(const std::string& src, double songLen = 0) {
    Lyrics L; L.source = "YouTube 자막";
    auto lines = splitLines(src);
    std::string lastText;
    for (size_t i = 0; i < lines.size(); ++i) {
        const size_t arrow = lines[i].find("-->");
        if (arrow == std::string::npos) continue;
        double t0, t1;
        std::string a = trim(lines[i].substr(0, arrow)), b = trim(lines[i].substr(arrow + 3));
        b = b.substr(0, b.find(' '));
        if (!parseTimeTag(a, t0) || !parseTimeTag(b, t1)) continue;
        std::vector<std::string> txt;
        size_t j = i + 1;
        for (; j < lines.size() && !trim(lines[j]).empty(); ++j) txt.push_back(lines[j]);
        i = j;
        if (txt.empty()) continue;
        // 자동 자막: 단어 타임스탬프가 있는 줄이 '새 줄'
        int timed = -1;
        for (int k = (int)txt.size() - 1; k >= 0; --k) if (txt[k].find("<0") != std::string::npos || txt[k].find("<1") != std::string::npos) { timed = k; break; }
        LyLine l; l.t = t0; l.end = t1;
        if (timed >= 0) {
            const std::string& s = txt[timed];
            size_t p = 0; double wt = t0; std::string cur;
            while (p < s.size()) {
                if (s[p] == '<') {
                    const size_t q = s.find('>', p);
                    if (q == std::string::npos) break;
                    double t;
                    if (parseTimeTag(s.substr(p + 1, q - p - 1), t)) {
                        const std::string w = stripTagsAndEntities(cur);
                        if (!trim(w).empty()) l.words.push_back({wt, 0, w});
                        cur.clear(); wt = t;
                    } else cur += s.substr(p, q - p + 1);
                    p = q + 1; continue;
                }
                cur += s[p++];
            }
            const std::string w = stripTagsAndEntities(cur);
            if (!trim(w).empty()) l.words.push_back({wt, 0, w});
            for (auto& w2 : l.words) l.text += w2.text;
            l.text = trim(l.text);
            l.realWords = l.words.size() > 1;
            if (!l.realWords) l.words.clear();
        } else {
            std::string joined;
            for (auto& s : txt) { if (!joined.empty()) joined += ' '; joined += trim(stripTagsAndEntities(s)); }
            // 굴러가는 자막(이전 줄 + 새 줄)의 반복 제거
            if (!lastText.empty() && joined.rfind(lastText, 0) == 0) joined = trim(joined.substr(lastText.size()));
            l.text = joined;
        }
        if (isNoiseCaption(l.text) || l.text == lastText || (t1 - t0) < 0.05) continue;
        lastText = l.text;
        L.lines.push_back(l);
    }
    finalizeLyrics(L, songLen);
    return L;
}

// ====================================================================== 파서: LRCLIB Lyricsfile (YAML, 단어 싱크)
inline std::string yamlScalar(std::string v) {
    v = trim(v);
    if (v.size() >= 2 && v.front() == '\'' && v.back() == '\'') {
        std::string o; for (size_t i = 1; i + 1 < v.size(); ++i) { o += v[i]; if (v[i] == '\'' && v[i + 1] == '\'') ++i; } return o;
    }
    if (v.size() >= 2 && v.front() == '"' && v.back() == '"') {
        std::string o;
        for (size_t i = 1; i + 1 < v.size(); ++i) {
            if (v[i] != '\\') { o += v[i]; continue; }
            const char c = v[++i];
            if (c == 'n') o += '\n'; else if (c == 't') o += '\t';
            else if (c == 'u' && i + 4 < v.size()) { u8append(o, (uint32_t)strtoul(v.substr(i + 1, 4).c_str(), nullptr, 16)); i += 4; }
            else o += c;
        }
        return o;
    }
    return v;
}
inline Lyrics parseLyricsfile(const std::string& src, double songLen = 0) {
    Lyrics L; L.source = "LRCLIB 단어 싱크";
    bool inLines = false;
    int lineIndent = -1;
    LyLine* cur = nullptr; LyWord* curWord = nullptr; std::string* lastScalar = nullptr; int lastScalarIndent = 0;
    for (const std::string& raw : splitLines(src)) {
        if (trim(raw).empty()) continue;
        int ind = 0; while (ind < (int)raw.size() && raw[ind] == ' ') ++ind;
        std::string s = raw.substr(ind);
        if (ind == 0 && s.rfind("lines:", 0) == 0) { inLines = true; continue; }
        if (ind == 0 && s.back() == ':' ) { inLines = false; continue; }
        if (!inLines) continue;
        bool item = false;
        if (s.rfind("- ", 0) == 0) { item = true; s = s.substr(2); ind += 2; }
        const size_t c = s.find(':');
        const bool isKey = c != std::string::npos && c > 0 && s.find(' ') > c;
        if (!isKey) {  // 여러 줄 평문 스칼라의 이어지는 줄
            if (lastScalar && ind > lastScalarIndent) { *lastScalar += ' '; *lastScalar += trim(s); }
            continue;
        }
        const std::string key = s.substr(0, c), val = s.substr(c + 1);
        if (item && key == "text") {
            if (lineIndent < 0 || ind <= lineIndent) {
                lineIndent = ind;
                L.lines.push_back(LyLine()); cur = &L.lines.back(); curWord = nullptr;
                cur->text = yamlScalar(val); lastScalar = &cur->text;
            } else if (cur) {
                cur->words.push_back(LyWord()); curWord = &cur->words.back();
                curWord->text = yamlScalar(val); lastScalar = &curWord->text;
            }
            lastScalarIndent = ind;
            continue;
        }
        lastScalar = nullptr;
        if (!cur) continue;
        const double ms = std::atof(val.c_str()) / 1000.0;
        if (key == "start_ms") { if (curWord && ind > lineIndent) curWord->t = ms; else cur->t = ms; }
        else if (key == "end_ms") { if (curWord && ind > lineIndent) curWord->end = ms; else cur->end = ms; }
        else if (key == "words") curWord = nullptr;
    }
    for (auto& l : L.lines) {
        if (!l.words.empty()) {
            std::string t; for (auto& w : l.words) t += w.text;
            l.text = trim(t); l.realWords = true;
        } else l.text = trim(l.text);
    }
    finalizeLyrics(L, songLen);
    return L;
}

// 동기 정보 없는 가사
inline Lyrics plainLyrics(const std::string& text) {
    Lyrics L; L.source = "가사 (싱크 없음)"; L.plain = text; L.synced = false; return L;
}

// ====================================================================== 최소 JSON
struct Json {
    enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
    bool b = false; double n = 0; std::string s;
    std::vector<Json> a; std::vector<std::pair<std::string, Json>> o;
    const Json& operator[](const char* k) const {
        static const Json nil;
        for (auto& kv : o) if (kv.first == k) return kv.second;
        return nil;
    }
    std::string str() const { return type == Str ? s : std::string(); }
    double num() const { return type == Num ? n : 0.0; }
    bool truthy() const { return type == Bool ? b : (type == Str ? !s.empty() : type != Null); }
};
class JsonParser {
public:
    explicit JsonParser(const std::string& src) : p(src.data()), e(src.data() + src.size()) {}
    bool parse(Json& out) { ws(); if (!value(out, 0)) return false; ws(); return p == e; }
private:
    const char *p, *e;
    void ws() { while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) ++p; }
    bool lit(const char* s) { const size_t n = strlen(s); if ((size_t)(e - p) < n || memcmp(p, s, n)) return false; p += n; return true; }
    bool str(std::string& o) {
        if (p >= e || *p != '"') return false;
        ++p;
        while (p < e && *p != '"') {
            if (*p != '\\') { o += *p++; continue; }
            if (++p >= e) return false;
            const char c = *p++;
            switch (c) {
                case 'n': o += '\n'; break; case 't': o += '\t'; break; case 'r': o += '\r'; break;
                case 'b': o += '\b'; break; case 'f': o += '\f'; break;
                case 'u': {
                    if (e - p < 4) return false;
                    uint32_t cp = (uint32_t)strtoul(std::string(p, 4).c_str(), nullptr, 16); p += 4;
                    if (cp >= 0xD800 && cp < 0xDC00 && e - p >= 6 && p[0] == '\\' && p[1] == 'u') {
                        const uint32_t lo = (uint32_t)strtoul(std::string(p + 2, 4).c_str(), nullptr, 16);
                        if (lo >= 0xDC00 && lo < 0xE000) { cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); p += 6; }
                    }
                    u8append(o, cp); break;
                }
                default: o += c;
            }
        }
        if (p >= e) return false;
        ++p; return true;
    }
    bool value(Json& v, int depth) {
        if (depth > 64) return false;
        ws(); if (p >= e) return false;
        if (*p == '{') {
            v.type = Json::Obj; ++p; ws();
            if (p < e && *p == '}') { ++p; return true; }
            for (;;) {
                ws(); std::string k; if (!str(k)) return false;
                ws(); if (p >= e || *p != ':') return false; ++p;
                Json c; if (!value(c, depth + 1)) return false;
                v.o.emplace_back(std::move(k), std::move(c));
                ws(); if (p < e && *p == ',') { ++p; continue; }
                if (p < e && *p == '}') { ++p; return true; }
                return false;
            }
        }
        if (*p == '[') {
            v.type = Json::Arr; ++p; ws();
            if (p < e && *p == ']') { ++p; return true; }
            for (;;) {
                Json c; if (!value(c, depth + 1)) return false;
                v.a.push_back(std::move(c));
                ws(); if (p < e && *p == ',') { ++p; continue; }
                if (p < e && *p == ']') { ++p; return true; }
                return false;
            }
        }
        if (*p == '"') { v.type = Json::Str; return str(v.s); }
        if (lit("true")) { v.type = Json::Bool; v.b = true; return true; }
        if (lit("false")) { v.type = Json::Bool; v.b = false; return true; }
        if (lit("null")) { v.type = Json::Null; return true; }
        char* end = nullptr; v.n = strtod(p, &end);
        if (end == p) return false;
        v.type = Json::Num; p = end; return true;
    }
};
inline bool parseJson(const std::string& s, Json& out) { return JsonParser(s).parse(out); }

// LRCLIB 레코드 → Lyrics (단어 싱크 > 줄 싱크 > 싱크 없음)
inline Lyrics lyricsFromLrclib(const Json& r, double songLen) {
    Lyrics L;
    if (r["hasWordSync"].truthy() && r["lyricsfile"].type == Json::Str) {
        L = parseLyricsfile(r["lyricsfile"].s, songLen);
        if (L.lines.size() < 3) L = Lyrics();
    }
    if (L.lines.empty() && r["syncedLyrics"].type == Json::Str) { L = parseLRC(r["syncedLyrics"].s, songLen); L.source = "LRCLIB 동기 가사"; }
    if (L.lines.empty() && r["plainLyrics"].type == Json::Str) L = plainLyrics(r["plainLyrics"].s);
    L.trackName = r["trackName"].str(); L.artistName = r["artistName"].str();
    if (L.source.empty() || L.source == "LRC") L.source = "LRCLIB";
    L.duration = r["duration"].num();
    return L;
}

// ====================================================================== 유튜브 제목 → 검색 후보
inline std::string urlEncode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string o;
    for (unsigned char c : s) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
        else { o += '%'; o += hex[c >> 4]; o += hex[c & 15]; }
    }
    return o;
}
inline bool containsNoiseWord(const std::string& s) {
    const std::string l = lowerAscii(s);
    static const char* kw[] = {"mv", "m/v", "official", "video", "audio", "lyric", "visualizer", "live", "4k", "hd", "karaoke", "inst",
                               "mr", "tj", "ky", "performance", "teaser", "ver.", "version", "remaster", "가사", "노래방", "반주",
                               "태진", "금영", "라이브", "공식", "뮤직비디오", "자막", "lyrics", "color coded", "sub", "eng", "han", "rom",
                               "カラオケ", "歌詞", "ガイド", "joysound"};
    for (auto k : kw) if (l.find(k) != std::string::npos) return true;
    return false;
}
// keepBracketText=false: 괄호 안 내용을 모두 지움
inline std::string cleanTitle(const std::string& in, bool removeAllBrackets) {
    static const std::pair<const char*, const char*> br[] = {{"(", ")"}, {"[", "]"}, {"{", "}"}, {"<", ">"}, {"【", "】"}, {"「", "」"}, {"『", "』"}, {"〈", "〉"}, {"《", "》"}, {"（", "）"}};
    std::string s = in;
    for (int pass = 0; pass < 4; ++pass)
        for (auto& b : br) {
            size_t a;
            size_t from = 0;
            while ((a = s.find(b.first, from)) != std::string::npos) {
                const size_t z = s.find(b.second, a + strlen(b.first));
                if (z == std::string::npos) break;
                const std::string inner = s.substr(a + strlen(b.first), z - a - strlen(b.first));
                if (removeAllBrackets || containsNoiseWord(inner)) s.replace(a, z + strlen(b.second) - a, " ");
                else from = z + 1;
            }
        }
    // 남은 잡음 단어 (단어 단위)
    std::vector<std::string> toks; std::string cur;
    for (char c : s) { if (c == ' ') { if (!cur.empty()) toks.push_back(cur); cur.clear(); } else cur += c; }
    if (!cur.empty()) toks.push_back(cur);
    static const char* drop[] = {"mv", "m/v", "official", "video", "audio", "lyrics", "lyric", "karaoke", "inst", "instrumental", "mr", "가사", "노래방", "반주",
                                 "4k", "hd", "#shorts", "tj", "ky", "tj노래방", "금영", "태진", "금영노래방", "태진노래방", "노래방반주",
                                 "カラオケ", "歌詞", "ガイドなし", "ガイドあり", "off", "vocal", "노래방mr", "joysound", "dam"};
    std::string o;
    for (auto& t : toks) {
        const std::string l = lowerAscii(t);
        bool d = false; for (auto x : drop) if (l == x) d = true;
        if (!d) { if (!o.empty()) o += ' '; o += t; }
    }
    o = trim(o);
    while (!o.empty() && strchr("-|/:~·", o.back())) o = trim(o.substr(0, o.size() - 1));
    while (!o.empty() && strchr("-|/:~·", o.front())) o = trim(o.substr(1));
    return o;
}
struct SongQuery { std::string artist, track, q; };
// "IU(아이유)" → "아이유" (괄호 속 다른 이름)
inline std::string bracketAlt(const std::string& p) {
    const size_t a = p.find('('), z = p.rfind(')');
    if (a == std::string::npos || z == std::string::npos || z <= a + 1) return "";
    const std::string inner = trim(p.substr(a + 1, z - a - 1));
    return containsNoiseWord(inner) ? "" : inner;
}
inline std::vector<SongQuery> buildQueries(const std::string& title, const std::string& metaArtist, const std::string& metaTrack, const std::string& uploader) {
    std::vector<SongQuery> out;
    auto add = [&](SongQuery q) {
        q.artist = trim(q.artist); q.track = trim(q.track); q.q = trim(q.q);
        if (q.track.empty() && q.q.empty()) return;
        for (auto& x : out) if (x.artist == q.artist && x.track == q.track && x.q == q.q) return;
        out.push_back(q);
    };
    auto ok = [](const std::string& s) { return !s.empty() && s != "-" && s != "NA"; };
    if (ok(metaTrack) && ok(metaArtist)) add({metaArtist, metaTrack, ""});
    static const char* seps[] = {" - ", " – ", " — ", " | ", " / ", "｜", " _ ", " : "};
    bool split = false;
    for (bool all : {false, true}) {
        const std::string c = cleanTitle(title, false);
        std::string base = all ? cleanTitle(title, true) : c;
        for (auto sp : seps) {
            const size_t k = base.find(sp);
            if (k == std::string::npos) continue;
            std::string a = trim(base.substr(0, k)), b = trim(base.substr(k + strlen(sp)));
            for (auto sp2 : seps) { const size_t k2 = b.find(sp2); if (k2 != std::string::npos) b = trim(b.substr(0, k2)); }
            if (a.empty() || b.empty()) break;
            split = true;
            add({a, b, ""}); add({b, a, ""});
            if (!all) {  // 괄호 속 다른 이름 조합 (예: IU(아이유) → 아이유)
                const std::string aa = bracketAlt(a), bb = bracketAlt(b);
                if (!aa.empty() || !bb.empty()) {
                    const std::string a2 = aa.empty() ? cleanTitle(a, true) : aa, b2 = bb.empty() ? cleanTitle(b, true) : bb;
                    add({a2, b2, ""}); add({b2, a2, ""});
                }
            }
            break;
        }
    }
    if (!split) {
        std::string up = uploader;
        for (const char* suf : {" - Topic", "VEVO", "Official", "official"}) { const size_t k = up.find(suf); if (k != std::string::npos) up = up.substr(0, k); }
        up = trim(up);
        const std::string c = cleanTitle(title, true);
        if (ok(up) && !containsNoiseWord(up) && c.find(up) == std::string::npos) add({up, c, ""});
        add({"", "", c});
        add({"", "", cleanTitle(title, false)});
    }
    if (out.size() > 5) out.resize(5);
    return out;
}
inline std::string normKey(const std::string& s) {  // 비교용: 소문자, 글자/숫자만
    std::string o; size_t i = 0;
    while (i < s.size()) {
        const uint32_t cp = u8next(s, i);
        if (cp < 128) { if (isalnum((int)cp)) o += (char)tolower((int)cp); }
        else if ((cp >= 0x2000 && cp <= 0x206F) || (cp >= 0x3000 && cp <= 0x303F) || (cp >= 0xFF01 && cp <= 0xFF0F) || cp == 0x00B7) continue;  // 구두점·괄호
        else u8append(o, cp);
    }
    return o;
}
// LRCLIB 검색 결과 배열에서 가장 맞는 것 (없으면 -1)
inline int pickLrclib(const Json& arr, double songLen, const std::string& title, double maxDiff = 25.0, bool requireTitle = false) {
    if (arr.type != Json::Arr) return -1;
    const std::string nt = normKey(title);
    int best = -1; double bestScore = -1e9;
    for (size_t i = 0; i < arr.a.size(); ++i) {
        const Json& r = arr.a[i];
        if (r["instrumental"].truthy()) continue;
        {   // 반주 버전 레코드 제외
            const std::string tl = lowerAscii(r["trackName"].str());
            if (tl.find("instrumental") != std::string::npos || tl.find("inst.") != std::string::npos || tl.find("off vocal") != std::string::npos ||
                tl.find("karaoke") != std::string::npos || tl.find("(inst)") != std::string::npos || tl.find("カラオケ") != std::string::npos) continue;
        }
        const bool synced = r["syncedLyrics"].type == Json::Str && !r["syncedLyrics"].s.empty();
        const bool plain = r["plainLyrics"].type == Json::Str && !r["plainLyrics"].s.empty();
        if (!synced && !plain) continue;
        const double diff = songLen > 0 ? std::fabs(r["duration"].num() - songLen) : 0;
        if (diff > maxDiff) continue;
        double sc = -diff * 1.5 + (synced ? 30 : 0) + (r["hasWordSync"].truthy() ? 8 : 0);
        const std::string tn = normKey(r["trackName"].str()), an = normKey(r["artistName"].str());
        bool titleHit = false;
        if (!tn.empty() && nt.find(tn) != std::string::npos) { sc += 25; titleHit = true; }
        if (!an.empty() && nt.find(an) != std::string::npos) sc += 12;
        // "Through the Night (밤편지)" 처럼 괄호로 다른 이름이 붙은 경우: 괄호 앞/속 이름 중 하나라도 맞으면 인정
        if (!titleHit) {
            const std::string raw = r["trackName"].str(); const size_t pa = raw.find('(');
            if (pa != std::string::npos) {
                const std::string a1 = normKey(raw.substr(0, pa)), a2 = normKey(bracketAlt(raw));
                if ((!a1.empty() && nt.find(a1) != std::string::npos) || (!a2.empty() && nt.find(a2) != std::string::npos)) { sc += 20; titleHit = true; }
            }
        }
        if (requireTitle && !titleHit) continue;
        if (sc > bestScore) { bestScore = sc; best = (int)i; }
    }
    return best;
}

// ====================================================================== 자동 싱크
//  가운데에 놓인(좌우가 같은) 250~3500Hz 성분 = 보컬일 가능성이 큼.
//  그 세기 곡선과 '가사 줄이 불리는 구간'의 상관이 가장 큰 시간 차를 찾는다.
//  반주(MR)만 있는 영상은 목소리가 없어 신뢰도가 낮게 나오며, 그때는 적용하지 않는다.
struct AlignResult { double offset = 0; float confidence = 0; bool ok = false; };
inline AlignResult autoAlignLyrics(const float* stereo, uint64_t frames, uint32_t sr, const Lyrics& L, double maxShift = 25.0) {
    AlignResult res;
    if (!L.synced || L.lines.size() < 4 || frames < sr * 20ull) return res;
    const double hop = 0.05;
    const int N = 2048, H = (int)(hop * sr);
    const int nf = (int)((frames - N) / H);
    if (nf < 100) return res;
    FFT fft; fft.prepare(N);
    std::vector<float> win(N); for (int i = 0; i < N; ++i) win[i] = 0.5f - 0.5f * std::cos(kTwoPi * i / N);
    std::vector<std::complex<float>> M(N), Sd(N);
    const int k0 = (int)(250.0 * N / sr), k1 = (int)(3500.0 * N / sr);
    std::vector<float> f(nf);
    for (int fr = 0; fr < nf; ++fr) {
        const float* p = stereo + (size_t)fr * H * 2;
        for (int i = 0; i < N; ++i) {
            const float l = p[2 * i], r = p[2 * i + 1];
            M[i] = std::complex<float>((l + r) * 0.5f * win[i], 0); Sd[i] = std::complex<float>((l - r) * 0.5f * win[i], 0);
        }
        fft.forward(M.data()); fft.forward(Sd.data());
        double em = 0, es = 0;
        for (int k = k0; k <= k1; ++k) { em += std::norm(M[k]); es += std::norm(Sd[k]); }
        const double lm = std::log(em + 1e-9), ratio = std::log(em + 1e-9) - std::log(es + 1e-9);
        f[fr] = (float)(lm + 0.7 * std::min(ratio, 6.0));
    }
    // 0.4초 평활 + 표준화
    std::vector<float> g(nf);
    for (int i = 0; i < nf; ++i) { double s = 0; int c = 0; for (int j = i - 4; j <= i + 4; ++j) if (j >= 0 && j < nf) { s += f[j]; ++c; } g[i] = (float)(s / c); }
    double mean = 0, var = 0; for (float v : g) mean += v; mean /= nf; for (float v : g) var += (v - mean) * (v - mean);
    const double sd = std::sqrt(var / nf) + 1e-9;
    for (float& v : g) v = (float)((v - mean) / sd);
    // 가사 활동 곡선
    std::vector<float> a(nf, 0.0f);
    for (auto& l : L.lines) {
        if (l.text.empty()) continue;
        const int s = (int)(l.t / hop), e = (int)((l.wipeEnd + 0.3) / hop);
        for (int i = std::max(0, s); i < std::min(nf, e); ++i) a[i] = 1.0f;
    }
    const int maxS = (int)(maxShift / hop);
    std::vector<double> corr(2 * maxS + 1);
    for (int s = -maxS; s <= maxS; ++s) {
        double sum = 0, am = 0; int cnt = 0;
        for (int i = 0; i < nf; ++i) { const int j = i - s; if (j < 0 || j >= nf) continue; am += a[j]; ++cnt; }
        if (cnt < nf / 2) { corr[s + maxS] = 0; continue; }
        am /= cnt;
        for (int i = 0; i < nf; ++i) { const int j = i - s; if (j < 0 || j >= nf) continue; sum += g[i] * (a[j] - am); }
        corr[s + maxS] = sum / cnt;
    }
    int bi = 0; for (int i = 1; i < (int)corr.size(); ++i) if (corr[i] > corr[bi]) bi = i;
    double cm = 0, cv = 0; for (double c : corr) cm += c; cm /= corr.size(); for (double c : corr) cv += (c - cm) * (c - cm);
    const double csd = std::sqrt(cv / corr.size()) + 1e-12;
    res.offset = (bi - maxS) * hop;
    res.confidence = (float)((corr[bi] - cm) / csd);
    res.ok = res.confidence > 3.0f && corr[bi] > 0.12;
    return res;
}

// ====================================================================== 직렬화 (캐시)
// 한 줄: t \t wipeEnd? 대신 원본 형식을 그대로 저장한다: type + 원문
struct LyricsBlob { std::string type, content; };  // type: lrc | vtt | yaml | plain
inline Lyrics lyricsFromBlob(const LyricsBlob& b, double songLen) {
    if (b.type == "yaml") return parseLyricsfile(b.content, songLen);
    if (b.type == "vtt") return parseVTT(b.content, songLen);
    if (b.type == "plain") return plainLyrics(b.content);
    return parseLRC(b.content, songLen);
}

}  // namespace kara
