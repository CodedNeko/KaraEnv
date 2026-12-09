// winapp.h — Windows 모듈 사이 공유 함수 (main_win.cpp 가 제공)
#pragma once
#include <functional>
#include <memory>
#include <string>

#include "../karaoke.h"
#include "youtube.h"

void postUi(std::function<void()> f);          // 백그라운드 → UI 스레드
YtTools currentTools();
std::wstring cacheDirW();
std::string u8FromW(const std::wstring& w);
std::wstring wFromU8(const std::string& s);
// 파일 열기 창의 형식 목록: "설명\0패턴\0모든 파일\0*.*\0\0" (설명은 화면 언어로)
std::wstring fileFilter(const char* koLabel, const wchar_t* pattern);
#include <cstdint>
#include <vector>
void setThumbTexture(const std::vector<uint8_t>& bgra, int w, int h);   // UI 스레드: 썸네일 텍스처 교체

// lyrics_win.cpp: HTTPS GET
bool httpGet(const std::wstring& host, const std::wstring& path, std::string& body, int& status);
// thumb_win.cpp: 유튜브 썸네일을 받아 현재 곡이면 텍스처로 (노래방 모드 제목 화면)
void thumbBegin(int queueId, const std::string& ytId, const std::string& userThumb = std::string());
void thumbPreview(int queueId, const std::string& ytId, const std::string& userThumb);   // 곡 정보 창 미리보기
bool thumbCheckImage(const std::wstring& path);
bool imageDecodeFit(const std::wstring& path, int maxW, int maxH, std::vector<uint8_t>& bgra, int& w, int& h);   // 이미지로 읽을 수 있는가
void setMetaThumbTexture(int queueId, const std::vector<uint8_t>& bgra, int w, int h);   // UI 스레드
// 썸네일 찾기: 결과 목록과 작은 그림 (백그라운드). source 0 Apple Music, 1 Deezer, 2 YouTube
void thumbSearchRun(int gen, int source, const std::string& query, const YtTools& tools);
void setThumbSearchTex(int gen, int index, const std::vector<uint8_t>& bgra, int w, int h);   // UI 스레드
// 고른 썸네일의 큰 그림을 받아 cache/thumbs 에 저장 → UI 스레드에서 applyUserThumb
void thumbDownloadPick(int queueId, int gen, std::vector<std::string> urls, bool yt);
void applyUserThumb(int queueId, const std::string& u8path);   // UI 스레드
// 유튜브 검색 결과 썸네일
void searchThumbs(int gen, std::vector<std::string> ids);
void setSearchThumb(const std::string& id, const std::vector<uint8_t>& bgra, int w, int h);   // UI 스레드
int ytsCurrentGen();

// lyrics_win.cpp
struct LyricsSongInfo {
    std::string title, artist, track, uploader, ytId, filePath;
    bool isUrl = false;
    double lenSec = 0;
    std::shared_ptr<const kara::SongAudio> audio;
};
void lyricsBegin(const LyricsSongInfo& info);   // 곡이 바뀔 때 (UI 스레드)
// japanese_win.cpp: 일본어 곡이면 줄마다 한글 독음(루비)을 만든다. 윈도우 한자 분석기를 썼으면 true
namespace kara { struct Lyrics; }
bool buildRubyWindows(kara::Lyrics& L);
