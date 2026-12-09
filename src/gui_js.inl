// gui_js.inl — 노래방 모드의 JS 화면 (일본어 화면 + 가사 스타일 JS). gui_tj.inl 의 namespace tjm 안에서 include
//  · 제목 화면: 가운데 큰 테두리 글자 제목, 아래 '♪ 가수'
//  · 채점: 音程 막대(곡 흐름 칸 + 간주 표시) · 음정 정확도 % · こぶし/しゃくり/ビブラート 횟수 · 採点中 · 오선 모양 음정 레인
//  · 점수: 박자 채점 점수 × 0.96 + 기교 가산점 (최대 4점)
//  JS 화면은 일본어 화면에서만 쓰이므로 화면 글자는 일본어로 바로 씀

// ---------------------------------------------------------------- 기교 찾기 (소리 구간이 끝날 때마다)
struct TechTrack {
    int songId = -2; double lastT = -1, lastVoiced = 0;
    std::vector<double> rt; std::vector<float> rm;
    std::deque<kara::TechEvent> events;
    int counts[3] = {0, 0, 0};
    double flashAt[3] = {-10, -10, -10};
    void reset() { rt.clear(); rm.clear(); events.clear(); for (int& c : counts) c = 0; for (double& f : flashAt) f = -10; }
    void close() {
        if (rt.size() >= 12)
            for (const auto& e : kara::findTechniques(rt, rm)) { events.push_back(e); ++counts[e.kind]; flashAt[e.kind] = act::now(); }
        rt.clear(); rm.clear();
    }
    void feed() {
        if (g.song.queueId != songId || g.scorer.voicedSec + 1e-9 < lastVoiced) { reset(); songId = g.song.queueId; }
        lastVoiced = g.scorer.voicedSec;
        const bool live = g.song.loaded && g.song.playing && !g.song.starved && g.scoring;
        for (const auto& p : g.pitch) {
            if (p.t <= lastT) continue;
            lastT = p.t;
            const bool v = live && p.inMidi > 0 && p.levelDb > -45;
            if (!v) { if (!rt.empty()) close(); continue; }
            // 끊김·옥타브 튐·너무 긴 구간(4초)은 나눠서 봄
            if (!rt.empty() && (p.t - rt.back() > 0.06 || std::fabs(p.inMidi - rm.back()) > 4.0f || p.t - rt.front() > 4.0)) close();
            rt.push_back(p.t); rm.push_back(p.inMidi);
        }
        if (!rt.empty() && lastT - rt.back() > 0.08) close();
        while (!events.empty() && lastT - events.front().t > 12) events.pop_front();
    }
};
static TechTrack TT;
static float techBonus(const int c[3]) { return std::min(8.0f, 0.6f * c[kara::TECH_VIB] + 0.4f * c[kara::TECH_KOB] + 0.3f * c[kara::TECH_SHAK]); }
static float jsScore(float base, const int c[3]) { return std::min(100.0f, base * 0.96f + techBonus(c) * 0.5f); }   // 기교 가산점 최대 +4

static const ImU32 kTechCol[3] = {IM_COL32(245, 140, 20, 255), IM_COL32(0, 172, 176, 255), IM_COL32(226, 38, 150, 255)};   // ビブラート · こぶし · しゃくり
static const char* kTechName[3] = {"ビブラート", "こぶし", "しゃくり"};

// 기교 그림 (레인 위 · 횟수 칸)
static void techIcon(ImDrawList* dl, int kind, ImVec2 c, float r, float al) {
    const ImU32 col = alpha(kTechCol[kind], al), wh = alpha(IM_COL32_WHITE, al);
    if (kind == kara::TECH_VIB) {   // 물결
        ImVec2 pts[25];
        for (int i = 0; i < 25; ++i) { const float u = i / 24.0f; pts[i] = ImVec2(c.x - r * 1.3f + u * r * 2.6f, c.y + std::sin(u * 6.2832f * 2.0f) * r * 0.45f); }
        dl->AddPolyline(pts, 25, alpha(IM_COL32(0, 0, 0, 160), al), 0, r * 0.62f);
        dl->AddPolyline(pts, 25, col, 0, r * 0.38f);
    } else if (kind == kara::TECH_SHAK) {   // 아래에서 올라오는 화살표
        dl->AddCircleFilled(c, r, col, 24);
        dl->AddLine(ImVec2(c.x - r * 0.45f, c.y + r * 0.45f), ImVec2(c.x + r * 0.3f, c.y - r * 0.3f), wh, r * 0.22f);
        dl->AddTriangleFilled(ImVec2(c.x + r * 0.55f, c.y - r * 0.55f), ImVec2(c.x - r * 0.05f, c.y - r * 0.45f), ImVec2(c.x + r * 0.45f, c.y + r * 0.05f), wh);
    } else {   // こぶし: 동그라미 안 'こ'
        dl->AddCircleFilled(c, r, col, 24);
        ImFont* kf = FJ ? FJ : FB;
        const float s = r * 1.35f; const ImVec2 ts = kf->CalcTextSizeA(s, FLT_MAX, 0, "こ");
        dl->AddText(kf, s, ImVec2(c.x - ts.x / 2, c.y - ts.y / 2 - s * 0.04f), wh, "こ");
    }
}

// ---------------------------------------------------------------- 제목 화면
static void jsTitleCard(ImDrawList* dl, ImVec2 o, float W, float H, float al, const SongInfo& si, const std::string& tagOverride, bool loading, bool idle = false) {
    if (al <= 0.01f) return;
    auto A = [&](ImU32 c) { return alpha(c, al); };
    // 글자가 잘 보이게 가운데를 살짝 어둡게
    dl->AddRectFilledMultiColor(ImVec2(o.x, o.y + H * 0.30f), ImVec2(o.x + W, o.y + H * 0.56f), 0, 0, A(IM_COL32(0, 0, 0, 90)), A(IM_COL32(0, 0, 0, 90)));
    dl->AddRectFilledMultiColor(ImVec2(o.x, o.y + H * 0.56f), ImVec2(o.x + W, o.y + H * 0.82f), A(IM_COL32(0, 0, 0, 90)), A(IM_COL32(0, 0, 0, 90)), 0, 0);
    const float cx = o.x + W / 2;
    ImFont* tf = fontFor(si.title);
    const float ts = fitSize(tf, H * 0.115f, W * 0.86f, si.title);
    const ImVec2 tsz = tf->CalcTextSizeA(ts, FLT_MAX, 0, si.title.c_str());
    const ImVec2 tp(cx - tsz.x / 2, o.y + H * 0.52f - tsz.y / 2);
    outlinedText(dl, tf, ts, ImVec2(tp.x + ts * 0.05f, tp.y + ts * 0.06f), si.title.c_str(), IM_COL32(0, 0, 0, 120), IM_COL32(0, 0, 0, 120), ts * 0.08f, al);   // 그림자
    outlinedText(dl, tf, ts, tp, si.title.c_str(), IM_COL32_WHITE, IM_COL32(16, 16, 20, 255), std::max(2.0f, ts * 0.075f), al);
    if (!si.artist.empty()) {
        const std::string art = std::string("♪ ") + si.artist;
        ImFont* af = fontFor(si.artist);
        const float as = fitSize(af, H * 0.058f, W * 0.7f, art);
        const ImVec2 asz = af->CalcTextSizeA(as, FLT_MAX, 0, art.c_str());
        outlinedText(dl, af, as, ImVec2(cx - asz.x / 2, o.y + H * 0.665f), art.c_str(), IM_COL32_WHITE, IM_COL32(16, 16, 20, 255), std::max(1.5f, as * 0.08f), al);
    }
    const std::string tag = tagOverride.empty() ? si.tag : tagOverride;
    if (!tag.empty()) {
        const float s2 = H * 0.027f;
        const std::string tg = clip(F, s2, W * 0.8f, tag);
        const float w = F->CalcTextSizeA(s2, FLT_MAX, 0, tg.c_str()).x;
        outlinedText(dl, F, s2, ImVec2(cx - w / 2, o.y + H * 0.775f), tg.c_str(), IM_COL32(236, 236, 242, 255), IM_COL32(0, 0, 0, 200), s2 * 0.08f, al);
    }
    if (idle) {   // 대기 화면: 단축키
        const float rs = H * 0.024f;
        const char* tips[] = {T("Space  재생/일시정지     N  다음 곡"), T("↑ ↓  키 변경     ← →  5초 이동"), T("E  가사 편집"), T("Esc  일반 화면으로")};
        float y = o.y + H * 0.83f;
        for (const char* tp2 : tips) { const float w = F->CalcTextSizeA(rs, FLT_MAX, 0, tp2).x; dl->AddText(F, rs, ImVec2(cx - w / 2, y), A(IM_COL32(220, 220, 228, 230)), tp2); y += rs * 1.4f; }
        return;
    }
    // 오른쪽 아래: 키 · 템포 · 반주
    {
        const float rs = H * 0.024f, rx = o.x + W * 0.955f;
        float y = o.y + H * 0.86f;
        auto line = [&](const std::string& s) {
            const float w = F->CalcTextSizeA(rs, FLT_MAX, 0, s.c_str()).x;
            outlinedText(dl, F, rs, ImVec2(rx - w, y), s.c_str(), IM_COL32(240, 240, 244, 255), IM_COL32(0, 0, 0, 220), rs * 0.08f, al);
            y += rs * 1.45f;
        };
        if (g.song.analyzed && !loading) {
            line(std::string(T("현재음정")) + "  " + keyName(g.song.keyRoot + g.song.mrKey, g.song.keyMinor) + "   " + T("원음정") + "  " + keyName(g.song.keyRoot, g.song.keyMinor));
            char b[256]; snprintf(b, sizeof b, "%s  %.0f BPM (%d%%)", T("템포"), g.song.bpm * g.song.tempo, (int)std::lround(g.song.tempo * 100));
            line(b);
        } else if (loading) line(std::string(T("상태")) + "  " + T("준비 중"));
        if (!si.source.empty()) line(std::string(T("반주")) + "  " + si.source);
    }
    // 왼쪽 아래: 작은 KaraEnv 표시
    {
        const float bs = H * 0.026f, x = o.x + W * 0.045f, y = o.y + H * 0.9f;
        dl->AddCircleFilled(ImVec2(x + bs * 0.6f, y + bs * 0.55f), bs * 0.6f, A(IM_COL32(255, 255, 255, 220)), 32);
        DrawIcon(dl, IC_MIC, ImVec2(x + bs * 0.6f, y + bs * 0.6f), bs * 0.38f, A(IM_COL32(20, 12, 30, 255)), bs * 0.06f / S);
        dl->AddText(FB, bs, ImVec2(x + bs * 1.5f, y), A(IM_COL32(255, 255, 255, 220)), "KaraEnv");
    }
}

// ---------------------------------------------------------------- 채점 화면 (위쪽)
static void jsScoreHud(ImDrawList* dl, ImVec2 o, float W, float H, float al) {
    auto A = [&](ImU32 c) { return alpha(c, al); };
    const double now = act::now();
    // ── 1줄: 音程 · 곡 흐름 칸 · 정확도 %
    const float y0 = o.y + H * 0.035f, h = H * 0.052f;
    {
        const ImVec2 b0(o.x + W * 0.03f, y0), b1(o.x + W * 0.108f, y0 + h);
        dl->AddRectFilledMultiColor(b0, b1, A(IM_COL32(96, 214, 70, 255)), A(IM_COL32(96, 214, 70, 255)), A(IM_COL32(28, 150, 44, 255)), A(IM_COL32(28, 150, 44, 255)));
        dl->AddRect(b0, b1, A(IM_COL32(255, 255, 255, 200)), 0, 0, std::max(1.0f, H * 0.0018f));
        ImFont* jf = FJ ? FJ : FB;
        const float fs = h * 0.56f;
        const char* lab = "♪音程";
        const float w = jf->CalcTextSizeA(fs, FLT_MAX, 0, lab).x;
        outlinedText(dl, jf, fs, ImVec2((b0.x + b1.x) / 2 - w / 2, y0 + (h - fs) / 2 - fs * 0.06f), lab, IM_COL32_WHITE, IM_COL32(10, 70, 20, 255), fs * 0.07f, al);
    }
    const ImVec2 r0(o.x + W * 0.112f, y0 + h * 0.12f), r1(o.x + W * 0.80f, y0 + h * 0.88f);
    dl->AddRectFilled(r0, r1, A(IM_COL32(0, 0, 0, 150)));
    const double len = g.song.lenSec > 1 ? g.song.lenSec : 1.0;
    const double pos = g.song.posSec;
    auto xOfT = [&](double t) { return r0.x + (float)std::clamp(t / len, 0.0, 1.0) * (r1.x - r0.x); };
    auto Ld = g.lyrics.data;
    const float rh = r1.y - r0.y;
    if (Ld && Ld->synced) {
        const LyLine* prev = nullptr;
        for (const auto& l : Ld->lines) {
            if (l.text.empty()) continue;
            const double a = l.t + g.lyrics.offset, b = std::max(a + 0.4, l.wipeEnd + g.lyrics.offset);
            const float xa = xOfT(a), xb = xOfT(b);
            const bool done = pos >= b;
            const ImU32 c = done ? IM_COL32(110, 220, 96, 255) : IM_COL32(196, 238, 186, 220);
            dl->AddRectFilled(ImVec2(xa + 0.5f, r0.y + rh * 0.12f), ImVec2(std::max(xa + 1.5f, xb - 0.5f), r1.y - rh * 0.12f), A(c));
            if (prev) {   // 긴 간주 (8초 넘게 비면): 세로로 '間奏'
                const double ga = prev->wipeEnd + g.lyrics.offset;
                if (a - ga > 8.0) {
                    const float gx = (xOfT(ga) + xa) / 2;
                    ImFont* jf = FJ ? FJ : FB;
                    const float fs = rh * 0.42f;
                    const char* ch[2] = {"間", "奏"};
                    for (int i = 0; i < 2; ++i) {
                        const float w = jf->CalcTextSizeA(fs, FLT_MAX, 0, ch[i]).x;
                        dl->AddText(jf, fs, ImVec2(gx - w / 2, r0.y + rh * 0.06f + i * fs * 1.0f), A(IM_COL32(255, 255, 255, 210)), ch[i]);
                    }
                }
            }
            prev = &l;
        }
    } else {   // 싱크 가사가 없으면 고른 칸
        for (int i = 0; i < 48; ++i) {
            const float xa = r0.x + (r1.x - r0.x) * i / 48.0f, xb = r0.x + (r1.x - r0.x) * (i + 1) / 48.0f;
            const bool done = (xa + xb) / 2 <= xOfT(pos);
            dl->AddRectFilled(ImVec2(xa + 1, r0.y + rh * 0.12f), ImVec2(xb - 1, r1.y - rh * 0.12f), A(done ? IM_COL32(110, 220, 96, 255) : IM_COL32(196, 238, 186, 160)));
        }
    }
    {   // 지금 위치
        const float px0 = xOfT(pos);
        dl->AddLine(ImVec2(px0, r0.y - h * 0.12f), ImVec2(px0, r1.y + h * 0.12f), A(IM_COL32(255, 236, 60, 255)), std::max(2.0f, H * 0.003f));
        dl->AddTriangleFilled(ImVec2(px0 - h * 0.16f, r0.y - h * 0.2f), ImVec2(px0 + h * 0.16f, r0.y - h * 0.2f), ImVec2(px0, r0.y), A(IM_COL32(255, 236, 60, 255)));
    }
    {   // 음정 정확도
        const ImVec2 p0(o.x + W * 0.806f, y0 + h * 0.06f), p1(o.x + W * 0.872f, y0 + h * 0.94f);
        dl->AddRectFilled(p0, p1, A(IM_COL32(36, 36, 40, 235)), h * 0.12f);
        char b[32]; snprintf(b, sizeof b, "%d%%", (int)std::lround(g.scorer.pitch() * 100));
        const float fs = (p1.y - p0.y) * 0.72f, w = FB->CalcTextSizeA(fs, FLT_MAX, 0, b).x;
        dl->AddText(FB, fs, ImVec2((p0.x + p1.x) / 2 - w / 2, (p0.y + p1.y) / 2 - fs * 0.55f), A(IM_COL32_WHITE), b);
    }
    // ── 2줄: 採点中 · 기교 횟수
    const float y2 = o.y + H * 0.103f, h2 = H * 0.05f;
    {
        const ImVec2 b0(o.x + W * 0.03f, y2), b1(o.x + W * 0.135f, y2 + h2);
        const float pulse = 0.85f + 0.15f * std::sin((float)now * 3.0f);
        dl->AddRectFilledMultiColor(b0, b1, A(IM_COL32(250, 70, 170, 255)), A(IM_COL32(250, 70, 170, 255)), A(IM_COL32(196, 20, 120, 255)), A(IM_COL32(196, 20, 120, 255)));
        dl->AddRect(b0, b1, alpha(IM_COL32(255, 255, 255, 255), al * pulse), 0, 0, std::max(1.0f, H * 0.002f));
        ImFont* jf = FJ ? FJ : FB;
        const float fs = h2 * 0.56f; const char* lab = "採点中";
        const float w = jf->CalcTextSizeA(fs, FLT_MAX, 0, lab).x;
        outlinedText(dl, jf, fs, ImVec2((b0.x + b1.x) / 2 - w / 2, y2 + (h2 - fs) / 2 - fs * 0.06f), lab, IM_COL32_WHITE, IM_COL32(90, 0, 50, 255), fs * 0.07f, al);
    }
    {
        const int order[3] = {kara::TECH_KOB, kara::TECH_SHAK, kara::TECH_VIB};   // こぶし · しゃくり · ビブラート
        const float pw = W * 0.105f, gap = W * 0.008f;
        float x = o.x + W * 0.872f - 3 * pw - 2 * gap;
        ImFont* jf = FJ ? FJ : FB;
        for (int k : order) {
            const float fl = 1.0f - std::clamp((float)(now - TT.flashAt[k]) / 0.8f, 0.0f, 1.0f);
            const ImVec2 p0(x, y2), p1(x + pw, y2 + h2), split(x + pw * 0.64f, y2);
            dl->AddRectFilled(p0, ImVec2(split.x, p1.y), A(kTechCol[k]));
            dl->AddRectFilled(ImVec2(split.x, p0.y), p1, A(IM_COL32(24, 24, 28, 230)));
            if (fl > 0) dl->AddRectFilled(p0, p1, alpha(IM_COL32(255, 255, 255, 255), al * fl * 0.55f));
            dl->AddRect(p0, p1, A(IM_COL32(255, 255, 255, 180)), 0, 0, std::max(1.0f, H * 0.0015f));
            const float fs = fitSize(jf, h2 * 0.44f, split.x - p0.x - h2 * 0.2f, kTechName[k]);
            const float w = jf->CalcTextSizeA(fs, FLT_MAX, 0, kTechName[k]).x;
            dl->AddText(jf, fs, ImVec2((p0.x + split.x) / 2 - w / 2, y2 + (h2 - fs) / 2 - fs * 0.05f), A(IM_COL32_WHITE), kTechName[k]);
            char b[16]; snprintf(b, sizeof b, "%d", std::min(TT.counts[k], 999));
            const float ns = h2 * 0.62f, nw = FB->CalcTextSizeA(ns, FLT_MAX, 0, b).x;
            dl->AddText(FB, ns, ImVec2((split.x + p1.x) / 2 - nw / 2, y2 + (h2 - ns) / 2 - ns * 0.06f), A(IM_COL32_WHITE), b);
            x += pw + gap;
        }
    }
    // ── 음정 레인 (오선 모양)
    const float ly0 = o.y + H * 0.175f, ly1 = o.y + H * 0.52f;
    const float L0 = o.x + W * 0.03f, L1 = o.x + W * 0.97f;
    dl->AddRectFilled(ImVec2(L0, ly0), ImVec2(L1, ly1), A(IM_COL32(0, 0, 0, 95)));
    const float headX = L0 + (L1 - L0) * 0.36f;
    const double tnow = g.pitchNow, past = 3.6;
    static float center = 62;
    { float acc = 0; int cnt = 0;
      for (auto it = g.pitch.rbegin(); it != g.pitch.rend() && tnow - it->t < 5.0; ++it) if (it->inMidi > 0 && it->levelDb > -45) { acc += it->inMidi; ++cnt; }
      if (cnt > 20) center += (acc / cnt - center) * 0.03f; }
    const float range = 16.0f, lo = center - range / 2, rowH = (ly1 - ly0) / range;
    auto yOf = [&](float m) { return ly1 - (m - lo + 0.5f) * rowH; };
    auto xOf = [&](double t) { return headX - (float)((tnow - t) / past) * (headX - L0); };
    // 오선: 가는 가로줄 (곡 조성의 음마다), 양 끝 세로줄
    for (int m = (int)std::floor(lo); m <= (int)std::ceil(lo + range); ++m)
        if (g.songScale.contains(m)) dl->AddLine(ImVec2(L0, yOf((float)m)), ImVec2(L1, yOf((float)m)), A(IM_COL32(255, 255, 255, ((m % 12) + 12) % 12 == g.songScale.root ? 70 : 34)), 1.0f);
    dl->AddLine(ImVec2(L0, ly0), ImVec2(L0, ly1), A(IM_COL32(255, 255, 255, 160)), std::max(1.0f, H * 0.002f));
    dl->AddLine(ImVec2(L1, ly0), ImVec2(L1, ly1), A(IM_COL32(255, 255, 255, 160)), std::max(1.0f, H * 0.002f));
    dl->AddLine(ImVec2(L0, ly0), ImVec2(L1, ly0), A(IM_COL32(255, 255, 255, 110)), 1.0f);
    dl->AddLine(ImVec2(L0, ly1), ImVec2(L1, ly1), A(IM_COL32(255, 255, 255, 110)), 1.0f);
    dl->PushClipRect(ImVec2(L0, ly0), ImVec2(L1, ly1), true);
    const float bh = std::max(4.0f, std::min(rowH * 0.72f, H * 0.02f));
    auto bar = [&](float xa, float xb, float yc, bool good, bool live) {
        if (xb < L0 || xa > L1 || xb - xa < 1) return;
        const ImVec2 a(xa, yc - bh / 2), b(xb, yc + bh / 2);
        const ImU32 pink = IM_COL32(255, 96, 168, 255);
        if (good) {
            dl->AddRectFilled(ImVec2(a.x - 1, a.y - 1), ImVec2(b.x + 1, b.y + 1), A(IM_COL32_WHITE), bh * 0.5f);
            dl->AddRectFilled(a, b, A(live ? IM_COL32(255, 150, 200, 255) : pink), bh * 0.5f);
        } else {
            dl->AddRectFilled(a, b, A(IM_COL32(255, 255, 255, 40)), bh * 0.5f);
            dl->AddRect(a, b, A(IM_COL32(255, 190, 220, 230)), bh * 0.5f, 0, std::max(1.0f, bh * 0.16f));
        }
    };
    for (const auto& n : J.notes) {
        if (tnow - n.t1 > past + 0.5) continue;
        bar(xOf(n.t0), xOf(n.t1), yOf((float)std::lround(n.midi)), n.grade <= 2, false);
    }
    if (J.inSeg && J.n > 0) bar(xOf(J.s0), headX, yOf((float)std::lround(J.sum / J.n)), true, true);
    for (const auto& e : TT.events) {   // 기교 표시
        if (tnow - e.t > past + 0.3) continue;
        const float x = xOf(e.t), y = yOf((float)std::lround(e.midi)) - bh * 1.5f;
        techIcon(dl, e.kind, ImVec2(x + bh * 0.8f, y), bh * 0.85f, al);
    }
    // 재생 위치 + 지금 음정 반짝
    dl->AddLine(ImVec2(headX, ly0), ImVec2(headX, ly1), A(IM_COL32(255, 255, 255, 220)), std::max(1.5f, H * 0.0022f));
    const float cur = g.voice ? g.voice->meters.lastMidi.load() : 0.0f;
    if (cur > 0 && g.song.playing) {
        const ImVec2 c(headX, yOf(cur));
        const float r = bh * 1.3f, sp = 0.75f + 0.25f * std::sin((float)now * 9.0f);
        for (int i = 3; i >= 1; --i) dl->AddCircleFilled(c, r * 0.4f * i, A(IM_COL32(255, 160, 210, 40)), 24);
        ImVec2 star[8];
        for (int i = 0; i < 8; ++i) { const float ang = i * 0.7854f - 1.5708f, rr = (i % 2 == 0 ? r : r * 0.28f) * sp; star[i] = ImVec2(c.x + std::cos(ang) * rr, c.y + std::sin(ang) * rr); }
        dl->AddConvexPolyFilled(star, 8, A(IM_COL32(255, 255, 255, 255)));
        dl->AddCircleFilled(c, r * 0.22f, A(IM_COL32(255, 120, 190, 255)), 16);
    }
    dl->PopClipRect();
}

// ---------------------------------------------------------------- 점수 화면
static void jsFinalScreen(ImDrawList* dl, ImVec2 o, float W, float H) {
    const float t = (float)(act::now() - FIN.at);
    if (t > 7.0f) { FIN.show = false; return; }
    const float al = std::clamp(t / 0.4f, 0.0f, 1.0f) * std::clamp((7.0f - t) / 0.5f, 0.0f, 1.0f);
    if (al <= 0) return;
    auto A = [&](ImU32 c) { return alpha(c, al); };
    dl->AddRectFilled(o, ImVec2(o.x + W, o.y + H), A(IM_COL32(0, 0, 0, 175)));
    const float cx = o.x + W / 2;
    ImFont* jf = FJ ? FJ : FB;
    {   // 위 띠
        const float hy = o.y + H * 0.12f, hh = H * 0.07f;
        dl->AddRectFilledMultiColor(ImVec2(o.x + W * 0.25f, hy), ImVec2(o.x + W * 0.75f, hy + hh), A(IM_COL32(250, 70, 170, 255)), A(IM_COL32(250, 70, 170, 255)), A(IM_COL32(196, 20, 120, 255)), A(IM_COL32(196, 20, 120, 255)));
        const float fs = hh * 0.6f; const char* lab = "採点結果";
        const float w = jf->CalcTextSizeA(fs, FLT_MAX, 0, lab).x;
        outlinedText(dl, jf, fs, ImVec2(cx - w / 2, hy + (hh - fs) / 2 - fs * 0.05f), lab, IM_COL32_WHITE, IM_COL32(90, 0, 50, 255), fs * 0.07f, al);
    }
    const float shown = FIN.jsScore * std::clamp((t - 0.3f) / 1.4f, 0.0f, 1.0f);
    char sb[32]; snprintf(sb, sizeof sb, "%.3f", shown);
    const float ns = H * 0.22f, nw = FB->CalcTextSizeA(ns, FLT_MAX, 0, sb).x, ps = H * 0.07f;
    const float pw = jf->CalcTextSizeA(ps, FLT_MAX, 0, "点").x;
    const float x0 = cx - (nw + ps * 0.2f + pw) / 2, ny = o.y + H * 0.24f;
    outlinedText(dl, FB, ns, ImVec2(x0, ny), sb, IM_COL32_WHITE, IM_COL32(16, 16, 20, 255), ns * 0.045f, al);
    outlinedText(dl, jf, ps, ImVec2(x0 + nw + ps * 0.2f, ny + ns * 0.78f - ps), "点", IM_COL32_WHITE, IM_COL32(16, 16, 20, 255), ps * 0.07f, al);
    if (t > 1.7f) {
        // 음정 % · 기교 횟수
        const float rowY = o.y + H * 0.56f, cw = W * 0.15f, chh = H * 0.075f, gap = W * 0.012f;
        float x = cx - (4 * cw + 3 * gap) / 2;
        auto cell = [&](const char* name, ImU32 col, const std::string& val) {
            dl->AddRectFilled(ImVec2(x, rowY), ImVec2(x + cw, rowY + chh * 0.45f), A(col));
            dl->AddRectFilled(ImVec2(x, rowY + chh * 0.45f), ImVec2(x + cw, rowY + chh * 1.25f), A(IM_COL32(24, 24, 28, 235)));
            const float fs = chh * 0.32f, w = jf->CalcTextSizeA(fs, FLT_MAX, 0, name).x;
            dl->AddText(jf, fs, ImVec2(x + cw / 2 - w / 2, rowY + chh * 0.06f), A(IM_COL32_WHITE), name);
            const float vs = chh * 0.52f, vw = FB->CalcTextSizeA(vs, FLT_MAX, 0, val.c_str()).x;
            dl->AddText(FB, vs, ImVec2(x + cw / 2 - vw / 2, rowY + chh * 0.58f), A(IM_COL32_WHITE), val.c_str());
            x += cw + gap;
        };
        cell("音程", IM_COL32(40, 170, 56, 255), std::to_string((int)std::lround(FIN.pitch * 100)) + "%");
        cell(kTechName[kara::TECH_KOB], kTechCol[kara::TECH_KOB], std::to_string(FIN.tech[kara::TECH_KOB]));
        cell(kTechName[kara::TECH_SHAK], kTechCol[kara::TECH_SHAK], std::to_string(FIN.tech[kara::TECH_SHAK]));
        cell(kTechName[kara::TECH_VIB], kTechCol[kara::TECH_VIB], std::to_string(FIN.tech[kara::TECH_VIB]));
        char bb[64]; snprintf(bb, sizeof bb, "テクニックボーナス  +%.2f", techBonus(FIN.tech) * 0.5f);
        textC(dl, jf, H * 0.03f, cx, o.y + H * 0.685f, bb, A(IM_COL32(255, 226, 90, 255)));
        const char* msg = FIN.jsScore >= 95 ? T("완벽한 무대였어요!") : FIN.jsScore >= 85 ? T("훌륭해요!") : FIN.jsScore >= 70 ? T("좋아요!") : T("다음엔 더 잘할 수 있어요");
        const float ms = H * 0.045f, mw = FB->CalcTextSizeA(ms, FLT_MAX, 0, msg).x;
        outlinedText(dl, FB, ms, ImVec2(cx - mw / 2, o.y + H * 0.76f), msg, IM_COL32_WHITE, IM_COL32(16, 16, 20, 255), ms * 0.07f, al);
    }
}
