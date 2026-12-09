// test_beat_score.cpp — 박자 채점 시험: g++ -std=c++17 -Isrc tests/test_beat_score.cpp -o /tmp/tb && /tmp/tb
#include "beat_score.h"
#include <cstdio>
using namespace kara;
static int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { ++fails; printf("  FAIL %s\n", msg); } else printf("  OK   %s\n", msg); } while (0)
// sing(from,to) 구간에 음 60 으로 소리
struct Sim { BeatScorer s; const Lyrics* L; double t = 0;
  void run(double until, std::vector<std::pair<double,double>> on, float midi = 60.0f) {
    for (; t < until; t += 0.004) { bool v = false; for (auto& p : on) if (t >= p.first && t < p.second) v = true; s.add(L, t, v ? midi : 0, v, 0.004); } } };
int main() {
  const std::string lrc =
   "[00:10.00]<00:10.00>하나 <00:10.50>둘 <00:11.00>셋 <00:11.50>넷 <00:12.00>\n"
   "[00:14.00]<00:14.00>다섯 <00:14.50>여섯 <00:15.00>일곱 <00:15.50>여덟 <00:16.00>\n"
   "[00:30.00]<00:30.00>아홉 <00:30.50>열 <00:31.00>\n[00:40.00]\n";
  Lyrics L = parseLRC(lrc, 60);
  printf("lines %zu realWords %d %d words %zu\n", L.lines.size(), (int)L.lines[0].realWords, (int)L.lines[1].realWords, L.lines[0].words.size());
  { Sim m; m.L = &L;
    m.run(13, {{10.0, 11.95}});   // 1줄 다 부름
    printf("after line1: timing %.2f live %.2f units %d\n", m.s.timing(), m.s.liveScore(SCORE_STRICT), m.s.countedUnits());
    CHECK(m.s.timing() > 0.95f, "줄을 제때 이어 부르면 박자 거의 만점");
    const float a = m.s.liveScore(SCORE_STRICT);
    m.run(20, {});   // 2줄 안 부름
    CHECK(std::fabs(m.s.liveScore(SCORE_STRICT) - a) < 0.01f, "안 부른 줄은 점수 그대로 멈춤");
    m.run(29, {{20, 28}});   // 간주에서 소리
    CHECK(std::fabs(m.s.liveScore(SCORE_STRICT) - a) < 0.01f, "간주에서 낸 소리는 영향 없음");
    m.run(32, {{30.0, 30.45}});   // 3줄 앞 단어만
    printf("after line3 half: timing %.2f counts B=%d\n", m.s.timing(), m.s.counts[4]);
    CHECK(m.s.timing() < 0.9f && m.s.counts[4] == 1, "부르다 빠뜨린 단어는 BAD");
    printf("lines sung %.2f\n", m.s.linesSung());
    CHECK(std::fabs(m.s.linesSung() - 2.0f/3) < 0.01f, "부른 줄 비율 2/3");
  }
  { Sim m; m.L = &L;
    m.run(13, {{10.3, 10.5}, {10.8, 11.0}, {11.3, 11.5}, {11.8, 12.0}});   // 단어마다 늦게 짧게
    printf("late: timing %.2f grades P%d G%d g%d N%d B%d\n", m.s.timing(), m.s.counts[0], m.s.counts[1], m.s.counts[2], m.s.counts[3], m.s.counts[4]);
    CHECK(m.s.timing() < 0.8f, "늦게 짧게 부르면 박자 점수가 깎임");
  }
  { Sim m; m.L = &L;
    m.run(13, {{10.0, 11.95}}, 60.3f);   // 30센트 벗어남
    BeatScorer& s = m.s;
    printf("pitch %.2f bonus %.2f\n", s.pitch(), s.pitchBonus());
    CHECK(s.pitch() < 0.5f, "30센트 어긋나면 음정 정확도 낮음");
    printf("modes: kind %.1f normal %.1f strict %.1f\n", s.liveScore(SCORE_KIND), s.liveScore(SCORE_NORMAL), s.liveScore(SCORE_STRICT));
    CHECK(s.liveScore(SCORE_KIND) >= 80 && s.liveScore(SCORE_NORMAL) >= 60, "모드별 바닥 점수");
  }
  { Sim m; m.L = &L; m.run(5, {});
    CHECK(m.s.liveScore(SCORE_KIND) == 0 && !m.s.started(), "아직 안 불렀으면 0점 표시");
  }
  // 단어 싱크 없는 줄 (추정 시각): 이어 낸 정도로
  { Lyrics P = parseLRC("[00:10.00]가로등 불빛 아래 너를 기다려\n[00:16.00]오늘 밤은 조금 더\n", 60);
    printf("plain realWords %d\n", (int)P.lines[0].realWords);
    Sim m; m.L = &P; m.run(17, {{10.1, 13.0}, {13.3, 15.5}});
    printf("plain: timing %.2f units %d\n", m.s.timing(), m.s.countedUnits());
    CHECK(m.s.timing() > 0.8f, "추정 시각 줄도 이어 부르면 높은 점수");
  }
  printf(fails ? "실패 %d\n" : "모두 통과\n", fails);
  return fails;
}
