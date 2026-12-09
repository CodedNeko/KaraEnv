// gui_lyedit.inl — 가사 편집기 (gui.cpp 안에서 include)
//  · 줄마다 시작 시각 · 가사 · 독음(한 줄, 띄어쓰기 = 문절) 고치기, 줄 추가/삭제
//  · 탭 싱크 녹음: 노래를 틀어 두고 줄이 시작될 때 Space → 선택한 줄의 시각이 정해지고 다음 줄로
//  · 전체/이후 줄 한꺼번에 당기기·미루기, LRC 텍스트로 통째로 고치기(가사만 붙여 넣고 탭 싱크도 가능)
//  · 줄 상세: 줄의 시작·끝 시각, 줄 안 단어/글자마다 시각(타임라인에서 끌기 · 줄 안 탭 싱크 · 구간 반복), 후리가나 고치기
//  · 저장하면 이 곡의 가사로 캐시에 남음 (다음에 불러도 그대로)

namespace lyed {
static int testFuriPick = -1;   // 미리보기용: 이 번호의 한자를 누른 것처럼

// 줄 안 싱크 단위(단어 또는 글자)와 시작 시각(곡 시간). morae/moraKana: K 싱크용 — 이 단위를 부르며 누를 음절 수와 그 소리(한글 표시용)
struct Unit { std::string text; double t = 0; int morae = 1; std::vector<std::string> moraKana; std::string pron; };   // pron: 싱크용 발음(한글, 화면엔 안 나옴)
struct Line {
    double t = -1;                    // 곡 시간(초). -1 = 아직 시각 없음
    double end = -1;                  // 줄 끝 시각 (-1 = 자동)
    std::string text, reading;        // reading: 고친 독음 (비우면 자동)
    std::string autoReading;          // 자동 독음 (안내용)
    std::vector<Unit> units;          // 줄 안 싱크 — 단위를 이어 붙인 글이 가사와 다르면(가사를 고치면) 쓰지 않음
    std::string furiAnn;              // 고친 후리가나 {漢字|かな} (비우면 자동)
    std::string autoFuriAnn;          // 자동 후리가나 (안내용)
};
inline bool operator==(const Unit& a, const Unit& b) { return a.t == b.t && a.text == b.text && a.pron == b.pron; }
inline bool operator==(const Line& a, const Line& b) {
    return a.t == b.t && a.end == b.end && a.text == b.text && a.reading == b.reading && a.units == b.units && a.furiAnn == b.furiAnn;
}
static std::string unitsJoined(const Line& e) { std::string s; for (auto& u : e.units) s += u.text; return trim(s); }
static void computeMorae(Line& e);
static bool unitsValid(const Line& e) { return !e.units.empty() && unitsJoined(e) == trim(e.text); }
// 줄 통째로 옮기기 (줄 안 시각·끝 시각도 함께)
static void moveLine(Line& e, double nt) {
    nt = std::max(0.0, nt);
    if (e.t >= 0) { const double d = nt - e.t; for (auto& u : e.units) u.t = std::max(0.0, u.t + d); if (e.end >= 0) e.end = std::max(0.0, e.end + d); }
    e.t = nt;
}
static bool open = false, wantOpen = false;
static std::vector<Line> lines;
static std::string title, artist, lrcText;
static int sel = 0, lastSel = -1, tab = 0;
static bool tap = false, dirty = false, japanese = false;
static bool showDetail = true, loopLine = false;
static int utap = -1;                 // 줄 안 탭 싱크: 다음에 정할 단위 번호 (-1 = 꺼짐, units.size() = 끝 시각 차례)
static int kLine = -1, kUnit = 0, kMora = 0;   // K 싱크: 진행 중인 줄, 다음 단위, 그 단위 안의 다음 음절
static std::shared_ptr<Lyrics> preview;
static bool previewDirty = true;

static int tabMove = 0;   // 입력 칸에서 Tab(+1) / Shift+Tab(-1) 을 눌렀음 (싱크 발음 칸: 다음/앞 블록으로)
static int strResize(ImGuiInputTextCallbackData* d) {
    if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) { auto* s = (std::string*)d->UserData; s->resize(d->BufTextLen); d->Buf = s->data(); }
    if (d->EventFlag == ImGuiInputTextFlags_CallbackCompletion) tabMove = ImGui::GetIO().KeyShift ? -1 : 1;
    return 0;
}
static bool InputStr(const char* id, std::string& s, const char* hint = nullptr, ImGuiInputTextFlags fl = 0) {
    fl |= ImGuiInputTextFlags_CallbackResize;
    return hint ? ImGui::InputTextWithHint(id, hint, s.data(), s.capacity() + 1, fl, strResize, &s)
                : ImGui::InputText(id, s.data(), s.capacity() + 1, fl, strResize, &s);
}
static bool InputStrMulti(const char* id, std::string& s, ImVec2 size) {
    return ImGui::InputTextMultiline(id, s.data(), s.capacity() + 1, size, ImGuiInputTextFlags_CallbackResize, strResize, &s);
}
static std::string timeStr(double t) { return t < 0 ? std::string("--:--.--") : lrcTime(t); }

// ---------------------------------------------------------------- 되돌리기 / 다시 실행
//  변경은 '입력·끌기가 끝난 순간' 한 단계로 묶임 (글자를 치는 중에는 입력 칸 자체의 되돌리기가 먼저)
struct Snap { std::vector<Line> lines; int sel = 0; };
static std::vector<Snap> undoStack, redoStack;
static std::vector<Line> committed;
static void histReset() { undoStack.clear(); redoStack.clear(); committed = lines; }
static void histTrack() {
    if (ImGui::IsAnyItemActive() || lines == committed) return;
    undoStack.push_back({committed, sel});
    if (undoStack.size() > 300) undoStack.erase(undoStack.begin());
    redoStack.clear();
    committed = lines;
}
static void restore(std::vector<Snap>& from, std::vector<Snap>& to) {
    if (from.empty()) return;
    to.push_back({lines, sel});
    lines = from.back().lines; sel = std::clamp(from.back().sel, 0, std::max(0, (int)lines.size() - 1));
    from.pop_back();
    committed = lines; dirty = previewDirty = true; utap = -1; kLine = -1; lastSel = -2;
}
// 탭하는 중 되돌리기: 곡이 재생되는 동안 탭(줄 탭·줄 안 탭·K 싱크)으로 바꾼 줄마다, 바꾸기 전 모습
//  그 줄의 재생 버튼을 누르면 이 모습으로 되돌리고 다시 들음. 곡을 멈추거나 줄 수가 바뀌면 잊음
static std::map<int, Line> tapSnaps;
static void tapSnap(int i) { if (i >= 0 && i < (int)lines.size() && !tapSnaps.count(i)) tapSnaps[i] = lines[i]; }
static bool revertTapped(int i) {
    const auto it = tapSnaps.find(i);
    if (it == tapSnaps.end() || i >= (int)lines.size()) return false;
    undoStack.push_back({lines, sel}); redoStack.clear();   // 되돌린 것도 Ctrl+Z 로 다시 살릴 수 있게
    lines[i] = it->second; tapSnaps.erase(it);
    committed = lines;
    if (kLine == i) kLine = -1;
    kUnit = kMora = 0;
    if (utap >= 0 && sel == i) utap = 0;   // 줄 안 탭은 처음 단위부터 다시
    dirty = previewDirty = true;
    return true;
}
static void undo() { restore(undoStack, redoStack); }
static void redo() { restore(redoStack, undoStack); }

static void fromLyrics(const Lyrics& L, double off) {
    lines.clear();
    for (const auto& l : L.lines) {
        Line e; e.t = l.t + off; e.text = l.text; e.reading = l.rubyOverride; e.autoReading = kara::rubyLine(l.ruby);
        e.end = l.userEnd > l.t ? l.userEnd + off : -1;
        if (l.realWords && !l.words.empty()) for (const auto& w : l.words) { Unit u; u.text = w.text; u.t = w.t + off; e.units.push_back(u); }
        // 싱크용 발음 "번호|발음;…"
        for (size_t a = 0; a < l.unitPron.size();) {
            size_t b = l.unitPron.find(';', a); if (b == std::string::npos) b = l.unitPron.size();
            const std::string item = l.unitPron.substr(a, b - a); const size_t bar = item.find('|');
            if (bar != std::string::npos) { const int k = std::atoi(item.substr(0, bar).c_str()); if (k >= 0 && k < (int)e.units.size()) e.units[k].pron = item.substr(bar + 1); }
            a = b + 1;
        }
        e.furiAnn = l.furiOverride;
        if (!l.furi.empty()) e.autoFuriAnn = annotate(lineDisplay(l), l.furi);
        lines.push_back(std::move(e));
    }
    if (!L.trackName.empty()) title = L.trackName;
    if (!L.artistName.empty()) artist = L.artistName;
}
static void openEditor() {
    auto Ld = g.lyrics.data;
    title.clear(); artist.clear(); lines.clear();
    japanese = Ld && Ld->japanese;
    if (Ld && Ld->synced) fromLyrics(*Ld, g.lyrics.offset);
    else if (Ld && !Ld->plain.empty()) {   // 싱크 없는 가사: 시각 없이 줄만 → 탭 싱크로
        std::string cur;
        for (char c : Ld->plain + "\n") { if (c == '\n') { const std::string t = trim(cur); if (!t.empty()) { Line e; e.text = t; lines.push_back(e); } cur.clear(); } else cur += c; }
        if (!Ld->trackName.empty()) title = Ld->trackName;
        if (!Ld->artistName.empty()) artist = Ld->artistName;
        tap = true;
    }
    if (title.empty()) title = cleanTitle(g.song.title, true);
    sel = 0;
    const double pos = g.song.posSec;
    for (int i = 0; i < (int)lines.size(); ++i) if (lines[i].t >= 0 && lines[i].t <= pos) sel = i;
    lastSel = -1; tab = 0; dirty = false; previewDirty = true; open = true; wantOpen = true;
    histReset();
}
// 시각이 없는 줄은 앞 줄 + 2.5초로 채워 Lyrics 로
static Lyrics toLyrics() {
    Lyrics L; L.trackName = title; L.artistName = artist;
    double prev = 0;
    for (const auto& e : lines) {
        LyLine l;
        l.t = e.t >= 0 ? e.t : prev + 2.5;
        prev = l.t;
        l.text = trim(e.text);
        l.rubyOverride = trim(e.reading);
        if (e.t >= 0 && e.end > e.t) l.userEnd = e.end;
        if (e.t >= 0 && unitsValid(e)) {
            l.realWords = true;
            for (const auto& u : e.units) l.words.push_back({u.t, 0, u.text});
            l.words.front().t = l.t;   // 첫 단위는 줄 시작과 같게
            for (size_t k = 0; k < e.units.size(); ++k) if (!trim(e.units[k].pron).empty()) l.unitPron += (l.unitPron.empty() ? "" : ";") + std::to_string(k) + "|" + trim(e.units[k].pron);
        }
        if (!e.furiAnn.empty() && plainFromAnnotated(e.furiAnn) == l.text) l.furiOverride = e.furiAnn;
        L.lines.push_back(std::move(l));
    }
    return L;
}
static std::string buildLRC() { return lyricsToLRC(toLyrics()); }
static void fromText(const std::string& txt) {
    if (txt.find("[0") != std::string::npos || txt.find("[1") != std::string::npos || txt.find("[2") != std::string::npos) {
        const Lyrics L = parseLRC(txt, g.song.lenSec);
        const auto keep = lines;
        fromLyrics(L, 0);
        for (auto& e : lines) for (auto& k : keep) if (k.text == e.text) { if (!k.autoReading.empty()) e.autoReading = k.autoReading; if (!k.autoFuriAnn.empty()) e.autoFuriAnn = k.autoFuriAnn; break; }
    } else {   // 시각 없는 가사 → 탭 싱크로 맞추기
        lines.clear();
        std::string cur;
        for (char c : txt + "\n") { if (c == '\n') { const std::string t = trim(cur); if (!t.empty()) { Line e; e.text = t; lines.push_back(e); } cur.clear(); } else cur += c; }
        tap = true; sel = 0;
    }
    dirty = true; previewDirty = true;
}
static double nowForTap() { return g.song.posSec - g.st.estLatencyMs / 1000.0 - 0.10; }   // 출력 지연 + 반응 시간 보정
static void tapNow() {
    if (sel < 0 || sel >= (int)lines.size() || !g.song.loaded) return;
    tapSnap(sel);
    moveLine(lines[sel], nowForTap());
    dirty = true; previewDirty = true;
    if (sel + 1 < (int)lines.size()) ++sel;
}
static void shiftFrom(int from, double d) {
    for (int i = std::max(0, from); i < (int)lines.size(); ++i) if (lines[i].t >= 0) moveLine(lines[i], lines[i].t + d);
    dirty = true; previewDirty = true;
}
// 자동 끝 시각 (정하지 않았을 때): 다음 줄 시작 조금 전, 또는 음절 수로 추정
static double autoEnd(int i) {
    const Line& e = lines[i];
    double next = 1e9;
    for (int k = i + 1; k < (int)lines.size(); ++k) if (lines[k].t > e.t) { next = lines[k].t; break; }
    double est = e.t + std::clamp((double)std::max(1.0f, syllables(e.text)) * 0.30, 1.0, 12.0);
    if (unitsValid(e)) est = std::max(est, e.units.back().t + 0.3 * std::max(1, e.units.back().morae));   // 줄 안 싱크가 있으면 마지막 글자 뒤까지
    return std::max(e.t + 0.4, std::min(est, next - 0.15));
}
static double endOf(int i) { const Line& e = lines[i]; return e.end > e.t ? e.end : autoEnd(i); }
// 한국어 독음 한 음절이 되는 가나인가 (작은 가나·っ·ん·ー 는 앞 음절에 붙음: 닷, 난, 코- )
static bool kanaStartsSyllable(uint32_t c) {
    static const uint32_t no[] = {0x3041, 0x3043, 0x3045, 0x3047, 0x3049, 0x3063, 0x3083, 0x3085, 0x3087, 0x308E, 0x3093,
                                  0x30A1, 0x30A3, 0x30A5, 0x30A7, 0x30A9, 0x30C3, 0x30E3, 0x30E5, 0x30E7, 0x30EE, 0x30F3, 0x30FC};
    for (uint32_t n : no) if (c == n) return false;
    return true;
}
static std::vector<std::string> splitMorae(const std::string& kana) {
    std::vector<std::string> m;
    for (size_t i = 0; i < kana.size();) {
        const size_t st = i; const uint32_t c = u8next(kana, i);
        const std::string ch = kana.substr(st, i - st);
        if (!m.empty() && (!isKana(c) || !kanaStartsSyllable(c))) m.back() += ch; else m.push_back(ch);
    }
    return m;
}
static std::vector<Furi> currentFuri(const Line& e) {
    const std::string tx = trim(e.text);
    std::vector<Furi> f;
    if (!e.furiAnn.empty() && plainFromAnnotated(e.furiAnn, &f) == tx) return f;
    f.clear();
    if (!e.autoFuriAnn.empty() && plainFromAnnotated(e.autoFuriAnn, &f) == tx) return f;
    return {};
}
// 후리가나를 한자마다 나눠 본 것 (学校/がっこう → 学/がっ, 校/こう). 못 나누면 덩어리 그대로
static std::vector<Furi> perKanjiFuri(const Line& e) {
    const std::string tx = trim(e.text);
    std::vector<Furi> out;
    for (const Furi& f : currentFuri(e)) {
        std::vector<uint32_t> cps; std::vector<uint32_t> offs;
        for (size_t i = f.start; i < f.start + f.len && i < tx.size();) { offs.push_back((uint32_t)i); cps.push_back(u8next(tx, i)); }
        std::vector<std::string> parts;
        bool allKanji = cps.size() >= 2; for (uint32_t c : cps) if (!isKanji(c)) allKanji = false;
        if (allKanji && kara::splitRunReading(cps, toHiragana(f.kana), parts) && parts.size() == cps.size()) {
            for (size_t k = 0; k < cps.size(); ++k) {
                const uint32_t st = offs[k], en = k + 1 < offs.size() ? offs[k + 1] : f.start + f.len;
                out.push_back({st, en - st, parts[k]});
            }
        } else out.push_back(f);
    }
    return out;
}
// 여는 괄호·따옴표 (뒤 글자에 붙음) / 닫는 괄호·따옴표 (앞 글자에 붙음)
static bool isOpenMark(uint32_t c) {
    return c == 0x300C || c == 0x300E || c == 0xFF08 || c == 0x3010 || c == 0x3008 || c == 0x300A || c == 0x3014 || c == 0x301D ||
           c == 0x201C || c == 0x2018 || c == '(' || c == '[' || c == '{';
}
static bool isCloseMark(uint32_t c) {
    return c == 0x300D || c == 0x300F || c == 0xFF09 || c == 0x3011 || c == 0x3009 || c == 0x300B || c == 0x3015 || c == 0x301F ||
           c == 0x201D || c == 0x2019 || c == ')' || c == ']' || c == '}';
}
static bool attachPrev(uint32_t c);
// 괄호 「…」 를 한 덩어리로: 여는 괄호만 있는 조각은 뒤에, 닫는 괄호·문장부호만 있는 조각은 앞에, 괄호가 안 닫힌 조각은 닫힐 때까지 이어 붙임
static std::vector<std::string> groupBrackets(const std::vector<std::string>& in) {
    auto only = [](const std::string& p, bool open) {
        bool any = false;
        for (size_t i = 0; i < p.size();) { const uint32_t c = u8next(p, i); if (c == ' ' || c == 0x3000) continue; if (open ? !isOpenMark(c) : !(isCloseMark(c) || attachPrev(c))) return false; any = true; }
        return any;
    };
    std::vector<std::string> out; std::string pending; int depth = 0;
    for (const std::string& p : in) {
        if (depth > 0 && !out.empty()) { out.back() += p; }
        else if (only(p, true)) { pending += p; continue; }
        else if (only(p, false) && !out.empty()) out.back() += p;
        else { out.push_back(pending + p); pending.clear(); }
        for (size_t i = 0; i < p.size();) { const uint32_t c = u8next(p, i); if (isOpenMark(c)) ++depth; else if (isCloseMark(c) && depth > 0) --depth; }
    }
    if (!pending.empty()) { if (out.empty()) out.push_back(pending); else out.back() += pending; }
    return out;
}
// 줄 안 싱크 단위 만들기: 단어(띄어쓰기) 또는 글자(작은 가나·ー·문장부호·공백은 앞 글자에 붙임)
static bool attachPrev(uint32_t c) {
    static const uint32_t small[] = {0x3041, 0x3043, 0x3045, 0x3047, 0x3049, 0x3063, 0x3083, 0x3085, 0x3087, 0x308E, 0x30A1, 0x30A3, 0x30A5,
                                     0x30A7, 0x30A9, 0x30C3, 0x30E3, 0x30E5, 0x30E7, 0x30EE, 0x30FC, 0x3001, 0x3002, 0x300D, 0x300F, 0xFF01, 0xFF1F, 0x2026, 0x301C, 0xFF5E};
    if (c == ' ' || c == 0x3000 || (c < 0x80 && std::ispunct((int)c))) return true;
    for (uint32_t s : small) if (c == s) return true;
    return false;
}
static void makeUnits(int i, bool chars) {
    Line& e = lines[i];
    if (e.t < 0) return;
    const std::string tx = trim(e.text);
    std::vector<std::string> parts;
    if (chars) {
        // 후리가나가 붙은 한자 덩어리(明日)와 영어 단어(summer)는 한 단위, 작은 가나·っ·ん·ー·기호·공백은 앞 단위에 붙음
        const std::vector<Furi> fu = perKanjiFuri(e);   // 숙어는 한자마다 나눠지면 한 글자씩 (「漢字」 → 「漢 · 字」)
        std::string pending;
        auto push = [&](const std::string& p) { parts.push_back(pending + p); pending.clear(); };
        for (size_t p = 0; p < tx.size();) {
            const Furi* f = nullptr;
            for (const Furi& x : fu) if (x.start == p && x.len > 0) { f = &x; break; }
            if (f) { push(tx.substr(p, f->len)); p += f->len; continue; }
            const size_t st = p; const uint32_t c = u8next(tx, p);
            const std::string ch = tx.substr(st, p - st);
            if (c < 0x80 && std::isalnum((int)c)) {
                size_t q = p; while (q < tx.size() && (unsigned char)tx[q] < 0x80 && (std::isalnum((unsigned char)tx[q]) || tx[q] == '\'')) ++q;
                push(tx.substr(st, q - st)); p = q; continue;
            }
            if (isOpenMark(c)) { pending += ch; continue; }                    // 여는 괄호는 뒤 글자에: 「漢
            const bool attach = attachPrev(c) || isCloseMark(c) || c == 0x3093 || c == 0x30F3;   // ん 도 앞 글자에 (받침), 닫는 괄호도: 字」
            if (attach) { if (parts.empty()) pending += ch; else parts.back() += ch; continue; }
            push(ch);
        }
        if (!pending.empty()) { if (parts.empty()) parts.push_back(pending); else parts.back() += pending; }
    } else {
        // 일본어 줄: 띄어쓰기가 없어도 문절(낱말 + 뒤 조사) 단위로. 괄호 「…」 는 한 낱말로 묶음
        std::vector<JpToken> toks; std::vector<kara::RubySeg> segs;
        if (hasKana(tx) && mecabAnalyze(tx, toks) && kara::phraseSegments(tx, toks, segs) && segs.size() > 1) {
            std::vector<std::string> raw;
            for (auto& sg : segs) {
                const bool space = trim(sg.text).empty();
                if (space && !raw.empty()) raw.back() += sg.text; else raw.push_back(sg.text);
            }
            parts = groupBrackets(raw);
        } else {
            std::string cur;
            for (char c : tx) { cur += c; if (c == ' ') { parts.push_back(cur); cur.clear(); } }
            if (!cur.empty()) parts.push_back(cur);
            parts = groupBrackets(parts);
        }
    }
    if (parts.empty()) return;
    const double a = e.t, b = endOf(i);
    double total = 0; std::vector<double> w;
    for (auto& p : parts) { const double sy = std::max(0.5f, syllables(p)); w.push_back(sy); total += sy; }
    e.units.clear();
    double t = a;
    for (size_t k = 0; k < parts.size(); ++k) { Unit u; u.text = parts[k]; u.t = t; e.units.push_back(u); t += (b - a) * w[k] / total; }
    if (e.end < 0) e.end = b;
    dirty = previewDirty = true;
}
// 모든 행을 단어/글자로 나누기 (시각이 있는 글자 줄만, 한 번에 되돌릴 수 있음)
static void makeUnitsAll(bool chars) {
    int n = 0;
    for (int i = 0; i < (int)lines.size(); ++i) if (lines[i].t >= 0 && !trim(lines[i].text).empty()) { makeUnits(i, chars); ++n; }
    utap = -1; kLine = -1;
    if (n) { char b[256]; snprintf(b, sizeof b, T("%d줄을 %s로 나눴어요 (되돌리기 Ctrl+Z)"), n, chars ? T("글자") : T("단어")); g.notify(b); }
    else g.notify(T("시각이 정해진 가사 줄이 없어요"));
}
// 이미 있는 단위들을 시작~끝 사이에 음절 수 비율로 고르게
static void evenUnits(int i) {
    Line& e = lines[i];
    if (e.units.empty() || e.t < 0) return;
    const double a = e.t, b = endOf(i);
    double total = 0; for (auto& u : e.units) total += std::max(0.5f, syllables(u.text));
    double t = a;
    for (auto& u : e.units) { u.t = t; t += (b - a) * std::max(0.5f, syllables(u.text)) / total; }
    dirty = previewDirty = true;
}
// ---------------------------------------------------------------- K 싱크 (음절마다 K)
// 다음 음절의 소리 (한글)
static std::string kNextSound(const Line& e) {
    if (kUnit >= (int)e.units.size()) return {};
    const Unit& u = e.units[kUnit];
    if (kMora < (int)u.moraKana.size()) { const std::string& m = u.moraKana[kMora]; return hasKana(m) ? kanaToHangul(m) : m; }
    return trim(u.text);
}
static void kTap() {
    if (sel < 0 || sel >= (int)lines.size() || !g.song.loaded) return;
    if (!g.song.playing) {   // 멈춰 있으면 줄 2초 전부터 재생만 (이번 누름은 기록 안 함)
        if (lines[sel].t >= 0) act::seek(std::max(0.0, lines[sel].t - 2.0));
        act::togglePlay();
        return;
    }
    if (kLine != sel) tapSnap(sel);
    Line& e = lines[sel];
    if (kLine != sel) {
        if (trim(e.text).empty()) { if (sel + 1 < (int)lines.size()) { ++sel; lastSel = -2; } return; }
        if (e.t < 0) e.t = std::max(0.0, nowForTap());
        if (!unitsValid(e)) makeUnits(sel, true);   // 이미 나눠 둔(병합한) 블록이 있으면 그대로 씀
        if (!unitsValid(e)) return;
        computeMorae(e);
        { double tt = e.t; for (auto& u : e.units) { u.t = tt; tt += 0.3 * u.morae; } }   // 누르면서 바뀜
        kLine = sel; kUnit = 0; kMora = 0; e.end = -1; utap = -1;
    }
    const double t = std::max(0.0, nowForTap());
    if (kMora == 0) {
        if (kUnit == 0) { e.t = t; e.units[0].t = t; }
        else e.units[kUnit].t = std::max(t, e.units[kUnit - 1].t + 0.03);
        // 아직 안 누른 뒤 단위들은 지금까지 빠르기(음절당)로 이어서 깔아 둠
        int doneMorae = 0; for (int k = 0; k < kUnit; ++k) doneMorae += e.units[k].morae;
        const double pace = doneMorae > 0 ? std::clamp((e.units[kUnit].t - e.t) / doneMorae, 0.12, 0.8) : 0.3;
        for (size_t k = kUnit + 1; k < e.units.size(); ++k) e.units[k].t = e.units[k - 1].t + pace * e.units[k - 1].morae;
    }
    if (++kMora >= e.units[kUnit].morae) { ++kUnit; kMora = 0; }
    if (kUnit >= (int)e.units.size()) {
        // 줄 끝: 마지막 단위 + 한 음절쯤 (다음 줄 시작 전까지)
        std::vector<double> gaps;
        for (size_t k = 1; k < e.units.size(); ++k) gaps.push_back((e.units[k].t - e.units[k - 1].t) / std::max(1, e.units[k - 1].morae));
        double g1 = 0.35;
        if (!gaps.empty()) { std::nth_element(gaps.begin(), gaps.begin() + gaps.size() / 2, gaps.end()); g1 = std::clamp(gaps[gaps.size() / 2], 0.15, 0.8); }
        double en = e.units.back().t + g1 * e.units.back().morae;
        for (int k = sel + 1; k < (int)lines.size(); ++k) if (lines[k].t > e.t) { en = std::min(en, lines[k].t - 0.02); break; }
        e.end = std::max(en, e.units.back().t + 0.05);
        kLine = -1;
        if (sel + 1 < (int)lines.size()) { ++sel; lastSel = -2; }   // 다음 K 는 다음 줄 첫 음절
    }
    dirty = previewDirty = true;
}

// 단위마다 K 를 누를 음절 수와 그 소리: 싱크용 발음(한글)이 있으면 그 글자 수, 한자는 후리가나, 가나·한글은 글자, 영어는 음절 추정
static void computeMorae(Line& e) {
    const std::vector<Furi> fu = perKanjiFuri(e);
    std::string joined; for (auto& u : e.units) joined += u.text;
    size_t lead = 0; while (lead < joined.size() && joined[lead] == ' ') ++lead;
    size_t off = 0;
    for (Unit& u : e.units) {
        const long base = (long)off - (long)lead;
        off += u.text.size();
        u.moraKana.clear();
        if (!trim(u.pron).empty()) {
            const std::string pr = trim(u.pron);
            for (size_t i = 0; i < pr.size();) { const size_t st = i; const uint32_t c = u8next(pr, i); if (c >= 0xAC00 && c <= 0xD7A3) u.moraKana.push_back(pr.substr(st, i - st)); }
            if (u.moraKana.empty()) u.moraKana.push_back(pr);
            u.morae = (int)u.moraKana.size();
            continue;
        }
        for (size_t i = 0; i < u.text.size();) {
            const long pos = base + (long)i;
            const Furi* f = nullptr;
            for (const Furi& x : fu) if (pos >= 0 && (long)x.start == pos) { f = &x; break; }
            if (f) { for (auto& m : splitMorae(f->kana)) u.moraKana.push_back(m); i += f->len; continue; }
            const size_t st = i; const uint32_t c = u8next(u.text, i);
            const std::string ch = u.text.substr(st, i - st);
            if (isKana(c)) { if (kanaStartsSyllable(c) || u.moraKana.empty()) u.moraKana.push_back(ch); else u.moraKana.back() += ch; }
            else if (c >= 0xAC00 && c <= 0xD7A3) u.moraKana.push_back(ch);
            else if (c < 0x80 && std::isalnum((int)c)) {
                size_t q = i; while (q < u.text.size() && (unsigned char)u.text[q] < 0x80 && (std::isalnum((unsigned char)u.text[q]) || u.text[q] == '\'')) ++q;
                const std::string w = u.text.substr(st, q - st); i = q;
                const int n = std::max(1, (int)std::lround(syllables(w)));
                for (int k = 0; k < n; ++k) u.moraKana.push_back(w);
            } else if (isKanji(c)) u.moraKana.push_back(ch);   // 후리가나 없는 한자: 한 번
        }
        u.morae = std::max(1, (int)u.moraKana.size());
    }
}
// 블록 병합: [a, b] 단위를 하나로 (시작은 a 의 시각, 발음은 이어 붙임)
static void mergeUnits(int i, int a, int b) {
    Line& e = lines[i];
    if (a < 0 || b >= (int)e.units.size() || b <= a) return;
    Unit m = e.units[a];
    std::string pr = trim(m.pron);
    for (int k = a + 1; k <= b; ++k) { m.text += e.units[k].text; const std::string p2 = trim(e.units[k].pron); if (!p2.empty()) pr += (pr.empty() ? "" : " ") + p2; }
    m.pron = pr;
    e.units.erase(e.units.begin() + a, e.units.begin() + b + 1);
    e.units.insert(e.units.begin() + a, m);
    dirty = previewDirty = true;
}
// 블록 쪼개기: 한 단위를 글자로 (시각은 이 단위 시작~다음 단위 시작 사이에 고르게)
static void splitUnit(int i, int u) {
    Line& e = lines[i];
    if (u < 0 || u >= (int)e.units.size()) return;
    const Unit src = e.units[u];
    std::vector<std::string> parts;
    for (size_t p = 0; p < src.text.size();) {
        const size_t st = p; const uint32_t c = u8next(src.text, p);
        const std::string ch = src.text.substr(st, p - st);
        if (!parts.empty() && (attachPrev(c) || c == 0x3093 || c == 0x30F3)) parts.back() += ch; else parts.push_back(ch);
    }
    if (parts.size() < 2) return;
    const double a = src.t, b = u + 1 < (int)e.units.size() ? e.units[u + 1].t : endOf(i);
    e.units.erase(e.units.begin() + u);
    for (size_t k = 0; k < parts.size(); ++k) { Unit x; x.text = parts[k]; x.t = a + (b - a) * k / parts.size(); e.units.insert(e.units.begin() + u + k, x); }
    dirty = previewDirty = true;
}
static int uSelA = -1, uSelB = -1, uSelLine = -1;   // 타임라인에서 고른 블록 범위
static int pronEnterFrame = -1;   // 싱크 발음 칸의 Enter 프레임 (편집기의 Enter=탭 싱크와 겹치지 않게)
static bool pronFocus = false;                      // 다음 프레임에 싱크 발음 칸에 커서를 둠 (Enter·Tab 으로 다음 블록)

// 줄 안 탭 싱크: Space 마다 다음 단위의 시작, 마지막엔 줄 끝
static void tapUnit() {
    if (sel < 0 || sel >= (int)lines.size() || utap < 0) return;
    tapSnap(sel);
    Line& e = lines[sel];
    const double t = std::max(0.0, nowForTap());
    if (utap < (int)e.units.size()) {
        if (utap == 0) { e.t = t; e.units[0].t = t; }
        else e.units[utap].t = std::max(t, e.units[utap - 1].t + 0.03);
        ++utap;
    } else {
        e.end = std::max(t, e.units.empty() ? e.t + 0.1 : e.units.back().t + 0.05);
        utap = -1;
    }
    dirty = previewDirty = true;
}
static void rebuildPreview() {
    auto P = std::make_shared<Lyrics>(toLyrics());
    finalizeLyrics(*P, g.song.lenSec);
    // 자동 독음은 지금 가사에서 같은 줄을 찾아 빌려 옴 (고친 독음은 그대로 적용)
    auto Ld = g.lyrics.data;
    for (auto& l : P->lines) {
        l.japanese = hasJapaneseScript(l.text) && hasKana(l.text);
        if (Ld) for (auto& o : Ld->lines) if (o.text == l.text && !o.ruby.empty()) { if (l.rubyOverride.empty()) l.ruby = o.ruby; l.furi = o.furi; l.japanese = o.japanese; break; }
    }
    applyRubyOverrides(*P);
    preview = P; previewDirty = false;
    // 목록의 '자동 독음' 안내도 고친 후리가나를 반영한 읽기로
    for (auto& e : lines) {
        if (e.t < 0) continue;
        for (auto& pl : P->lines) if (std::fabs(pl.t - e.t) < 0.0005 && pl.text == trim(e.text)) { if (!pl.ruby.empty()) e.autoReading = kara::rubyLine(pl.ruby); break; }
    }
}


// ---------------------------------------------------------------- 줄 상세 (선택한 줄)
// 시간 입력 칸 하나 (편집이 끝나면 out 에 반영, true)
static bool timeBox(const char* id, double t, double& out, float w) {
    char tb[256]; snprintf(tb, sizeof tb, "%s", t < 0 ? "" : lrcTime(t).c_str());
    ImGui::SetNextItemWidth(w);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(10), std::max(0.0f, (px(32) - ImGui::GetFontSize()) * 0.5f)));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, px(8));
    ImGui::InputTextWithHint(id, T("자동"), tb, sizeof tb, ImGuiInputTextFlags_CharsNoBlank);
    ImGui::PopStyleVar(2);
    if (!ImGui::IsItemDeactivatedAfterEdit()) return false;
    const std::string st = trim(tb);
    double v;
    if (st.empty()) { out = -1; return true; }
    if (parseTimeTag(st, v)) { out = v; return true; }
    if (std::isdigit((unsigned char)st[0])) { out = std::atof(st.c_str()); return true; }
    return false;
}

static void detailPanel(int i) {
    Line& e = lines[i];
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float padX = ImGui::GetStyle().WindowPadding.x;
    const float W = ImGui::GetContentRegionAvail().x;
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const float y0 = ImGui::GetCursorPosY();
    auto at = [](float x, float y) { ImGui::SetCursorPos(ImVec2(x, y)); };
    auto label = [](float x, float y, float h, ImU32 c, const char* t) {
        const ImVec2 ts = ImGui::CalcTextSize(t); ImGui::SetCursorPos(ImVec2(x, y + (h - ts.y) / 2)); TextCol(c, "%s", t); return ts.x;
    };
    float x = padX + px(14), ry = y0 + px(12);
    auto next = [&]() { x = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x; };
    const bool hasT = e.t >= 0;
    const double end = hasT ? endOf(i) : -1;
    // 1) 시작 · 끝 · 듣기 · 구간 반복
    { FontScope f(FB, 13.5f); char b[256]; snprintf(b, sizeof b, T("줄 %d 상세"), i + 1); x += label(x, ry, px(32), C_WHITE, b); }
    x += px(18) + label(x + px(18), ry, px(32), C_DIM, T("시작"));
    {
        FontScope f(FB, 14.0f);
        at(x + px(8), ry); double v;
        if (timeBox("##st", e.t, v, px(100))) {
            if (v < 0) { e.t = -1; e.units.clear(); e.end = -1; }
            else { e.t = v; if (!e.units.empty()) { e.units[0].t = v; for (size_t k = 1; k < e.units.size(); ++k) e.units[k].t = std::max(e.units[k].t, e.units[k - 1].t + 0.02); } if (e.end >= 0) e.end = std::max(e.end, v + 0.1); }
            dirty = previewDirty = true;
        }
        next();
    }
    ImGui::BeginDisabled(!hasT);
    auto nudgeStart = [&](double d) { const double v = std::max(0.0, e.t + d); if (!e.units.empty()) { if (e.units.size() > 1 && v >= e.units[1].t - 0.02) return; e.units[0].t = v; } if (e.end >= 0 && v >= e.end - 0.05) return; e.t = v; dirty = previewDirty = true; };
    at(x + px(4), ry); if (Button("-0.05##st", false, 54, 32)) nudgeStart(-0.05); next();
    at(x + px(4), ry); if (Button("+0.05##st", false, 54, 32)) nudgeStart(0.05); next();
    at(x + px(4), ry); if (Button(T("지금##st"), false, 0, 32)) nudgeStart(nowForTap() - e.t); next();
    x += px(22) + label(x + px(22), ry, px(32), C_DIM, T("끝"));
    {
        FontScope f(FB, 14.0f);
        at(x + px(8), ry); double v;
        if (timeBox("##en", e.end, v, px(100))) { e.end = v < 0 ? -1 : std::max(v, (e.units.empty() ? e.t : e.units.back().t) + 0.05); dirty = previewDirty = true; }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("이 시각에 줄 칠하기가 끝납니다. 비우면 자동 (지금 %s)"), lrcTime(end).c_str());
        next();
    }
    auto nudgeEnd = [&](double d) { const double base = e.end > e.t ? e.end : end; e.end = std::max(base + d, (e.units.empty() ? e.t : e.units.back().t) + 0.05); dirty = previewDirty = true; };
    at(x + px(4), ry); if (Button("-0.05##en", false, 54, 32)) nudgeEnd(-0.05); next();
    at(x + px(4), ry); if (Button("+0.05##en", false, 54, 32)) nudgeEnd(0.05); next();
    at(x + px(4), ry); if (Button(T("지금##en"), false, 0, 32)) { e.end = std::max(nowForTap(), (e.units.empty() ? e.t : e.units.back().t) + 0.05); dirty = previewDirty = true; } next();
    at(x + px(4), ry); if (Button(T("자동##en"), false, 0, 32)) { e.end = -1; dirty = previewDirty = true; } next();
    at(x + px(18), ry);
    if (Button(T("이 줄 듣기"), true, 0, 32)) {
        const bool rev = revertTapped(i);   // 탭하는 중이면 탭하기 전 모습으로
        if (rev) g.notify(T("탭하기 전으로 되돌리고 줄 앞부터 다시 들어요"));
        act::seek(std::max(0.0, lines[i].t - (rev ? 2.0 : 1.0))); if (!g.song.playing) act::togglePlay();
    }
    if (ImGui::IsItemHovered() && tapSnaps.count(i)) ImGui::SetTooltip(T("탭하는 중이라 누르면 이 줄을 탭하기 전으로 되돌리고 다시 들어요 (Ctrl+Z 로 취소)"));
    next();
    at(x + px(12), ry + px(5)); Toggle("loopline", &loopLine); next();
    label(x + px(8), ry, px(32), loopLine ? C_WHITE : C_DIM, T("구간 반복"));
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("이 줄 끝을 지나면 줄 시작 1초 전으로 돌아가 계속 반복합니다"));
    ImGui::EndDisabled();
    // 2) 타임라인: 줄 안 단위 블록, 경계를 끌어서 시각 조정
    const float tlY = ry + px(32) + px(12), tlH = px(70), tlX = padX + px(14), tlW = W - px(28);
    const ImVec2 a(p0.x + px(14), p0.y + (tlY - y0)), b(a.x + tlW, a.y + tlH);
    dl->AddRectFilled(a, b, IM_COL32(10, 12, 20, 255), px(8));
    if (hasT) {
        const bool valid = unitsValid(e);
        const double lastU = valid ? e.units.back().t : e.t;
        const double r0 = e.t - 0.6, r1 = std::max(end, lastU + 0.3) + 0.6;
        auto X = [&](double t) { return a.x + (float)((t - r0) / (r1 - r0)) * tlW; };
        auto TX = [&](float xx) { return r0 + (double)(xx - a.x) / tlW * (r1 - r0); };
        dl->PushClipRect(a, b, true);
        // 눈금 (0.5초)
        { FontScope f(F, 10.5f);
          for (double t = std::ceil(r0 * 2) / 2; t <= r1; t += 0.5) {
              const bool whole = std::fabs(t - std::round(t)) < 1e-6;
              dl->AddLine(ImVec2(X(t), a.y), ImVec2(X(t), a.y + (whole ? px(10) : px(5))), IM_COL32(255, 255, 255, whole ? 90 : 40));
              if (whole) { char tb[256]; snprintf(tb, sizeof tb, "%d:%02d", (int)t / 60, (int)t % 60); dl->AddText(ImVec2(X(t) + px(3), a.y + px(1)), IM_COL32(255, 255, 255, 80), tb); } } }
        // 줄 구간
        dl->AddRectFilled(ImVec2(X(e.t), a.y + px(16)), ImVec2(X(end), b.y - px(6)), IM_COL32(32, 46, 86, 255), px(6));
        // 단위 블록
        ImFont* const lineFont = lyFont(e.text, true);
        std::vector<std::pair<double, std::string>> blocks;
        if (valid) for (auto& u : e.units) blocks.push_back({u.t, u.text}); else blocks.push_back({e.t, trim(e.text)});
        { FontScope f(lineFont, 14.0f);
          for (size_t k = 0; k < blocks.size(); ++k) {
              const double t0 = blocks[k].first, t1 = k + 1 < blocks.size() ? blocks[k + 1].first : end;
              const ImVec2 q0(X(t0) + 1, a.y + px(18)), q1(X(t1) - 1, b.y - px(8));
              const bool next = (utap >= 0 && (int)k == utap) || (kLine == i && (int)k == kUnit);
              const bool picked = valid && uSelLine == i && uSelA >= 0 && (int)k >= uSelA && (int)k <= uSelB;
              dl->AddRectFilled(q0, q1, next ? IM_COL32(255, 200, 60, 90) : picked ? IM_COL32(110, 150, 240, 235) : (k % 2 ? IM_COL32(60, 90, 160, 200) : IM_COL32(70, 110, 190, 200)), px(4));
              if (picked) dl->AddRect(q0, q1, IM_COL32(255, 255, 255, 230), px(4), 0, px(2));
              if (valid && !trim(e.units[k].pron).empty()) dl->AddCircleFilled(ImVec2(q1.x - px(5), q0.y + px(5)), px(2.5f), IM_COL32(255, 210, 80, 255));   // 싱크 발음 있음
              const std::string tx = trim(blocks[k].second);
              const ImVec2 ts = ImGui::CalcTextSize(tx.c_str());
              dl->PushClipRect(q0, q1, true);
              dl->AddText(ImVec2(std::max(q0.x + px(3), (q0.x + q1.x - ts.x) / 2), (q0.y + q1.y - ts.y) / 2), IM_COL32_WHITE, tx.c_str());
              dl->PopClipRect();
          } }
        // 재생 위치
        const double pos = g.song.posSec;
        if (pos >= r0 && pos <= r1) dl->AddLine(ImVec2(X(pos), a.y), ImVec2(X(pos), b.y), IM_COL32(90, 220, 255, 255), px(2));
        dl->PopClipRect();
        // 빈 곳(눈금 줄·블록 밖)을 누르면 그 시각으로 이동
        ImGui::SetCursorScreenPos(a);
        ImGui::SetNextItemAllowOverlap();
        if (ImGui::InvisibleButton("##tl", ImVec2(tlW, tlH))) act::seek(std::max(0.0, TX(ImGui::GetIO().MousePos.x)));
        // 블록 누르기 = 고르기 (Shift = 범위), 두 번 누르기 = 그 블록부터 듣기
        if (valid) {
            if (uSelLine != i) { uSelLine = i; uSelA = uSelB = -1; }
            for (size_t k = 0; k < e.units.size(); ++k) {
                const double t0 = e.units[k].t, t1 = k + 1 < e.units.size() ? e.units[k + 1].t : end;
                const float x0 = X(t0) + px(6), x1 = X(t1) - px(6);
                if (x1 - x0 < px(4)) continue;
                ImGui::PushID((int)k + 5000);
                ImGui::SetCursorScreenPos(ImVec2(x0, a.y + px(18)));
                ImGui::SetNextItemAllowOverlap();
                if (ImGui::InvisibleButton("##blk", ImVec2(x1 - x0, tlH - px(26)))) {
                    if (ImGui::GetIO().KeyShift && uSelA >= 0) { uSelA = std::min(uSelA, (int)k); uSelB = std::max(uSelB, (int)k); }
                    else if (uSelA == (int)k && uSelB == (int)k) uSelA = uSelB = -1;
                    else uSelA = uSelB = (int)k;
                }
                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) { act::seek(std::max(0.0, t0 - 1.0)); if (!g.song.playing) act::togglePlay(); }
                if (ImGui::IsItemHovered()) {
                    const std::string pr = trim(e.units[k].pron);
                    ImGui::SetTooltip(T("%s  %s%s%s\n누르기: 고르기 · Shift+누르기: 범위 · 두 번: 여기부터 듣기"), trim(e.units[k].text).c_str(), lrcTime(t0).c_str(),
                                      pr.empty() ? "" : T("\n싱크 발음: "), pr.c_str());
                }
                ImGui::PopID();
            }
            if (uSelB >= (int)e.units.size()) uSelA = uSelB = -1;
        }
        // 손잡이: 0 = 시작, 1..n-1 = 단위 경계, n = 끝 (끌어서 조정)
        const int n = valid ? (int)e.units.size() : 1;
        for (int k = 0; k <= n; ++k) {
            const double tk = k == 0 ? e.t : k == n ? end : e.units[k].t;
            const float hx = X(tk);
            const ImU32 col = k == 0 ? IM_COL32(120, 230, 140, 255) : k == n ? IM_COL32(255, 120, 120, 255) : IM_COL32(255, 255, 255, 230);
            ImGui::PushID(k);
            ImGui::SetCursorScreenPos(ImVec2(hx - px(6), a.y + px(12)));
            ImGui::InvisibleButton("##h", ImVec2(px(12), tlH - px(12)));
            const bool act = ImGui::IsItemActive(), hov = ImGui::IsItemHovered();
            if (hov || act) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            if (act && ImGui::IsMouseDragging(0, 0.0f)) {
                double v = TX(ImGui::GetIO().MousePos.x);
                const double lo = k == 0 ? 0.0 : (k == n ? (valid ? e.units[n - 1].t : e.t) + 0.05 : e.units[k - 1].t + 0.02);
                const double hi = k == 0 ? (valid && n > 1 ? e.units[1].t - 0.02 : end - 0.05) : (k == n ? 1e9 : (k + 1 < n ? e.units[k + 1].t : end) - 0.02);
                v = std::clamp(v, lo, std::max(lo, hi));
                if (k == 0) { e.t = v; if (valid) e.units[0].t = v; }
                else if (k == n) e.end = v;
                else e.units[k].t = v;
                dirty = previewDirty = true;
            }
            if (hov || act) ImGui::SetTooltip("%s %s", k == 0 ? T("시작") : k == n ? T("끝") : T("경계"), lrcTime(tk).c_str());
            dl->AddLine(ImVec2(hx, a.y + px(12)), ImVec2(hx, b.y - px(2)), col, (hov || act) ? px(3) : px(2));
            dl->AddCircleFilled(ImVec2(hx, a.y + px(14)), (hov || act) ? px(5) : px(4), col);
            ImGui::PopID();
        }
        if (!valid) { FontScope f(F, 11.5f); const char* m = T("단어나 글자로 나누면 줄 안 싱크를 맞출 수 있어요"); const ImVec2 ts = ImGui::CalcTextSize(m), tp(b.x - ts.x - px(10), a.y + px(1));
                     dl->AddRectFilled(ImVec2(tp.x - px(6), tp.y), ImVec2(b.x - px(2), tp.y + ts.y + px(1)), IM_COL32(20, 22, 30, 255), px(4));   // 눈금 글자 위에 겹치지 않게
                     dl->AddText(tp, IM_COL32(255, 255, 255, 120), m); }
    } else {
        FontScope f(F, 13.0f);
        const char* m = T("이 줄은 아직 시작 시각이 없어요 · 탭 싱크나 '지금 시각으로'로 먼저 정해 주세요");
        const ImVec2 ts = ImGui::CalcTextSize(m);
        dl->AddText(ImVec2((a.x + b.x - ts.x) / 2, (a.y + b.y - ts.y) / 2), C_DIM, m);
    }
    // 3) 줄 안 싱크 도구
    x = padX + px(14); ry = tlY + tlH + px(10);
    ImGui::BeginDisabled(!hasT);
    x += label(x, ry, px(32), C_DIM, T("줄 안 싱크"));
    at(x + px(10), ry); if (Button(T("단어로 나누기"), false, 0, 32)) makeUnits(i, false); next();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("띄어쓰기 단위로 나눠 시작~끝 사이에 고르게 배치합니다"));
    at(x + px(4), ry); if (Button(T("글자로 나누기"), false, 0, 32)) makeUnits(i, true); next();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("한 글자씩 나눕니다 (작은 가나·ー·문장부호는 앞 글자에 붙음)"));
    at(x + px(4), ry); if (Button(T("고르게"), false, 0, 32)) evenUnits(i); next();
    at(x + px(4), ry); if (Button(T("지우기"), false, 0, 32)) { e.units.clear(); dirty = previewDirty = true; } next();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("줄 안 싱크를 지우고 자동(음절 수 비율)으로 돌아갑니다"));
    {
        const bool on = utap >= 0;
        at(x + px(16), ry);
        if (Button(on ? T("줄 안 탭 멈추기") : T("줄 안 탭 싱크"), !on, 0, 32)) {
            if (on) utap = -1;
            else { tapSnap(i); if (!unitsValid(e)) makeUnits(i, !std::any_of(e.text.begin(), e.text.end(), [](char c) { return c == ' '; }) || hasKana(e.text)); utap = 0; act::seek(std::max(0.0, e.t - 2.0)); if (!g.song.playing) act::togglePlay(); }
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("줄 2초 전부터 재생됩니다. 단어/글자가 시작될 때마다 Space,\n마지막 단위가 끝나는 순간 한 번 더 Space 를 누르면 줄 끝이 정해집니다."));
        next();
        if (on && unitsValid(e)) {
            char b[256];
            if (utap < (int)e.units.size()) snprintf(b, sizeof b, T("다음: \"%s\"  (%d/%d) · Space"), trim(e.units[utap].text).c_str(), utap + 1, (int)e.units.size());
            else snprintf(b, sizeof b, T("다음: 줄 끝 · Space"));
            FontScope f(lyFont(e.text, true), 13.5f);
            label(x + px(12), ry, px(32), IM_COL32(255, 210, 80, 255), b);
        } else if (kLine == i && kUnit < (int)e.units.size()) {
            char b[256];
            snprintf(b, sizeof b, T("K 싱크 · 다음 소리 \"%s\"  (%s %d/%d)"), kNextSound(e).c_str(), trim(e.units[kUnit].text).c_str(), kUnit + 1, (int)e.units.size());
            FontScope f(lyFont(e.text, true), 13.5f);
            label(x + px(12), ry, px(32), IM_COL32(255, 210, 80, 255), b);
        } else {
            FontScope f(F, 12.5f);
            label(x + px(12), ry, px(32), C_DIM, T("K 키: 소리(음절)마다 눌러 글자 싱크 맞추기"));
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("노래를 들으며 글자가 소리 날 때마다 K 를 누르세요.\n예) 誰よりも → (K)다 (K)레 (K)요 (K)리 (K)모\n한자는 후리가나 음절 수만큼, っ·ん·ー 는 앞 음절에 붙어서 누르지 않습니다.\n줄의 마지막 음절을 누르면 줄 끝이 정해지고, 다음 K 는 다음 줄로 이어집니다."));
        }
    }
    ImGui::EndDisabled();
    float yEnd = ry + px(32) + px(10);
    // 3b) 고른 블록: 병합 · 쪼개기 · 싱크용 발음(한글)
    if (hasT && unitsValid(e)) {
        x = padX + px(14); ry = yEnd;
        const bool any = uSelLine == i && uSelA >= 0 && uSelB < (int)e.units.size();
        if (!any) {
            FontScope f(F, 12.5f);
            label(x, ry, px(32), C_FAINT, T("블록을 누르면 고르고, Shift+누르기로 여러 개를 골라 병합하거나 싱크용 한글 발음(예: summer rain → 서머 레인)을 넣을 수 있어요"));
        } else {
            std::string picked; for (int k = uSelA; k <= uSelB; ++k) picked += e.units[k].text;
            picked = trim(picked);
            { char b[256]; snprintf(b, sizeof b, T("고른 블록 %d개"), uSelB - uSelA + 1); x += label(x, ry, px(32), C_DIM, b); }
            { FontScope f(lyFont(picked, true), 14.0f); x += px(10) + label(x + px(10), ry, px(32), C_TEXT, ("\"" + picked + "\"").c_str()); }
            ImGui::BeginDisabled(uSelB <= uSelA);
            at(x + px(14), ry); if (Button(T("병합"), true, 0, 32)) { mergeUnits(i, uSelA, uSelB); uSelB = uSelA; if (kLine == i) kLine = -1; } next();
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("고른 블록을 한 싱크 블록으로 합칩니다 (Ctrl+M)"));
            ImGui::BeginDisabled(uSelB != uSelA || cpCount(e.units[uSelA].text) < 2);
            at(x + px(4), ry); if (Button(T("쪼개기"), false, 0, 32)) { splitUnit(i, uSelA); uSelA = uSelB = -1; if (kLine == i) kLine = -1; } next();
            ImGui::EndDisabled();
            if (uSelA == uSelB) {
                Unit& u = e.units[uSelA];
                x += px(18) + label(x + px(18), ry, px(32), C_DIM, T("싱크 발음(한글)"));
                at(x + px(8), ry);
                FontScope f(F, 14.0f);
                ImGui::SetNextItemWidth(px(220));
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(10), std::max(0.0f, (px(32) - ImGui::GetFontSize()) * 0.5f)));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, px(8));
                ImGui::PushID(i * 4096 + uSelA);   // 블록마다 다른 칸: 다음 블록으로 넘어가면 새 칸으로 입력
                if (pronFocus) { ImGui::SetKeyboardFocusHere(); pronFocus = false; }
                tabMove = 0;
                if (InputStr("##pron", u.pron, T("예: 서머 레인"), ImGuiInputTextFlags_CallbackCompletion)) { dirty = previewDirty = true; if (kLine == i) computeMorae(e); }
                const bool enter = ImGui::IsItemDeactivated() && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false));
                ImGui::PopID();
                ImGui::PopStyleVar(2);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("K 싱크할 때만 쓰는 발음입니다 (가사 화면에는 나오지 않음).\n한글 글자 수만큼 K 를 누르면 됩니다.\nEnter·Tab: 다음 블록으로 · Shift+Tab: 앞 블록으로"));
                // Enter·Tab → 다음 블록 (줄 끝이면 다음 줄의 첫 블록), Shift+Tab → 앞 블록
                if (enter) pronEnterFrame = ImGui::GetFrameCount();
                const int mv = enter ? 1 : tabMove;
                if (mv != 0) {
                    if (kLine == i) computeMorae(e);
                    int nl = i, nu = uSelA + mv;
                    if (nu >= (int)e.units.size()) {   // 다음 줄 (줄 안 싱크 블록이 있는 줄)
                        nl = -1;
                        for (int j = i + 1; j < (int)lines.size(); ++j) if (lines[j].t >= 0 && unitsValid(lines[j])) { nl = j; break; }
                        nu = 0;
                    } else if (nu < 0) {
                        nl = -1;
                        for (int j = i - 1; j >= 0; --j) if (lines[j].t >= 0 && unitsValid(lines[j])) { nl = j; break; }
                        nu = nl >= 0 ? (int)lines[nl].units.size() - 1 : 0;
                    }
                    if (nl >= 0) {
                        if (nl != i) { sel = nl; lastSel = -2; }
                        uSelLine = nl; uSelA = uSelB = nu; pronFocus = true;
                    } else if (tabMove != 0) pronFocus = true;   // 끝: 같은 칸에 그대로
                }
                next();
                Line tmp = e; computeMorae(tmp);
                char b[256]; snprintf(b, sizeof b, T("K %d번"), tmp.units[uSelA].morae);
                label(x + px(10), ry, px(32), C_FAINT, b);
            }
        }
        yEnd = ry + px(32) + px(10);
    }
    // 4) 후리가나 (한자 덩어리마다)
    const std::string tx = trim(e.text);
    const auto runs = kanjiRuns(tx);
    if (!runs.empty()) {
        std::vector<Furi> cur; bool overridden = false;
        if (!e.furiAnn.empty()) { std::vector<Furi> f2; if (plainFromAnnotated(e.furiAnn, &f2) == tx) { cur = f2; overridden = true; } }
        std::vector<Furi> autoF; bool hasAuto = false;
        if (!e.autoFuriAnn.empty()) { if (plainFromAnnotated(e.autoFuriAnn, &autoF) == tx) hasAuto = true; else autoF.clear(); }
        if (!overridden) cur = autoF;
        auto kanaIn = [&](const std::vector<Furi>& fs, std::pair<uint32_t, uint32_t> r) { std::string k; for (auto& f : fs) if (f.start >= r.first && f.start < r.first + r.second) k += f.kana; return k; };
        std::vector<std::string> vals; for (auto& r : runs) vals.push_back(kanaIn(cur, r));
        x = padX + px(14); ry = yEnd;
        x += label(x, ry, px(32), C_DIM, T("후리가나"));
        float cx = x + px(12);
        bool changed = false;
        const float maxX = padX + W - px(14);
        // 한자를 누르면 추천 읽기 (사전 낱말 · 음독 · 훈독)
        static int popRun = -1; static std::vector<FuriCand> cands; static ImVec2 popPos; static std::string popBase;
        bool openPop = false;
        for (size_t k = 0; k < runs.size(); ++k) {
            const std::string base = tx.substr(runs[k].first, runs[k].second);
            float bw;
            { FontScope f(FJ ? FJ : FB, 15.0f); bw = ImGui::CalcTextSize(base.c_str()).x; }
            const float chipW = bw + px(10) + px(96) + px(14);
            if (cx + chipW > maxX && cx > x + px(12)) { cx = x + px(12); ry += px(40); }
            const ImVec2 c0(ImGui::GetWindowPos().x + cx, ImGui::GetWindowPos().y + ry - ImGui::GetScrollY());
            dl->AddRectFilled(c0, ImVec2(c0.x + chipW, c0.y + px(32)), C_CARD2, px(8));
            ImGui::PushID((int)k + 2000);
            at(cx, ry);
            ImGui::InvisibleButton("##kj", ImVec2(px(8) + bw + px(3), px(32)));
            const bool kjHover = ImGui::IsItemHovered();
            if (kjHover) {
                dl->AddRectFilled(c0, ImVec2(c0.x + px(8) + bw + px(3), c0.y + px(32)), alpha(C_WHITE, 0.10f), px(8));
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                ImGui::SetTooltip(T("눌러서 추천 읽기 고르기"));
            }
            if (ImGui::IsItemClicked() || testFuriPick == (int)k) {
                testFuriPick = -1;
                popRun = (int)k; popBase = base; openPop = true;
                popPos = ImVec2(c0.x, c0.y + px(36));
                const std::string after = tx.substr(runs[k].first + runs[k].second);
                cands = furiCandidates(base, after, hasAuto ? kanaIn(autoF, runs[k]) : std::string(),
                                       [](const std::string& t, std::vector<JpToken>& o) { return mecabEntriesAt(t, o); });
            }
            ImGui::PopID();
            { FontScope f(FJ ? FJ : FB, 15.0f); dl->AddText(ImVec2(c0.x + px(8), c0.y + (px(32) - ImGui::GetFontSize()) / 2), kjHover ? C_WHITE : C_TEXT, base.c_str()); }
            dl->AddLine(ImVec2(c0.x + px(8), c0.y + px(27)), ImVec2(c0.x + px(8) + bw, c0.y + px(27)), alpha(C_DIM, 0.6f), px(1));   // 누를 수 있다는 밑줄
            ImGui::PushID((int)k + 1000);
            {
                FontScope f(FJ ? FJ : F, 13.5f);
                at(cx + px(8) + bw + px(6), ry + px(3));
                ImGui::SetNextItemWidth(px(96));
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(8), std::max(0.0f, (px(26) - ImGui::GetFontSize()) * 0.5f)));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, px(6));
                ImGui::PushStyleColor(ImGuiCol_FrameBg, ImGui::ColorConvertU32ToFloat4(overridden ? C_SELROW : C_CARD));
                const std::string hint = hasAuto ? kanaIn(autoF, runs[k]) : std::string(T("저장하면 자동"));
                if (InputStr("##fu", vals[k], hint.c_str())) changed = true;
                ImGui::PopStyleColor();
                ImGui::PopStyleVar(2);
            }
            ImGui::PopID();
            cx += chipW + px(8);
        }
        if (openPop) ImGui::OpenPopup("##furicand");
        ImGui::SetNextWindowPos(popPos, ImGuiCond_Appearing);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(10), px(10)));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(10));
        ImGui::PushStyleColor(ImGuiCol_PopupBg, ImGui::ColorConvertU32ToFloat4(C_POPUP));
        if (ImGui::BeginPopup("##furicand")) {
            if (popRun < 0 || popRun >= (int)runs.size() || tx.substr(runs[popRun].first, runs[popRun].second) != popBase) ImGui::CloseCurrentPopup();
            else {
                { FontScope f(FJ ? FJ : FB, 18.0f); TextCol(C_WHITE, "%s", popBase.c_str()); }
                ImGui::SameLine(0, px(10));
                { FontScope f(F, 12.0f); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(4)); TextCol(C_DIM, T("추천 읽기 · 누르면 바로 넣어요")); }
                ImGui::Dummy(ImVec2(0, px(2)));
                const float rowW = px(330), rowH = px(30);
                ImDrawList* pdl = ImGui::GetWindowDrawList();
                if (cands.empty()) { FontScope f(F, 12.5f); TextCol(C_FAINT, T("추천할 읽기를 찾지 못했어요. 칸에 직접 입력하세요.")); }
                for (size_t ci = 0; ci < cands.size(); ++ci) {
                    const auto& c = cands[ci];
                    ImGui::PushID((int)ci);
                    const ImVec2 r0 = ImGui::GetCursorScreenPos();
                    const bool cur = trim(vals[popRun]) == c.kana;
                    if (ImGui::InvisibleButton("##c", ImVec2(rowW, rowH))) { vals[popRun] = c.kana; changed = true; ImGui::CloseCurrentPopup(); }
                    const bool hv = ImGui::IsItemHovered();
                    if (hv || cur) pdl->AddRectFilled(r0, ImVec2(r0.x + rowW, r0.y + rowH), hv ? alpha(C_WHITE, 0.10f) : C_SELROW, px(6));
                    float tx0 = r0.x + px(10);
                    { FontScope f(FJ ? FJ : FB, 15.0f); pdl->AddText(ImVec2(tx0, r0.y + (rowH - ImGui::GetFontSize()) / 2), C_WHITE, c.kana.c_str()); tx0 += ImGui::CalcTextSize(c.kana.c_str()).x + px(8); }
                    const std::string ko = "(" + kanaToHangul(c.kana) + ")";
                    { FontScope f(F, 13.5f); pdl->AddText(ImVec2(tx0, r0.y + (rowH - ImGui::GetFontSize()) / 2), C_TEXT, ko.c_str()); }
                    { FontScope f(FJ ? FJ : F, 11.5f); const ImVec2 ns = ImGui::CalcTextSize(c.note.c_str()); pdl->AddText(ImVec2(r0.x + rowW - ns.x - px(10), r0.y + (rowH - ns.y) / 2), C_FAINT, c.note.c_str()); }
                    if (cur) { const ImVec2 cc(r0.x + rowW - px(4), r0.y + rowH / 2); pdl->AddCircleFilled(cc, px(2.5f), C_WHITE); }
                    ImGui::PopID();
                }
                ImGui::Dummy(ImVec2(0, px(2)));
                if (Button(T("후리가나 없음"), false, 0, 28)) { vals[popRun].clear(); changed = true; ImGui::CloseCurrentPopup(); }
                ImGui::SameLine(0, px(6));
                if (Button(T("닫기"), false, 0, 28)) ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
        if (changed) {
            std::vector<Furi> nf;
            for (size_t k = 0; k < runs.size(); ++k) if (!trim(vals[k]).empty()) nf.push_back({runs[k].first, runs[k].second, trim(vals[k])});
            e.furiAnn = annotate(tx, nf);
            dirty = previewDirty = true;
        }
        if (cx + px(150) > maxX) { cx = x + px(12); ry += px(40); }
        at(cx + px(4), ry);
        ImGui::BeginDisabled(!overridden);
        if (Button(T("자동 후리가나로"), false, 0, 32)) { e.furiAnn.clear(); dirty = previewDirty = true; }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("한자를 누르면 추천 읽기(사전 낱말·음독·훈독)에서 고를 수 있고, 칸에 히라가나로 직접 입력해도 됩니다.\n비워 두면 그 한자엔 후리가나가 없습니다. 고친 후리가나에 맞춰 한글 독음도 자동으로 바뀝니다 (한글 독음을 직접 고친 줄은 제외)."));
        yEnd = ry + px(32) + px(10);
    }
    // 패널 배경 (뒤에 깔기)
    const ImVec2 bg1(p0.x + W, p0.y + (yEnd - y0));
    dl->AddRect(p0, bg1, IM_COL32(70, 90, 150, 120), px(12), 0, px(1));
    at(padX, yEnd + px(8));
    ImGui::Dummy(ImVec2(0, 0));
}

}  // namespace lyed


// ---------------------------------------------------------------- 가사 내보내기 창
namespace lyexp {
static bool open = false, fromEditor = false, withReading = true;
static int fmt = 0;
static std::shared_ptr<const Lyrics> src;
static double shift = 0;
static void begin(std::shared_ptr<const Lyrics> L, double sh, bool editor) {
    if (!L || L->lines.empty()) { g.notify(T("내보낼 가사가 없어요")); return; }
    src = L; shift = sh; fromEditor = editor; open = true;
}
static std::string fileBase() {
    std::string t = src && !src->trackName.empty() ? src->trackName : cleanTitle(g.song.title, true);
    if (src && !src->artistName.empty()) t = src->artistName + " - " + t;
    if (t.empty()) t = T("가사");
    return t;
}
}  // namespace lyexp

static void LyricsExportPopup() {
    using namespace lyexp;
    if (!open) return;
    if (!ImGui::IsPopupOpen(T("가사 내보내기"))) ImGui::OpenPopup(T("가사 내보내기"));
    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(ImVec2(std::min(ds.x * 0.9f, px(600)), 0), ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImVec2(ds.x / 2, ds.y / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(22), px(18)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(14));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImGui::ColorConvertU32ToFloat4(C_POPUP));
    if (ImGui::BeginPopupModal(T("가사 내보내기"), nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize)) {
        bool close = false;
        {
            FontScope f0(F, 14.0f);
            { FontScope f(FB, 19.0f); TextCol(C_WHITE, T("가사 내보내기")); }
            {
                FontScope f(F, 12.5f);
                if (std::fabs(shift) > 0.001) TextCol(C_DIM, T("%s · 싱크 값 %+.1f초도 시각에 반영합니다"), fileBase().c_str(), shift);
                else TextCol(C_DIM, "%s", fileBase().c_str());
            }
            ImGui::Dummy(ImVec2(0, px(6)));
            const char* names[] = {T("확장 LRC (KaraEnv)"), T("일반 LRC"), T("SRT 자막"), T("ASS 노래방 자막"), T("텍스트")};
            const char* descs[] = {
                T("글자 싱크·줄 끝·한글 독음·후리가나까지 그대로. 다시 가져오면 똑같이 복원돼요."),
                T("줄 시작 시각만. 다른 음악 플레이어·가사 앱과 잘 맞아요."),
                T("영상 편집 프로그램·동영상 플레이어용 자막 (줄 단위)."),
                T("부르는 글자마다 색이 칠해지는 자막(\\kf). 영상에 노래방 가사를 입힐 때."),
                T("가사 글자만."),
            };
            const float w = ImGui::GetContentRegionAvail().x;
            ImDrawList* dl = ImGui::GetWindowDrawList();
            for (int k = 0; k < kara::EXP_COUNT; ++k) {
                ImGui::PushID(k);
                const ImVec2 a = ImGui::GetCursorScreenPos(); const float h = px(54);
                if (ImGui::InvisibleButton("##f", ImVec2(w, h))) fmt = k;
                const bool hov = ImGui::IsItemHovered(), on = fmt == k;
                dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), on ? C_SELROW : (hov ? C_CARDHOV : C_CARD2), px(10));
                if (on) dl->AddRect(a, ImVec2(a.x + w, a.y + h), C_SELLINE, px(10), 0, px(1.5f));
                const ImVec2 c(a.x + px(20), a.y + h / 2);
                dl->AddCircle(c, px(7), on ? C_WHITE : C_FAINT, 24, px(1.6f));
                if (on) dl->AddCircleFilled(c, px(3.5f), C_WHITE, 16);
                { FontScope f(FB, 14.0f); dl->AddText(ImVec2(a.x + px(38), a.y + px(8)), C_TEXT, names[k]);
                  const float nw = ImGui::CalcTextSize(names[k]).x;
                  FontScope f2(F, 11.5f); char e[256]; snprintf(e, sizeof e, ".%s", kara::exportExt(k)); dl->AddText(ImVec2(a.x + px(46) + nw, a.y + px(11)), C_FAINT, e); }
                { FontScope f(F, 12.0f); dl->AddText(ImVec2(a.x + px(38), a.y + px(30)), C_DIM, descs[k]); }
                ImGui::PopID();
                ImGui::Dummy(ImVec2(0, px(2)));
            }
            bool hasReading = false; for (auto& l : src->lines) if (!kara::exportReading(l).empty()) { hasReading = true; break; }
            const bool readingOk = hasReading && (fmt == kara::EXP_SRT || fmt == kara::EXP_ASS || fmt == kara::EXP_TXT);
            ImGui::Dummy(ImVec2(0, px(4)));
            ImGui::BeginDisabled(!readingOk);
            Toggle("expread", &withReading);
            ImGui::SameLine(0, px(10)); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(1));
            TextCol(readingOk ? C_TEXT : C_FAINT, T("한글 독음도 넣기 (가사 아래 줄)"));
            ImGui::EndDisabled();
            ImGui::Dummy(ImVec2(0, px(8)));
            const float bw = px(90 + 8 + 120);
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + w - bw);
            if (Button(T("취소"), false, 90, 36)) close = true;
            ImGui::SameLine(0, px(8));
            if (Button(T("내보내기…"), true, 120, 36)) {
                const std::string body = kara::exportLyrics(*src, fmt, shift, withReading && readingOk);
                std::string saved;
                const bool bom = fmt == kara::EXP_SRT || fmt == kara::EXP_ASS;
                if (act::saveTextFile(fileBase(), kara::exportExt(fmt), names[fmt], body, bom, saved)) {
                    std::string fn = saved; const size_t sl = fn.find_last_of("\\/"); if (sl != std::string::npos) fn = fn.substr(sl + 1);
                    g.notify(T("가사를 내보냈어요: ") + fn, 4);
                    close = true;
                }
            }
            if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) close = true;
        }
        if (close) { open = false; src.reset(); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}

static void LyricsEditorPopup() {
    using namespace lyed;
    if (!open) return;
    if (!ImGui::IsPopupOpen(T("가사 편집"))) ImGui::OpenPopup(T("가사 편집"));
    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(ImVec2(ds.x * 0.9f, ds.y * 0.88f), ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImVec2(ds.x / 2, ds.y / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(20), px(16)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(14));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImGui::ColorConvertU32ToFloat4(C_POPUP));
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, gLightNow ? ImVec4(0.1f, 0.1f, 0.15f, 0.35f) : ImVec4(0, 0, 0, 0.6f));
    if (ImGui::BeginPopupModal(T("가사 편집"), nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
        ImGuiIO& io = ImGui::GetIO();
        bool close = false;
        {
        FontScope f0(F, 14.0f);
        // ---------- 머리 (한 줄: 제목 … 탭 · 취소 · 저장)
        const float right = ImGui::GetWindowContentRegionMax().x;
        const float y0 = ImGui::GetCursorPosY();
        { FontScope f(FB, 20.0f); TextCol(C_WHITE, T("가사 편집")); }
        ImGui::SameLine(0, px(12)); ImGui::SetCursorPosY(y0 + px(7));
        { FontScope f(F, 13.0f); TextCol(C_DIM, "%s%s%s", title.c_str(), artist.empty() ? "" : " · ", artist.c_str()); }
        {   // 가져오기 · 내보내기
            ImGui::SetCursorPos(ImVec2(right - px(250 + 8 + 76 + 8 + 76 + 16 + 40 + 6 + 40 + 16 + 84 + 6 + 84), y0));
            if (Button(T("가져오기"), false, 84, 32)) {
                std::string content, ext, type;
                if (act::pickLyricsFile(content, ext)) {
                    std::string txt = kara::lyricsFileToText(content, ext, type);
                    if (type == "vtt") txt = lyricsToLRC(parseVTT(txt, g.song.lenSec));
                    fromText(txt);
                    tab = 0;
                    g.notify(lines.empty() ? T("가사를 읽지 못했어요") : T("가사 파일을 가져왔어요 · 저장하면 적용됩니다"));
                }
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("싱크를 맞춘 가사 파일(lrc·srt·ass·vtt·txt)을 편집기로 불러옵니다"));
            ImGui::SameLine(0, px(6));
            if (Button(T("내보내기"), false, 84, 32)) {
                if (tab == 1) fromText(lrcText);
                rebuildPreview();
                lyexp::begin(preview, 0.0, true);
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("지금 편집한 가사를 파일로 저장합니다 (LRC·SRT·ASS 노래방 자막·텍스트)"));
        }
        if (tab == 0) {
            ImGui::SetCursorPos(ImVec2(right - px(250 + 8 + 76 + 8 + 76 + 16 + 40 + 6 + 40), y0));
            ImGui::BeginDisabled(undoStack.empty());
            if (IconButton("undo", IC_UNDO, 32, false, T("되돌리기 (Ctrl+Z)"))) undo();
            ImGui::EndDisabled();
            ImGui::SameLine(0, px(6));
            ImGui::BeginDisabled(redoStack.empty());
            if (IconButton("redo", IC_REDO, 32, false, T("다시 실행 (Ctrl+Shift+Z / Ctrl+Y)"))) redo();
            ImGui::EndDisabled();
        }
        ImGui::SetCursorPos(ImVec2(right - px(250 + 8 + 76 + 8 + 76), y0));
        {
            const char* tabs[] = {T("줄 편집"), T("LRC 텍스트")};
            const int r = Segmented("lytab", tab, tabs, 2, 250, 32);
            if (r >= 0 && r != tab) { tab = r; if (tab == 1) lrcText = buildLRC(); }
        }
        ImGui::SetCursorPos(ImVec2(right - px(76 + 8 + 76), y0));
        if (Button(T("취소"), false, 76, 32)) close = true;
        ImGui::SetCursorPos(ImVec2(right - px(76), y0));
        if (Button(T("저장"), true, 76, 32)) {
            if (tab == 1) fromText(lrcText);
            act::lyricsApplyEdit(buildLRC());
            g.notify(T("가사를 저장했어요"));
            close = true;
        }
        ImGui::SetCursorPos(ImVec2(ImGui::GetStyle().WindowPadding.x, y0 + px(42)));
        ImGui::Dummy(ImVec2(0, px(2)));
        // ---------- 미리보기 (편집한 내용 그대로, 지금 재생 위치)
        if (previewDirty) rebuildPreview();
        {
            const float ph = px(118), pw = ImGui::GetContentRegionAvail().x;
            const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + pw, a.y + ph);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilledMultiColor(a, b, IM_COL32(12, 20, 52, 255), IM_COL32(12, 20, 52, 255), IM_COL32(2, 4, 14, 255), IM_COL32(2, 4, 14, 255));
            ImGui::Dummy(ImVec2(pw, ph));
            dl->PushClipRect(a, b, true);
            const double t = g.song.posSec;
            const LyPalette pal = stylePalette(0);
            if (preview && !preview->lines.empty()) {
                int k = -1; for (int i = 0; i < (int)preview->lines.size(); ++i) if (preview->lines[i].t <= t && !preview->lines[i].text.empty()) k = i;
                int n = k + 1; while (n < (int)preview->lines.size() && preview->lines[n].text.empty()) ++n;
                const float sz = px(30);
                if (k >= 0) DrawKaraokeLine(dl, preview->lines[k], t, a.x + px(24), a.y + px(8), 0.0f, sz, pw * 0.9f, pal, t > preview->lines[k].wipeEnd + 0.05, 1.0f);
                if (n < (int)preview->lines.size()) {
                    LineLayout lo = DrawKaraokeLine(dl, preview->lines[n], 0, 0, 0, 0, sz * 0.7f, pw * 0.9f, pal, false, 1, true);
                    DrawKaraokeLine(dl, preview->lines[n], t, b.x - px(24), b.y - lo.height - px(6), 1.0f, sz * 0.7f, pw * 0.9f, pal, false, 0.85f);
                }
            } else {
                FontScope f(F, 14.0f);
                const char* m = T("가사가 없어요 · 'LRC 텍스트'에 가사를 붙여 넣은 뒤 탭 싱크로 맞춰 보세요");
                const ImVec2 ts = ImGui::CalcTextSize(m);
                dl->AddText(ImVec2((a.x + b.x - ts.x) / 2, (a.y + b.y - ts.y) / 2), C_DIM, m);
            }
            { FontScope f(F, 11.5f); char tb[256]; snprintf(tb, sizeof tb, T("미리보기 · %s"), lrcTime(t).c_str()); dl->AddText(ImVec2(b.x - px(130), a.y + px(6)), IM_COL32(255, 255, 255, 120), tb); }
            dl->PopClipRect();
        }
        ImGui::Dummy(ImVec2(0, px(2)));
        // ---------- 재생·싱크 도구 (모든 칸을 같은 줄 높이에)
        auto at = [](float x, float y) { ImGui::SetCursorPos(ImVec2(x, y)); };
        auto textAt = [](float x, float y, float h, ImU32 c, const char* t) {
            const ImVec2 ts = ImGui::CalcTextSize(t);
            ImGui::SetCursorPos(ImVec2(x, y + (h - ts.y) / 2)); TextCol(c, "%s", t);
            return ts.x;
        };
        const float padX = ImGui::GetStyle().WindowPadding.x;
        float x = padX, ry = ImGui::GetCursorPosY();
        const float rh = px(34);
        auto next = [&]() { x = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x; };
        at(x, ry); if (IconButton("edplay", g.song.playing ? IC_PAUSE : IC_PLAY, 34, true, T("재생 / 일시정지"))) act::togglePlay(); next();
        at(x + px(6), ry); if (Button(T("-2초"), false, 52, 34)) act::seek(g.song.posSec - 2); next();
        at(x + px(4), ry); if (Button(T("+2초"), false, 52, 34)) act::seek(g.song.posSec + 2); next();
        { FontScope f(FB, 15.0f); x += px(12) + textAt(x + px(12), ry, rh, C_WHITE, lrcTime(g.song.posSec).c_str()); }
        at(x + px(24), ry + (rh - px(22)) / 2); Toggle("tapsync", &tap); next();
        x += px(8) + textAt(x + px(8), ry, rh, tap ? C_WHITE : C_DIM, T("탭 싱크 녹음"));
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("노래를 틀어 두고, 선택한 줄이 시작되는 순간 Space(또는 Enter)를 누르세요.\n그 줄의 시각이 정해지고 다음 줄로 넘어갑니다."));
        x += px(24) + textAt(x + px(24), ry, rh, C_DIM, T("전체 줄"));
        at(x + px(8), ry); if (Button("-0.5##all", false, 52, 34)) shiftFrom(0, -0.5); next();
        at(x + px(4), ry); if (Button("-0.1##all", false, 52, 34)) shiftFrom(0, -0.1); next();
        at(x + px(4), ry); if (Button("+0.1##all", false, 52, 34)) shiftFrom(0, 0.1); next();
        at(x + px(4), ry); if (Button("+0.5##all", false, 52, 34)) shiftFrom(0, 0.5);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("모든 줄을 한꺼번에 미루거나(+) 당깁니다(-)"));
        next();
        {   // 모든 행 단어/글자로 나누기 — 자리가 모자라면 오른쪽 끝에 맞춰 줄임
            const char* l1 = T("모든 행 단어로 나누기"); const char* l2 = T("모든 행 글자로 나누기");
            FontScope f(F, 13.0f);
            const float need = px(16) + ImGui::CalcTextSize(l1).x + ImGui::CalcTextSize(l2).x + px(28) * 2 + px(4);
            const bool shortL = x + need > ImGui::GetWindowContentRegionMax().x;
            at(x + px(16), ry); if (Button(shortL ? T("모두 단어로##allw") : l1, false, 0, 34)) makeUnitsAll(false);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("모든 가사 줄을 띄어쓰기 단위 블록으로 나눠 줄 안 싱크를 만듭니다 (K 싱크·줄 안 탭 싱크 준비)\n줄 안 싱크가 이미 있던 줄도 다시 나눕니다 · Ctrl+Z로 되돌릴 수 있어요"));
            next();
            at(x + px(4), ry); if (Button(shortL ? T("모두 글자로##allc") : l2, false, 0, 34)) makeUnitsAll(true);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("모든 가사 줄을 글자 단위 블록으로 나눕니다\n후리가나가 붙은 한자 덩어리와 영어 단어는 한 블록, 작은 가나·ー·문장부호는 앞 글자에 붙어요\n줄 안 싱크가 이미 있던 줄도 다시 나눕니다 · Ctrl+Z로 되돌릴 수 있어요"));
        }
        at(padX, ry + rh + px(10));
        if (tab == 0) {
            // 선택한 줄 도구
            const bool hasSel = sel >= 0 && sel < (int)lines.size();
            x = padX; ry = ImGui::GetCursorPosY();
            { char lb[256]; snprintf(lb, sizeof lb, T("선택한 줄 %d"), hasSel ? sel + 1 : 0); x += textAt(x, ry, px(32), C_DIM, lb); }
            ImGui::BeginDisabled(!hasSel);
            at(x + px(10), ry); if (Button(T("지금 시각으로"), true, 0, 32)) { if (hasSel) { moveLine(lines[sel], nowForTap()); dirty = previewDirty = true; } } next();
            at(x + px(4), ry); if (Button("-0.1##s", false, 50, 32) && hasSel && lines[sel].t >= 0) { moveLine(lines[sel], lines[sel].t - 0.1); dirty = previewDirty = true; } next();
            at(x + px(4), ry); if (Button("+0.1##s", false, 50, 32) && hasSel && lines[sel].t >= 0) { moveLine(lines[sel], lines[sel].t + 0.1); dirty = previewDirty = true; } next();
            at(x + px(10), ry); if (Button(T("이후 모두 -0.5"), false, 0, 32)) shiftFrom(sel, -0.5); next();
            at(x + px(4), ry); if (Button(T("이후 모두 +0.5"), false, 0, 32)) shiftFrom(sel, 0.5);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("이 줄과 그 뒤 줄을 모두 옮깁니다 (중간부터 어긋날 때)"));
            next();
            at(x + px(10), ry); if (Button(T("여기서 재생"), false, 0, 32) && hasSel && lines[sel].t >= 0) act::seek(std::max(0.0, lines[sel].t - 2.0)); next();
            at(x + px(10), ry); if (Button(T("위에 줄 추가"), false, 0, 32) && hasSel) { Line e; e.t = lines[sel].t >= 0 ? std::max(0.0, lines[sel].t - 1.0) : -1; lines.insert(lines.begin() + sel, e); dirty = previewDirty = true; } next();
            at(x + px(4), ry); if (Button(T("아래에 줄 추가"), false, 0, 32) && hasSel) { Line e; e.t = lines[sel].t >= 0 ? lines[sel].t + 1.0 : -1; lines.insert(lines.begin() + sel + 1, e); ++sel; dirty = previewDirty = true; } next();
            at(x + px(4), ry); if (Button(T("줄 삭제"), false, 0, 32) && hasSel) { lines.erase(lines.begin() + sel); sel = std::min(sel, (int)lines.size() - 1); utap = -1; dirty = previewDirty = true; } next();
            at(x + px(10), ry); if (Button(showDetail ? T("줄 상세 닫기") : T("줄 상세"), showDetail, 0, 32)) showDetail = !showDetail; next();
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("선택한 줄의 시작·끝 시각, 줄 안 단어/글자 싱크, 후리가나를 고칩니다"));
            ImGui::EndDisabled();
            if (lines.empty()) { at(x + px(10), ry); if (Button(T("줄 추가"), true, 0, 32)) { Line e; e.t = g.song.posSec; lines.push_back(e); sel = 0; dirty = previewDirty = true; } }
            at(padX, ry + px(32) + px(10));
            if (showDetail && sel >= 0 && sel < (int)lines.size()) detailPanel(sel);
            // ---------- 줄 목록
            const float footH = px(24);
            ImGui::BeginChild("lylist", ImVec2(0, ImGui::GetContentRegionAvail().y - footH), ImGuiChildFlags_None);
            int playing = -1; for (int i = 0; i < (int)lines.size(); ++i) if (lines[i].t >= 0 && lines[i].t <= g.song.posSec) playing = i;
            const float rowH = px(46), boxH = px(34), avail = ImGui::GetContentRegionAvail().x - px(4);
            const bool showReading = japanese || std::any_of(lines.begin(), lines.end(), [](const Line& e) { return !e.reading.empty(); });
            const float numW = px(34), timeW = px(104), playW = px(34), gap = px(10);
            const float flex = avail - numW - timeW - playW - gap * (showReading ? 4 : 3) - px(8);
            const float textW = showReading ? std::floor(flex * 0.56f) : flex, readW = showReading ? flex - textW : 0;
            ImDrawList* dl = ImGui::GetWindowDrawList();
            // 머리글
            {
                FontScope fh(F, 11.5f);
                const ImVec2 h0 = ImGui::GetCursorScreenPos();
                float hx = h0.x + numW + gap;
                dl->AddText(ImVec2(hx + px(10), h0.y), C_FAINT, T("시작 시각")); hx += timeW + gap;
                dl->AddText(ImVec2(hx + px(12), h0.y), C_FAINT, T("가사")); hx += textW + gap;
                if (showReading) dl->AddText(ImVec2(hx + px(12), h0.y), C_FAINT, T("한글 독음 (비우면 자동 · 어절마다 띄어쓰기)"));
                ImGui::Dummy(ImVec2(avail, px(18)));
            }
            // 칸 하나: 같은 높이·둥근 모서리, 글자 크기에 맞춰 세로 가운데
            auto box = [&](float x, float y, float w, float fontPx) {
                ImGui::SetCursorScreenPos(ImVec2(x, y));
                ImGui::SetNextItemWidth(w);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(12), std::max(0.0f, (boxH - fontPx) * 0.5f)));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, px(8));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
            };
            auto endBox = [] { ImGui::PopStyleVar(3); };
            for (int i = 0; i < (int)lines.size(); ++i) {
                Line& e = lines[i];
                ImGui::PushID(i);
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const float by = a.y + (rowH - boxH) / 2;
                const bool isSel = i == sel;
                if (isSel) {
                    dl->AddRectFilled(a, ImVec2(a.x + avail, a.y + rowH), C_SELROW, px(10));
                    dl->AddRect(a, ImVec2(a.x + avail, a.y + rowH), C_SELLINE, px(10), 0, px(1));
                }
                if (i == playing) dl->AddRectFilled(ImVec2(a.x + px(4), a.y + px(12)), ImVec2(a.x + px(7), a.y + rowH - px(12)), IM_COL32(90, 200, 255, 255), px(2));
                if (isSel && sel != lastSel && (tap || lastSel < 0)) ImGui::SetScrollHereY(0.4f);
                // 번호 (누르면 선택)
                ImGui::SetNextItemAllowOverlap();
                if (ImGui::InvisibleButton("##sel", ImVec2(avail, rowH))) sel = i;
                { FontScope f(FB, 12.5f); char nb[8]; snprintf(nb, sizeof nb, "%d", i + 1); const ImVec2 ts = ImGui::CalcTextSize(nb);
                  dl->AddText(ImVec2(a.x + px(8) + (numW - ts.x) / 2, a.y + (rowH - ts.y) / 2), isSel ? C_WHITE : C_FAINT, nb); }
                float x = a.x + px(8) + numW + gap;
                // 시각
                {
                    FontScope f(FB, 14.0f);
                    char tb[256]; snprintf(tb, sizeof tb, "%s", e.t < 0 ? "" : lrcTime(e.t).c_str());
                    box(x, by, timeW, ImGui::GetFontSize());
                    ImGui::InputTextWithHint("##t", "--:--.--", tb, sizeof tb, ImGuiInputTextFlags_CharsNoBlank);
                    endBox();
                    if (ImGui::IsItemActive()) sel = i;
                    if (ImGui::IsItemDeactivatedAfterEdit()) {
                        double v; const std::string st = trim(tb);
                        if (st.empty()) { e.t = -1; e.units.clear(); e.end = -1; }
                        else if (parseTimeTag(st, v)) moveLine(e, v);
                        else if (std::isdigit((unsigned char)st[0])) moveLine(e, std::atof(st.c_str()));
                        dirty = previewDirty = true;
                    }
                    x += timeW + gap;
                }
                // 가사
                {
                    FontScope f(lyFont(e.text, false), 15.0f);
                    box(x, by, textW, ImGui::GetFontSize());
                    if (InputStr("##x", e.text, T("가사"))) dirty = previewDirty = true;
                    endBox();
                    if (ImGui::IsItemActive()) sel = i;
                    x += textW + gap;
                }
                // 한글 독음
                if (showReading) {
                    FontScope f(F, 14.0f);
                    const std::string hint = e.autoReading.empty() ? std::string(T("독음")) : e.autoReading;
                    box(x, by, readW, ImGui::GetFontSize());
                    if (InputStr("##r", e.reading, hint.c_str())) dirty = previewDirty = true;
                    endBox();
                    if (ImGui::IsItemActive()) sel = i;
                    if (ImGui::IsItemHovered() && e.reading.empty() && !e.autoReading.empty()) ImGui::SetTooltip(T("자동 독음: %s\n고치려면 직접 입력하세요 (어절마다 띄어 쓰기)"), e.autoReading.c_str());
                    x += readW + gap;
                }
                ImGui::SetCursorScreenPos(ImVec2(x, a.y + (rowH - px(32)) / 2));
                if (IconButton("pl", IC_PLAY, 32, false, tapSnaps.count(i) ? T("탭하기 전으로 되돌리고 이 줄부터 다시 듣기") : T("이 줄부터 듣기")) && e.t >= 0) {
                    sel = i;
                    const bool rev = revertTapped(i);
                    if (rev) g.notify(T("탭하기 전으로 되돌리고 줄 앞부터 다시 들어요"));
                    act::seek(std::max(0.0, lines[i].t - (rev ? 2.0 : 1.5))); if (!g.song.playing) act::togglePlay();
                }
                ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + rowH + px(4)));
                ImGui::Dummy(ImVec2(0, 0));
                ImGui::PopID();
            }
            lastSel = sel;
            ImGui::EndChild();
            FontScope ff(F, 12.0f);
            TextCol(C_FAINT, tap ? T("탭 싱크 녹음 중 · Space/Enter: 선택한 줄을 지금 시각으로 정하고 다음 줄로 · ↑↓ 줄 선택 · ← → 2초 이동")
                                 : T("Space 재생/일시정지 · K 소리(음절)마다 눌러 글자 싱크 · ↑↓ 줄 선택 · ← → 2초 이동 · Ctrl+Z 되돌리기"));
        } else {
            ImGui::Dummy(ImVec2(0, px(2)));
            { FontScope ff(F, 12.5f); TextCol(C_DIM, T("[분:초.백분의일초]가사 형식(LRC). 독음은 그 줄 아래 [kr:독음]. 시각 없이 가사만 붙여 넣으면 줄 편집에서 탭 싱크로 맞출 수 있어요.")); }
            const float bh = px(40);
            { FontScope fj(FJ ? FJ : F, 14.0f); InputStrMulti("##lrc", lrcText, ImVec2(-1, ImGui::GetContentRegionAvail().y - bh)); }
            if (Button(T("이 내용으로 바꾸기"), true, 0, 34)) { fromText(lrcText); tab = 0; }
        }
        // 키보드 (글자 입력 중이 아닐 때)
        if (!io.WantTextInput && tab == 0 && !lyexp::open) {
            if (ImGui::IsKeyPressed(ImGuiKey_K, false) && !io.KeyCtrl) kTap();
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_M, false) && uSelLine == sel && sel >= 0 && sel < (int)lines.size() && uSelA >= 0 && uSelB > uSelA) {
                mergeUnits(sel, uSelA, uSelB); uSelB = uSelA; if (kLine == sel) kLine = -1;
            }
            if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) { if (utap >= 0) tapUnit(); else if (tap) tapNow(); else act::togglePlay(); }
            if ((ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) && ImGui::GetFrameCount() > pronEnterFrame + 1) { if (utap >= 0) tapUnit(); else tapNow(); }
            if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) { sel = std::max(0, sel - 1); lastSel = -2; utap = -1; }
            if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) { sel = std::min((int)lines.size() - 1, sel + 1); lastSel = -2; utap = -1; }
            if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) act::seek(g.song.posSec - 2);
            if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) act::seek(g.song.posSec + 2);
        }
        // 되돌리기 / 다시 실행 (줄 편집). 입력 칸에서 고친 게 있으면 그 칸의 되돌리기가 먼저, 없으면 편집기 전체
        if (tab == 0 && io.KeyCtrl) {
            const bool zz = ImGui::IsKeyPressed(ImGuiKey_Z, true), yy = ImGui::IsKeyPressed(ImGuiKey_Y, true);
            const bool wantUndo = zz && !io.KeyShift, wantRedo = (zz && io.KeyShift) || yy;
            if (wantUndo || wantRedo) {
                const bool fieldHasEdits = io.WantTextInput && !(lines == committed);
                if (!fieldHasEdits) {
                    if (io.WantTextInput) ImGui::ClearActiveID();   // 입력 칸을 닫아야 되돌린 내용이 보임
                    if (wantUndo) undo(); else redo();
                }
            }
        }
        if (tab == 0) histTrack();
        // 구간 반복: 선택한 줄 끝을 지나면 줄 시작 1초 전으로
        if (loopLine && tab == 0 && sel >= 0 && sel < (int)lines.size() && lines[sel].t >= 0 && g.song.playing && g.song.posSec > endOf(sel) + 0.5)
            act::seek(std::max(0.0, lines[sel].t - 1.0));
        { static size_t nLines = 0; if (!g.song.playing || lines.size() != nLines) tapSnaps.clear(); nLines = lines.size(); }   // 멈추면 탭 세션 끝
        { static int prevSel = -1; if (sel != prevSel) { if (utap >= 0 && prevSel >= 0) utap = -1; if (kLine >= 0 && kLine != sel) kLine = -1; prevSel = sel; } }
        if (!io.WantTextInput && !lyexp::open && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { if (utap >= 0 || kLine >= 0) { utap = -1; kLine = -1; } else close = true; }
        }
        if (lyexp::open && lyexp::fromEditor) LyricsExportPopup();   // 편집기 위에 겹쳐 열기
        if (close) { open = false; tap = false; utap = -1; kLine = -1; loopLine = false; tapSnaps.clear(); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    } else if (!wantOpen) open = false;
    wantOpen = false;
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
}
