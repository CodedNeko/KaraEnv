# Code signing policy

**Free code signing provided by [SignPath.io](https://about.signpath.io/), certificate by [SignPath Foundation](https://signpath.org/).**

> Status: KaraEnv has applied to the SignPath Foundation open-source program. Until the application is approved, release builds are published unsigned. Once approved, every official Windows release of `KaraEnv.exe` will be signed as described below.

## What is signed

- Only `KaraEnv.exe`, built from the source code in this repository.
- The binary is built by the GitHub Actions workflow [`.github/workflows/release.yml`](.github/workflows/release.yml) on GitHub-hosted runners, from a tagged commit (`v<version>`) of this repository. No locally built binary is ever submitted for signing.
- The product name (`KaraEnv`) and product/file version are set in [`src/win/app.rc`](src/win/app.rc). The release workflow checks that the version in the binary matches the release tag before it submits a signing request.
- Third-party programs that are shipped next to KaraEnv in the release ZIP (`tools/yt-dlp.exe`, `tools/deno.exe`, `tools/ffmpeg.exe`) are **not** signed with this certificate. They are downloaded unmodified from their official upstream releases during the build. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Team roles

| Role | Members |
|---|---|
| Committers and reviewers | [CodedNeko](https://github.com/CodedNeko) |
| Approvers | [CodedNeko](https://github.com/CodedNeko) |

- Committers may push to the repository. Changes from anyone else are only merged after review by a committer.
- Build scripts and CI configuration (`build/`, `.github/`) are treated as source code and reviewed in the same way.
- Every signing request is approved manually by an approver in SignPath.
- All team members use multi-factor authentication for GitHub and SignPath.

## Privacy

This program will not transfer any information to other networked systems unless specifically requested by the user or the person installing or operating it. See the [Privacy policy](PRIVACY.md) for the services KaraEnv contacts when you use its online features.

## Reporting

If you believe a signed KaraEnv binary is malicious or was not built from this repository, please open an issue in this repository or contact SignPath Foundation.

---

## 한국어 요약

- Windows 릴리스의 `KaraEnv.exe`는 SignPath Foundation의 무료 오픈소스 서명 프로그램으로 서명합니다(현재 신청·승인 대기 중).
- 서명하는 파일은 이 저장소의 소스로 GitHub Actions(깃허브가 제공하는 빌드 컴퓨터)에서 만든 `KaraEnv.exe` 하나뿐이고, 서명할 때마다 승인자가 직접 승인합니다.
- 함께 들어 있는 yt-dlp·Deno·FFmpeg는 각 공식 릴리스에서 그대로 받은 것이며 이 인증서로 서명하지 않습니다.
- 팀: 작성·검토·승인 모두 CodedNeko. GitHub와 SignPath 모두 2단계 인증을 씁니다.
- 개인정보: [개인정보 처리 안내](PRIVACY.md)
