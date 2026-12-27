#define main lifecycle_harness_main
#include "romfile_bios_lifecycle_test.cpp"
#undef main

#include <cstddef>
#include <filesystem>
#include <vector>
#ifdef _WIN32
#include <process.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

// Production manager + MBC3; the lifecycle harness injects short writes
// into real files. Use the last byte of two non-adjacent 512-byte sectors.
static void change(Gameboy* gb, u8 value) {
    gb->writeMemory(0, 0x0a);
    gb->writeMemory(0x4000, 0);
    gb->writeSram(511, value);
    gb->writeSram(8191, value + 1);
    gb->writeMemory(0x4000, 8);
    gb->writeMemory(0xa000, value + 2);
}

static void check(Gameboy* gb, u8 value) {
    assert(gb && gb->externRam);
    assert(gb->externRam[511] == value && gb->externRam[8191] == value + 1);
    assert(gb->gbClock.mbc3.s == value + 2);
}

static void restoreSlot(const char* rom) {
    assert(mgr_loadRom(rom));
    check(gameboy, 35);
    assert(gameboy->saveState(3));
    for (bool* fault : {&shortSramWrite, &shortClockWrite, &failFlush}) {
        change(gameboy, 15);
        assert(mgr_save(true)); // Clean dirty bits; disk now differs from slot 3.
        *fault = true;
        assert(gameboy->loadState(3) == 0);
        assert(!mgr_unloadRom() && gameboy->isRomLoaded() && liveFiles == 1);
        check(gameboy, 35);
        *fault = false;
        assert(mgr_unloadRom() && !liveFiles && mgr_loadRom(rom));
        check(gameboy, 35);
    }
}

static void transitions(const char* rom) {
    for (bool* fault : {&failSaveOpen, &failSaveRead, &failClockRead}) {
        *fault = true;
        assert(!mgr_loadRom(rom));
        assert(!gameboy->isRomLoaded() && !gameboy->externRam && !liveFiles);
        *fault = false;
    }
    failSaveOpen = retrySaveOpen = true;
    assert(mgr_loadRom(rom) && mgr_startGb2(2));
    assert(savePrompts == 4);
    check(gameboy, 10);
    check(gb2, 20);
    Gameboy* first = gameboy;
    Gameboy* second = gb2;
    // A full write after restoring a state can fail without a previous SRAM write.
    for (bool* fault : {&shortSramWrite, &shortClockWrite}) {
        *fault = true;
        assert(first->saveGame() != 0);
        assert(!mgr_save(true));
        *fault = false;
        assert(mgr_save(true));
    }
    const int stops = nifiStops;
    shortSramWrite = shortClockWrite = true;
    change(first, 30);
    change(second, 40);
    second->updateAutosave(); // First player is still before its first VBlank.
    assert(!second->unloadRom());
    assert(!mgr_stopGb2());
    assert(!mgr_startGb2(2));
    mgr_swapFocus();
    assert(!mgr_startGb2(2));
    assert(!mgr_unloadRom() && !mgr_loadRom(rom));
    assert(gameboy == second && gb2 == first && nifiStops == stops);
    assert(first->linkedGameboy == second && second->linkedGameboy == first);
    assert(liveFiles == 2 && first->getRomFile() == second->getRomFile());
    check(first, 30);
    check(second, 40);

    shortSramWrite = shortClockWrite = false;
    assert(mgr_startGb2(2) && gameboy == first && mgr_isInternalClockGb(first));
    check(gameboy, 30);
    check(gb2, 40);
    shortSramWrite = true;
    change(gb2, 45);
    // A peer can have scheduled an external-clock byte for the next frame.
    first->cycleToSerialTransfer = 23;
    first->gbRegs.pc.w = 0xc000;
    first->writeMemory(0xc000, 0x18); // JR -2, so P1 can run a full frame after detach.
    first->writeMemory(0xc001, 0xfe);
    mgr_swapFocus();
    assert(!mgr_stopGb2() && gb2 == first && gameboy->linkedGameboy == first);
    assert(first->cycleToSerialTransfer == 23 && liveFiles == 2);
    shortSramWrite = false;
    assert(mgr_stopGb2() && !gb2 && gameboy == first && !gameboy->linkedGameboy);
    assert(gameboy->cycleToSerialTransfer == -1 && liveFiles == 1);
    const int frame = mgr_frameCounter;
    mgr_runFrame();
    assert(mgr_frameCounter == frame + 1 && first->gbRegs.pc.w == 0xc000);
    check(first, 30);
    assert(mgr_startGb2(2));
    assert(gameboy->cycleToSerialTransfer == -1);
    check(gb2, 45);
    // SGB join discards 2P and imports into 1P, even with 2P focused.
    // An error on 1P alone must block the handoff before either detaches.
    mgr_swapFocus();
    shortSramWrite = true;
    change(first, 32);
    assert(!mgr_stopGb2(true) && gb2 == first && gameboy->linkedGameboy == first);
    shortSramWrite = false;
    assert(mgr_stopGb2(true) && gameboy == first && !gb2);
    shortSramWrite = true;
    change(first, 33);
    assert(!mgr_stopGb2(true));
    shortSramWrite = false;
    assert(mgr_stopGb2(true));
    assert(mgr_unloadRom(true) && mgr_loadRom(rom) && mgr_startGb2(2));
    check(gameboy, 33);
    check(gb2, 45);
    shortClockWrite = true;
    change(gameboy, 35);
    change(gb2, 50);
    mgr_swapFocus();
    gameboy->cycleToSerialTransfer = 42;
    assert(!mgr_unloadRom());
    assert(gameboy->cycleToSerialTransfer == 42);
    shortClockWrite = false;
    assert(mgr_unloadRom() && !gb2 && !liveFiles);
    assert(gameboy->cycleToSerialTransfer == -1);
}

static void saveTypes(const std::string& dir) {
    const std::string path = dir + "/mapper.gb";
    writeFixture(path.c_str(), 0x10000, true);
    for (int mapper : {0x11, 0x0f, 0x22}) {
        FILE* file = fopen(path.c_str(), "r+b");
        assert(file && !fseek(file, 0x147, SEEK_SET));
        assert(fputc(mapper, file) == mapper && !fclose(file));
        if (mapper == 0x22) {
            FILE* partial = fopen((dir + "/mapper.sav").c_str(), "wb");
            assert(partial && fputc(42, partial) == 42 && !fclose(partial));
        }
        assert(mgr_loadRom(path.c_str()));
        if (mapper == 0x11) assert(!gameboy->getLinkSaveDataSize() && !liveFiles);
        if (mapper == 0x0f) assert(gameboy->getLinkSaveDataSize() == sizeof(ClockStruct));
        if (mapper == 0x22) {
            assert(gameboy->externRam[0] == 42 && gameboy->externRam[255] == 0xff);
            assert(mgr_unloadRom(true) && mgr_loadRom(path.c_str()));
            assert(gameboy->externRam[0] == 42 && gameboy->externRam[255] == 0xff);
        }
        assert(mgr_unloadRom() && !liveFiles);
    }
}

// Independent native-layout fixture: bef39af^ (v2), a1251d8^ (v3).
// The v3 MBC3 selector followed StateStruct; SGB data first appeared in v4.
struct LegacyState {
    Registers regs;
    int halt, ime;
    bool doubleSpeed, biosOn;
    int gbMode, romBank, ramBank, wramBank, vramBank, memoryModel;
    ClockStruct clock;
    int scanlineCounter, timerCounter, phaseCounter, dividerCounter;
    int serialCounter;
    bool ramEnabled;
};

static size_t legacyBytes(int version) {
    if (version == 1) return offsetof(LegacyState, serialCounter);
    if (version == 2) return offsetof(LegacyState, ramEnabled);
    return sizeof(LegacyState);
}

static void writeLegacy(const std::string& path, int version, u8 selector, int banks) {
    LegacyState state = {};
    state.regs.pc.w = 0xc000;
    state.regs.bc.w = 0x1230 + version;
    state.romBank = 1;
    state.ramBank = banks - 1;
    state.wramBank = 3;
    state.vramBank = 1;
    state.clock.mbc3.s = 20 + version;
    state.serialCounter = 1234;
    state.ramEnabled = true;
    std::vector<u8> ram(0x80 + 0x4000 + 0x8000 + 0x200 + 0x2000 * banks);
    ram[0x80] = 0x50 + version;
    ram[0x80 + 0x4000] = 0x04; // INC B at the saved PC
    ram.back() = 0x60 + version;
    FILE* file = fopen(path.c_str(), "wb");
    assert(file && fwrite(&version, sizeof(version), 1, file) == 1);
    assert(fwrite(ram.data(), ram.size(), 1, file) == 1);
    assert(fwrite(&state, legacyBytes(version), 1, file) == 1);
    if (version == 3) assert(fputc(selector, file) == selector);
    if (version >= 4) assert(fputc(0, file) == 0); // SGB off
    assert(!fclose(file));
}

static void expectBytes(FILE* file, const void* data, size_t length) {
    if (!length) return;
    std::vector<u8> bytes(length);
    assert(fread(bytes.data(), length, 1, file) == 1);
    assert(!memcmp(bytes.data(), data, length));
}

// Compare both loads against the original slot, not just against each other.
static void migrate(const std::string& base, bool restart, int fixtureBanks) {
    assert(mgr_loadRom((base + ".gb").c_str()));
    const std::string src = base + ".ys0";
    const std::string dst = base + ".ys1";
    FILE* file = fopen(src.c_str(), "rb");
    int version;
    assert(file && fread(&version, sizeof(version), 1, file) == 1);
    if (!restart && fixtureBanks) {
        const std::string cut = base + ".ys2";
        assert(std::filesystem::copy_file(src, cut));
        std::filesystem::resize_file(cut, std::filesystem::file_size(cut) - 1);
        gameboy->wram[0][0] = 0xcc;
        assert(gameboy->loadState(2) != 0 && gameboy->wram[0][0] == 0xcc);
        if (fixtureBanks > 1) {
            std::filesystem::resize_file(cut, std::filesystem::file_size(src) + 1);
            assert(gameboy->loadState(2) != 0 && gameboy->wram[0][0] == 0xcc);
            if (fixtureBanks == 16) {
                // Truncate to a four-bank length: the would-be state is zero SRAM.
                std::filesystem::resize_file(cut, std::filesystem::file_size(src) - 12 * 0x2000);
                assert(gameboy->loadState(2) != 0 && gameboy->wram[0][0] == 0xcc);
            }
        }
    }
    if (gameboy->loadState(restart ? 1 : 0) != 0) {
        fprintf(stderr, "v%d migration failed loading %s\n", version,
            (restart ? dst : src).c_str());
        abort();
    }
    expectBytes(file, gameboy->bgPaletteData, sizeof(gameboy->bgPaletteData));
    expectBytes(file, gameboy->sprPaletteData, sizeof(gameboy->sprPaletteData));
    expectBytes(file, gameboy->vram, sizeof(gameboy->vram));
    expectBytes(file, gameboy->wram, sizeof(gameboy->wram));
    assert(!fseek(file, 0x180, SEEK_CUR)); // Skip OAM and normalized IO.
    expectBytes(file, gameboy->hram + 0x180, 0x80);
    // External v1-4 tails are shorter than one bank. Synthetic lengths are explicit.
    int banks = fixtureBanks ? fixtureBanks : gameboy->getNumSramBanks();
    if (!fixtureBanks && version <= 4)
        banks = (std::filesystem::file_size(src) - ftell(file)) / 0x2000;
    assert(banks <= gameboy->getNumSramBanks());
    expectBytes(file, gameboy->externRam, 0x2000 * banks);
    LegacyState state = {};
    assert(fread(&state, legacyBytes(version), 1, file) == 1);
    if (version == 3 && gameboy->getRomFile()->getMBC() == MBC3) {
        const int selector = fgetc(file);
        if (selector >= 8 && selector <= 12) state.ramBank = selector;
    }
    assert(!fclose(file));
    assert(!memcmp(&state.regs, &gameboy->gbRegs, sizeof(Registers)));
    assert(gameboy->serialCounter == state.serialCounter);
    assert(gameboy->ramEnabled == (version < 3 || state.ramEnabled));
    assert(gameboy->currentRamBank == state.ramBank);
    assert(gameboy->wramBank == state.wramBank && gameboy->vramBank == state.vramBank);
    assert(!memcmp(&gameboy->gbClock.mbc3, &state.clock.mbc3, sizeof(state.clock.mbc3)));
    if (!restart) {
        assert(!std::filesystem::exists(dst) && gameboy->saveState(1));
        FILE* saved = fopen(dst.c_str(), "rb");
        const int current = 8;
        assert(saved);
        expectBytes(saved, &current, sizeof(current));
        assert(!fclose(saved));
    }
    if (fixtureBanks) {
        // The original RAM bank remains accessible unless v3 selected the RTC.
        assert(gameboy->readMemory(0xbfff) ==
            (state.ramBank == 8 ? 20 + version : 0x60 + version));
        g_gbRegs = gameboy->gbRegs;
        assert(gameboy->runOpcode(4) == 4 && g_gbRegs.pc.w == 0xc001);
        assert(g_gbRegs.bc.w == 0x1330 + version);
    } else {
        printf("v%d %s PC=%04x WRAM[0]=%02x VRAM[0]=%02x SRAM[0]=%d bank=%d last=%02x\n",
            version, restart ? "reload" : "import",
            gameboy->gbRegs.pc.w, gameboy->wram[0][0], gameboy->vram[0][0],
            banks ? gameboy->externRam[0] : -1, gameboy->currentRamBank,
            banks ? gameboy->externRam[banks * 0x2000 - 1] : 0);
        fflush(stdout);
    }
    assert(mgr_unloadRom(true) && !liveFiles); // Don't seed the next run via .sav.
}

static void syntheticStates(const std::string& dir, bool restart) {
    const struct { int version, banks; u8 selector = 8; } cases[] = {
        {1,1}, {2,1}, {3,1}, {4,1}, {5,1}, {6,1}, {7,1}, {8,1}, {3,1,0xff},
        // Header 04: v1-3 and early v4 wrote 16 banks; 67c3af8 wrote four.
        {1,16}, {2,16}, {3,16}, {4,16}, {4,4}
    };
    int i = 0;
    for (const auto& fixture : cases) {
        const std::string base = dir + "/legacy" + std::to_string(++i);
        if (!restart) {
            assert(std::filesystem::copy_file(dir + "/link.gb", base + ".gb"));
            if (fixture.banks > 1) {
                FILE* rom = fopen((base + ".gb").c_str(), "r+b");
                assert(rom && !fseek(rom, 0x149, SEEK_SET));
                assert(fputc(4, rom) == 4 && !fclose(rom));
            }
            writeLegacy(base + ".ys0", fixture.version, fixture.selector, fixture.banks);
        }
        migrate(base, restart, fixture.banks);
        if (!restart && fixture.banks == 4) {
            // Header 04 cannot override the physical one-bank MBC2/7 limit.
            for (int mapper : {0x06, 0x22}) {
                const std::string small = dir + "/small" + std::to_string(mapper);
                assert(std::filesystem::copy_file(base + ".gb", small + ".gb"));
                assert(std::filesystem::copy_file(base + ".ys0", small + ".ys0"));
                FILE* rom = fopen((small + ".gb").c_str(), "r+b");
                assert(rom && !fseek(rom, 0x147, SEEK_SET));
                assert(fputc(mapper, rom) == mapper && !fclose(rom));
                assert(mgr_loadRom((small + ".gb").c_str()));
                assert(gameboy->getNumSramBanks() == 1 && gameboy->loadState(0) != 0);
                assert(mgr_unloadRom(true) && !liveFiles);
            }
        }
    }
    if (restart) puts("PASS: synthetic v1-8 to new v8 slots, fresh-process resume");
}

int main(int argc, char** argv) {
    assert(argc >= 2 && argc <= 4);
    const std::string dir = std::string(argv[1]) + "/saves";
    const std::string path = dir + "/link.gb";
    const char* rom = path.c_str();
    biosEnabled = 0;
    mgr_init();
    const char* next = nullptr;
    // Optional: save_transition_test TEMP_DIR LEGACY.ysN MATCHING_SYNTHETIC.gb
    if (argc == 4 || (argc == 3 && !strcmp(argv[2], "external"))) {
        const std::string base = dir + "/import";
        if (argc == 4) {
            assert(std::filesystem::create_directory(dir));
            assert(std::filesystem::copy_file(argv[2], base + ".ys0"));
            assert(std::filesystem::copy_file(argv[3], base + ".gb"));
            next = "external";
        }
        migrate(base, argc == 3, 0);
        if (!next) puts("PASS: external fixture to new v8 slot, fresh-process resume");
    } else if (argc == 2) {
        assert(std::filesystem::create_directory(dir));
        saveTypes(dir);
        writeFixture(rom, 0x10000, true, true);
        FILE* file = fopen(rom, "r+b");
        assert(file && !fseek(file, 0x147, SEEK_SET));
        assert(fputc(0x10, file) == 0x10 && !fclose(file));
        syntheticStates(dir, false);
        assert(mgr_loadRom(rom) && mgr_startGb2(2));
        change(gameboy, 10);
        change(gb2, 20);
        failFlush = true;
        assert(!mgr_save(false));
        assert(!mgr_stopGb2() && gb2);
        failFlush = false;
        assert(mgr_save(false));
        // Ending a local link from P2 commits only .sa2, even with autosave off.
        change(gameboy, 11);
        change(gb2, 24);
        mgr_swapFocus();
        failFlush = true;
        assert(!mgr_stopGb2() && gb2 == mgr_primaryGb() && liveFiles == 2);
        failFlush = false;
        assert(mgr_stopGb2() && !gb2 && liveFiles == 1);
        check(gameboy, 11);
        assert(mgr_unloadRom(true) && mgr_loadRom(rom) && mgr_startGb2(2));
        check(gameboy, 10);
        check(gb2, 24);
        change(gb2, 20);
        assert(mgr_save(false));
        // Explicit "Exit without saving" must not issue a second full save.
        change(gameboy, 11);
        change(gb2, 21);
        assert(mgr_unloadRom(true));
        next = "autosave";
    } else if (!strcmp(argv[2], "autosave")) {
        syntheticStates(dir, true);
        autoSavingEnabled = true;
        transitions(rom);
        restoreSlot(rom);
        next = "verify";
    } else {
        assert(!strcmp(argv[2], "verify"));
        assert(mgr_loadRom(rom) && mgr_startGb2(2));
        check(gameboy, 35);
        check(gb2, 50);
        assert(mgr_stopGb2() && gameboy->saveState(-1));
        assert(mgr_startGb2(2));
        check(gb2, 50); // P2 must not resume P1's .yss, even after a focus swap.
        mgr_swapFocus();
        gameboy->init();
        check(gameboy, 50);
        mgr_swapFocus();
        change(gameboy, 15);
        assert(mgr_unloadRom() && mgr_loadRom(rom));
        check(gameboy, 35);
        puts("PASS: manual + autosave, slot restore, failed transitions, fresh 1P/2P SRAM and RTC");
    }
    mgr_exit();
    assert(!liveFiles);
    if (!next) return 0;
#ifdef _WIN32
    const std::string name = "\"" + std::string(argv[0]) + "\"";
    const std::string arg = "\"" + std::string(argv[1]) + "\"";
    return _spawnl(_P_WAIT, argv[0], name.c_str(), arg.c_str(), next, nullptr);
#else
    const pid_t child = fork();
    if (!child) {
        execl(argv[0], argv[0], argv[1], next, nullptr);
        _exit(127);
    }
    int status = 0;
    return child < 0 || waitpid(child, &status, 0) != child || status != 0;
#endif
}
