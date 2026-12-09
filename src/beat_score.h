// beat_score.h — 노래방식 박자 채점
//  실제 노래방 반주기처럼 "가사 글자(단어)가 바뀌는 박자에 맞춰 소리를 냈는가"로 채점하고, 음정은 가산점으로만 씀.
//  · 단위: 가사 단어(단어 싱크가 있으면 그 시각, 없으면 음절 수로 나눈 추정 시각 — 이때는 느슨하게 봄)
//  · 단위마다: 시작 후 박자의 1/4 안에 소리가 들어왔는가(들어옴) + 단위 길이 동안 소리를 이어 냈는가(이어 냄)
//      PERFECT 1.0 · GREAT 0.9 · GOOD 0.75 · NORMAL 0.5 · BAD 0 (못 부름)
//  · 한 글자도 안 부른 줄은 점수에 넣지 않음 → 안 부르고 있으면 점수가 줄지 않고 그대로 멈춤
//    (부르다 빠뜨린 단어는 그 줄 안에서 BAD)
//  · 음정 가산점(최대 8점): 부른 소리가 가장 가까운 반음에 얼마나 정확히 맞는가 (곡 조성과 상관없이)
//  · 간주(가사 없는 곳)에서 낸 소리는 점수에 영향 없음
//  · 기준 점수 = 박자 × 92 + 음정 가산점. 채점 모드(상냥함·보통·엄격함)에 따라 바닥 점수·랜덤 폭이 다름
//  · 싱크 가사가 없는 곡: 부른 소리의 음정 정확도로만 (역시 안 부르면 멈춤)
#pragma once
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>
#include "lyrics.h"

namespace kara {

enum ScoreMode { SCORE_KIND = 0, SCORE_NORMAL = 1, SCORE_STRICT = 2 };

class BeatScorer {
public:
    struct Unit { double t0, t1; int line; bool loose; double voiced = 0, first = -1; int grade = -1; bool missPending = false; };
    struct Event { int grade; double t; };   // 화면 판정 표시용 (PERFECT..BAD)

    void reset() {
        units.clear(); lineSung.clear(); src = nullptr; srcLines = 0; events.clear();
        pitchSum = 0; pitchN = 0; sm = 0; lastT = -1; voicedSec = 0; combo = maxCombo = 0;
        for (int& c : counts) c = 0;
    }
    // songT: 가사 시각(초, 곡 위치 - 가사 싱크 보정). midi: 음높이(≤ 0 이면 음정 없음)
    //  present: 목소리가 들어왔는가 (음정이 잡히거나 충분히 큰 소리 — 랩·자음도 박자로 인정). hop: 이 점의 길이(초)
    void add(const Lyrics* L, double songT, float midi, bool present, double hop) {
        if (L != src || (L && (int)L->lines.size() != srcLines)) rebuild(L);
        // 뒤로 크게 감기(되감기)면 그 뒤의 단위는 다시 채점
        if (lastT >= 0 && songT < lastT - 1.0) rewind(songT);
        lastT = songT;
        const bool voiced = present || midi > 0;
        if (voiced) voicedSec += hop;
        bool inUnit = false;
        for (size_t i = cursor; i < units.size(); ++i) {
            Unit& u = units[i];
            if (u.t0 - 0.15 > songT) break;
            if (u.grade >= 0) continue;
            if (songT > u.t1) continue;
            inUnit = true;
            if (voiced) {
                if (songT >= u.t0) u.voiced += hop;
                if (u.first < 0) u.first = std::max(songT, u.t0);   // 시작 직전(0.15초 안)에 미리 낸 소리는 제때 들어온 것으로
                if (u.voiced >= 0.06 && !lineSung[u.line]) markLineSung(u.line, songT);
            }
        }
        // 지나간 단위 판정
        while (cursor < units.size() && units[cursor].t1 + 0.05 < songT) { finish(cursor, songT); ++cursor; }
        // 음정 가산점: 가사 단위 안에서 낸 소리 (싱크 가사가 없으면 모든 소리)
        if (midi > 0 && (inUnit || units.empty())) {
            if (sm <= 0 || std::fabs(midi - sm) > 1.0f) sm = midi;
            sm += (float)(1.0 - std::exp(-hop / 0.06)) * (midi - sm);
            const float cents = std::fabs(sm - std::round(sm)) * 100.0f;
            pitchSum += std::max(0.0f, 1.0f - cents / 50.0f) * hop; pitchN += hop;
        } else if (midi <= 0) sm = 0;
    }
    // 곡이 끝났을 때: 남은 단위 마무리
    void finishAll(double songT) { while (cursor < units.size() && units[cursor].t1 + 0.05 < songT) { finish(cursor, songT); ++cursor; } }

    bool hasBeat() const { return !units.empty(); }
    int countedUnits() const { int n = 0; for (auto& u : units) if (u.grade >= 0 && lineSung[u.line]) ++n; return n; }
    // 박자 0~1 (부른 줄의 단위만)
    float timing() const {
        double s = 0; int n = 0;
        for (auto& u : units) if (u.grade >= 0 && lineSung[u.line]) { s += kValue[u.grade]; ++n; }
        return n ? (float)(s / n) : 0.0f;
    }
    float pitch() const { return pitchN > 0.5 ? (float)(pitchSum / pitchN) : 0.0f; }   // 반음 정확도 0~1
    float pitchBonus() const { return 8.0f * std::clamp((pitch() - 0.5f) / 0.4f, 0.0f, 1.0f); }
    // 부른 줄 비율 (지금까지 지나간 줄 중)
    float linesSung() const {
        int passed = 0, sung = 0;
        for (size_t li = 0; li < lineSung.size(); ++li) {
            bool any = false, past = true;
            for (auto& u : units) if (u.line == (int)li) { any = true; if (u.grade < 0) past = false; }
            if (!any || !past) continue;
            ++passed; if (lineSung[li]) ++sung;
        }
        return passed ? (float)sung / passed : 0.0f;
    }
    bool started() const { return hasBeat() ? countedUnits() > 0 : pitchN > 0.5; }
    // 기준 점수 0~100 (엄격함 그대로의 점수)
    float baseScore() const {
        if (!started()) return 0.0f;
        if (!hasBeat()) return std::clamp(100.0f * (0.5f + 0.5f * pitch()), 0.0f, 100.0f);   // 싱크 가사 없음: 음정으로만
        return std::clamp(92.0f * timing() + pitchBonus(), 0.0f, 100.0f);
    }
    // 모드별 표시 점수 (랜덤 없이). 상냥함 80점부터, 보통 60점부터, 엄격함 그대로
    static float modeScore(float base, int mode) {
        if (mode == SCORE_KIND) return 80.0f + 0.2f * base;
        if (mode == SCORE_NORMAL) return 60.0f + 0.4f * base;
        return base;
    }
    float liveScore(int mode) const { return started() ? modeScore(baseScore(), mode) : 0.0f; }
    // 곡 끝 점수: 모드별 랜덤 (seed 로 곡마다 다르게). 상냥함은 0~+5점(100점이 잘 나옴), 보통 ±2점, 엄격함 없음
    float finalScoreF(int mode, uint32_t seed) const {
        float s = liveScore(mode);
        uint32_t x = seed * 2654435761u + 0x9E3779B9u; x ^= x >> 15; x *= 2246822519u; x ^= x >> 13;
        const float r = (x & 0xFFFF) / 65535.0f;
        if (mode == SCORE_KIND) s += 5.0f * r;
        else if (mode == SCORE_NORMAL) s += 4.0f * r - 2.0f;
        return std::clamp(s, 0.0f, 100.0f);
    }

    // 판정 표시
    std::vector<Event> events;   // 화면이 꺼내 감 (takeEvents)
    int combo = 0, maxCombo = 0, counts[5] = {0, 0, 0, 0, 0};
    double voicedSec = 0;
    std::vector<Event> takeEvents() { std::vector<Event> e; e.swap(events); return e; }

    // 시험용
    const std::vector<Unit>& debugUnits() const { return units; }

private:
    static constexpr float kValue[5] = {1.0f, 0.9f, 0.75f, 0.5f, 0.0f};
    std::vector<Unit> units;
    std::vector<char> lineSung;
    size_t cursor = 0;
    const Lyrics* src = nullptr; int srcLines = 0;
    double pitchSum = 0, pitchN = 0, lastT = -1;
    float sm = 0;

    static bool hasLetters(const std::string& s) {
        for (size_t i = 0; i < s.size();) {
            const unsigned char c = (unsigned char)s[i];
            if (c >= 0x80) return true;   // 한글·가나·한자 등
            if (std::isalnum(c)) return true;
            ++i;
        }
        return false;
    }
    void rebuild(const Lyrics* L) {
        // 이미 판정한 결과는 버리고 새 가사로 (가사를 바꾸면 그 곡의 박자 채점은 처음부터)
        units.clear(); lineSung.clear(); cursor = 0;
        src = L; srcLines = L ? (int)L->lines.size() : 0;
        if (!L || !L->synced) return;
        lineSung.assign(L->lines.size(), 0);
        for (size_t li = 0; li < L->lines.size(); ++li) {
            const LyLine& l = L->lines[li];
            if (l.text.empty() || l.wipeEnd <= l.t) continue;
            const bool loose = !l.realWords;
            if (loose) {
                // 단어 시각이 추정치면: 줄을 0.6초 안팎 덩어리로 나눠 '이어 냈는가' 위주로 봄
                const double len = l.wipeEnd - l.t;
                const int n = std::max(1, (int)std::lround(len / 0.6));
                for (int k = 0; k < n; ++k) units.push_back({l.t + len * k / n, l.t + len * (k + 1) / n, (int)li, true});
                continue;
            }
            for (const LyWord& w : l.words) {
                if (!hasLetters(w.text) || w.end <= w.t) continue;
                units.push_back({w.t, w.end, (int)li, false});
            }
        }
        std::sort(units.begin(), units.end(), [](const Unit& a, const Unit& b) { return a.t0 < b.t0; });
    }
    void rewind(double songT) {
        for (auto& u : units) if (u.t1 >= songT) { u.voiced = 0; u.first = -1; u.grade = -1; u.missPending = false; }
        cursor = 0; while (cursor < units.size() && units[cursor].grade >= 0) ++cursor;
        for (size_t li = 0; li < lineSung.size(); ++li) {
            bool keep = false;
            for (auto& u : units) if (u.line == (int)li && u.grade >= 0 && u.voiced >= 0.06) keep = true;
            lineSung[li] = keep;
        }
        combo = 0; sm = 0;
    }
    void emit(int grade, double t) {
        events.push_back({grade, t});
        if (events.size() > 64) events.erase(events.begin());   // 화면이 안 꺼내 가도 쌓이지 않게
        ++counts[grade];
        if (grade <= 2) { ++combo; maxCombo = std::max(maxCombo, combo); } else combo = 0;
    }
    // 이 줄에서 처음 소리를 냈음: 앞서 놓친 단위들을 BAD 로
    void markLineSung(int line, double t) {
        lineSung[line] = 1;
        for (auto& u : units) if (u.line == line && u.missPending) { u.missPending = false; emit(4, t); }
    }
    void finish(size_t i, double t) {
        Unit& u = units[i];
        if (u.grade >= 0) return;
        const double dur = std::max(0.05, u.t1 - u.t0);
        if (u.voiced < 0.06) {
            u.grade = 4;
            if (lineSung[u.line]) emit(4, t); else u.missPending = true;   // 줄을 아예 안 부르면 점수에 넣지 않음
            return;
        }
        const double tol = u.loose ? std::clamp(dur * 0.5, 0.15, 0.6) : std::clamp(dur * 0.25, 0.08, 0.3);
        const bool onTime = u.first >= 0 && u.first - u.t0 <= tol;
        const double sus = std::min(1.0, u.voiced / dur);
        int g;
        if (u.loose) g = sus >= 0.55 ? 0 : sus >= 0.4 ? 1 : sus >= 0.25 ? 2 : 3;   // 추정 시각: 이어 낸 정도만
        else if (onTime && sus >= 0.65) g = 0;   // 숨·자음 때문에 끊기는 것을 생각해 너무 빡빡하지 않게
        else if (onTime && sus >= 0.45) g = 1;
        else if (onTime || sus >= 0.4) g = 2;
        else g = 3;
        u.grade = g;
        emit(g, t);
    }
};

}  // namespace kara
