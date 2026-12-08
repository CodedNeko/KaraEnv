// lyrics_export.h — 싱크를 맞춘 가사 내보내기 (확장 LRC · 일반 LRC · SRT · ASS 노래방 자막 · 텍스트)
//                   + 가져오기 (LRC · SRT · ASS(\k 글자 싱크) · VTT · 텍스트 → LRC)
#pragma once
#include <cstdio>
#include <algorithm>
#include <cmath>
#include <string>

#include "japanese.h"
#include "lyrics.h"

namespace kara {

enum ExportFormat { EXP_LRC_FULL = 0, EXP_LRC_SIMPLE, EXP_SRT, EXP_ASS, EXP_TXT, EXP_COUNT };

inline const char* exportExt(int f) {
    switch (f) { case EXP_SRT: return "srt"; case EXP_ASS: return "ass"; case EXP_TXT: return "txt"; default: return "lrc"; }
}

// 줄의 한글 독음 (일본어 줄이면)
inline std::string exportReading(const LyLine& l) { return !l.ruby.empty() ? rubyLine(l.ruby) : trim(l.rubyOverride); }

inline std::string srtTime(double t) {
    t = std::max(0.0, t);
    const long ms = std::lround(t * 1000.0);
    char b[32]; snprintf(b, sizeof b, "%02ld:%02ld:%02ld,%03ld", ms / 3600000, (ms / 60000) % 60, (ms / 1000) % 60, ms % 1000);
    return b;
}
inline std::string assTime(double t) {
    t = std::max(0.0, t);
    const long cs = std::lround(t * 100.0);
    char b[32]; snprintf(b, sizeof b, "%ld:%02ld:%02ld.%02ld", cs / 360000, (cs / 6000) % 60, (cs / 100) % 60, cs % 100);
    return b;
}
// 줄이 화면에 남는 끝: 다 부르고 0.8초 뒤, 다음 줄 시작을 넘지 않게
inline double exportLineEnd(const LyLine& l) {
    const double sungEnd = std::max(l.wipeEnd, l.t + 0.3);
    return std::max(l.t + 0.3, std::min(l.end > l.t ? l.end : sungEnd + 0.8, sungEnd + 0.8));
}
inline std::string assEscape(std::string s) {
    for (char& c : s) if (c == '{' || c == '}') c = ' ';
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) { if (s[i] == '\\') o += "\\\\"; else o += s[i]; }
    return o;
}

// shift: 모든 시각에 더할 값 (가사 싱크 값). withReading: SRT·ASS·텍스트에 한글 독음 줄도 넣기
inline std::string exportLyrics(const Lyrics& L, int fmt, double shift, bool withReading) {
    std::string o;
    switch (fmt) {
        case EXP_LRC_FULL: return lyricsToLRC(L, shift);
        case EXP_LRC_SIMPLE: {
            if (!L.trackName.empty()) o += "[ti:" + L.trackName + "]\n";
            if (!L.artistName.empty()) o += "[ar:" + L.artistName + "]\n";
            for (const auto& l : L.lines) o += "[" + lrcTime(l.t + shift) + "]" + l.text + "\n";
            return o;
        }
        case EXP_SRT: {
            int n = 0;
            for (const auto& l : L.lines) {
                if (trim(l.text).empty()) continue;
                o += std::to_string(++n) + "\n" + srtTime(l.t + shift) + " --> " + srtTime(exportLineEnd(l) + shift) + "\n" + l.text + "\n";
                const std::string r = exportReading(l);
                if (withReading && !r.empty()) o += r + "\n";
                o += "\n";
            }
            return o;
        }
        case EXP_ASS: {
            bool jp = false; for (const auto& l : L.lines) if (l.japanese) jp = true;
            const std::string font = jp ? "Yu Gothic UI" : "Malgun Gothic";
            o += "[Script Info]\n";
            o += "Title: " + (L.artistName.empty() ? std::string() : L.artistName + " - ") + L.trackName + "\n";
            o += "ScriptType: v4.00+\nPlayResX: 1920\nPlayResY: 1080\nWrapStyle: 0\nScaledBorderAndShadow: yes\n\n";
            o += "[V4+ Styles]\n";
            o += "Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, "
                 "ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding\n";
            // 노래방 색: 부르기 전 흰 글자 + 남색 테두리 → 부르면 파랑 (TJ 느낌). ASS 색은 &HAABBGGRR
            o += "Style: Lyrics," + font + ",78,&H00FF961E,&H00FFFFFF,&H005C1E12,&H80000000,-1,0,0,0,100,100,0,0,1,5,0,2,80,80," + (withReading ? "150" : "90") + ",1\n";
            o += "Style: Reading,Malgun Gothic,42,&H00FFFFFF,&H00FFFFFF,&H005C1E12,&H80000000,-1,0,0,0,100,100,0,0,1,3,0,2,80,80,80,1\n\n";
            o += "[Events]\nFormat: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text\n";
            for (const auto& l : L.lines) {
                if (trim(l.text).empty()) continue;
                const double lead = 0.8;                       // 부르기 0.8초 전에 미리 보여 줌
                const double st = std::max(0.0, l.t - lead), en = exportLineEnd(l);
                std::string k = "{\\k" + std::to_string((long)std::lround((l.t - st) * 100)) + "}";
                if (!l.words.empty()) {
                    double cur = l.t;
                    for (size_t w = 0; w < l.words.size(); ++w) {
                        const auto& wd = l.words[w];
                        if (wd.t > cur + 0.005) { k += "{\\k" + std::to_string((long)std::lround((wd.t - cur) * 100)) + "}"; cur = wd.t; }
                        const double d = std::max(0.01, wd.end - wd.t);
                        k += "{\\kf" + std::to_string((long)std::lround(d * 100)) + "}" + assEscape(wd.text);
                        cur = wd.t + d;
                    }
                } else {
                    k += "{\\kf" + std::to_string((long)std::lround(std::max(0.3, l.wipeEnd - l.t) * 100)) + "}" + assEscape(l.text);
                }
                o += "Dialogue: 0," + assTime(st + shift) + "," + assTime(en + shift) + ",Lyrics,,0,0,0,karaoke," + k + "\n";
                const std::string r = exportReading(l);
                if (withReading && !r.empty())
                    o += "Dialogue: 0," + assTime(st + shift) + "," + assTime(en + shift) + ",Reading,,0,0,0,," + assEscape(r) + "\n";
            }
            return o;
        }
        case EXP_TXT: {
            if (!L.trackName.empty()) o += (L.artistName.empty() ? std::string() : L.artistName + " - ") + L.trackName + "\n\n";
            for (const auto& l : L.lines) {
                if (trim(l.text).empty()) continue;
                o += l.text + "\n";
                const std::string r = exportReading(l);
                if (withReading && !r.empty()) o += r + "\n";
            }
            return o;
        }
    }
    return o;
}


// ====================================================================== 가져오기
inline bool hasHangul(const std::string& s) { size_t i = 0; while (i < s.size()) { const uint32_t c = u8next(s, i); if (c >= 0xAC00 && c <= 0xD7A3) return true; } return false; }
// "h:mm:ss,mmm" · "h:mm:ss.cc" · "mm:ss.xx"
inline bool parseClock(std::string s, double& t) {
    s = trim(s);
    for (char& c : s) if (c == ',') c = '.';
    return parseTimeTag(s, t);
}

// SRT → LRC. 두 줄짜리 자막에서 둘째 줄이 첫 줄(일본어)의 한글 독음이면 [kr:] 로
inline std::string srtToLRC(const std::string& src) {
    std::string o;
    const auto ls = splitLines(src);
    for (size_t i = 0; i < ls.size(); ++i) {
        const size_t ar = ls[i].find("-->");
        if (ar == std::string::npos) continue;
        double t0, t1;
        if (!parseClock(ls[i].substr(0, ar), t0) || !parseClock(ls[i].substr(ar + 3), t1)) continue;
        std::vector<std::string> tx;
        size_t j = i + 1;
        for (; j < ls.size() && !trim(ls[j]).empty(); ++j) tx.push_back(trim(stripTagsAndEntities(ls[j])));
        i = j;
        if (tx.empty()) continue;
        std::string text = tx[0], reading;
        if (tx.size() >= 2 && hasJapaneseScript(tx[0]) && hasHangul(tx[1]) && !hasJapaneseScript(tx[1])) reading = tx[1];
        else for (size_t k = 1; k < tx.size(); ++k) text += " " + tx[k];
        o += "[" + lrcTime(t0) + "]" + text + "\n";
        if (!reading.empty()) o += "[kr:" + reading + "]\n";
    }
    return o;
}

// ASS → 확장 LRC. \k \K \kf \ko 를 단어(글자) 싱크로, Reading 스타일 줄(한글 독음)은 [kr:] 로
inline std::string assToLRC(const std::string& src) {
    const auto ls = splitLines(src);
    bool inEvents = false;
    int iStart = 1, iEnd = 2, iStyle = 3, iText = 9, nFields = 10;
    struct Ev { double st, en; std::string style, text; };
    std::vector<Ev> evs;
    for (const auto& raw : ls) {
        const std::string l = trim(raw);
        if (!l.empty() && l[0] == '[') { inEvents = lowerAscii(l) == "[events]"; continue; }
        if (!inEvents) continue;
        if (l.rfind("Format:", 0) == 0) {
            std::vector<std::string> f; std::string cur;
            for (char c : l.substr(7)) { if (c == ',') { f.push_back(lowerAscii(trim(cur))); cur.clear(); } else cur += c; }
            f.push_back(lowerAscii(trim(cur)));
            nFields = (int)f.size();
            for (int k = 0; k < nFields; ++k) {
                if (f[k] == "start") iStart = k; else if (f[k] == "end") iEnd = k; else if (f[k] == "style") iStyle = k; else if (f[k] == "text") iText = k;
            }
            continue;
        }
        if (l.rfind("Dialogue:", 0) != 0) continue;
        std::vector<std::string> f; std::string rest = l.substr(9); size_t p = 0;
        for (int k = 0; k < nFields - 1; ++k) { const size_t q = rest.find(',', p); if (q == std::string::npos) break; f.push_back(rest.substr(p, q - p)); p = q + 1; }
        f.push_back(rest.substr(std::min(p, rest.size())));
        if ((int)f.size() < nFields) continue;
        Ev e; if (!parseClock(f[iStart], e.st) || !parseClock(f[iEnd], e.en)) continue;
        e.style = trim(f[iStyle]); e.text = f[iText];
        evs.push_back(e);
    }
    std::sort(evs.begin(), evs.end(), [](const Ev& a, const Ev& b) { return a.st < b.st; });
    std::string o;
    for (size_t n = 0; n < evs.size(); ++n) {
        const Ev& e = evs[n];
        if (lowerAscii(e.style) == "reading") continue;
        // 글자 싱크 풀기
        struct W { double t; std::string s; };
        std::vector<W> ws; double cur = e.st, pendingDur = -1; bool anyK = false; std::string seg;
        auto flushSeg = [&]() {
            if (pendingDur < 0) { if (!seg.empty()) { if (ws.empty()) ws.push_back({cur, seg}); else ws.back().s += seg; } seg.clear(); return; }
            if (!seg.empty()) ws.push_back({cur, seg});
            cur += pendingDur; pendingDur = -1; seg.clear();
        };
        const std::string& t = e.text;
        for (size_t i = 0; i < t.size();) {
            if (t[i] == '{') {
                const size_t q = t.find('}', i);
                if (q == std::string::npos) break;
                const std::string blk = t.substr(i + 1, q - i - 1);
                for (size_t b = 0; b < blk.size(); ++b) {
                    if (blk[b] != '\\' || b + 1 >= blk.size()) continue;
                    size_t c = b + 1;
                    if (blk[c] == 'k' || blk[c] == 'K') {
                        ++c; if (c < blk.size() && (blk[c] == 'f' || blk[c] == 'o')) ++c;
                        if (c < blk.size() && std::isdigit((unsigned char)blk[c])) {
                            flushSeg();
                            pendingDur = std::atof(blk.c_str() + c) / 100.0; anyK = true;
                        }
                    }
                }
                i = q + 1; continue;
            }
            if (t[i] == '\\' && i + 1 < t.size() && (t[i + 1] == 'N' || t[i + 1] == 'n')) { seg += ' '; i += 2; continue; }
            if (t[i] == '\\' && i + 1 < t.size() && t[i + 1] == 'h') { seg += ' '; i += 2; continue; }
            seg += t[i++];
        }
        flushSeg();
        std::string text; for (auto& w : ws) text += w.s;
        if (trim(text).empty()) continue;
        // 앞쪽 빈 조각(미리 보여 주는 시간)은 건너뛰고 첫 글자부터 줄 시작
        while (!ws.empty() && trim(ws.front().s).empty()) { if (ws.size() > 1) ws[1].s = ws.front().s + ws[1].s; ws.erase(ws.begin()); }
        if (anyK && !ws.empty()) {
            o += "[" + lrcTime(ws.front().t) + "]";
            for (auto& w : ws) o += "<" + lrcTime(w.t) + ">" + w.s;
            o += "<" + lrcTime(cur) + ">\n";
        } else {
            o += "[" + lrcTime(e.st) + "]" + trim(text) + "\n";
        }
        // 같은 시간대의 Reading 줄 → 한글 독음
        for (const Ev& r : evs) if (lowerAscii(r.style) == "reading" && std::fabs(r.st - e.st) < 0.02) {
            std::string rt; bool inB = false;
            for (char c : r.text) { if (c == '{') inB = true; else if (c == '}') inB = false; else if (!inB) rt += c; }
            if (!trim(rt).empty()) o += "[kr:" + trim(rt) + "]\n";
            break;
        }
    }
    return o;
}

// 파일 내용·확장자 → 가사 (type: "lrc" / "vtt" / "plain", 내용은 그 형식으로)
inline std::string lyricsFileToText(const std::string& content, std::string ext, std::string& type) {
    for (char& c : ext) c = (char)std::tolower((unsigned char)c);
    if (!ext.empty() && ext[0] == '.') ext.erase(0, 1);
    if (ext == "srt") { type = "lrc"; return srtToLRC(content); }
    if (ext == "ass" || ext == "ssa") { type = "lrc"; return assToLRC(content); }
    if (ext == "vtt") { type = "vtt"; return content; }
    if (ext == "txt" && content.find("[0") == std::string::npos && content.find("[1") == std::string::npos) { type = "plain"; return content; }
    type = "lrc";
    return content;
}

}  // namespace kara
