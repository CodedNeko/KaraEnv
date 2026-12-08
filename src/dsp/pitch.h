// pitch.h — 음정 검출(YIN), 저지연 피치 시프터, 스케일(조성) 유틸
#pragma once
#include "core.h"

namespace kara {

// ---------------------------------------------------------------- 스케일
enum ScaleType { SCALE_MAJOR, SCALE_MINOR, SCALE_CHROMATIC };
inline const char* noteName(int pc) {
    static const char* n[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return n[((pc % 12) + 12) % 12];
}
struct Scale {
    int root = 0, type = SCALE_MAJOR;
    const int* steps(int& n) const {
        static const int maj[7] = {0, 2, 4, 5, 7, 9, 11}, mnr[7] = {0, 2, 3, 5, 7, 8, 10};
        static const int chr[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
        if (type == SCALE_CHROMATIC) { n = 12; return chr; }
        n = 7; return type == SCALE_MINOR ? mnr : maj;
    }
    bool contains(int midi) const {
        int n; const int* s = steps(n); const int pc = ((midi - root) % 12 + 12) % 12;
        for (int i = 0; i < n; ++i) if (s[i] == pc) return true;
        return false;
    }
    // 가장 가까운 스케일 음 (MIDI 정수)
    int nearest(float m) const {
        const int base = (int)std::floor(m);
        int best = base; float bd = 1e9f;
        for (int c = base - 2; c <= base + 3; ++c) if (contains(c) && std::fabs(c - m) < bd) { bd = std::fabs(c - m); best = c; }
        return best;
    }
    // 스케일 안에서 degrees 칸 이동 (3도 위 = +2)
    int stepFrom(int note, int degrees) const {
        int n = note; int moved = 0; const int dir = degrees > 0 ? 1 : -1;
        while (moved != degrees) { n += dir; if (contains(n)) moved += dir; if (std::abs(n - note) > 36) break; }
        return n;
    }
};

// ---------------------------------------------------------------- YIN 음정 검출 (약 16kHz로 내려서 분석)
class PitchDetector {
public:
    void prepare(float sr_) {
        sr = sr_;
        D = std::max(1, (int)std::lround(sr / 16000.0f));
        dsr = sr / D;
        const float cut = std::min(4500.0f, 0.42f * dsr);
        aa1.setLowpass(sr, cut, 0.54f); aa2.setLowpass(sr, cut, 1.31f);
        maxTau = (int)(dsr / 65.0f);      // 최저 65Hz
        minTau = std::max(2, (int)(dsr / 1100.0f));  // 최고 1100Hz
        W = (int)(dsr * 0.020f);          // 20ms 적분창
        hop = std::max(16, (int)(dsr * 0.004f));  // 4ms마다 갱신
        frame.assign(W + maxTau + 2, 0.0f); d.assign(maxTau + 2, 0.0f);
        ring.assign(1 << 11, 0.0f); rpos = 0; dc = 0; since = 0;
        f0 = 0; conf = 0; levelDb = -120;
    }
    // 새 추정이 나오면 true
    inline bool feed(float x) {
        const float y = aa2.process(aa1.process(x));
        if (++dc < D) return false;
        dc = 0;
        ring[rpos] = y; rpos = (rpos + 1) & (ring.size() - 1);
        if (++since < hop) return false;
        since = 0; analyze(); return true;
    }
    float f0 = 0, conf = 0, levelDb = -120;  // f0==0: 무성음/무음
    float hopSeconds() const { return hop / dsr; }

private:
    void analyze() {
        const int n = W + maxTau;
        const size_t m = ring.size() - 1;
        double e = 0;
        for (int i = 0; i < n; ++i) { frame[i] = ring[(rpos - n + i) & m]; }
        for (int i = n - W; i < n; ++i) e += frame[i] * frame[i];
        levelDb = 10.0f * std::log10((float)(e / W) + 1e-12f);
        if (levelDb < -55.0f) { f0 = 0; conf = 0; return; }
        // 차이 함수
        for (int tau = 1; tau <= maxTau; ++tau) {
            float s = 0;
            const float* a = frame.data(); const float* b = frame.data() + tau;
            for (int j = 0; j < W; ++j) { const float t = a[j] - b[j]; s += t * t; }
            d[tau] = s;
        }
        // 누적 평균 정규화
        d[0] = 1; float run = 0;
        for (int tau = 1; tau <= maxTau; ++tau) { run += d[tau]; d[tau] = run > 0 ? d[tau] * tau / run : 1; }
        int best = -1;
        for (int tau = minTau; tau <= maxTau; ++tau) {
            if (d[tau] < 0.15f) { while (tau + 1 <= maxTau && d[tau + 1] < d[tau]) ++tau; best = tau; break; }
        }
        if (best < 0) {
            float mn = 1; for (int tau = minTau; tau <= maxTau; ++tau) if (d[tau] < mn) { mn = d[tau]; best = tau; }
            if (mn > 0.30f) { f0 = 0; conf = 0; return; }
        }
        float t = (float)best;
        if (best > minTau && best < maxTau) {
            const float a = d[best - 1], b = d[best], c = d[best + 1];
            const float den = a - 2 * b + c;
            if (std::fabs(den) > 1e-9f) t += std::clamp(0.5f * (a - c) / den, -0.5f, 0.5f);
        }
        f0 = dsr / t; conf = 1.0f - d[best];
    }
    float sr = 48000, dsr = 16000;
    int D = 3, W = 320, maxTau = 246, minTau = 14, hop = 64, dc = 0, since = 0;
    size_t rpos = 0;
    Biquad aa1, aa2;
    std::vector<float> ring, frame, d;
};

// ---------------------------------------------------------------- 그레인(딜레이 라인) 피치 시프터
//  두 개의 읽기 헤드가 서로 반 창 간격으로 움직이며 sin² 창으로 크로스페이드.
//  평균 지연 ≈ 창 길이/2 (24ms 창 → 약 12ms). 원음 경로에는 영향 없음.
class GrainShifter {
public:
    void prepare(float sr_, float maxWindowMs = 60.0f) {
        sr = sr_; dl.prepare((uint32_t)(maxWindowMs * 0.001f * sr) + 16);
        maxW = maxWindowMs * 0.001f * sr; setWindowMs(24.0f); phase = 0;
    }
    void setWindowMs(float ms) { Wn = std::clamp(ms * 0.001f * sr, 64.0f, maxW); }
    float latencyMs() const { return (Wn * 0.5f + 3) * 1000.0f / sr; }
    static inline float sinPi01(float p) {  // sin(πp), p∈[0,1)
        const float x = p - 0.5f, x2 = x * x;   // cos(πx), |x|≤½
        return 1.0f + x2 * (-4.934802f + x2 * (4.0587121f + x2 * (-1.3352627f + x2 * 0.2353306f)));
    }
    inline void feedOnly(float x) { dl.write(x); }
    inline float process(float x, float ratio) {
        dl.write(x);
        phase += (1.0f - ratio) / Wn;
        phase -= std::floor(phase);
        float p2 = phase + 0.5f; if (p2 >= 1.0f) p2 -= 1.0f;
        // sin²(πp) + sin²(π(p+½)) = 1 이므로 하나만 계산. sin(πp)는 다항 근사(오차 0.1%)
        const float s = sinPi01(phase), g1 = s * s;
        return dl.read(3.0f + phase * Wn) * g1 + dl.read(3.0f + p2 * Wn) * (1.0f - g1);
    }
private:
    float sr = 48000, Wn = 1152, maxW = 2880, phase = 0;
    DelayLine dl;
};

}  // namespace kara
