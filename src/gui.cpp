// gui.cpp — KaraEnv 모노크롬 GUI (Dear ImGui)
//  플랫폼 독립: ImGui + app.h 만 사용. 아이콘/노브/토글은 전부 직접 그림(폰트 무관).
#include "gui.h"

#include <algorithm>
#include <array>
#include <ctime>
#include <random>
#include <cmath>
#include <complex>
#include <cstdarg>
#include <cstdio>
#include <map>
#include <sstream>
#include <string>

#include "app.h"
#include "japanese.h"
#include "furi_suggest.h"
#include "version.h"
#include "i18n.h"
#include "script_detect.h"
#include "jp_mecab.h"
#include "lyrics_export.h"
#include "katakana.h"
#include "techniques.h"
#include "imgui.h"
#include "qrcodegen/qrcodegen.hpp"
#include "imgui_internal.h"
#include <cfloat>

using namespace kara;

namespace ui {
// ------------------------------------------------------------------ 팔레트 (모노크롬)
// 색 (테마에 따라 바뀜: 나이트 / 라이트). C_WHITE = 강조색(나이트에선 흰색, 라이트에선 거의 검정), C_BLACK = 강조색 위 글자
ImU32 C_BG = IM_COL32(10, 10, 11, 255);
ImU32 C_SIDE = IM_COL32(15, 15, 17, 255);
ImU32 C_CARD = IM_COL32(21, 21, 23, 255);
ImU32 C_CARD2 = IM_COL32(30, 30, 33, 255);
ImU32 C_LINE = IM_COL32(40, 40, 44, 255);
ImU32 C_FAINT = IM_COL32(70, 70, 76, 255);
ImU32 C_DIM = IM_COL32(142, 142, 148, 255);
ImU32 C_TEXT = IM_COL32(236, 236, 238, 255);
ImU32 C_WHITE = IM_COL32(255, 255, 255, 255);
ImU32 C_BLACK = IM_COL32(10, 10, 11, 255);
ImU32 C_HOVSTRONG = IM_COL32(225, 225, 228, 255);   // 강조 버튼에 마우스
ImU32 C_CARDHOV = IM_COL32(27, 27, 30, 255);        // 목록 줄에 마우스
ImU32 C_POPUP = IM_COL32(18, 18, 20, 252);          // 팝업 창 배경
ImU32 C_SCREEN = IM_COL32(14, 14, 16, 255);         // 그래프 화면 배경
ImU32 C_GRID = IM_COL32(255, 255, 255, 255);        // 그래프 눈금 (알파와 함께)
ImU32 C_SELROW = IM_COL32(36, 40, 58, 255);         // 선택한 줄
ImU32 C_SELLINE = IM_COL32(90, 120, 200, 140);
ImU32 C_SELDESC = IM_COL32(60, 60, 64, 255);        // 선택한 카드(강조색) 위 보조 글자
static bool gLightNow = false;

ImFont *F = nullptr, *FB = nullptr, *FJ = nullptr;
static GuiFonts gFonts;   // [보통/굵게][일본어·한국어·간체·번체]
}  // namespace ui
#include "logo_font.inl"
ImFont* guiAddLogoFont() {
    ImFontConfig c; c.FontDataOwnedByAtlas = false;
    snprintf(c.Name, sizeof c.Name, "%s", "Space Grotesk Bold (KaraEnv logo)");
    return ImGui::GetIO().Fonts->AddFontFromMemoryTTF((void*)kLogoFontData, (int)sizeof kLogoFontData, 15.0f, &c);
}
namespace ui {
// 화면 언어에 맞는 글꼴 얼굴: 한국어·영어 → 한국어 글꼴, 일본어 → 일본어, 중국어 → 간체/번체
static int uiFace() {
    switch (g.lang) { case LANG_JA: return kara::FACE_JP; case LANG_ZH_HANS: return kara::FACE_SC; case LANG_ZH_HANT: return kara::FACE_TC; default: return kara::FACE_KR; }
}
static ImFont* faceFont(int face, bool bold) {
    ImFont* f = (face >= 0 && face < 4) ? gFonts.face[bold ? 1 : 0][face] : nullptr;
    return f ? f : gFonts.face[bold ? 1 : 0][kara::FACE_KR];
}
static void pickUiFonts() {
    i18nSetLang(g.lang);
    F = faceFont(uiFace(), false); FB = faceFont(uiFace(), true); FJ = faceFont(kara::FACE_JP, true);
}
// 지금 곡 가사의 글자 체계 (일본어 · 중국어 간체/번체 · 한국어) — 가사가 바뀔 때만 다시 셈
static int songFace() {
    static std::shared_ptr<const kara::Lyrics> seen; static int face = kara::FACE_UI;
    const auto Ld = g.lyrics.data;
    if (Ld != seen) {
        seen = Ld;
        kara::ScriptCount n;
        if (Ld) for (const auto& l : Ld->lines) kara::countScript(l.text, n);
        face = (Ld && Ld->japanese) ? kara::FACE_JP : kara::faceForCount(n, g.lang == LANG_ZH_HANT ? kara::FACE_TC : kara::FACE_SC);
    }
    return face;
}
// 가사·곡 제목용 글꼴: 가나 → 일본어 글꼴, 한자 → 곡(또는 글)의 언어에 맞는 일본어/간체/번체 글꼴, 나머지 → 화면 글꼴
//  같은 한자라도 나라마다 모양이 달라서(骨·直·角 …) 중국어 가사는 중국어 글꼴로 그림
static ImFont* lyFont(const std::string& s, bool bold = true, bool song = true) {
    kara::ScriptCount n; kara::countScript(s, n);
    int f = kara::FACE_UI;
    if (n.kana) f = kara::FACE_JP;
    else if (n.han) {
        const int sf = song ? songFace() : kara::FACE_UI;
        if (sf == kara::FACE_JP || sf == kara::FACE_SC || sf == kara::FACE_TC) f = sf;
        else f = kara::faceForCount(n, kara::FACE_UI);
        if (f == kara::FACE_KR) f = kara::FACE_UI;
    }
    if (f == kara::FACE_UI) return bold ? FB : F;
    return faceFont(f, bold);
}
float S = 1.0f;
inline float px(float v) { return v * S; }
inline ImU32 alpha2(ImU32 c, int a) { return (c & 0x00FFFFFF) | ((ImU32)std::clamp(a, 0, 255) << 24); }   // 색 + 알파값(0~255)
inline ImU32 alpha(ImU32 c, float a) { return (c & 0x00FFFFFF) | ((ImU32)(std::clamp(a, 0.0f, 1.0f) * ((c >> 24) & 0xFF)) << 24); }

// ---------------------------------------------------------------- KaraEnv 로고 (B4 '색 와이프')
//  심볼: 검은 둥근 타일 + 두 줄 가사(옅은 막대) + 부른 만큼 채운 파란 막대 + 그 위를 튀는 공. 256 단위로 그린 것을 sz 크기로
static const ImU32 kLogoAccent = IM_COL32(59, 139, 255, 255);   // #3B8BFF
void DrawLogoMark(ImDrawList* dl, ImVec2 o, float sz, float a = 1.0f, bool tile = true, ImU32 fg = IM_COL32(255, 255, 255, 255)) {
    const float u = sz / 256;
    auto P = [&](float x, float y) { return ImVec2(o.x + x * u, o.y + y * u); };
    if (tile) dl->AddRectFilled(P(0, 0), P(256, 256), alpha(IM_COL32(11, 11, 13, 255), a), 58 * u);
    dl->AddRectFilled(P(48, 106), P(208, 136), alpha(fg, 0.3f * a), 15 * u);
    dl->AddRectFilled(P(88, 160), P(208, 190), alpha(fg, 0.3f * a), 15 * u);
    dl->AddRectFilled(P(48, 106), P(142, 136), alpha(kLogoAccent, a), 15 * u);
    dl->AddCircleFilled(P(131, 78), 12 * u, alpha(kLogoAccent, a), 32);
}
//  워드마크: Space Grotesk Bold, 자간 −3.5%. em = 글자 크기(CSS 의 font-size 와 같은 뜻), cy = 대문자 높이의 가운데
static ImFont* logoFont() { return gFonts.logo ? gFonts.logo : FB; }
float WordmarkWidth(float em) {
    ImFont* f = logoFont(); const float size = em * 1.276f;   // ImGui 글꼴 크기 = 어센트+디센트 (Space Grotesk 1276/1000 em)
    float w = 0; for (const char* c = "KaraEnv"; *c; ++c) w += f->CalcTextSizeA(size, FLT_MAX, 0, c, c + 1).x - 0.035f * em;
    return w + 0.035f * em;
}
void DrawWordmark(ImDrawList* dl, float x, float cy, float em, ImU32 col) {
    ImFont* f = logoFont(); const float size = em * 1.276f;
    const float top = gFonts.logo ? cy - 0.634f * em : cy - size * 0.5f;   // 기준선 = cy + 대문자 높이(0.7em)/2
    for (const char* c = "KaraEnv"; *c; ++c) {
        dl->AddText(f, size, ImVec2(x, top), col, c, c + 1);
        x += f->CalcTextSizeA(size, FLT_MAX, 0, c, c + 1).x - 0.035f * em;
    }
}
//  가로형: 심볼 + 워드마크 (심볼 높이 : 글자 크기 = 56 : 44, 사이 0.29 × 심볼). 너비를 돌려줌
float DrawLogoLockup(ImDrawList* dl, float x, float cy, float markSz, ImU32 col, float a = 1.0f, bool measureOnly = false) {
    const float em = markSz * 44.0f / 56.0f, gap = markSz * 0.29f;
    if (!measureOnly) { DrawLogoMark(dl, ImVec2(x, cy - markSz / 2), markSz, a); DrawWordmark(dl, x + markSz + gap, cy, em, alpha(col, a)); }
    return markSz + gap + WordmarkWidth(em);
}

struct FontScope {
    FontScope(ImFont* f, float size) { ImGui::PushFont(f, size * S); }
    ~FontScope() { ImGui::PopFont(); }
};
void TextCol(ImU32 col, const char* fmt, ...) {
    char buf[2048]; va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    ImGui::PushStyleColor(ImGuiCol_Text, col); ImGui::TextUnformatted(buf); ImGui::PopStyleColor();
}
// SetCursorScreenPos로 되돌린 뒤 경계 검사를 만족시키기 위한 0크기 아이템
void RestoreCursor(ImVec2 save) { ImGui::SetCursorScreenPos(ImVec2(save.x, save.y - ImGui::GetStyle().ItemSpacing.y)); ImGui::Dummy(ImVec2(0, 0)); }
void Label(const char* t) { FontScope f(F, 12.5f); TextCol(C_DIM, "%s", t); }

// ------------------------------------------------------------------ 아이콘 (선/면으로 직접 그림)
enum Icon { IC_MIC, IC_SLIDERS, IC_SPACE, IC_PITCH, IC_REC, IC_GRID, IC_GEAR, IC_PLAY, IC_PAUSE, IC_STOP, IC_NEXT,
            IC_PLUS, IC_MINUS, IC_CLOSE, IC_UP, IC_DOWN, IC_FOLDER, IC_FILE, IC_LINK, IC_DOT, IC_UNDO, IC_REDO, IC_BARPREV, IC_BARNEXT, IC_EDIT, IC_HELP, IC_PREV, IC_PHONE };
void DrawIcon(ImDrawList* dl, Icon ic, ImVec2 c, float r, ImU32 col, float th = 1.6f) {
    th *= S;
    switch (ic) {
        case IC_MIC:
            dl->AddRect(ImVec2(c.x - r * 0.32f, c.y - r * 0.95f), ImVec2(c.x + r * 0.32f, c.y + r * 0.2f), col, r * 0.32f, 0, th);
            dl->PathArcTo(ImVec2(c.x, c.y - r * 0.15f), r * 0.62f, 0.15f, IM_PI - 0.15f); dl->PathStroke(col, 0, th);
            dl->AddLine(ImVec2(c.x, c.y + r * 0.47f), ImVec2(c.x, c.y + r * 0.9f), col, th);
            dl->AddLine(ImVec2(c.x - r * 0.35f, c.y + r * 0.9f), ImVec2(c.x + r * 0.35f, c.y + r * 0.9f), col, th);
            break;
        case IC_SLIDERS:
            for (int i = -1; i <= 1; ++i) {
                const float x = c.x + i * r * 0.62f, k = c.y + (i == 0 ? 0.35f : -0.3f) * r * (i == 1 ? -1.0f : 1.0f);
                dl->AddLine(ImVec2(x, c.y - r * 0.9f), ImVec2(x, c.y + r * 0.9f), col, th);
                dl->AddCircleFilled(ImVec2(x, k), r * 0.22f, col);
            }
            break;
        case IC_SPACE:
            dl->AddCircleFilled(ImVec2(c.x - r * 0.6f, c.y), r * 0.16f, col);
            for (int i = 1; i <= 3; ++i) { dl->PathArcTo(ImVec2(c.x - r * 0.6f, c.y), r * 0.45f * i, -0.9f, 0.9f); dl->PathStroke(col, 0, th); }
            break;
        case IC_PITCH:
            dl->AddCircleFilled(ImVec2(c.x - r * 0.25f, c.y + r * 0.55f), r * 0.3f, col);
            dl->AddLine(ImVec2(c.x + r * 0.03f, c.y + r * 0.55f), ImVec2(c.x + r * 0.03f, c.y - r * 0.85f), col, th);
            dl->AddBezierCubic(ImVec2(c.x + r * 0.03f, c.y - r * 0.85f), ImVec2(c.x + r * 0.5f, c.y - r * 0.6f),
                               ImVec2(c.x + r * 0.7f, c.y - r * 0.35f), ImVec2(c.x + r * 0.55f, c.y - r * 0.05f), col, th);
            break;
        case IC_REC: dl->AddCircle(c, r * 0.85f, col, 0, th); dl->AddCircleFilled(c, r * 0.42f, col); break;
        case IC_GRID:
            for (int i = 0; i < 4; ++i) {
                const float x = c.x + ((i & 1) ? 0.12f : -0.82f) * r, y = c.y + ((i & 2) ? 0.12f : -0.82f) * r;
                dl->AddRect(ImVec2(x, y), ImVec2(x + r * 0.7f, y + r * 0.7f), col, r * 0.15f, 0, th);
            }
            break;
        case IC_GEAR: {
            for (int i = 0; i < 8; ++i) {
                const float a = i * IM_PI / 4;
                dl->AddLine(ImVec2(c.x + std::cos(a) * r * 0.55f, c.y + std::sin(a) * r * 0.55f), ImVec2(c.x + std::cos(a) * r * 0.92f, c.y + std::sin(a) * r * 0.92f), col, th * 1.8f);
            }
            dl->AddCircle(c, r * 0.62f, col, 0, th); dl->AddCircle(c, r * 0.25f, col, 0, th);
            break;
        }
        case IC_PLAY: dl->AddTriangleFilled(ImVec2(c.x - r * 0.4f, c.y - r * 0.6f), ImVec2(c.x - r * 0.4f, c.y + r * 0.6f), ImVec2(c.x + r * 0.6f, c.y), col); break;
        case IC_PAUSE:
            dl->AddRectFilled(ImVec2(c.x - r * 0.48f, c.y - r * 0.55f), ImVec2(c.x - r * 0.14f, c.y + r * 0.55f), col, r * 0.06f);
            dl->AddRectFilled(ImVec2(c.x + r * 0.14f, c.y - r * 0.55f), ImVec2(c.x + r * 0.48f, c.y + r * 0.55f), col, r * 0.06f);
            break;
        case IC_STOP: dl->AddRectFilled(ImVec2(c.x - r * 0.45f, c.y - r * 0.45f), ImVec2(c.x + r * 0.45f, c.y + r * 0.45f), col, r * 0.1f); break;
        case IC_NEXT:
            dl->AddTriangleFilled(ImVec2(c.x - r * 0.55f, c.y - r * 0.55f), ImVec2(c.x - r * 0.55f, c.y + r * 0.55f), ImVec2(c.x + r * 0.3f, c.y), col);
            dl->AddRectFilled(ImVec2(c.x + r * 0.32f, c.y - r * 0.55f), ImVec2(c.x + r * 0.55f, c.y + r * 0.55f), col);
            break;
        case IC_PHONE:   // 휴대폰 (리모컨)
            dl->AddRect(ImVec2(c.x - r * 0.52f, c.y - r * 0.92f), ImVec2(c.x + r * 0.52f, c.y + r * 0.92f), col, r * 0.22f, 0, th);
            dl->AddLine(ImVec2(c.x - r * 0.16f, c.y + r * 0.62f), ImVec2(c.x + r * 0.16f, c.y + r * 0.62f), col, th);
            break;
        case IC_PREV:   // 이전 곡 (다음 곡 아이콘을 좌우로 뒤집은 것)
            dl->AddTriangleFilled(ImVec2(c.x + r * 0.55f, c.y - r * 0.55f), ImVec2(c.x + r * 0.55f, c.y + r * 0.55f), ImVec2(c.x - r * 0.3f, c.y), col);
            dl->AddRectFilled(ImVec2(c.x - r * 0.55f, c.y - r * 0.55f), ImVec2(c.x - r * 0.32f, c.y + r * 0.55f), col);
            break;
        case IC_PLUS: dl->AddLine(ImVec2(c.x - r * 0.55f, c.y), ImVec2(c.x + r * 0.55f, c.y), col, th); dl->AddLine(ImVec2(c.x, c.y - r * 0.55f), ImVec2(c.x, c.y + r * 0.55f), col, th); break;
        case IC_MINUS: dl->AddLine(ImVec2(c.x - r * 0.55f, c.y), ImVec2(c.x + r * 0.55f, c.y), col, th); break;
        case IC_CLOSE:
            dl->AddLine(ImVec2(c.x - r * 0.45f, c.y - r * 0.45f), ImVec2(c.x + r * 0.45f, c.y + r * 0.45f), col, th);
            dl->AddLine(ImVec2(c.x + r * 0.45f, c.y - r * 0.45f), ImVec2(c.x - r * 0.45f, c.y + r * 0.45f), col, th);
            break;
        case IC_UP: dl->AddPolyline(std::array<ImVec2, 3>{ImVec2(c.x - r * 0.5f, c.y + r * 0.25f), ImVec2(c.x, c.y - r * 0.25f), ImVec2(c.x + r * 0.5f, c.y + r * 0.25f)}.data(), 3, col, 0, th); break;
        case IC_DOWN: dl->AddPolyline(std::array<ImVec2, 3>{ImVec2(c.x - r * 0.5f, c.y - r * 0.25f), ImVec2(c.x, c.y + r * 0.25f), ImVec2(c.x + r * 0.5f, c.y - r * 0.25f)}.data(), 3, col, 0, th); break;
        case IC_FOLDER:
            dl->AddRect(ImVec2(c.x - r * 0.8f, c.y - r * 0.45f), ImVec2(c.x + r * 0.8f, c.y + r * 0.65f), col, r * 0.12f, 0, th);
            dl->AddLine(ImVec2(c.x - r * 0.8f, c.y - r * 0.45f), ImVec2(c.x - r * 0.75f, c.y - r * 0.7f), col, th);
            dl->AddLine(ImVec2(c.x - r * 0.75f, c.y - r * 0.7f), ImVec2(c.x - r * 0.15f, c.y - r * 0.7f), col, th);
            break;
        case IC_FILE:
            dl->AddRect(ImVec2(c.x - r * 0.55f, c.y - r * 0.8f), ImVec2(c.x + r * 0.55f, c.y + r * 0.8f), col, r * 0.12f, 0, th);
            dl->AddLine(ImVec2(c.x - r * 0.28f, c.y - r * 0.2f), ImVec2(c.x + r * 0.28f, c.y - r * 0.2f), col, th);
            dl->AddLine(ImVec2(c.x - r * 0.28f, c.y + r * 0.2f), ImVec2(c.x + r * 0.28f, c.y + r * 0.2f), col, th);
            break;
        case IC_LINK:
            dl->AddRect(ImVec2(c.x - r * 0.9f, c.y - r * 0.32f), ImVec2(c.x + r * 0.1f, c.y + r * 0.32f), col, r * 0.32f, 0, th);
            dl->AddRect(ImVec2(c.x - r * 0.1f, c.y - r * 0.32f), ImVec2(c.x + r * 0.9f, c.y + r * 0.32f), col, r * 0.32f, 0, th);
            break;
        case IC_DOT: dl->AddCircleFilled(c, r * 0.45f, col); break;
        case IC_HELP: {   // 동그라미 안 물음표
            dl->AddCircle(c, r, col, 0, th);
            dl->PathArcTo(ImVec2(c.x, c.y - r * 0.22f), r * 0.3f, 3.14159f * 1.05f, 3.14159f * 2.35f, 10);
            dl->PathLineTo(ImVec2(c.x, c.y + r * 0.22f));
            dl->PathStroke(col, 0, th);
            dl->AddCircleFilled(ImVec2(c.x, c.y + r * 0.5f), th * 0.75f, col);
            break;
        }
        case IC_EDIT: {   // 연필 (왼쪽 아래 끝 → 오른쪽 위)
            const ImVec2 d(0.7071f, -0.7071f), n(0.7071f * r * 0.2f, 0.7071f * r * 0.2f);
            const ImVec2 tip(c.x - r * 0.58f, c.y + r * 0.58f), end(c.x + r * 0.5f, c.y - r * 0.5f);
            const ImVec2 tb(tip.x + d.x * r * 0.34f, tip.y + d.y * r * 0.34f);
            ImVec2 pts[5] = {tip, ImVec2(tb.x + n.x, tb.y + n.y), ImVec2(end.x + n.x, end.y + n.y), ImVec2(end.x - n.x, end.y - n.y), ImVec2(tb.x - n.x, tb.y - n.y)};
            dl->AddPolyline(pts, 5, col, ImDrawFlags_Closed, th);
            const ImVec2 eb(end.x - d.x * r * 0.26f, end.y - d.y * r * 0.26f);
            dl->AddLine(ImVec2(eb.x + n.x, eb.y + n.y), ImVec2(eb.x - n.x, eb.y - n.y), col, th);
            dl->AddLine(ImVec2(tb.x + n.x, tb.y + n.y), ImVec2(tb.x - n.x, tb.y - n.y), col, th);
            break;
        }
        case IC_BARPREV: case IC_BARNEXT: {   // 두 겹 삼각형 (한 소절 뒤로 / 앞으로)
            const float s = ic == IC_BARNEXT ? 1.0f : -1.0f;
            for (int k = 0; k < 2; ++k) {
                const float x0 = c.x + s * (-r * 0.62f + k * r * 0.58f);
                dl->AddTriangleFilled(ImVec2(x0, c.y - r * 0.48f), ImVec2(x0, c.y + r * 0.48f), ImVec2(x0 + s * r * 0.6f, c.y), col);
            }
            break;
        }
        case IC_UNDO: case IC_REDO: {   // 둥근 화살표
            const float sgn = ic == IC_UNDO ? 1.0f : -1.0f;
            const ImVec2 o(c.x + sgn * r * 0.1f, c.y + r * 0.1f);
            if (ic == IC_UNDO) dl->PathArcTo(o, r * 0.55f, -IM_PI * 0.5f, IM_PI * 0.55f, 16);
            else dl->PathArcTo(o, r * 0.55f, IM_PI * 1.5f, IM_PI * 0.45f, 16);
            dl->PathStroke(col, 0, th);
            const ImVec2 tip(o.x, o.y - r * 0.55f);
            dl->AddLine(tip, ImVec2(tip.x + sgn * r * 0.32f, tip.y - r * 0.28f), col, th);
            dl->AddLine(tip, ImVec2(tip.x + sgn * r * 0.32f, tip.y + r * 0.28f), col, th);
            break;
        }
    }
}

// ------------------------------------------------------------------ 기본 위젯
bool IconButton(const char* id, Icon ic, float size, bool filled = false, const char* tip = nullptr) {
    ImGui::PushID(id);
    const ImVec2 p = ImGui::GetCursorScreenPos(); const float s = px(size);
    const bool pressed = ImGui::InvisibleButton("##ib", ImVec2(s, s));
    const bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 c(p.x + s / 2, p.y + s / 2);
    const float al = ImGui::GetStyle().Alpha;   // 비활성(BeginDisabled)이면 흐리게
    if (filled) dl->AddCircleFilled(c, s / 2, alpha(act ? C_DIM : (hov ? C_HOVSTRONG : C_WHITE), al));
    else if (hov || act) dl->AddCircleFilled(c, s / 2, alpha(act ? C_FAINT : C_CARD2, al));
    DrawIcon(dl, ic, c, s * 0.32f, alpha(filled ? C_BLACK : (hov ? C_WHITE : C_TEXT), al));
    if (tip && hov) ImGui::SetTooltip("%s", tip);
    ImGui::PopID();
    return pressed;
}

bool Button(const char* label, bool primary = false, float w = 0, float h = 34) {
    const ImVec2 ts = ImGui::CalcTextSize(label, nullptr, true);
    const ImVec2 sz(w > 0 ? px(w) : ts.x + px(28), px(h));
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton(label, sz);
    const bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float r = sz.y / 2;
    const float al = ImGui::GetStyle().Alpha;   // 비활성(BeginDisabled)이면 흐리게
    if (primary) dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), alpha(act ? C_DIM : (hov ? C_HOVSTRONG : C_WHITE), al), r);
    else {
        dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), act ? alpha(C_FAINT, al) : (hov ? alpha(C_CARD2, al) : alpha(C_CARD2, 0.0f)), r);
        dl->AddRect(p, ImVec2(p.x + sz.x, p.y + sz.y), alpha(hov ? C_FAINT : C_LINE, al), r, 0, px(1));
    }
    const char* end = ImGui::FindRenderedTextEnd(label);
    dl->AddText(ImVec2(p.x + (sz.x - ts.x) / 2, p.y + (sz.y - ts.y) / 2), alpha(primary ? C_BLACK : C_TEXT, al), label, end);
    return pressed;
}

// 슬라이더: 얇은 막대 + 동그란 손잡이, 값 글자는 막대 오른쪽에 따로 씀. 마지막 항목은 슬라이더라 툴팁도 그대로 붙음
static bool SliderOut(const char* id, float* v, float lo, float hi, const char* fmt, float width) {
    const float vw = px(64), w = std::max(px(60), width - vw), h = px(24);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, ImVec2(w, h));
    const bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    if (hov || act) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const float r = px(7.5f), x0 = p.x + r, x1 = p.x + w - r, cy = p.y + h / 2;
    bool ch = false;
    if (act && x1 > x0) {
        const float n = std::clamp((ImGui::GetIO().MousePos.x - x0) / (x1 - x0), 0.0f, 1.0f);
        const float nv = lo + n * (hi - lo);
        if (nv != *v) { *v = nv; ch = true; }
    }
    const float n = hi > lo ? std::clamp((*v - lo) / (hi - lo), 0.0f, 1.0f) : 0.0f;
    const float kx = x0 + n * (x1 - x0);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float th = px(2.5f);
    dl->AddRectFilled(ImVec2(p.x, cy - th), ImVec2(p.x + w, cy + th), C_CARD2, th);           // 막대
    dl->AddRectFilled(ImVec2(p.x, cy - th), ImVec2(kx, cy + th), alpha(C_WHITE, 0.85f), th);  // 채운 부분
    dl->AddCircleFilled(ImVec2(kx, cy), r + px(2), C_CARD, 24);                              // 손잡이 (둘레를 카드 색으로 띄움)
    dl->AddCircleFilled(ImVec2(kx, cy), (act ? r + px(1) : r), hov || act ? C_WHITE : alpha(C_WHITE, 0.92f), 24);
    char buf[48]; snprintf(buf, sizeof buf, fmt, *v);
    const ImVec2 ts = ImGui::CalcTextSize(buf);
    dl->AddText(ImVec2(p.x + w + px(12), cy - ts.y / 2), C_TEXT, buf);
    return ch;
}

bool Toggle(const char* id, bool* v) {
    ImGui::PushID(id);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const ImVec2 sz(px(36), px(20));
    bool changed = false;
    if (ImGui::InvisibleButton("##t", sz)) { *v = !*v; changed = true; }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float t = ImGui::GetStateStorage()->GetFloat(ImGui::GetID("anim"), *v ? 1.0f : 0.0f);
    const float nt = t + ((*v ? 1.0f : 0.0f) - t) * std::min(1.0f, ImGui::GetIO().DeltaTime * 14.0f);
    ImGui::GetStateStorage()->SetFloat(ImGui::GetID("anim"), nt);
    const float al = ImGui::GetStyle().Alpha;   // 비활성이면 흐리게
    dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), alpha(*v ? C_WHITE : C_CARD2, al), sz.y / 2);
    if (!*v) dl->AddRect(p, ImVec2(p.x + sz.x, p.y + sz.y), alpha(C_LINE, al), sz.y / 2, 0, px(1));
    const float kx = p.x + sz.y / 2 + nt * (sz.x - sz.y);
    dl->AddCircleFilled(ImVec2(kx, p.y + sz.y / 2), sz.y / 2 - px(3), alpha(*v ? C_BLACK : C_DIM, al));
    ImGui::PopID();
    return changed;
}
bool Toggle(const char* id, AB& a) { bool v = a.load(); if (Toggle(id, &v)) { a = v; return true; } return false; }

bool ToggleRow(const char* label, AB& a, const char* id = nullptr) {
    const float w = ImGui::GetContentRegionAvail().x;
    const ImVec2 start = ImGui::GetCursorPos();
    ImGui::AlignTextToFramePadding();
    TextCol(C_TEXT, "%s", label);
    ImGui::SetCursorPos(ImVec2(start.x + w - px(36), start.y + px(1)));
    const bool r = Toggle(id ? id : label, a);
    ImGui::SetCursorPos(ImVec2(start.x, start.y + px(30) - ImGui::GetStyle().ItemSpacing.y));
    ImGui::Dummy(ImVec2(0, 0));
    return r;
}

// 세그먼트 컨트롤
int Segmented(const char* id, int cur, const char* const* labels, int n, float width = 0, float h = 32) {
    ImGui::PushID(id);
    const float w = width > 0 ? px(width) : ImGui::GetContentRegionAvail().x;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float H = px(h);
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + H), C_CARD2, H / 2);
    const float sw = w / n;
    int res = -1;
    for (int i = 0; i < n; ++i) {
        ImGui::SetCursorScreenPos(ImVec2(p.x + sw * i, p.y));
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##s", ImVec2(sw, H))) res = i;
        const bool hov = ImGui::IsItemHovered();
        ImGui::PopID();
        const ImVec2 a(p.x + sw * i + px(3), p.y + px(3)), b(p.x + sw * (i + 1) - px(3), p.y + H - px(3));
        if (i == cur) dl->AddRectFilled(a, b, C_WHITE, (H - px(6)) / 2);
        else if (hov) dl->AddRectFilled(a, b, C_FAINT, (H - px(6)) / 2);
        const ImVec2 ts = ImGui::CalcTextSize(labels[i]);
        dl->AddText(ImVec2(p.x + sw * i + (sw - ts.x) / 2, p.y + (H - ts.y) / 2), i == cur ? C_BLACK : C_TEXT, labels[i]);
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + H + px(10)));
    ImGui::Dummy(ImVec2(0, 0));
    ImGui::PopID();
    return res;
}
void Segmented(const char* id, AI& a, const char* const* labels, int n, float width = 0) {
    const int r = Segmented(id, a.load(), labels, n, width); if (r >= 0) a = r;
}

// 노브: 세로 드래그(Shift = 미세), 더블클릭 = 기본값, 휠 = 조금씩
bool Knob(const char* label, float* v, float mn, float mx, float def, const char* fmt, bool logScale = false, float dispMul = 1.0f, float size = 54) {
    ImGui::PushID(label);
    const float D = px(size), W = px(std::max(size + 22.0f, 78.0f));
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##k", ImVec2(W, D + px(40)));
    const bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    auto toN = [&](float x) { return logScale ? std::log(x / mn) / std::log(mx / mn) : (x - mn) / (mx - mn); };
    auto fromN = [&](float n) { n = std::clamp(n, 0.0f, 1.0f); return logScale ? mn * std::pow(mx / mn, n) : mn + n * (mx - mn); };
    float n = std::clamp(toN(*v), 0.0f, 1.0f);
    bool changed = false;
    if (act && ImGui::IsMouseDragging(0, 0.0f)) {
        const float dy = -ImGui::GetIO().MouseDelta.y;
        n = std::clamp(n + dy / px(ImGui::GetIO().KeyShift ? 900.0f : 220.0f), 0.0f, 1.0f);
        *v = fromN(n); changed = true;
    }
    if (hov && ImGui::IsMouseDoubleClicked(0)) { *v = def; n = toN(def); changed = true; }
    if (hov && ImGui::GetIO().MouseWheel != 0) { n = std::clamp(n + ImGui::GetIO().MouseWheel * 0.02f, 0.0f, 1.0f); *v = fromN(n); changed = true; }
    if (hov || act) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 c(p.x + W / 2, p.y + D / 2 + px(2));
    const float r = D / 2 - px(3), a0 = IM_PI * 0.75f, a1 = IM_PI * 2.25f;
    dl->AddCircleFilled(c, r - px(5), hov || act ? C_CARD2 : C_CARDHOV, 48);
    dl->PathArcTo(c, r, a0, a1, 48); dl->PathStroke(C_LINE, 0, px(3.5f));
    if (n > 0.002f) { dl->PathArcTo(c, r, a0, a0 + (a1 - a0) * n, 48); dl->PathStroke(C_WHITE, 0, px(3.5f)); }
    const float an = a0 + (a1 - a0) * n;
    dl->AddLine(ImVec2(c.x + std::cos(an) * (r - px(14)), c.y + std::sin(an) * (r - px(14))),
                ImVec2(c.x + std::cos(an) * (r - px(7)), c.y + std::sin(an) * (r - px(7))), C_WHITE, px(2.2f));
    char buf[256]; snprintf(buf, sizeof buf, fmt, *v * dispMul);
    {
        FontScope f(F, 13.0f);
        const ImVec2 ts = ImGui::CalcTextSize(buf);
        dl->AddText(ImVec2(c.x - ts.x / 2, p.y + D + px(4)), act ? C_WHITE : C_TEXT, buf);
    }
    {
        FontScope f(F, 12.0f);
        const char* end = ImGui::FindRenderedTextEnd(label);
        const ImVec2 ts = ImGui::CalcTextSize(label, end);
        dl->AddText(ImVec2(c.x - ts.x / 2, p.y + D + px(21)), C_DIM, label, end);
    }
    ImGui::PopID();
    return changed;
}
bool Knob(const char* label, AF& a, float mn, float mx, float def, const char* fmt, bool logScale = false, float dispMul = 1.0f) {
    float v = a.load(); if (Knob(label, &v, mn, mx, def, fmt, logScale, dispMul)) { a = v; return true; } return false;
}
void KnobGap() { ImGui::SameLine(0, px(6)); }

// 가로 미터 (dB 스케일 -60..0)
void HMeter(float peak, float w, float h = 4) {
    const ImVec2 p = ImGui::GetCursorScreenPos(); ImDrawList* dl = ImGui::GetWindowDrawList();
    const float db = linToDb(peak), n = std::clamp((db + 60) / 60, 0.0f, 1.0f);
    dl->AddRectFilled(p, ImVec2(p.x + px(w), p.y + px(h)), C_LINE, px(h) / 2);
    if (n > 0) dl->AddRectFilled(p, ImVec2(p.x + px(w) * n, p.y + px(h)), db > -1 ? C_WHITE : C_TEXT, px(h) / 2);
    ImGui::Dummy(ImVec2(px(w), px(h)));
}
// 감소량 미터 (0..maxDb dB, 오른쪽에서 왼쪽)
void GrMeter(const char* label, float db, float maxDb) {
    const float w = ImGui::GetContentRegionAvail().x;
    Label(label); ImGui::SameLine(); FontScope f(F, 12.5f);
    const float vw = ImGui::CalcTextSize("-00.0 dB").x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, w - ImGui::CalcTextSize(label).x - vw - px(8)));
    TextCol(C_TEXT, "-%.1f dB", db);
    const ImVec2 p = ImGui::GetCursorScreenPos(); ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + px(4)), C_LINE, px(2));
    const float n = std::clamp(db / maxDb, 0.0f, 1.0f);
    if (n > 0) dl->AddRectFilled(ImVec2(p.x + w * (1 - n), p.y), ImVec2(p.x + w, p.y + px(4)), C_WHITE, px(2));
    ImGui::Dummy(ImVec2(w, px(10)));
}

// 카드
bool BeginCard(const char* title, float w, float h, AB* enable = nullptr, const char* sub = nullptr) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(C_CARD));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, px(14));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(18), px(16)));
    ImGui::BeginChild(title, ImVec2(w, h), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    if (title[0] == '#' && title[1] == '#') return true;  // 제목 없는 카드
    const float cw = ImGui::GetContentRegionAvail().x;
    const ImVec2 start = ImGui::GetCursorPos();
    { FontScope f(FB, 15.5f); TextCol(enable && !enable->load() ? C_DIM : C_TEXT, "%s", title); }
    if (sub) { ImGui::SameLine(0, px(8)); FontScope f(F, 12.5f); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(2.5f)); TextCol(C_FAINT, "%s", sub); }
    if (enable) { ImGui::SetCursorPos(ImVec2(start.x + cw - px(36), start.y)); Toggle(title, *enable); }
    ImGui::SetCursorPos(ImVec2(start.x, start.y + px(34)));
    return true;
}
void EndCard() { ImGui::EndChild(); ImGui::PopStyleVar(2); ImGui::PopStyleColor(); }

// 세 칸 이하 열 레이아웃 도우미
struct Cols {
    float gap, w; int n; int i = 0;
    Cols(int n_, float gapPx = 16) : gap(px(gapPx)), n(n_) { w = (ImGui::GetContentRegionAvail().x - gap * (n - 1)) / n; }
    float width(int span = 1) const { return w * span + gap * (span - 1); }
    void next(int span = 1) { i += span; if (i % n != 0) ImGui::SameLine(0, gap); else ImGui::Dummy(ImVec2(0, gap - ImGui::GetStyle().ItemSpacing.y)); }
};

// 스테퍼 (− 값 +)
bool Stepper(const char* id, int* v, int mn, int mx, const char* fmt, float valueW = 74) {
    ImGui::PushID(id);
    bool ch = false;
    if (IconButton("m", IC_MINUS, 32)) { *v = std::max(mn, *v - 1); ch = true; }
    ImGui::SameLine(0, px(4));
    char buf[256]; snprintf(buf, sizeof buf, fmt, *v);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    {
        FontScope f(FB, 20.0f);
        const ImVec2 ts = ImGui::CalcTextSize(buf);
        ImGui::GetWindowDrawList()->AddText(ImVec2(p.x + (px(valueW) - ts.x) / 2, p.y + (px(32) - ts.y) / 2), C_WHITE, buf);
    }
    ImGui::InvisibleButton("##v", ImVec2(px(valueW), px(32)));
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) { *v = 0; ch = true; }
    ImGui::SameLine(0, px(4));
    if (IconButton("p", IC_PLUS, 32)) { *v = std::min(mx, *v + 1); ch = true; }
    ImGui::PopID();
    return ch;
}

void Separator() {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y + px(4)), ImVec2(p.x + ImGui::GetContentRegionAvail().x, p.y + px(4)), C_LINE, px(1));
    ImGui::Dummy(ImVec2(0, px(10)));
}

std::string fmtTime(double s) {
    if (s < 0) s = 0; const int t = (int)s; char b[256]; snprintf(b, sizeof b, "%d:%02d", t / 60, t % 60); return b;
}
std::string noteLabel(float midi) {
    const int n = (int)std::lround(midi); char b[256]; snprintf(b, sizeof b, "%s%d", noteName(n), n / 12 - 1); return b;
}

// 콤보 (문자열 목록)
bool Combo(const char* id, int* sel, const std::vector<std::string>& items, float w) {
    ImGui::SetNextItemWidth(w);
    const char* prev = (*sel >= 0 && *sel < (int)items.size()) ? items[*sel].c_str() : "-";
    bool ch = false;
    if (ImGui::BeginCombo(id, prev)) {
        for (int i = 0; i < (int)items.size(); ++i) {
            const bool s = i == *sel;
            if (ImGui::Selectable(items[i].c_str(), s)) { *sel = i; ch = true; }
            if (s) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    return ch;
}
}  // namespace ui

using namespace ui;

// ====================================================================== 음정 그래프
static void PitchGraph(ImVec2 size, bool showLabels) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const ImVec2 q(p.x + size.x, p.y + size.y);
    dl->AddRectFilled(p, q, C_SCREEN, px(12));
    ImGui::Dummy(size);
    const double span = 8.0, now = std::max(g.pitchNow, g.pitch.empty() ? 0.0 : g.pitch.back().t);   // 막 들어온 점이 현재선 오른쪽으로 삐져나가지 않게
    // 세로 중심: 최근 4초 평균 음정
    static float center = 62;
    float acc = 0; int cnt = 0;
    for (auto it = g.pitch.rbegin(); it != g.pitch.rend() && now - it->t < 4.0; ++it) if (it->inMidi > 0) { acc += it->inMidi; ++cnt; }
    if (cnt > 10) center += (acc / cnt - center) * 0.05f;
    const float range = size.y > px(260) ? 26.0f : 18.0f;
    const float lo = center - range / 2;
    auto yOf = [&](float m) { return q.y - px(8) - (m - lo) / range * (size.y - px(16)); };
    const float labelW = showLabels ? px(42) : 0.0f;
    const float x0 = p.x + labelW, x1 = q.x - px(54);
    dl->PushClipRect(p, q, true);
    for (int m = (int)std::floor(lo); m <= (int)std::ceil(lo + range); ++m) {
        const float y = yOf((float)m);
        const bool inScale = g.songScale.contains(m);
        const bool isC = ((m % 12) + 12) % 12 == 0;
        if (inScale) dl->AddRectFilled(ImVec2(x0, y - (size.y - px(16)) / range * 0.5f), ImVec2(x1, y + (size.y - px(16)) / range * 0.5f), alpha2(C_GRID, isC ? 9 : 5));
        dl->AddLine(ImVec2(x0, y), ImVec2(x1, y), inScale ? alpha2(C_GRID, isC ? 34 : 18) : IM_COL32(255, 255, 255, 6), px(1));
        const float rowPx = (size.y - px(16)) / range;
        if (showLabels && (isC || (inScale && rowPx > px(11)))) {
            FontScope f(F, 11.0f);
            dl->AddText(ImVec2(p.x + px(10), y - px(7)), isC ? C_DIM : C_FAINT, noteLabel((float)m).c_str());
        }
    }
    // 곡선
    auto plot = [&](bool corrected, ImU32 col, float th) {
        ImVec2 prev; bool has = false; double pt = 0; float pm = 0;
        for (auto& pp : g.pitch) {
            if (now - pp.t > span || pp.t > now) continue;
            const float m = corrected ? pp.outMidi : pp.inMidi;
            if (m <= 0) { has = false; continue; }
            const ImVec2 v(x1 - (float)((now - pp.t) / span) * (x1 - x0), yOf(m));
            // 끊긴 곳·옥타브 튐(큰 도약)은 잇지 않음 — 세로로 길게 그어지는 선 방지
            if (has && pp.t - pt < 0.05 && std::fabs(m - pm) < 3.0f) dl->AddLine(prev, v, col, th);
            prev = v; has = true; pt = pp.t; pm = m;
        }
    };
    dl->PushClipRect(ImVec2(x0, p.y), ImVec2(x1 + px(1), q.y), true);   // 곡선은 그래프 칸(현재선까지) 안에서만
    if (g.p.autotuneOn.load()) plot(true, alpha2(C_GRID, 90), px(1.5f));
    plot(false, C_WHITE, px(2.6f));
    dl->PopClipRect();
    // 현재 위치
    const float cur = g.voice ? g.voice->meters.lastMidi.load() : 0.0f;
    dl->AddLine(ImVec2(x1, p.y + px(8)), ImVec2(x1, q.y - px(8)), C_LINE, px(1));
    if (cur > 0) {
        const float y = yOf(cur);
        dl->AddCircleFilled(ImVec2(x1, y), px(5), C_WHITE);
        const int n = (int)std::lround(cur); const int cents = (int)std::lround((cur - n) * 100);
        FontScope f(FB, 13.0f);
        char b[256]; snprintf(b, sizeof b, "%s", noteLabel(cur).c_str());
        dl->AddText(ImVec2(x1 + px(10), y - px(16)), C_WHITE, b);
        FontScope f2(F, 11.0f);
        snprintf(b, sizeof b, "%+d¢", cents);
        dl->AddText(ImVec2(x1 + px(10), y + px(1)), C_DIM, b);
    }
    dl->PopClipRect();
}


// ====================================================================== 가사 표시 (TJ / KY / 모던 / JS)
// JS 스타일 (일본어 화면에서만 고를 수 있음): 노래방 모드 화면도 JS 모양으로
// JS 가사 스타일·노래방 모드의 JS 제목·가사 화면은 모든 언어에서, JS 채점 화면(音程·こぶし…)은 일본어 화면일 때만
static bool jsStyle() { return g.lang == LANG_JA && g.lyrics.style == 3; }
static bool gJsAuto = false;   // 일본어로 바꿀 때 자동으로 JS 스타일로 바꿨는지 (일본어에서 나가면 TJ 로 되돌림)
namespace {
struct LyPalette { ImU32 fillA, lineA, fillB, lineB; bool outline; float thK = 1.0f; };
LyPalette stylePalette(int style) {
    switch (style) {
        case 3: return {IM_COL32(255, 255, 255, 255), IM_COL32(16, 16, 20, 255), IM_COL32(214, 0, 36, 255), IM_COL32(255, 255, 255, 255), true, 1.55f};   // JS (일본어 화면)
        case 0: return {IM_COL32(255, 255, 255, 255), IM_COL32(18, 30, 92, 255), IM_COL32(30, 150, 255, 255), IM_COL32(255, 255, 255, 255), true};   // TJ 스타일
        case 1: return {IM_COL32(255, 255, 255, 255), IM_COL32(10, 10, 10, 255), IM_COL32(255, 156, 0, 255), IM_COL32(70, 20, 0, 255), true};       // KY 스타일
        default: return {IM_COL32(128, 128, 134, 255), 0, IM_COL32(255, 255, 255, 255), 0, false};                                                    // 모던
    }
}
LyPalette currentPalette() {
    LyPalette p = stylePalette(g.lyrics.style);
    if (g.lyrics.customColors && g.lyrics.style != 2) { p.fillA = g.lyrics.colors[0]; p.lineA = g.lyrics.colors[1]; p.fillB = g.lyrics.colors[2]; p.lineB = g.lyrics.colors[3]; }
    return p;
}
// 스타일별 가사 배경 (위 → 아래 그라데이션)
void styleBg(int st, ImU32& t0, ImU32& t1) {
    t0 = t1 = IM_COL32(14, 14, 16, 255);
    if (st == 0) { t0 = IM_COL32(12, 20, 52, 255); t1 = IM_COL32(2, 4, 14, 255); }
    else if (st == 1) { t0 = IM_COL32(26, 22, 30, 255); t1 = IM_COL32(4, 3, 6, 255); }
    else if (st == 3) { t0 = IM_COL32(20, 34, 58, 255); t1 = IM_COL32(4, 6, 14, 255); }
}
int cpCount(const std::string& s) { int n = 0; size_t i = 0; while (i < s.size()) { u8next(s, i); ++n; } return n; }
// 줄에서 실제로 그릴 텍스트 (단어를 이은 것 = 와이프 측정과 같은 기준)
std::string lineDisplay(const LyLine& l) {
    if (l.words.empty()) return l.text;
    std::string s; for (auto& w : l.words) s += w.text;
    size_t a = 0; while (a < s.size() && s[a] == ' ') ++a;
    return s.substr(a);
}
// 시간 t까지 부른 글자 수 (코드포인트, 소수)
float sungChars(const LyLine& l, double t) {
    int k; float fr; wipeState(l, t, k, fr);
    if (k < 0) return 0.0f;
    float n = 0; bool lead = true;
    for (int i = 0; i <= k && i < (int)l.words.size(); ++i) {
        std::string w = l.words[i].text;
        if (lead) { size_t a = 0; while (a < w.size() && w[a] == ' ') ++a; w = w.substr(a); if (!w.empty()) lead = false; }
        n += (i < k ? 1.0f : fr) * (float)cpCount(w);
    }
    return n;
}
// from 번째 꼭짓점부터 지금까지 그린 것을 a 만큼 흐리게 (가사 페이드 인·아웃)
void fadeVtx(ImDrawList* dl, int from, float a) {
    if (a >= 0.999f) return;
    a = std::clamp(a, 0.0f, 1.0f);
    for (int i = from; i < dl->VtxBuffer.Size; ++i) {
        ImU32& c = dl->VtxBuffer[i].col;
        const ImU32 al = (ImU32)(((c >> IM_COL32_A_SHIFT) & 0xFF) * a + 0.5f);
        c = (c & ~IM_COL32_A_MASK) | (al << IM_COL32_A_SHIFT);
    }
}
static float smooth01(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3 - 2 * x); }
// 가사 자간: 글자 뒤에 글자 크기의 몇 % 를 더 띄움. 영어(라틴 문자)·숫자·기호 2%, 그 밖의 글자(한글·가나·한자 등) 4%, 띄어쓰기는 그대로
constexpr float kLyTrack = 0.04f, kLyTrackLatin = 0.02f;
inline unsigned u8cp(const char*& c) {   // UTF-8 한 글자를 읽고 다음으로
    const unsigned char b = (unsigned char)*c++;
    unsigned cp = b; int more = 0;
    if (b >= 0xF0) { cp = b & 0x07; more = 3; } else if (b >= 0xE0) { cp = b & 0x0F; more = 2; } else if (b >= 0xC0) { cp = b & 0x1F; more = 1; }
    while (more-- > 0 && ((unsigned char)*c & 0xC0) == 0x80) cp = (cp << 6) | ((unsigned char)*c++ & 0x3F);
    return cp;
}
inline float trackOf(unsigned cp, float sz) { return cp == ' ' || cp == 0x3000 ? 0.0f : sz * (cp >= 0x0250 ? kLyTrack : kLyTrackLatin); }
float lyW(ImFont* f, float sz, const char* b, const char* e = nullptr) {
    if (!e) e = b + strlen(b);
    float sp = 0; for (const char* c = b; c < e && *c;) sp += trackOf(u8cp(c), sz);
    return f->CalcTextSizeA(sz, FLT_MAX, 0, b, e).x + sp;
}
float lyTail(float sz, const char* b, const char* e) {   // 마지막 글자 뒤 자간 (너비에서 뺌)
    unsigned last = 0; for (const char* c = b; c < e && *c;) last = u8cp(c);
    return trackOf(last, sz);
}
float lyWidth(ImFont* f, float sz, const std::string& t) { return t.empty() ? 0.0f : lyW(f, sz, t.c_str()) - lyTail(sz, t.c_str(), t.c_str() + t.size()); }
// 자간을 넣어 한 글자씩 찍음 (글자 위치는 한 번만 셈). 자간이 하나도 없으면(영어) 한 번에 찍음
struct TrackedText {
    std::vector<std::pair<int, float>> at;   // (바이트 위치, x)
    const char* txt;
    bool plain = true;
    TrackedText(ImFont* f, float sz, const char* t) : txt(t) {
        float x = 0;
        const char* c = t;
        while (*c) {
            const char* b = c; const unsigned cp = u8cp(c);
            at.push_back({(int)(b - t), x});
            const float sp = trackOf(cp, sz);
            if (sp > 0) plain = false;
            x += f->CalcTextSizeA(sz, FLT_MAX, 0, b, c).x + sp;
        }
        at.push_back({(int)(c - t), x});
    }
    void draw(ImDrawList* dl, ImFont* f, float sz, ImVec2 p, ImU32 col) const {
        if (plain) { dl->AddText(f, sz, p, col, txt); return; }
        for (size_t i = 0; i + 1 < at.size(); ++i) {
            const char* b = txt + at[i].first; if (*b == ' ') continue;
            dl->AddText(f, sz, ImVec2(p.x + at[i].second, p.y), col, b, txt + at[i + 1].first);
        }
    }
};
void outlinedText(ImDrawList* dl, ImFont* f, float sz, ImVec2 p, const char* txt, ImU32 fill, ImU32 line, float th, float alpha) {
    auto A = [&](ImU32 c) { return alpha >= 1 ? c : ((c & 0x00FFFFFF) | ((ImU32)(((c >> 24) & 0xFF) * alpha) << 24)); };
    const TrackedText tt(f, sz, txt);
    if (th > 0 && (line >> 24)) {
        // 테두리: 글자를 둘레로 여러 번 밀어 찍음. 두꺼울수록 더 촘촘하게 찍어야 모서리가 각지지 않고 둥글게 이어짐
        //  (찍는 점 사이 간격 ≈ 1px), 두꺼우면 안쪽 고리도 하나 더 찍어 빈틈을 메움
        const int n = std::clamp((int)std::ceil(2.0f * IM_PI * th / 1.1f), 12, 72);
        for (int ring = 0; ring < (th > 3.0f ? 2 : 1); ++ring) {
            const float r = ring == 0 ? th : th * 0.55f;
            const int m = ring == 0 ? n : std::max(12, n / 2);
            const float off = ring == 0 ? 0.0f : IM_PI / m;
            for (int k = 0; k < m; ++k) {
                const float an = off + k * 2.0f * IM_PI / m;
                tt.draw(dl, f, sz, ImVec2(p.x + std::cos(an) * r, p.y + std::sin(an) * r), A(line));
            }
        }
    }
    tt.draw(dl, f, sz, p, A(fill));
}
struct LineLayout { float width = 0, height = 0, rubyH = 0, size = 0; };
// 일본어 화면: 한국어·영어 가사 위에 가타카나 읽기 (독음 설정을 따름)
bool overOn() { return g.lang == LANG_JA && g.lyrics.rubyOn; }
const std::vector<kara::kata::Over>& overReadings(const std::string& s) {
    static std::map<std::string, std::vector<kara::kata::Over>> cache;
    auto it = cache.find(s);
    if (it != cache.end()) return it->second;
    if (cache.size() > 600) cache.clear();
    return cache.emplace(s, kara::kata::lineReadings(s)).first->second;
}
bool lineHasOver(const LyLine& l) { return overOn() && !l.japanese && !overReadings(lineDisplay(l)).empty(); }
// 노래방 한 줄 (일본어면 3단): 한자 위 후리가나 / 원문 / 아래 가운데 한글 독음(문절마다 띄어쓰기)
//  align 0 왼쪽 / 0.5 가운데 / 1 오른쪽 (원문 기준). 와이프: 원문·후리가나는 같은 x 로, 한글 독음은 문절 단위로 원문과 맞춰 진행
LineLayout DrawKaraokeLine(ImDrawList* dl, const LyLine& l, double t, float ax, float y, float align, float size, float maxW,
                           const LyPalette& pal, bool sungAll, float alpha, bool measureOnly = false) {
    LineLayout lo;
    std::vector<RubySeg> segs;
    const bool useRuby = g.lyrics.rubyOn && !l.ruby.empty() && g.lang != LANG_JA;   // 일본어 화면에선 한글 독음 안 씀
    if (!l.ruby.empty()) segs = l.ruby; else segs.push_back({lineDisplay(l), ""});
    ImFont* mf = l.japanese ? (FJ ? FJ : FB) : lyFont(l.text, true);
    ImFont* kf = FJ ? FJ : FB;   // 후리가나(히라가나·가타카나)
    std::string mainTxt; for (auto& sg : segs) mainTxt += sg.text;
    // 위에 붙일 읽기: 한자 후리가나 + (일본어 화면) 한국어·영어 낱말의 가타카나
    std::vector<Furi> allFuri;
    if (g.lyrics.furiOn) allFuri = l.furi;
    if (overOn() && !l.japanese)
        for (const auto& o : overReadings(mainTxt)) allFuri.push_back({o.start, o.len, o.kana});
    const bool furiOn = !allFuri.empty();
    // 한글 독음 한 줄: 문절마다 시작 위치(바이트)
    std::string rubyTxt; std::vector<int> rStart(segs.size(), -1), rEnd(segs.size(), -1);
    if (useRuby)
        for (size_t i = 0; i < segs.size(); ++i) {
            if (segs[i].ruby.empty()) continue;
            if (!rubyTxt.empty() && !segs[i].glue) rubyTxt += ' ';
            rStart[i] = (int)rubyTxt.size(); rubyTxt += segs[i].ruby; rEnd[i] = (int)rubyTxt.size();
        }
    const bool anyRuby = !rubyTxt.empty();
    const float rubyK = 0.5f, furiK = 0.42f;
    float sz = size, Wm = 0, Wr = 0;
    for (int pass = 0; pass < 2; ++pass) {
        Wm = lyWidth(mf, sz, mainTxt);
        Wr = anyRuby ? lyWidth(FB, sz * rubyK, rubyTxt) : 0.0f;
        const float W = std::max(Wm, Wr);
        if (W <= maxW || pass == 1) break;
        sz *= maxW / W;
    }
    const float rs = sz * rubyK, fs = sz * furiK;
    const float furiH = furiOn ? fs * 1.12f : 0.0f;
    const float korH = anyRuby ? rs * 1.3f : 0.0f;
    lo.size = sz; lo.width = std::max(Wm, Wr);
    lo.rubyH = furiH;
    lo.height = furiH + sz * 1.18f + korH;
    if (measureOnly) return lo;
    const float x0 = ax - Wm * align, ty = y + furiH;
    const float ry = ty + sz * 1.16f;                        // 한글 독음 줄 (원문 바로 아래)
    const float rx0 = x0 + (Wm - Wr) * 0.5f;                 // 원문 가운데에 맞춤
    const float th = pal.outline ? std::max(1.5f, sz * 0.055f * pal.thK) : 0.0f, rth = pal.outline ? std::max(1.0f, rs * 0.06f * pal.thK) : 0.0f;
    const float fth = pal.outline ? std::max(1.0f, fs * 0.07f * pal.thK) : 0.0f;
    // 조각별 원문 x 위치
    std::vector<float> mx(segs.size() + 1, 0.0f);
    { std::string acc; for (size_t i = 0; i < segs.size(); ++i) { mx[i] = lyW(mf, sz, acc.c_str()); acc += segs[i].text; } mx[segs.size()] = Wm; }
    auto rubyX = [&](int byte) { return lyW(FB, rs, rubyTxt.c_str(), rubyTxt.c_str() + byte); };
    // 와이프 위치: 원문(wx), 한글 독음(rwx)
    float wx = x0, rwx = rx0;
    if (sungAll) { wx = x0 + Wm + 4; rwx = rx0 + Wr + 4; }
    else {
        float rem = sungChars(l, t);
        bool done = true;
        for (size_t i = 0; i < segs.size(); ++i) {
            const float n = (float)std::max(1, cpCount(segs[i].text));
            if (rem >= n) {
                rem -= n; wx = x0 + mx[i + 1];
                if (rEnd[i] >= 0) rwx = rx0 + rubyX(rEnd[i]);
                continue;
            }
            const float fr = rem / n;
            const std::string& tx = segs[i].text;
            int want = (int)std::floor(rem), cp = 0; size_t bi = 0;
            while (bi < tx.size() && cp < want) { u8next(tx, bi); ++cp; }
            size_t bj = bi; if (bj < tx.size()) u8next(tx, bj);
            const float pre = lyW(mf, sz, tx.c_str(), tx.c_str() + bi);
            const float one = lyW(mf, sz, tx.c_str() + bi, tx.c_str() + bj);
            wx = x0 + mx[i] + pre + one * (rem - want);
            if (rStart[i] >= 0) { const float a0 = rubyX(rStart[i]), a1 = rubyX(rEnd[i]); rwx = rx0 + a0 + (a1 - a0) * fr; }
            if (fr <= 0.0001f) { wx = x0 + mx[i]; }
            done = false;
            break;
        }
        if (done && rem > 0) { wx = x0 + Wm + 4; rwx = rx0 + Wr + 4; }
    }
    // 후리가나 위치 (한자 범위 가운데, 범위보다 많이 넓으면 조금 줄임)
    struct FuriPos { float x, size; const std::string* kana; };
    std::vector<FuriPos> fp;
    if (furiOn)
        for (const Furi& f : allFuri) {
            if (f.start + f.len > mainTxt.size()) continue;
            const float sx = lyW(mf, sz, mainTxt.c_str(), mainTxt.c_str() + f.start);
            const float sw = lyW(mf, sz, mainTxt.c_str() + f.start, mainTxt.c_str() + f.start + f.len) - lyTail(sz, mainTxt.c_str() + f.start, mainTxt.c_str() + f.start + f.len);
            float s2 = fs; float kw = lyWidth(kf, s2, f.kana);
            const float room = sw * 1.15f + fs * 0.4f;
            if (kw > room) { s2 *= std::max(0.68f, room / kw); kw = lyWidth(kf, s2, f.kana); }
            fp.push_back({x0 + sx + (sw - kw) / 2, s2, &f.kana});
        }
    auto drawMain = [&](ImU32 fill, ImU32 line) { outlinedText(dl, mf, sz, ImVec2(x0, ty), mainTxt.c_str(), fill, line, th, alpha); };
    auto drawFuri = [&](ImU32 fill, ImU32 line) { for (auto& p : fp) outlinedText(dl, kf, p.size, ImVec2(p.x, y + (furiH - p.size * 1.1f) + fs * 0.05f), p.kana->c_str(), fill, line, fth, alpha); };
    auto drawRuby = [&](ImU32 fill, ImU32 line) { outlinedText(dl, FB, rs, ImVec2(rx0, ry), rubyTxt.c_str(), fill, line, rth, alpha); };
    // 원문 + 후리가나 (같은 와이프 위치)
    if (wx < x0 + Wm + 2) { drawMain(pal.fillA, pal.lineA); drawFuri(pal.fillA, pal.lineA); }
    if (wx > x0 + 0.5f) {
        dl->PushClipRect(ImVec2(x0 - th * 3 - sz, y - fth * 3), ImVec2(wx, ty + sz * 1.3f + th * 3), true);
        drawMain(pal.fillB, pal.lineB);
        drawFuri(pal.fillB, pal.lineB);
        dl->PopClipRect();
    }
    // 한글 독음 줄 (아래, 가운데)
    if (anyRuby) {
        if (rwx < rx0 + Wr + 2) drawRuby(pal.fillA, pal.lineA);
        if (rwx > rx0 + 0.5f) {
            dl->PushClipRect(ImVec2(rx0 - rth * 3, ry - rth * 3), ImVec2(rwx, ry + rs * 1.6f + rth * 3), true);
            drawRuby(pal.fillB, pal.lineB);
            dl->PopClipRect();
        }
    }
    return lo;
}
}  // namespace

// 노래방 가사. overlay=true 면 영상 위, tj=true 면 노래방 모드 전체 화면의 아래쪽 (배경·제목은 노래방 모드 화면이 그림)
// 지금 곡에 사용자가 고친 곡 정보가 있으면 (제목, 가수)
static bool curUserMeta(std::string& title, std::string& artist) {
    std::lock_guard<std::mutex> lk(g.qmx);
    for (auto& q : g.queue) if (q.id == g.song.queueId && q.hasUserMeta()) { title = q.userTitle; artist = q.userArtist; return true; }
    return false;
}
// 곡 정보 고치기 창
namespace metaed {
static int id = -1; static bool wantOpen = false, wantClose = false, refind = false, searchOpen = false;
static int tsSrc = 0;
static char title[256], artist[256], tq[256];
static std::string orig, autoTitle, autoArtist;
static void fill(int queueId);
static void openFor(int queueId) {
    fill(queueId);
    if (id == queueId) { searchOpen = false; tq[0] = 0; act::thumbSearchClose(); act::metaThumbLoad(queueId); }
}
static void fill(int queueId) {
    std::lock_guard<std::mutex> lk(g.qmx);
    for (auto& q : g.queue) if (q.id == queueId) {
        id = queueId; wantOpen = true; refind = false;
        orig = q.title.empty() ? q.source : q.title;
        autoTitle = !q.metaTrack.empty() ? q.metaTrack : cleanTitle(orig, true);
        autoArtist = q.metaArtist;
        if (autoArtist.empty() && !q.uploader.empty()) { autoArtist = q.uploader; const size_t p = autoArtist.find(" - Topic"); if (p != std::string::npos) autoArtist.erase(p); }
        // 자동 정보가 없으면 '가수 - 제목' 꼴의 이름에서 나눠 봄
        if (q.metaTrack.empty() && q.metaArtist.empty()) {
            const std::string c = cleanTitle(orig, true);
            const size_t d = c.find(" - ");
            if (d != std::string::npos) { autoArtist = c.substr(0, d); autoTitle = c.substr(d + 3); }
        }
        snprintf(title, sizeof title, "%s", (q.hasUserMeta() ? q.userTitle : autoTitle).c_str());
        snprintf(artist, sizeof artist, "%s", (q.hasUserMeta() ? q.userArtist : autoArtist).c_str());
        return;
    }
}
}  // namespace metaed

// 노래방 모드에서 실시간 채점을 껐을 때 가사 크기 배율 (채점 줄·음정 레인이 비운 자리를 씀)
float gTjBigLift = 0.10f;   // ×1.5일 때 가사를 위로 올리는 정도 (화면 높이 비율), 배율에 비례
static float gTjLyricsTop = 0;   // 노래방 모드: 위 가사 줄 칸의 위끝 (간주 표시를 그 위에 둠)
static void DrawLyrics(ImVec2 a, ImVec2 b, bool overlay, bool tj = false) {
    const float tjK = (tj && !g.tj.liveScore) ? std::clamp(g.tj.bigLyrics, 1.0f, 1.5f) : 1.0f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float W = b.x - a.x, H = b.y - a.y, cx = (a.x + b.x) / 2;
    auto Ld = g.lyrics.data;
    const int style = tj ? (g.lyrics.style == 3 ? 3 : 0) : g.lyrics.style;   // 노래방 모드: TJ 가사 (JS 스타일이면 JS 가사 — 화면 모양은 일본어일 때만 JS)
    LyPalette pal = currentPalette();
    if (tj && !g.lyrics.customColors) pal = stylePalette(style);
    if (tj) overlay = true;
    // 노래방 모드: 가사 영역 위쪽으로 넘쳐도(일본어 3단 줄 등) 잘리지 않게 화면 위끝까지 허용
    dl->PushClipRect(tj ? ImVec2(a.x, 0) : a, b, true);
    if (!overlay) {  // 배경
        ImU32 t0, t1; styleBg(style, t0, t1);
        dl->AddRectFilledMultiColor(a, b, t0, t0, t1, t1);
    }
    if (!Ld || Ld->empty()) {
        if (!overlay && !tj) {
            FontScope f(F, 15.0f);
            const char* t = g.lyrics.busy ? T("가사 찾는 중…") : (g.song.loaded ? T("가사 없음") : "");
            const ImVec2 ts = ImGui::CalcTextSize(t);
            dl->AddText(ImVec2(cx - ts.x / 2, a.y + H * 0.42f), C_DIM, t);
            if (!g.lyrics.busy && g.song.loaded) {
                FontScope f2(F, 12.5f);
                const char* t2 = T("아래 '가사 검색'으로 직접 찾거나 .lrc 파일을 열 수 있어요");
                const ImVec2 t2s = ImGui::CalcTextSize(t2);
                dl->AddText(ImVec2(cx - t2s.x / 2, a.y + H * 0.42f + px(26)), C_FAINT, t2);
            }
        }
        dl->PopClipRect();
        return;
    }
    const double t = g.song.posSec - g.lyrics.offset;
    if (!Ld->synced) {  // 싱크 없는 가사: 곡 진행에 맞춰 대략 스크롤
        std::vector<std::string> ls; { std::string cur; for (char c : Ld->plain) { if (c == '\n') { ls.push_back(trim(cur)); cur.clear(); } else cur += c; } if (!cur.empty()) ls.push_back(trim(cur)); }
        if (ls.empty()) { dl->PopClipRect(); return; }
        if (overlay && !tj) dl->AddRectFilledMultiColor(ImVec2(a.x, b.y - H * 0.45f), b, 0, 0, IM_COL32(0, 0, 0, 200), IM_COL32(0, 0, 0, 200));
        const double prog = g.song.lenSec > 0 ? std::clamp((g.song.posSec - 10) / std::max(1.0, g.song.lenSec - 25), 0.0, 1.0) : 0.0;
        const float lh = tj ? H * 0.17f : px(30);
        const float center = (float)(prog * (ls.size() - 1));
        const float y0 = (overlay ? b.y - H * 0.25f : a.y + H * 0.45f) - center * lh;
        for (size_t i = 0; i < ls.size(); ++i) {
            const float y = y0 + i * lh;
            if (y < a.y - lh || y > b.y) continue;
            const float d = std::fabs((float)i - center);
            const float al = std::clamp(1.0f - d * 0.22f, 0.12f, 1.0f);
            ImFont* f = lyFont(ls[i], d < 0.5f);
            const float sz = (tj ? H * 0.11f : (d < 0.5f ? 20.0f : 17.0f) * S) * (tj && d >= 0.5f ? 0.8f : 1.0f);
            const ImVec2 ts(tj ? lyWidth(f, sz, ls[i]) : f->CalcTextSizeA(sz, FLT_MAX, 0, ls[i].c_str()).x, 0);
            if (tj) outlinedText(dl, f, sz, ImVec2(cx - ts.x / 2, y), ls[i].c_str(), pal.fillA, pal.lineA, std::max(1.5f, sz * 0.05f), al);
            else dl->AddText(f, sz, ImVec2(cx - ts.x / 2, y), IM_COL32(255, 255, 255, (int)(255 * al)), ls[i].c_str());
        }
        dl->PopClipRect();
        return;
    }
    const auto& lines = Ld->lines;
    // 글자 있는 줄만의 순번
    std::vector<int> idx; for (int i = 0; i < (int)lines.size(); ++i) if (!lines[i].text.empty()) idx.push_back(i);
    if (idx.empty()) { dl->PopClipRect(); return; }
    int k = -1;  // 마지막으로 시작한 줄 순번
    for (int j = 0; j < (int)idx.size(); ++j) if (lines[idx[j]].t <= t) k = j; else break;
    const double beat = (g.song.analyzed && g.song.bpm > 50 && g.song.bpm < 220) ? 60.0 / (g.song.bpm * g.song.tempo) : 1.0;
    auto gapBefore = [&](int j) { return j <= 0 ? 1e9 : lines[idx[j]].t - lines[idx[j - 1]].wipeEnd; };
    const bool inGap = k >= 0 && t > lines[idx[k]].wipeEnd + 2.5 && k + 1 < (int)idx.size();
    const bool finished = k == (int)idx.size() - 1 && t > lines[idx[k]].wipeEnd + 3.0;
    // 인트로: 첫 줄 전에는 곡 제목
    // 기본 모드 제목 → 가사: 제목이 첫 가사 2.9~2.5초 전에 사라지고, 2.5~2.0초 전에 가사가 서서히 나옴
    const double untilFirst = lines[idx[0]].t - t;
    const bool introOn = !tj && g.lyrics.introOn && k < 0 && lines[idx[0]].t + g.lyrics.offset > 5.0;   // 곡 시작 5초 안에 가사가 나오면 제목 없이 바로
    const bool introShown = introOn && untilFirst > 2.5;
    const float introA = introShown ? smooth01((float)((untilFirst - 2.5) / 0.4)) : 0.0f;
    const float lyricsA = introOn ? smooth01((float)((2.5 - untilFirst) / 0.5)) : 1.0f;
    if (introShown) {
        std::string title = !Ld->trackName.empty() ? Ld->trackName : cleanTitle(g.song.title, true);
        std::string artist = Ld->artistName;
        { std::string ut, ua; if (curUserMeta(ut, ua)) { if (!ut.empty()) title = ut; artist = ua; } }
        const float ts = std::clamp(H * 0.15f, px(26), px(72)) * g.lyrics.scale;
        const LyPalette ip = style == 2 ? LyPalette{IM_COL32_WHITE, 0, IM_COL32_WHITE, 0, false} : LyPalette{pal.fillA, pal.lineA, pal.fillA, pal.lineA, true};
        LyLine tl; tl.text = title; tl.japanese = hasKana(title);
        LyLine al; al.text = artist; al.japanese = hasKana(artist);
        const float ty = a.y + H * (overlay ? 0.30f : 0.28f);
        DrawKaraokeLine(dl, tl, 0, cx, ty, 0.5f, ts, W * 0.86f, ip, false, introA);
        if (!artist.empty()) DrawKaraokeLine(dl, al, 0, cx, ty + ts * 1.5f, 0.5f, ts * 0.55f, W * 0.8f, ip, false, 0.9f * introA);
    }
    // 표시할 줄 (순번)
    int showA = -1, showB = -1;
    if (k < 0) { showA = 0; showB = idx.size() > 1 ? 1 : -1; }
    else if (finished) { showA = -1; }
    else if (inGap) { showA = k + 1; showB = k + 2 < (int)idx.size() && gapBefore(k + 2) < 8.0 ? k + 2 : -1; }
    else { showA = k; showB = k + 1 < (int)idx.size() && gapBefore(k + 1) < 8.0 ? k + 1 : -1; }
    // 블록(긴 간주 사이) 안에서 위/아래 번갈아
    std::vector<int> par(idx.size(), 0);
    for (int j = 1; j < (int)idx.size(); ++j) par[j] = gapBefore(j) > 8.0 ? 0 : 1 - par[j - 1];
    if (showA >= 0 && showB >= 0 && par[showA] == par[showB]) showB = -1;
    if (introShown) showA = showB = -1;   // 곡 제목·가수가 떠 있는 동안은 가사를 그리지 않음 (겹쳐 보이지 않게)
    // 일본어 곡은 한 줄이 3단(후리가나·원문·한글 독음)이라 조금 작게
    const float jpK = (Ld->japanese && (g.lyrics.rubyOn || g.lyrics.furiOn)) ? 0.8f : 1.0f;
    const float base = jpK * (tj ? H * 0.21f * tjK : style == 2 ? std::clamp(H * 0.11f, px(20), px(48)) : std::clamp(H * (overlay ? 0.13f : 0.15f), px(24), px(66))) * g.lyrics.scale;
    const float maxW = W * (tj ? (tjK > 1.0f ? std::min(0.9f, 0.74f + (tjK - 1.0f) * 0.4f) : 0.74f) : style == 2 ? 0.90f : 0.84f);
    // 줄 칸 높이는 곡 전체에서 같게: 후리가나·한글 독음이 있는 줄과 없는 줄(영어 등)이 섞여도 위·아래 줄이 겹치지 않고,
    // 원문 글자 높이가 칸마다 같은 자리에 오게 함
    bool anyFuri = false, anyKor = false;
    for (int i : idx) {
        if ((g.lyrics.furiOn && !lines[i].furi.empty()) || lineHasOver(lines[i])) anyFuri = true;
        if (g.lyrics.rubyOn && g.lang != LANG_JA) for (auto& sg : lines[i].ruby) if (!sg.ruby.empty()) { anyKor = true; break; }
    }
    const float furiSlot = anyFuri ? base * 0.42f * 1.12f : 0.0f, mainSlot = base * 1.18f, korSlot = anyKor ? base * 0.5f * 1.3f : 0.0f;
    const float rowH = furiSlot + mainSlot + korSlot;
    auto lineAt = [&](int ord, float& outY, float& outX, float& outAlign) {
        const LineLayout lo = DrawKaraokeLine(dl, lines[idx[ord]], 0, 0, 0, 0, base, maxW, pal, false, 1, true);
        const float inSlot = std::max(0.0f, furiSlot - lo.rubyH) + std::max(0.0f, (mainSlot - lo.size * 1.18f) * 0.5f);   // 칸 안에서 원문 높이 맞춤
        if (style == 2) {
            outAlign = 0.5f; outX = cx;
            outY = (overlay ? b.y - H * 0.34f : a.y + H * 0.36f) + (ord == showA ? 0.0f : rowH * 1.08f) + inSlot;
        } else {
            const float bottom = b.y - H * (tj ? 0.08f : overlay ? 0.06f : 0.10f) - (tjK > 1.0f ? gTjBigLift * (tjK - 1.0f) / 0.5f * ImGui::GetIO().DisplaySize.y : 0.0f);
            const float y2 = bottom - rowH, y1 = y2 - rowH - base * 0.25f;
            if (tj) gTjLyricsTop = y1;
            const float tjM = tjK > 1.0f ? std::max(0.35f, 1.0f - (tjK - 1.0f) * 1.3f) : 1.0f;   // 큰 가사는 여백을 줄임
            const float ml = tj ? (style == 3 ? 0.13f : 0.16f) * tjM : 0.07f, mr = tj ? (style == 3 ? 0.15f : 0.21f) * tjM : 0.07f;   // TJ: 첫 줄은 왼쪽에서 조금 들여, 둘째 줄은 오른쪽 끝을 안쪽에
            if (par[ord] == 0) { outAlign = 0.0f; outX = a.x + W * ml; outY = y1 + inSlot; }
            else { outAlign = 1.0f; outX = b.x - W * mr; outY = y2 + inSlot; }
        }
    };
    if (overlay && style == 2) dl->AddRectFilledMultiColor(ImVec2(a.x, b.y - H * 0.45f), b, 0, 0, IM_COL32(0, 0, 0, 200), IM_COL32(0, 0, 0, 200));
    if (overlay && style != 2 && !tj) dl->AddRectFilledMultiColor(ImVec2(a.x, b.y - H * 0.40f), b, 0, 0, IM_COL32(0, 0, 0, 110), IM_COL32(0, 0, 0, 110));
    const int fadeFrom = dl->VtxBuffer.Size;   // 가사 줄 페이드 인 (제목이 사라진 직후)
    // 모던: 이전 줄을 위에 흐리게
    if (style == 2 && showA > 0 && !inGap) {
        float y, x, al; lineAt(showA, y, x, al);
        DrawKaraokeLine(dl, lines[idx[showA - 1]], 1e9, cx, y - base * 1.6f, 0.5f, base * 0.5f, maxW, pal, true, 0.45f);
    }
    for (int ord : {showA, showB}) {
        if (ord < 0) continue;
        float y, x, al; lineAt(ord, y, x, al);
        const LyLine& l = lines[idx[ord]];
        const bool started = l.t <= t;
        const float sz = (style == 2 && ord != showA) ? base * 0.62f : base;
        const LineLayout lo = DrawKaraokeLine(dl, l, t, x, y, al, sz, maxW, pal, started && t > l.wipeEnd + 0.05, (style == 2 && ord != showA) ? 0.7f : 1.0f);
        // 박자 카운트다운 (●●●●): 간주 뒤 첫 줄
        if (!started && (l.t - t) < 4 * beat && gapBefore(ord) > 3 * beat) {
            const int n = std::clamp((int)std::ceil((l.t - t) / beat), 0, 4);
            const float left = x - lo.width * al, r = std::max(px(5), lo.size * 0.13f);
            for (int d = 0; d < 4; ++d) {
                const ImVec2 c(style == 2 ? cx - r * 4.5f + d * r * 3 : left + r + d * r * 3, y - r * 1.8f);
                if (d < n) { if (pal.outline) dl->AddCircleFilled(c, r + px(1.5f), pal.lineA); dl->AddCircleFilled(c, r, style == 2 ? IM_COL32_WHITE : pal.fillB); }
                else dl->AddCircle(c, r, IM_COL32(255, 255, 255, 60), 0, px(1.2f));
            }
        }
    }
    fadeVtx(dl, fadeFrom, lyricsA);
    if (inGap && lines[idx[k + 1]].t - t > 6.0 && !tj) {  // 긴 간주 표시 (노래방 모드는 화면 위쪽에 따로)
        FontScope f(F, 13.0f);
        const char* tx = T("♪  간주  ♪");
        const ImVec2 ts = ImGui::CalcTextSize(tx);
        dl->AddText(ImVec2(cx - ts.x / 2, a.y + H * 0.18f), IM_COL32(255, 255, 255, 150), tx);
    }
    dl->PopClipRect();
}

#include "gui_lyedit.inl"

// 가사 상태 + 싱크 조절 막대
static char gLyrQuery[256] = "";
static void LyricsBar() {
    auto& L = g.lyrics;
    const float y0 = ImGui::GetCursorPosY();
    // 자리가 좁으면(화면 크기를 키웠을 때) 단계적으로 줄임: ±0.5 숨김 → 짧은 이름 → '자동' 숨김
    const float availW = ImGui::GetWindowContentRegionMax().x - ImGui::GetCursorPosX();
    int lv = 0;
    const float widths[4] = {706, 610, 546, 492};
    while (lv < 3 && px(widths[lv]) + px(140) > availW) ++lv;
    const float rightW = px(widths[lv]);
    ImGui::SetCursorPosY(y0 + px(2));
    ImGui::BeginGroup();
    {
        ImDrawList* dl = ImGui::GetWindowDrawList(); const ImVec2 p = ImGui::GetCursorScreenPos();
        const bool ok = L.data && L.data->synced;
        if (L.busy) { const float ph = (float)act::now() * 6; for (int k = 0; k < 3; ++k) dl->AddCircleFilled(ImVec2(p.x + px(4) + k * px(8), p.y + px(15)), px(2.5f), IM_COL32(255, 255, 255, (int)(90 + 160 * (0.5f + 0.5f * std::sin(ph - k))))); }
        else if (ok) dl->AddCircleFilled(ImVec2(p.x + px(6), p.y + px(15)), px(4), C_WHITE);
        else dl->AddCircle(ImVec2(p.x + px(6), p.y + px(15)), px(4), C_DIM, 0, px(1.5f));
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + px(L.busy ? 26 : 16));
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(6));
        FontScope f(F, 12.5f);
        const std::string full = T(L.status.c_str());
        std::string st = full;
        const float maxw = availW - rightW - px(40);
        while (!st.empty() && ImGui::CalcTextSize(st.c_str()).x > maxw) { while (!st.empty() && (st.back() & 0xC0) == 0x80) st.pop_back(); if (!st.empty()) st.pop_back(); }
        TextCol(L.approx ? C_TEXT : C_DIM, "%s%s", st.c_str(), st.size() < full.size() ? "…" : "");
    }
    ImGui::EndGroup();
    // 오른쪽 정렬 버튼들
    ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - rightW);
    ImGui::SetCursorPosY(y0);
    const bool syncable = L.data && L.data->synced;
    ImGui::BeginDisabled(!syncable);
    ImGui::PushID("lyrsync");
    if (lv == 0) { if (Button("-0.5", false, 44, 30)) act::lyricsOffset(-0.5); ImGui::SameLine(0, px(4)); }
    if (Button("-0.1", false, 44, 30)) act::lyricsOffset(-0.1); ImGui::SameLine(0, px(4));
    {
        char b[256]; snprintf(b, sizeof b, T("%+.1f초"), L.offset);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        FontScope f(FB, 13.5f);
        const ImVec2 ts = ImGui::CalcTextSize(b);
        ImGui::GetWindowDrawList()->AddText(ImVec2(p.x + (px(58) - ts.x) / 2, p.y + (px(30) - ts.y) / 2), syncable ? C_WHITE : C_FAINT, b);
        ImGui::InvisibleButton("##off", ImVec2(px(58), px(30)));
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("가사 싱크 (더블클릭: 0으로)\n+ 는 가사가 늦게, - 는 일찍 나옵니다\n단축키 [ ]  (Shift: 0.5초)"));
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) act::lyricsSetOffset(0);
    }
    ImGui::SameLine(0, px(4));
    if (Button("+0.1", false, 44, 30)) act::lyricsOffset(0.1); ImGui::SameLine(0, px(4));
    if (lv == 0) { if (Button("+0.5", false, 44, 30)) act::lyricsOffset(0.5); ImGui::SameLine(0, px(4)); }
    ImGui::SameLine(0, px(6));
    if (Button(T("탭 싱크"), true, 74, 30)) act::lyricsTap();
    if (g.lyrics.guide.active) {   // 첫 소절 싱크 안내 중: 탭 싱크 버튼을 깜빡여 알려 줌
        const float ph = 0.5f + 0.5f * std::sin((float)act::now() * 5.0f);
        const ImVec2 r0 = ImGui::GetItemRectMin(), r1 = ImGui::GetItemRectMax(), e(px(3), px(3));
        ImGui::GetWindowDrawList()->AddRect(ImVec2(r0.x - e.x, r0.y - e.y), ImVec2(r1.x + e.x, r1.y + e.y), IM_COL32(90, 200, 255, (int)(90 + 150 * ph)), (r1.y - r0.y) / 2 + e.y, 0, px(2));
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("첫 가사가 들리는 순간 누르면 첫 소절이 그 자리에 맞춰집니다 (단축키 T)\n곡을 처음 틀 때(첫 소절 안내 중)는 언제 누르든 첫 소절 기준이고,\n싱크를 맞춘 곡의 중간에서는 지금 시작하는 줄에 맞춥니다"));
    if (lv < 3) {
        ImGui::SameLine(0, px(4));
        if (Button(T("자동"), false, 50, 30)) act::lyricsAutoAlign();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("음원에서 목소리 구간을 찾아 자동으로 맞춥니다 (원곡 음원일 때)"));
    }
    ImGui::PopID();
    ImGui::EndDisabled();
    ImGui::SameLine(0, px(10));
    if (lv >= 2 ? Button(T("검색"), false, 54, 30) : Button(T("가사 검색"), false, 78, 30)) {
        L.showSearch = true;
        if (!gLyrQuery[0] && g.song.loaded) { const std::string q = cleanTitle(g.song.title, true); snprintf(gLyrQuery, sizeof gLyrQuery, "%s", q.c_str()); }
    }
    ImGui::SameLine(0, px(4));
    if (lv >= 2 ? Button(T("열기"), false, 50, 30) : Button(T("가져오기"), false, 70, 30)) act::lyricsOpenFile();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("싱크를 맞춘 가사 파일(lrc·srt·ass·vtt·txt)을 가져와 이 곡에 적용합니다"));
    ImGui::SameLine(0, px(4));
    if (lv >= 2 ? Button(T("저장"), false, 50, 30) : Button(T("내보내기"), false, 70, 30)) lyexp::begin(g.lyrics.data, g.lyrics.offset, false);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("지금 가사를 파일로 저장합니다 (LRC·SRT·ASS 노래방 자막·텍스트)"));
    ImGui::SameLine(0, px(4));
    if (Button(T("편집"), true, 56, 30)) lyed::openEditor();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("가사 내용·줄마다 시각·독음을 고치고 탭 싱크로 다시 맞춥니다 (단축키 E)"));
}

static void LyricsSearchPopup() {
    auto& L = g.lyrics;
    if (L.showSearch && !ImGui::IsPopupOpen(T("가사 검색"))) ImGui::OpenPopup(T("가사 검색"));
    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(ImVec2(std::min(px(620), ds.x * 0.8f), std::min(px(560), ds.y * 0.8f)), ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImVec2(ds.x / 2, ds.y / 2), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(20), px(18)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(14));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImGui::ColorConvertU32ToFloat4(C_POPUP));
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, gLightNow ? ImVec4(0.1f, 0.1f, 0.15f, 0.35f) : ImVec4(0, 0, 0, 0.6f));
    bool open = true;
    if (ImGui::BeginPopupModal(T("가사 검색"), &open, ImGuiWindowFlags_NoTitleBar)) {
        if (!L.showSearch) ImGui::CloseCurrentPopup();
        { FontScope f(FB, 18.0f); TextCol(C_WHITE, T("가사 검색")); }
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - px(30));
        if (IconButton("close", IC_CLOSE, 30)) { L.showSearch = false; ImGui::CloseCurrentPopup(); }
        { FontScope f(F, 12.5f); TextCol(C_DIM, T("LRCLIB에서 찾습니다 · '가수 제목'처럼 입력하세요")); }
        ImGui::Dummy(ImVec2(0, px(4)));
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - px(84));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(12), px(9)));
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        const bool enter = ImGui::InputTextWithHint("##lq", T("예: 아이유 밤편지"), gLyrQuery, sizeof gLyrQuery, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::PopStyleVar();
        ImGui::SameLine(0, px(8));
        if ((Button(T("검색"), true, 76, 36) || enter) && !L.searching) act::lyricsSearch(gLyrQuery);
        if (!L.searchMsg.empty()) { FontScope f(F, 12.5f); TextCol(C_DIM, "%s", L.searchMsg.c_str()); }
        if (L.hits.empty() && !L.searching) {
            ImGui::Dummy(ImVec2(0, px(6)));
            if (Button(T("자동으로 다시 찾기"), false, 0, 30)) { act::lyricsRetry(); L.showSearch = false; ImGui::CloseCurrentPopup(); }
        }
        ImGui::Dummy(ImVec2(0, px(4)));
        ImGui::BeginChild("hits", ImVec2(0, 0), 0, ImGuiWindowFlags_NoBackground);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        for (size_t i = 0; i < L.hits.size(); ++i) {
            const LyricsHit& h = L.hits[i];
            ImGui::PushID((int)i);
            const ImVec2 a = ImGui::GetCursorScreenPos(); const float rw = ImGui::GetContentRegionAvail().x;
            if (ImGui::InvisibleButton("##h", ImVec2(rw, px(52)))) { act::lyricsPick((int)i); ImGui::CloseCurrentPopup(); }
            if (ImGui::IsItemHovered()) dl->AddRectFilled(a, ImVec2(a.x + rw, a.y + px(52)), C_CARD2, px(10));
            { FontScope f(F, 14.0f); dl->AddText(ImVec2(a.x + px(14), a.y + px(8)), C_TEXT, h.track.c_str()); }
            {
                FontScope f(F, 12.0f);
                std::string sub = h.artist + "  ·  " + fmtTime(h.duration);
                if (g.song.loaded) { char b[256]; snprintf(b, sizeof b, T("  (곡과 %+.0f초)"), h.duration - g.song.lenSec); sub += b; }
                dl->AddText(ImVec2(a.x + px(14), a.y + px(29)), C_DIM, sub.c_str());
                const char* badge = h.word ? T("단어 싱크") : (h.synced ? T("동기 가사") : T("싱크 없음"));
                const ImVec2 bs = ImGui::CalcTextSize(badge);
                const ImVec2 b0(a.x + rw - bs.x - px(30), a.y + px(15)), b1(a.x + rw - px(10), a.y + px(37));
                if (h.synced) dl->AddRectFilled(b0, b1, C_WHITE, px(11)); else dl->AddRect(b0, b1, C_LINE, px(11));
                dl->AddText(ImVec2(b0.x + px(10), b0.y + (px(22) - bs.y) / 2), h.synced ? C_BLACK : C_DIM, badge);
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
        ImGui::EndPopup();
    }
    if (!open) L.showSearch = false;
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
}

// ====================================================================== 프로그램 업데이트 창
static std::string plainNotes(const std::string& md) {   // 릴리스 노트(마크다운)를 읽기 쉬운 글로
    std::string out, line; std::istringstream is(md);
    while (std::getline(is, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t i = 0; while (i < line.size() && line[i] == '#') ++i;
        if (i) { line = line.substr(i); while (!line.empty() && line[0] == ' ') line.erase(0, 1); }
        std::string t; for (size_t k = 0; k < line.size(); ++k) { if (line.compare(k, 2, "**") == 0) { ++k; continue; } if (line[k] == '`') continue; t += line[k]; }
        if (t.rfind("- ", 0) == 0 || t.rfind("* ", 0) == 0) t = "· " + t.substr(2);
        out += t; out += '\n';
    }
    while (!out.empty() && (out.back() == '\n' || out.back() == ' ')) out.pop_back();
    return out.size() > 4000 ? out.substr(0, 4000) + "\n…" : out;
}
static void UpdatePopup() {
    auto& U = g.upd;
    using US = App::UpdateUI;
    if (U.popup && !ImGui::IsPopupOpen(T("업데이트"))) ImGui::OpenPopup(T("업데이트"));
    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(ImVec2(std::min(px(560), ds.x * 0.8f), std::min(px(440), ds.y * 0.8f)), ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImVec2(ds.x / 2, ds.y / 2), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(20), px(18)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(14));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImGui::ColorConvertU32ToFloat4(C_POPUP));
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, gLightNow ? ImVec4(0.1f, 0.1f, 0.15f, 0.35f) : ImVec4(0, 0, 0, 0.6f));
    if (ImGui::BeginPopupModal(T("업데이트"), nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar)) {
        const bool busy = U.state == US::Downloading || U.state == US::Ready;
        if (!U.popup) ImGui::CloseCurrentPopup();
        { FontScope f(FB, 18.0f); TextCol(C_WHITE, T("새 버전 %s"), U.latest.c_str()); }
        if (!busy) {
            ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - px(30));
            if (IconButton("close", IC_CLOSE, 30)) { U.popup = false; ImGui::CloseCurrentPopup(); }
        }
        {
            FontScope f(F, 12.5f);
            if (U.sizeMB > 0) TextCol(C_DIM, T("지금 쓰는 버전 %s  →  %s  ·  %.0f MB"), KARAENV_VERSION, U.latest.c_str(), U.sizeMB);
            else TextCol(C_DIM, T("지금 쓰는 버전 %s  →  %s"), KARAENV_VERSION, U.latest.c_str());
        }
        ImGui::Dummy(ImVec2(0, px(4)));
        static std::string notesFor, notes;
        if (notesFor != U.notes) { notesFor = U.notes; notes = plainNotes(U.notes); }
        const float btnH = px(36) + px(86);
        ImGui::BeginChild("notes", ImVec2(0, std::max(px(80), ImGui::GetContentRegionAvail().y - btnH)), ImGuiChildFlags_Borders);
        { FontScope f(F, 13.0f); ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(C_TEXT)); ImGui::TextWrapped("%s", notes.empty() ? T("바뀐 점 설명이 없어요.") : notes.c_str()); ImGui::PopStyleColor(); }
        ImGui::EndChild();
        {
            FontScope f(F, 12.0f);
            ImGui::PushTextWrapPos(ImGui::GetContentRegionMax().x);   // 긴 언어에서도 창 안에서 줄바꿈
            if (busy || (!U.msg.empty() && U.state == US::Available && U.msgErr)) TextCol(busy ? C_TEXT : C_DIM, "%s", U.msg.c_str());
            else TextCol(C_FAINT, T("GitHub 릴리스에서 받아 해시(SHA-256)를 확인한 뒤 바꿔 넣고 다시 시작해요. 설정·프리셋·녹음·받은 곡은 그대로예요."));
            if (!busy && (g.recording || g.song.playing)) TextCol(C_DIM, T("업데이트하면 재생 중인 곡이 멈춰요%s."), g.recording ? T(" (녹음은 먼저 저장해요)") : "");
            ImGui::PopTextWrapPos();
        }
        ImGui::Dummy(ImVec2(0, px(2)));
        ImGui::BeginDisabled(busy);
        if (Button(busy ? T("받는 중…") : T("지금 업데이트"), true, 0, 36)) act::installUpdate();
        ImGui::SameLine(0, px(8));
        if (Button(T("릴리스 페이지"), false, 0, 36)) act::openReleasePage();
        ImGui::SameLine(0, px(8));
        if (Button(T("이 버전 건너뛰기"), false, 0, 36)) { act::skipUpdate(); ImGui::CloseCurrentPopup(); }
        ImGui::SameLine(0, px(8));
        if (Button(T("나중에"), false, 0, 36)) { U.popup = false; ImGui::CloseCurrentPopup(); }
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
}

// ====================================================================== 상단 바
static void TopBar(float w, float h) {
    float logoEnd = 0, rightStart = 0;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), C_BG);
    dl->AddLine(ImVec2(p.x, p.y + h - 1), ImVec2(p.x + w, p.y + h - 1), C_LINE);
    // 로고
    {
        const float ms = px(26), em = px(17), cy = p.y + h / 2, x0 = p.x + px(22);
        DrawLogoMark(dl, ImVec2(x0, cy - ms / 2), ms);
        if (!gLightNow) dl->AddRect(ImVec2(x0, cy - ms / 2), ImVec2(x0 + ms, cy + ms / 2), C_LINE, 58 * ms / 256, 0, std::max(1.0f, px(1)));   // 어두운 바탕에서 타일 가장자리
        const float wx = x0 + ms + px(9), lw = WordmarkWidth(em);
        DrawWordmark(dl, wx, cy, em, C_WHITE);
        FontScope f2(F, 11.5f);
        dl->AddText(ImVec2(wx + lw + px(6), cy + em * 0.35f - ImGui::GetFontSize() * 0.8f), C_FAINT, KARAENV_VERSION_SHORT);
        logoEnd = wx - p.x + lw + px(6) + ImGui::CalcTextSize(KARAENV_VERSION_SHORT).x;
    }
    // 오른쪽: 상태 칩
    {
        FontScope f(F, 12.5f);
        float x = p.x + w - px(24);
        auto chip = [&](const std::string& s, bool strong) {
            const ImVec2 ts = ImGui::CalcTextSize(s.c_str());
            const float cw = ts.x + px(22);
            x -= cw;
            const ImVec2 a(x, p.y + (h - px(28)) / 2), b(x + cw, p.y + (h + px(28)) / 2);
            if (strong) dl->AddRectFilled(a, b, C_WHITE, px(14));
            else dl->AddRect(a, b, C_LINE, px(14), 0, px(1));
            dl->AddText(ImVec2(x + px(11), a.y + (px(28) - ts.y) / 2), strong ? C_BLACK : C_TEXT, s.c_str());
            x -= px(8);
        };
        char b[256];
        if (g.recording) { snprintf(b, sizeof b, "● REC %s", fmtTime(g.recSec).c_str()); chip(b, true); }
        snprintf(b, sizeof b, "CPU %.0f%%", g.st.cpu * 100); chip(b, false);
        snprintf(b, sizeof b, "%s · %.0f kHz", T(g.st.modeText.c_str()), g.st.sr / 1000.0); chip(b, false);
        if (g.st.deviceOk && !g.karaoke) snprintf(b, sizeof b, T("마이크 꺼짐"));
        else if (g.st.deviceOk) snprintf(b, sizeof b, T("지연 %.1f ms"), g.st.estLatencyMs + (std::fabs(g.p.keyShift.load()) > 0.01f || g.p.autotuneOn.load() ? g.voice->shiftLatencyMs.load() : 0.0f));
        else snprintf(b, sizeof b, T("장치 없음"));
        chip(b, false);
        // 입력/출력 미터
        x -= px(104);
        const float my = p.y + h / 2;
        FontScope fm(F, 10.5f);
        auto meter = [&](float y, float pk, const char* lab) {
            dl->AddText(ImVec2(x, y - ImGui::GetFontSize() / 2), C_FAINT, lab);
            const float mx = x + px(28), mw = px(70);
            const float n = std::clamp((linToDb(pk) + 60) / 60, 0.0f, 1.0f);
            dl->AddRectFilled(ImVec2(mx, y - px(2)), ImVec2(mx + mw, y + px(2)), C_LINE, px(2));
            if (n > 0) dl->AddRectFilled(ImVec2(mx, y - px(2)), ImVec2(mx + mw * n, y + px(2)), C_WHITE, px(2));
        };
        meter(my - px(8), g.st.inPk, "IN");
        meter(my + px(8), g.st.outPk, "OUT");
        // 테마 버튼 (해/달)
        x -= px(16) + px(34);
        const ImVec2 bc(x + px(17), my);
        ImGui::SetCursorScreenPos(ImVec2(x, my - px(17)));
        if (ImGui::InvisibleButton("##theme", ImVec2(px(34), px(34)))) { g.theme = gLightNow ? 0 : 1; }
        const bool hv = ImGui::IsItemHovered();
        if (hv) { dl->AddCircleFilled(bc, px(17), C_CARD2, 32); ImGui::SetTooltip(gLightNow ? T("나이트 모드로") : T("라이트 모드로")); }
        if (gLightNow) {   // 달
            dl->AddCircleFilled(bc, px(8), C_TEXT, 32);
            dl->AddCircleFilled(ImVec2(bc.x + px(4), bc.y - px(3)), px(7), hv ? C_CARD2 : C_BG, 32);
        } else {           // 해
            dl->AddCircleFilled(bc, px(4.5f), C_TEXT, 24);
            for (int k = 0; k < 8; ++k) {
                const float a = k * 3.14159265f / 4;
                dl->AddLine(ImVec2(bc.x + std::cos(a) * px(7.5f), bc.y + std::sin(a) * px(7.5f)), ImVec2(bc.x + std::cos(a) * px(10), bc.y + std::sin(a) * px(10)), C_TEXT, px(1.6f));
            }
        }
        rightStart = x;
    }
    // 가운데: 지금 재생
    {
        // 로고와 오른쪽 칩 사이에서 가운데 (화면 크기를 키워 자리가 좁으면 줄임)
        const float left = p.x + logoEnd + px(24), right = rightStart - px(24);
        const float cw = std::max(0.0f, std::min({px(520), w * 0.38f, right - left}));
        const float cx = std::clamp(p.x + (w - cw) / 2, left, std::max(left, right - cw));
        if (cw >= px(60)) {
        FontScope f(F, 13.0f);
        std::string t = g.song.loaded ? g.song.title : (g.song.loading ? g.song.loadMsg : std::string(T("곡을 예약하거나 열어 주세요")));
        const ImU32 col = g.song.loaded ? C_TEXT : C_DIM;
        ImVec2 ts = ImGui::CalcTextSize(t.c_str());
        if (ts.x > cw) { while (!t.empty() && ImGui::CalcTextSize((t + "…").c_str()).x > cw) { while (!t.empty() && (t.back() & 0xC0) == 0x80) t.pop_back(); if (!t.empty()) t.pop_back(); } t += "…"; ts = ImGui::CalcTextSize(t.c_str()); }
        dl->AddText(ImVec2(cx + (cw - ts.x) / 2, p.y + px(14)), col, t.c_str());
        if (g.song.loaded && g.song.queueId >= 0) {   // 제목을 누르면 곡 정보 고치기
            const ImVec2 save = ImGui::GetCursorScreenPos();
            ImGui::SetCursorScreenPos(ImVec2(cx + (cw - ts.x) / 2 - px(6), p.y + px(10)));
            ImGui::InvisibleButton("##songmeta", ImVec2(ts.x + px(34), ts.y + px(8)));
            if (ImGui::IsItemHovered()) {
                DrawIcon(dl, IC_EDIT, ImVec2(cx + (cw + ts.x) / 2 + px(12), p.y + px(14) + ts.y / 2), px(7), C_DIM);
                ImGui::SetTooltip(T("눌러서 곡 정보(제목·가수) 고치기"));
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            }
            if (ImGui::IsItemClicked()) metaed::openFor(g.song.queueId);
            RestoreCursor(save);
        }
        const float by = p.y + px(38);
        dl->AddRectFilled(ImVec2(cx, by), ImVec2(cx + cw, by + px(3)), C_LINE, px(2));
        if (g.song.loaded && g.song.lenSec > 0)
            dl->AddRectFilled(ImVec2(cx, by), ImVec2(cx + cw * (float)std::clamp(g.song.posSec / g.song.lenSec, 0.0, 1.0), by + px(3)), C_WHITE, px(2));
    }
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, h));
}

// ====================================================================== 사이드바
static int gPage = 0;
static void Sidebar(float w, float hWin) {
    // 배경은 바깥 창에 (사이드바 안이 스크롤돼도 그대로)
    {
        ImDrawList* odl = ImGui::GetWindowDrawList();
        const ImVec2 o = ImGui::GetCursorScreenPos();
        odl->AddRectFilled(o, ImVec2(o.x + w, o.y + hWin), C_SIDE);
        odl->AddLine(ImVec2(o.x + w - 1, o.y), ImVec2(o.x + w - 1, o.y + hWin), C_LINE);
    }
    // 창 높이가 모자라면(높은 배율에서 창을 줄였을 때): 메뉴 칸 간격을 좁히고, 그래도 모자라면 사이드바 안을 스크롤
    const bool badge = g.upd.state >= App::UpdateUI::Available && g.upd.state <= App::UpdateUI::Ready && g.upd.skipped != g.upd.latest;
    const float bottomH = px(118) + px(46) + (badge ? px(44) : 0.0f) + px(12);   // 아래 묶음(VOCAL EFFECT·바이패스·음소거·프리셋 이름 + 업데이트 배지) + 여유
    float step = px(46);
    const float room = hWin - px(18) - bottomH;
    if (room < 9 * step) step = std::max(px(34), room / 9);
    const float itemH = step - px(4);
    const float h = std::max(hWin, px(18) + 9 * step + bottomH);   // 그려야 할 전체 높이
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, px(5));   // 넘칠 때만 가는 스크롤 막대 (오른쪽 여백 안)
    ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
    ImGui::BeginChild("##sidebar", ImVec2(w, hWin), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    {   // (글꼴 범위가 사이드바 창 안에서 끝나도록 블록으로 묶음)
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    struct Nav { const char* name; Icon ic; int page; };
    const Nav navs[] = {{T("노래방"), IC_MIC, 0}, {T("보컬"), IC_SLIDERS, 1}, {T("공간"), IC_SPACE, 2}, {T("피치"), IC_PITCH, 3},
                        {T("녹음"), IC_REC, 4}, {T("프리셋"), IC_GRID, 5}, {T("리모컨"), IC_PHONE, 8}, {T("설정"), IC_GEAR, 6}, {T("도움말"), IC_HELP, 7}};
    float y = p.y + px(18);
    FontScope f(F, 14.5f);
    for (int k = 0; k < 9; ++k) {
        const int i = navs[k].page;
        const ImVec2 a(p.x + px(12), y), b(p.x + w - px(12), y + itemH);
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##nav", ImVec2(b.x - a.x, b.y - a.y))) gPage = i;
        const bool hov = ImGui::IsItemHovered();
        ImGui::PopID();
        const bool sel = gPage == i;
        if (sel) dl->AddRectFilled(a, b, C_WHITE, px(10));
        else if (hov) dl->AddRectFilled(a, b, C_CARD2, px(10));
        const ImU32 col = sel ? C_BLACK : (hov ? C_WHITE : C_DIM);
        DrawIcon(dl, navs[k].ic, ImVec2(a.x + px(22), a.y + itemH / 2), px(9), col, sel ? 1.8f : 1.6f);
        dl->AddText(ImVec2(a.x + px(44), a.y + (itemH - ImGui::GetFontSize()) / 2), col, navs[k].name);
        if (i == 4 && g.recording) dl->AddCircleFilled(ImVec2(b.x - px(16), a.y + itemH / 2), px(4), sel ? C_BLACK : C_WHITE);
        if (i == 8 && g.remoteOn) dl->AddCircleFilled(ImVec2(b.x - px(16), a.y + itemH / 2), px(4), g.remoteClients > 0 ? IM_COL32(90, 210, 130, 255) : (sel ? C_BLACK : C_DIM));   // 리모컨 켜짐 (초록 = 연결된 기기 있음)
        y += step;
    }
    // 하단: VOCAL EFFECT (구분선 위) · 빠른 토글
    float by = p.y + h - px(118);
    if (badge) {   // 새 버전 배지
        const float uy = by - px(46) - px(44);
        const ImVec2 ua(p.x + px(12), uy), ub(p.x + w - px(12), uy + px(36));
        ImGui::SetCursorScreenPos(ua);
        if (ImGui::InvisibleButton("##upd_badge", ImVec2(ub.x - ua.x, ub.y - ua.y))) g.upd.popup = true;
        const bool hv = ImGui::IsItemHovered();
        dl->AddRectFilled(ua, ub, hv ? C_HOVSTRONG : C_WHITE, px(10));
        DrawIcon(dl, IC_DOWN, ImVec2(ua.x + px(18), ua.y + px(18)), px(6), C_BLACK, 1.8f);
        FontScope fu(FB, 12.5f);
        const std::string t = g.upd.state == App::UpdateUI::Downloading ? std::string(T("업데이트 받는 중…")) : trf("새 버전 %s · 업데이트", g.upd.latest.c_str());
        dl->AddText(ImVec2(ua.x + px(32), ua.y + (px(36) - ImGui::GetFontSize()) / 2), C_BLACK, t.c_str());
        if (hv) ImGui::SetTooltip(T("눌러서 바뀐 점을 보고 업데이트할 수 있어요"));
    }
    {
        const float ky = by - px(46);
        const ImVec2 ka(p.x + px(12), ky), kb(p.x + w - px(12), ky + px(38));
        ImGui::SetCursorScreenPos(ka);
        const bool kc = ImGui::InvisibleButton("##karaoke_row", ImVec2(kb.x - ka.x, kb.y - ka.y));
        const bool khv = ImGui::IsItemHovered();
        if (g.karaoke) dl->AddRectFilled(ka, kb, C_CARD2, px(10));
        else if (khv) dl->AddRect(ka, kb, C_LINE, px(10), 0, px(1));
        if (g.karaoke) dl->AddCircleFilled(ImVec2(ka.x + px(12), ka.y + px(19)), px(3.5f), IM_COL32(255, 70, 90, 255));   // 켜짐: 빨간 점 (마이크 사용 중)
        {   // 이름이 길어 사이드바 폭에 맞춰 글자 크기를 줄임 (토글과 겹치지 않게)
            const char* kl = "VOCAL EFFECT";
            const float tx = ka.x + px(g.karaoke ? 22 : 10), room = (p.x + w - px(22) - px(36) - px(8)) - tx;
            float fs = 14.0f;
            { FontScope f0(FB, fs); const float tw = ImGui::CalcTextSize(kl).x; if (tw > room) fs = std::max(10.5f, fs * room / tw); }
            FontScope fb(FB, fs);
            dl->AddText(ImVec2(tx, ka.y + (px(38) - ImGui::GetFontSize()) / 2), g.karaoke ? C_WHITE : C_DIM, kl);
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x + w - px(22) - px(36), ky + px(9)));
        bool kv = g.karaoke;
        if (Toggle("##karaoke", &kv) || kc) act::setKaraoke(!g.karaoke);
        if (khv || ImGui::IsItemHovered())
            ImGui::SetTooltip(T("켜면 마이크 소리에 보컬·공간 효과를 입혀 헤드폰으로 내보냅니다 (단축키 K)\n끄면 마이크를 열지 않고 반주만 재생해요. 프로그램을 켤 때마다 꺼진 채 시작합니다."));
    }
    dl->AddLine(ImVec2(p.x + px(20), by), ImVec2(p.x + w - px(20), by), C_LINE);
    by += px(14);
    auto quick = [&](const char* label, AB& a) {
        ImGui::SetCursorScreenPos(ImVec2(p.x + px(22), by + px(2)));
        TextCol(a.load() ? C_WHITE : C_DIM, "%s", label);
        ImGui::SetCursorScreenPos(ImVec2(p.x + w - px(22) - px(36), by + px(1)));
        Toggle(label, a);
        by += px(34);
    };
    quick(T("바이패스"), g.p.bypass);
    quick(T("음소거"), g.p.mute);
    ImGui::SetCursorScreenPos(ImVec2(p.x + px(22), by + px(4)));
    { FontScope f2(F, 11.5f); TextCol(C_FAINT, "%s", g.currentPreset.empty() ? T("사용자 설정") : T(g.currentPreset.c_str())); }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, h));   // 전체 높이 (창보다 크면 마우스 휠로 스크롤)
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}

// ====================================================================== 페이지: 노래방
static char gUrl[1024] = "";
// 입력한 글이 링크인지 (아니면 유튜브 검색어)
static bool looksLikeUrl(const std::string& s0) {
    const std::string s = trim(s0);
    if (s.empty()) return false;
    if (s.find("://") != std::string::npos) return true;
    for (const char* p : {"www.", "youtu.be/", "youtube.com/", "m.youtube.com/", "music.youtube.com/"}) if (s.rfind(p, 0) == 0) return true;
    return false;
}
static char gYtsQ[256] = "";
static std::string fmtDur(double d) {
    if (d <= 0) return "";
    const int s = (int)std::lround(d); char b[256];
    if (s >= 3600) snprintf(b, sizeof b, "%d:%02d:%02d", s / 3600, (s / 60) % 60, s % 60); else snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
    return b;
}
static std::string fmtViews(long long v) {
    if (v <= 0) return "";
    char b[256];
    if (v >= 100000000LL) snprintf(b, sizeof b, T("조회수 %.1f억회"), v / 1e8);
    else if (v >= 10000LL) snprintf(b, sizeof b, v >= 1000000LL ? T("조회수 %.0f만회") : T("조회수 %.1f만회"), v / 1e4);
    else snprintf(b, sizeof b, T("조회수 %lld회"), v);
    return b;
}

// 유튜브 검색 결과 창: 영상을 골라 예약
// 스켈레톤(불러오는 중 자리 표시): 둥근 모양 + 왼쪽에서 오른쪽으로 지나가는 빛 (모든 조각이 한 줄기 빛을 함께 받음)
struct Shimmer { float c, w, skew; ImU32 base, hi; };
static Shimmer shimmerNow(float x0, float x1) {
    const float period = 1.6f, t = std::fmod((float)act::now(), period) / 1.25f;   // 0~1.28: 끝까지 지나간 뒤 잠깐 쉼
    const float w = px(170);
    return {x0 - w + (x1 - x0 + 2 * w) * t, w, 0.35f, alpha(C_TEXT, 0.075f), alpha(C_TEXT, 0.11f)};
}
static void skelShape(ImDrawList* dl, ImVec2 a, ImVec2 b, float r, const Shimmer& sh) {
    if (b.x <= a.x || b.y <= a.y) return;
    r = std::min(r, std::min(b.x - a.x, b.y - a.y) / 2);
    dl->AddRectFilled(a, b, sh.base, r);
    // 빛: 세로 띠로 잘게 나눠 꼭짓점마다 밝기를 줌 (둥근 모서리 안쪽만)
    const float step = std::max(1.0f, px(3));
    const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    auto ext = [&](float x, float& y0, float& y1) {
        float dx = 0; if (x < a.x + r) dx = a.x + r - x; else if (x > b.x - r) dx = x - (b.x - r);
        const float dy = r - std::sqrt(std::max(0.0f, r * r - dx * dx));
        y0 = a.y + dy + 0.5f; y1 = b.y - dy - 0.5f;
    };
    auto col = [&](float x, float y) {
        const float d = std::fabs(x + (y - a.y) * sh.skew - sh.c) / sh.w;
        if (d >= 1) return (ImU32)0;
        const float k = 1 - d; return alpha(sh.hi, k * k * (3 - 2 * k));
    };
    for (float x = a.x; x < b.x; x += step) {
        const float x2 = std::min(b.x, x + step);
        if (std::fabs(x - sh.c) > sh.w + (b.y - a.y) * sh.skew + step && std::fabs(x2 - sh.c) > sh.w + (b.y - a.y) * sh.skew + step) continue;
        float ya0, ya1, yb0, yb1; ext(x, ya0, ya1); ext(x2, yb0, yb1);
        if (ya1 <= ya0 && yb1 <= yb0) continue;
        dl->PrimReserve(6, 4);
        const ImDrawIdx id = (ImDrawIdx)dl->_VtxCurrentIdx;
        dl->PrimWriteIdx(id); dl->PrimWriteIdx((ImDrawIdx)(id + 1)); dl->PrimWriteIdx((ImDrawIdx)(id + 2));
        dl->PrimWriteIdx(id); dl->PrimWriteIdx((ImDrawIdx)(id + 2)); dl->PrimWriteIdx((ImDrawIdx)(id + 3));
        dl->PrimWriteVtx(ImVec2(x, ya0), uv, col(x, ya0));
        dl->PrimWriteVtx(ImVec2(x2, yb0), uv, col(x2, yb0));
        dl->PrimWriteVtx(ImVec2(x2, yb1), uv, col(x2, yb1));
        dl->PrimWriteVtx(ImVec2(x, ya1), uv, col(x, ya1));
    }
}

static void YtSearchPopup() {
    auto& S = g.yts;
    if (!S.open) return;
    if (!ImGui::IsPopupOpen(T("유튜브 검색"))) ImGui::OpenPopup(T("유튜브 검색"));
    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(ImVec2(std::min(ds.x * 0.92f, px(820)), ds.y * 0.84f), ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImVec2(ds.x / 2, ds.y / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(20), px(16)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(14));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImGui::ColorConvertU32ToFloat4(C_POPUP));
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, gLightNow ? ImVec4(0.1f, 0.1f, 0.15f, 0.35f) : ImVec4(0, 0, 0, 0.6f));
    if (ImGui::BeginPopupModal(T("유튜브 검색"), nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
        bool close = false, addAndClose = false;
        {
            FontScope f0(F, 14.0f);
            { FontScope f(FB, 20.0f); TextCol(C_WHITE, T("유튜브 검색")); }
            ImGui::SameLine(0, px(12)); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(7));
            { FontScope f(F, 12.5f); TextCol(C_DIM, T("영상을 골라 예약하세요")); }
            const float right = ImGui::GetWindowContentRegionMax().x;
            ImGui::SetCursorPos(ImVec2(right - px(76), px(14)));
            if (Button(T("닫기"), false, 76, 32)) close = true;
            ImGui::SetCursorPosY(px(58));
            // 검색 칸
            const float bw = px(76);
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - bw - px(8));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(12), (px(36) - ImGui::GetFontSize()) / 2));   // 옆 버튼(36)과 같은 높이
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            const bool enter = ImGui::InputTextWithHint("##ytsq", T("제목, 가수, \"노래방\" 같은 말로 찾아보세요"), gYtsQ, sizeof gYtsQ, ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::PopStyleVar();
            ImGui::SameLine(0, px(8));
            if (Button(T("검색"), true, 76, 36) || enter) {
                if (looksLikeUrl(gYtsQ)) { act::addUrl(trim(gYtsQ)); close = true; }
                else act::ytSearch(gYtsQ);
            }
            ImGui::Dummy(ImVec2(0, px(4)));
            // 결과
            const float footH = px(22);
            ImGui::BeginChild("ytslist", ImVec2(0, ImGui::GetContentRegionAvail().y - footH), ImGuiChildFlags_None);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float avail = ImGui::GetContentRegionAvail().x;
            const float rowH = px(84), tw = px(128), th = px(72);
            // 안내 글: 찾는 중에는 글 대신 스켈레톤을 보여 줌 (도구를 처음 받는 중처럼 기다림이 긴 때만 글을 함께)
            const bool plainSearching = S.busy && S.msg == T("유튜브에서 찾는 중…");
            if (!S.msg.empty() && !plainSearching) {
                ImGui::Dummy(ImVec2(0, px(S.busy ? 8 : 40)));
                FontScope f(F, 14.0f);
                const ImVec2 ts = ImGui::CalcTextSize(S.msg.c_str());
                ImGui::SetCursorPosX(std::max(0.0f, (avail - ts.x) / 2));
                TextCol(C_DIM, "%s", S.msg.c_str());
                if (S.busy) ImGui::Dummy(ImVec2(0, px(4)));
            }
            if (S.busy) {   // 결과 줄과 같은 모양의 자리 표시
                const ImVec2 o = ImGui::GetCursorScreenPos();
                const float availY = ImGui::GetContentRegionAvail().y;
                const int n = std::clamp((int)std::ceil(availY / (rowH + px(4))), 1, 14);
                const Shimmer sh = shimmerNow(o.x, o.x + avail);
                static const float titleW[7] = {0.78f, 0.62f, 0.86f, 0.55f, 0.72f, 0.66f, 0.8f}, line2W[7] = {0.42f, 0.0f, 0.3f, 0.0f, 0.5f, 0.36f, 0.0f}, subW[7] = {0.3f, 0.38f, 0.26f, 0.34f, 0.28f, 0.4f, 0.32f};   // 줄마다 길이를 달리 (7줄마다 되풀이)
                for (int i = 0; i < n; ++i) {
                    const ImVec2 a(o.x, o.y + i * (rowH + px(4)));
                    const ImVec2 t0(a.x + px(6), a.y + (rowH - th) / 2), t1(t0.x + tw, t0.y + th);
                    skelShape(dl, t0, t1, px(8), sh);
                    const float x = t1.x + px(14), bwid = px(88), textW = avail - (x - a.x) - bwid - px(16);
                    skelShape(dl, ImVec2(x, a.y + px(16)), ImVec2(x + textW * titleW[i % 7], a.y + px(30)), px(5), sh);
                    if (line2W[i % 7] > 0) skelShape(dl, ImVec2(x, a.y + px(36)), ImVec2(x + textW * line2W[i % 7], a.y + px(50)), px(5), sh);
                    skelShape(dl, ImVec2(x, a.y + rowH - px(26)), ImVec2(x + textW * subW[i % 7], a.y + rowH - px(15)), px(5), sh);
                    const ImVec2 b0(a.x + avail - bwid - px(8), a.y + (rowH - px(34)) / 2);
                    skelShape(dl, b0, ImVec2(b0.x + bwid, b0.y + px(34)), px(17), sh);
                }
                ImGui::Dummy(ImVec2(avail, std::max(1.0f, std::min(n * (rowH + px(4)), availY - px(2)))));   // 스크롤 막대가 생기지 않게
            }
            for (size_t i = 0; i < S.hits.size(); ++i) {
                auto& h = S.hits[i];
                ImGui::PushID((int)i);
                const ImVec2 a = ImGui::GetCursorScreenPos();
                ImGui::SetNextItemAllowOverlap();
                ImGui::InvisibleButton("##row", ImVec2(avail, rowH));
                const bool hov = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(a, ImVec2(a.x + avail, a.y + rowH));
                if (hov) dl->AddRectFilled(a, ImVec2(a.x + avail, a.y + rowH), C_CARD2, px(10));
                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
                    if (!h.added) act::addUrl("https://www.youtube.com/watch?v=" + h.id, h.title);
                    h.added = true; addAndClose = true;
                }
                // 썸네일
                const ImVec2 t0(a.x + px(6), a.y + (rowH - th) / 2), t1(t0.x + tw, t0.y + th);
                if (h.tex) dl->AddImageRounded(ImTextureRef((ImTextureID)h.tex), t0, t1, ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, px(8));
                else dl->AddRectFilled(t0, t1, C_CARD2, px(8));
                const std::string du = fmtDur(h.dur);
                if (!du.empty()) {
                    FontScope f(FB, 11.0f);
                    const ImVec2 ds2 = ImGui::CalcTextSize(du.c_str());
                    const ImVec2 b1(t1.x - px(5), t1.y - px(5)), b0(b1.x - ds2.x - px(8), b1.y - ds2.y - px(2));
                    dl->AddRectFilled(b0, b1, IM_COL32(0, 0, 0, 200), px(4));
                    dl->AddText(ImVec2(b0.x + px(4), b0.y + px(1)), IM_COL32_WHITE, du.c_str());
                }
                // 글자
                const float x = t1.x + px(14), bwid = px(88), textW = avail - (x - a.x) - bwid - px(16);
                {
                    ImFont* tf = lyFont(h.title, true, false);
                    FontScope f(tf, 14.5f);
                    ImGui::PushClipRect(ImVec2(x, a.y), ImVec2(x + textW, a.y + rowH), true);
                    const float fs = ImGui::GetFontSize();
                    dl->AddText(tf, fs, ImVec2(x, a.y + px(14)), C_WHITE, h.title.c_str(), nullptr, textW);
                    ImGui::PopClipRect();
                }
                {
                    FontScope f(F, 12.0f);
                    std::string sub = h.channel;
                    const std::string vw = fmtViews(h.views);
                    if (!vw.empty()) sub += (sub.empty() ? "" : "  ·  ") + vw;
                    dl->AddText(ImVec2(x, a.y + rowH - px(28)), C_DIM, sub.c_str());
                }
                // 예약 버튼
                ImGui::SetCursorScreenPos(ImVec2(a.x + avail - bwid - px(8), a.y + (rowH - px(34)) / 2));
                if (h.added) { ImGui::BeginDisabled(); Button(T("예약됨"), false, 88, 34); ImGui::EndDisabled(); }
                else if (Button(T("예약"), true, 88, 34)) { act::addUrl("https://www.youtube.com/watch?v=" + h.id, h.title); h.added = true; }
                ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + rowH + px(4)));
                ImGui::Dummy(ImVec2(0, 0));
                ImGui::PopID();
            }
            ImGui::EndChild();
            FontScope ff(F, 12.0f);
            TextCol(C_FAINT, T("예약을 누르면 목록에 추가되고 바로 받기 시작해요 · 더블클릭하면 예약하고 닫힘 · 링크를 넣으면 검색 없이 예약"));
            if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) close = true;
        }
        if (close || addAndClose) { act::ytSearchClose(); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
}


// 재생목록 링크: 곡 목록에서 골라 예약 (처음엔 모두 선택)
static void PlaylistPopup() {
    auto& P = g.pl;
    if (!P.open) return;
    if (!ImGui::IsPopupOpen(T("재생목록"))) ImGui::OpenPopup(T("재생목록"));
    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(ImVec2(std::min(ds.x * 0.92f, px(760)), ds.y * 0.84f), ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImVec2(ds.x / 2, ds.y / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(20), px(16)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(14));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImGui::ColorConvertU32ToFloat4(C_POPUP));
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, gLightNow ? ImVec4(0.1f, 0.1f, 0.15f, 0.35f) : ImVec4(0, 0, 0, 0.6f));
    if (ImGui::BeginPopupModal(T("재생목록"), nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
        bool close = false, add = false;
        int total = 0, sel = 0;
        for (auto& it : P.items) if (it.avail) { ++total; if (it.sel) ++sel; }
        {
            FontScope f0(F, 14.0f);
            const float right = ImGui::GetWindowContentRegionMax().x;
            { FontScope f(FB, 20.0f); TextCol(C_WHITE, T("재생목록")); }
            ImGui::SameLine(0, px(12)); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(7));
            {
                FontScope f(F, 12.5f);
                const std::string sub = P.title.empty() ? std::string(T("예약할 곡을 고르세요")) : P.title;
                const float maxW = right - ImGui::GetCursorPosX() - px(96);
                ImGui::PushClipRect(ImGui::GetCursorScreenPos(), ImVec2(ImGui::GetCursorScreenPos().x + maxW, ImGui::GetCursorScreenPos().y + px(24)), true);
                TextCol(C_DIM, "%s", sub.c_str());
                ImGui::PopClipRect();
            }
            ImGui::SetCursorPos(ImVec2(right - px(76), px(14)));
            if (Button(T("닫기"), false, 76, 32)) close = true;
            ImGui::SetCursorPosY(px(58));
            // 고른 수 · 모두 선택 · 모두 해제
            {
                const float y0 = ImGui::GetCursorPosY();
                ImGui::SetCursorPosY(y0 + px(8));
                FontScope f(F, 13.0f);
                if (!P.busy && total > 0) TextCol(C_TEXT, "%s", trf("%d곡 중 %d곡 선택", total, sel).c_str());
                else TextCol(C_DIM, "%s", " ");
                const float bw1 = 96, bw2 = 96;
                ImGui::SetCursorPos(ImVec2(right - px(bw1 + bw2 + 8), y0));
                ImGui::BeginDisabled(P.busy || total == 0);
                if (Button(T("모두 선택"), false, bw1, 32)) for (auto& it : P.items) it.sel = it.avail;
                ImGui::SameLine(0, px(8));
                if (Button(T("모두 해제"), false, bw2, 32)) for (auto& it : P.items) it.sel = false;
                ImGui::EndDisabled();
                ImGui::SetCursorPosY(y0 + px(42));
            }
            // 목록
            const float footH = px(58);
            ImGui::BeginChild("pllist", ImVec2(0, ImGui::GetContentRegionAvail().y - footH), ImGuiChildFlags_None);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float avail = ImGui::GetContentRegionAvail().x;
            const float rowH = px(56), box = px(22);
            if (!P.msg.empty() && !(P.busy && P.msg == T("재생목록을 불러오는 중…"))) {
                ImGui::Dummy(ImVec2(0, px(P.busy ? 8 : 40)));
                FontScope f(F, 14.0f);
                ImGui::PushTextWrapPos(avail);
                const ImVec2 ts = ImGui::CalcTextSize(P.msg.c_str(), nullptr, false, avail);
                ImGui::SetCursorPosX(std::max(0.0f, (avail - ts.x) / 2));
                TextCol(C_DIM, "%s", P.msg.c_str());
                ImGui::PopTextWrapPos();
                if (P.busy) ImGui::Dummy(ImVec2(0, px(4)));
            }
            if (P.busy) {   // 불러오는 동안 줄 모양 자리 표시
                const ImVec2 o = ImGui::GetCursorScreenPos();
                const float availY = ImGui::GetContentRegionAvail().y;
                const int n = std::clamp((int)std::ceil(availY / (rowH + px(2))), 1, 16);
                const Shimmer sh = shimmerNow(o.x, o.x + avail);
                static const float tW[6] = {0.7f, 0.52f, 0.82f, 0.6f, 0.74f, 0.46f}, sW[6] = {0.24f, 0.3f, 0.2f, 0.34f, 0.26f, 0.3f};
                for (int i = 0; i < n; ++i) {
                    const ImVec2 a(o.x, o.y + i * (rowH + px(2)));
                    skelShape(dl, ImVec2(a.x + px(12), a.y + (rowH - box) / 2), ImVec2(a.x + px(12) + box, a.y + (rowH + box) / 2), px(6), sh);
                    const float x = a.x + px(12) + box + px(48), w = avail - (x - a.x) - px(70);
                    skelShape(dl, ImVec2(x, a.y + px(12)), ImVec2(x + w * tW[i % 6], a.y + px(26)), px(5), sh);
                    skelShape(dl, ImVec2(x, a.y + px(34)), ImVec2(x + w * sW[i % 6], a.y + px(45)), px(5), sh);
                }
                ImGui::Dummy(ImVec2(avail, std::max(1.0f, std::min(n * (rowH + px(2)), availY - px(2)))));
            }
            for (size_t i = 0; i < P.items.size(); ++i) {
                auto& it = P.items[i];
                ImGui::PushID((int)i);
                const ImVec2 a = ImGui::GetCursorScreenPos();
                if (ImGui::InvisibleButton("##row", ImVec2(avail, rowH)) && it.avail) it.sel = !it.sel;
                const bool hov = it.avail && ImGui::IsItemHovered();
                if (hov) dl->AddRectFilled(a, ImVec2(a.x + avail, a.y + rowH), C_CARDHOV, px(10));
                // 체크 상자
                const ImVec2 b0(a.x + px(12), a.y + (rowH - box) / 2), b1(b0.x + box, b0.y + box);
                if (it.sel && it.avail) {
                    dl->AddRectFilled(b0, b1, C_WHITE, px(6));
                    const float t = std::max(1.5f, px(2.2f));
                    dl->AddLine(ImVec2(b0.x + box * 0.24f, b0.y + box * 0.52f), ImVec2(b0.x + box * 0.43f, b0.y + box * 0.70f), C_BG, t);
                    dl->AddLine(ImVec2(b0.x + box * 0.42f, b0.y + box * 0.70f), ImVec2(b0.x + box * 0.77f, b0.y + box * 0.32f), C_BG, t);
                } else dl->AddRect(b0, b1, it.avail ? C_DIM : C_LINE, px(6), 0, std::max(1.0f, px(1.5f)));
                // 번호
                {
                    FontScope f(F, 12.0f);
                    char num[16]; snprintf(num, sizeof num, "%d", (int)i + 1);
                    const ImVec2 ns = ImGui::CalcTextSize(num);
                    dl->AddText(ImVec2(b1.x + px(34) - ns.x, a.y + (rowH - ns.y) / 2), C_FAINT, num);
                }
                // 제목 · 채널 · 길이
                const float x = b1.x + px(48), durW = px(64), textW = avail - (x - a.x) - durW - px(8);
                {
                    ImFont* tf = lyFont(it.title, true, false);
                    FontScope f(tf, 14.0f);
                    ImGui::PushClipRect(ImVec2(x, a.y), ImVec2(x + textW, a.y + rowH), true);
                    dl->AddText(tf, ImGui::GetFontSize(), ImVec2(x, a.y + px(9)), it.avail ? C_TEXT : C_FAINT, it.title.c_str());
                    ImGui::PopClipRect();
                }
                {
                    FontScope f(F, 12.0f);
                    const std::string sub = it.avail ? it.channel : std::string(T("볼 수 없는 영상 (비공개·삭제)"));
                    ImGui::PushClipRect(ImVec2(x, a.y), ImVec2(x + textW, a.y + rowH), true);
                    dl->AddText(ImVec2(x, a.y + rowH - px(24)), it.avail ? C_DIM : C_FAINT, sub.c_str());
                    ImGui::PopClipRect();
                    const std::string du = fmtDur(it.dur);
                    if (!du.empty()) { const ImVec2 dsz = ImGui::CalcTextSize(du.c_str()); dl->AddText(ImVec2(a.x + avail - px(12) - dsz.x, a.y + (rowH - dsz.y) / 2), C_DIM, du.c_str()); }
                }
                ImGui::PopID();
            }
            ImGui::EndChild();
            // 아래: 예약
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(10));
            {
                FontScope f(F, 12.0f);
                const float y0 = ImGui::GetCursorPosY();
                ImGui::SetCursorPosY(y0 + px(10));
                TextCol(C_FAINT, "%s", T("예약하면 목록 순서대로 하나씩 받아요"));
                const std::string lbl = sel > 0 ? trf("%d곡 예약", sel) : std::string(T("예약"));
                ImGui::SetCursorPos(ImVec2(right - px(140), y0));
                ImGui::BeginDisabled(P.busy || sel == 0);
                if (Button(lbl.c_str(), true, 140, 36)) add = true;
                ImGui::EndDisabled();
            }
            if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) close = true;
        }
        if (add) { act::playlistAdd(false); ImGui::CloseCurrentPopup(); }
        else if (close) { act::playlistClose(false); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
}

static ImVec4 gQueueRect, gStageRect;   // 끌어 놓기 대상 (화면 좌표, 이번 프레임)
// 검색창 옆 '⋯' (더보기): 내려받을 때 보컬 분리 방식. 고르면 다음 곡부터 계속 적용
static void SepMenuButton() {
    const ImVec2 sz(px(24), px(36));
    const ImVec2 a = ImGui::GetCursorScreenPos();
    if (ImGui::InvisibleButton("##sepmore", sz)) ImGui::OpenPopup("##sepmenu");
    const bool hv = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (hv) dl->AddRectFilled(a, ImVec2(a.x + sz.x, a.y + sz.y), C_CARDHOV, px(8));
    const ImU32 dc = g.sepMode > 0 ? C_TEXT : (hv ? C_TEXT : C_DIM);
    for (int i = -1; i <= 1; ++i) dl->AddCircleFilled(ImVec2(a.x + sz.x / 2 + i * px(5.5f), a.y + sz.y / 2), px(1.9f), dc, 10);
    if (g.sepMode > 0) dl->AddCircleFilled(ImVec2(a.x + sz.x - px(4), a.y + px(7)), px(3), C_WHITE, 12);   // 보컬 분리가 켜져 있음
    if (hv) ImGui::SetTooltip("%s", g.sepMode == 0 ? T("더보기 · 내려받을 때 보컬 분리 (지금: 안 함)")
                                    : g.sepMode == 1 ? T("더보기 · 내려받을 때 보컬 분리 (지금: 빠른 보컬 분리)")
                                                     : T("더보기 · 내려받을 때 보컬 분리 (지금: AI 보컬 분리)"));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImGui::ColorConvertU32ToFloat4(C_CARD | IM_COL32(0, 0, 0, 255)));   // 뒤가 비치지 않게
    ImGui::PushStyleColor(ImGuiCol_Border, ImGui::ColorConvertU32ToFloat4(C_LINE));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(14), px(12)));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, px(12));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, px(1));
    if (ImGui::BeginPopup("##sepmenu")) {
        { FontScope f(FB, 13.5f); TextCol(C_TEXT, "%s", T("내려받을 때 보컬 분리")); }
        { FontScope f(F, 11.5f); TextCol(C_FAINT, "%s", T("유튜브에서 받은 곡에 적용돼요. 한 번 고르면 계속 적용돼요.")); }
        ImGui::Dummy(ImVec2(0, px(4)));
        const char* names[3] = {T("보컬 분리 안 함"), T("보컬 분리 (빠름)"), T("AI 보컬 분리 (고음질)")};
        const char* descs[3] = {T("받은 음원을 그대로 틀어요."),
                                T("가운데 소리를 빼서 몇 초 만에 끝나요. 곡에 따라 보컬이 조금 남거나 반주가 얇아질 수 있어요."),
                                g.sepAiReady ? T("AI가 보컬만 골라 빼요. 컴퓨터에 따라 한 곡에 1~3분쯤 걸려요.")
                                             : T("AI가 보컬만 골라 빼요. 컴퓨터에 따라 한 곡에 1~3분쯤 걸리고, 처음 한 번 필요한 파일(약 130MB)을 받아요.")};
        const float rw = px(340);
        for (int i = 0; i < 3; ++i) {
            ImGui::PushID(i);
            FontScope f(F, 13.0f);
            const float wrap = rw - px(38);
            const ImVec2 ds = [&] { FontScope f2(F, 11.5f); return ImGui::CalcTextSize(descs[i], nullptr, false, wrap); }();
            const float rh = px(10) + ImGui::GetFontSize() + px(4) + ds.y + px(10);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("##opt", ImVec2(rw, rh))) {
                if (g.sepMode != i) {
                    g.sepMode = i;   // 다른 설정처럼 끌 때 저장
                    g.notify(i == 0 ? T("보컬 분리 끔 · 받은 음원을 그대로 틀어요") : i == 1 ? T("이제부터 받는 곡은 보컬을 빠르게 분리해서 틀어요") : T("이제부터 받는 곡은 AI로 보컬을 빼서 틀어요"), 4);
                }
                ImGui::CloseCurrentPopup();
            }
            const bool ohv = ImGui::IsItemHovered(), sel = g.sepMode == i;
            ImDrawList* pd = ImGui::GetWindowDrawList();
            if (sel || ohv) pd->AddRectFilled(p, ImVec2(p.x + rw, p.y + rh), sel ? C_CARD2 : C_CARDHOV, px(10));
            const ImVec2 rc(p.x + px(16), p.y + px(10) + ImGui::GetFontSize() / 2);
            pd->AddCircle(rc, px(7), sel ? C_TEXT : C_FAINT, 20, px(1.5f));
            if (sel) pd->AddCircleFilled(rc, px(3.8f), C_TEXT, 16);
            pd->AddText(ImVec2(p.x + px(32), p.y + px(10)), sel ? C_TEXT : C_DIM, names[i]);
            { FontScope f2(F, 11.5f); pd->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p.x + px(32), p.y + px(10) + px(17) + px(4)), C_FAINT, descs[i], nullptr, wrap); }
            ImGui::PopID();
        }
        ImGui::Dummy(ImVec2(0, px(2)));
        { FontScope f(F, 11.5f); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + rw); TextCol(C_DIM, "%s", T("받은 원본은 그대로 두니, 예약 목록에서 언제든 원본으로 돌릴 수 있어요.")); ImGui::PopTextWrapPos(); }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(2);
}

static void QueuePanel(float w, float h) {
    { const ImVec2 p = ImGui::GetCursorScreenPos(); gQueueRect = ImVec4(p.x, p.y, p.x + w, p.y + h); }
    BeginCard(T("예약 목록"), w, h);
    {
        const float bw = px(64), mw = px(24) + px(4);   // 추가 버튼 · 더보기(⋯)
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - bw - px(8) - mw);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(12), (px(36) - ImGui::GetFontSize()) / 2));   // 옆 버튼(36)과 같은 높이
        const bool enter = ImGui::InputTextWithHint("##url", T("유튜브 링크 또는 제목·가수로 검색"), gUrl, sizeof gUrl, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::PopStyleVar();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("링크를 붙여 넣으면 바로 예약하고,\n제목이나 가수를 입력하면 유튜브에서 검색해 영상을 고를 수 있어요"));
        ImGui::SameLine(0, px(8));
        const bool isLink = looksLikeUrl(gUrl);
        if ((Button(isLink || !gUrl[0] ? T("추가") : T("검색"), true, 64, 36) || enter) && trim(gUrl).size()) {
            if (isLink) { std::string u = trim(gUrl); if (u.rfind("www.", 0) == 0 || u.rfind("youtu", 0) == 0 || u.rfind("m.youtube", 0) == 0) u = "https://" + u; act::addUrl(u); }
            else { snprintf(gYtsQ, sizeof gYtsQ, "%s", trim(gUrl).c_str()); act::ytSearch(gYtsQ); }
            gUrl[0] = 0;
        }
        ImGui::SameLine(0, px(4));
        SepMenuButton();
        if (Button(T("파일 추가"), false, 0, 30)) act::addFiles();
        ImGui::SameLine(0, px(12));
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(5));
        bool an = g.autoNext; if (Toggle("autonext", &an)) g.autoNext = an;
        ImGui::SameLine(0, px(8)); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(1)); Label(T("자동으로 다음 곡"));
    }
    ImGui::Dummy(ImVec2(0, px(4)));
    ImGui::BeginChild("qlist", ImVec2(0, 0), 0, ImGuiWindowFlags_NoBackground);
    std::vector<QueueItem> items;
    { std::lock_guard<std::mutex> lk(g.qmx); items = g.queue; }
    if (items.empty()) {
        ImGui::Dummy(ImVec2(0, px(30)));
        FontScope f(F, 13.0f);
        TextCol(C_FAINT, T("  예약된 곡이 없습니다."));
        TextCol(C_FAINT, T("  유튜브 링크·검색이나 음악/영상 파일을 추가하세요."));
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (size_t i = 0; i < items.size(); ++i) {
        const QueueItem& it = items[i];
        ImGui::PushID(it.id);
        const ImVec2 a = ImGui::GetCursorScreenPos();
        const float rw = ImGui::GetContentRegionAvail().x, rh = px(54);
        // 줄 위에 올리는 버튼(재생·위·아래·삭제)이 클릭을 받을 수 있게 겹침 허용
        ImGui::SetNextItemAllowOverlap();
        ImGui::InvisibleButton("##row", ImVec2(rw, rh));
        const bool rowHov = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenOverlappedByItem);
        // 버튼을 누르고 있는 동안(활성 상태)에도 줄이 '올려진' 상태로 남아야 버튼이 사라지지 않고 클릭이 완료됨
        const bool hov = (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
                          ImGui::IsMouseHoveringRect(a, ImVec2(a.x + rw, a.y + rh))) || ImGui::IsItemActive();
        const bool dbl = rowHov && ImGui::IsMouseDoubleClicked(0);
        const bool cur = g.song.queueId == it.id;
        if (cur) dl->AddRectFilled(a, ImVec2(a.x + rw, a.y + rh), C_CARD2, px(10));
        else if (hov) dl->AddRectFilled(a, ImVec2(a.x + rw, a.y + rh), C_CARDHOV, px(10));
        if (cur) dl->AddRectFilled(ImVec2(a.x, a.y + px(12)), ImVec2(a.x + px(3), a.y + rh - px(12)), C_WHITE, px(2));
        {
            FontScope f(FB, 13.0f);
            char n[8]; snprintf(n, sizeof n, "%02d", (int)i + 1);
            dl->AddText(ImVec2(a.x + px(12), a.y + px(10)), cur ? C_WHITE : C_FAINT, n);
        }
        const float tx = a.x + px(42), tw = rw - px(42) - (hov ? px(146) : px(12));
        {
            FontScope f(F, 13.5f);
            const std::string full = it.displayTitle();
            std::string t = full;
            while (!t.empty() && ImGui::CalcTextSize((t + "…").c_str()).x > tw) { while (!t.empty() && (t.back() & 0xC0) == 0x80) t.pop_back(); if (!t.empty()) t.pop_back(); }
            if (t.size() < full.size()) t += "…";
            dl->AddText(ImVec2(tx, a.y + px(8)), C_TEXT, t.c_str());
        }
        {
            FontScope f(F, 11.5f);
            std::string s;
            switch (it.st) {
                case QueueItem::Waiting: s = it.isUrl ? (it.stage.empty() ? T("YouTube · 대기 중") : "YouTube · " + it.stage) : T("파일"); break;
                case QueueItem::Downloading: { char b[256]; snprintf(b, sizeof b, "%s %.0f%%", it.stage.empty() ? T("다운로드") : it.stage.c_str(), it.progress * 100); s = b; break; }
                case QueueItem::Ready: {
                    s = it.isUrl ? "YouTube" : T("파일");
                    if (it.sepState == QueueItem::SepWaiting) s += T(" · 보컬 분리 대기");
                    else if (it.sepState == QueueItem::SepRunning) {
                        char b[256];
                        if (it.sepProgress > 0) snprintf(b, sizeof b, " · %s %.0f%%", it.sepStage.empty() ? T("보컬 분리") : it.sepStage.c_str(), it.sepProgress * 100);
                        else snprintf(b, sizeof b, " · %s", it.sepStage.empty() ? T("보컬 분리") : it.sepStage.c_str());
                        s += b;
                    }
                    else if (it.sepState == QueueItem::SepDone) s += it.useOrig ? T(" · 원본 (보컬 있음)") : (it.sepKind == 2 ? T(" · AI로 보컬 뺌") : T(" · 보컬 분리됨"));
                    else if (it.sepState == QueueItem::SepFailed) s += T(" · 보컬 분리 실패");
                    break;
                }
                case QueueItem::Failed: s = T("오류 · ") + it.err; break;
            }
            if (cur) s = (g.song.playing ? T("재생 중 · ") : T("일시정지 · ")) + s;
            const float chipW = std::max(px(86), ImGui::CalcTextSize(T("뮤직 비디오")).x + px(28));   // 화면 언어에 따라 글자 폭에 맞춤
            // 보컬 분리 칩: 끝났으면 '원본으로' ↔ '반주로', 실패했으면 '다시 시도'
            const char* sepLabel = it.sepState == QueueItem::SepDone ? (it.useOrig ? T("MR") : T("원본"))
                                 : it.sepState == QueueItem::SepFailed ? T("다시 시도") : nullptr;
            const bool showSep = sepLabel && (hov || cur || it.sepState == QueueItem::SepFailed);
            const float sepW = sepLabel ? ImGui::CalcTextSize(sepLabel).x + px(16) : 0.0f;
            const float rightUsed = (it.mv || hov || cur ? chipW + px(14) : px(14)) + (showSep ? sepW + px(6) : 0.0f);
            dl->PushClipRect(ImVec2(tx, a.y), ImVec2(a.x + rw - std::max(chipW + px(14), rightUsed), a.y + rh), true);
            dl->AddText(ImVec2(tx, a.y + px(30)), it.st == QueueItem::Failed ? C_TEXT : C_DIM, s.c_str());
            dl->PopClipRect();
            // '뮤직 비디오' 체크 (오른쪽 아래): 켜면 이 곡은 기본·노래방 모드 모드 모두 배경에 영상
            if (it.mv || hov || cur) {
                const ImVec2 c0(a.x + rw - chipW - px(8), a.y + px(30)), c1(c0.x + chipW, c0.y + px(18));
                const ImVec2 save = ImGui::GetCursorScreenPos();
                ImGui::SetCursorScreenPos(c0);
                if (ImGui::InvisibleButton("##mv", ImVec2(chipW, c1.y - c0.y))) act::setQueueMV(it.id, !it.mv);
                const bool chv = ImGui::IsItemHovered();
                if (chv) ImGui::SetTooltip(T("뮤직 비디오: 체크하면 이 곡은 기본·노래방 모드 모드 모두 배경에 영상을 틉니다\n(유튜브 곡은 영상을 받아 두고, 영상 파일로 넣은 곡은 그 파일을 틀어요)"));
                RestoreCursor(save);
                const float bs = px(12), by0 = c0.y + (c1.y - c0.y - bs) / 2, bx0 = c0.x + px(4);
                if (chv) dl->AddRectFilled(c0, c1, C_CARDHOV, px(6));
                if (it.mv) {
                    dl->AddRectFilled(ImVec2(bx0, by0), ImVec2(bx0 + bs, by0 + bs), C_WHITE, px(3));
                    dl->AddLine(ImVec2(bx0 + bs * 0.22f, by0 + bs * 0.52f), ImVec2(bx0 + bs * 0.43f, by0 + bs * 0.74f), C_BLACK, px(1.6f));
                    dl->AddLine(ImVec2(bx0 + bs * 0.43f, by0 + bs * 0.74f), ImVec2(bx0 + bs * 0.8f, by0 + bs * 0.28f), C_BLACK, px(1.6f));
                } else dl->AddRect(ImVec2(bx0, by0), ImVec2(bx0 + bs, by0 + bs), chv ? C_DIM : C_FAINT, px(3), 0, px(1.2f));
                dl->AddText(ImVec2(bx0 + bs + px(6), c0.y + (c1.y - c0.y - ImGui::GetFontSize()) / 2), it.mv ? C_TEXT : (chv ? C_DIM : C_FAINT), T("뮤직 비디오"));
            }
            if (showSep) {
                const ImVec2 c0(a.x + rw - chipW - px(8) - px(6) - sepW, a.y + px(30)), c1(c0.x + sepW, c0.y + px(18));
                const ImVec2 save = ImGui::GetCursorScreenPos();
                ImGui::SetCursorScreenPos(c0);
                if (ImGui::InvisibleButton("##sep", ImVec2(sepW, c1.y - c0.y))) {
                    if (it.sepState == QueueItem::SepDone) act::setQueueOrig(it.id, !it.useOrig); else act::retrySep(it.id);
                }
                const bool shv = ImGui::IsItemHovered();
                if (shv) ImGui::SetTooltip("%s", it.sepState == QueueItem::SepFailed ? (std::string(T("보컬 분리를 다시 시도해요")) + (it.sepErr.empty() ? "" : "\n" + it.sepErr)).c_str()
                                                 : it.useOrig ? T("보컬을 뺀 반주로 틀어요") : T("받은 원본(보컬 있음)으로 틀어요. 반주 파일은 그대로 두니 언제든 다시 바꿀 수 있어요"));
                RestoreCursor(save);
                dl->AddRect(c0, c1, shv ? C_DIM : C_FAINT, px(9), 0, px(1.0f));
                if (shv) dl->AddRectFilled(c0, c1, C_CARDHOV, px(9));
                dl->AddText(ImVec2(c0.x + px(8), c0.y + (c1.y - c0.y - ImGui::GetFontSize()) / 2), shv ? C_TEXT : C_DIM, sepLabel);
            }
            if (it.sepState == QueueItem::SepRunning && it.st == QueueItem::Ready) {   // 보컬 분리 진행 막대
                const float by = a.y + rh - px(6), bx1 = tx + tw;
                dl->AddRectFilled(ImVec2(tx, by), ImVec2(bx1, by + px(2)), C_LINE);
                dl->AddRectFilled(ImVec2(tx, by), ImVec2(tx + (bx1 - tx) * it.sepProgress, by + px(2)), C_DIM);
            }
            if (it.st == QueueItem::Downloading) {
                const float by = a.y + rh - px(6), bx1 = tx + tw;
                dl->AddRectFilled(ImVec2(tx, by), ImVec2(bx1, by + px(2)), C_LINE);
                dl->AddRectFilled(ImVec2(tx, by), ImVec2(tx + (bx1 - tx) * it.progress, by + px(2)), C_WHITE);
            }
        }
        if (hov) {
            const ImVec2 save = ImGui::GetCursorScreenPos();
            float bx = a.x + rw - px(142);
            ImGui::SetCursorScreenPos(ImVec2(bx, a.y + px(3)));
            if (IconButton("play", IC_PLAY, 28, false, T("지금 부르기"))) act::playQueue(it.id);
            ImGui::SameLine(0, px(0)); if (IconButton("edit", IC_EDIT, 28, false, T("곡 정보(제목·가수) 고치기"))) metaed::openFor(it.id);
            ImGui::SameLine(0, px(0)); if (IconButton("up", IC_UP, 28, false, T("위로"))) act::moveQueue(it.id, -1);
            ImGui::SameLine(0, px(0)); if (IconButton("dn", IC_DOWN, 28, false, T("아래로"))) act::moveQueue(it.id, 1);
            ImGui::SameLine(0, px(0)); if (IconButton("rm", IC_CLOSE, 28, false, T("삭제"))) act::removeQueue(it.id);
            RestoreCursor(save);
        }
        if (dbl) act::playQueue(it.id);
        ImGui::Dummy(ImVec2(0, px(2)));
        ImGui::PopID();
    }
    ImGui::EndChild();
    EndCard();
}

static void ScorePanel(float w, float h) {
    const bool fin = g.finalScore >= 0 && !g.scoring;
    BeginCard(T("점수"), w, h, nullptr, fin ? T("지난 곡 최종") : (g.scoring ? T("실시간") : nullptr));
    const int sc = fin ? g.finalScore : (int)std::lround(g.scorer.liveScore(g.scoreMode));
    const float tim = fin ? g.finalTiming : g.scorer.timing(), pit = fin ? g.finalPitch : g.scorer.pitch(), lin = fin ? g.finalLines : g.scorer.linesSung();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    {
        FontScope f(FB, 54.0f);
        char b[8]; snprintf(b, sizeof b, "%d", (g.scoring || fin) ? sc : 0);
        ImGui::GetWindowDrawList()->AddText(p, (g.scoring || fin) ? C_WHITE : C_FAINT, b);
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x + px(110), p.y + px(4)));
    ImGui::BeginGroup();
    auto bar = [&](const char* n, float v) {
        { FontScope f(F, 12.0f); TextCol(C_DIM, "%s", n); }
        ImGui::SameLine(px(60));
        const ImVec2 b = ImGui::GetCursorScreenPos(); const float bw = ImGui::GetContentRegionAvail().x;
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(b.x, b.y + px(7)), ImVec2(b.x + bw, b.y + px(10)), C_LINE, px(2));
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(b.x, b.y + px(7)), ImVec2(b.x + bw * std::clamp(v, 0.0f, 1.0f), b.y + px(10)), C_WHITE, px(2));
        ImGui::Dummy(ImVec2(bw, px(16)));
    };
    bar(T("박자"), tim); bar(T("음정"), pit); bar(T("부른 줄"), lin);
    ImGui::EndGroup();
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + px(76)));
    {
        FontScope f(F, 11.5f);
        char kb[256];
        const char* modeName = g.scoreMode == 0 ? T("상냥함") : g.scoreMode == 1 ? T("보통") : T("엄격함");
        if (!g.song.loaded) snprintf(kb, sizeof kb, T("채점 %s · 곡을 재생하면 가사 박자에 맞춰 채점합니다"), modeName);
        else if (g.lyrics.data && g.lyrics.data->synced) snprintf(kb, sizeof kb, T("채점 %s · 가사 박자 + 음정 가산점"), modeName);
        else snprintf(kb, sizeof kb, T("채점 %s · 싱크 가사가 없어 음정으로만"), modeName);
        TextCol(C_FAINT, "%s", kb);
    }
    EndCard();
}

static void jumpInterlude();
static void jumpBar(int dir);

// 첫 소절 싱크 안내 카드 (가사 영역 위쪽 가운데). 처음 찾은 가사·검색해서 고른 가사일 때
//  topY: 카드 위끝, cx: 가운데, maxW: 최대 폭
// 첫 소절 싱크 막대의 버튼: 막대가 늘 어두운 남색이라 화면 테마(라이트/나이트)와 상관없이 같은 색으로 그림
static bool GuideButton(const char* label, bool primary, float w, float h) {
    const ImVec2 sz(px(w), px(h));
    const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + sz.x, a.y + sz.y);
    const bool pressed = ImGui::InvisibleButton(label, sz);
    const bool hv = ImGui::IsItemHovered(), held = ImGui::IsItemActive();
    const float al = ImGui::GetStyle().Alpha;   // BeginDisabled 이면 흐리게
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float r = sz.y / 2;
    if (primary) {
        dl->AddRectFilled(a, b, alpha(held ? IM_COL32(70, 170, 230, 255) : hv ? IM_COL32(130, 215, 255, 255) : IM_COL32(100, 205, 255, 255), al), r);
    } else {
        dl->AddRectFilled(a, b, alpha(held ? IM_COL32(255, 255, 255, 60) : hv ? IM_COL32(255, 255, 255, 44) : IM_COL32(255, 255, 255, 26), al), r);
        dl->AddRect(a, b, alpha(IM_COL32(255, 255, 255, hv ? 150 : 110), al), r, 0, px(1.0f));
    }
    const char* end = ImGui::FindRenderedTextEnd(label);
    const ImVec2 ts = ImGui::CalcTextSize(label, end);
    dl->PushClipRect(a, b, true);
    dl->AddText(ImVec2(a.x + (sz.x - ts.x) / 2, a.y + (sz.y - ts.y) / 2), alpha(primary ? IM_COL32(8, 20, 40, 255) : IM_COL32(240, 244, 250, 255), al), label, end);
    dl->PopClipRect();
    if (hv) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return pressed;
}

static void SyncGuideCard(float cx, float topY, float maxW) {
    auto& G = g.lyrics.guide;
    const bool done = !G.active && act::now() < G.doneUntil && !G.doneMsg.empty();
    if (!(G.active || done) || !g.song.loaded) return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 save = ImGui::GetCursorScreenPos();
    if (done) {   // 맞춘 뒤 잠깐: 작은 알약
        FontScope f(F, 13.5f);
        const float a = (float)std::clamp((G.doneUntil - act::now()) / 0.4, 0.0, 1.0);
        const ImVec2 ts = ImGui::CalcTextSize(G.doneMsg.c_str());
        const ImVec2 p0(cx - ts.x / 2 - px(18), topY), p1(cx + ts.x / 2 + px(18), topY + ts.y + px(16));
        dl->AddRectFilled(p0, p1, alpha(IM_COL32(16, 22, 40, 235), a), (p1.y - p0.y) / 2);
        dl->AddCircleFilled(ImVec2(p0.x + px(12), (p0.y + p1.y) / 2), px(3.5f), alpha(IM_COL32(90, 210, 130, 255), a));
        dl->AddText(ImVec2(p0.x + px(22), p0.y + px(8)), alpha(IM_COL32(235, 238, 245, 255), a), G.doneMsg.c_str());
        return;
    }
    const double t = g.song.posSec - g.lyrics.offset;
    const bool before = t < G.firstT - 0.3;
    const bool busy = g.lyrics.busy;
    // 한 줄짜리 막대: ● 제목 · 안내 · 버튼들 (가사를 가리지 않게 낮게)
    std::string title = T("첫 소절 싱크"), msg;
    if (busy) msg = T("가사를 자동으로 맞추는 중… 끝나면 첫 소절에서 확인해 주세요");
    else if (before) {
        const int sec = (int)std::ceil(G.firstT - t);
        msg = T("첫 가사가 들리는 순간 T를 누르세요");
        if (sec <= 99) { char c[256]; snprintf(c, sizeof c, T(" · 지금 싱크로 %d초 뒤"), sec); msg += c; }
    } else if (G.fromStart) { title = T("싱크 확인"); msg = T("첫 소절이 가사와 맞았나요? 어긋났으면 [다시 듣기] 후 첫 가사에서 T"); }
    else msg = T("[첫 소절부터] 다시 듣고, 첫 가사가 들리는 순간 T를 누르세요");
    const float btnH = 28.0f, gapB = px(6), padX = px(14), h = px(btnH) + px(12);
    // 버튼 폭 (px 전 단위)
    struct B { const char* label; float w; int kind; bool primary; };   // kind 0 탭 · 1 맞아요 · 2 다시 듣기
    B btns[3]; int nb = 0;
    if (before) { btns[nb++] = {T("지금!  T"), 76, 0, true}; btns[nb++] = {T("맞아요  Enter"), 104, 1, false}; }
    else if (G.fromStart) { btns[nb++] = {T("맞아요  Enter"), 104, 1, true}; btns[nb++] = {T("다시 듣기"), 78, 2, false}; }
    else { btns[nb++] = {T("첫 소절부터"), 92, 2, true}; btns[nb++] = {T("맞아요  Enter"), 104, 1, false}; }
    float bw = px(58);   // 나중에
    for (int i = 0; i < nb; ++i) bw += px(btns[i].w) + gapB;
    float tw1, tw2;
    { FontScope f(FB, 13.5f); tw1 = ImGui::CalcTextSize(title.c_str()).x; }
    { FontScope f(F, 13.0f); tw2 = ImGui::CalcTextSize(msg.c_str()).x; }
    const float want = padX + px(14) + tw1 + px(12) + tw2 + px(16) + bw + padX;
    const float w = std::min(maxW, want);
    const ImVec2 p0(cx - w / 2, topY), p1(cx + w / 2, topY + h);
    dl->AddRectFilled(ImVec2(p0.x, p0.y + px(3)), ImVec2(p1.x, p1.y + px(3)), IM_COL32(0, 0, 0, 80), h / 2);
    dl->AddRectFilled(p0, p1, IM_COL32(16, 22, 40, 238), h / 2);
    dl->AddRect(p0, p1, IM_COL32(90, 200, 255, 130), h / 2, 0, px(1.2f));
    float x = p0.x + padX;
    {
        const float ph = 0.5f + 0.5f * std::sin((float)act::now() * 5.0f);
        dl->AddCircleFilled(ImVec2(x + px(4), p0.y + h / 2), px(4), IM_COL32(90, 200, 255, (int)(140 + 115 * ph)));
        x += px(14);
        FontScope f(FB, 13.5f); dl->AddText(ImVec2(x, p0.y + (h - ImGui::GetFontSize()) / 2), IM_COL32(255, 255, 255, 255), title.c_str());
        x += tw1 + px(12);
    }
    const float btnX0 = p1.x - padX - bw + gapB;
    {   // 안내 (자리가 모자라면 잘림)
        FontScope f(F, 13.0f);
        dl->PushClipRect(ImVec2(x, p0.y), ImVec2(btnX0 - px(10), p1.y), true);
        dl->AddText(ImVec2(x, p0.y + (h - ImGui::GetFontSize()) / 2), IM_COL32(215, 222, 235, 255), msg.c_str());
        dl->PopClipRect();
    }
    ImGui::SetCursorScreenPos(ImVec2(btnX0, p0.y + px(6)));
    FontScope fb(F, 12.5f);
    ImGui::PushID("syncguide");
    ImGui::BeginDisabled(busy);
    for (int i = 0; i < nb; ++i) {
        if (i) ImGui::SameLine(0, gapB);
        if (GuideButton(btns[i].label, btns[i].primary, btns[i].w, btnH)) {
            if (btns[i].kind == 0) act::lyricsTap(); else if (btns[i].kind == 1) act::lyricsSyncConfirm(); else act::lyricsSyncReplay();
        }
        ImGui::SetItemTooltip("%s", btns[i].kind == 0 ? T("첫 가사가 들리는 순간 누르면 첫 소절이 지금 시작하도록 맞춰집니다 (T)")
                                  : btns[i].kind == 1 ? T("싱크가 맞으면 눌러 주세요. 이 곡은 다시 묻지 않아요 (Enter)")
                                                       : T("첫 가사 6초 전으로 돌아가 다시 들어요"));
    }
    ImGui::EndDisabled();
    ImGui::SameLine(0, gapB);
    if (GuideButton(T("나중에"), false, 58, btnH)) act::lyricsSyncDismiss();
    ImGui::SetItemTooltip(T("이번에는 닫아요. 다음에 이 곡을 틀면 다시 안내해요"));
    ImGui::PopID();
    RestoreCursor(save);
}

static void TransportCard(float w, float h) {
    BeginCard("##transport", w, h);
    ImGui::SetCursorPosY(px(16));
    auto& s = g.song;
    // 재생 버튼들
    const float rowY = ImGui::GetCursorPosY();
    if (IconButton("play", s.playing ? IC_PAUSE : IC_PLAY, 48, true, s.playing ? T("일시정지") : T("재생"))) act::togglePlay();
    ImGui::SameLine(0, px(8)); ImGui::SetCursorPosY(rowY + px(8));
    if (IconButton("stop", IC_STOP, 32, false, T("정지"))) act::stopSong();
    ImGui::SameLine(0, px(2)); ImGui::SetCursorPosY(rowY + px(8));
    if (IconButton("prev", IC_PREV, 32, false, T("이전 곡 (P) · 3초 넘게 재생했으면 처음부터"))) act::prevSong();
    ImGui::SameLine(0, px(2)); ImGui::SetCursorPosY(rowY + px(8));
    if (IconButton("next", IC_NEXT, 32, false, T("다음 곡 (N)"))) act::nextSong();
    ImGui::SameLine(0, px(12)); ImGui::SetCursorPosY(rowY + px(8));
    ImGui::BeginDisabled(!s.loaded);
    if (IconButton("barprev", IC_BARPREV, 32, false, T("한 소절 뒤로 ( , )"))) jumpBar(-1);
    ImGui::SameLine(0, px(2)); ImGui::SetCursorPosY(rowY + px(8));
    if (Button(T("간주 점프"), false, 80, 32)) jumpInterlude();
    ImGui::SetItemTooltip(T("간주 점프 (J) — 전주·간주·후주를 건너뜀"));
    ImGui::SameLine(0, px(2)); ImGui::SetCursorPosY(rowY + px(8));
    if (IconButton("barnext", IC_BARNEXT, 32, false, T("한 소절 앞으로 ( . )"))) jumpBar(+1);
    ImGui::EndDisabled();
    ImGui::SameLine(0, px(16)); ImGui::SetCursorPosY(rowY + px(8));
    // 탐색 바
    const ImVec2 sp(ImGui::GetCursorScreenPos().x, ImGui::GetCursorScreenPos().y + px(2) - px(14) + px(16) - px(16));
    const float sw = ImGui::GetContentRegionAvail().x - px(110);
    ImGui::InvisibleButton("seek", ImVec2(sw, px(32)));
    static bool dragging = false; static float dragN = 0;
    const bool hov = ImGui::IsItemHovered();
    float n = s.lenSec > 0 ? (float)(s.posSec / s.lenSec) : 0.0f;
    if (ImGui::IsItemActive()) { dragging = true; dragN = std::clamp((ImGui::GetIO().MousePos.x - sp.x) / sw, 0.0f, 1.0f); }
    if (dragging && !ImGui::IsItemActive()) { dragging = false; if (s.loaded) act::seek(dragN * s.lenSec); }
    if (dragging) n = dragN;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float y = sp.y + px(16);
    dl->AddRectFilled(ImVec2(sp.x, y - px(2)), ImVec2(sp.x + sw, y + px(2)), C_LINE, px(2));
    if (s.loaded && s.procProgress < 0.999f && s.tempo > 0) {  // 키/템포 처리 진행 (회색)
        dl->AddRectFilled(ImVec2(sp.x, y - px(2)), ImVec2(sp.x + sw * s.procProgress, y + px(2)), C_FAINT, px(2));
    }
    dl->AddRectFilled(ImVec2(sp.x, y - px(2)), ImVec2(sp.x + sw * n, y + px(2)), C_WHITE, px(2));
    if (hov || dragging) dl->AddCircleFilled(ImVec2(sp.x + sw * n, y), px(7), C_WHITE);
    {
        FontScope f(F, 12.5f);
        std::string tt = fmtTime(n * s.lenSec) + " / " + fmtTime(s.lenSec);
        dl->AddText(ImVec2(sp.x + sw + px(14), y - px(8)), C_DIM, tt.c_str());
    }
    // 정보 + MR 조절
    ImGui::SetCursorPos(ImVec2(px(18), px(82)));
    {
        FontScope f(F, 12.5f);
        char info[256];
        if (s.analyzed) {
            const int kr = ((s.keyRoot + s.mrKey) % 12 + 12) % 12;
            snprintf(info, sizeof info, T("BPM %.0f   ·   키 %s %s%s"), s.bpm * s.tempo, noteName(kr), s.keyMinor ? "minor" : "major",
                     s.mrKey ? (s.mrKey > 0 ? T("  (원곡 +") : T("  (원곡 ")) : "");
            std::string str = info;
            if (s.mrKey) { char k[256]; snprintf(k, sizeof k, "%d)", s.mrKey); str += k; }
            TextCol(C_DIM, "%s", str.c_str());
        } else TextCol(C_FAINT, "%s", s.loaded ? T("분석 중…") : T("곡 정보 없음"));
        if (s.starved) { ImGui::SameLine(0, px(16)); TextCol(C_WHITE, T("처리 중…")); }
    }
    ImGui::SetCursorPos(ImVec2(px(18), px(116)));
    ImGui::BeginGroup();
    Label(T("MR 키")); int k = s.mrKey;
    if (Stepper("mrkey", &k, -12, 12, "%+d", 58)) act::setKeyTempo(k, s.tempo);
    ImGui::EndGroup();
    ImGui::SameLine(0, px(26));
    ImGui::BeginGroup();
    Label(T("템포"));
    {
        int tp = (int)std::lround(s.tempo * 100);
        ImGui::PushID("tempo");
        bool ch = false;
        if (IconButton("m", IC_MINUS, 32)) { tp = std::max(50, tp - 5); ch = true; }
        ImGui::SameLine(0, px(4));
        char b[256]; snprintf(b, sizeof b, "%d%%", tp);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        { FontScope f(FB, 20.0f); const ImVec2 ts = ImGui::CalcTextSize(b); dl->AddText(ImVec2(p.x + (px(70) - ts.x) / 2, p.y + (px(32) - ts.y) / 2), C_WHITE, b); }
        ImGui::InvisibleButton("##v", ImVec2(px(70), px(32)));
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) { tp = 100; ch = true; }
        ImGui::SameLine(0, px(4));
        if (IconButton("p", IC_PLUS, 32)) { tp = std::min(150, tp + 5); ch = true; }
        ImGui::PopID();
        if (ch) act::setKeyTempo(s.mrKey, tp / 100.0f);
    }
    ImGui::EndGroup();
    // 볼륨 노브는 오른쪽 정렬
    {
        const float kw = std::max(px(54 + 22), px(78));
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - kw * 2 - px(4));
        ImGui::SetCursorPosY(px(84));
        float v = g.p.mrDb.load(); if (Knob(T("반주"), &v, -40, 6, -6, "%.0f dB", false, 1.0f, 46)) g.p.mrDb = v;
        ImGui::SameLine(0, px(4)); ImGui::SetCursorPosY(px(84));
        v = g.p.voiceDb.load(); if (Knob(T("내 목소리"), &v, -30, 12, 0, "%.0f dB", false, 1.0f, 46)) g.p.voiceDb = v;
    }
    EndCard();
}

static void PageKaraoke(float w, float h) {
    const float gap = px(16), rightW = std::max(px(320), w * 0.27f), mainW = w - rightW - gap;
    ImGui::BeginGroup();
    {
        const float transH = px(206);
        const float stageH = h - transH - gap;
        { const ImVec2 p = ImGui::GetCursorScreenPos(); gStageRect = ImVec4(p.x, p.y, p.x + mainW, p.y + stageH); }
        BeginCard("##stage", mainW, stageH);
        const float barH = px(44);
        ImGui::SetCursorPos(ImVec2(px(12), px(12)));
        {   // 노래방 모드 (전체 화면 노래방) · 음정 그래프 켜기/끄기
            FontScope fb(FB, 13.0f);
            if (Button(T("노래방 모드  F11"), true, 0, 28)) act::setTjMode(true);
            ImGui::SameLine(0, px(16));
            const float ty0 = ImGui::GetCursorPosY();
            ImGui::SetCursorPosY(ty0 + px(3));
            bool pg = g.pitchGraphOn; if (Toggle("pitchgraph", &pg)) g.pitchGraphOn = pg;
            ImGui::SameLine(0, px(8)); ImGui::SetCursorPosY(ty0 + px(5));
            FontScope fr(F, 13.0f);
            const bool narrow = mainW < px(600);   // 화면 크기를 키워 자리가 좁으면 짧은 이름
            TextCol(g.pitchGraphOn ? C_TEXT : C_DIM, narrow ? T("그래프") : T("음정 그래프"));
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("노래방 화면 아래의 음정 그래프를 켜고 끕니다 (단축키 G)"));
            auto tog = [&](const char* id, bool& v, const char* label, const char* tip) {
                ImGui::SameLine(0, px(20)); ImGui::SetCursorPosY(ty0 + px(3));
                bool b = v; if (Toggle(id, &b)) { v = b; }
                ImGui::SameLine(0, px(8)); ImGui::SetCursorPosY(ty0 + px(5));
                TextCol(v ? C_TEXT : C_DIM, "%s", label);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
            };
            tog("klyrics", g.kLyrics, narrow ? T("가사") : T("싱크 가사"), T("가사 화면에 싱크 가사를 보이거나 숨깁니다 (단축키 L)\n노래방 모드는 노래방 모드 화면의 '가사' 버튼으로 따로 정해요"));
            tog("kvideo", g.kVideo, narrow ? T("영상") : T("유튜브 영상"), T("가사 화면 뒤에 이 곡의 유튜브 영상을 노래에 맞춰 소리 없이 틉니다 (단축키 Y)\n영상이 없는 곡은 받아 오고, FFmpeg가 있어야 재생돼요"));
        }
        ImGui::SetCursorPos(ImVec2(px(12), px(12) + px(28) + px(8)));
        const float topY = ImGui::GetCursorPosY();
        const ImVec2 avail(mainW - px(24), stageH - topY - px(12) - barH);
        const ImVec2 o = ImGui::GetCursorScreenPos();
        ImDrawList* sdl = ImGui::GetWindowDrawList();
        const bool graph = g.pitchGraphOn;
        if (!g.song.loaded) {
            if (graph) PitchGraph(avail, true);
            else { sdl->AddRectFilled(o, ImVec2(o.x + avail.x, o.y + avail.y), C_SCREEN, px(12)); ImGui::Dummy(avail); }
            const ImVec2 p = ImGui::GetItemRectMin();
            FontScope f(FB, 22.0f);
            const char* t = g.song.loading ? g.song.loadMsg.c_str() : T("노래할 곡을 골라 주세요");
            ImVec2 ts = ImGui::CalcTextSize(t);
            sdl->AddText(ImVec2(p.x + (avail.x - ts.x) / 2, p.y + avail.y / 2 - px(30)), C_WHITE, t);
            FontScope f2(F, 13.5f);
            const char* t2 = T("오른쪽 예약 목록에 유튜브 링크를 붙여넣거나, 음악 파일을 추가하세요");
            ts = ImGui::CalcTextSize(t2);
            sdl->AddText(ImVec2(p.x + (avail.x - ts.x) / 2, p.y + avail.y / 2 + px(6)), C_DIM, t2);
        } else {
            // 가사 화면: 위 가사, 아래 음정 그래프
            const float lyrH = graph ? avail.y * 0.68f : avail.y;
            const ImVec2 la = o, lb(o.x + avail.x, o.y + lyrH);
            g.lyricsPanelVisible = true;
            const bool wantVid = g.kVideo || g.songMV;   // '뮤직 비디오' 곡은 스위치와 상관없이 영상
            const bool vid = wantVid && g.bgVid.tex && g.bgVid.w > 0 && g.bgVid.h > 0;
            if (vid) {   // 유튜브 영상: 잘리지 않게 화면 안에 맞춤 (남는 곳은 검게)
                sdl->AddRectFilled(la, lb, IM_COL32(0, 0, 0, 255), px(12));
                const float k = std::min(avail.x / g.bgVid.w, lyrH / g.bgVid.h), dw = g.bgVid.w * k, dh = g.bgVid.h * k;
                const ImVec2 p0(la.x + (avail.x - dw) / 2, la.y + (lyrH - dh) / 2), p1(p0.x + dw, p0.y + dh);
                if (dw >= avail.x - 1 && dh >= lyrH - 1) sdl->AddImageRounded(ImTextureRef((ImTextureID)g.bgVid.tex), p0, p1, ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, px(12));
                else sdl->AddImage(ImTextureRef((ImTextureID)g.bgVid.tex), p0, p1);
            } else sdl->AddRectFilled(la, lb, IM_COL32(14, 14, 16, 255), px(12));
            const bool guideHere = g.kLyrics;
            if (g.kLyrics) DrawLyrics(la, lb, vid);
            else if (!vid) {   // 가사를 껐고 영상도 없으면: 빈 화면에 안내
                ImU32 t0, t1; styleBg(g.lyrics.style, t0, t1);
                sdl->AddRectFilledMultiColor(la, lb, t0, t0, t1, t1);
                FontScope f(F, 14.0f);
                const char* tx = T("싱크 가사를 숨겼어요  ·  L 키로 다시 보기");
                const ImVec2 ts = ImGui::CalcTextSize(tx);
                sdl->AddText(ImVec2(la.x + (avail.x - ts.x) / 2, la.y + (lyrH - ts.y) / 2), C_DIM, tx);
            }
            ImGui::Dummy(ImVec2(avail.x, lyrH));
            if (wantVid && !vid) {   // 영상이 아직 없으면 까닭 (+ FFmpeg 설치 버튼)
                const ImVec2 save = ImGui::GetCursorScreenPos();
                FontScope f(F, 12.5f);
                const std::string msg = !g.ffmpegFound ? std::string(g.ffBusy ? g.ffMsg : T("영상을 틀려면 FFmpeg가 필요해요")) : (g.bgVid.status.empty() ? std::string(T("영상 준비 중…")) : g.bgVid.status);
                const ImVec2 ts = ImGui::CalcTextSize(msg.c_str());
                const float bw = (!g.ffmpegFound && !g.ffBusy) ? px(104) : 0.0f, ph = px(34);
                const float pw = ts.x + px(24) + (bw > 0 ? bw + px(8) : 0);
                const ImVec2 p0(lb.x - px(12) - pw, la.y + px(12));
                sdl->AddRectFilled(p0, ImVec2(p0.x + pw, p0.y + ph), IM_COL32(0, 0, 0, 150), ph / 2);
                sdl->AddText(ImVec2(p0.x + px(12), p0.y + (ph - ts.y) / 2), IM_COL32(225, 225, 235, 230), msg.c_str());
                if (bw > 0) {
                    ImGui::SetCursorScreenPos(ImVec2(p0.x + px(12) + ts.x + px(8), p0.y + px(3)));
                    if (Button(T("FFmpeg 설치"), true, 104, 28)) act::installFfmpeg();
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("영상 코덱 FFmpeg (약 100MB)를 받아 설치합니다"));
                }
                RestoreCursor(save);
            }
            if (guideHere) SyncGuideCard(la.x + avail.x / 2, la.y + px(8), avail.x - px(16));
            if (graph) { ImGui::SetCursorPosX(px(12)); PitchGraph(ImVec2(avail.x, avail.y - lyrH - px(8)), true); }
        }
        ImGui::SetCursorPos(ImVec2(px(12), stageH - px(12) - barH + px(8)));
        LyricsBar();
        EndCard();
        ImGui::Dummy(ImVec2(0, gap - ImGui::GetStyle().ItemSpacing.y));
        TransportCard(mainW, transH);
    }
    ImGui::EndGroup();
    ImGui::SameLine(0, gap);
    ImGui::BeginGroup();
    const float scoreH = px(150);
    QueuePanel(rightW, h - scoreH - gap);
    ImGui::Dummy(ImVec2(0, gap - ImGui::GetStyle().ItemSpacing.y));
    ScorePanel(rightW, scoreH);
    ImGui::EndGroup();
}

// ====================================================================== 페이지: 보컬
static float biquadMagDb(const Biquad& b, float f, float sr) {
    const std::complex<float> z = std::polar(1.0f, -kTwoPi * f / sr), z2 = z * z;
    const std::complex<float> num = b.b0 + b.b1 * z + b.b2 * z2, den = 1.0f + b.a1 * z + b.a2 * z2;
    return 20.0f * std::log10(std::abs(num / den) + 1e-9f);
}
static void EqCurve(ImVec2 size) {
    const float sr = (float)g.st.sr;
    Biquad bq[5];
    bq[0].setLowShelf(sr, g.p.eqLowHz, g.p.eqLowDb); bq[1].setPeak(sr, g.p.eqMidHz, g.p.eqMidQ, g.p.eqMidDb);
    bq[2].setHighShelf(sr, g.p.eqHighHz, g.p.eqHighDb); bq[3].setPeak(sr, 3600.0f, 0.9f, g.p.presence * 9.0f);
    bq[4].setHighpass(sr, g.p.hpfHz);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos(), q(p.x + size.x, p.y + size.y);
    dl->AddRectFilled(p, q, C_SCREEN, px(10));
    for (float f : {100.0f, 1000.0f, 10000.0f}) {
        const float x = p.x + std::log(f / 20.0f) / std::log(1000.0f) * size.x;
        dl->AddLine(ImVec2(x, p.y), ImVec2(x, q.y), alpha2(C_GRID, 10));
        FontScope fs(F, 10.5f);
        dl->AddText(ImVec2(x + px(4), q.y - px(16)), C_FAINT, f >= 1000 ? (f >= 10000 ? "10k" : "1k") : "100");
    }
    dl->AddLine(ImVec2(p.x, (p.y + q.y) / 2), ImVec2(q.x, (p.y + q.y) / 2), alpha2(C_GRID, 18));
    std::vector<ImVec2> pts;
    for (int i = 0; i <= 120; ++i) {
        const float f = 20.0f * std::pow(1000.0f, i / 120.0f);
        float db = 0; for (int k = 0; k < 5; ++k) if (k < 4 ? g.p.eqOn.load() : true) db += biquadMagDb(bq[k], f, sr);
        pts.push_back(ImVec2(p.x + size.x * i / 120.0f, (p.y + q.y) / 2 - std::clamp(db, -15.0f, 15.0f) / 15.0f * size.y * 0.45f));
    }
    dl->AddPolyline(pts.data(), (int)pts.size(), C_WHITE, 0, px(2));
    ImGui::Dummy(size);
}

static void PageVocal(float w, float h) {
    (void)h;
    Cols c(3);
    const float r1 = px(300), r2 = px(262);
    // 입력
    BeginCard(T("입력"), c.width(), r1, nullptr, T("마이크"));
    Knob(T("입력 게인"), g.p.inputGainDb, -24, 24, 0, "%+.0f dB"); KnobGap();
    Knob(T("저역 컷"), g.p.hpfHz, 20, 300, 90, "%.0f Hz", true); KnobGap();
    Knob(T("게이트"), g.p.gateThreshDb, -80, -20, -50, "%.0f dB");
    ImGui::Dummy(ImVec2(0, px(6)));
    ToggleRow(T("노이즈 게이트"), g.p.gateOn);
    Label(T("입력 레벨")); HMeter(g.st.inPk, (c.width() - px(36)) / S, 5);
    EndCard(); c.next();
    // EQ
    BeginCard("EQ", c.width(2), r1, &g.p.eqOn, T("3밴드 + 프레즌스"));
    {
        const float cw = ImGui::GetContentRegionAvail().x;
        ImGui::BeginGroup();
        Knob(T("저음"), g.p.eqLowDb, -12, 12, 0, "%+.1f dB"); KnobGap();
        Knob(T("중음"), g.p.eqMidDb, -12, 12, 0, "%+.1f dB"); KnobGap();
        Knob(T("중음 위치"), g.p.eqMidHz, 200, 5000, 1200, "%.0f Hz", true); KnobGap();
        Knob(T("고음"), g.p.eqHighDb, -12, 12, 0, "%+.1f dB"); KnobGap();
        Knob(T("프레즌스"), g.p.presence, 0, 1, 0.35f, "%.0f%%", false, 100);
        ImGui::Dummy(ImVec2(0, px(4)));
        EqCurve(ImVec2(cw, px(118)));
        ImGui::EndGroup();
    }
    EndCard(); c.next(2);
    // 컴프레서
    BeginCard(T("컴프레서"), c.width(), r2, &g.p.compOn, T("볼륨 고르게"));
    Knob(T("임계값"), g.p.compThreshDb, -50, 0, -22, "%.0f dB"); KnobGap();
    Knob(T("비율"), g.p.compRatio, 1, 12, 3, "%.1f:1", true); KnobGap();
    Knob(T("메이크업"), g.p.compMakeupDb, 0, 18, 4, "%+.0f dB");
    Knob(T("어택"), g.p.compAttackMs, 0.5f, 60, 6, "%.1f ms", true); KnobGap();
    Knob(T("릴리즈"), g.p.compReleaseMs, 20, 600, 140, "%.0f ms", true);
    ImGui::SameLine(0, px(16));
    ImGui::BeginGroup(); ImGui::Dummy(ImVec2(0, px(28))); GrMeter(T("감소"), g.st.compGr, 20); ImGui::EndGroup();
    EndCard(); c.next();
    // 디에서
    BeginCard(T("디에서"), c.width(), r2, &g.p.deessOn, T("치찰음 줄이기"));
    Knob(T("주파수"), g.p.deessFreq, 3000, 11000, 6500, "%.0f Hz", true); KnobGap();
    Knob(T("임계값"), g.p.deessThreshDb, -60, -6, -32, "%.0f dB"); KnobGap();
    Knob(T("최대 감소"), g.p.deessMaxDb, 2, 20, 9, "%.0f dB");
    ImGui::Dummy(ImVec2(0, px(10)));
    GrMeter(T("치찰음 감소"), g.st.deessGr, 20);
    { FontScope f(F, 12.0f); TextCol(C_FAINT, T("'스', '츠' 소리가 날카로울 때 임계값을 내리세요")); }
    EndCard(); c.next();
    // 하울링
    BeginCard(T("하울링 억제"), c.width(), r2, &g.p.howlOn, T("스피커 사용 시"));
    Knob(T("감도"), g.p.howlSens, 0, 1, 0.5f, "%.0f%%", false, 100);
    ImGui::SameLine(0, px(16));
    ImGui::BeginGroup();
    Label(T("자동 노치"));
    int active = 0;
    if (g.voice) for (auto& n : g.voice->howl.info) {
        const float f = n.freq.load(), d = n.depth.load();
        if (f <= 0) continue;
        ++active;
        FontScope fs(F, 12.0f);
        TextCol(C_TEXT, "%5.0f Hz", f); ImGui::SameLine(px(70) + ImGui::GetCursorPosX() - ImGui::GetCursorPosX());
        ImGui::SameLine(); TextCol(C_DIM, "-%.0f dB", d);
    }
    if (!active) { FontScope fs(F, 12.0f); TextCol(C_FAINT, g.p.howlOn.load() ? T("감지된 하울링 없음") : T("꺼짐")); }
    ImGui::EndGroup();
    ImGui::SetCursorPosY(r2 - px(16) - px(30));
    if (Button(T("노치 초기화"), false, 0, 30)) act::resetHowl();
    EndCard();
}

// ====================================================================== 페이지: 공간
static void PageSpace(float w, float h) {
    (void)w; (void)h;
    Cols c(2);
    BeginCard(T("리버브"), c.width(), px(300), &g.p.reverbOn, T("공간의 울림"));
    {
        static const char* names[RV_COUNT];
        for (int i = 0; i < RV_COUNT; ++i) names[i] = reverbTypeName(i);
        Segmented("rvtype", g.p.reverbType, names, RV_COUNT);
        ImGui::Dummy(ImVec2(0, px(4)));
        Knob(T("양"), g.p.reverbMix, 0, 1, 0.28f, "%.0f%%", false, 100); KnobGap();
        Knob(T("길이"), g.p.reverbDecay, 0.3f, 2.5f, 1.0f, "×%.2f", true); KnobGap();
        Knob(T("밝기"), g.p.reverbBright, 0, 1, 0.5f, "%.0f%%", false, 100); KnobGap();
        Knob(T("프리딜레이"), g.p.reverbPreDelayMs, 0, 120, 20, "%.0f ms");
        const char* desc[RV_COUNT] = {T("작은 방 · 짧고 가까운 울림"), T("녹음실 체임버 · 따뜻한 중간 울림"), T("공연장 · 넓고 부드러운 잔향"),
                                             T("플레이트 · 밝고 촘촘한 보컬용 잔향"), T("대성당 · 아주 길고 웅장한 잔향"), T("기존 KaraEnv 리버브 (Freeverb)")};
        ImGui::Dummy(ImVec2(0, px(2)));
        FontScope f(F, 12.0f); TextCol(C_FAINT, "%s", desc[std::clamp(g.p.reverbType.load(), 0, RV_COUNT - 1)]);
    }
    EndCard(); c.next();
    BeginCard(T("에코"), c.width(), px(300), &g.p.echoOn, T("메아리"));
    {
        Knob(T("양"), g.p.echoMix, 0, 1, 0.22f, "%.0f%%", false, 100); KnobGap();
        Knob(T("반복"), g.p.echoFeedback, 0, 0.9f, 0.33f, "%.0f%%", false, 100); KnobGap();
        Knob(T("톤"), g.p.echoTone, 0, 1, 0.5f, "%.0f%%", false, 100); KnobGap();
        if (!g.p.echoSync.load()) Knob(T("시간"), g.p.echoTimeMs, 40, 1500, 260, "%.0f ms", true);
        else {
            ImGui::BeginGroup();
            const float t = 60000.0f / g.p.echoBpm.load() * echoDivBeats(g.p.echoDiv.load());
            ImGui::Dummy(ImVec2(0, px(10)));
            { FontScope f(FB, 22.0f); TextCol(C_WHITE, "%.0f", g.p.echoBpm.load()); }
            { FontScope f(F, 12.0f); TextCol(C_DIM, "BPM · %.0f ms", t); }
            ImGui::EndGroup();
        }
        ImGui::Dummy(ImVec2(0, px(2)));
        const float cw = ImGui::GetContentRegionAvail().x;
        ImGui::BeginGroup();
        bool sync = g.p.echoSync.load();
        if (Toggle("sync", &sync)) g.p.echoSync = sync;
        ImGui::SameLine(0, px(8)); TextCol(C_TEXT, T("박자 맞춤"));
        ImGui::SameLine(0, px(24));
        bool pp = g.p.echoPingPong.load(); if (Toggle("pp", &pp)) g.p.echoPingPong = pp;
        ImGui::SameLine(0, px(8)); TextCol(C_TEXT, T("핑퐁 (좌우)"));
        ImGui::EndGroup();
        ImGui::Dummy(ImVec2(0, px(4)));
        if (g.p.echoSync.load()) {
            static const char* divs[8]; for (int i = 0; i < 8; ++i) divs[i] = echoDivName(i);
            Segmented("div", g.p.echoDiv, divs, 8, cw / S);
            if (Button(T("탭"), true, 64, 32)) act::tapTempo();
            ImGui::SameLine(0, px(8));
            if (Button(g.song.analyzed ? T("곡 BPM 사용") : T("곡 BPM 없음"), false, 0, 32) && g.song.analyzed) g.p.echoBpm = g.song.bpm * g.song.tempo;
            ImGui::SameLine(0, px(8));
            float bpm = g.p.echoBpm.load();
            ImGui::SetNextItemWidth(px(120));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(10), px(7)));
            if (ImGui::DragFloat("##bpm", &bpm, 0.2f, 40, 240, "%.1f BPM")) g.p.echoBpm = bpm;
            ImGui::PopStyleVar();
        } else {
            FontScope f(F, 12.0f); TextCol(C_FAINT, T("박자 맞춤을 켜면 곡 BPM이나 탭 템포에 맞춰 에코 간격이 정해집니다"));
        }
    }
    EndCard(); c.next();
    BeginCard(T("더블러 / 코러스"), c.width(), px(232), nullptr, T("목소리를 두껍게"));
    {
        const char* modes[] = {T("끔"), T("더블러"), T("코러스")};
        Segmented("mod", g.p.modMode, modes, 3, 300);
        Knob(T("양"), g.p.modMix, 0, 1, 0.35f, "%.0f%%", false, 100); KnobGap();
        Knob(T("깊이"), g.p.modDepth, 0, 1, 0.5f, "%.0f%%", false, 100); KnobGap();
        Knob(T("속도"), g.p.modRate, 0, 1, 0.4f, "%.0f%%", false, 100);
    }
    EndCard(); c.next();
    BeginCard(T("출력"), c.width(), px(232), nullptr, T("최종 볼륨"));
    {
        Knob(T("내 목소리"), g.p.voiceDb, -30, 12, 0, "%+.0f dB"); KnobGap();
        Knob(T("반주"), g.p.mrDb, -40, 6, -6, "%+.0f dB");
        ImGui::SameLine(0, px(20));
        ImGui::BeginGroup();
        ImGui::Dummy(ImVec2(0, px(8)));
        Label(T("목소리")); HMeter(g.st.voicePk, 200, 5);
        ImGui::Dummy(ImVec2(0, px(4)));
        Label(T("전체 출력")); HMeter(g.st.outPk, 200, 5);
        ImGui::EndGroup();
    }
    EndCard();
}

// ====================================================================== 페이지: 피치
static void PagePitch(float w, float h) {
    (void)w; (void)h;
    Cols c(2);
    const bool shifting = std::fabs(g.p.keyShift.load()) > 0.01f || g.p.autotuneOn.load();
    BeginCard(T("내 목소리 키"), c.width(), px(268), nullptr, T("반음 단위"));
    {
        int k = (int)std::lround(g.p.keyShift.load());
        if (Stepper("vkey", &k, -12, 12, "%+d", 90)) g.p.keyShift = (float)k;
        ImGui::SameLine(0, px(18));
        ImGui::BeginGroup();
        ImGui::Dummy(ImVec2(0, px(2)));
        if (Button(T("원래 목소리로"), false, 0, 30)) g.p.keyShift = 0.0f;
        ImGui::EndGroup();
        ImGui::Dummy(ImVec2(0, px(10)));
        FontScope f(F, 12.5f);
        if (shifting) TextCol(C_TEXT, T("피치 처리 지연 +%.1f ms  (원음 대신 보정된 목소리를 내보냄)"), g.voice ? g.voice->shiftLatencyMs.load() : 12.0f);
        else TextCol(C_DIM, T("0이면 원음 그대로 (추가 지연 없음)"));
        TextCol(C_FAINT, T("화음만 켜면 원음은 지연 없이 나가고 화음만 살짝 늦습니다"));
        ImGui::Dummy(ImVec2(0, px(6)));
        Label(T("품질 ↔ 지연 (그레인 길이)"));
        float wms = g.p.shiftWindowMs.load();
        if (SliderOut("##win", &wms, 12, 50, "%.0f ms", ImGui::GetContentRegionAvail().x)) g.p.shiftWindowMs = wms;
    }
    EndCard(); c.next();
    // 튜너
    BeginCard(T("튜너"), c.width(), px(268), nullptr, T("지금 부르는 음"));
    {
        const float m = g.voice ? g.voice->meters.lastMidi.load() : 0.0f;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 p = ImGui::GetCursorScreenPos(); const float cw = ImGui::GetContentRegionAvail().x;
        const int n = (int)std::lround(m);
        const float cents = m > 0 ? (m - n) * 100.0f : 0.0f;
        { FontScope f(FB, 46.0f); const char* t = m > 0 ? noteLabel(m).c_str() : "—"; std::string s = m > 0 ? noteLabel(m) : "—";
          dl->AddText(ImVec2(p.x, p.y), m > 0 ? C_WHITE : C_FAINT, s.c_str()); (void)t; }
        { FontScope f(F, 13.0f); char b[256]; snprintf(b, sizeof b, m > 0 ? T("%+.0f 센트") : T("소리 없음"), cents); dl->AddText(ImVec2(p.x + px(2), p.y + px(58)), C_DIM, b); }
        const float gx = p.x + px(150), gw = cw - px(150), gy = p.y + px(40);
        dl->AddLine(ImVec2(gx, gy), ImVec2(gx + gw, gy), C_LINE, px(2));
        for (int i = -2; i <= 2; ++i) { const float x = gx + gw / 2 + i * gw / 4; dl->AddLine(ImVec2(x, gy - px(i == 0 ? 14 : 6)), ImVec2(x, gy + px(i == 0 ? 14 : 6)), i == 0 ? C_DIM : C_LINE, px(1.5f)); }
        if (m > 0) { const float x = gx + gw / 2 + std::clamp(cents / 50.0f, -1.0f, 1.0f) * gw / 2; dl->AddCircleFilled(ImVec2(x, gy), px(8), C_WHITE); }
        { FontScope f(F, 11.0f); dl->AddText(ImVec2(gx - px(4), gy + px(18)), C_FAINT, "-50"); dl->AddText(ImVec2(gx + gw - px(18), gy + px(18)), C_FAINT, "+50"); }
        ImGui::Dummy(ImVec2(cw, px(78)));
        PitchGraph(ImVec2(cw, ImGui::GetContentRegionAvail().y - px(2)), false);
    }
    EndCard(); c.next();
    // 오토튠
    BeginCard(T("오토튠"), c.width(), px(320), &g.p.autotuneOn, T("음정 자동 보정"));
    {
        Knob(T("보정 속도"), g.p.atSpeed, 0, 1, 0.35f, "%.0f%%", false, 100); KnobGap();
        Knob(T("보정 강도"), g.p.atAmount, 0, 1, 1.0f, "%.0f%%", false, 100);
        ImGui::SameLine(0, px(14));
        ImGui::BeginGroup(); ImGui::Dummy(ImVec2(0, px(14)));
        { FontScope f(F, 12.0f); TextCol(C_DIM, T("속도 0%% = 로봇 효과")); TextCol(C_DIM, T("속도 높을수록 자연스럽게")); }
        ImGui::EndGroup();
        ImGui::Dummy(ImVec2(0, px(4)));
        ToggleRow(T("스케일 자동 (곡 조성 따라감)"), g.p.scaleAuto, "scaleauto");
        if (g.p.scaleAuto.load()) {
            FontScope f2(F, 12.5f);
            if (g.song.analyzed) TextCol(C_TEXT, T("현재: %s %s"), noteName(((g.song.keyRoot + g.song.mrKey) % 12 + 12) % 12), g.song.keyMinor ? "minor" : "major");
            else TextCol(C_FAINT, T("곡이 없으면 아래 수동 스케일을 사용합니다"));
        }
        static const char* roots[12]; for (int i = 0; i < 12; ++i) roots[i] = noteName(i);
        Segmented("root", g.p.scaleRoot, roots, 12);
        const char* types[] = {T("장조"), T("단조"), T("반음계")};
        Segmented("stype", g.p.scaleType, types, 3, 260);
    }
    EndCard(); c.next();
    // 화음
    BeginCard(T("화음"), c.width(), px(320), &g.p.harmOn, T("자동 하모니"));
    {
        auto voice = [&](const char* name, AB& on, AI& iv, AF& db, const char* id) {
            ImGui::PushID(id);
            ImGui::BeginGroup();
            bool o = on.load(); if (Toggle("on", &o)) on = o;
            ImGui::SameLine(0, px(10)); { FontScope f(FB, 14.0f); TextCol(o ? C_TEXT : C_DIM, "%s", name); }
            ImGui::Dummy(ImVec2(0, px(2)));
            std::vector<std::string> ivs; for (int i = 0; i < harmIntervalCount(); ++i) ivs.push_back(harmIntervalName(i));
            int sel = iv.load();
            if (Combo("##iv", &sel, ivs, px(190))) iv = sel;
            ImGui::EndGroup();
            ImGui::SameLine(0, px(16));
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() - px(6));
            Knob(T("볼륨"), db, -30, 0, -6, "%.0f dB");
            ImGui::PopID();
        };
        voice(T("화음 1"), g.p.harm1On, g.p.harm1Interval, g.p.harm1Db, "h1");
        Separator();
        voice(T("화음 2"), g.p.harm2On, g.p.harm2Interval, g.p.harm2Db, "h2");
        FontScope f(F, 12.0f);
        TextCol(C_FAINT, T("'스케일' 화음은 곡 조성 안에서 3도·5도를 골라 자연스럽습니다"));
    }
    EndCard();
}

// ====================================================================== 페이지: 녹음
static void PageRecord(float w, float h) {
    (void)w;
    Cols c(2);
    BeginCard(T("녹음"), c.width(), px(300), nullptr, T("믹스 + 보컬 분리 WAV"));
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float R = px(46);
        ImGui::InvisibleButton("recbtn", ImVec2(R * 2, R * 2));
        const bool hov = ImGui::IsItemHovered();
        if (ImGui::IsItemClicked()) act::toggleRecord();
        const ImVec2 cc(p.x + R, p.y + R);
        dl->AddCircle(cc, R, hov ? C_WHITE : C_FAINT, 64, px(2));
        if (g.recording) {
            const float pulse = 0.5f + 0.5f * std::sin((float)act::now() * 4.0f);
            dl->AddCircle(cc, R + px(4) + pulse * px(4), alpha(C_WHITE, 0.25f * (1 - pulse)), 64, px(2));
            dl->AddRectFilled(ImVec2(cc.x - px(14), cc.y - px(14)), ImVec2(cc.x + px(14), cc.y + px(14)), C_WHITE, px(4));
        } else dl->AddCircleFilled(cc, R * 0.55f, C_WHITE, 48);
        ImGui::SameLine(0, px(24));
        ImGui::BeginGroup();
        ImGui::Dummy(ImVec2(0, px(10)));
        { FontScope f(FB, 34.0f); TextCol(g.recording ? C_WHITE : C_FAINT, "%s", fmtTime(g.recSec).c_str()); }
        { FontScope f(F, 13.0f); TextCol(C_DIM, "%s", g.recording ? T("녹음 중 · 다시 누르면 저장") : T("누르면 녹음 시작")); }
        ImGui::EndGroup();
        ImGui::Dummy(ImVec2(0, px(14)));
        bool ar = g.autoRecord; ImGui::BeginGroup();
        if (Toggle("autorec", &ar)) g.autoRecord = ar;
        ImGui::SameLine(0, px(10)); TextCol(C_TEXT, T("곡을 시작하면 자동 녹음"));
        ImGui::EndGroup();
        ImGui::Dummy(ImVec2(0, px(8)));
        Label(T("싱크 보정 (목소리가 반주보다 늦게 녹음되는 만큼 반주를 미룸)"));
        float sync = g.p.recSyncMs.load();
        bool autoSync = sync < 0;
        ImGui::BeginGroup();
        if (Toggle("autosync", &autoSync)) g.p.recSyncMs = autoSync ? -1.0f : (float)std::lround(g.st.estLatencyMs);
        ImGui::SameLine(0, px(10)); TextCol(C_TEXT, autoSync ? T("자동 (%.0f ms)") : T("수동"), g.st.estLatencyMs);
        ImGui::EndGroup();
        if (!autoSync) {
            if (SliderOut("##sync", &sync, 0, 200, "%.0f ms", ImGui::GetContentRegionAvail().x)) g.p.recSyncMs = sync;
        }
    }
    EndCard(); c.next();
    BeginCard(T("녹음 파일"), c.width(), std::max(px(300), h - px(6)), nullptr, T("Recordings 폴더"));
    {
        if (Button(T("폴더 열기"), false, 0, 30)) act::openRecFolder();
        ImGui::SameLine(0, px(8));
        if (Button(T("새로고침"), false, 0, 30)) act::refreshRecordings();
        ImGui::Dummy(ImVec2(0, px(6)));
        ImGui::BeginChild("recs", ImVec2(0, 0), 0, ImGuiWindowFlags_NoBackground);
        if (g.recordings.empty()) { FontScope f(F, 13.0f); TextCol(C_FAINT, T("아직 녹음이 없습니다")); }
        ImDrawList* dl = ImGui::GetWindowDrawList();
        for (size_t i = 0; i < g.recordings.size(); ++i) {
            const RecFile& r = g.recordings[i];
            ImGui::PushID((int)i);
            const ImVec2 a = ImGui::GetCursorScreenPos(); const float rw = ImGui::GetContentRegionAvail().x;
            ImGui::InvisibleButton("##r", ImVec2(rw, px(48)));
            const bool hov = ImGui::IsItemHovered();
            if (hov) dl->AddRectFilled(a, ImVec2(a.x + rw, a.y + px(48)), C_CARD2, px(10));
            DrawIcon(dl, IC_FILE, ImVec2(a.x + px(20), a.y + px(24)), px(9), C_DIM);
            { FontScope f(F, 13.0f); dl->AddText(ImVec2(a.x + px(40), a.y + px(7)), C_TEXT, r.name.c_str()); }
            { FontScope f(F, 11.5f); char b[256]; snprintf(b, sizeof b, "%s · %.1f MB", fmtTime(r.seconds).c_str(), r.bytes / 1048576.0);
              dl->AddText(ImVec2(a.x + px(40), a.y + px(27)), C_DIM, b); }
            if (hov) {
                const ImVec2 save = ImGui::GetCursorScreenPos();
                ImGui::SetCursorScreenPos(ImVec2(a.x + rw - px(40), a.y + px(8)));
                if (IconButton("pl", IC_PLAY, 32, false, T("재생"))) act::openRecording(r.path);
                RestoreCursor(save);
            }
            if (hov && ImGui::IsMouseDoubleClicked(0)) act::openRecording(r.path);
            ImGui::PopID();
        }
        ImGui::EndChild();
    }
    EndCard();
}

// ====================================================================== 페이지: 프리셋
static char gPresetName[256] = "";
static void PagePresets(float w, float h) {
    (void)w;
    const int n = act::builtinPresetCount();
    BeginCard(T("기본 프리셋"), ImGui::GetContentRegionAvail().x, px(262), nullptr, T("누르면 바로 적용"));
    {
        const int cols = 5;
        const float cw = (ImGui::GetContentRegionAvail().x - px(12) * (cols - 1)) / cols;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        for (int i = 0; i < n; ++i) {
            ImGui::PushID(i);
            const ImVec2 a = ImGui::GetCursorScreenPos();
            const bool sel = g.currentPreset == act::builtinPresetName(i);
            if (ImGui::InvisibleButton("##bp", ImVec2(cw, px(88)))) act::builtinPreset(i);
            const bool hov = ImGui::IsItemHovered();
            dl->AddRectFilled(a, ImVec2(a.x + cw, a.y + px(88)), sel ? C_WHITE : (hov ? C_CARD2 : C_CARDHOV), px(12));
            { FontScope f(FB, 15.0f); dl->AddText(ImVec2(a.x + px(14), a.y + px(14)), sel ? C_BLACK : C_TEXT, T(act::builtinPresetName(i))); }
            { FontScope f(F, 11.5f);
              // 설명 줄바꿈
              dl->AddText(nullptr, 0, ImVec2(a.x + px(14), a.y + px(42)), sel ? C_SELDESC : C_DIM, T(act::builtinPresetDesc(i)), nullptr, cw - px(28)); }
            ImGui::PopID();
            if ((i + 1) % cols != 0) ImGui::SameLine(0, px(12)); else ImGui::Dummy(ImVec2(0, px(4)));
        }
    }
    EndCard();
    ImGui::Dummy(ImVec2(0, px(4)));
    (void)h;
    BeginCard(T("내 프리셋"), ImGui::GetContentRegionAvail().x, std::max(px(240), ImGui::GetContentRegionAvail().y - px(4)), nullptr, T("보컬·공간·피치 설정 저장"));
    {
        ImGui::SetNextItemWidth(px(280));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(12), px(9)));
        const bool enter = ImGui::InputTextWithHint("##pname", T("새 프리셋 이름"), gPresetName, sizeof gPresetName, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::PopStyleVar();
        ImGui::SameLine(0, px(8));
        if ((Button(T("현재 설정 저장"), true, 0, 36) || enter) && gPresetName[0]) { act::savePreset(gPresetName); gPresetName[0] = 0; }
        ImGui::Dummy(ImVec2(0, px(8)));
        ImGui::BeginChild("plist", ImVec2(0, 0), 0, ImGuiWindowFlags_NoBackground);
        if (g.userPresets.empty()) { FontScope f(F, 13.0f); TextCol(C_FAINT, T("저장한 프리셋이 없습니다. 지금 설정에 이름을 붙여 저장해 보세요.")); }
        ImDrawList* dl = ImGui::GetWindowDrawList();
        std::string toLoad, toSave, toDel;
        for (auto& name : g.userPresets) {
            ImGui::PushID(name.c_str());
            const ImVec2 a = ImGui::GetCursorScreenPos(); const float rw = ImGui::GetContentRegionAvail().x;
            ImGui::InvisibleButton("##p", ImVec2(rw, px(46)));
            const bool hov = ImGui::IsItemHovered(), sel = g.currentPreset == name;
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) toLoad = name;
            if (sel || hov) dl->AddRectFilled(a, ImVec2(a.x + rw, a.y + px(46)), C_CARD2, px(10));
            if (sel) dl->AddRectFilled(ImVec2(a.x, a.y + px(12)), ImVec2(a.x + px(3), a.y + px(34)), C_WHITE, px(2));
            { FontScope f(F, 14.0f); dl->AddText(ImVec2(a.x + px(16), a.y + px(13)), C_TEXT, name.c_str()); }
            const ImVec2 save = ImGui::GetCursorScreenPos();
            ImGui::SetCursorScreenPos(ImVec2(a.x + rw - px(250), a.y + px(7)));
            if (Button(T("불러오기"), true, 76, 32)) toLoad = name;
            ImGui::SameLine(0, px(6)); if (Button(T("덮어쓰기"), false, 76, 32)) toSave = name;
            ImGui::SameLine(0, px(6)); if (Button(T("삭제"), false, 64, 32)) toDel = name;
            RestoreCursor(save);
            ImGui::PopID();
        }
        ImGui::EndChild();
        if (!toLoad.empty()) act::loadPreset(toLoad);
        if (!toSave.empty()) act::savePreset(toSave);
        if (!toDel.empty()) act::deletePreset(toDel);
    }
    EndCard();
}

// ====================================================================== 페이지: 설정
// 화면 크기 (UI 배율)
static const float kUiScales[] = {0.9f, 1.0f, 1.1f, 1.25f, 1.5f, 1.75f, 2.0f};
static const int kUiScaleN = 7;
static void setUiScale(float v) {
    g.uiScale = std::clamp(v, 0.9f, 2.0f);
    char b[256]; snprintf(b, sizeof b, T("화면 크기 %d%%"), (int)std::lround(g.uiScale * 100)); g.notify(b, 1.4);
}
static void stepUiScale(int dir) {
    int cur = 1; float best = 9;
    for (int i = 0; i < kUiScaleN; ++i) if (std::fabs(g.uiScale - kUiScales[i]) < best) { best = std::fabs(g.uiScale - kUiScales[i]); cur = i; }
    setUiScale(kUiScales[std::clamp(cur + dir, 0, kUiScaleN - 1)]);
}

namespace tjm { static void drawTjBackground(ImDrawList* dl, ImVec2 a, ImVec2 b, int bg, bool preview); }   // gui_tj.inl
// 노래방 모드 배경: 번호(저장값)와 보이는 차례. 8 내 사진, 9 내 동영상, 10 유튜브 영상, 11~14 는 나중에 더한 그린 배경
static const int kBgOrder[] = {0, 1, 2, 3, 4, 5, 6, 7, 11, 12, 13, 14, 15, 8, 9, 10};
static const int kBgCount = (int)(sizeof kBgOrder / sizeof kBgOrder[0]);
static const char* bgName(int id) {
    switch (id) {
        case 1: return T("별빛"); case 2: return T("레트로 그리드"); case 3: return T("보케"); case 4: return T("바다");
        case 5: return T("무대 조명"); case 6: return T("벚꽃"); case 7: return T("이퀄라이저"); case 8: return T("내 사진");
        case 9: return T("내 동영상"); case 10: return T("유튜브 영상"); case 11: return T("네온 시티"); case 12: return T("불꽃놀이");
        case 13: return T("비 오는 창가"); case 14: return T("오색 물결"); case 15: return T("랜덤"); default: return T("기본");
    }
}
// ====================================================================== 페이지: 리모컨 (같은 Wi-Fi 의 휴대폰·PC 브라우저)
namespace rmui {
struct UaInfo { std::string name; int kind = 0; };   // kind 0 PC · 1 휴대폰 · 2 태블릿
static std::string verAfter(const std::string& ua, const char* key, int parts = 1) {
    const size_t p = ua.find(key); if (p == std::string::npos) return {};
    std::string v; int dots = 0;
    for (size_t i = p + strlen(key); i < ua.size(); ++i) {
        const char c = ua[i];
        if (isdigit((unsigned char)c)) v += c;
        else if ((c == '.' || c == '_') && dots < parts - 1 && !v.empty()) { v += '.'; ++dots; }
        else break;
    }
    return v;
}
static UaInfo parseUa(const std::string& ua, const std::string& plat) {
    UaInfo u; std::string os, br;
    if (ua.find("iPhone") != std::string::npos) { os = "iPhone"; const std::string v = verAfter(ua, "OS ", 2); if (!v.empty()) os += " · iOS " + v; u.kind = 1; }
    else if (ua.find("iPad") != std::string::npos || (ua.find("Macintosh") != std::string::npos && plat.find("touch") != std::string::npos)) { os = "iPad"; u.kind = 2; }
    else if (ua.find("Android") != std::string::npos) { const std::string v = verAfter(ua, "Android ", 1); const bool mob = ua.find("Mobile") != std::string::npos; u.kind = mob ? 1 : 2; os = std::string(mob ? T("Android 휴대폰") : T("Android 태블릿")) + (v.empty() ? "" : " · " + v); }
    else if (ua.find("Windows NT") != std::string::npos) os = "Windows";
    else if (ua.find("CrOS") != std::string::npos) os = "ChromeOS";
    else if (ua.find("Mac OS X") != std::string::npos) os = "Mac";
    else if (ua.find("Linux") != std::string::npos) os = "Linux";
    else os = T("알 수 없는 기기");
    struct B { const char* key; const char* name; } bs[] = {{"SamsungBrowser/", "Samsung Internet"}, {"Whale/", "Whale"}, {"Edg/", "Edge"}, {"EdgA/", "Edge"}, {"OPR/", "Opera"},
                                                          {"CriOS/", "Chrome"}, {"FxiOS/", "Firefox"}, {"Firefox/", "Firefox"}, {"Chrome/", "Chrome"}, {"Version/", "Safari"}};
    for (auto& b : bs) if (ua.find(b.key) != std::string::npos) { br = b.name; const std::string v = verAfter(ua, b.key); if (!v.empty()) br += " " + v; break; }
    u.name = br.empty() ? os : os + " · " + br;
    return u;
}
static std::string helloVal(const std::string& h, const char* k) {
    const std::string n = std::string(k) + "=";
    size_t p = 0;
    while (p < h.size()) {
        size_t e = h.find('&', p); if (e == std::string::npos) e = h.size();
        if (h.compare(p, n.size(), n) == 0) {
            std::string v = h.substr(p + n.size(), e - p - n.size()), o;
            for (size_t i = 0; i < v.size(); ++i) { if (v[i] == '%' && i + 2 < v.size()) { o += (char)strtol(v.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; } else if (v[i] == '+') o += ' '; else o += v[i]; }
            return o;
        }
        p = e + 1;
    }
    return {};
}
static std::string ago(double sec) {   // "12초" · "3분" · "1시간 5분"
    sec = std::max(0.0, sec);
    if (sec < 60) return trf("%d초", (int)sec);
    if (sec < 3600) return trf("%d분", (int)(sec / 60));
    return trf("%d시간 %d분", (int)(sec / 3600), (int)((long long)sec % 3600 / 60));
}
static void deviceIcon(ImDrawList* dl, ImVec2 c, float r, int kind, ImU32 col) {
    const float th = std::max(1.0f, px(1.6f));
    if (kind == 1) { dl->AddRect(ImVec2(c.x - r * 0.5f, c.y - r * 0.9f), ImVec2(c.x + r * 0.5f, c.y + r * 0.9f), col, r * 0.2f, 0, th); dl->AddLine(ImVec2(c.x - r * 0.15f, c.y + r * 0.62f), ImVec2(c.x + r * 0.15f, c.y + r * 0.62f), col, th); }
    else if (kind == 2) { dl->AddRect(ImVec2(c.x - r * 0.72f, c.y - r * 0.9f), ImVec2(c.x + r * 0.72f, c.y + r * 0.9f), col, r * 0.16f, 0, th); dl->AddCircleFilled(ImVec2(c.x, c.y + r * 0.68f), r * 0.07f, col); }
    else { dl->AddRect(ImVec2(c.x - r * 0.9f, c.y - r * 0.66f), ImVec2(c.x + r * 0.9f, c.y + r * 0.42f), col, r * 0.12f, 0, th); dl->AddLine(ImVec2(c.x - r * 0.35f, c.y + r * 0.82f), ImVec2(c.x + r * 0.35f, c.y + r * 0.82f), col, th); dl->AddLine(ImVec2(c.x, c.y + r * 0.42f), ImVec2(c.x, c.y + r * 0.82f), col, th); }
}
}  // namespace rmui

static int gAdminAsk = -1; static std::string gAdminAskName;   // 관리자 권한 확인 창 (기기 id)
static void PageRemote(float w, float h) {
    (void)w; (void)h;
    Cols c(3);
    static float topNeed = 0, devNeed = 0;
    const float topH = std::max(topNeed, px(320));
    // 연결
    BeginCard(T("연결"), c.width(2), topH, nullptr, T("같은 Wi-Fi(공유기)에 있는 기기만 접속할 수 있어요"));
    {
        const float tw = ImGui::GetContentRegionAvail().x;
        {
            bool on = g.remoteOn;
            if (Toggle("remoteon", &on)) act::remoteEnable(on);
            ImGui::SameLine(0, px(12)); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(1));
            FontScope f(FB, 14.5f);
            TextCol(C_TEXT, "%s", g.remoteOn ? T("리모컨 켜짐") : T("리모컨 꺼짐"));
        }
        ImGui::Dummy(ImVec2(0, px(4)));
        FontScope f(F, 13.0f);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + tw);
        if (!g.remoteErr.empty()) TextCol(IM_COL32(240, 120, 110, 255), "%s", g.remoteErr.c_str());
        if (!g.remoteOn) {
            TextCol(C_DIM, "%s", T("켜면 이 PC에 작은 웹 서버를 열어, 같은 Wi-Fi에 있는 휴대폰이나 다른 PC의 브라우저로 KaraEnv를 조작할 수 있어요. 앱을 설치할 필요는 없어요."));
        } else {
            TextCol(C_DIM, "%s", T("휴대폰 카메라로 QR 코드를 찍거나, 같은 Wi-Fi의 기기 브라우저에 아래 주소를 입력하세요. 재생·예약 목록·보컬 효과·노래방 모드를 조작할 수 있어요."));
            ImGui::Dummy(ImVec2(0, px(6)));
            if (g.remoteUrls.empty() && g.remoteNetPublic) TextCol(IM_COL32(240, 160, 90, 255), "%s", T("연결된 네트워크가 모두 '공용'이라 접속을 막았어요. 집 Wi-Fi라면 Windows 설정 → 네트워크 및 인터넷에서 이 네트워크를 '개인 네트워크'로 바꿔 주세요."));
            else if (g.remoteUrls.empty()) TextCol(C_FAINT, "%s", T("네트워크 주소를 찾지 못했어요. Wi-Fi나 유선 네트워크에 연결돼 있는지 확인해 주세요."));
            for (size_t i = 0; i < g.remoteUrls.size() && i < 3; ++i) {   // 주소 (첫 줄은 상자로 강조)
                const std::string& u = g.remoteUrls[i];
                if (i == 0) {
                    FontScope fm(FB, 14.0f);
                    const ImVec2 a = ImGui::GetCursorScreenPos(), ts = ImGui::CalcTextSize(u.c_str());
                    const ImVec2 b(a.x + std::min(tw, ts.x + px(28)), a.y + px(40));
                    ImGui::GetWindowDrawList()->AddRectFilled(a, b, C_CARD2, px(10));
                    ImGui::GetWindowDrawList()->AddText(ImVec2(a.x + px(14), a.y + (px(40) - ts.y) / 2), C_TEXT, u.c_str());
                    ImGui::Dummy(ImVec2(b.x - a.x, px(40)));
                } else { FontScope fm(F, 12.5f); TextCol(C_FAINT, "%s", u.c_str()); }
            }
            ImGui::Dummy(ImVec2(0, px(4)));
            if (!g.remoteUrls.empty()) { if (Button(T("주소 복사"), true, 0, 36)) { ImGui::SetClipboardText(g.remoteUrls[0].c_str()); g.notify(T("주소를 복사했어요"), 1.6); } ImGui::SameLine(0, px(8)); }
            if (Button(T("접속 코드 새로 만들기"), false, 0, 36)) act::remoteNewKey();
            ImGui::SetItemTooltip("%s", T("주소를 아는 다른 사람이 조작하지 못하게 코드를 바꿉니다. 연결돼 있던 기기는 새 QR 코드로 다시 접속해야 해요."));
            ImGui::Dummy(ImVec2(0, px(6)));
            FontScope f2(F, 12.0f);
            TextCol(C_FAINT, "%s", T("처음 켤 때 Windows 방화벽 창이 뜨면 '개인 네트워크'에 허용해 주세요. 주소의 접속 코드를 아는 기기만 조작할 수 있어요."));
            if (g.remoteNetPublic && !g.remoteUrls.empty()) TextCol(C_FAINT, "%s", T("'공용' 네트워크(카페 Wi-Fi 등)로 오는 접속은 막아요."));
        }
        // 아무도 안 쓰면 자동으로 끄기
        ImGui::Dummy(ImVec2(0, px(10)));
        {
            FontScope fl(F, 12.5f); TextCol(C_DIM, "%s", T("아무도 쓰지 않으면 자동으로 끄기"));
            const char* idle[] = {T("끄지 않음"), T("15분"), T("30분"), T("1시간")};
            static const int mins[] = {0, 15, 30, 60};
            int cur = 0; for (int i = 0; i < 4; ++i) if (g.remoteIdleMin == mins[i]) cur = i;
            const int r = Segmented("rmidle", cur, idle, 4, std::min(420.0f, tw / S), 32);
            if (r >= 0 && r != cur) { g.remoteIdleMin = mins[r]; act::remoteIdleChanged(); }
        }
        ImGui::PopTextWrapPos();
        topNeed = ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y + px(18);
    }
    EndCard(); c.next(2);
    // QR 코드 (흰 칸 + 테두리)
    BeginCard(T("QR 코드"), c.width(), topH, nullptr, nullptr);
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 p0 = ImGui::GetCursorScreenPos();
        const float aw = ImGui::GetContentRegionAvail().x, ah = topH - (ImGui::GetCursorPosY()) - px(52);
        const float qs = std::max(px(120), std::min({aw, ah, px(230)}));
        const ImVec2 q0(p0.x + (aw - qs) / 2, p0.y), q1(q0.x + qs, q0.y + qs);
        static std::string qrFor; static std::vector<bool> mods; static int qn = 0;
        const std::string url = g.remoteOn && !g.remoteUrls.empty() ? g.remoteUrls[0] : std::string();
        if (url != qrFor) {
            qrFor = url; mods.clear(); qn = 0;
            if (!url.empty()) {
                const qrcodegen::QrCode qr = qrcodegen::QrCode::encodeText(url.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
                qn = qr.getSize(); mods.resize((size_t)qn * qn);
                for (int y = 0; y < qn; ++y) for (int x = 0; x < qn; ++x) mods[(size_t)y * qn + x] = qr.getModule(x, y);
            }
        }
        if (qn > 0) {
            dl->AddRectFilled(q0, q1, IM_COL32(255, 255, 255, 255), px(14));
            const float m = std::floor((qs - px(24)) / qn), side = m * qn, ox = std::floor(q0.x + (qs - side) / 2), oy = std::floor(q0.y + (qs - side) / 2);   // 칸 크기를 정수로 (흐리지 않게)
            for (int y = 0; y < qn; ++y) for (int x = 0; x < qn; ++x)
                if (mods[(size_t)y * qn + x]) dl->AddRectFilled(ImVec2(ox + x * m, oy + y * m), ImVec2(ox + (x + 1) * m, oy + (y + 1) * m), IM_COL32(0, 0, 0, 255));
        } else {
            dl->AddRectFilled(q0, q1, C_CARD2, px(14));
            DrawIcon(dl, IC_PHONE, ImVec2((q0.x + q1.x) / 2, (q0.y + q1.y) / 2 - px(10)), px(16), C_FAINT, 1.6f);
            FontScope fq(F, 12.5f);
            const char* t = g.remoteOn ? T("주소 없음") : T("꺼짐");
            const ImVec2 ts = ImGui::CalcTextSize(t);
            dl->AddText(ImVec2((q0.x + q1.x - ts.x) / 2, (q0.y + q1.y) / 2 + px(14)), C_FAINT, t);
        }
        dl->AddRect(ImVec2(q0.x - px(1), q0.y - px(1)), ImVec2(q1.x + px(1), q1.y + px(1)), C_LINE, px(15), 0, std::max(1.0f, px(1.5f)));   // 테두리
        ImGui::Dummy(ImVec2(aw, qs + px(12)));
        FontScope f(F, 12.5f);
        const char* cap = g.remoteOn ? T("휴대폰 카메라로 찍으면 바로 열려요") : T("리모컨을 켜면 QR 코드가 나와요");
        const float cwid = ImGui::CalcTextSize(cap).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (aw - cwid) / 2));
        TextCol(C_FAINT, "%s", cap);
    }
    EndCard(); c.next();
    // 접속한 기기
    char sub[128]; snprintf(sub, sizeof sub, T("연결된 기기 %d대"), (int)g.remoteDevices.size());
    BeginCard(T("접속한 기기"), c.width(3), std::max(devNeed, px(150)), nullptr, sub);
    {
        const float tw = ImGui::GetContentRegionAvail().x;
        if (g.remoteDevices.empty()) {
            FontScope f(F, 13.0f);
            TextCol(C_FAINT, "%s", g.remoteOn ? T("아직 접속한 기기가 없어요. QR 코드를 찍어 접속해 보세요.") : T("리모컨이 꺼져 있어요."));
        }
        const double now = (double)time(nullptr);
        for (size_t i = 0; i < g.remoteDevices.size(); ++i) {
            const auto& d = g.remoteDevices[i];
            ImGui::PushID(d.id);
            const std::string plat = rmui::helloVal(d.hello, "plat"), touch = rmui::helloVal(d.hello, "touch");
            const rmui::UaInfo ui = rmui::parseUa(d.userAgent, touch == "1" ? plat + " touch" : plat);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 a = ImGui::GetCursorScreenPos();
            const float rowH = px(118);
            dl->AddRectFilled(a, ImVec2(a.x + tw, a.y + rowH), C_CARD2, px(14));
            // 아이콘
            const ImVec2 ic(a.x + px(36), a.y + px(36));
            dl->AddCircleFilled(ic, px(22), C_CARD, 32);
            rmui::deviceIcon(dl, ic, px(11), ui.kind, C_TEXT);
            dl->AddCircleFilled(ImVec2(ic.x + px(16), ic.y + px(16)), px(5), now - d.last < 6 || d.transport == "WebSocket" ? IM_COL32(90, 210, 130, 255) : C_FAINT, 16);
            // 이름 · 한 줄 요약
            const float x0 = a.x + px(72);
            { FontScope f(FB, 15.0f); dl->AddText(ImVec2(x0, a.y + px(16)), C_TEXT, ui.name.c_str()); }
            {
                FontScope f(F, 12.5f);
                std::string l1 = d.ip + "  ·  " + d.transport + "  ·  " + trf("%s째 연결", rmui::ago(now - d.since).c_str());
                if (d.rttMs >= 0) l1 += "  ·  " + trf("지연 %d ms", (int)std::lround(d.rttMs));
                dl->AddText(ImVec2(x0, a.y + px(40)), C_DIM, l1.c_str());
            }
            // 자세히: 칸 4개씩
            {
                FontScope f(F, 12.0f);
                const std::string scr = rmui::helloVal(d.hello, "scr"), dpr = rmui::helloVal(d.hello, "dpr");
                const std::string items[][2] = {
                    {T("화면"), scr.empty() ? "-" : scr + (dpr.empty() ? "" : " @" + dpr + "x")},
                    {T("언어 · 시간대"), rmui::helloVal(d.hello, "lang").empty() ? "-" : rmui::helloVal(d.hello, "lang") + " · " + rmui::helloVal(d.hello, "tz")},
                    {T("터치"), touch.empty() ? "-" : (touch == "1" ? T("있음") : T("없음"))},
                    {T("보낸 명령 · 마지막 활동"), trf("%d개 · %s 전", d.commands, rmui::ago(now - d.last).c_str())},
                };
                const float colW = (tw - px(72) - px(262)) / 4;
                for (int k = 0; k < 4; ++k) {
                    const float x = x0 + k * colW;
                    dl->PushClipRect(ImVec2(x, a.y), ImVec2(x + colW - px(10), a.y + rowH), true);
                    dl->AddText(ImVec2(x, a.y + px(70)), C_FAINT, items[k][0].c_str());
                    dl->AddText(ImVec2(x, a.y + px(88)), C_TEXT, items[k][1].c_str());
                    dl->PopClipRect();
                }
            }
            // 권한 (관리자 · 일반 · 게스트) · 끊기
            {
                const float segW = 234;
                const ImVec2 sp(a.x + tw - px(16) - px(segW), a.y + px(16));
                ImGui::SetCursorScreenPos(sp);
                const char* roles[] = {T("관리자"), T("일반"), T("게스트")};
                const int cur = 2 - std::clamp(d.role, 0, 2);
                const int r = Segmented("role", cur, roles, 3, segW, 34);
                dl->AddRect(ImVec2(sp.x - px(1), sp.y - px(1)), ImVec2(sp.x + px(segW) + px(1), sp.y + px(34) + px(1)), C_LINE, px(18), 0, std::max(1.0f, px(1.0f)));
                if (ImGui::IsItemHovered() || (ImGui::IsMouseHoveringRect(sp, ImVec2(sp.x + px(segW), sp.y + px(34)))))
                    ImGui::SetTooltip("%s", T("관리자: 모든 조작 · 일반: 곡 예약, 재생·정지, 이전/다음 곡, 재생 바, 키·템포, 간주 점프, 한 소절 이동 · 게스트: 곡 검색·예약만"));
                if (r >= 0 && r != cur) {
                    if (r == 0) { gAdminAsk = d.id; gAdminAskName = ui.name; }   // 관리자는 한 번 더 확인
                    else act::remoteSetRole(d.id, 2 - r);
                }
            }
            ImGui::SetCursorScreenPos(ImVec2(a.x + tw - px(16) - px(110), a.y + rowH - px(16) - px(34)));
            if (Button(T("연결 끊기"), false, 110, 34)) act::remoteBlock(d.id);
            ImGui::SetItemTooltip("%s", T("이 기기의 연결을 끊고 막아요. 접속 코드를 새로 만들면 다시 접속할 수 있어요."));
            ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + rowH + px(10)));
            ImGui::Dummy(ImVec2(tw, 0));
            ImGui::PopID();
        }
        devNeed = ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y + px(14);
    }
    EndCard();
    // 관리자 권한 확인 창
    if (gAdminAsk >= 0 && !ImGui::IsPopupOpen(T("관리자 권한"))) ImGui::OpenPopup(T("관리자 권한"));
    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(ImVec2(std::min(px(460), ds.x * 0.9f), 0), ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImVec2(ds.x / 2, ds.y / 2), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(20), px(18)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(14));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImGui::ColorConvertU32ToFloat4(C_POPUP));
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, gLightNow ? ImVec4(0.1f, 0.1f, 0.15f, 0.35f) : ImVec4(0, 0, 0, 0.6f));
    if (ImGui::BeginPopupModal(T("관리자 권한"), nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_AlwaysAutoResize)) {
        { FontScope f(FB, 17.0f); TextCol(C_WHITE, "%s", T("관리자 권한을 줄까요?")); }
        ImGui::Dummy(ImVec2(0, px(2)));
        {
            FontScope f(F, 13.0f);
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + std::min(px(420), ds.x * 0.9f - px(40)));
            TextCol(C_TEXT, "%s", gAdminAskName.c_str());
            TextCol(C_DIM, "%s", T("이 기기에서 보컬 효과, 녹음, 예약 목록 지우기, 노래방 모드와 화면 설정까지 프로그램의 모든 조작을 할 수 있게 돼요. 믿을 수 있는 기기에만 주세요."));
            ImGui::PopTextWrapPos();
        }
        ImGui::Dummy(ImVec2(0, px(8)));
        if (Button(T("관리자로 바꾸기"), true, 0, 36)) { act::remoteSetRole(gAdminAsk, 2); gAdminAsk = -1; ImGui::CloseCurrentPopup(); }
        ImGui::SameLine(0, px(8));
        if (Button(T("취소"), false, 0, 36) || ImGui::IsKeyPressed(ImGuiKey_Escape)) { gAdminAsk = -1; ImGui::CloseCurrentPopup(); }
        bool alive = false; for (auto& d : g.remoteDevices) if (d.id == gAdminAsk) alive = true;
        if (gAdminAsk >= 0 && !alive) { gAdminAsk = -1; ImGui::CloseCurrentPopup(); }   // 그 사이 끊긴 기기
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
}

static void PageSettings(float w, float h) {
    (void)w; (void)h;
    Cols c(2);
    // 언어 (맨 위). 이름은 늘 그 언어로 써서 어느 언어로 바꿔 놓아도 찾을 수 있게
    BeginCard(T("언어"), c.width(2), px(128), nullptr, "Language · 言語 · 语言");
    {
        const char* langs[LANG_COUNT];
        for (int i = 0; i < LANG_COUNT; ++i) langs[i] = langName(i);
        const int r = Segmented("lang", g.lang, langs, LANG_COUNT, 600, 34);
        if (r >= 0 && r != g.lang) {
            // 일본어로 바꾸면 TJ 스타일 → JS 스타일, 일본어에서 나가면 JS → TJ
            if (r == LANG_JA && g.lyrics.style == 0) { g.lyrics.style = 3; g.lyrics.customColors = false; gJsAuto = true; }
            else if (r != LANG_JA && g.lyrics.style == 3 && gJsAuto) { g.lyrics.style = 0; g.lyrics.customColors = false; }
            if (r != LANG_JA) gJsAuto = false;
            g.lang = r; pickUiFonts();
        }
        { FontScope f(F, 12.0f); TextCol(C_FAINT, T("메뉴·버튼·도움말의 언어입니다. 가사는 바뀌지 않아요.")); }
    }
    EndCard(); c.next(2);
    // 화면 (맨 위: 테마 · 화면 크기)
    static float scrNeed = 0;   // 내용 높이 (지난 프레임에 잰 값): 맨 아래 글이 카드 테두리에 닿지 않게
    BeginCard(T("화면"), c.width(2), scrNeed > 0 ? scrNeed : px(256), nullptr, T("테마 · 크기"));
    {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
        Label(T("테마"));
        const char* themes[] = {T("나이트 모드"), T("라이트 모드"), T("윈도우 설정 따름")};
        const int r = Segmented("theme", g.theme, themes, 3, 480, 34);
        if (r >= 0) g.theme = r;
        { FontScope f(F, 12.0f); TextCol(C_FAINT, T("가사 화면·노래방 모드는 노래방 화면처럼 항상 어둡게 보입니다. 위쪽 해/달 버튼으로도 바꿀 수 있어요.")); }
        ImGui::Dummy(ImVec2(0, px(4)));
        Label(T("화면 크기 (글자·버튼 배율)"));
        int cur = 0; for (int i = 0; i < kUiScaleN; ++i) if (std::fabs(g.uiScale - kUiScales[i]) < 0.01f) cur = i;
        static const char* names[] = {"90%", "100%", "110%", "125%", "150%", "175%", "200%"};
        const int rs = Segmented("uiscale", cur, names, kUiScaleN, 560, 34);
        if (rs >= 0 && rs != cur) setUiScale(kUiScales[rs]);
        { FontScope f(F, 12.0f); TextCol(C_FAINT, T("Ctrl + = 크게 · Ctrl + - 작게 · Ctrl + 0 원래대로. 윈도우 디스플레이 배율에 곱해집니다. 창이 작으면 겹치지 않게 알아서 줄여 보여 줘요.")); }
        ImGui::PopTextWrapPos();
        scrNeed = ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y + px(22);
    }
    EndCard(); c.next(2);
    // 노래방 모드 배경
    {   // 칸 수·크기를 먼저 정해 카드 높이를 맞춤 (넓은 화면에서 아래가 잘리지 않게)
    auto& TJ = g.tj;
    const int N = kBgCount;
    const float gap = px(10), innerW = c.width(2) - px(18) * 2;
    const int cols = std::clamp((int)((innerW + gap) / (px(190) + gap)), 3, N);
    const int rows = (N + cols - 1) / cols;
    const float tw = (innerW - gap * (cols - 1)) / cols, th = tw * 9 / 16;
    const float sy = ImGui::GetStyle().ItemSpacing.y;
    const bool vidSel = TJ.bg == 9 || TJ.bg == 10;
    const int lines = 1 + (!TJ.bgImage.empty()) + (!TJ.bgVideo.empty()) + (vidSel && !g.bgVid.status.empty());
    const float cardH = px(16) * 2 + px(34) + rows * (th + sy + px(18)) + (rows - 1) * sy + px(6) + sy + 2 * (px(32) + sy) + lines * (px(17) + sy) - px(22);
    BeginCard(T("노래방 모드 배경"), c.width(2), cardH, nullptr, T("그려서 만드는 배경 12가지 · 랜덤 · 내 사진 · 내 동영상 · 유튜브 영상"));
    {
        auto shortName = [](const std::string& p) { const size_t k = p.find_last_of("/\\"); return k == std::string::npos ? p : p.substr(k + 1); };
        ImDrawList* dl = ImGui::GetWindowDrawList();
        for (int k = 0; k < N; ++k) {
            const int i = kBgOrder[k];   // 배경 번호 (보이는 차례와 다름: 그린 배경 → 사진·동영상)
            if (k % cols) ImGui::SameLine(0, gap);
            ImGui::BeginGroup();
            ImGui::PushID(i);
            const ImVec2 p0 = ImGui::GetCursorScreenPos(), p1(p0.x + tw, p0.y + th);
            const bool clicked = ImGui::InvisibleButton("##bg", ImVec2(tw, th));
            const bool hv = ImGui::IsItemHovered();
            dl->PushClipRect(p0, p1, true);
            if (i == 15) {   // 랜덤: 네 배경을 나눠 보여 주고 가운데에 섞기 표시
                const int show[4] = {1, 11, 6, 4};
                const ImVec2 m((p0.x + p1.x) / 2, (p0.y + p1.y) / 2);
                for (int q = 0; q < 4; ++q) {
                    const ImVec2 q0(q % 2 ? m.x : p0.x, q / 2 ? m.y : p0.y), q1(q % 2 ? p1.x : m.x, q / 2 ? p1.y : m.y);
                    dl->PushClipRect(q0, q1, true); tjm::drawTjBackground(dl, q0, q1, show[q], true); dl->PopClipRect();
                }
                dl->AddRectFilled(p0, p1, IM_COL32(0, 0, 0, 70));
                const float r = th * 0.2f;
                dl->AddCircleFilled(m, r, IM_COL32(255, 255, 255, 235), 32);
                const float qs = r * 1.25f;
                const ImVec2 qz = FB->CalcTextSizeA(qs, FLT_MAX, 0, "?");
                dl->AddText(FB, qs, ImVec2(m.x - qz.x / 2, m.y - qz.y / 2), IM_COL32(20, 20, 26, 255), "?");
            } else if (i < 8 || i >= 11 || (i == 8 && g.bgImg.tex)) tjm::drawTjBackground(dl, p0, p1, i, true);
            else {   // 아이콘: 사진 (산 + 해) · 동영상 (필름 + 재생)
                dl->AddRectFilled(p0, p1, i == 10 ? IM_COL32(30, 18, 22, 255) : IM_COL32(24, 24, 30, 255));
                const ImVec2 c((p0.x + p1.x) / 2, (p0.y + p1.y) / 2 - th * 0.06f);
                const ImU32 ic = IM_COL32(200, 200, 210, 255);
                const float lw = std::max(1.0f, px(1.5f));
                if (i == 8) {
                    dl->AddRect(ImVec2(c.x - th * 0.24f, c.y - th * 0.16f), ImVec2(c.x + th * 0.24f, c.y + th * 0.16f), ic, th * 0.04f, 0, lw);
                    dl->AddTriangleFilled(ImVec2(c.x - th * 0.2f, c.y + th * 0.13f), ImVec2(c.x - th * 0.05f, c.y - th * 0.03f), ImVec2(c.x + th * 0.08f, c.y + th * 0.13f), ic);
                    dl->AddCircleFilled(ImVec2(c.x + th * 0.12f, c.y - th * 0.06f), th * 0.04f, ic);
                } else if (i == 9) {
                    const ImVec2 r0(c.x - th * 0.26f, c.y - th * 0.17f), r1(c.x + th * 0.26f, c.y + th * 0.17f);
                    dl->AddRect(r0, r1, ic, th * 0.03f, 0, lw);
                    for (int k = 0; k < 4; ++k) {   // 필름 구멍
                        const float x = r0.x + (r1.x - r0.x) * (0.14f + k * 0.24f);
                        dl->AddRectFilled(ImVec2(x - th * 0.022f, r0.y + th * 0.03f), ImVec2(x + th * 0.022f, r0.y + th * 0.06f), ic);
                        dl->AddRectFilled(ImVec2(x - th * 0.022f, r1.y - th * 0.06f), ImVec2(x + th * 0.022f, r1.y - th * 0.03f), ic);
                    }
                    dl->AddTriangleFilled(ImVec2(c.x - th * 0.05f, c.y - th * 0.065f), ImVec2(c.x - th * 0.05f, c.y + th * 0.065f), ImVec2(c.x + th * 0.07f, c.y), ic);
                } else {
                    dl->AddRectFilled(ImVec2(c.x - th * 0.22f, c.y - th * 0.15f), ImVec2(c.x + th * 0.22f, c.y + th * 0.15f), IM_COL32(220, 40, 50, 255), th * 0.08f);
                    dl->AddTriangleFilled(ImVec2(c.x - th * 0.06f, c.y - th * 0.075f), ImVec2(c.x - th * 0.06f, c.y + th * 0.075f), ImVec2(c.x + th * 0.08f, c.y), IM_COL32(255, 255, 255, 255));
                }
                FontScope f(F, 11.0f);
                std::string hint = i == 8 ? T("눌러서 사진 고르기") : i == 9 ? (TJ.bgVideo.empty() ? T("눌러서 동영상 고르기") : shortName(TJ.bgVideo)) : T("곡마다 그 곡의 영상");
                if (i >= 9 && !g.ffmpegFound) hint = T("FFmpeg 설치 필요");
                ImVec2 hs = ImGui::CalcTextSize(hint.c_str());
                while (hs.x > tw - px(12) && hint.size() > 4) {   // 넘치면 줄임 (UTF-8 글자 단위)
                    hint.pop_back(); while (!hint.empty() && (hint.back() & 0xC0) == 0x80) hint.pop_back();
                    if (!hint.empty() && (unsigned char)hint.back() >= 0xC0) hint.pop_back();
                    hs = ImGui::CalcTextSize((hint + "…").c_str());
                    if (hs.x <= tw - px(12)) { hint += "…"; break; }
                }
                dl->AddText(ImVec2((p0.x + p1.x - hs.x) / 2, p1.y - hs.y - th * 0.08f), (i >= 9 && !g.ffmpegFound) ? IM_COL32(240, 190, 110, 255) : IM_COL32(170, 170, 180, 255), hint.c_str());
            }
            dl->PopClipRect();
            const bool sel = TJ.bg == i;
            dl->AddRect(p0, p1, sel ? C_WHITE : (hv ? C_DIM : C_LINE), px(8), 0, sel ? px(2.5f) : px(1));
            if (sel) { const ImVec2 cc(p1.x - px(12), p0.y + px(12)); dl->AddCircleFilled(cc, px(8), C_WHITE); dl->AddLine(ImVec2(cc.x - px(4), cc.y), ImVec2(cc.x - px(1), cc.y + px(3)), C_BLACK, px(1.8f)); dl->AddLine(ImVec2(cc.x - px(1), cc.y + px(3)), ImVec2(cc.x + px(4), cc.y - px(3)), C_BLACK, px(1.8f)); }
            if (clicked) {
                if (i == 8 && !g.bgImg.tex) { if (act::pickTjBgImage()) TJ.bg = 8; }
                else if (i == 9 && TJ.bgVideo.empty()) { if (act::pickTjBgVideo()) TJ.bg = 9; }
                else TJ.bg = i;
                if ((i == 9 || i == 10) && TJ.bg == i && !g.ffmpegFound) g.notify(T("동영상 배경은 FFmpeg가 있어야 재생돼요 · 아래 'FFmpeg 설치'를 눌러 주세요"), 5);
            }
            if (hv && i == 7) ImGui::SetTooltip(T("노래 소리 크기에 맞춰 막대가 튑니다"));
            if (hv && i == 15) ImGui::SetTooltip(T("곡이 바뀔 때마다 그린 배경(과 고른 사진) 가운데 하나를 골라요"));
            if (hv && i == 10) ImGui::SetTooltip(T("유튜브에서 받은 곡의 영상을 노래에 맞춰 틉니다 (소리 없음).\n이 배경일 때만 영상을 함께 받고, 예전에 받은 곡은 노래방 모드에서 영상만 따로 받아요."));
            { FontScope f(F, 12.0f); const ImVec2 ls = ImGui::CalcTextSize(bgName(i)); ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (tw - ls.x) / 2); TextCol(sel ? C_TEXT : C_DIM, "%s", bgName(i)); }
            ImGui::PopID();
            ImGui::EndGroup();
        }
        ImGui::Dummy(ImVec2(0, px(6)));
        if (Button(T("사진 바꾸기…"), false, 0, 32)) { if (act::pickTjBgImage()) TJ.bg = 8; }
        ImGui::SameLine(0, px(8));
        if (Button(T("동영상 바꾸기…"), false, 0, 32)) { if (act::pickTjBgVideo()) TJ.bg = 9; }
        ImGui::SameLine(0, px(18));
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(6));
        TextCol(C_DIM, T("사진·영상 어둡게")); ImGui::SameLine(0, px(10));
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - px(2));   // 슬라이더(24)를 버튼(32) 가운데에
        float dim = TJ.bgDim * 100; if (SliderOut("##bgdim", &dim, 0, 80, "%.0f%%", px(260))) TJ.bgDim = dim / 100;
        // FFmpeg (동영상 배경용 영상 코덱)
        if (g.ffmpegFound && !g.ffBusy) {
            ImGui::Dummy(ImVec2(0, px(32)));
            ImGui::SameLine(0, 0);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(7));
            const ImVec2 cp = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(cp.x + px(5), cp.y + px(9)), px(4), IM_COL32(90, 210, 130, 255));
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + px(16));
            TextCol(C_DIM, T("FFmpeg 설치됨 · 동영상은 FFmpeg로 풀어 재생해서 윈도우 코덱이 없어도 돼요"));
        } else {
            if (g.ffBusy) { ImGui::BeginDisabled(); Button(T("설치 중…"), false, 0, 32); ImGui::EndDisabled(); }
            else if (Button(T("FFmpeg 설치 (약 100MB)"), true, 0, 32)) act::installFfmpeg();
            ImGui::SameLine(0, px(14));
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(7));
            TextCol(g.ffBusy ? C_TEXT : C_DIM, "%s", g.ffBusy ? g.ffMsg.c_str() : (!g.ffMsg.empty() ? g.ffMsg.c_str() : T("내 동영상·유튜브 영상 배경에 필요한 영상 코덱 (FFmpeg, GPL)")));
        }
        FontScope f(F, 12.0f);
        if (!TJ.bgImage.empty()) TextCol(C_FAINT, T("사진: %s"), shortName(TJ.bgImage).c_str());
        if (!TJ.bgVideo.empty()) TextCol(C_FAINT, T("동영상: %s"), shortName(TJ.bgVideo).c_str());
        if (vidSel && !g.bgVid.status.empty()) TextCol(C_DIM, T("영상 상태: %s"), g.bgVid.status.c_str());
        TextCol(C_FAINT, T("노래방 모드에서 V 키로 배경을 차례로 바꿀 수 있어요. 고르지 않은 사진·동영상은 건너뜁니다."));
    }
    EndCard(); c.next(2);
    }
    BeginCard(T("오디오 장치"), c.width(), px(360), nullptr, T("마이크 → 헤드폰"));
    {
        const float cw = ImGui::GetContentRegionAvail().x;
        Label(T("마이크 (입력)")); Combo("##in", &g.selIn, g.inDevs, cw);
        ImGui::Dummy(ImVec2(0, px(4)));
        Label(T("출력 (유선 헤드폰 권장)")); Combo("##out", &g.selOut, g.outDevs, cw);
        ImGui::Dummy(ImVec2(0, px(6)));
        Label(T("모드"));
        const char* modes[] = {T("독점 · 최저 지연"), T("공유 · 다른 앱과 함께")};
        const int m = Segmented("mode", g.wantExclusive ? 0 : 1, modes, 2);
        if (m >= 0) g.wantExclusive = m == 0;
        if (Button(T("적용"), true, 90, 34)) act::applyDevices();
        ImGui::SameLine(0, px(14));
        ImGui::BeginGroup();
        FontScope f(F, 12.5f);
        if (g.st.deviceOk) {
            TextCol(C_TEXT, T("%s · %u Hz · 처리 단위 %u (%.2f ms)"), T(g.st.modeText.c_str()), g.st.sr, g.st.block, g.st.block * 1000.0 / std::max(1u, g.st.sr));
            TextCol(C_DIM, T("추정 왕복 지연 ≤ %.1f ms"), g.st.estLatencyMs);
        } else TextCol(C_TEXT, g.st.deviceLost ? T("장치가 끊겼습니다. 다시 적용하세요.") : T("장치를 열지 못했습니다"));
        ImGui::EndGroup();
        ImGui::Dummy(ImVec2(0, px(8)));
        FontScope f2(F, 12.0f);
        TextCol(C_FAINT, T("독점 모드에서는 다른 앱 소리가 이 출력으로 나오지 않습니다."));
        TextCol(C_FAINT, T("윈도우 마이크 속성의 '이 장치로 듣기'는 꺼 주세요."));
    }
    EndCard(); c.next();
    BeginCard(T("두 번째 출력"), c.width(), px(360), &g.p.out2On, T("스피커 · 방송 · 녹화"));
    {
        const float cw = ImGui::GetContentRegionAvail().x;
        Label(T("장치 (예: 거실 스피커, VB-Cable, OBS용 가상 장치)"));
        Combo("##out2", &g.selOut2, g.outDevs, cw);
        ImGui::Dummy(ImVec2(0, px(6)));
        Label(T("보낼 소리"));
        const char* src[] = {T("전체 믹스"), T("목소리만"), T("반주만")};
        Segmented("o2src", g.p.out2Source, src, 3);
        Knob(T("볼륨"), g.p.out2Db, -40, 6, 0, "%+.0f dB");
        ImGui::SameLine(0, px(16));
        ImGui::BeginGroup();
        ImGui::Dummy(ImVec2(0, px(6)));
        if (Button(T("적용"), true, 90, 34)) act::applyOut2();
        FontScope f(F, 12.0f);
        if (g.p.out2On.load()) {
            if (g.st.out2Ok) TextCol(C_DIM, T("%s · 버퍼 %.0f ms · 끊김 %u"), g.st.out2Name.c_str(), g.st.out2FillMs, g.st.out2Underruns);
            else TextCol(C_TEXT, T("켜져 있지만 장치가 열리지 않았습니다"));
        } else TextCol(C_FAINT, T("꺼짐"));
        ImGui::EndGroup();
        FontScope f2(F, 12.0f);
        TextCol(C_FAINT, T("첫 번째 출력(헤드폰)의 지연에는 영향을 주지 않습니다."));
    }
    EndCard(); c.next();
    // 유튜브 도구 · 단축키 카드는 같은 줄: 두 카드의 내용 높이(지난 프레임에 잰 값) 중 큰 쪽에 맞춰 높이를 똑같이
    static float ytNeed = 0, skNeed = 0;
    const float rowH = (ytNeed > 0 && skNeed > 0) ? std::max(ytNeed, skNeed) : px(412);
    BeginCard(T("유튜브 도구"), c.width(), rowH, nullptr, "yt-dlp · Deno · ONNX Runtime");
    {
        FontScope f(F, 13.0f);
        auto row = [&](const char* n, bool ok) {
            ImDrawList* dl = ImGui::GetWindowDrawList(); const ImVec2 p = ImGui::GetCursorScreenPos();
            if (ok) dl->AddCircleFilled(ImVec2(p.x + px(6), p.y + px(9)), px(4), C_WHITE); else dl->AddCircle(ImVec2(p.x + px(6), p.y + px(9)), px(4), C_DIM, 0, px(1.5f));
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + px(18)); TextCol(ok ? C_TEXT : C_DIM, "%s  %s", n, ok ? T("준비됨") : T("없음"));
        };
        row("yt-dlp", g.ytdlpFound); row(T("Deno (유튜브 해석용)"), g.denoFound);
        row(T("ONNX Runtime (AI 보컬 분리용)"), g.sepOrtFound); row(T("AI 모델 (UVR MDX-Net Inst HQ 3)"), g.sepModelFound);
        ImGui::Dummy(ImVec2(0, px(6)));
        if (Button(g.toolsBusy ? T("설치 중…") : (g.ytdlpFound && g.denoFound ? T("최신 버전으로 업데이트") : T("도구 설치")), true, 0, 34) && !g.toolsBusy) act::installTools();
        ImGui::SameLine(0, px(8));
        if (!g.sepAiReady || g.sepBusy) {
            ImGui::BeginDisabled(g.sepBusy);
            if (Button(g.sepBusy ? T("AI 파일 받는 중…") : T("AI 분리 파일 받기"), false, 0, 34)) act::installSepAi();
            ImGui::EndDisabled();
            ImGui::SetItemTooltip("%s", T("AI 보컬 분리에 쓰는 ONNX Runtime(약 11MB)과 AI 모델(약 67MB)을 받아요. 필요하면 Visual C++ 런타임도 설치해요."));
            ImGui::SameLine(0, px(8));
        }
        if (Button(T("캐시 폴더"), false, 0, 34)) act::openCacheFolder();
        FontScope f2(F, 12.0f);
        if (!g.toolsMsg.empty()) TextCol(C_DIM, "%s", g.toolsMsg.c_str());
        if (!g.sepMsg.empty()) TextCol(C_DIM, "%s", g.sepMsg.c_str());
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
        TextCol(C_FAINT, T("공식 GitHub 릴리스에서 받아 tools 폴더에 둡니다. 개인 연습 용도로 사용하세요."));
        TextCol(C_FAINT, T("ONNX Runtime은 Microsoft(MIT 라이선스), AI 모델은 UVR(Ultimate Vocal Remover, MIT 라이선스)의 것을 공식 배포처에서 받아요."));
        ImGui::PopTextWrapPos();
        ytNeed = ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y + px(16);
    }
    EndCard(); c.next();
    BeginCard(T("단축키"), c.width(), rowH, nullptr, nullptr);
    {
        FontScope f(F, 13.0f);
        const char* keys[][2] = {{"K", T("VOCAL EFFECT 켜기/끄기")}, {"F1", T("도움말")}, {"Space", T("재생 / 일시정지")}, {"← →", T("5초 이동")}, {"R", T("녹음 시작/정지")}, {"B", T("바이패스")},
                                 {"M", T("음소거")}, {"N", T("다음 곡")}, {"P", T("이전 곡")}, {"T", T("탭 싱크 (처음 틀 때는 첫 소절)")}, {"[  ]", T("가사 싱크 ∓0.1초")}, {"Ctrl + 1~7", T("페이지 이동")},
                                 {"F11", T("노래방 모드 (Esc 나가기, ↑↓ 키)")}, {"E", T("가사 편집")}, {"G", T("음정 그래프 켜기/끄기")},
                                 {"S", T("노래방 모드 실시간 채점")}, {"V", T("노래방 모드 배경 바꾸기")}, {"J", T("간주 점프")}, {",  .", T("한 소절 뒤로 / 앞으로")}, {"-  =", T("노래방 모드 가사 크기 (채점 꺼짐)")},
                                 {"L", T("싱크 가사 보이기/숨기기 (기본·노래방 모드 따로)")}, {"Y", T("가사 화면에 유튜브 영상 (기본 모드)")},
                                 {"Ctrl + = / -", T("화면 크기 크게 / 작게 (Ctrl+0 원래대로)")}};
        const int n = (int)(sizeof keys / sizeof keys[0]), half = (n + 1) / 2;
        const float x0 = ImGui::GetCursorPosX(), colW = (ImGui::GetContentRegionAvail().x) / 2, y0 = ImGui::GetCursorPosY();
        for (int i = 0; i < n; ++i) {   // 두 칸으로
            const float cx = x0 + (i < half ? 0 : colW);
            if (i == half) ImGui::SetCursorPosY(y0);
            ImGui::SetCursorPosX(cx); TextCol(C_TEXT, "%s", keys[i][0]);
            ImGui::SameLine(cx + px(84)); TextCol(C_DIM, "%s", keys[i][1]);
            if (i == half - 1) skNeed = ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y + px(16);   // 왼쪽 칸(더 긴 쪽) 끝
        }
    }
    EndCard(); c.next();
    // 가사 표시
    BeginCard(T("가사 표시"), c.width(2), px(436), nullptr, T("노래방 가사 모양"));
    {
        auto& L = g.lyrics;
        const float colW = (ImGui::GetContentRegionAvail().x - px(24)) * 0.42f;
        ImGui::BeginGroup();
        Label(T("스타일"));
        if (g.lang == LANG_JA) {   // 일본어 화면: JS · TJ · KY · MODERN
            static const int map[4] = {3, 0, 1, 2};
            const char* styles[] = {"JS", "TJ", "KY", "MODERN"};
            int cur = 0; for (int i = 0; i < 4; ++i) if (map[i] == L.style) cur = i;
            const int r = Segmented("lystyle4", cur, styles, 4, colW / S);
            if (r >= 0 && map[r] != L.style) { L.style = map[r]; L.customColors = false; gJsAuto = false; }
        } else {   // 다른 언어: TJ · KY · 모던 · JS (JS 는 가사 모양만)
            const char* styles[] = {T("TJ 스타일"), T("KY 스타일"), T("모던"), T("JS 스타일")};
            const int r = Segmented("lystyle", L.style, styles, 4, colW / S);
            if (r >= 0 && r != L.style) { L.style = r; L.customColors = false; gJsAuto = false; }
        }
        ImGui::PushItemWidth(colW);
        bool ruby = L.rubyOn; if (Toggle("ruby", &ruby)) L.rubyOn = ruby;
        ImGui::SameLine(0, px(10)); TextCol(C_TEXT, g.lang == LANG_JA ? T("한국어·영어 가사 위에 가타카나 읽기") : T("일본어 가사 아래에 한글 독음"));
        bool furi = L.furiOn; if (Toggle("furi", &furi)) L.furiOn = furi;
        ImGui::SameLine(0, px(10)); TextCol(C_TEXT, T("한자 위에 후리가나"));
        bool intro = L.introOn; if (Toggle("intro", &intro)) L.introOn = intro;
        ImGui::SameLine(0, px(10)); TextCol(C_TEXT, T("첫 소절 전에 곡 제목 표시"));
        bool onl = L.autoOnline; if (Toggle("autoonline", &onl)) L.autoOnline = onl;
        ImGui::SameLine(0, px(10)); TextCol(C_TEXT, T("곡을 틀 때 온라인에서 가사 자동으로 찾기"));
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("LRCLIB 공개 가사 데이터베이스와 유튜브 자막에서 가사를 찾습니다 (곡 제목·가수·길이를 보냄)\n끄면 저장된 가사·같은 이름의 .lrc 파일만 쓰고, 가사 검색은 직접 눌러야 해요"));
        ImGui::Dummy(ImVec2(0, px(2)));
        Label(T("가사 크기"));
        float sc = L.scale * 100; if (SliderOut("##lysc", &sc, 60, 160, "%.0f%%", colW)) L.scale = sc / 100;
        Label(T("노래방 모드 가사 크기 (실시간 채점 꺼짐)"));
        float tk = g.tj.bigLyrics; if (SliderOut("##tjbig", &tk, 1.0f, 1.5f, "×%.2f", colW)) g.tj.bigLyrics = std::clamp(std::round(tk * 20.0f) / 20.0f, 1.0f, 1.5f);
        ImGui::SetItemTooltip(T("×1.00 = 실시간 채점을 켰을 때와 같은 크기. 노래방 모드에서 - / = 키로도 바꿀 수 있어요."));
        ImGui::PopItemWidth();
        ImGui::EndGroup();
        ImGui::SameLine(0, px(24));
        ImGui::BeginGroup();
        const LyPalette p = currentPalette();
        if (L.style != 2) {
            Label(T("색 (누르면 바꿀 수 있어요)"));
            ImU32 cols[4] = {p.fillA, p.lineA, p.fillB, p.lineB};
            const char* names[] = {T("부를 글자"), T("테두리"), T("부른 글자"), T("테두리")};
            for (int i = 0; i < 4; ++i) {
                ImGui::PushID(i);
                ImVec4 v = ImGui::ColorConvertU32ToFloat4(cols[i]);
                if (ImGui::ColorEdit3("##c", &v.x, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel)) {
                    if (!L.customColors) { L.colors[0] = p.fillA; L.colors[1] = p.lineA; L.colors[2] = p.fillB; L.colors[3] = p.lineB; }
                    L.customColors = true; L.colors[i] = ImGui::ColorConvertFloat4ToU32(v);
                }
                ImGui::SameLine(0, px(6)); { FontScope f(F, 12.0f); TextCol(C_DIM, "%s", names[i]); }
                if (i % 2 == 0) ImGui::SameLine(0, px(18));
                ImGui::PopID();
            }
            if (L.customColors && Button(T("스타일 기본색"), false, 0, 28)) L.customColors = false;
        }
        // 미리보기
        const float pw = ImGui::GetContentRegionAvail().x, ph = px(150);
        const ImVec2 o = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImU32 t0, t1; styleBg(L.style, t0, t1);
        dl->AddRectFilledMultiColor(o, ImVec2(o.x + pw, o.y + ph), t0, t0, t1, t1);
        static LyLine demo;
        if (demo.ruby.empty()) {  // 미리보기용 예시 (일반 단어)
            demo.text = "今日も きっと"; demo.japanese = true;
            demo.ruby = {{"今日も", T("쿄우모")}, {" ", ""}, {"きっと", T("킷토")}};
            demo.t = 0; demo.wipeEnd = 2; demo.words = {{0, 2, "今日も きっと"}};
            demo.furi = {{0, 6, "きょう"}};
        }
        const double ph01 = std::fmod(act::now() * 0.5, 1.4);
        DrawKaraokeLine(dl, demo, ph01 * 2.0, o.x + px(16), o.y + px(12), 0.0f, px(34) * L.scale, pw - px(32), p, false, 1.0f);
        ImGui::Dummy(ImVec2(pw, ph));
        ImGui::EndGroup();
    }
    EndCard(); c.next(2);
    // 채점
    BeginCard(T("채점"), c.width(2), px(150), nullptr, T("노래방처럼 가사 박자에 맞춰 소리를 냈는지 + 음정 가산점"));
    {
        const char* modes[] = {T("상냥함"), T("보통"), T("엄격함")};
        const int r = Segmented("scoremode", g.scoreMode, modes, 3, 420);
        if (r >= 0) g.scoreMode = r;
        const char* desc = g.scoreMode == 0 ? T("80점부터 시작하고 곡 끝에 0~5점을 더 줘요. 박자만 맞추면 100점이 잘 나와요.")
                         : g.scoreMode == 1 ? T("60점부터 시작하고 곡 끝에 ±2점이 랜덤으로 붙어요.")
                                            : T("박자와 음정 그대로, 랜덤 없이. 안 부르는 줄은 점수에 넣지 않아 점수가 그대로 멈춰요.");
        ImGui::Dummy(ImVec2(0, px(4)));
        { FontScope f(F, 12.5f); TextCol(C_DIM, "%s", desc); }
        { FontScope f(F, 12.0f); TextCol(C_FAINT, "%s", T("가사가 없는 간주에서 낸 소리는 점수에 영향이 없어요. 싱크 가사가 없는 곡은 음정으로만 채점해요.")); }
    }
    EndCard(); c.next(2);
    // 프로그램 업데이트
    BeginCard(T("프로그램 업데이트"), c.width(2), px(196), nullptr, T("GitHub 최신 릴리스"));
    {
        auto& U = g.upd;
        using US = App::UpdateUI;
        FontScope f(F, 13.0f);
        TextCol(C_TEXT, T("지금 쓰는 버전  %s"), KARAENV_VERSION);
        if (U.state == US::Available || U.state == US::Downloading || U.state == US::Ready) { ImGui::SameLine(0, px(16)); TextCol(C_WHITE, T("→  새 버전 %s"), U.latest.c_str()); }
        ImGui::Dummy(ImVec2(0, px(4)));
        const bool busy = U.state == US::Checking || U.state == US::Downloading || U.state == US::Ready;
        ImGui::BeginDisabled(busy);
        if (U.state == US::Available) { if (Button(T("지금 업데이트"), true, 0, 34)) U.popup = true; ImGui::SameLine(0, px(8)); }
        if (Button(U.state == US::Checking ? T("확인 중…") : T("업데이트 확인"), U.state != US::Available, 0, 34)) act::checkUpdate(true);
        ImGui::EndDisabled();
        ImGui::SameLine(0, px(8));
        if (Button(T("릴리스 페이지"), false, 0, 34)) act::openReleasePage();
        ImGui::SameLine(0, px(24));
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(6));
        bool ac = U.autoCheck; if (Toggle("updcheck", &ac)) U.autoCheck = ac;
        ImGui::SameLine(0, px(10)); TextCol(C_TEXT, T("프로그램을 켤 때 새 버전 확인"));
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("api.github.com 에서 최신 릴리스 정보만 읽어 옵니다 (개인 정보는 보내지 않아요)"));
        FontScope f2(F, 12.0f);
        if (!U.msg.empty()) TextCol(C_DIM, "%s", U.msg.c_str());
        TextCol(C_FAINT, T("github.com/%s 의 최신 릴리스에서 받아 SHA-256 해시를 확인한 뒤 바꿔 넣고 다시 시작합니다."), KARAENV_GITHUB_REPO);
    }
    EndCard();
}


// ====================================================================== 루트

// 테마 적용: 색 변수 + ImGui 기본 색
static void applyTheme(bool light) {
    gLightNow = light;
    if (light) {
        C_BG = IM_COL32(244, 244, 247, 255); C_SIDE = IM_COL32(236, 236, 240, 255); C_CARD = IM_COL32(255, 255, 255, 255); C_CARD2 = IM_COL32(236, 236, 241, 255);
        C_LINE = IM_COL32(218, 218, 224, 255); C_FAINT = IM_COL32(160, 160, 168, 255); C_DIM = IM_COL32(104, 104, 112, 255); C_TEXT = IM_COL32(28, 28, 32, 255);
        C_WHITE = IM_COL32(24, 24, 28, 255); C_BLACK = IM_COL32(255, 255, 255, 255); C_HOVSTRONG = IM_COL32(64, 64, 72, 255); C_CARDHOV = IM_COL32(244, 244, 247, 255);
        C_POPUP = IM_COL32(252, 252, 253, 254); C_SCREEN = IM_COL32(240, 240, 244, 255); C_GRID = IM_COL32(20, 20, 30, 255);
        C_SELROW = IM_COL32(226, 234, 252, 255); C_SELLINE = IM_COL32(90, 130, 230, 170); C_SELDESC = IM_COL32(200, 200, 208, 255);
    } else {
        C_BG = IM_COL32(10, 10, 11, 255); C_SIDE = IM_COL32(15, 15, 17, 255); C_CARD = IM_COL32(21, 21, 23, 255); C_CARD2 = IM_COL32(30, 30, 33, 255);
        C_LINE = IM_COL32(40, 40, 44, 255); C_FAINT = IM_COL32(70, 70, 76, 255); C_DIM = IM_COL32(142, 142, 148, 255); C_TEXT = IM_COL32(236, 236, 238, 255);
        C_WHITE = IM_COL32(255, 255, 255, 255); C_BLACK = IM_COL32(10, 10, 11, 255); C_HOVSTRONG = IM_COL32(225, 225, 228, 255); C_CARDHOV = IM_COL32(27, 27, 30, 255);
        C_POPUP = IM_COL32(18, 18, 20, 252); C_SCREEN = IM_COL32(14, 14, 16, 255); C_GRID = IM_COL32(255, 255, 255, 255);
        C_SELROW = IM_COL32(36, 40, 58, 255); C_SELLINE = IM_COL32(90, 120, 200, 140); C_SELDESC = IM_COL32(60, 60, 64, 255);
    }
    ImGuiStyle& st = ImGui::GetStyle();
    ImVec4* c = st.Colors;
    auto C = [](ImU32 u) { return ImGui::ColorConvertU32ToFloat4(u); };
    auto mix = [](ImU32 a, ImU32 b, float t) {   // a→b 사이 색
        const ImVec4 x = ImGui::ColorConvertU32ToFloat4(a), y = ImGui::ColorConvertU32ToFloat4(b);
        return ImVec4(x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, x.z + (y.z - x.z) * t, 1.0f);
    };
    c[ImGuiCol_Text] = C(C_TEXT); c[ImGuiCol_TextDisabled] = C(C_FAINT);
    c[ImGuiCol_WindowBg] = C(C_BG); c[ImGuiCol_ChildBg] = C(IM_COL32(0, 0, 0, 0)); c[ImGuiCol_PopupBg] = C(C_POPUP);
    c[ImGuiCol_Border] = C(C_LINE);
    c[ImGuiCol_FrameBg] = C(C_CARD2); c[ImGuiCol_FrameBgHovered] = mix(C_CARD2, C_TEXT, 0.06f); c[ImGuiCol_FrameBgActive] = mix(C_CARD2, C_TEXT, 0.1f);
    c[ImGuiCol_SliderGrab] = C(C_WHITE); c[ImGuiCol_SliderGrabActive] = C(C_DIM);
    c[ImGuiCol_Button] = C(C_CARD2); c[ImGuiCol_ButtonHovered] = mix(C_CARD2, C_TEXT, 0.08f); c[ImGuiCol_ButtonActive] = C(C_FAINT);
    c[ImGuiCol_Header] = mix(C_CARD2, C_TEXT, 0.08f); c[ImGuiCol_HeaderHovered] = mix(C_CARD2, C_TEXT, 0.12f); c[ImGuiCol_HeaderActive] = C(C_FAINT);
    c[ImGuiCol_ScrollbarBg] = C(IM_COL32(0, 0, 0, 0)); c[ImGuiCol_ScrollbarGrab] = C(C_LINE); c[ImGuiCol_ScrollbarGrabHovered] = C(C_FAINT); c[ImGuiCol_ScrollbarGrabActive] = C(C_DIM);
    c[ImGuiCol_CheckMark] = C(C_WHITE);
    c[ImGuiCol_TextSelectedBg] = light ? C(IM_COL32(60, 120, 255, 70)) : C(IM_COL32(255, 255, 255, 60));
    c[ImGuiCol_NavCursor] = light ? C(IM_COL32(40, 40, 60, 120)) : C(IM_COL32(255, 255, 255, 120));
    c[ImGuiCol_ModalWindowDimBg] = light ? ImVec4(0.1f, 0.1f, 0.15f, 0.35f) : ImVec4(0, 0, 0, 0.6f);
}
// 이번 프레임에 쓸 테마: 노래방 모드는 항상 어둡게, 그 밖에는 설정(나이트/라이트/시스템)
static void updateTheme() {
    const bool light = !g.tj.on && (g.theme == 1 || (g.theme == 2 && act::systemLightTheme()));
    if (light != gLightNow) { applyTheme(light); act::themeChanged(light); }
}

// 화면 배치가 겹치지 않는 가장 작은 논리 크기 (배율 1 기준). 창이 이보다 작으면 배율을 낮춰 이 크기에 맞춤
static const float kMinLogicalW = 1180.0f, kMinLogicalH = 760.0f;
float guiFitScale(float want, float w, float h) {
    if (w < 64 || h < 64) return want;
    const float fit = std::min(w / kMinLogicalW, h / kMinLogicalH);
    return std::max(std::min(want, fit), std::min(want, 0.6f));   // 너무 작아져 읽을 수 없게 되지는 않게
}
void guiSetup(const GuiFonts& fonts, float dpiScale) {
    gFonts = fonts; S = dpiScale;
    pickUiFonts();
    ImGuiStyle& st = ImGui::GetStyle();
    st = ImGuiStyle();
    ImGui::StyleColorsDark(&st);
    st.WindowPadding = ImVec2(0, 0);
    st.FramePadding = ImVec2(px(10), px(7));
    st.ItemSpacing = ImVec2(px(8), px(8));
    st.FrameRounding = px(9); st.PopupRounding = px(10); st.GrabRounding = px(9); st.ScrollbarRounding = px(9);
    st.ChildRounding = px(14); st.WindowRounding = 0;
    st.ScrollbarSize = px(10); st.GrabMinSize = px(14);
    st.WindowBorderSize = 0; st.ChildBorderSize = 0; st.PopupBorderSize = px(1); st.FrameBorderSize = 0;
    st.FontSizeBase = 14.5f * S;
    applyTheme(gLightNow);
}

// ---------------------------------------------------------------- 간주 점프 · 한 소절 점프
static void jumpNotice(const std::string& m) { g.notify(m, 1.6); }   // 노래방 모드에서는 작은 알림으로 그림
// 싱크 가사의 (곡 시각 기준) 줄 시작들 — 빈 줄 제외
static void lyricStarts(std::vector<double>& st, std::vector<double>& en) {
    st.clear(); en.clear();
    auto Ld = g.lyrics.data;
    if (!Ld || !Ld->synced) return;
    for (auto& l : Ld->lines) if (!l.text.empty()) {
        double e = std::max(l.wipeEnd, l.t);
        // 글자 싱크 줄의 마지막 글자 끝은 다음 줄 시작까지 늘어나 있으므로, 끝을 따로 정하지 않았다면 마지막 글자 시작 + 2초까지만 부르는 중으로 봄
        if (l.realWords && !l.words.empty() && l.userEnd <= l.t + 0.05) e = std::min(e, l.words.back().t + 2.0);
        st.push_back(l.t + g.lyrics.offset); en.push_back(e + g.lyrics.offset);
    }
}
// 간주(전주·간주·후주) 건너뛰기: 다음 가사 3초 전으로. 노래하는 중에는 동작하지 않음 (반주기처럼)
static void jumpInterlude() {
    if (!g.song.loaded) return;
    std::vector<double> st, en; lyricStarts(st, en);
    if (st.empty()) { jumpNotice(T("싱크된 가사가 있어야 간주를 찾을 수 있어요")); return; }
    const double pos = g.song.posSec;
    int prev = -1; while (prev + 1 < (int)st.size() && st[prev + 1] <= pos + 0.05) ++prev;
    const bool singing = prev >= 0 && pos < en[prev] - 0.2;
    if (prev + 1 < (int)st.size()) {
        const double target = st[prev + 1] - 3.0;
        if (!singing && target - pos > 1.5) { act::seek(target); jumpNotice(T("간주 점프")); return; }
        jumpNotice(singing ? T("간주 중에만 건너뛸 수 있어요") : T("곧 가사가 나와요"));
        return;
    }
    // 마지막 줄 뒤 = 후주 → 곡 끝으로
    if (!singing && g.song.lenSec - pos > 3.0) { act::seek(g.song.lenSec - 1.5); jumpNotice(T("후주 점프")); return; }
    jumpNotice(singing ? T("간주 중에만 건너뛸 수 있어요") : T("곡이 곧 끝나요"));
}
// 한 소절(가사 한 줄) 앞으로/뒤로. 싱크 가사가 없으면 박자로 4박(한 마디), 그것도 없으면 5초
static void jumpBar(int dir) {
    if (!g.song.loaded) return;
    std::vector<double> st, en; lyricStarts(st, en);
    const double pos = g.song.posSec, lead = 0.4;
    if (!st.empty()) {
        int cur = -1; while (cur + 1 < (int)st.size() && st[cur + 1] - lead <= pos + 0.05) ++cur;
        int to;
        if (dir > 0) to = cur + 1;
        else to = (cur >= 0 && pos - (st[cur] - lead) > 1.2) ? cur : cur - 1;   // 줄 처음에서 조금 지났으면 그 줄 처음으로
        if (dir > 0 && to >= (int)st.size()) { jumpNotice(T("마지막 소절이에요")); return; }
        if (to < 0) { act::seek(0); jumpNotice(T("◀ 처음으로")); return; }
        act::seek(std::max(0.0, st[to] - lead));
        jumpNotice(dir > 0 ? T("한 소절 ▶") : T("◀ 한 소절"));
        return;
    }
    const double bar = g.song.analyzed && g.song.bpm > 30 ? 240.0 / g.song.bpm : 5.0;
    act::seek(std::max(0.0, pos + dir * bar));
    jumpNotice(dir > 0 ? T("한 소절 ▶") : T("◀ 한 소절"));
}

// 노래방 모드(채점 꺼짐) 가사 크기 ×1.0~×1.5
static void tjLyricsSize(float d) {
    if (g.tj.liveScore) { jumpNotice(T("채점을 끄면 가사 크기를 바꿀 수 있어요")); return; }
    g.tj.bigLyrics = std::clamp(std::round((g.tj.bigLyrics + d) * 20.0f) / 20.0f, 1.0f, 1.5f);
    char b[256]; snprintf(b, sizeof b, T("가사 크기 ×%.2f"), g.tj.bigLyrics); jumpNotice(b);
}

static void toggleTjLiveScore() {
    g.tj.liveScore = !g.tj.liveScore;
    g.notify(g.tj.liveScore ? T("노래방 모드 실시간 채점 켜짐 (S)") : T("노래방 모드 실시간 채점 꺼짐 (S)"), 1.6);
}

static void Shortcuts() {
    if (lyed::open || g.yts.open || lyexp::open) return;   // 가사 편집 중에는 편집기가 키를 씀
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput || g.lyrics.showSearch) return;
    if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) act::togglePlay();
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) act::seek(g.song.posSec - 5);
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) act::seek(g.song.posSec + 5);
    if (ImGui::IsKeyPressed(ImGuiKey_R, false) && !io.KeyCtrl) act::toggleRecord();
    if (ImGui::IsKeyPressed(ImGuiKey_B, false)) g.p.bypass = !g.p.bypass.load();
    if (ImGui::IsKeyPressed(ImGuiKey_M, false)) g.p.mute = !g.p.mute.load();
    if (ImGui::IsKeyPressed(ImGuiKey_N, false)) act::nextSong();
    if (ImGui::IsKeyPressed(ImGuiKey_P, false)) act::prevSong();
    if (ImGui::IsKeyPressed(ImGuiKey_T, false)) act::lyricsTap();
    if (ImGui::IsKeyPressed(ImGuiKey_LeftBracket)) act::lyricsOffset(io.KeyShift ? -0.5 : -0.1);
    if (ImGui::IsKeyPressed(ImGuiKey_RightBracket)) act::lyricsOffset(io.KeyShift ? 0.5 : 0.1);
    if (io.KeyCtrl) for (int i = 0; i < 7; ++i) if (ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_1 + i), false)) gPage = i;
    if (!g.tj.on && ImGui::IsKeyPressed(ImGuiKey_F11, false)) act::setTjMode(true);
    if (ImGui::IsKeyPressed(ImGuiKey_F1, false)) { if (g.tj.on) act::setTjMode(false); gPage = 7; }
    if (ImGui::IsKeyPressed(ImGuiKey_E, false) && !io.KeyCtrl && g.song.loaded) lyed::openEditor();
    if (!g.tj.on && ImGui::IsKeyPressed(ImGuiKey_G, false) && !io.KeyCtrl) g.pitchGraphOn = !g.pitchGraphOn;
    if (ImGui::IsKeyPressed(ImGuiKey_S, false) && !io.KeyCtrl) toggleTjLiveScore();
    if (ImGui::IsKeyPressed(ImGuiKey_J, false) && !io.KeyCtrl) jumpInterlude();
    if (ImGui::IsKeyPressed(ImGuiKey_K, false) && !io.KeyCtrl) act::setKaraoke(!g.karaoke);
    if (g.lyrics.guide.active && !g.lyrics.busy && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false))) act::lyricsSyncConfirm();
    if (ImGui::IsKeyPressed(ImGuiKey_L, false) && !io.KeyCtrl) {   // 싱크 가사 보이기/숨기기 (기본·노래방 모드 모드 따로)
        bool& v = g.tj.on ? g.tj.lyricsOn : g.kLyrics;
        v = !v;
        const std::string m = std::string(g.tj.on ? T("노래방 모드 ") : "") + (v ? T("싱크 가사 보이기") : T("싱크 가사 숨기기"));
        if (g.tj.on) jumpNotice(m); else g.notify(m, 1.6);
    }
    if (!g.tj.on && ImGui::IsKeyPressed(ImGuiKey_Y, false) && !io.KeyCtrl) {
        g.kVideo = !g.kVideo;
        g.notify(g.kVideo ? (g.ffmpegFound ? T("가사 화면에 유튜브 영상 켜기") : T("유튜브 영상 켜기 · 재생하려면 FFmpeg를 설치해 주세요")) : T("유튜브 영상 끄기"), 2.0);
    }
    if (g.tj.on && ImGui::IsKeyPressed(ImGuiKey_V, false) && !io.KeyCtrl) {   // 노래방 모드 배경 차례로 (고르지 않은 사진·동영상은 건너뜀)
        int pos = 0; for (int k = 0; k < kBgCount; ++k) if (kBgOrder[k] == g.tj.bg) pos = k;
        int b = g.tj.bg;
        for (int k = 0; k < kBgCount; ++k) {   // 설정 화면에 보이는 차례대로
            pos = (pos + 1) % kBgCount; b = kBgOrder[pos];
            if ((b == 8 && g.tj.bgImage.empty()) || (b == 9 && g.tj.bgVideo.empty()) || ((b == 9 || b == 10) && !g.ffmpegFound)) continue;
            break;
        }
        g.tj.bg = b; jumpNotice(std::string(T("배경: ")) + bgName(b));
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Period) && !io.KeyCtrl) jumpBar(+1);
    if (ImGui::IsKeyPressed(ImGuiKey_Comma) && !io.KeyCtrl) jumpBar(-1);
    if (io.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_Equal, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadAdd, false))) stepUiScale(+1);
    if (io.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_Minus, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract, false))) stepUiScale(-1);
    if (io.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_0, false) || ImGui::IsKeyPressed(ImGuiKey_Keypad0, false))) setUiScale(1.0f);
    if (g.tj.on && !io.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_Equal) || ImGui::IsKeyPressed(ImGuiKey_KeypadAdd))) tjLyricsSize(+0.05f);
    if (g.tj.on && !io.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_Minus) || ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract))) tjLyricsSize(-0.05f);
}

void guiSetPage(int p) { gPage = p; }
#include "gui_help.inl"
void guiHelpTest(int jump, const char* q) { help::jumpTo = jump; snprintf(help::query, sizeof help::query, "%s", q); }

static void DrawDropOverlay();
static void MetaEditPopup();
#include "gui_tj.inl"
void guiOpenLyricsEditor() { lyed::openEditor(); }
void guiEditorTestFuriPick(int run) { lyed::testFuriPick = run; }
void guiEditorTestSplit(bool chars) { lyed::makeUnits(lyed::sel, chars); lyed::utap = 2; }
void guiEditorTestK(int presses, double step) {
    for (int k = 0; k < presses; ++k) { lyed::kTap(); g.song.posSec += step; }
    for (int li = 0; li < 2 && li < (int)lyed::lines.size(); ++li) {
        const auto& e = lyed::lines[li];
        printf("line %d t=%.2f end=%.2f units:", li, e.t, e.end);
        for (auto& u : e.units) { printf(" [%s|%.2f|%d:", u.text.c_str(), u.t, u.morae); for (auto& m : u.moraKana) printf("%s,", m.c_str()); printf("]"); }
        printf("\n");
    }
    printf("sel=%d kLine=%d kUnit=%d kMora=%d\n", lyed::sel, lyed::kLine, lyed::kUnit, lyed::kMora);
}
void guiEditorTestPron(int unit) { using namespace lyed; uSelLine = sel; uSelA = uSelB = unit; pronFocus = true; showDetail = true; }
void guiEditorTestAllUnits() { lyed::makeUnitsAll(true); }
void guiEditorPronState() {
    using namespace lyed;
    printf("sel=%d uSel=%d", sel, uSelA);
    for (int i = 0; i < (int)lines.size(); ++i) { printf(" | L%d:", i); for (auto& u : lines[i].units) printf("[%s=%s]", u.text.c_str(), u.pron.c_str()); }
    printf("\n");
}
void guiEditorTestMerge() {
    using namespace lyed;
    makeUnits(sel, true);
    auto& e = lines[sel];
    printf("units:"); for (auto& u : e.units) printf(" [%s]", u.text.c_str()); printf("\n");
    mergeUnits(sel, 0, 1);
    e.units[0].pron = T("서머 레인");
    uSelLine = sel; uSelA = uSelB = 0;
    computeMorae(e);
    printf("merged:"); for (auto& u : e.units) printf(" [%s|%d]", u.text.c_str(), u.morae); printf("\n");
}
void guiOpenMetaEditor(int queueId) { metaed::openFor(queueId); }
int guiMetaEditingId() { return metaed::id; }
void guiMetaTestSearch() { metaed::searchOpen = true; snprintf(metaed::tq, sizeof metaed::tq, "%s %s", metaed::artist, metaed::title); }
void guiOpenExport() { lyed::open = false; lyexp::begin(g.lyrics.data, g.lyrics.offset, false); }
void guiCloseLyricsEditor() { lyed::open = false; lyed::tap = false; lyexp::open = false; if (metaed::id >= 0) metaed::wantClose = true; }

static void MetaEditPopup() {
    using namespace metaed;
    if (wantOpen) { ImGui::OpenPopup(T("곡 정보")); wantOpen = false; }
    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(ImVec2(std::min(px(560), ds.x * 0.9f), 0), ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImVec2(ds.x / 2, ds.y / 2), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(22), px(20)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(14));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImGui::ColorConvertU32ToFloat4(C_POPUP));
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, gLightNow ? ImVec4(0.1f, 0.1f, 0.15f, 0.35f) : ImVec4(0, 0, 0, 0.6f));
    if (ImGui::BeginPopupModal(T("곡 정보"), nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize)) {
        bool close = false, save = false;
        { FontScope f(FB, 18.0f); TextCol(C_WHITE, T("곡 정보 고치기")); }
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - px(30));
        if (IconButton("close", IC_CLOSE, 30)) close = true;
        {
            FontScope f(F, 12.0f);
            std::string o = orig; if (o.size() > 90) { o.resize(90); while (!o.empty() && (o.back() & 0xC0) == 0x80) o.pop_back(); if (!o.empty() && ((unsigned char)o.back() >= 0xC0)) o.pop_back(); o += "…"; }
            TextCol(C_FAINT, T("원래 이름: %s"), o.c_str());
        }
        ImGui::Dummy(ImVec2(0, px(6)));
        // ---- 썸네일
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float ts = px(104);
            const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + ts, a.y + ts);
            if (g.metaThumb.tex && g.metaThumb.forId == id) dl->AddImageRounded(ImTextureRef((ImTextureID)g.metaThumb.tex), a, b, ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, px(10));
            else {
                dl->AddRectFilled(a, b, C_CARD2, px(10));
                FontScope f(F, 11.5f);
                const char* m = g.metaThumb.loading ? T("불러오는 중…") : T("썸네일 없음");
                const ImVec2 ms = ImGui::CalcTextSize(m);
                dl->AddText(ImVec2(a.x + (ts - ms.x) / 2, a.y + (ts - ms.y) / 2), C_FAINT, m);
            }
            ImGui::Dummy(ImVec2(ts, ts));
            ImGui::SameLine(0, px(16));
            ImGui::BeginGroup();
            { FontScope f(FB, 14.0f); TextCol(C_TEXT, T("썸네일")); }
            { FontScope f(F, 11.5f); TextCol(C_FAINT, T("노래방 모드 제목 화면에 나와요. 이미지 파일을 이 창에 끌어 놓아도 돼요.")); }
            ImGui::Dummy(ImVec2(0, px(4)));
            if (Button(searchOpen ? T("찾기 닫기") : T("썸네일 찾기"), searchOpen, 0, 32)) {
                searchOpen = !searchOpen;
                if (searchOpen && !tq[0]) snprintf(tq, sizeof tq, "%s%s%s", artist, artist[0] && title[0] ? " " : "", title);
                if (!searchOpen) act::thumbSearchClose();
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("Apple Music · Deezer 같은 공식 음원 서비스의 앨범 커버나 유튜브 썸네일에서 고릅니다"));
            ImGui::SameLine(0, px(6));
            if (Button(T("내 이미지…"), false, 0, 32)) { std::string p; if (act::pickImageFile(p)) act::setSongThumb(id, p); }
            bool hasUser = false;
            { std::lock_guard<std::mutex> lk(g.qmx); for (auto& q : g.queue) if (q.id == id) hasUser = !q.userThumb.empty(); }
            if (hasUser) {
                ImGui::SameLine(0, px(6));
                if (Button(T("원래대로"), false, 0, 32)) act::setSongThumb(id, "");
                if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("고른 썸네일을 지우고 유튜브 썸네일로 되돌립니다"));
            }
            ImGui::EndGroup();
        }
        if (searchOpen) {
            auto& TS = g.ts;
            ImGui::Dummy(ImVec2(0, px(4)));
            static const char* srcs[] = {"Apple Music", "Deezer", "YouTube"};
            const float aw = ImGui::GetContentRegionAvail().x;
            const int r = Segmented("tssrc", tsSrc, srcs, 3, aw / S, 30);
            bool go = false;
            if (r >= 0 && r != tsSrc) { tsSrc = r; go = true; }
            ImGui::SetNextItemWidth(aw - px(84));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(12), px(8)));
            if (ImGui::InputTextWithHint("##tq", T("가수 제목"), tq, sizeof tq, ImGuiInputTextFlags_EnterReturnsTrue)) go = true;
            ImGui::PopStyleVar();
            ImGui::SameLine(0, px(8));
            if (Button(T("검색"), true, 76, 34)) go = true;
            if (go) act::thumbSearch(id, tsSrc, tq);
            if (!TS.msg.empty() && TS.forId == id) { FontScope f(F, 12.0f); TextCol(C_DIM, "%s", TS.msg.c_str()); }
            else if (TS.hits.empty() && !TS.busy) { FontScope f(F, 12.0f); TextCol(C_FAINT, T("공식 음원 서비스(Apple Music · Deezer)의 앨범 커버나 유튜브 영상 썸네일을 찾습니다")); }
            if (!TS.hits.empty() && TS.forId == id) {
                const float cell = px(96), gap = px(8);
                const int cols = std::max(1, (int)((aw + gap) / (cell + gap)));
                const int rows = ((int)TS.hits.size() + cols - 1) / cols;
                const float gh = std::min((cell + gap) * rows, (cell + gap) * 2.0f + px(4));
                ImGui::BeginChild("tsgrid", ImVec2(aw, gh), 0, ImGuiWindowFlags_NoBackground);
                ImDrawList* gdl = ImGui::GetWindowDrawList();
                for (int i = 0; i < (int)TS.hits.size(); ++i) {
                    const auto& h = TS.hits[i];
                    if (i % cols) ImGui::SameLine(0, gap);
                    ImGui::PushID(i);
                    const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + cell, a.y + cell);
                    if (ImGui::InvisibleButton("##t", ImVec2(cell, cell)) && !TS.picking) act::thumbPick(i);
                    const bool hv = ImGui::IsItemHovered();
                    if (h.tex) gdl->AddImageRounded(ImTextureRef((ImTextureID)h.tex), a, b, ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, px(8));
                    else gdl->AddRectFilled(a, b, C_CARD2, px(8));
                    if (TS.picking && TS.pickIndex == i) {
                        gdl->AddRectFilled(a, b, IM_COL32(0, 0, 0, 150), px(8));
                        FontScope f(F, 11.5f); const ImVec2 ms = ImGui::CalcTextSize(T("받는 중…"));
                        gdl->AddText(ImVec2(a.x + (cell - ms.x) / 2, a.y + (cell - ms.y) / 2), IM_COL32_WHITE, T("받는 중…"));
                    } else if (hv) {
                        gdl->AddRect(a, b, C_WHITE, px(8), 0, px(2));
                        ImGui::SetTooltip(T("%s\n%s\n누르면 이 그림으로 바꿉니다"), h.title.c_str(), h.sub.c_str());
                    }
                    ImGui::PopID();
                }
                ImGui::EndChild();
            }
            if (TS.busy && TS.forId == id) { FontScope f(F, 12.0f); TextCol(C_DIM, T("찾는 중…")); }
        }
        ImGui::Dummy(ImVec2(0, px(6)));
        const float fw = ImGui::GetContentRegionAvail().x;
        auto field = [&](const char* label, const char* id, char* buf, size_t n, const char* hint, bool focus) {
            Label(label);
            ImGui::SetNextItemWidth(fw);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(12), px(9)));
            if (focus && ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            if (ImGui::InputTextWithHint(id, hint, buf, n, ImGuiInputTextFlags_EnterReturnsTrue)) save = true;
            ImGui::PopStyleVar();
            ImGui::Dummy(ImVec2(0, px(4)));
        };
        field(T("제목"), "##mt", title, sizeof title, autoTitle.empty() ? T("곡 제목") : autoTitle.c_str(), true);
        field(T("가수"), "##ma", artist, sizeof artist, autoArtist.empty() ? T("가수 이름") : autoArtist.c_str(), false);
        const bool isCur = id == g.song.queueId && g.song.loaded;
        if (isCur) {
            ImGui::Dummy(ImVec2(0, px(2)));
            Toggle("refind", &refind);
            ImGui::SameLine(0, px(10)); TextCol(C_TEXT, T("이 정보로 가사 다시 찾기"));
            { FontScope f(F, 11.5f); TextCol(C_FAINT, T("켜면 지금 가사(직접 고친 싱크 포함)를 버리고 새로 찾아요.")); }
        }
        { FontScope f(F, 11.5f); TextCol(C_FAINT, T("예약 목록·위쪽 막대·노래방 모드 제목 화면에 이 이름이 나오고, 다음에 가사를 찾을 때도 씁니다.")); }
        ImGui::Dummy(ImVec2(0, px(8)));
        if (Button(T("자동으로"), false, 96, 34)) { title[0] = artist[0] = 0; act::setSongMeta(id, "", "", false); close = true; }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("고친 정보를 지우고 유튜브·파일 정보로 되돌립니다"));
        ImGui::SameLine(0, px(8));
        if (Button(T("제목 ↔ 가수"), false, 0, 34)) { char tmp[256]; memcpy(tmp, title, sizeof tmp); memcpy(title, artist, sizeof title); memcpy(artist, tmp, sizeof artist); }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("제목과 가수를 서로 바꿉니다"));
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - px(96 + 8 + 96));
        if (Button(T("취소"), false, 96, 34)) close = true;
        ImGui::SameLine(0, px(8));
        if (Button(T("저장"), true, 96, 34)) save = true;
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || wantClose) close = true;
        wantClose = false;
        if (save) {
            std::string t = trim(title), a = trim(artist);
            // 자동 값과 같으면 고친 것이 아님
            if (t == trim(autoTitle) && a == trim(autoArtist)) act::setSongMeta(id, "", "", isCur && refind);
            else act::setSongMeta(id, t.empty() ? trim(autoTitle) : t, a, isCur && refind);
            close = true;
        }
        if (close) { id = -1; searchOpen = false; act::thumbSearchClose(); act::metaThumbRelease(); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
}

// 파일을 끌어 오는 동안: 놓을 자리를 밝게 표시
static void DrawDropOverlay() {
    const auto& d = g.drop;
    if (!d.active) return;
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    const ImU32 acc = IM_COL32(90, 200, 255, 255);
    auto zone = [&](ImVec4 r, const std::string& title, const std::string& sub) {
        const ImVec2 a(r.x, r.y), b(r.z, r.w);
        fg->AddRectFilled(a, b, IM_COL32(20, 90, 140, 150), px(14));
        // 점선 테두리
        const float dash = px(10), gapL = px(6), th = px(2.5f), in = px(6);
        auto dline = [&](ImVec2 p0, ImVec2 p1) {
            const float len = std::hypot(p1.x - p0.x, p1.y - p0.y); if (len <= 0) return;
            const ImVec2 u((p1.x - p0.x) / len, (p1.y - p0.y) / len);
            for (float t = 0; t < len; t += dash + gapL) { const float e = std::min(len, t + dash); fg->AddLine(ImVec2(p0.x + u.x * t, p0.y + u.y * t), ImVec2(p0.x + u.x * e, p0.y + u.y * e), acc, th); }
        };
        dline(ImVec2(a.x + in, a.y + in), ImVec2(b.x - in, a.y + in)); dline(ImVec2(b.x - in, a.y + in), ImVec2(b.x - in, b.y - in));
        dline(ImVec2(b.x - in, b.y - in), ImVec2(a.x + in, b.y - in)); dline(ImVec2(a.x + in, b.y - in), ImVec2(a.x + in, a.y + in));
        const ImVec2 c((a.x + b.x) / 2, (a.y + b.y) / 2);
        ImVec2 t1, t2;
        { FontScope f(FB, 18.0f); t1 = ImGui::CalcTextSize(title.c_str()); }
        { FontScope f(F, 13.0f); t2 = ImGui::CalcTextSize(sub.c_str()); }
        const float bw = std::max(t1.x, t2.x) + px(48), bh = t1.y + t2.y + px(36);
        fg->AddRectFilled(ImVec2(c.x - bw / 2, c.y - t1.y - px(18)), ImVec2(c.x + bw / 2, c.y - t1.y - px(18) + bh), IM_COL32(8, 24, 40, 235), px(12));
        { FontScope f(FB, 18.0f); fg->AddText(ImVec2(c.x - t1.x / 2, c.y - t1.y - px(2)), IM_COL32_WHITE, title.c_str()); }
        { FontScope f(F, 13.0f); fg->AddText(ImVec2(c.x - t2.x / 2, c.y + px(6)), IM_COL32(210, 235, 255, 255), sub.c_str()); }
    };
    const ImVec4 whole(px(16), px(16), io.DisplaySize.x - px(16), io.DisplaySize.y - px(16));
    const bool onPage = !g.tj.on && gPage == 0;
    char b[256];
    if (d.nAudio > 0) {
        snprintf(b, sizeof b, T("음악·영상 %d개를 예약 목록에 추가"), d.nAudio);
        zone(onPage && gQueueRect.z > gQueueRect.x ? gQueueRect : whole, T("여기에 놓으세요"), b);
    }
    if (d.nLyrics > 0) {
        const bool ed = lyed::open;
        std::string sub = ed ? T("가사 편집기로 가져오기 (저장하면 적용)") : g.song.loaded ? T("지금 곡의 싱크 가사로 적용") : T("먼저 곡을 재생해 주세요");
        if (d.nLyrics > 1) sub += T(" · 첫 파일만");
        const ImVec4 r = (onPage && !ed && gStageRect.z > gStageRect.x) ? gStageRect : (d.nAudio > 0 ? ImVec4(whole.x, whole.y, whole.z, whole.y + (whole.w - whole.y) * 0.3f) : whole);
        zone(r, T("가사 파일"), sub);
    }
    if (d.nImage > 0) {
        if (metaed::id >= 0) zone(ImVec4(whole.x, whole.w - (whole.w - whole.y) * 0.3f, whole.z, whole.w), T("썸네일"), T("놓으면 이 곡의 썸네일로 바꿉니다"));
        else if (d.nAudio == 0 && d.nLyrics == 0) zone(whole, T("이미지"), T("곡 정보 창(연필 버튼)을 열고 놓으면 썸네일로 바뀌어요"));
    }
    if (d.nAudio == 0 && d.nLyrics == 0 && d.nImage == 0) zone(whole, T("지원하지 않는 파일"), T("음악·영상 파일 또는 가사 파일(lrc·srt·ass·vtt·txt)을 놓아 주세요"));
}

// 끌어 놓은 가사 파일: 편집기가 열려 있으면 편집기로, 아니면 false (지금 곡에 바로 적용은 플랫폼 쪽)
bool guiDropLyrics(const std::string& content, const std::string& ext) {
    if (!lyed::open) return false;
    std::string type;
    std::string txt = kara::lyricsFileToText(content, ext, type);
    if (type == "vtt") txt = lyricsToLRC(parseVTT(txt, g.song.lenSec));
    lyed::fromText(txt);
    lyed::tab = 0;
    g.notify(lyed::lines.empty() ? T("가사를 읽지 못했어요") : T("가사 파일을 가져왔어요 · 저장하면 적용됩니다"));
    return true;
}

static void guiDrawMain() {
    pickUiFonts();
    updateTheme();
    g.lyricsPanelVisible = false;
    gQueueRect = gStageRect = ImVec4(0, 0, 0, 0);
    if (g.tj.on) { DrawTJMode(); return; }
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::ColorConvertU32ToFloat4(C_BG));
    ImGui::Begin("root", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
                                      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PushFont(F, 14.5f * S);
    Shortcuts();
    const float topH = px(64), sideW = px(212);
    TopBar(io.DisplaySize.x, topH);
    ImGui::SetCursorPos(ImVec2(0, topH));
    Sidebar(sideW, io.DisplaySize.y - topH);
    // 콘텐츠
    const float pad = px(24);
    ImGui::SetCursorPos(ImVec2(sideW, topH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, px(20)));
    ImGui::BeginChild("content", ImVec2(io.DisplaySize.x - sideW, io.DisplaySize.y - topH), ImGuiChildFlags_AlwaysUseWindowPadding,
                      (gPage == 0 || gPage == 7) ? (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse) : 0);
    ImGui::PopStyleVar();
    {
        const char* titles[] = {T("노래방"), T("보컬"), T("공간"), T("피치"), T("녹음"), T("프리셋"), T("설정"), T("도움말"), T("리모컨")};
        const char* subs[] = {T("유튜브 링크나 파일로 바로 노래"), T("입력 · EQ · 컴프레서 · 디에서 · 하울링 억제"), T("리버브 · 에코 · 더블러/코러스"),
                                     T("키 변경 · 오토튠 · 화음"), T("내 노래를 파일로"), T("자주 쓰는 소리를 저장"), T("장치 · 두 번째 출력 · 유튜브 도구"), T("KaraEnv의 모든 기능 (F1)"), T("같은 Wi-Fi에서 휴대폰·PC 브라우저로 조작")};
        { FontScope f(FB, 26.0f); TextCol(C_WHITE, "%s", titles[gPage]); }
        ImGui::SameLine(0, px(14));
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(10));
        { FontScope f(F, 13.0f); TextCol(C_DIM, "%s", subs[gPage]); }
        ImGui::Dummy(ImVec2(0, px(6)));
    }
    const float cw = ImGui::GetContentRegionAvail().x, ch = ImGui::GetContentRegionAvail().y - px(2);
    switch (gPage) {
        case 0: PageKaraoke(cw, ch); break;
        case 1: PageVocal(cw, ch); break;
        case 2: PageSpace(cw, ch); break;
        case 3: PagePitch(cw, ch); break;
        case 4: PageRecord(cw, ch); break;
        case 5: PagePresets(cw, ch); break;
        case 7: help::Page(cw, ch); break;
        case 8: PageRemote(cw, ch); break;
        default: PageSettings(cw, ch); break;
    }
    ImGui::EndChild();
    // 토스트
    if (!g.toast.empty() && act::now() < g.toastUntil) {
        const float a = (float)std::clamp((g.toastUntil - act::now()) / 0.4, 0.0, 1.0);
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        FontScope f(F, 13.5f);
        const ImVec2 ts = ImGui::CalcTextSize(g.toast.c_str());
        const ImVec2 c(sideW + (io.DisplaySize.x - sideW) / 2, io.DisplaySize.y - px(48));
        const ImVec2 aa(c.x - ts.x / 2 - px(20), c.y - px(20)), bb(c.x + ts.x / 2 + px(20), c.y + px(20));
        dl->AddRectFilled(aa, bb, alpha(C_WHITE, a), px(20));
        dl->AddText(ImVec2(c.x - ts.x / 2, c.y - ts.y / 2), alpha(C_BLACK, a), g.toast.c_str());
    }
    LyricsSearchPopup();
    LyricsEditorPopup();
    if (lyexp::open && !lyexp::fromEditor) LyricsExportPopup();
    YtSearchPopup();
    PlaylistPopup();
    MetaEditPopup();
    UpdatePopup();
    DrawDropOverlay();
    ImGui::PopFont();
    ImGui::End();
    ImGui::PopStyleColor();
}

// ---------------------------------------------------------------- 시작 화면: KaraEnv 로고를 1초 보여 주고 빠르게 사라짐
static double gSplashT0 = -1;      // 처음 그린 시각 (-1: 아직)
static bool gSplashOff = false;    // 미리보기 등에서 끔
static void DrawSplash() {
    if (gSplashOff) return;
    const double now = act::now();
    if (gSplashT0 < 0) gSplashT0 = now;
    const float t = (float)(now - gSplashT0);
    const float hold = 1.0f, fade = 0.22f;
    if (t >= hold + fade) { gSplashOff = true; return; }
    const float k = t < hold ? 1.0f : 1.0f - smooth01((t - hold) / fade);           // 빠르게 페이드 아웃
    const float in = smooth01(t / 0.18f);                                            // 로고는 살짝 떠오르듯
    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    auto A = [&](ImU32 c, float a) { return alpha(c, a * k); };
    dl->AddRectFilled(ImVec2(0, 0), ds, A(IM_COL32(17, 18, 21, 255), 1.0f));
    // 로고 (B4 색 와이프): 심볼 위, 워드마크 아래
    const float sz = std::clamp(std::min(ds.x, ds.y) * 0.16f, px(84), px(150)) * (0.94f + 0.06f * in);
    const float em = std::max(px(22), sz * 0.24f), capH = em * 0.7f, gap = sz * 0.2f;
    const ImVec2 o(ds.x / 2 - sz / 2, ds.y / 2 - (sz + gap + capH) / 2 + (1 - in) * px(6));
    const float la = in;
    DrawLogoMark(dl, o, sz, k * la);
    dl->AddRect(o, ImVec2(o.x + sz, o.y + sz), A(IM_COL32(255, 255, 255, 18), la), 58 * sz / 256, 0, std::max(1.0f, px(1)));   // 어두운 바탕에서 타일 가장자리
    DrawWordmark(dl, ds.x / 2 - WordmarkWidth(em) / 2, o.y + sz + gap + capH / 2, em, A(IM_COL32(245, 245, 248, 255), la));
}
void guiSplashTest(float elapsed) { gSplashOff = elapsed < 0; gSplashT0 = elapsed < 0 ? -1 : act::now() - elapsed; }
void guiDraw() {
    guiDrawMain();
    DrawSplash();
}

// ====================================================================== 리모컨 (스마트폰·다른 PC 브라우저)
//  상태를 JSON 으로 만들고(UI 스레드), 브라우저가 보낸 명령(c=play&id=3 꼴)을 실행. 서버는 win/remote_server.cpp
static int gRemotePlayWhenReady = -1;   // 리모컨의 '바로 재생': 받기가 끝나면 틀 예약 번호
namespace rmt {
static void js(std::string& o, const std::string& s) {   // JSON 문자열
    o += '"';
    for (unsigned char c : s) {
        if (c == '"') o += "\\\""; else if (c == '\\') o += "\\\\";
        else if (c == '\n') o += "\\n"; else if (c == '\r') o += "\\r"; else if (c == '\t') o += "\\t";
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += (char)c;
    }
    o += '"';
}
static void jn(std::string& o, double v, int dec = 3) { char b[48]; snprintf(b, sizeof b, "%.*f", dec, std::isfinite(v) ? v : 0.0); o += b; }
static void jb(std::string& o, bool v) { o += v ? "true" : "false"; }
static void key(std::string& o, const char* k) { if (o.back() != '{' && o.back() != '[') o += ','; o += '"'; o += k; o += "\":"; }
// 조절값 표: 페이지의 카드·슬라이더
struct Param { const char* id; int card; const char* label; int kind; void* ptr; float lo, hi, step; int dec; float mul; const char* unit; };   // kind 0 실수 · 1 켬/끔 · 2 고르기
struct Card { const char* title; AB* on; };
static const Card* cards(int& n) {
    static const Card c[] = {{"입력", nullptr}, {"EQ", &g.p.eqOn}, {"컴프레서", &g.p.compOn}, {"디에서", &g.p.deessOn}, {"하울링 억제", &g.p.howlOn},
                             {"내 목소리 키", nullptr}, {"오토튠", &g.p.autotuneOn}, {"화음", &g.p.harmOn}, {"리버브", &g.p.reverbOn}, {"에코", &g.p.echoOn},
                             {"더블러 / 코러스", nullptr}, {"출력", nullptr}};
    n = (int)(sizeof c / sizeof c[0]); return c;
}
static const Param* params(int& n) {
    static const Param p[] = {
        {"inGain", 0, "입력 게인", 0, &g.p.inputGainDb, -24, 24, 0.5f, 1, 1, "dB"},
        {"gateOn", 0, "노이즈 게이트", 1, &g.p.gateOn, 0, 1, 1, 0, 1, ""},
        {"gate", 0, "게이트", 0, &g.p.gateThreshDb, -80, -20, 1, 0, 1, "dB"},
        {"eqLow", 1, "저음", 0, &g.p.eqLowDb, -12, 12, 0.5f, 1, 1, "dB"},
        {"eqMid", 1, "중음", 0, &g.p.eqMidDb, -12, 12, 0.5f, 1, 1, "dB"},
        {"eqHigh", 1, "고음", 0, &g.p.eqHighDb, -12, 12, 0.5f, 1, 1, "dB"},
        {"presence", 1, "프레즌스", 0, &g.p.presence, 0, 1, 0.01f, 0, 100, "%"},
        {"compTh", 2, "임계값", 0, &g.p.compThreshDb, -50, 0, 1, 0, 1, "dB"},
        {"compRatio", 2, "비율", 0, &g.p.compRatio, 1, 12, 0.1f, 1, 1, ":1"},
        {"compMakeup", 2, "메이크업", 0, &g.p.compMakeupDb, 0, 18, 0.5f, 1, 1, "dB"},
        {"deessTh", 3, "임계값", 0, &g.p.deessThreshDb, -60, -6, 1, 0, 1, "dB"},
        {"howlSens", 4, "감도", 0, &g.p.howlSens, 0, 1, 0.01f, 0, 100, "%"},
        {"keyShift", 5, "내 목소리 키", 0, &g.p.keyShift, -12, 12, 1, 0, 1, ""},
        {"atSpeed", 6, "보정 속도", 0, &g.p.atSpeed, 0, 1, 0.01f, 0, 100, "%"},
        {"atAmount", 6, "보정 강도", 0, &g.p.atAmount, 0, 1, 0.01f, 0, 100, "%"},
        {"harm1Db", 7, "볼륨", 0, &g.p.harm1Db, -24, 0, 0.5f, 1, 1, "dB"},
        {"rvType", 8, "종류", 2, &g.p.reverbType, 0, RV_COUNT - 1, 1, 0, 1, ""},
        {"rvMix", 8, "양", 0, &g.p.reverbMix, 0, 1, 0.01f, 0, 100, "%"},
        {"rvDecay", 8, "길이", 0, &g.p.reverbDecay, 0.3f, 2.5f, 0.05f, 2, 1, "×"},
        {"echoMix", 9, "양", 0, &g.p.echoMix, 0, 1, 0.01f, 0, 100, "%"},
        {"echoFb", 9, "반복", 0, &g.p.echoFeedback, 0, 0.9f, 0.01f, 0, 100, "%"},
        {"echoTime", 9, "시간", 0, &g.p.echoTimeMs, 40, 1500, 10, 0, 1, "ms"},
        {"modMode", 10, "종류", 2, &g.p.modMode, 0, 2, 1, 0, 1, ""},
        {"modMix", 10, "양", 0, &g.p.modMix, 0, 1, 0.01f, 0, 100, "%"},
        {"voiceDb", 11, "내 목소리", 0, &g.p.voiceDb, -30, 12, 0.5f, 1, 1, "dB"},
        {"mrDb", 11, "반주", 0, &g.p.mrDb, -40, 6, 0.5f, 1, 1, "dB"},
    };
    n = (int)(sizeof p / sizeof p[0]); return p;
}
static float pget(const Param& p) {
    if (p.kind == 1) return ((AB*)p.ptr)->load() ? 1.0f : 0.0f;
    if (p.kind == 2) return (float)((AI*)p.ptr)->load();
    return ((AF*)p.ptr)->load();
}
static void pset(const Param& p, float v) {
    v = std::clamp(v, p.lo, p.hi);
    if (p.kind == 1) ((AB*)p.ptr)->store(v >= 0.5f);
    else if (p.kind == 2) ((AI*)p.ptr)->store((int)std::lround(v));
    else ((AF*)p.ptr)->store(v);
}
static std::string optNames(const Param& p) {   // 고르기 칸의 이름들 (JSON 배열)
    std::string o = "[";
    const int n = (int)p.hi + 1;
    for (int i = 0; i < n; ++i) {
        if (i) o += ',';
        if (p.ptr == &g.p.reverbType) js(o, reverbTypeName(i));
        else { const char* m[] = {T("끔"), T("더블러"), T("코러스")}; js(o, m[std::clamp(i, 0, 2)]); }
    }
    return o + "]";
}
static int curQueueId() { return g.song.loaded ? g.song.queueId : -1; }
static std::string itemYtIdUi(const QueueItem& q) {   // 유튜브 영상 번호 (썸네일용)
    if (!q.isUrl) return {};
    if (!q.ytId.empty()) return q.ytId;
    const std::string& u = q.source;
    size_t p = u.find("v=");
    if (p != std::string::npos) p += 2;
    else if ((p = u.find("youtu.be/")) != std::string::npos) p += 9;
    else if ((p = u.find("/shorts/")) != std::string::npos) p += 8;
    else return {};
    std::string id;
    while (p < u.size() && (isalnum((unsigned char)u[p]) || u[p] == '-' || u[p] == '_')) id += u[p++];
    return id.size() == 11 ? id : std::string();
}
}  // namespace rmt

// 사용자가 고른 커버 그림의 표시 (경로가 바뀌면 달라짐 → 브라우저 캐시를 새로)
static std::string artTag(const std::string& path) {
    if (path.empty()) return {};
    char b[24]; snprintf(b, sizeof b, "%llx", (unsigned long long)std::hash<std::string>{}(path)); return b;
}
std::string guiDeviceName(const std::string& ua) { return rmui::parseUa(ua, "").name; }
void guiRemoteState(std::string& slow, std::string& fast) {
    using namespace rmt;
    if (gRemotePlayWhenReady >= 0) {   // '바로 재생': 다 받고 (보컬 분리를 하면 그것까지) 끝나면 틂
        int st = -1, sep = 0;
        { std::lock_guard<std::mutex> lk(g.qmx); for (auto& q : g.queue) if (q.id == gRemotePlayWhenReady) { st = q.st; sep = q.sepState; } }
        if (st < 0 || st == QueueItem::Failed) gRemotePlayWhenReady = -1;
        else if (st == QueueItem::Ready && sep != QueueItem::SepWaiting && sep != QueueItem::SepRunning) {
            if (g.song.queueId != gRemotePlayWhenReady) act::playQueue(gRemotePlayWhenReady);
            gRemotePlayWhenReady = -1;
        }
    }
    // ---- 빠른 상태: 재생 위치 · 가사 · 점수 · 레벨
    std::string f = "{";
    key(f, "pl"); jb(f, g.song.playing); key(f, "ld"); jb(f, g.song.loaded); key(f, "lo"); jb(f, g.song.loading);
    key(f, "lm"); js(f, g.song.loadMsg);
    key(f, "pos"); jn(f, g.song.posSec, 2); key(f, "len"); jn(f, g.song.lenSec, 2);
    key(f, "key"); f += std::to_string(g.song.mrKey); key(f, "tempo"); jn(f, g.song.tempo, 2);
    key(f, "pp"); jn(f, g.song.procProgress, 2);
    {   // 가사 창: 지금 줄부터 4줄 (단어 시각 포함) — 브라우저가 시계를 이어 가며 부드럽게 칠함
        key(f, "ly"); f += '{';
        const auto L = g.lyrics.data;
        const double t = g.song.posSec - g.lyrics.offset;
        key(f, "off"); jn(f, g.lyrics.offset, 3);
        key(f, "on"); jb(f, L && L->synced && !L->lines.empty());
        key(f, "lines"); f += '[';
        if (L && L->synced && !L->lines.empty()) {
            const int i = std::max(0, L->lineAt(t));
            for (int k = i; k < std::min((int)L->lines.size(), i + 4); ++k) {
                const LyLine& l = L->lines[k];
                if (f.back() != '[') f += ',';
                f += '{'; key(f, "t"); jn(f, l.t, 3);
                const double e = l.end > 0 ? l.end : (k + 1 < (int)L->lines.size() ? L->lines[k + 1].t : l.t + 6);
                key(f, "e"); jn(f, e, 3);
                key(f, "w"); f += '[';
                for (auto& w : l.words) { if (f.back() != '[') f += ','; f += '['; jn(f, w.t, 3); f += ','; jn(f, w.end, 3); f += ','; js(f, w.text); f += ']'; }
                f += ']';
                if (l.words.empty()) { key(f, "x"); js(f, l.text); }
                // 화면과 같은 3단: 원문(m) · 한자 위 후리가나(fu: [글자 시작, 글자 수, 읽기]) · 아래 한글 독음(sg: [원문 글자 수, 독음, 붙임])
                std::vector<RubySeg> segs;
                if (!l.ruby.empty()) segs = l.ruby; else segs.push_back({lineDisplay(l), ""});
                std::string mainTxt; for (auto& sg : segs) mainTxt += sg.text;
                key(f, "m"); js(f, mainTxt);
                if (l.japanese) { key(f, "jp"); f += '1'; }
                std::vector<Furi> fu;
                if (g.lyrics.furiOn) fu = l.furi;
                if (overOn() && !l.japanese) for (const auto& o : overReadings(mainTxt)) fu.push_back({o.start, o.len, o.kana});
                if (!fu.empty()) {
                    std::sort(fu.begin(), fu.end(), [](const Furi& a, const Furi& b) { return a.start < b.start; });
                    auto cpAt = [&](size_t byte) { return cpCount(mainTxt.substr(0, std::min(byte, mainTxt.size()))); };
                    key(f, "fu"); f += '['; uint32_t lastEnd = 0;
                    for (const Furi& x : fu) {
                        if (x.start + x.len > mainTxt.size() || x.start < lastEnd || x.len == 0) continue;   // 겹치면 앞의 것만
                        lastEnd = x.start + x.len;
                        if (f.back() != '[') f += ',';
                        const int a = cpAt(x.start), b = cpAt(x.start + x.len);
                        f += '['; f += std::to_string(a); f += ','; f += std::to_string(b - a); f += ','; js(f, x.kana); f += ']';
                    }
                    f += ']';
                }
                if (g.lyrics.rubyOn && !l.ruby.empty() && g.lang != LANG_JA) {
                    bool any = false; for (auto& sg : segs) if (!sg.ruby.empty()) any = true;
                    if (any) {
                        key(f, "sg"); f += '[';
                        for (auto& sg : segs) { if (f.back() != '[') f += ','; f += '['; f += std::to_string(cpCount(sg.text)); f += ','; js(f, sg.ruby); f += ','; f += sg.glue ? '1' : '0'; f += ']'; }
                        f += ']';
                    }
                }
                f += '}';
            }
        }
        f += "]}";
    }
    {   // (예전 페이지용) 지금 줄 · 다음 줄
        std::string cur, nxt, rb; float frac = 0;
        if (auto L = g.lyrics.data) {
            const double t = g.song.posSec - g.lyrics.offset;
            if (L->synced && !L->lines.empty()) {
                const int i = L->lineAt(t);
                if (i >= 0) {
                    const LyLine& l = L->lines[i];
                    const bool ended = l.end > 0 && t > l.end + 0.3;
                    if (!ended) {
                        cur = lineDisplay(l);
                        frac = std::clamp(sungChars(l, t) / (float)std::max(1, cpCount(cur)), 0.0f, 1.0f);
                        if (g.lyrics.rubyOn) for (auto& s : l.ruby) { if (!s.ruby.empty()) { if (!rb.empty() && !s.glue) rb += ' '; rb += s.ruby; } }
                    }
                    if (i + 1 < (int)L->lines.size()) nxt = lineDisplay(L->lines[i + 1]);
                } else nxt = lineDisplay(L->lines[0]);
            }
        }
        key(f, "ln"); js(f, cur); key(f, "rb"); js(f, rb); key(f, "lf"); jn(f, frac, 3); key(f, "nx"); js(f, nxt);
    }
    const bool fin = g.finalScore >= 0 && !g.song.playing;
    key(f, "sc"); f += std::to_string(fin ? g.finalScore : (int)std::lround(g.scorer.liveScore(g.scoreMode)));
    key(f, "scf"); jb(f, fin); key(f, "scon"); jb(f, g.scoring);
    key(f, "rec"); jb(f, g.recording); key(f, "recs"); jn(f, g.recSec, 1);
    key(f, "inPk"); jn(f, g.st.inPk, 3); key(f, "outPk"); jn(f, g.st.outPk, 3);
    key(f, "toast"); js(f, act::now() < g.toastUntil ? g.toast : std::string());
    {   // 예약 목록의 진행률만 (자주 바뀜)
        key(f, "qp"); f += '[';
        std::lock_guard<std::mutex> lk(g.qmx);
        for (auto& q : g.queue) {
            if (f.back() != '[') f += ',';
            f += '['; f += std::to_string(q.id); f += ','; jn(f, q.progress, 2); f += ','; jn(f, q.sepProgress, 2); f += ']';
        }
        f += ']';
    }
    f += '}';
    fast.swap(f);
    // ---- 느린 상태: 곡 정보 · 목록 · 검색 · 효과 · 화면 설정 · 화면 글자
    std::string s = "{";
    key(s, "ver"); js(s, KARAENV_VERSION_SHORT);
    key(s, "lang"); s += std::to_string(g.lang);
    key(s, "title"); {
        std::string t = g.song.title;
        { std::lock_guard<std::mutex> lk(g.qmx); for (auto& q : g.queue) if (q.id == g.song.queueId) t = q.displayTitle(); }
        js(s, t);
    }
    key(s, "qid"); s += std::to_string(curQueueId());
    key(s, "bpm"); jn(s, g.song.bpm, 0);
    key(s, "keyName"); js(s, g.song.analyzed ? tjm::keyName(g.song.keyRoot + g.song.mrKey, g.song.keyMinor) : std::string());
    {   // 앨범 커버: 사용자가 고른 그림(ut: 바뀌면 달라지는 표시, 웹은 /art 로 받음) 이 먼저, 없으면 유튜브 썸네일
        std::string y, u; std::lock_guard<std::mutex> lk(g.qmx);
        std::string au; bool auBad = false;   // 이 기기에서 듣기: 틀고 있는 파일 표시 (바뀌면 다시 받음) · 브라우저가 못 트는 형식
        for (auto& q : g.queue) if (q.id == g.song.queueId) {
            y = itemYtIdUi(q); u = artTag(q.userThumb);
            if (g.song.loaded && q.st == QueueItem::Ready && !q.playPath().empty()) {
                std::string ext = q.playPath(); const size_t d = ext.find_last_of('.'); ext = d == std::string::npos ? "" : ext.substr(d);
                for (auto& ch : ext) ch = (char)tolower((unsigned char)ch);
                if (ext == ".wma" || ext == ".avi" || ext.empty()) auBad = true; else au = artTag(q.playPath());
            }
        }
        key(s, "thumb"); js(s, y); key(s, "ut"); js(s, u); key(s, "au"); js(s, au); key(s, "auBad"); jb(s, auBad);
    }
    {   // 예약 목록
        key(s, "q"); s += '[';
        std::lock_guard<std::mutex> lk(g.qmx);
        for (auto& q : g.queue) {
            if (s.back() != '[') s += ',';
            s += '{';
            key(s, "id"); s += std::to_string(q.id); key(s, "t"); js(s, q.displayTitle()); key(s, "st"); s += std::to_string((int)q.st);
            key(s, "stage"); js(s, q.stage); key(s, "err"); js(s, q.err); key(s, "url"); jb(s, q.isUrl); key(s, "yt"); js(s, itemYtIdUi(q)); key(s, "ut"); js(s, artTag(q.userThumb));
            key(s, "mv"); jb(s, q.mv); key(s, "sep"); s += std::to_string(q.sepState); key(s, "sk"); s += std::to_string(q.sepKind);
            key(s, "sstage"); js(s, q.sepStage); key(s, "serr"); js(s, q.sepErr); key(s, "orig"); jb(s, q.useOrig);
            s += '}';
        }
        s += ']';
    }
    key(s, "auto"); jb(s, g.autoNext); key(s, "sepMode"); s += std::to_string(g.sepMode); key(s, "sepAi"); jb(s, g.sepAiReady);
    key(s, "tools"); jb(s, g.ytdlpFound); key(s, "toolsBusy"); jb(s, g.toolsBusy);
    {   // 유튜브 검색 (리모컨에서 한 검색만, 프로그램 검색 창과 따로)
        auto& Y = g.ytsRemote;
        key(s, "ys"); s += '{';
        key(s, "open"); jb(s, Y.open); key(s, "busy"); jb(s, Y.busy); key(s, "msg"); js(s, Y.busy && Y.msg == T("유튜브에서 찾는 중…") ? std::string() : Y.msg); key(s, "q"); js(s, Y.query);
        key(s, "hits"); s += '[';
        for (auto& h : Y.hits) {
            if (s.back() != '[') s += ',';
            s += '{'; key(s, "id"); js(s, h.id); key(s, "t"); js(s, h.title); key(s, "ch"); js(s, h.channel);
            key(s, "dur"); jn(s, h.dur, 0); key(s, "views"); s += std::to_string(h.views); key(s, "added"); jb(s, h.added); s += '}';
        }
        s += "]}";
    }
    {   // 재생목록 (리모컨에서 연 것만): 웹이 곡을 골라 pladd 로 보냄
        auto& P = g.plRemote;
        key(s, "pl"); s += '{';
        key(s, "open"); jb(s, P.open); key(s, "busy"); jb(s, P.busy); key(s, "gen"); s += std::to_string(P.gen);
        key(s, "msg"); js(s, P.busy && P.msg == T("재생목록을 불러오는 중…") ? std::string() : P.msg); key(s, "title"); js(s, P.title);
        key(s, "items"); s += '[';
        for (auto& it : P.items) {
            if (s.back() != '[') s += ',';
            s += '['; js(s, it.id); s += ','; js(s, it.title); s += ','; js(s, it.channel); s += ','; jn(s, it.dur, 0); s += ','; s += it.avail ? '1' : '0'; s += ']';
        }
        s += "]}";
    }
    {   // 효과
        key(s, "vk"); jb(s, g.karaoke); key(s, "bypass"); jb(s, g.p.bypass.load()); key(s, "mute"); jb(s, g.p.mute.load());
        int nc = 0; const Card* C = cards(nc);
        key(s, "cards"); s += '[';
        for (int i = 0; i < nc; ++i) { if (s.back() != '[') s += ','; s += '{'; key(s, "t"); js(s, C[i].title[0] == 'E' ? std::string(C[i].title) : std::string(T(C[i].title))); key(s, "on"); if (C[i].on) jb(s, C[i].on->load()); else s += "null"; s += '}'; }
        s += ']';
        int np = 0; const Param* P = params(np);
        key(s, "params"); s += '[';
        for (int i = 0; i < np; ++i) {
            const Param& p = P[i];
            if (s.back() != '[') s += ',';
            s += '{'; key(s, "id"); js(s, p.id); key(s, "c"); s += std::to_string(p.card); key(s, "l"); js(s, T(p.label)); key(s, "k"); s += std::to_string(p.kind);
            key(s, "v"); jn(s, pget(p), 4); key(s, "lo"); jn(s, p.lo, 3); key(s, "hi"); jn(s, p.hi, 3); key(s, "st"); jn(s, p.step, 3);
            key(s, "d"); s += std::to_string(p.dec); key(s, "m"); jn(s, p.mul, 1); key(s, "u"); js(s, p.unit);
            if (p.kind == 2) { key(s, "o"); s += optNames(p); }
            s += '}';
        }
        s += ']';
        key(s, "presets"); s += '[';
        for (int i = 0; i < act::builtinPresetCount(); ++i) { if (s.back() != '[') s += ','; js(s, T(act::builtinPresetName(i))); }
        s += ']';
        key(s, "upresets"); s += '[';
        for (auto& n : g.userPresets) { if (s.back() != '[') s += ','; js(s, n); }
        s += ']';
        key(s, "curPreset"); js(s, g.currentPreset);
    }
    {   // 화면
        key(s, "tj"); jb(s, g.tj.on); key(s, "tjLyr"); jb(s, g.tj.lyricsOn); key(s, "kLyr"); jb(s, g.kLyrics); key(s, "ruby"); jb(s, g.lyrics.rubyOn); key(s, "furi"); jb(s, g.lyrics.furiOn); key(s, "live"); jb(s, g.tj.liveScore);
        key(s, "graph"); jb(s, g.pitchGraphOn); key(s, "kVideo"); jb(s, g.kVideo); key(s, "big"); jn(s, g.tj.bigLyrics, 2);
        key(s, "bg"); s += std::to_string(g.tj.bg);
        key(s, "bgs"); s += '[';
        for (int k = 0; k < kBgCount; ++k) {
            const int b = kBgOrder[k];
            if ((b == 8 && g.tj.bgImage.empty()) || (b == 9 && g.tj.bgVideo.empty())) continue;
            if (s.back() != '[') s += ',';
            s += '['; s += std::to_string(b); s += ','; js(s, bgName(b)); s += ']';
        }
        s += ']';
        key(s, "style"); s += std::to_string(g.lyrics.style); key(s, "lscale"); jn(s, g.lyrics.scale, 2); key(s, "off"); jn(s, g.lyrics.offset, 2);
        key(s, "lstat"); js(s, g.lyrics.status); key(s, "theme"); s += std::to_string(g.theme); key(s, "smode"); s += std::to_string(g.scoreMode);
        key(s, "guide"); jb(s, g.lyrics.guide.active);
    }
    {   // 페이지 글자 (화면 언어에 맞춤)
        key(s, "ui"); s += '{';
        const char* kv[][2] = {
            {"now", "재생"}, {"queue", "예약 목록"}, {"fx", "보컬"}, {"screen", "화면"}, {"noSong", "노래할 곡을 골라 주세요"},
            {"search", "유튜브 링크 또는 제목·가수로 검색"}, {"add", "추가"}, {"find", "검색"}, {"reserve", "예약"}, {"reserved", "예약됨"},
            {"autoNext", "자동으로 다음 곡"}, {"sep", "내려받을 때 보컬 분리"}, {"sep0", "보컬 분리 안 함"}, {"sep1", "보컬 분리 (빠름)"}, {"sep2", "AI 보컬 분리 (고음질)"},
            {"orig", "원본"}, {"mr", "MR"}, {"retry", "다시 시도"}, {"mv", "뮤직 비디오"}, {"jump", "간주 점프"}, {"key", "MR 키"}, {"tempo", "템포"},
            {"vk", "VOCAL EFFECT"}, {"bypass", "바이패스"}, {"mute", "음소거"}, {"presets", "기본 프리셋"}, {"upresets", "내 프리셋"},
            {"tj", "노래방 모드"}, {"lyr", "싱크 가사"}, {"live", "실시간 채점"}, {"graph", "음정 그래프"}, {"kvideo", "유튜브 영상"},
            {"bg", "노래방 모드 배경"}, {"big", "노래방 모드 가사 크기 (실시간 채점 꺼짐)"}, {"lsize", "가사 크기"}, {"sync", "가사 싱크"}, {"tap", "탭 싱크"},
            {"style", "스타일"}, {"rec", "녹음"}, {"score", "점수"}, {"theme", "테마"}, {"t0", "나이트 모드"}, {"t1", "라이트 모드"}, {"t2", "윈도우 설정 따름"},
            {"st0", "TJ 스타일"}, {"st1", "KY 스타일"}, {"st2", "모던"}, {"st3", "JS 스타일"}, {"wait", "대기"}, {"fail", "오류"}, {"empty", "예약한 곡이 없어요"},
            {"close", "닫기"}, {"conn", "PC에 연결하는 중…"}, {"lost", "PC와 연결이 끊겼어요 · 다시 연결하는 중"}, {"confirm", "맞아요"}, {"guideQ", "첫 소절 싱크가 맞나요?"},
            {"smode", "채점"}, {"sm0", "상냥함"}, {"sm1", "보통"}, {"sm2", "엄격함"}, {"remote", "리모컨"}, {"recOn", "녹음 중"},
            {"playNow", "바로 재생"}, {"rtheme", "리모컨 화면 테마"}, {"appTheme", "프로그램 테마"}, {"rt0", "기기 설정 따름"}, {"rt1", "다크"}, {"rt2", "라이트"},
            {"noLyr", "싱크 가사가 없어요"}, {"vol", "볼륨"}, {"results", "검색 결과"}, {"display", "표시"}, {"lyrics", "가사"}, {"blocked", "PC에서 이 기기의 연결을 막았어요"},
            {"order", "순서"}, {"remove", "지우기"}, {"playing", "재생 중"}, {"connected", "연결됨"}, {"offline", "연결 끊김"}, {"play", "재생"}, {"lyBig", "가사 창 크게"}, {"lySmall", "가사 창 작게"}, {"lyFull", "전체 화면"}, {"lyExit", "전체 화면 끝내기"}, {"lyGrip", "끌어서 가사 창 높이 바꾸기 · 두 번 누르면 처음 크기"},
            {"reauth", "접속 코드가 바뀌었거나 연결이 막혔어요. PC의 QR 코드를 다시 찍어 주세요."}, {"lsFull", "지금 듣는 기기가 많아요 (최대 6대) · 잠시 뒤 다시 해 볼게요"},
            {"pl", "재생목록"}, {"plSel", "{n}곡 중 {m}곡 선택"}, {"selAll", "모두 선택"}, {"selNone", "모두 해제"}, {"plAdd", "{m}곡 예약"}, {"plNA", "볼 수 없는 영상 (비공개·삭제)"}, {"plLoad", "재생목록을 불러오는 중…"},
            {"listen", "이 기기에서 듣기"}, {"lsSub", "PC에서 트는 반주를 이 기기로 받아 PC와 맞춰 틀어요 (마이크 목소리·보컬 이펙트는 빠져요)"},
            {"lsUnmute", "소리 켜기"}, {"lsWait", "곡을 틀면 받기 시작해요"}, {"lsBad", "이 곡은 브라우저에서 틀 수 없는 형식이에요"}, {"lsErr", "곡을 받지 못했어요"},
            {"lsTap", "브라우저가 소리를 막았어요"}, {"lsTapB", "눌러서 소리 켜기"}, {"lsLoad", "받는 중"}, {"lsReady", "준비됨"},
            {"lsKey", "키 변경은 이 기기 소리에 반영되지 않아요"}, {"lsSync", "소리 맞추기 (빠르게 +)"},
            {"rGuest", "게스트"}, {"rUser", "일반"}, {"rAdmin", "관리자"}, {"roleIs", "이 기기 권한"},
            {"guestNote", "게스트는 곡 검색과 예약만 할 수 있어요. 더 많은 조작이 필요하면 PC의 '리모컨' 탭에서 이 기기의 권한을 바꿔 주세요."},
            {"userNote", "일반 권한: 재생·정지, 이전/다음 곡, 재생 바, 키·템포, 간주 점프, 한 소절 이동과 곡 예약을 할 수 있어요."},
            {"rubyL", g.lang == LANG_JA ? "한국어·영어 가사 위에 가타카나 읽기" : "일본어 가사 아래에 한글 독음"}, {"furiL", "한자 위에 후리가나"}, {"tools", "유튜브 도구를 처음 한 번 받는 중이에요 (1~2분) · 끝나면 바로 검색해요"},
        };
        for (auto& p : kv) { key(s, p[0]); js(s, T(p[1])); }
        s += '}';
    }
    s += '}';
    slow.swap(s);
}

namespace rmt {
// 리모컨에서 온 주소는 유튜브만 (PC 가 다른 주소 — 공유기 관리 페이지 같은 집 안 기기 — 에 접속하지 않게)
bool youtubeOnly(const std::string& u) {
    std::string r;
    if (u.rfind("https://", 0) == 0) r = u.substr(8); else if (u.rfind("http://", 0) == 0) r = u.substr(7); else return false;
    const size_t e = r.find_first_of("/?#"); std::string host = r.substr(0, e);
    if (host.find('@') != std::string::npos || host.find('\\') != std::string::npos) return false;
    const size_t c = host.find(':'); if (c != std::string::npos) host = host.substr(0, c);   // 포트는 빼고 비교 (주소는 그대로)
    for (auto& ch : host) ch = (char)tolower((unsigned char)ch);
    if (u.find('\\') != std::string::npos || u.size() > 500) return false;
    static const char* ok[] = {"youtube.com", "www.youtube.com", "m.youtube.com", "music.youtube.com", "youtu.be"};
    for (const char* h : ok) if (host == h) return c == std::string::npos;   // 포트가 붙은 주소는 받지 않음
    return false;
}
}
void guiRemoteExec(const std::string& cmd) {
    using namespace rmt;
    auto get = [&](const char* k) -> std::string {
        const std::string n = std::string(k) + "=";
        size_t p = 0;
        while (p < cmd.size()) {
            size_t e = cmd.find('&', p); if (e == std::string::npos) e = cmd.size();
            if (cmd.compare(p, n.size(), n) == 0) {
                std::string v = cmd.substr(p + n.size(), e - p - n.size()), o;
                for (size_t i = 0; i < v.size(); ++i) {
                    if (v[i] == '+') o += ' ';
                    else if (v[i] == '%' && i + 2 < v.size()) { o += (char)strtol(v.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; }
                    else o += v[i];
                }
                return o;
            }
            p = e + 1;
        }
        return {};
    };
    const std::string c = get("c");
    const double v = atof(get("v").c_str());
    const int id = atoi(get("id").c_str());
    const bool on = v >= 0.5;
    // 곡을 예약할 때 고른 보컬 분리 (s=0/1/2, 없으면 프로그램 설정). AI 파일이 없으면 빠른 분리로
    int sepParam = -1;
    { const std::string sv = get("s"); if (!sv.empty()) { sepParam = std::clamp(atoi(sv.c_str()), 0, 2); if (sepParam == 2 && !g.sepAiReady) sepParam = 1; } }
    if (c == "play") act::togglePlay();
    else if (c == "stop") act::stopSong();
    else if (c == "next") act::nextSong();
    else if (c == "prev") act::prevSong();
    else if (c == "seek") { if (g.song.loaded) act::seek(std::clamp(v, 0.0, std::max(0.0, g.song.lenSec - 0.5))); }
    else if (c == "seekrel") { if (g.song.loaded) act::seek(std::max(0.0, g.song.posSec + v)); }
    else if (c == "jump") jumpInterlude();
    else if (c == "bar") jumpBar(v > 0 ? 1 : -1);
    else if (c == "key") act::setKeyTempo(std::clamp(get("abs").size() ? (int)v : g.song.mrKey + (int)v, -12, 12), g.song.tempo);
    else if (c == "tempo") act::setKeyTempo(g.song.mrKey, std::clamp(get("abs").size() ? (float)v : std::round((g.song.tempo + (float)v) * 100) / 100, 0.5f, 1.5f));
    else if (c == "vk") act::setKaraoke(on);
    else if (c == "bypass") g.p.bypass = on;
    else if (c == "mute") g.p.mute = on;
    else if (c == "card") { int n = 0; const Card* C = cards(n); if (id >= 0 && id < n && C[id].on) C[id].on->store(on); }
    else if (c == "p") { int n = 0; const Param* P = params(n); const std::string pid = get("id"); for (int i = 0; i < n; ++i) if (pid == P[i].id) pset(P[i], (float)v); }
    else if (c == "preset") { if (id >= 0 && id < act::builtinPresetCount()) act::builtinPreset(id); }
    else if (c == "upreset") { const std::string n = get("n"); for (auto& u : g.userPresets) if (u == n) { act::loadPreset(n); break; } }
    else if (c == "add") {
        std::string u = trim(get("u"));
        const int sp = sepParam;
        if (u.rfind("www.", 0) == 0 || u.rfind("youtu", 0) == 0 || u.rfind("m.youtube", 0) == 0 || u.rfind("music.youtube", 0) == 0) u = "https://" + u;
        if (rmt::youtubeOnly(u)) act::addUrl(u, std::string(), sp, true);   // 재생목록이면 웹에서 곡을 고름 (PC 에 창을 띄우지 않음)
        else g.notify(T("리모컨에서는 유튜브 주소만 예약할 수 있어요"), 3);
    }
    else if (c == "search") { const std::string q = trim(get("q")); if (!q.empty()) act::ytSearchRemote(q); }
    else if (c == "ysclose") act::ytSearchRemoteClose();
    else if (c == "plclose") act::playlistClose(true);
    else if (c == "pladd") {   // m: 곡마다 1(고름)/0 — 같은 목록(gen)일 때만
        auto& P = g.plRemote; const std::string m = get("m");
        if (P.open && !P.busy && atoi(get("g").c_str()) == P.gen) {
            for (size_t i = 0; i < P.items.size(); ++i) P.items[i].sel = i < m.size() && m[i] == '1' && P.items[i].avail;
            P.sep = sepParam >= 0 ? sepParam : P.sep;
            act::playlistAdd(true);
        }
    }
    else if (c == "yplay") {   // 검색 결과를 예약하고, 받은 뒤 바로 틂
        auto& Y = g.ytsRemote;
        if (id >= 0 && id < (int)Y.hits.size()) {
            if (!Y.hits[id].added) { act::addUrl("https://www.youtube.com/watch?v=" + Y.hits[id].id, Y.hits[id].title, sepParam); Y.hits[id].added = true; }
            std::lock_guard<std::mutex> lk(g.qmx);
            for (auto it = g.queue.rbegin(); it != g.queue.rend(); ++it) if (it->ytId == Y.hits[id].id || it->source.find(Y.hits[id].id) != std::string::npos) { gRemotePlayWhenReady = it->id; break; }
        }
    }
    else if (c == "yadd") { auto& Y = g.ytsRemote; if (id >= 0 && id < (int)Y.hits.size() && !Y.hits[id].added) { act::addUrl("https://www.youtube.com/watch?v=" + Y.hits[id].id, Y.hits[id].title, sepParam); Y.hits[id].added = true; } }
    else if (c == "qplay") act::playQueue(id);
    else if (c == "qdel") act::removeQueue(id);
    else if (c == "qup") act::moveQueue(id, -1);
    else if (c == "qdown") act::moveQueue(id, +1);
    else if (c == "qmv") act::setQueueMV(id, on);
    else if (c == "qorig") act::setQueueOrig(id, on);
    else if (c == "qretry") act::retrySep(id);
    else if (c == "auto") g.autoNext = on;
    else if (c == "sepmode") g.sepMode = std::clamp((int)v, 0, 2);
    else if (c == "tj") act::setTjMode(on);
    else if (c == "lyr") { if (g.tj.on) g.tj.lyricsOn = on; else g.kLyrics = on; }
    else if (c == "ruby") g.lyrics.rubyOn = on;
    else if (c == "furi") g.lyrics.furiOn = on;
    else if (c == "live") { if (g.tj.liveScore != on) toggleTjLiveScore(); }
    else if (c == "graph") g.pitchGraphOn = on;
    else if (c == "kvideo") g.kVideo = on;
    else if (c == "bg") { const int b = (int)v; for (int k = 0; k < kBgCount; ++k) if (kBgOrder[k] == b) { g.tj.bg = b; if (g.tj.on) jumpNotice(std::string(T("배경: ")) + bgName(b)); } }
    else if (c == "big") g.tj.bigLyrics = std::clamp(std::round((float)v * 20.0f) / 20.0f, 1.0f, 1.5f);
    else if (c == "lscale") g.lyrics.scale = std::clamp((float)v, 0.6f, 1.6f);
    else if (c == "lyoff") act::lyricsOffset(std::clamp(v, -1.0, 1.0));
    else if (c == "tap") act::lyricsTap();
    else if (c == "confirm") { if (g.lyrics.guide.active) act::lyricsSyncConfirm(); }
    else if (c == "style") { const int st = std::clamp((int)v, 0, 3); if (st != g.lyrics.style) { g.lyrics.style = st; g.lyrics.customColors = false; gJsAuto = false; } }
    else if (c == "rec") act::toggleRecord();
    else if (c == "theme") g.theme = std::clamp((int)v, 0, 2);
    else if (c == "smode") g.scoreMode = std::clamp((int)v, 0, 2);
}
