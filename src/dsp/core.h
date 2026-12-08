// core.h — 공통 DSP 블록 (필터, 딜레이, 스무딩, FFT, 링버퍼)
// 오디오 스레드에서 쓰는 모든 블록은 prepare() 이후 할당·락이 없습니다.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <vector>

namespace kara {

constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline float dbToLin(float db) { return std::exp(db * 0.11512925464970228f); }  // 10^(db/20)
inline float linToDb(float x) { return x > 1e-9f ? 20.0f * std::log10(x) : -180.0f; }
inline float onePoleCoef(float sr, float timeSec) { return 1.0f - std::exp(-1.0f / (std::max(timeSec, 1e-5f) * sr)); }
inline float midiFromHz(float hz) { return 69.0f + 12.0f * std::log2(hz / 440.0f); }
inline float hzFromMidi(float m) { return 440.0f * std::exp2((m - 69.0f) / 12.0f); }
inline float semisToRatio(float s) { return std::exp2(s / 12.0f); }

using AF = std::atomic<float>;
using AB = std::atomic<bool>;
using AI = std::atomic<int>;
constexpr auto RLX = std::memory_order_relaxed;

struct Smooth {
    float cur = 0.0f, target = 0.0f, coef = 0.001f;
    void reset(float v) { cur = target = v; }
    inline float next() { cur += coef * (target - cur); return cur; }
};

struct OnePoleLP {
    float z = 0.0f, a = 1.0f;
    void setCutoff(float sr, float hz) { a = 1.0f - std::exp(-kTwoPi * std::min(hz, sr * 0.49f) / sr); }
    inline float process(float x) { z += a * (x - z); return z; }
    void reset() { z = 0; }
};

// RBJ Audio EQ Cookbook biquad, Transposed Direct Form II
struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
    inline float process(float x) {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void set(float nb0, float nb1, float nb2, float na0, float na1, float na2) {
        b0 = nb0 / na0; b1 = nb1 / na0; b2 = nb2 / na0; a1 = na1 / na0; a2 = na2 / na0;
    }
    static void w0(float sr, float& hz, float& c, float& s) {
        hz = std::clamp(hz, 10.0f, sr * 0.45f);
        const float w = kTwoPi * hz / sr; c = std::cos(w); s = std::sin(w);
    }
    void setHighpass(float sr, float hz, float q = 0.70710678f) {
        float c, s; w0(sr, hz, c, s); const float al = s / (2 * q);
        set((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void setLowpass(float sr, float hz, float q = 0.70710678f) {
        float c, s; w0(sr, hz, c, s); const float al = s / (2 * q);
        set((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void setPeak(float sr, float hz, float q, float gainDb) {
        float c, s; w0(sr, hz, c, s); const float A = std::pow(10.0f, gainDb / 40.0f), al = s / (2 * q);
        set(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void setLowShelf(float sr, float hz, float gainDb, float S = 1.0f) {
        float c, s; w0(sr, hz, c, s); const float A = std::pow(10.0f, gainDb / 40.0f);
        const float al = s / 2 * std::sqrt((A + 1 / A) * (1 / S - 1) + 2), sa = 2 * std::sqrt(A) * al;
        set(A * ((A + 1) - (A - 1) * c + sa), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sa),
            (A + 1) + (A - 1) * c + sa, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sa);
    }
    void setHighShelf(float sr, float hz, float gainDb, float S = 1.0f) {
        float c, s; w0(sr, hz, c, s); const float A = std::pow(10.0f, gainDb / 40.0f);
        const float al = s / 2 * std::sqrt((A + 1 / A) * (1 / S - 1) + 2), sa = 2 * std::sqrt(A) * al;
        set(A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
            (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
    }
};

// 2의 거듭제곱 링버퍼 딜레이. read(d): d샘플 전 값 (d >= 1), 4점 Hermite 보간
struct DelayLine {
    std::vector<float> buf;
    uint32_t mask = 0, w = 0;
    void prepare(uint32_t maxSamples) {
        uint32_t n = 1;
        while (n < maxSamples + 8) n <<= 1;
        buf.assign(n, 0.0f); mask = n - 1; w = 0;
    }
    void clear() { std::fill(buf.begin(), buf.end(), 0.0f); }
    inline void write(float x) { buf[w] = x; w = (w + 1) & mask; }
    inline float readInt(uint32_t d) const { return buf[(w - d) & mask]; }
    inline float readLinear(float d) const {
        const float fi = std::floor(d); const uint32_t i = (uint32_t)fi; const float f = d - fi;
        const float a = buf[(w - i) & mask], b = buf[(w - i - 1) & mask];
        return a + (b - a) * f;
    }
    inline float read(float d) const {  // Hermite: 가장 깨끗한 소수 지연 (피치시프트/코러스용)
        const float fi = std::floor(d); const uint32_t i = (uint32_t)fi; const float t = d - fi;
        const float y0 = buf[(w - i + 1) & mask], y1 = buf[(w - i) & mask];
        const float y2 = buf[(w - i - 1) & mask], y3 = buf[(w - i - 2) & mask];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }
};

// 지연 0 소프트 클리퍼
inline float softClip(float x) {
    const float t = 0.85f, a = std::fabs(x);
    if (a <= t) return x;
    return std::copysign(t + (1.0f - t) * std::tanh((a - t) / (1.0f - t)), x);
}

// 반복형 radix-2 FFT (in-place)
class FFT {
public:
    void prepare(int n) {
        N = n; tw.resize(n / 2); rev.resize(n);
        for (int i = 0; i < n / 2; ++i) tw[i] = std::polar(1.0f, -kTwoPi * i / n);
        int bits = 0; while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b); rev[i] = r; }
    }
    void forward(std::complex<float>* x) const {
        for (int i = 0; i < N; ++i) if (i < rev[i]) std::swap(x[i], x[rev[i]]);
        for (int len = 2; len <= N; len <<= 1) {
            const int half = len >> 1, step = N / len;
            for (int i = 0; i < N; i += len)
                for (int j = 0; j < half; ++j) {
                    const std::complex<float> u = x[i + j], v = x[i + j + half] * tw[j * step];
                    x[i + j] = u + v; x[i + j + half] = u - v;
                }
        }
    }
    int size() const { return N; }
private:
    int N = 0;
    std::vector<std::complex<float>> tw;
    std::vector<int> rev;
};

// 단일 생산자/단일 소비자 락프리 링버퍼 (오디오 스레드 ↔ 다른 스레드)
template <class T>
class SpscRing {
public:
    void prepare(size_t capacity) {
        size_t n = 1; while (n < capacity) n <<= 1;
        buf.assign(n, T{}); mask = n - 1; w.store(0); r.store(0);
    }
    size_t capacity() const { return buf.size(); }
    size_t size() const { return w.load(std::memory_order_acquire) - r.load(std::memory_order_acquire); }
    size_t push(const T* src, size_t n) {
        const size_t wi = w.load(std::memory_order_relaxed), ri = r.load(std::memory_order_acquire);
        n = std::min(n, buf.size() - (wi - ri));
        for (size_t i = 0; i < n; ++i) buf[(wi + i) & mask] = src[i];
        w.store(wi + n, std::memory_order_release);
        return n;
    }
    size_t pop(T* dst, size_t n) {
        const size_t ri = r.load(std::memory_order_relaxed), wi = w.load(std::memory_order_acquire);
        n = std::min(n, wi - ri);
        for (size_t i = 0; i < n; ++i) dst[i] = buf[(ri + i) & mask];
        r.store(ri + n, std::memory_order_release);
        return n;
    }
    size_t skip(size_t n) {
        const size_t ri = r.load(std::memory_order_relaxed), wi = w.load(std::memory_order_acquire);
        n = std::min(n, wi - ri); r.store(ri + n, std::memory_order_release); return n;
    }
    // 소비자 쪽: 읽지 않고 i번째 원소 보기
    const T& peek(size_t i) const { return buf[(r.load(std::memory_order_relaxed) + i) & mask]; }
private:
    std::vector<T> buf;
    size_t mask = 0;
    std::atomic<size_t> w{0}, r{0};
};

}  // namespace kara
