// dynamics.h — 노이즈게이트, 보컬 컴프레서, 디에서 (모두 룩어헤드 없음 = 지연 0)
#pragma once
#include "core.h"

namespace kara {

class NoiseGate {
public:
    void prepare(float sr) {
        atk = onePoleCoef(sr, 0.0005f); rel = onePoleCoef(sr, 0.06f);
        gOpen = onePoleCoef(sr, 0.002f); gClose = onePoleCoef(sr, 0.15f);
        env = 0; gain = 1; open = false;
    }
    inline float process(float x, float thrLin) {
        const float a = std::fabs(x);
        env += (a > env ? atk : rel) * (a - env);
        if (env > thrLin) open = true;
        else if (env < thrLin * 0.5f) open = false;  // 히스테리시스 -6dB
        const float t = open ? 1.0f : 0.0f;
        gain += (t > gain ? gOpen : gClose) * (t - gain);
        return x * gain;
    }
private:
    float atk = 0, rel = 0, gOpen = 0, gClose = 0, env = 0, gain = 1;
    bool open = false;
};

// 피드포워드 컴프레서 (Giannoulis/Massberg/Reiss 2012), 로그 영역 스무딩, 소프트 니
class Compressor {
public:
    void prepare(float sr_) { sr = sr_; grS = 0; }
    void set(float thrDb, float ratio, float attackMs, float releaseMs, float makeupDb, float kneeDb = 6.0f) {
        thr = thrDb; slope = 1.0f / std::max(ratio, 1.0f) - 1.0f; knee = kneeDb;
        atk = onePoleCoef(sr, attackMs * 0.001f); rel = onePoleCoef(sr, releaseMs * 0.001f);
        makeup = dbToLin(makeupDb);
    }
    inline float process(float x) {
        const float db = linToDb(std::fabs(x) + 1e-12f);
        const float over = db - thr;
        float gr;  // dB (<= 0)
        if (2 * over < -knee) gr = 0;
        else if (2 * std::fabs(over) <= knee) { const float t = over + knee * 0.5f; gr = slope * t * t / (2 * knee); }
        else gr = slope * over;
        grS += (gr < grS ? atk : rel) * (gr - grS);
        if (-grS > grMax) grMax = -grS;
        return x * dbToLin(grS) * makeup;
    }
    float takeReduction() { float v = grMax; grMax = 0; return v; }  // UI 미터용(오디오 스레드에서 호출)
private:
    float sr = 48000, thr = -20, slope = -0.66f, knee = 6, atk = 0, rel = 0, makeup = 1, grS = 0, grMax = 0;
};

// 분할 대역 디에서: 고역(치찰음 대역)만 줄임. y = x + (g-1)*HP(x)
class DeEsser {
public:
    void prepare(float sr_) {
        sr = sr_; atk = onePoleCoef(sr, 0.0004f); rel = onePoleCoef(sr, 0.05f);
        gAtk = onePoleCoef(sr, 0.0008f); gRel = onePoleCoef(sr, 0.04f);
        env = 0; g = 1; freqCached = -1;
    }
    void set(float freqHz, float thrDb, float maxRedDb) {
        if (freqHz != freqCached) { hp1.setHighpass(sr, freqHz); hp2.setHighpass(sr, freqHz); freqCached = freqHz; }
        thr = thrDb; maxRed = maxRedDb;
    }
    inline float process(float x) {
        const float band = hp2.process(hp1.process(x));
        const float a = std::fabs(band);
        env += (a > env ? atk : rel) * (a - env);
        const float over = linToDb(env + 1e-12f) - thr;
        const float redDb = over > 0 ? std::min(over * 0.75f, maxRed) : 0.0f;  // 4:1
        const float tg = dbToLin(-redDb);
        g += (tg < g ? gAtk : gRel) * (tg - g);
        if (1 - g > redMax) redMax = 1 - g;
        return x + (g - 1.0f) * band;
    }
    float takeReductionDb() { float v = redMax; redMax = 0; return -linToDb(1.0f - std::min(v, 0.999f)); }
private:
    Biquad hp1, hp2;
    float sr = 48000, atk = 0, rel = 0, gAtk = 0, gRel = 0, env = 0, g = 1, thr = -30, maxRed = 10, freqCached = -1, redMax = 0;
};

// 4밴드 보컬 EQ: 로우셸프 / 미드 피크 / 하이셸프 / 프레즌스(3.5kHz 피크)
class VocalEQ {
public:
    void prepare(float sr_) { sr = sr_; cached[0] = 1e9f; for (auto& b : bq) b.reset(); }
    void set(float lowDb, float lowHz, float midDb, float midHz, float midQ, float highDb, float highHz, float presence) {
        const float v[8] = {lowDb, lowHz, midDb, midHz, midQ, highDb, highHz, presence};
        if (std::memcmp(v, cached, sizeof v) == 0) return;
        std::memcpy(cached, v, sizeof v);
        bq[0].setLowShelf(sr, lowHz, lowDb);
        bq[1].setPeak(sr, midHz, std::max(midQ, 0.2f), midDb);
        bq[2].setHighShelf(sr, highHz, highDb);
        bq[3].setPeak(sr, 3600.0f, 0.9f, presence * 9.0f);
    }
    inline float process(float x) {
        for (int i = 0; i < 4; ++i) x = bq[i].process(x);  // 0dB 밴드는 항등 필터
        return x;
    }
private:
    float sr = 48000, cached[8] = {1e9f};
    Biquad bq[4];
};

}  // namespace kara
