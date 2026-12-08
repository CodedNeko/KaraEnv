// updater.h — GitHub 최신 릴리스로 업데이트
//  1) check: api.github.com 의 releases/latest 를 읽어 지금보다 새 버전이 있는지 확인
//  2) prepare: 릴리스의 ZIP 과 SHA256SUMS.txt 를 받아 해시를 확인하고 update/ 폴더에 풂
//  3) apply: 실행 중인 exe 는 이름을 바꿔 두고(*.old-update) 새 파일을 제자리에 복사 → 다시 실행
//  다음 실행 때 cleanup 이 *.old-update 와 update/ 폴더를 지움
#pragma once
#include <filesystem>
#include <functional>
#include <string>

namespace upd {

struct Release {
    std::string tag, version, name, notes, page;   // version: "2.40.0"
    std::string zipUrl, zipName, sumsUrl;
    double zipBytes = 0;
};

// 버전 문자열 비교 (2.40.0 > 2.39.1). a<b 면 음수
int compareVersions(const std::string& a, const std::string& b);

// 최신 릴리스 정보 (네트워크). 성공하면 true
bool fetchLatest(Release& out, std::string& err);

// 받아서 확인하고 풀기 (백그라운드). 성공하면 staged 에 새 KaraEnv 폴더 경로
bool prepare(const Release& r, const std::function<void(const std::string&)>& status, std::filesystem::path& staged, std::string& err);

// 풀어 둔 새 파일로 바꾸기 (UI 스레드, 오디오를 닫기 전에도 가능). 성공하면 다시 실행할 exe 경로
bool apply(const std::filesystem::path& staged, std::filesystem::path& relaunch, std::string& err);

// 시작할 때: 지난 업데이트가 남긴 *.old-update 파일과 update/ 폴더 지우기
void cleanup();

}  // namespace upd
