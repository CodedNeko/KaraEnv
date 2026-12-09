// params.h — 모든 조절값 (UI 스레드가 쓰고 오디오 스레드가 읽음, 전부 atomic)
#pragma once
#include "dsp/core.h"
#include "i18n.h"
#include <functional>
#include <string>

namespace kara {

struct Params {
    // 입력
    AF inputGainDb{0}, hpfHz{90};
    AB gateOn{true}; AF gateThreshDb{-50};
    // EQ
    AB eqOn{true};
    AF eqLowDb{0}, eqLowHz{150}, eqMidDb{0}, eqMidHz{1200}, eqMidQ{1.0f}, eqHighDb{1.5f}, eqHighHz{9000}, presence{0.35f};
    // 컴프레서
    AB compOn{true};
    AF compThreshDb{-22}, compRatio{3.0f}, compAttackMs{6}, compReleaseMs{140}, compMakeupDb{4};
    // 디에서
    AB deessOn{true}; AF deessFreq{6500}, deessThreshDb{-32}, deessMaxDb{9};
    // 하울링 억제
    AB howlOn{false}; AF howlSens{0.5f};
    // 피치
    AF keyShift{0};                 // 내 목소리 키 (반음, -12..12)
    AB autotuneOn{false}; AF atSpeed{0.35f}, atAmount{1.0f};
    AB scaleAuto{true}; AI scaleRoot{0}, scaleType{0};
    AB harmOn{false};
    AI harm1Interval{0}, harm2Interval{1}; AB harm1On{true}, harm2On{false};
    AF harm1Db{-6}, harm2Db{-8};
    AF shiftWindowMs{24};
    // 더블러/코러스
    AI modMode{0}; AF modMix{0.35f}, modDepth{0.5f}, modRate{0.4f};
    // 에코
    AB echoOn{true}; AF echoMix{0.22f}, echoTimeMs{260}, echoFeedback{0.33f}, echoTone{0.5f};
    AB echoPingPong{true}, echoSync{false}; AF echoBpm{120}; AI echoDiv{4};
    // 리버브
    AB reverbOn{true}; AI reverbType{2}; AF reverbMix{0.28f}, reverbDecay{1.0f}, reverbBright{0.5f}, reverbPreDelayMs{20};
    // 출력
    AF voiceDb{0};                  // 내 목소리 최종 볼륨
    AF mrDb{-6};                    // 반주 볼륨
    AB bypass{false}, mute{false};
    // 두 번째 출력
    AB out2On{false}; AI out2Source{0}; AF out2Db{0};
    // 녹음
    AF recSyncMs{-1};               // -1: 자동(측정된 지연으로 보정)

    // 직렬화 (프리셋/설정 파일). scope: 1=보컬 프리셋에 포함, 2=앱 설정
    template <class F> void forEach(F&& f) {
        f("inputGainDb", inputGainDb, 1); f("hpfHz", hpfHz, 1); f("gateOn", gateOn, 1); f("gateThreshDb", gateThreshDb, 1);
        f("eqOn", eqOn, 1); f("eqLowDb", eqLowDb, 1); f("eqLowHz", eqLowHz, 1); f("eqMidDb", eqMidDb, 1); f("eqMidHz", eqMidHz, 1);
        f("eqMidQ", eqMidQ, 1); f("eqHighDb", eqHighDb, 1); f("eqHighHz", eqHighHz, 1); f("presence", presence, 1);
        f("compOn", compOn, 1); f("compThreshDb", compThreshDb, 1); f("compRatio", compRatio, 1); f("compAttackMs", compAttackMs, 1);
        f("compReleaseMs", compReleaseMs, 1); f("compMakeupDb", compMakeupDb, 1);
        f("deessOn", deessOn, 1); f("deessFreq", deessFreq, 1); f("deessThreshDb", deessThreshDb, 1); f("deessMaxDb", deessMaxDb, 1);
        f("howlOn", howlOn, 2); f("howlSens", howlSens, 2);
        f("keyShift", keyShift, 1); f("autotuneOn", autotuneOn, 1); f("atSpeed", atSpeed, 1); f("atAmount", atAmount, 1);
        f("scaleAuto", scaleAuto, 1); f("scaleRoot", scaleRoot, 1); f("scaleType", scaleType, 1);
        f("harmOn", harmOn, 1); f("harm1Interval", harm1Interval, 1); f("harm2Interval", harm2Interval, 1);
        f("harm1On", harm1On, 1); f("harm2On", harm2On, 1); f("harm1Db", harm1Db, 1); f("harm2Db", harm2Db, 1);
        f("shiftWindowMs", shiftWindowMs, 1);
        f("modMode", modMode, 1); f("modMix", modMix, 1); f("modDepth", modDepth, 1); f("modRate", modRate, 1);
        f("echoOn", echoOn, 1); f("echoMix", echoMix, 1); f("echoTimeMs", echoTimeMs, 1); f("echoFeedback", echoFeedback, 1);
        f("echoTone", echoTone, 1); f("echoPingPong", echoPingPong, 1); f("echoSync", echoSync, 1); f("echoDiv", echoDiv, 1);
        f("echoBpm", echoBpm, 2);
        f("reverbOn", reverbOn, 1); f("reverbType", reverbType, 1); f("reverbMix", reverbMix, 1); f("reverbDecay", reverbDecay, 1);
        f("reverbBright", reverbBright, 1); f("reverbPreDelayMs", reverbPreDelayMs, 1);
        f("voiceDb", voiceDb, 1); f("mrDb", mrDb, 2);
        f("out2On", out2On, 2); f("out2Source", out2Source, 2); f("out2Db", out2Db, 2); f("recSyncMs", recSyncMs, 2);
    }
};

// 화음 음정 선택지
inline int harmIntervalCount() { return 9; }
inline const char* harmIntervalName(int i) {
    static const char* n[] = {"3도 위 (스케일)", "5도 위 (스케일)", "3도 아래 (스케일)", "6도 아래 (스케일)",
                              "옥타브 위", "옥타브 아래", "장3도 위 (+4)", "완전5도 위 (+7)", "완전4도 아래 (-5)"};
    return tr(n[std::clamp(i, 0, 8)]);   // 화면 언어로
}

}  // namespace kara
