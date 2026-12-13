// remote_server.h — 스마트폰·다른 PC 브라우저 리모컨 (같은 Wi-Fi). 작은 HTTP + WebSocket 서버
//  - GET /?k=<접속 코드>   리모컨 웹 페이지 (반응형: 휴대폰 · PC 브라우저)
//  - GET /ws?k=<코드>      WebSocket: 서버 → 상태 JSON, 브라우저 → 명령 (c=play&id=3 꼴)
//  - GET /api/state, POST /api/cmd   WebSocket 이 막힌 환경을 위한 예비 길
//  - GET /art?k=<코드>&q=<곡 번호>   사용자가 고른 앨범 커버 (예약 목록의 곡)
//  - GET /audio?k=<코드>&d=<기기>&q=<곡 번호>   지금 트는 곡 파일 (이 기기에서 듣기, 일반 권한 이상)
//  접속 코드가 맞아야만 페이지·상태·명령이 열림. 명령은 UI 스레드가 takeCommands() 로 꺼내 실행
//  처음엔 주소의 접속 코드(?k=)로 들어오면 세션 쿠키(코드로 서명) · 기기 번호 쿠키(PC 가 발급, HttpOnly)를 주고, 그 뒤로는 쿠키로 확인
//  권한: 기기마다 (기기 번호 쿠키, 없으면 주소 + 브라우저) — 처음엔 게스트. 서버가 권한 밖 명령을 버림
//  보안: Host·Origin 검사, 코드 8번 틀리면 10분 막음, 주소마다 오래 붙는 연결 6개, 머리 5초 제한, 듣는 기기 6대
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace remote {
bool start(int port, const std::string& key, std::string& err);   // 이미 켜져 있으면 코드만 바꿈
void stop();
bool running();
int port();                                   // 실제로 연 포트 (쓰는 중이면 다음 번호)
void setKey(const std::string& key);
void publish(const std::string& slowJson, const std::string& fastJson);   // UI 스레드: 느린 상태(목록·설정) · 빠른 상태(재생 위치·가사)
bool wanted();                                // 접속한 브라우저가 있어 상태를 만들 필요가 있는가
std::vector<std::string> takeCommands();      // UI 스레드: 받은 명령 꺼내기
int clientCount();
std::vector<std::string> lanAddresses();      // 이 PC 의 IPv4 (게이트웨이가 있는 어댑터 먼저)
std::string newKey();                         // 새 접속 코드 (헷갈리는 글자 뺀 8자)
// 접속한 기기 (WebSocket 연결, 또는 최근 몇 초 안에 HTTP 로 상태를 가져간 기기)
struct Client {
    int id = 0;
    std::string ip, userAgent, transport;   // transport: "WebSocket" · "HTTP"
    double since = 0, last = 0;             // 연결 시각 · 마지막 활동 (time(nullptr) 기준 초)
    int commands = 0;                       // 보낸 명령 수
    double rttMs = -1;                      // 왕복 지연 (WebSocket 핑, 모르면 -1)
    std::string hello;                      // 브라우저가 알려 준 정보 (scr=390x844&dpr=3&lang=…&tz=…&touch=1&plat=…)
    std::string device;                     // 권한을 기억하는 열쇠 ("d:<기기 번호>" 또는 "a:<주소>|<브라우저>")
    int role = 0;                           // ROLE_GUEST · ROLE_USER · ROLE_ADMIN
};
enum { ROLE_GUEST = 0, ROLE_USER = 1, ROLE_ADMIN = 2 };
bool roleAllows(int role, const std::string& cmd);   // 그 권한으로 할 수 있는 명령인가 (c=… 꼴)
void setRole(int id, int role);                       // 그 기기(같은 기기의 다른 탭 포함)에 권한 주기
void setRoles(const std::map<std::string, int>& r);   // 저장해 둔 권한 (프로그램을 켤 때)
std::map<std::string, int> roles();                   // 저장할 권한 (게스트가 아닌 것만)
// 앨범 커버: 곡 번호 → 이미지 바이트 · MIME (서버 스레드에서 부름)
// 이 기기에서 듣기: 곡 번호 → 지금 PC 가 트는 파일(UTF-8 경로) · MIME. /audio 는 일반 이상만, Range(부분 받기) 지원
// 처음 보는 기기가 붙으면 쌓아 둠 (PC 에 알림). 권한을 준 적 있는 기기는 빼고
struct NewDevice { std::string ip, userAgent; };
std::vector<NewDevice> takeNewDevices();
// 받을 이 PC 주소 (공용 네트워크 어댑터를 빼려고). all 이면 모두 받음 (네트워크 종류를 모를 때)
std::vector<std::string> privateAddresses(bool& known, bool& anyPublic);   // remote_net.cpp: 개인·도메인 네트워크의 이 PC 주소 (UI 스레드, COM)
void setAllowedLocal(const std::vector<std::string>& ips, bool all);
void setAudioProvider(std::function<bool(int queueId, std::string& pathU8, std::string& mime)> f);
void setArtProvider(std::function<bool(int queueId, std::string& bytes, std::string& mime)> f);
std::vector<Client> clients();
void block(int id);                           // 그 기기(주소 + 브라우저)를 끊고, 접속 코드를 바꾸거나 서버를 다시 켤 때까지 막음
}
