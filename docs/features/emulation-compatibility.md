# Emulation regression and compatibility status

## v0.5.17 checks

- **H1 / H4 / H5:** the tester reported normal saves and RTC, two-device
  wireless play, display and sound on `5ae25969ef52-t`. Not all launcher
  combinations, session durations or deliberate failures were reported.
- **H3:** End Local Link was added **after** that report. Host tests cover
  both focus positions, manual and automatic saving, short writes, failed
  flushes, retry, the next P1 frame and separate SRAM/RTC after restart.
  Device verification is pending. [Menu and radio](../../tests/nifi_ds_session_test.py)
  · [Save transitions](../../tests/save_transition_test.cpp).
- **NiFi:** simulated cable and SGB sessions compare 462 input frames under
  loss, delay, duplication and reconnects. They do not measure RF performance.
- **States:** 14 synthetic v1–8 migrations and 25 invalid inputs. PC files
  produced by historical v3/v5/v7 writers also resumed in new v8 slots.
  Device ABIs and early v3 clock variants remain unverified. Use copies.
- **Display and audio:** CGB priority and window transitions use simulated
  DS registers. [Sound routing](../../tests/ds_sound_routing_test.py) checks
  NR50/NR51 and mute transitions, not analog audio quality.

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

## v0.5.16 checks

- **Save & RTC (H1) / Local Link (H3):** the reporter confirmed normal use
  on candidate `264104070e45-t`. Host tests exercise failed writes, retries,
  state restoration and separate SRAM/RTC reads after restarting both players.
  The device report does not cover forced I/O failures or two-device NiFi.
- **GB Printer (H2):** candidate `571b51d0b445-t` produced four complete
  160×144 BMPs beside the ROM. Their palettes match 100%, 125%, 75% and
  100% in order. PC core tests covered every integer setting from 75% to
  125% in Japanese and Korean AN6J, with one image and caption per file.
  Density approximates ink levels, not the response of thermal paper.
- These reports concern development builds, not a full device matrix or
  a separate playthrough of the tagged binaries.

## v0.5.15 checks

- Korean Pokémon Silver (AAXK): the reporter confirmed the Detect GBA startup
  warning was resolved on hardware with a test build. The original warning
  was not reproduced on the host. Direct and BIOS entry registers are covered
  by [color_boot_registers_test.cpp](../../tests/color_boot_registers_test.cpp).
- Tales of Phantasia: Narikiri Dungeon (AN6J), Japanese and Korean editions:
  the PC core printed the selected character and caption as one 160×144 BMP.
  Both results matched the source strips pixel by pixel after palette mapping.
  [Printer regression tests](../../tests/gbprinter_test.cpp) cover strip order,
  file collisions, write failures, retries and ROM changes.

## Still pending

- Mode-specific retests on the final ZIPs and controlled save failures on spare media.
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
