// media.h — Windows Media Foundation 기반 오디오 디코딩
#pragma once
#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// 파일 → 스테레오 float (targetRate). MF(m4a/mp4/mp3/wav/flac/wma 등) 실패 시 miniaudio로 재시도
bool decodeAudioFile(const std::wstring& path, uint32_t targetRate, std::vector<float>& stereo, uint64_t& frames,
                     std::string& err, std::atomic<bool>* cancel);
