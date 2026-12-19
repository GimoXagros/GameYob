# Emulation regression and compatibility status

## DS/DSi coverage and validation limits

| Area | Implemented behavior | Automated check |
| --- | --- | --- |
| SGB border | CHR/PCT decoding, flips, palettes and masks | `sgbborder_test.cpp` |
| Window | WX clipping (0-6 and 166), hidden WX 167, per-line hide/resume, WY and enable gating | `gb_render_rules_test.cpp` |
| DS Window layers | DMG/SGB full-width transitions and split-window masks | [DS register test](../../tests/ds_window_transition_test.py) |
| Sprites | first-ten selection support and DMG X/OAM priority order | `gb_render_rules_test.cpp` |
| CGB priority | LCDC bit 0 cancels BG/window priority | `gb_render_rules_test.cpp` |
| Noise channel | hardware-form 15-bit and 7-bit LFSR, periods 32767/127 | `gb_noise_test.cpp` |
| DS NiFi | packet length/CRC, every-byte truncation/corruption, fixed-seed mutation, ACK/sequence wrap and ordered fragment assembly | `nifi_protocol_test.cpp` |
| RTC | MBC3 rollover/carry/halt and HuC3 minute/day/year rollover | `rtc_test.cpp` |
| Patched ROM layout | physical/non-power-of-two banks, 8 MiB boundary, RAM headers through 128 KiB | `rom_layout_test.cpp` |
| MMM01 | power-on menu mapping, ROM/RAM masks, banking, multiplex and locks | `mmm01_test.cpp` |
| SGB host foundation | bounded WRAM access, CPU faults, APU program transfer and prototype OBJ decode | `sgb_host_test.cpp` |
| Save states | exact version 1-8 prefix/tail sizing, every-byte truncation and fixed-seed scalar mutation | `state_validation_test.cpp` |
| SGB packet protocol | all command IDs, packet-count validity and bounded DATA_SND payload | `sgb_protocol_test.cpp` |
| MBC7 | serial EEPROM protection/read/write/erase/all commands and transaction-state restore | `mbc7_eeprom_test.cpp` |
| HuC1 | RAM/IR selection and ROM/RAM bank masks | `huc1_rules_test.cpp` |
| Localization | INI/JSON/XML/YAML, UTF-8 Korean/Japanese and English fallback | `localization_test.cpp` |
| Unicode UI | UTF-8 column count and boundary-safe clipping | `text_test.cpp` |
| DS audio | independent NR50 SO1/SO2 volume/routing model | build plus hardware test required |
| Cheats | GameShark `0x8x` external-SRAM bank writes and hexadecimal validation | build plus game test required |

## Game-level checks

| Game / test | Platform | Result | Notes |
| --- | --- | --- | --- |
| Castlevania Legends (Korean patch) | 3DS in DS mode, DSpico | Pass (reporter, FF8A candidate) | No intermittent white line while holding L. [Issue #8 and pre-fix screenshots](https://github.com/GimoXagros/GameYob/issues/8#issuecomment-7779170047). Included in [v0.5.14 reissue](../releases/v0.5.14.md). |
| Tales of Phantasia Narikiri Dungeon (AN6J) | Azahar 2125.1.3, archived 3DSX | Historical emulator test | [SGB border and centered picture](sgb-borders.md); not a DS/DSi hardware result |
| Tales of Phantasia Narikiri Dungeon (AN6J) | physical Nintendo 3DS, NDS build in DS mode | Pass (user-reported) | SGB border reset, repeated ROM loading and RTC accepted in the v0.5.8-ko development line; v0.5.9-ko touch/mapper changes need a new physical pass |

Cartridge images and commercial game data are never committed. Hashes may be
recorded so a lawful local copy can be matched to the test result.

## Still pending

- User-reported Korean Pokemon Silver model-warning screen with Detect GBA On;
  Off boots normally. Exact ROM/build/BIOS/suspend-state combination and root
  cause are not established. This is not attributed to DSpico or GBARunner3.
- Real legacy `.ys*` fixtures remain untested. Synthetic versions 1-8 and
  variable tails are preflighted before large-array mutation, but loading does
  not duplicate all emulator RAM and is not a fully transactional operation.

- real DS/DSi/3DS-in-DS-mode wireless-link tests;
- deferred [native 3DSX renderer, audio, LAN and bridge tests](../../backup/3dsx/TODO.md);
- a larger per-game compatibility matrix, especially commercial games that change WX
  during a scanline or depend on SNES-side SGB audio.
- complete SGB host 65C816/SPC700/DSP timing and final prototype OBJ composition;
- legacy cartridge types 0x15-0x17, whose hardware behavior remains undocumented/unknown;
- complete physical-hardware validation of MBC7/HuC behavior; see
  [`rare-cartridge-validation.md`](rare-cartridge-validation.md).
