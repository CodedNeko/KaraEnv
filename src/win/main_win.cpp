// main_win.cpp — KaraEnv 2.0 Windows 진입점
//  오디오(WASAPI 독점/저지연 공유 + 두 번째 출력) · D3D11 + ImGui GUI · 곡/예약/유튜브/녹음/영상 관리
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <imm.h>
#include <commdlg.h>
#include <d3d11.h>
#include <dxgi.h>
#include <mfapi.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <shellapi.h>
#include <shlobj.h>

#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MA_ENABLE_ONLY_SPECIFIC_BACKENDS
#define MA_ENABLE_WASAPI
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include <xmmintrin.h>

#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <functional>
#include <memory>

#include "../app.h"
#include "../gui.h"
#include "../platform.h"
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include "media.h"
void appLog(const std::string& msg);   // japanese_win.cpp
#include "youtube.h"
#include "video_ff.h"
#include "winapp.h"
#include "updater.h"
#include "../katakana.h"
#include "../vocal_sep.h"
#include "remote_server.h"
#include "../yt_link.h"
#include "../version.h"
#include "../i18n.h"

namespace fs = std::filesystem;
using namespace kara;

App g;

// =====================================================================  유틸
static std::wstring W(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0'); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n); return w;
}
static std::string U(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0'); WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr); return s;
}
fs::path plat::dataDir() {
    static fs::path d;
    if (d.empty()) { wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH); d = fs::path(p).parent_path(); }
    return d;
}
fs::path plat::u8path(const std::string& s) { return fs::path(W(s)); }
std::string u8FromW(const std::wstring& w) { return U(w); }
std::wstring wFromU8(const std::string& s) { return W(s); }
std::wstring cacheDirW() { return (plat::dataDir() / L"cache").wstring(); }
std::string plat::toU8(const fs::path& p) { return U(p.wstring()); }
double act::now() {
    static const auto t0 = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

// 백그라운드 → UI 스레드 작업 전달
static std::mutex gUiMx;
static std::vector<std::function<void()>> gUiTasks;
void postUi(std::function<void()> f) { std::lock_guard<std::mutex> lk(gUiMx); gUiTasks.push_back(std::move(f)); }
static void runUiTasks() {
    std::vector<std::function<void()>> t;
    { std::lock_guard<std::mutex> lk(gUiMx); t.swap(gUiTasks); }
    for (auto& f : t) f();
}

// =====================================================================  오디오 엔진
static VoiceEngine gVoice;
static Player gPlayer;
static Recorder gRec;
static Out2Bridge gOut2;

static ma_context gCtx;
static ma_device gDev, gDev2;
static bool gDevOpen = false, gDev2Open = false;
static std::vector<ma_device_id> gCapIds, gPbIds;
static std::atomic<uint64_t> gCbCount{0};
static std::atomic<float> gLoad{0}, gOutPk{0};
static std::atomic<uint32_t> gLastFrames{0};
static std::atomic<bool> gLost{false};

static void audioCallback(ma_device* dev, void* pOut, const void* pIn, ma_uint32 n) {
    _mm_setcsr(_mm_getcsr() | 0x8040);  // FTZ/DAZ
    const auto t0 = std::chrono::steady_clock::now();
    float* out = (float*)pOut;
    const float* in = (const float*)pIn;
    static float vb[2 * 1024], mb[2 * 1024], ob[2 * 1024];
    const float mrG = dbToLin(g.p.mrDb.load(RLX));
    const bool o2 = gOut2.enabled.load(RLX);
    const int o2src = g.p.out2Source.load(RLX);
    const float o2g = dbToLin(g.p.out2Db.load(RLX));
    float pk = 0;
    for (uint32_t off = 0; off < n; off += 1024) {
        const uint32_t m = std::min<uint32_t>(1024, n - off);
        gVoice.process(in ? in + off : nullptr, vb, m, g.p);
        gPlayer.render(mb, m, mrG);
        float* o = out + 2 * off;
        for (uint32_t i = 0; i < 2 * m; ++i) {
            o[i] = softClip(vb[i] + mb[i]);
            pk = std::max(pk, std::fabs(o[i]));
        }
        gRec.push(mb, vb, m);
        if (o2) {
            for (uint32_t i = 0; i < 2 * m; ++i) ob[i] = (o2src == 1 ? vb[i] : o2src == 2 ? mb[i] : o[i]) * o2g;
            gOut2.push(ob, m);
        }
    }
    if (pk > gOutPk.load(RLX)) gOutPk.store(pk, RLX);
    const double used = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const float load = (float)(used / (n / (double)dev->sampleRate));
    if (load > gLoad.load(RLX)) gLoad.store(load, RLX);
    gLastFrames.store(n, RLX);
    gCbCount.fetch_add(1, std::memory_order_release);
}
static void out2Callback(ma_device*, void* pOut, const void*, ma_uint32 n) { gOut2.pull((float*)pOut, n); }
static void notifyCallback(const ma_device_notification* nt) {
    if (nt->type == ma_device_notification_type_stopped && nt->pDevice == &gDev) gLost = true;
}

struct PeriodInfo { double minMs = 0; uint32_t mixRate = 0; bool ok = false; };
static PeriodInfo queryPeriod(const ma_device_id* id) {
    PeriodInfo r;
    IMMDeviceEnumerator* en = nullptr; IMMDevice* d = nullptr; IAudioClient* ac = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&en))) return r;
    HRESULT hr = en->GetDevice((LPCWSTR)id->wasapi, &d);
    if (SUCCEEDED(hr)) hr = d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&ac);
    if (SUCCEEDED(hr)) {
        REFERENCE_TIME def = 0, mn = 0;
        if (SUCCEEDED(ac->GetDevicePeriod(&def, &mn))) { r.minMs = mn / 1e4; r.ok = true; }
        WAVEFORMATEX* wf = nullptr;
        if (SUCCEEDED(ac->GetMixFormat(&wf)) && wf) { r.mixRate = wf->nSamplesPerSec; CoTaskMemFree(wf); }
    }
    if (ac) ac->Release();
    if (d) d->Release();
    en->Release();
    return r;
}

static void enumerateDevices() {
    ma_device_info *pbs = nullptr, *caps = nullptr; ma_uint32 npb = 0, ncap = 0;
    g.inDevs.clear(); g.outDevs.clear(); gCapIds.clear(); gPbIds.clear();
    if (ma_context_get_devices(&gCtx, &pbs, &npb, &caps, &ncap) != MA_SUCCESS) return;
    for (ma_uint32 i = 0; i < ncap; ++i) { g.inDevs.push_back(caps[i].name); gCapIds.push_back(caps[i].id); }
    for (ma_uint32 i = 0; i < npb; ++i) { g.outDevs.push_back(pbs[i].name); gPbIds.push_back(pbs[i].id); }
    auto def = [&](ma_device_info* l, ma_uint32 n) { for (ma_uint32 i = 0; i < n; ++i) if (l[i].isDefault) return (int)i; return 0; };
    g.selIn = std::clamp(g.selIn, 0, std::max(0, (int)ncap - 1));
    g.selOut = std::clamp(g.selOut, 0, std::max(0, (int)npb - 1));
    g.selOut2 = std::clamp(g.selOut2, 0, std::max(0, (int)npb - 1));
    (void)def;
}
static int findByName(const std::vector<std::string>& v, const std::string& name, bool capture) {
    for (size_t i = 0; i < v.size(); ++i) if (v[i] == name) return (int)i;
    ma_device_info *pbs = nullptr, *caps = nullptr; ma_uint32 npb = 0, ncap = 0;
    ma_context_get_devices(&gCtx, &pbs, &npb, &caps, &ncap);
    ma_device_info* l = capture ? caps : pbs; const ma_uint32 n = capture ? ncap : npb;
    for (ma_uint32 i = 0; i < n; ++i) if (l[i].isDefault) return (int)i;
    return 0;
}

static bool tryOpen(const ma_device_id* cap, const ma_device_id* pb, ma_share_mode cm, ma_share_mode pm, uint32_t period) {
    ma_device_config c = ma_device_config_init(ma_device_type_duplex);
    c.capture.pDeviceID = cap; c.capture.format = ma_format_f32; c.capture.channels = 1; c.capture.shareMode = cm;
    c.playback.pDeviceID = pb; c.playback.format = ma_format_f32; c.playback.channels = 2; c.playback.shareMode = pm;
    c.sampleRate = 0;
    c.periodSizeInFrames = period;
    c.periods = (cm == ma_share_mode_exclusive || pm == ma_share_mode_exclusive) ? 1 : 2;
    c.performanceProfile = ma_performance_profile_low_latency;
    c.noPreSilencedOutputBuffer = MA_TRUE; c.noClip = MA_TRUE; c.noFixedSizedCallback = MA_TRUE;
    c.wasapi.noAutoConvertSRC = MA_TRUE; c.wasapi.noDefaultQualitySRC = MA_TRUE;
    c.wasapi.usage = ma_wasapi_usage_pro_audio;
    c.dataCallback = audioCallback; c.notificationCallback = notifyCallback;
    return ma_device_init(&gCtx, &c, &gDev) == MA_SUCCESS;
}

// VOCAL EFFECT 꺼짐: 마이크 없이 출력만 (반주 재생)
static bool tryOpenPlayback(const ma_device_id* pb, ma_share_mode pm, uint32_t period) {
    ma_device_config c = ma_device_config_init(ma_device_type_playback);
    c.playback.pDeviceID = pb; c.playback.format = ma_format_f32; c.playback.channels = 2; c.playback.shareMode = pm;
    c.sampleRate = 0;
    c.periodSizeInFrames = period;
    c.periods = pm == ma_share_mode_exclusive ? 1 : 2;
    c.performanceProfile = ma_performance_profile_low_latency;
    c.noPreSilencedOutputBuffer = MA_TRUE; c.noClip = MA_TRUE; c.noFixedSizedCallback = MA_TRUE;
    c.wasapi.noAutoConvertSRC = MA_TRUE; c.wasapi.noDefaultQualitySRC = MA_TRUE;
    c.dataCallback = audioCallback; c.notificationCallback = notifyCallback;
    return ma_device_init(&gCtx, &c, &gDev) == MA_SUCCESS;
}

// 오디오 콜백이 최소 n번 더 돌 때까지 대기 (공유 자원 교체 전)
static void waitCallbacks(int n) {
    if (!gDevOpen) return;
    const uint64_t s = gCbCount.load();
    for (int i = 0; i < 100 && gCbCount.load() < s + n; ++i) Sleep(2);
}
static void closeOut2() {
    gOut2.enabled = false;
    waitCallbacks(2);
    if (gDev2Open) { ma_device_uninit(&gDev2); gDev2Open = false; }
    g.st.out2Ok = false;
}
static void openOut2() {
    closeOut2();
    if (!g.p.out2On.load() || !gDevOpen || gPbIds.empty()) return;
    const int idx = std::clamp(g.selOut2, 0, (int)gPbIds.size() - 1);
    if (idx == g.selOut && g.st.modeText.find("독점") != std::string::npos) { g.notify(T("두 번째 출력이 첫 번째 출력과 같은 장치입니다 (독점 모드)")); return; }
    ma_device_config c = ma_device_config_init(ma_device_type_playback);
    c.playback.pDeviceID = &gPbIds[idx]; c.playback.format = ma_format_f32; c.playback.channels = 2;
    c.sampleRate = 0; c.dataCallback = out2Callback;
    c.performanceProfile = ma_performance_profile_low_latency;
    if (ma_device_init(&gCtx, &c, &gDev2) != MA_SUCCESS) { g.notify(T("두 번째 출력 장치를 열 수 없습니다")); return; }
    gDev2Open = true;
    gOut2.prepare(gDev.sampleRate, gDev2.sampleRate);
    gOut2.enabled = true;
    if (ma_device_start(&gDev2) != MA_SUCCESS) { closeOut2(); g.notify(T("두 번째 출력 시작 실패")); return; }
    g.st.out2Ok = true; g.st.out2Name = g.outDevs[idx];
}

static void reloadCurrentSong();
static void stopRecording();
static void openAudio() {
    if (g.recording) stopRecording();
    closeOut2();
    if (gDevOpen) { ma_device_uninit(&gDev); gDevOpen = false; }
    g.st.deviceOk = false;
    const bool mic = g.karaoke && !gCapIds.empty();
    if (gPbIds.empty() || (g.karaoke && gCapIds.empty())) { g.notify(gPbIds.empty() ? T("오디오 장치를 찾을 수 없습니다") : T("마이크를 찾을 수 없어 반주만 재생합니다")); if (gPbIds.empty()) return; }
    const ma_device_id* cap = mic ? &gCapIds[std::clamp(g.selIn, 0, (int)gCapIds.size() - 1)] : nullptr;
    const ma_device_id* pb = &gPbIds[std::clamp(g.selOut, 0, (int)gPbIds.size() - 1)];
    PeriodInfo cp = mic ? queryPeriod(cap) : PeriodInfo(), pp = queryPeriod(pb);
    const uint32_t rate = pp.mixRate ? pp.mixRate : 48000;
    const double minMs = std::max(cp.ok ? cp.minMs : 3.0, pp.ok ? pp.minMs : 3.0);
    const uint32_t exPeriod = (uint32_t)std::ceil(minMs * rate / 1000.0);
    const ma_share_mode EX = ma_share_mode_exclusive, SH = ma_share_mode_shared;
    bool ok = false;
    if (!mic) {   // VOCAL EFFECT 꺼짐: 마이크를 열지 않음
        if (g.wantExclusive && (ok = tryOpenPlayback(pb, EX, exPeriod))) g.st.modeText = "독점";
        if (!ok && (ok = tryOpenPlayback(pb, SH, 0))) g.st.modeText = g.wantExclusive ? "공유(독점 실패)" : "공유";
    } else {
        if (g.wantExclusive) {
            if ((ok = tryOpen(cap, pb, EX, EX, exPeriod))) g.st.modeText = "독점";
            else if ((ok = tryOpen(cap, pb, SH, EX, exPeriod))) g.st.modeText = "출력 독점";
        }
        if (!ok && (ok = tryOpen(cap, pb, SH, SH, 1))) g.st.modeText = g.wantExclusive ? "공유(독점 실패)" : "공유";
    }
    if (!ok) { g.notify(T("오디오 장치를 열 수 없습니다. 설정에서 다른 장치를 골라 주세요."), 6); return; }
    gDevOpen = true; gLost = false;
    const uint32_t oldSr = g.st.sr;
    g.st.sr = gDev.sampleRate;
    const double capP = mic ? gDev.capture.internalPeriodSizeInFrames * 1000.0 / std::max(1u, gDev.capture.internalSampleRate) : 0.0;
    double pbBuf = gDev.wasapi.actualBufferSizeInFramesPlayback * 1000.0 / gDev.playback.internalSampleRate;
    if (gDev.playback.shareMode == EX) pbBuf *= 2;
    g.st.estLatencyMs = capP + pbBuf;
    g.st.inName = mic ? g.inDevs[g.selIn] : std::string(); g.st.outName = g.outDevs[g.selOut];
    gVoice.prepare((float)gDev.sampleRate, g.p);  // 장치 정지 상태에서 할당
    gRec.prepare(gDev.sampleRate);
    if (ma_device_start(&gDev) != MA_SUCCESS) { ma_device_uninit(&gDev); gDevOpen = false; g.notify(T("오디오 시작 실패")); return; }
    g.st.deviceOk = true;
    openOut2();
    if (oldSr != g.st.sr && g.song.loaded) reloadCurrentSong();
}

// =====================================================================  곡 관리
static std::shared_ptr<const SongAudio> gSrc;     // 현재 곡 원본
static std::unique_ptr<StretchJob> gJob;          // 키/템포 처리 중 작업
struct Retired { Track* t = nullptr; std::unique_ptr<StretchJob> job; uint64_t stamp = 0; std::shared_ptr<const SongAudio> src; };
static std::vector<Retired> gRetired;
static std::thread gLoader;
static std::atomic<bool> gLoaderCancel{false};
static std::wstring gCurAudio, gCurVideo;   // gCurVideo: 지금 곡의 유튜브 영상 (노래방 모드 배경)

static void retire(Track* t, std::unique_ptr<StretchJob> job) {
    if (job) job->cancelAndJoin();
    Retired r; r.t = t; r.job = std::move(job); r.stamp = gCbCount.load() + 3; r.src = gSrc;
    gRetired.push_back(std::move(r));
}
static void collectRetired() {
    const uint64_t c = gCbCount.load();
    for (size_t i = 0; i < gRetired.size();) {
        if (c >= gRetired[i].stamp || !gDevOpen) { delete gRetired[i].t; gRetired.erase(gRetired.begin() + i); }
        else ++i;
    }
}
static void swapTrack(Track* nt, uint64_t pos) {
    Track* old = gPlayer.track.exchange(nt);
    gPlayer.pos = pos;
    retire(old, nullptr);
}

static void finalizeScore() {
    // 곡이 끝났으면 남은 가사 단위까지 판정, 도중에 바꿨으면 지금까지만
    g.scorer.finishAll(gPlayer.ended ? 1e9 : g.song.posSec - g.lyrics.offset);
    const bool enough = g.scorer.hasBeat() ? g.scorer.countedUnits() >= 8 : g.scorer.voicedSec > 8.0;
    if (g.scoring && g.scorer.started() && enough) {
        g.finalScoreF = g.scorer.finalScoreF(g.scoreMode, (uint32_t)(g.song.queueId * 7919 + (int)(act::now() * 1000)));
        g.finalScore = (int)std::lround(g.finalScoreF);
        g.finalTiming = g.scorer.timing(); g.finalPitch = g.scorer.pitch(); g.finalLines = g.scorer.linesSung();
    }
    g.scoring = false;
}

static std::string safeName(std::string s) {
    for (char& c : s) if (strchr("\\/:*?\"<>|\t\r\n", c)) c = ' ';
    // UTF-8 경계를 지키며 40바이트 근처로 자르기
    if (s.size() > 40) { size_t n = 40; while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) --n; s = s.substr(0, n); }
    while (!s.empty() && (s.back() == ' ' || s.back() == '.')) s.pop_back();
    return s.empty() ? T("곡") : s;
}
static fs::path recDir() { fs::path d = plat::dataDir() / L"Recordings"; std::error_code ec; fs::create_directories(d, ec); return d; }

void act::refreshRecordings() {
    g.recordings.clear();
    std::error_code ec;
    std::vector<std::pair<fs::file_time_type, RecFile>> v;
    for (auto& e : fs::directory_iterator(recDir(), ec)) {
        if (e.path().extension() != L".wav") continue;
        RecFile r; r.name = U(e.path().stem().wstring()); r.path = U(e.path().wstring()); r.bytes = e.file_size(ec);
        uint32_t sr = 48000;
        if (FILE* f = _wfopen(e.path().c_str(), L"rb")) { fseek(f, 24, SEEK_SET); if (fread(&sr, 4, 1, f) != 1 || !sr) sr = 48000; fclose(f); }
        r.seconds = r.bytes > 44 ? (r.bytes - 44) / (sr * 8.0) : 0;
        v.push_back({e.last_write_time(ec), r});
    }
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first > b.first; });
    for (auto& x : v) g.recordings.push_back(x.second);
}

static void startRecording() {
    if (!gDevOpen) { g.notify(T("오디오 장치가 열려 있지 않습니다")); return; }
    char ts[256]; time_t t = time(nullptr); strftime(ts, sizeof ts, "%Y-%m-%d %H-%M-%S", localtime(&t));
    const std::string base = std::string(ts) + " " + safeName(g.song.loaded ? g.song.title : T("녹음"));
    const float syncMs = g.p.recSyncMs.load() < 0 ? (float)g.st.estLatencyMs : g.p.recSyncMs.load();
    const uint32_t syncFrames = (uint32_t)(syncMs * 0.001f * g.st.sr);
    if (gRec.start(recDir() / W(base + T(" 믹스.wav")), recDir() / W(base + T(" 보컬.wav")), syncFrames)) {
        g.recording = true; g.lastRecName = base; g.notify(T("녹음 시작"));
    } else g.notify(T("녹음 파일을 만들 수 없습니다"));
}
static void stopRecording() {
    if (!g.recording) return;
    gRec.stop(); g.recording = false;
    act::refreshRecordings();
    g.notify(T("녹음 저장됨: ") + g.lastRecName);
}
void act::toggleRecord() { if (g.recording) stopRecording(); else startRecording(); }
void act::openRecFolder() { ShellExecuteW(nullptr, L"open", recDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL); }
void act::openRecording(const std::string& p) { ShellExecuteW(nullptr, L"open", W(p).c_str(), nullptr, nullptr, SW_SHOWNORMAL); }
void act::openCacheFolder() {
    fs::path d = plat::dataDir() / L"cache"; std::error_code ec; fs::create_directories(d, ec);
    ShellExecuteW(nullptr, L"open", d.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

static void releaseThumb();
// 디코딩 완료 → UI 스레드에서 곡 설치
static void retryPendingDeletes();
static void installSong(int queueId, std::string title, std::shared_ptr<SongAudio> src, SongAnalysis an, std::wstring videoPath, double startSec) {
    gCurVideo = videoPath;
    const bool sameSong = g.song.loaded && g.song.queueId == queueId;
    finalizeScore();
    Track* old = gPlayer.track.exchange(nullptr);
    retire(old, std::move(gJob));
    gSrc = src;
    gPlayer.track = Track::fromSource(src);
    gPlayer.pos = (uint64_t)(std::max(0.0, startSec) * src->sr);
    gPlayer.ended = false; gPlayer.playing = true;
    auto& s = g.song;
    s.loaded = true; s.loading = false; s.playing = true; s.title = title; s.queueId = queueId;
    s.lenSec = src->frames / (double)src->sr; s.posSec = startSec; s.mrKey = 0; s.tempo = 1.0f; s.procProgress = 1.0f;
    s.analyzed = an.valid; s.bpm = an.bpm; s.keyRoot = an.keyRoot; s.keyMinor = an.minor;
    gVoice.songKeyValid = an.valid; gVoice.songKeyRoot = an.keyRoot; gVoice.songKeyMinor = an.minor ? 1 : 0; gVoice.mrKeyShift = 0;
    g.songScale.root = an.keyRoot; g.songScale.type = an.minor ? SCALE_MINOR : SCALE_MAJOR;
    if (!an.valid) g.songScale.type = SCALE_CHROMATIC;
    if (an.valid) g.p.echoBpm = an.bpm;
    g.scorer.reset(); g.scoring = true; g.finalScore = -1;
    retryPendingDeletes();
    if (!sameSong) releaseThumb();
    if (g.autoRecord && !g.recording) startRecording();
    // 가사 찾기 (같은 곡을 다시 불러온 경우는 유지)
    if (!sameSong || !g.lyrics.data) {
        LyricsSongInfo li; std::string userThumb;
        {
            std::lock_guard<std::mutex> lk(g.qmx);
            for (auto& q : g.queue) if (q.id == queueId) {
                li.title = q.title; li.artist = q.metaArtist; li.track = q.metaTrack; li.uploader = q.uploader;
                userThumb = q.userThumb;
                if (q.hasUserMeta()) {   // 사용자가 고친 곡 정보로 가사를 찾음
                    li.title = q.displayTitle();
                    if (!q.userTitle.empty()) li.track = q.userTitle;
                    if (!q.userArtist.empty()) li.artist = q.userArtist;
                }
                li.ytId = q.ytId; li.isUrl = q.isUrl; li.filePath = q.isUrl ? std::string() : q.audioPath;
                if (q.isUrl && li.ytId.empty()) {  // 예전 버전에서 받은 항목: 캐시 파일 이름에서 ID 복원
                    const std::string fn = U(fs::path(W(q.audioPath)).filename().wstring());
                    const size_t d = fn.find(".audio.");
                    if (d != std::string::npos) li.ytId = fn.substr(0, d);
                }
            }
        }
        if (li.title.empty()) li.title = title;
        li.lenSec = s.lenSec; li.audio = src;
        lyricsBegin(li);
        if (!sameSong || !g.song.thumbTex) thumbBegin(queueId, li.ytId, userThumb);
    }
}

static std::wstring ffmpegPathNow();
// 음원 읽기: Windows 기본 코덱(Media Foundation)으로 못 읽는 형식(webm·opus 등)은 FFmpeg 로 wav 로 바꿔서 다시 읽음
static bool decodeAudioAny(const std::wstring& path, uint32_t sr, std::vector<float>& pcm, uint64_t& frames, std::string& err, std::atomic<bool>* cancel) {
    if (decodeAudioFile(path, sr, pcm, frames, err, cancel)) return true;
    if (cancel && cancel->load()) return false;
    const std::string first = err;
    const std::wstring ff = ffmpegPathNow();
    if (ff.empty()) { appLog("음원 읽기 실패 (" + U(path) + "): " + first); return false; }
    std::error_code ec;
    const fs::path dir = plat::dataDir() / L"cache"; fs::create_directories(dir, ec);
    const fs::path out = dir / (fs::path(path).stem().wstring() + L".decoded.wav");
    if (!(fs::exists(out, ec) && fs::file_size(out, ec) > 1024 && fs::last_write_time(out, ec) >= fs::last_write_time(fs::path(path), ec))) {
        std::wstring cmd = L"\"" + ff + L"\" -hide_banner -nostdin -loglevel error -y -i \"" + path + L"\" -vn -ac 2 -c:a pcm_s16le \"" + out.wstring() + L"\"";
        STARTUPINFOW si{}; si.cb = sizeof si; PROCESS_INFORMATION pi{};
        if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si, &pi)) {
            appLog("음원 읽기 실패 (" + U(path) + "): " + first + " · FFmpeg 를 실행하지 못함"); return false;
        }
        CloseHandle(pi.hThread);
        while (WaitForSingleObject(pi.hProcess, 100) == WAIT_TIMEOUT) if (cancel && cancel->load()) { TerminateProcess(pi.hProcess, 1); break; }
        DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code); CloseHandle(pi.hProcess);
        if (cancel && cancel->load()) { fs::remove(out, ec); return false; }
        if (code != 0) { fs::remove(out, ec); err = first; appLog("음원 읽기 실패 (" + U(path) + "): " + first + " · FFmpeg 변환도 실패"); return false; }
    }
    std::string e2;
    if (decodeAudioFile(out.wstring(), sr, pcm, frames, e2, cancel)) { appLog("음원을 FFmpeg 로 바꿔 읽음: " + U(path)); return true; }
    err = first; appLog("음원 읽기 실패 (" + U(path) + "): " + first + " / " + e2);
    return false;
}
static void loadSong(const QueueItem& it, double startSec = 0) {
    if (!gDevOpen) { g.notify(T("오디오 장치를 먼저 열어 주세요 (설정)")); return; }
    gLoaderCancel = true;
    if (gLoader.joinable()) gLoader.join();
    gLoaderCancel = false;
    g.song.loading = true; g.song.loadMsg = T("불러오는 중: ") + it.displayTitle();
    std::wstring audio = W(it.playPath());   // 보컬을 뺀 반주가 있으면 그것 (원본은 그대로 둠)
    { std::error_code ec; if (!fs::exists(audio, ec)) audio = W(it.audioPath); }
    std::wstring video = W(it.videoPath);
    if (video.empty() && !it.isUrl) {   // 영상 파일로 넣은 곡은 그 파일의 영상을 씀 (FFmpeg)
        std::wstring ext = fs::path(W(it.audioPath)).extension().wstring(); for (auto& c : ext) c = towlower(c);
        for (const wchar_t* v : {L".mp4", L".mkv", L".webm", L".mov", L".avi", L".m4v", L".wmv", L".flv", L".ts", L".mpg", L".mpeg"}) if (ext == v) video = audio;
    }
    gCurAudio = audio;
    const uint32_t sr = g.st.sr; const int id = it.id; const std::string title = it.displayTitle();
    gLoader = std::thread([=] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        auto src = std::make_shared<SongAudio>(); src->sr = sr;
        std::string err;
        const bool ok = decodeAudioAny(audio, sr, src->pcm, src->frames, err, &gLoaderCancel);
        CoUninitialize();
        if (gLoaderCancel) return;
        if (!ok) { postUi([=] { g.song.loading = false; g.notify(T("재생할 수 없음: ") + err, 5); }); return; }
        postUi([] { g.song.loadMsg = T("분석 중…"); });
        SongAnalysis an = analyzeSong(*src);
        if (gLoaderCancel) return;
        postUi([=] { installSong(id, title, src, an, video, startSec); });
    });
}
static void reloadCurrentSong() {
    std::lock_guard<std::mutex> lk(g.qmx);
    for (auto& q : g.queue) if (q.id == g.song.queueId) { QueueItem c = q; postUi([c] { loadSong(c, g.song.posSec); }); return; }
}

void act::playQueue(int id) {
    g.tj.nextAt = 0;
    QueueItem it;
    {
        std::lock_guard<std::mutex> lk(g.qmx);
        auto f = std::find_if(g.queue.begin(), g.queue.end(), [&](const QueueItem& q) { return q.id == id; });
        if (f == g.queue.end()) return;
        it = *f;
    }
    if (it.st != QueueItem::Ready) { g.notify(it.st == QueueItem::Failed ? T("이 곡은 받지 못했습니다: ") + it.err : T("아직 준비 중입니다")); return; }
    loadSong(it);
}
static int gNextId = 1000;
void act::addUrl(const std::string& url0, const std::string& title, int sep, bool fromRemote) {
    std::string url = url0;
    while (!url.empty() && isspace((unsigned char)url.back())) url.pop_back();
    while (!url.empty() && isspace((unsigned char)url.front())) url.erase(url.begin());
    if (!ytValidUrl(url)) { g.notify(T("http로 시작하는 유튜브 링크를 붙여 넣어 주세요")); return; }
    // 유튜브 링크 정리: 공유 링크의 ?si= · &t= · &list= 같은 덧붙은 값을 버리고 영상 ID 만 남김 (yt-dlp 가 재생목록 전체를 보거나 엉뚱한 곡을 받지 않게)
    const ytlink::Link L = ytlink::parse(url);
    if (L.playlistOnly()) { act::playlistOpen(L.listId, fromRemote, sep); return; }   // 재생목록: 곡을 골라 예약
    if (L.youtube && !L.videoId.empty()) url = ytlink::videoUrl(L.videoId);
    else if (L.youtube) { g.notify(T("유튜브 링크에서 영상을 찾지 못했어요")); return; }
    QueueItem it; it.id = ++gNextId; it.isUrl = true; it.source = url; it.title = title.empty() ? url : title; it.st = QueueItem::Waiting; it.sepWant = sep;
    { std::lock_guard<std::mutex> lk(g.qmx); g.queue.push_back(it); }
    if (g.ytdlpFound || g.toolsBusy) g.notify(g.ytdlpFound ? T("예약됨 · 받는 중") : T("예약됨 · 유튜브 도구를 받는 중이에요"), 5);
    else {   // 처음 유튜브를 쓸 때 도구(yt-dlp · Deno)를 공식 GitHub 릴리스에서 받아 둠 → 끝나면 이어서 받음
        g.notify(T("예약됨 · 유튜브 도구를 처음 한 번 받는 중이에요 (1~2분)"), 6);
        act::installTools();
    }
    saveSettings();
}
void act::addFiles() {
    std::vector<wchar_t> buf(32768, 0);
    OPENFILENAMEW ofn{}; ofn.lStructSize = sizeof ofn;
    const std::wstring filter = fileFilter(T("음악·영상 파일"), L"*.mp3;*.m4a;*.aac;*.wav;*.flac;*.ogg;*.wma;*.mp4;*.mkv;*.mov;*.webm;*.avi");
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = buf.data(); ofn.nMaxFile = (DWORD)buf.size();
    ofn.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return;
    std::vector<std::string> files;
    std::wstring first = buf.data();
    const wchar_t* p = buf.data() + first.size() + 1;
    if (!*p) files.push_back(U(first));
    else while (*p) { files.push_back(U(first + L"\\" + p)); p += wcslen(p) + 1; }
    act::addFilePaths(files);
}
void act::addFilePaths(const std::vector<std::string>& u8files) {
    std::vector<std::wstring> files;
    for (auto& f : u8files) files.push_back(W(f));
    int added = 0;
    for (auto& f : files) {
        QueueItem it; it.id = ++gNextId; it.isUrl = false; it.source = U(f); it.audioPath = U(f);
        it.title = U(fs::path(f).stem().wstring()); it.st = QueueItem::Ready;
        std::lock_guard<std::mutex> lk(g.qmx); g.queue.push_back(it); ++added;
    }
    if (added && !g.song.loaded && !g.song.loading) { int id; { std::lock_guard<std::mutex> lk(g.qmx); id = g.queue[g.queue.size() - added].id; } act::playQueue(id); }
    else if (added) { char b[256]; snprintf(b, sizeof b, T("예약 목록에 %d곡을 추가했어요"), added); g.notify(b); }
    saveSettings();
}

void act::setSongMeta(int queueId, const std::string& title0, const std::string& artist0, bool refindLyrics) {
    auto tr = [](std::string s) {
        for (char& c : s) if (c == '\t' || c == '\n' || c == '\r') c = ' ';
        while (!s.empty() && s.back() == ' ') s.pop_back();
        size_t a = 0; while (a < s.size() && s[a] == ' ') ++a;
        return s.substr(a);
    };
    const std::string title = tr(title0), artist = tr(artist0);
    QueueItem copy; bool found = false;
    {
        std::lock_guard<std::mutex> lk(g.qmx);
        for (auto& q : g.queue) if (q.id == queueId) { q.userTitle = title; q.userArtist = artist; copy = q; found = true; break; }
    }
    if (!found) return;
    saveSettings();
    if (queueId == g.song.queueId && g.song.loaded) {
        g.song.title = copy.displayTitle();
        if (refindLyrics) {
            act::lyricsRefind(copy.hasUserMeta() ? copy.userTitle : copy.metaTrack, copy.hasUserMeta() ? copy.userArtist : copy.metaArtist, copy.displayTitle());
            g.notify(T("곡 정보를 고치고 가사를 다시 찾는 중이에요"));
            return;
        }
    }
    g.notify(copy.hasUserMeta() ? T("곡 정보를 고쳤어요") : T("곡 정보를 자동으로 되돌렸어요"));
}

// ------------------------------------------------------------------ 탐색기에서 끌어 놓기
static const wchar_t* kAudioExt[] = {L".mp3", L".m4a", L".aac", L".wav", L".flac", L".ogg", L".opus", L".wma", L".mp4", L".mkv", L".mov", L".webm", L".avi", L".m4v"};
static const wchar_t* kLyricsExt[] = {L".lrc", L".srt", L".ass", L".ssa", L".vtt", L".txt"};
static const wchar_t* kImageExt[] = {L".jpg", L".jpeg", L".png", L".bmp", L".gif", L".webp"};
static int dropKind(const std::wstring& path) {   // 1 음악·영상, 2 가사, 3 이미지(곡 정보 창의 썸네일), 0 기타
    std::wstring e = fs::path(path).extension().wstring(); for (auto& c : e) c = towlower(c);
    for (auto x : kAudioExt) if (e == x) return 1;
    for (auto x : kLyricsExt) if (e == x) return 2;
    for (auto x : kImageExt) if (e == x) return 3;
    return 0;
}
struct DropTarget : IDropTarget {
    HWND hwnd; LONG refs = 1;
    std::vector<std::wstring> files;
    explicit DropTarget(HWND h) : hwnd(h) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_IDropTarget) { *ppv = static_cast<IDropTarget*>(this); AddRef(); return S_OK; }
        *ppv = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs); }
    ULONG STDMETHODCALLTYPE Release() override { const LONG r = InterlockedDecrement(&refs); if (!r) delete this; return r; }
    void readFiles(IDataObject* obj) {
        files.clear();
        FORMATETC fe = {CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        STGMEDIUM sm{};
        if (!obj || FAILED(obj->GetData(&fe, &sm))) return;
        if (HDROP hd = (HDROP)GlobalLock(sm.hGlobal)) {
            const UINT n = DragQueryFileW(hd, 0xFFFFFFFF, nullptr, 0);
            for (UINT i = 0; i < n; ++i) {
                const UINT len = DragQueryFileW(hd, i, nullptr, 0);
                std::wstring f(len, L'\0'); DragQueryFileW(hd, i, f.data(), len + 1);
                files.push_back(f);
            }
            GlobalUnlock(sm.hGlobal);
        }
        ReleaseStgMedium(&sm);
    }
    DWORD effect(POINTL pt) {
        POINT p{pt.x, pt.y}; ScreenToClient(hwnd, &p);
        g.drop.x = (float)p.x; g.drop.y = (float)p.y;
        const bool lyricsOk = g.drop.nLyrics > 0 && (g.song.loaded || g.drop.nAudio > 0);
        const bool imageOk = g.drop.nImage > 0 && guiMetaEditingId() >= 0;
        return (g.drop.nAudio > 0 || lyricsOk || imageOk) ? DROPEFFECT_COPY : DROPEFFECT_NONE;
    }
    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* obj, DWORD, POINTL pt, DWORD* eff) override {
        readFiles(obj);
        g.drop = App::DropUI(); g.drop.active = true;
        for (auto& f : files) { const int k = dropKind(f); (k == 1 ? g.drop.nAudio : k == 2 ? g.drop.nLyrics : k == 3 ? g.drop.nImage : g.drop.nOther)++; }
        *eff = effect(pt);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL pt, DWORD* eff) override { *eff = effect(pt); return S_OK; }
    HRESULT STDMETHODCALLTYPE DragLeave() override { g.drop.active = false; files.clear(); return S_OK; }
    HRESULT STDMETHODCALLTYPE Drop(IDataObject* obj, DWORD, POINTL pt, DWORD* eff) override {
        if (files.empty()) readFiles(obj);
        *eff = effect(pt);
        g.drop.active = false;
        std::vector<std::string> audio; std::wstring lyr, img;
        for (auto& f : files) { const int k = dropKind(f); if (k == 1) audio.push_back(U(f)); else if (k == 2 && lyr.empty()) lyr = f; else if (k == 3 && img.empty()) img = f; }
        files.clear();
        SetForegroundWindow(hwnd);
        if (!audio.empty()) act::addFilePaths(audio);
        if (!lyr.empty()) act::lyricsOpenPath(U(lyr));
        if (!img.empty()) {
            const int id = guiMetaEditingId();
            if (id >= 0) act::setSongThumb(id, U(img));
            else g.notify(T("곡 정보 창(연필 버튼)을 열고 이미지를 놓으면 썸네일로 바뀌어요"));
        }
        if (audio.empty() && lyr.empty() && img.empty()) g.notify(T("음악·영상 파일이나 가사 파일(lrc·srt·ass·vtt·txt)만 놓을 수 있어요"));
        return S_OK;
    }
};
static DropTarget* gDropTarget = nullptr;
static std::atomic<bool> gDlCancelJob{false};   // 받는 중인 항목을 지우면 그 다운로드만 취소
static std::atomic<int> gDlJobId{-1};
// 보컬 분리 작업 (sepLoop)
static std::thread gSep;
static std::atomic<bool> gSepCancelJob{false}, gSepInstalling{false};
static std::mutex gSepInstallMx;   // 설정에서 받기 · 분리 작업에서 받기가 겹치지 않게
static void refreshSepTools();
static std::atomic<int> gSepJobId{-1};
// ------------------------------------------------------------------ 캐시 정리
// 유튜브 ID: 받은 정보 → 캐시 파일 이름 → 링크 순서로
static std::string itemYtId(const QueueItem& q) {
    if (!q.isUrl) return {};
    if (!q.ytId.empty()) return q.ytId;
    const std::string fn = U(fs::path(W(q.audioPath)).filename().wstring());
    const size_t d = fn.find(".audio.");
    if (d != std::string::npos) return fn.substr(0, d);
    const std::string& u = q.source;
    size_t p = u.find("v=");
    if (p != std::string::npos) p += 2;
    else if ((p = u.find("youtu.be/")) != std::string::npos) p += 9;
    else if ((p = u.find("/shorts/")) != std::string::npos) p += 8;
    else return {};
    std::string id;
    while (p < u.size() && (isalnum((unsigned char)u[p]) || u[p] == '-' || u[p] == '_')) id += u[p++];
    return id.size() == 11 ? id : std::string();
}
static std::vector<std::wstring> gPendingDelete;   // 쓰는 중이라 못 지운 파일 (곡이 바뀌거나 끝낼 때 다시)
static void tryDelete(const fs::path& p) {
    std::error_code ec;
    if (!fs::exists(p, ec)) return;
    fs::remove(p, ec);
    if (ec && fs::exists(p, ec)) gPendingDelete.push_back(p.wstring());
}
static void retryPendingDeletes() {
    auto v = std::move(gPendingDelete); gPendingDelete.clear();
    for (auto& p : v) tryDelete(p);
}
// 예약 목록이 쓰는 유튜브 ID·썸네일 파일
static void referenced(std::vector<std::string>& ids, std::vector<std::wstring>& thumbs) {
    std::lock_guard<std::mutex> lk(g.qmx);
    for (auto& q : g.queue) {
        const std::string id = itemYtId(q);
        if (!id.empty()) ids.push_back(id);
        if (!q.userThumb.empty()) thumbs.push_back(fs::path(W(q.userThumb)).filename().wstring());
    }
}
// cache/thumbs: 예약 목록이 쓰지 않는 그림을 지움 (검색 결과 작은 그림, 바꾸기 전 썸네일, 지운 곡의 썸네일)
static void cleanThumbCache() {
    std::vector<std::string> ids; std::vector<std::wstring> keep;
    referenced(ids, keep);
    std::error_code ec;
    const fs::path dir = fs::path(cacheDirW()) / L"thumbs";
    if (!fs::exists(dir, ec)) return;
    for (auto& e : fs::directory_iterator(dir, ec)) {
        if (!e.is_regular_file(ec)) continue;
        const std::wstring name = e.path().filename().wstring();
        if (std::find(keep.begin(), keep.end(), name) != keep.end()) continue;
        if (name.size() > 7 && name.compare(name.size() - 7, 7, L".mq.jpg") == 0) { if (!g.yts.open) tryDelete(e.path()); continue; }   // 유튜브 검색 결과
        if (name.rfind(L"user_", 0) == 0) { if (!g.ts.picking) tryDelete(e.path()); continue; }   // 고른 썸네일 (쓰지 않는 것)
        const std::string stem = U(e.path().stem().wstring());
        if (std::find(ids.begin(), ids.end(), stem) == ids.end()) tryDelete(e.path());   // 지운 곡의 유튜브 썸네일
    }
}
// 한 곡(유튜브 ID)의 받은 파일: 오디오·영상·자막·썸네일 (가사·직접 고친 싱크는 남김)
static void purgeSongCache(const std::string& ytId) {
    if (ytId.empty()) return;
    std::error_code ec;
    const fs::path dir = fs::path(cacheDirW());
    const std::wstring pre = W(ytId) + L".";
    for (auto& e : fs::directory_iterator(dir, ec))
        if (e.is_regular_file(ec) && e.path().filename().wstring().rfind(pre, 0) == 0) tryDelete(e.path());
    tryDelete(dir / L"thumbs" / (W(ytId) + L".jpg"));
}
// 예약 목록에 없는 곡의 받은 파일 (예전에 지운 곡) — 켤 때 한 번
static void cleanOrphanMedia() {
    std::vector<std::string> ids; std::vector<std::wstring> th;
    referenced(ids, th);
    std::error_code ec;
    const fs::path dir = fs::path(cacheDirW());
    if (!fs::exists(dir, ec)) return;
    std::vector<std::string> orphans;
    for (auto& e : fs::directory_iterator(dir, ec)) {
        if (!e.is_regular_file(ec)) continue;
        const std::string name = U(e.path().filename().wstring());
        const size_t d = name.find('.');
        if (d != 11) continue;   // 유튜브 ID(11자).audio.m4a 꼴만
        const std::string kind = name.substr(12, 6);
        if (kind != "audio." && kind != "video." && name.compare(12, 5, "subs.") != 0) continue;
        const std::string id = name.substr(0, 11);
        if (std::find(ids.begin(), ids.end(), id) == ids.end() && std::find(orphans.begin(), orphans.end(), id) == orphans.end()) orphans.push_back(id);
    }
    for (auto& id : orphans) purgeSongCache(id);
    // 예약 목록에 있지만 목록이 영상 경로를 모르는 곡의 영상 (영상 배경을 없앴던 버전이 남긴 것)은 다시 씀
    std::lock_guard<std::mutex> lk(g.qmx);
    for (auto& q : g.queue) {
        const std::string id = itemYtId(q);
        if (id.empty() || !q.videoPath.empty() || q.st != QueueItem::Ready) continue;
        for (auto& e : fs::directory_iterator(dir, ec))
            if (e.is_regular_file(ec) && e.path().filename().wstring().rfind(W(id) + L".video.", 0) == 0 && e.path().extension() != L".part") { q.videoPath = U(e.path().wstring()); break; }
    }
}


void act::removeQueue(int id) {
    std::string ytId, userThumb;
    {
        std::lock_guard<std::mutex> lk(g.qmx);
        for (auto& q : g.queue) if (q.id == id) {
            if (q.st == QueueItem::Downloading && gDlJobId.load() == id) gDlCancelJob = true;
            if (q.sepState == QueueItem::SepRunning && gSepJobId.load() == id) gSepCancelJob = true;
            ytId = itemYtId(q); userThumb = q.userThumb;
        }
        g.queue.erase(std::remove_if(g.queue.begin(), g.queue.end(), [&](const QueueItem& q) { return q.id == id; }), g.queue.end());
        for (auto& q : g.queue) if (!ytId.empty() && itemYtId(q) == ytId) ytId.clear();   // 같은 곡이 목록에 또 있으면 파일은 둠
    }
    saveSettings();
    if (!ytId.empty()) {
        purgeSongCache(ytId);
    }
    cleanThumbCache();
}
static void fetchMissingVideo(int queueId);
void act::setQueueMV(int id, bool on) {
    bool fetch = false, audioFile = false;
    {
        std::lock_guard<std::mutex> lk(g.qmx);
        for (auto& q : g.queue) if (q.id == id) {
            q.mv = on;
            fetch = on && q.isUrl && q.st == QueueItem::Ready && q.videoPath.empty();
            if (on && !q.isUrl) {
                std::wstring ext = fs::path(W(q.audioPath)).extension().wstring(); for (auto& c : ext) c = towlower(c);
                audioFile = true;
                for (const wchar_t* v : {L".mp4", L".mkv", L".webm", L".mov", L".avi", L".m4v", L".wmv", L".flv", L".ts", L".mpg", L".mpeg"}) if (ext == v) audioFile = false;
            }
        }
    }
    saveSettings();
    if (fetch) fetchMissingVideo(id);   // 받아 둔 곡이면 영상만 미리 받아 둠
    if (audioFile) g.notify(T("영상이 없는 음악 파일이라 영상을 틀 수 없어요 (영상 파일을 넣으면 그 영상을 틀어요)"), 4);
    else if (on && !g.ffmpegFound) g.notify(T("뮤직 비디오를 틀려면 FFmpeg가 필요해요 · 설정 → 노래방 모드 배경에서 설치"), 4);
    else if (on) g.notify(T("뮤직 비디오: 이 곡은 기본·노래방 모드 모드 모두 배경에 영상을 틀어요"), 2.5);
}
void act::moveQueue(int id, int dir) {
    std::lock_guard<std::mutex> lk(g.qmx);
    for (size_t i = 0; i < g.queue.size(); ++i)
        if (g.queue[i].id == id) { const int j = (int)i + dir; if (j >= 0 && j < (int)g.queue.size()) std::swap(g.queue[i], g.queue[j]); return; }
}
void act::togglePlay() {
    if (!g.song.loaded) {  // 아무것도 없으면 첫 준비된 곡
        int id = -1; { std::lock_guard<std::mutex> lk(g.qmx); for (auto& q : g.queue) if (q.st == QueueItem::Ready) { id = q.id; break; } }
        if (id >= 0) act::playQueue(id);
        return;
    }
    if (gPlayer.ended) { gPlayer.pos = 0; gPlayer.ended = false; g.scorer.reset(); g.scoring = true; g.finalScore = -1; }
    gPlayer.playing = !gPlayer.playing.load();
}
void act::stopSong() { gPlayer.playing = false; gPlayer.pos = 0; }
void act::nextSong() {
    g.tj.nextAt = 0;
    int next = -1;
    {
        std::lock_guard<std::mutex> lk(g.qmx);
        size_t start = 0;
        for (size_t i = 0; i < g.queue.size(); ++i) if (g.queue[i].id == g.song.queueId) start = i + 1;
        for (size_t i = start; i < g.queue.size(); ++i) if (g.queue[i].st == QueueItem::Ready) { next = g.queue[i].id; break; }
    }
    if (next >= 0) act::playQueue(next); else g.notify(T("다음 곡이 없습니다"));
}
void act::prevSong() {
    g.tj.nextAt = 0;
    // 음악 플레이어처럼: 곡을 3초 넘게 들었으면 지금 곡 처음으로, 아니면 예약 목록의 이전 곡
    if (g.song.loaded && g.song.posSec > 3.0) { act::seek(0); g.notify(T("처음부터 다시")); return; }
    int prev = -1;
    {
        std::lock_guard<std::mutex> lk(g.qmx);
        int cur = -1;
        for (size_t i = 0; i < g.queue.size(); ++i) if (g.queue[i].id == g.song.queueId) cur = (int)i;
        for (int i = cur - 1; i >= 0; --i) if (g.queue[i].st == QueueItem::Ready) { prev = g.queue[i].id; break; }
    }
    if (prev >= 0) act::playQueue(prev);
    else if (g.song.loaded) { act::seek(0); g.notify(T("이전 곡이 없어 처음부터 다시")); }
    else g.notify(T("이전 곡이 없습니다"));
}
void act::seek(double origSec) {
    Track* t = gPlayer.track.load();
    if (!t || !g.song.loaded) return;
    origSec = std::clamp(origSec, 0.0, g.song.lenSec - 0.1);
    const uint64_t p = (uint64_t)(origSec * g.st.sr / t->tempo);
    gPlayer.pos = std::min<uint64_t>(p, t->frames ? t->frames - 1 : 0);
    if (gJob) gJob->requestFrame(gPlayer.pos);
}
void act::setKeyTempo(int semis, float tempo) {
    if (!gSrc) { g.notify(T("먼저 곡을 재생해 주세요")); return; }
    semis = std::clamp(semis, -12, 12); tempo = std::clamp(tempo, 0.5f, 1.5f);
    Track* cur = gPlayer.track.load();
    const double origFrame = cur ? gPlayer.pos.load() * cur->tempo : 0;
    std::unique_ptr<StretchJob> oldJob = std::move(gJob);
    Track* nt;
    if (semis == 0 && std::fabs(tempo - 1.0f) < 1e-3f) { nt = Track::fromSource(gSrc); g.song.procProgress = 1.0f; }
    else { gJob.reset(new StretchJob(gSrc, semis, tempo, (uint64_t)origFrame)); nt = gJob->takeTrack(); }
    Track* old = gPlayer.track.exchange(nt);
    gPlayer.pos = (uint64_t)(origFrame / nt->tempo);
    retire(old, std::move(oldJob));
    g.song.mrKey = semis; g.song.tempo = tempo;
    gVoice.mrKeyShift = semis;
    g.songScale.root = ((g.song.keyRoot + semis) % 12 + 12) % 12;
}

// =====================================================================  유튜브 다운로드 관리자
static std::thread gDl;
static std::atomic<bool> gDlQuit{false};
static YtTools gTools;
static std::mutex gToolsMx;

static fs::path toolsDir() { return plat::dataDir() / L"tools"; }
YtTools currentTools() { std::lock_guard<std::mutex> lk(gToolsMx); return gTools; }
static std::wstring ffmpegPathNow() { std::lock_guard<std::mutex> lk(gToolsMx); return gTools.ffmpeg; }
static void refreshSepTools() {
    const std::wstring t = toolsDir().wstring();
    std::error_code ec;
    auto big = [&](const std::wstring& p, uintmax_t min) { const uintmax_t n = fs::file_size(p, ec); return !ec && n > min; };
    g.sepOrtFound = big(sepOrtDll(t), 5000000); g.sepModelFound = big(sepModelPath(t), 60000000);
    g.sepAiReady = g.sepOrtFound && g.sepModelFound;
}
static void refreshTools() {
    YtTools t = ytFindTools(toolsDir().wstring());
    { std::lock_guard<std::mutex> lk(gToolsMx); gTools = t; }
    g.ytdlpFound = !t.ytdlp.empty(); g.denoFound = !t.deno.empty(); g.ffmpegFound = !t.ffmpeg.empty();
}

// 노래방 모드 배경 '유튜브 영상'인데 지금 곡에 영상이 없으면: 영상만 받아 붙임 (오디오는 캐시에 있음). 곡마다 한 번만
static void fetchMissingVideo(int queueId) {
    static std::vector<int> tried;
    if (std::find(tried.begin(), tried.end(), queueId) != tried.end()) return;
    YtTools tools; { std::lock_guard<std::mutex> lk(gToolsMx); tools = gTools; }
    if (tools.ytdlp.empty()) { g.bgVid.status = T("유튜브 도구가 필요해요"); return; }
    std::string url;
    {
        std::lock_guard<std::mutex> lk(g.qmx);
        for (auto& q : g.queue)
            if (q.id == queueId && q.isUrl && q.st == QueueItem::Ready && q.videoPath.empty() && !q.videoFetching) { url = q.source; q.videoFetching = true; }
    }
    if (url.empty()) return;
    tried.push_back(queueId);
    if (g.song.queueId == queueId) g.bgVid.status = T("이 곡의 영상을 받는 중…");
    std::thread([queueId, url, tools] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        YtResult r; std::string err;
        const bool ok = ytDownload(tools, url, (plat::dataDir() / L"cache").wstring(),
                                   [queueId](const std::string& st, float p) {
                                       char b[256]; snprintf(b, sizeof b, T("이 곡의 영상을 받는 중… %d%%"), (int)(p * 100));
                                       const std::string m = st.find(T("영상 받는 중")) != std::string::npos ? std::string(b) : st;
                                       postUi([queueId, m] { if (g.song.queueId == queueId) g.bgVid.status = m; });
                                   }, r, err, &gDlQuit, true);
        CoUninitialize();
        postUi([queueId, ok, r, err] {
            bool found = false;
            {
                std::lock_guard<std::mutex> lk(g.qmx);
                for (auto& q : g.queue) if (q.id == queueId) { q.videoFetching = false; if (ok && !r.videoPath.empty()) { q.videoPath = r.videoPath; found = true; } }
            }
            if (!found) { appLog("유튜브 영상 받기 실패: " + err); if (g.song.queueId == queueId) g.bgVid.status = T("이 곡의 영상을 받지 못했어요"); return; }
            appLog("유튜브 영상 받음: " + r.videoPath);
            saveSettings();
            if (g.song.queueId == queueId && g.song.loaded) gCurVideo = W(r.videoPath);
        });
    }).detach();
}

static void downloadLoop() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    while (!gDlQuit) {
        QueueItem job; bool have = false;
        {
            std::lock_guard<std::mutex> lk(g.qmx);
            for (auto& q : g.queue) if (q.isUrl && q.st == QueueItem::Waiting) { job = q; have = true; break; }
        }
        YtTools tools; { std::lock_guard<std::mutex> lk(gToolsMx); tools = gTools; }
        if (!have || tools.ytdlp.empty()) {
            if (have) { std::lock_guard<std::mutex> lk(g.qmx); for (auto& q : g.queue) if (q.id == job.id) q.stage = T("도구 설치 필요"); }
            for (int i = 0; i < 10 && !gDlQuit; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }
        auto update = [&](std::function<void(QueueItem&)> f) {
            std::lock_guard<std::mutex> lk(g.qmx);
            for (auto& q : g.queue) if (q.id == job.id) f(q);
        };
        gDlCancelJob = false; gDlJobId = job.id;
        update([](QueueItem& q) { q.st = QueueItem::Downloading; q.progress = 0; q.stage = T("정보 확인"); });
        YtResult r; std::string err;
        const bool ok = ytDownload(tools, job.source, (plat::dataDir() / L"cache").wstring(),
                                   [&](const std::string& stage, float p) { update([&](QueueItem& q) { q.stage = stage; q.progress = p; }); },
                                   r, err, &gDlCancelJob, g.tj.bg == 10 || g.kVideo || job.mv);
        gDlJobId = -1;
        if (!ok && !gDlCancelJob) appLog("유튜브 받기 실패 (" + job.source + "): " + err);
        if (gDlQuit) break;
        if (gDlCancelJob.exchange(false)) continue;   // 목록에서 지운 항목
        int sm = g.sepMode;
        update([&](QueueItem& q) {
            if (ok) {
                if (q.sepWant >= 0) sm = std::clamp(q.sepWant, 0, 2);
                q.st = QueueItem::Ready; q.title = r.title; q.audioPath = r.audioPath; q.progress = 1;
                if (!r.videoPath.empty()) q.videoPath = r.videoPath;
                q.ytId = r.id; q.metaArtist = r.artist; q.metaTrack = r.track; q.uploader = r.uploader;
                if (sm > 0) { q.sepKind = sm; q.sepState = QueueItem::SepWaiting; q.sepProgress = 0; q.sepPath.clear(); q.useOrig = false; }
            }
            else { q.st = QueueItem::Failed; q.err = err.size() > 80 ? err.substr(0, 80) : err; }
        });
        if (ok) {
            const int id = job.id; const bool sepNext = sm > 0;
            // 보컬 분리를 할 곡은 분리를 마친 뒤에 자동으로 틂 (sepLoop)
            postUi([id, sepNext] { saveSettings(); if (!sepNext && !g.song.loaded && !g.song.loading) act::playQueue(id); });
        }
    }
    CoUninitialize();
}
// ---------------------------------------------------------------- 보컬 분리: 받은 원본은 두고 반주 파일을 따로 만듦
static void sepLoop() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    std::unique_ptr<vsep::MdxSeparator> mdx;
    while (!gDlQuit) {
        QueueItem job; bool have = false, moreAi = false;
        {
            std::lock_guard<std::mutex> lk(g.qmx);
            for (auto& q : g.queue)
                if (q.st == QueueItem::Ready && q.sepState == QueueItem::SepWaiting && !q.audioPath.empty()) { job = q; have = true; break; }
        }
        if (!have) {
            if (mdx) mdx.reset();   // 할 일이 없으면 AI 모델을 내려 메모리를 비움
            for (int i = 0; i < 6 && !gDlQuit; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }
        auto update = [&](std::function<void(QueueItem&)> f) {
            std::lock_guard<std::mutex> lk(g.qmx);
            for (auto& q : g.queue) if (q.id == job.id) f(q);
        };
        gSepCancelJob = false; gSepJobId = job.id;
        update([](QueueItem& q) { q.sepState = QueueItem::SepRunning; q.sepProgress = 0; q.sepStage = T("보컬 분리 준비"); q.sepErr.clear(); });
        const auto t0 = std::chrono::steady_clock::now();
        std::string err; bool ok = true;
        const std::wstring tdir = toolsDir().wstring();
        if (job.sepKind == 2) {   // AI: 처음이면 ONNX Runtime · 모델을 받음
            std::lock_guard<std::mutex> ilk(gSepInstallMx);
            if (!sepAiInstalled(tdir) || !sepVcRuntimeOk()) {
                gSepInstalling = true;
                postUi([] { g.sepBusy = true; });
                ok = sepInstallAi(tdir, [&](const std::string& m) { update([&](QueueItem& q) { q.sepStage = m; }); postUi([m] { g.sepMsg = m; }); }, err);
                gSepInstalling = false;
                postUi([ok, err] { g.sepBusy = false; refreshSepTools(); g.sepMsg = ok ? std::string(T("AI 보컬 분리 준비 완료")) : err; });
            }
            if (ok && !mdx) {
                update([](QueueItem& q) { q.sepStage = T("AI 모델 불러오는 중"); });
                mdx = std::make_unique<vsep::MdxSeparator>();
                if (!mdx->load(U(sepOrtDll(tdir)), U(sepModelPath(tdir)), err)) { mdx.reset(); ok = false; }
            }
        }
        std::vector<float> pcm; uint64_t frames = 0;
        if (ok && !gSepCancelJob) {
            update([](QueueItem& q) { q.sepStage = T("음원 읽는 중"); });
            ok = decodeAudioAny(W(job.audioPath), 44100, pcm, frames, err, &gSepCancelJob);
        }
        auto prog = [&](float p) { update([&](QueueItem& q) { q.sepProgress = p; q.sepStage = job.sepKind == 2 ? T("AI 보컬 분리") : T("보컬 분리 중"); }); };
        if (ok && !gSepCancelJob && job.sepKind == 1) {
            // 좌우가 거의 같은(모노) 음원은 가운데 소리를 빼면 반주까지 거의 다 사라짐 → 원본 유지
            double sl = 0, sr = 0, slr = 0;
            for (uint64_t i = 0; i < frames; i += 4) { const double l = pcm[2 * i], r = pcm[2 * i + 1]; sl += l * l; sr += r * r; slr += l * r; }
            const double corr = (sl > 0 && sr > 0) ? slr / std::sqrt(sl * sr) : 1.0;
            if (corr > 0.985) { ok = false; err = T("좌우 소리가 거의 같은(모노) 음원이라 빠른 방법으로는 보컬만 뺄 수 없어요. AI 보컬 분리를 써 보세요"); }
            else ok = vsep::centerCut(pcm, frames, 44100, prog, &gSepCancelJob);
        } else if (ok && !gSepCancelJob && job.sepKind == 2) {
            std::vector<float> out;
            ok = mdx->run(pcm, frames, out, prog, &gSepCancelJob, err);
            if (ok) pcm.swap(out);
        }
        if (gDlQuit) break;
        if (gSepCancelJob.exchange(false)) { gSepJobId = -1; continue; }   // 목록에서 지운 곡
        std::string outPath;
        if (ok) {
            update([](QueueItem& q) { q.sepStage = T("반주 저장 중"); });
            const fs::path src = plat::u8path(job.audioPath);
            const fs::path dst = fs::path(cacheDirW()) / (src.stem().wstring() + (job.sepKind == 2 ? L".novocal-ai.wav" : L".novocal-fast.wav"));
            ok = vsep::writeWav16(U(dst.wstring()), pcm, frames, 44100);
            if (ok) outPath = U(dst.wstring()); else err = T("반주 파일을 저장하지 못했어요");
        }
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        appLog(std::string("보컬 분리 ") + (job.sepKind == 2 ? "AI" : "빠름") + (ok ? " 완료 " : " 실패 ") + std::to_string((int)took) + "초 · " + (ok ? outPath : err));
        gSepJobId = -1;
        update([&](QueueItem& q) {
            if (ok) { q.sepState = QueueItem::SepDone; q.sepPath = outPath; q.sepProgress = 1; q.useOrig = false; }
            else { q.sepState = QueueItem::SepFailed; q.sepErr = err; }
            q.sepStage.clear();
        });
        {   // 다음에도 AI 작업이 있으면 모델을 그대로 둠
            std::lock_guard<std::mutex> lk(g.qmx);
            for (auto& q : g.queue) if (q.sepState == QueueItem::SepWaiting && q.sepKind == 2) moreAi = true;
        }
        if (!moreAi && mdx) mdx.reset();
        const int id = job.id;
        postUi([id, ok, err] {
            saveSettings();
            if (g.song.queueId == id && g.song.loaded) { if (ok) { reloadCurrentSong(); g.notify(T("보컬을 뺀 반주로 바꿨어요"), 4); } }
            else if (!g.song.loaded && !g.song.loading) act::playQueue(id);   // 기다리던 곡: 반주(실패하면 원본)로 시작
            if (!ok) g.notify(T("보컬 분리 실패 · 원본으로 틀어요: ") + err, 6);
        });
    }
    CoUninitialize();
}
void act::setQueueOrig(int id, bool orig) {
    bool cur = false;
    {
        std::lock_guard<std::mutex> lk(g.qmx);
        for (auto& q : g.queue) if (q.id == id && q.sepState == QueueItem::SepDone) { q.useOrig = orig; cur = g.song.queueId == id && g.song.loaded; }
    }
    saveSettings();
    if (cur) { reloadCurrentSong(); g.notify(orig ? T("원본(보컬 있음)으로 틀어요") : T("보컬을 뺀 반주로 틀어요")); }
}
void act::retrySep(int id) {
    std::lock_guard<std::mutex> lk(g.qmx);
    for (auto& q : g.queue)
        if (q.id == id && q.st == QueueItem::Ready && q.sepState != QueueItem::SepRunning) {
            if (q.sepKind == 0) q.sepKind = g.sepMode > 0 ? g.sepMode : 1;
            q.sepState = QueueItem::SepWaiting; q.sepErr.clear(); q.sepProgress = 0;
        }
}

static std::thread gInstaller;
// ---------------------------------------------------------------- 리모컨 서버
static std::map<std::string, int> parseRoles(const std::string& s);
// 공용 네트워크 쪽 어댑터는 빼고 받음 (네트워크 종류를 모르면 모두)
static std::vector<std::string> gRemoteAllowed; static bool gRemoteNetKnown = false;
static void refreshRemoteNets() {
    bool known = false, anyPublic = false;
    gRemoteAllowed = remote::privateAddresses(known, anyPublic);
    gRemoteNetKnown = known;
    remote::setAllowedLocal(gRemoteAllowed, !known);
    g.remoteNetPublic = known && anyPublic;
}
static void refreshRemoteUrls() {
    g.remoteUrls.clear();
    if (!remote::running()) return;
    refreshRemoteNets();
    for (auto& ip : remote::lanAddresses()) {
        if (gRemoteNetKnown && std::find(gRemoteAllowed.begin(), gRemoteAllowed.end(), ip) == gRemoteAllowed.end()) continue;
        g.remoteUrls.push_back("http://" + ip + ":" + std::to_string(remote::port()) + "/?k=" + g.remoteKey);
    }
}
static double gRemoteBusyAt = 0;   // 마지막으로 기기가 붙어 있던 때 (자동으로 끄기)
void act::remoteIdleChanged() { gRemoteBusyAt = act::now(); saveSettings(); }
void act::remoteEnable(bool on) {
    g.remoteOn = on; g.remoteErr.clear();
    if (on) {
        if (g.remoteKey.size() < 6) g.remoteKey = remote::newKey();
        { static bool rolesLoaded = false; if (!rolesLoaded) { rolesLoaded = true; remote::setRoles(parseRoles(g.remoteRoles)); } }
        remote::setAudioProvider([](int qid, std::string& path, std::string& mime) {   // 이 기기에서 듣기: 지금 틀고 있는 곡만
            if (qid <= 0 || qid != g.song.queueId) return false;
            { std::lock_guard<std::mutex> lk(g.qmx); for (auto& q : g.queue) if (q.id == qid && q.st == QueueItem::Ready) path = q.playPath(); }
            if (path.empty()) return false;
            std::wstring ext = fs::path(W(path)).extension().wstring(); for (auto& c : ext) c = towlower(c);
            static const std::pair<const wchar_t*, const char*> kMime[] = {
                {L".m4a", "audio/mp4"}, {L".mp4", "audio/mp4"}, {L".m4v", "audio/mp4"}, {L".aac", "audio/aac"}, {L".mp3", "audio/mpeg"}, {L".wav", "audio/wav"},
                {L".flac", "audio/flac"}, {L".ogg", "audio/ogg"}, {L".opus", "audio/ogg"}, {L".webm", "audio/webm"}, {L".mkv", "video/x-matroska"}, {L".mov", "video/quicktime"}};
            for (auto& [e, m] : kMime) if (ext == e) { mime = m; return true; }
            return false;   // wma · avi 등 브라우저가 못 트는 형식
        });
        remote::setArtProvider([](int qid, std::string& bytes, std::string& mime) {   // 사용자가 고른 앨범 커버
            std::string path;
            { std::lock_guard<std::mutex> lk(g.qmx); for (auto& q : g.queue) if (q.id == qid) path = q.userThumb; }
            if (path.empty()) return false;
            std::error_code ec; const fs::path p(W(path));
            const auto sz = fs::file_size(p, ec);
            if (ec || sz == 0 || sz > 16u * 1024 * 1024) return false;
            FILE* f = _wfopen(p.c_str(), L"rb"); if (!f) return false;
            bytes.resize((size_t)sz); const size_t n = fread(&bytes[0], 1, bytes.size(), f); fclose(f);
            if (n != bytes.size()) return false;
            const unsigned char* b = (const unsigned char*)bytes.data();
            if (n > 3 && b[0] == 0xFF && b[1] == 0xD8) mime = "image/jpeg";
            else if (n > 8 && b[0] == 0x89 && b[1] == 'P') mime = "image/png";
            else if (n > 12 && !memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WEBP", 4)) mime = "image/webp";
            else if (n > 6 && !memcmp(b, "GIF8", 4)) mime = "image/gif";
            else if (n > 2 && b[0] == 'B' && b[1] == 'M') mime = "image/bmp";
            else return false;
            return true;
        });
        std::string err;
        refreshRemoteNets();   // 공용 네트워크 쪽은 처음부터 막음
        if (!remote::start(7878, g.remoteKey, err)) { g.remoteOn = false; g.remoteErr = T("리모컨 서버를 열지 못했어요 (포트 7878~7887을 다른 프로그램이 쓰는 중)"); appLog("리모컨: 시작 실패 " + err); }
        else { appLog("리모컨: 포트 " + std::to_string(remote::port()) + " 에서 기다림"); gRemoteBusyAt = act::now(); }
    } else remote::stop();
    refreshRemoteUrls();
    saveSettings();
}
void act::remoteNewKey() {
    g.remoteKey = remote::newKey();
    if (remote::running()) { remote::stop(); std::string err; remote::start(7878, g.remoteKey, err); }   // 이미 연결된 기기는 끊고 새 코드로
    refreshRemoteUrls();
    saveSettings();
    g.notify(T("접속 코드를 새로 만들었어요 · 연결돼 있던 기기는 새 QR 코드로 다시 접속해 주세요"), 4);
}
static std::map<std::string, int> parseRoles(const std::string& s) {
    std::map<std::string, int> m; size_t p = 0;
    while (p < s.size()) {
        size_t e = s.find(',', p); if (e == std::string::npos) e = s.size();
        const std::string it = s.substr(p, e - p); const size_t c = it.rfind('=');
        if (c != std::string::npos && c > 0) m[it.substr(0, c)] = atoi(it.c_str() + c + 1);
        p = e + 1;
    }
    return m;
}
void act::remoteSetRole(int id, int role) {
    remote::setRole(id, role);
    std::string s;
    for (auto& [k, v] : remote::roles()) {   // 기기 번호(d:…)만 저장 (주소+브라우저 열쇠는 쉼표·= 가 섞일 수 있어 이번 실행 동안만)
        if (k.rfind("d:", 0) != 0) continue;
        if (!s.empty()) s += ',';
        s += k + "=" + std::to_string(v);
    }
    g.remoteRoles = s;
    for (auto& d : g.remoteDevices) if (d.id == id) d.role = role;
    saveSettings();
}
void act::remoteBlock(int id) {
    remote::block(id);
    g.notify(T("이 기기의 연결을 끊고 막았어요 · 접속 코드를 새로 만들면 다시 접속할 수 있어요"), 4);
}
// 매 프레임: 받은 명령 실행, 상태 보내기 (연결된 브라우저가 있을 때만 만듦)
static void remoteTick() {
    if (!remote::running()) { g.remoteClients = 0; g.remoteDevices.clear(); return; }
    for (auto& c : remote::takeCommands()) guiRemoteExec(c);
    static double lastState = 0, lastUrls = 0, lastDev = 0;
    const double t = act::now();
    if (t - lastDev > 0.5) {   // 접속한 기기 목록 (리모컨 페이지)
        lastDev = t;
        g.remoteDevices.clear();
        for (auto& c : remote::clients()) {
            App::RemoteDevice d; d.id = c.id; d.ip = c.ip; d.userAgent = c.userAgent; d.transport = c.transport; d.hello = c.hello;
            d.since = c.since; d.last = c.last; d.rttMs = c.rttMs; d.commands = c.commands; d.role = c.role;
            g.remoteDevices.push_back(d);
        }
        g.remoteClients = (int)g.remoteDevices.size();
    }
    if (remote::wanted() && t - lastState >= 0.1) { std::string s, f; guiRemoteState(s, f); remote::publish(s, f); lastState = t; }
    if (t - lastUrls > 5) { refreshRemoteUrls(); lastUrls = t; }   // 와이파이를 바꿔도 주소를 새로 (공용 네트워크도 다시 확인)
    for (auto& nd : remote::takeNewDevices())   // 처음 보는 기기가 붙으면 알림
        g.notify(trf("새 기기가 리모컨에 접속했어요 · %s (%s) · 처음엔 게스트예요", guiDeviceName(nd.userAgent).c_str(), nd.ip.c_str()), 6);
    if (g.remoteClients > 0) gRemoteBusyAt = t;
    else if (g.remoteIdleMin > 0 && gRemoteBusyAt > 0 && t - gRemoteBusyAt > g.remoteIdleMin * 60.0) {   // 아무도 안 쓰면 자동으로 끔
        act::remoteEnable(false);
        g.notify(trf("%d분 동안 접속한 기기가 없어 리모컨을 껐어요", g.remoteIdleMin), 6);
    }
}
void act::installSepAi() {
    if (g.sepBusy || gSepInstalling) return;
    g.sepBusy = true; g.sepMsg = T("준비 중…");
    std::thread([] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        std::string err; bool ok;
        {
            std::lock_guard<std::mutex> ilk(gSepInstallMx);
            gSepInstalling = true;
            ok = sepInstallAi(toolsDir().wstring(), [](const std::string& m) { postUi([m] { g.sepMsg = m; }); }, err);
            gSepInstalling = false;
        }
        CoUninitialize();
        postUi([ok, err] {
            g.sepBusy = false; refreshSepTools();
            g.sepMsg = ok ? std::string(T("AI 보컬 분리 준비 완료")) : err;
            g.notify(ok ? T("AI 보컬 분리 파일 준비 완료") : err, 5);
        });
    }).detach();
}
static std::string gPendingPlaylist, gPendingRemotePlaylist;   // 도구를 받는 동안 기다리는 재생목록
static std::string gPendingSearch, gPendingRemoteSearch;   // 도구를 받는 동안 기다리는 유튜브 검색어 (프로그램 · 리모컨)
void act::installTools() {
    if (g.toolsBusy) return;
    g.toolsBusy = true; g.toolsMsg = T("준비 중…");
    if (gInstaller.joinable()) gInstaller.join();
    gInstaller = std::thread([] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        std::string err;
        const bool ok = ytInstallTools(toolsDir().wstring(), [](const std::string& m) { postUi([m] { g.toolsMsg = m; }); }, err);
        CoUninitialize();
        postUi([ok, err] {
            g.toolsBusy = false; refreshTools();
            g.toolsMsg = ok ? T("설치 완료 · 유튜브 링크를 예약할 수 있어요") : err;
            g.notify(ok ? T("유튜브 도구 설치 완료") : err, 5);
            if (ok) { std::lock_guard<std::mutex> lk(g.qmx); for (auto& q : g.queue) if (q.st == QueueItem::Failed && q.isUrl) { q.st = QueueItem::Waiting; q.err.clear(); } }
            const std::string q = gPendingSearch; gPendingSearch.clear();
            if (!q.empty() && g.yts.open) { if (ok) act::ytSearch(q); else { g.yts.busy = false; g.yts.msg = err; } }
            const std::string pq = gPendingPlaylist, prq = gPendingRemotePlaylist; gPendingPlaylist.clear(); gPendingRemotePlaylist.clear();
            if (!pq.empty() && g.pl.open) { if (ok) act::playlistOpen(pq, false, g.pl.sep); else { g.pl.busy = false; g.pl.msg = err; } }
            if (!prq.empty() && g.plRemote.open) { if (ok) act::playlistOpen(prq, true, g.plRemote.sep); else { g.plRemote.busy = false; g.plRemote.msg = err; } }
            const std::string rq = gPendingRemoteSearch; gPendingRemoteSearch.clear();
            if (!rq.empty() && g.ytsRemote.open) { if (ok) act::ytSearchRemote(rq); else { g.ytsRemote.busy = false; g.ytsRemote.msg = err; } }
        });
    });
}

static std::thread gFfInstaller;
void act::installFfmpeg() {
    if (g.ffBusy) return;
    g.ffBusy = true; g.ffMsg = T("준비 중…");
    if (gFfInstaller.joinable()) gFfInstaller.join();
    gFfInstaller = std::thread([] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        std::string err;
        const bool ok = ffInstall(toolsDir().wstring(), [](const std::string& m) { postUi([m] { g.ffMsg = m; }); }, err);
        CoUninitialize();
        postUi([ok, err] {
            g.ffBusy = false; refreshTools();
            g.ffMsg = ok ? T("설치 완료 · 동영상 배경을 쓸 수 있어요") : err;
            appLog(ok ? "FFmpeg 설치 완료" : "FFmpeg 설치 실패: " + err);
            g.notify(ok ? T("FFmpeg 설치 완료") : err, 5);
        });
    });
}

// =====================================================================  프로그램 업데이트 (GitHub 최신 릴리스)
static HWND gHwnd = nullptr;
static std::thread gUpdThread;
static upd::Release gRel;          // 마지막으로 확인한 최신 릴리스
static fs::path gRelaunch;         // 업데이트를 바꿔 넣은 뒤 다시 실행할 exe
static std::atomic<bool> gUpdBusy{false};
static void joinUpd() { if (gUpdThread.joinable()) { if (gUpdBusy) gUpdThread.detach(); else gUpdThread.join(); } }
void act::checkUpdate(bool manual) {
    auto& U = g.upd;
    if (gUpdBusy || U.state == App::UpdateUI::Downloading || U.state == App::UpdateUI::Ready) return;
    U.state = App::UpdateUI::Checking; U.msg = T("새 버전 확인 중…");
    joinUpd();
    gUpdBusy = true;
    gUpdThread = std::thread([manual] {
        upd::Release r; std::string err;
        const bool ok = upd::fetchLatest(r, err);
        gUpdBusy = false;
        postUi([ok, r, err, manual] {
            auto& U = g.upd;
            if (!ok) {
                U.state = App::UpdateUI::Failed; U.msg = err;
                appLog("업데이트 확인 실패: " + err);
                if (manual) g.notify(err, 5);
                return;
            }
            gRel = r; U.msgErr = false;
            U.latest = r.version; U.notes = r.notes; U.page = r.page; U.sizeMB = r.zipBytes / (1024.0 * 1024.0);
            if (upd::compareVersions(r.version, KARAENV_VERSION) > 0) {
                U.state = App::UpdateUI::Available;
                U.msg = trf("새 버전 %s이 나왔어요", r.version.c_str());
                appLog("새 버전 있음: " + r.version);
                if (manual) U.popup = true;
                else if (U.skipped != r.version) g.notify(trf("KaraEnv %s 업데이트가 있어요 · 왼쪽 아래 배지를 눌러 주세요", r.version.c_str()), 6);
            } else {
                U.state = App::UpdateUI::UpToDate;
                U.msg = std::string(T("최신 버전이에요 (")) + KARAENV_VERSION + ")";
                if (manual) g.notify(U.msg);
            }
        });
    });
}
void act::installUpdate() {
    auto& U = g.upd;
    if (gUpdBusy || U.state != App::UpdateUI::Available || gRel.zipUrl.empty()) return;
    U.state = App::UpdateUI::Downloading; U.msg = T("받을 준비 중…");
    joinUpd();
    gUpdBusy = true;
    const upd::Release r = gRel;
    gUpdThread = std::thread([r] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        fs::path staged; std::string err;
        const bool ok = upd::prepare(r, [](const std::string& m) { postUi([m] { g.upd.msg = m; }); }, staged, err);
        CoUninitialize();
        gUpdBusy = false;
        postUi([ok, staged, err, r] {
            auto& U = g.upd;
            if (!ok) { U.state = App::UpdateUI::Available; U.msg = err; U.msgErr = true; appLog("업데이트 받기 실패: " + err); g.notify(err, 6); return; }
            if (g.recording) stopRecording();   // 녹음 중이면 먼저 저장
            fs::path exe; std::string e2;
            if (!upd::apply(staged, exe, e2)) { U.state = App::UpdateUI::Available; U.msg = e2; U.msgErr = true; appLog("업데이트 적용 실패: " + e2); g.notify(e2, 6); return; }
            U.state = App::UpdateUI::Ready; U.msg = trf("KaraEnv %s로 다시 시작하는 중…", r.version.c_str());
            appLog("업데이트 준비 완료 → 다시 시작: " + r.version);
            gRelaunch = exe;
            if (gHwnd) PostMessageW(gHwnd, WM_CLOSE, 0, 0);
        });
    });
}
void act::skipUpdate() {
    g.upd.skipped = g.upd.latest; g.upd.popup = false;
    saveSettings();
}
void act::openReleasePage() {
    const std::string url = g.upd.page.empty() ? std::string("https://github.com/") + KARAENV_GITHUB_REPO + "/releases/latest" : g.upd.page;
    if (url.rfind("https://github.com/", 0) != 0) return;   // GitHub 페이지만 엶
    ShellExecuteW(nullptr, L"open", W(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// =====================================================================  기타 동작
void act::applyDevices() { openAudio(); saveSettings(); }
void act::setKaraoke(bool on) {
    if (g.karaoke == on) return;
    const bool wasRec = g.recording;
    g.karaoke = on;
    openAudio();   // 마이크를 포함해(또는 빼고) 장치를 다시 엶 — 반주는 그 자리에서 계속
    g.notify(on ? (g.st.deviceOk ? T("VOCAL EFFECT 켜짐 · 마이크 소리에 효과를 입혀 내보내요") : T("VOCAL EFFECT를 켰지만 장치를 열지 못했어요 (설정 확인)"))
                : (wasRec ? T("VOCAL EFFECT 꺼짐 · 마이크를 닫았어요 (녹음은 멈췄어요)") : T("VOCAL EFFECT 꺼짐 · 마이크를 닫고 반주만 재생해요")), 3.0);
}
void act::applyOut2() { openOut2(); saveSettings(); }
void act::resetHowl() { gVoice.howl.requestReset(); }

// =====================================================================  프레임 갱신 (UI 스레드)
static void updateFrame() {
    runUiTasks();
    collectRetired();
    // 두 번째 출력 켜기/끄기 즉시 반영
    static bool lastOut2 = g.p.out2On.load();
    if (g.p.out2On.load() != lastOut2) { lastOut2 = g.p.out2On.load(); if (lastOut2) openOut2(); else closeOut2(); }
    // 미터
    auto takeMax = [](AF& a) { return a.exchange(0.0f); };
    auto decay = [](float& d, float v) { d = std::max(d * 0.82f, v); };
    decay(g.st.inPk, takeMax(gVoice.meters.inPeak));
    decay(g.st.voicePk, takeMax(gVoice.meters.voicePeak));
    decay(g.st.outPk, gOutPk.exchange(0.0f));
    decay(g.st.compGr, takeMax(gVoice.meters.compGr));
    decay(g.st.deessGr, takeMax(gVoice.meters.deessGr));
    g.st.cpu = std::max(g.st.cpu * 0.97f, gLoad.exchange(0.0f));
    g.st.block = gLastFrames.load();
    g.st.deviceLost = gLost.load();
    if (gDev2Open) { g.st.out2FillMs = gOut2.fillMs(); g.st.out2Underruns = gOut2.underruns.load(); }

    // 곡 상태
    Track* t = gPlayer.track.load();
    auto& s = g.song;
    s.playing = gPlayer.playing.load();
    s.starved = gPlayer.starved.load();
    if (t && s.loaded) s.posSec = gPlayer.pos.load() * t->tempo / g.st.sr;
    if (gJob) { s.procProgress = gJob->progress(); if (gJob->finished()) { s.procProgress = 1.0f; } }
    if (gPlayer.ended.exchange(false)) {
        finalizeScore();
        if (g.recording && g.autoRecord) stopRecording();
        // 노래방 모드: 점수 화면을 보여 준 뒤 다음 곡
        if (g.autoNext) { if (g.tj.on && g.finalScore >= 0) g.tj.nextAt = act::now() + 6.5; else act::nextSong(); }
    }
    if (g.tj.nextAt > 0 && act::now() >= g.tj.nextAt) { g.tj.nextAt = 0; act::nextSong(); }
    // 음정 기록 + 점수
    PitchFrame pf;
    static double lastT = 0;
    static std::vector<PitchPoint> fresh; fresh.clear();
    while (gVoice.pitchQ.pop(&pf, 1)) {
        const double tt = pf.sample / (double)g.st.sr;
        PitchPoint pp{tt, pf.inMidi, pf.outMidi, pf.levelDb};
        g.pitch.push_back(pp); fresh.push_back(pp);
        g.pitchNow = tt;
    }
    // 박자 채점: 각 음정 점이 곡(가사)의 어느 시각에 부른 소리인지 — 지금 재생 위치에서 거슬러 올라가고, 왕복 지연만큼 당김
    if (!fresh.empty()) {
        const double tLast = fresh.back().t, lat = g.st.estLatencyMs / 1000.0, tempo = g.song.tempo > 0 ? g.song.tempo : 1.0;
        const float myKey = std::clamp(g.p.keyShift.load(), -12.0f, 12.0f);   // '내 목소리 키'를 바꾸기 전의 실제 음으로 채점
        for (const auto& pp : fresh) {
            const double dt = std::clamp(pp.t - lastT, 0.0, 0.05); lastT = pp.t;
            if (!(g.scoring && s.playing && !s.starved)) continue;
            const double songT = s.posSec - (tLast - pp.t + lat) * tempo - g.lyrics.offset;
            const float m = (pp.inMidi > 0 && pp.levelDb > -45) ? pp.inMidi - myKey : 0.0f;
            const bool present = m > 0 || pp.levelDb > -32;   // 음정이 안 잡혀도 큰 소리(랩·자음)면 부른 것으로
            g.scorer.add(g.lyrics.data.get(), songT, m, present, dt);
        }
    }
    while (!g.pitch.empty() && g.pitchNow - g.pitch.front().t > 10.0) g.pitch.pop_front();
    // 녹음
    if (g.recording) g.recSec = gRec.seconds();
}

// =====================================================================  D3D11 + 창
static ID3D11Device* gD3D = nullptr;
static ID3D11DeviceContext* gCtxD3D = nullptr;
static IDXGISwapChain* gSwap = nullptr;
static ID3D11RenderTargetView* gRTV = nullptr;
static UINT gResizeW = 0, gResizeH = 0;

static void createRT() {
    ID3D11Texture2D* bb = nullptr;
    gSwap->GetBuffer(0, IID_PPV_ARGS(&bb));
    gD3D->CreateRenderTargetView(bb, nullptr, &gRTV);
    bb->Release();
}
static bool createD3D(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60; sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd; sd.SampleDesc.Count = 1; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    const D3D_FEATURE_LEVEL fl[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL got;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, fl, 2, D3D11_SDK_VERSION, &sd, &gSwap, &gD3D, &got, &gCtxD3D);
    if (hr == DXGI_ERROR_UNSUPPORTED)
        hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, fl, 2, D3D11_SDK_VERSION, &sd, &gSwap, &gD3D, &got, &gCtxD3D);
    if (FAILED(hr)) return false;
    createRT();
    return true;
}
static ID3D11ShaderResourceView* gThumbSRV = nullptr;
static void releaseThumb() {
    if (gThumbSRV) { gThumbSRV->Release(); gThumbSRV = nullptr; }
    g.song.thumbTex = 0; g.song.thumbW = g.song.thumbH = 0;
}
void setThumbTexture(const std::vector<uint8_t>& px, int w, int h) {
    releaseThumb();
    if (!gD3D || w <= 0 || h <= 0 || px.size() < (size_t)w * h * 4) return;
    D3D11_TEXTURE2D_DESC d{}; d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_IMMUTABLE; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{px.data(), (UINT)(w * 4), 0};
    ID3D11Texture2D* t = nullptr;
    if (FAILED(gD3D->CreateTexture2D(&d, &init, &t))) return;
    gD3D->CreateShaderResourceView(t, nullptr, &gThumbSRV);
    t->Release();
    if (gThumbSRV) { g.song.thumbTex = (uint64_t)(uintptr_t)gThumbSRV; g.song.thumbW = w; g.song.thumbH = h; }
}

static ID3D11ShaderResourceView* makeSRV(const std::vector<uint8_t>& px, int w, int h) {
    if (!gD3D || w <= 0 || h <= 0 || px.size() < (size_t)w * h * 4) return nullptr;
    D3D11_TEXTURE2D_DESC d{}; d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_IMMUTABLE; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{px.data(), (UINT)(w * 4), 0};
    ID3D11Texture2D* t = nullptr; ID3D11ShaderResourceView* v = nullptr;
    if (FAILED(gD3D->CreateTexture2D(&d, &init, &t))) return nullptr;
    gD3D->CreateShaderResourceView(t, nullptr, &v);
    t->Release();
    return v;
}
// 노래방 모드 배경 동영상 프레임 → 그때그때 덮어쓰는 텍스처
static ID3D11Texture2D* gVidTex = nullptr;
static ID3D11ShaderResourceView* gVidSRV = nullptr;
static int gVidW = 0, gVidH = 0;
static void releaseVidTex() {
    if (gVidSRV) { gVidSRV->Release(); gVidSRV = nullptr; }
    if (gVidTex) { gVidTex->Release(); gVidTex = nullptr; }
    gVidW = gVidH = 0;
}
static bool uploadVidFrame(const std::vector<uint8_t>& px, int w, int h) {
    if (!gD3D || !gCtxD3D || w <= 0 || h <= 0 || px.size() < (size_t)w * h * 4) return false;
    if (!gVidTex || w != gVidW || h != gVidH) {
        releaseVidTex();
        D3D11_TEXTURE2D_DESC d{}; d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1;
        d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DYNAMIC;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(gD3D->CreateTexture2D(&d, nullptr, &gVidTex))) { gVidTex = nullptr; return false; }
        if (FAILED(gD3D->CreateShaderResourceView(gVidTex, nullptr, &gVidSRV))) { releaseVidTex(); return false; }
        gVidW = w; gVidH = h;
    }
    D3D11_MAPPED_SUBRESOURCE m{};
    if (FAILED(gCtxD3D->Map(gVidTex, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return false;
    for (int y = 0; y < h; ++y) memcpy((uint8_t*)m.pData + (size_t)y * m.RowPitch, px.data() + (size_t)y * w * 4, (size_t)w * 4);
    gCtxD3D->Unmap(gVidTex, 0);
    return true;
}

// 동영상: 무엇을 틀지 정하고 매 프레임 맞춤
//  노래방 모드: 배경 9 내 동영상(반복) · 10 유튜브 영상(노래 시각에 맞춤)
//  기본 모드: 가사 화면의 '유튜브 영상'을 켜 두었으면 그 곡의 영상(노래 시각에 맞춤)
static void updateBgVideo() {
    static double openedAt = 0;
    std::wstring want; bool sync = false;
    // 지금 곡에 '뮤직 비디오'를 체크했으면 기본·노래방 모드 모드 모두 그 곡의 영상을 배경으로
    { bool mv = false; std::lock_guard<std::mutex> lk(g.qmx); if (g.song.loaded) for (auto& q : g.queue) if (q.id == g.song.queueId) mv = q.mv; g.songMV = mv; }
    const bool vidBg = g.songMV || g.tj.bg == 9 || g.tj.bg == 10;
    const bool kWant = !g.tj.on && (g.kVideo || g.songMV) && g.lyricsPanelVisible;
    const bool active = (g.tj.on && vidBg) || kWant;
    bool songVid = false;
    if (g.tj.on && vidBg) { if (g.tj.bg == 9 && !g.songMV) { if (!g.tj.bgVideo.empty()) want = W(g.tj.bgVideo); } else songVid = true; }
    else if (kWant) songVid = true;
    if (songVid && g.song.loaded) {
        if (!gCurVideo.empty()) { want = gCurVideo; sync = true; }
        else {
            bool isUrl = false;
            { std::lock_guard<std::mutex> lk(g.qmx); for (auto& q : g.queue) if (q.id == g.song.queueId) isUrl = q.isUrl; }
            if (isUrl) fetchMissingVideo(g.song.queueId);
            else g.bgVid.status = T("영상이 없는 음악 파일이에요 (영상 파일을 넣으면 그 영상을 틀어요)");
        }
    }
    std::wstring ff; { std::lock_guard<std::mutex> lk(gToolsMx); ff = gTools.ffmpeg; }
    if (!want.empty() && ff.empty()) want.clear();
    if (want != vff::path()) {
        if (want.empty()) vff::close();
        else { vff::open(ff, want, !sync); openedAt = act::now(); }
        g.bgVid.tex = 0;
    }
    if (want.empty()) {
        g.bgVid.tex = 0;
        if (gVidTex) releaseVidTex();
        if (!active && !vidBg) g.bgVid.status.clear();
        else if (ff.empty()) g.bgVid.status = T("FFmpeg가 필요해요 (설정 → 노래방 모드 배경에서 설치)");
        else if (!active) g.bgVid.status = g.tj.bg == 9 && g.tj.bgVideo.empty() ? T("동영상을 골라 주세요") : T("노래방 모드에 들어가면 재생돼요");
        else if (g.tj.on && g.tj.bg == 9 && g.tj.bgVideo.empty()) g.bgVid.status = T("동영상을 골라 주세요");
        else if (songVid && !g.song.loaded) g.bgVid.status = T("곡을 재생하면 그 곡의 영상이 나와요");
        return;
    }
    const double vt = sync ? std::max(0.0, g.song.posSec) : act::now() - openedAt;
    static std::vector<uint8_t> buf;
    int w = 0, h = 0;
    if (vff::frameFor(vt, buf, w, h) && uploadVidFrame(buf, w, h)) { g.bgVid.tex = (uint64_t)(uintptr_t)gVidSRV; g.bgVid.w = w; g.bgVid.h = h; }
    g.bgVid.status = vff::status();
}

// 노래방 모드 배경 사진
static ID3D11ShaderResourceView* gBgImgSRV = nullptr;
static void loadTjBgImage() {
    if (gBgImgSRV) { gBgImgSRV->Release(); gBgImgSRV = nullptr; }
    g.bgImg = App::BgTex();
    if (g.tj.bgImage.empty()) return;
    const std::wstring path = W(g.tj.bgImage);
    static std::atomic<int> gen{0};
    const int my = ++gen;
    std::thread([path, my] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        std::vector<uint8_t> px; int w = 0, h = 0;
        const bool ok = imageDecodeFit(path, 1920, 1080, px, w, h);
        CoUninitialize();
        postUi([ok, px = std::move(px), w, h, my]() mutable {
            if (my != gen.load()) return;
            if (!ok) { g.bgImg.status = T("사진을 읽지 못했어요"); return; }
            if (gBgImgSRV) { gBgImgSRV->Release(); gBgImgSRV = nullptr; }
            gBgImgSRV = makeSRV(px, w, h);
            g.bgImg.tex = (uint64_t)(uintptr_t)gBgImgSRV; g.bgImg.w = w; g.bgImg.h = h;
        });
    }).detach();
}
std::wstring fileFilter(const char* koLabel, const wchar_t* pattern) {
    std::wstring f = W(T(koLabel)); f.push_back(L'\0'); f += pattern; f.push_back(L'\0');
    f += W(T("모든 파일")); f.push_back(L'\0'); f += L"*.*"; f.push_back(L'\0'); f.push_back(L'\0');
    return f;
}
static bool pickFile(const wchar_t* filter, std::wstring& out) {
    wchar_t file[MAX_PATH] = L"";
    OPENFILENAMEW ofn{}; ofn.lStructSize = sizeof ofn; ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFilter = filter; ofn.lpstrFile = file; ofn.nMaxFile = MAX_PATH; ofn.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return false;
    out = file; return true;
}
bool act::pickTjBgImage() {
    std::wstring src;
    if (!pickFile(fileFilter(T("사진 (jpg, png, bmp, gif, webp, heic)"), L"*.jpg;*.jpeg;*.png;*.bmp;*.gif;*.webp;*.heic").c_str(), src)) return false;
    if (!thumbCheckImage(src)) { g.notify(T("사진을 읽지 못했어요")); return false; }
    // 원본을 옮겨도 남도록 데이터 폴더의 backgrounds/ 에 복사 (예전에 복사해 둔 것은 지움)
    std::error_code ec;
    const fs::path dir = plat::dataDir() / L"backgrounds";
    fs::create_directories(dir, ec);
    std::wstring ext = fs::path(src).extension().wstring(); for (auto& c : ext) c = towlower(c);
    const fs::path dst = dir / (L"bg_" + std::to_wstring((long long)GetTickCount64()) + ext);
    fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
    if (ec) { g.notify(T("사진을 복사하지 못했어요")); return false; }
    if (!g.tj.bgImage.empty()) { const fs::path old(W(g.tj.bgImage)); if (old.parent_path() == dir) fs::remove(old, ec); }
    g.tj.bgImage = U(dst.wstring());
    loadTjBgImage();
    saveSettings();
    g.notify(T("노래방 모드 배경 사진을 바꿨어요"));
    return true;
}
bool act::pickTjBgVideo() {
    std::wstring src;
    if (!pickFile(fileFilter(T("동영상 (mp4, mov, mkv, webm, avi, wmv, m4v)"), L"*.mp4;*.mov;*.mkv;*.webm;*.avi;*.wmv;*.m4v;*.flv;*.ts").c_str(), src)) return false;
    g.tj.bgVideo = U(src);
    saveSettings();
    g.notify(g.ffmpegFound ? T("노래방 모드 배경 동영상을 골랐어요 (소리 없이 반복 재생)") : T("동영상을 골랐어요 · 재생하려면 FFmpeg를 설치해 주세요"));
    return true;
}

// 곡 정보 창: 미리보기 썸네일
static ID3D11ShaderResourceView* gMetaSRV = nullptr;
void act::metaThumbRelease() {
    if (gMetaSRV) { gMetaSRV->Release(); gMetaSRV = nullptr; }
    g.metaThumb.tex = 0; g.metaThumb.forId = -1; g.metaThumb.loading = false;
}
void setMetaThumbTexture(int queueId, const std::vector<uint8_t>& px, int w, int h) {
    if (g.metaThumb.forId != queueId) return;
    if (gMetaSRV) { gMetaSRV->Release(); gMetaSRV = nullptr; }
    gMetaSRV = makeSRV(px, w, h);
    g.metaThumb.tex = (uint64_t)(uintptr_t)gMetaSRV;
}
void act::metaThumbLoad(int queueId) {
    std::string yt, ut; bool found = false;
    { std::lock_guard<std::mutex> lk(g.qmx); for (auto& q : g.queue) if (q.id == queueId) { yt = q.ytId; ut = q.userThumb; found = true; } }
    if (gMetaSRV) { gMetaSRV->Release(); gMetaSRV = nullptr; }
    g.metaThumb.tex = 0; g.metaThumb.forId = queueId;
    g.metaThumb.loading = found && (!yt.empty() || !ut.empty());
    if (g.metaThumb.loading) thumbPreview(queueId, yt, ut);
}
// 고른 썸네일 적용 (UI 스레드). 빈 경로 = 원래대로
void applyUserThumb(int queueId, const std::string& u8path) {
    std::string yt; bool found = false;
    {
        std::lock_guard<std::mutex> lk(g.qmx);
        for (auto& q : g.queue) if (q.id == queueId) { q.userThumb = u8path; yt = q.ytId; found = true; }
    }
    if (!found) return;
    saveSettings();
    if (g.metaThumb.forId == queueId) act::metaThumbLoad(queueId);
    if (g.song.queueId == queueId && g.song.loaded) { releaseThumb(); thumbBegin(queueId, yt, u8path); }
    g.notify(u8path.empty() ? T("썸네일을 원래대로 되돌렸어요") : T("썸네일을 바꿨어요"));
    cleanThumbCache();   // 바꾸기 전 썸네일 파일 정리
}
void act::setSongThumb(int queueId, const std::string& src) {
    if (src.empty()) { applyUserThumb(queueId, ""); return; }
    const std::wstring w = W(src);
    if (!thumbCheckImage(w)) { g.notify(T("이미지를 읽지 못했어요 (jpg·png·bmp·gif·webp)")); return; }
    std::error_code ec;
    const fs::path dir = fs::path(cacheDirW()) / L"thumbs";
    fs::create_directories(dir, ec);
    std::wstring ext = fs::path(w).extension().wstring(); for (auto& c : ext) c = towlower(c);
    const fs::path dst = dir / (L"user_" + std::to_wstring(queueId) + L"_" + std::to_wstring((long long)GetTickCount64()) + ext);
    fs::copy_file(w, dst, fs::copy_options::overwrite_existing, ec);
    if (ec) { g.notify(T("이미지를 복사하지 못했어요")); return; }
    applyUserThumb(queueId, U(dst.wstring()));
}
bool act::pickImageFile(std::string& out) {
    wchar_t file[MAX_PATH] = L"";
    OPENFILENAMEW ofn{}; ofn.lStructSize = sizeof ofn; ofn.hwndOwner = GetActiveWindow();
    const std::wstring filter = fileFilter(T("이미지 (jpg, png, bmp, gif, webp)"), L"*.jpg;*.jpeg;*.png;*.bmp;*.gif;*.webp");
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = file; ofn.nMaxFile = MAX_PATH; ofn.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return false;
    out = U(file);
    return true;
}
// 썸네일 찾기 결과 그림
static std::vector<ID3D11ShaderResourceView*> gTsSRVs;
static void releaseTsTex() { for (auto* v : gTsSRVs) if (v) v->Release(); gTsSRVs.clear(); for (auto& h : g.ts.hits) h.tex = 0; }
void setThumbSearchTex(int gen, int index, const std::vector<uint8_t>& px, int w, int h) {
    if (g.ts.gen != gen || index < 0 || index >= (int)g.ts.hits.size()) return;
    if (auto* v = makeSRV(px, w, h)) { gTsSRVs.push_back(v); g.ts.hits[index].tex = (uint64_t)(uintptr_t)v; }
}
void act::thumbSearch(int queueId, int source, const std::string& q0) {
    std::string q = q0;
    while (!q.empty() && isspace((unsigned char)q.back())) q.pop_back();
    while (!q.empty() && isspace((unsigned char)q.front())) q.erase(q.begin());
    releaseTsTex();
    auto& S = g.ts;
    S.hits.clear(); S.forId = queueId; S.source = source; S.picking = false; S.pickIndex = -1;
    const int gen = ++S.gen;
    if (q.empty()) { S.busy = false; S.msg = T("가수와 제목을 입력하세요"); return; }
    S.busy = true; S.msg = source == 0 ? T("Apple Music에서 찾는 중…") : source == 1 ? T("Deezer에서 찾는 중…") : T("유튜브에서 찾는 중…");
    thumbSearchRun(gen, source, q, currentTools());
}
void act::thumbPick(int i) {
    auto& S = g.ts;
    if (S.picking || i < 0 || i >= (int)S.hits.size() || S.forId < 0) return;
    S.picking = true; S.pickIndex = i;
    thumbDownloadPick(S.forId, S.gen, S.hits[i].urls, S.hits[i].yt);
}
void act::thumbSearchClose() {
    ++g.ts.gen; releaseTsTex();
    g.ts.hits.clear(); g.ts.busy = g.ts.picking = false; g.ts.msg.clear(); g.ts.forId = -1;
}

// 유튜브 검색 결과 썸네일 텍스처들 (새 검색·창 닫기 때 정리)
static std::vector<ID3D11ShaderResourceView*> gSearchSRVs;
static std::atomic<int> gYtsGen{0};
int ytsCurrentGen() { return gYtsGen.load(); }
static void releaseSearchThumbs() {
    for (auto* v : gSearchSRVs) if (v) v->Release();
    gSearchSRVs.clear();
    for (auto& h : g.yts.hits) h.tex = 0;
}
void setSearchThumb(const std::string& id, const std::vector<uint8_t>& px, int w, int h) {
    if (!gD3D || px.size() < (size_t)w * h * 4) return;
    D3D11_TEXTURE2D_DESC d{}; d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_IMMUTABLE; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{px.data(), (UINT)(w * 4), 0};
    ID3D11Texture2D* t = nullptr; ID3D11ShaderResourceView* v = nullptr;
    if (FAILED(gD3D->CreateTexture2D(&d, &init, &t))) return;
    gD3D->CreateShaderResourceView(t, nullptr, &v);
    t->Release();
    if (!v) return;
    gSearchSRVs.push_back(v);
    for (auto& hit : g.yts.hits) if (hit.id == id) hit.tex = (uint64_t)(uintptr_t)v;
}
void act::ytSearch(const std::string& q0) {
    std::string q = q0;
    while (!q.empty() && isspace((unsigned char)q.back())) q.pop_back();
    while (!q.empty() && isspace((unsigned char)q.front())) q.erase(q.begin());
    auto& S = g.yts;
    S.open = true; S.query = q;
    releaseSearchThumbs(); S.hits.clear();
    const int gen = ++S.gen; gYtsGen = gen;
    if (q.empty()) { S.busy = false; S.msg = T("검색할 제목이나 가수를 입력하세요"); return; }
    const YtTools tools = currentTools();
    if (tools.ytdlp.empty()) {   // 처음 쓸 때: 도구를 받고 나서 이어서 검색
        gPendingSearch = q; S.busy = true;
        S.msg = T("유튜브 도구를 처음 한 번 받는 중이에요 (1~2분) · 끝나면 바로 검색해요");
        act::installTools();
        return;
    }
    S.busy = true; S.msg = T("유튜브에서 찾는 중…");
    std::thread([tools, q, gen] {
        std::vector<YtHit> hits; std::string err;
        const bool ok = ytSearch(tools, q, 15, hits, err, &gDlQuit);
        postUi([ok, hits, err, gen] {
            auto& S = g.yts;
            if (S.gen != gen) return;
            S.busy = false;
            std::vector<std::string> ids;
            for (auto& h : hits) { App::YtSearchUI::Hit x; x.id = h.id; x.title = h.title; x.channel = h.channel; x.dur = h.dur; x.views = h.views; S.hits.push_back(x); ids.push_back(h.id); }
            S.msg = !ok ? T("검색하지 못했어요: ") + err : hits.empty() ? T("검색 결과가 없어요") : std::string();
            if (!ids.empty()) searchThumbs(gen, ids);
        });
    }).detach();
}
void act::ytSearchRemote(const std::string& q0) {   // 리모컨 검색: 결과만 웹으로 (썸네일은 웹이 유튜브에서 직접)
    std::string q = q0;
    while (!q.empty() && isspace((unsigned char)q.back())) q.pop_back();
    while (!q.empty() && isspace((unsigned char)q.front())) q.erase(q.begin());
    auto& S = g.ytsRemote;
    S.open = true; S.query = q; S.hits.clear();
    const int gen = ++S.gen;
    if (q.empty()) { S.busy = false; S.msg = T("검색할 제목이나 가수를 입력하세요"); return; }
    const YtTools tools = currentTools();
    if (tools.ytdlp.empty()) {
        gPendingRemoteSearch = q; S.busy = true;
        S.msg = T("유튜브 도구를 처음 한 번 받는 중이에요 (1~2분) · 끝나면 바로 검색해요");
        act::installTools();
        return;
    }
    S.busy = true; S.msg = T("유튜브에서 찾는 중…");
    std::thread([tools, q, gen] {
        std::vector<YtHit> hits; std::string err;
        const bool ok = ytSearch(tools, q, 15, hits, err, &gDlQuit);
        postUi([ok, hits, err, gen] {
            auto& S = g.ytsRemote;
            if (S.gen != gen) return;
            S.busy = false;
            for (auto& h : hits) { App::YtSearchUI::Hit x; x.id = h.id; x.title = h.title; x.channel = h.channel; x.dur = h.dur; x.views = h.views; S.hits.push_back(x); }
            S.msg = !ok ? T("검색하지 못했어요: ") + err : hits.empty() ? T("검색 결과가 없어요") : std::string();
        });
    }).detach();
}
// ---- 재생목록: 곡 목록을 불러와 골라서 예약
void act::playlistOpen(const std::string& listId, bool remote, int sep) {
    auto& P = remote ? g.plRemote : g.pl;
    P.open = true; P.listId = listId; P.title.clear(); P.items.clear(); P.sep = sep;
    const int gen = ++P.gen;
    const YtTools tools = currentTools();
    if (tools.ytdlp.empty()) {   // 처음 쓸 때: 도구를 받고 나서 이어서
        (remote ? gPendingRemotePlaylist : gPendingPlaylist) = listId; P.busy = true;
        P.msg = T("유튜브 도구를 처음 한 번 받는 중이에요 (1~2분) · 끝나면 바로 불러와요");
        act::installTools();
        return;
    }
    P.busy = true; P.msg = T("재생목록을 불러오는 중…");
    std::thread([tools, listId, gen, remote] {
        std::string title, err; std::vector<YtListItem> items;
        const bool ok = ytPlaylist(tools, listId, 500, title, items, err, &gDlQuit);
        if (!ok) appLog("재생목록 불러오기 실패 (" + listId + "): " + err);
        postUi([ok, title, items, err, gen, remote] {
            auto& P = remote ? g.plRemote : g.pl;
            if (P.gen != gen) return;
            P.busy = false; P.title = title;
            for (auto& x : items) { App::PlaylistUI::Item it; it.id = x.id; it.title = x.title; it.channel = x.channel; it.dur = x.dur; it.avail = x.avail; it.sel = x.avail; P.items.push_back(it); }
            P.msg = !ok ? T("재생목록을 불러오지 못했어요: ") + err : std::string();
        });
    }).detach();
}
int act::playlistAdd(bool remote) {
    auto& P = remote ? g.plRemote : g.pl;
    std::vector<std::pair<std::string, std::string>> pick;
    for (auto& it : P.items) if (it.sel && it.avail) pick.push_back({it.id, it.title});
    const int sep = P.sep;
    act::playlistClose(remote);
    for (auto& [id, title] : pick) act::addUrl(ytlink::videoUrl(id), title, sep);
    if (!pick.empty()) g.notify(trf("재생목록에서 %d곡을 예약했어요 · 차례로 받아요", (int)pick.size()), 4);
    return (int)pick.size();
}
void act::playlistClose(bool remote) { auto& P = remote ? g.plRemote : g.pl; P.open = false; P.busy = false; ++P.gen; P.items.clear(); P.msg.clear(); }
void act::ytSearchRemoteClose() { auto& S = g.ytsRemote; S.open = false; S.busy = false; ++S.gen; S.hits.clear(); }
void act::ytSearchClose() {
    g.yts.open = false; g.yts.busy = false;
    gYtsGen = ++g.yts.gen;
    releaseSearchThumbs();
    g.yts.hits.clear();
    cleanThumbCache();   // 검색 결과 작은 그림 정리
}

// 화면 테마: 윈도우 앱 모드(라이트/다크) 읽기, 창 제목줄 색 맞추기
bool act::systemLightTheme() {
    static double last = -10; static bool light = false;
    const double now = act::now();
    if (now - last > 2.0) {
        last = now;
        DWORD v = 0, sz = sizeof v;
        if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &sz) == ERROR_SUCCESS)
            light = v != 0;
    }
    return light;
}
void act::themeChanged(bool light) {
    if (!gHwnd) return;
    BOOL dark = light ? FALSE : TRUE;
    static HMODULE dw = LoadLibraryW(L"dwmapi.dll");
    if (dw) { auto f = (HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD))GetProcAddress(dw, "DwmSetWindowAttribute"); if (f) f(gHwnd, 20, &dark, sizeof dark); }
}

// 노래방 모드: 테두리 없는 전체 화면 (모니터 크기)
static bool gFull = false;
static WINDOWPLACEMENT gPrevPlace = {sizeof(WINDOWPLACEMENT)};
void act::setTjMode(bool on) {
    g.tj.on = on;
    if (!gHwnd || on == gFull) return;
    if (on) {
        GetWindowPlacement(gHwnd, &gPrevPlace);
        MONITORINFO mi = {sizeof mi};
        GetMonitorInfoW(MonitorFromWindow(gHwnd, MONITOR_DEFAULTTONEAREST), &mi);
        gFull = true;
        SetWindowLongPtrW(gHwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(gHwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
    } else {
        gFull = false;
        SetWindowLongPtrW(gHwnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        SetWindowPlacement(gHwnd, &gPrevPlace);
        SetWindowPos(gHwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
}


extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

// 한글·일본어 입력: 조합 중인 글자를 입력 칸에 바로 넣고(조합이 바뀌면 지우고 다시), 확정되면 그대로 둠.
//  → 화면 왼쪽 위에 따로 뜨던 조합 창 없이 칸 안에서 바로 보임
static int gImeLen = 0;   // 지금 입력 칸에 들어가 있는 '조합 중' 글자 수
static void imeErase(int n) { ImGuiIO& io = ImGui::GetIO(); for (int i = 0; i < n; ++i) { io.AddKeyEvent(ImGuiKey_Backspace, true); io.AddKeyEvent(ImGuiKey_Backspace, false); } }
static int imeType(const std::wstring& s) {
    ImGuiIO& io = ImGui::GetIO(); int n = 0;
    for (wchar_t c : s) { io.AddInputCharacterUTF16(c); if (c < 0xDC00 || c > 0xDFFF) ++n; }   // 서로게이트 쌍은 한 글자
    return n;
}
static std::wstring imeString(HIMC imc, DWORD kind) {
    const LONG bytes = ImmGetCompositionStringW(imc, kind, nullptr, 0);
    if (bytes <= 0) return {};
    std::wstring w(bytes / sizeof(wchar_t), L'\0');
    ImmGetCompositionStringW(imc, kind, &w[0], bytes);
    return w;
}
static bool imeForUs() { return ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput; }

static LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {   // IME 는 ImGui 보다 먼저
        case WM_IME_SETCONTEXT:   // 윈도우 기본 조합 창 숨기기 (후보 창은 그대로)
            lParam &= ~ISC_SHOWUICOMPOSITIONWINDOW;
            return DefWindowProcW(hWnd, msg, wParam, lParam);
        case WM_IME_STARTCOMPOSITION:
            gImeLen = 0;
            if (imeForUs()) return 0;
            break;
        case WM_IME_COMPOSITION:
            if (imeForUs()) {
                if (HIMC imc = ImmGetContext(hWnd)) {
                    if (lParam & GCS_RESULTSTR) { imeErase(gImeLen); gImeLen = 0; imeType(imeString(imc, GCS_RESULTSTR)); }
                    if (lParam & GCS_COMPSTR) { imeErase(gImeLen); gImeLen = imeType(imeString(imc, GCS_COMPSTR)); }
                    ImmReleaseContext(hWnd, imc);
                }
                return 0;
            }
            break;
        case WM_IME_ENDCOMPOSITION:
            if (gImeLen > 0) { imeErase(gImeLen); gImeLen = 0; }   // 확정 없이 끝남(취소) → 조합 글자 지움
            if (imeForUs()) return 0;
            break;
        case WM_IME_CHAR:
            if (imeForUs()) return 0;   // 확정 글자는 위에서 이미 넣음
            break;
    }
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) return true;
    switch (msg) {
        case WM_SIZE:
            if (wParam == SIZE_MINIMIZED) return 0;
            gResizeW = LOWORD(lParam); gResizeH = HIWORD(lParam);
            return 0;
        case WM_GETMINMAXINFO: {
            if (gFull) break;   // 전체 화면(노래방 모드)은 모니터가 작아도 그대로
            const UINT dpi = GetDpiForWindow(hWnd);
            ((MINMAXINFO*)lParam)->ptMinTrackSize = {MulDiv(1180, dpi, 96), MulDiv(760, dpi, 96)};
            return 0;
        }
        case WM_DPICHANGED: {
            const RECT* r = (const RECT*)lParam;
            SetWindowPos(hWnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_SYSCOMMAND: if ((wParam & 0xfff0) == SC_KEYMENU) return 0; break;
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

// =====================================================================  글꼴
// 동봉 글꼴: fonts\NotoSansCJK-Regular.ttc / NotoSansCJK-Bold.ttc (Noto Sans CJK, SIL Open Font License 1.1)
//  파일 하나에 일본어(0)·한국어(1)·중국어 간체(2)·번체(3) 얼굴이 들어 있어서, 한 번만 읽어 얼굴마다 씀
//  동봉 글꼴에 없는 글자(일부 동유럽 문자·기호)만 Windows 기본 글꼴(Segoe UI, Segoe UI Symbol)로 채움
//  fonts 폴더가 없으면 예전처럼 Windows 글꼴(맑은 고딕·Yu Gothic·Microsoft YaHei/JhengHei)로
static std::vector<char> gFontData[2], gFallbackData[3];
static bool readFileAll(const fs::path& p, std::vector<char>& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return out.size() > 1024;
}
static GuiFonts loadFonts(ImGuiIO& io) {
    GuiFonts gf;
    wchar_t winDir[MAX_PATH]; GetWindowsDirectoryW(winDir, MAX_PATH);
    const fs::path sysFonts = fs::path(winDir) / L"Fonts";
    const fs::path own = plat::dataDir() / L"fonts";
    auto memFont = [&](std::vector<char>& buf, int faceNo, bool merge) {
        ImFontConfig c; c.FontNo = faceNo; c.MergeMode = merge; c.FontDataOwnedByAtlas = false;
        return io.Fonts->AddFontFromMemoryTTF(buf.data(), (int)buf.size(), 15.0f, &c);
    };
    const bool fb0 = readFileAll(sysFonts / L"segoeui.ttf", gFallbackData[0]);
    const bool fb1 = readFileAll(sysFonts / L"segoeuib.ttf", gFallbackData[1]);
    const bool fb2 = readFileAll(sysFonts / L"seguisym.ttf", gFallbackData[2]);
    auto mergeFallback = [&](bool bold) {
        if (bold ? fb1 : fb0) memFont(gFallbackData[bold ? 1 : 0], 0, true);
        if (fb2) memFont(gFallbackData[2], 0, true);
    };
    if (readFileAll(own / L"NotoSansCJK-Regular.ttc", gFontData[0]) && readFileAll(own / L"NotoSansCJK-Bold.ttc", gFontData[1])) {
        for (int w = 0; w < 2; ++w)
            for (int face = 0; face < 4; ++face) {
                ImFont* f = memFont(gFontData[w], face, false);
                if (f) mergeFallback(w == 1);
                gf.face[w][face] = f;
            }
        if (gf.face[0][1] && gf.face[1][1]) { appLog("글꼴: 동봉한 Noto Sans CJK"); return gf; }
        appLog("글꼴: 동봉한 Noto Sans CJK를 읽지 못해 Windows 글꼴을 씀");
    } else appLog("글꼴: fonts 폴더가 없어 Windows 글꼴을 씀");
    // Windows 글꼴로 대신
    const std::string fonts = U(sysFonts.wstring()) + "\\";
    auto has = [&](const char* f) { std::error_code ec; return fs::exists(W(fonts + f), ec); };
    ImFontConfig merge; merge.MergeMode = true;
    auto add = [&](std::initializer_list<const char*> chain) -> ImFont* {   // 첫 글꼴 + 나머지 합치기
        ImFont* f = nullptr;
        for (const char* n : chain) {
            if (!has(n)) continue;
            if (!f) f = io.Fonts->AddFontFromFileTTF((fonts + n).c_str(), 15.0f);
            else io.Fonts->AddFontFromFileTTF((fonts + n).c_str(), 15.0f, &merge);
        }
        return f;
    };
    gf.face[0][1] = add({"malgun.ttf", "seguisym.ttf", "YuGothM.ttc", "msyh.ttc"});
    gf.face[1][1] = add({"malgunbd.ttf", "seguisym.ttf", "YuGothB.ttc", "msyhbd.ttc"});
    gf.face[0][0] = add({"YuGothM.ttc", "meiryo.ttc", "msgothic.ttc", "malgun.ttf"});
    gf.face[1][0] = add({"YuGothB.ttc", "meiryob.ttc", "msgothic.ttc", "malgunbd.ttf"});
    gf.face[0][2] = add({"msyh.ttc", "malgun.ttf"});
    gf.face[1][2] = add({"msyhbd.ttc", "malgunbd.ttf"});
    gf.face[0][3] = add({"msjh.ttc", "malgun.ttf"});
    gf.face[1][3] = add({"msjhbd.ttc", "malgunbd.ttf"});
    if (!gf.face[0][1]) gf.face[0][1] = io.Fonts->AddFontDefault();
    if (!gf.face[1][1]) gf.face[1][1] = gf.face[0][1];
    return gf;
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR cmdLine, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    OleInitialize(nullptr);   // 끌어 놓기 (RegisterDragDrop)
    MFStartup(MF_VERSION);
    SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);

    // 설정
    act::builtinPreset(0);
    const DeviceChoice dc = loadSettings();
    g.toast.clear();
    refreshPresetList();
    act::refreshRecordings();
    { std::lock_guard<std::mutex> lk(g.qmx); for (auto& q : g.queue) q.id = ++gNextId; }
    cleanOrphanMedia();   // 예약 목록에서 지운 곡의 받은 파일
    cleanThumbCache();
    upd::cleanup();       // 지난 업데이트가 남긴 파일
    kara::kata::cmuPath() = plat::dataDir() / L"dic" / L"cmudict.txt";   // 영어 가사 가타카나 읽기 사전 (처음 쓸 때 읽음)
    if (cmdLine && wcsstr(cmdLine, L"--updated")) {
        g.upd.justUpdated = true;
        g.notify(trf("KaraEnv %s로 업데이트했어요", KARAENV_VERSION), 6);
        appLog(std::string("업데이트 완료: ") + KARAENV_VERSION);
    }

    // 오디오
    ma_context_config cc = ma_context_config_init();
    cc.threadPriority = ma_thread_priority_realtime;
    if (ma_context_init(nullptr, 0, &cc, &gCtx) != MA_SUCCESS) { MessageBoxW(nullptr, W(T("오디오 시스템을 초기화할 수 없습니다.")).c_str(), L"KaraEnv", MB_ICONERROR); return 1; }
    enumerateDevices();
    g.selIn = findByName(g.inDevs, dc.in, true);
    g.selOut = findByName(g.outDevs, dc.out, false);
    g.selOut2 = dc.out2.empty() ? g.selOut : findByName(g.outDevs, dc.out2, false);
    g.voice = &gVoice; g.rec = &gRec; g.out2 = &gOut2;
    openAudio();
    refreshTools();
    gDl = std::thread(downloadLoop);
    gSep = std::thread(sepLoop);
    if (g.remoteOn) act::remoteEnable(true);
    refreshSepTools();

    // 창
    WNDCLASSEXW wc = {sizeof wc, CS_CLASSDC, WndProc, 0, 0, hInst, LoadIconW(hInst, L"IDI_APP"), LoadCursorW(nullptr, IDC_ARROW), nullptr, nullptr, L"KaraEnv", nullptr};
    if (!wc.hIcon) wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    RegisterClassExW(&wc);
    const UINT sysDpi = GetDpiForSystem();
    const float scale = sysDpi / 96.0f;
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"KaraEnv", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                              (int)(1440 * scale), (int)(900 * scale), nullptr, nullptr, hInst, nullptr);
    gHwnd = hwnd;
    // 다크 타이틀바
    { BOOL dark = TRUE; HMODULE dw = LoadLibraryW(L"dwmapi.dll");
      if (dw) { auto f = (HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD))GetProcAddress(dw, "DwmSetWindowAttribute"); if (f) f(hwnd, 20, &dark, sizeof dark); } }
    if (!createD3D(hwnd)) { MessageBoxW(nullptr, W(T("Direct3D 11을 초기화할 수 없습니다.")).c_str(), L"KaraEnv", MB_ICONERROR); return 1; }
    ShowWindow(hwnd, SW_SHOWDEFAULT); UpdateWindow(hwnd);
    gDropTarget = new DropTarget(hwnd);
    RegisterDragDrop(hwnd, gDropTarget);
    loadTjBgImage();   // 노래방 모드 배경 사진
    if (g.upd.autoCheck) act::checkUpdate(false);   // 새 버전 확인 (백그라운드)

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(gD3D, gCtxD3D);
    GuiFonts gf = loadFonts(io);
    gf.logo = guiAddLogoFont();
    float curScale = GetDpiForWindow(hwnd) / 96.0f;
    guiSetup(gf, curScale);

    double lastSave = act::now();
    bool done = false;
    while (!done) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg); DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;
        if (IsIconic(hwnd)) { updateFrame(); Sleep(30); continue; }
        if (gResizeW && gResizeH) {
            if (gRTV) { gRTV->Release(); gRTV = nullptr; }
            gSwap->ResizeBuffers(0, gResizeW, gResizeH, DXGI_FORMAT_UNKNOWN, 0);
            gResizeW = gResizeH = 0; createRT();
        }
        float sc = GetDpiForWindow(hwnd) / 96.0f * std::clamp(g.uiScale, 0.8f, 2.0f);   // 윈도우 배율 × 화면 크기 설정
        { RECT cr; if (GetClientRect(hwnd, &cr)) sc = guiFitScale(sc, (float)(cr.right - cr.left), (float)(cr.bottom - cr.top)); }   // 창이 작으면 겹치지 않게 줄임
        sc = std::floor(sc * 50.0f + 0.01f) / 50.0f;   // 창 크기를 끄는 동안 글꼴을 너무 자주 다시 만들지 않게 (2% 단위)
        if (std::fabs(sc - curScale) > 0.01f) { curScale = sc; guiSetup(gf, curScale); }
        updateFrame();
        updateBgVideo();
        remoteTick();
        ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();
        guiDraw();
        {   // 글 입력 칸이 아닐 때는 IME를 떼어 한글 모드에서도 단축키(J·S·K 등)가 영문 키로 들어오게
            static int imeOn = -1;
            const int want = ImGui::GetIO().WantTextInput ? 1 : 0;
            if (want != imeOn) { ImmAssociateContextEx(hwnd, nullptr, want ? IACE_DEFAULT : 0); imeOn = want; }
        }
        ImGui::Render();
        const float clear[4] = {10 / 255.f, 10 / 255.f, 11 / 255.f, 1};
        gCtxD3D->OMSetRenderTargets(1, &gRTV, nullptr);
        gCtxD3D->ClearRenderTargetView(gRTV, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        gSwap->Present(1, 0);
        if (act::now() - lastSave > 30) { saveSettings(); lastSave = act::now(); }
    }

    // 종료
    saveSettings();
    remote::stop();
    gDlQuit = true; gDlCancelJob = true;
    gLoaderCancel = true;
    if (gLoader.joinable()) gLoader.join();
    if (gDl.joinable()) gDl.join();
    gSepCancelJob = true;
    if (gSep.joinable()) { if (gSepInstalling) gSep.detach(); else gSep.join(); }   // AI 파일을 받는 중이면 기다리지 않음
    if (gInstaller.joinable()) gInstaller.join();
    if (gFfInstaller.joinable()) { if (g.ffBusy) gFfInstaller.detach(); else gFfInstaller.join(); }   // 받는 중이면 기다리지 않음
    joinUpd();
    vff::close();
    if (g.recording) stopRecording();
    retryPendingDeletes();
    closeOut2();
    if (gDevOpen) ma_device_uninit(&gDev);
    if (gJob) gJob->cancelAndJoin();
    delete gPlayer.track.exchange(nullptr);
    for (auto& r : gRetired) delete r.t;
    ma_context_uninit(&gCtx);
    ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
    releaseThumb();
    releaseSearchThumbs();
    releaseVidTex();
    if (gRTV) gRTV->Release();
    if (gSwap) gSwap->Release();
    if (gCtxD3D) gCtxD3D->Release();
    if (gD3D) gD3D->Release();
    RevokeDragDrop(hwnd); if (gDropTarget) { gDropTarget->Release(); gDropTarget = nullptr; }
    DestroyWindow(hwnd); UnregisterClassW(wc.lpszClassName, hInst);
    MFShutdown();
    CoUninitialize();
    if (!gRelaunch.empty()) {   // 업데이트한 새 프로그램 실행
        std::wstring cmd = L"\"" + gRelaunch.wstring() + L"\" --updated";
        STARTUPINFOW si{}; si.cb = sizeof si; PROCESS_INFORMATION pi{};
        const std::wstring dir = gRelaunch.parent_path().wstring();
        if (CreateProcessW(gRelaunch.c_str(), &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    }
    return 0;
}
