// fx.h — 에코(템포 싱크), 더블러/코러스
#pragma once
#include "core.h"

namespace kara {

// 템포 싱크용 음표 길이 (4분음표 = 1.0)
inline int echoDivCount() { return 8; }
inline const char* echoDivName(int i) {
    static const char* n[] = {"1/2", "1/4", "1/4.", "1/4T", "1/8", "1/8.", "1/8T", "1/16"};
    return n[std::clamp(i, 0, 7)];
}
inline float echoDivBeats(int i) {
    static const float b[] = {2.0f, 1.0f, 1.5f, 2.0f / 3.0f, 0.5f, 0.75f, 1.0f / 3.0f, 0.25f};
    return b[std::clamp(i, 0, 7)];
}

class Echo {
public:
    void prepare(float sr_) {
        sr = sr_; maxD = (uint32_t)(sr * 2.1f);
        L.prepare(maxD); R.prepare(maxD); time.coef = onePoleCoef(sr, 0.08f); time.reset(0.25f * sr);
        hpL.setHighpass(sr, 150); hpR.setHighpass(sr, 150);
    }
    void set(float timeMs, float feedback, float tone01, bool pingPong) {
        time.target = std::clamp(timeMs * 0.001f * sr, 4.0f, maxD * 0.95f);
        fb = std::clamp(feedback, 0.0f, 0.92f); pp = pingPong;
        const float hz = 1500.0f * std::pow(8.0f, std::clamp(tone01, 0.0f, 1.0f));
        lpL.setCutoff(sr, hz); lpR.setCutoff(sr, hz);
    }
    inline void process(float x, float& oL, float& oR) {
        const float d = time.next();
        const float yL = hpL.process(lpL.process(L.readLinear(d)));
        const float yR = hpR.process(lpR.process(R.readLinear(pp ? d : d * 1.031f)));
        if (pp) { L.write(x + yR * fb); R.write(yL * fb); }
        else    { L.write(x + yL * fb); R.write(x + yR * fb); }
        oL = yL; oR = yR;
    }
private:
    float sr = 48000, fb = 0.3f; bool pp = true; uint32_t maxD = 1;
    DelayLine L, R; Smooth time; OnePoleLP lpL, lpR; Biquad hpL, hpR;
};

// 0: 끔, 1: 더블러(두 명이 같이 부른 듯), 2: 코러스(반짝이는 넓은 소리)
enum ModMode { MOD_OFF, MOD_DOUBLER, MOD_CHORUS };
class Modulation {
public:
    void prepare(float sr_) { sr = sr_; dl.prepare((uint32_t)(0.06f * sr)); }
    inline void process(float x, int mode, float depth01, float rate01, float& oL, float& oR) {
        dl.write(x);
        oL = oR = 0;
        if (mode == MOD_OFF) return;
        const float ms = sr * 0.001f;
        if (mode == MOD_DOUBLER) {
            // 느린 불규칙 LFO 2개 → 아주 미세한 음정·타이밍 흔들림
            ph[0] += kTwoPi * (0.11f + 0.2f * rate01) / sr; ph[1] += kTwoPi * (0.27f + 0.3f * rate01) / sr;
            ph[2] += kTwoPi * (0.17f + 0.25f * rate01) / sr; ph[3] += kTwoPi * (0.41f + 0.2f * rate01) / sr;
            for (float& p : ph) if (p > kTwoPi) p -= kTwoPi;
            const float dep = (0.2f + 1.0f * depth01) * ms;
            const float dL = 17 * ms + dep * (0.6f * std::sin(ph[0]) + 0.4f * std::sin(ph[1]));
            const float dR = 23 * ms + dep * (0.6f * std::sin(ph[2]) + 0.4f * std::sin(ph[3]));
            oL = dl.read(dL); oR = dl.read(dR);
        } else {
            const float rate = 0.25f + 1.5f * rate01, dep = (1.0f + 5.0f * depth01) * ms;
            if (--cnt <= 0) {  // LFO는 16샘플마다 계산 후 보간
                cnt = 16; ph[0] += kTwoPi * rate / sr * 16; if (ph[0] > kTwoPi) ph[0] -= kTwoPi;
                for (int v = 0; v < 3; ++v) { cur[v] = nxt[v]; nxt[v] = dep * (0.5f + 0.5f * std::sin(ph[0] + v * 2.094f)); stp[v] = (nxt[v] - cur[v]) / 16; }
            }
            for (int v = 0; v < 3; ++v) cur[v] += stp[v];
            const float a = dl.read(13 * ms + cur[0]);
            const float b = dl.read(15 * ms + cur[1]);
            const float c = dl.read(17 * ms + cur[2]);
            oL = a + 0.5f * b; oR = c + 0.5f * b;
            oL *= 0.75f; oR *= 0.75f;
        }
    }
private:
    float sr = 48000, ph[4] = {0, 1.3f, 2.1f, 0.4f}, cur[3] = {}, nxt[3] = {}, stp[3] = {};
    int cnt = 0;
    DelayLine dl;
};

}  // namespace kara
