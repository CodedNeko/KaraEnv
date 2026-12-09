// video_ff.cpp — 노래방 모드 배경 동영상: ffmpeg.exe 를 파이프로 돌려 BGRA 프레임을 읽음
// 윈도우 영상 코덱(Media Foundation)·오디오 장치를 쓰지 않으므로, 코덱이 없거나 노래방이
// 오디오 장치를 독점해도 영상이 나온다. H.264 · VP9 · AV1 무엇이든 FFmpeg 가 푼다.
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../i18n.h"
#include "video_ff.h"

void appLog(const std::string& msg);   // japanese_win.cpp

namespace {
constexpr double kFps = 30.0;          // ffmpeg 에서 fps 필터로 맞춤 → 프레임 시각 = 시작 + 번호/30
constexpr int kMaxW = 960;             // 배경이라 이 정도면 충분 (파이프·CPU 부담 줄이기)

struct Frame { double t; std::vector<uint8_t> px; };

std::mutex gMx;
std::thread gTh;
std::atomic<bool> gQuit{false};
std::wstring gFfmpeg, gPath;
bool gLoop = false;
// 아래는 gMx 로 보호
int gW = 0, gH = 0;                    // 출력 크기 (0 이면 아직 모름)
double gDur = 0;                       // 길이 (모르면 0)
bool gProbed = false, gFailed = false, gEos = false;
bool gStartReq = false, gRunning = false;
double gReqStart = 0, gCurStart = 0;
long long gReadIdx = 0;
std::deque<Frame> gQ;
HANDLE gProc = nullptr;
double gLastShown = -1;
std::string gStatus;
std::wstring gOpenPath;                // UI 가 연 경로 (path())

std::string u8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0'); WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

// 프로세스 실행: stdout 을 읽을 파이프 (stderr 는 errToOut 이면 같은 파이프, 아니면 버림)
bool spawn(const std::wstring& cmd, bool errToOut, HANDLE& proc, HANDLE& out) {
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 1 << 20)) return false;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{}; si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = wr; si.hStdError = errToOut ? wr : nul; si.hStdInput = nullptr;
    PROCESS_INFORMATION pi{};
    std::wstring cl = cmd;
    const BOOL ok = CreateProcessW(nullptr, &cl[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si, &pi);
    CloseHandle(wr);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) { CloseHandle(rd); return false; }
    CloseHandle(pi.hThread);
    proc = pi.hProcess; out = rd;
    return true;
}

// 영상 크기·길이 알아내기: ffmpeg -i 의 안내 글에서 "Video: … 1280x720" 과 "Duration: 00:03:21.50"
bool probe(int& w, int& h, double& dur, std::string& err) {
    HANDLE proc = nullptr, out = nullptr;
    if (!spawn(L"\"" + gFfmpeg + L"\" -hide_banner -nostdin -i \"" + gPath + L"\"", true, proc, out)) { err = T("ffmpeg 를 실행하지 못함"); return false; }
    std::string text; char buf[4096]; DWORD got = 0;
    while (ReadFile(out, buf, sizeof buf, &got, nullptr) && got > 0 && text.size() < 200000) text.append(buf, got);
    WaitForSingleObject(proc, 3000); CloseHandle(proc); CloseHandle(out);
    w = h = 0; dur = 0;
    const size_t d = text.find("Duration: ");
    if (d != std::string::npos) { int hh = 0, mm = 0; double ss = 0; if (sscanf(text.c_str() + d + 10, "%d:%d:%lf", &hh, &mm, &ss) == 3) dur = hh * 3600 + mm * 60 + ss; }
    size_t v = text.find("Video:");
    if (v == std::string::npos) { err = T("영상 트랙이 없거나 읽을 수 없는 파일"); return false; }
    const size_t eol = text.find('\n', v);
    const std::string line = text.substr(v, eol == std::string::npos ? std::string::npos : eol - v);
    for (size_t i = 0; i + 3 < line.size(); ++i) {   // "숫자x숫자" (둘 다 16 이상)
        if (!isdigit((unsigned char)line[i]) || (i > 0 && isdigit((unsigned char)line[i - 1]))) continue;
        int a = 0, b = 0, n = 0;
        if (sscanf(line.c_str() + i, "%dx%d%n", &a, &b, &n) == 2 && a >= 16 && b >= 16 && a < 10000 && b < 10000) { w = a; h = b; break; }
    }
    if (!w || !h) { err = T("영상 크기를 알 수 없음"); return false; }
    return true;
}

void killProc() {   // gMx 잡은 채로
    if (gProc) { TerminateProcess(gProc, 1); CloseHandle(gProc); gProc = nullptr; }
}

void run() {
    int sw = 0, sh = 0; double dur = 0; std::string err;
    const bool ok = probe(sw, sh, dur, err);
    {
        std::lock_guard<std::mutex> lk(gMx);
        gProbed = true;
        if (!ok) { gFailed = true; gStatus = T("열기 실패: ") + err; appLog("배경 영상(FFmpeg): " + gStatus); return; }
        int ow = std::min(kMaxW, sw) & ~1; int oh = (int)std::lround((double)ow * sh / sw) & ~1;
        gW = std::max(2, ow); gH = std::max(2, oh); gDur = dur;
        char b[256]; snprintf(b, sizeof b, "배경 영상(FFmpeg) 열림: %dx%d → %dx%d, %.0f초", sw, sh, gW, gH, dur); appLog(b);
        gStatus = T("여는 중…");
    }
    HANDLE out = nullptr;
    std::vector<uint8_t> buf;
    while (!gQuit) {
        double start = 0; bool doStart = false;
        {
            std::lock_guard<std::mutex> lk(gMx);
            if (gStartReq) { doStart = true; start = gReqStart; gStartReq = false; killProc(); gQ.clear(); gEos = false; }
        }
        if (doStart) {
            if (out) { CloseHandle(out); out = nullptr; }
            // 반복(내 동영상)은 영상 안 위치만 길이로 나누고, 프레임 시각은 이어지게 둠
            const double inFile = (gLoop && gDur > 1) ? std::fmod(start, gDur) : start;
            char ss[256]; snprintf(ss, sizeof ss, "%.3f", std::max(0.0, inFile));
            wchar_t wss[32]; MultiByteToWideChar(CP_UTF8, 0, ss, -1, wss, 32);
            wchar_t vf[96]; swprintf(vf, 96, L"fps=%d,scale=%d:%d:flags=bilinear", (int)kFps, gW, gH);
            const std::wstring cmd = L"\"" + gFfmpeg + L"\" -hide_banner -loglevel error -nostdin " + (gLoop ? L"-stream_loop -1 " : L"") +
                                     L"-ss " + wss + L" -i \"" + gPath + L"\" -an -sn -dn -vf " + vf + L" -pix_fmt bgra -f rawvideo pipe:1";
            HANDLE proc = nullptr;
            if (!spawn(cmd, false, proc, out)) {
                std::lock_guard<std::mutex> lk(gMx); gFailed = true; gStatus = T("ffmpeg 를 실행하지 못함"); appLog("배경 영상(FFmpeg): " + gStatus); return;
            }
            std::lock_guard<std::mutex> lk(gMx);
            gProc = proc; gRunning = true; gCurStart = start; gReadIdx = 0;
        }
        bool canRead;
        { std::lock_guard<std::mutex> lk(gMx); canRead = gRunning && out && gQ.size() < 6 && !gStartReq; }
        if (!canRead) { std::this_thread::sleep_for(std::chrono::milliseconds(4)); continue; }
        // 한 프레임 = 가로 × 세로 × 4 바이트를 다 읽을 때까지
        const size_t need = (size_t)gW * gH * 4;
        buf.resize(need);
        size_t have = 0; bool eof = false;
        while (have < need) {
            DWORD got = 0;
            if (!ReadFile(out, buf.data() + have, (DWORD)std::min<size_t>(need - have, 1 << 20), &got, nullptr) || got == 0) { eof = true; break; }
            have += got;
        }
        std::lock_guard<std::mutex> lk(gMx);
        if (gStartReq) continue;   // 읽는 사이 다른 곳으로 옮김 → 버림
        if (eof) {
            gRunning = false; gEos = true;
            if (gProc) { CloseHandle(gProc); gProc = nullptr; }
            CloseHandle(out); out = nullptr;
            if (gReadIdx == 0 && !gLoop) { gStatus = T("영상을 풀지 못했어요"); appLog("배경 영상(FFmpeg): 프레임 없음"); }
            continue;
        }
        Frame f; f.t = gCurStart + gReadIdx / kFps; f.px.swap(buf);
        ++gReadIdx;
        gQ.push_back(std::move(f));
    }
    std::lock_guard<std::mutex> lk(gMx);
    killProc();
    if (out) CloseHandle(out);
}
}  // namespace

namespace vff {

void close() {
    gQuit = true;
    { std::lock_guard<std::mutex> lk(gMx); killProc(); }
    if (gTh.joinable()) gTh.join();
    std::lock_guard<std::mutex> lk(gMx);
    gQ.clear(); gW = gH = 0; gDur = 0; gProbed = gFailed = gEos = gStartReq = gRunning = false;
    gLastShown = -1; gStatus.clear(); gOpenPath.clear();
}

void open(const std::wstring& ffmpeg, const std::wstring& p, bool loop) {
    close();
    gQuit = false;
    gFfmpeg = ffmpeg; gPath = p; gLoop = loop; gOpenPath = p;
    gStatus = T("여는 중…");
    gTh = std::thread(run);
}

const std::wstring& path() { return gOpenPath; }

bool frameFor(double vt, std::vector<uint8_t>& bgra, int& w, int& h) {
    std::lock_guard<std::mutex> lk(gMx);
    if (!gProbed || gFailed || !gW) return false;
    auto request = [&](double at) { gReqStart = std::max(0.0, at); gStartReq = true; killProc(); gQ.clear(); gRunning = false; };
    if (!gRunning && !gStartReq && !gEos) { request(vt); return false; }   // 처음
    if (gStartReq) return false;
    if (gQ.empty()) {
        // 풀기가 따라오지 못하거나(멈춤) 크게 옮겼으면 그 자리부터 다시
        const double readT = gCurStart + gReadIdx / kFps;
        if (!gEos && gRunning && (vt > readT + 2.5 || vt < gCurStart - 0.5)) request(vt + 0.3);
        else if (gEos && !gLoop && vt < gCurStart + gReadIdx / kFps - 1.0) request(vt);   // 끝난 뒤 앞으로 돌아감
        return false;
    }
    if (vt < gQ.front().t - 0.6 || vt > gQ.back().t + 2.0) { request(vt + (vt > gQ.back().t ? 0.3 : 0.0)); return false; }
    while (gQ.size() > 1 && gQ[1].t <= vt) gQ.pop_front();
    if (gQ.front().t > vt + 0.02) return false;
    Frame& f = gQ.front();
    if (f.t == gLastShown) return false;
    gLastShown = f.t; w = gW; h = gH;
    bgra.swap(f.px);
    gQ.pop_front();
    char b[256]; snprintf(b, sizeof b, T("재생 중 %dx%d (FFmpeg)"), gW, gH); gStatus = b;
    return true;
}

std::string status() { std::lock_guard<std::mutex> lk(gMx); return gStatus; }

}  // namespace vff
