// test_vocal_sep.cpp — 보컬 빼기 시험
//  g++ -std=c++17 -O2 -Isrc -Ithird_party tests/test_vocal_sep.cpp src/vocal_sep.cpp -o /tmp/tvs -ldl -lpthread && /tmp/tvs
//  AI 까지: /tmp/tvs clip.f32(44.1kHz 스테레오 f32le) libonnxruntime.so UVR-MDX-NET-Inst_HQ_3.onnx
#include "../src/vocal_sep.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
using namespace vsep;
static int fails = 0;
static void check(bool ok, const char* what) { printf("  %s  %s\n", ok ? "OK  " : "FAIL", what); if (!ok) ++fails; }
int main(int argc, char** argv) {
    const uint32_t sr = 44100; const uint64_t n = sr * 3;
    std::vector<float> side(2 * n), center(2 * n), wide(2 * n);
    for (uint64_t i = 0; i < n; ++i) {
        const float s = 0.5f * (float)std::sin(2 * M_PI * 1000 * i / sr), b = 0.4f * (float)std::sin(2 * M_PI * 60 * i / sr);
        side[2 * i] = s; side[2 * i + 1] = 0;          // 왼쪽에만 있는 소리
        center[2 * i] = center[2 * i + 1] = s;          // 가운데 소리 (보컬 자리)
        wide[2 * i] = wide[2 * i + 1] = b;              // 가운데지만 낮은 소리 (베이스)
    }
    auto side0 = side, wide0 = wide;
    centerCut(side, n, sr, nullptr, nullptr); centerCut(center, n, sr, nullptr, nullptr); centerCut(wide, n, sr, nullptr, nullptr);
    double es = 0, e0 = 0, ec = 0, ew = 0, ew0 = 0;
    for (uint64_t i = sr; i < 2 * sr; ++i) {
        es += std::pow(side[2 * i] - side0[2 * i], 2); e0 += std::pow(side0[2 * i], 2); ec += std::pow(center[2 * i], 2) + std::pow(center[2 * i + 1], 2);
        ew += std::pow(wide[2 * i], 2); ew0 += std::pow(wide0[2 * i], 2);
    }
    printf("[가운데 소리 빼기]\n");
    check(es / e0 < 1e-6, "한쪽에만 있는 소리는 그대로");
    check(ec / e0 < 1e-6, "가운데 소리(1kHz)는 사라짐");
    check(ew / ew0 > 0.95, "낮은 가운데 소리(60Hz, 베이스)는 남김");
    if (argc >= 4) {
        printf("[AI 보컬 분리]\n");
        std::ifstream g(argv[1], std::ios::binary); g.seekg(0, std::ios::end); const size_t bytes = g.tellg(); g.seekg(0);
        std::vector<float> pcm(bytes / 4); g.read((char*)pcm.data(), bytes);
        const uint64_t frames = pcm.size() / 2;
        MdxSeparator m; std::string err;
        check(m.load(argv[2], argv[3], err), "ONNX Runtime · 모델 불러오기");
        std::vector<float> out; const auto t0 = std::chrono::steady_clock::now();
        const bool ok = m.run(pcm, frames, out, nullptr, nullptr, err);
        printf("  %.1f초 음원을 %.1f초에 처리\n", frames / 44100.0, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        check(ok && out.size() == pcm.size(), "반주 길이가 원본과 같음");
        double eo = 0, ea = 0; for (size_t i = 0; i < pcm.size(); ++i) { eo += pcm[i] * pcm[i]; ea += out[i] * out[i]; }
        check(ea > 0.1 * eo && ea < eo, "반주가 원본보다 작지만 비어 있지 않음");
    }
    printf(fails ? "실패 %d\n" : "모두 통과\n", fails);
    return fails;
}
