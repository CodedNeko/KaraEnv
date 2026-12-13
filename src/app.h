// app.h — GUI와 플랫폼 계층이 공유하는 앱 상태 + 동작(act::) 선언
//  GUI(gui.cpp)는 ImGui와 이 파일만 사용 → 리눅스 미리보기로도 같은 화면을 그릴 수 있음
#pragma once
#include "karaoke.h"
#include "lyrics.h"
#include "beat_score.h"
#include "params.h"
#include "voice_engine.h"

#include <deque>
#include <mutex>
#include <string>
#include <vector>

struct QueueItem {
    enum Status { Waiting, Downloading, Ready, Failed };
    int id = 0;
    std::string title, source;   // source: URL 또는 파일 경로(UTF-8)
    bool isUrl = false;
    Status st = Waiting;
    float progress = 0;
    std::string stage, err;      // 진행 단계 설명, 오류
    std::string audioPath, videoPath;  // UTF-8 로컬 경로 (영상: 노래방 모드 배경 '유튜브 영상'일 때만 받음)
    std::string ytId, metaArtist, metaTrack, uploader;  // 가사 검색용 (유튜브 메타데이터)
    std::string userTitle, userArtist;   // 사용자가 고친 곡 정보 (비어 있으면 자동)
    bool videoFetching = false;          // 영상만 따로 받는 중
    bool mv = false;                     // '뮤직 비디오': 켜 두면 이 곡은 기본·노래방 모드 모드 모두 배경에 영상을 틂
    std::string userThumb;               // 사용자가 고른 썸네일 (cache/thumbs 안에 복사한 이미지, UTF-8 경로)
    // 보컬 분리: 받은 원본(audioPath)은 그대로 두고, 보컬을 뺀 반주를 sepPath 에 따로 만듦
    enum SepState { SepNone = 0, SepWaiting, SepRunning, SepDone, SepFailed };
    int sepKind = 0;                     // 1 가운데 소리 빼기(빠름), 2 AI 보컬 분리
    int sepState = SepNone;
    float sepProgress = 0;
    std::string sepPath, sepStage, sepErr;
    bool useOrig = false;                // 분리했어도 원본으로 틀기
    int sepWant = -1;                    // 받은 뒤 보컬 분리 (0 안 함 · 1 빠름 · 2 AI). -1 이면 그때의 설정(sepMode)을 따름 (리모컨에서 곡마다 고름)
    // 실제로 틀 파일: 분리를 마쳤고 원본으로 돌리지 않았으면 반주, 아니면 원본
    const std::string& playPath() const { return (sepState == SepDone && !useOrig && !sepPath.empty()) ? sepPath : audioPath; }
    bool hasUserMeta() const { return !userTitle.empty() || !userArtist.empty(); }
    std::string displayTitle() const {   // 목록·위쪽 막대에 보일 이름
        if (hasUserMeta()) return userArtist.empty() ? userTitle : userTitle.empty() ? userArtist : userArtist + " - " + userTitle;
        return title.empty() ? source : title;
    }
};

struct LyricsHit { std::string track, artist; double duration = 0; bool synced = false, word = false; };

struct RecFile { std::string name, path; double seconds = 0; uint64_t bytes = 0; };

struct App {
    kara::Params p;
    kara::VoiceEngine* voice = nullptr;
    kara::Recorder* rec = nullptr;
    kara::Out2Bridge* out2 = nullptr;

    struct Status {
        std::string inName = "-", outName = "-", out2Name = "-", modeText = "-";
        uint32_t sr = 48000, block = 0;
        double estLatencyMs = 0;
        float cpu = 0;
        bool deviceOk = false, deviceLost = false, out2Ok = false;
        float inPk = 0, outPk = 0, voicePk = 0, compGr = 0, deessGr = 0;
        double out2FillMs = 0; uint32_t out2Underruns = 0;
    } st;

    // 장치 설정
    std::vector<std::string> inDevs, outDevs;
    int selIn = 0, selOut = 0, selOut2 = 0;
    bool wantExclusive = false;   // 켤 때마다 공유 모드로 시작 (설정에서 독점을 고르면 그 실행 동안만)
    bool karaoke = false;         // VOCAL EFFECT: 마이크에 효과를 입혀 내보냄. 켤 때마다 꺼진 채 시작 (꺼져 있으면 마이크를 열지 않고 반주만 재생)

    // 현재 곡
    struct Song {
        bool loaded = false, loading = false, playing = false, starved = false;
        std::string title, loadMsg;
        double lenSec = 0, posSec = 0;   // 원곡 시간 기준
        int mrKey = 0; float tempo = 1.0f;
        float bpm = 0; int keyRoot = 0; bool keyMinor = false; bool analyzed = false;
        float procProgress = 1.0f;       // 키/템포 처리 진행률
        uint64_t thumbTex = 0; int thumbW = 0, thumbH = 0;   // 유튜브 썸네일 (노래방 모드 제목 화면)
        int queueId = -1;
    } song;

    // 노래방 모드 (전체 화면 노래방 화면)
    struct TjUI {
        bool on = false;
        bool liveScore = false;     // 실시간 채점(점수·판정·콤보·음정 레인) 표시 — 기본 꺼짐, S 키
        bool lyricsOn = true;       // 노래방 모드에서 싱크 가사 보이기 (L 키)
        float bigLyrics = 1.5f;     // 채점을 껐을 때 가사 배율 ×1.0(채점 켬과 같음) ~ ×1.5, - / = 키
        double nextAt = 0;          // 곡이 끝난 뒤 점수를 보여 주고 다음 곡으로 넘어갈 시각
        // 배경: 0~7 그려서 만드는 배경 (기본·별빛·레트로 그리드·보케·바다·무대 조명·벚꽃·이퀄라이저) · 8 내 사진 · 9 내 동영상 · 10 유튜브 영상
        int bg = 0;
        std::string bgImage, bgVideo;   // UTF-8 경로 (사진은 backgrounds/ 에 복사해 둔 것, 동영상은 원래 자리)
        float bgDim = 0.35f;            // 사진·영상을 어둡게 (가사가 잘 보이게)
    } tj;
    struct BgTex { uint64_t tex = 0; int w = 0, h = 0; std::string status; } bgImg, bgVid;   // 노래방 모드 배경 사진 · 동영상 프레임

    // 탐색기에서 파일을 끌어 오는 중 (음악·영상 → 예약 목록, 가사 파일 → 싱크 가사)
    struct DropUI {
        bool active = false;
        int nAudio = 0, nLyrics = 0, nImage = 0, nOther = 0;
        float x = 0, y = 0;      // 창 안 좌표 (ImGui 좌표)
    } drop;

    // 곡 정보 창의 썸네일 미리보기
    struct MetaThumb { uint64_t tex = 0; int forId = -1; bool loading = false; } metaThumb;

    // 예약 목록
    std::mutex qmx;
    std::vector<QueueItem> queue;
    bool autoNext = true;

    // 음정 그래프/점수
    std::deque<kara::PitchPoint> pitch;   // 최근 10초
    double pitchNow = 0;                  // 그래프 오른쪽 끝 시간
    kara::BeatScorer scorer;              // 노래방식 박자 채점 (beat_score.h)
    int scoreMode = 1;                    // 채점 모드: 0 상냥함, 1 보통, 2 엄격함
    bool pitchGraphOn = true;
    bool kVideo = false;           // 기본 모드 가사 화면에 유튜브 영상 (Y 키)
    bool kLyrics = true;           // 기본 모드에서 싱크 가사 보이기 (L 키)
    bool songMV = false;           // 지금 곡에 '뮤직 비디오'를 체크했는지 (매 프레임 갱신)
    bool lyricsPanelVisible = false;   // 이번 프레임에 기본 모드 가사 화면을 그렸는지 (영상 풀기 여부)
    float uiScale = 1.0f;                 // 화면 크기 배율 (윈도우 배율에 곱함) 0.9 ~ 2.0, Ctrl + = / - / 0
    int lang = 0;                         // 화면 언어 (i18n.h: 0 한국어, 1 English, 2 日本語, 3 简体中文, 4 繁體中文)
    int theme = 0;                        // 화면 테마: 0 나이트, 1 라이트, 2 시스템 설정 따름             // 기본 화면 노래방 무대의 음정 그래프 표시
    kara::Scale songScale;                // 점수 기준 스케일
    bool scoring = false;
    int finalScore = -1; float finalScoreF = 0, finalTiming = 0, finalPitch = 0, finalLines = 0;   // 끝난 곡: 점수, 박자, 음정(반음 정확도), 부른 줄 비율

    // 가사
    struct LyricsUI {
        std::shared_ptr<const kara::Lyrics> data;
        std::string status = "곡을 재생하면 가사를 찾습니다";
        bool busy = false, approx = false;   // approx: 곡 길이가 달라 싱크가 어긋날 수 있음
        double offset = 0;                   // 가사 시간 = 재생 위치 - offset
        bool showSearch = false, searching = false;
        std::vector<LyricsHit> hits;
        std::string searchMsg;
        // 표시 설정
        int style = 0;                       // 0 TJ 스타일, 1 KY 스타일, 2 모던, 3 JS (노래방 모드의 JS 화면은 일본어 화면일 때만)
        bool rubyOn = true, furiOn = true, introOn = true, customColors = false;
        bool autoOnline = true;   // 곡을 틀 때 온라인(LRCLIB·유튜브 자막)에서 가사를 자동으로 찾기
        float scale = 1.0f;
        uint32_t colors[4] = {0, 0, 0, 0};   // 부를 글자, 부를 테두리, 부른 글자, 부른 테두리 (ImU32)
        // 첫 소절 싱크 안내: 처음 찾은 가사·검색해서 고른 가사는 첫 가사가 시작되는 순간에 맞추도록 이끎
        struct SyncGuide {
            bool active = false;
            bool fromStart = true;           // 첫 소절 전에 시작했는지 (아니면 곡 중간에 가사를 고른 것)
            double firstT = 0;               // 첫 가사 줄 시각 (가사 시간)
            std::string firstText;
            double doneUntil = 0;            // 맞춘 뒤 잠깐 보여 줄 완료 안내
            std::string doneMsg;
        } guide;
    } lyrics;

    // 유튜브 검색 (예약 칸에 제목·가수를 입력했을 때)
    struct YtSearchUI {
        struct Hit { std::string id, title, channel; double dur = 0; long long views = 0; uint64_t tex = 0; bool added = false; };
        bool open = false, busy = false;
        std::string query, msg;
        std::vector<Hit> hits;
        int gen = 0;
    } yts, ytsRemote;   // ytsRemote: 리모컨(웹)에서 한 검색 — 프로그램 검색 창은 띄우지 않음

    // 재생목록 링크: 곡 목록을 불러와 골라서 예약 (처음엔 모두 선택)
    struct PlaylistUI {
        struct Item { std::string id, title, channel; double dur = 0; bool avail = true, sel = true; };
        bool open = false, busy = false;
        std::string listId, title, msg;
        std::vector<Item> items;
        int gen = 0, sep = -1;           // sep: 리모컨에서 고른 보컬 분리 (-1 이면 프로그램 설정)
    } pl, plRemote;   // plRemote: 리모컨(웹)에서 연 재생목록 — 프로그램 창은 띄우지 않음

    // 썸네일 찾기 (곡 정보 창): 0 Apple Music · 1 Deezer · 2 YouTube
    struct ThumbSearchUI {
        struct Hit { std::string title, sub; std::vector<std::string> urls; bool yt = false; uint64_t tex = 0; };
        bool busy = false, picking = false;
        int source = 0, forId = -1, gen = 0, pickIndex = -1;
        std::string msg;
        std::vector<Hit> hits;
    } ts;

    // 녹음
    bool recording = false, autoRecord = false;
    double recSec = 0;
    std::vector<RecFile> recordings;
    std::string lastRecName;

    // 프리셋
    std::vector<std::string> userPresets;
    std::string currentPreset;

    // 유튜브 도구
    bool ytdlpFound = false, denoFound = false, toolsBusy = false;
    std::string toolsMsg;
    bool ffmpegFound = false, ffBusy = false;   // FFmpeg: TJ 동영상 배경용 영상 코덱
    int sepMode = 0;                            // 내려받은 곡 보컬 분리: 0 안 함, 1 가운데 소리 빼기(빠름), 2 AI 보컬 분리(고음질)
    bool sepAiReady = false;                    // AI 보컬 분리에 필요한 파일(ONNX Runtime · 모델)이 있음
    bool sepOrtFound = false, sepModelFound = false, sepBusy = false;   // 설정 > 유튜브 도구 표시용
    std::string sepMsg;
    std::string ffMsg;
    // 리모컨 (같은 Wi-Fi 의 스마트폰·PC 브라우저로 조작)
    bool remoteOn = false;                      // 켜 두면 프로그램을 켤 때 서버도 켬 (기본 꺼짐)
    std::string remoteKey;                      // 접속 코드 (주소의 ?k=)
    std::vector<std::string> remoteUrls;        // 이 PC 로 접속할 주소들
    int remoteClients = 0;                      // 지금 연결된 브라우저 수
    std::string remoteErr;
    struct RemoteDevice {                       // 접속한 기기 (리모컨 페이지에 자세히)
        int id = 0; std::string ip, userAgent, transport, hello;
        double since = 0, last = 0, rttMs = -1; int commands = 0;
        int role = 0;                           // 0 게스트 · 1 일반 · 2 관리자
    };
    std::string remoteRoles;                    // 기기별 권한 저장 ("기기:권한" 을 쉼표로)
    int remoteIdleMin = 30;                     // 아무도 안 쓰면 몇 분 뒤 자동으로 끔 (0 끄지 않음)
    bool remoteNetPublic = false;               // '공용' 네트워크가 있어 그쪽 접속을 막는 중
    std::vector<RemoteDevice> remoteDevices;

    // 프로그램 업데이트 (GitHub 최신 릴리스)
    struct UpdateUI {
        enum State { Idle, Checking, UpToDate, Available, Downloading, Ready, Failed } state = Idle;
        bool autoCheck = true;          // 시작할 때 새 버전 확인
        bool popup = false;             // '새 버전' 창 열기 요청
        std::string latest, notes, page, msg, skipped;   // skipped: '이 버전 건너뛰기'
        double sizeMB = 0;
        bool msgErr = false;            // msg 가 오류 안내인지
        bool justUpdated = false;       // 업데이트 뒤 처음 실행
    } upd;

    // 알림
    std::string toast; double toastUntil = 0;
    void notify(const std::string& m, double sec = 3.5);
};
extern App g;

namespace act {
double now();
// 곡/예약
void addUrl(const std::string& url, const std::string& title = std::string(), int sep = -1, bool fromRemote = false);   // 재생목록 링크면 곡 고르기를 엶
void playlistOpen(const std::string& listId, bool remote, int sep = -1);   // 재생목록 곡 목록 불러오기
int playlistAdd(bool remote);                                            // 고른 곡 예약 (예약한 곡 수)
void playlistClose(bool remote);
void ytSearch(const std::string& query);   // 유튜브 검색 (결과는 g.yts)
void ytSearchClose();
void ytSearchRemote(const std::string& query);   // 리모컨 검색 (결과는 g.ytsRemote, 프로그램 창은 그대로)
void ytSearchRemoteClose();
void addFiles();
void setSongMeta(int queueId, const std::string& title, const std::string& artist, bool refindLyrics);   // 곡 정보(제목·가수) 고치기, 둘 다 비우면 자동으로
void setSongThumb(int queueId, const std::string& imagePath);   // 썸네일 바꾸기 (빈 경로 = 원래대로)
bool pickImageFile(std::string& u8path);
void thumbSearch(int queueId, int source, const std::string& query);   // 음원 사이트·유튜브에서 썸네일 찾기
void thumbPick(int hitIndex);
void thumbSearchClose();
bool pickTjBgImage();    // 노래방 모드 배경 사진 고르기 (backgrounds/ 에 복사, 성공하면 true)
bool pickTjBgVideo();    // 노래방 모드 배경 동영상 고르기 (경로만 기억)
void installFfmpeg();    // FFmpeg(영상 코덱) 받아 설치
void metaThumbLoad(int queueId);    // 곡 정보 창 미리보기 썸네일 불러오기
void metaThumbRelease();
void lyricsRefind(const std::string& track, const std::string& artist, const std::string& title);   // 고친 곡 정보로 가사 다시 찾기
void addFilePaths(const std::vector<std::string>& u8paths);   // 음악·영상 파일들을 예약 목록에 (끌어 놓기)
void playQueue(int id);
void removeQueue(int id);
void moveQueue(int id, int dir);
void setQueueMV(int id, bool on);   // 예약 곡 '뮤직 비디오' 체크
void setQueueOrig(int id, bool orig);   // 보컬을 뺀 곡을 원본으로 / 다시 반주로
void retrySep(int id);                  // 보컬 분리 다시 시도
void togglePlay();
void stopSong();
void nextSong();
void prevSong();   // 이전 곡 (3초 넘게 재생했으면 지금 곡 처음부터)
void seek(double origSec);
void setKeyTempo(int semis, float tempo);
// 장치
void applyDevices();
void setKaraoke(bool on);   // VOCAL EFFECT 켜기/끄기 (오디오 장치를 마이크 포함/제외로 다시 엶)
void applyOut2();
// 녹음
void toggleRecord();
void openRecFolder();
void openRecording(const std::string& path);
void refreshRecordings();
// 프리셋
void savePreset(const std::string& name);
void loadPreset(const std::string& name);
void deletePreset(const std::string& name);
void builtinPreset(int idx);
int builtinPresetCount();
const char* builtinPresetName(int idx);
const char* builtinPresetDesc(int idx);
// 가사
void lyricsSearch(const std::string& q);
void lyricsPick(int hitIndex);
void lyricsOffset(double delta);
void lyricsSetOffset(double v);
void lyricsTap();
void lyricsSyncConfirm();   // 첫 소절 싱크 안내: '맞아요' (이 곡의 싱크 확인됨으로 저장)
void lyricsSyncDismiss();   // 안내 닫기 (이번 재생만, 다음에 다시 안내)
void lyricsSyncReplay();    // 첫 소절 몇 초 전으로 돌아가 다시 듣기
void lyricsAutoAlign();
void lyricsOpenFile();
void lyricsOpenPath(const std::string& u8path);   // 가사 파일을 지금 곡의 싱크 가사로 (끌어 놓기)
// 가사 파일 고르기 (lrc·srt·ass·vtt·txt) → UTF-8 내용과 확장자
bool pickLyricsFile(std::string& content, std::string& ext);
// 텍스트 파일로 저장 (저장 대화상자). bom: UTF-8 BOM 붙이기. 저장한 경로는 savedPath
bool saveTextFile(const std::string& suggestedName, const std::string& ext, const std::string& filterDesc, const std::string& content, bool bom,
                  std::string& savedPath);
void lyricsRetry();
void lyricsApplyEdit(const std::string& lrc);   // 가사 편집 저장 (LRC, 시간은 곡 시간 그대로 · 싱크 0)
// 프로그램 업데이트
void checkUpdate(bool manual);   // 최신 릴리스 확인 (manual: 결과를 알림으로)
void installUpdate();            // 받아서 확인 → 바꾸고 다시 실행
void skipUpdate();               // 이 버전은 알리지 않기
void openReleasePage();
// 기타
void installTools();
void installSepAi();
void remoteEnable(bool on);   // 리모컨 서버 켜기/끄기
void remoteNewKey();          // 접속 코드 새로 (이미 연결된 기기는 끊김)
void remoteBlock(int id);
void remoteSetRole(int id, int role);
void remoteIdleChanged();                 // 자동으로 끄기 설정을 바꿈 (저장 · 시간 다시 셈)   // 그 기기 권한 (0 게스트 · 1 일반 · 2 관리자)
     // 그 기기 연결을 끊고 막기 (코드를 바꾸면 풀림)   // AI 보컬 분리 파일(ONNX Runtime · 모델) 받기
void resetHowl();
void tapTempo();
void setTjMode(bool on);
bool systemLightTheme();       // 윈도우가 라이트 모드인가 (앱 테마)
void themeChanged(bool light); // 테마가 바뀜 → 창 제목줄 색      // 노래방 모드 켜기/끄기 (전체 화면)
void openCacheFolder();
}  // namespace act
