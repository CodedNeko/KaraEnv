#include "../src/karaoke.h"
#include "../src/beat_score.h"
#include <chrono>
#include <cstdio>
#include <random>
using namespace kara;

static float pitchOf(const float* stereo, size_t frames, float sr) {
    PitchDetector pd; pd.prepare(sr); double a = 0; int n = 0;
    for (size_t i = 0; i < frames; ++i) if (pd.feed(stereo[2 * i]) && pd.f0 > 0) { a += midiFromHz(pd.f0); ++n; }
    return n ? (float)(a / n) : 0;
}
static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

int main() {
    int fails = 0;
    auto check = [&](bool ok, const char* w) { printf("  %s %s\n", ok ? "OK  " : "FAIL", w); if (!ok) ++fails; };
    const uint32_t sr = 48000;

    // 합성 곡: A단조 화음 진행 + 128BPM 킥, 3분
    auto song = std::make_shared<SongAudio>(); song->sr = sr;
    const double bpm = 128, dur = 180;
    song->frames = (uint64_t)(dur * sr); song->pcm.assign(song->frames * 2, 0);
    const int chords[4][3] = {{57, 60, 64}, {53, 57, 60}, {48, 52, 55}, {55, 59, 62}};  // Am F C G
    std::mt19937 rng(1); std::uniform_real_distribution<float> u(-1, 1);
    for (uint64_t i = 0; i < song->frames; ++i) {
        const double t = (double)i / sr, beat = t * bpm / 60.0;
        const int ch = ((int)(beat / 4)) % 4;
        float s = 0;
        for (int k = 0; k < 3; ++k) s += 0.08f * std::sin(kTwoPi * hzFromMidi((float)chords[ch][k]) * t);
        s += 0.06f * std::sin(kTwoPi * hzFromMidi((float)chords[ch][0] - 12) * t);
        const double bf = beat - std::floor(beat);
        if (bf < 0.08) s += 0.5f * std::sin(kTwoPi * 55 * bf * 60 / bpm) * (float)std::exp(-bf * 60);
        if (std::fmod(beat, 2.0) > 1.0 && bf < 0.05) s += 0.2f * u(rng) * (float)std::exp(-bf * 80);
        song->pcm[2 * i] = song->pcm[2 * i + 1] = s;
    }
    // 1. 분석
    double t0 = now();
    SongAnalysis an = analyzeSong(*song);
    printf("[분석 %.1fs] BPM %.1f (정답 128), 키 %s %s (정답 A minor 또는 C major 근처)\n", now() - t0, an.bpm, noteName(an.keyRoot), an.minor ? "minor" : "major");
    check(std::fabs(an.bpm - 128) < 1.5, "BPM 검출");
    check((an.keyRoot == 9 && an.minor) || (an.keyRoot == 0 && !an.minor), "조성 검출 (Am / C 관계조)");

    // 2. 키/템포 변경: 순수 440Hz 사인 30초로 정확도 측정
    auto sine = std::make_shared<SongAudio>(); sine->sr = sr; sine->frames = 30 * sr; sine->pcm.resize(sine->frames * 2);
    for (uint64_t i = 0; i < sine->frames; ++i) sine->pcm[2 * i] = sine->pcm[2 * i + 1] = 0.3f * std::sin(kTwoPi * 440.0 * i / sr);
    {
        t0 = now();
        StretchJob job(sine, 3, 0.8, 10 * sr);  // +3반음, 80% 속도, 10초 지점부터
        while (!job.finished()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        const double el = now() - t0;
        Track* tr = job.takeTrack();
        printf("[키/템포] +3반음 80%%: 길이 %.2fs (정답 %.2fs), 처리 %.2fs (실시간 대비 %.0f배 빠름)\n",
               tr->frames / (double)sr, 30 / 0.8, el, 30 / 0.8 / el);
        check(std::llabs((long long)tr->frames - (long long)(30 * sr / 0.8)) < 2, "템포에 맞는 길이");
        const float m = pitchOf(tr->data + sr * 2 * 2, sr * 8, sr);
        printf("    음정 MIDI %.2f (정답 %.2f)\n", m, 69.0f + 3);
        check(std::fabs(m - 72.0f) < 0.1f, "키 +3 정확");
        // 블록 경계 이음새: 연속성 (진폭 급변 없는지)
        float maxJump = 0;
        for (uint64_t i = sr; i + 1 < tr->frames - sr; ++i) maxJump = std::max(maxJump, std::fabs(tr->data[2 * (i + 1)] - tr->data[2 * i]));
        const float expJump = 0.3f * kTwoPi * 523.25f / sr;
        printf("    최대 샘플 간 변화 %.4f (사인 이론값 %.4f)\n", maxJump, expJump);
        check(maxJump < expJump * 1.6f, "블록 경계 끊김 없음");
        delete tr;
    }
    {   // 3분 곡 전체 처리 속도
        t0 = now(); StretchJob job(song, -2, 1.0, 0);
        while (job.progress() < 0.1f) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        const double first = now() - t0;
        while (!job.finished()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        printf("[키 변경 3분 곡] 첫 10%% %.2fs, 전체 %.1fs (실시간 대비 %.0f배)\n", first, now() - t0, dur / (now() - t0));
        check(now() - t0 < dur / 3, "실시간보다 충분히 빠름");
    }
    // 3. 리샘플러: 44.1k 1kHz → 48k
    {
        std::vector<float> in(44100 * 2 * 2);
        for (int i = 0; i < 44100 * 2; ++i) in[2 * i] = in[2 * i + 1] = 0.5f * std::sin(kTwoPi * 1000.0 * i / 44100);
        auto out = resampleStereo(in.data(), 44100 * 2, 44100, 48000);
        double err = 0; size_t n = 0;
        for (size_t i = 2000; i < out.size() / 2 - 2000; ++i) { const double e = out[2 * i] - 0.5 * std::sin(kTwoPi * 1000.0 * i / 48000); err += e * e; ++n; }
        printf("[리샘플] 44.1k→48k 1kHz 오차 %.1f dB\n", 10 * std::log10(err / n / 0.125));
        check(10 * std::log10(err / n / 0.125) < -80, "오차 -80dB 미만");
    }
    // 4. 두 번째 출력: 서로 다른 클럭(48000 vs 48020)으로 60초 — 언더런 없이 유지
    {
        Out2Bridge br; br.prepare(48000, 48020); br.enabled = true;
        std::vector<float> blk(2 * 128), o(2 * 441);
        double tIn = 0, tOut = 0; const double inBlk = 128.0 / 48000, outBlk = 441.0 / 48020;
        float ph = 0;
        uint32_t primedUnder = 0; bool started = false;
        while (tIn < 60) {
            if (tIn <= tOut) { for (int i = 0; i < 128; ++i) { blk[2 * i] = blk[2 * i + 1] = std::sin(ph); ph += kTwoPi * 300 / 48000; } br.push(blk.data(), 128); tIn += inBlk; }
            else { br.pull(o.data(), 441); tOut += outBlk; if (br.fillMs() > 30) started = true; if (started && tOut > 5) primedUnder = br.underruns; }
        }
        printf("[두 번째 출력] 60초, 버퍼 %.1fms 유지, 언더런 %u회\n", br.fillMs(), primedUnder);
        check(primedUnder == 0 && br.fillMs() > 20 && br.fillMs() < 80, "클럭 차이 보정");
    }
    // 5. 녹음
    {
        Recorder rec; rec.prepare(sr);
        rec.start("/tmp/rec_mix.wav", "/tmp/rec_vocal.wav", 480);
        std::vector<float> mr(2 * 128, 0.1f), vo(2 * 128, 0.2f);
        for (int b = 0; b < 375 * 2; ++b) { rec.push(mr.data(), vo.data(), 128); std::this_thread::sleep_for(std::chrono::microseconds(200)); }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        rec.stop();
        FILE* f = fopen("/tmp/rec_mix.wav", "rb"); fseek(f, 0, SEEK_END); long sz = ftell(f); fclose(f);
        printf("[녹음] %.2f초, mix.wav %ld bytes\n", rec.seconds(), sz);
        check(std::fabs(rec.seconds() - 2.0) < 0.01 && sz == 44 + (long)(rec.seconds() * sr * 8), "WAV 기록");
    }
    // 6. 점수 (박자 채점은 test_beat_score.cpp — 여기선 싱크 가사가 없을 때의 음정 채점)
    {
        BeatScorer good, bad; good.reset(); bad.reset();
        std::mt19937 r2(5); std::normal_distribution<float> nz(0, 1);
        for (int i = 0; i < 250 * 60; ++i) {
            const double t = i * 0.004; const bool sing = std::fmod(t, 4.0) < 2.5;
            static const int sn[4] = {60, 62, 64, 65}; const float note = (float)sn[(i / 200) % 4];
            const float mg = sing ? note + 0.05f * nz(r2) : 0, mb = sing ? note + 0.45f + 0.2f * nz(r2) : 0;
            good.add(nullptr, t, mg, mg > 0, 0.004); bad.add(nullptr, t, mb, mb > 0, 0.004);
        }
        const float gs = good.liveScore(SCORE_STRICT), bs = bad.liveScore(SCORE_STRICT);
        printf("[점수] 정확히 부름 %.1f점 (음정 %.2f) / 음이탈 %.1f점\n", gs, good.pitch(), bs);
        check(gs >= 90 && bs < 60, "점수 구분 (싱크 가사 없음: 음정만)");
    }
    printf(fails ? "\n실패 %d건\n" : "\n모두 통과\n", fails);
    return fails;
}
