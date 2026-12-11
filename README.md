<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/logo-dark.svg">
    <img src="docs/logo-light.svg" alt="KaraEnv" width="340">
  </picture>
</p>

<p align="center">
  <b>마이크에 바로 효과를 걸어 부르는 Windows 노래방</b><br>
  리버브·에코 같은 보컬 효과를 거의 지연 없이 헤드폰으로 들려주고,<br>
  유튜브나 내 파일을 반주로 틀어 노래방처럼 가사를 띄워 줍니다.
</p>

<p align="center">
  <a href="../../releases/latest"><b>다운로드</b></a> ·
  <a href="PRIVACY.md">개인정보 처리 안내</a> ·
  <a href="CODE_SIGNING_POLICY.md">Code signing policy</a> ·
  <a href="LICENSE">라이선스</a> ·
  <a href="THIRD_PARTY_NOTICES.md">오픈소스 고지</a>
</p>

---

- **Windows 10 / 11** · 무료 · 오픈소스(MIT)
- **화면 언어:** 한국어(기본) · English · 日本語 · 简体中文 · 繁體中文 (설정 → **언어**)
- ※ 음정 측정·채점은 아직 겉모양만 만든 기능이에요. 없는 기능이라 생각하고 써 주세요.

> **English** — KaraEnv is a free, open-source (MIT) karaoke app for Windows 10/11. It puts low-latency vocal effects (EQ, compressor, de-esser, feedback suppression, pitch shift, auto-tune, harmony, echo, reverb) on your microphone, plays backing tracks from local files or YouTube links with key and tempo control and optional vocal removal (fast center-cut or AI, UVR MDX-Net), shows synced karaoke lyrics (with furigana and Korean readings for Japanese songs), records your singing, and has a full-screen karaoke mode. The interface comes in Korean (default), English, Japanese, Simplified and Traditional Chinese. Download the ZIP from [Releases](../../releases/latest), extract it and run `KaraEnv.exe`. From 2.39 on it updates itself from the latest GitHub release (SHA-256 checked, can be turned off).

## 시작하기

1. [릴리스](../../releases/latest)에서 `KaraEnv-<버전>-win64.zip`을 받아 문서나 바탕 화면처럼 쓰기 쉬운 폴더에 압축을 풉니다. Program Files 안에서는 설정이 저장되지 않아요.
2. 유선 헤드폰을 꽂고 `KaraEnv.exe`를 실행합니다. SmartScreen 경고가 뜨면 **추가 정보 → 실행**을 누르세요.
3. **설정**에서 마이크와 출력 장치를 고르고 **적용**을 누릅니다.
4. 왼쪽 아래 **VOCAL EFFECT**(`K`)를 켜면 목소리에 효과가 걸려 나옵니다. 꺼 두면 마이크를 열지 않고 반주만 틀어요.
5. **노래방** 페이지 오른쪽 예약 목록에 유튜브 링크를 붙여 넣거나, 제목으로 검색하거나, 음악 파일을 끌어다 놓으면 됩니다.

유튜브 기능에 필요한 yt-dlp와 Deno는 처음 쓸 때 각 공식 GitHub 릴리스에서 자동으로 받아 옵니다. 뮤직 비디오 배경에 필요한 FFmpeg, AI 보컬 분리에 필요한 ONNX Runtime과 AI 모델도 같은 방식이에요. 모두 KaraEnv 압축 파일에는 들어 있지 않고, 설정 → **유튜브 도구**에서 직접 받거나 업데이트할 수도 있습니다.

자세한 사용법은 프로그램 안의 **도움말**(`F1`)에 정리해 두었습니다.

## 할 수 있는 것

| 기능 | 내용 |
|---|---|
| **보컬 효과** | 게이트, EQ, 컴프레서, 디에서, 하울링 억제, 리버브 6종, 박자에 맞춘 에코, 더블러·코러스. 목소리가 지나는 길에는 장치 버퍼 말고는 지연이 없습니다. |
| **피치** | 내 목소리 키 바꾸기, 곡 조성에 맞춘 오토튠, 화음 2성부, 튜너. |
| **반주** | 유튜브 링크·검색, mp3·m4a·flac·mp4·mkv 같은 파일. 키 ±12반음, 템포 50~150%, 간주 점프, 한 소절 앞뒤 이동. |
| **가사** | LRCLIB이나 유튜브 자막에서 싱크 가사를 찾아 글자가 칠해지듯 보여 줍니다. 일본어 가사에는 후리가나와 한글 독음을, 일본어 화면에서는 한국어·영어 가사 위에 가타카나 읽기를 붙입니다. 처음 트는 곡은 첫 소절에서 싱크를 맞추도록 안내해요. 가사 스타일은 TJ · KY · 모던 · JS 4가지. |
| **가사 편집기** | 줄 시각, 단어·글자 단위 싱크, 후리가나 추천, LRC·SRT·ASS로 내보내기. |
| **보컬 분리** | 유튜브에서 받은 곡의 보컬을 빼서 반주(MR)로 틉니다. 몇 초 만에 끝나는 빠른 방식과, AI 모델(UVR MDX-Net)로 보컬만 골라 빼는 고음질 방식 중에서 고르고, 받은 원본과 언제든 오갈 수 있어요. |
| **노래방 모드** (`F11`) | 반주기처럼 전체 화면. 배경 16가지(그려서 만든 배경 12가지와 랜덤, 직접 고른 사진·동영상, 곡의 뮤직 비디오). |
| **채점** | 가사 박자에 맞춰 소리를 냈는지로 점수를 매기고 음정은 가산점으로 줍니다. 상냥함 · 보통 · 엄격함 중에서 고를 수 있고, JS 스타일 + 일본어 화면에서는 こぶし · しゃくり · ビブラート 기교도 셉니다. |
| **녹음** | 반주+목소리, 목소리만 따로 WAV로 저장. |
| **다국어** | 메뉴·버튼·도움말을 5개 언어로. 가사는 언어에 맞는 글꼴로 그려서, 일본어 가사는 일본어 글꼴, 중국어 가사는 간체·번체를 가려 중국어 글꼴을 씁니다. |
| **그 밖에** | 프리셋, 두 번째 출력(스피커·방송용), 다크/라이트 테마, 화면 크기 90~200%(창이 작으면 겹치지 않게 알아서 줄임). |

## 업데이트

2.39부터는 프로그램이 새 버전을 알아서 챙깁니다. 켤 때 이 저장소의 최신 릴리스를 확인하고, 새 버전이 있으면 사이드바 왼쪽 아래에 배지가 뜹니다. 눌러서 바뀐 점을 보고 **지금 업데이트**를 누르면, ZIP을 받아 `SHA256SUMS.txt`와 해시를 맞춰 본 뒤 파일을 바꿔 넣고 다시 시작해요. 설정, 예약 목록, 프리셋, 녹음, 받은 곡은 그대로 남습니다.

- 직접 확인: 설정 → **프로그램 업데이트** → **업데이트 확인**.
- 켤 때마다 확인하지 않으려면 같은 곳의 스위치를 끄면 됩니다. 확인할 때는 GitHub에서 릴리스 정보만 읽어 올 뿐, 내 정보는 아무것도 보내지 않아요.
- 2.38 이하를 쓰고 있다면 한 번만 [릴리스](../../releases/latest)에서 ZIP을 받아 같은 폴더에 덮어쓰세요.

## 자주 쓰는 단축키

| 키 | 기능 | 키 | 기능 |
|---|---|---|---|
| `K` | VOCAL EFFECT | `F11` | 노래방 모드 |
| `Space` | 재생 / 일시정지 | `J` | 간주 점프 |
| `T` | 탭 싱크 | `[` `]` | 가사 싱크 ∓0.1초 |
| `L` | 가사 보이기 / 숨기기 | `E` | 가사 편집 |
| `R` | 녹음 | `F1` | 도움말 |

전체 목록은 설정 페이지와 도움말에 있습니다.

## 알아 두면 좋은 것

- 블루투스 이어폰은 그 자체 지연(150~300ms)이 커서 노래방 용도로는 맞지 않습니다.
- 윈도우 마이크 속성의 **이 장치로 듣기**는 꺼 주세요. 켜 두면 목소리가 두 번 들립니다.
- 유튜브 받기가 갑자기 안 되면 설정 → 유튜브 도구 → **최신 버전으로 업데이트**를 눌러 보세요.
- 유튜브 영상과 음원은 개인 연습 용도로만 써 주세요. 가사는 실행 중에 LRCLIB에서 가져오며 프로그램에 들어 있지 않습니다.

## 직접 빌드하기

MinGW-w64(리눅스 크로스 컴파일 또는 MSYS2)에서:

```sh
sh build/build_mingw.sh
```

릴리스는 GitHub Actions([`.github/workflows/release.yml`](.github/workflows/release.yml))가 같은 스크립트로 빌드합니다. 새 버전을 낼 때는 [`src/version.h`](src/version.h)의 숫자만 올리고 Actions → Release → Run workflow를 누르면, 태그와 릴리스(`KaraEnv-<버전>-win64.zip`, `SHA256SUMS.txt`)가 만들어지고 기존 사용자에게 업데이트 알림이 갑니다. 릴리스 노트에 넣을 바뀐 점은 저장소 맨 위의 `release-notes.md`에 적어 두면 됩니다. `tests/`에는 DSP·가사·일본어 처리 테스트가 있습니다.

## 라이선스

KaraEnv는 [MIT 라이선스](LICENSE)로 공개합니다. Copyright (c) 2026 CodedNeko.

함께 쓰는 오픈소스와 데이터는 아래와 같습니다. 자세한 내용과 라이선스 전문은 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)와 [`dist/LICENSES/`](dist/LICENSES)에 있어요.

| 이름 | 라이선스 | 쓰는 방식 |
|---|---|---|
| Dear ImGui | MIT | 프로그램에 포함 |
| miniaudio | Public Domain 또는 MIT-0 | 프로그램에 포함 |
| Signalsmith Stretch / Linear | MIT | 프로그램에 포함 |
| MeCab 0.996 | BSD (GPL·LGPL·BSD 중 선택) | 프로그램에 포함 |
| OpenCC 에서 뽑은 간체·번체 글자 표 | Apache License 2.0 | 프로그램에 포함 (중국어 가사 글꼴 고르기) |
| Space Grotesk Bold (로고 글자에 쓰는 6글자만) | SIL Open Font License 1.1 | 프로그램에 포함 (로고) |
| IPADIC 2.7.0 | IPADIC 라이선스 | 배포 파일에 포함 (`dic/ipadic`) |
| KANJIDIC2 에서 만든 한자 읽기표 | CC BY-SA 4.0 | 배포 파일에 포함 (`dic/kanji_readings.tsv`) |
| Noto Sans CJK 2.004 (한·중·일 글꼴) | SIL Open Font License 1.1 | 배포 파일에 포함 (`fonts/`) |
| yt-dlp, Deno, FFmpeg | yt-dlp exe·FFmpeg는 GPLv3+, Deno는 MIT | **포함하지 않음** — 필요할 때 앱이 각 공식 릴리스에서 받아 별도 프로그램으로 실행 |
| ONNX Runtime 1.20.1, UVR-MDX-NET-Inst_HQ_3 모델 | 둘 다 MIT | **포함하지 않음** — AI 보컬 분리를 처음 쓸 때 공식 배포처(PyPI · UVR 모델 저장소)에서 받아 씀 |
| ONNX Runtime C API 헤더 | MIT | 프로그램에 포함 (런타임을 불러 쓰는 선언만) |

화면과 가사 글꼴은 Noto Sans CJK(SIL OFL 1.1)를 고치지 않고 넣었습니다. 무료이고 상업·비상업 용도 모두 쓸 수 있으며, 글꼴만 따로 팔지 않는 한 프로그램과 함께 배포할 수 있어요. 이 글꼴에 없는 일부 글자만 사용자 PC에 있는 Windows 기본 글꼴(Segoe UI)로 채웁니다.

일본어 한자 읽기표에는 EDRDG의 KANJIDIC2 자료가 들어 있으며, [EDRDG 라이선스](https://www.edrdg.org/edrdg/licence.html)(CC BY-SA 4.0)에 따라 씁니다. 가사 스타일 이름의 "TJ·KY·JS"는 화면 느낌을 가리키는 말일 뿐, 해당 회사들과는 관계가 없습니다.

## Code signing policy

Windows 릴리스의 `KaraEnv.exe`는 [Code signing policy](CODE_SIGNING_POLICY.md)에 따라 서명합니다. 지금은 SignPath Foundation 오픈소스 서명 프로그램의 승인을 기다리는 중이라, 그전 릴리스는 서명되지 않은 상태입니다.

Free code signing provided by [SignPath.io](https://about.signpath.io/), certificate by [SignPath Foundation](https://signpath.org/).
