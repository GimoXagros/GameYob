# GameYob Custom

<p align="center">
  <img src="logo.png" alt="GameYob Custom" width="260">
</p>

[Download / 다운로드](https://github.com/GimoXagros/GameYob/releases/latest) · [Wiki](https://github.com/GimoXagros/GameYob/wiki) · [English](docs/guides/user-guide.en.md) · [한국어](docs/guides/user-guide.ko.md) · [日本語](docs/guides/user-guide.ja.md)

This fork of [GameYob](https://github.com/Stewmath/GameYob) runs Game Boy and
Game Boy Color games on DS, DSi and 3DS in DS mode. It supports MBC3/HuC3
real-time clocks, cheats and built-in English, Korean and Japanese menus.

GameYob Custom은 DS·DSi와 3DS의 DS 모드에서 실행하는 GB·GBC 에뮬레이터입니다.
MBC3·HuC3 실시간 시계(RTC), 치트, 영어·한국어·일본어 메뉴를 지원합니다.

## [v0.5.17](https://github.com/GimoXagros/GameYob/releases/tag/v0.5.17) · Choose one ZIP / 설치 파일 선택

| Package / 패키지 | DS · DS Lite · 3DS (DS mode) | DSi mode (TWL) |
| --- | --- | --- |
| [Standard / 기본](https://github.com/GimoXagros/GameYob/releases/download/v0.5.17/gameyob-v0.5.17.zip) | `gameyob.nds` | `gameyob_dsi.nds` |
| [Side by side / 기존판과 함께 설치](https://github.com/GimoXagros/GameYob/releases/download/v0.5.17/gameyob-custom-v0.5.17.zip) | `gameyob-custom.nds` | `gameyob-custom-dsi.nds` |

Both ZIPs contain the same binaries under different names, guides, language
examples, notices and checksums. Neither includes ROMs, BIOS, firmware or
native 3DSX. Settings and saves may be shared between installations.

두 ZIP은 실행 파일의 이름과 설치 경로만 다르며 설정과 세이브를 공유할 수 있습니다.
ROM·BIOS·펌웨어·네이티브 3DSX는 포함하지 않습니다.

Back up saves, states, settings, and printer BMPs before replacing an older
build. The launcher determines DS or DSi execution mode; a filename alone does
not force that mode. 이전 빌드를 교체하기 전에 세이브·상태·설정·프린터 BMP를
백업하십시오. 실행 모드는 파일 이름이 아니라 런처가 결정합니다.

## What's new / 변경 사항

- **Linking → End Local Link** saves P2's battery data (`.sa2`) and resumes
  P1 without resetting the game, even when P2 has focus. Finish any trade
  and save in-game first. If writing fails, both players stay open for retry.
- **Wireless:** recover missing inputs, ignore stale requests during discovery
  and return to the paused menu after a connection timeout.
- **Compatibility:** restore more legacy states and keep sprites visible
  when a GBC game disables background priority.

- **통신 → 로컬 링크 종료**를 선택하면 2P를 조작 중이어도 2P의 저장 데이터만
  `.sa2`에 기록하고 1P로 돌아갑니다. 교환을 마치고 게임 안에서 먼저 저장하세요.
  쓰기에 실패하면 양쪽을 유지한 채 일시정지하므로 같은 메뉴에서 재시도할 수 있습니다.
- **무선 통신:** 누락된 입력을 다시 요청하고, 접속 중에 이전 세션의 입력 요청을
  무시합니다. 연결이 끊기면 일시정지 메뉴로 돌아갑니다.
- **호환성:** 구버전 상태 복원을 개선하고 GBC에서 배경 우선순위를 해제했을 때
  스프라이트가 가려지는 문제를 수정했습니다.

[Release notes / 변경 내역](docs/releases/v0.5.17.md) · [Changelog](CHANGELOG) · [All releases / 이전 버전](https://github.com/GimoXagros/GameYob/releases) · [Tags](https://github.com/GimoXagros/GameYob/tags)

## Quick start / 시작하기

Copy the executable for your launcher to the SD card and open a `.gb` or `.gbc`
file. **R** opens the menu and **L** fast-forwards by default. Use
**Settings → Language** to switch languages, then **Save Settings**.
See [custom language files](languages/README.md) for editable templates.

런처에 맞는 실행 파일을 SD 카드에 복사하고 `.gb` 또는 `.gbc` 파일을 여세요.
기본 조작은 **R** 메뉴, **L** 배속입니다. **Settings → Language → 한국어**를
선택한 후 설정을 저장하세요.

## Current features / 주요 기능

- Touch-capable DS/DSi menus and file chooser; physical controls remain available.
- GB/GBC cartridge support including MBC7, HuC1, HuC3, and MMM01, with
  cartridge-specific physical validation still incomplete.
- SGB border and partial host-runtime support; a complete SNES host is **not** claimed.
- Game Boy Printer packet handling and numbered BMP output beside the ROM.
- English, Japanese, and Korean menus and guides; editable language files.
- The v0.5.17 DS banner reads `GameYob Custom` / `A Gameboy Emulator for DS` /
  `GimoXagros`, using the supplied transparent icon.

기능의 범위와 검증 한계는 [v0.5.17 릴리스 기록](docs/releases/v0.5.17.md)과
[CHANGELOG](CHANGELOG)에 있습니다. SGB 호스트 구현과 희귀 카트리지 실기
검증은 아직 완료되지 않았습니다.

## Compatibility and TODO / 호환성 및 남은 작업

[TODO: priorities, difficulty and hardware checks / 우선순위·난이도·실기 검증](TODO.md)
· [Game compatibility / 호환성 기록](docs/features/emulation-compatibility.md)

Save/RTC, two-device NiFi and display/audio passed the reporter's test
on an earlier v0.5.17 candidate. End Local Link still needs a device check.
Native 3DSX remains [deferred](backup/3dsx/TODO.md).

시험판에서 저장·RTC, 무선 통신, 화면·음향이 정상이라는 실기 보고를 받았습니다.
그 뒤 추가한 로컬 링크 종료와 구버전 실기 상태 파일은 추가 확인이 필요합니다.
네이티브 3DSX는 계속 보류합니다.

User-reported good overall performance on a 3DS in DS mode does not establish
all-games or all-device compatibility. When [reporting an issue](https://github.com/GimoXagros/GameYob/issues/new), provide the
revision, device/launcher, settings, steps, and ROM SHA-256—not the ROM or saves.

## Development and credits / 개발 및 기여

See [BUILDING.md](BUILDING.md) for the pinned DS/DSi build and tests,
[CONTRIBUTORS.md](CONTRIBUTORS.md) for attribution, and
[repository policy](docs/maintenance/repository-policy.md) for branch, tag,
and release handling. Selected older builds through v0.5.10 are in
[`old_releases`](old_releases); the deferred native 3DSX binary remains in
[`backup/3dsx`](backup/3dsx).

See [LICENSE](LICENSE) for the project license. GameYob uses the BlocksDS
rumble API instead of the inherited EZFlash code.
Earlier artifacts are historical and not cleared by this change; see
[THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt).
