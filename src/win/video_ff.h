// video_ff.h — 노래방 모드 배경 동영상: FFmpeg 로 영상을 풀어(윈도우 코덱·오디오 장치와 무관) BGRA 프레임으로 받음
// ffmpeg.exe 를 파이프로 돌려 rawvideo 를 읽는다. 함수는 UI 스레드에서 부른다.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace vff {
// loop: 내 동영상 (끝나면 처음부터), 아니면 노래 시각에 맞춤 (유튜브 영상)
void open(const std::wstring& ffmpeg, const std::wstring& path, bool loop);
void close();
const std::wstring& path();
// vt(영상 시각, 초)에 보여 줄 새 프레임이 있으면 bgra 에 넣고 true. 크게 벗어나면 그 자리부터 다시 풂
bool frameFor(double vt, std::vector<uint8_t>& bgra, int& w, int& h);
std::string status();
}  // namespace vff
