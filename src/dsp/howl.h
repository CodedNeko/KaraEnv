// howl.h — 하울링(피드백) 자동 억제
//  * 출력 신호를 FFT로 감시하다가, 주변보다 튀는 좁은 단일 주파수가 일정 시간 유지되면
//    그 주파수에 좁은 노치 필터를 놓고 깊이를 점점 키웁니다.
//  * 노치는 IIR이라 신호 경로 지연 0. 분석은 측면(사이드체인)에서만 수행.
//  * 목소리 판별: 배음(2f, f/2)이 같이 강하면 노래로 보고 무시.
#pragma once
#include "core.h"

namespace kara {

class HowlSuppressor {
public:
    static constexpr int kN = 2048, kHop = 1024, kMaxNotch = 8;
    struct NotchInfo { AF freq{0.0f}; AF depth{0.0f}; };
    NotchInfo info[kMaxNotch];  // UI 표시용

    void prepare(float sr_) {
        sr = sr_;
        fft.prepare(kN);
        win.resize(kN); for (int i = 0; i < kN; ++i) win[i] = 0.5f - 0.5f * std::cos(kTwoPi * i / kN);
        winSum = kN * 0.5f;
        ring.assign(kN, 0.0f); spec.resize(kN); magDb.resize(kN / 2); pre.resize(kN / 2 + 1);
        ringPos = 0; sinceHop = 0;
        reset();
    }
    void reset() {
        for (auto& n : notches) n = Notch{};
        for (auto& c : cands) c = Cand{};
        for (auto& i : info) { i.freq = 0; i.depth = 0; }
        resetRequested = false;
    }
    void requestReset() { resetRequested = true; }  // UI 스레드에서 호출

    // 신호 경로: 활성 노치 적용 (지연 0)
    inline float process(float x) {
        for (auto& n : notches) if (n.active) x = n.bq.process(x);
        return x;
    }
    // 분석 입력 (스피커로 나가는 목소리 신호)
    inline void analyze(float x, float sensitivity) {
        ring[ringPos] = x; ringPos = (ringPos + 1) & (kN - 1);
        if (++sinceHop < kHop) return;
        sinceHop = 0;
        if (resetRequested) reset();
        runAnalysis(sensitivity);
    }

private:
    struct Notch { bool active = false; float freq = 0, depth = 0, target = 0; int idle = 0; Biquad bq; };
    struct Cand { int bin = -1; int count = 0; float db = -200; };

    void runAnalysis(float sens) {
        for (int i = 0; i < kN; ++i) spec[i] = std::complex<float>(ring[(ringPos + i) & (kN - 1)] * win[i], 0.0f);
        fft.forward(spec.data());
        const int kMin = (int)(120.0f / sr * kN), kMax = std::min(kN / 2 - 30, (int)(9000.0f / sr * kN));
        pre[0] = 0;
        for (int k = 0; k < kN / 2; ++k) {
            const float mg = std::abs(spec[k]) / winSum + 1e-12f;
            magDb[k] = linToDb(mg);
            pre[k + 1] = pre[k] + (double)mg * mg;  // 전력 누적합 (주변 평균을 O(1)로)
        }

        const float papThr = 24.0f - sens * 12.0f;       // 감도 0..1 → 24..12 dB
        const int persist = (int)(0.45f * sr / kHop);   // 약 0.45초 유지되면 하울링
        bool seen[kMaxCand] = {};

        for (int k = std::max(kMin, 26); k < kMax; ++k) {
            const float m = magDb[k];
            if (m < -50.0f) continue;
            if (!(m > magDb[k - 1] && m >= magDb[k + 1] && m > magDb[k - 2] && m >= magDb[k + 2])) continue;
            // 주변 평균 전력 (±24 bin, 중앙 ±3 제외)
            const double acc = (pre[k + 25] - pre[k - 24]) - (pre[k + 4] - pre[k - 3]);
            const float papr = m - 10.0f * std::log10((float)(acc / 42.0) + 1e-20f);
            if (papr < papThr) continue;
            if (hasHarmonic(k, m)) continue;  // 배음 있으면 노래
            // 후보 추적
            int slot = -1;
            for (int c = 0; c < kMaxCand; ++c) if (cands[c].bin >= 0 && std::abs(cands[c].bin - k) <= 2) { slot = c; break; }
            if (slot < 0) for (int c = 0; c < kMaxCand; ++c) if (cands[c].bin < 0) { slot = c; cands[c] = Cand{k, 0, m}; break; }
            if (slot < 0) continue;
            Cand& cd = cands[slot];
            cd.bin = k; cd.count++; seen[slot] = true;
            if (cd.count >= persist && m > cd.db - 6.0f) { trigger(k); cd.count = persist / 2; }
            cd.db = std::max(cd.db * 0.9f + m * 0.1f, m);
        }
        for (int c = 0; c < kMaxCand; ++c) if (!seen[c]) cands[c] = Cand{};

        // 노치 깊이 이동 / 해제 (약 20초 동안 재발 없으면 천천히 풀림)
        const int releaseFrames = (int)(20.0f * sr / kHop);
        for (int i = 0; i < kMaxNotch; ++i) {
            Notch& n = notches[i];
            if (!n.active) continue;
            if (++n.idle > releaseFrames) { n.target = std::max(0.0f, n.target - 0.1f); }
            const float prev = n.depth;
            n.depth += std::clamp(n.target - n.depth, -0.5f, 1.5f);
            if (n.depth <= 0.01f && n.target <= 0.01f) { n.active = false; info[i].freq = 0; info[i].depth = 0; continue; }
            if (n.depth != prev) n.bq.setPeak(sr, n.freq, 25.0f, -n.depth);
            info[i].freq.store(n.freq, RLX); info[i].depth.store(n.depth, RLX);
        }
    }
    bool hasHarmonic(int k, float m) const {
        auto peakNear = [&](int c) {
            if (c < 4 || c >= kN / 2 - 4) return -200.0f;
            float mx = -200; for (int j = c - 2; j <= c + 2; ++j) mx = std::max(mx, magDb[j]);
            return mx;
        };
        return peakNear(2 * k) > m - 18.0f || peakNear(k / 2) > m - 12.0f || peakNear(3 * k) > m - 20.0f;
    }
    void trigger(int k) {
        const float a = magDb[k - 1], b = magDb[k], c = magDb[k + 1];
        const float d = 0.5f * (a - c) / (a - 2 * b + c + 1e-9f);
        const float f = (k + std::clamp(d, -0.5f, 0.5f)) * sr / kN;
        for (auto& n : notches)
            if (n.active && std::fabs(n.freq / f - 1.0f) < 0.02f) { n.target = std::min(n.target + 6.0f, 30.0f); n.idle = 0; return; }
        int slot = -1;
        for (int i = 0; i < kMaxNotch; ++i) if (!notches[i].active) { slot = i; break; }
        if (slot < 0) {  // 가장 얕은 노치 재사용
            slot = 0; for (int i = 1; i < kMaxNotch; ++i) if (notches[i].depth < notches[slot].depth) slot = i;
        }
        Notch& n = notches[slot];
        n = Notch{}; n.active = true; n.freq = f; n.target = 9.0f; n.idle = 0;
        n.bq.setPeak(sr, f, 25.0f, 0.0f);
    }

    static constexpr int kMaxCand = 16;
    float sr = 48000, winSum = 1;
    FFT fft;
    std::vector<float> win, ring, magDb;
    std::vector<std::complex<float>> spec;
    std::vector<double> pre;
    int ringPos = 0, sinceHop = 0;
    Notch notches[kMaxNotch];
    Cand cands[kMaxCand];
    std::atomic<bool> resetRequested{false};
};

}  // namespace kara
