// jp_mecab.cpp — MeCab 래퍼
#include "jp_mecab.h"

#include <memory>
#include <mutex>

#define MECAB_STATIC 1
#include "../third_party/mecab/mecab.h"

namespace kara {
namespace {
std::mutex gMx;
MeCab::Tagger* gTagger = nullptr;

std::vector<std::string> splitCsv(const char* f) {
    std::vector<std::string> v; std::string cur;
    for (const char* p = f; p && *p; ++p) { if (*p == ',') { v.push_back(cur); cur.clear(); } else cur += *p; }
    v.push_back(cur);
    return v;
}
}  // namespace

bool mecabOpen(const std::string& dicDir, std::string& err) {
    std::lock_guard<std::mutex> lk(gMx);
    if (gTagger) return true;
    std::string d = dicDir;
    while (!d.empty() && (d.back() == '/' || d.back() == '\\')) d.pop_back();
    std::string rc = d + "/dicrc";
    std::string a0 = "mecab", a1 = "-r", a3 = "-d";
    char* argv[] = {&a0[0], &a1[0], &rc[0], &a3[0], &d[0]};
    gTagger = MeCab::createTagger(5, argv);
    if (!gTagger) { const char* e = MeCab::getTaggerError(); err = e ? e : "MeCab 초기화 실패"; return false; }
    return true;
}

bool mecabReady() { std::lock_guard<std::mutex> lk(gMx); return gTagger != nullptr; }

bool mecabAnalyze(const std::string& text, std::vector<JpToken>& out) {
    std::lock_guard<std::mutex> lk(gMx);
    out.clear();
    if (!gTagger) return false;
    const MeCab::Node* n = gTagger->parseToNode(text.c_str(), text.size());
    if (!n) return false;
    for (; n; n = n->next) {
        if (n->stat == MECAB_BOS_NODE || n->stat == MECAB_EOS_NODE) continue;
        JpToken t;
        t.surface.assign(n->surface, n->length);
        // IPADIC: 품사,품사細分類1,2,3,活用型,活用形,原形,読み,発音
        const auto f = splitCsv(n->feature);
        if (f.size() > 0) t.pos1 = f[0];
        if (f.size() > 1) t.pos2 = f[1];
        if (f.size() > 6 && f[6] != "*") t.base = f[6];
        if (f.size() > 7 && f[7] != "*") t.reading = f[7];
        if (f.size() > 8 && f[8] != "*") t.pron = f[8];
        out.push_back(std::move(t));
    }
    return true;
}

bool mecabEntriesAt(const std::string& text, std::vector<JpToken>& out) {
    std::lock_guard<std::mutex> lk(gMx);
    out.clear();
    if (!gTagger || text.empty()) return false;
    std::unique_ptr<MeCab::Lattice> lat(MeCab::createLattice());
    if (!lat) return false;
    lat->set_sentence(text.c_str(), text.size());
    if (!gTagger->parse(lat.get())) return false;
    for (const MeCab::Node* n = lat->begin_nodes(0); n; n = n->bnext) {   // 0 바이트에서 시작하는 모든 후보 (최선 경로만이 아님)
        if (n->stat == MECAB_UNK_NODE || n->stat == MECAB_BOS_NODE || n->stat == MECAB_EOS_NODE) continue;
        JpToken t;
        t.surface.assign(n->surface, n->length);
        const auto f = splitCsv(n->feature);
        if (f.size() > 0) t.pos1 = f[0];
        if (f.size() > 1) t.pos2 = f[1];
        if (f.size() > 6 && f[6] != "*") t.base = f[6];
        if (f.size() > 7 && f[7] != "*") t.reading = f[7];
        if (!t.reading.empty()) out.push_back(std::move(t));
    }
    return true;
}

}  // namespace kara
