# Third-party notices / 오픈소스 고지

KaraEnv 자체는 [MIT License](LICENSE)입니다. 아래는 KaraEnv에 들어 있거나 함께 배포되는 다른 사람의 코드와 데이터, 그리고 배포하지 않지만 앱이 받아 쓰는 도구에 대한 고지입니다. 라이선스 전문은 배포 ZIP의 `LICENSES`·`dic`·`fonts` 폴더, 그리고 이 저장소의 `third_party`·`dic`·`fonts` 폴더에 있습니다.

*KaraEnv itself is MIT-licensed. This file lists third-party code and data that are compiled into KaraEnv.exe or shipped in the release ZIP, plus tools that are **not** shipped but that the app can download on request. Full license texts are in `LICENSES/`, `dic/` and `fonts/` inside the ZIP, and in `third_party/`, `dic/` and `fonts/` in this repository.*

## 1. KaraEnv.exe 안에 들어간 코드 / Compiled into KaraEnv.exe

| 구성 요소 | 버전 | 라이선스 | 저작권 | 전문 (ZIP 안) |
|---|---|---|---|---|
| [Dear ImGui](https://github.com/ocornut/imgui) (Win32 · DX11 백엔드 포함) | 1.93.2 WIP | MIT | © 2014-2026 Omar Cornut | `LICENSES/DearImGui-LICENSE.txt` |
| ㄴ imstb_truetype · imstb_rectpack · imstb_textedit (Dear ImGui에 포함된 stb 파생 코드) | ImGui와 같음 | MIT 또는 Public Domain (선택) | Sean Barrett 외 | 각 파일 끝부분 |
| [miniaudio](https://miniaud.io) | 0.11.26 | Public Domain (Unlicense) 또는 MIT-0 (선택) | © 2026 David Reid | `LICENSES/miniaudio-LICENSE.txt` |
| [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) | 저장소에 포함된 소스 | MIT | © 2022 Geraint Luff / Signalsmith Audio Ltd. | `LICENSES/SignalsmithStretch-LICENSE.txt` |
| [Signalsmith Linear](https://github.com/Signalsmith-Audio/linear) | 저장소에 포함된 소스 | MIT | © 2025 Signalsmith Audio | `LICENSES/SignalsmithLinear-LICENSE.txt` |
| 간체·번체 구분용 글자 표 (`src/script_detect.h`, [OpenCC](https://github.com/BYVoid/OpenCC)의 STCharacters·TSCharacters에서 뽑음) | — | Apache License 2.0 | Carbo Kuo (BYVoid) 외 OpenCC 기여자 | `LICENSES/OpenCC-LICENSE.txt` |
| [MeCab](https://taku910.github.io/mecab/) | 0.996 | BSD 3-Clause (GPL · LGPL · BSD 중 **BSD를 선택**) | © 2001-2008 Taku Kudo, © 2004-2008 Nippon Telegraph and Telephone Corporation | `LICENSES/MeCab-LICENSE-BSD.txt`, `LICENSES/MeCab-COPYING.txt` |
| [QR Code generator library](https://www.nayuki.io/page/qr-code-generator-library) (C++, `third_party/qrcodegen`) | 저장소에 포함된 소스 | MIT | © Project Nayuki | `LICENSES/QRCodeGenerator-LICENSE.txt` |
| [ONNX Runtime](https://github.com/microsoft/onnxruntime) C API 헤더 (`third_party/onnxruntime/onnxruntime_c_api.h`, 선언만) | 1.20 (API 20) | MIT | © Microsoft Corporation | `LICENSES/ONNXRuntime-LICENSE.txt` |
| [Space Grotesk](https://github.com/floriankarsten/space-grotesk) Bold (로고 글자 "KaraEnv"에 쓰는 글자만) | 2.000 | [SIL Open Font License 1.1](https://openfontlicense.org) | © 2020 The Space Grotesk Project Authors | `LICENSES/SpaceGrotesk-OFL.txt` |

OpenCC 표는 중국어 가사가 간체인지 번체인지 가려 알맞은 글꼴을 고르는 데만 씁니다. 원본 사전에서 "자기 자신으로 바뀌지 않는 한 글자"만 골라 코드 번호 목록으로 바꿨습니다.

Space Grotesk는 로고의 문자 부분("KaraEnv")을 그리는 데만 씁니다. 가변 글꼴을 굵기 700으로 고정하고 K · a · r · E · n · v 여섯 글자만 남겨 프로그램 안에 넣었습니다(`src/logo_font.inl`). 예약된 글꼴 이름이 없는 OFL 글꼴이라 이렇게 줄여 넣는 것이 허용됩니다. 저장소의 로고 그림(`docs/*.svg`)도 같은 글꼴의 글자 윤곽으로 만들었습니다.

QR Code generator library는 스마트폰 리모컨의 접속 주소를 QR 코드로 그리는 데만 씀. 소스를 고치지 않고 넣음.

MeCab은 일본어 가사를 형태소로 나눠 한글 독음과 후리가나를 붙이는 데 씁니다. 쓰인 소스는 이 저장소 `third_party/mecab`에 있습니다.

## 2. 함께 배포하는 데이터 / Data shipped in `dic/`

| 데이터 | 라이선스 | 출처 | 전문 |
|---|---|---|---|
| IPADIC 2.7.0 (MeCab용 일본어 사전, `dic/ipadic`, MeCab 형식으로 컴파일) | NAIST / ICOT 라이선스 (저작권 표시와 "NO WARRANTY" 조항을 함께 배포하는 조건으로 자유 배포) | © 2000-2003 Nara Institute of Science and Technology, ICOT Free Software | `dic/ipadic/COPYING`, `LICENSES/IPADIC-COPYING.txt` |
| 한자 음독·훈독 표 (`dic/kanji_readings.tsv`) | **CC BY-SA 4.0** | [KANJIDIC2](https://www.edrdg.org/wiki/index.php/KANJIDIC_Project), Electronic Dictionary Research and Development Group (EDRDG) | `dic/KANJIDIC_LICENSE.txt`, `LICENSES/KANJIDIC2-LICENSE.txt` |
| 영어 발음 사전 (`dic/cmudict.txt`) | BSD 2-Clause | [CMU Pronouncing Dictionary](https://github.com/cmusphinx/cmudict), © 1993-2015 Carnegie Mellon University | `dic/cmudict-LICENSE.txt`, `LICENSES/CMUdict-LICENSE.txt` |

`cmudict.txt`는 CMUdict에서 주석과 같은 낱말의 다른 발음을 뺀 것입니다. 일본어 화면에서 영어 가사 위에 가타카나 읽기를 붙이는 데 씁니다.

`kanji_readings.tsv`는 KANJIDIC2의 음독·훈독만 뽑아 형식을 바꾼 것입니다(음독은 히라가나로, 훈독의 오쿠리가나 표시 정리). SKIP 코드, 사각호마 등 KANJIDIC2 라이선스 8절의 별도 조건이 붙은 항목은 쓰지 않았습니다. 이 표는 [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/) 조건 그대로 다시 쓸 수 있습니다. 이 데이터 파일은 프로그램 코드와 따로 있는 파일이라, ShareAlike 조건은 이 표에만 적용되고 KaraEnv 코드의 MIT 라이선스에는 영향을 주지 않습니다.

*This publication has included material from the KANJIDIC2 dictionary file. This file is the property of the Electronic Dictionary Research and Development Group, and is used in conformance with the Group's [licence](https://www.edrdg.org/edrdg/licence.html).*

## 2-1. 함께 배포하는 글꼴 / Fonts shipped in `fonts/`

| 글꼴 | 버전 | 라이선스 | 저작권 | 전문 |
|---|---|---|---|---|
| [Noto Sans CJK](https://github.com/notofonts/noto-cjk) (`NotoSansCJK-Regular.ttc`, `NotoSansCJK-Bold.ttc`) | 2.004 | [SIL Open Font License 1.1](https://openfontlicense.org) | © 2014-2021 Adobe, Reserved Font Name "Source". Noto is a trademark of Google Inc. | `fonts/OFL.txt`, `LICENSES/NotoSansCJK-OFL.txt` |

화면 글자와 가사를 그리는 글꼴입니다. 파일 하나에 일본어·한국어·중국어 간체·중국어 번체 글꼴이 함께 들어 있어서, 화면 언어(한국어·영어 → 한국어, 일본어 → 일본어, 중국어 → 간체/번체)와 가사 언어(일본어 가사 → 일본어, 중국어 가사 → 간체/번체)에 맞는 쪽을 씁니다. 글꼴 파일은 공식 배포본을 고치지 않고 그대로 넣었습니다. SIL OFL은 글꼴만 따로 파는 것을 금지할 뿐, 프로그램과 함께 무료·유료로 배포하는 것을 허용하며, 상업·비상업 용도 모두 자유롭게 쓸 수 있습니다.

*Noto Sans CJK is used unmodified under the SIL Open Font License 1.1, which allows bundling and redistribution with software (commercial or not) as long as the fonts are not sold by themselves.*

## 3. 배포하지 않고, 필요할 때 받아 쓰는 도구 / Not shipped — downloaded on demand

아래 프로그램은 KaraEnv ZIP에 **들어 있지 않습니다.** 사용자가 유튜브 기능이나 동영상 배경을 처음 쓸 때(또는 설정에서 설치를 누를 때) KaraEnv가 각 프로젝트의 **공식 GitHub 릴리스**에서 원본 그대로 받아 exe 옆 `tools` 폴더에 둡니다. KaraEnv와 링크되지 않고 별도 프로세스로만 실행됩니다.

| 도구 | 받는 곳 | 라이선스 | 쓰는 곳 |
|---|---|---|---|
| [yt-dlp](https://github.com/yt-dlp/yt-dlp) (`yt-dlp.exe`) | github.com/yt-dlp/yt-dlp/releases/latest | 소스는 The Unlicense. 단, 공식 Windows exe는 GPL 라이브러리를 함께 묶은 빌드라 **exe 전체는 GPLv3+** | 유튜브 검색 · 오디오/영상 받기 |
| [Deno](https://github.com/denoland/deno) (`deno.exe`) | github.com/denoland/deno/releases/latest | MIT | yt-dlp가 유튜브 페이지를 해석할 때 |
| [FFmpeg](https://ffmpeg.org) (`ffmpeg.exe`, yt-dlp 팀의 [FFmpeg-Builds](https://github.com/yt-dlp/FFmpeg-Builds) win64 GPL 빌드) | github.com/yt-dlp/FFmpeg-Builds/releases | GPLv3+ | 노래방 모드 동영상 배경을 프레임으로 풀 때 |
| [ONNX Runtime](https://github.com/microsoft/onnxruntime) 1.20.1 (`onnxruntime.dll`, 공식 PyPI 휠 `onnxruntime-1.20.1-cp312-cp312-win_amd64.whl`에서 DLL과 LICENSE · ThirdPartyNotices만 꺼냄, SHA-256 확인) | files.pythonhosted.org | MIT (함께 받는 `ThirdPartyNotices.txt` 참고) | AI 보컬 분리 (`tools/onnxruntime/`) |
| UVR-MDX-NET-Inst_HQ_3 모델 ([Ultimate Vocal Remover](https://github.com/Anjok07/ultimatevocalremovergui), SHA-256 확인) | github.com/TRvlvr/model_repo/releases | MIT | AI 보컬 분리 (`tools/models/`) |
| Microsoft Visual C++ 재배포 가능 패키지 (없을 때만, `vc_redist.x64.exe`) | aka.ms/vs/17/release | Microsoft 소프트웨어 사용 조건 | ONNX Runtime 이 쓰는 런타임 |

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

## 6. 그 밖의 글꼴 · 상표 / Other fonts and trademarks

- 화면·가사 글꼴은 위의 Noto Sans CJK(SIL OFL 1.1)를 씁니다. 이 글꼴에 없는 일부 글자(폴란드어·터키어 등 일부 라틴 문자, 특수 기호)만 Windows에 들어 있는 Segoe UI · Segoe UI Symbol로 채웁니다. `fonts` 폴더가 없으면 Windows의 맑은 고딕 · Yu Gothic · Microsoft YaHei/JhengHei를 대신 씁니다. Windows 글꼴은 사용자 PC에 설치된 것을 그 자리에서 불러 쓸 뿐 배포하지 않으며, Windows 사용권 안에서 쓰는 것입니다.
- YouTube는 Google LLC, Windows는 Microsoft Corporation, TJ미디어 · 금영(KY)은 각 회사의 상표입니다. 가사 스타일 이름의 "TJ 스타일 · KY 스타일"은 화면 느낌을 설명하는 말일 뿐이며, KaraEnv는 이 회사들과 관계가 없고 그들의 승인이나 지원을 받지 않았습니다.
