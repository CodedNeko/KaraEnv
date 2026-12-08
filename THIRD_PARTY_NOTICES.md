# Third-party notices / 오픈소스 고지

KaraEnv 자체는 [MIT License](LICENSE)입니다. 아래는 KaraEnv에 들어 있거나 함께 배포되는 다른 사람의 코드와 데이터, 그리고 배포하지 않지만 앱이 받아 쓰는 도구에 대한 고지입니다. 라이선스 전문은 배포 ZIP의 `LICENSES` 폴더와 `dic` 폴더, 그리고 이 저장소의 `third_party`·`dic` 폴더에 있습니다.

*KaraEnv itself is MIT-licensed. This file lists third-party code and data that are compiled into KaraEnv.exe or shipped in the release ZIP, plus tools that are **not** shipped but that the app can download on request. Full license texts are in `LICENSES/` and `dic/` inside the ZIP, and in `third_party/` and `dic/` in this repository.*

## 1. KaraEnv.exe 안에 들어간 코드 / Compiled into KaraEnv.exe

| 구성 요소 | 버전 | 라이선스 | 저작권 | 전문 (ZIP 안) |
|---|---|---|---|---|
| [Dear ImGui](https://github.com/ocornut/imgui) (Win32 · DX11 백엔드 포함) | 1.93.2 WIP | MIT | © 2014-2026 Omar Cornut | `LICENSES/DearImGui-LICENSE.txt` |
| ㄴ imstb_truetype · imstb_rectpack · imstb_textedit (Dear ImGui에 포함된 stb 파생 코드) | ImGui와 같음 | MIT 또는 Public Domain (선택) | Sean Barrett 외 | 각 파일 끝부분 |
| [miniaudio](https://miniaud.io) | 0.11.26 | Public Domain (Unlicense) 또는 MIT-0 (선택) | © 2026 David Reid | `LICENSES/miniaudio-LICENSE.txt` |
| [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) | 저장소에 포함된 소스 | MIT | © 2022 Geraint Luff / Signalsmith Audio Ltd. | `LICENSES/SignalsmithStretch-LICENSE.txt` |
| [Signalsmith Linear](https://github.com/Signalsmith-Audio/linear) | 저장소에 포함된 소스 | MIT | © 2025 Signalsmith Audio | `LICENSES/SignalsmithLinear-LICENSE.txt` |
| [MeCab](https://taku910.github.io/mecab/) | 0.996 | BSD 3-Clause (GPL · LGPL · BSD 중 **BSD를 선택**) | © 2001-2008 Taku Kudo, © 2004-2008 Nippon Telegraph and Telephone Corporation | `LICENSES/MeCab-LICENSE-BSD.txt`, `LICENSES/MeCab-COPYING.txt` |

MeCab은 일본어 가사를 형태소로 나눠 한글 독음과 후리가나를 붙이는 데 씁니다. 쓰인 소스는 이 저장소 `third_party/mecab`에 있습니다.

## 2. 함께 배포하는 데이터 / Data shipped in `dic/`

| 데이터 | 라이선스 | 출처 | 전문 |
|---|---|---|---|
| IPADIC 2.7.0 (MeCab용 일본어 사전, `dic/ipadic`, MeCab 형식으로 컴파일) | NAIST / ICOT 라이선스 (저작권 표시와 "NO WARRANTY" 조항을 함께 배포하는 조건으로 자유 배포) | © 2000-2003 Nara Institute of Science and Technology, ICOT Free Software | `dic/ipadic/COPYING`, `LICENSES/IPADIC-COPYING.txt` |
| 한자 음독·훈독 표 (`dic/kanji_readings.tsv`) | **CC BY-SA 4.0** | [KANJIDIC2](https://www.edrdg.org/wiki/index.php/KANJIDIC_Project), Electronic Dictionary Research and Development Group (EDRDG) | `dic/KANJIDIC_LICENSE.txt`, `LICENSES/KANJIDIC2-LICENSE.txt` |

`kanji_readings.tsv`는 KANJIDIC2의 음독·훈독만 뽑아 형식을 바꾼 것입니다(음독은 히라가나로, 훈독의 오쿠리가나 표시 정리). SKIP 코드, 사각호마 등 KANJIDIC2 라이선스 8절의 별도 조건이 붙은 항목은 쓰지 않았습니다. 이 표는 [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/) 조건 그대로 다시 쓸 수 있습니다. 이 데이터 파일은 프로그램 코드와 따로 있는 파일이라, ShareAlike 조건은 이 표에만 적용되고 KaraEnv 코드의 MIT 라이선스에는 영향을 주지 않습니다.

*This publication has included material from the KANJIDIC2 dictionary file. This file is the property of the Electronic Dictionary Research and Development Group, and is used in conformance with the Group's [licence](https://www.edrdg.org/edrdg/licence.html).*

## 3. 배포하지 않고, 필요할 때 받아 쓰는 도구 / Not shipped — downloaded on demand

아래 프로그램은 KaraEnv ZIP에 **들어 있지 않습니다.** 사용자가 유튜브 기능이나 동영상 배경을 처음 쓸 때(또는 설정에서 설치를 누를 때) KaraEnv가 각 프로젝트의 **공식 GitHub 릴리스**에서 원본 그대로 받아 exe 옆 `tools` 폴더에 둡니다. KaraEnv와 링크되지 않고 별도 프로세스로만 실행됩니다.

| 도구 | 받는 곳 | 라이선스 | 쓰는 곳 |
|---|---|---|---|
| [yt-dlp](https://github.com/yt-dlp/yt-dlp) (`yt-dlp.exe`) | github.com/yt-dlp/yt-dlp/releases/latest | 소스는 The Unlicense. 단, 공식 Windows exe는 GPL 라이브러리를 함께 묶은 빌드라 **exe 전체는 GPLv3+** | 유튜브 검색 · 오디오/영상 받기 |
| [Deno](https://github.com/denoland/deno) (`deno.exe`) | github.com/denoland/deno/releases/latest | MIT | yt-dlp가 유튜브 페이지를 해석할 때 |
| [FFmpeg](https://ffmpeg.org) (`ffmpeg.exe`, yt-dlp 팀의 [FFmpeg-Builds](https://github.com/yt-dlp/FFmpeg-Builds) win64 GPL 빌드) | github.com/yt-dlp/FFmpeg-Builds/releases | GPLv3+ | 노래방 모드 동영상 배경을 프레임으로 풀 때 |

이 도구들의 라이선스와 소스 코드는 위 링크의 각 저장소에서 확인할 수 있습니다. KaraEnv 저장소와 릴리스는 이 실행 파일들을 다시 배포하지 않습니다.

## 4. 인터넷 서비스 / Online services

KaraEnv는 다음 서비스에서 그때그때 정보를 받아 오며, 받아 온 내용을 프로그램에 담아 배포하지 않습니다. 무엇을 보내는지는 [PRIVACY.md](PRIVACY.md)에 적어 두었습니다.

- 가사: [LRCLIB](https://lrclib.net) 공개 가사 데이터베이스, 유튜브 자막
- 썸네일·곡 정보 검색: Apple iTunes Search API, Deezer API, YouTube 썸네일
- 프로그램 업데이트 확인: GitHub API (`api.github.com/repos/CodedNeko/KaraEnv/releases/latest`)

가사, 음원, 영상, 앨범 아트의 권리는 각 권리자에게 있습니다. 유튜브 영상과 음원은 개인 연습 용도로만 쓰고, 각 서비스의 약관과 저작권을 지켜 주세요.

## 5. 빌드·미리보기에만 쓰는 코드 / Build- and preview-only

아래 코드는 저장소의 `preview/` 개발용 화면 미리보기 도구에서만 쓰며, KaraEnv.exe나 배포 ZIP에는 들어가지 않습니다.

- [stb_image_write](https://github.com/nothings/stb) v1.19 — Public Domain 또는 MIT (선택), Sean Barrett (`third_party/stb_image_write.h`)
- [GLFW](https://www.glfw.org) — zlib/libpng License (시스템 패키지로 링크, 저장소에 포함하지 않음)
- Dear ImGui GLFW · OpenGL3 백엔드 — MIT (위 Dear ImGui와 같음)

## 6. 글꼴 · 상표 / Fonts and trademarks

- 글꼴은 포함하지 않습니다. Windows에 들어 있는 맑은 고딕, Yu Gothic, Meiryo 등을 그 자리에서 불러 씁니다.
- YouTube는 Google LLC, Windows는 Microsoft Corporation, TJ미디어 · 금영(KY)은 각 회사의 상표입니다. 가사 스타일 이름의 "TJ 스타일 · KY 스타일"은 화면 느낌을 설명하는 말일 뿐이며, KaraEnv는 이 회사들과 관계가 없고 그들의 승인이나 지원을 받지 않았습니다.
