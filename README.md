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

## [v0.5.14](https://github.com/GimoXagros/GameYob/releases/tag/v0.5.14) · Choose one ZIP / 설치 파일 선택

| Package / 패키지 | DS · DS Lite · 3DS (DS mode) | DSi mode (TWL) |
| --- | --- | --- |
| [Standard / 기본](https://github.com/GimoXagros/GameYob/releases/download/v0.5.14/gameyob-v0.5.14.zip) | `gameyob.nds` | `gameyob_dsi.nds` |
| [Side by side / 기존판과 함께 설치](https://github.com/GimoXagros/GameYob/releases/download/v0.5.14/gameyob-custom-v0.5.14.zip) | `gameyob-custom.nds` | `gameyob-custom-dsi.nds` |

Both ZIPs contain the same binaries under different names, guides, language
examples, notices and checksums. Neither includes ROMs, BIOS, firmware or
native 3DSX. Settings and saves may be shared between installations.

두 ZIP은 실행 파일의 이름과 설치 경로만 다르며 설정과 세이브를 공유할 수 있습니다.
ROM·BIOS·펌웨어·네이티브 3DSX는 포함하지 않습니다.

Back up saves, states, settings, and printer BMPs before replacing an older
build. The launcher determines DS or DSi execution mode; a filename alone does
not force that mode. 이전 빌드를 교체하기 전에 세이브·상태·설정·프린터 BMP를
백업하십시오. 실행 모드는 파일 이름이 아니라 런처가 결정합니다.

## v0.5.14 · FF8A update / 수정 재배포

**Installed the first v0.5.14? Download the ZIP again.** This same-version
rebuild fixes the intermittent white line during L fast-forward in
[Castlevania Legends (#8)](https://github.com/GimoXagros/GameYob/issues/8).
The reporter confirmed the fix on a 3DS in DS mode with DSpico. No new
setting or speed limit is required. The reissued build is [`848b4ed56ca4`](https://github.com/GimoXagros/GameYob/commit/848b4ed56ca4176105b0e01f3037e76d2484cf77).

**초기 v0.5.14를 설치했다면 ZIP을 다시 받으세요.** 악마성 드라큘라 칠흑의 전주곡에서
L 배속 중 간헐적으로 나타나던 흰 가로줄을 수정했습니다. 제보자가 3DS의
DS 모드와 DSpico에서 FF8A 수정본을 확인했습니다. 수정판 리비전은
`848b4ed56ca4`이며 별도 설정은 필요 없습니다.

Fixes an ARM9 crash when opening the menu, restores menu text after scaling,
and improves save handling and link recovery.

메뉴 진입 시 ARM9 오류, 화면 확대 후 메뉴 글자 표시, 저장 및 링크 복구 문제도 개선했습니다.

[Release notes / 변경 내역](docs/releases/v0.5.14.md) · [Changelog](CHANGELOG) · [All releases / 이전 버전](https://github.com/GimoXagros/GameYob/releases) · [Tags](https://github.com/GimoXagros/GameYob/tags)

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
- The v0.5.14 DS banner reads `GameYob Custom` / `A Gameboy Emulator for DS` /
  `GimoXagros`, using the supplied transparent icon.

기능의 범위와 검증 한계는 [v0.5.14 릴리스 기록](docs/releases/v0.5.14.md)과
[CHANGELOG](CHANGELOG)에 있습니다. SGB 호스트 구현과 희귀 카트리지 실기
검증은 아직 완료되지 않았습니다.

## Compatibility and TODO / 호환성 및 남은 작업

- [Game compatibility](docs/features/emulation-compatibility.md): expand hardware tests for [wireless link](docs/features/wireless-link.md) and [rare cartridges](docs/features/rare-cartridge-validation.md). 무선 통신과 희귀 카트리지 실기 검증이 더 필요합니다.
- [SGB host](docs/features/sgb-host-coverage.md): timing, sound and object rendering remain incomplete. SGB 타이밍·사운드·오브젝트 표시 보완이 필요합니다.
- A user reports that Korean Pokémon Silver shows a model warning with
  **Detect GBA On** but starts normally with it Off. The exact cause is not
  verified. Detect GBA is a boot-identification flag, not a speed option.
  한국어판 포켓몬 은에서 기종 경고가 나오면 GBA 감지를 끄고 다시 시작하세요. 정확한 원인은 미확인입니다.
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
