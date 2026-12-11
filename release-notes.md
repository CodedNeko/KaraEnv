## KaraEnv 2.50 — 보컬 분리 · 새 로고

- **보컬 분리**: 예약 목록 검색 칸 옆 더보기(⋯)에서 고르면, 유튜브에서 받은 곡의 보컬을 빼서 반주(MR)로 틉니다.
  - 보컬 분리 (빠름): 가운데 소리를 빼서 몇 초 만에 끝나요.
  - AI 보컬 분리 (고음질): AI 모델(UVR MDX-Net Inst HQ 3)이 보컬만 골라 뺍니다. 처음 한 번 ONNX Runtime과 모델(약 80MB)을 공식 배포처에서 받고, 필요하면 Visual C++ 런타임도 설치해요.
  - 받은 원본은 그대로 두고, 목록의 [원본] / [MR] 버튼으로 언제든 오갈 수 있어요. 설정 → 유튜브 도구에서 AI 파일 상태를 보고 미리 받을 수도 있습니다.
- **새 로고와 아이콘**: 두 줄 가사 위를 튀는 공과 부른 만큼 채워지는 파란 막대. 프로그램 아이콘, 위쪽 막대, 노래방 모드 화면에 들어갑니다.
- **시작 화면**: 켤 때 로고를 1초 보여 주고 사라져요.
- **유튜브 검색**: 찾는 동안 글 대신 결과 모양의 자리 표시(스켈레톤)를 보여 줍니다. 검색 칸과 버튼 높이를 맞췄어요.
- **노래방 모드 배경 '랜덤'**: 곡이 바뀔 때마다 그린 배경 12가지(와 고른 사진) 중 하나를 골라요.
- **가사 자간**: 모든 스타일에서 글자 사이를 조금 넓혔습니다 (한글·가나·한자 4%, 영어 2%).
- **화면**: 높은 배율에서 창을 줄이면 UI가 겹치던 문제를 고쳤어요 — 창이 작으면 알아서 줄여 보여 줍니다. 슬라이더를 얇게 바꾸고 값을 막대 밖에 표시해 잘 보이게 했어요.

## What's new in 2.50

- Vocal removal for YouTube downloads (⋯ next to the search box): fast center-cut, or high-quality AI separation (UVR MDX-Net Inst HQ 3 via ONNX Runtime, downloaded on first use). The original is kept; switch with [Original] / [MR].
- New logo and app icon, a short splash screen, a skeleton loader for YouTube search, a Random karaoke background, slightly wider lyric letter spacing, and a UI that scales down instead of overlapping on small windows.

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
