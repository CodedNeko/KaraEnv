// gui.h — KaraEnv GUI 진입점
#pragma once
#include <string>
struct ImFont;
// 글꼴: face[굵기 0 보통/1 굵게][글자 체계 0 일본어 · 1 한국어 · 2 중국어 간체 · 3 중국어 번체]
struct GuiFonts { ImFont* face[2][4] = {}; ImFont* logo = nullptr; };   // logo: 워드마크 "KaraEnv" 글꼴 (Space Grotesk Bold)
ImFont* guiAddLogoFont();   // 프로그램에 넣어 둔 워드마크 글꼴을 글꼴 묶음에 더함
void guiSetup(const GuiFonts& fonts, float dpiScale);
// 창이 화면 배율에 비해 작으면 배율을 줄여 UI 가 겹치지 않게 (want: 윈도우 배율 × 화면 크기 설정, w·h: 창 안쪽 픽셀)
float guiFitScale(float want, float w, float h);
void guiDraw();
void guiRemoteState(std::string& slow, std::string& fast);   // 리모컨: 느린 상태(목록·설정) · 빠른 상태(재생 위치·가사) JSON
std::string guiDeviceName(const std::string& userAgent);         // 브라우저 정보 → "iPhone · Safari 18" 같은 이름
void guiRemoteExec(const std::string& cmd);                   // 리모컨 명령 (c=play&id=3 꼴) 실행 — UI 스레드에서
void guiSplashTest(float elapsed);   // 시작 화면: elapsed 초가 지난 것처럼 (음수면 끔, 미리보기용)
void guiSetPage(int page);
void guiHelpTest(int jump, const char* query);   // 미리보기용
void guiOpenLyricsEditor();   // 가사 편집기 열기
void guiCloseLyricsEditor();
void guiEditorTestSplit(bool chars);   // 미리보기용
void guiEditorTestK(int presses, double step);   // 미리보기용: K 싱크 흉내
void guiEditorTestMerge();
void guiEditorTestPron(int unit);   // 미리보기용: 싱크 발음 칸에 커서
void guiEditorPronState();
void guiEditorTestAllUnits();         // 미리보기용: 고른 블록·발음 출력   // 미리보기용: 영어 블록 병합 + 발음
void guiOpenExport();   // 미리보기용
void guiOpenMetaEditor(int queueId);   // 미리보기용
int guiMetaEditingId();
void guiMetaTestSearch();
void guiEditorTestFuriPick(int run);   // 미리보기용: 후리가나 칸의 한자를 누른 것처럼   // 미리보기용: 썸네일 찾기 펼치기   // 곡 정보 창이 열려 있으면 그 곡의 예약 번호, 아니면 -1
bool guiDropLyrics(const std::string& content, const std::string& ext);   // 끌어 놓은 가사 파일 → 열린 편집기 (안 열려 있으면 false)
