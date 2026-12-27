# GameYob v0.5.17 user guide (English)

## 1. Choose a build

The side-by-side ZIP uses `gameyob-custom.nds` and `gameyob-custom-dsi.nds` respectively. The binaries match the standard ZIP. Settings and saves may still be shared; back them up before switching.

- `gameyob.nds`: recommended for DS, DS Lite, flashcards, and Nintendo 3DS DS mode.
- `gameyob_dsi.nds`: use only with a launcher that explicitly starts DSi mode. It uses the same portable emulator payload and does not guarantee higher emulation speed.
- Nintendo 3DS users can run `gameyob.nds` in DS mode. The experimental native 3DSX build is not included in this release and is preserved only in [`backup/3dsx`](../../backup/3dsx).

No ROM or BIOS is included. Copy legally obtained `.gb`, `.gbc`, or `.gbs` files to the SD card and select one in GameYob. Keep `gameyobds.ini` writable; it is created at the SD root by the console builds.

## 2. Controls and menu

The default DS-family mapping uses the D-pad, A/B, Start, and Select as expected. R opens the menu and L fast-forwards on the default DS mapping. Use **Settings → Button Mapping** to change any binding. Available actions include Menu, Menu/Pause, Save, autofire, fast-forward, reset, and local-link focus swap. The scale action is currently effective only in the DS/DSi builds.

**Display → Touch Menu** is On by default. While it is enabled, menus and the ROM/File Chooser are temporarily routed to the physical Bottom Screen without changing the saved **Game Screen** setting. Tap a different row once to select it; tap the selected action row again to execute it. On a selected value row, tap its left or right half for the previous or next value. In the title row, left/right changes category and the center closes the menu. The chooser uses the same select-then-open rule; its arrow areas scroll and its bottom exit row performs Y. Physical buttons remain available. The configurable gameplay **Touch** binding is independent and resumes outside these UI screens. The same behavior is available when `gameyob.nds` runs on Nintendo 3DS in DS mode.

## 3. ROM menu, saves, and suspend

- **State Slot** chooses slot 0–9. **Save State**, **Load State**, and **Delete State** act on that slot.
- **Reset** reboots the current cartridge. **Suspend** writes a resumable state.
- **Exit** saves normally. **Exit without saving** deliberately skips the final save. **Quit to Launcher** returns to the DS/3DS launcher.
- Battery saves use `.sav`; the second local Game Boy uses `.sa2`. State files use `.ys0`–`.ys9`, while suspend uses `.yss`.
- **Autosaving** controls background SRAM writes on DS builds. Always exit normally before removing power or the SD card.

If a save cannot be opened or read at startup, press **A** to retry or **B** to choose a ROM. A failed write leaves the autosave setting unchanged. If a manual save shortcut pauses the game and opens the menu with an error, retry saving.

If an SRAM write fails during Exit, Suspend or Quit to Launcher, keep the SD card inserted and retry. **Exit without saving** discards pending changes, not sectors already written. Keep any leftover `.yt*` (temporary) or `.yb*` (backup) state files until you have copied the whole folder to a safe place. This cannot protect against power loss or a save that could not be opened.

## 4. Settings and language

- **Language** selects embedded English, Japanese, Korean, or Custom. The change is immediate.
- **Select Language File** loads a UTF-8 INI, JSON, XML, YAML, or YML file after Custom is selected.
- **Save Settings** writes `gameyobds.ini` and creates an English `gameyob_language.ini` template beside it if one does not exist. Existing custom templates are never overwritten.
- **Console Output** selects Off, clock, FPS+clock, or debug logging.
- **GB Printer** enables printer emulation. Successful print jobs are saved as numbered BMP files beside the ROM; back up the SD card before testing or printing important images. Consecutive strips of one print are combined in a single BMP. The first strip is saved immediately; a continuation updates that same numbered image. Multiple copies and physical paper effects are not simulated.
- DS-only options include **Rumble Pak**, **GB Camera** (Inner/Outer on supported DSi hardware), and **Autosaving**.

External language details and examples are in [the language-file guide](../../languages/README.md).

## 5. Cheats

Place a cheat file beside the ROM with the same base name: `Game.gbc` uses `Game.cht`. UTF-8 is recommended; CP949 is also accepted for Korean legacy lists. Each line contains a Game Genie code (`AAA-BBB` or `AAA-BBB-CCC`) or an eight-digit GameShark code, its enabled flag, and its display name. Open **Settings → Manage Cheats** to toggle entries, then use **Save Settings** to retain the selection.

## 6. Display, borders, and Game Boy modes

- **Game Screen** chooses the top or bottom screen; **Single Screen** hides the unused console screen.
- Scaling offers Off, x1.1–x1.3, Aspect, x1.4–x1.6 and Full. Vertical Pan sets the visible area at x1.4–x1.6. The Scale button toggles Off and your last scale.
- **Touch Menu** enables or disables touch-driven menu and file selection. It is On by default.
- **SGB Borders** enables borders supplied by compatible cartridges. **Custom Border** and **Select Border** load a BMP.
- **Select GBC BIOS** accepts an exact 0x900-byte `.bin` on DS and DSi. Reset or reload the game after selecting it, then choose the desired **GBC Bios** mode. **Save Settings** stores its absolute path as `biosfile` in `gameyobds.ini`. With no selected path, the legacy `gbc_bios.bin` lookup in GameYob's current working directory remains available. The BIOS is optional and not distributed.
- **GBC Mode** offers Off, If Needed (CGB-only header `0xC0`), or On (CGB-compatible headers `0x80`/`0xC0`); On does not force monochrome-only headers into CGB mode. **SGB Mode** chooses Off, Prefer GBC, or Prefer SGB. **Detect GBA** is a boot identification flag, not a speed option. Reset/reload after changing these modes.

## 7. v0.5.17 behavior and known limitation

SGB-border extraction may perform a disposable startup before normal play. Back up saves and do not mistake a brief startup delay for a hang. Fast-forward is L on the default DS mapping; **Detect GBA** is unrelated. The v0.5.14 FF8A reissue corrects intermittent white lines in Castlevania Legends during L fast-forward ([#8](https://github.com/GimoXagros/GameYob/issues/8)).

For printer output, set **Settings → GB Printer → On** before starting a compatible game. GameYob includes packet/serial validation and staged BMP output. Completed numbered BMPs are written beside the ROM (for example, `game-0.bmp`) through a temporary `.tmp` file; keep free SD space and back up existing data. One-copy output is supported. GameYob v0.5.17 approximates AN6J’s 75–125% density with four shades of gray; it does not simulate thermal paper. The two strips printed by Tales of Phantasia: Narikiri Dungeon form a single 160×144 BMP. Leave the SD card inserted until printing finishes. For a report, provide the build revision, ROM SHA-256, settings, and steps—not ROM/BIOS/save files or private printouts. Reprint old blank images. Existing numbered BMPs are not converted. Check the next free number after the game finishes printing.

The earlier brief whole-screen black flicker has not been re-observed in the user's recent hardware runs, but no cause-linked general renderer fix is claimed. If it returns, record Scaling, Filter, Game Screen, border, and fast-forward settings and whether display recovers without Reset. The standard NDS builds do not enable the experimental staged renderer or video/HBlank trace builds. Diagnostic CSV behavior belongs only to separately labeled private builds.

## 8. Sound and debug options

**Sound Channels** independently enables pulse 1, pulse 2, wave, and noise. **Debug → Sound** is the master switch. DS-only timing switches (**Wait for Vblank**, **Hblank**, **Window**, and **Sound Timing Fix**) should normally remain at their defaults; they are compatibility diagnostics. **ROM Info** shows mapper/ROM/RAM data and **Version Info** shows the exact build revision.

Native 3DS-specific audio diagnostics are documented with the archived build and are outside the active DS/DSi release.

## 9. Local and wireless link

### Local Link

**Linking → Local Link** runs the same ROM twice. P1 uses `.sav` and P2 uses `.sa2`. Starting a local link closes any wireless session. Use **Swap Focus** to change players.

To keep playing as P1, finish the trade or battle and save in each game first. Choose **Linking → End Local Link** from either player. It writes P2's battery data, closes only P2 and returns to P1 without resetting. It does not create a save state. On failure both players remain paused. Keep the SD card inserted and retry **End Local Link**. This action is unavailable during wireless play.

Only P1 can save, load or delete states and use Suspend. Use **Swap Focus** to return from P2. Suspend does not restore the two-player session.

### DS/DSi wireless

**Wireless Link** uses raw local NiFi and does not require Internet access. Choose Host or Client and the same link type on both systems. Keep both devices nearby. DS, DSi, and 3DS DS-mode builds use this backend.

After 120 consecutive polls without the expected input, GameYob stops wireless play and opens the pause menu. This is a poll count, not a timer in seconds.

Native 3DS LAN work is deferred with the archived 3DSX build. It cannot join an `.nds` raw-NiFi room directly; see [`backup/3dsx/TODO.md`](../../backup/3dsx/TODO.md).

## 10. RTC and patched ROMs

MBC3 and HuC3 clocks use elapsed host time, preserve the MBC3 halt/day-carry bits, and save clock data after SRAM. RTC-only cartridges with no external RAM are supported. Changing the system clock backwards resets the elapsed-time baseline rather than producing a huge jump.

Patched ROMs are sized from their physical file, not only the often-stale header byte. Non-power-of-two layouts are mirrored safely, standard SRAM headers through 128 KiB are supported, and partial banks read as `0xFF`. The hardware MBC5 limit is 8 MiB; larger or unsupported custom mappers require mapper-specific implementation.

## 11. Troubleshooting

**Missing print:** For non-ASCII ROM names, look for a numbered name such as `11D94C20-0.bmp` in the ROM folder. The eight characters may change depending on how you launched the game. Older builds may have saved prints in the launcher's emulator folder. Sort by modification time; existing BMPs are not moved.

- If a language does not change, select English once, reselect the target language, and save settings. For Custom, verify UTF-8 encoding and unchanged English keys.
- If an emulator replaces Unicode SD filenames with `?` before passing a directory entry to homebrew, GameYob cannot reconstruct those lost characters. Update the emulator or set `autoloadrom=/gb/your Korean filename.gbc` in `gameyobds.ini`; the value is UTF-8 and supports an absolute SD path.
- `gameyob_dsi.nds` requests DSi mode, but the launcher decides whether that mode is actually granted. If it starts in DS mode, performance can be the same as `gameyob.nds`.
- DS raw NiFi does not use the Internet connection. Keep devices nearby and use matching Host/Client and link-type settings.
- If a hack fails, check its mapper, physical size, and RAM header under **Debug → ROM Info**. MMM01 types 0x0B-0x0D are supported; legacy types 0x15-0x17 remain undocumented/unknown. MBC7 EEPROM/tilt and HuC1 banking/IR selection have automated coverage, but physical MBC7/HuC cartridge validation remains pending.
- Do not share ROMs or BIOS files in bug reports. Record the ROM SHA-256, mapper, platform, build revision, and reproduction steps instead.

## 12. Compatibility and limits

- Save-state format 8: the loader checks the structure of versions 1–8 and WRAM/VRAM bank values. These checks cannot detect every corrupt file. Keep backups and retain rejected states for diagnosis.
- SGB host: 256/256 65C816 opcode cases are present. Timing, IRQ validation and SPC700/DSP support are incomplete.
- DS NiFi rejects malformed or out-of-order fragments. Automated protocol tests do not replace two-device radio tests.

Korean Pokémon Silver: the reporter confirmed startup with Detect GBA enabled on a v0.5.15 test build. If a warning returns, use **Reset** without loading a state. Record **Debug → ROM Info**, BIOS settings and the launcher mode. BIOS found means the file was detected, not necessarily used.
