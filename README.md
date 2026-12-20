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

## [v0.5.15](https://github.com/GimoXagros/GameYob/releases/tag/v0.5.15) · Choose one ZIP / 설치 파일 선택

| Package / 패키지 | DS · DS Lite · 3DS (DS mode) | DSi mode (TWL) |
| --- | --- | --- |
| [Standard / 기본](https://github.com/GimoXagros/GameYob/releases/download/v0.5.15/gameyob-v0.5.15.zip) | `gameyob.nds` | `gameyob_dsi.nds` |
| [Side by side / 기존판과 함께 설치](https://github.com/GimoXagros/GameYob/releases/download/v0.5.15/gameyob-custom-v0.5.15.zip) | `gameyob-custom.nds` | `gameyob-custom-dsi.nds` |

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

- **Detect GBA:** corrected color-mode startup registers and BIOS handoff.
  The reporter confirmed Korean Pokémon Silver now starts on hardware.
  Detect GBA changes boot identification, not game speed.
- **Saves:** retry failed SRAM and RTC writes before leaving the game.
  Save states are written to a temporary file before replacing the previous slot.
- **GB Printer:** the tested Tales of Phantasia: Narikiri Dungeon print now
  produces one 160×144 BMP instead of two white strips. This was verified
  on the PC core with both Japanese and Korean editions.

- **GBA 감지:** 컬러 모드의 초기 레지스터와 BIOS 종료 처리를 수정했습니다.
  한국어판 포켓몬스터 은은 제보자가 실기에서 정상 부팅을 확인했습니다.
- **저장:** SRAM·RTC 기록 실패 시 종료 전 재시도할 수 있습니다.
  상태 저장은 임시 파일 기록을 마친 뒤 기존 슬롯을 교체합니다.
- **GB 프린터:** 테일즈 오브 판타지아 나리키리 던전의 인쇄물이 백지 두 장으로
  나뉘던 문제를 수정했습니다. 한글판과 일본어판 모두 PC 코어에서 그림과
  글자가 담긴 160×144 BMP 한 장을 확인했습니다.

[Release notes / 변경 내역](docs/releases/v0.5.15.md) · [Changelog](CHANGELOG) · [All releases / 이전 버전](https://github.com/GimoXagros/GameYob/releases) · [Tags](https://github.com/GimoXagros/GameYob/tags)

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
- The v0.5.15 DS banner reads `GameYob Custom` / `A Gameboy Emulator for DS` /
  `GimoXagros`, using the supplied transparent icon.

기능의 범위와 검증 한계는 [v0.5.15 릴리스 기록](docs/releases/v0.5.15.md)과
[CHANGELOG](CHANGELOG)에 있습니다. SGB 호스트 구현과 희귀 카트리지 실기
검증은 아직 완료되지 않았습니다.

## Compatibility and TODO / 호환성 및 남은 작업

- [Game compatibility](docs/features/emulation-compatibility.md): expand hardware tests for [wireless link](docs/features/wireless-link.md) and [rare cartridges](docs/features/rare-cartridge-validation.md). 무선 통신과 희귀 카트리지 실기 검증이 더 필요합니다.
- [SGB host](docs/features/sgb-host-coverage.md): timing, sound and object rendering remain incomplete. SGB 타이밍·사운드·오브젝트 표시 보완이 필요합니다.
- Verify merged printer output and save retries on more DS/DSi launchers.
  여러 실기 환경에서 인쇄물 결합과 저장 재시도 동작을 확인할 예정입니다.
- Native 3DSX development, scaling, performance work, and LAN validation are
  deferred together; see [the archived 3DSX plan](backup/3dsx/TODO.md).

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
