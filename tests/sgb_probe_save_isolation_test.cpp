// Reuse the production-linked lifecycle harness's synthetic file and platform
// stubs. No user ROM, save, RTC, or printer path is opened by this test.
#define main lifecycle_harness_main
#include "romfile_bios_lifecycle_test.cpp"
#undef main
bool borderProbeForceAllocFailure = false;

static void makeProbeRom(const std::string& path, u8 ramCode) {
    writeFixture(path.c_str(), 0x10000, true, true);
    FILE* file = fopen(path.c_str(), "r+b");
    assert(file);
    fseek(file, 0x146, SEEK_SET); fputc(0x03, file);
    fseek(file, 0x14b, SEEK_SET); fputc(0x33, file);
    fseek(file, 0x147, SEEK_SET); fputc(ramCode ? 0x10 : 0x0f, file); // MBC3 + RTC.
    fseek(file, 0x149, SEEK_SET); fputc(ramCode, file);
    fclose(file);
}

static int checkPendingWrites(const std::string& path) {
    makeProbeRom(path, 0x02);
    RomFile rom(path.c_str());
    Gameboy gb;
    gameboy = &gb;
    autoSavingEnabled = true;
    gbcModeOption = 2;
    sgbModeOption = 1;
    biosEnabled = 0;
    sgbBordersEnabled = true;
    gb.setRomFile(&rom);
    if (gb.loadSave(1) != 0) return 1;
    gb.gbClock.mbc3.s = 17;
    gb.externRam[0] = 0;
    if (gb.saveGame() != 0) return 2;
    probingForBorder = true;
    gb.init();
    if (!probingForBorder) return 3;
    gb.writeMemory(0, 0x0a);
    gb.writeMemory(0x4000, 8);
    gb.writeMemory(0xa000, 42);
    if (gb.gbClock.mbc3.s != 42) return 4;
    gb.unloadRom(); // Interrupted probe must not have written the clock to disk.
    probingForBorder = false;
    gb.setRomFile(&rom);
    if (gb.loadSave(1) != 0) return 5;
    const bool clockOk = gb.gbClock.mbc3.s == 17;
    gb.init();
    gb.writeMemory(0, 0x0a);
    gb.writeMemory(0x4000, 8);
    gb.writeMemory(0xa000, 23); // The real boot must still persist clock writes.
    gb.writeMemory(0x4000, 0);
    gb.writeSram(0, 0x34);
    gb.updateAutosave();
    gb.init(); // Reset before the first idle frame.
    gb.updateAutosave();
    gb.unloadRom();
    gb.setRomFile(&rom);
    if (gb.loadSave(1) != 0 || gb.gbClock.mbc3.s != 23) return 6;
    const bool resetOk = gb.externRam[0] == 0x34;
    gb.init();
    gb.writeSram(0, 0x56);
    gb.unloadRom(); // No VBlank between write and unload.
    gb.setRomFile(&rom);
    if (gb.loadSave(1) != 0) return 7;
    const bool unloadOk = gb.externRam[0] == 0x56;
    // An SGB client receives host RAM into its primary instance. Never let
    // stale dirty sectors commit the incoming bytes to the local save.
    gb.init();
    gb.writeSram(0, 0x78);
    gb.updateAutosave();
    gb.init();
    u8 peer[0x2000 + sizeof(ClockStruct)] = {};
    peer[0] = 0xa5;
    const bool premature = gb.importLinkSaveData(peer, sizeof(peer));
    gb.gameboySyncAutosave();
    if (!gb.importLinkSaveData(peer, sizeof(peer)) || gb.externRam[0] != 0xa5)
        return 9;
    gb.unloadRom();
    gb.setRomFile(&rom);
    if (gb.loadSave(1) != 0) return 10;
    if (premature || gb.externRam[0] != 0x78) {
        fprintf(stderr, "pending SGB import=%d local SRAM=%02x expected=78\n",
                premature, gb.externRam[0]);
        return 11;
    }
    gb.unloadRom();
    gameboy = NULL;
    autoSavingEnabled = false;
    if (!clockOk || !resetOk || !unloadOk)
        fprintf(stderr, "probe RTC=%d reset SRAM=%d unload SRAM=%d\n",
                clockOk, resetOk, unloadOk);
    return clockOk && resetOk && unloadOk && liveFiles == 0 ? 0 : 8;
}

static int checkProbe(const std::string& path, u8 ramCode,
        bool timeout, bool interrupted, bool cancelled) {
    makeProbeRom(path, ramCode);
    RomFile rom(path.c_str());
    Gameboy instance;
    gameboy = &instance;
    instance.setRomFile(&rom);
    if (instance.loadSave(-1) != 0) return 1;
    const int ramBytes = instance.getNumSramBanks() * 0x2000;
    if (ramBytes) {
        instance.externRam[0] = 0x5a;
        instance.externRam[ramBytes - 1] = 0x6b;
    }
    instance.gbClock.mbc3.s = 17;
    if (instance.saveGame() != 0) return 2;
    gbcModeOption = 2;
    sgbModeOption = 1;
    biosEnabled = 0;
    sgbBordersEnabled = true;
    probingForBorder = true;
    instance.init();
    if (!instance.sgbMode || !probingForBorder) return 3;
    if (ramBytes) {
        instance.writeSram(0, 0xa5);
        instance.externRam[ramBytes - 1] = 0xc7;
    }
    instance.gbClock.mbc3.s = 42;
    if (instance.saveGame() == 0) return 4;
    if (interrupted) {
        instance.unloadRom();
        gameboy = NULL;
        probingForBorder = false;
        return liveFiles == 0 ? 0 : 5;
    }
    if (cancelled) {
        sgbBordersEnabled = false;
        instance.updateVBlank();
    } else if (timeout) {
        for (int i = 0; i < 450; ++i)
            instance.updateVBlank();
    } else {
        probingForBorder = false; // PCT_TRN transitions before reset/init.
        instance.init();
    }
    if (instance.gbMode != CGB || instance.sgbMode || probingForBorder)
        return 6;
    if (ramBytes && (instance.externRam[0] != 0x5a ||
            instance.externRam[ramBytes - 1] != 0x6b)) {
        fprintf(stderr, "probe_to_cgb RAM mismatch code=%02x\n", ramCode);
        return 7;
    }
    if (instance.gbClock.mbc3.s != 17) return 8;
    instance.unloadRom();
    gameboy = NULL;
    return liveFiles == 0 ? 0 : 9;
}

static int checkRealSgbTransition(const std::string& path,
        int gameboyMode, int superMode, bool timeout) {
    makeProbeRom(path, 0x02);
    RomFile rom(path.c_str());
    Gameboy instance;
    gameboy = &instance;
    instance.setRomFile(&rom);
    if (instance.loadSave(1) != 0) return 1;
    instance.externRam[0] = 0x5a;
    instance.gbClock.mbc3.s = 17;
    if (instance.saveGame() != 0) return 2;
    gbcModeOption = 2;
    sgbModeOption = 1;
    biosEnabled = 0;
    sgbBordersEnabled = true;
    probingForBorder = true;
    instance.init();
    if (!probingForBorder || !instance.sgbMode) return 3;
    instance.writeSram(0, 0xa5);
    instance.gbClock.mbc3.s = 42;
    // This matches Settings -> SGB preference (or GBC Off) -> Reset while
    // the temporary border probe is still running.
    gbcModeOption = gameboyMode;
    sgbModeOption = superMode;
    instance.init();
    if (probingForBorder || !instance.sgbMode || instance.saveGame() != 0)
        return 4;
    if (instance.externRam[0] != 0x5a || instance.gbClock.mbc3.s != 17)
        return 5;
    instance.init(); // Repeated real reset must not re-arm probe isolation.
    if (instance.saveGame() != 0) return 11;
    // Exercise the existing timeout/cancel transition against the same
    // file-backed cartridge after a real SGB reset.
    gbcModeOption = 2;
    sgbModeOption = 1;
    probingForBorder = true;
    instance.init();
    if (!probingForBorder) return 12;
    instance.writeSram(0, 0xc7);
    instance.gbClock.mbc3.s = 42;
    if (timeout) {
        for (int i = 0; i < 450; ++i) instance.updateVBlank();
    } else {
        sgbBordersEnabled = false;
        instance.updateVBlank();
    }
    if (probingForBorder || instance.saveGame() != 0 ||
            instance.externRam[0] != 0x5a || instance.gbClock.mbc3.s != 17)
        return 13;
    instance.writeSram(0, 0x6b);
    instance.gbClock.mbc3.s = 25;
    if (instance.saveGame() != 0) return 6;
    instance.unloadRom();
    gameboy = NULL;
    if (liveFiles != 0) return 7;
    RomFile reloadRom(path.c_str());
    Gameboy reloaded;
    gameboy = &reloaded;
    reloaded.setRomFile(&reloadRom);
    if (reloaded.loadSave(1) != 0) return 8;
    if (reloaded.externRam[0] != 0x6b || reloaded.gbClock.mbc3.s != 25)
        return 9;
    reloaded.unloadRom();
    gameboy = NULL;
    return liveFiles == 0 ? 0 : 10;
}

int main(int argc, char** argv) {
    assert(argc == 1);
    const std::string stem = std::string(argv[0]) + ".probe";
    const int pending = checkPendingWrites(stem + "-pending.gb");
    if (pending) return 70 + pending;
    const int preferSgb = checkRealSgbTransition(stem + "-prefer-sgb.gb", 2, 2, true);
    if (preferSgb) return 40 + preferSgb;
    const int gbcOff = checkRealSgbTransition(stem + "-gbc-off.gb", 0, 1, false);
    if (gbcOff) return 50 + gbcOff;
    const u8 ramCodes[] = {0x00, 0x02, 0x04}; // 0, 8, 128 KiB.
    for (size_t i = 0; i < sizeof(ramCodes); ++i) {
        for (int exitPath = 0; exitPath < 4; ++exitPath) {
            const std::string path = stem + std::to_string(i) +
                std::to_string(exitPath) + ".gb";
            const int result = checkProbe(path, ramCodes[i],
                exitPath == 1, exitPath == 2, exitPath == 3);
            if (result) return 10 + result;
        }
    }
    const std::string failurePath = stem + "-alloc-failure.gb";
    makeProbeRom(failurePath, 0x04);
    RomFile rom(failurePath.c_str());
    Gameboy instance;
    gameboy = &instance;
    instance.setRomFile(&rom);
    if (instance.loadSave(-1) != 0) return 31;
    instance.externRam[0] = 0x5a;
    probingForBorder = true;
    borderProbeForceAllocFailure = true;
    instance.init();
    borderProbeForceAllocFailure = false;
    if (probingForBorder || instance.sgbMode || instance.gbMode != CGB ||
            instance.externRam[0] != 0x5a)
        return 32;
    instance.unloadRom();
    gameboy = NULL;
    return 0;
}
