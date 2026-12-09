// thumb_win.cpp — 노래방 모드 제목 화면용 유튜브 썸네일 (i.ytimg.com → cache/thumbs, WIC로 디코드해 정사각형으로)
#ifndef UNICODE
#define UNICODE
#endif
#include <windows.h>
#include <objbase.h>
#include <wincodec.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>

#include "../i18n.h"
#include "../app.h"
#include "../lyrics.h"
#include "winapp.h"

namespace fs = std::filesystem;

namespace {
template <class T> void rel(T*& p) { if (p) { p->Release(); p = nullptr; } }

// JPEG → BGRA (outW x outH). 4:3 썸네일은 위아래 검은 띠를 빼고, 목표 비율에 맞춰 가운데를 자름
bool decodeCrop(const std::string& data, int outW, int outH, std::vector<uint8_t>& out, bool ytLetterbox = true) {
    IWICImagingFactory* f = nullptr; IWICStream* st = nullptr; IWICBitmapDecoder* dec = nullptr; IWICBitmapFrameDecode* fr = nullptr;
    IWICBitmapClipper* cl = nullptr; IWICBitmapScaler* sc = nullptr; IWICFormatConverter* cv = nullptr;
    bool ok = false;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) &&
        SUCCEEDED(f->CreateStream(&st)) && SUCCEEDED(st->InitializeFromMemory((BYTE*)data.data(), (DWORD)data.size())) &&
        SUCCEEDED(f->CreateDecoderFromStream(st, nullptr, WICDecodeMetadataCacheOnDemand, &dec)) && SUCCEEDED(dec->GetFrame(0, &fr))) {
        UINT w = 0, h = 0; fr->GetSize(&w, &h);
        if (w > 16 && h > 16) {
            UINT ch = h;
            if (ytLetterbox && w * 100 / h < 150) ch = std::min(h, w * 9 / 16);   // 4:3 안의 16:9 영상 (유튜브 썸네일만)
            // 목표 비율(outW:outH)로 가운데 자르기
            UINT cw = w, chh = ch;
            if ((double)w / ch > (double)outW / outH) cw = (UINT)(ch * (double)outW / outH); else chh = (UINT)(w * (double)outH / outW);
            WICRect r{(INT)((w - cw) / 2), (INT)((h - chh) / 2), (INT)cw, (INT)chh};
            if (SUCCEEDED(f->CreateBitmapClipper(&cl)) && SUCCEEDED(cl->Initialize(fr, &r)) && SUCCEEDED(f->CreateBitmapScaler(&sc)) &&
                SUCCEEDED(sc->Initialize(cl, outW, outH, WICBitmapInterpolationModeFant)) && SUCCEEDED(f->CreateFormatConverter(&cv)) &&
                SUCCEEDED(cv->Initialize(sc, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
                out.resize((size_t)outW * outH * 4);
                ok = SUCCEEDED(cv->CopyPixels(nullptr, outW * 4, (UINT)out.size(), out.data()));
            }
        }
    }
    rel(cv); rel(sc); rel(cl); rel(fr); rel(dec); rel(st); rel(f);
    return ok;
}
}  // namespace

static std::string readAll(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
// 썸네일 픽셀: 사용자가 고른 이미지가 있으면 그것, 없으면 유튜브 썸네일 (백그라운드 스레드, COM 초기화된 상태)
static bool thumbPixels(const std::string& ytId, const std::string& userThumb, int side, std::vector<uint8_t>& px) {
    std::error_code ec;
    if (!userThumb.empty()) {
        const fs::path p(wFromU8(userThumb));
        const std::string body = fs::exists(p, ec) ? readAll(p) : std::string();
        if (!body.empty() && decodeCrop(body, side, side, px, false)) return true;
    }
    if (ytId.empty()) return false;
    const fs::path dir = fs::path(cacheDirW()) / L"thumbs";
    fs::create_directories(dir, ec);
    const fs::path file = dir / (wFromU8(ytId) + L".jpg");
    std::string body;
    if (fs::exists(file, ec)) body = readAll(file);
    if (body.size() < 1000) {
        body.clear();
        for (const char* name : {"maxresdefault.jpg", "hqdefault.jpg", "mqdefault.jpg"}) {
            int status = 0; std::string b;
            if (httpGet(L"i.ytimg.com", wFromU8("/vi/" + ytId + "/" + name), b, status) && status == 200 && b.size() > 1000) { body.swap(b); break; }
        }
        if (!body.empty()) { std::ofstream o(file, std::ios::binary); o.write(body.data(), (std::streamsize)body.size()); }
    }
    return !body.empty() && decodeCrop(body, side, side, px);
}

void thumbBegin(int queueId, const std::string& ytId, const std::string& userThumb) {
    if (ytId.empty() && userThumb.empty()) return;
    std::thread([queueId, ytId, userThumb] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        std::vector<uint8_t> px;
        const int side = 360;
        const bool ok = thumbPixels(ytId, userThumb, side, px);
        CoUninitialize();
        if (!ok) return;
        postUi([queueId, px = std::move(px), side]() mutable { if (g.song.queueId == queueId) setThumbTexture(px, side, side); });
    }).detach();
}

void thumbPreview(int queueId, const std::string& ytId, const std::string& userThumb) {
    std::thread([queueId, ytId, userThumb] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        std::vector<uint8_t> px;
        const int side = 240;
        const bool ok = thumbPixels(ytId, userThumb, side, px);
        CoUninitialize();
        postUi([queueId, ok, px = std::move(px), side]() mutable {
            if (g.metaThumb.forId != queueId) return;
            g.metaThumb.loading = false;
            if (ok) setMetaThumbTexture(queueId, px, side, side);
        });
    }).detach();
}

// 사진 파일 → 최대 maxW×maxH 안에 비율을 지켜 줄인 BGRA (휴대폰 사진의 회전 정보도 반영). COM 초기화된 스레드에서
bool imageDecodeFit(const std::wstring& path, int maxW, int maxH, std::vector<uint8_t>& out, int& ow, int& oh) {
    IWICImagingFactory* f = nullptr; IWICBitmapDecoder* dec = nullptr; IWICBitmapFrameDecode* fr = nullptr;
    IWICBitmapScaler* sc = nullptr; IWICFormatConverter* cv = nullptr; IWICBitmapFlipRotator* rot = nullptr; IWICMetadataQueryReader* q = nullptr;
    bool ok = false;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) &&
        SUCCEEDED(f->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) && SUCCEEDED(dec->GetFrame(0, &fr))) {
        UINT w = 0, h = 0; fr->GetSize(&w, &h);
        // EXIF 방향 (3: 180°, 6: 시계 90°, 8: 반시계 90°)
        WICBitmapTransformOptions tr = WICBitmapTransformRotate0;
        if (SUCCEEDED(fr->GetMetadataQueryReader(&q))) {
            PROPVARIANT v; PropVariantInit(&v);
            if (SUCCEEDED(q->GetMetadataByName(L"/app1/ifd/{ushort=274}", &v)) && v.vt == VT_UI2) {
                if (v.uiVal == 3) tr = WICBitmapTransformRotate180; else if (v.uiVal == 6) tr = WICBitmapTransformRotate90; else if (v.uiVal == 8) tr = WICBitmapTransformRotate270;
            }
            PropVariantClear(&v);
        }
        if (w > 8 && h > 8) {
            IWICBitmapSource* src = fr;
            if (tr != WICBitmapTransformRotate0 && SUCCEEDED(f->CreateBitmapFlipRotator(&rot)) && SUCCEEDED(rot->Initialize(fr, tr))) { src = rot; rot->GetSize(&w, &h); }
            const double k = std::min(1.0, std::min((double)maxW / w, (double)maxH / h));
            ow = std::max(1, (int)(w * k)); oh = std::max(1, (int)(h * k));
            if (SUCCEEDED(f->CreateBitmapScaler(&sc)) && SUCCEEDED(sc->Initialize(src, ow, oh, WICBitmapInterpolationModeFant)) && SUCCEEDED(f->CreateFormatConverter(&cv)) &&
                SUCCEEDED(cv->Initialize(sc, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
                out.resize((size_t)ow * oh * 4);
                ok = SUCCEEDED(cv->CopyPixels(nullptr, ow * 4, (UINT)out.size(), out.data()));
                for (size_t i = 3; ok && i < out.size(); i += 4) out[i] = 255;   // 투명 PNG도 불투명하게
            }
        }
    }
    rel(q); rel(cv); rel(sc); rel(rot); rel(fr); rel(dec); rel(f);
    return ok;
}

bool thumbCheckImage(const std::wstring& path) {
    std::error_code ec;
    if (!fs::exists(path, ec) || fs::file_size(path, ec) > 40u * 1024 * 1024) return false;
    std::vector<uint8_t> px;
    return decodeCrop(readAll(path), 16, 16, px, false);
}

// 검색 결과 썸네일 (작은 16:9). 차례로 받아서 현재 검색(gen)이면 텍스처로
void searchThumbs(int gen, std::vector<std::string> ids) {
    std::thread([gen, ids] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        std::error_code ec;
        const fs::path dir = fs::path(cacheDirW()) / L"thumbs";
        fs::create_directories(dir, ec);
        for (const std::string& id : ids) {
            if (ytsCurrentGen() != gen) break;   // 새로 검색했거나 창을 닫음
            const fs::path file = dir / (wFromU8(id) + L".mq.jpg");
            std::string body;
            if (fs::exists(file, ec)) { std::ifstream in(file, std::ios::binary); body.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()); }
            if (body.size() < 500) {
                body.clear(); int status = 0;
                if (httpGet(L"i.ytimg.com", wFromU8("/vi/" + id + "/mqdefault.jpg"), body, status) && status == 200 && body.size() > 500) {
                    std::ofstream o(file, std::ios::binary); o.write(body.data(), (std::streamsize)body.size());
                } else body.clear();
            }
            std::vector<uint8_t> px;
            if (body.empty() || !decodeCrop(body, 224, 126, px)) continue;
            postUi([gen, id, px = std::move(px)]() mutable { if (g.yts.gen == gen) setSearchThumb(id, px, 224, 126); });
        }
        CoUninitialize();
    }).detach();
}

// ---------------------------------------------------------------- 썸네일 찾기 (공식 음원 서비스 · 유튜브)
namespace {
bool splitUrl(const std::string& u, std::wstring& host, std::wstring& path) {
    const std::string pre = "https://";
    if (u.compare(0, pre.size(), pre) != 0) return false;
    const size_t s = u.find('/', pre.size());
    host = wFromU8(u.substr(pre.size(), s == std::string::npos ? std::string::npos : s - pre.size()));
    path = wFromU8(s == std::string::npos ? "/" : u.substr(s));
    return !host.empty();
}
bool fetchUrl(const std::string& url, std::string& body) {
    std::wstring h, p; int st = 0;
    return splitUrl(url, h, p) && httpGet(h, p, body, st) && st == 200 && !body.empty();
}
std::string replaceAll(std::string s, const std::string& a, const std::string& b) {
    for (size_t p = s.find(a); p != std::string::npos; p = s.find(a, p + b.size())) s.replace(p, a.size(), b);
    return s;
}
}  // namespace

void thumbSearchRun(int gen, int source, const std::string& query, const YtTools& tools) {
    std::thread([gen, source, query, tools] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        std::vector<App::ThumbSearchUI::Hit> hits; std::string msg;
        if (source == 0) {   // Apple Music (iTunes 검색 API): 한국 → 일본 → 미국 스토어 순서
            std::vector<std::string> seen;
            for (const char* cc : {"KR", "JP", "US"}) {
                std::string body;
                if (!fetchUrl("https://itunes.apple.com/search?term=" + kara::urlEncode(query) + "&media=music&entity=song&limit=20&country=" + cc, body)) continue;
                kara::Json j; if (!kara::parseJson(body, j)) continue;
                for (auto& r : j["results"].a) {
                    const std::string art = r["artworkUrl100"].str();
                    if (art.empty()) continue;
                    const std::string album = r["collectionName"].str() + "|" + r["artistName"].str();
                    if (std::find(seen.begin(), seen.end(), album) != seen.end()) continue;   // 같은 앨범 그림은 한 번만
                    seen.push_back(album);
                    App::ThumbSearchUI::Hit h;
                    h.title = r["trackName"].str(); h.sub = "Apple Music · " + r["artistName"].str() + " · " + r["collectionName"].str();
                    h.urls = {replaceAll(art, "100x100bb", "1200x1200bb"), replaceAll(art, "100x100bb", "600x600bb"), replaceAll(art, "100x100bb", "200x200bb")};
                    hits.push_back(h);
                    if (hits.size() >= 15) break;
                }
                if (hits.size() >= 6) break;
            }
            if (hits.empty()) msg = T("Apple Music에서 찾지 못했어요. 가수·제목을 바꿔 보거나 다른 곳에서 찾아 보세요");
        } else if (source == 1) {   // Deezer 검색 API
            std::string body;
            if (fetchUrl("https://api.deezer.com/search?q=" + kara::urlEncode(query) + "&limit=25", body)) {
                kara::Json j;
                if (kara::parseJson(body, j)) {
                    std::vector<std::string> seen;
                    for (auto& r : j["data"].a) {
                        const kara::Json& al = r["album"];
                        const std::string xl = al["cover_xl"].str(), md = al["cover_medium"].str();
                        if (md.empty()) continue;
                        const std::string key = al["title"].str() + "|" + r["artist"]["name"].str();
                        if (std::find(seen.begin(), seen.end(), key) != seen.end()) continue;
                        seen.push_back(key);
                        App::ThumbSearchUI::Hit h;
                        h.title = r["title"].str(); h.sub = "Deezer · " + r["artist"]["name"].str() + " · " + al["title"].str();
                        h.urls = {xl.empty() ? md : xl, al["cover_big"].str(), md};
                        hits.push_back(h);
                        if (hits.size() >= 15) break;
                    }
                }
            } else msg = T("Deezer에 연결하지 못했어요 (인터넷 연결 확인)");
            if (hits.empty() && msg.empty()) msg = T("Deezer에서 찾지 못했어요. 가수·제목을 바꿔 보거나 다른 곳에서 찾아 보세요");
        } else {   // YouTube (yt-dlp 검색)
            if (tools.ytdlp.empty()) msg = T("유튜브 도구가 없어요 · 설정 → 유튜브 도구에서 설치하세요");
            else {
                std::vector<YtHit> yh; std::string err;
                if (ytSearch(tools, query, 12, yh, err, nullptr)) {
                    for (auto& y : yh) {
                        App::ThumbSearchUI::Hit h; h.yt = true;
                        h.title = y.title; h.sub = "YouTube · " + y.channel;
                        h.urls = {"https://i.ytimg.com/vi/" + y.id + "/maxresdefault.jpg", "https://i.ytimg.com/vi/" + y.id + "/hqdefault.jpg",
                                  "https://i.ytimg.com/vi/" + y.id + "/mqdefault.jpg"};
                        hits.push_back(h);
                    }
                    if (hits.empty()) msg = T("유튜브 검색 결과가 없어요");
                } else msg = T("유튜브에서 찾지 못했어요: ") + err;
            }
        }
        // 목록 먼저, 그다음 작은 그림을 차례로
        std::vector<std::string> smalls;
        for (auto& h : hits) smalls.push_back(h.urls.back());
        const std::vector<bool> ytf = [&] { std::vector<bool> v; for (auto& h : hits) v.push_back(h.yt); return v; }();
        postUi([gen, hits, msg] {
            if (g.ts.gen != gen) return;
            g.ts.busy = false; g.ts.hits = hits; g.ts.msg = msg;
        });
        for (size_t i = 0; i < smalls.size(); ++i) {
            if (g.ts.gen != gen) break;
            std::string body; std::vector<uint8_t> px;
            if (!fetchUrl(smalls[i], body) || !decodeCrop(body, 120, 120, px, ytf[i])) continue;
            postUi([gen, i, px = std::move(px)]() mutable { setThumbSearchTex(gen, (int)i, px, 120, 120); });
        }
        CoUninitialize();
    }).detach();
}

void thumbDownloadPick(int queueId, int gen, std::vector<std::string> urls, bool yt) {
    std::thread([queueId, gen, urls, yt] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        std::string body; std::vector<uint8_t> px;
        for (auto& u : urls) {   // 큰 그림부터 (없으면 작은 것)
            std::string b;
            if (fetchUrl(u, b) && b.size() > 1500 && decodeCrop(b, 16, 16, px, yt)) { body.swap(b); break; }
        }
        std::string saved;
        if (!body.empty()) {
            std::error_code ec;
            const fs::path dir = fs::path(cacheDirW()) / L"thumbs";
            fs::create_directories(dir, ec);
            const fs::path file = dir / (L"user_" + std::to_wstring(queueId) + L"_" + std::to_wstring((long long)GetTickCount64()) + (body.compare(0, 4, "\x89PNG") == 0 ? L".png" : L".jpg"));
            std::ofstream o(file, std::ios::binary); o.write(body.data(), (std::streamsize)body.size());
            if (o) saved = u8FromW(file.wstring());
        }
        CoUninitialize();
        postUi([queueId, gen, saved] {
            if (g.ts.gen == gen) { g.ts.picking = false; g.ts.pickIndex = -1; }
            if (saved.empty()) { g.notify(T("썸네일을 받지 못했어요")); return; }
            applyUserThumb(queueId, saved);
        });
    }).detach();
}
