// gui_tj.inl — 노래방 모드: 실제 노래방 반주기처럼 전체 화면으로 바뀌는 화면 (gui.cpp 안에서 include)
//  · 곡 시작: 제목 카드 (썸네일, 제목, 가수, 현재음정/원음정, 템포, 반주 출처)
//  · 노래 중: 위쪽 현재곡 막대, 실시간 점수 + 판정(PERFECT~BAD) + 콤보, 음정 막대 레인, 아래쪽 반주기식 2줄 가사
//  · 곡 끝: 점수 화면 (다음 곡은 점수를 보여 준 뒤 시작)
//  · Esc/F11 나가기, ↑↓ 키 변경, E 가사 편집, 맨 아래 고정 조작 막대(재생·키·템포·녹화·가사 편집·나가기)

namespace tjm {

// ---------------------------------------------------------------- 실시간 판정
struct Note { double t0, t1; float midi; int grade; };
static const char* kGrade[5] = {"PERFECT", "GREAT", "GOOD", "NORMAL", "BAD"};
static ImU32 gradeCol(int gr, int a = 255) {
    switch (gr) {
        case 0: return IM_COL32(40, 210, 255, a);
        case 1: return IM_COL32(60, 228, 170, a);
        case 2: return IM_COL32(130, 215, 70, a);
        case 3: return IM_COL32(196, 196, 206, a);
        default: return IM_COL32(120, 112, 128, a);
    }
}

struct Judge {
    std::deque<Note> notes;
    double lastT = -1;
    bool inSeg = false; double s0 = 0, s1 = 0, sum = 0, dev = 0; int n = 0; float sm = 0;
    int combo = 0, maxCombo = 0, lastGrade = -1; double gradeAt = -10;
    int counts[5] = {0, 0, 0, 0, 0};
    int songId = -2; double lastVoiced = 0;

    void reset() {
        notes.clear(); inSeg = false; combo = maxCombo = 0; lastGrade = -1; gradeAt = -10;
        for (int& c : counts) c = 0;
    }
    // 한 음(구간)이 끝나면 판정: 평활한 음정이 곡 조성의 음에서 평균 몇 센트 벗어났는가
    void close() {
        inSeg = false;
        if (n < 8 || s1 - s0 < 0.1) return;
        const float avg = (float)(sum / n), d = (float)(dev / n);
        const int gr = d < 12 ? 0 : d < 20 ? 1 : d < 30 ? 2 : d < 40 ? 3 : 4;
        notes.push_back({s0, s1, avg, gr});
        ++counts[gr];
        if (gr <= 2) { ++combo; maxCombo = std::max(maxCombo, combo); } else combo = 0;
        lastGrade = gr; gradeAt = act::now();
    }
    void feed() {
        if (g.song.queueId != songId || g.scorer.voicedSec + 1e-9 < lastVoiced) { reset(); songId = g.song.queueId; }
        lastVoiced = g.scorer.voicedSec;
        const bool live = g.song.loaded && g.song.playing && !g.song.starved && g.scoring;
        for (const auto& p : g.pitch) {
            if (p.t <= lastT) continue;
            lastT = p.t;
            const bool v = live && p.inMidi > 0 && p.levelDb > -45;
            if (!v) { if (inSeg) close(); continue; }
            if (inSeg && (std::fabs(p.inMidi - (float)(sum / n)) > 0.8f || p.t - s1 > 0.06 || p.t - s0 > 0.9)) close();
            if (!inSeg) { inSeg = true; s0 = p.t; sum = 0; dev = 0; n = 0; sm = p.inMidi; }
            sm += 0.065f * (p.inMidi - sm);
            sum += p.inMidi; ++n; s1 = p.t;
            dev += std::fabs(sm - (float)g.songScale.nearest(sm)) * 100.0f;
        }
        if (inSeg && lastT - s1 > 0.08) close();
        while (!notes.empty() && lastT - notes.front().t1 > 12) notes.pop_front();
    }
};
static Judge J;

// 끝난 곡 점수 (다음 곡이 불러와져도 잠시 보여 줌)
struct Final { bool show = false; double at = 0; int score = 0; float timing = 0, pitch = 0, lines = 0; int maxCombo = 0, counts[5] = {}; std::string title; float jsScore = 0; int tech[3] = {}; };
static Final FIN;

// ---------------------------------------------------------------- 그리기 도우미
// 방금 그린 글자를 기울임 (이탤릭 느낌)
static void shearSince(ImDrawList* dl, int v0, float pivotY, float k) {
    for (int i = v0; i < dl->VtxBuffer.Size; ++i) { ImDrawVert& v = dl->VtxBuffer[i]; v.pos.x += (pivotY - v.pos.y) * k; }
}
static ImFont* fontFor(const std::string& s, bool bold = true) { return lyFont(s, bold); }
static float fitSize(ImFont* f, float sz, float maxW, const std::string& s) {
    const float w = f->CalcTextSizeA(sz, FLT_MAX, 0, s.c_str()).x;
    return w > maxW && w > 0 ? sz * maxW / w : sz;
}
static std::string clip(ImFont* f, float sz, float maxW, std::string s) {
    if (f->CalcTextSizeA(sz, FLT_MAX, 0, s.c_str()).x <= maxW) return s;
    while (!s.empty() && f->CalcTextSizeA(sz, FLT_MAX, 0, (s + "…").c_str()).x > maxW) { while (!s.empty() && (s.back() & 0xC0) == 0x80) s.pop_back(); if (!s.empty()) s.pop_back(); }
    return s + "…";
}
static void textC(ImDrawList* dl, ImFont* f, float sz, float cx, float y, const std::string& s, ImU32 col) {
    const float w = f->CalcTextSizeA(sz, FLT_MAX, 0, s.c_str()).x;
    dl->AddText(f, sz, ImVec2(cx - w / 2, y), col, s.c_str());
}
// 텍스처를 정사각형으로 잘라서
static void squareImage(ImDrawList* dl, uint64_t tex, int tw, int th, ImVec2 a, ImVec2 b, ImU32 tint = IM_COL32_WHITE) {
    ImVec2 uv0(0, 0), uv1(1, 1);
    if (tw > th) { const float k = (float)th / tw; uv0.x = (1 - k) / 2; uv1.x = 1 - uv0.x; }
    else if (th > tw) { const float k = (float)tw / th; uv0.y = (1 - k) / 2; uv1.y = 1 - uv0.y; }
    dl->AddImage(ImTextureRef((ImTextureID)tex), a, b, uv0, uv1, tint);
}
static std::string keyName(int root, bool minor) { return std::string(noteName(((root % 12) + 12) % 12)) + (minor ? "m" : ""); }

// 현재 곡 정보 (가사 검색 결과 → 유튜브 메타데이터 → 파일 이름)
struct SongInfo { std::string title, artist, source, tag; int number = 0; };
static SongInfo songInfo() {
    SongInfo si;
    si.number = std::max(0, g.song.queueId);
    QueueItem cur; bool found = false;
    {
        std::lock_guard<std::mutex> lk(g.qmx);
        for (int i = 0; i < (int)g.queue.size(); ++i) if (g.queue[i].id == g.song.queueId) { cur = g.queue[i]; found = true; }
    }
    auto Ld = g.lyrics.data;
    if (Ld && !Ld->trackName.empty()) si.title = Ld->trackName;
    else if (found && !cur.metaTrack.empty()) si.title = cur.metaTrack;
    else si.title = cleanTitle(g.song.title, true);
    if (si.title.empty()) si.title = g.song.title;
    if (Ld && !Ld->artistName.empty()) si.artist = Ld->artistName;
    else if (found && !cur.metaArtist.empty()) si.artist = cur.metaArtist;
    else if (found && !cur.uploader.empty()) { si.artist = cur.uploader; const size_t p = si.artist.find(" - Topic"); if (p != std::string::npos) si.artist.erase(p); }
    if (found && cur.hasUserMeta()) {   // 사용자가 고친 곡 정보가 먼저
        if (!cur.userTitle.empty()) si.title = cur.userTitle;
        si.artist = cur.userArtist;
    }
    if (found) si.source = cur.isUrl ? ("YouTube" + (cur.uploader.empty() ? std::string() : " · " + cur.uploader)) : T("파일");
    // 반주(MR) 영상인지
    std::string low = g.song.title; for (char& c : low) c = (char)std::tolower((unsigned char)c);
    auto word = [&](const char* w) {
        const size_t L = strlen(w);
        for (size_t p = low.find(w); p != std::string::npos; p = low.find(w, p + 1)) {
            const bool a = p == 0 || !std::isalnum((unsigned char)low[p - 1]), b = p + L >= low.size() || !std::isalnum((unsigned char)low[p + L]);
            if (a && b) return true;
        }
        return false;
    };
    if (word("mr") || word("inst") || word("instrumental") || word("karaoke") || word("off vocal") || low.find("노래방") != std::string::npos ||
        low.find("반주") != std::string::npos || low.find("カラオケ") != std::string::npos)
        si.tag = "(MR)";
    return si;
}

// ---------------------------------------------------------------- 배경
// ---------------------------------------------------------------- 배경
static float bgHash(int i, int k) { uint32_t x = (uint32_t)i * 2654435761u ^ (uint32_t)k * 2246822519u; x ^= x >> 15; x *= 2654435761u; x ^= x >> 13; return (x & 0xFFFFFF) / 16777215.0f; }
static void coverImage(ImDrawList* dl, uint64_t tex, int tw, int th, ImVec2 a, ImVec2 b, float zoom = 1.0f) {   // 잘라서 꽉 채움
    const float W = b.x - a.x, H = b.y - a.y, va = (float)tw / std::max(1, th), ra = W / std::max(1.0f, H);
    ImVec2 uv0(0, 0), uv1(1, 1);
    if (va > ra) { const float k = ra / va; uv0.x = (1 - k) / 2; uv1.x = 1 - uv0.x; }
    else { const float k = va / ra; uv0.y = (1 - k) / 2; uv1.y = 1 - uv0.y; }
    if (zoom > 1.0f) {   // 가운데로 살짝 확대 (사진이 천천히 움직이도록)
        const ImVec2 c((uv0.x + uv1.x) / 2, (uv0.y + uv1.y) / 2), hs((uv1.x - uv0.x) / 2 / zoom, (uv1.y - uv0.y) / 2 / zoom);
        uv0 = ImVec2(c.x - hs.x, c.y - hs.y); uv1 = ImVec2(c.x + hs.x, c.y + hs.y);
    }
    dl->AddImage(ImTextureRef((ImTextureID)tex), a, b, uv0, uv1);
}
// 사진·동영상 위: 전체를 조금 + 가사가 있는 아래쪽을 더 어둡게
static void dimForLyrics(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    const float H = b.y - a.y, d = std::clamp(g.tj.bgDim, 0.0f, 0.85f);
    dl->AddRectFilled(a, b, IM_COL32(0, 0, 0, (int)(d * 255)));
    dl->AddRectFilledMultiColor(ImVec2(a.x, a.y + H * 0.55f), b, 0, 0, IM_COL32(0, 0, 0, (int)(70 + d * 100)), IM_COL32(0, 0, 0, (int)(70 + d * 100)));
}
// 그려서 만드는 배경 12가지 (0~7, 11~14). 설정 화면의 작은 미리보기도 같은 함수 (a~b 사각형 안)
static void drawBgStyle(ImDrawList* dl, ImVec2 a, ImVec2 b, int style, float t) {
    const float W = b.x - a.x, H = b.y - a.y;
    if (style == 1) {   // 별빛: 남색 밤하늘 + 반짝이는 별 + 오로라
        dl->AddRectFilledMultiColor(a, b, IM_COL32(8, 12, 38, 255), IM_COL32(14, 18, 52, 255), IM_COL32(30, 22, 70, 255), IM_COL32(18, 14, 48, 255));
        for (int band = 0; band < 2; ++band) {   // 오로라 띠: 세로 조각을 이어 물결 모양으로
            const int n = 72; const float sw = W / n;
            const ImU32 col = band ? IM_COL32(120, 90, 255, 0) : IM_COL32(60, 255, 190, 0);
            for (int i = 0; i < n; ++i) {
                const float x = a.x + i * sw, u = (float)i / n;
                const float yc = a.y + H * (0.30f + band * 0.12f + 0.07f * std::sin(u * 7.0f + t * 0.35f + band * 2.0f) + 0.03f * std::sin(u * 17.0f - t * 0.6f));
                const float hh = H * (0.16f + 0.06f * std::sin(u * 5.0f + t * 0.25f + band));
                const int al = (int)(55 + 35 * std::sin(u * 9.0f + t * 0.5f + band * 1.3f));
                dl->AddRectFilledMultiColor(ImVec2(x, yc - hh), ImVec2(x + sw + 1, yc), col, col, alpha2(col, al), alpha2(col, al));
                dl->AddRectFilledMultiColor(ImVec2(x, yc), ImVec2(x + sw + 1, yc + hh * 0.35f), alpha2(col, al), alpha2(col, al), col, col);
            }
        }
        const int stars = std::max(30, (int)(W * H / 9000));
        for (int i = 0; i < stars; ++i) {
            const ImVec2 p(a.x + bgHash(i, 1) * W, a.y + bgHash(i, 2) * H * 0.85f);
            const float tw = 0.55f + 0.45f * std::sin(t * (1.0f + bgHash(i, 3) * 2.5f) + bgHash(i, 4) * 6.28f);
            const float r = std::max(0.8f, H * 0.0016f * (0.6f + bgHash(i, 5) * 1.4f));
            dl->AddCircleFilled(p, r, IM_COL32(255, 255, 255, (int)(90 + 165 * tw)), 8);
            if (bgHash(i, 6) > 0.93f) dl->AddCircleFilled(p, r * 3.2f, IM_COL32(180, 200, 255, (int)(30 * tw)), 12);
        }
        dl->AddRectFilledMultiColor(ImVec2(a.x, a.y + H * 0.7f), b, 0, 0, IM_COL32(4, 6, 20, 200), IM_COL32(4, 6, 20, 200));
        return;
    }
    if (style == 2) {   // 레트로 그리드: 노을 하늘 + 줄무늬 해 + 움직이는 네온 격자 바닥
        const float hy = a.y + H * 0.56f;
        dl->AddRectFilledMultiColor(a, ImVec2(b.x, hy), IM_COL32(26, 8, 60, 255), IM_COL32(26, 8, 60, 255), IM_COL32(255, 92, 140, 255), IM_COL32(255, 92, 140, 255));
        const float sr = H * 0.2f; const ImVec2 sc(a.x + W * 0.5f, hy - sr * 0.5f);
        {   // 해: 위 노랑 → 아래 분홍, 아래쪽은 내려갈수록 굵어지는 가로 틈 (천천히 내려감)
            const int n = std::max(40, (int)(sr * 2 / std::max(1.0f, H * 0.004f)));
            for (int k = 0; k < n; ++k) {
                const float y0 = sc.y - sr + 2 * sr * k / n, y1 = sc.y - sr + 2 * sr * (k + 1) / n;
                if (y0 >= hy) break;
                const float yy = (y0 + y1) / 2 - sc.y, u = (yy + sr) / (2 * sr);
                if (yy > -sr * 0.2f) {
                    const float per = sr * 0.14f, ph2 = std::fmod(yy + sr + t * sr * 0.05f, per) / per;
                    if (ph2 < 0.08f + 0.4f * std::max(0.0f, (yy + sr * 0.2f) / (sr * 0.7f))) continue;
                }
                const float hw = std::sqrt(std::max(0.0f, sr * sr - yy * yy));
                const ImU32 c = IM_COL32(255, (int)(225 - 130 * u), (int)(80 + 70 * u), 255);
                dl->AddRectFilled(ImVec2(sc.x - hw, y0), ImVec2(sc.x + hw, std::min(y1 + 0.5f, hy)), c);
            }
            dl->AddCircleFilled(sc, sr * 1.25f, IM_COL32(255, 150, 120, 22), 64);
        }
        dl->AddRectFilled(ImVec2(a.x, hy), b, IM_COL32(18, 4, 40, 255));
        const ImU32 neon = IM_COL32(255, 70, 220, 200);
        const float lw = std::max(1.0f, H * 0.0028f);
        for (int i = -14; i <= 14; ++i) {   // 사라지는 점으로 모이는 세로선
            const float xb = a.x + W * 0.5f + i * W * 0.09f;
            dl->AddLine(ImVec2(a.x + W * 0.5f + i * W * 0.012f, hy), ImVec2(xb + (xb - (a.x + W * 0.5f)) * 1.6f, b.y), neon, lw);
        }
        const float ph = std::fmod(t * 0.45f, 1.0f);
        for (int k = 0; k < 14; ++k) {   // 다가오는 가로선 (원근)
            const float z = (k + ph) / 14.0f, y = hy + (b.y - hy) * z * z;
            dl->AddLine(ImVec2(a.x, y), ImVec2(b.x, y), alpha2(neon, (int)(60 + 170 * z)), lw);
        }
        dl->AddRectFilledMultiColor(ImVec2(a.x, hy - H * 0.04f), ImVec2(b.x, hy + H * 0.05f), IM_COL32(255, 120, 200, 0), IM_COL32(255, 120, 200, 0), IM_COL32(255, 120, 200, 70), IM_COL32(255, 120, 200, 70));
        return;
    }
    if (style == 3) {   // 보케: 짙은 청록 + 천천히 떠오르는 흐릿한 빛망울
        dl->AddRectFilledMultiColor(a, b, IM_COL32(6, 28, 40, 255), IM_COL32(10, 20, 44, 255), IM_COL32(4, 10, 22, 255), IM_COL32(8, 30, 36, 255));
        static const ImU32 cols[] = {IM_COL32(255, 190, 110, 0), IM_COL32(120, 220, 255, 0), IM_COL32(255, 120, 170, 0), IM_COL32(180, 255, 200, 0), IM_COL32(200, 160, 255, 0)};
        for (int i = 0; i < 34; ++i) {
            const float sp = 0.012f + bgHash(i, 1) * 0.03f;
            const float y = 1.15f - std::fmod(bgHash(i, 2) + t * sp, 1.3f);
            const float x = bgHash(i, 3) + 0.04f * std::sin(t * 0.3f + i);
            const float r = H * (0.03f + bgHash(i, 4) * 0.09f);
            const ImVec2 c(a.x + x * W, a.y + y * H);
            const ImU32 col = cols[i % 5];
            const float fl = 0.7f + 0.3f * std::sin(t * 0.8f + i * 1.7f);
            for (int ring = 0; ring < 4; ++ring) dl->AddCircleFilled(c, r * (1.0f - ring * 0.18f), alpha2(col, (int)((10 + ring * 9) * fl)), 32);
        }
        dl->AddRectFilledMultiColor(ImVec2(a.x, a.y + H * 0.6f), b, 0, 0, IM_COL32(0, 0, 0, 120), IM_COL32(0, 0, 0, 120));
        return;
    }
    if (style == 4) {   // 바다: 해 질 녘 하늘 + 달빛 기둥 + 겹겹이 밀려오는 물결
        const float hy = a.y + H * 0.46f;
        dl->AddRectFilledMultiColor(a, ImVec2(b.x, hy), IM_COL32(16, 22, 64, 255), IM_COL32(16, 22, 64, 255), IM_COL32(250, 160, 140, 255), IM_COL32(250, 160, 140, 255));
        const ImVec2 mc(a.x + W * 0.68f, a.y + H * 0.22f);
        dl->AddCircleFilled(mc, H * 0.11f, IM_COL32(255, 240, 220, 26), 48);
        dl->AddCircleFilled(mc, H * 0.06f, IM_COL32(255, 246, 228, 235), 48);
        dl->AddRectFilled(ImVec2(a.x, hy - 1), b, IM_COL32(70, 84, 146, 255));   // 수평선 바로 아래 물
        static const ImU32 layers[] = {IM_COL32(56, 70, 130, 255), IM_COL32(40, 56, 116, 255), IM_COL32(28, 42, 98, 255), IM_COL32(18, 30, 78, 255), IM_COL32(10, 18, 56, 255)};
        const int n = 120; const float sw = W / n;
        for (int L = 0; L < 5; ++L) {
            const float base = hy + (b.y - hy) * (0.02f + 0.2f * L * (1 + L * 0.25f) / 2.2f);
            const float amp = H * (0.006f + 0.006f * L), sp = 0.35f + 0.18f * L;
            for (int i = 0; i < n; ++i) {
                const float u = (float)i / n, x = a.x + i * sw;
                const float y = base + amp * std::sin(u * (9 + L * 3) + t * sp * (L % 2 ? 1 : -1)) + amp * 0.5f * std::sin(u * 23 - t * 0.9f);
                dl->AddRectFilled(ImVec2(x, y), ImVec2(x + sw + 1, b.y), layers[L]);
            }
        }
        for (int i = 0; i < 46; ++i) {   // 달빛 반짝임 (달 아래 물 위)
            const float y = hy + (b.y - hy) * bgHash(i, 7) * 0.9f + H * 0.01f;
            const float spread = W * (0.015f + 0.08f * (y - hy) / (b.y - hy));
            const float x = mc.x + (bgHash(i, 8) - 0.5f) * 2 * spread;
            const float tw = 0.5f + 0.5f * std::sin(t * (2 + bgHash(i, 9) * 3) + i);
            const float len = W * (0.006f + 0.02f * bgHash(i, 10));
            dl->AddLine(ImVec2(x - len, y), ImVec2(x + len, y), IM_COL32(255, 236, 210, (int)(60 + 150 * tw)), std::max(1.0f, H * 0.0025f));
        }
        return;
    }
    if (style == 5) {   // 무대 조명: 어두운 무대 + 흔들리는 색 조명 + 바닥 빛
        dl->AddRectFilledMultiColor(a, b, IM_COL32(10, 6, 20, 255), IM_COL32(10, 6, 20, 255), IM_COL32(30, 10, 40, 255), IM_COL32(30, 10, 40, 255));
        static const ImU32 cols[] = {IM_COL32(255, 60, 200, 0), IM_COL32(60, 200, 255, 0), IM_COL32(255, 200, 60, 0), IM_COL32(140, 90, 255, 0), IM_COL32(60, 255, 170, 0)};
        for (int i = 0; i < 6; ++i) {
            const ImVec2 o(a.x + W * (0.1f + 0.16f * i), a.y - H * 0.02f);
            const float ang = 1.5708f + 0.45f * std::sin(t * (0.35f + 0.07f * i) + i * 1.9f);
            const float len = H * 1.25f;
            const ImU32 c = cols[i % 5];
            for (int k = 0; k < 4; ++k) {   // 넓은 것부터 겹쳐 부드러운 빛줄기
                const float wdt = 0.05f + 0.045f * (3 - k);
                const ImVec2 p1(o.x + std::cos(ang - wdt) * len, o.y + std::sin(ang - wdt) * len), p2(o.x + std::cos(ang + wdt) * len, o.y + std::sin(ang + wdt) * len);
                dl->AddTriangleFilled(o, p1, p2, alpha2(c, 16 + k * 6));
            }
            dl->AddCircleFilled(o, H * 0.018f, alpha2(c, 230), 20);
        }
        dl->AddEllipseFilled(ImVec2(a.x + W * 0.5f, b.y - H * 0.02f), ImVec2(W * 0.55f, H * 0.16f), IM_COL32(150, 80, 255, 40), 0.0f, 64);
        dl->AddEllipseFilled(ImVec2(a.x + W * 0.5f, b.y - H * 0.01f), ImVec2(W * 0.35f, H * 0.08f), IM_COL32(255, 120, 220, 40), 0.0f, 64);
        for (int i = 0; i < 40; ++i) {   // 떠다니는 먼지 (빛 속 입자)
            const ImVec2 p(a.x + std::fmod(bgHash(i, 1) + t * 0.01f * (0.5f + bgHash(i, 2)), 1.0f) * W, a.y + bgHash(i, 3) * H);
            dl->AddCircleFilled(p, std::max(0.8f, H * 0.0018f), IM_COL32(255, 255, 255, (int)(40 + 60 * bgHash(i, 4))), 6);
        }
        return;
    }
    if (style == 6) {   // 벚꽃: 연분홍 하늘 + 흔들리며 떨어지는 꽃잎
        dl->AddRectFilledMultiColor(a, b, IM_COL32(255, 214, 228, 255), IM_COL32(236, 200, 240, 255), IM_COL32(170, 120, 190, 255), IM_COL32(220, 130, 170, 255));
        for (int i = 0; i < 7; ++i) {   // 흐릿한 꽃 덩어리
            const ImVec2 c(a.x + W * bgHash(i, 11), a.y + H * (0.05f + 0.4f * bgHash(i, 12)));
            dl->AddCircleFilled(c, H * (0.08f + 0.08f * bgHash(i, 13)), IM_COL32(255, 255, 255, 34), 40);
        }
        const int n = std::max(24, (int)(W * H / 16000));
        for (int i = 0; i < n; ++i) {
            const float fall = 0.03f + 0.04f * bgHash(i, 1);
            const float y = std::fmod(bgHash(i, 2) + t * fall, 1.15f) - 0.08f;
            const float x = bgHash(i, 3) + 0.05f * std::sin(t * (0.6f + bgHash(i, 4)) + i) + 0.08f * y;
            const float r = H * (0.007f + 0.008f * bgHash(i, 5));
            const float rot = t * (0.8f + 1.5f * bgHash(i, 6)) + i;
            const float flip = 0.35f + 0.65f * std::fabs(std::sin(t * (1.1f + bgHash(i, 7)) + i));   // 뒤집히며 납작해짐
            const ImVec2 c(a.x + std::fmod(x + 1.0f, 1.0f) * W, a.y + y * H);
            dl->AddEllipseFilled(c, ImVec2(r * 1.5f, r * flip), IM_COL32(255, 182, 206, 230), rot, 12);
            dl->AddEllipseFilled(c, ImVec2(r * 0.7f, r * flip * 0.5f), IM_COL32(255, 230, 238, 200), rot, 10);
        }
        dl->AddRectFilledMultiColor(ImVec2(a.x, a.y + H * 0.55f), b, 0, 0, IM_COL32(60, 20, 60, 140), IM_COL32(60, 20, 60, 140));   // 가사 쪽은 어둡게
        return;
    }
    if (style == 7) {   // 이퀄라이저: 노래 소리 크기에 맞춰 튀는 막대 + 물에 비친 그림자
        dl->AddRectFilledMultiColor(a, b, IM_COL32(6, 10, 26, 255), IM_COL32(12, 8, 30, 255), IM_COL32(4, 4, 14, 255), IM_COL32(6, 6, 18, 255));
        const float lv = g.song.playing ? std::clamp((linToDb(g.st.outPk) + 48.0f) / 48.0f, 0.0f, 1.0f) : 0.0f;
        static float smooth = 0;
        smooth += (lv - smooth) * 0.25f;
        const int n = 48;
        const float gap = W * 0.004f, bw = (W * 0.86f - gap * (n - 1)) / n, x0 = a.x + W * 0.07f, base = a.y + H * 0.5f;
        for (int i = 0; i < n; ++i) {
            const float u = (float)i / (n - 1);
            const float wave = 0.5f + 0.5f * std::sin(t * (2.2f + 1.7f * bgHash(i, 1)) + i * 0.7f) * std::sin(t * (0.9f + bgHash(i, 2)) + i * 0.31f);
            const float shape = 0.55f + 0.45f * std::sin(u * 3.14159f);   // 가운데가 높게
            const float hh = H * (0.03f + 0.36f * shape * (0.15f + 0.85f * smooth) * (0.35f + 0.65f * wave));
            const float x = x0 + i * (bw + gap);
            const ImU32 top = IM_COL32((int)(80 + 175 * u), (int)(220 - 120 * u), 255, 255), bot = IM_COL32((int)(40 + 120 * u), (int)(120 - 60 * u), 220, 255);
            dl->AddRectFilledMultiColor(ImVec2(x, base - hh), ImVec2(x + bw, base), top, top, bot, bot);
            dl->AddRectFilledMultiColor(ImVec2(x, base + gap), ImVec2(x + bw, base + gap + hh * 0.45f), alpha2(bot, 90), alpha2(bot, 90), alpha2(bot, 0), alpha2(bot, 0));
        }
        dl->AddRectFilledMultiColor(ImVec2(a.x, a.y + H * 0.55f), b, 0, 0, IM_COL32(0, 0, 0, 150), IM_COL32(0, 0, 0, 150));
        return;
    }
    // 부드러운 빛 덩어리 (가운데가 진한 원을 여러 겹)
    auto glow = [&](ImVec2 c, float r, ImU32 col, float strength, int rings = 5) {   // 겹 수를 늘려 띠가 보이지 않게 (겹마다 옅게)
        const int n = rings * 3;
        for (int k = 0; k < n; ++k) {
            const float u = (float)k / n;
            const float a = strength * (6 + 10 * u) * 5.0f / n * 1.4f;
            dl->AddCircleFilled(c, r * (1.0f - u * 0.85f), alpha2(col, std::max(1, (int)std::lround(a))), 48);
        }
    };
    if (style == 11) {   // 네온 시티: 보랏빛 밤하늘 + 불 켜진 빌딩 + 깜빡이는 네온 간판 + 젖은 길에 비친 빛 + 가는 비
        const float hy = a.y + H * 0.64f;
        dl->AddRectFilledMultiColor(a, ImVec2(b.x, hy), IM_COL32(14, 8, 40, 255), IM_COL32(20, 8, 48, 255), IM_COL32(120, 36, 120, 255), IM_COL32(70, 30, 120, 255));
        glow(ImVec2(a.x + W * 0.5f, hy), H * 0.5f, IM_COL32(255, 80, 180, 0), 1.6f);
        // 먼 빌딩 (밝은 실루엣)
        for (int pass = 0; pass < 2; ++pass) {
            float x = a.x - W * 0.02f; int i = pass * 100;
            while (x < b.x) {
                const float bw = W * (pass ? 0.06f + 0.06f * bgHash(i, 1) : 0.035f + 0.04f * bgHash(i, 1));
                const float bh = H * (pass ? 0.10f + 0.22f * bgHash(i, 2) : 0.18f + 0.2f * bgHash(i, 2));
                const ImU32 bc = pass ? IM_COL32(12, 8, 28, 255) : IM_COL32(44, 26, 80, 255);
                const ImVec2 p0(x, hy - bh), p1(x + bw, hy);
                dl->AddRectFilled(p0, p1, bc);
                if (pass) {   // 가까운 빌딩의 창문 (가끔 켜지고 꺼짐)
                    const float cw = std::max(2.0f, bw * 0.12f), chh = std::max(2.0f, H * 0.012f);
                    for (float wy = p0.y + chh * 1.5f; wy < hy - chh * 2; wy += chh * 2.2f)
                        for (float wx = p0.x + cw; wx < p1.x - cw * 1.2f; wx += cw * 2.0f) {
                            const int id = i * 977 + (int)((wy - p0.y) / chh) * 31 + (int)((wx - p0.x) / cw);
                            const float on = bgHash(id, (int)(t * 0.15f + bgHash(id, 7) * 10));
                            if (on < 0.55f) continue;
                            const ImU32 wc = bgHash(id, 3) > 0.7f ? IM_COL32(140, 220, 255, 200) : IM_COL32(255, 214, 140, 200);
                            dl->AddRectFilled(ImVec2(wx, wy), ImVec2(wx + cw, wy + chh), wc);
                        }
                    if (bgHash(i, 4) > 0.6f) {   // 네온 간판
                        const ImU32 nc = bgHash(i, 5) > 0.5f ? IM_COL32(255, 60, 200, 255) : IM_COL32(60, 230, 255, 255);
                        const float fl = (std::sin(t * (2.0f + 3.0f * bgHash(i, 6)) + i) > -0.85f) ? 1.0f : 0.25f;   // 가끔 깜빡
                        const ImVec2 s0(p0.x + bw * 0.15f, p0.y + bh * 0.18f), s1(p1.x - bw * 0.15f, p0.y + bh * 0.18f + H * 0.035f);
                        for (int k = 3; k >= 1; --k) dl->AddRect(ImVec2(s0.x - k * 2.0f, s0.y - k * 2.0f), ImVec2(s1.x + k * 2.0f, s1.y + k * 2.0f), alpha2(nc, (int)(30 * fl)), H * 0.01f, 0, 3.0f);
                        dl->AddRect(s0, s1, alpha2(nc, (int)(255 * fl)), H * 0.008f, 0, std::max(1.5f, H * 0.003f));
                    }
                }
                x += bw + W * (pass ? 0.006f : 0.0f); ++i;
            }
        }
        // 젖은 길: 빛이 세로로 번져 비침
        dl->AddRectFilledMultiColor(ImVec2(a.x, hy), b, IM_COL32(30, 14, 50, 255), IM_COL32(30, 14, 50, 255), IM_COL32(6, 4, 14, 255), IM_COL32(6, 4, 14, 255));
        for (int i = 0; i < 26; ++i) {
            const float x = a.x + W * bgHash(i, 21);
            const ImU32 c = bgHash(i, 22) > 0.5f ? IM_COL32(255, 90, 200, 0) : (bgHash(i, 23) > 0.5f ? IM_COL32(90, 220, 255, 0) : IM_COL32(255, 210, 140, 0));
            const float wob = std::sin(t * 1.3f + i) * W * 0.002f;
            const float len = (b.y - hy) * (0.4f + 0.6f * bgHash(i, 24));
            dl->AddRectFilledMultiColor(ImVec2(x + wob, hy), ImVec2(x + wob + W * 0.006f, hy + len), alpha2(c, 90), alpha2(c, 90), alpha2(c, 0), alpha2(c, 0));
        }
        for (int i = 0; i < 70; ++i) {   // 가는 비
            const float sp = 0.6f + 0.4f * bgHash(i, 31);
            const float y = std::fmod(bgHash(i, 32) + t * sp, 1.0f), x = std::fmod(bgHash(i, 33) + y * 0.05f, 1.0f);
            const ImVec2 p(a.x + x * W, a.y + y * H);
            dl->AddLine(p, ImVec2(p.x - W * 0.004f, p.y + H * 0.035f), IM_COL32(200, 200, 255, 40), 1.0f);
        }
        dl->AddRectFilledMultiColor(ImVec2(a.x, a.y + H * 0.62f), b, 0, 0, IM_COL32(0, 0, 0, 110), IM_COL32(0, 0, 0, 110));
        return;
    }
    if (style == 12) {   // 불꽃놀이: 깊은 밤하늘에 차례로 터지는 불꽃 + 아래 도시 실루엣
        dl->AddRectFilledMultiColor(a, b, IM_COL32(4, 6, 24, 255), IM_COL32(6, 6, 28, 255), IM_COL32(26, 16, 48, 255), IM_COL32(22, 14, 44, 255));
        for (int i = 0; i < 60; ++i) {   // 희미한 별
            const ImVec2 p(a.x + bgHash(i, 41) * W, a.y + bgHash(i, 42) * H * 0.6f);
            dl->AddCircleFilled(p, std::max(0.7f, H * 0.0012f), IM_COL32(255, 255, 255, (int)(40 + 60 * (0.5f + 0.5f * std::sin(t * 1.5f + i)))), 6);
        }
        static const ImU32 fc[] = {IM_COL32(255, 90, 90, 255), IM_COL32(255, 200, 70, 255), IM_COL32(90, 220, 255, 255), IM_COL32(190, 110, 255, 255), IM_COL32(120, 255, 160, 255), IM_COL32(255, 130, 220, 255)};
        const float period = 3.4f;
        for (int slot = 0; slot < 5; ++slot) {
            const float tt = t + slot * period / 5.0f;
            const int cyc = (int)std::floor(tt / period);
            const float ph = tt - cyc * period;   // 0~period
            const int id = cyc * 7 + slot * 131;
            const ImVec2 burst(a.x + W * (0.12f + 0.76f * bgHash(id, 1)), a.y + H * (0.14f + 0.28f * bgHash(id, 2)));
            const ImU32 col = fc[(int)(bgHash(id, 3) * 6) % 6], col2 = fc[(int)(bgHash(id, 4) * 6) % 6];
            const float rise = 0.9f;
            if (ph < rise) {   // 쏘아 올림: 꼬리를 남기며 올라감
                const float u = ph / rise, e = 1 - (1 - u) * (1 - u);
                const ImVec2 st(burst.x + W * 0.02f * (bgHash(id, 5) - 0.5f), b.y);
                const ImVec2 cur(st.x + (burst.x - st.x) * e, st.y + (burst.y - st.y) * e);
                const ImVec2 tail(st.x + (burst.x - st.x) * std::max(0.0f, e - 0.12f), st.y + (burst.y - st.y) * std::max(0.0f, e - 0.12f));
                dl->AddLine(tail, cur, IM_COL32(255, 230, 190, 120), std::max(1.0f, H * 0.003f));
                dl->AddCircleFilled(cur, std::max(1.2f, H * 0.004f), IM_COL32(255, 245, 220, 255), 8);
                continue;
            }
            const float tau = ph - rise, life = period - rise, fade = std::clamp(1.0f - tau / life, 0.0f, 1.0f);
            if (tau < 0.25f) glow(burst, H * 0.18f * (0.5f + tau * 2), col, 2.0f * (1 - tau / 0.25f), 4);   // 터지는 순간 번쩍
            const int n = 44; const float vel = H * (0.16f + 0.08f * bgHash(id, 6));
            for (int k = 0; k < n; ++k) {
                const float ang = 6.2832f * k / n + bgHash(id, 8) * 0.3f;
                const float sp = vel * (0.75f + 0.25f * bgHash(id * 3 + k, 9));
                const float d = sp * (1.0f - std::exp(-tau * 2.2f)) / 1.0f;
                const float gy = H * 0.05f * tau * tau;   // 떨어짐
                const ImVec2 p(burst.x + std::cos(ang) * d, burst.y + std::sin(ang) * d + gy);
                const float d2 = sp * (1.0f - std::exp(-std::max(0.0f, tau - 0.12f) * 2.2f));
                const ImVec2 q(burst.x + std::cos(ang) * d2, burst.y + std::sin(ang) * d2 + H * 0.05f * std::max(0.0f, tau - 0.12f) * std::max(0.0f, tau - 0.12f));
                const ImU32 c = (k % 2) ? col : col2;
                const float tw = (tau > life * 0.55f) ? (0.5f + 0.5f * std::sin(t * 30 + k)) : 1.0f;   // 끝무렵 반짝반짝
                dl->AddLine(q, p, alpha2(c, (int)(150 * fade)), std::max(1.0f, H * 0.003f));
                dl->AddCircleFilled(p, std::max(2.0f, H * 0.009f), alpha2(c, (int)(40 * fade * tw)), 10);   // 빛 번짐
                dl->AddCircleFilled(p, std::max(1.2f, H * 0.0042f), alpha2(c, (int)(255 * fade * tw)), 8);
            }
        }
        // 도시 실루엣 + 지평선 빛
        dl->AddRectFilledMultiColor(ImVec2(a.x, a.y + H * 0.72f), ImVec2(b.x, a.y + H * 0.86f), IM_COL32(120, 60, 140, 0), IM_COL32(120, 60, 140, 0), IM_COL32(120, 60, 140, 70), IM_COL32(120, 60, 140, 70));
        float x = a.x; int i = 500;
        while (x < b.x) {
            const float bw = W * (0.03f + 0.05f * bgHash(i, 1)), bh = H * (0.04f + 0.12f * bgHash(i, 2));
            dl->AddRectFilled(ImVec2(x, a.y + H * 0.86f - bh), ImVec2(x + bw + 1, b.y), IM_COL32(6, 4, 14, 255));
            x += bw; ++i;
        }
        dl->AddRectFilledMultiColor(ImVec2(a.x, a.y + H * 0.6f), b, 0, 0, IM_COL32(0, 0, 0, 90), IM_COL32(0, 0, 0, 90));
        return;
    }
    if (style == 13) {   // 비 오는 창가: 흐릿한 도시 불빛 + 유리에 맺히고 흘러내리는 빗방울
        dl->AddRectFilledMultiColor(a, b, IM_COL32(16, 26, 48, 255), IM_COL32(20, 22, 44, 255), IM_COL32(8, 10, 22, 255), IM_COL32(10, 14, 28, 255));
        static const ImU32 lc[] = {IM_COL32(255, 190, 90, 0), IM_COL32(255, 120, 80, 0), IM_COL32(120, 180, 255, 0), IM_COL32(255, 230, 160, 0), IM_COL32(220, 90, 140, 0)};
        for (int i = 0; i < 26; ++i) {   // 초점이 나간 창밖 불빛
            const ImVec2 c(a.x + W * bgHash(i, 51) + W * 0.01f * std::sin(t * 0.1f + i), a.y + H * (0.2f + 0.55f * bgHash(i, 52)));
            const float r = H * (0.04f + 0.07f * bgHash(i, 53));
            const float pul = 0.75f + 0.25f * std::sin(t * (0.3f + 0.4f * bgHash(i, 54)) + i);
            glow(c, r, lc[i % 5], 2.2f * pul, 4);
        }
        dl->AddRectFilled(a, b, IM_COL32(30, 50, 80, 40));   // 유리 빛
        const float dr = std::max(1.5f, H * 0.006f);
        for (int i = 0; i < 90; ++i) {   // 맺힌 물방울 (몇 초마다 자리가 바뀜)
            const int gen = (int)std::floor(t * 0.12f + bgHash(i, 61) * 5);
            const int id = i * 53 + gen * 7;
            const ImVec2 p(a.x + W * bgHash(id, 62), a.y + H * bgHash(id, 63));
            const float r = dr * (0.5f + 1.0f * bgHash(id, 64));
            dl->AddCircleFilled(p, r, IM_COL32(170, 200, 240, 50), 10);
            dl->AddCircleFilled(ImVec2(p.x - r * 0.3f, p.y - r * 0.35f), r * 0.35f, IM_COL32(255, 255, 255, 110), 8);
        }
        for (int i = 0; i < 14; ++i) {   // 흘러내리는 물방울 + 지나간 자국
            const float sp = 0.05f + 0.07f * bgHash(i, 71);
            const float y = std::fmod(bgHash(i, 72) + t * sp, 1.25f) - 0.1f;
            const float x0 = bgHash(i, 73);
            auto xAt = [&](float yy) { return a.x + W * (x0 + 0.0018f * std::sin(yy * 23.0f + i)); };
            const float trail = 0.12f;
            for (int k = 0; k < 16; ++k) {
                const float y0 = y - trail * (k + 1) / 16.0f, y1 = y - trail * k / 16.0f;
                dl->AddLine(ImVec2(xAt(y0), a.y + y0 * H), ImVec2(xAt(y1), a.y + y1 * H), IM_COL32(190, 215, 250, (int)(32 * (1.0f - k / 16.0f))), std::max(1.0f, dr * 0.45f));
            }
            const ImVec2 p(xAt(y), a.y + y * H);
            dl->AddEllipseFilled(p, ImVec2(dr * 1.1f, dr * 1.5f), IM_COL32(180, 210, 245, 90), 0.0f, 12);
            dl->AddCircleFilled(ImVec2(p.x - dr * 0.35f, p.y - dr * 0.5f), dr * 0.4f, IM_COL32(255, 255, 255, 150), 8);
        }
        dl->AddRectFilledMultiColor(ImVec2(a.x, a.y + H * 0.58f), b, 0, 0, IM_COL32(0, 0, 0, 130), IM_COL32(0, 0, 0, 130));
        return;
    }
    if (style == 14) {   // 오색 물결: 천천히 떠다니는 큰 색 덩어리 + 흐르는 빛 띠
        dl->AddRectFilledMultiColor(a, b, IM_COL32(30, 10, 60, 255), IM_COL32(10, 24, 70, 255), IM_COL32(8, 30, 50, 255), IM_COL32(40, 8, 50, 255));
        static const ImU32 bc[] = {IM_COL32(255, 80, 160, 0), IM_COL32(255, 160, 60, 0), IM_COL32(140, 90, 255, 0), IM_COL32(40, 220, 200, 0), IM_COL32(60, 140, 255, 0)};
        for (int i = 0; i < 5; ++i) {
            const ImVec2 c(a.x + W * (0.5f + 0.38f * std::sin(t * (0.07f + 0.02f * i) + i * 1.9f)), a.y + H * (0.42f + 0.3f * std::cos(t * (0.09f + 0.015f * i) + i * 2.7f)));
            glow(c, H * (0.45f + 0.12f * std::sin(t * 0.2f + i)), bc[i], 2.6f, 7);
        }
        for (int r = 0; r < 3; ++r) {   // 흐르는 빛 띠
            const int n = 60; ImVec2 pts[61];
            for (int k = 0; k <= n; ++k) {
                const float u = (float)k / n;
                pts[k] = ImVec2(a.x + u * W, a.y + H * (0.35f + r * 0.12f + 0.08f * std::sin(u * 5.0f + t * (0.4f + 0.1f * r) + r * 2) + 0.03f * std::sin(u * 13.0f - t * 0.7f)));
            }
            dl->AddPolyline(pts, n + 1, IM_COL32(255, 255, 255, 18), 0, H * 0.03f);
            dl->AddPolyline(pts, n + 1, IM_COL32(255, 255, 255, 40), 0, std::max(1.0f, H * 0.004f));
        }
        dl->AddRectFilledMultiColor(ImVec2(a.x, a.y + H * 0.58f), b, 0, 0, IM_COL32(0, 0, 0, 120), IM_COL32(0, 0, 0, 120));
        return;
    }
    // 0 기본: 자주색 그라데이션 + 천천히 움직이는 곡선
    dl->AddRectFilledMultiColor(a, b, IM_COL32(118, 28, 82, 255), IM_COL32(84, 22, 78, 255), IM_COL32(42, 12, 52, 255), IM_COL32(70, 18, 62, 255));
    const float tt = t * 0.15f;
    for (int i = 0; i < 5; ++i) {
        const float ph = tt + i * 1.7f;
        const ImVec2 p0(a.x + W * (0.1f + 0.18f * i), a.y - H * 0.05f), p3(a.x + W * (0.3f + 0.15f * i), b.y + H * 0.05f);
        const ImVec2 p1(a.x + W * (0.5f + 0.3f * std::sin(ph)), a.y + H * 0.35f), p2(a.x + W * (0.4f + 0.3f * std::cos(ph * 0.8f)), a.y + H * 0.7f);
        dl->AddBezierCubic(p0, p1, p2, p3, IM_COL32(20, 6, 24, 120), std::max(1.0f, H * 0.004f), 48);
    }
    dl->AddRectFilledMultiColor(a, ImVec2(b.x, a.y + H * 0.5f), IM_COL32(255, 255, 255, 10), IM_COL32(255, 255, 255, 10), 0, 0);
}
// 노래방 모드 배경 (설정의 미리보기 칸도 같은 함수). 사진이 아직 없으면 기본 배경
static void drawTjBackground(ImDrawList* dl, ImVec2 a, ImVec2 b, int bg, bool preview) {
    const float t = (float)act::now();
    if (bg == 8 && g.bgImg.tex) {
        coverImage(dl, g.bgImg.tex, g.bgImg.w, g.bgImg.h, a, b, preview ? 1.0f : 1.04f + 0.03f * std::sin(t * 0.05f));
        dimForLyrics(dl, a, b);
        return;
    }
    if (bg == 9 || bg == 10) {   // 동영상 (FFmpeg 로 푼 프레임)
        if (!preview && g.bgVid.tex) { coverImage(dl, g.bgVid.tex, g.bgVid.w, g.bgVid.h, a, b); dimForLyrics(dl, a, b); return; }
        drawBgStyle(dl, a, b, 0, t);
        if (!preview && !g.bgVid.status.empty()) {   // 아직 영상이 없으면 까닭을 작게
            FontScope f(F, 14.0f);
            const ImVec2 ts = ImGui::CalcTextSize(g.bgVid.status.c_str());
            const ImVec2 p(b.x - ts.x - px(18), a.y + px(14));
            dl->AddRectFilled(ImVec2(p.x - px(10), p.y - px(5)), ImVec2(p.x + ts.x + px(10), p.y + ts.y + px(5)), IM_COL32(0, 0, 0, 120), px(10));
            dl->AddText(p, IM_COL32(220, 220, 230, 200), g.bgVid.status.c_str());
        }
        return;
    }
    drawBgStyle(dl, a, b, (bg >= 0 && bg <= 7) || (bg >= 11 && bg <= 14) ? bg : 0, t);
}
// 배경 '랜덤'(15): 곡이 바뀔 때마다 그린 배경 12가지(+ 고른 사진)에서 하나를 고름 (바로 앞과 겹치지 않게)
static int bgNow() {
    if (g.tj.bg != 15) return g.tj.bg;
    static int lastQ = -2, pick = -1;
    static std::mt19937 rng{std::random_device{}()};
    if (pick < 0 || g.song.queueId != lastQ) {
        lastQ = g.song.queueId;
        std::vector<int> pool = {0, 1, 2, 3, 4, 5, 6, 7, 11, 12, 13, 14};
        if (g.bgImg.tex) pool.push_back(8);
        pool.erase(std::remove(pool.begin(), pool.end(), pick), pool.end());
        pick = pool[std::uniform_int_distribution<int>(0, (int)pool.size() - 1)(rng)];
    }
    return pick;
}
static void background(ImDrawList* dl, ImVec2 a, ImVec2 b, float, float) { drawTjBackground(dl, a, b, g.songMV ? 10 : bgNow(), false); }   // '뮤직 비디오' 곡은 그 곡의 영상

// ---------------------------------------------------------------- 제목 카드
static void titleCard(ImDrawList* dl, ImVec2 o, float W, float H, float al, const SongInfo& si, const std::string& tagOverride, bool loading, bool idle = false) {
    if (al <= 0.01f) return;
    auto A = [&](ImU32 c) { return alpha(c, al); };
    const ImVec2 f0(o.x + W * 0.125f, o.y + H * 0.165f), f1(o.x + W * 0.872f, o.y + H * 0.535f);
    const float fh = f1.y - f0.y, t = std::max(2.0f, H * 0.0065f);
    // 안쪽
    dl->AddRectFilledMultiColor(f0, f1, A(IM_COL32(44, 22, 78, 225)), A(IM_COL32(96, 30, 96, 225)), A(IM_COL32(70, 22, 82, 225)), A(IM_COL32(36, 18, 66, 225)));
    dl->AddRectFilledMultiColor(f0, ImVec2(f1.x, f0.y + fh * 0.5f), A(IM_COL32(255, 255, 255, 18)), A(IM_COL32(255, 255, 255, 18)), 0, 0);
    // 그라데이션 테두리 (노랑 → 분홍 → 연보라)
    const ImU32 cY = A(IM_COL32(255, 214, 70, 255)), cP = A(IM_COL32(255, 170, 214, 255)), cL = A(IM_COL32(220, 196, 255, 255));
    dl->AddRectFilledMultiColor(ImVec2(f0.x - t, f0.y - t), ImVec2(f1.x + t, f0.y), cY, cP, cP, cY);
    dl->AddRectFilledMultiColor(ImVec2(f0.x - t, f1.y), ImVec2(f1.x + t, f1.y + t), cY, cL, cL, cY);
    dl->AddRectFilledMultiColor(ImVec2(f0.x - t, f0.y), ImVec2(f0.x, f1.y), cY, cY, cY, cY);
    dl->AddRectFilledMultiColor(ImVec2(f1.x, f0.y), ImVec2(f1.x + t, f1.y), cP, cP, cL, cL);
    // 앨범 그림 (썸네일 → 기본 그림)
    const float side = fh * 0.72f;
    const ImVec2 i0(f0.x + fh * 0.14f, f0.y + (fh - side) / 2), i1(i0.x + side, i0.y + side);
    if (g.song.thumbTex && !loading) squareImage(dl, g.song.thumbTex, g.song.thumbW, g.song.thumbH, i0, i1, A(IM_COL32_WHITE));
    else {
        dl->AddRectFilledMultiColor(i0, i1, A(IM_COL32(255, 120, 170, 255)), A(IM_COL32(170, 90, 255, 255)), A(IM_COL32(90, 60, 200, 255)), A(IM_COL32(255, 160, 90, 255)));
        DrawIcon(dl, IC_MIC, ImVec2((i0.x + i1.x) / 2, (i0.y + i1.y) / 2 + side * 0.06f), side * 0.3f, A(IM_COL32(255, 255, 255, 230)), side * 0.025f / S);
    }
    // 글자
    const float tx0 = i1.x + fh * 0.1f, tx1 = f1.x - fh * 0.1f, tcx = (tx0 + tx1) / 2, tw = tx1 - tx0;
    ImFont* tf = fontFor(si.title);
    const float ts = fitSize(tf, H * 0.085f, tw, si.title);
    const ImVec2 tsz = tf->CalcTextSizeA(ts, FLT_MAX, 0, si.title.c_str());
    outlinedText(dl, tf, ts, ImVec2(tcx - tsz.x / 2, f0.y + fh * 0.36f - tsz.y / 2), si.title.c_str(), IM_COL32_WHITE, IM_COL32(40, 14, 60, 255), std::max(1.0f, ts * 0.03f), al);
    const std::string tag = tagOverride.empty() ? si.tag : tagOverride;
    if (!tag.empty()) { const float s2 = H * 0.027f; textC(dl, F, s2, tcx, f0.y + fh * 0.60f - s2 / 2, clip(F, s2, tw, tag), A(IM_COL32(222, 214, 236, 255))); }
    if (!si.artist.empty()) {
        const float s3 = H * 0.032f;
        ImFont* af = fontFor(si.artist, false);
        const std::string lab = T("노래"), art = clip(af, s3, tw - s3 * 3, si.artist);
        const float lw = FB->CalcTextSizeA(s3, FLT_MAX, 0, lab.c_str()).x, aw = af->CalcTextSizeA(s3, FLT_MAX, 0, art.c_str()).x;
        const float x = tcx - (lw + s3 * 0.9f + aw) / 2, y = f0.y + fh * 0.78f - s3 / 2;
        dl->AddText(FB, s3, ImVec2(x, y), A(IM_COL32(150, 140, 255, 255)), lab.c_str());
        dl->AddText(af, s3, ImVec2(x + lw + s3 * 0.9f, y), A(IM_COL32(242, 240, 248, 255)), art.c_str());
    }
    // 아래 왼쪽: 곡 정보 (대기 화면에선 단축키 안내)
    if (idle) {
        const float rs = H * 0.026f;
        const ImVec2 p0(o.x + W * 0.125f, o.y + H * 0.578f);
        const char* tips[] = {T("Space  재생/일시정지     N  다음 곡"), T("↑ ↓  키 변경     ← →  5초 이동"), T("E  가사 편집"), T("Esc  일반 화면으로")};
        dl->AddRectFilled(p0, ImVec2(o.x + W * 0.53f, p0.y + rs * 1.42f * 4 + H * 0.024f), A(IM_COL32(10, 6, 16, 150)));
        for (int i = 0; i < 4; ++i) dl->AddText(F, rs, ImVec2(p0.x + W * 0.012f, p0.y + H * 0.012f + i * rs * 1.42f), A(IM_COL32(230, 230, 238, 255)), tips[i]);
    } else {
    const ImVec2 p0(o.x + W * 0.125f, o.y + H * 0.578f), p1(o.x + W * 0.53f, o.y + H * 0.745f);
    dl->AddRectFilled(p0, p1, A(IM_COL32(10, 6, 16, 150)));
    const float rs = H * 0.026f, lx = p0.x + W * 0.012f;
    float labW = rs * 3.8f;   // 이름 칸 폭: 화면 언어에 따라 가장 긴 이름에 맞춤
    for (const char* l : {T("현재음정"), T("템포"), T("상태"), T("반주")}) labW = std::max(labW, FB->CalcTextSizeA(rs, FLT_MAX, 0, l).x);
    const float vx = lx + labW + rs * 0.8f;
    float ry = p0.y + H * 0.012f;
    auto row = [&](const char* lab, const std::string& val, const char* lab2 = nullptr, const std::string& val2 = std::string()) {
        dl->AddText(FB, rs, ImVec2(lx, ry), A(IM_COL32(160, 150, 255, 255)), lab);
        dl->AddText(F, rs, ImVec2(vx, ry), A(IM_COL32(240, 240, 244, 255)), clip(F, rs, p1.x - vx - W * 0.01f, val).c_str());
        if (lab2) {
            const float x2 = vx + std::max(rs * 4.2f, F->CalcTextSizeA(rs, FLT_MAX, 0, val.c_str()).x + rs * 1.2f);
            dl->AddText(FB, rs, ImVec2(x2, ry), A(IM_COL32(160, 150, 255, 255)), lab2);
            dl->AddText(F, rs, ImVec2(x2 + std::max(rs * 3.6f, FB->CalcTextSizeA(rs, FLT_MAX, 0, lab2).x + rs * 0.6f), ry), A(IM_COL32(240, 240, 244, 255)), val2.c_str());
        }
        ry += rs * 1.42f;
    };
    if (g.song.analyzed && !loading) {
        row(T("현재음정"), keyName(g.song.keyRoot + g.song.mrKey, g.song.keyMinor), T("원음정"), keyName(g.song.keyRoot, g.song.keyMinor));
        char b[256]; snprintf(b, sizeof b, "%.0f BPM  (%d%%)", g.song.bpm * g.song.tempo, (int)std::lround(g.song.tempo * 100));
        row(T("템포"), b);
    } else row(T("상태"), loading ? std::string(T("준비 중")) : std::string("-"));
    if (!si.source.empty()) row(T("반주"), si.source);
    }
    {   // 왼쪽 아래 작은 표시
        const float bs = H * 0.03f, x = o.x + W * 0.14f, y = o.y + H * 0.815f;
        DrawLogoLockup(dl, x, y + bs * 0.55f, bs * 1.25f, IM_COL32(255, 255, 255, 235), al);
    }
    // 아래 오른쪽: 로고 자리 (KaraEnv)
    const ImVec2 q0(o.x + W * 0.545f, o.y + H * 0.585f), q1(o.x + W * 0.865f, o.y + H * 0.885f);
    dl->AddRectFilled(q0, q1, A(IM_COL32(4, 4, 6, 238)));
    {
        const float ms = H * 0.075f, cy = (q0.y + q1.y) / 2 - H * 0.012f;
        const float total = DrawLogoLockup(dl, 0, 0, ms, 0, 1, true), x = (q0.x + q1.x) / 2 - total / 2;
        DrawLogoLockup(dl, x, cy, ms, IM_COL32_WHITE, al);
        dl->AddRect(ImVec2(x, cy - ms / 2), ImVec2(x + ms, cy + ms / 2), A(IM_COL32(255, 255, 255, 26)), 58 * ms / 256, 0, std::max(1.0f, ms * 0.012f));
        const float ss = H * 0.022f;
        textC(dl, F, ss, (q0.x + q1.x) / 2, q1.y - ss * 2.2f, loading ? g.song.loadMsg : std::string(T("실시간 보컬 이펙트 노래방")), A(IM_COL32(170, 170, 178, 255)));
    }
}

// ---------------------------------------------------------------- 노래 중 위쪽 막대
static void topBar(ImDrawList* dl, ImVec2 o, float W, float H, float al, const SongInfo& si) {
    auto A = [&](ImU32 c) { return alpha(c, al); };
    const float y0 = o.y + H * 0.038f, h = H * 0.064f, fs = H * 0.033f;
    const ImVec2 l0(o.x + W * 0.04f, y0), l1(o.x + W * 0.158f, y0 + h);
    dl->AddRectFilled(l0, l1, A(IM_COL32(226, 226, 232, 240)));
    const ImVec2 nc(l1.x - h * 0.42f, y0 + h / 2);
    {   // '현재곡': 음표 동그라미 앞까지 들어가게 (긴 언어는 글자를 줄임)
        const float room = nc.x - h * 0.3f - (l0.x + W * 0.012f);
        float lf = fs; const float tw = FB->CalcTextSizeA(lf, FLT_MAX, 0, T("현재곡")).x;
        if (tw > room) lf *= room / tw;
        dl->AddText(FB, lf, ImVec2(l0.x + W * 0.012f, y0 + (h - lf) / 2 - lf * 0.05f), A(IM_COL32(30, 30, 36, 255)), T("현재곡"));
    }
    dl->AddCircleFilled(nc, h * 0.25f, A(IM_COL32(30, 30, 36, 255)));
    dl->AddText(FB, h * 0.34f, ImVec2(nc.x - h * 0.1f, nc.y - h * 0.19f), A(IM_COL32_WHITE), "♪");
    const ImVec2 r0(l1.x, y0), r1(o.x + W * 0.85f, y0 + h);
    dl->AddRectFilled(r0, r1, A(IM_COL32(24, 24, 32, 175)));
    float x = r0.x + W * 0.016f; const float ty = y0 + (h - fs) / 2 - fs * 0.05f;
    ImFont* tf = fontFor(si.title, false);
    const float room = r1.x - x - W * 0.01f;
    const std::string art = si.artist.empty() ? std::string() : " - " + si.artist;
    ImFont* af = fontFor(si.artist, false);
    const float aw = std::min(room * 0.45f, af->CalcTextSizeA(fs, FLT_MAX, 0, art.c_str()).x);
    const std::string tt = clip(tf, fs, room - aw, si.title);
    dl->AddText(tf, fs, ImVec2(x, ty), A(IM_COL32(246, 246, 250, 255)), tt.c_str());
    x += tf->CalcTextSizeA(fs, FLT_MAX, 0, tt.c_str()).x;
    if (!art.empty()) dl->AddText(af, fs, ImVec2(x, ty), A(IM_COL32(120, 232, 120, 255)), clip(af, fs, aw, art).c_str());
    if (al > 0.5f && g.song.loaded && g.song.queueId >= 0) {   // 현재곡 막대를 누르면 곡 정보 고치기
        ImGui::SetCursorScreenPos(r0);
        ImGui::InvisibleButton("##tjsongmeta", ImVec2(r1.x - r0.x, r1.y - r0.y));
        if (ImGui::IsItemHovered()) {
            dl->AddRect(r0, r1, A(IM_COL32(255, 255, 255, 60)), 0, 0, 1.0f);
            DrawIcon(dl, IC_EDIT, ImVec2(r1.x - h * 0.5f, y0 + h / 2), h * 0.22f, A(IM_COL32(230, 230, 240, 220)));
            ImGui::SetTooltip(T("눌러서 곡 정보(제목·가수) 고치기"));
        }
        if (ImGui::IsItemClicked()) metaed::openFor(g.song.queueId);
    }
    // 오른쪽: 녹음 중
    const float ss = H * 0.026f;
    if (g.recording) {
        const float blink = 0.6f + 0.4f * std::sin((float)act::now() * 5);
        dl->AddCircleFilled(ImVec2(o.x + W * 0.965f - ss * 0.5f, y0 + h + ss * 1.2f), ss * 0.42f, A(IM_COL32(255, 60, 60, (int)(255 * blink))));
        const float w = FB->CalcTextSizeA(ss, FLT_MAX, 0, "REC").x;
        dl->AddText(FB, ss, ImVec2(o.x + W * 0.965f - ss * 1.3f - w, y0 + h + ss * 0.7f), A(IM_COL32_WHITE), "REC");
    }
}

// ---------------------------------------------------------------- 점수 줄 + 음정 레인
static void scoreRow(ImDrawList* dl, ImVec2 o, float W, float H, float al) {
    auto A = [&](ImU32 c) { return alpha(c, al); };
    const float y0 = o.y + H * 0.205f, h = H * 0.048f;
    // 왼쪽 표시
    {
        const float s1 = H * 0.05f, s2 = H * 0.022f, x = o.x + W * 0.035f;
        const int v0 = dl->VtxBuffer.Size;
        const char* l1 = T("실시간");
        const char* l2 = T("채점");
        outlinedText(dl, FB, s1, ImVec2(x, y0 - s1 * 0.55f), l1, IM_COL32(150, 235, 255, 255), IM_COL32(10, 40, 90, 255), s1 * 0.06f, al);
        outlinedText(dl, FB, s1, ImVec2(x + s1 * 0.6f, y0 + s1 * 0.45f), l2, IM_COL32(150, 235, 255, 255), IM_COL32(10, 40, 90, 255), s1 * 0.06f, al);
        if (g.lang != LANG_EN) {   // 작은 영어 꼬리표 (영어 화면에서는 같은 말이라 뺌) — 각 줄 글자 바로 뒤에
            const float w1 = std::max(FB->CalcTextSizeA(s1, FLT_MAX, 0, l1).x, s1 * 0.6f + FB->CalcTextSizeA(s1, FLT_MAX, 0, l2).x), w2 = w1;
            outlinedText(dl, FB, s2, ImVec2(x + w1 + s2 * 0.5f, y0 - s1 * 0.25f), "LIVE", IM_COL32_WHITE, IM_COL32(10, 40, 90, 255), s2 * 0.08f, al);
            outlinedText(dl, FB, s2, ImVec2(x + w2 + s2 * 0.5f, y0 + s1 * 0.75f), "SCORE", IM_COL32_WHITE, IM_COL32(10, 40, 90, 255), s2 * 0.08f, al);
        }
        shearSince(dl, v0, y0 + s1 * 0.5f, 0.18f);
    }
    // SCORE 상자
    const ImVec2 b0(o.x + W * 0.262f, y0), b1(o.x + W * 0.408f, y0 + h);
    dl->AddRectFilled(b0, b1, A(IM_COL32(250, 250, 252, 235)));
    {
        const float ss = h * 0.36f, ns = h * 0.82f;
        const int v0 = dl->VtxBuffer.Size;
        dl->AddText(FB, ss, ImVec2(b0.x + h * 0.25f, b0.y + h * 0.36f), A(IM_COL32(40, 40, 50, 255)), "SCORE");
        char sb[256]; snprintf(sb, sizeof sb, "%.2f", g.scorer.liveScore(g.scoreMode));
        const float nw = FB->CalcTextSizeA(ns, FLT_MAX, 0, sb).x;
        dl->AddText(FB, ns, ImVec2(b1.x - h * 0.3f - nw, b0.y + (h - ns) / 2 - ns * 0.06f), A(IM_COL32(0, 132, 156, 255)), sb);
        shearSince(dl, v0, b0.y + h / 2, 0.15f);
    }
    // 판정 막대
    const ImVec2 g0(o.x + W * 0.412f, y0), g1(o.x + W * 0.745f, y0 + h);
    dl->AddRectFilled(g0, g1, A(IM_COL32(24, 28, 40, 170)));
    const float since = (float)(act::now() - J.gradeAt);
    const int lit = (J.lastGrade >= 0 && since < 0.9f) ? J.lastGrade : -1;
    const float cellW = (g1.x - g0.x) / 5.6f;
    float cx = g0.x + h * 0.15f;
    for (int i = 0; i < 5; ++i) {
        const float w = i == 0 ? cellW * 1.6f : cellW;
        const float fs = h * (i == 0 ? 0.5f : 0.4f);
        const int v0 = dl->VtxBuffer.Size;
        if (i == lit) {
            const float pop = 1.0f - std::clamp(since / 0.9f, 0.0f, 1.0f) * 0.4f;
            dl->AddRectFilledMultiColor(ImVec2(cx, y0 + h * 0.12f), ImVec2(cx + w - h * 0.1f, y0 + h * 0.88f), A(gradeCol(i, (int)(255 * pop))), A(gradeCol(i, (int)(255 * pop))),
                                        A(gradeCol(i, (int)(150 * pop))), A(gradeCol(i, (int)(150 * pop))));
        }
        textC(dl, FB, fs, cx + (w - h * 0.1f) / 2, y0 + (h - fs) / 2 - fs * 0.05f, kGrade[i], i == lit ? A(IM_COL32_WHITE) : A(IM_COL32(140, 140, 150, 200)));
        shearSince(dl, v0, y0 + h / 2, 0.16f);
        cx += w;
    }
    // 콤보
    {
        char cb[256]; snprintf(cb, sizeof cb, "%03d", std::min(g.scorer.combo, 999));
        const float ns = H * 0.07f, ls = H * 0.034f, x = o.x + W * 0.77f, y = y0 + h / 2 - ns * 0.6f;
        const int v0 = dl->VtxBuffer.Size;
        outlinedText(dl, FB, ns, ImVec2(x, y), cb, IM_COL32(255, 140, 0, 255), IM_COL32(70, 26, 0, 255), ns * 0.06f, al);
        dl->PushClipRect(ImVec2(x - ns, y), ImVec2(x + ns * 3, y + ns * 0.62f), true);   // 위쪽 절반은 노랑 → 그라데이션처럼
        dl->AddText(FB, ns, ImVec2(x, y), A(IM_COL32(255, 214, 40, 255)), cb);
        dl->PopClipRect();
        const float nw = FB->CalcTextSizeA(ns, FLT_MAX, 0, cb).x;
        outlinedText(dl, FB, ls, ImVec2(x + nw + ls * 0.2f, y + ns * 0.5f), "COMBO", IM_COL32_WHITE, IM_COL32(40, 30, 20, 255), ls * 0.07f, al);
        shearSince(dl, v0, y + ns / 2, 0.16f);
    }
}

static void pitchLane(ImDrawList* dl, ImVec2 o, float W, float H, float al) {
    auto A = [&](ImU32 c) { return alpha(c, al); };
    const float y0 = o.y + H * 0.262f, y1 = o.y + H * 0.598f;
    dl->AddRectFilled(ImVec2(o.x, y0), ImVec2(o.x + W, y1), A(IM_COL32(30, 40, 60, 92)));
    dl->AddLine(ImVec2(o.x, y0), ImVec2(o.x + W, y0), A(IM_COL32(255, 255, 255, 40)), 1.0f);
    dl->AddLine(ImVec2(o.x, y1), ImVec2(o.x + W, y1), A(IM_COL32(255, 255, 255, 40)), 1.0f);
    const float headX = o.x + W * 0.333f;
    const double now = g.pitchNow, past = 3.6;
    // 세로 범위: 최근 음정 중심 ± 8반음
    static float center = 62;
    float acc = 0; int cnt = 0;
    for (auto it = g.pitch.rbegin(); it != g.pitch.rend() && now - it->t < 5.0; ++it) if (it->inMidi > 0 && it->levelDb > -45) { acc += it->inMidi; ++cnt; }
    if (cnt > 20) center += (acc / cnt - center) * 0.03f;
    const float range = 16.0f, lo = center - range / 2, rowH = (y1 - y0) / range;
    auto yOf = [&](float m) { return y1 - (m - lo + 0.5f) * rowH; };
    auto xOf = [&](double t) { return headX - (float)((now - t) / past) * (headX - o.x); };
    dl->PushClipRect(ImVec2(o.x, y0), ImVec2(o.x + W, y1), true);
    for (int m = (int)std::floor(lo); m <= (int)std::ceil(lo + range); ++m)
        if (g.songScale.contains(m)) dl->AddLine(ImVec2(o.x, yOf((float)m)), ImVec2(o.x + W, yOf((float)m)), A(IM_COL32(255, 255, 255, ((m % 12) + 12) % 12 == g.songScale.root ? 22 : 9)), 1.0f);
    const float bh = std::max(4.0f, std::min(rowH * 0.78f, H * 0.024f));
    auto bar = [&](float xa, float xb, float yc, ImU32 col, float glow) {
        if (xb < o.x || xa > o.x + W || xb - xa < 1) return;
        const ImVec2 a(xa, yc - bh / 2), b(xb, yc + bh / 2);
        if (glow > 0) dl->AddRectFilled(ImVec2(a.x - bh * 0.4f, a.y - bh * 0.4f), ImVec2(b.x + bh * 0.4f, b.y + bh * 0.4f), (col & 0x00FFFFFF) | ((ImU32)(70 * glow * al) << 24), bh * 0.9f);
        dl->AddRectFilled(a, b, A(col), bh * 0.25f);
        dl->AddRectFilledMultiColor(ImVec2(a.x + 1, a.y + 1), ImVec2(b.x - 1, a.y + bh * 0.42f), A(IM_COL32(255, 255, 255, 120)), A(IM_COL32(255, 255, 255, 120)), 0, 0);
        dl->AddRect(a, b, A(IM_COL32(0, 30, 50, 120)), bh * 0.25f, 0, 1.0f);
    };
    for (const auto& n : J.notes) {
        if (now - n.t1 > past + 0.5) continue;
        bar(xOf(n.t0), xOf(n.t1), yOf((float)std::lround(n.midi)), gradeCol(n.grade), n.grade <= 1 ? 0.6f : 0.0f);
    }
    if (J.inSeg && J.n > 0) bar(xOf(J.s0), headX, yOf((float)std::lround(J.sum / J.n)), IM_COL32(170, 240, 255, 255), 1.0f);
    // 재생 위치 선 + 지금 음정 빛
    dl->AddLine(ImVec2(headX, y0), ImVec2(headX, y1), A(IM_COL32(255, 255, 255, 210)), std::max(1.5f, H * 0.0022f));
    const float cur = g.voice ? g.voice->meters.lastMidi.load() : 0.0f;
    if (cur > 0 && g.song.playing) {
        const ImVec2 c(headX, yOf(cur));
        for (int i = 4; i >= 1; --i) dl->AddCircleFilled(c, bh * 0.45f * i, A(IM_COL32(80, 180, 255, 34)), 32);
        dl->AddCircleFilled(c, bh * 0.5f, A(IM_COL32(235, 250, 255, 255)), 24);
        dl->AddRectFilledMultiColor(ImVec2(c.x - W * 0.04f, c.y - bh * 0.25f), ImVec2(c.x, c.y + bh * 0.25f), 0, A(IM_COL32(140, 210, 255, 200)), A(IM_COL32(140, 210, 255, 200)), 0);
    }
    dl->PopClipRect();
}

// ---------------------------------------------------------------- 점수 화면
static void finalScreen(ImDrawList* dl, ImVec2 o, float W, float H) {
    const float t = (float)(act::now() - FIN.at);
    if (t > 7.0f) { FIN.show = false; return; }
    const float al = std::clamp(t / 0.4f, 0.0f, 1.0f) * std::clamp((7.0f - t) / 0.5f, 0.0f, 1.0f);
    if (al <= 0) return;
    auto A = [&](ImU32 c) { return alpha(c, al); };
    dl->AddRectFilled(o, ImVec2(o.x + W, o.y + H), A(IM_COL32(8, 4, 20, 190)));
    const float cx = o.x + W / 2;
    const float shown = FIN.score * std::clamp((t - 0.3f) / 1.4f, 0.0f, 1.0f);
    char sb[256]; snprintf(sb, sizeof sb, "%d", (int)std::lround(shown));
    const float ns = H * 0.30f;
    const float nw = FB->CalcTextSizeA(ns, FLT_MAX, 0, sb).x;
    const float ls = H * 0.045f;
    textC(dl, FB, ls, cx, o.y + H * 0.16f, "SCORE", A(IM_COL32(150, 220, 255, 255)));
    const int v0 = dl->VtxBuffer.Size;
    outlinedText(dl, FB, ns, ImVec2(cx - nw / 2, o.y + H * 0.22f), sb, IM_COL32(255, 255, 255, 255), IM_COL32(20, 50, 140, 255), ns * 0.035f, al);
    dl->AddText(FB, ls * 1.4f, ImVec2(cx + nw / 2 + ls * 0.3f, o.y + H * 0.22f + ns * 0.72f), A(IM_COL32(255, 255, 255, 220)), T("점"));
    shearSince(dl, v0, o.y + H * 0.37f, 0.1f);
    if (t > 1.7f) {
        const char* msg = FIN.score >= 95 ? T("완벽한 무대였어요!") : FIN.score >= 85 ? T("훌륭해요!") : FIN.score >= 70 ? T("좋아요!") : T("다음엔 더 잘할 수 있어요");
        const float ms = H * 0.05f;
        const float mw = FB->CalcTextSizeA(ms, FLT_MAX, 0, msg).x;
        outlinedText(dl, FB, ms, ImVec2(cx - mw / 2, o.y + H * 0.58f), msg, IM_COL32(255, 220, 60, 255), IM_COL32(80, 30, 0, 255), ms * 0.06f, al);
        char st[256];
        snprintf(st, sizeof st, T("박자 %d%%     음정 %d%%     부른 줄 %d%%     최대 콤보 %d"), (int)std::lround(FIN.timing * 100), (int)std::lround(FIN.pitch * 100),
                 (int)std::lround(FIN.lines * 100), FIN.maxCombo);
        textC(dl, F, H * 0.03f, cx, o.y + H * 0.69f, st, A(IM_COL32(230, 230, 240, 255)));
        std::string cnt;
        for (int i = 0; i < 5; ++i) { char b[256]; snprintf(b, sizeof b, "%s%s %d", i ? "   " : "", kGrade[i], FIN.counts[i]); cnt += b; }
        textC(dl, F, H * 0.024f, cx, o.y + H * 0.745f, cnt, A(IM_COL32(170, 170, 185, 255)));
    }
}

// ---------------------------------------------------------------- 큰 알림 (키·템포 변경)
static std::string bigMsg; static double bigAt = -10;
static void bigNotice(ImDrawList* dl, ImVec2 o, float W, float H) {
    const float t = (float)(act::now() - bigAt);
    if (t > 1.6f || bigMsg.empty()) return;
    const float al = std::clamp((1.6f - t) / 0.4f, 0.0f, 1.0f);
    const float s0 = H * 0.075f * (1.0f + 0.15f * std::max(0.0f, 0.2f - t) / 0.2f);
    float s = s0;
    float w = FB->CalcTextSizeA(s, FLT_MAX, 0, bigMsg.c_str()).x;
    if (w > W * 0.55f) { s *= W * 0.55f / w; w = W * 0.55f; }   // 긴 안내는 줄여서
    const ImVec2 c(o.x + W / 2, o.y + H * 0.40f);
    dl->AddRectFilled(ImVec2(c.x - w / 2 - s * 0.6f, c.y - s * 0.75f), ImVec2(c.x + w / 2 + s * 0.6f, c.y + s * 0.75f), alpha(IM_COL32(10, 10, 30, 200), al), s * 0.3f);
    outlinedText(dl, FB, s, ImVec2(c.x - w / 2, c.y - s * 0.62f), bigMsg.c_str(), IM_COL32(255, 230, 80, 255), IM_COL32(60, 30, 0, 255), s * 0.05f, al);
}

// ---------------------------------------------------------------- 조작 막대 (화면 맨 아래 고정)
static float barHeight() { return px(62); }
static float gTjBarVis = 1.0f;   // 조작 막대가 보이는 정도 (자동 숨김)
static float io_mouseX() { return ImGui::GetIO().MousePos.x; }
static void controls(float W, float H, float slide) {   // slide: 0 = 다 보임, 1 = 화면 아래로 숨음
    const float bh = barHeight(), y0 = H - bh + slide * (bh + px(14));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(0, y0), ImVec2(W, H), IM_COL32(8, 8, 12, 238));
    // 진행 막대 (맨 위 테두리) — 클릭·끌어서 재생 위치 이동
    float prog = g.song.loaded && g.song.lenSec > 0 ? (float)std::clamp(g.song.posSec / g.song.lenSec, 0.0, 1.0) : 0.0f;
    static bool seekDrag = false; static float seekN = 0;
    bool seekHov = false;
    {
        ImGui::SetCursorScreenPos(ImVec2(0, y0 - px(9)));
        ImGui::BeginDisabled(!g.song.loaded || g.song.lenSec <= 0);
        ImGui::InvisibleButton("##tjseek", ImVec2(W, px(20)));
        ImGui::EndDisabled();
        seekHov = ImGui::IsItemHovered();
        if (ImGui::IsItemActive()) { seekDrag = true; seekN = std::clamp(io_mouseX() / std::max(1.0f, W), 0.0f, 1.0f); }
        if (seekDrag && !ImGui::IsItemActive()) { seekDrag = false; if (g.song.loaded) act::seek(seekN * g.song.lenSec); }
        if (seekDrag) prog = seekN;
    }
    const bool seekBig = seekHov || seekDrag;
    const float th = seekBig ? px(6) : px(3);
    dl->AddRectFilled(ImVec2(0, y0), ImVec2(W, y0 + th), IM_COL32(255, 255, 255, seekBig ? 60 : 34));
    if (g.song.loaded && g.song.procProgress < 0.999f) dl->AddRectFilled(ImVec2(0, y0), ImVec2(W * g.song.procProgress, y0 + th), IM_COL32(255, 255, 255, 70));
    dl->AddRectFilled(ImVec2(0, y0), ImVec2(W * prog, y0 + th), IM_COL32(90, 200, 255, 230));
    if (seekBig && g.song.loaded) {
        const float kx = W * prog;
        dl->AddCircleFilled(ImVec2(kx, y0 + th / 2), px(8), IM_COL32(255, 255, 255, 255));
        dl->AddCircleFilled(ImVec2(kx, y0 + th / 2), px(4), IM_COL32(90, 200, 255, 255));
        // 마우스 위치(끄는 중엔 그 위치)의 시각 말풍선
        const float n = seekDrag ? seekN : std::clamp(io_mouseX() / std::max(1.0f, W), 0.0f, 1.0f);
        const int sec = (int)(n * g.song.lenSec);
        char tb[256]; snprintf(tb, sizeof tb, "%d:%02d", sec / 60, sec % 60);
        FontScope fb(FB, 13.0f);
        const ImVec2 ts = ImGui::CalcTextSize(tb);
        const float bx = std::clamp(W * n - ts.x / 2 - px(8), px(4), W - ts.x - px(20)), byy = y0 - px(14) - ts.y - px(8);
        ImDrawList* fg = ImGui::GetForegroundDrawList();
        fg->AddRectFilled(ImVec2(bx, byy), ImVec2(bx + ts.x + px(16), byy + ts.y + px(8)), IM_COL32(10, 12, 20, 235), px(6));
        fg->AddText(ImVec2(bx + px(8), byy + px(4)), IM_COL32(255, 255, 255, 255), tb);
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    FontScope f(F, 13.5f);
    const float by = y0 + (bh - px(38)) / 2 + px(2);
    // 왼쪽: 시간
    {
        auto mmss = [](double t) { char b[256]; const int s = (int)std::max(0.0, t); snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60); return std::string(b); };
        const std::string tt = g.song.loaded ? mmss(seekDrag ? seekN * g.song.lenSec : g.song.posSec) + " / " + mmss(g.song.lenSec) : std::string("-:-- / -:--");
        FontScope fb(FB, 14.0f);
        const ImVec2 ts = ImGui::CalcTextSize(tt.c_str());
        dl->AddText(ImVec2(px(22), y0 + (bh - ts.y) / 2 + px(1)), C_TEXT, tt.c_str());
    }
    // 가운데: 재생 · 다음 · 키 · 템포 · 녹화
    const float groupW = px(38 + 6 + 38 + 6 + 38 + 22 + 38 + 6 + 84 + 6 + 38 + 22 + 30 + 38 + 40 + 38 + 22 + 40 + 38 + 52 + 38 + 22 + 38);
    const float rightW = px(96 + 8 + 116 + 8 + 96 + 8 + 110) + px(22);
    const float gx = std::clamp((W - groupW) / 2, px(130), std::max(px(130), W - rightW - px(20) - groupW));
    ImGui::SetCursorScreenPos(ImVec2(gx, by));
    if (IconButton("tjplay", g.song.playing ? IC_PAUSE : IC_PLAY, 38, true, T("재생 / 일시정지 (Space)"))) act::togglePlay();
    ImGui::SameLine(0, px(6));
    if (IconButton("tjprev", IC_PREV, 38, false, T("이전 곡 (P) · 3초 넘게 재생했으면 처음부터"))) act::prevSong();
    ImGui::SameLine(0, px(6));
    if (IconButton("tjnext", IC_NEXT, 38, false, T("다음 곡 (N)"))) act::nextSong();
    ImGui::SameLine(0, px(22));
    ImGui::BeginDisabled(!g.song.loaded);
    if (IconButton("tjbarp", IC_BARPREV, 38, false, T("한 소절 뒤로 ( , )"))) jumpBar(-1);
    ImGui::SameLine(0, px(6));
    if (Button(T("간주 점프"), false, 84, 38)) jumpInterlude();
    ImGui::SetItemTooltip(T("간주 점프 (J) — 전주·간주·후주를 건너뜀"));
    ImGui::SameLine(0, px(6));
    if (IconButton("tjbarn", IC_BARNEXT, 38, false, T("한 소절 앞으로 ( . )"))) jumpBar(+1);
    ImGui::EndDisabled();
    auto label = [&](const char* s, float w) {
        ImGui::SameLine(0, px(22));
        const ImVec2 p = ImGui::GetCursorScreenPos(); const ImVec2 ts = ImGui::CalcTextSize(s);
        dl->AddText(ImVec2(p.x + (px(w) - ts.x) / 2, by + (px(38) - ts.y) / 2), C_DIM, s);
        ImGui::Dummy(ImVec2(px(w), px(38))); ImGui::SameLine(0, 0);
    };
    auto value = [&](const char* s, float w) {
        ImGui::SameLine(0, 0);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        FontScope fb(FB, 14.5f); const ImVec2 ts = ImGui::CalcTextSize(s);
        dl->AddText(ImVec2(p.x + (px(w) - ts.x) / 2, by + (px(38) - ts.y) / 2), C_WHITE, s);
        ImGui::Dummy(ImVec2(px(w), px(38))); ImGui::SameLine(0, 0);
    };
    label(T("키"), 30);
    if (IconButton("tjk-", IC_MINUS, 38, false, T("키 내리기 (↓)"))) act::setKeyTempo(std::max(-12, g.song.mrKey - 1), g.song.tempo);
    { char b[256]; snprintf(b, sizeof b, "%+d", g.song.mrKey); value(b, 40); }
    if (IconButton("tjk+", IC_PLUS, 38, false, T("키 올리기 (↑)"))) act::setKeyTempo(std::min(12, g.song.mrKey + 1), g.song.tempo);
    label(T("템포"), 40);
    if (IconButton("tjt-", IC_MINUS, 38, false, T("느리게"))) act::setKeyTempo(g.song.mrKey, std::max(0.5f, g.song.tempo - 0.05f));
    { char b[256]; snprintf(b, sizeof b, "%d%%", (int)std::lround(g.song.tempo * 100)); value(b, 52); }
    if (IconButton("tjt+", IC_PLUS, 38, false, T("빠르게"))) act::setKeyTempo(g.song.mrKey, std::min(1.5f, g.song.tempo + 0.05f));
    ImGui::SameLine(0, px(22));
    if (IconButton("tjrec", IC_REC, 38, g.recording, g.recording ? T("녹화 멈추기 (R)") : T("녹화 시작 (R)"))) act::toggleRecord();
    // 오른쪽: 가사 편집 · 나가기
    const float rw = px(96 + 8 + 116 + 8 + 96 + 8 + 110);
    ImGui::SetCursorScreenPos(ImVec2(W - px(22) - rw, by));
    if (Button(g.tj.lyricsOn ? T("가사 켜짐  L") : T("가사 꺼짐  L"), g.tj.lyricsOn, 96, 38)) { g.tj.lyricsOn = !g.tj.lyricsOn; }
    ImGui::SetItemTooltip(T("노래방 모드에서 싱크 가사 보이기/숨기기 (L)\n영상만 보고 싶을 때 끄세요"));
    ImGui::SameLine(0, px(8));
    if (Button(g.tj.liveScore ? T("채점 켜짐  S") : T("채점 꺼짐  S"), g.tj.liveScore, 116, 38)) toggleTjLiveScore();
    ImGui::SetItemTooltip(T("실시간 채점 켜기/끄기 (S)"));
    ImGui::SameLine(0, px(8));
    ImGui::BeginDisabled(!g.song.loaded);
    if (Button(T("가사 편집"), false, 96, 38)) lyed::openEditor();
    ImGui::EndDisabled();
    ImGui::SameLine(0, px(8));
    if (Button(T("나가기  Esc"), true, 110, 38)) act::setTjMode(false);
}

#include "gui_js.inl"

}  // namespace tjm

// 노래방 모드 전체 화면
static void DrawTJMode() {
    using namespace tjm;
    ImGuiIO& io = ImGui::GetIO();
    const float W = io.DisplaySize.x, H = io.DisplaySize.y;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 0, 0, 255));
    ImGui::Begin("tjmode", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PushFont(F, 14.5f * S);
    // 키보드 (가사 편집 중에는 편집기가 키를 씀)
    Shortcuts();
    if (!lyed::open && !io.WantTextInput) {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_F11, false)) act::setTjMode(false);
        if (g.song.loaded && ImGui::IsKeyPressed(ImGuiKey_UpArrow)) act::setKeyTempo(std::min(12, g.song.mrKey + 1), g.song.tempo);
        if (g.song.loaded && ImGui::IsKeyPressed(ImGuiKey_DownArrow)) act::setKeyTempo(std::max(-12, g.song.mrKey - 1), g.song.tempo);
    }
    // 키·템포 변경 알림 (노래방 모드에 막 들어온 프레임은 기준만 잡음)
    static int lastKey = 0; static float lastTempo = 1.0f; static int lastSong = -2;
    static int prevFinal = -1, lastFrame = -10;
    const bool entered = ImGui::GetFrameCount() - lastFrame > 1;
    lastFrame = ImGui::GetFrameCount();
    if (entered) { lastSong = -2; prevFinal = g.finalScore; }
    if (g.song.queueId != lastSong) { lastSong = g.song.queueId; lastKey = g.song.mrKey; lastTempo = g.song.tempo; }
    if (g.song.mrKey != lastKey) {
        char b[256];
        if (g.song.mrKey == 0) snprintf(b, sizeof b, T("원래 키"));
        else snprintf(b, sizeof b, T("%s %d  키"), g.song.mrKey > 0 ? "♯" : "♭", std::abs(g.song.mrKey));
        bigMsg = b; bigAt = act::now(); lastKey = g.song.mrKey;
    }
    if (std::fabs(g.song.tempo - lastTempo) > 0.001f) {
        char b[256]; snprintf(b, sizeof b, T("템포 %d%%"), (int)std::lround(g.song.tempo * 100));
        bigMsg = b; bigAt = act::now(); lastTempo = g.song.tempo;
    }
    // 판정 갱신 + 끝난 곡 점수 잡기
    J.feed();
    TT.feed();
    // 판정 표시 (PERFECT~BAD): 박자 채점의 가사 단위 판정
    for (const auto& e : g.scorer.takeEvents()) { J.lastGrade = e.grade; J.gradeAt = act::now(); }
    const bool js = g.lyrics.style == 3;   // JS 가사 스타일 → JS 화면 (제목 화면·가사 화면, 모든 언어)
    const bool jsHud = jsStyle();          // JS 채점 화면(音程·こぶし…)·점수 화면은 일본어 화면일 때만, 다른 언어는 TJ 채점 화면
    if (g.finalScore >= 0 && prevFinal < 0) {
        FIN.show = true; FIN.at = act::now(); FIN.score = g.finalScore; FIN.timing = g.finalTiming; FIN.pitch = g.finalPitch; FIN.lines = g.finalLines;
        FIN.maxCombo = g.scorer.maxCombo; for (int i = 0; i < 5; ++i) FIN.counts[i] = g.scorer.counts[i];
        for (int i = 0; i < 3; ++i) FIN.tech[i] = TT.counts[i];
        FIN.jsScore = jsScore(g.finalScoreF, FIN.tech);
    }
    prevFinal = g.finalScore;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 o(0, 0);
    background(dl, o, ImVec2(W, H), W, H);
    const SongInfo si = songInfo();

    auto card = [&](float al, const SongInfo& s, const std::string& tag, bool loading, bool idle = false) {
        if (js) jsTitleCard(dl, o, W, H, al, s, tag, loading, idle); else titleCard(dl, o, W, H, al, s, tag, loading, idle);
    };
    bool drawLyricsTop = false;
    float tjLyricsA = 1.0f;
    if (!g.song.loaded) {
        // 곡이 없거나 불러오는 중: 제목 카드
        SongInfo s2 = si;
        if (g.song.loading) {
            s2.title = g.song.title.empty() ? g.song.loadMsg : cleanTitle(g.song.title, true);
            std::lock_guard<std::mutex> lk(g.qmx);
            for (auto& q : g.queue) if (q.st == QueueItem::Downloading || q.st == QueueItem::Waiting) { if (s2.title.empty()) s2.title = q.title; break; }
            card(1.0f, s2, g.song.loadMsg, true);
        } else {
            bool downloading = false; std::string dlTitle, dlStage; float prog = 0;
            {
                std::lock_guard<std::mutex> lk(g.qmx);
                for (auto& q : g.queue) if (q.st == QueueItem::Downloading) { downloading = true; dlTitle = q.title; dlStage = q.stage; prog = q.progress; break; }
            }
            if (downloading) {
                s2.title = dlTitle; s2.artist.clear(); s2.source = "YouTube";
                char b[256]; snprintf(b, sizeof b, "%s  %d%%", dlStage.empty() ? T("받는 중") : dlStage.c_str(), (int)std::lround(prog * 100));
                card(1.0f, s2, b, true);
            } else {
                s2.title = T("노래할 곡을 골라 주세요"); s2.artist.clear(); s2.source.clear(); s2.number = 0;
                card(1.0f, s2, T("일반 화면에서 곡을 추가하면 여기서 바로 시작합니다"), true, true);
            }
        }
    } else {
        // 제목 카드 시간: 첫 가사 몇 초 전까지 (최소 6초, 최대 14초)
        auto Ld = g.lyrics.data;
        double firstT = 1e9;
        if (Ld && Ld->synced) for (auto& l : Ld->lines) if (!l.text.empty()) { firstT = l.t + g.lyrics.offset; break; }
        const double cardEnd = std::clamp(firstT - 3.0, 6.0, 14.0);
        const double pos = g.song.posSec;
        // 가사가 곡 시작 5초 안에 나오는 곡은 제목 카드 없이 바로 가사 화면
        const bool quickStart = firstT <= 5.0;
        const float cardA = quickStart ? 0.0f : (float)std::clamp((cardEnd - pos) / 0.6, 0.0, 1.0);
        const float hudA = 1.0f - cardA;
        if (hudA > 0.01f) {
            if (!js) topBar(dl, o, W, H, hudA, si);   // JS 화면은 현재곡 막대 없음
            if (g.tj.liveScore) {   // 실시간 채점 (기본 꺼짐, S 키) — 꺼도 판정은 계속 모아 곡 끝 점수 화면에 씀
                if (jsHud) jsScoreHud(dl, o, W, H, hudA);
                else {
                    pitchLane(dl, o, W, H, hudA);
                    scoreRow(dl, o, W, H, hudA);   // 음정 칸 위에 그려서 '실시간 채점' 글자가 가려지지 않게
                }
            }
            // 간주 표시
            if (Ld && Ld->synced) {
                const double t = pos - g.lyrics.offset;
                const LyLine* prev = nullptr; const LyLine* next = nullptr;
                for (auto& l : Ld->lines) { if (l.text.empty()) continue; if (l.t <= t) prev = &l; else { next = &l; break; } }
                if (prev && next && t > prev->wipeEnd + 2.5 && next->t - t > 6.0) {
                    char b[256]; snprintf(b, sizeof b, T("♪ 간주 중  %d초 ♪"), (int)std::ceil(next->t - t));
                    const float s = H * 0.04f, w = FB->CalcTextSizeA(s, FLT_MAX, 0, b).x;
                    // 위 가사 줄(큰 가사·후리가나 포함) 바로 위에 — 가사와 겹치지 않게
                    const float lyTop = gTjLyricsTop > 0 ? gTjLyricsTop : H * 0.60f;
                    const float y = std::max(H * 0.16f, std::min(H * 0.635f, lyTop - s * 1.9f));
                    outlinedText(dl, FB, s, ImVec2(W / 2 - w / 2, y), b, IM_COL32(255, 255, 255, 255), js ? IM_COL32(16, 16, 20, 255) : IM_COL32(18, 30, 92, 255), s * (js ? 0.09f : 0.06f), hudA);
                }
            }
        }
        card(cardA, si, std::string(), false);
        drawLyricsTop = hudA > 0.01f;
        // 가사는 제목 카드가 사라지기 시작할 때부터 1초 동안 서서히 나타남
        tjLyricsA = quickStart ? 1.0f : smooth01((float)((pos - (cardEnd - 0.6)) / 1.0));
    }
    bigNotice(dl, o, W, H);
    if (g.tj.lyricsOn && !FIN.show) SyncGuideCard(W / 2, H * 0.085f, std::min(W * 0.9f, px(900)));   // 첫 소절 싱크 안내 (현재곡 막대 아래)
    // 가사는 맨 앞 레이어: 음정 레인·알림 위에 그리고, 위로 넘치는 3단(후리가나·독음) 줄도 잘리지 않게
    if (drawLyricsTop && g.tj.lyricsOn) {
        ImGui::SetCursorScreenPos(ImVec2(0, 0));
        const int v0 = dl->VtxBuffer.Size;
        DrawLyrics(ImVec2(0, H * 0.60f), ImVec2(W, H - barHeight()), true, true);
        fadeVtx(dl, v0, tjLyricsA);
    }
    if (FIN.show) { if (jsHud) jsFinalScreen(dl, o, W, H); else finalScreen(dl, o, W, H); }
    // 조작 막대 (맨 아래 고정): 5초 동안 가만히 있으면 아래로 스르르 숨고, 커서를 화면 아래쪽에 대면 다시 올라옴
    static double lastMove = -10;
    if (io.MouseDelta.x != 0 || io.MouseDelta.y != 0 || ImGui::IsMouseClicked(0)) lastMove = act::now();
    {
        static double barActive = 0, lastT = 0; static float barVis = 1.0f; static bool barShown = true;
        const double now = act::now();
        const float dt = (float)std::clamp(now - lastT, 0.0, 0.25); lastT = now;
        const bool mouseIn = io.MousePos.x >= 0 && io.MousePos.y >= 0 && io.MousePos.x <= W && io.MousePos.y <= H;
        const bool nearBottom = mouseIn && io.MousePos.y > H - barHeight() - px(80);
        const bool moved = io.MouseDelta.x != 0 || io.MouseDelta.y != 0 || ImGui::IsMouseClicked(0);
        const bool busy = lyed::open || metaed::id >= 0 || !g.song.loaded || FIN.show || ImGui::IsAnyItemActive();
        if (nearBottom || busy || (moved && barShown)) barActive = now;   // 보이는 동안은 마우스를 움직이면 계속 보임
        barShown = now - barActive < 5.0;
        barVis += ((barShown ? 1.0f : 0.0f) - barVis) * std::min(1.0f, dt * (barShown ? 10.0f : 4.0f));
        if (barVis > 0.995f) barVis = 1.0f;
        if (barVis > 0.01f) controls(W, H, 1.0f - (1.0f - (1.0f - barVis) * (1.0f - barVis)));   // 부드럽게 (ease-out)
        gTjBarVis = barVis;
    }
    // 가사 크기 (채점 꺼짐일 때만) — 마우스를 움직이면 조작 막대 위 오른쪽에 나타남
    if (!g.tj.liveScore && g.tj.lyricsOn && g.song.loaded && !FIN.show && gTjBarVis > 0.9f) {
        const float pw = px(12 + 64 + 6 + 32 + 4 + 58 + 4 + 32 + 10), ph = px(44);
        const ImVec2 p0(W - px(22) - pw, H - barHeight() - px(12) - ph);
        const bool hov = ImGui::IsMouseHoveringRect(p0, ImVec2(p0.x + pw, p0.y + ph), false);
        const float idle = (float)(act::now() - lastMove);
        const float pa = hov ? 1.0f : std::clamp((3.0f - idle) / 0.4f, 0.0f, 1.0f);
        if (pa > 0.01f) {
            dl->AddRectFilled(p0, ImVec2(p0.x + pw, p0.y + ph), alpha(IM_COL32(8, 8, 12, 225), pa), ph / 2);
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, pa);
            FontScope f(F, 13.0f);
            const ImVec2 ls = ImGui::CalcTextSize(T("가사 크기"));
            dl->AddText(ImVec2(p0.x + px(16), p0.y + (ph - ls.y) / 2), alpha(IM_COL32(200, 200, 210, 255), pa), T("가사 크기"));
            ImGui::SetCursorScreenPos(ImVec2(p0.x + px(12 + 64 + 6), p0.y + px(6)));
            ImGui::BeginDisabled(g.tj.bigLyrics <= 1.0f + 1e-4f);
            if (IconButton("tjlyminus", IC_MINUS, 32, false, T("가사 작게 ( - )"))) tjLyricsSize(-0.05f);
            ImGui::EndDisabled();
            ImGui::SameLine(0, px(4));
            char vb[256]; snprintf(vb, sizeof vb, "×%.2f", g.tj.bigLyrics);
            {
                FontScope fb(FB, 14.5f);
                const ImVec2 c = ImGui::GetCursorScreenPos(), ts = ImGui::CalcTextSize(vb);
                dl->AddText(ImVec2(c.x + (px(58) - ts.x) / 2, c.y + (px(32) - ts.y) / 2), alpha(IM_COL32_WHITE, pa), vb);
                ImGui::InvisibleButton("##tjlyv", ImVec2(px(58), px(32)));
                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) g.tj.bigLyrics = 1.5f;
                ImGui::SetItemTooltip(T("두 번 누르면 ×1.50"));
            }
            ImGui::SameLine(0, px(4));
            ImGui::BeginDisabled(g.tj.bigLyrics >= 1.5f - 1e-4f);
            if (IconButton("tjlyplus", IC_PLUS, 32, false, T("가사 크게 ( = )"))) tjLyricsSize(+0.05f);
            ImGui::EndDisabled();
            ImGui::PopStyleVar();
        }
    }
    if (act::now() - lastMove > 3.0 && !lyed::open) ImGui::SetMouseCursor(ImGuiMouseCursor_None);
    LyricsEditorPopup();
    MetaEditPopup();
    DrawDropOverlay();
    // 알림
    // 작은 알림 (간주 점프·가사 크기·채점 켜기 등): 반투명 알약 모양, 살짝 내려오며 나타남
    {
        static std::string shownText; static double shownUntil = -1, shownAt = -10;
        if (g.toast != shownText || g.toastUntil != shownUntil) { shownText = g.toast; shownUntil = g.toastUntil; shownAt = act::now(); }
        const double now = act::now();
        if (!g.toast.empty() && now < g.toastUntil) {
            const float tin = (float)std::clamp((now - shownAt) / 0.18, 0.0, 1.0);
            const float a = std::min(tin, (float)std::clamp((g.toastUntil - now) / 0.35, 0.0, 1.0));
            const float ease = 1.0f - (1.0f - tin) * (1.0f - tin);
            ImDrawList* fg = ImGui::GetForegroundDrawList();
            const float fs = std::clamp(H * 0.02f, px(13), px(22));
            const ImVec2 ts = F->CalcTextSizeA(fs, FLT_MAX, 0, g.toast.c_str());
            const float padX = fs * 1.1f, dot = fs * 0.32f, h = fs * 2.1f;
            const float w = ts.x + padX * 2 + dot * 2 + fs * 0.5f;
            const ImVec2 p0(W / 2 - w / 2, H * 0.16f - h / 2 - (1.0f - ease) * fs * 0.6f);
            const ImVec2 p1(p0.x + w, p0.y + h);
            fg->AddRectFilled(ImVec2(p0.x, p0.y + fs * 0.15f), ImVec2(p1.x, p1.y + fs * 0.25f), alpha(IM_COL32(0, 0, 0, 90), a), h / 2);   // 그림자
            fg->AddRectFilled(p0, p1, alpha(IM_COL32(18, 20, 30, 215), a), h / 2);
            fg->AddRect(p0, p1, alpha(IM_COL32(255, 255, 255, 38), a), h / 2, 0, std::max(1.0f, px(1)));
            const ImVec2 dc(p0.x + padX + dot, (p0.y + p1.y) / 2);
            fg->AddCircleFilled(dc, dot, alpha(IM_COL32(90, 200, 255, 255), a), 16);
            fg->AddText(F, fs, ImVec2(dc.x + dot + fs * 0.5f, (p0.y + p1.y) / 2 - ts.y / 2), alpha(IM_COL32(240, 242, 248, 255), a), g.toast.c_str());
        }
    }
    ImGui::PopFont();
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}
