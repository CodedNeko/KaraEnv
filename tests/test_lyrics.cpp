// 가사 엔진 테스트 — 테스트용 가사는 모두 직접 지어낸 문장입니다
#include "../src/lyrics.h"
#include <cstdio>
#include <fstream>
#include <random>
#include <sstream>
using namespace kara;

int main() {
    int fails = 0;
    auto check = [&](bool ok, const char* w) { printf("  %s %s\n", ok ? "OK  " : "FAIL", w); if (!ok) ++fails; };

    // 1. LRC
    {
        const std::string lrc =
            "[ti:Test Song]\n[ar:Nobody]\n[offset:+500]\n"
            "[00:10.00]하나 둘 셋 넷\n"
            "[00:14.50][01:20.25]repeat this little line\n"
            "[00:19.00]\n"
            "[00:25.00]<00:25.00>word <00:25.60>by <00:26.10>word\n";
        Lyrics L = parseLRC(lrc, 120);
        printf("[LRC] %zu줄, 첫 줄 %.2fs, 단어싱크 %d\n", L.lines.size(), L.lines[0].t, (int)L.wordSync);
        check(L.lines.size() == 5, "여러 타임태그 줄 복제 포함 5줄");
        check(std::fabs(L.lines[0].t - 9.5) < 1e-6, "[offset:+500] → 0.5초 앞당김");
        check(L.lines[2].text.empty(), "빈 줄은 간주 표시");
        const LyLine& w = L.lines[3];
        check(w.realWords && w.words.size() == 3 && std::fabs(w.words[1].t - 25.1) < 1e-6, "확장 LRC 단어 타이밍");
        check(L.trackName == "Test Song" && L.artistName == "Nobody", "[ti:][ar:] 메타");
        check(L.lineAt(14.3) == 1 && L.lineAt(5) == -1 && L.lineAt(100) == 4, "시간 → 현재 줄");
        int wi; float fr; wipeState(L.lines[0], 9.5 + 0.1, wi, fr);
        check(wi == 0 && fr > 0 && fr < 1, "추정 와이프 진행");
        check(L.lines[0].wipeEnd < L.lines[1].t && L.lines[0].wipeEnd > L.lines[0].t + 0.8, "와이프는 다음 줄 전에 끝남");
    }
    // 2. VTT (일반 자막 + 유튜브 자동 자막 형식)
    {
        const std::string vtt =
            "WEBVTT\nKind: captions\nLanguage: en\n\n"
            "00:00:01.000 --> 00:00:03.000\n[Music]\n\n"
            "00:00:04.000 --> 00:00:06.500 align:start position:0%\n"
            "walking<00:00:04.500><c> down</c><00:00:05.000><c> the</c><00:00:05.400><c> road</c>\n\n"
            "00:00:06.500 --> 00:00:06.510\nwalking down the road\n\n"
            "00:00:06.510 --> 00:00:09.000\nwalking down the road\nunder<00:00:07.200><c> the</c><00:00:07.600><c> sky</c>\n\n"
            "00:00:10.000 --> 00:00:12.000\n<i>plain &amp; simple</i>\n";
        Lyrics L = parseVTT(vtt, 60);
        printf("[VTT] %zu줄:", L.lines.size()); for (auto& l : L.lines) printf(" \"%s\"", l.text.c_str()); printf("\n");
        check(L.lines.size() == 3, "[Music]·중복 제거 후 3줄");
        check(L.lines.size() == 3 && L.lines[0].realWords && L.lines[0].words.size() == 4, "자동 자막 단어 타이밍");
        check(L.lines.size() == 3 && L.lines[1].text == "under the sky", "굴러가는 자막에서 새 줄만");
        check(L.lines.size() == 3 && L.lines[2].text == "plain & simple", "태그·엔티티 정리");
    }
    // 3. Lyricsfile YAML (LRCLIB 단어 싱크 구조)
    {
        const std::string y =
            "version: '1.0'\nmetadata:\n  title: Made Up\n  artist: Nobody\n  duration_ms: 60000\n"
            "lines:\n"
            "- text: first made up line\n  start_ms: 13040\n  end_ms: 15200\n  words:\n"
            "  - text: 'first '\n    start_ms: 13040\n  - text: 'made '\n    start_ms: 13500\n  - text: 'up '\n    start_ms: 14000\n  - text: 'line'\n    start_ms: 14500\n"
            "- text: it's a long line that wraps\n    onto the next row\n  start_ms: 17000\n  end_ms: 19000\n  words:\n"
            "  - text: 'it''s '\n    start_ms: 17000\n  - text: 'here'\n    start_ms: 17600\n"
            "- text: \"no words \\\"quoted\\\"\"\n  start_ms: 20000\n  end_ms: 21000\n";
        Lyrics L = parseLyricsfile(y, 60);
        printf("[Lyricsfile] %zu줄, 단어싱크 %d, 2번째 줄 \"%s\", 3번째 \"%s\"\n", L.lines.size(), (int)L.wordSync, L.lines.size() > 1 ? L.lines[1].text.c_str() : "", L.lines.size() > 2 ? L.lines[2].text.c_str() : "");
        check(L.lines.size() == 3 && L.wordSync, "줄 3개 + 단어 싱크");
        check(L.lines.size() == 3 && std::fabs(L.lines[0].words[2].t - 14.0) < 1e-6 && std::fabs(L.lines[0].end - 15.2) < 1e-6, "단어·줄 시각");
        check(L.lines.size() == 3 && L.lines[1].text == "it's here", "작은따옴표 이스케이프");
        check(L.lines.size() == 3 && L.lines[2].text == "no words \"quoted\"", "큰따옴표 스칼라");
        int wi; float fr; wipeState(L.lines[0], 13.6, wi, fr);
        check(wi == 1 && fr > 0.1f && fr < 0.3f, "단어 단위 와이프");
    }
    // 4. JSON (실제 LRCLIB 응답이 있으면 구조 검증 — 내용은 출력하지 않음)
    {
        Json j; check(parseJson("{\"a\":[1,2,{\"b\":\"\\uD55C\\uAE00 \\ud83c\\udfa4\"}],\"c\":null,\"d\":true}", j) && j["a"].a[2]["b"].s == "한글 \xF0\x9F\x8E\xA4", "JSON 유니코드/서로게이트");
        std::ifstream f("/tmp/s.json"); std::stringstream ss; ss << f.rdbuf();
        if (!ss.str().empty()) {
            Json r; const bool ok = parseJson(ss.str(), r);
            int synced = 0, parsedLines = 0, word = 0;
            for (auto& x : r.a) {
                if (x["syncedLyrics"].type == Json::Str) ++synced;
                Lyrics L = lyricsFromLrclib(x, x["duration"].num());
                parsedLines += (int)L.lines.size(); if (L.wordSync) ++word;
                for (size_t i = 1; i < L.lines.size(); ++i) if (L.lines[i].t < L.lines[i - 1].t) { printf("    순서 오류\n"); ++fails; break; }
            }
            printf("[LRCLIB 실제 응답] %zu건, 동기 %d건, 단어싱크 %d건, 파싱된 줄 총 %d\n", r.a.size(), synced, word, parsedLines);
            check(ok && r.a.size() == 20 && parsedLines > 200, "실제 응답 파싱");
        }
    }
    // 5. 제목 정리 → 검색 후보
    {
        struct T { const char* title; const char* up; };
        const T ts[] = {{"[MV] IU(아이유) _ Through the Night(밤편지)", "1theK (원더케이)"},
                        {"[TJ노래방] 밤편지 - 아이유 / TJ Karaoke", "TJ KARAOKE"},
                        {"Artist Name - Song Title (Official Music Video) [4K]", "ArtistVEVO"},
                        {"Song Title | Artist Name | Lyrics 가사", "lyrics channel"}};
        for (auto& t : ts) {
            auto q = buildQueries(t.title, "-", "-", t.up);
            printf("[제목] %s\n", t.title);
            for (auto& x : q) printf("      artist=\"%s\" track=\"%s\" q=\"%s\"\n", x.artist.c_str(), x.track.c_str(), x.q.c_str());
        }
        auto q = buildQueries("[TJ노래방] 밤편지 - 아이유 / TJ Karaoke", "-", "-", "");
        bool found = false; for (auto& x : q) if (x.track == "밤편지" && x.artist == "아이유") found = true;
        check(found, "노래방 제목에서 '아이유 / 밤편지' 추출");
        auto q2 = buildQueries("whatever", "Real Artist", "Real Track", "");
        check(q2[0].artist == "Real Artist" && q2[0].track == "Real Track", "유튜브 음악 메타데이터 우선");
        check(urlEncode("a b/가") == "a%20b%2F%EA%B0%80", "URL 인코딩");
    }
    // 6. 결과 고르기
    {
        Json arr;
        parseJson("[{\"trackName\":\"Other\",\"artistName\":\"X\",\"duration\":180,\"syncedLyrics\":\"[00:01.00]a\",\"instrumental\":false},"
                  "{\"trackName\":\"Song Title\",\"artistName\":\"Artist Name\",\"duration\":214,\"syncedLyrics\":\"[00:01.00]a\",\"instrumental\":false},"
                  "{\"trackName\":\"Song Title\",\"artistName\":\"Artist Name\",\"duration\":212,\"plainLyrics\":\"a\",\"syncedLyrics\":null,\"instrumental\":false},"
                  "{\"trackName\":\"Song Title\",\"artistName\":\"Artist Name\",\"duration\":213,\"instrumental\":true}]", arr);
        const int b = pickLrclib(arr, 226, "Artist Name - Song Title (Official Music Video)");
        check(b == 1, "길이 차 12초 MV에서도 동기 가사 레코드 선택");
        check(pickLrclib(arr, 400, "Song Title") == -1, "길이가 크게 다르면 선택 안 함");
    }
    // 7. 자동 싱크: 가운데 '보컬' + 좌우로 퍼진 반주, 가사는 6.4초 늦게 시작
    {
        const uint32_t sr = 22050; const double dur = 150;
        const uint64_t n = (uint64_t)(dur * sr);
        std::vector<float> st(n * 2), acc(n * 2);
        std::mt19937 rng(7); std::normal_distribution<float> nz(0, 1);
        std::string lrc; std::vector<std::pair<double, double>> sung;
        double t = 8; int k = 0;
        while (t < dur - 10) { const double len = 2.0 + (k % 3); sung.push_back({t, t + len}); char b[64]; snprintf(b, sizeof b, "[%02d:%05.2f]la la la la la la\n", (int)(t / 60), std::fmod(t, 60.0)); lrc += b; t += len + 0.8 + (k % 4) * 1.7; ++k; }
        const double trueOffset = 6.4;
        float ph = 0, chordL = 0, chordR = 0;
        for (uint64_t i = 0; i < n; ++i) {
            const double tt = (double)i / sr;
            bool v = false; for (auto& s : sung) if (tt - trueOffset >= s.first && tt - trueOffset < s.second) { v = true; break; }
            float voice = 0;
            if (v) { ph += kTwoPi * (220 + 30 * std::sin((float)tt * 2)) / sr; for (int h = 1; h < 8; ++h) voice += std::sin(ph * h) / h * 0.12f; }
            chordL = 0.97f * chordL + 0.03f * nz(rng); chordR = 0.97f * chordR + 0.03f * nz(rng);
            const float drumsC = (std::fmod(tt, 0.5) < 0.02) ? nz(rng) * 0.3f : 0.0f;
            acc[2 * i] = chordL * 0.5f + drumsC; acc[2 * i + 1] = chordR * 0.5f + drumsC;
            st[2 * i] = voice + acc[2 * i]; st[2 * i + 1] = voice + acc[2 * i + 1];
        }
        Lyrics L = parseLRC(lrc, dur);
        AlignResult a = autoAlignLyrics(st.data(), n, sr, L);
        printf("[자동 싱크] 정답 +%.2fs → 찾은 값 %+.2fs (신뢰도 %.1f, 적용 %d)\n", trueOffset, a.offset, a.confidence, (int)a.ok);
        check(a.ok && std::fabs(a.offset - trueOffset) < 0.3, "오프셋 검출");
        // 보컬이 없는 MR: 적용되면 안 됨
        AlignResult b = autoAlignLyrics(acc.data(), n, sr, L);
        printf("[자동 싱크] 보컬 없는 반주 → 신뢰도 %.1f, 적용 %d\n", b.confidence, (int)b.ok);
        check(!b.ok, "보컬 없으면 자동 적용 안 함");
    }
    printf(fails ? "\n실패 %d건\n" : "\n모두 통과\n", fails);
    return fails;
}
