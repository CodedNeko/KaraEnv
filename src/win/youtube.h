// youtube.h — yt-dlp(+Deno) 연동: 도구 찾기/설치, 제목 조회, 오디오·영상 받기
#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <vector>

struct YtTools { std::wstring ytdlp, deno, ffmpeg; };   // ffmpeg: TJ 동영상 배경 (영상 코덱)
YtTools ytFindTools(const std::wstring& toolsDir);

// 공식 GitHub 릴리스에서 yt-dlp.exe 와 deno.exe 를 받아 toolsDir 에 설치
bool ytInstallTools(const std::wstring& toolsDir, std::function<void(const std::string&)> status, std::string& err);

// FFmpeg(영상 코덱 묶음)를 받아 toolsDir\ffmpeg.exe 로 설치 (yt-dlp/FFmpeg-Builds 공식 릴리스, 약 100MB)
bool ffInstall(const std::wstring& toolsDir, std::function<void(const std::string&)> status, std::string& err);

// AI 보컬 분리에 쓰는 파일: ONNX Runtime(Microsoft, MIT) · UVR MDX-Net Inst HQ 3 모델(UVR 팀, MIT)
std::wstring sepOrtDll(const std::wstring& toolsDir);
std::wstring sepModelPath(const std::wstring& toolsDir);
bool sepAiInstalled(const std::wstring& toolsDir);
bool sepVcRuntimeOk();   // ONNX Runtime 이 쓰는 Visual C++ 런타임이 있는가
// 공식 GitHub 릴리스에서 받아 toolsDir\onnxruntime, toolsDir\models 에 둠 (처음 한 번, 약 130MB)
bool sepInstallAi(const std::wstring& toolsDir, std::function<void(const std::string&)> status, std::string& err);

bool ytValidUrl(const std::string& url);

struct YtResult { std::string id, title, artist, track, uploader, audioPath, videoPath; };
// progress(단계 설명, 0..1)
bool ytDownload(const YtTools& tools, const std::string& url, const std::wstring& cacheDir,
                std::function<void(const std::string&, float)> progress, YtResult& out, std::string& err,
                std::atomic<bool>* cancel, bool withVideo = false);   // withVideo: 노래방 모드 배경 '유튜브 영상'일 때

// 유튜브 자막(수동 우선, 없으면 자동 자막)을 받아 VTT 파일 경로들을 돌려줌 (한국어 > 일본어 > 영어 순)
//  isAuto=true 면 유튜브 음성인식(원어) 자막 — 노래에서는 부정확할 수 있음
bool ytSubtitles(const YtTools& tools, const std::string& ytId, const std::wstring& cacheDir, std::vector<std::wstring>& files,
                 bool& isAuto, std::atomic<bool>* cancel);

// 유튜브 검색 (yt-dlp ytsearch, 목록만 빠르게)
struct YtHit { std::string id, title, channel; double dur = 0; long long views = 0; };
bool ytSearch(const YtTools& tools, const std::string& query, int count, std::vector<YtHit>& out, std::string& err, std::atomic<bool>* cancel);
// 재생목록 곡 목록 (yt-dlp --flat-playlist, 최대 maxItems). 못 보는 곡(비공개·삭제)은 avail=false
struct YtListItem { std::string id, title, channel; double dur = 0; bool avail = true; };
bool ytPlaylist(const YtTools& tools, const std::string& listId, int maxItems, std::string& title, std::vector<YtListItem>& out, std::string& err, std::atomic<bool>* cancel);

// 파일 받기 (진행률: "<label> 받는 중… N% (x / y MB)") · zip 풀기 (Windows 기본 tar.exe, Windows 10 1803+)
bool downloadWithProgress(const std::wstring& url, const std::wstring& dest, const std::string& label, std::function<void(const std::string&)> status);
bool extractZip(const std::wstring& zip, const std::wstring& dir);
