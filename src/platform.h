// platform.h — 플랫폼별 계층이 제공하는 유틸 + 공통 모듈이 제공하는 함수
#pragma once
#include <filesystem>
#include <string>

namespace plat {
std::filesystem::path dataDir();                        // exe 폴더 (설정, 프리셋, 녹음, 캐시)
std::filesystem::path u8path(const std::string& s);     // UTF-8 → path
std::string toU8(const std::filesystem::path& p);       // path → UTF-8
}  // namespace plat

struct DeviceChoice { std::string in, out, out2; };
DeviceChoice loadSettings();
void saveSettings();
void refreshPresetList();
