// vocal_sep.cpp — 보컬 빼기 (vocal_sep.h 설명 참고)
#include "vocal_sep.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <thread>

#ifdef _WIN32
#include <windows.h>   // ONNX Runtime 헤더보다 먼저 (_stdcall · SAL 표시)
#ifndef _stdcall
#define _stdcall __stdcall   // MinGW 에는 MSVC 식 _stdcall 이 없을 수 있음
#endif
// MinGW 의 SAL 표시는 일부만 있음 → 없는 것은 비워 둠 (ONNX Runtime 헤더용)
#ifndef _In_
#define _In_
#endif
#ifndef _In_z_
#define _In_z_
#endif
#ifndef _In_opt_
#define _In_opt_
#endif
#ifndef _In_opt_z_
#define _In_opt_z_
#endif
#ifndef _Out_
#define _Out_
#endif
#ifndef _Outptr_
#define _Outptr_
#endif
#ifndef _Out_opt_
#define _Out_opt_
#endif
#ifndef _Inout_
#define _Inout_
#endif
#ifndef _Inout_opt_
#define _Inout_opt_
#endif
#ifndef _Frees_ptr_opt_
#define _Frees_ptr_opt_
#endif
#ifndef _Ret_maybenull_
#define _Ret_maybenull_
#endif
#ifndef _Ret_notnull_
#define _Ret_notnull_
#endif
#ifndef _Check_return_
#define _Check_return_
#endif
#ifndef _Outptr_result_maybenull_
#define _Outptr_result_maybenull_
#endif
#ifndef _In_reads_
#define _In_reads_(X)
#endif
#ifndef _Inout_updates_
#define _Inout_updates_(X)
#endif
#ifndef _Out_writes_
#define _Out_writes_(X)
#endif
#ifndef _Inout_updates_all_
#define _Inout_updates_all_(X)
#endif
#ifndef _Out_writes_bytes_all_
#define _Out_writes_bytes_all_(X)
#endif
#ifndef _Out_writes_all_
#define _Out_writes_all_(X)
#endif
#ifndef _Success_
#define _Success_(X)
#endif
#ifndef _Outptr_result_buffer_maybenull_
#define _Outptr_result_buffer_maybenull_(X)
#endif
#else
#include <dlfcn.h>
#endif
#include "signalsmith-linear/fft.h"
#include "onnxruntime/onnxruntime_c_api.h"

namespace vsep {

using cpx = std::complex<float>;
static constexpr double kPi = 3.14159265358979323846;

#ifdef _WIN32
static std::wstring widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}
#endif

// L, R 두 실수 신호를 복소수 하나(L + iR)로 묶어 FFT 한 번에 두 스펙트럼을 얻음
static inline void unpack(const cpx* Z, size_t N, size_t k, cpx& L, cpx& R) {
    const cpx a = Z[k], b = std::conj(Z[(N - k) % N]);
    L = (a + b) * 0.5f;
    R = (a - b) * cpx(0.0f, -0.5f);
}

// ======================================================================== 1) 가운데 소리 빼기
bool centerCut(std::vector<float>& io, uint64_t frames, uint32_t sr, const Progress& progress, std::atomic<bool>* cancel) {
    const size_t N = 4096, H = N / 4;
    if (frames == 0) return true;
    signalsmith::linear::FFT<float> fft(N);
    std::vector<float> win(N);
    for (size_t i = 0; i < N; ++i) win[i] = (float)std::sqrt(0.5 - 0.5 * std::cos(2 * kPi * i / N));   // √Hann (분석·합성 둘 다)
    // 주파수별로 얼마나 뺄지: 130Hz 아래(베이스·킥)는 남기고, 아주 높은 곳은 조금만
    std::vector<float> wgt(N / 2 + 1);
    for (size_t k = 0; k <= N / 2; ++k) {
        const double f = (double)k * sr / N;
        double w = std::clamp((f - 90.0) / 70.0, 0.0, 1.0);
        if (f > 12000) w *= std::max(0.6, 1.0 - (f - 12000) / 8000 * 0.4);
        wgt[k] = (float)w;
    }
    const size_t total = (size_t)frames + 2 * N;
    std::vector<float> L(total, 0.0f), R(total, 0.0f), oL(total, 0.0f), oR(total, 0.0f);
    for (uint64_t i = 0; i < frames; ++i) { L[N + i] = io[2 * i]; R[N + i] = io[2 * i + 1]; }
    std::vector<cpx> z(N), Z(N), Y(N), y(N);
    const float norm = 1.0f / (N * 2.0f);   // FFT 크기 × (√Hann² 를 4번 겹친 합 = 2)
    const size_t nFrames = (total - N) / H + 1;
    for (size_t f = 0; f < nFrames; ++f) {
        if (cancel && cancel->load()) return false;
        const size_t o = f * H;
        for (size_t i = 0; i < N; ++i) z[i] = cpx(L[o + i] * win[i], R[o + i] * win[i]);
        fft.fft(z.data(), Z.data());
        for (size_t k = 0; k <= N / 2; ++k) {
            cpx l, r; unpack(Z.data(), N, k, l, r);
            // Center Cut: 두 채널에 똑같이(크기·위상) 들어 있는 몫을 덜어 냄
            const cpx s = l + r, d = l - r;
            const float ss = std::norm(s), dd = std::norm(d);
            float a = 0.0f;
            if (ss > 1e-12f) a = 0.5f - 0.5f * std::sqrt(std::min(1.0f, dd / ss));
            const cpx c = s * (a * wgt[k]);
            l -= c; r -= c;
            Y[k] = l + cpx(0, 1) * r;
            if (k > 0 && k < N / 2) Y[N - k] = std::conj(l) + cpx(0, 1) * std::conj(r);
        }
        fft.ifft(Y.data(), y.data());
        for (size_t i = 0; i < N; ++i) { oL[o + i] += y[i].real() * win[i] * norm; oR[o + i] += y[i].imag() * win[i] * norm; }
        if (progress && (f & 63) == 0) progress((float)f / nFrames);
    }
    float peak = 0;
    for (uint64_t i = 0; i < frames; ++i) peak = std::max(peak, std::max(std::fabs(oL[N + i]), std::fabs(oR[N + i])));
    const float g = peak > 0.99f ? 0.99f / peak : 1.0f;
    for (uint64_t i = 0; i < frames; ++i) { io[2 * i] = oL[N + i] * g; io[2 * i + 1] = oR[N + i] * g; }
    if (progress) progress(1.0f);
    return true;
}

// ======================================================================== 2) AI 보컬 분리 (MDX-Net)
struct MdxSeparator::Impl {
    void* lib = nullptr;
    const OrtApi* api = nullptr;
    OrtEnv* env = nullptr;
    OrtSession* sess = nullptr;
    OrtMemoryInfo* mem = nullptr;
    std::string inName, outName;
    ~Impl() {
        if (api) {
            if (mem) api->ReleaseMemoryInfo(mem);
            if (sess) api->ReleaseSession(sess);
            if (env) api->ReleaseEnv(env);
        }
#ifdef _WIN32
        if (lib) FreeLibrary((HMODULE)lib);
#else
        if (lib) dlclose(lib);
#endif
    }
    bool check(OrtStatus* st, std::string& err) {
        if (!st) return true;
        err = api->GetErrorMessage(st);
        api->ReleaseStatus(st);
        return false;
    }
};

MdxSeparator::MdxSeparator() : p(new Impl) {}
MdxSeparator::~MdxSeparator() { delete p; }

bool MdxSeparator::load(const std::string& ortLib, const std::string& model, std::string& err) {
    typedef const OrtApiBase*(ORT_API_CALL * GetBase)(void);
    GetBase getBase = nullptr;
#ifdef _WIN32
    p->lib = (void*)LoadLibraryExW(widen(ortLib).c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (p->lib) getBase = (GetBase)(void*)GetProcAddress((HMODULE)p->lib, "OrtGetApiBase");
#else
    p->lib = dlopen(ortLib.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (p->lib) getBase = (GetBase)dlsym(p->lib, "OrtGetApiBase");
#endif
    if (!p->lib || !getBase) {
#ifdef _WIN32
        err = "ONNX Runtime 을 열 수 없음 (오류 " + std::to_string((unsigned long)GetLastError()) + "): " + ortLib;
#else
        err = "ONNX Runtime 을 열 수 없음: " + ortLib;
#endif
        return false;
    }
    p->api = getBase()->GetApi(ORT_API_VERSION);
    if (!p->api) { err = "ONNX Runtime 버전이 맞지 않음"; return false; }
    const OrtApi* a = p->api;
    if (!p->check(a->CreateEnv(ORT_LOGGING_LEVEL_ERROR, "karaenv", &p->env), err)) return false;
    OrtSessionOptions* so = nullptr;
    if (!p->check(a->CreateSessionOptions(&so), err)) return false;
    // 모든 코어를 쓰되 하나는 남겨 노래·화면이 끊기지 않게
    const int threads = std::max(1, (int)std::thread::hardware_concurrency() - 1);
    auto ign = [&](OrtStatus* st) { if (st) a->ReleaseStatus(st); };   // 실패해도 기본값으로 진행
    ign(a->SetIntraOpNumThreads(so, threads));
    ign(a->SetInterOpNumThreads(so, 1));
    ign(a->SetSessionGraphOptimizationLevel(so, ORT_ENABLE_ALL));
#ifdef _WIN32
    const std::wstring wm = widen(model);
    OrtStatus* st = a->CreateSession(p->env, wm.c_str(), so, &p->sess);
#else
    OrtStatus* st = a->CreateSession(p->env, model.c_str(), so, &p->sess);
#endif
    a->ReleaseSessionOptions(so);
    if (!p->check(st, err)) { err = "모델을 열 수 없음: " + err; return false; }
    if (!p->check(a->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &p->mem), err)) return false;
    OrtAllocator* al = nullptr;
    if (!p->check(a->GetAllocatorWithDefaultOptions(&al), err)) return false;
    char* nm = nullptr;
    if (!p->check(a->SessionGetInputName(p->sess, 0, al, &nm), err)) return false;
    p->inName = nm; ign(a->AllocatorFree(al, nm));
    if (!p->check(a->SessionGetOutputName(p->sess, 0, al, &nm), err)) return false;
    p->outName = nm; ign(a->AllocatorFree(al, nm));
    return true;
}

bool MdxSeparator::run(const std::vector<float>& in, uint64_t frames, std::vector<float>& out, const Progress& progress,
                       std::atomic<bool>* cancel, std::string& err) {
    if (!p->sess) { err = "모델을 먼저 불러야 함"; return false; }
    const OrtApi* a = p->api;
    const size_t N = (size_t)nFft, Hp = (size_t)hop, F = (size_t)dimF, T = (size_t)dimT;
    const size_t trim = N / 2, chunk = Hp * (T - 1), gen = chunk - 2 * trim;
    const size_t n = (size_t)frames;
    // 너무 크면 0.9 로 맞췄다가 되돌림
    float peak = 0; for (size_t i = 0; i < 2 * n; ++i) peak = std::max(peak, std::fabs(in[i]));
    const float scale = peak > 0.9f ? 0.9f / peak : 1.0f;
    const size_t pad = gen + trim - (n % gen);
    const size_t M = trim + n + pad;
    std::vector<float> mixL(M, 0.0f), mixR(M, 0.0f);
    for (size_t i = 0; i < n; ++i) { mixL[trim + i] = in[2 * i] * scale; mixR[trim + i] = in[2 * i + 1] * scale; }
    const size_t step = (size_t)((1.0f - overlap) * chunk);
    std::vector<float> resL(M, 0.0f), resR(M, 0.0f), div(M, 0.0f);
    signalsmith::linear::FFT<float> fft(N);
    std::vector<float> w(N);
    for (size_t i = 0; i < N; ++i) w[i] = (float)(0.5 - 0.5 * std::cos(2 * kPi * i / N));   // periodic Hann (torch.hann_window)
    std::vector<float> spec(4 * F * T), cl(chunk), cr(chunk), olaL(chunk + N), olaR(chunk + N), env(chunk + N);
    std::vector<cpx> z(N), Z(N), Y(N), y(N);
    const int64_t shape[4] = {1, 4, (int64_t)F, (int64_t)T};
    const size_t nChunks = (M + step - 1) / step;
    size_t done = 0;
    for (size_t start = 0; start < M; start += step, ++done) {
        if (cancel && cancel->load()) { err = "취소됨"; return false; }
        const size_t end = std::min(start + chunk, M), actual = end - start;
        for (size_t i = 0; i < chunk; ++i) { cl[i] = start + i < M ? mixL[start + i] : 0.0f; cr[i] = start + i < M ? mixR[start + i] : 0.0f; }
        // STFT (center=True, 반사 패딩) → [L실, L허, R실, R허] × 주파수 F × 프레임 T
        for (size_t t = 0; t < T; ++t) {
            const long c0 = (long)(t * Hp) - (long)(N / 2);
            for (size_t m = 0; m < N; ++m) {
                long j = c0 + (long)m;
                if (j < 0) j = -j;
                if (j >= (long)chunk) j = 2 * ((long)chunk - 1) - j;
                z[m] = cpx(cl[j] * w[m], cr[j] * w[m]);
            }
            fft.fft(z.data(), Z.data());
            for (size_t k = 0; k < F; ++k) {
                cpx l, r; unpack(Z.data(), N, k, l, r);
                if (k < 3) { l = 0; r = 0; }   // 아주 낮은 3칸은 0 (UVR 과 같게)
                spec[(0 * F + k) * T + t] = l.real(); spec[(1 * F + k) * T + t] = l.imag();
                spec[(2 * F + k) * T + t] = r.real(); spec[(3 * F + k) * T + t] = r.imag();
            }
        }
        OrtValue* iv = nullptr; OrtValue* ov = nullptr;
        if (!p->check(a->CreateTensorWithDataAsOrtValue(p->mem, spec.data(), spec.size() * sizeof(float), shape, 4,
                                                        ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &iv), err)) return false;
        const char* inN = p->inName.c_str(); const char* outN = p->outName.c_str();
        OrtStatus* st = a->Run(p->sess, nullptr, &inN, &iv, 1, &outN, 1, &ov);
        a->ReleaseValue(iv);
        if (!p->check(st, err)) return false;
        float* o = nullptr;
        if (!p->check(a->GetTensorMutableData(ov, (void**)&o), err)) { a->ReleaseValue(ov); return false; }
        // ISTFT (center=True): 겹쳐 더하고 창의 제곱 합으로 나눔
        std::fill(olaL.begin(), olaL.end(), 0.0f); std::fill(olaR.begin(), olaR.end(), 0.0f); std::fill(env.begin(), env.end(), 0.0f);
        for (size_t t = 0; t < T; ++t) {
            std::fill(Y.begin(), Y.end(), cpx(0, 0));
            for (size_t k = 0; k < F; ++k) {
                const cpx l(o[(0 * F + k) * T + t], o[(1 * F + k) * T + t]);
                const cpx r(o[(2 * F + k) * T + t], o[(3 * F + k) * T + t]);
                Y[k] = l + cpx(0, 1) * r;
                if (k > 0) Y[N - k] = std::conj(l) + cpx(0, 1) * std::conj(r);
            }
            fft.ifft(Y.data(), y.data());
            const size_t o0 = t * Hp;
            for (size_t m = 0; m < N; ++m) {
                olaL[o0 + m] += y[m].real() / N * w[m]; olaR[o0 + m] += y[m].imag() / N * w[m];
                env[o0 + m] += w[m] * w[m];
            }
        }
        a->ReleaseValue(ov);
        // 이 덩어리를 결과에 (가장자리를 부드럽게 겹치도록 Hanning 창)
        for (size_t i = 0; i < actual; ++i) {
            const size_t q = i + N / 2;
            const float e = env[q] > 1e-11f ? env[q] : 1.0f;
            const float hw = actual > 1 ? (float)(0.5 - 0.5 * std::cos(2 * kPi * i / (actual - 1))) : 1.0f;   // np.hanning
            resL[start + i] += olaL[q] / e * hw; resR[start + i] += olaR[q] / e * hw; div[start + i] += hw;
        }
        if (progress) progress((float)(done + 1) / nChunks);
    }
    out.assign(2 * n, 0.0f);
    const float inv = 1.0f / scale;
    float opk = 0;
    for (size_t i = 0; i < n; ++i) {
        const float d = div[trim + i] > 1e-8f ? div[trim + i] : 1.0f;
        out[2 * i] = resL[trim + i] / d * inv; out[2 * i + 1] = resR[trim + i] / d * inv;
        opk = std::max(opk, std::max(std::fabs(out[2 * i]), std::fabs(out[2 * i + 1])));
    }
    if (opk > 0.999f) for (auto& v : out) v *= 0.999f / opk;
    return true;
}

// ======================================================================== WAV 저장
bool writeWav16(const std::string& path, const std::vector<float>& s, uint64_t frames, uint32_t sr) {
#ifdef _WIN32
    FILE* f = _wfopen(widen(path).c_str(), L"wb");
#else
    FILE* f = fopen(path.c_str(), "wb");
#endif
    if (!f) return false;
    const uint32_t dataBytes = (uint32_t)std::min<uint64_t>(frames * 4, 0xFFFFFF00u);
    auto u32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
    fwrite("RIFF", 1, 4, f); u32(36 + dataBytes); fwrite("WAVE", 1, 4, f);
    fwrite("fmt ", 1, 4, f); u32(16); u16(1); u16(2); u32(sr); u32(sr * 4); u16(4); u16(16);
    fwrite("data", 1, 4, f); u32(dataBytes);
    std::vector<int16_t> buf; buf.reserve(65536);
    const uint64_t n = dataBytes / 4;
    for (uint64_t i = 0; i < n; ++i) {
        for (int c = 0; c < 2; ++c) {
            const float v = std::clamp(s[2 * i + c], -1.0f, 1.0f);
            buf.push_back((int16_t)std::lround(v * 32767.0f));
        }
        if (buf.size() >= 65536) { fwrite(buf.data(), 2, buf.size(), f); buf.clear(); }
    }
    if (!buf.empty()) fwrite(buf.data(), 2, buf.size(), f);
    const bool ok = ferror(f) == 0;
    fclose(f);
    return ok;
}

}  // namespace vsep
