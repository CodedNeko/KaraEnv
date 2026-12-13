// preview.cpp — 리눅스에서 GUI를 그려 스크린샷으로 확인하는 도구 (가짜 데이터)
#include <ctime>
#include <GLFW/glfw3.h>

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <vector>

#include "../src/app.h"
#include "../src/gui.h"
#include "../src/japanese.h"
#include "../src/jp_mecab.h"
#include "../src/furi_suggest.h"
#include "../src/katakana.h"
#include "../src/i18n.h"
#include <fstream>
#include <sstream>
#include "../src/platform.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

App g;
static double gTime = 0;
double act::now() { return gTime; }
void act::addUrl(const std::string&, const std::string&, int, bool) {}
void act::playlistOpen(const std::string& id, bool remote, int) { auto& P = remote ? g.plRemote : g.pl; P.open = true; P.listId = id; }
int act::playlistAdd(bool) { return 0; }
void act::playlistClose(bool remote) { (remote ? g.plRemote : g.pl).open = false; }
void act::ytSearch(const std::string& q) { g.yts.open = true; g.yts.query = q; }
void act::ytSearchClose() { g.yts.open = false; }
void act::ytSearchRemote(const std::string& q) { g.ytsRemote.open = true; g.ytsRemote.query = q; }
void act::ytSearchRemoteClose() { g.ytsRemote.open = false; }
void act::addFiles() {}
void act::setSongThumb(int, const std::string&) {}
bool act::pickImageFile(std::string&) { return false; }
void act::metaThumbLoad(int id) { g.metaThumb.forId = id; }
void act::metaThumbRelease() { g.metaThumb = App::MetaThumb(); }
void act::thumbSearch(int id, int src, const std::string&) { g.ts.forId = id; g.ts.source = src; }
void act::thumbPick(int) {}
void act::thumbSearchClose() {}
bool act::pickTjBgImage() { return false; }
bool act::pickTjBgVideo() { return false; }
void act::installFfmpeg() {}
void act::setSongMeta(int id, const std::string& t, const std::string& a, bool) { std::lock_guard<std::mutex> lk(g.qmx); for (auto& q : g.queue) if (q.id == id) { q.userTitle = t; q.userArtist = a; } }
void act::playQueue(int) {}
void act::removeQueue(int) {}
void act::moveQueue(int, int) {}
void act::setQueueOrig(int id, bool orig) { std::lock_guard<std::mutex> lk(g.qmx); for (auto& q : g.queue) if (q.id == id) q.useOrig = orig; }
void act::retrySep(int) {}
void act::setQueueMV(int id, bool on) { std::lock_guard<std::mutex> lk(g.qmx); for (auto& q : g.queue) if (q.id == id) q.mv = on; }
void act::togglePlay() {}
void act::stopSong() {}
void act::nextSong() {}
void act::prevSong() {}
void act::seek(double) {}
void act::setKeyTempo(int, float) {}
void act::applyDevices() {}
void act::setKaraoke(bool on) { g.karaoke = on; }
void act::applyOut2() {}
void act::toggleRecord() {}
void act::openRecFolder() {}
void act::openRecording(const std::string&) {}
void act::refreshRecordings() {}
void act::installTools() {}
void act::installSepAi() {}
void act::remoteEnable(bool on) { g.remoteOn = on; }
void act::remoteNewKey() {}
void act::remoteBlock(int) {}
void act::remoteIdleChanged() {}
void act::remoteSetRole(int id, int r) { for (auto& d : g.remoteDevices) if (d.id == id) d.role = r; }
void act::checkUpdate(bool) { g.upd.state = App::UpdateUI::UpToDate; g.upd.msg = "최신 버전이에요"; }
void act::installUpdate() {}
void act::skipUpdate() {}
void act::openReleasePage() {}
void act::resetHowl() {}
void act::openCacheFolder() {}
void act::lyricsSearch(const std::string&) {}
void act::lyricsPick(int) {}
void act::lyricsOffset(double) {}
void act::lyricsSetOffset(double) {}
void act::lyricsTap() {}
void act::lyricsSyncConfirm() { g.lyrics.guide.active = false; }
void act::lyricsSyncDismiss() { g.lyrics.guide.active = false; }
void act::lyricsSyncReplay() {}
void act::lyricsAutoAlign() {}
void act::lyricsOpenFile() {}
bool act::pickLyricsFile(std::string&, std::string&) { return false; }
bool act::saveTextFile(const std::string&, const std::string&, const std::string&, const std::string&, bool, std::string&) { return false; }
void act::lyricsRetry() {}
void act::setTjMode(bool on) { g.tj.on = on; }
bool act::systemLightTheme() { return false; }
void act::themeChanged(bool) {}
void act::lyricsApplyEdit(const std::string& lrc) { auto L = std::make_shared<kara::Lyrics>(kara::parseLRC(lrc, g.song.lenSec)); kara::applyRubyOverrides(*L); g.lyrics.data = L; g.lyrics.offset = 0; }
std::filesystem::path plat::dataDir() { return "/tmp/karaprev"; }
std::filesystem::path plat::u8path(const std::string& s) { return std::filesystem::path(s); }
std::string plat::toU8(const std::filesystem::path& p) { return p.string(); }

extern float gTjBigLift;
int main(int argc, char** argv) {
    kara::kata::cmuPath() = "../dic/cmudict.txt";
    const int W = argc > 1 ? atoi(argv[1]) : 1440, H = argc > 2 ? atoi(argv[2]) : 900;
    std::filesystem::create_directories("/tmp/karaprev/presets");
    if (getenv("PREVIEW_LANG")) g.lang = atoi(getenv("PREVIEW_LANG"));   // 화면 언어 미리보기
    glfwInit();
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow* win = glfwCreateWindow(W, H, "KaraEnv preview", nullptr, nullptr);
    glfwMakeContextCurrent(win);
    ImGui::CreateContext();
    ImGui::GetIO().ConfigErrorRecoveryEnableAssert = true;   // 짝이 안 맞는 Push/Pop 등을 바로 잡아냄
    ImGuiIO& io = ImGui::GetIO(); io.IniFilename = nullptr;
    static std::vector<char> fdat[2];
    GuiFonts gf;
    for (int w = 0; w < 2; ++w) {
        std::ifstream fi(w ? "../fonts/NotoSansCJK-Bold.ttc" : "../fonts/NotoSansCJK-Regular.ttc", std::ios::binary);
        fdat[w].assign(std::istreambuf_iterator<char>(fi), std::istreambuf_iterator<char>());
        for (int face = 0; face < 4; ++face) {
            ImFontConfig c; c.FontNo = face; c.FontDataOwnedByAtlas = false;
            gf.face[w][face] = io.Fonts->AddFontFromMemoryTTF(fdat[w].data(), (int)fdat[w].size(), 15.0f, &c);
        }
    }
    ImGui_ImplGlfw_InitForOpenGL(win, true);
    ImGui_ImplOpenGL3_Init("#version 130");
    gf.logo = guiAddLogoFont();
    guiSetup(gf, 1.0f);
    guiSplashTest(-1.0f);   // 시작 화면은 끔 (page 150~151 에서만)

    // ---------- 가짜 상태
    static kara::VoiceEngine ve; ve.prepare(48000, g.p); g.voice = &ve;
    g.st.inName = "마이크 (USB Audio)"; g.st.outName = "헤드폰 (Realtek)"; g.st.modeText = "독점"; g.st.sr = 48000; g.st.block = 144;
    g.st.estLatencyMs = 6.0; g.st.cpu = 0.03f; g.st.deviceOk = true; g.st.inPk = 0.3f; g.st.outPk = 0.5f; g.st.voicePk = 0.4f; g.st.compGr = 4.5f; g.st.deessGr = 2.1f;
    g.inDevs = {"마이크 (USB Audio Device)", "마이크 배열 (Realtek)"}; g.outDevs = {"헤드폰 (Realtek High Definition Audio)", "스피커 (USB)", "CABLE Input (VB-Audio)"};
    g.selOut2 = 2;
    g.song.loaded = true; g.song.playing = true; g.song.title = "샘플 가수 - 밤의 정류장 (노래방 반주 / Karaoke)"; g.song.lenSec = 253; g.song.posSec = 74;
    g.song.bpm = 76; g.song.keyRoot = 2; g.song.keyMinor = false; g.song.analyzed = true; g.song.mrKey = -2; g.song.tempo = 1.0f; g.song.queueId = 2;
    g.songScale.root = 0; g.songScale.type = kara::SCALE_MAJOR;
    g.queue = {
        {1, "Sample Band - City Lights (노래방)", "https://youtu.be/x", true, QueueItem::Ready, 1, "", "", "a", "v"},
        {2, "샘플 가수 - 밤의 정류장 (노래방 반주 / Karaoke)", "https://youtu.be/y", true, QueueItem::Ready, 1, "", "", "a", "v"},
        {3, "새벽 밴드 - 첫눈", "https://youtu.be/z", true, QueueItem::Downloading, 0.42f, "영상 다운로드", "", "", ""},
        {4, "my_song_mr.mp3", "C:/music/my_song_mr.mp3", false, QueueItem::Ready, 1, "", "", "a", ""},
        {5, "https://youtu.be/broken", "https://youtu.be/broken", true, QueueItem::Failed, 0, "", "영상을 찾을 수 없음", "", ""},
    };
    // 음정 기록 (비브라토 있는 멜로디)
    const int mel[] = {64, 64, 65, 67, 67, 65, 64, 62, 60, 60, 62, 64};
    for (int i = 0; i < 2500; ++i) {
        const double t = i * 0.004; const int k = (int)(t / 0.7) % 12; const bool v = std::fmod(t, 0.7) < 0.6;
        const float m = mel[k] + 0.25f * std::sin((float)t * 33) * (float)std::min(1.0, std::fmod(t, 0.7) * 3) + 0.08f * std::sin((float)t * 7);
        g.pitch.push_back({t, v ? m : 0, v ? (float)std::lround(m) : 0, -20});
    }
    g.pitchNow = 2500 * 0.004;
    for (auto& pp : g.pitch) g.scorer.add(nullptr, pp.t, pp.inMidi, pp.inMidi > 0, 0.004);
    g.scoring = true;
    g.recordings = {{"2026-12-05 21-14-03 밤의 정류장 (믹스)", "", 241, 92000000}, {"2026-12-05 21-14-03 밤의 정류장 (보컬)", "", 241, 92000000}, {"2026-12-04 23-02-11 City Lights (믹스)", "", 199, 76000000}};
    g.userPresets = {"내 발라드", "방송용", "친구들이랑"}; g.currentPreset = "노래방";
    g.ytdlpFound = true; g.denoFound = false;
    g.p.howlOn = true; g.p.autotuneOn = true;

    // 영상 텍스처 (노래방 영상 흉내: 어두운 배경 + 가사 줄)
    GLuint tex; glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex);
    { const int TW = 1280, TH = 720; std::vector<unsigned char> img(TW * TH * 4);
      for (int y = 0; y < TH; ++y) for (int x = 0; x < TW; ++x) { unsigned char* p = &img[(y * TW + x) * 4];
        const float gx = (float)x / TW, gy = (float)y / TH;
        p[0] = (unsigned char)(20 + 60 * gx); p[1] = (unsigned char)(30 + 40 * gy); p[2] = (unsigned char)(70 + 80 * (1 - gx)); p[3] = 255;
        }
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, TW, TH, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.data()); }
    // 미리보기용으로 지어낸 가사
    {
        const std::string lrc =
            "[00:58.00]창밖에 내리는 작은 빛들이\n[01:04.50]오늘도 조용히 길을 비추네\n[01:11.00]천천히 걸어가 너에게로\n"
            "[01:17.50]이 노래가 닿을 때까지\n[01:24.00]\n[01:31.00]다시 부르는 우리의 멜로디\n";
        auto L = std::make_shared<kara::Lyrics>(kara::parseLRC(lrc, 253));
        L->source = "LRCLIB 동기 가사";
        g.lyrics.data = L; g.lyrics.status = "LRCLIB 동기 가사 · 샘플 가수 - 밤의 정류장"; g.lyrics.offset = 1.2;
        g.song.posSec = 66.8;
    }
    g.lyrics.hits = {{"Night Stop (밤의 정류장)", "샘플 가수", 253, true, false}, {"밤의 정류장", "샘플 가수", 283, true, true}, {"밤의 정류장 (Inst.)", "샘플 가수", 252, false, false}};
    // 일본어 예시 (직접 만든 문장) — 동봉 MeCab + IPADIC 로 실제 독음 생성
    std::string merr;
    const char* dicDir = getenv("IPADIC_DIR"); if (!dicDir) dicDir = "../dic/ipadic";   // 일본어 사전 폴더 (환경 변수 IPADIC_DIR 로 바꿀 수 있음)
    if (!kara::mecabOpen(dicDir, merr)) printf("MeCab: %s\n", merr.c_str());
    { std::ifstream kin("../dic/kanji_readings.tsv"); std::stringstream kss; kss << kin.rdbuf(); kara::kanjiTableLoadText(kss.str()); }
    auto jpLyrics = [] {
        const std::string lrc = "[01:00.00]私はあなたを好きだって まだ言わない\n[01:06.00]遠い空の向こうで 君の名前を書いていた\n[01:12.00]明日もきっと 会えると信じて\n[01:18.00]この道を 歩いていこう\n";
        auto L = std::make_shared<kara::Lyrics>(kara::parseLRC(lrc, 253));
        kara::buildRuby(*L, [](const std::string& t, std::vector<kara::JpToken>& o) { return kara::mecabAnalyze(t, o); });
        L->trackName = "空の向こう"; L->artistName = "Sample Artist";
        return L;
    };
    const char* names[] = {"karaoke", "vocal", "space", "pitch", "record", "presets", "settings", "karaoke_video", "karaoke_empty", "lyrics_overlay", "lyrics_search", "lyrics_countdown",
                           "jp_tj", "jp_ky", "jp_modern", "jp_tj_overlay", "jp_intro", "jp_video_bg", "settings_lyrics", "tj_card", "tj_play", "tj_play_jp", "tj_novideo_gap", "tj_idle", "tj_final", "lyrics_editor", "lyrics_editor_tj", "jp_nograph", "tj_play_jp_big", "yt_search", "yt_search_busy", "light_karaoke", "light_editor", "light_settings", "light_vocal", "k_sync", "merge_en", "export", "jp_english", "tj_noscore", "big_jp_100", "big_jp_120", "big_jp_135", "big_jp_150", "big_kr_120", "big_kr_135", "big_kr_150", "big_kr_100", "tj_seek_hover", "lift_kr_0", "lift_kr_4", "lift_kr_7", "lift_kr_10", "lift_jp_0", "lift_jp_4", "lift_jp_7", "lift_jp_10", "tj_size_pill", "tj_size_100", "settings_scrolled", "drop_audio", "drop_lyrics", "tj_small_notice", "meta_queue", "meta_popup", "meta_thumbsearch", "settings_video", "tj_videoonly", "ui_125", "settings_screen", "tj_bg1", "tj_bg2", "tj_bg3", "tj_bg_photo", "furi_pick", "tj_bg4", "tj_bg5", "tj_bg6", "tj_bg7", "tj_bar_hidden", "settings_bg_wide", "settings_bg_narrow", "settings_bg_ffneed", "settings_bg_ffok", "tj_bg_vidwait", "jp_en_overlap", "tj_en_overlap", "karaoke_video_on", "karaoke_video_ff", "karaoke_nolyrics", "tj_nolyrics", "jp_en_overlap_modern", "karaoke_mode_off", "karaoke_mode_on", "help", "help_jump", "help_search", "help_125", "guide_before", "guide_after", "guide_midsong", "tj_guide_before", "guide_done", "tj_gap_big", "tj_gap_100", "tj_gap_score", "tj_gap_jp", "tj_fade_a", "tj_fade_b", "tj_fade_c", "intro_fade_a", "intro_fade_b", "pitch_overflow", "tj_quick", "normal_quick", "pron_enter", "queue_mv", "tj_mv", "update_settings", "update_popup", "update_downloading", "light_guide_before", "light_guide_after", "zh_hans_lyrics", "zh_hant_lyrics", "zh_hant_tj", "js_card", "js_play_kr", "js_play_jp", "js_play_en", "js_final", "js_settings", "js_idle", "js_editor_split", "js_noscore_kr", "ko_js_tj", "ko_js_normal", "ko_js_settings", "bg_neon", "bg_fireworks", "bg_rain", "bg_waves", "settings_bg12", "ko_js_card", "sidebar_small", "sidebar_tiny", "sep_queue", "sep_menu", "fit_karaoke", "fit_settings", "splash", "splash_fade"};
    GLuint thumb; glGenTextures(1, &thumb); glBindTexture(GL_TEXTURE_2D, thumb);
    { const int TW = 256; std::vector<unsigned char> img(TW * TW * 4);
      for (int y = 0; y < TW; ++y) for (int x = 0; x < TW; ++x) { unsigned char* p = &img[(y * TW + x) * 4];
        const float dx = x - 150.f, dy = y - 110.f; const bool c = dx * dx + dy * dy < 60 * 60;
        p[0] = c ? 250 : (unsigned char)(230 - y / 4); p[1] = c ? 240 : (unsigned char)(90 + x / 5); p[2] = c ? 120 : (unsigned char)(160 + y / 6); p[3] = 255; }
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, TW, TW, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.data());
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); }
    auto krLyrics = [] {
        const std::string lrc = "[00:12.00]가로등 불빛 아래 너를 기다려\n[00:18.00]오늘 밤은 조금 더 길었으면\n[00:24.00]바람이 불어와 노래가 되고\n[00:30.00]우리는 같은 곳을 바라봐\n[00:50.00]다시 한번 불러 줄래\n";
        auto L = std::make_shared<kara::Lyrics>(kara::parseLRC(lrc, 200));
        L->trackName = "밤의 정류장"; L->artistName = "샘플 가수";
        return L;
    };
    const int endPage = argc > 4 ? atoi(argv[4]) : 152;
    for (int page = argc > 3 ? atoi(argv[3]) : 0; page < endPage; ++page) {
        if (page >= 12) {
            g.lyrics.showSearch = false; g.lyrics.data = jpLyrics(); g.lyrics.offset = 0; g.lyrics.approx = false;
            g.lyrics.status = "LRCLIB 단어 싱크 · 한글 독음";
            g.song.loaded = true; g.song.playing = true; g.song.title = "Sample Artist - 空の向こう (Official Video)"; g.song.lenSec = 253; g.song.analyzed = true; g.song.bpm = 120; g.song.tempo = 1;
            g.song.posSec = 63.0; g.lyrics.style = page == 13 ? 1 : (page == 14 ? 2 : 0);
            if (page == 15) { g.song.posSec = 68.2; }
            if (page == 16) { g.song.posSec = 20.0; }
            if (page == 17 || page == 18) { g.song.posSec = 63.0; }
        }
        if (page == 7) { }
        if (page == 8) { auto keep = g.song; g.song = App::Song(); g.pitch.clear(); g.scoring = false; g.finalScore = 91; g.finalTiming = 0.93f; g.finalPitch = 0.88f; g.finalLines = 0.8f; g.lyrics.data.reset(); g.lyrics.status = "곡을 재생하면 가사를 찾습니다"; (void)keep; }
        if (page == 9) {
            g.song.loaded = true; g.song.playing = true; g.song.title = "샘플 가수 - 밤의 정류장 (Official MV)"; g.song.lenSec = 253; g.song.posSec = 66.8;
            const std::string lrc = "[00:58.00]창밖에 내리는 작은 빛들이\n[01:04.50]오늘도 조용히 길을 비추네\n[01:11.00]천천히 걸어가 너에게로\n";
            g.lyrics.data = std::make_shared<kara::Lyrics>(kara::parseLRC(lrc, 253)); g.lyrics.status = "LRCLIB 동기 가사"; g.lyrics.offset = 1.2;
        }
        if (page == 10) { g.lyrics.showSearch = true; g.lyrics.searchMsg.clear(); }
        if (page == 11) { g.lyrics.showSearch = false; g.song.posSec = 1.2 + 89.4; g.lyrics.status = "유튜브 자막 · 곡 길이가 달라 싱크 조정 필요"; g.lyrics.approx = true;
            const std::string lrc = "[01:11.00]천천히 걸어가 너에게로\n[01:17.50]이 노래가 닿을 때까지\n[01:24.00]\n[01:31.00]다시 부르는 우리의 멜로디\n[01:37.00]마지막 줄도 함께\n";
            g.lyrics.data = std::make_shared<kara::Lyrics>(kara::parseLRC(lrc, 253)); }
        if (page >= 19) {
            g.tj.on = true; g.tj.liveScore = page < 39; g.lyrics.offset = 0; g.finalScore = -1; g.scoring = true; g.recording = page == 20;
            g.song = App::Song(); g.song.loaded = true; g.song.playing = true; g.song.title = "샘플 가수 - 밤의 정류장 (MR / 노래방)"; g.song.lenSec = 200;
            g.song.analyzed = true; g.song.bpm = 92; g.song.keyRoot = 0; g.song.keyMinor = true; g.song.mrKey = 0; g.song.tempo = 1.0f; g.song.queueId = 2;
            g.song.thumbTex = thumb; g.song.thumbW = 256; g.song.thumbH = 256;
            g.lyrics.data = krLyrics();
            if (page == 19) g.song.posSec = 4.0;
            if (page == 20) g.song.posSec = 14.2;
            if (page == 21) { g.lyrics.data = jpLyrics(); g.song.posSec = 63.0; g.song.title = "Sample Artist - 空の向こう"; g.song.keyMinor = false; g.song.mrKey = 2; }
            if (page == 22) { g.song.posSec = 38.0; }
            if (page == 23) { g.song = App::Song(); g.lyrics.data.reset(); std::lock_guard<std::mutex> lk(g.qmx); g.queue.clear(); }
            if (page == 24) { g.song.posSec = 199; }
            if (page == 21) { g.songScale.root = 2; g.songScale.type = kara::SCALE_MAJOR; }
            else { g.songScale.root = 0; g.songScale.type = kara::SCALE_MINOR; }
            // 음정 기록: 조성 음 위주, 가끔 벗어난 음
            g.pitch.clear(); g.scorer.reset();
            const float melC[] = {67, 67, 68, 70, 67.45f, 65, 63, 63.3f, 62, 63, 65, 67};
            const float melD[] = {66, 66, 67, 69, 69.4f, 71, 69, 66, 64, 66.35f, 67, 69};
            const double base = page * 100.0;
            for (int i = 0; i < 2500; ++i) {
                const double t = i * 0.004; const int k = (int)(t / 0.55) % 12; const bool v = std::fmod(t, 0.55) < 0.46;
                const float tgt = page == 21 ? melD[k] : melC[k];
                const float m = tgt + 0.18f * std::sin((float)t * 33) * (float)std::min(1.0, std::fmod(t, 0.55) * 3);
                g.pitch.push_back({base + t, v ? m : 0, v ? m : 0, -20});
                g.scorer.add(g.lyrics.data.get(), g.song.posSec - g.lyrics.offset - 10.0 + t, g.pitch.back().inMidi, g.pitch.back().inMidi > 0, 0.004);
            }
            g.pitchNow = base + 10.0;
            ve.meters.lastMidi.store(page == 21 ? 69.1f : 67.1f);
        }
        if (page >= 25) {
            g.tj.on = page == 26; g.finalScore = -1;
            g.song = App::Song(); g.song.loaded = true; g.song.playing = true; g.song.title = "Sample Artist - 空の向こう"; g.song.lenSec = 253; g.song.posSec = 64.2;
            g.song.analyzed = true; g.song.bpm = 120; g.song.queueId = 7; g.lyrics.data = jpLyrics(); g.lyrics.offset = 0.4;
            guiOpenLyricsEditor();
            if (page == 26) guiEditorTestSplit(true);
        }
        if (page >= 27) guiCloseLyricsEditor();
        if (page == 27) {
            g.tj.on = false; g.pitchGraphOn = false; g.lyrics.data = jpLyrics(); g.lyrics.offset = 0; g.song.posSec = 63.0;
        }
        if (page >= 29) {
            g.tj.on = false; g.yts = App::YtSearchUI(); g.yts.open = true;
            if (page == 29) {
                const char* titles[] = {"샘플 가수 - 밤의 정류장 (노래방 MR / Karaoke)", "밤의 정류장 - 샘플 가수 [가사/Lyrics]", "Sample Artist「空の向こう」Official Music Video",
                                        "밤의 정류장 (Inst.) 반주", "[LIVE] 밤의 정류장 - 샘플 가수 @ 콘서트"};
                const char* chans[] = {"노래방 채널", "Lyrics Lab", "Sample Records", "MR Box", "Live Stage"};
                double durs[] = {214, 216, 223, 212, 260}; long long views[] = {1234567, 98000, 45100000, 5300, 320000000};
                for (int k = 0; k < 5; ++k) { App::YtSearchUI::Hit h; h.id = "abcdefghij" + std::to_string(k); h.title = titles[k]; h.channel = chans[k]; h.dur = durs[k]; h.views = views[k]; h.tex = k == 3 ? 0 : (uint64_t)tex; h.added = k == 1; g.yts.hits.push_back(h); }
            } else { g.yts.busy = true; g.yts.msg = "유튜브에서 찾는 중…"; }
        }
        if (page >= 31) {
            g.yts = App::YtSearchUI(); g.theme = 1; g.tj.on = false; guiCloseLyricsEditor(); g.pitchGraphOn = true;
            g.song = App::Song(); g.song.loaded = true; g.song.playing = true; g.song.title = "Sample Artist - 空の向こう"; g.song.lenSec = 253; g.song.posSec = 63.0;
            g.song.analyzed = true; g.song.bpm = 120; g.song.queueId = 7; g.lyrics.data = jpLyrics(); g.lyrics.offset = 0; g.lyrics.scale = 1.0f;
            if (page == 32) { guiOpenLyricsEditor(); guiEditorTestSplit(true); }
            if (page == 74) { g.theme = 0; g.song.posSec = 63.0; guiOpenLyricsEditor(); }
            if (page == 37) { g.theme = 0; g.lyrics.data = jpLyrics(); g.lyrics.offset = 0.3; guiOpenExport(); }
            if (page == 36) {
                g.theme = 0; g.song.posSec = 10.5;
                auto L = std::make_shared<kara::Lyrics>(kara::parseLRC("[00:10.00]summer rain 響いて\n[00:16.00]君の名前を書いていた\n", 253));
                kara::buildRuby(*L, [](const std::string& t, std::vector<kara::JpToken>& o) { return kara::mecabAnalyze(t, o); });
                g.lyrics.data = L; guiOpenLyricsEditor(); guiEditorTestMerge(); guiEditorTestK(1, 0.3);
            }
            if (page == 38) {
                g.theme = 0; g.song.posSec = 11.2; g.lyrics.offset = 0; guiCloseLyricsEditor(); ImGui::CloseCurrentPopup();
                auto L = std::make_shared<kara::Lyrics>(kara::parseLRC("[00:06.00]Oh 届けたい 僕の想い\n[00:10.00]summer rain 響いて\n[00:14.00]君の名前を書いていた\n[00:18.00]Danceしよう We're ready!\n", 253));
                kara::buildRuby(*L, [](const std::string& t, std::vector<kara::JpToken>& o) { return kara::mecabAnalyze(t, o); });
                g.lyrics.data = L;
            }
            if (page == 35) { g.theme = 0; g.song.posSec = 60.1; guiOpenLyricsEditor(); guiEditorTestK(1, 0.0); guiEditorTestK(17, 0.28); guiEditorTestK(4, 0.3); }
        }
        if (page >= 49 && page < 60) {
            static const float lf[] = {0.0f, 0.04f, 0.07f, 0.10f};
            g.tj.bigLyrics = 1.5f; gTjBigLift = page >= 57 ? 0.10f : lf[(page - 49) % 4];
            guiCloseLyricsEditor(); g.theme = 0; g.tj.on = true; g.tj.liveScore = false; g.lyrics.offset = 0; g.lyrics.scale = 1.0f; g.song.queueId = 9;
            if (page < 53 || page >= 57) { g.lyrics.data = krLyrics(); g.song.posSec = 26.0; } else { g.lyrics.data = jpLyrics(); g.song.posSec = 63.0; }
        }
        if (page >= 57) { gTjBigLift = 0.10f; g.tj.bigLyrics = page == 57 ? 1.25f : 1.0f; }
        if (page == 48) { guiCloseLyricsEditor(); g.theme = 0; g.tj.on = true; g.tj.liveScore = false; g.tj.bigLyrics = 1.35f; g.lyrics.data = krLyrics(); g.song.posSec = 26.0; g.lyrics.offset = 0; }
        if (page >= 40 && page < 48) { gTjBigLift = 0;
            static const float ks[] = {1.0f, 1.2f, 1.35f, 1.5f, 1.2f, 1.35f, 1.5f, 1.0f};
            g.tj.bigLyrics = ks[page - 40]; guiCloseLyricsEditor(); g.theme = 0; g.tj.on = true; g.lyrics.offset = 0; g.lyrics.scale = 1.0f; g.song.queueId = 9;
            if (page < 44) { g.lyrics.data = jpLyrics(); g.song.posSec = 63.0; }
            else { g.lyrics.data = krLyrics(); g.song.posSec = 26.0; }
            }
        if (page == 39) { guiCloseLyricsEditor(); g.theme = 0; g.tj.on = true; g.lyrics.data = jpLyrics(); g.lyrics.offset = 0; g.song.posSec = 63.0; g.lyrics.scale = 1.0f; g.song.queueId = 9; }
        if (page == 28) { gTime += 10; g.pitchGraphOn = true; g.tj.on = true; g.lyrics.data = jpLyrics(); g.lyrics.offset = 0; g.song.posSec = 63.0; g.lyrics.scale = 1.4f; g.song.queueId = 9; }
        if ((page >= 70 && page < 74) || page >= 75) { g.tj.on = true; g.tj.liveScore = false; g.tj.bigLyrics = 1.5f; g.theme = 0; guiCloseLyricsEditor(); g.toast.clear(); g.lyrics.data = krLyrics(); g.song.posSec = 26.0; g.uiScale = 1.0f; guiSetup(gf, 1.0f);
            g.tj.bg = page == 79 ? 5 : page >= 75 ? page - 71 : page - 69; g.st.outPk = 0.45f; g.song.playing = true; if (page == 73) { g.tj.bg = 8; g.bgImg.tex = (uint64_t)tex; g.bgImg.w = 1280; g.bgImg.h = 720; } }
        if (page >= 68 && page < 70) { g.tj.on = false; g.theme = 0; guiCloseLyricsEditor(); g.drop = App::DropUI(); g.toast.clear(); g.lyrics.data = krLyrics(); g.song.posSec = 26.0; g.uiScale = page == 68 ? 1.25f : 1.0f; guiSetup(gf, g.uiScale); }
        guiSetPage(page >= 7 ? 0 : page);
        if (page >= 63 && page < 66) {
            g.drop = App::DropUI(); guiCloseLyricsEditor(); g.theme = 0; g.tj.on = false;
            { std::lock_guard<std::mutex> lk(g.qmx); g.queue.clear();
              QueueItem a; a.id = 7; a.isUrl = true; a.st = QueueItem::Ready; a.title = "【MV】空の向こう / Sample Artist (Official Music Video) 4K"; a.uploader = "Sample Records"; a.userTitle = "空の向こう"; a.userArtist = "Sample Artist"; g.queue.push_back(a);
              QueueItem b; b.id = 8; b.isUrl = true; b.st = QueueItem::Ready; b.title = "[노래방/MR] 밤의 정류장 - 샘플 가수 (반주 Inst.)"; b.uploader = "MR Box"; g.queue.push_back(b);
              QueueItem c; c.id = 9; c.isUrl = false; c.st = QueueItem::Ready; c.title = "track01"; c.source = "C:/Music/track01.mp3"; g.queue.push_back(c); }
            g.song.queueId = 7; g.song.title = "Sample Artist - 空の向こう";
            if (page == 64) guiOpenMetaEditor(8);
            if (page == 65) {
                guiOpenMetaEditor(7); guiMetaTestSearch(); g.metaThumb.tex = (uint64_t)thumb;
                g.ts = App::ThumbSearchUI(); g.ts.forId = 7; g.ts.source = 0;
                const char* tt[] = {"空の向こう", "空の向こう (Acoustic)", "夜明けの歌", "空の向こう - Single", "Blue Days", "Sky Line", "空の向こう (Live)"};
                for (int k = 0; k < 7; ++k) { App::ThumbSearchUI::Hit h; h.title = tt[k]; h.sub = "Apple Music · Sample Artist"; h.tex = k == 5 ? 0 : (uint64_t)(k % 2 ? tex : thumb); g.ts.hits.push_back(h); }
                g.ts.picking = true; g.ts.pickIndex = 2;
            }
            g.toast.clear();
        }
        if (page >= 66 && page < 68) {
            guiCloseLyricsEditor(); g.theme = 0; g.ts = App::ThumbSearchUI(); g.metaThumb = App::MetaThumb(); g.toast.clear();
            g.tj.on = page == 67; g.tj.liveScore = false; g.lyrics.data = krLyrics(); g.song.posSec = 26.0; g.lyrics.offset = 0;
        }
        if (page == 62) {
            g.drop = App::DropUI(); guiCloseLyricsEditor(); g.theme = 0; g.tj.on = true; g.tj.liveScore = false; g.tj.bigLyrics = 1.5f;
            g.lyrics.data = krLyrics(); g.song.posSec = 26.0; g.lyrics.offset = 0; g.notify("간주 중에만 건너뛸 수 있어요", 1.6);
        }
        if (page >= 60 && page < 62) {
            g.tj.on = false; g.theme = 0; guiCloseLyricsEditor(); g.drop = App::DropUI(); g.drop.active = true;
            if (page == 60) g.drop.nAudio = 3; else g.drop.nLyrics = 1;
        }
        if (page == 6 || page == 18 || page == 33 || page == 59 || page == 66 || page == 69 || (page >= 80 && page < 84)) guiSetPage(6);
        if (page >= 80) { g.tj.on = false; g.theme = 0; g.tj.bg = 7; guiSetup(gf, page == 80 ? 0.62f : 1.3f); }
        if (page == 82) { g.tj.bg = 10; g.ffmpegFound = false; g.ffBusy = true; g.ffMsg = "FFmpeg 받는 중… 42% (61 / 145 MB)"; g.bgVid.status = "FFmpeg가 필요해요 (설정 → TJ 모드 배경에서 설치)"; guiSetup(gf, 1.0f); }
        if (page == 83) { g.tj.bg = 9; g.ffmpegFound = true; g.ffBusy = false; g.tj.bgVideo = "C:/Users/me/Videos/여름 바다 드론 영상 4K 최종본.mp4"; g.bgVid.status = "TJ 모드에 들어가면 재생돼요"; guiSetup(gf, 1.0f); }
        if (page == 84) { guiSetup(gf, 1.0f); guiSetPage(0); g.tj.on = true; g.tj.liveScore = false; g.lyrics.data = krLyrics(); g.song.posSec = 26.0; g.lyrics.offset = 0; g.toast.clear(); g.tj.bg = 10; g.bgVid.tex = 0; g.bgVid.status = "이 곡의 영상을 받는 중… 63%"; }
        if (page == 115) {
            g.tj.on = false; guiSetPage(0); g.theme = 0; g.song.posSec = 10.5; g.lyrics.guide = App::LyricsUI::SyncGuide();
            auto L = std::make_shared<kara::Lyrics>(kara::parseLRC("[00:10.00]summer rain 響いて\n[00:16.00]Hold On Tight\n", 253));
            kara::buildRuby(*L, [](const std::string& t, std::vector<kara::JpToken>& o) { return kara::mecabAnalyze(t, o); });
            g.lyrics.data = L; guiOpenLyricsEditor();
        }
        if (page >= 116) {
            guiCloseLyricsEditor(); guiSetPage(0); g.theme = 0; g.tj.on = page == 117; g.kVideo = false; g.lyrics.data = krLyrics(); g.song.posSec = 26.0; g.lyrics.offset = 0;
            { std::lock_guard<std::mutex> lk(g.qmx); for (size_t k = 0; k < g.queue.size(); ++k) g.queue[k].mv = k == 0 || k == 2; if (!g.queue.empty()) g.song.queueId = g.queue[0].id; }
            g.songMV = true; g.bgVid = App::BgTex(); g.bgVid.tex = (uint64_t)tex; g.bgVid.w = 1280; g.bgVid.h = 720; g.tj.bg = 0; g.tj.liveScore = false;
        }
        if (page == 59) { g.tj.on = false; g.theme = 0; }
        if (page >= 118 && page <= 120) {
            guiCloseLyricsEditor(); g.tj.on = false; g.theme = 0; g.songMV = false; g.bgVid = App::BgTex(); g.toast.clear();
            g.upd.state = page == 120 ? App::UpdateUI::Downloading : App::UpdateUI::Available; g.upd.latest = "2.40.0"; g.upd.sizeMB = 31.4;
            g.upd.msg = page == 120 ? "KaraEnv 2.40.0 받는 중… 42% (13 / 31 MB)" : "새 버전 2.40.0이 나왔어요";
            g.upd.notes = "## 바뀐 점\n- 노래방 모드 배경 영상이 더 부드럽게 재생돼요\n- 가사 편집기에서 **단어 나누기**가 빨라졌어요\n- 일본어 독음 몇 가지를 고쳤어요\n\n## 고친 버그\n- 예약 목록 순서가 가끔 바뀌던 문제";
            g.upd.popup = page >= 119;
            guiSetPage(page == 118 ? 6 : 0);
        }
        if (page >= 85 && page < 116) {
            guiSetup(gf, 1.0f); guiSetPage(0); g.theme = 0; g.toast.clear(); g.tj.bg = 0; g.bgVid = App::BgTex();
            g.tj.on = page == 86 || page == 90; g.tj.liveScore = false; g.tj.bigLyrics = 1.5f; g.pitchGraphOn = page != 87;
            g.kVideo = page == 87 || page == 88; g.kLyrics = page != 89; g.tj.lyricsOn = page != 90; g.ffmpegFound = page != 88; g.ffBusy = false; g.ffMsg.clear();
            g.lyrics.style = page == 91 ? 2 : 0; g.lyrics.offset = 0;
            if (page == 87) { g.bgVid.tex = (uint64_t)tex; g.bgVid.w = 1280; g.bgVid.h = 720; }
            auto L = std::make_shared<kara::Lyrics>(kara::parseLRC("[00:08.00]Hold On Tight\n[00:11.00]夜空がまだ隠し持った 名前のない約束\n[00:17.00]Hold On Tight\n[00:20.00]光の中へ\n", 253));
            kara::buildRuby(*L, [](const std::string& t, std::vector<kara::JpToken>& o) { return kara::mecabAnalyze(t, o); });
            g.lyrics.data = L; g.song.posSec = 9.5;
        }
        if (page >= 92 && page < 115) {
            g.tj.on = false; g.kVideo = false; g.kLyrics = true; g.pitchGraphOn = true; g.lyrics.style = 0;
            g.karaoke = page != 92;
            if (page >= 94) guiSetPage(7);
            if (page == 97) { g.uiScale = 1.25f; guiSetup(gf, 1.25f); }
        }
        if (page >= 121) {
            guiSetup(gf, 1.0f); g.uiScale = 1.0f; guiSetPage(0); guiHelpTest(-1, ""); g.upd = App::UpdateUI();
            g.tj.on = false; g.lyrics.offset = 0; g.toast.clear(); g.lyrics.busy = false; g.lyrics.introOn = false;
            auto& Gd = g.lyrics.guide; Gd = App::LyricsUI::SyncGuide();
            if (page <= 122) {
                g.theme = 1;
                auto L = std::make_shared<kara::Lyrics>(kara::parseLRC("[00:21.40]夜空がまだ隠し持った 名前のない約束\n[00:27.00]Hold On Tight\n[00:30.00]光の中へ 走り出す\n", 253));
                kara::buildRuby(*L, [](const std::string& t, std::vector<kara::JpToken>& o) { return kara::mecabAnalyze(t, o); });
                g.lyrics.data = L;
                Gd.active = true; Gd.firstT = 21.4; Gd.firstText = "夜空がまだ隠し持った 名前のない約束"; Gd.fromStart = true;
                g.song.posSec = page == 121 ? 9.2 : 24.0;
            } else {
                g.theme = 0; g.tj.on = page == 125; g.tj.bg = 2; g.tj.liveScore = false; g.tj.bigLyrics = 1.5f;
                const char* lrc = page == 123 ? "[00:10.00]夜晚的风轻轻吹过 我们的约定还在\n[00:16.00]让我们一起唱下去 直到天亮\n[00:22.00]这首歌献给你 听见了吗\n"
                                              : "[00:10.00]夜晚的風輕輕吹過 我們的約定還在\n[00:16.00]讓我們一起唱下去 直到天亮\n[00:22.00]這首歌獻給你 聽見了嗎\n";
                g.lyrics.data = std::make_shared<kara::Lyrics>(kara::parseLRC(lrc, 200));
                g.song.posSec = 17.5;
            }
        }
        if (page >= 98 && page < 115) {
            guiSetup(gf, 1.0f); g.uiScale = 1.0f; guiSetPage(0); guiHelpTest(-1, "");
            g.tj.on = page == 101; g.lyrics.offset = 0; g.toast.clear(); g.lyrics.busy = false;
            auto L = std::make_shared<kara::Lyrics>(kara::parseLRC("[00:21.40]夜空がまだ隠し持った 名前のない約束\n[00:27.00]Hold On Tight\n[00:30.00]光の中へ 走り出す\n[00:36.00]Hold On Tight\n", 253));
            kara::buildRuby(*L, [](const std::string& t, std::vector<kara::JpToken>& o) { return kara::mecabAnalyze(t, o); });
            g.lyrics.data = L;
            auto& Gd = g.lyrics.guide; Gd = App::LyricsUI::SyncGuide();
            Gd.active = page != 102; Gd.firstT = 21.4; Gd.firstText = "夜空がまだ隠し持った 名前のない約束"; Gd.fromStart = page != 100;
            g.song.posSec = (page == 98 || page == 101) ? 9.2 : (page == 99 ? 24.0 : 31.0);
            if (page >= 103) {
                Gd = App::LyricsUI::SyncGuide(); g.tj.on = true; g.tj.bg = 2;
                g.tj.liveScore = page == 105; g.tj.bigLyrics = page == 104 ? 1.0f : 1.5f;
                if (page != 106) { g.lyrics.data = krLyrics(); g.song.posSec = 40.0; }
                else {
                    auto J = std::make_shared<kara::Lyrics>(kara::parseLRC("[00:12.00]夜空がまだ隠し持った 名前のない約束\n[00:18.00]光の中へ 走り出す\n[00:40.00]Hold On Tight\n", 253));
                    kara::buildRuby(*J, [](const std::string& t, std::vector<kara::JpToken>& o) { return kara::mecabAnalyze(t, o); });
                    g.lyrics.data = J; g.song.posSec = 31.0;
                }
            }
            if (page >= 107) {
                Gd = App::LyricsUI::SyncGuide(); g.lyrics.data = krLyrics(); g.tj.liveScore = false; g.tj.bigLyrics = 1.5f; g.tj.bg = 0;
                g.tj.on = page <= 109; g.lyrics.introOn = true; g.pitchGraphOn = true;
                const double ps[] = {8.6, 8.95, 9.6, 9.3, 9.75, 40.0, 1.0, 1.0};
                g.song.posSec = ps[page - 107];
                if (page >= 113) { g.tj.on = page == 113; g.lyrics.offset = -9.0; }   // 첫 가사가 곡 3초에
                if (page == 112) { g.pitchNow = g.pitch.back().t - 0.7; }
            }
            if (page == 102) { Gd.doneUntil = 1e9; Gd.doneMsg = "싱크를 맞췄어요 (+1.2초) · 조금 어긋나면 [ ] 키로 0.1초씩 고칠 수 있어요"; g.song.posSec = 22.0; }
        }
        if (page >= 126) {   // 일본어 화면 + JS 스타일
            g.lang = LANG_JA; i18nSetLang(g.lang); g.lyrics.style = 3; g.lyrics.customColors = false; g.lyrics.rubyOn = true; g.lyrics.furiOn = true;
            guiCloseLyricsEditor(); guiSetPage(0); g.theme = 0; g.toast.clear(); g.lyrics.guide = App::LyricsUI::SyncGuide(); g.drop = App::DropUI();
            g.yts = App::YtSearchUI(); g.songMV = false; g.kVideo = false; g.lyrics.introOn = false; g.lyrics.offset = 0; g.lyrics.scale = 1.0f; g.lyrics.busy = false;
            g.tj.on = page != 131 && page != 133; g.tj.bg = 2; g.tj.liveScore = page >= 127 && page <= 130; g.tj.bigLyrics = 1.0f; g.tj.lyricsOn = true;
            g.finalScore = -1; g.scoring = true; g.recording = false;
            g.song = App::Song(); g.song.loaded = true; g.song.playing = true; g.song.lenSec = 200; g.song.analyzed = true; g.song.bpm = 92; g.song.keyRoot = 0;
            g.song.keyMinor = true; g.song.mrKey = -1; g.song.tempo = 1.0f; g.song.queueId = 30 + page; g.song.thumbTex = thumb; g.song.thumbW = g.song.thumbH = 256;
            g.song.title = "샘플 가수 - 밤의 정류장"; g.lyrics.data = krLyrics(); g.song.posSec = 26.0;
            g.songScale.root = 0; g.songScale.type = kara::SCALE_MINOR;
            if (page == 126) g.song.posSec = 4.0;
            if (page == 128) { g.lyrics.data = jpLyrics(); g.song.posSec = 63.0; g.song.title = "Sample Artist - 空の向こう"; g.song.lenSec = 253; }
            if (page == 129) {
                auto L = std::make_shared<kara::Lyrics>(kara::parseLRC("[00:12.00]Turn up the music tonight\n[00:18.00]Summer love is all I need\n[00:24.00]Sweet dreams under the city lights\n[00:30.00]Hold on, I'm feeling beautiful\n", 200));
                L->trackName = "City Lights"; L->artistName = "Sample Band"; g.lyrics.data = L; g.song.title = "Sample Band - City Lights"; g.song.posSec = 26.0; g.tj.liveScore = false;
            }
            if (page == 130) g.song.posSec = 199;
            if (page == 132) { g.song = App::Song(); g.lyrics.data.reset(); std::lock_guard<std::mutex> lk(g.qmx); g.queue.clear(); }
            if (page == 133) {
                g.tj.on = false;
                auto L = std::make_shared<kara::Lyrics>(kara::parseLRC("[00:12.00]「漢字」の意味を 『教えて』\n[00:18.00]明日も (きっと) 会える\n", 200));
                kara::buildRuby(*L, [](const std::string& t, std::vector<kara::JpToken>& o) { return kara::mecabAnalyze(t, o); });
                g.lyrics.data = L; g.song.posSec = 13.0;
                guiOpenLyricsEditor();
                guiEditorTestSplit(false); guiEditorTestK(0, 0);
                guiEditorTestSplit(true); guiEditorTestK(0, 0);
            }
            if (page == 134) { g.tj.liveScore = false; g.tj.bigLyrics = 1.5f; g.song.posSec = 19.5; }
            if (page == 131) guiSetPage(6);
            // 음정 기록: 샤쿠리 · 비브라토 · 고부시가 섞인 멜로디
            g.pitch.clear(); g.scorer.reset();
            const float mel[] = {63, 65, 67, 67, 68, 67, 65, 63, 62, 63, 65, 67};
            const double base = page * 100.0;
            for (int i = 0; i < 2500; ++i) {
                const double t = i * 0.004; const int k = (int)(t / 1.0) % 12; const double u = std::fmod(t, 1.0); const bool v = u < 0.9;
                float m = mel[k] + (k == 6 ? 0.45f : 0.0f);
                if (k % 3 == 0 && u < 0.15) m -= 1.3f * (float)(1.0 - u / 0.15);
                if (k % 3 == 1 && u > 0.25) m += 0.45f * (float)std::sin(2 * M_PI * 6.0 * u);
                if (k % 3 == 2 && u > 0.35 && u < 0.45) m -= 0.7f * (float)std::sin(M_PI * (u - 0.35) / 0.1);
                m += 0.03f * (float)std::sin(t * 91.0);
                g.pitch.push_back({base + t, v ? m : 0, v ? m : 0, -20});
                g.scorer.add(g.lyrics.data.get(), g.song.posSec - g.lyrics.offset - 10.0 + t, g.pitch.back().inMidi, g.pitch.back().inMidi > 0, 0.004);
            }
            g.pitchNow = base + 10.0;
            ve.meters.lastMidi.store(67.1f);
        }
        if (page >= 135) {   // 한국어 화면 + JS 스타일 (가사 모양만)
            g.lang = LANG_KO; i18nSetLang(g.lang); g.tj.on = page == 135; g.tj.liveScore = true; g.tj.bigLyrics = 1.0f;
            g.lyrics.data = krLyrics(); g.song.posSec = 26.0; g.song.title = "샘플 가수 - 밤의 정류장"; guiCloseLyricsEditor(); guiSetPage(page == 137 ? 6 : 0);
        }
        if (page >= 138) {   // 새 배경 4가지 (한국어 화면, TJ 스타일)
            g.lyrics.style = page == 143 ? 3 : 0; g.tj.on = page != 142; g.tj.liveScore = false; g.tj.bigLyrics = 1.5f;
            g.tj.bg = page <= 141 ? 11 + (page - 138) : 2; g.song.posSec = page == 143 ? 4.0 : 26.0; guiSetPage(page == 142 ? 6 : 0);
            gTime += 3.7 * (page - 137);
        }
        if (page >= 144) { g.tj.on = false; g.lyrics.style = 0; g.uiScale = page == 144 ? 1.5f : 2.0f; guiSetup(gf, g.uiScale); guiSetPage(6); }   // 높은 배율 + 작은 창: 사이드바
        if (page >= 146) {   // 보컬 분리: 예약 목록 상태 + 더보기(⋯) 메뉴
            g.uiScale = 1.0f; guiSetup(gf, 1.0f); guiSetPage(0); g.tj.on = false; g.lyrics.style = 0; g.sepMode = 2; g.sepAiReady = false;
            std::lock_guard<std::mutex> lk(g.qmx);
            for (auto& q : g.queue) {
                if (q.id == 1) { q.sepKind = 2; q.sepState = QueueItem::SepDone; q.sepPath = "x.novocal-ai.wav"; }
                if (q.id == 2) { q.sepKind = 2; q.sepState = QueueItem::SepRunning; q.sepProgress = 0.42f; q.sepStage = "AI 보컬 분리"; }
                if (q.id == 3) { q.st = QueueItem::Ready; q.sepKind = 1; q.sepState = QueueItem::SepFailed; q.sepErr = "좌우 소리가 거의 같은(모노) 음원"; }
                if (q.id == 4) { q.sepKind = 1; q.sepState = QueueItem::SepDone; q.useOrig = true; q.sepPath = "y.wav"; }
            }
        }
        if (page >= 148) {   // 높은 배율 + 작은 창: 배율을 창에 맞춰 줄임 (PREVIEW_SCALE 원하는 배율, PREVIEW_NOFIT=1 이면 줄이지 않음)
            const float want = getenv("PREVIEW_SCALE") ? (float)atof(getenv("PREVIEW_SCALE")) : 1.5f;
            const float sc = getenv("PREVIEW_NOFIT") ? want : guiFitScale(want, (float)W, (float)H);
            g.uiScale = want; guiSetup(gf, sc); guiSetPage(page == 148 ? 0 : 6); g.tj.on = false; g.toast.clear();
            if (getenv("PREVIEW_PL")) {
                auto& P = g.pl; P.open = true; P.busy = getenv("PREVIEW_PL")[0] == '2'; P.title = "back number 명곡 모음 · 노래방 연습용";
                const char* tt[] = {"back number - 高嶺の花子さん (KY 43932) 노래방 カラオケ", "back number - ブルーアンバー 【カンテレ・フジテレビ系月10ドラマ】", "[Private video]", "fripSide - sister's noise (KY 43615)", "いとうかなこ - スカイクラッドの観測者", "임재범 - 낙인 (추노 OST) TJ 노래방", "A2O LITE 'NEON' Official Video", "[Deleted video]", "back number - クリスマスソング", "back number - 水平線"};
                const char* ch[] = {"KY Karaoke", "back number", "", "Utah7979", "KY Karaoke", "TJ Karaoke Official", "A2O WORLD", "", "back number", "back number"};
                const double du[] = {268, 322, 0, 241, 254, 285, 198, 0, 296, 309};
                if (!P.busy) for (int i = 0; i < 10; ++i) { App::PlaylistUI::Item it; it.id = "abcdefghij" + std::to_string(i % 10); it.title = tt[i]; it.channel = ch[i]; it.dur = du[i]; it.avail = tt[i][0] != '['; it.sel = it.avail && i != 5; P.items.push_back(it); }
            }
            if (getenv("PREVIEW_REMOTE_ON")) { g.remoteOn = true; g.remoteKey = "k7m2qx9a"; g.remoteUrls = {"http://192.168.0.12:7878/?k=k7m2qx9a", "http://172.20.10.3:7878/?k=k7m2qx9a"}; g.remoteClients = 2;
                const double nw = (double)time(nullptr);
                App::RemoteDevice d1; d1.id = 1; d1.ip = "192.168.0.23"; d1.transport = "WebSocket"; d1.userAgent = "Mozilla/5.0 (iPhone; CPU iPhone OS 18_2 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.2 Mobile/15E148 Safari/604.1";
                d1.hello = "scr=393x852&dpr=3&lang=ko-KR&tz=Asia%2FSeoul&touch=1&plat=iPhone"; d1.since = nw - 754; d1.last = nw - 3; d1.rttMs = 12.4; d1.commands = 37;
                App::RemoteDevice d2; d2.id = 2; d2.ip = "192.168.0.31"; d2.transport = "WebSocket"; d2.userAgent = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36 Edg/131.0.0.0";
                d2.hello = "scr=1920x1080&dpr=1.25&lang=ko-KR&tz=Asia%2FSeoul&touch=0&plat=Win32"; d2.since = nw - 4000; d2.last = nw - 61; d2.rttMs = 4.1; d2.commands = 5;
                g.remoteDevices = {d1, d2}; }
            if (getenv("PREVIEW_GOTO")) guiSetPage(atoi(getenv("PREVIEW_GOTO")));
            if (page == 148) { g.song = App::Song(); g.pitch.clear(); g.scoring = false; g.lyrics.data.reset(); }
        }
        if (page >= 150) { g.uiScale = 1.0f; guiSetup(gf, 1.0f); guiSetPage(0); guiSplashTest(page == 150 ? 0.4f : 0.98f); }
        if (page == 34) guiSetPage(1);
        if (getenv("PREVIEW_REMOTE_JSON") && page == atoi(getenv("PREVIEW_REMOTE_PAGE") ? getenv("PREVIEW_REMOTE_PAGE") : "0")) { std::string sl, fa; guiRemoteState(sl, fa); FILE* fo = fopen(getenv("PREVIEW_REMOTE_JSON"), "wb"); if (fo) { fprintf(fo, "%s\n%s\n", sl.c_str(), fa.c_str()); fclose(fo); } }
        if (getenv("PREVIEW_UI")) { const float u = (float)atof(getenv("PREVIEW_UI")); g.uiScale = u; guiSetup(gf, guiFitScale(u, (float)W, (float)H)); }   // 배율 바꿔 보기
        for (int f = 0; f < 14; ++f) {  // 레이아웃 안정화를 위해 몇 프레임
            gTime += (page == 24 || page == 130) ? 0.2 : (page == 79 && f == 2 ? 12.0 : (page == 79 && f > 2 ? 0.2 : 0.016));

            if (page == 24 && f == 1) g.finalScore = 93, g.finalScoreF = 93.2f, g.finalTiming = 0.94f, g.finalPitch = 0.9f, g.finalLines = 0.86f;
            if (page == 130 && f == 1) g.finalScore = 90, g.finalScoreF = 90.4f, g.finalTiming = 0.91f, g.finalPitch = 0.9f, g.finalLines = 0.86f;
            if (page == 20) io.AddMousePosEvent(600.0f + f * 3, 500.0f);
            if (page == 48) io.AddMousePosEvent(700.0f, (float)H - 62.0f);
            if (page == 149 && getenv("PREVIEW_WHEEL") && f == 3) { io.AddMousePosEvent(800.0f, 500.0f); io.AddMouseWheelEvent(0, -(float)atof(getenv("PREVIEW_WHEEL"))); }
            if (page == 59 || page == 66) { io.AddMousePosEvent(800.0f, 500.0f); io.AddMouseWheelEvent(0, -8.0f); }
            else if (page >= 80 && page < 84) { io.AddMousePosEvent(800.0f, 500.0f); if (f == 3) io.AddMouseWheelEvent(0, page == 80 ? -1.0f : page >= 82 ? -2.0f : -2.5f); }
            else if (page == 84) io.AddMousePosEvent(700.0f, 300.0f);
            else if (page == 116) io.AddMousePosEvent(1250.0f, 375.0f);
            else if (page == 117) io.AddMousePosEvent(700.0f, 300.0f);
            else if (page == 118) { io.AddMousePosEvent(900.0f, 500.0f); if (f == 2) io.AddMouseWheelEvent(0, -40.0f); }
            else if (page >= 119) io.AddMousePosEvent(1300.0f, 120.0f);
            else if (page == 115) {
                io.AddMousePosEvent(700.0f, 300.0f);
                if (f == 1) { guiEditorTestAllUnits(); guiEditorTestPron(0); }
                if (f == 3) io.AddInputCharactersUTF8("시스터즈");
                if (f == 4) io.AddKeyEvent(ImGuiKey_Enter, true);
                if (f == 5) { io.AddKeyEvent(ImGuiKey_Enter, false); }
                if (f == 7) { guiEditorPronState(); io.AddInputCharactersUTF8("노이즈"); }
                if (f == 8) io.AddKeyEvent(ImGuiKey_Tab, true);
                if (f == 9) io.AddKeyEvent(ImGuiKey_Tab, false);
                if (f == 11) { guiEditorPronState(); io.AddKeyEvent(ImGuiKey_Tab, true); }
                if (f == 12) io.AddKeyEvent(ImGuiKey_Tab, false);
                if (f == 13) guiEditorPronState();
            }
            else if (page >= 94) { io.AddMousePosEvent(900.0f, 500.0f); if (page == 95 && f == 2) guiHelpTest(7, ""); if (page == 96 && f == 2) guiHelpTest(-1, "유튜브"); if (page == 94 && f == 2) guiHelpTest(-1, ""); }
            else if (page >= 85) io.AddMousePosEvent(700.0f + f, page == 90 ? (float)H - 40.0f : 300.0f);
            else if (page >= 49) io.AddMousePosEvent(700.0f + (page == 57 ? f : 0), 300.0f);
            if (page == 63) io.AddMousePosEvent(1250.0f, 365.0f);
            if (page == 147) { io.AddMousePosEvent(1548.0f, 200.0f); if (f == 3) io.AddMouseButtonEvent(0, true); if (f == 4) io.AddMouseButtonEvent(0, false); }
            if (page == 131 || page == 137 || page == 142) { io.AddMousePosEvent(900.0f, 500.0f); if (f == 3) io.AddMouseWheelEvent(0, page == 137 ? -17.0f : page == 142 ? -1.2f : -22.0f); }
            if (page == 74 && f == 6) guiEditorTestFuriPick(1);
            glfwPollEvents();
            ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplGlfw_NewFrame();
            io.DisplaySize = ImVec2((float)W, (float)H);
            ImGui::NewFrame();
            guiDraw();
            ImGui::Render();
            glViewport(0, 0, W, H); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        }
        std::vector<unsigned char> px(W * H * 4);
        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        std::vector<unsigned char> flip(W * H * 4);
        for (int y = 0; y < H; ++y) memcpy(&flip[y * W * 4], &px[(H - 1 - y) * W * 4], W * 4);
        char path[256]; snprintf(path, sizeof path, "/tmp/karaprev/%s%d_%s.png", getenv("PREVIEW_LANG") ? (std::string("L") + getenv("PREVIEW_LANG") + "_").c_str() : "", page, names[page]);
        stbi_write_png(path, W, H, 4, flip.data(), W * 4);
        printf("%s\n", path);
    }
    ImGui_ImplOpenGL3_Shutdown(); ImGui_ImplGlfw_Shutdown(); ImGui::DestroyContext();
    glfwDestroyWindow(win); glfwTerminate();
}
