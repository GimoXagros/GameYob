#define main lifecycle_harness_main
#include "romfile_bios_lifecycle_test.cpp"
#undef main

#include <filesystem>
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
    assert(!mgr_stopGb2() && gb2 && gameboy->linkedGameboy == gb2);
    shortSramWrite = false;
    assert(mgr_stopGb2() && !gb2 && !gameboy->linkedGameboy);
    assert(mgr_startGb2(2));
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
    assert(!mgr_unloadRom());
    shortClockWrite = false;
    assert(mgr_unloadRom() && !gb2 && !liveFiles);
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

int main(int argc, char** argv) {
    assert(argc == 2 || argc == 3);
    const std::string dir = std::string(argv[1]) + "/saves";
    const std::string path = dir + "/link.gb";
    const char* rom = path.c_str();
    biosEnabled = 0;
    mgr_init();
    const char* next = nullptr;
    if (argc == 2) {
        assert(std::filesystem::create_directory(dir));
        saveTypes(dir);
        writeFixture(rom, 0x10000, true, true);
        FILE* file = fopen(rom, "r+b");
        assert(file && !fseek(file, 0x147, SEEK_SET));
        assert(fputc(0x10, file) == 0x10 && !fclose(file));
        assert(mgr_loadRom(rom) && mgr_startGb2(2));
        change(gameboy, 10);
        change(gb2, 20);
        failFlush = true;
        assert(!mgr_save(false));
        assert(!mgr_stopGb2() && gb2);
        failFlush = false;
        assert(mgr_save(false));
        // Explicit "Exit without saving" must not issue a second full save.
        change(gameboy, 11);
        change(gb2, 21);
        assert(mgr_unloadRom(true));
        next = "autosave";
    } else if (!strcmp(argv[2], "autosave")) {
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
