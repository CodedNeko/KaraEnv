// updater.cpp — GitHub 최신 릴리스로 업데이트 (설명은 updater.h)
#include "../i18n.h"
#include "updater.h"
#include "winapp.h"
#include "../version.h"
#include "../lyrics.h"   // Json
#include "../platform.h"

#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <fstream>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;

void appLog(const std::string& msg);

namespace upd {

namespace {
fs::path workDir() { return plat::dataDir() / L"update"; }

std::vector<int> parts(const std::string& v) {
    std::vector<int> out; int cur = 0; bool any = false;
    size_t i = (!v.empty() && (v[0] == 'v' || v[0] == 'V')) ? 1 : 0;
    for (; i < v.size(); ++i) {
        const char c = v[i];
        if (c >= '0' && c <= '9') { cur = cur * 10 + (c - '0'); any = true; }
        else if (c == '.') { out.push_back(cur); cur = 0; any = false; }
        else break;   // 2.40.0-beta 같은 꼬리는 무시
    }
    if (any || !out.empty()) out.push_back(cur);
    return out;
}

std::string sha256File(const fs::path& p) {
    BCRYPT_ALG_HANDLE alg = nullptr; BCRYPT_HASH_HANDLE h = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return {};
    std::string hex;
    if (BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0) == 0) {
        std::ifstream f(p, std::ios::binary);
        std::vector<char> buf(1 << 20);
        bool ok = (bool)f;
        while (ok && f) {
            f.read(buf.data(), (std::streamsize)buf.size());
            const std::streamsize n = f.gcount();
            if (n > 0 && BCryptHashData(h, (PUCHAR)buf.data(), (ULONG)n, 0) != 0) ok = false;
        }
        unsigned char dig[32];
        if (ok && BCryptFinishHash(h, dig, sizeof dig, 0) == 0) {
            static const char* x = "0123456789abcdef";
            for (unsigned char c : dig) { hex += x[c >> 4]; hex += x[c & 15]; }
        }
        BCryptDestroyHash(h);
    }
    BCryptCloseAlgorithmProvider(alg, 0);
    return hex;
}

bool sameFile(const fs::path& a, const fs::path& b) {
    std::error_code ec;
    if (!fs::exists(b, ec) || fs::file_size(a, ec) != fs::file_size(b, ec)) return false;
    std::ifstream fa(a, std::ios::binary), fb(b, std::ios::binary);
    std::vector<char> ba(1 << 16), bb(1 << 16);
    while (fa && fb) {
        fa.read(ba.data(), (std::streamsize)ba.size()); fb.read(bb.data(), (std::streamsize)bb.size());
        if (fa.gcount() != fb.gcount() || memcmp(ba.data(), bb.data(), (size_t)fa.gcount()) != 0) return false;
    }
    return true;
}
}  // namespace

int compareVersions(const std::string& a, const std::string& b) {
    auto x = parts(a), y = parts(b);
    const size_t n = std::max(x.size(), y.size());
    x.resize(n, 0); y.resize(n, 0);
    for (size_t i = 0; i < n; ++i) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}

bool fetchLatest(Release& out, std::string& err) {
    std::string body; int status = 0;
    const std::wstring path = wFromU8(std::string("/repos/") + KARAENV_GITHUB_REPO + "/releases/latest");
    if (!httpGet(L"api.github.com", path, body, status)) { err = T("GitHub에 연결하지 못했어요 (인터넷 연결 확인)"); return false; }
    if (status == 404) { err = T("아직 공개된 릴리스가 없어요"); return false; }
    if (status == 403 || status == 429) { err = T("GitHub 요청이 잠시 막혔어요. 조금 뒤에 다시 확인해 주세요"); return false; }
    if (status != 200) { err = trf("GitHub 응답 오류 (%d)", status); return false; }
    kara::Json j;
    if (!kara::parseJson(body, j) || j.type != kara::Json::Obj) { err = T("릴리스 정보를 읽지 못했어요"); return false; }
    Release r;
    r.tag = j["tag_name"].str();
    const auto pv = parts(r.tag);
    for (size_t i = 0; i < pv.size(); ++i) r.version += (i ? "." : "") + std::to_string(pv[i]);
    r.name = j["name"].str(); r.notes = j["body"].str(); r.page = j["html_url"].str();
    if (r.version.empty()) { err = trf("릴리스 버전을 알 수 없어요 (%s)", r.tag.c_str()); return false; }
    for (auto& a : j["assets"].a) {
        const std::string n = a["name"].str(), u = a["browser_download_url"].str();
        if (n == "SHA256SUMS.txt") r.sumsUrl = u;
        else if (n.size() > 10 && n.rfind("KaraEnv-", 0) == 0 && n.find("-win64.zip") != std::string::npos) { r.zipUrl = u; r.zipName = n; r.zipBytes = a["size"].num(); }
    }
    if (r.zipUrl.empty()) { err = T("릴리스에 Windows용 ZIP이 없어요"); return false; }
    if (r.sumsUrl.empty()) { err = T("릴리스에 SHA256SUMS.txt가 없어서 받은 파일을 확인할 수 없어요"); return false; }
    out = r;
    return true;
}

bool prepare(const Release& r, const std::function<void(const std::string&)>& status, fs::path& staged, std::string& err) {
    std::error_code ec;
    const fs::path w = workDir();
    fs::remove_all(w, ec); fs::create_directories(w, ec);
    // 1) 해시 목록
    std::string sums;
    status(T("업데이트 정보 확인 중…"));
    // browser_download_url 은 github.com → objects.githubusercontent.com 으로 넘어가므로 URLDownloadToFile 로 받음
    const fs::path sumsFile = w / L"SHA256SUMS.txt";
    if (!downloadWithProgress(wFromU8(r.sumsUrl), sumsFile.wstring(), T("확인 정보"), [](const std::string&) {})) { err = T("SHA256SUMS.txt를 받지 못했어요"); return false; }
    { std::ifstream f(sumsFile, std::ios::binary); std::stringstream ss; ss << f.rdbuf(); sums = ss.str(); }
    std::string want;
    {
        std::istringstream is(sums); std::string line;
        while (std::getline(is, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const size_t sp = line.find(' ');
            if (sp == std::string::npos) continue;
            std::string name = line.substr(sp); while (!name.empty() && (name[0] == ' ' || name[0] == '*')) name.erase(0, 1);
            if (name == r.zipName) { want = line.substr(0, sp); break; }
        }
    }
    std::transform(want.begin(), want.end(), want.begin(), [](char c) { return (char)tolower((unsigned char)c); });
    if (want.size() != 64) { err = trf("SHA256SUMS.txt에 %s 항목이 없어요", r.zipName.c_str()); return false; }
    // 2) ZIP
    const fs::path zip = w / wFromU8(r.zipName);
    if (!downloadWithProgress(wFromU8(r.zipUrl), zip.wstring(), "KaraEnv " + r.version, status)) { err = T("업데이트 파일을 받지 못했어요 (인터넷 연결 확인)"); return false; }
    status(T("받은 파일 확인 중…"));
    const std::string got = sha256File(zip);
    if (got != want) { appLog("업데이트 해시 불일치: " + got + " / " + want); err = T("받은 파일이 손상되었어요 (해시가 달라요). 다시 시도해 주세요"); fs::remove(zip, ec); return false; }
    // 3) 풀기
    status(T("압축 푸는 중…"));
    const fs::path x = w / L"x";
    if (!extractZip(zip.wstring(), x.wstring())) { err = T("압축을 풀지 못했어요 (Windows 10 1803 이상 필요)"); return false; }
    fs::path root = x / L"KaraEnv";
    if (!fs::exists(root / L"KaraEnv.exe", ec)) {   // 폴더 이름이 다르면 KaraEnv.exe 가 있는 곳을 찾음
        root.clear();
        for (auto& e : fs::recursive_directory_iterator(x, ec))
            if (e.is_regular_file(ec) && _wcsicmp(e.path().filename().c_str(), L"KaraEnv.exe") == 0) { root = e.path().parent_path(); break; }
        if (root.empty()) { err = T("업데이트 파일 안에 KaraEnv.exe가 없어요"); return false; }
    }
    fs::remove(zip, ec);
    staged = root;
    return true;
}

bool apply(const fs::path& staged, fs::path& relaunch, std::string& err) {
    std::error_code ec;
    const fs::path dir = plat::dataDir();
    wchar_t me[MAX_PATH * 2] = {}; GetModuleFileNameW(nullptr, me, (DWORD)(sizeof me / sizeof me[0]));
    const fs::path self(me);
    int copied = 0, skipped = 0, failed = 0;
    for (auto it = fs::recursive_directory_iterator(staged, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        const fs::path src = it->path();
        const fs::path rel = fs::relative(src, staged, ec);
        fs::path dst = dir / rel;
        if (it->is_directory(ec)) { fs::create_directories(dst, ec); continue; }
        const bool isExe = _wcsicmp(rel.wstring().c_str(), L"KaraEnv.exe") == 0;
        // 실행 중인 프로그램이 KaraEnv.exe 가 아닌 이름(예: "KaraEnv 2.38.exe")이면 그 파일을 바꿈
        if (isExe) dst = self;
        if (sameFile(src, dst)) { ++skipped; continue; }
        fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
        if (ec) {   // 쓰는 중이라 잠겨 있으면: 이름을 바꿔 두고 새로 복사 (실행 중인 exe 도 이름은 바꿀 수 있음)
            const fs::path old = dst.wstring() + L".old-update";
            fs::remove(old, ec);
            ec.clear();
            fs::rename(dst, old, ec);
            if (!ec) fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
            if (ec) { ++failed; appLog("업데이트: 바꾸지 못한 파일 " + u8FromW(rel.wstring()) + " (" + ec.message() + ")"); if (!fs::exists(dst)) { std::error_code e2; fs::rename(old, dst, e2); } continue; }
        }
        ++copied;
    }
    if (!fs::exists(self, ec)) { err = T("새 실행 파일을 복사하지 못했어요"); return false; }
    appLog("업데이트 적용: 바꾼 파일 " + std::to_string(copied) + "개, 같은 파일 " + std::to_string(skipped) + "개, 실패 " + std::to_string(failed) + "개");
    if (failed > 0 && copied == 0) { err = T("파일을 바꾸지 못했어요 (쓰기 권한이 있는 폴더인지 확인)"); return false; }
    relaunch = self;
    return true;
}

void cleanup() {
    std::error_code ec;
    const fs::path dir = plat::dataDir();
    std::vector<fs::path> olds;
    for (auto it = fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        const std::wstring n = it->path().filename().wstring();
        if (it->is_directory(ec)) {   // 프로그램 파일이 있는 곳(dic, LICENSES)만: 받은 곡·녹음 폴더나 깊은 폴더는 들여다보지 않음
            if (it.depth() >= 2 || n == L"cache" || n == L"Recordings" || n == L"tools" || n == L"backgrounds" || n == L"presets" || n == L"update") it.disable_recursion_pending();
            continue;
        }
        if (n.size() > 11 && n.compare(n.size() - 11, 11, L".old-update") == 0) olds.push_back(it->path());
    }
    for (auto& p : olds) fs::remove(p, ec);
    fs::remove_all(workDir(), ec);
}

std::string fileSha256(const fs::path& p) { return sha256File(p); }

}  // namespace upd
