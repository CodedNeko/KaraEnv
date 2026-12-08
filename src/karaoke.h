// karaoke.h — 노래방 엔진 (플랫폼 독립)
//  * SongAudio / Track / Player : MR 재생 (오디오 스레드 안전)
//  * StretchJob : MR 키/템포 변경 (Signalsmith Stretch, 현재 위치부터 먼저 처리 → 즉시 반영)
//  * analyzeSong : BPM, 조성(키) 자동 분석
//  * resampleStereo : 고품질 폴리페이즈 sinc 리샘플러
//  * Recorder : 녹음 (믹스 + 보컬 분리 WAV, 지연 보정)
//  * Out2Bridge : 두 번째 출력 장치로 보내는 클럭 보정 브리지
//  * Scorer : 음정 점수
#pragma once
#include "dsp/core.h"
#include "dsp/pitch.h"
#include "voice_engine.h"

#include <cstdio>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "signalsmith-stretch.h"

namespace kara {

// ================================================================ 오디오 데이터
struct SongAudio {
    std::vector<float> pcm;  // 스테레오 인터리브, 장치 샘플레이트
    uint64_t frames = 0;
    uint32_t sr = 48000;
};

struct Track {
    std::shared_ptr<const SongAudio> src;  // 원본 (키/템포 0이면 그대로 재생)
    std::vector<float> owned;              // 처리된 오디오
    const float* data = nullptr;
    uint64_t frames = 0;
    double tempo = 1.0;                    // 원본 시간 = 재생 위치 × tempo
    int semis = 0;
    uint32_t blockFrames = 0;              // 0 → 전부 준비됨
    std::unique_ptr<std::atomic<uint8_t>[]> ready;
    uint32_t nBlocks = 0;

    static Track* fromSource(std::shared_ptr<const SongAudio> s) {
        Track* t = new Track(); t->src = s; t->data = s->pcm.data(); t->frames = s->frames; return t;
    }
    bool isReady(uint64_t f) const {
        if (!blockFrames) return true;
        const uint64_t b = f / blockFrames;
        return b < nBlocks && ready[b].load(std::memory_order_acquire);
    }
};

class Player {
public:
    std::atomic<Track*> track{nullptr};
    std::atomic<uint64_t> pos{0};
    AB playing{false}, ended{false}, starved{false};

    // 오디오 스레드: MR 스테레오를 out에 씀
    void render(float* out, uint32_t n, float gainTarget) {
        std::fill(out, out + 2 * n, 0.0f);
        Track* t = track.load(std::memory_order_acquire);
        const bool play = playing.load(RLX);
        const float target = (t && play) ? gainTarget : 0.0f;
        if (!t) { gain = 0; return; }
        const uint64_t p0 = pos.load(RLX);
        uint64_t p = p0;
        const float step = (target - gain) / (float)n;
        bool st = false;
        uint32_t i = 0;
        for (; i < n; ++i) {
            gain += step;
            if (p >= t->frames) break;
            if (!t->isReady(p)) { st = true; break; }
            out[2 * i] = t->data[2 * p] * gain; out[2 * i + 1] = t->data[2 * p + 1] * gain;
            if (play) ++p;
        }
        if (i < n) gain = target;
        starved.store(st, RLX);
        if (play) {
            uint64_t expected = p0;
            pos.compare_exchange_strong(expected, p);  // UI가 그 사이 탐색했다면 덮어쓰지 않음
            if (p >= t->frames) { playing = false; ended = true; }
        }
    }
    double originalSeconds(uint32_t sr) const {
        Track* t = track.load(); if (!t) return 0;
        return pos.load() * t->tempo / sr;
    }
private:
    float gain = 0;
};

// ================================================================ 리샘플러 (폴리페이즈 windowed-sinc, 오프라인)
inline std::vector<float> resampleStereo(const float* in, uint64_t inFrames, uint32_t inRate, uint32_t outRate,
                                         std::atomic<bool>* cancel = nullptr) {
    if (inRate == outRate || inFrames == 0) return std::vector<float>(in, in + inFrames * 2);
    const double ratio = (double)outRate / inRate;
    const uint64_t outFrames = (uint64_t)std::floor(inFrames * ratio);
    std::vector<float> out(outFrames * 2);
    const int taps = 32, phases = 512;
    const double cutoff = std::min(1.0, ratio) * 0.94;
    std::vector<float> table((size_t)(phases + 1) * (2 * taps));
    for (int ph = 0; ph <= phases; ++ph) {
        const double frac = (double)ph / phases;
        for (int k = 0; k < 2 * taps; ++k) {
            const double x = (k - taps + 1) - frac;
            const double sinc = std::fabs(x) < 1e-9 ? 1.0 : std::sin(3.14159265358979323846 * x * cutoff) / (3.14159265358979323846 * x * cutoff);
            const double w = x / taps; const double bw = std::fabs(w) >= 1 ? 0 : 0.42 + 0.5 * std::cos(3.14159265358979323846 * w) + 0.08 * std::cos(2 * 3.14159265358979323846 * w);
            table[(size_t)ph * 2 * taps + k] = (float)(sinc * bw * cutoff);
        }
    }
    for (uint64_t o = 0; o < outFrames; ++o) {
        if (cancel && (o & 0xFFFF) == 0 && cancel->load()) break;
        const double pos = o / ratio;
        const int64_t base = (int64_t)std::floor(pos);
        const double fr = (pos - base) * phases;
        const int ph = (int)fr; const float pf = (float)(fr - ph);
        const float* t0 = &table[(size_t)ph * 2 * taps];
        const float* t1 = t0 + 2 * taps;
        float aL = 0, aR = 0;
        for (int k = 0; k < 2 * taps; ++k) {
            const int64_t idx = base + k - taps + 1;
            if (idx < 0 || idx >= (int64_t)inFrames) continue;
            const float c = t0[k] + (t1[k] - t0[k]) * pf;
            aL += in[2 * idx] * c; aR += in[2 * idx + 1] * c;
        }
        out[2 * o] = aL; out[2 * o + 1] = aR;
    }
    return out;
}

// ================================================================ BPM / 조성 분석
struct SongAnalysis { float bpm = 0; int keyRoot = 0; bool minor = false; bool valid = false; };

inline SongAnalysis analyzeSong(const SongAudio& s) {
    SongAnalysis r;
    const int N = 4096, hop = 1024;
    if (s.frames < (uint64_t)N * 8) return r;
    FFT fft; fft.prepare(N);
    std::vector<float> win(N); for (int i = 0; i < N; ++i) win[i] = 0.5f - 0.5f * std::cos(kTwoPi * i / N);
    std::vector<std::complex<float>> X(N);
    std::vector<float> prevLog(N / 2, 0.0f), flux, mags(N / 2, 0.0f);
    double chroma[12] = {};
    const float binHz = (float)s.sr / N;
    std::vector<int> pcOf(N / 2, -1); std::vector<float> wOf(N / 2, 0);
    for (int k = 1; k < N / 2; ++k) {
        const float f = k * binHz;
        if (f < 140 || f > 2500) continue;  // 저음은 bin 해상도가 반음보다 거칠어 제외
        const float m = midiFromHz(f), d = m - std::round(m);
        pcOf[k] = (((int)std::lround(m)) % 12 + 12) % 12; wOf[k] = std::max(0.0f, 1.0f - std::fabs(d) * 2.0f);
    }
    const uint64_t frames = (s.frames - N) / hop;
    for (uint64_t f = 0; f < frames; ++f) {
        const float* p = &s.pcm[f * hop * 2];
        for (int i = 0; i < N; ++i) X[i] = std::complex<float>((p[2 * i] + p[2 * i + 1]) * 0.5f * win[i], 0);
        fft.forward(X.data());
        float fl = 0;
        for (int k = 1; k < N / 2; ++k) {
            const float mag = std::abs(X[k]);
            mags[k] = mag;
            const float lg = std::log1p(100.0f * mag);
            const float d = lg - prevLog[k]; if (d > 0 && k * binHz < 8000) fl += d;
            prevLog[k] = lg;
        }
        // 크로마: 주변보다 뚜렷한 '음' 피크만 (드럼/잡음 제외)
        for (int k = 12; k < N / 2 - 12; ++k) {
            if (pcOf[k] < 0 || mags[k] <= mags[k - 1] || mags[k] < mags[k + 1]) continue;
            float avg = 0; for (int j = k - 10; j <= k + 10; ++j) avg += mags[j]; avg /= 21;
            if (mags[k] > avg * 2.5f) chroma[pcOf[k]] += std::sqrt(mags[k]) * wOf[k];
        }
        flux.push_back(fl);
    }
    // BPM: 온셋 세기 자기상관
    const float fps = (float)s.sr / hop;
    std::vector<float> on(flux.size());
    for (size_t i = 0; i < flux.size(); ++i) {  // 국소 평균 제거
        float m = 0; int c = 0;
        for (int j = -8; j <= 8; ++j) if ((int)i + j >= 0 && i + j < flux.size()) { m += flux[i + j]; ++c; }
        on[i] = std::max(0.0f, flux[i] - m / c);
    }
    double bestScore = -1; float bestBpm = 120;
    for (float bpm = 70; bpm <= 180; bpm += 0.25f) {
        const float lag = fps * 60.0f / bpm;
        double sc = 0;
        for (int mult : {1, 2, 4}) {
            const float L = lag * mult; const int li = (int)L; const float lf = L - li;
            double a = 0;
            for (size_t i = 0; i + li + 1 < on.size(); ++i) a += on[i] * (on[i + li] * (1 - lf) + on[i + li + 1] * lf);
            sc += a / mult;
        }
        const double prior = std::exp(-0.5 * std::pow(std::log2(bpm / 115.0) / 0.6, 2));  // 115BPM 근처 선호
        sc *= prior;
        if (sc > bestScore) { bestScore = sc; bestBpm = bpm; }
    }
    r.bpm = bestBpm;
    // 조성: Krumhansl-Kessler 프로파일 상관
    static const double maj[12] = {6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88};
    static const double mnr[12] = {6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17};
    auto corr = [&](const double* prof, int root) {
        double mx = 0, my = 0; for (int i = 0; i < 12; ++i) { mx += chroma[(i + root) % 12]; my += prof[i]; }
        mx /= 12; my /= 12;
        double sxy = 0, sxx = 0, syy = 0;
        for (int i = 0; i < 12; ++i) { const double x = chroma[(i + root) % 12] - mx, y = prof[i] - my; sxy += x * y; sxx += x * x; syy += y * y; }
        return sxy / std::sqrt(sxx * syy + 1e-20);
    };
    double best = -2;
    for (int root = 0; root < 12; ++root) {
        const double a = corr(maj, root), b = corr(mnr, root);
        if (a > best) { best = a; r.keyRoot = root; r.minor = false; }
        if (b > best) { best = b; r.keyRoot = root; r.minor = true; }
    }
    r.valid = true;
    return r;
}

// ================================================================ 키/템포 변경 작업
class StretchJob {
public:
    StretchJob(std::shared_ptr<const SongAudio> src_, int semis, double tempo_, uint64_t startOrigFrame) : src(src_) {
        tempo = std::clamp(tempo_, 0.5, 1.6);
        track = new Track();
        track->src = src; track->tempo = tempo; track->semis = semis;
        track->frames = (uint64_t)std::llround(src->frames / tempo);
        track->owned.assign(track->frames * 2, 0.0f);
        track->data = track->owned.data();
        track->blockFrames = src->sr / 2;  // 0.5초 블록
        track->nBlocks = (uint32_t)((track->frames + track->blockFrames - 1) / track->blockFrames);
        track->ready.reset(new std::atomic<uint8_t>[track->nBlocks]);
        for (uint32_t i = 0; i < track->nBlocks; ++i) track->ready[i] = 0;
        startBlock = (uint32_t)std::min<uint64_t>((uint64_t)(startOrigFrame / tempo) / track->blockFrames, track->nBlocks ? track->nBlocks - 1 : 0);
        semisV = semis;
        th = std::thread([this] { run(); });
    }
    ~StretchJob() { cancel = true; if (th.joinable()) th.join(); if (owner) delete track; }
    Track* takeTrack() { Track* t = track; owner = false; return t; }  // Player가 소유
    void requestFrame(uint64_t outFrame) { request.store((int64_t)(outFrame / track->blockFrames)); }
    float progress() const { return track->nBlocks ? (float)doneBlocks.load() / track->nBlocks : 1.0f; }
    bool finished() const { return doneBlocks.load() >= track->nBlocks; }
    void cancelAndJoin() { cancel = true; if (th.joinable()) th.join(); }

private:
    struct InView {
        const SongAudio* s; int64_t base;
        struct Ch { const SongAudio* s; int64_t base; int c;
            float operator[](int i) const { const int64_t f = base + i; return (f < 0 || f >= (int64_t)s->frames) ? 0.0f : s->pcm[(size_t)f * 2 + c]; } };
        Ch operator[](int c) const { return Ch{s, base, c}; }
    };
    void run() {
        signalsmith::stretch::SignalsmithStretch<float> st;
        st.presetDefault(2, (float)src->sr);
        st.setTransposeSemitones((float)semisV, 8000.0f / src->sr);
        const uint32_t B = track->blockFrames;
        uint32_t cur = startBlock;
        const uint32_t NB = track->nBlocks;
        const int64_t X = std::min<int64_t>(2048, B / 2);   // 이음새 크로스페이드 길이 (~43ms)
        std::vector<float> tL(B + X), tR(B + X);
        float* touts[2] = {tL.data(), tR.data()};
        int64_t outPos = -1, inCursor = 0, seekLen = 0;
        float* dstAll = track->owned.data();
        const int64_t total = (int64_t)track->frames;
        auto render = [&](int64_t n) {
            const int64_t inEnd = std::llround((outPos + n) * tempo) + seekLen;
            st.process(InView{src.get(), inCursor}, (int)std::max<int64_t>(0, inEnd - inCursor), touts, (int)n);
            inCursor = inEnd; outPos += n;
        };
        // 이미 있는 오디오와 등전력 크로스페이드 (fadeIn: 새 신호가 들어옴)
        auto blend = [&](int64_t at, int64_t n, bool fadeIn) {
            for (int64_t i = 0; i < n; ++i) {
                const float w = (float)(i + 0.5) / n;
                const float gNew = fadeIn ? std::sin(w * kPi * 0.5f) : std::cos(w * kPi * 0.5f);
                const float gOld = fadeIn ? std::cos(w * kPi * 0.5f) : std::sin(w * kPi * 0.5f);
                float* d = dstAll + (at + i) * 2;
                d[0] = d[0] * gOld + tL[i] * gNew; d[1] = d[1] * gOld + tR[i] * gNew;
            }
        };
        while (!cancel && doneBlocks.load() < NB) {
            const int64_t req = request.exchange(-1);
            if (req >= 0 && req < NB && !track->ready[req].load()) cur = (uint32_t)req;
            uint32_t tries = 0;
            while (track->ready[cur].load() && tries++ < NB) cur = (cur + 1) % NB;
            if (track->ready[cur].load()) break;
            const int64_t outStart = (int64_t)cur * B;
            const int64_t L = std::min<int64_t>(B, total - outStart);
            if (outPos != outStart) {  // 새 위치에서 시작: 앞 블록이 이미 있으면 겹쳐서 이음
                const bool xf = cur > 0 && track->ready[cur - 1].load();
                const int64_t s0 = xf ? std::max<int64_t>(0, outStart - X) : outStart;
                st.reset();
                const int64_t T = std::llround(s0 * tempo);
                seekLen = st.outputSeekLength((float)tempo);
                st.outputSeek(InView{src.get(), T}, (int)seekLen);
                inCursor = T + seekLen; outPos = s0;
                if (outStart > s0) { const int64_t n = outStart - s0; render(n); blend(s0, n, true); }
            }
            render(L);
            for (int64_t i = 0; i < L; ++i) { dstAll[(outStart + i) * 2] = tL[i]; dstAll[(outStart + i) * 2 + 1] = tR[i]; }
            track->ready[cur].store(1, std::memory_order_release);
            doneBlocks++;
            const uint32_t nxt = cur + 1;
            if (nxt < NB && track->ready[nxt].load()) {  // 다음 블록이 이미 있음 → 겹쳐서 넘겨주고 이 흐름 종료
                const int64_t n = std::min<int64_t>(X, total - outPos);
                if (n > 0) { render(n); blend(outPos - n, n, false); }
                outPos = -1;
            }
            cur = nxt % NB;
        }
    }
    std::shared_ptr<const SongAudio> src;
    Track* track = nullptr;
    bool owner = true;
    double tempo = 1;
    int semisV = 0;
    uint32_t startBlock = 0;
    std::atomic<int64_t> request{-1};
    std::atomic<uint32_t> doneBlocks{0};
    std::atomic<bool> cancel{false};
    std::thread th;
};

// ================================================================ 녹음
class Recorder {
public:
    AB active{false};
    std::atomic<uint64_t> framesWritten{0};
    void prepare(uint32_t sr_) { sr = sr_; ring.prepare((size_t)sr * 4 * 8); }  // 8초 버퍼

    // 오디오 스레드
    void push(const float* mr, const float* voice, uint32_t n) {
        if (!active.load(RLX)) return;
        float tmp[4 * 256];
        for (uint32_t o = 0; o < n; o += 256) {
            const uint32_t m = std::min<uint32_t>(256, n - o);
            for (uint32_t i = 0; i < m; ++i) {
                tmp[4 * i] = mr[2 * (o + i)]; tmp[4 * i + 1] = mr[2 * (o + i) + 1];
                tmp[4 * i + 2] = voice[2 * (o + i)]; tmp[4 * i + 3] = voice[2 * (o + i) + 1];
            }
            ring.push(tmp, 4 * m);
        }
    }
    // UI 스레드. syncFrames: MR을 이만큼 늦춰 섞음(목소리가 늦게 들어온 만큼 보정)
    bool start(const std::filesystem::path& mixPath, const std::filesystem::path& vocalPath, uint32_t syncFrames) {
        stop();
        fMix = openWav(mixPath); fVoc = openWav(vocalPath);
        if (!fMix || !fVoc) { closeAll(); return false; }
        ring.skip(ring.size());
        delay = syncFrames; mrDelay.assign((size_t)(delay + 1) * 2, 0.0f); dpos = 0;
        framesWritten = 0; quit = false; active = true;
        th = std::thread([this] { writer(); });
        return true;
    }
    void stop() {
        if (!th.joinable()) return;
        active = false; quit = true; th.join();
        finishWav(fMix); finishWav(fVoc); fMix = fVoc = nullptr;
    }
    double seconds() const { return framesWritten.load() / (double)sr; }
    ~Recorder() { stop(); }

private:
    FILE* openWav(const std::filesystem::path& p) {
#ifdef _WIN32
        FILE* f = _wfopen(p.wstring().c_str(), L"wb");
#else
        FILE* f = fopen(p.string().c_str(), "wb");
#endif
        if (!f) return nullptr;
        uint8_t hdr[44] = {}; fwrite(hdr, 1, 44, f);
        return f;
    }
    void finishWav(FILE* f) {
        if (!f) return;
        const uint32_t dataBytes = (uint32_t)std::min<uint64_t>(framesWritten.load() * 8, 0xFFFFFFF0u);
        auto w32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); };
        auto w16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
        fseek(f, 0, SEEK_SET);
        fwrite("RIFF", 1, 4, f); w32(36 + dataBytes); fwrite("WAVEfmt ", 1, 8, f);
        w32(16); w16(3); w16(2); w32(sr); w32(sr * 8); w16(8); w16(32);   // IEEE float 32bit 스테레오
        fwrite("data", 1, 4, f); w32(dataBytes);
        fclose(f);
    }
    void closeAll() { if (fMix) fclose(fMix); if (fVoc) fclose(fVoc); fMix = fVoc = nullptr; }
    void writer() {
        std::vector<float> in(4 * 2048), mix(2 * 2048), voc(2 * 2048);
        for (;;) {
            const size_t got = ring.pop(in.data(), in.size()) / 4;
            if (got == 0) { if (quit) break; std::this_thread::sleep_for(std::chrono::milliseconds(10)); continue; }
            for (size_t i = 0; i < got; ++i) {
                // MR 지연선
                mrDelay[dpos * 2] = in[4 * i]; mrDelay[dpos * 2 + 1] = in[4 * i + 1];
                const size_t rd = (dpos + 1) % (delay + 1);
                const float mL = mrDelay[rd * 2], mR = mrDelay[rd * 2 + 1];
                dpos = (dpos + 1) % (delay + 1);
                voc[2 * i] = in[4 * i + 2]; voc[2 * i + 1] = in[4 * i + 3];
                mix[2 * i] = softClip(mL + voc[2 * i]); mix[2 * i + 1] = softClip(mR + voc[2 * i + 1]);
            }
            fwrite(mix.data(), sizeof(float), got * 2, fMix);
            fwrite(voc.data(), sizeof(float), got * 2, fVoc);
            framesWritten += got;
        }
    }
    uint32_t sr = 48000, delay = 0;
    size_t dpos = 0;
    std::vector<float> mrDelay;
    SpscRing<float> ring;
    FILE *fMix = nullptr, *fVoc = nullptr;
    std::thread th;
    std::atomic<bool> quit{false};
};

// ================================================================ 두 번째 출력 브리지 (서로 다른 장치 클럭 보정)
class Out2Bridge {
public:
    AB enabled{false};
    std::atomic<uint32_t> underruns{0};
    void prepare(uint32_t srIn_, uint32_t srOut_) {
        srIn = srIn_; srOut = srOut_;
        ring.prepare((size_t)srIn * 2);  // 1초
        target = (size_t)(srIn * 0.04);   // 40ms 유지
        nominal = (double)srIn / srOut; ratio = nominal; frac = 0; primed = false;
        a[0] = a[1] = b[0] = b[1] = 0;
    }
    // 메인 오디오 스레드
    void push(const float* stereo, uint32_t n) { if (enabled.load(RLX)) ring.push(stereo, 2 * n); }
    // 두 번째 장치 스레드
    void pull(float* out, uint32_t n) {
        size_t fill = ring.size() / 2;
        if (!primed) {
            if (fill < target) { std::fill(out, out + 2 * n, 0.0f); return; }
            primed = true;
        }
        if (fill > target * 4) { ring.skip((fill - target) * 2); fill = target; }
        const double err = ((double)fill - (double)target) / target;
        const double want = nominal * (1.0 + std::clamp(err * 0.003, -0.005, 0.005));
        ratio += (want - ratio) * 0.05;
        for (uint32_t i = 0; i < n; ++i) {
            frac += ratio;
            while (frac >= 1.0) {
                a[0] = b[0]; a[1] = b[1];
                float fr[2];
                if (ring.pop(fr, 2) == 2) { b[0] = fr[0]; b[1] = fr[1]; }
                else { underruns++; primed = false; }
                frac -= 1.0;
            }
            const float t = (float)frac;
            out[2 * i] = a[0] + (b[0] - a[0]) * t; out[2 * i + 1] = a[1] + (b[1] - a[1]) * t;
        }
    }
    double fillMs() const { return ring.size() / 2 * 1000.0 / srIn; }
private:
    SpscRing<float> ring;
    uint32_t srIn = 48000, srOut = 48000;
    size_t target = 1920;
    double nominal = 1, ratio = 1, frac = 0;
    bool primed = false;
    float a[2] = {}, b[2] = {};
};

// ================================================================ 음정 기록 + 점수
struct PitchPoint { double t; float inMidi, outMidi, levelDb; };

class Scorer {
public:
    void reset() { voiced = 0; accSum = 0; stabSum = 0; total = 0; sm = 0; }
    // 노래 재생 중 4ms마다 호출
    //  정확도: 60ms로 평활한 음정이 조성의 음에 얼마나 가까운가 (비브라토·떨림은 평균으로 상쇄)
    //  안정도: 원래 음정이 평활 음정에서 얼마나 덜 흔들리는가 (자연스러운 비브라토는 거의 감점 없음)
    //  성량  : 곡 길이 대비 노래한 시간
    void add(const PitchPoint& p, const Scale& sc, double hopSec) {
        total += hopSec;
        if (p.inMidi <= 0 || p.levelDb < -45) { sm = 0; return; }
        if (sm <= 0 || std::fabs(p.inMidi - sm) > 1.0f) sm = p.inMidi;   // 새 음 시작
        sm += (float)(1.0 - std::exp(-hopSec / 0.06)) * (p.inMidi - sm);
        voiced += hopSec;
        const float cents = std::fabs(sm - (float)sc.nearest(sm)) * 100.0f;
        accSum += std::max(0.0f, 1.0f - cents / 50.0f) * hopSec;
        stabSum += std::max(0.0f, 1.0f - std::fabs(p.inMidi - sm) * 100.0f / 40.0f) * hopSec;
    }
    float accuracy() const { return voiced > 0.5 ? (float)(accSum / voiced) : 0.0f; }
    float stability() const { return voiced > 0.5 ? (float)(stabSum / voiced) : 0.0f; }
    float coverage() const { return total > 1 ? (float)std::min(1.0, voiced / (total * 0.35)) : 0.0f; }
    int score() const {
        if (voiced < 2.0) return 0;
        const float s = 100.0f * (0.6f * accuracy() + 0.25f * stability() + 0.15f * coverage());
        return (int)std::lround(std::clamp(s, 0.0f, 100.0f));
    }
    float scoreF() const {   // 소수점 점수 (노래방 모드 실시간 표시)
        if (voiced < 2.0) return 0.0f;
        return std::clamp(100.0f * (0.6f * accuracy() + 0.25f * stability() + 0.15f * coverage()), 0.0f, 100.0f);
    }
    double voicedSec() const { return voiced; }
private:
    double voiced = 0, accSum = 0, stabSum = 0, total = 0;
    float sm = 0;
};

}  // namespace kara
