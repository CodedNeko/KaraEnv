// reverb.h — 리버브 6종
//  룸 / 체임버 / 홀 / 플레이트 / 대성당 : 8라인 FDN(하다마드 행렬, 모듈레이션, 대역별 감쇠, 초기 반사)
//  클래식 : Freeverb (기존 사운드)
#pragma once
#include "core.h"
#include "../i18n.h"

namespace kara {

enum ReverbType { RV_ROOM, RV_CHAMBER, RV_HALL, RV_PLATE, RV_CATHEDRAL, RV_CLASSIC, RV_COUNT };
inline const char* reverbTypeName(int t) {
    static const char* n[] = {"룸", "체임버", "홀", "플레이트", "대성당", "클래식"};
    return (t >= 0 && t < RV_COUNT) ? tr(n[t]) : "?";   // 화면 언어로
}

class Freeverb {
public:
    void prepare(float sr) {
        static const int combT[8] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
        static const int apT[4] = {556, 441, 341, 225};
        const float k = sr / 44100.0f;
        for (int c = 0; c < 8; ++c) { combL[c].prepare((int)(combT[c] * k)); combR[c].prepare((int)((combT[c] + 23) * k)); }
        for (int a = 0; a < 4; ++a) { apL[a].prepare((int)(apT[a] * k)); apR[a].prepare((int)((apT[a] + 23) * k)); }
    }
    void clear() { for (auto& c : combL) c.clear(); for (auto& c : combR) c.clear(); for (auto& a : apL) a.clear(); for (auto& a : apR) a.clear(); }
    void set(float decay01, float damp01) { fb = 0.7f + 0.28f * std::clamp(decay01, 0.0f, 1.0f); d1 = 0.4f * damp01; d2 = 1 - d1; }
    inline void process(float in, float& L, float& R) {
        in *= 0.015f;
        float oL = 0, oR = 0;
        for (int c = 0; c < 8; ++c) { oL += combL[c].process(in, fb, d1, d2); oR += combR[c].process(in, fb, d1, d2); }
        for (int a = 0; a < 4; ++a) { oL = apL[a].process(oL); oR = apR[a].process(oR); }
        L = oL * 1.21f; R = oR * 1.21f;
    }
private:
    struct Comb {
        std::vector<float> b; size_t i = 0; float st = 0;
        void prepare(int n) { b.assign(std::max(n, 1), 0.0f); i = 0; st = 0; }
        void clear() { std::fill(b.begin(), b.end(), 0.0f); st = 0; }
        inline float process(float in, float fb, float d1, float d2) {
            const float o = b[i]; st = o * d2 + st * d1; b[i] = in + st * fb; if (++i >= b.size()) i = 0; return o;
        }
    };
    struct AP {
        std::vector<float> b; size_t i = 0;
        void prepare(int n) { b.assign(std::max(n, 1), 0.0f); i = 0; }
        void clear() { std::fill(b.begin(), b.end(), 0.0f); }
        inline float process(float in) { const float o = b[i]; b[i] = in + o * 0.5f; if (++i >= b.size()) i = 0; return o - in; }
    };
    Comb combL[8], combR[8];
    AP apL[4], apR[4];
    float fb = 0.84f, d1 = 0.2f, d2 = 0.8f;
};

class FDNReverb {
public:
    static constexpr int N = 8;
    struct Spec { int len[N]; float rt60, dampHz, diffusion, er, modMs, gain; };
    static const Spec& spec(int type) {
        static const Spec s[] = {
            /* 룸 */      {{353, 467, 571, 653, 761, 853, 947, 1049}, 0.7f, 7000, 0.62f, 0.55f, 0.00f, 0.90f},
            /* 체임버 */  {{701, 877, 1031, 1187, 1361, 1489, 1607, 1801}, 1.3f, 6000, 0.66f, 0.30f, 0.15f, 1.21f},
            /* 홀 */      {{1433, 1777, 2053, 2399, 2689, 2971, 3271, 3557}, 2.4f, 4500, 0.70f, 0.20f, 0.35f, 1.50f},
            /* 플레이트 */ {{997, 1153, 1259, 1381, 1499, 1607, 1733, 1879}, 1.8f, 9000, 0.78f, 0.00f, 0.25f, 1.19f},
            /* 대성당 */  {{2311, 2731, 3121, 3557, 3967, 4397, 4801, 5231}, 5.0f, 3200, 0.70f, 0.15f, 0.50f, 1.60f},
        };
        return s[std::clamp(type, 0, 4)];
    }

    void prepare(float sr_) {
        sr = sr_;
        const float k = sr / 48000.0f;
        for (int i = 0; i < N; ++i) lines[i].prepare((uint32_t)(5400 * k) + 64);
        static const int apLen[4] = {142, 107, 379, 277};
        for (int a = 0; a < 4; ++a) diff[a].prepare((uint32_t)(apLen[a] * k * 1.088f) + 4), diffLen[a] = (uint32_t)(apLen[a] * k * 1.088f);
        er.prepare((uint32_t)(0.09f * sr));
        setType(RV_HALL);
    }
    void clear() { for (auto& l : lines) l.clear(); for (auto& d : diff) d.clear(); er.clear(); for (auto& d : damp) d.reset(); }

    void setType(int t) {
        const Spec& s = spec(t);
        const float k = sr / 48000.0f;
        for (int i = 0; i < N; ++i) len[i] = s.len[i] * k;
        diffusion = s.diffusion; erLevel = s.er; modDepth = s.modMs * 0.001f * sr; outGain = s.gain;
        for (int i = 0; i < 4; ++i) modCur[i] = modNext[i] = modStep[i] = 0;
        baseRt = s.rt60; baseDamp = s.dampHz;
        applyDecay();
    }
    // decayMul: 잔향 길이 배율(0.3..2.5), bright: 0 어둡게 .. 1 밝게
    void set(float decayMul, float bright) {
        if (decayMul == lastDecay && bright == lastBright) return;
        lastDecay = decayMul; lastBright = bright; applyDecay();
    }
    inline void process(float in, float& L, float& R) {
        // 초기 반사 (룸/체임버 느낌)
        er.write(in);
        float eL = 0, eR = 0;
        if (erLevel > 0) {
            static const float tL[6] = {0.0043f, 0.0215f, 0.0225f, 0.0268f, 0.0270f, 0.0298f};
            static const float tR[6] = {0.0053f, 0.0191f, 0.0237f, 0.0281f, 0.0318f, 0.0412f};
            static const float gs[6] = {0.84f, 0.50f, 0.49f, 0.40f, 0.38f, 0.33f};
            for (int i = 0; i < 6; ++i) { eL += er.readInt((uint32_t)(tL[i] * sr)) * gs[i]; eR += er.readInt((uint32_t)(tR[i] * sr)) * gs[i]; }
            eL *= erLevel * 0.5f; eR *= erLevel * 0.5f;
        }
        // 입력 확산 (직렬 올패스)
        float x = in;
        for (int a = 0; a < 4; ++a) {
            const float d = diff[a].readInt(diffLen[a]);
            const float v = x + diffusion * d;
            diff[a].write(v);
            x = d - diffusion * v;
        }
        // FDN
        float o[N];
        if (modDepth > 0 && --lfoCount <= 0) {  // 모듈레이션은 16샘플마다 계산 후 선형 보간
            lfoCount = 16;
            lfo += lfoInc * 16; if (lfo > kTwoPi) lfo -= kTwoPi;
            for (int i = 0; i < 4; ++i) { modCur[i] = modNext[i]; modNext[i] = modDepth * std::sin(lfo + i * 1.8f); modStep[i] = (modNext[i] - modCur[i]) / 16.0f; }
        }
        for (int i = 0; i < N; ++i) {
            float d = len[i];
            if (i & 1) { const int k = i >> 1; modCur[k] += modStep[k]; d += modCur[k]; }
            o[i] = damp[i].process(lines[i].readLinear(d)) * g[i];
        }
        // 하다마드 8x8 (정규화)
        float h[N]; for (int i = 0; i < N; ++i) h[i] = o[i];
        for (int s = 1; s < N; s <<= 1)
            for (int i = 0; i < N; i += 2 * s)
                for (int j = i; j < i + s; ++j) { const float a = h[j], b = h[j + s]; h[j] = a + b; h[j + s] = a - b; }
        const float nrm = 0.35355339f;
        for (int i = 0; i < N; ++i) lines[i].write(x * 0.5f + h[i] * nrm);
        L = (o[0] - o[1] + o[2] - o[3] + o[4] - o[5] + o[6] - o[7]) * 0.25f * outGain + eL;
        R = (o[0] + o[1] - o[2] - o[3] + o[4] + o[5] - o[6] - o[7]) * 0.25f * outGain + eR;
    }
private:
    void applyDecay() {
        const float rt = baseRt * std::clamp(lastDecay, 0.2f, 3.0f);
        for (int i = 0; i < N; ++i) g[i] = std::pow(10.0f, -3.0f * len[i] / (rt * sr));
        const float dampHz = baseDamp * std::pow(2.0f, (lastBright - 0.5f) * 2.0f);  // 밝기 ±1옥타브
        for (int i = 0; i < N; ++i) damp[i].setCutoff(sr, dampHz);
        lfoInc = kTwoPi * 0.7f / sr;
    }
    float sr = 48000;
    DelayLine lines[N], diff[4], er;
    uint32_t diffLen[4] = {};
    OnePoleLP damp[N];
    float len[N] = {}, g[N] = {};
    float diffusion = 0.7f, erLevel = 0, modDepth = 0, outGain = 1, baseRt = 2, baseDamp = 5000;
    float lastDecay = 1, lastBright = 0.5f, lfo = 0, lfoInc = 0;
    int lfoCount = 0; float modCur[4] = {}, modNext[4] = {}, modStep[4] = {};
};

// 타입 전환 시 30ms 페이드아웃 → 버퍼 비움 → 페이드인 (클릭 방지)
class Reverb {
public:
    void prepare(float sr_) {
        sr = sr_; fdn.prepare(sr); fv.prepare(sr);
        preDelay.prepare((uint32_t)(0.25f * sr)); hp.setHighpass(sr, 180.0f);
        fadeStep = 1.0f / (0.03f * sr); fade = 1; cur = pending = RV_HALL; fdn.setType(cur);
    }
    void set(int type, float decayMul, float bright, float preDelayMs) {
        pending = std::clamp(type, 0, RV_COUNT - 1);
        fdn.set(decayMul, bright);
        fv.set(0.3f + 0.6f * std::clamp((decayMul - 0.3f) / 1.7f, 0.0f, 1.0f), 1.0f - bright);
        pre = (uint32_t)std::clamp(preDelayMs * 0.001f * sr, 1.0f, 0.24f * sr);
    }
    inline void process(float in, float& L, float& R) {
        if (pending != cur) {
            fade -= fadeStep;
            if (fade <= 0) { fade = 0; cur = pending; fdn.clear(); fv.clear(); if (cur != RV_CLASSIC) fdn.setType(cur); }
        } else if (fade < 1) fade = std::min(1.0f, fade + fadeStep);
        preDelay.write(in);
        const float x = hp.process(preDelay.readInt(pre)) * fade;
        if (cur == RV_CLASSIC) fv.process(x, L, R); else fdn.process(x, L, R);
        L *= fade; R *= fade;
    }
private:
    float sr = 48000, fade = 1, fadeStep = 0.001f;
    int cur = RV_HALL, pending = RV_HALL;
    uint32_t pre = 1;
    FDNReverb fdn;
    Freeverb fv;
    DelayLine preDelay;
    Biquad hp;
};

}  // namespace kara
