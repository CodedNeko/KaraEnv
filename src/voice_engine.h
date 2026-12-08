// voice_engine.h — 마이크 → 보컬 체인 → 스테레오 목소리
//
//  입력게인 → 저역컷 → 게이트 → 하울링 노치 → EQ → 컴프 → 디에서 ─┬→ [키 변경/오토튠] → 리드
//                                                              ├→ 화음 1, 2
//                                     음정 검출(YIN) ←──────────┘
//  리드 + 화음 + 더블러/코러스 = 드라이 → 에코 → 리버브 → 볼륨
//
//  원음(드라이) 경로 지연 0샘플. 키 변경/오토튠을 켠 경우에만 리드가 그레인 길이/2 만큼 늦어짐.
#pragma once
#include "dsp/core.h"
#include "dsp/dynamics.h"
#include "dsp/fx.h"
#include "dsp/howl.h"
#include "dsp/pitch.h"
#include "dsp/reverb.h"
#include "params.h"

namespace kara {

struct PitchFrame {
    float inMidi = 0;    // 부른 음정 (+내 키 변경), 0 = 무성
    float outMidi = 0;   // 오토튠 적용 후
    float levelDb = -120;
    uint64_t sample = 0; // 엔진 샘플 카운터
};

struct VoiceMeters {
    AF inPeak{0}, voicePeak{0}, compGr{0}, deessGr{0};
    AF lastMidi{0};
};

class VoiceEngine {
public:
    SpscRing<PitchFrame> pitchQ;
    VoiceMeters meters;
    HowlSuppressor howl;
    // 노래 정보 (오토튠/화음 스케일 자동)
    AB songKeyValid{false}; AI songKeyRoot{0}, songKeyMinor{0}, mrKeyShift{0};
    AF shiftLatencyMs{12};

    void prepare(float sampleRate, Params& p) {
        sr = sampleRate;
        pitchQ.prepare(4096);
        gate.prepare(sr); comp.prepare(sr); deess.prepare(sr); eq.prepare(sr); howl.prepare(sr);
        pd.prepare(sr);
        lead.prepare(sr); h1.prepare(sr); h2.prepare(sr);
        mod.prepare(sr); echo.prepare(sr); reverb.prepare(sr);
        hpfCached = -1;
        const float s20 = onePoleCoef(sr, 0.02f), s40 = onePoleCoef(sr, 0.04f);
        for (Smooth* s : {&inG, &outG, &echoMixS, &revMixS, &modMixS, &h1G, &h2G}) s->coef = s20;
        shiftMix.coef = s40; h1S.coef = h2S.coef = onePoleCoef(sr, 0.015f);
        readParams(p);
        for (Smooth* s : {&inG, &outG, &echoMixS, &revMixS, &modMixS, &h1G, &h2G, &shiftMix}) s->reset(s->target);
        corrS = corrTarget = 0; h1S.reset(semisToRatio(4)); h2S.reset(semisToRatio(7));
        sampleCount = 0;
    }

    void process(const float* in, float* outLR, uint32_t n, Params& p) {
        readParams(p);
        float pkIn = 0, pkOut = 0;
        for (uint32_t i = 0; i < n; ++i) {
            float x = (in ? in[i] : 0.0f) * inG.next();
            if (!bypass) {
                x = hpf.process(x);
                if (gateOn) x = gate.process(x, gateThr);
                if (howlOn) x = howl.process(x);
                if (eqOn) x = eq.process(x);
                if (compOn) x = comp.process(x);
                if (deessOn) x = deess.process(x);
            }
            pkIn = std::max(pkIn, std::fabs(x));
            if (pd.feed(x)) onPitch();
            ++sampleCount;

            // 리드 (키 변경/오토튠)
            corrS += corrCoef * (corrTarget - corrS);
            const float sm = shiftMix.next();
            float ld = x;
            if (sm > 1e-4f || shiftMix.target > 0) {
                if (--ratioCount <= 0) { ratioCount = 8; leadRatio = semisToRatio(keyShift + corrS); }  // 8샘플마다 갱신
                ld = x + (lead.process(x, leadRatio) - x) * sm;
            } else lead.feedOnly(x);

            // 화음
            const float g1 = h1G.next(), g2 = h2G.next();
            const float r1 = h1S.next(), r2 = h2S.next();
            const float v1 = (g1 > 1e-4f || h1G.target > 0) ? h1.process(x, r1) * g1 : (h1.feedOnly(x), 0.0f);
            const float v2 = (g2 > 1e-4f || h2G.target > 0) ? h2.process(x, r2) * g2 : (h2.feedOnly(x), 0.0f);

            // 더블러/코러스
            float mL = 0, mR = 0;
            const float mm = modMixS.next();
            if (modMode != MOD_OFF || mm > 1e-4f) mod.process(ld, modMode == MOD_OFF ? lastModMode : modMode, modDepth, modRate, mL, mR);

            const float dL = ld + v1 * 0.85f + v2 * 0.53f + mL * mm;
            const float dR = ld + v1 * 0.53f + v2 * 0.85f + mR * mm;
            const float mono = (dL + dR) * 0.5f;

            float eL, eR, rL, rR;
            echo.process(mono, eL, eR);
            const float em = echoMixS.next(); eL *= em; eR *= em;
            reverb.process(mono + (eL + eR) * 0.25f, rL, rR);
            const float rm = revMixS.next() * 1.3f; rL *= rm; rR *= rm;

            const float g = outG.next();
            const float oL = (dL + eL + rL) * g, oR = (dR + eR + rR) * g;
            outLR[2 * i] = oL; outLR[2 * i + 1] = oR;
            pkOut = std::max(pkOut, std::max(std::fabs(oL), std::fabs(oR)));
            if (howlOn) howl.analyze((oL + oR) * 0.5f, howlSens);
        }
        maxStore(meters.inPeak, pkIn);
        maxStore(meters.voicePeak, pkOut);
        maxStore(meters.compGr, comp.takeReduction());
        maxStore(meters.deessGr, deess.takeReductionDb());
    }

private:
    static void maxStore(AF& a, float v) { if (v > a.load(RLX)) a.store(v, RLX); }

    void readParams(Params& p) {
        bypass = p.bypass.load(RLX);
        inG.target = dbToLin(p.inputGainDb.load(RLX));
        outG.target = p.mute.load(RLX) ? 0.0f : dbToLin(p.voiceDb.load(RLX));
        const float hz = p.hpfHz.load(RLX);
        if (hz != hpfCached) { hpf.setHighpass(sr, hz); hpfCached = hz; }
        gateOn = p.gateOn.load(RLX); gateThr = dbToLin(p.gateThreshDb.load(RLX));
        howlOn = p.howlOn.load(RLX); howlSens = p.howlSens.load(RLX);
        eqOn = p.eqOn.load(RLX);
        eq.set(p.eqLowDb, p.eqLowHz, p.eqMidDb, p.eqMidHz, p.eqMidQ, p.eqHighDb, p.eqHighHz, p.presence);
        compOn = p.compOn.load(RLX);
        comp.set(p.compThreshDb, p.compRatio, p.compAttackMs, p.compReleaseMs, p.compMakeupDb);
        deessOn = p.deessOn.load(RLX);
        deess.set(p.deessFreq, p.deessThreshDb, p.deessMaxDb);

        // 피치
        keyShift = std::clamp(p.keyShift.load(RLX), -12.0f, 12.0f);
        autotune = p.autotuneOn.load(RLX);
        atAmount = std::clamp(p.atAmount.load(RLX), 0.0f, 1.0f);
        const float spd = std::clamp(p.atSpeed.load(RLX), 0.0f, 1.0f);
        corrCoef = onePoleCoef(sr, 0.002f + spd * spd * 0.25f);
        if (p.scaleAuto.load(RLX) && songKeyValid.load(RLX)) {
            scale.root = ((songKeyRoot.load(RLX) + mrKeyShift.load(RLX)) % 12 + 12) % 12;
            scale.type = songKeyMinor.load(RLX) ? SCALE_MINOR : SCALE_MAJOR;
        } else {
            scale.root = p.scaleRoot.load(RLX); scale.type = p.scaleType.load(RLX);
        }
        const float win = std::clamp(p.shiftWindowMs.load(RLX), 12.0f, 50.0f);
        lead.setWindowMs(win); h1.setWindowMs(win * 1.25f); h2.setWindowMs(win * 1.25f);
        shiftLatencyMs.store(lead.latencyMs(), RLX);
        shiftMix.target = (!bypass && (std::fabs(keyShift) > 0.01f || autotune)) ? 1.0f : 0.0f;
        const bool harm = p.harmOn.load(RLX) && !bypass;
        h1G.target = (harm && p.harm1On.load(RLX)) ? dbToLin(p.harm1Db.load(RLX)) : 0.0f;
        h2G.target = (harm && p.harm2On.load(RLX)) ? dbToLin(p.harm2Db.load(RLX)) : 0.0f;
        harmIv[0] = p.harm1Interval.load(RLX); harmIv[1] = p.harm2Interval.load(RLX);

        modMode = bypass ? MOD_OFF : p.modMode.load(RLX);
        if (modMode != MOD_OFF) lastModMode = modMode;
        modMixS.target = modMode == MOD_OFF ? 0.0f : p.modMix.load(RLX);
        modDepth = p.modDepth.load(RLX); modRate = p.modRate.load(RLX);

        float et = p.echoTimeMs.load(RLX);
        if (p.echoSync.load(RLX)) et = 60000.0f / std::clamp(p.echoBpm.load(RLX), 40.0f, 240.0f) * echoDivBeats(p.echoDiv.load(RLX));
        echo.set(et, p.echoFeedback, p.echoTone, p.echoPingPong);
        echoMixS.target = (p.echoOn.load(RLX) && !bypass) ? p.echoMix.load(RLX) : 0.0f;
        reverb.set(p.reverbType, p.reverbDecay, p.reverbBright, p.reverbPreDelayMs);
        revMixS.target = (p.reverbOn.load(RLX) && !bypass) ? p.reverbMix.load(RLX) : 0.0f;
    }

    // 4ms마다: 음정 → 오토튠 보정량, 화음 비율
    void onPitch() {
        const bool voiced = pd.f0 > 0 && pd.conf > 0.6f;
        PitchFrame fr; fr.levelDb = pd.levelDb; fr.sample = sampleCount;
        if (voiced) {
            unvoiced = 0;
            const float mIn = midiFromHz(pd.f0);
            const float mOut = mIn + keyShift;
            if (autotune) {
                if (atNote < 0 || std::fabs(mOut - atNote) > 0.65f) atNote = (float)scale.nearest(mOut);
                corrTarget = std::clamp((atNote - mOut) * atAmount, -2.0f, 2.0f);
            } else { corrTarget = 0; atNote = -1; }
            const float base = mOut + corrTarget;
            const int baseNote = scale.nearest(base);
            for (int v = 0; v < 2; ++v) {
                float semis = keyShift + corrTarget;
                switch (harmIv[v]) {
                    case 0: semis += scale.stepFrom(baseNote, 2) - baseNote; break;
                    case 1: semis += scale.stepFrom(baseNote, 4) - baseNote; break;
                    case 2: semis += scale.stepFrom(baseNote, -2) - baseNote; break;
                    case 3: semis += scale.stepFrom(baseNote, -5) - baseNote; break;
                    case 4: semis += 12; break;
                    case 5: semis -= 12; break;
                    case 6: semis += 4; break;
                    case 7: semis += 7; break;
                    default: semis -= 5; break;
                }
                (v == 0 ? h1S : h2S).target = semisToRatio(std::clamp(semis, -24.0f, 24.0f));
            }
            fr.inMidi = mOut; fr.outMidi = base;
            meters.lastMidi.store(mOut, RLX);
        } else {
            if (++unvoiced * pd.hopSeconds() > 0.15f) { corrTarget = 0; atNote = -1; }
            meters.lastMidi.store(0, RLX);
        }
        pitchQ.push(&fr, 1);
    }

    float sr = 48000;
    bool bypass = false, gateOn = true, howlOn = false, eqOn = true, compOn = true, deessOn = true, autotune = false;
    float gateThr = 0.003f, howlSens = 0.5f, hpfCached = -1, keyShift = 0, atAmount = 1, corrCoef = 0.01f;
    float corrS = 0, corrTarget = 0, atNote = -1, modDepth = 0.5f, modRate = 0.4f;
    int modMode = 0, lastModMode = MOD_DOUBLER, harmIv[2] = {0, 1}, unvoiced = 0, ratioCount = 0;
    float leadRatio = 1;
    uint64_t sampleCount = 0;
    Scale scale;
    Smooth inG, outG, echoMixS, revMixS, modMixS, h1G, h2G, shiftMix, h1S, h2S;
    Biquad hpf;
    NoiseGate gate; Compressor comp; DeEsser deess; VocalEQ eq;
    PitchDetector pd;
    GrainShifter lead, h1, h2;
    Modulation mod; Echo echo; Reverb reverb;
};

}  // namespace kara
