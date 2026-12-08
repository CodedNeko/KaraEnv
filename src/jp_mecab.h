// jp_mecab.h — 동봉한 MeCab + IPADIC 로 일본어 형태소 분석 (한자 읽기·품사)
#pragma once
#include <string>
#include <vector>

#include "japanese.h"

namespace kara {

// dicDir: sys.dic / matrix.bin / char.bin / unk.dic / dicrc 가 있는 폴더 (UTF-8 경로)
// 성공하면 true. 실패 이유는 err 에
bool mecabOpen(const std::string& dicDir, std::string& err);
bool mecabReady();
// 한 줄 분석 (스레드 안전)
bool mecabAnalyze(const std::string& text, std::vector<JpToken>& out);
// text 맨 앞에서 시작하는 사전 낱말을 모두 (읽기가 여러 개인 한자의 후리가나 후보용)
bool mecabEntriesAt(const std::string& text, std::vector<JpToken>& out);

}  // namespace kara
