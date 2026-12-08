#include "../src/voice_engine.h"
#include <chrono>
#include <cstdio>
#include <random>
#include <xmmintrin.h>
using namespace kara;

static float detectPitch(const std::vector<float>& sig, float sr, size_t from, size_t to) {
    PitchDetector pd; pd.prepare(sr);
    double acc = 0; int n = 0;
    for (size_t i = from; i < to; ++i) if (pd.feed(sig[i]) && pd.f0 > 0 && i > from + sr * 0.05) { acc += midiFromHz(pd.f0); ++n; }
    return n ? (float)(acc / n) : 0;
}
static std::vector<float> saw(float hz, float sr, size_t n, float amp = 0.3f) {
    std::vector<float> v(n); float ph = 0;
    for (size_t i = 0; i < n; ++i) { float s = 0; for (int h = 1; h <= 12; ++h) s += std::sin(ph * h) / h; v[i] = amp * 0.6f * s; ph += kTwoPi * hz / sr; if (ph > kTwoPi * 1000) ph -= kTwoPi * 1000; }
    return v;
}
static void runEngine(VoiceEngine& e, Params& p, const std::vector<float>& in, std::vector<float>& out) {
    out.assign(in.size() * 2, 0);
    for (size_t off = 0; off < in.size(); off += 128) { uint32_t n = (uint32_t)std::min<size_t>(128, in.size() - off); e.process(in.data() + off, out.data() + 2 * off, n, p); }
}

int main() {
    _mm_setcsr(_mm_getcsr() | 0x8040);  // 앱 콜백과 동일하게 FTZ/DAZ
    const float sr = 48000; int fails = 0;
    auto check = [&](bool ok, const char* what) { printf("  %s %s\n", ok ? "OK  " : "FAIL", what); if (!ok) ++fails; };

    // 1. 드라이 경로 지연 0
    {
        Params p; p.gateOn = false; p.compOn = false; p.deessOn = false; p.eqOn = false; p.echoOn = false; p.reverbOn = false;
        VoiceEngine e; e.prepare(sr, p);
        std::vector<float> in(4800, 0.0f), out; in[0] = 0.5f; runEngine(e, p, in, out);
        int pk = 0; for (int i = 0; i < 4800; ++i) if (std::fabs(out[2 * i]) > std::fabs(out[2 * pk])) pk = i;
        printf("[지연] 임펄스 → 출력 피크 %d 샘플\n", pk); check(pk == 0, "원음 경로 지연 0샘플");
        Params q; VoiceEngine e2; q.gateOn = false; e2.prepare(sr, q); runEngine(e2, q, in, out);
        pk = 0; for (int i = 0; i < 4800; ++i) if (std::fabs(out[2 * i]) > std::fabs(out[2 * pk])) pk = i;
        check(pk == 0, "EQ/컴프/디에서/에코/리버브 기본값 켠 상태에서도 피크 0샘플");
    }
    // 2. 음정 검출
    {
        printf("[음정 검출]\n");
        for (float hz : {98.0f, 220.0f, 440.0f, 659.3f}) {
            auto s = saw(hz, sr, 24000); float m = detectPitch(s, sr, 0, s.size());
            printf("    %.1fHz → MIDI %.2f (정답 %.2f)\n", hz, m, midiFromHz(hz));
            check(std::fabs(m - midiFromHz(hz)) < 0.15f, "오차 15센트 이내");
        }
    }
    // 3. 키 변경 정확도
    {
        printf("[키 변경]\n");
        for (float k : {-5.0f, 3.0f, 7.0f}) {
            Params p; p.gateOn = false; p.echoOn = false; p.reverbOn = false; p.compOn = false; p.keyShift = k;
            VoiceEngine e; e.prepare(sr, p);
            auto s = saw(220, sr, 48000); std::vector<float> out; runEngine(e, p, s, out);
            std::vector<float> L(s.size()); for (size_t i = 0; i < s.size(); ++i) L[i] = out[2 * i];
            float m = detectPitch(L, sr, 12000, 48000);
            printf("    %+0.f반음 → MIDI %.2f (정답 %.2f)\n", k, m, midiFromHz(220) + k);
            check(std::fabs(m - (midiFromHz(220) + k)) < 0.2f, "오차 20센트 이내");
        }
    }
    // 4. 오토튠: C장조에서 C#4(277Hz)보다 살짝 높은 음 → 가까운 스케일음 D4로 보정되는지 (C# 은 스케일 밖)
    {
        Params p; p.gateOn = false; p.echoOn = false; p.reverbOn = false; p.compOn = false;
        p.autotuneOn = true; p.atSpeed = 0.0f; p.scaleAuto = false; p.scaleRoot = 0; p.scaleType = SCALE_MAJOR;
        VoiceEngine e; e.prepare(sr, p);
        const float hz = hzFromMidi(61.7f);  // C#4 +70센트 → D4(62)가 가장 가까움
        auto s = saw(hz, sr, 48000); std::vector<float> out; runEngine(e, p, s, out);
        std::vector<float> L(s.size()); for (size_t i = 0; i < s.size(); ++i) L[i] = out[2 * i];
        float m = detectPitch(L, sr, 14400, 48000);
        printf("[오토튠] 입력 MIDI 61.70 → 출력 %.2f (목표 62.00)\n", m);
        check(std::fabs(m - 62.0f) < 0.15f, "스케일음으로 보정");
    }
    // 5. 화음: 3도 위(스케일) — A4(69) 입력, C장조 → C5(72)
    {
        Params p; p.gateOn = false; p.echoOn = false; p.reverbOn = false; p.compOn = false; p.scaleAuto = false;
        p.harmOn = true; p.harm1On = true; p.harm2On = false; p.harm1Interval = 0; p.harm1Db = 0;
        VoiceEngine e; e.prepare(sr, p);
        auto s = saw(440, sr, 48000); std::vector<float> out; runEngine(e, p, s, out);
        // 화음만 남기기: L - R 차이에 화음 성분이 남음 (리드는 양쪽 동일)
        std::vector<float> d(s.size()); for (size_t i = 0; i < s.size(); ++i) d[i] = out[2 * i] - out[2 * i + 1];
        float m = detectPitch(d, sr, 14400, 48000);
        printf("[화음] A4 입력, C장조 3도 위 → %.2f (목표 72.00)\n", m);
        check(std::fabs(m - 72.0f) < 0.25f, "스케일 3도 위 화음");
    }
    // 6. 하울링: 순수 사인(피드백 모사)은 잡고, 배음 많은 목소리 모사는 무시
    {
        HowlSuppressor h; h.prepare(sr);
        std::mt19937 rng(3); std::normal_distribution<float> nz(0, 0.01f);
        for (int i = 0; i < (int)(sr * 1.5f); ++i) h.analyze(0.3f * std::sin(kTwoPi * 2513.0f * i / sr) + nz(rng), 0.5f);
        int found = 0; float f = 0; for (auto& n : h.info) if (n.freq > 0) { ++found; f = n.freq; }
        printf("[하울링] 2513Hz 사인 → 노치 %d개 (%.0fHz)\n", found, f);
        check(found == 1 && std::fabs(f - 2513) < 15, "피드백 주파수에 노치");
        HowlSuppressor h2; h2.prepare(sr); auto v = saw(330, sr, (size_t)(sr * 2));
        for (size_t i = 0; i < v.size(); ++i) h2.analyze(v[i] + nz(rng), 0.5f);
        found = 0; for (auto& n : h2.info) if (n.freq > 0) ++found;
        check(found == 0, "배음 있는 지속음(노래)은 무시");
    }
    // 7. 리버브 타입별 레벨/안정성
    {
        printf("[리버브] 노이즈 입력 대비 wet 레벨, 3초 후 꼬리\n");
        std::mt19937 rng(1); std::uniform_real_distribution<float> u(-1, 1);
        for (int t = 0; t < RV_COUNT; ++t) {
            Reverb r; r.prepare(sr); r.set(t, 1.0f, 0.5f, 20);
            double ei = 0, eo = 0, tail = 0; bool bad = false;
            for (int i = 0; i < (int)(sr * 6); ++i) {
                float x = i < sr * 2 ? u(rng) * 0.3f : 0.0f, L, R; r.process(x, L, R);
                if (!std::isfinite(L)) bad = true;
                if (i > sr && i < sr * 2) { ei += x * x; eo += L * L; }
                if (i > sr * 5) tail += L * L;
            }
            printf("    %-10s wet/dry %+5.1f dB, 3초 뒤 %6.1f dB\n", reverbTypeName(t), 10 * std::log10(eo / ei), 10 * std::log10(tail / ei + 1e-30));
            check(!bad && eo / ei > 0.05 && eo / ei < 4, "레벨 범위 / NaN 없음");
        }
    }
    // 8. 최악 설정 안정성 + CPU
    {
        Params p; p.echoFeedback = 0.92f; p.echoMix = 1; p.reverbMix = 1; p.reverbDecay = 3; p.reverbType = RV_CATHEDRAL;
        p.inputGainDb = 18; p.harmOn = true; p.harm2On = true; p.autotuneOn = true; p.keyShift = 4; p.modMode = MOD_CHORUS; p.modMix = 1; p.howlOn = true;
        VoiceEngine e; e.prepare(sr, p);
        std::mt19937 rng(2); std::uniform_real_distribution<float> u(-1, 1);
        std::vector<float> in((size_t)(sr * 8)); auto s = saw(196, sr, in.size());
        for (size_t i = 0; i < in.size(); ++i) in[i] = i < sr * 3 ? s[i] + u(rng) * 0.05f : 0.0f;
        std::vector<float> out; bool bad = false; float mx = 0;
        auto t0 = std::chrono::steady_clock::now();
        runEngine(e, p, in, out);
        double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        for (float v : out) { if (!std::isfinite(v)) bad = true; mx = std::max(mx, std::fabs(v)); }
        double tail = 0; for (size_t i = out.size() - 96000; i < out.size(); ++i) tail += out[i] * out[i];
        printf("[최악 설정] 최대 %.2f, 마지막 1초 RMS %.1f dB, 전체 기능 켠 CPU %.2f%% (128프레임 블록당 %.0f us)\n",
               mx, 10 * std::log10(tail / 48000 + 1e-30), sec / 8 * 100, sec / (in.size() / 128.0) * 1e6);
        check(!bad, "NaN/Inf 없음");
        check(sec / 8 < 0.15, "CPU 15% 미만 (단일 코어)");
    }
    printf(fails ? "\n실패 %d건\n" : "\n모두 통과\n", fails);
    return fails;
}
