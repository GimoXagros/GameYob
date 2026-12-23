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

## [v0.5.16](https://github.com/GimoXagros/GameYob/releases/tag/v0.5.16) · Choose one ZIP / 설치 파일 선택

| Package / 패키지 | DS · DS Lite · 3DS (DS mode) | DSi mode (TWL) |
| --- | --- | --- |
| [Standard / 기본](https://github.com/GimoXagros/GameYob/releases/download/v0.5.16/gameyob-v0.5.16.zip) | `gameyob.nds` | `gameyob_dsi.nds` |
| [Side by side / 기존판과 함께 설치](https://github.com/GimoXagros/GameYob/releases/download/v0.5.16/gameyob-custom-v0.5.16.zip) | `gameyob-custom.nds` | `gameyob-custom-dsi.nds` |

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

- **Saves:** if a save cannot be opened or read, press **A** to retry or
  **B** to choose another ROM. Failed writes can be retried before switching
  games, changing autosave or starting a link.
- **Local Link:** player 1 owns save states and Suspend. Use **Swap Focus**
  to return to P1. Battery saves remain separate (`.sav` and `.sa2`).
- **GB Printer:** direct launches now keep numbered BMPs beside the ROM
  even with a short fallback name. Tales of Phantasia: Narikiri Dungeon
  prints the character and caption together at 75–125% density.

- **저장:** 세이브를 열거나 읽지 못하면 **A**로 재시도하거나 **B**로 ROM을 다시
  선택하세요. 게임·자동 저장 설정·링크 전환 중 기록에 실패해도 재시도할 수 있습니다.
- **로컬 링크:** 상태 저장과 일시중단은 1P 전용입니다. **포커스 교체**로 1P로
  돌아가세요. 게임 내 저장은 1P `.sav`, 2P `.sa2`로 구분합니다.
- **GB 프린터:** 런처에서 한글 이름의 ROM을 직접 실행해도 BMP를 ROM 옆에
  저장합니다. 나리키리 던전은 농도 75~125%에서 그림과 이름을 한 장에 출력합니다.

[Release notes / 변경 내역](docs/releases/v0.5.16.md) · [Changelog](CHANGELOG) · [All releases / 이전 버전](https://github.com/GimoXagros/GameYob/releases) · [Tags](https://github.com/GimoXagros/GameYob/tags)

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
- The v0.5.16 DS banner reads `GameYob Custom` / `A Gameboy Emulator for DS` /
  `GimoXagros`, using the supplied transparent icon.

기능의 범위와 검증 한계는 [v0.5.16 릴리스 기록](docs/releases/v0.5.16.md)과
[CHANGELOG](CHANGELOG)에 있습니다. SGB 호스트 구현과 희귀 카트리지 실기
검증은 아직 완료되지 않았습니다.

## Compatibility and TODO / 호환성 및 남은 작업

[TODO: priorities, difficulty and hardware checks / 우선순위·난이도·실기 검증](TODO.md)
· [Game compatibility / 호환성 기록](docs/features/emulation-compatibility.md)

Next checks: two-device NiFi, older save states and display/audio regressions.
Native 3DSX remains [deferred](backup/3dsx/TODO.md).

다음 확인 대상은 두 기기 간 무선 링크, 구버전 상태 파일, 화면·음향 회귀입니다.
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
