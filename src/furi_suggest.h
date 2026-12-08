// furi_suggest.h — 가사 편집기: 한자를 누르면 보여 줄 후리가나 후보
//  · 사전(MeCab IPADIC): 그 자리에서 시작하는 모든 낱말의 읽기 (今日 → きょう/こんにち, 生きる → い)
//  · 한자 읽기표(KANJIDIC2, EDRDG CC BY-SA 4.0): 한 글자의 음독·훈독 (生 → せい・しょう・なま・い(きる)…)
#pragma once
#include <cstdint>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "japanese.h"

namespace kara {

struct KanjiInfo {
    std::vector<std::string> on;                                // 음독 (히라가나)
    std::vector<std::pair<std::string, std::string>> kun;       // 훈독: (후리가나, 오쿠리가나)  い.きる → (い, きる)
};

inline std::unordered_map<uint32_t, KanjiInfo>& kanjiTable() { static std::unordered_map<uint32_t, KanjiInfo> t; return t; }

// kanji_readings.tsv: 한자 \t 음독,… \t 훈독(점 뒤 오쿠리가나),…   (# 로 시작하는 줄은 설명)
inline bool kanjiTableLoadText(const std::string& text) {
    auto& t = kanjiTable();
    std::istringstream in(text);
    std::string line;
    auto split = [](const std::string& s, char d) { std::vector<std::string> v; std::string c; for (char ch : s) { if (ch == d) { v.push_back(c); c.clear(); } else c += ch; } v.push_back(c); return v; };
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        const auto f = split(line, '\t');
        if (f.size() < 3) continue;
        size_t i = 0; const uint32_t cp = u8next(f[0], i);
        KanjiInfo k;
        for (auto& r : split(f[1], ',')) if (!r.empty()) k.on.push_back(r);
        for (auto& r : split(f[2], ',')) {
            if (r.empty()) continue;
            const size_t d = r.find('.');
            k.kun.push_back(d == std::string::npos ? std::make_pair(r, std::string()) : std::make_pair(r.substr(0, d), r.substr(d + 1)));
        }
        t[cp] = std::move(k);
    }
    return !t.empty();
}
inline const KanjiInfo* kanjiInfo(uint32_t cp) { auto& t = kanjiTable(); auto it = t.find(cp); return it == t.end() ? nullptr : &it->second; }

struct FuriCand {
    std::string kana;    // 후리가나 (히라가나)
    std::string note;    // 어디서 왔나: 지금 문맥 · 사전 낱말 · 음독 · 훈독
};

// run: 한자 덩어리, after: 줄에서 바로 뒤에 오는 글자들(오쿠리가나 맞추기용), autoKana: 지금 문맥의 자동 읽기
// entriesAt: text 의 맨 앞에서 시작하는 사전 낱말을 모두 (없으면 비워 둠)
inline std::vector<FuriCand> furiCandidates(const std::string& run, const std::string& after, const std::string& autoKana,
                                            const std::function<bool(const std::string&, std::vector<JpToken>&)>& entriesAt, size_t limit = 18) {
    std::vector<FuriCand> out;
    auto isHira = [](const std::string& s) {
        if (s.empty()) return false;
        size_t i = 0;
        while (i < s.size()) { const uint32_t c = u8next(s, i); if (!((c >= 0x3041 && c <= 0x309F) || c == 0x30FC)) return false; }
        return true;
    };
    auto add = [&](const std::string& k0, const std::string& note) {
        const std::string k = toHiragana(k0);
        if (!isHira(k)) return;
        for (auto& c : out) if (c.kana == k) return;
        out.push_back({k, note});
    };
    auto allKana = [](const std::string& s) { size_t i = 0; while (i < s.size()) if (!isKana(u8next(s, i))) return false; return !s.empty(); };
    // 뒤따르는 가나 (오쿠리가나 후보)
    std::string kanaAfter;
    { size_t i = 0; while (i < after.size()) { const size_t st = i; const uint32_t c = u8next(after, i); if (!isKana(c)) break; kanaAfter += after.substr(st, i - st); } }
    const std::string hiraAfter = toHiragana(kanaAfter);

    if (!autoKana.empty()) add(autoKana, "지금 문맥");

    // 1) 사전 낱말
    std::vector<FuriCand> exact, withOkuri;
    if (entriesAt) {
        std::vector<JpToken> ents;
        entriesAt(run + kanaAfter, ents);
        for (auto& e : ents) {
            if (e.reading.empty() || e.surface.size() < run.size() || e.surface.compare(0, run.size(), run) != 0) continue;
            const std::string rest = e.surface.substr(run.size());
            const std::string word = e.base.empty() ? e.surface : e.base;
            if (rest.empty()) {   // 한자 덩어리 그대로인 낱말 (今日・生)
                exact.push_back({toHiragana(e.reading), "사전 · " + word + (e.pos1.empty() ? "" : " (" + e.pos1 + ")")});
            } else if (allKana(rest) && hiraAfter.compare(0, toHiragana(rest).size(), toHiragana(rest)) == 0) {
                // 오쿠리가나까지 붙은 낱말 (生き・生きる): 읽기를 글자에 맞춰 한자 부분만
                std::vector<Furi> f; furiForToken(e.surface, e.reading, 0, f);
                std::string k; for (auto& x : f) if (x.start < run.size()) k += x.kana;
                if (!k.empty()) withOkuri.push_back({k, "사전 · " + word});
            }
        }
    }
    for (auto& c : withOkuri) add(c.kana, c.note);
    for (auto& c : exact) add(c.kana, c.note);

    // 2) 한 글자면 한자 읽기표의 훈독·음독
    size_t i = 0; const uint32_t cp = run.empty() ? 0 : u8next(run, i);
    if (i == run.size() && cp) {
        if (const KanjiInfo* ki = kanjiInfo(cp)) {
            for (auto& k : ki->kun) if (!k.second.empty() && hiraAfter.compare(0, k.second.size(), k.second) == 0) add(k.first, "훈독 · " + run + k.second);   // 뒤 글자와 맞는 것 먼저
            for (auto& k : ki->kun) if (k.second.empty()) add(k.first, "훈독");
            for (auto& o : ki->on) add(o, "음독");
            for (auto& k : ki->kun) if (!k.second.empty()) add(k.first, "훈독 · " + run + k.second);
        }
    }
    // 3) 두세 글자 한자 낱말: 글자마다 음독을 이은 것 (明日 → みょうにち・めいにち…), 많아야 6개
    if (i < run.size()) {
        std::vector<const KanjiInfo*> ks; size_t j = 0; bool okAll = true;
        while (j < run.size()) { const uint32_t c = u8next(run, j); const KanjiInfo* k = kanjiInfo(c); if (!k || k->on.empty()) { okAll = false; break; } ks.push_back(k); }
        if (okAll && ks.size() >= 2 && ks.size() <= 3) {
            std::vector<std::string> combos{""};
            for (auto* k : ks) {
                std::vector<std::string> next;
                for (auto& pre : combos) for (size_t q = 0; q < k->on.size() && q < 3; ++q) next.push_back(pre + k->on[q]);
                combos.swap(next);
            }
            int n = 0;
            for (auto& c : combos) { if (n++ >= 6) break; add(c, "음독 조합"); }
        }
    }
    if (out.size() > limit) out.resize(limit);
    return out;
}

}  // namespace kara
