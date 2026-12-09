// i18n.h — 화면 언어 (기본 한국어)
//  T("한국어 원문") → 지금 언어의 번역 (번역이 없으면 원문 그대로)
//  번역표: src/i18n_table.inl  { 한국어, English, 日本語, 简体中文, 繁體中文 }
#pragma once
#include <string>

enum UiLang { LANG_KO = 0, LANG_EN, LANG_JA, LANG_ZH_HANS, LANG_ZH_HANT, LANG_COUNT };

void i18nSetLang(int lang);
int i18nLang();
const char* tr(const char* ko);
inline const char* T(const char* ko) { return tr(ko); }
std::string trf(const char* koFmt, ...);   // 번역한 형식 문자열로 printf
const char* langName(int lang);              // 그 언어로 쓴 언어 이름 (한국어, English, 日本語 …)
const char* langCode(int lang);              // 설정 파일용 ko / en / ja / zh-Hans / zh-Hant
int langFromCode(const std::string& code);
