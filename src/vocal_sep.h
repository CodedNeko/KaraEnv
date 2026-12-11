// vocal_sep.h — 반주에서 보컬 빼기 (내려받은 음원 → 보컬 없는 반주 파일)
//  1) 가운데 소리 빼기 (centerCut): 신호 처리만. 좌우 가운데에 모인 소리(대개 보컬)를 주파수마다 덜어 냄.
//     낮은 소리(베이스·킥, 약 130Hz 아래)는 남김. 빠르고 추가 파일이 필요 없음.
//  2) AI 보컬 분리 (MdxSeparator): UVR MDX-Net 'Inst HQ 3' 모델(MIT, UVR 팀)을 ONNX Runtime(MIT, Microsoft)으로 돌림.
//     모델·런타임은 처음 쓸 때 받음. 44.1kHz 스테레오 입력 → 반주(Instrumental) 출력.
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace vsep {

// 진행률 0~1. cancel 이 켜지면 false 를 돌려줌
using Progress = std::function<void(float)>;

// interleaved 스테레오 float(-1~1), frames 개. 제자리에서 반주로 바꿈
bool centerCut(std::vector<float>& stereo, uint64_t frames, uint32_t sr, const Progress& progress, std::atomic<bool>* cancel);

class MdxSeparator {
public:
    MdxSeparator();
    ~MdxSeparator();
    // ortLib: onnxruntime 공유 라이브러리 경로 (Windows: onnxruntime.dll), model: .onnx 경로 (UTF-8)
    bool load(const std::string& ortLib, const std::string& model, std::string& err);
    // in: 44.1kHz interleaved 스테레오. out: 같은 길이의 반주
    bool run(const std::vector<float>& in, uint64_t frames, std::vector<float>& out, const Progress& progress,
             std::atomic<bool>* cancel, std::string& err);
    // 모델 설정 (Inst HQ 3)
    int nFft = 6144, hop = 1024, dimF = 3072, dimT = 256;
    float overlap = 0.25f;
private:
    struct Impl; Impl* p;
};

// 16비트 PCM WAV 로 저장 (UTF-8 경로)
bool writeWav16(const std::string& path, const std::vector<float>& stereo, uint64_t frames, uint32_t sr);

}  // namespace vsep
