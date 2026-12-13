// youtube.cpp — yt-dlp 프로세스 실행/파싱
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "../i18n.h"
#include "youtube.h"

#include <windows.h>
#include <urlmon.h>
#include <shellapi.h>
#include <winver.h>
#include <wininet.h>

#include <algorithm>
#include <filesystem>
#include <vector>

namespace fs = std::filesystem;
// 없는 파일이면 0 (fs::file_size 는 오류일 때 아주 큰 값을 돌려줌)
static uintmax_t fsize(const fs::path& p) { std::error_code ec; const uintmax_t n = fs::file_size(p, ec); return ec ? 0 : n; }

static std::string u8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0'); WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr); return s;
}
static std::wstring wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0'); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n); return w;
}
static std::wstring searchPath(const wchar_t* exe) {
    wchar_t buf[MAX_PATH]; DWORD n = SearchPathW(nullptr, exe, nullptr, MAX_PATH, buf, nullptr);
    return (n > 0 && n < MAX_PATH) ? std::wstring(buf) : std::wstring();
}

YtTools ytFindTools(const std::wstring& toolsDir) {
    YtTools t;
    std::error_code ec;
    const fs::path d(toolsDir);
    if (fs::exists(d / L"yt-dlp.exe", ec)) t.ytdlp = (d / L"yt-dlp.exe").wstring(); else t.ytdlp = searchPath(L"yt-dlp.exe");
    if (fs::exists(d / L"deno.exe", ec)) t.deno = (d / L"deno.exe").wstring(); else t.deno = searchPath(L"deno.exe");
    if (fs::exists(d / L"ffmpeg.exe", ec)) t.ffmpeg = (d / L"ffmpeg.exe").wstring(); else t.ffmpeg = searchPath(L"ffmpeg.exe");
    return t;
}

bool ytValidUrl(const std::string& url) {
    if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) return false;
    for (char c : url) if (c == '"' || c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '^' || c == '`' || c == '\\' || (unsigned char)c < 0x20) return false;   // 역슬래시: 명령줄의 닫는 따옴표를 무효로 만들 수 있음
    return url.size() < 2000;
}

// 프로세스 실행, 출력 줄 단위 콜백 (stdout+stderr)
static bool runProcess(const std::wstring& cmd, const std::function<void(const std::string&)>& onLine, std::atomic<bool>* cancel, DWORD& exitCode) {
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return false;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{}; si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = wr; si.hStdError = wr; si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi{};
    std::wstring cl = cmd;
    if (!CreateProcessW(nullptr, &cl[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        CloseHandle(rd); CloseHandle(wr); return false;
    }
    CloseHandle(wr);
    std::string acc; char buf[4096]; DWORD got = 0;
    for (;;) {
        if (cancel && cancel->load()) { TerminateProcess(pi.hProcess, 1); break; }
        DWORD avail = 0;
        if (!PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr)) break;
        if (avail == 0) {
            if (WaitForSingleObject(pi.hProcess, 30) == WAIT_OBJECT_0) {
                if (!PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr) || avail == 0) break;
            }
            continue;
        }
        if (!ReadFile(rd, buf, std::min<DWORD>(sizeof buf, avail), &got, nullptr) || got == 0) break;
        acc.append(buf, got);
        size_t pos;
        while ((pos = acc.find_first_of("\r\n")) != std::string::npos) {
            std::string line = acc.substr(0, pos); acc.erase(0, pos + 1);
            if (!line.empty()) onLine(line);
        }
    }
    if (!acc.empty()) onLine(acc);
    WaitForSingleObject(pi.hProcess, 5000);
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread); CloseHandle(rd);
    return true;
}

static std::wstring baseArgs(const YtTools& t) {
    std::wstring a = L"\"" + t.ytdlp + L"\" --no-playlist --color no_color --encoding utf-8";
    if (!t.deno.empty()) a += L" --js-runtimes \"deno:" + t.deno + L"\"";
    return a;
}

static std::wstring findCached(const std::wstring& dir, const std::wstring& prefix) {
    std::error_code ec;
    for (auto& e : fs::directory_iterator(dir, ec)) {
        const std::wstring n = e.path().filename().wstring();
        if (n.rfind(prefix, 0) == 0 && e.path().extension() != L".part" && e.path().extension() != L".ytdl" && e.file_size(ec) > 1024)
            return e.path().wstring();
    }
    return {};
}

bool ytDownload(const YtTools& tools, const std::string& url, const std::wstring& cacheDir,
                std::function<void(const std::string&, float)> progress, YtResult& out, std::string& err, std::atomic<bool>* cancel, bool withVideo) {
    if (tools.ytdlp.empty()) { err = T("yt-dlp 없음 (설정 → 유튜브 도구 설치)"); return false; }
    if (!ytValidUrl(url)) { err = T("올바른 링크가 아님"); return false; }
    SetEnvironmentVariableW(L"PYTHONUTF8", L"1");
    SetEnvironmentVariableW(L"PYTHONIOENCODING", L"utf-8");
    std::error_code ec; fs::create_directories(cacheDir, ec);
    DWORD code = 0;
    std::string lastErr;
    auto grabErr = [&](const std::string& l) { if (l.rfind("ERROR:", 0) == 0) lastErr = l.substr(6); };

    // 1) 제목/ID
    progress(T("정보 확인"), 0.02f);
    std::vector<std::string> lines;
    runProcess(baseArgs(tools) + L" --print \"%(id)s\" --print \"%(title)s\" --print \"%(artists.0,artist,creators.0,creator|-)s\""
               L" --print \"%(track|-)s\" --print \"%(uploader|-)s\" \"" + wide(url) + L"\"",
               [&](const std::string& l) { grabErr(l); if (l.rfind("WARNING", 0) != 0 && l.rfind("ERROR", 0) != 0) lines.push_back(l); }, cancel, code);
    if (cancel && cancel->load()) { err = T("취소됨"); return false; }
    if (code != 0 || lines.size() < 2) { err = lastErr.empty() ? T("영상 정보를 가져오지 못함") : lastErr; return false; }
    out.id = lines[0]; out.title = lines[1];
    if (lines.size() >= 5) { out.artist = lines[2]; out.track = lines[3]; out.uploader = lines[4]; }
    for (char c : out.id) if (!isalnum((unsigned char)c) && c != '-' && c != '_') { err = T("알 수 없는 영상 ID"); return false; }
    const std::wstring wid = wide(out.id);

    auto dl = [&](const std::wstring& fmt, const std::wstring& tag, const char* stage, float p0, float p1) -> std::wstring {
        std::wstring cached = findCached(cacheDir, wid + L"." + tag + L".");
        if (!cached.empty()) return cached;
        const std::wstring outTpl = (fs::path(cacheDir) / (wid + L"." + tag + L".%(ext)s")).wstring();
        lastErr.clear();
        runProcess(baseArgs(tools) + L" --newline -f \"" + fmt + L"\" -o \"" + outTpl + L"\" \"" + wide(url) + L"\"",
                   [&](const std::string& l) {
                       grabErr(l);
                       if (l.find("[download]") != std::string::npos) {
                           const size_t pc = l.find('%');
                           if (pc != std::string::npos) {
                               size_t b = pc; while (b > 0 && (isdigit((unsigned char)l[b - 1]) || l[b - 1] == '.')) --b;
                               const float v = (float)atof(l.substr(b, pc - b).c_str()) / 100.0f;
                               progress(stage, p0 + (p1 - p0) * v);
                           }
                       }
                   }, cancel, code);
        return code == 0 ? findCached(cacheDir, wid + L"." + tag + L".") : std::wstring();
    };
    // 2) 오디오 (m4a 우선: 윈도우 기본 코덱으로 디코딩 가능)
    const std::wstring a = dl(L"ba[ext=m4a]/ba[acodec^=mp4a]/ba", L"audio", T("오디오 받는 중"), 0.05f, withVideo ? 0.45f : 1.0f);
    if (cancel && cancel->load()) { err = T("취소됨"); return false; }
    if (a.empty()) { err = lastErr.empty() ? T("오디오를 받지 못함") : lastErr; return false; }
    out.audioPath = u8(a);
    // 3) 영상 (노래방 모드 배경 '유튜브 영상'일 때만, 소리 없는 영상 트랙 — FFmpeg 로 푸니 코덱은 무엇이든). 실패해도 노래는 됨
    if (withVideo && !(cancel && cancel->load())) {
        const std::wstring v = dl(L"bv*[vcodec^=avc1][height<=720]/bv*[height<=720]/bv*", L"video", T("영상 받는 중"), 0.45f, 1.0f);
        out.videoPath = u8(v);
    }
    progress(T("완료"), 1.0f);
    return true;
}

bool ytInstallTools(const std::wstring& toolsDir, std::function<void(const std::string&)> status, std::string& err) {
    std::error_code ec; fs::create_directories(toolsDir, ec);
    const fs::path d(toolsDir);
    status(T("yt-dlp 받는 중…"));
    const fs::path ytTmp = d / L"yt-dlp.exe.download";
    HRESULT hr = URLDownloadToFileW(nullptr, L"https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe", ytTmp.c_str(), 0, nullptr);
    if (FAILED(hr) || fsize(ytTmp) < 1000000) { err = T("yt-dlp 다운로드 실패 (인터넷 연결 확인)"); fs::remove(ytTmp, ec); return false; }
    fs::rename(ytTmp, d / L"yt-dlp.exe", ec);
    if (ec) { fs::remove(d / L"yt-dlp.exe", ec); fs::rename(ytTmp, d / L"yt-dlp.exe", ec); }
    status(T("Deno 받는 중…"));
    const fs::path zip = d / L"deno.zip";
    hr = URLDownloadToFileW(nullptr, L"https://github.com/denoland/deno/releases/latest/download/deno-x86_64-pc-windows-msvc.zip", zip.c_str(), 0, nullptr);
    if (FAILED(hr)) { err = T("Deno 다운로드 실패"); return false; }
    status(T("Deno 압축 푸는 중…"));
    wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH);
    const std::wstring tar = std::wstring(sys) + L"\\tar.exe";
    DWORD code = 1;
    runProcess(L"\"" + tar + L"\" -xf \"" + zip.wstring() + L"\" -C \"" + d.wstring() + L"\"", [](const std::string&) {}, nullptr, code);
    fs::remove(zip, ec);
    if (!fs::exists(d / L"deno.exe", ec)) { err = T("Deno 압축 해제 실패 (Windows 10 1803 이상 필요)"); return false; }
    status(T("설치 완료"));
    return true;
}

// 받는 동안 진행률 (URLDownloadToFile 콜백)
namespace {
struct DlProgress : public IBindStatusCallback {
    std::function<void(const std::string&)> status; std::string label = "FFmpeg"; ULONG last = 0; LONG ref = 1;
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_IBindStatusCallback) { *ppv = this; AddRef(); return S_OK; }
        *ppv = nullptr; return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&ref); }
    STDMETHODIMP_(ULONG) Release() override { return InterlockedDecrement(&ref); }   // 스택에 둠
    STDMETHODIMP OnStartBinding(DWORD, IBinding*) override { return S_OK; }
    STDMETHODIMP GetPriority(LONG*) override { return E_NOTIMPL; }
    STDMETHODIMP OnLowResource(DWORD) override { return S_OK; }
    STDMETHODIMP OnProgress(ULONG done, ULONG total, ULONG, LPCWSTR) override {
        if (total > 0 && status) {
            const ULONG pct = (ULONG)((unsigned long long)done * 100 / total);
            if (pct != last) { last = pct; char b[256]; snprintf(b, sizeof b, T("%s 받는 중… %lu%% (%.1f / %.1f MB)"), label.c_str(), pct, done / 1048576.0, total / 1048576.0); status(b); }
        }
        return S_OK;
    }
    STDMETHODIMP OnStopBinding(HRESULT, LPCWSTR) override { return S_OK; }
    STDMETHODIMP GetBindInfo(DWORD*, BINDINFO*) override { return S_OK; }
    STDMETHODIMP OnDataAvailable(DWORD, DWORD, FORMATETC*, STGMEDIUM*) override { return S_OK; }
    STDMETHODIMP OnObjectAvailable(REFIID, IUnknown*) override { return S_OK; }
};
}  // namespace

bool downloadWithProgress(const std::wstring& url, const std::wstring& dest, const std::string& label, std::function<void(const std::string&)> status) {
    DlProgress cb; cb.status = status; cb.label = label;
    DeleteUrlCacheEntryW(url.c_str());   // 예전에 받은 것을 다시 쓰지 않게
    const HRESULT hr = URLDownloadToFileW(nullptr, url.c_str(), dest.c_str(), 0, &cb);
    std::error_code ec;
    return SUCCEEDED(hr) && fs::exists(dest, ec) && fs::file_size(dest, ec) > 0;
}
bool extractZip(const std::wstring& zip, const std::wstring& dir) {
    std::error_code ec; fs::create_directories(dir, ec);
    wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH);
    const std::wstring tar = std::wstring(sys) + L"\\tar.exe";
    DWORD code = 1;
    runProcess(L"\"" + tar + L"\" -xf \"" + zip + L"\" -C \"" + dir + L"\"", [](const std::string&) {}, nullptr, code);
    return code == 0;
}

bool ffInstall(const std::wstring& toolsDir, std::function<void(const std::string&)> status, std::string& err) {
    std::error_code ec; fs::create_directories(toolsDir, ec);
    const fs::path d(toolsDir);
    const fs::path zip = d / L"ffmpeg.zip", tmp = d / L"ffmpeg_tmp";
    status(T("FFmpeg 받는 중…"));
    DlProgress cb; cb.status = status;
    HRESULT hr = URLDownloadToFileW(nullptr, L"https://github.com/yt-dlp/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-win64-gpl.zip", zip.c_str(), 0, &cb);
    if (FAILED(hr) || fsize(zip) < 5000000) { err = T("FFmpeg 다운로드 실패 (인터넷 연결 확인)"); fs::remove(zip, ec); return false; }
    status(T("FFmpeg 압축 푸는 중…"));
    fs::remove_all(tmp, ec); fs::create_directories(tmp, ec);
    wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH);
    const std::wstring tar = std::wstring(sys) + L"\\tar.exe";
    DWORD code = 1;
    runProcess(L"\"" + tar + L"\" -xf \"" + zip.wstring() + L"\" -C \"" + tmp.wstring() + L"\"", [](const std::string&) {}, nullptr, code);
    fs::path found;
    for (auto& e : fs::recursive_directory_iterator(tmp, ec))
        if (e.is_regular_file(ec) && _wcsicmp(e.path().filename().c_str(), L"ffmpeg.exe") == 0) { found = e.path(); break; }
    if (found.empty()) { err = T("FFmpeg 압축 해제 실패 (Windows 10 1803 이상 필요)"); fs::remove(zip, ec); fs::remove_all(tmp, ec); return false; }
    fs::remove(d / L"ffmpeg.exe", ec);
    fs::rename(found, d / L"ffmpeg.exe", ec);
    if (ec) fs::copy_file(found, d / L"ffmpeg.exe", fs::copy_options::overwrite_existing, ec);
    fs::remove(zip, ec); fs::remove_all(tmp, ec);
    if (!fs::exists(d / L"ffmpeg.exe")) { err = T("FFmpeg 설치 실패"); return false; }
    status(T("FFmpeg 설치 완료"));
    return true;
}

namespace upd { std::string fileSha256(const fs::path& p); }   // updater.cpp
std::wstring sepOrtDll(const std::wstring& toolsDir) { return (fs::path(toolsDir) / L"onnxruntime" / L"onnxruntime.dll").wstring(); }
std::wstring sepModelPath(const std::wstring& toolsDir) { return (fs::path(toolsDir) / L"models" / L"UVR-MDX-NET-Inst_HQ_3.onnx").wstring(); }
bool sepAiInstalled(const std::wstring& toolsDir) {
    return fsize(sepOrtDll(toolsDir)) > 5000000 && fsize(sepModelPath(toolsDir)) > 60000000;
}
// ONNX Runtime 이 쓰는 Visual C++ 런타임(MSVCP140 등)이 이 컴퓨터에 있는가
bool sepVcRuntimeOk() {
    for (const wchar_t* n : {L"VCRUNTIME140.dll", L"VCRUNTIME140_1.dll", L"MSVCP140.dll", L"MSVCP140_1.dll"}) {
        HMODULE h = LoadLibraryExW(n, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!h) return false;
        FreeLibrary(h);
    }
    // 오래된 런타임(14.40 미만)이면 ONNX Runtime 1.20 이 멈출 수 있어 새로 설치한다
    wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH);
    const std::wstring dll = std::wstring(sys) + L"\\msvcp140.dll";
    DWORD dummy = 0; const DWORD n = GetFileVersionInfoSizeW(dll.c_str(), &dummy);
    if (n == 0) return true;   // 버전을 못 읽으면 일단 있는 것으로 본다
    std::vector<char> buf(n);
    VS_FIXEDFILEINFO* fi = nullptr; UINT len = 0;
    if (!GetFileVersionInfoW(dll.c_str(), 0, n, buf.data()) || !VerQueryValueW(buf.data(), L"\\", (void**)&fi, &len) || !fi) return true;
    const unsigned major = HIWORD(fi->dwFileVersionMS), minor = LOWORD(fi->dwFileVersionMS);
    return major > 14 || (major == 14 && minor >= 40);
}
bool sepInstallAi(const std::wstring& toolsDir, std::function<void(const std::string&)> status, std::string& err) {
    std::error_code ec;
    const fs::path d(toolsDir), ortDir = d / L"onnxruntime", modelDir = d / L"models";
    fs::create_directories(ortDir, ec); fs::create_directories(modelDir, ec);
    wchar_t sys[MAX_PATH]; GetSystemDirectoryW(sys, MAX_PATH);
    const std::wstring tar = std::wstring(sys) + L"\\tar.exe";
    // 1) Visual C++ 런타임 (Microsoft 공식 설치 파일). 없을 때만 — 관리자 확인 창이 뜰 수 있음
    if (!sepVcRuntimeOk()) {
        const fs::path exe = d / L"vc_redist.x64.exe";
        DlProgress cb; cb.status = status; cb.label = "Visual C++ Runtime";
        HRESULT hr = URLDownloadToFileW(nullptr, L"https://aka.ms/vs/17/release/vc_redist.x64.exe", exe.c_str(), 0, &cb);
        if (FAILED(hr) || fsize(exe) < 5000000) { err = T("Visual C++ 런타임 다운로드 실패 (인터넷 연결 확인)"); fs::remove(exe, ec); return false; }
        status(T("Visual C++ 런타임 설치 중 (관리자 확인 창이 뜨면 '예'를 눌러 주세요)"));
        SHELLEXECUTEINFOW si{}; si.cbSize = sizeof si; si.fMask = SEE_MASK_NOCLOSEPROCESS; si.lpVerb = L"open";
        si.lpFile = exe.c_str(); si.lpParameters = L"/install /passive /norestart"; si.nShow = SW_SHOWNORMAL;
        DWORD code = 1;
        if (ShellExecuteExW(&si) && si.hProcess) { WaitForSingleObject(si.hProcess, INFINITE); GetExitCodeProcess(si.hProcess, &code); CloseHandle(si.hProcess); }
        fs::remove(exe, ec);
        if (!sepVcRuntimeOk()) { err = T("Visual C++ 런타임을 설치하지 못했어요 (관리자 확인을 취소했거나 설치가 실패했어요)"); return false; }
    }
    // 2) ONNX Runtime: PyPI 공식 휠(zip)에서 onnxruntime.dll 만 꺼냄 (약 11MB)
    if (fsize(sepOrtDll(toolsDir)) <= 5000000) {
        const fs::path whl = d / L"onnxruntime.whl.zip", tmp = d / L"onnxruntime_tmp";
        DlProgress cb; cb.status = status; cb.label = "ONNX Runtime";
        HRESULT hr = URLDownloadToFileW(nullptr, L"https://files.pythonhosted.org/packages/dd/80/76979e0b744307d488c79e41051117634b956612cc731f1028eb17ee7294/onnxruntime-1.20.1-cp312-cp312-win_amd64.whl", whl.c_str(), 0, &cb);
        if (FAILED(hr) || upd::fileSha256(whl) != "19c2d843eb074f385e8bbb753a40df780511061a63f9def1b216bf53860223fb") {
            err = T("ONNX Runtime 다운로드 실패 (인터넷 연결 확인)"); fs::remove(whl, ec); return false;
        }
        status(T("ONNX Runtime 압축 푸는 중…"));
        fs::remove_all(tmp, ec); fs::create_directories(tmp, ec);
        DWORD code = 1;
        runProcess(L"\"" + tar + L"\" -xf \"" + whl.wstring() + L"\" -C \"" + tmp.wstring() +
                   L"\" onnxruntime/capi/onnxruntime.dll onnxruntime/LICENSE onnxruntime/ThirdPartyNotices.txt",
                   [](const std::string&) {}, nullptr, code);
        const fs::path src = tmp / L"onnxruntime";
        fs::copy_file(src / L"capi" / L"onnxruntime.dll", sepOrtDll(toolsDir), fs::copy_options::overwrite_existing, ec);
        fs::copy_file(src / L"LICENSE", ortDir / L"LICENSE.txt", fs::copy_options::overwrite_existing, ec);
        fs::copy_file(src / L"ThirdPartyNotices.txt", ortDir / L"ThirdPartyNotices.txt", fs::copy_options::overwrite_existing, ec);
        fs::remove(whl, ec); fs::remove_all(tmp, ec);
        if (fsize(sepOrtDll(toolsDir)) <= 5000000) { err = T("ONNX Runtime 압축 해제 실패 (Windows 10 1803 이상 필요)"); return false; }
    }
    // 3) 모델 (UVR 공식 모델 저장소 릴리스, 약 67MB)
    if (fsize(sepModelPath(toolsDir)) <= 60000000) {
        const fs::path part = modelDir / L"UVR-MDX-NET-Inst_HQ_3.onnx.part";
        DlProgress cb; cb.status = status; cb.label = T("AI 모델");
        HRESULT hr = URLDownloadToFileW(nullptr, L"https://github.com/TRvlvr/model_repo/releases/download/all_public_uvr_models/UVR-MDX-NET-Inst_HQ_3.onnx", part.c_str(), 0, &cb);
        if (FAILED(hr) || upd::fileSha256(part) != "317554b07fe1ea5279a77f2b1520a41ea4b93432560c4ffd08792c30fddf9adc") {
            err = T("AI 모델 다운로드 실패 (인터넷 연결 확인)"); fs::remove(part, ec); return false;
        }
        fs::remove(sepModelPath(toolsDir), ec);
        fs::rename(part, sepModelPath(toolsDir), ec);
        if (ec) { err = T("AI 모델을 저장하지 못했어요"); return false; }
        if (FILE* lf = _wfopen((modelDir / L"UVR-MDX-NET-Inst_HQ_3.LICENSE.txt").c_str(), L"wb")) { fputs(
            "UVR-MDX-NET-Inst_HQ_3.onnx — Ultimate Vocal Remover (UVR) team: Anjok07, aufr33 and contributors.\r\n"
            "https://github.com/Anjok07/ultimatevocalremovergui  ·  https://github.com/TRvlvr/model_repo\r\n"
            "Distributed under the MIT License. Credit: UVR and its developers.\r\n", lf); fclose(lf); }
    }
    status(T("AI 보컬 분리 준비 완료"));
    return true;
}

bool ytSubtitles(const YtTools& tools, const std::string& ytId, const std::wstring& cacheDir, std::vector<std::wstring>& files,
                 bool& isAuto, std::atomic<bool>* cancel) {
    files.clear(); isAuto = false;
    if (tools.ytdlp.empty() || ytId.empty()) return false;
    for (char c : ytId) if (!isalnum((unsigned char)c) && c != '-' && c != '_') return false;
    std::error_code ec; fs::create_directories(cacheDir, ec);
    const std::wstring wid = wide(ytId);
    auto collect = [&](const std::wstring& tag) {
        files.clear();
        const std::wstring prefix = wid + L"." + tag + L".";
        std::vector<std::wstring> all;
        for (auto& e : fs::directory_iterator(cacheDir, ec)) {
            const std::wstring n = e.path().filename().wstring();
            if (n.rfind(prefix, 0) == 0 && e.path().extension() == L".vtt") all.push_back(e.path().wstring());
        }
        static const wchar_t* langs[] = {L"ko", L"ja", L"en"};
        for (auto lg : langs) for (auto& f : all) {
            const std::wstring lang = fs::path(f).filename().wstring().substr(prefix.size());
            if (lang.rfind(lg, 0) == 0 && std::find(files.begin(), files.end(), f) == files.end()) files.push_back(f);
        }
        for (auto& f : all) if (std::find(files.begin(), files.end(), f) == files.end()) files.push_back(f);
        return !files.empty();
    };
    SetEnvironmentVariableW(L"PYTHONUTF8", L"1");
    const std::wstring url = L"\"https://www.youtube.com/watch?v=" + wid + L"\"";
    DWORD code = 0;
    // 1) 업로더가 올린 자막
    if (!collect(L"subs")) {
        const std::wstring outTpl = (fs::path(cacheDir) / (wid + L".subs.%(ext)s")).wstring();
        runProcess(baseArgs(tools) + L" --skip-download --write-subs --sub-langs \"ko.*,ja.*,en.*,-live_chat\" --sub-format vtt -o \"" + outTpl + L"\" " + url,
                   [](const std::string&) {}, cancel, code);
    }
    if (collect(L"subs")) return true;
    if (cancel && cancel->load()) return false;
    // 2) 원어 음성인식 자막 (번역 자막은 제외)
    if (!collect(L"asr")) {
        const std::wstring outTpl = (fs::path(cacheDir) / (wid + L".asr.%(ext)s")).wstring();
        runProcess(baseArgs(tools) + L" --skip-download --write-auto-subs --sub-langs \".*-orig\" --sub-format vtt -o \"" + outTpl + L"\" " + url,
                   [](const std::string&) {}, cancel, code);
    }
    isAuto = true;
    return collect(L"asr");
}

// 유튜브 검색: 제목·가수로 찾아 영상 목록 (ID·제목·채널·길이·조회수)
bool ytSearch(const YtTools& tools, const std::string& query, int count, std::vector<YtHit>& out, std::string& err, std::atomic<bool>* cancel) {
    out.clear();
    if (tools.ytdlp.empty()) { err = T("yt-dlp 없음 (설정 → 유튜브 도구 설치)"); return false; }
    // 명령줄에 안전한 검색어만 (따옴표·제어문자 제거, 끝 역슬래시 제거)
    std::string q;
    for (unsigned char c : query) { if (c == '"' || c < 0x20 || c == 0x7F) q += ' '; else q += (char)c; }
    while (!q.empty() && (q.back() == '\\' || q.back() == ' ')) q.pop_back();
    while (!q.empty() && q.front() == ' ') q.erase(q.begin());
    if (q.empty()) { err = T("검색어를 입력하세요"); return false; }
    if (q.size() > 200) q.resize(200);
    SetEnvironmentVariableW(L"PYTHONUTF8", L"1");
    SetEnvironmentVariableW(L"PYTHONIOENCODING", L"utf-8");
    std::wstring cmd = L"\"" + tools.ytdlp + L"\" --color no_color --encoding utf-8 --flat-playlist --no-warnings";
    if (!tools.deno.empty()) cmd += L" --js-runtimes \"deno:" + tools.deno + L"\"";
    cmd += L" --print \"%(id)s\t%(title)s\t%(channel,uploader|)s\t%(duration|0)s\t%(view_count|0)s\"";
    cmd += L" \"ytsearch" + std::to_wstring(std::clamp(count, 1, 30)) + L":" + wide(q) + L"\"";
    std::string lastErr;
    DWORD code = 0;
    const bool ran = runProcess(cmd, [&](const std::string& l) {
        if (l.rfind("ERROR:", 0) == 0) { lastErr = l.substr(6); return; }
        std::vector<std::string> f; size_t a = 0;
        for (;;) { const size_t b = l.find('\t', a); f.push_back(l.substr(a, b == std::string::npos ? std::string::npos : b - a)); if (b == std::string::npos) break; a = b + 1; }
        if (f.size() < 5 || f[0].size() != 11) return;
        for (char c : f[0]) if (!isalnum((unsigned char)c) && c != '-' && c != '_') return;
        YtHit h; h.id = f[0]; h.title = f[1]; h.channel = f[2] == "NA" ? std::string() : f[2];
        h.dur = std::atof(f[3].c_str()); h.views = std::atoll(f[4].c_str());
        out.push_back(std::move(h));
    }, cancel, code);
    if (cancel && cancel->load()) { err = T("취소됨"); return false; }
    if (!ran) { err = T("yt-dlp 를 실행하지 못함"); return false; }
    if (out.empty() && !lastErr.empty()) { err = lastErr; return false; }
    return true;
}

bool ytPlaylist(const YtTools& tools, const std::string& listId, int maxItems, std::string& title, std::vector<YtListItem>& out, std::string& err, std::atomic<bool>* cancel) {
    out.clear(); title.clear();
    if (tools.ytdlp.empty()) { err = T("yt-dlp 없음 (설정 → 유튜브 도구 설치)"); return false; }
    if (listId.empty() || listId.size() > 64) { err = T("올바른 링크가 아님"); return false; }
    for (char c : listId) if (!isalnum((unsigned char)c) && c != '-' && c != '_') { err = T("올바른 링크가 아님"); return false; }
    SetEnvironmentVariableW(L"PYTHONUTF8", L"1");
    SetEnvironmentVariableW(L"PYTHONIOENCODING", L"utf-8");
    std::wstring cmd = L"\"" + tools.ytdlp + L"\" --color no_color --encoding utf-8 --flat-playlist --yes-playlist --no-warnings --playlist-end " + std::to_wstring(std::clamp(maxItems, 1, 1000));
    if (!tools.deno.empty()) cmd += L" --js-runtimes \"deno:" + tools.deno + L"\"";
    cmd += L" --print \"%(playlist_title|)s\t%(id)s\t%(title)s\t%(channel,uploader|)s\t%(duration|0)s\t%(availability|)s\"";
    cmd += L" \"https://www.youtube.com/playlist?list=" + wide(listId) + L"\"";
    std::string lastErr;
    DWORD code = 0;
    const bool ran = runProcess(cmd, [&](const std::string& l) {
        if (l.rfind("ERROR:", 0) == 0) { lastErr = l.substr(6); return; }
        std::vector<std::string> f; size_t a = 0;
        for (;;) { const size_t b = l.find('\t', a); f.push_back(l.substr(a, b == std::string::npos ? std::string::npos : b - a)); if (b == std::string::npos) break; a = b + 1; }
        if (f.size() < 6 || f[1].size() != 11) return;
        for (char c : f[1]) if (!isalnum((unsigned char)c) && c != '-' && c != '_') return;
        if (title.empty() && f[0] != "NA") title = f[0];
        YtListItem it; it.id = f[1]; it.title = f[2]; it.channel = f[3] == "NA" ? std::string() : f[3];
        it.dur = std::atof(f[4].c_str());
        // 비공개·삭제·회원 전용은 받을 수 없음
        it.avail = !(it.title == "[Private video]" || it.title == "[Deleted video]" || f[5] == "private" || f[5] == "premium_only" || f[5] == "subscriber_only" || f[5] == "needs_auth");
        out.push_back(std::move(it));
    }, cancel, code);
    if (cancel && cancel->load()) { err = T("취소됨"); return false; }
    if (!ran) { err = T("yt-dlp 를 실행하지 못함"); return false; }
    if (out.empty()) { err = lastErr.empty() ? T("재생목록에 곡이 없거나 열 수 없어요") : lastErr; return false; }
    return true;
}
