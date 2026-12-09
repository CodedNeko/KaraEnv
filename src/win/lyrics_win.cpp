// lyrics_win.cpp — 가사 가져오기 (LRCLIB · 유튜브 자막 · .lrc 파일), 캐시, 싱크 조절
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../version.h"
#include "../i18n.h"
#include <windows.h>
#include <commdlg.h>
#include <winhttp.h>
#include <objbase.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <thread>

#include "../app.h"
#include "../gui.h"
#include "../lyrics.h"
#include "../japanese.h"
#include "../lyrics_export.h"
#include "winapp.h"

namespace fs = std::filesystem;
using namespace kara;

// ---------------------------------------------------------------- HTTP (WinHTTP, HTTPS)
bool httpGet(const std::wstring& host, const std::wstring& path, std::string& body, int& status) {
    body.clear(); status = 0;
    HINTERNET s = WinHttpOpen(L"KaraEnv/" KARAENV_VERSION L" (Windows karaoke app)", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) s = WinHttpOpen(L"KaraEnv/" KARAENV_VERSION L" (Windows karaoke app)", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return false;
    WinHttpSetTimeouts(s, 6000, 6000, 10000, 15000);
    bool ok = false;
    HINTERNET c = WinHttpConnect(s, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    if (r && WinHttpSendRequest(r, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) {
        DWORD code = 0, sz = sizeof code;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
        status = (int)code;
        for (;;) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(r, &avail) || avail == 0) break;
            std::string chunk(avail, '\0'); DWORD got = 0;
            if (!WinHttpReadData(r, &chunk[0], avail, &got) || got == 0) break;
            body.append(chunk.data(), got);
            if (body.size() > 8 * 1024 * 1024) break;
        }
        ok = true;
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return ok;
}
static bool lrclibSearch(const std::string& q, Json& out, int& status) {
    std::string body;
    if (!httpGet(L"lrclib.net", wFromU8("/api/search?q=" + urlEncode(q)), body, status)) return false;
    return status == 200 && parseJson(body, out) && out.type == Json::Arr;
}

// ---------------------------------------------------------------- 캐시 (cache/lyrics/<key>.txt + .meta)
static fs::path lyricsDir() { fs::path d = fs::path(cacheDirW()) / L"lyrics"; std::error_code ec; fs::create_directories(d, ec); return d; }
static std::string songKey(const LyricsSongInfo& s) {
    if (!s.ytId.empty()) return "yt_" + s.ytId;
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : s.filePath.empty() ? s.title : s.filePath) { h ^= c; h *= 1099511628211ull; }
    char b[256]; snprintf(b, sizeof b, "f_%016llx", (unsigned long long)h); return b;
}
static std::string readFile(const fs::path& p) {
    std::ifstream f(p, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); return ss.str();
}
// UTF-8이 아니면 CP949(한국어 윈도우 기본)로 간주해 변환, BOM 제거
static std::string toUtf8Text(std::string s) {
    if (s.size() >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) return s.substr(3);
    if (s.size() >= 2 && (unsigned char)s[0] == 0xFF && (unsigned char)s[1] == 0xFE) {  // UTF-16LE
        std::wstring w((s.size() - 2) / 2, L'\0'); memcpy(&w[0], s.data() + 2, w.size() * 2); return u8FromW(w);
    }
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), nullptr, 0) > 0) return s;
    const int n = MultiByteToWideChar(949, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0'); MultiByteToWideChar(949, 0, s.data(), (int)s.size(), &w[0], n);
    return u8FromW(w);
}
struct CacheMeta { std::string type, source; double offset = 0; bool approx = false; int confirmed = 1; };   // confirmed: 사용자가 싱크를 확인했는지 (예전 캐시는 확인된 것으로)
static void saveCache(const std::string& key, const LyricsBlob& b, const CacheMeta& m) {
    { std::ofstream f(lyricsDir() / wFromU8(key + ".txt"), std::ios::binary | std::ios::trunc); f << b.content; }
    std::ofstream f(lyricsDir() / wFromU8(key + ".meta"), std::ios::binary | std::ios::trunc);
    f << "type=" << b.type << "\nsource=" << m.source << "\noffset=" << m.offset << "\napprox=" << (m.approx ? 1 : 0) << "\nconfirmed=" << m.confirmed << "\n";
}
static bool loadCache(const std::string& key, LyricsBlob& b, CacheMeta& m) {
    std::ifstream f(lyricsDir() / wFromU8(key + ".meta"), std::ios::binary);
    if (!f) return false;
    std::string line;
    while (std::getline(f, line)) {
        const size_t e = line.find('='); if (e == std::string::npos) continue;
        const std::string k = line.substr(0, e), v = line.substr(e + 1);
        if (k == "type") m.type = v; else if (k == "source") m.source = v;
        else if (k == "offset") m.offset = atof(v.c_str()); else if (k == "approx") m.approx = v == "1";
        else if (k == "confirmed") m.confirmed = atoi(v.c_str());
    }
    b.type = m.type; b.content = readFile(lyricsDir() / wFromU8(key + ".txt"));
    return !b.type.empty() && (b.type == "none" || !b.content.empty());
}

// ---------------------------------------------------------------- 현재 곡 상태 (UI 스레드)
static LyricsSongInfo gInfo;
static std::string gKey;
static LyricsBlob gBlob;
static CacheMeta gMeta;
static int gGen = 0;
static std::shared_ptr<std::atomic<bool>> gCancel;
static std::shared_ptr<Json> gSearchJson;

// 첫 소절 싱크 안내 시작 (싱크를 아직 확인하지 않은 동기 가사)
static void startGuide(const Lyrics& L) {
    auto& G = g.lyrics.guide;
    G = App::LyricsUI::SyncGuide();
    if (!L.synced) return;
    for (auto& l : L.lines) if (!l.text.empty()) {
        G.active = true; G.firstT = l.t; G.firstText = l.text;
        G.fromStart = g.song.posSec - g.lyrics.offset < l.t - 0.5;
        break;
    }
}
static void applyResult(int gen, std::shared_ptr<Lyrics> L, LyricsBlob blob, CacheMeta meta, std::string status) {
    if (gen != gGen) return;
    g.lyrics.busy = false;
    g.lyrics.data = L;
    g.lyrics.offset = meta.offset; g.lyrics.approx = meta.approx;
    g.lyrics.status = status;
    gBlob = blob; gMeta = meta;
    g.lyrics.guide = App::LyricsUI::SyncGuide();
    if (L && L->synced && !meta.confirmed) startGuide(*L);
}
static void persistMeta() { if (!gKey.empty() && !gBlob.type.empty()) { gMeta.offset = g.lyrics.offset; saveCache(gKey, gBlob, gMeta); } }

// 일본어 곡이면 독음(루비) 준비
static void prepareRuby(Lyrics& L) {
    if (!L.synced) return;
    bool kana = false; for (auto& l : L.lines) if (hasKana(l.text)) { kana = true; break; }
    if (kana) buildRubyWindows(L);
    applyRubyOverrides(L);   // 가사 편집에서 고친 독음
}
static std::string statusFor(const Lyrics& L, const CacheMeta& m) {
    std::string s = T((m.source.empty() ? L.source : m.source).c_str());   // 출처 이름은 한국어로 저장, 보일 때 번역
    if (L.japanese) s += L.rubyFromAnalyzer ? T(" · 한글 독음") : T(" · 독음(가나만 — 일본어 사전을 불러오지 못함, KaraEnv.log 참고)");
    if (!L.synced && !L.plain.empty()) s += T(" · 싱크 없음");
    if (m.approx) s += T(" · 곡 길이가 달라 싱크 조정 필요");
    return s;
}

// ---------------------------------------------------------------- 자동 검색 작업
static void worker(int gen, LyricsSongInfo info, std::string key, std::shared_ptr<std::atomic<bool>> cancel) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    auto post = [&](std::shared_ptr<Lyrics> L, LyricsBlob b, CacheMeta m, std::string st) { postUi([=] { applyResult(gen, L, b, m, st); }); };
    auto status = [&](const std::string& s) { postUi([=] { if (gen == gGen) g.lyrics.status = s; }); };
    LyricsBlob blob; CacheMeta meta;
    std::shared_ptr<Lyrics> L;

    // 1) 캐시
    if (loadCache(key, blob, meta)) {
        if (blob.type == "none") { post(nullptr, blob, meta, T("가사를 찾지 못했어요 · 가사 검색으로 직접 고를 수 있어요")); CoUninitialize(); return; }
        L = std::make_shared<Lyrics>(lyricsFromBlob(blob, info.lenSec));
        prepareRuby(*L);
        post(L, blob, meta, statusFor(*L, meta)); CoUninitialize(); return;
    }
    // 2) 같은 이름의 .lrc 파일 (로컬 곡)
    if (!info.filePath.empty()) {
        fs::path p = fs::path(wFromU8(info.filePath)); p.replace_extension(L".lrc");
        std::error_code ec;
        if (fs::exists(p, ec)) {
            blob = {"lrc", toUtf8Text(readFile(p))};
            L = std::make_shared<Lyrics>(parseLRC(blob.content, info.lenSec));
            meta.source = "LRC 파일";
        }
    }
    // 3) LRCLIB (설정에서 '온라인에서 가사 자동으로 찾기'를 끄면 건너뜀)
    const bool online = g.lyrics.autoOnline;
    std::shared_ptr<Lyrics> plainFallback; LyricsBlob plainBlob;
    if (online && (!L || !L->synced)) {
        status(T("LRCLIB에서 가사 찾는 중…"));
        Json pool; pool.type = Json::Arr;
        int chosen = -1; bool approx = false;
        std::vector<std::string> done;
        for (const SongQuery& q : buildQueries(info.title, info.artist, info.track, info.uploader)) {
            if (cancel->load()) { CoUninitialize(); return; }
            const std::string qs = q.q.empty() ? q.artist + " " + q.track : q.q;
            std::string a = normKey(q.artist), t = normKey(q.track);
            const std::string nk = q.q.empty() ? (a < t ? a + "|" + t : t + "|" + a) : normKey(q.q);
            if (std::find(done.begin(), done.end(), nk) != done.end()) continue;
            done.push_back(nk);
            if (done.size() > 4) break;
            Json arr; int st = 0;
            if (!lrclibSearch(qs, arr, st)) { if (st == 429 || st == 0) break; continue; }
            for (auto& x : arr.a) pool.a.push_back(x);
            const int b = pickLrclib(arr, info.lenSec, info.title + " " + info.artist + " " + info.track);
            if (b >= 0) { chosen = (int)pool.a.size() - (int)arr.a.size() + b; if (arr.a[b]["syncedLyrics"].type == Json::Str) break; }
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
        }
        const bool strictSynced = chosen >= 0 && pool.a[chosen]["syncedLyrics"].type == Json::Str;
        if (!strictSynced) {  // 길이가 많이 다른 버전(노래방·MV)이라도 제목이 맞는 동기 가사
            const int loose = pickLrclib(pool, info.lenSec, info.title + " " + info.artist + " " + info.track, 150.0, true);
            if (loose >= 0 && (chosen < 0 || pool.a[loose]["syncedLyrics"].type == Json::Str)) chosen = loose;
        }
        if (chosen >= 0) approx = std::fabs(pool.a[chosen]["duration"].num() - info.lenSec) > 25.0;
        if (chosen >= 0) {
            const Json& r = pool.a[chosen];
            auto C = std::make_shared<Lyrics>(lyricsFromLrclib(r, info.lenSec));
            LyricsBlob b;
            if (C->wordSync) b = {"yaml", r["lyricsfile"].s};
            else if (C->synced) b = {"lrc", r["syncedLyrics"].s};
            else b = {"plain", r["plainLyrics"].s};
            if (C->synced) { L = C; blob = b; meta.source = C->source; meta.approx = approx; }
            else if (!C->plain.empty()) { plainFallback = C; plainBlob = b; }
        }
    }
    // 4) 유튜브 자막
    if (online && (!L || !L->synced) && info.isUrl && !info.ytId.empty() && !cancel->load()) {
        status(T("유튜브 자막 확인 중…"));
        std::vector<std::wstring> files; bool isAuto = false;
        if (ytSubtitles(currentTools(), info.ytId, cacheDirW(), files, isAuto, cancel.get())) {
            for (auto& f : files) {
                const std::string txt = toUtf8Text(readFile(f));
                auto C = std::make_shared<Lyrics>(parseVTT(txt, info.lenSec));
                if (C->lines.size() >= 6) {
                    L = C; blob = {"vtt", txt};
                    meta.source = isAuto ? "유튜브 자동 자막 (부정확할 수 있음)" : "유튜브 자막";
                    meta.approx = false;
                    break;
                }
            }
        }
    }
    if (cancel->load()) { CoUninitialize(); return; }
    // 5) 싱크 없는 가사라도
    if ((!L || L->empty()) && plainFallback) { L = plainFallback; blob = plainBlob; meta.source = "LRCLIB"; }
    if (!L || L->empty()) {
        blob = {"none", ""}; meta = CacheMeta(); meta.type = "none";
        if (online) saveCache(key, blob, meta);   // 자동 찾기를 껐을 때는 '없음'을 기억하지 않음 (다시 켜면 찾도록)
        post(nullptr, blob, meta, online ? T("가사를 찾지 못했어요 · 가사 검색으로 직접 고를 수 있어요") : T("온라인 가사 자동 찾기를 꺼 두었어요 · 가사 검색이나 가져오기를 쓰세요"));
        CoUninitialize(); return;
    }
    meta.confirmed = 0;   // 처음 찾은 가사: 첫 소절에서 싱크를 확인하도록 안내
    // 6) 자동 싱크 (원곡처럼 목소리가 있는 음원일 때만 적용됨)
    if (L->synced && info.audio) {
        status(T("가사 싱크 맞추는 중…"));
        AlignResult a = autoAlignLyrics(info.audio->pcm.data(), info.audio->frames, info.audio->sr, *L);
        if (a.ok) meta.offset = a.offset;
    }
    meta.type = blob.type;
    saveCache(key, blob, meta);
    prepareRuby(*L);
    post(L, blob, meta, statusFor(*L, meta));
    CoUninitialize();
}

void lyricsBegin(const LyricsSongInfo& info) {
    if (gCancel) gCancel->store(true);
    gCancel = std::make_shared<std::atomic<bool>>(false);
    ++gGen;
    gInfo = info; gKey = songKey(info);
    gBlob = LyricsBlob(); gMeta = CacheMeta();
    g.lyrics.data.reset(); g.lyrics.busy = true; g.lyrics.offset = 0; g.lyrics.approx = false; g.lyrics.guide = App::LyricsUI::SyncGuide();
    g.lyrics.status = T("가사 찾는 중…");
    g.lyrics.hits.clear(); g.lyrics.searchMsg.clear();
    std::thread(worker, gGen, info, gKey, gCancel).detach();
}

// ---------------------------------------------------------------- 사용자 동작
void act::lyricsRetry() {
    if (gKey.empty()) return;
    std::error_code ec;
    fs::remove(lyricsDir() / wFromU8(gKey + ".meta"), ec);
    lyricsBegin(gInfo);
}
void act::lyricsRefind(const std::string& track, const std::string& artist, const std::string& title) {
    if (gKey.empty()) return;
    gInfo.track = track; gInfo.artist = artist; if (!title.empty()) gInfo.title = title;
    act::lyricsRetry();
}
void act::lyricsSearch(const std::string& q0) {
    const std::string q = trim(q0);
    if (q.empty()) return;
    g.lyrics.searching = true; g.lyrics.searchMsg = T("검색 중…"); g.lyrics.hits.clear();
    std::thread([q] {
        Json arr; int st = 0;
        const bool ok = lrclibSearch(q, arr, st);
        auto res = std::make_shared<Json>(std::move(arr));
        postUi([ok, st, res] {
            g.lyrics.searching = false;
            if (!ok) { g.lyrics.searchMsg = st == 429 ? T("요청이 많아 잠시 후 다시 시도해 주세요") : T("검색하지 못했어요 (인터넷 연결 확인)"); return; }
            gSearchJson = res;
            g.lyrics.hits.clear();
            for (auto& r : res->a) {
                LyricsHit h; h.track = r["trackName"].str(); h.artist = r["artistName"].str(); h.duration = r["duration"].num();
                h.synced = r["syncedLyrics"].type == Json::Str; h.word = r["hasWordSync"].truthy();
                if (r["instrumental"].truthy()) continue;
                g.lyrics.hits.push_back(h);
            }
            g.lyrics.searchMsg = g.lyrics.hits.empty() ? T("결과가 없어요. 가수와 제목을 바꿔 검색해 보세요") : "";
        });
    }).detach();
}
void act::lyricsPick(int idx) {
    if (!gSearchJson) return;
    // hits 는 instrumental 을 건너뛰었으므로 같은 규칙으로 원래 위치 찾기
    int k = -1;
    for (size_t i = 0, n = 0; i < gSearchJson->a.size(); ++i) {
        if ((*gSearchJson).a[i]["instrumental"].truthy()) continue;
        if ((int)n++ == idx) { k = (int)i; break; }
    }
    if (k < 0) return;
    const Json& r = gSearchJson->a[k];
    auto L = std::make_shared<Lyrics>(lyricsFromLrclib(r, g.song.lenSec));
    prepareRuby(*L);
    LyricsBlob b;
    if (L->wordSync) b = {"yaml", r["lyricsfile"].s}; else if (L->synced) b = {"lrc", r["syncedLyrics"].s}; else b = {"plain", r["plainLyrics"].s};
    CacheMeta m; m.type = b.type; m.source = L->source; m.approx = std::fabs(r["duration"].num() - g.song.lenSec) > 25; m.confirmed = 0;
    applyResult(gGen, L, b, m, statusFor(*L, m));
    persistMeta();
    g.lyrics.showSearch = false;
    g.notify(T("가사를 적용했어요"));
    if (L->synced) act::lyricsAutoAlign();
}
void act::lyricsSetOffset(double v) { g.lyrics.offset = std::clamp(v, -120.0, 120.0); persistMeta(); }
void act::lyricsOffset(double d) { act::lyricsSetOffset(g.lyrics.offset + d); }
void act::lyricsTap() {
    auto L = g.lyrics.data;
    if (!L || !L->synced) return;
    int first = -1;
    for (int i = 0; i < (int)L->lines.size(); ++i) if (!L->lines[i].text.empty()) { first = i; break; }
    if (first < 0) return;
    const double t = g.song.posSec - g.lyrics.offset;
    // 곡을 처음 틀 때(첫 소절 싱크 안내 중)나 아직 첫 가사 전이면: 무조건 첫 소절(글자가 있는 첫 줄)이 지금 시작하도록
    int best = -1;
    if (g.lyrics.guide.active || t < L->lines[first].t + 2.0) best = first;
    else {   // 싱크를 이미 맞춘 곡의 중간: 지금 막 시작해야 하는 줄 (앞 2초 ~ 뒤 12초에서 가장 가까운 줄)
        double bd = 1e9;
        for (int i = 0; i < (int)L->lines.size(); ++i) {
            const auto& l = L->lines[i];
            if (l.text.empty() || l.t < t - 2.0 || l.t > t + 12.0) continue;
            const double d = std::fabs(l.t - t);
            if (d < bd) { bd = d; best = i; }
        }
        if (best < 0) { g.notify(T("가까운 가사 줄이 없어요")); return; }
    }
    act::lyricsSetOffset(g.song.posSec - L->lines[best].t);
    char b[256]; snprintf(b, sizeof b, best == first ? T("첫 소절에 맞춤 · 싱크 %+.1f초") : T("싱크 %+.1f초로 맞춤"), g.lyrics.offset);
    if (g.lyrics.guide.active) {   // 첫 소절 안내 중이면 맞춘 것으로 끝냄
        gMeta.confirmed = 1; persistMeta();
        auto& G = g.lyrics.guide;
        G.active = false; G.doneUntil = act::now() + 3.5;
        char d[256]; snprintf(d, sizeof d, T("%+.1f초"), g.lyrics.offset);
        G.doneMsg = trf("첫 소절에 싱크를 맞췄어요 (%s) · 조금 어긋나면 [ ] 키로 0.1초씩 고칠 수 있어요", d);
    } else g.notify(b);
}
void act::lyricsSyncConfirm() {
    auto& G = g.lyrics.guide;
    if (!G.active) return;
    gMeta.confirmed = 1; persistMeta();
    G.active = false; G.doneUntil = act::now() + 2.5; G.doneMsg = T("이 곡의 가사 싱크를 저장했어요");
}
void act::lyricsSyncDismiss() { g.lyrics.guide.active = false; g.lyrics.guide.doneUntil = 0; }
void act::lyricsSyncReplay() {
    auto& G = g.lyrics.guide;
    if (!G.active || !g.song.loaded) return;
    G.fromStart = true;
    act::seek(std::max(0.0, G.firstT + g.lyrics.offset - 6.0));
    if (!g.song.playing) act::togglePlay();
}
void act::lyricsAutoAlign() {
    auto L = g.lyrics.data;
    if (!L || !L->synced || !gInfo.audio) { g.notify(T("동기 가사가 있어야 자동 맞춤을 할 수 있어요")); return; }
    const int gen = gGen;
    auto audio = gInfo.audio;
    g.lyrics.busy = true;
    std::thread([gen, L, audio] {
        AlignResult a = autoAlignLyrics(audio->pcm.data(), audio->frames, audio->sr, *L);
        postUi([gen, a] {
            if (gen != gGen) return;
            g.lyrics.busy = false;
            if (a.ok) { act::lyricsSetOffset(a.offset); char b[256]; snprintf(b, sizeof b, T("자동 싱크: %+.1f초"), a.offset); g.notify(b); }
            else g.notify(T("자동으로 맞추지 못했어요. 반주만 있는 영상이면 '탭 싱크'를 써 주세요"), 5);
        });
    }).detach();
}
// 가사 편집 저장: 시각은 곡 시간 그대로(싱크 0), 이 곡의 가사로 캐시에 남김
void act::lyricsApplyEdit(const std::string& lrc) {
    LyricsBlob b{"lrc", lrc};
    auto L = std::make_shared<Lyrics>(lyricsFromBlob(b, g.song.lenSec));
    L->source = T("직접 편집");
    prepareRuby(*L);
    CacheMeta m; m.type = b.type; m.source = "직접 편집"; m.offset = 0; m.confirmed = 1;
    g.lyrics.busy = false;
    applyResult(gGen, L, b, m, statusFor(*L, m));
    persistMeta();
}
bool act::pickLyricsFile(std::string& content, std::string& ext) {
    wchar_t file[MAX_PATH] = L"";
    OPENFILENAMEW ofn{}; ofn.lStructSize = sizeof ofn; ofn.hwndOwner = GetActiveWindow();
    const std::wstring filter = fileFilter(T("가사 파일 (lrc, srt, ass, vtt, txt)"), L"*.lrc;*.srt;*.ass;*.ssa;*.vtt;*.txt");
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = file; ofn.nMaxFile = MAX_PATH; ofn.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return false;
    const fs::path p(file);
    content = toUtf8Text(readFile(p));
    ext = u8FromW(p.extension().wstring());
    return true;
}
bool act::saveTextFile(const std::string& suggestedName, const std::string& ext, const std::string& filterDesc, const std::string& content, bool bom,
                       std::string& savedPath) {
    std::wstring name = wFromU8(suggestedName);
    for (auto& c : name) if (wcschr(L"\\/:*?\"<>|", c)) c = L'_';
    wchar_t file[MAX_PATH] = L"";
    wcsncpy(file, name.c_str(), MAX_PATH - 1);
    const std::wstring wext = wFromU8(ext);
    std::wstring filter = wFromU8(filterDesc) + L" (*." + wext + L")";
    filter.push_back(L'\0'); filter += L"*." + wext; filter.push_back(L'\0');
    filter += wFromU8(T("모든 파일")); filter.push_back(L'\0'); filter += L"*.*"; filter.push_back(L'\0'); filter.push_back(L'\0');
    OPENFILENAMEW ofn{}; ofn.lStructSize = sizeof ofn; ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFilter = filter.c_str(); ofn.lpstrFile = file; ofn.nMaxFile = MAX_PATH; ofn.lpstrDefExt = wext.c_str();
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
    if (!GetSaveFileNameW(&ofn)) return false;
    std::ofstream o(fs::path(file), std::ios::binary);
    if (!o) { g.notify(T("파일을 쓸 수 없어요")); return false; }
    if (bom) o.write("\xEF\xBB\xBF", 3);
    o.write(content.data(), (std::streamsize)content.size());
    savedPath = u8FromW(file);
    return (bool)o;
}

static void applyLyricsFileContent(const std::string& content, const std::string& ext) {
    LyricsBlob b;
    b.content = lyricsFileToText(content, ext, b.type);   // srt·ass 는 LRC 로 바꿔서
    auto L = std::make_shared<Lyrics>(lyricsFromBlob(b, g.song.lenSec));
    if (L->empty()) { g.notify(T("가사를 읽지 못했어요")); return; }
    prepareRuby(*L);
    CacheMeta m; m.type = b.type; m.source = "가사 파일";
    applyResult(gGen, L, b, m, statusFor(*L, m));
    persistMeta();
    g.notify(T("가사 파일을 가져와 적용했어요"));
}
void act::lyricsOpenFile() {
    std::string content, ext;
    if (!act::pickLyricsFile(content, ext)) return;
    applyLyricsFileContent(content, ext);
}
void act::lyricsOpenPath(const std::string& u8path) {
    const fs::path p(wFromU8(u8path));
    const std::string content = toUtf8Text(readFile(p));
    const std::string ext = u8FromW(p.extension().wstring());
    if (content.empty()) { g.notify(T("가사 파일을 읽지 못했어요")); return; }
    if (guiDropLyrics(content, ext)) return;   // 가사 편집기가 열려 있으면 편집기로
    if (!g.song.loaded) { g.notify(T("곡을 재생한 뒤 가사 파일을 놓아 주세요")); return; }
    applyLyricsFileContent(content, ext);
}
