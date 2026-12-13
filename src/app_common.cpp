// app_common.cpp — 플랫폼 독립 동작: 프리셋, 설정 파일, 탭 템포, 알림
#include "i18n.h"
#include "app.h"
#include "platform.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace fs = std::filesystem;
using namespace kara;

void App::notify(const std::string& m, double sec) { toast = m; toastUntil = act::now() + sec; }

// ------------------------------------------------------------------ key=value 직렬화
static std::string serialize(Params& p, int scopeMask) {
    std::ostringstream o;
    p.forEach([&](const char* k, auto& v, int scope) {
        if (!(scope & scopeMask)) return;
        using T = std::decay_t<decltype(v.load())>;
        if constexpr (std::is_same_v<T, bool>) o << k << '=' << (v.load() ? 1 : 0) << '\n';
        else o << k << '=' << v.load() << '\n';
    });
    return o.str();
}
static void applyKV(Params& p, const std::map<std::string, std::string>& kv, int scopeMask) {
    p.forEach([&](const char* k, auto& v, int scope) {
        if (!(scope & scopeMask)) return;
        auto it = kv.find(k);
        if (it == kv.end()) return;
        using T = std::decay_t<decltype(v.load())>;
        if constexpr (std::is_same_v<T, bool>) v = it->second == "1";
        else if constexpr (std::is_same_v<T, int>) v = std::atoi(it->second.c_str());
        else v = (float)std::atof(it->second.c_str());
    });
}
static std::map<std::string, std::string> readKV(const fs::path& path, std::vector<std::string>* queueLines = nullptr) {
    std::map<std::string, std::string> kv;
    std::ifstream f(path, std::ios::binary);
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "queue" && queueLines) queueLines->push_back(v); else kv[k] = v;
    }
    return kv;
}
static bool writeFile(const fs::path& path, const std::string& s) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << s; return (bool)f;
}

// ------------------------------------------------------------------ 기본 프리셋
namespace {
struct Builtin { const char* name; const char* desc; void (*apply)(Params&); };
void base(Params& p) {  // 공간계/피치를 기본 상태로
    p.keyShift = 0; p.autotuneOn = false; p.harmOn = false; p.modMode = MOD_OFF;
    p.echoOn = true; p.echoSync = false; p.echoMix = 0.2f; p.echoTimeMs = 260; p.echoFeedback = 0.33f; p.echoTone = 0.5f; p.echoPingPong = true;
    p.reverbOn = true; p.reverbType = RV_HALL; p.reverbMix = 0.28f; p.reverbDecay = 1.0f; p.reverbBright = 0.5f; p.reverbPreDelayMs = 20;
    p.compOn = true; p.compThreshDb = -22; p.compRatio = 3; p.compAttackMs = 6; p.compReleaseMs = 140; p.compMakeupDb = 4;
    p.eqOn = true; p.eqLowDb = 0; p.eqMidDb = 0; p.eqHighDb = 1.5f; p.presence = 0.35f; p.deessOn = true;
}
const Builtin kBuiltins[] = {
    {"노래방", "익숙한 노래방 에코와 홀 잔향", [](Params& p) { base(p); p.echoMix = 0.25f; }},
    {"콘서트홀", "넓은 공연장, 에코는 살짝", [](Params& p) { base(p); p.echoMix = 0.08f; p.echoTimeMs = 320; p.reverbMix = 0.38f; p.reverbDecay = 1.4f; p.reverbPreDelayMs = 35; }},
    {"스튜디오", "또렷하고 가까운 녹음실 보컬", [](Params& p) { base(p); p.echoOn = false; p.reverbType = RV_PLATE; p.reverbMix = 0.16f; p.reverbDecay = 0.8f; p.compThreshDb = -24; p.compRatio = 4; p.presence = 0.55f; }},
    {"발라드", "박자에 맞춘 에코 + 긴 잔향", [](Params& p) { base(p); p.echoSync = true; p.echoDiv = 1; p.echoMix = 0.18f; p.echoFeedback = 0.3f; p.reverbDecay = 1.6f; p.reverbMix = 0.32f; }},
    {"동굴", "길게 울리는 메아리", [](Params& p) { base(p); p.echoMix = 0.42f; p.echoTimeMs = 420; p.echoFeedback = 0.55f; p.echoTone = 0.35f; p.reverbType = RV_CATHEDRAL; p.reverbMix = 0.45f; }},
    {"라디오 DJ", "단단하게 눌린 방송 목소리", [](Params& p) { base(p); p.echoOn = false; p.reverbType = RV_ROOM; p.reverbMix = 0.08f; p.compThreshDb = -28; p.compRatio = 6; p.compMakeupDb = 7; p.eqLowDb = 3; p.presence = 0.6f; }},
    {"더블 보컬", "두 명이 겹쳐 부른 듯 두껍게", [](Params& p) { base(p); p.modMode = MOD_DOUBLER; p.modMix = 0.45f; p.reverbType = RV_PLATE; p.reverbMix = 0.2f; p.echoMix = 0.1f; }},
    {"오토튠", "곡 조성에 딱 붙는 로봇 효과", [](Params& p) { base(p); p.autotuneOn = true; p.atSpeed = 0.0f; p.atAmount = 1.0f; p.scaleAuto = true; p.reverbType = RV_PLATE; p.reverbMix = 0.2f; p.echoSync = true; p.echoDiv = 4; p.echoMix = 0.15f; }},
    {"하모니", "3도·5도 화음이 자동으로", [](Params& p) { base(p); p.harmOn = true; p.harm1On = true; p.harm1Interval = 0; p.harm1Db = -6; p.harm2On = true; p.harm2Interval = 1; p.harm2Db = -9; p.reverbMix = 0.3f; }},
    {"원음", "공간 효과 없이 내 목소리만", [](Params& p) { base(p); p.echoOn = false; p.reverbOn = false; }},
};
}  // namespace

int act::builtinPresetCount() { return (int)(sizeof kBuiltins / sizeof kBuiltins[0]); }
const char* act::builtinPresetName(int i) { return kBuiltins[std::clamp(i, 0, builtinPresetCount() - 1)].name; }
const char* act::builtinPresetDesc(int i) { return kBuiltins[std::clamp(i, 0, builtinPresetCount() - 1)].desc; }
void act::builtinPreset(int i) {
    if (i < 0 || i >= builtinPresetCount()) return;
    kBuiltins[i].apply(g.p);
    g.currentPreset = kBuiltins[i].name;
    g.notify(std::string(T("프리셋: ")) + T(kBuiltins[i].name));
}

// ------------------------------------------------------------------ 사용자 프리셋 (presets/이름.ini)
static fs::path presetDir() { fs::path d = plat::dataDir() / "presets"; std::error_code ec; fs::create_directories(d, ec); return d; }
static fs::path presetPath(const std::string& name) { return presetDir() / plat::u8path(name + ".ini"); }
static bool validName(const std::string& n) {
    if (n.empty() || n.size() > 60) return false;
    for (char c : n) if (strchr("\\/:*?\"<>|", c)) return false;
    return true;
}
void refreshPresetList() {
    g.userPresets.clear();
    std::error_code ec;
    for (auto& e : fs::directory_iterator(presetDir(), ec))
        if (e.path().extension() == ".ini") g.userPresets.push_back(plat::toU8(e.path().stem()));
    std::sort(g.userPresets.begin(), g.userPresets.end());
}
void act::savePreset(const std::string& name) {
    if (!validName(name)) { g.notify(T("프리셋 이름에 \\ / : * ? \" < > | 는 쓸 수 없어요")); return; }
    if (writeFile(presetPath(name), serialize(g.p, 1))) { g.currentPreset = name; g.notify(T("저장됨: ") + name); }
    else g.notify(T("프리셋을 저장하지 못했어요"));
    refreshPresetList();
}
void act::loadPreset(const std::string& name) {
    auto kv = readKV(presetPath(name));
    if (kv.empty()) { g.notify(T("프리셋을 읽지 못했어요")); return; }
    applyKV(g.p, kv, 1);
    g.currentPreset = name; g.notify(T("불러옴: ") + name);
}
void act::deletePreset(const std::string& name) {
    std::error_code ec; fs::remove(presetPath(name), ec);
    if (g.currentPreset == name) g.currentPreset.clear();
    refreshPresetList(); g.notify(T("삭제됨: ") + name);
}

// ------------------------------------------------------------------ 앱 설정 (KaraEnv.ini)
DeviceChoice loadSettings() {
    DeviceChoice d;
    std::vector<std::string> ql;
    auto kv = readKV(plat::dataDir() / "KaraEnv.ini", &ql);
    if (kv.empty()) return d;
    applyKV(g.p, kv, 3);
    d.in = kv["inDevice"]; d.out = kv["outDevice"]; d.out2 = kv["out2Device"];
    g.wantExclusive = false;   // 켤 때마다 공유 모드 · VOCAL EFFECT 꺼짐 (저장하지 않음)
    g.karaoke = false;
    g.autoNext = kv.count("autoNext") ? kv["autoNext"] == "1" : true;
    g.autoRecord = kv["autoRecord"] == "1";
    if (kv.count("vocalSep")) g.sepMode = std::clamp(std::atoi(kv["vocalSep"].c_str()), 0, 2);
    if (kv.count("remoteOn")) g.remoteOn = kv["remoteOn"] == "1";
    if (kv.count("remoteRoles")) g.remoteRoles = kv["remoteRoles"];
    if (kv.count("remoteIdle")) { const int m = atoi(kv["remoteIdle"].c_str()); g.remoteIdleMin = (m == 0 || m == 15 || m == 30 || m == 60) ? m : 30; }
    if (kv.count("remoteKey")) { g.remoteKey = kv["remoteKey"]; for (char ch : g.remoteKey) if (!isalnum((unsigned char)ch)) { g.remoteKey.clear(); break; } }
    if (kv.count("scoreMode")) g.scoreMode = std::clamp(std::atoi(kv["scoreMode"].c_str()), 0, 2);
    if (kv.count("lyricsStyle")) g.lyrics.style = std::clamp(std::atoi(kv["lyricsStyle"].c_str()), 0, 3);
    if (kv.count("lyricsRuby")) g.lyrics.rubyOn = kv["lyricsRuby"] == "1";
    if (kv.count("lyricsFuri")) g.lyrics.furiOn = kv["lyricsFuri"] == "1";
    if (kv.count("pitchGraph")) g.pitchGraphOn = kv["pitchGraph"] == "1";
    if (kv.count("tjLiveScore")) g.tj.liveScore = kv["tjLiveScore"] == "1";
    if (kv.count("tjLyrics")) g.tj.lyricsOn = kv["tjLyrics"] == "1";
    if (kv.count("kVideo")) g.kVideo = kv["kVideo"] == "1";
    if (kv.count("kLyrics")) g.kLyrics = kv["kLyrics"] == "1";
    if (kv.count("tjBg2")) g.tj.bg = std::clamp(std::atoi(kv["tjBg2"].c_str()), 0, 15);
    else if (kv.count("tjBg")) { const int o = std::atoi(kv["tjBg"].c_str()); g.tj.bg = o == 4 ? 8 : (o >= 0 && o <= 3 ? o : 0); }   // 2.25: 4 사진, 5·6 동영상(없앰)
    if (kv.count("tjBgImage")) g.tj.bgImage = kv["tjBgImage"];
    if (kv.count("tjBgVideo")) g.tj.bgVideo = kv["tjBgVideo"];
    if (kv.count("tjBgDim")) g.tj.bgDim = std::clamp((float)std::atof(kv["tjBgDim"].c_str()), 0.0f, 0.85f);
    if (kv.count("tjLyricsBig")) g.tj.bigLyrics = std::clamp((float)std::atof(kv["tjLyricsBig"].c_str()), 1.0f, 1.5f);
    if (kv.count("uiScale")) g.uiScale = std::clamp((float)std::atof(kv["uiScale"].c_str()), 0.8f, 2.0f);
    if (kv.count("lang")) { g.lang = langFromCode(kv["lang"]); i18nSetLang(g.lang); }
    if (kv.count("theme")) g.theme = std::clamp(std::atoi(kv["theme"].c_str()), 0, 2);
    if (kv.count("lyricsIntro")) g.lyrics.introOn = kv["lyricsIntro"] == "1";
    if (kv.count("lyricsAutoOnline")) g.lyrics.autoOnline = kv["lyricsAutoOnline"] == "1";
    if (kv.count("updateCheck")) g.upd.autoCheck = kv["updateCheck"] == "1";
    if (kv.count("updateSkip")) g.upd.skipped = kv["updateSkip"];
    if (kv.count("lyricsScale")) g.lyrics.scale = std::clamp((float)std::atof(kv["lyricsScale"].c_str()), 0.6f, 1.6f);
    g.lyrics.customColors = kv["lyricsCustom"] == "1";
    if (kv.count("lyricsColors")) sscanf(kv["lyricsColors"].c_str(), "%x,%x,%x,%x", &g.lyrics.colors[0], &g.lyrics.colors[1], &g.lyrics.colors[2], &g.lyrics.colors[3]);
    g.currentPreset = kv["preset"];
    int nextId = 1;
    for (auto& l : ql) {  // 예약 목록 복원: isUrl \t title \t source \t audio \t video
        std::vector<std::string> f; std::stringstream ss(l); std::string x;
        while (std::getline(ss, x, '\t')) f.push_back(x);
        if (f.size() < 5) continue;
        QueueItem it; it.id = nextId++; it.isUrl = f[0] == "1"; it.title = f[1]; it.source = f[2]; it.audioPath = f[3]; it.videoPath = f[4];
        if (f.size() >= 9) { it.ytId = f[5]; it.metaArtist = f[6]; it.metaTrack = f[7]; it.uploader = f[8]; }
        if (f.size() >= 11) { it.userTitle = f[9]; it.userArtist = f[10]; }
        if (f.size() >= 12) it.userThumb = f[11];
        if (f.size() >= 13) it.mv = f[12] == "1";
        if (f.size() >= 16) { it.sepPath = f[13]; it.sepKind = std::atoi(f[14].c_str()); it.useOrig = f[15] == "1"; }
        std::error_code ec;
        if (!it.videoPath.empty() && !fs::exists(plat::u8path(it.videoPath), ec)) it.videoPath.clear();
        it.st = (!it.audioPath.empty() && fs::exists(plat::u8path(it.audioPath), ec)) ? QueueItem::Ready : QueueItem::Waiting;
        if (!it.isUrl && it.st != QueueItem::Ready) { it.audioPath = it.source; it.st = QueueItem::Ready; }
        // 보컬 분리: 만든 반주가 있으면 끝난 것, 하다가 껐으면 다시 (원본을 받아 둔 곡만)
        if (it.sepKind > 0) {
            if (!it.sepPath.empty() && fs::exists(plat::u8path(it.sepPath), ec)) it.sepState = QueueItem::SepDone;
            else { it.sepPath.clear(); it.sepState = it.st == QueueItem::Ready ? QueueItem::SepWaiting : QueueItem::SepNone; }
        }
        g.queue.push_back(it);
    }
    return d;
}
void saveSettings() {
    std::string s = serialize(g.p, 3);
    auto dev = [&](const std::vector<std::string>& v, int i) { return (i >= 0 && i < (int)v.size()) ? v[i] : std::string(); };
    s += "inDevice=" + dev(g.inDevs, g.selIn) + "\n";
    s += "outDevice=" + dev(g.outDevs, g.selOut) + "\n";
    s += "out2Device=" + dev(g.outDevs, g.selOut2) + "\n";
    s += std::string("exclusive=") + (g.wantExclusive ? "1" : "0") + "\n";
    s += std::string("autoNext=") + (g.autoNext ? "1" : "0") + "\n";
    s += std::string("autoRecord=") + (g.autoRecord ? "1" : "0") + "\n";
    s += "scoreMode=" + std::to_string(g.scoreMode) + "\n";
    s += "vocalSep=" + std::to_string(g.sepMode) + "\n";
    s += std::string("remoteOn=") + (g.remoteOn ? "1" : "0") + "\nremoteKey=" + g.remoteKey + "\nremoteRoles=" + g.remoteRoles + "\nremoteIdle=" + std::to_string(g.remoteIdleMin) + "\n";
    s += "lyricsStyle=" + std::to_string(g.lyrics.style) + "\nlyricsRuby=" + (g.lyrics.rubyOn ? "1" : "0") + "\nlyricsFuri=" + (g.lyrics.furiOn ? "1" : "0") + "\npitchGraph=" + (g.pitchGraphOn ? "1" : "0") + "\ntjLiveScore=" + (g.tj.liveScore ? "1" : "0") + "\ntjLyrics=" + (g.tj.lyricsOn ? "1" : "0") + "\nkVideo=" + (g.kVideo ? "1" : "0") + "\nkLyrics=" + (g.kLyrics ? "1" : "0") + "\ntjLyricsBig=" + std::to_string(g.tj.bigLyrics) + "\ntjBg2=" + std::to_string(g.tj.bg) + "\ntjBgImage=" + g.tj.bgImage + "\ntjBgVideo=" + g.tj.bgVideo + "\ntjBgDim=" + std::to_string(g.tj.bgDim) + "\nuiScale=" + std::to_string(g.uiScale) + "\ntheme=" + std::to_string(g.theme) + "\nlang=" + langCode(g.lang) + "\nlyricsIntro=" + (g.lyrics.introOn ? "1" : "0") + "\nlyricsAutoOnline=" + (g.lyrics.autoOnline ? "1" : "0") + "\nupdateCheck=" + (g.upd.autoCheck ? "1" : "0") + "\nupdateSkip=" + g.upd.skipped +
         "\nlyricsScale=" + std::to_string(g.lyrics.scale) + "\nlyricsCustom=" + (g.lyrics.customColors ? "1" : "0") + "\n";
    { char b[80]; snprintf(b, sizeof b, "lyricsColors=%08x,%08x,%08x,%08x\n", g.lyrics.colors[0], g.lyrics.colors[1], g.lyrics.colors[2], g.lyrics.colors[3]); s += b; }
    s += "preset=" + g.currentPreset + "\n";
    {
        std::lock_guard<std::mutex> lk(g.qmx);
        for (auto& q : g.queue) {
            auto clean = [](std::string v) { for (char& c : v) if (c == '\t' || c == '\n' || c == '\r') c = ' '; return v; };
            s += "queue=" + std::string(q.isUrl ? "1" : "0") + "\t" + clean(q.title) + "\t" + clean(q.source) + "\t" +
                 clean(q.st == QueueItem::Ready ? q.audioPath : "") + "\t" + clean(q.st == QueueItem::Ready ? q.videoPath : "") + "\t" +
                 clean(q.ytId) + "\t" + clean(q.metaArtist) + "\t" + clean(q.metaTrack) + "\t" + clean(q.uploader) + "\t" +
                 clean(q.userTitle) + "\t" + clean(q.userArtist) + "\t" + clean(q.userThumb) + "\t" + (q.mv ? "1" : "0") + "\t" +
                 clean(q.sepState == QueueItem::SepDone ? q.sepPath : "") + "\t" + std::to_string(q.sepState == QueueItem::SepFailed ? 0 : q.sepKind) + "\t" + (q.useOrig ? "1" : "0") + "\n";
        }
    }
    writeFile(plat::dataDir() / "KaraEnv.ini", s);
}

// ------------------------------------------------------------------ 탭 템포
void act::tapTempo() {
    static std::vector<double> taps;
    const double t = act::now();
    if (!taps.empty() && t - taps.back() > 2.0) taps.clear();
    taps.push_back(t);
    if (taps.size() > 6) taps.erase(taps.begin());
    if (taps.size() >= 2) {
        const double avg = (taps.back() - taps.front()) / (taps.size() - 1);
        g.p.echoBpm = (float)std::clamp(60.0 / avg, 40.0, 240.0);
        g.p.echoSync = true;
    }
}
