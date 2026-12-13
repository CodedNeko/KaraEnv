// remote_server.cpp — 리모컨 HTTP + WebSocket 서버 (Winsock). 연결마다 스레드 하나, 브라우저 몇 대 정도를 가정
#include "remote_server.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <bcrypt.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <ctime>

#include "../remote_page.inl"   // kRemotePage (리모컨 웹 페이지)

namespace remote {
namespace {
std::mutex gMx;
std::string gKey, gSlow = "{}", gFast = "{}";
uint64_t gSlowVer = 0, gFastVer = 0;
std::vector<std::string> gCmds;
std::atomic<bool> gStop{false}, gRun{false};
std::atomic<int> gClients{0}, gLive{0};
std::atomic<double> gLastWant{0};
SOCKET gListen = INVALID_SOCKET;
std::map<int, Client> gCl;                   // 접속한 기기 (id → 정보)
std::map<int, bool> gKick;                   // 끊으라고 한 WebSocket 연결
std::vector<std::string> gBlocked;           // 막은 기기: "주소|브라우저"
std::map<std::string, int> gRoles;           // 기기 → 권한 (없으면 게스트)
// 보안
struct FailRec { int n = 0; double first = 0, until = 0; };
std::map<std::string, FailRec> gFail;        // 주소 → 접속 코드를 틀린 횟수 (8번 틀리면 10분 막음)
std::map<std::string, int> gLongConn;        // 주소 → 오래 붙어 있는 연결 수 (WebSocket · 곡 받기), 6개까지
std::map<std::string, double> gListeners;      // 듣는 기기 → 마지막으로 곡을 받은 시각 (6대까지)
std::set<std::string> gSeen;                 // 이번에 본 기기 (처음 보는 기기는 PC 에 알림)
std::vector<NewDevice> gNewDev;
std::vector<std::string> gAllowLocal; bool gAllowAll = true;   // 받을 이 PC 주소 (공용 네트워크 어댑터는 뺌)
constexpr int kMaxPerIp = 6, kMaxListeners = 6, kFailMax = 8;
constexpr double kFailWindow = 600, kLockSec = 600, kHeaderSec = 5;
std::function<bool(int, std::string&, std::string&)> gArt, gAudio;
int gNextId = 1;
std::thread gAccept;
int gPort = 0;

double wallSec() { return (double)time(nullptr); }
double nowSec() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

bool keyOk(const std::string& k) {   // 길이가 같을 때 글자를 모두 비교 (시간으로 추측하기 어렵게)
    std::string want; { std::lock_guard<std::mutex> lk(gMx); want = gKey; }
    if (want.empty() || k.size() != want.size()) return false;
    unsigned char d = 0; for (size_t i = 0; i < k.size(); ++i) d |= (unsigned char)(k[i] ^ want[i]);
    return d == 0;
}
// ---- 세션 쿠키: 접속 코드로 서명한 표 (코드가 바뀌면 모두 무효, PC 를 다시 켜도 코드가 같으면 그대로)
bool sha1(const std::string& in, unsigned char out[20]);
std::string hexOf(const unsigned char* d, size_t n) { static const char* h = "0123456789abcdef"; std::string o; for (size_t i = 0; i < n; ++i) { o += h[d[i] >> 4]; o += h[d[i] & 15]; } return o; }
std::string randHex(size_t bytes) { std::vector<unsigned char> r(bytes); BCryptGenRandom(nullptr, r.data(), (ULONG)r.size(), BCRYPT_USE_SYSTEM_PREFERRED_RNG); return hexOf(r.data(), r.size()); }
std::string hmac(const std::string& key, const std::string& msg) {   // HMAC-SHA1
    std::string k = key; unsigned char d[20];
    if (k.size() > 64) { sha1(k, d); k.assign((char*)d, 20); }
    k.resize(64, '\0');
    std::string ip(64, '\0'), op(64, '\0');
    for (int i = 0; i < 64; ++i) { ip[i] = (char)(k[i] ^ 0x36); op[i] = (char)(k[i] ^ 0x5c); }
    sha1(ip + msg, d); sha1(op + std::string((char*)d, 20), d);
    return hexOf(d, 20);
}
bool sameStr(const std::string& a, const std::string& b) {   // 일정 시간 비교
    if (a.size() != b.size()) return false;
    unsigned char d = 0; for (size_t i = 0; i < a.size(); ++i) d |= (unsigned char)(a[i] ^ b[i]);
    return d == 0;
}
std::string newSession() { std::string key; { std::lock_guard<std::mutex> lk(gMx); key = gKey; } const std::string n = randHex(12); return n + "." + hmac(key, "s|" + n); }
bool sessionOk(const std::string& c) {
    const size_t dot = c.find('.'); if (dot != 24 || c.size() != 24 + 1 + 40) return false;
    std::string key; { std::lock_guard<std::mutex> lk(gMx); key = gKey; }
    if (key.empty()) return false;
    return sameStr(c.substr(dot + 1), hmac(key, "s|" + c.substr(0, dot)));
}
std::string cookieVal(const std::string& h, const char* name) {
    const std::string n = std::string(name) + "=";
    size_t p = 0;
    while (p < h.size()) {
        while (p < h.size() && (h[p] == ' ' || h[p] == ';')) ++p;
        size_t e = h.find(';', p); if (e == std::string::npos) e = h.size();
        if (h.compare(p, n.size(), n) == 0) return h.substr(p + n.size(), e - p - n.size());
        p = e;
    }
    return {};
}
bool goodDevId(const std::string& d) {
    if (d.size() != 32) return false;
    for (char ch : d) if (!isxdigit((unsigned char)ch)) return false;
    return true;
}
// Host 는 이 PC 의 IP 주소(또는 localhost)여야 함: 다른 이름으로 오는 요청(DNS 리바인딩)을 막음
bool hostOk(const std::string& host) {
    if (host.empty() || host.size() > 64) return false;
    std::string h = host; const size_t c = h.rfind(':');
    if (c != std::string::npos) { const std::string pt = h.substr(c + 1); h = h.substr(0, c); if (pt.empty() || atoi(pt.c_str()) != gPort) return false; for (char ch : pt) if (!isdigit((unsigned char)ch)) return false; }
    else if (gPort != 80) return false;
    if (h == "localhost") return true;
    int dots = 0; for (char ch : h) { if (ch == '.') ++dots; else if (!isdigit((unsigned char)ch)) return false; }
    return dots == 3;
}
bool lockedOut(const std::string& ip) { std::lock_guard<std::mutex> lk(gMx); auto it = gFail.find(ip); return it != gFail.end() && it->second.until > nowSec(); }
void noteFail(const std::string& ip) {
    std::lock_guard<std::mutex> lk(gMx);
    if (gFail.size() > 4096) gFail.clear();
    FailRec& f = gFail[ip]; const double t = nowSec();
    if (t - f.first > kFailWindow) { f.n = 0; f.first = t; }
    if (++f.n >= kFailMax) f.until = t + kLockSec;
}
void noteOk(const std::string& ip) { std::lock_guard<std::mutex> lk(gMx); auto it = gFail.find(ip); if (it != gFail.end() && it->second.until <= nowSec()) gFail.erase(it); }
// 오래 붙는 연결 (WebSocket · 곡 받기) 은 주소마다 6개까지
struct LongSlot {
    std::string ip; bool ok = false;
    explicit LongSlot(const std::string& i) : ip(i) { std::lock_guard<std::mutex> lk(gMx); int& n = gLongConn[ip]; if (n < kMaxPerIp) { ++n; ok = true; } }
    ~LongSlot() { if (!ok) return; std::lock_guard<std::mutex> lk(gMx); auto it = gLongConn.find(ip); if (it != gLongConn.end() && --it->second <= 0) gLongConn.erase(it); }
};
std::string localIp(SOCKET s) {
    sockaddr_in a{}; socklen_t n = sizeof a;
    if (getsockname(s, (sockaddr*)&a, &n) != 0) return "?";
    const unsigned char* b = (const unsigned char*)&a.sin_addr;
    char ip[32]; snprintf(ip, sizeof ip, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]); return ip;
}
bool localAllowed(const std::string& lip) {
    if (lip.rfind("127.", 0) == 0) return true;
    std::lock_guard<std::mutex> lk(gMx);
    return gAllowAll || std::find(gAllowLocal.begin(), gAllowLocal.end(), lip) != gAllowLocal.end();
}
void noteDevice(const std::string& dev, const std::string& ip, const std::string& ua) {   // gMx 잡은 채로 부름
    if (gSeen.count(dev)) return;
    gSeen.insert(dev);
    if (gRoles.count(dev)) return;   // 권한을 준 적 있는 기기는 알리지 않음
    if (gNewDev.size() < 32) gNewDev.push_back({ip, ua});
}
std::string urlDecode(const std::string& s) {
    std::string o; o.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '+') o += ' ';
        else if (s[i] == '%' && i + 2 < s.size() && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) { o += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; }
        else o += s[i];
    }
    return o;
}
std::string queryParam(const std::string& q, const char* name) {
    size_t p = 0; const std::string n = std::string(name) + "=";
    while (p < q.size()) {
        size_t e = q.find('&', p); if (e == std::string::npos) e = q.size();
        if (q.compare(p, n.size(), n) == 0) return urlDecode(q.substr(p + n.size(), e - p - n.size()));
        p = e + 1;
    }
    return {};
}
FILE* openU8(const std::string& p) {   // UTF-8 경로로 읽기 열기
#ifdef _WIN32
    const int n = MultiByteToWideChar(CP_UTF8, 0, p.c_str(), -1, nullptr, 0);
    if (n <= 0) return nullptr;
    std::wstring w((size_t)n, L'\0'); MultiByteToWideChar(CP_UTF8, 0, p.c_str(), -1, &w[0], n);
    return _wfopen(w.c_str(), L"rb");
#else
    return fopen(p.c_str(), "rb");
#endif
}
bool sendAll(SOCKET s, const char* d, size_t n) {
    while (n > 0) { const int r = send(s, d, (int)std::min<size_t>(n, 1 << 20), 0); if (r <= 0) return false; d += r; n -= (size_t)r; }
    return true;
}
bool recvAll(SOCKET s, char* d, size_t n) {
    while (n > 0) { const int r = recv(s, d, (int)n, 0); if (r <= 0) return false; d += r; n -= (size_t)r; }
    return true;
}
void respond(SOCKET s, int code, const char* status, const char* type, const std::string& body, const std::string& extra = std::string()) {
    char h[512];
    snprintf(h, sizeof h, "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
                          "Referrer-Policy: no-referrer\r\nX-Frame-Options: DENY\r\nConnection: close\r\n", code, status, type, body.size());
    const std::string hh = std::string(h) + extra + "\r\n";
    sendAll(s, hh.data(), hh.size()); sendAll(s, body.data(), body.size());
}
std::string msgPage(const char* ko, const char* en) {
    return std::string("<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>KaraEnv</title>"
                       "<body style='font-family:sans-serif;background:#111114;color:#eee;padding:32px;line-height:1.6'><h2>KaraEnv</h2><p>") + ko + "</p><p style='color:#999'>" + en + "</p></body>";
}
void pushCmd(const std::string& c) {
    if (c.empty() || c.size() > 4096) return;
    std::lock_guard<std::mutex> lk(gMx);
    if (gCmds.size() < 256) gCmds.push_back(c);
}
std::string peerIp(SOCKET s) {
    sockaddr_in a{}; int n = sizeof a;
    if (getpeername(s, (sockaddr*)&a, &n) != 0) return "?";
    const unsigned char* b = (const unsigned char*)&a.sin_addr;
    char ip[32]; snprintf(ip, sizeof ip, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]); return ip;
}
bool isBlocked(const std::string& ip, const std::string& ua, const std::string& dev) {
    std::lock_guard<std::mutex> lk(gMx);
    return std::find(gBlocked.begin(), gBlocked.end(), ip + "|" + ua) != gBlocked.end() || std::find(gBlocked.begin(), gBlocked.end(), dev) != gBlocked.end();
}
// 기기 열쇠: PC 가 발급한 기기 번호 쿠키가 있으면 그것, 없으면 주소 + 브라우저
std::string deviceKey(const std::string& d, const std::string& ip, const std::string& ua) {
    return goodDevId(d) ? "d:" + d : "a:" + ip + "|" + ua;
}
int roleOfLocked(const std::string& dev) { auto it = gRoles.find(dev); return it == gRoles.end() ? ROLE_GUEST : it->second; }
// HTTP 로만 붙는 기기: 같은 기기 열쇠면 한 기기로 봄
int touchHttp(const std::string& ip, const std::string& ua, const std::string& dev) {
    std::lock_guard<std::mutex> lk(gMx);
    for (auto& [id, c] : gCl) if (c.transport == "HTTP" && c.device == dev) { c.last = wallSec(); c.ip = ip; c.role = roleOfLocked(dev); return id; }
    Client c; c.id = gNextId++; c.ip = ip; c.userAgent = ua; c.transport = "HTTP"; c.since = c.last = wallSec(); c.device = dev; c.role = roleOfLocked(dev);
    gCl[c.id] = c; noteDevice(dev, ip, ua); return c.id;
}
// 명령 하나 받음: hello 는 기기 정보로 기억, 권한 밖 명령은 버림, 나머지는 명령 줄에
void onCommand(int cid, const std::string& c) {
    if (c.rfind("c=hello", 0) == 0) { std::lock_guard<std::mutex> lk(gMx); auto it = gCl.find(cid); if (it != gCl.end()) it->second.hello = c.substr(std::min<size_t>(c.size(), 8)); return; }
    int role = ROLE_GUEST;
    { std::lock_guard<std::mutex> lk(gMx); auto it = gCl.find(cid); if (it != gCl.end()) { role = roleOfLocked(it->second.device); it->second.role = role; } }
    if (!roleAllows(role, c)) return;
    { std::lock_guard<std::mutex> lk(gMx); auto it = gCl.find(cid); if (it != gCl.end()) { it->second.commands++; it->second.last = wallSec(); } }
    pushCmd(c);
}
std::string base64(const unsigned char* d, size_t n) {
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    for (size_t i = 0; i < n; i += 3) {
        const unsigned v = (unsigned)d[i] << 16 | (i + 1 < n ? (unsigned)d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
        o += t[(v >> 18) & 63]; o += t[(v >> 12) & 63];
        o += i + 1 < n ? t[(v >> 6) & 63] : '='; o += i + 2 < n ? t[v & 63] : '=';
    }
    return o;
}
bool sha1(const std::string& in, unsigned char out[20]) {
    BCRYPT_ALG_HANDLE alg = nullptr; BCRYPT_HASH_HANDLE h = nullptr; bool ok = false;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA1_ALGORITHM, nullptr, 0) != 0) return false;
    if (BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0) == 0) {
        ok = BCryptHashData(h, (PUCHAR)in.data(), (ULONG)in.size(), 0) == 0 && BCryptFinishHash(h, out, 20, 0) == 0;
        BCryptDestroyHash(h);
    }
    BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}
// WebSocket 글 한 조각 보내기 (서버는 가리지 않음)
bool wsSend(SOCKET s, const std::string& payload, unsigned char op = 1) {
    unsigned char h[10]; size_t hn = 0;
    h[hn++] = (unsigned char)(0x80 | op);
    const size_t n = payload.size();
    if (n < 126) h[hn++] = (unsigned char)n;
    else if (n < 65536) { h[hn++] = 126; h[hn++] = (unsigned char)(n >> 8); h[hn++] = (unsigned char)n; }
    else { h[hn++] = 127; for (int i = 7; i >= 0; --i) h[hn++] = (unsigned char)((uint64_t)n >> (8 * i)); }
    return sendAll(s, (const char*)h, hn) && sendAll(s, payload.data(), n);
}
// WebSocket 받기: 글(명령)·닫기·핑을 처리. false 면 연결 끝
bool wsRead(SOCKET s, std::string& frag, int cid) {
    unsigned char h[2];
    if (!recvAll(s, (char*)h, 2)) return false;
    const bool fin = h[0] & 0x80; const int op = h[0] & 0x0F; const bool masked = h[1] & 0x80;
    uint64_t n = h[1] & 0x7F;
    if (n == 126) { unsigned char e[2]; if (!recvAll(s, (char*)e, 2)) return false; n = (uint64_t)e[0] << 8 | e[1]; }
    else if (n == 127) { unsigned char e[8]; if (!recvAll(s, (char*)e, 8)) return false; n = 0; for (int i = 0; i < 8; ++i) n = n << 8 | e[i]; }
    if (!masked || n > 65536) return false;   // 브라우저는 늘 가림. 너무 큰 글은 받지 않음
    unsigned char m[4]; if (!recvAll(s, (char*)m, 4)) return false;
    std::string p((size_t)n, '\0');
    if (n && !recvAll(s, &p[0], (size_t)n)) return false;
    for (size_t i = 0; i < p.size(); ++i) p[i] = (char)(p[i] ^ m[i & 3]);
    if (op == 8) { wsSend(s, std::string(), 8); return false; }
    if (op == 9) return wsSend(s, p, 10);
    if (op == 10) {   // 퐁: 핑에 실어 보낸 시각으로 왕복 지연
        if (p.size() == sizeof(double)) { double t0; memcpy(&t0, p.data(), sizeof t0); std::lock_guard<std::mutex> lk(gMx); auto it = gCl.find(cid); if (it != gCl.end()) it->second.rttMs = (nowSec() - t0) * 1000; }
        return true;
    }
    if (op == 1 || op == 0) {
        frag += p;
        if (frag.size() > 65536) return false;
        if (fin) { onCommand(cid, frag); frag.clear(); }
    }
    return true;
}
void wsLoop(SOCKET s, const std::string& ip, const std::string& ua, const std::string& dev) {
    ++gClients;
    int cid;
    { std::lock_guard<std::mutex> lk(gMx); Client c; c.id = cid = gNextId++; c.ip = ip; c.userAgent = ua; c.transport = "WebSocket"; c.since = c.last = wallSec(); c.device = dev; c.role = roleOfLocked(dev); gCl[cid] = c; noteDevice(dev, ip, ua); }
    uint64_t sentSlow = 0, sentFast = 0; double lastFast = 0, lastAny = nowSec(), lastPing = 0;
    int sentRole = -1;
    std::string frag;
    while (!gStop) {
        gLastWant = nowSec();
        { std::lock_guard<std::mutex> lk(gMx); if (gKick.count(cid)) { gKick.erase(cid); break; } }
        fd_set rs; FD_ZERO(&rs); FD_SET(s, &rs);
        timeval tv{0, 15000};
        const int r = select(0, &rs, nullptr, nullptr, &tv);
        if (r == SOCKET_ERROR) break;
        if (r > 0 && !wsRead(s, frag, cid)) break;
        if (nowSec() - lastPing > 2.0) {   // 2초마다 핑 (왕복 지연 재기 · 연결 유지)
            const double t0 = nowSec(); std::string pl(sizeof t0, '\0'); memcpy(&pl[0], &t0, sizeof t0);
            if (!wsSend(s, pl, 9)) break;
            lastPing = t0; lastAny = t0;
        }
        int role;
        { std::lock_guard<std::mutex> lk(gMx); role = roleOfLocked(dev); auto it = gCl.find(cid); if (it != gCl.end()) it->second.role = role; }
        if (role != sentRole) { if (!wsSend(s, "{\"t\":\"r\",\"r\":" + std::to_string(role) + "}")) break; sentRole = role; }   // 권한 (바뀌면 바로)
        std::string slow, fast; uint64_t vs, vf;
        { std::lock_guard<std::mutex> lk(gMx); vs = gSlowVer; vf = gFastVer; if (vs != sentSlow) slow = gSlow; if (vf != sentFast) fast = gFast; }
        const double t = nowSec();
        if (vs != sentSlow) { if (!wsSend(s, "{\"t\":\"s\",\"d\":" + slow + "}")) break; sentSlow = vs; lastAny = t; }
        if (vf != sentFast && t - lastFast >= 0.09) { if (!wsSend(s, "{\"t\":\"p\",\"d\":" + fast + "}")) break; sentFast = vf; lastFast = t; lastAny = t; }
    }
    { std::lock_guard<std::mutex> lk(gMx); gCl.erase(cid); }
    wsSend(s, std::string(), 8);
    --gClients;
}
void setRecvTimeout(SOCKET s, double sec) {
#ifdef _WIN32
    DWORD to = (DWORD)std::max(1.0, sec * 1000); setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&to, sizeof to);
#else
    timeval to{(long)sec, (long)((sec - (long)sec) * 1e6)}; if (to.tv_sec == 0 && to.tv_usec < 1000) to.tv_usec = 1000; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&to, sizeof to);
#endif
}
void handle(SOCKET s) {
    const std::string ip = peerIp(s);
    if (!localAllowed(localIp(s))) { closesocket(s); return; }   // 공용 네트워크 쪽으로 온 연결은 받지 않음
    if (lockedOut(ip)) { respond(s, 429, "Too Many Requests", "text/html; charset=utf-8", msgPage("접속 코드가 여러 번 틀려 잠시 막았어요. 10분 뒤에 다시 해 주세요.", "Too many wrong access codes. Try again in 10 minutes.")); shutdown(s, SD_SEND); closesocket(s); return; }
    const double t0 = nowSec();   // 요청 머리는 5초 안에 다 와야 함 (아주 느린 연결이 자리를 오래 붙잡지 못하게)
    std::string req; char buf[4096];
    while (req.find("\r\n\r\n") == std::string::npos) {
        const double left = kHeaderSec - (nowSec() - t0);
        if (left <= 0) { closesocket(s); return; }
        setRecvTimeout(s, left);
        const int r = recv(s, buf, sizeof buf, 0);
        if (r <= 0 || req.size() > 32768) { closesocket(s); return; }
        req.append(buf, (size_t)r);
    }
    const size_t he = req.find("\r\n\r\n");
    std::string body = req.substr(he + 4); req.resize(he);
    // 요청 줄 · 머리
    const size_t le = req.find("\r\n");
    const std::string line = req.substr(0, le);
    const size_t sp1 = line.find(' '), sp2 = line.find(' ', sp1 + 1);
    if (sp1 == std::string::npos || sp2 == std::string::npos) { closesocket(s); return; }
    const std::string method = line.substr(0, sp1), target = line.substr(sp1 + 1, sp2 - sp1 - 1);
    const size_t qm = target.find('?');
    const std::string path = target.substr(0, qm), query = qm == std::string::npos ? std::string() : target.substr(qm + 1);
    std::map<std::string, std::string> hd;
    for (size_t p = le + 2; p < req.size();) {
        size_t e = req.find("\r\n", p); if (e == std::string::npos) e = req.size();
        const std::string l = req.substr(p, e - p); const size_t c = l.find(':');
        if (c != std::string::npos) {
            std::string k = l.substr(0, c); for (auto& ch : k) ch = (char)tolower((unsigned char)ch);
            size_t v = c + 1; while (v < l.size() && l[v] == ' ') ++v;
            hd[k] = l.substr(v);
        }
        p = e + 2;
    }
    setRecvTimeout(s, 10);
    const std::string ua = hd["user-agent"].substr(0, 400);
    const bool isPage = path == "/" || path == "/index.html";
    // Host · Origin: 이 PC 주소로, 이 페이지에서 온 요청만 (다른 사이트가 브라우저를 빌려 보내는 요청을 막음)
    const std::string host = hd["host"], origin = hd["origin"], fetchSite = hd["sec-fetch-site"];
    if (!hostOk(host) || (!origin.empty() && origin != "http://" + host) || (path == "/ws" && origin.empty()) ||
        (!isPage && fetchSite == "cross-site")) {
        respond(s, 403, "Forbidden", "text/plain", "forbidden"); shutdown(s, SD_SEND); closesocket(s); return;
    }
    // 접속: 주소의 접속 코드(처음 한 번) 또는 세션 쿠키
    const std::string kq = queryParam(query, "k"), cookies = hd["cookie"];
    const bool keyAuth = !kq.empty() && keyOk(kq);
    if (!kq.empty() && !keyAuth) noteFail(ip);
    const bool ok = keyAuth || sessionOk(cookieVal(cookies, "kar_s"));
    if (ok) noteOk(ip);
    std::string devId = cookieVal(cookies, "kar_d"), setCookie;
    if (isPage && keyAuth) {   // 접속 코드로 들어오면 세션 쿠키 · 기기 번호 쿠키를 줌 (페이지가 주소창에서 코드를 지움)
        setCookie = "Set-Cookie: kar_s=" + newSession() + "; Path=/; Max-Age=2592000; HttpOnly; SameSite=Strict\r\n";
        if (!goodDevId(devId)) { devId = randHex(16); }
        setCookie += "Set-Cookie: kar_d=" + devId + "; Path=/; Max-Age=31536000; HttpOnly; SameSite=Strict\r\n";
    }
    const std::string dev = deviceKey(devId, ip, ua);
    if (isBlocked(ip, ua, dev)) {
        respond(s, 403, "Forbidden", "text/html; charset=utf-8", msgPage("PC에서 이 기기의 연결을 막았어요.", "This device was disconnected from the PC."));
        shutdown(s, SD_SEND); closesocket(s); return;
    }
    if (isPage) {
        if (ok) respond(s, 200, "OK", "text/html; charset=utf-8", kRemotePage, setCookie + "Content-Security-Policy: default-src 'self'; img-src 'self' data: https://i.ytimg.com; media-src 'self' data:; style-src 'self' 'unsafe-inline'; script-src 'self' 'unsafe-inline'; connect-src 'self' ws://" + host + "; frame-ancestors 'none'; base-uri 'none'; form-action 'none'\r\n");
        else respond(s, 403, "Forbidden", "text/html; charset=utf-8",
                     msgPage("접속 코드가 맞지 않거나 바뀌었어요. PC의 KaraEnv 왼쪽 '리모컨' 탭에 있는 QR 코드로 다시 접속해 주세요.",
                             "The access code is wrong or has changed. Scan the QR code in the 'Remote' tab of KaraEnv on your PC again."));
    } else if (path == "/ws") {
        std::string up = hd["upgrade"]; for (auto& ch : up) ch = (char)tolower((unsigned char)ch);
        const std::string wk = hd["sec-websocket-key"];
        if (!ok) { respond(s, 403, "Forbidden", "text/plain", "forbidden"); }
        else if (up != "websocket" || wk.empty()) { respond(s, 400, "Bad Request", "text/plain", "websocket only"); }
        else {
            unsigned char d[20];
            if (!sha1(wk + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", d)) { closesocket(s); return; }
            const std::string h = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + base64(d, 20) + "\r\n\r\n";
            LongSlot slot(ip);
            if (!slot.ok) { respond(s, 429, "Too Many Requests", "text/plain", "too many connections"); }
            else if (sendAll(s, h.data(), h.size())) {
                setRecvTimeout(s, 10);
                BOOL nd = TRUE; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&nd, sizeof nd);
                wsLoop(s, ip, ua, dev);
            }
        }
    } else if (path == "/api/state") {
        if (!ok) respond(s, 403, "Forbidden", "text/plain", "forbidden");
        else { gLastWant = nowSec(); touchHttp(ip, ua, dev); std::string j; { std::lock_guard<std::mutex> lk(gMx); j = "{\"s\":" + gSlow + ",\"p\":" + gFast + ",\"r\":" + std::to_string(roleOfLocked(dev)) + "}"; } respond(s, 200, "OK", "application/json; charset=utf-8", j); }
    } else if (path == "/api/cmd" && method == "POST") {
        if (!ok) respond(s, 403, "Forbidden", "text/plain", "forbidden");
        else {
            const size_t want = (size_t)atoi(hd["content-length"].c_str());
            setRecvTimeout(s, 3);
            while (body.size() < want && body.size() < 8192 && nowSec() - t0 < kHeaderSec + 3) { const int r = recv(s, buf, sizeof buf, 0); if (r <= 0) break; body.append(buf, (size_t)r); }
            onCommand(touchHttp(ip, ua, dev), body); respond(s, 200, "OK", "application/json", "{\"ok\":true}");
        }
    } else if (path == "/audio") {   // 이 기기에서 듣기: 지금 트는 곡 파일 (부분 받기 지원, 한 번에 최대 4MB)
        std::function<bool(int, std::string&, std::string&)> f; int role;
        { std::lock_guard<std::mutex> lk(gMx); f = gAudio; role = roleOfLocked(dev); }
        std::string fp, mime;
        FILE* fh = nullptr; long long size = 0;
        if (ok && role >= ROLE_USER && f && f(atoi(queryParam(query, "q").c_str()), fp, mime) && (fh = openU8(fp))) {
#ifdef _WIN32
            _fseeki64(fh, 0, SEEK_END); size = _ftelli64(fh);
#else
            fseeko(fh, 0, SEEK_END); size = (long long)ftello(fh);
#endif
        }
        bool full = false;
        if (ok && role >= ROLE_USER) {   // 듣는 기기는 6대까지 (15초 동안 받지 않으면 빠진 것으로)
            std::lock_guard<std::mutex> lk(gMx); const double t = nowSec();
            for (auto it = gListeners.begin(); it != gListeners.end();) { if (t - it->second > 15) it = gListeners.erase(it); else ++it; }
            if (!gListeners.count(dev) && (int)gListeners.size() >= kMaxListeners) full = true; else gListeners[dev] = t;
        }
        LongSlot slot(ip);
        if (!ok || role < ROLE_USER) { if (fh) fclose(fh); respond(s, 403, "Forbidden", "text/plain", "forbidden"); }
        else if (full || !slot.ok) { if (fh) fclose(fh); respond(s, 503, "Service Unavailable", "text/plain", "too many listeners"); }
        else if (!fh || size <= 0) { if (fh) fclose(fh); respond(s, 404, "Not Found", "text/plain", "no audio"); }
        else {
            long long a0 = 0, a1 = size - 1; bool part = false;
            const std::string rg = hd["range"];
            if (rg.rfind("bytes=", 0) == 0) {
                const std::string r = rg.substr(6); const size_t dash = r.find('-');
                if (dash != std::string::npos) {
                    const std::string x = r.substr(0, dash), y = r.substr(dash + 1);
                    if (x.empty() && !y.empty()) { a0 = std::max(0LL, size - atoll(y.c_str())); }          // 끝에서 n 바이트
                    else { a0 = atoll(x.c_str()); if (!y.empty()) a1 = std::min(size - 1, atoll(y.c_str())); }
                    part = true;
                }
            }
            if (a0 >= size || a0 > a1) {
                fclose(fh);
                char h[256]; snprintf(h, sizeof h, "HTTP/1.1 416 Range Not Satisfiable\r\nContent-Range: bytes */%lld\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", size);
                sendAll(s, h, strlen(h));
            } else {
                const long long kMax = 4LL << 20;   // 한 응답 최대 4MB: 브라우저가 이어서 다음 부분을 요청함 (멈춘 연결이 오래 붙잡지 않게)
                if (a1 - a0 + 1 > kMax) { a1 = a0 + kMax - 1; part = true; }
                const long long n = a1 - a0 + 1;
                char h[640];
                if (part) snprintf(h, sizeof h, "HTTP/1.1 206 Partial Content\r\nContent-Type: %s\r\nContent-Length: %lld\r\nContent-Range: bytes %lld-%lld/%lld\r\nAccept-Ranges: bytes\r\n"
                                                "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n", mime.c_str(), n, a0, a1, size);
                else snprintf(h, sizeof h, "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %lld\r\nAccept-Ranges: bytes\r\n"
                                           "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n", mime.c_str(), n);
#ifdef _WIN32
                DWORD st = 20000;
#else
                timeval st{20, 0};
#endif
                setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&st, sizeof st);   // 브라우저가 받다 멈추면 20초 뒤 끊음
                if (sendAll(s, h, strlen(h)) && method != "HEAD") {
#ifdef _WIN32
                    _fseeki64(fh, a0, SEEK_SET);
#else
                    fseeko(fh, a0, SEEK_SET);
#endif
                    std::vector<char> buf2(64 * 1024); long long left = n;
                    while (left > 0 && !gStop) {
                        const size_t k = fread(buf2.data(), 1, (size_t)std::min<long long>(left, (long long)buf2.size()), fh);
                        if (k == 0 || !sendAll(s, buf2.data(), k)) break;
                        left -= (long long)k;
                    }
                }
                fclose(fh);
            }
        }
    } else if (path == "/art") {   // 사용자가 고른 앨범 커버
        std::string bytes, mime; std::function<bool(int, std::string&, std::string&)> f;
        { std::lock_guard<std::mutex> lk(gMx); f = gArt; }
        if (!ok) respond(s, 403, "Forbidden", "text/plain", "forbidden");
        else if (f && f(atoi(queryParam(query, "q").c_str()), bytes, mime) && !bytes.empty()) {
            char h[512];
            snprintf(h, sizeof h, "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: private, max-age=86400\r\nX-Content-Type-Options: nosniff\r\n"
                                  "Referrer-Policy: no-referrer\r\nConnection: close\r\n\r\n", mime.c_str(), bytes.size());
            sendAll(s, h, strlen(h)); sendAll(s, bytes.data(), bytes.size());
        } else respond(s, 404, "Not Found", "text/plain", "no art");
    } else respond(s, 404, "Not Found", "text/plain", "not found");
    shutdown(s, SD_SEND);
    closesocket(s);
}
void acceptLoop() {
    while (!gStop) {
        fd_set rs; FD_ZERO(&rs); FD_SET(gListen, &rs);
        timeval tv{0, 200000};
        if (select(0, &rs, nullptr, nullptr, &tv) <= 0) continue;
        SOCKET c = accept(gListen, nullptr, nullptr);
        if (c == INVALID_SOCKET) continue;
        if (gLive >= 24) { closesocket(c); continue; }   // 너무 많이 붙으면 받지 않음
        ++gLive;
        std::thread([c] { handle(c); --gLive; }).detach();
    }
}
}  // namespace

bool start(int port, const std::string& key, std::string& err) {
    setKey(key);
    if (gRun) return true;
    WSADATA wd; if (WSAStartup(MAKEWORD(2, 2), &wd) != 0) { err = "WSAStartup"; return false; }
    for (int p = port; p < port + 10; ++p) {
        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) continue;
        BOOL ex = TRUE; setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&ex, sizeof ex);
        sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_ANY); a.sin_port = htons((u_short)p);
        if (bind(s, (sockaddr*)&a, sizeof a) == 0 && listen(s, 16) == 0) { gListen = s; gPort = p; break; }
        closesocket(s);
    }
    if (gListen == INVALID_SOCKET) { err = "port"; WSACleanup(); return false; }
    gStop = false; gRun = true;
    gAccept = std::thread(acceptLoop);
    return true;
}
void stop() {
    if (!gRun) return;
    gStop = true;
    if (gAccept.joinable()) gAccept.join();
    closesocket(gListen); gListen = INVALID_SOCKET;
    for (int i = 0; i < 40 && gLive > 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(25));   // 연결 스레드가 끝나길 잠깐 기다림
    gRun = false; gPort = 0;
    { std::lock_guard<std::mutex> lk(gMx); gCmds.clear(); gCl.clear(); gKick.clear(); gBlocked.clear(); }
    if (gLive == 0) WSACleanup();
}
bool running() { return gRun; }
int port() { return gPort; }
void setKey(const std::string& key) { std::lock_guard<std::mutex> lk(gMx); if (key != gKey) gBlocked.clear(); gKey = key; }
void publish(const std::string& slowJson, const std::string& fastJson) {
    std::lock_guard<std::mutex> lk(gMx);
    if (slowJson != gSlow) { gSlow = slowJson; ++gSlowVer; }
    if (fastJson != gFast) { gFast = fastJson; ++gFastVer; }
}
bool wanted() { return gRun && (gClients > 0 || nowSec() - gLastWant.load() < 3.0); }
std::vector<std::string> takeCommands() { std::lock_guard<std::mutex> lk(gMx); std::vector<std::string> v; v.swap(gCmds); return v; }
int clientCount() {
    std::lock_guard<std::mutex> lk(gMx);
    int n = 0; const double t = wallSec();
    for (auto& [id, c] : gCl) if (c.transport == "WebSocket" || t - c.last < 6) ++n;
    return n;
}
std::vector<Client> clients() {
    std::lock_guard<std::mutex> lk(gMx);
    std::vector<Client> v; const double t = wallSec();
    for (auto it = gCl.begin(); it != gCl.end();) {
        if (it->second.transport == "HTTP" && t - it->second.last > 6) { it = gCl.erase(it); continue; }   // HTTP 기기는 6초 조용하면 떠난 것으로
        v.push_back(it->second); ++it;
    }
    return v;
}
bool roleAllows(int role, const std::string& cmd) {
    if (role >= ROLE_ADMIN) return true;
    std::string c = queryParam(cmd, "c");
    // 게스트: 곡 검색 · 예약 (보컬 분리 고르기 포함)
    static const char* guest[] = {"search", "ysclose", "yadd", "add", "pladd", "plclose"};
    // 일반: + 재생 · 정지 · 이전/다음 곡 · 키 · 템포 · 간주 점프 · 한 소절 이동 · 재생 바 · 바로 재생 · 목록에서 재생
    static const char* user[] = {"play", "stop", "prev", "next", "key", "tempo", "jump", "bar", "yplay", "qplay", "seek"};
    for (const char* x : guest) if (c == x) return true;
    if (role >= ROLE_USER) for (const char* x : user) if (c == x) return true;
    return false;
}
void setRole(int id, int role) {
    std::lock_guard<std::mutex> lk(gMx);
    auto it = gCl.find(id); if (it == gCl.end()) return;
    role = std::clamp(role, (int)ROLE_GUEST, (int)ROLE_ADMIN);
    const std::string dev = it->second.device;
    if (role == ROLE_GUEST) gRoles.erase(dev); else gRoles[dev] = role;
    for (auto& [k, c] : gCl) if (c.device == dev) c.role = role;
}
void setRoles(const std::map<std::string, int>& r) {
    std::lock_guard<std::mutex> lk(gMx);
    gRoles.clear();
    for (auto& [k, v] : r) if (!k.empty() && v > ROLE_GUEST && v <= ROLE_ADMIN) gRoles[k] = v;
    for (auto& [k, c] : gCl) c.role = roleOfLocked(c.device);
}
std::map<std::string, int> roles() { std::lock_guard<std::mutex> lk(gMx); return gRoles; }
std::vector<NewDevice> takeNewDevices() { std::lock_guard<std::mutex> lk(gMx); std::vector<NewDevice> v; v.swap(gNewDev); return v; }
void setAllowedLocal(const std::vector<std::string>& ips, bool all) { std::lock_guard<std::mutex> lk(gMx); gAllowLocal = ips; gAllowAll = all; }
void setAudioProvider(std::function<bool(int, std::string&, std::string&)> f) { std::lock_guard<std::mutex> lk(gMx); gAudio = std::move(f); }
void setArtProvider(std::function<bool(int, std::string&, std::string&)> f) { std::lock_guard<std::mutex> lk(gMx); gArt = std::move(f); }
void block(int id) {
    std::lock_guard<std::mutex> lk(gMx);
    auto it = gCl.find(id); if (it == gCl.end()) return;
    gBlocked.push_back(it->second.ip + "|" + it->second.userAgent);
    gBlocked.push_back(it->second.device);
    if (it->second.transport == "WebSocket") gKick[id] = true; else gCl.erase(it);
}
std::vector<std::string> lanAddresses() {
    std::vector<std::pair<int, std::string>> found;
    ULONG len = 16384; std::vector<unsigned char> buf(len);
    ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER | GAA_FLAG_INCLUDE_GATEWAYS;
    ULONG r = GetAdaptersAddresses(AF_INET, flags, nullptr, (IP_ADAPTER_ADDRESSES*)buf.data(), &len);
    if (r == ERROR_BUFFER_OVERFLOW) { buf.resize(len); r = GetAdaptersAddresses(AF_INET, flags, nullptr, (IP_ADAPTER_ADDRESSES*)buf.data(), &len); }
    if (r != NO_ERROR) return {};
    for (auto* a = (IP_ADAPTER_ADDRESSES*)buf.data(); a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        const int rank = a->FirstGatewayAddress ? 0 : 1;   // 공유기에 붙은 어댑터(와이파이·유선)를 먼저
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            const sockaddr_in* sa = (const sockaddr_in*)u->Address.lpSockaddr;
            if (sa->sin_family != AF_INET) continue;
            const unsigned char* b = (const unsigned char*)&sa->sin_addr;
            if (b[0] == 127 || (b[0] == 169 && b[1] == 254)) continue;
            char ip[32]; snprintf(ip, sizeof ip, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
            found.push_back({rank, ip});
        }
    }
    std::stable_sort(found.begin(), found.end(), [](auto& x, auto& y) { return x.first < y.first; });
    std::vector<std::string> out; for (auto& f : found) out.push_back(f.second);
    return out;
}
std::string newKey() {
    static const char* al = "abcdefghjkmnpqrstuvwxyz23456789";   // l · o · 0 · 1 · i 빼고
    unsigned char r[8] = {};
    BCryptGenRandom(nullptr, r, sizeof r, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    std::string k; for (unsigned char c : r) k += al[c % 31];
    return k;
}
}  // namespace remote
