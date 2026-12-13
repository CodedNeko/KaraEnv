# Privacy policy · 개인정보 처리 안내

KaraEnv has no accounts, no analytics, no telemetry and no advertising. Your microphone audio is processed only on your computer and is never sent anywhere. Recordings, settings, your song list and downloaded files are stored only in the folder where `KaraEnv.exe` is located.

KaraEnv connects to the following services only to provide features you use. No data is sent to any other system.

| When | Service | What is sent |
|---|---|---|
| You add a YouTube link or search YouTube in the song list; a YouTube song's audio/video is downloaded | YouTube (through `yt-dlp`), `i.ytimg.com` for thumbnails | The search words or video link you entered |
| A song starts playing and no saved lyrics exist for it | [LRCLIB](https://lrclib.net) (public lyrics database) and, for YouTube songs, the video's YouTube subtitles | The song's title, artist and length |
| You open "썸네일 찾기" (find cover image) | Apple iTunes Search API, Deezer API | The title/artist words you search for |
| You use YouTube for the first time, or press "도구 설치 / 업데이트" or "FFmpeg 설치" | GitHub (official yt-dlp, Deno and FFmpeg release downloads) | A normal file download request |
| You use AI vocal removal for the first time, or press "AI 분리 파일 받기" | PyPI (`files.pythonhosted.org`, the official ONNX Runtime package), GitHub (the UVR model release) and, only if missing, Microsoft (`aka.ms`, Visual C++ Runtime installer) | A normal file download request |
| KaraEnv starts (update check, can be turned off), or you press "업데이트 확인" / "지금 업데이트" | GitHub API (`api.github.com/repos/CodedNeko/KaraEnv/releases/latest`) and the KaraEnv release files on GitHub | A request for the latest release information (the app's name and version in the User-Agent header). Nothing about you, your songs or your settings |

These services receive your IP address as part of any internet request and handle it under their own privacy policies. KaraEnv does not use any of them to identify you.

**Phone remote (off by default):** when you turn it on in the 'Remote' tab, KaraEnv runs a small web server on your local network (port 7878–7887). It is reachable only from devices on the same network that know the access code; connections arriving through networks Windows marks as "Public" are refused. Nothing is sent to the internet by this feature. KaraEnv stores two cookies in the connecting browser (a session cookie signed with the access code and a random device ID used to remember that device's permission), and keeps the permissions you assign in `KaraEnv.ini`. While a device is connected, the PC's Remote tab shows its IP address, browser, screen size, language, time zone and number of commands; this information stays in memory and is not saved. "Listen on this device" sends the backing track that is currently playing to that device over the local network; the browser is told not to cache it. The connection is plain HTTP inside your network and is not encrypted, so use it on a network you trust.

**How to turn online features off:** automatic lyrics lookup can be switched off in Settings → 가사 표시 → "곡을 틀 때 온라인에서 가사 자동으로 찾기", and the update check in Settings → 프로그램 업데이트 → "프로그램을 켤 때 새 버전 확인". Every other online feature runs only when you use it: play local music/video files instead of YouTube links, and do not press the lyrics search, cover search, tool download or update buttons.

**Deleting your data:** remove the song from the list (its downloaded files are deleted), or delete the `cache`, `Recordings` folders and `KaraEnv.ini` next to `KaraEnv.exe`. To forget remote devices, press "접속 코드 새로 만들기" (New access code) in the Remote tab; their sessions stop working at once.

---

## 한국어

KaraEnv에는 계정, 사용 통계 수집, 광고가 없음. 마이크 소리는 내 컴퓨터 안에서만 처리하고 어디로도 보내지 않음. 녹음, 설정, 예약 목록, 받은 파일은 `KaraEnv.exe`가 있는 폴더에만 저장함.

아래 기능을 쓸 때만 해당 서비스에 연결하며, 그 밖의 곳으로는 아무것도 보내지 않음.

| 언제 | 연결하는 곳 | 보내는 내용 |
|---|---|---|
| 예약 목록에 유튜브 링크·재생목록 링크를 넣거나 유튜브를 검색할 때, 유튜브 곡의 소리·영상을 받을 때 | 유튜브 (`yt-dlp`로), 썸네일은 `i.ytimg.com` | 입력한 검색어나 영상·재생목록 링크 |
| 저장된 가사가 없는 곡을 재생하기 시작할 때 | [LRCLIB](https://lrclib.net) 공개 가사 데이터베이스, 유튜브 곡은 그 영상의 자막 | 곡 제목·가수·길이 |
| "썸네일 찾기"를 열었을 때 | Apple iTunes 검색 API, Deezer API | 검색한 제목·가수 |
| 처음 유튜브를 쓸 때, "도구 설치/업데이트"나 "FFmpeg 설치"를 누를 때 | GitHub (yt-dlp·Deno·FFmpeg 공식 릴리스 받기) | 일반 파일 받기 요청 |
| AI 보컬 분리를 처음 쓸 때, "AI 분리 파일 받기"를 누를 때 | PyPI(`files.pythonhosted.org`, ONNX Runtime 공식 패키지), GitHub(UVR 모델 릴리스), 없을 때만 Microsoft(`aka.ms`, Visual C++ 런타임 설치 파일) | 일반 파일 받기 요청 |
| 프로그램을 켤 때(끌 수 있음), "업데이트 확인"·"지금 업데이트"를 누를 때 | GitHub API (`api.github.com/repos/CodedNeko/KaraEnv/releases/latest`)와 GitHub의 KaraEnv 릴리스 파일 | 최신 릴리스 정보 요청 (User-Agent에 앱 이름과 버전). 사용자·곡·설정에 관한 정보는 보내지 않음 |

인터넷 요청에는 IP 주소가 함께 전달되며, 각 서비스가 자체 개인정보 처리방침에 따라 다룸. KaraEnv는 이를 사용자를 식별하는 데 쓰지 않음.

**스마트폰 리모컨 (기본은 꺼짐):** '리모컨' 탭에서 켜면 같은 네트워크 안에서만 보이는 작은 웹 서버(포트 7878~7887)를 염. 접속 코드를 아는 같은 네트워크의 기기만 접속되고, Windows가 '공용'으로 보는 네트워크로 오는 접속은 받지 않음. 이 기능은 인터넷으로 아무것도 보내지 않음.
- 접속한 브라우저에 쿠키 2개를 저장함: 접속 코드로 서명한 세션 쿠키, 그 기기의 권한을 기억하는 임의의 기기 번호.
- 기기마다 준 권한은 `KaraEnv.ini`에 저장함.
- 접속 중인 기기의 IP 주소, 브라우저, 화면 크기, 언어, 시간대, 보낸 명령 수를 PC의 리모컨 탭에 보여 줌. 메모리에만 있고 저장하지 않음.
- '이 기기에서 듣기'는 지금 트는 반주 파일을 같은 네트워크 안의 그 기기로 보냄. 브라우저에 저장하지 않도록 알림.
- 통신은 네트워크 안의 HTTP라 암호화되지 않음. 믿을 수 있는 네트워크에서만 쓰기를 권함.

**온라인 기능 끄기:** 가사 자동 찾기는 설정 → 가사 표시 → "곡을 틀 때 온라인에서 가사 자동으로 찾기", 업데이트 확인은 설정 → 프로그램 업데이트 → "프로그램을 켤 때 새 버전 확인"으로 끔. 나머지 온라인 기능은 직접 쓸 때만 동작함. 유튜브 링크 대신 내 컴퓨터의 음악·영상 파일을 쓰고, 가사 검색·썸네일 찾기·도구 받기·업데이트 버튼을 누르지 않으면 인터넷에 연결하지 않음.

**지우기:** 예약 목록에서 곡을 지우면 받은 파일도 지워짐. `KaraEnv.exe` 옆의 `cache`, `Recordings` 폴더와 `KaraEnv.ini`를 지우면 모든 기록이 사라짐. 리모컨에 접속했던 기기를 모두 끊으려면 리모컨 탭에서 "접속 코드 새로 만들기"를 누름. 그 즉시 기존 세션이 모두 무효가 됨.
