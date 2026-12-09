// techniques.h — 노래 기교 찾기 (JS 채점 화면용): 비브라토 · 고부시(こぶし) · 샤쿠리(しゃくり)
//  소리가 이어진 한 구간(음정 점들: 시간 초, MIDI 음높이)을 받아, 기교가 나온 시각을 돌려준다.
//  · 비브라토: 4.5~8Hz로 고르게 떨림, 한 번 흔들림 폭 0.15~1반음, 0.45초 넘게 이어짐
//  · 샤쿠리: 음 시작에서 0.6~3반음 아래에서 0.05~0.35초 동안 끌어 올린 뒤 그 음에 머묾
//  · 고부시: 머물던 음에서 0.06~0.25초 사이에 0.4반음 넘게 꺾였다가 돌아옴 (비브라토 구간은 뺌)
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace kara {

enum TechKind { TECH_VIB = 0, TECH_KOB = 1, TECH_SHAK = 2 };
struct TechEvent { double t; int kind; float midi; };

namespace tech_detail {
inline float meanIn(const std::vector<double>& t, const std::vector<float>& m, double a, double b, float* range = nullptr) {
    double s = 0; int n = 0; float lo = 1e9f, hi = -1e9f;
    for (size_t i = 0; i < t.size(); ++i)
        if (t[i] >= a && t[i] <= b) { s += m[i]; ++n; lo = std::min(lo, m[i]); hi = std::max(hi, m[i]); }
    if (range) *range = n ? hi - lo : 1e9f;
    return n ? (float)(s / n) : -1.0f;
}
}  // namespace tech_detail

// t, m: 같은 길이, 시간 순. 소리가 끊기지 않은 한 구간.
inline std::vector<TechEvent> findTechniques(const std::vector<double>& t, const std::vector<float>& raw) {
    using namespace tech_detail;
    std::vector<TechEvent> out;
    const size_t N = t.size();
    if (N < 12 || t.back() - t.front() < 0.25) return out;
    // 1) 살짝 평활 (약 20ms) — 음정 검출 잔떨림 제거
    std::vector<float> m(N);
    for (size_t i = 0; i < N; ++i) {
        double s = 0; int n = 0;
        for (size_t j = i; j-- > 0 && t[i] - t[j] <= 0.010;) { s += raw[j]; ++n; }
        for (size_t j = i; j < N && t[j] - t[i] <= 0.010; ++j) { s += raw[j]; ++n; }
        m[i] = (float)(s / n);
    }
    // 2) 비브라토: 250ms 이동 평균을 뺀 흔들림의 0점 교차 간격이 고르게 이어지는 곳
    std::vector<float> d(N);
    for (size_t i = 0; i < N; ++i) {
        double s = 0; int n = 0;
        for (size_t j = i; j-- > 0 && t[i] - t[j] <= 0.125;) { s += m[j]; ++n; }
        for (size_t j = i; j < N && t[j] - t[i] <= 0.125; ++j) { s += m[j]; ++n; }
        d[i] = m[i] - (float)(s / n);
    }
    std::vector<size_t> cross;   // 부호가 바뀌는 자리 (작은 떨림은 무시: ±0.04반음 문턱)
    int sign = 0;
    for (size_t i = 0; i < N; ++i) {
        const int s = d[i] > 0.04f ? 1 : d[i] < -0.04f ? -1 : 0;
        if (s != 0 && s != sign) { if (sign != 0) cross.push_back(i); sign = s; }
    }
    std::vector<std::pair<double, double>> vibSpans;
    {
        size_t runStart = 0; int runLen = 0;
        auto finish = [&](size_t endIdx) {
            if (runLen >= 5) {
                const double a = t[cross[runStart]], b = t[cross[endIdx]];
                if (b - a >= 0.45) { vibSpans.push_back({a, b}); out.push_back({a, TECH_VIB, meanIn(t, m, a, b)}); }
            }
        };
        for (size_t k = 1; k < cross.size(); ++k) {
            const double half = t[cross[k]] - t[cross[k - 1]];
            float amp = 0; for (size_t i = cross[k - 1]; i < cross[k]; ++i) amp = std::max(amp, std::fabs(d[i]));
            const bool ok = half >= 1.0 / (2 * 8.0) && half <= 1.0 / (2 * 4.5) && amp >= 0.12f && amp <= 1.1f;
            if (ok) { if (runLen == 0) runStart = k - 1; ++runLen; }
            else { finish(k - 1); runLen = 0; }
        }
        finish(cross.empty() ? 0 : cross.size() - 1);
    }
    auto inVib = [&](double a, double b) { for (auto& s : vibSpans) if (b >= s.first - 0.1 && a <= s.second + 0.1) return true; return false; };
    // 3) 샤쿠리: 구간 처음 0.35초 안에 아래에서 올라와 머묾
    const double t0 = t.front();
    if (t.back() - t0 >= 0.35) {
        const float start = meanIn(t, m, t0, t0 + 0.03);
        for (size_t i = 0; i < N && t[i] - t0 <= 0.35; ++i) {
            if (t[i] - t0 < 0.05) continue;
            const float rise = m[i] - start;
            if (rise < 0.6f || rise > 3.0f) continue;
            float rng; const float after = meanIn(t, m, t[i], t[i] + 0.15, &rng);
            if (rise / (t[i] - t0) < 3.5) continue;   // 느린 미끄러짐은 샤쿠리가 아님
            if (rng <= 0.3f && std::fabs(after - m[i]) <= 0.3f && t.back() - t[i] >= 0.12) {
                // 중간이 오르막인가 (출발점과 도착점 사이)
                const float mid = meanIn(t, m, t0 + (t[i] - t0) * 0.4, t0 + (t[i] - t0) * 0.6);
                if (mid > start + 0.1f && mid < m[i] + 0.1f) out.push_back({t0, TECH_SHAK, after});
                break;
            }
        }
    }
    // 4) 고부시: 머물던 음(직전 80ms가 고름)에서 빠르게 꺾였다 돌아옴
    double lastKob = -1e9;
    for (size_t i = 0; i < N; ++i) {
        if (t[i] - t0 < 0.1 || t[i] - lastKob < 0.3 || inVib(t[i], t[i] + 0.4)) continue;
        float rng; const float lvl = meanIn(t, m, t[i] - 0.08, t[i], &rng);
        if (rng > 0.25f) continue;
        // 다음 0.25초 안의 꺾임
        size_t ext = i; float dev = 0;
        size_t j = i;
        for (; j < N && t[j] - t[i] <= 0.25; ++j) if (std::fabs(m[j] - lvl) > dev) { dev = std::fabs(m[j] - lvl); ext = j; }
        if (dev < 0.4f || dev > 2.5f || t[ext] - t[i] < 0.03) continue;
        size_t on = i; while (on < ext && std::fabs(m[on] - lvl) <= 0.15f) ++on;
        if (t[ext] - t[on] > 0.1) continue;   // 빠르게 꺾여야 (느린 출렁임 제외)
        // 꺾인 뒤 원래 음 근처로 돌아옴
        bool back = false; double backT = 0;
        for (size_t q = ext; q < N && t[q] - t[i] <= 0.3; ++q) if (std::fabs(m[q] - lvl) <= 0.2f) { back = true; backT = t[q]; break; }
        if (!back || backT - t[i] < 0.06 || backT - t[ext] > 0.12) continue;   // 빨리 돌아와야 꺾기
        // 돌아온 뒤 잠깐 머묾 (느리게 계속 출렁이는 것은 고부시가 아님)
        float rng2; meanIn(t, m, backT, backT + 0.1, &rng2);
        if (rng2 > 0.3f || t.back() - backT < 0.08) continue;
        out.push_back({t[ext], TECH_KOB, lvl});
        lastKob = t[ext];
    }
    std::sort(out.begin(), out.end(), [](const TechEvent& a, const TechEvent& b) { return a.t < b.t; });
    return out;
}

}  // namespace kara
