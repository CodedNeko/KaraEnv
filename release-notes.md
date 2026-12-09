## KaraEnv 2.41 — 채점 · JS 스타일 · 가타카나 읽기

- 채점을 실제 노래방처럼 바꿨어요: 가사 단어마다 제때 소리를 냈는지, 그 길이 동안 이어 냈는지로 채점하고 음정은 가산점으로 줍니다. 안 부르는 줄은 점수에 넣지 않아 점수가 그대로 멈추고, 간주에서 낸 소리는 영향이 없어요.
- 채점 모드: 설정 → 채점에서 상냥함(80점부터) · 보통(60점부터) · 엄격함(랜덤 없음).
- 새 가사 스타일 JS: 흰 글자 · 두꺼운 검정 테두리 · 빨강으로 칠함. 노래방 모드의 제목 화면 · 가사 화면도 JS 모양이 되고, 일본어 화면에서는 音程 · こぶし · しゃくり · ビブラート 채점 화면과 기교 가산점이 붙어요.
- 일본어 화면에서 한국어 · 영어 가사 위에 가타카나 읽기를 붙입니다 (영어는 CMU 발음 사전 사용).
- 実は · こんにちは · では 처럼 は가 붙어 한 낱말이 된 말의 한글 독음을 '와'로 고쳤어요 (지츠하 → 지츠와).
- 가사 편집: 「漢字」처럼 괄호로 묶인 말은 한 단어로, 글자로 나누면 「漢 · 字」로 나눕니다. 탭 싱크 중에 줄 재생 버튼을 누르면 그 줄을 탭하기 전으로 되돌리고 다시 들어요.
- 이전 곡 버튼과 P 키를 더했어요 (3초 넘게 재생했으면 지금 곡을 처음부터).
- 노래방 모드 배경 4가지를 더했어요: 네온 시티 · 불꽃놀이 · 비 오는 창가 · 오색 물결.
- 가사 테두리를 부드럽게 그립니다.
- 높은 배율에서 창을 줄였을 때 사이드바가 겹치지 않게 고쳤어요. 설정의 유튜브 도구 · 단축키 카드 높이를 맞췄어요.

## What's new in 2.41

- Karaoke-machine-style scoring: timing against the lyrics, with pitch as a bonus. Kind / Normal / Strict modes (Settings → Score).
- New JS lyric style and JS karaoke screens; with the Japanese UI it adds a technique-scoring screen (kobushi, shakuri, vibrato).
- Katakana readings above Korean and English lyrics in the Japanese UI (English uses the CMU Pronouncing Dictionary, BSD-2-Clause).
- Previous-song button (P), four new karaoke backgrounds, smoother lyric outlines, sidebar no longer overlaps on small windows at high scale.
