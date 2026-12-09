// i18n.cpp — 화면 언어 번역표 찾기 (설명은 i18n.h)
#include "i18n.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace {
struct Row { const char* s[LANG_COUNT]; };
const Row kRows[] = {
#include "i18n_table.inl"
};
std::atomic<int> gLang{LANG_KO};

const std::unordered_map<std::string_view, const Row*>& table() {
    static const std::unordered_map<std::string_view, const Row*> m = [] {
        std::unordered_map<std::string_view, const Row*> t;
        t.reserve(sizeof kRows / sizeof kRows[0] * 2);
        for (const Row& r : kRows) t.emplace(r.s[0], &r);
        return t;
    }();
    return m;
}
}  // namespace

void i18nSetLang(int lang) { gLang = (lang >= 0 && lang < LANG_COUNT) ? lang : LANG_KO; }
int i18nLang() { return gLang; }

const char* tr(const char* ko) {
    const int l = gLang;
    if (l == LANG_KO || !ko || !*ko) return ko;
    const auto& t = table();
    const auto it = t.find(std::string_view(ko));
    if (it == t.end()) return ko;
    const char* s = it->second->s[l];
    return (s && *s) ? s : ko;
}

std::string trf(const char* koFmt, ...) {
    const char* f = tr(koFmt);
    va_list ap; va_start(ap, koFmt);
    va_list ap2; va_copy(ap2, ap);
    const int n = std::vsnprintf(nullptr, 0, f, ap);
    va_end(ap);
    std::string out;
    if (n > 0) { out.resize((size_t)n + 1); std::vsnprintf(&out[0], out.size(), f, ap2); out.resize((size_t)n); }
    va_end(ap2);
    return out;
}

const char* langName(int lang) {
    static const char* n[LANG_COUNT] = {"한국어", "English", "日本語", "简体中文", "繁體中文"};
    return (lang >= 0 && lang < LANG_COUNT) ? n[lang] : n[0];
}
const char* langCode(int lang) {
    static const char* c[LANG_COUNT] = {"ko", "en", "ja", "zh-Hans", "zh-Hant"};
    return (lang >= 0 && lang < LANG_COUNT) ? c[lang] : c[0];
}
int langFromCode(const std::string& code) {
    for (int i = 0; i < LANG_COUNT; ++i) if (code == langCode(i)) return i;
    return LANG_KO;
}
