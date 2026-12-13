## KaraEnv 2.51 — 스마트폰 리모컨 · 재생목록

- **스마트폰 리모컨**: 같은 Wi-Fi의 휴대폰·다른 PC 브라우저로 KaraEnv를 조작함. 앱 설치 필요 없음.
  - 왼쪽 사이드바 '리모컨' 탭에서 켜고 QR 코드로 접속. 휴대폰·PC 화면에 맞춘 반응형 웹 화면, 다크/라이트/기기 설정 따름 테마.
  - 싱크 가사를 프로그램처럼 글자마다 채움. 일본어 곡은 후리가나·한글 독음(다음 소절 포함)도 함께 채움. 가사 창 크기 조절, 전체 화면 지원.
  - 예약 목록의 곡 재생 버튼, 검색 결과의 '바로 재생', 사용자가 고른 앨범 커버 표시.
  - 기기마다 관리자·일반·게스트 권한. 처음 접속한 기기는 게스트. 권한 밖의 명령은 PC가 버림.
  - 이 기기에서 듣기(일반 이상): PC에서 트는 반주를 받아 PC와 맞춰 틂. 처음엔 꺼짐·음소거. 볼륨·소리 맞추기 조절.
  - 접속한 기기의 상세 정보(기기·브라우저, 주소, 지연, 화면, 언어·시간대, 보낸 명령) 표시, 연결 끊기·막기.
  - 웹 검색은 PC 검색 창을 띄우지 않음.
- **리모컨 보안**
  - 접속 코드는 첫 접속에만 주소로 쓰고 주소창에서 지움. 이후는 PC가 발급한 HttpOnly 쿠키로 확인.
  - Host·Origin 검사로 다른 사이트에서 보낸 요청을 막음. 코드 8번 틀리면 그 주소를 10분 막음.
  - 주소마다 오래 붙는 연결 6개, 듣는 기기 6대까지. 요청 머리는 5초 안에 와야 함.
  - Windows '공용' 네트워크로 오는 접속은 받지 않음. 리모컨에서는 유튜브 주소만 예약됨.
  - 처음 보는 기기 접속 알림, 관리자 권한을 줄 때 확인 창, 아무도 안 쓰면 자동으로 끄기(기본 30분).
- **유튜브 링크**: 공유 링크에 붙는 `?si=` · `&t=` · `&list=` 같은 값을 지우고 영상 번호만 남겨 받음. `?si=`가 붙은 링크에서 음원이 재생되지 않던 문제 대응.
- **재생목록 링크**: `youtube.com/playlist?list=…`를 넣으면 곡 목록이 열림. 처음엔 모두 선택, 모두 선택·모두 해제와 체크로 고른 곡만 예약(최대 500곡). 비공개·삭제 영상은 고를 수 없음. 웹 리모컨에서도 같음.
- **음원 읽기**: Windows 기본 코덱이 못 여는 형식(webm·opus 등)은 FFmpeg로 바꿔서 다시 읽음.
- **로그**: 유튜브 받기·음원 읽기·재생목록 불러오기가 실패하면 링크와 이유를 `KaraEnv.log`에 남김.

## What's new in 2.51

- Phone remote: control KaraEnv from a browser on the same Wi-Fi (QR code, responsive UI, dark/light theme). Smooth per-letter synced lyrics with furigana and Korean readings, resizable and full-screen lyrics, play buttons, custom album covers, and "Listen on this device" to play the backing track in sync on the phone.
- Per-device permissions (Admin / User / Guest; new devices start as Guest), device details, disconnect and block.
- Remote security: one-time access code then HttpOnly cookies, Host/Origin checks, lockout after 8 wrong codes, connection and listener limits, no connections from Windows "Public" networks, YouTube-only links, new-device alerts, admin confirmation, auto-off when idle.
- YouTube links are cleaned (`?si=`, `&t=`, `&list=` removed) before download. Playlist links open a song picker (all selected by default, Select all / Clear all, up to 500 songs).
- Audio that Windows can't decode (webm, opus) is converted with FFmpeg. Download and decode failures are written to `KaraEnv.log`.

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
