// japanese_win.cpp — 일본어 독음용 형태소 분석
//  1순위: 동봉한 MeCab + IPADIC (exe 폴더\dic\ipadic) — 오프라인, 한자 읽기·품사로 문절 띄어쓰기
//  2순위: 윈도우 내장 Windows.Globalization.JapanesePhoneticAnalyzer (WinRT ABI 직접 호출)
//  3순위: 가나만 독음
//  실패 사유는 exe 폴더의 KaraEnv.log 에 남긴다
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdio>
#include <mutex>
#include <thread>

#include "../japanese.h"
#include "../jp_mecab.h"
#include "../furi_suggest.h"
#include <fstream>
#include <sstream>
#include "../platform.h"
#include "winapp.h"

namespace {
typedef struct HSTRING__* RtStr;
typedef HRESULT(WINAPI* PRoInitialize)(int);
typedef void(WINAPI* PRoUninitialize)();
typedef HRESULT(WINAPI* PRoGetActivationFactory)(RtStr, REFIID, void**);
typedef HRESULT(WINAPI* PWindowsCreateString)(LPCWSTR, UINT32, RtStr*);
typedef HRESULT(WINAPI* PWindowsDeleteString)(RtStr);
typedef PCWSTR(WINAPI* PWindowsGetStringRawBuffer)(RtStr, UINT32*);

struct InspVtbl {
    HRESULT(STDMETHODCALLTYPE* QueryInterface)(void*, REFIID, void**);
    ULONG(STDMETHODCALLTYPE* AddRef)(void*);
    ULONG(STDMETHODCALLTYPE* Release)(void*);
    void* GetIids; void* GetRuntimeClassName; void* GetTrustLevel;
};
struct StaticsVtbl { InspVtbl b; HRESULT(STDMETHODCALLTYPE* GetWords)(void*, RtStr, void**); HRESULT(STDMETHODCALLTYPE* GetWordsMono)(void*, RtStr, unsigned char, void**); };
struct VectorVtbl { InspVtbl b; HRESULT(STDMETHODCALLTYPE* GetAt)(void*, UINT32, void**); HRESULT(STDMETHODCALLTYPE* get_Size)(void*, UINT32*); };
struct PhonemeVtbl { InspVtbl b; HRESULT(STDMETHODCALLTYPE* DisplayText)(void*, RtStr*); HRESULT(STDMETHODCALLTYPE* YomiText)(void*, RtStr*); HRESULT(STDMETHODCALLTYPE* IsPhraseStart)(void*, unsigned char*); };
template <class V> V* vt(void* p) { return *(V**)p; }

// {88AB9E90-93DE-41B2-B4D5-8EDB227FD1C2}
const GUID IID_Statics = {0x88ab9e90, 0x93de, 0x41b2, {0xb4, 0xd5, 0x8e, 0xdb, 0x22, 0x7f, 0xd1, 0xc2}};

struct Api {
    PRoInitialize roInit = nullptr; PRoUninitialize roUninit = nullptr; PRoGetActivationFactory getFactory = nullptr;
    PWindowsCreateString create = nullptr; PWindowsDeleteString del = nullptr; PWindowsGetStringRawBuffer raw = nullptr;
    bool ok = false;
    Api() {
        HMODULE m = LoadLibraryW(L"combase.dll");
        if (!m) return;
        roInit = (PRoInitialize)(void*)GetProcAddress(m, "RoInitialize");
        roUninit = (PRoUninitialize)(void*)GetProcAddress(m, "RoUninitialize");
        getFactory = (PRoGetActivationFactory)(void*)GetProcAddress(m, "RoGetActivationFactory");
        create = (PWindowsCreateString)(void*)GetProcAddress(m, "WindowsCreateString");
        del = (PWindowsDeleteString)(void*)GetProcAddress(m, "WindowsDeleteString");
        raw = (PWindowsGetStringRawBuffer)(void*)GetProcAddress(m, "WindowsGetStringRawBuffer");
        ok = roInit && roUninit && getFactory && create && del && raw;
    }
};
Api& api() { static Api a; return a; }

std::string fromH(RtStr h) {
    if (!h) return {};
    UINT32 n = 0; PCWSTR p = api().raw(h, &n);
    return u8FromW(std::wstring(p, n));
}

// 한 덩어리(최대 약 90자) 분석. 호출 스레드는 RoInitialize 되어 있어야 함
bool analyzeChunk(void* statics, const std::wstring& w, std::vector<kara::JpToken>& out) {
    RtStr in = nullptr;
    if (FAILED(api().create(w.c_str(), (UINT32)w.size(), &in))) return false;
    void* vec = nullptr;
    const HRESULT hr = vt<StaticsVtbl>(statics)->GetWords(statics, in, &vec);
    api().del(in);
    if (FAILED(hr) || !vec) return false;
    UINT32 n = 0; vt<VectorVtbl>(vec)->get_Size(vec, &n);
    for (UINT32 i = 0; i < n; ++i) {
        void* ph = nullptr;
        if (FAILED(vt<VectorVtbl>(vec)->GetAt(vec, i, &ph)) || !ph) continue;
        RtStr d = nullptr, y = nullptr; unsigned char ps = 0;
        vt<PhonemeVtbl>(ph)->DisplayText(ph, &d);
        vt<PhonemeVtbl>(ph)->YomiText(ph, &y);
        vt<PhonemeVtbl>(ph)->IsPhraseStart(ph, &ps);
        kara::JpToken tk; tk.surface = fromH(d); tk.reading = fromH(y); tk.phrase = ps != 0 ? 1 : 0;
        out.push_back(std::move(tk));
        if (d) api().del(d);
        if (y) api().del(y);
        vt<PhonemeVtbl>(ph)->b.Release(ph);
    }
    vt<VectorVtbl>(vec)->b.Release(vec);
    return true;
}

void logLine(const std::string& msg) {
    static std::mutex mx;
    std::lock_guard<std::mutex> lk(mx);
    const std::wstring path = (plat::dataDir() / L"KaraEnv.log").wstring();
    if (FILE* f = _wfopen(path.c_str(), L"ab")) {
        SYSTEMTIME st; GetLocalTime(&st);
        fprintf(f, "%04d-%02d-%02d %02d:%02d:%02d  %s\r\n", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, msg.c_str());
        fclose(f);
    }
}

// MeCab 사전 열기 (한 번만 시도)
bool mecabEnsure() {
    static std::once_flag once;
    static bool ok = false;
    std::call_once(once, [] {
        {   // 한자 읽기표 (가사 편집기의 후리가나 추천: 음독·훈독)
            const std::filesystem::path kp = plat::dataDir() / L"dic" / L"kanji_readings.tsv";
            std::ifstream kin(kp, std::ios::binary);
            std::stringstream kss; kss << kin.rdbuf();
            if (kara::kanjiTableLoadText(kss.str())) logLine("한자 읽기표 사용: " + std::to_string(kara::kanjiTable().size()) + "자");
            else logLine("한자 읽기표 없음: dic\\kanji_readings.tsv (후리가나 추천은 사전 낱말만)");
        }
        const std::filesystem::path dir = plat::dataDir() / L"dic" / L"ipadic";
        const std::string d = u8FromW(dir.wstring());
        if (!std::filesystem::exists(dir / L"sys.dic")) { logLine("일본어 사전 없음: " + d + "\\sys.dic (dic 폴더를 exe 옆에 두세요)"); return; }
        std::string err;
        ok = kara::mecabOpen(d, err);
        logLine(ok ? "MeCab + IPADIC 사용: " + d : "MeCab 초기화 실패: " + err);
    });
    return ok;
}

// WinRT 분석기로 곡 전체 루비 (전용 STA 스레드)
bool buildRubyWinRT(kara::Lyrics& L) {
    bool analyzerOk = false;
    std::thread th([&] {
        Api& a = api();
        void* statics = nullptr;
        HRESULT hr = E_FAIL;
        if (!a.ok) logLine("WinRT 일본어 분석기: combase.dll 함수를 찾지 못함");
        else if (FAILED(hr = a.roInit(0 /*RO_INIT_SINGLETHREADED*/)) && hr != S_FALSE) { char b[96]; snprintf(b, sizeof b, "WinRT 일본어 분석기: RoInitialize 실패 0x%08lX", (unsigned long)hr); logLine(b); }
        else {
            const wchar_t* cls = L"Windows.Globalization.JapanesePhoneticAnalyzer";
            RtStr hc = nullptr;
            if (SUCCEEDED(a.create(cls, (UINT32)wcslen(cls), &hc))) {
                const HRESULT h2 = a.getFactory(hc, IID_Statics, &statics);
                if (FAILED(h2)) { statics = nullptr; char b[96]; snprintf(b, sizeof b, "WinRT 일본어 분석기: 활성화 실패 0x%08lX", (unsigned long)h2); logLine(b); }
                a.del(hc);
            }
        }
        kara::JpAnalyzer an;
        if (statics) {
            an = [statics](const std::string& text, std::vector<kara::JpToken>& out) {
                out.clear();
                const std::wstring w = wFromU8(text);
                // 입력 길이 제한을 피하려고 공백/구두점 근처에서 약 90자 단위로 나눔
                size_t p = 0;
                while (p < w.size()) {
                    size_t len = std::min<size_t>(90, w.size() - p);
                    if (p + len < w.size()) {
                        size_t cut = w.find_last_of(L" 　、。!?！？", p + len);
                        if (cut != std::wstring::npos && cut > p + 20) len = cut - p + 1;
                    }
                    if (!analyzeChunk(statics, w.substr(p, len), out)) return false;
                    p += len;
                }
                return !out.empty();
            };
        }
        kara::buildRuby(L, an);
        analyzerOk = L.rubyFromAnalyzer;
        if (statics) vt<InspVtbl>(statics)->Release(statics);
        if (a.ok && SUCCEEDED(hr)) a.roUninit();
    });
    th.join();
    return analyzerOk;
}
}  // namespace

// 다른 모듈에서 쓰는 로그 (media.cpp 등)
void appLog(const std::string& msg) { logLine(msg); }

// 곡 전체 루비 만들기. 한자 읽기를 구했으면 true
bool buildRubyWindows(kara::Lyrics& L) {
    if (mecabEnsure()) {
        kara::buildRuby(L, [](const std::string& t, std::vector<kara::JpToken>& o) { return kara::mecabAnalyze(t, o); });
        if (L.rubyFromAnalyzer || !L.japanese) return L.rubyFromAnalyzer;
        logLine("MeCab 분석 결과를 가사에 맞추지 못함 → 윈도우 분석기 시도");
    }
    const bool ok = buildRubyWinRT(L);
    if (L.japanese && !ok) logLine("한자 읽기를 구하지 못해 가나만 독음 표시");
    return ok;
}
