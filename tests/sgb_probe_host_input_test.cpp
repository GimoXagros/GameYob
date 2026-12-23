#define BORDER_INPUT_TEST
#define main lifecycle_harness_main
#include "romfile_bios_lifecycle_test.cpp"
#undef main

static void checkAttrBlock() {
    // Start with a zeroed packet counter and send one complete ATTR_BLK
    // through P1. Inside, perimeter and exterior have distinct palettes.
    static Gameboy gb;
    const u8 packet[16] = {0x21, 1, 7, 0x39, 5, 5, 10, 10};
    gb.sgbHandleP1(0);
    for (u8 byte : packet) {
        for (int bit = 0; bit < 8; ++bit) {
            gb.sgbHandleP1(0x30);
            gb.sgbHandleP1(byte & (1 << bit) ? 0x10 : 0x20);
        }
    }
    for (int y = 0; y < 18; ++y) {
        for (int x = 0; x < 20; ++x) {
            const bool inRect = x >= 5 && x <= 10 && y >= 5 && y <= 10;
            const bool edge = x == 5 || x == 10 || y == 5 || y == 10;
            assert(gb.sgbMap[y * 20 + x] == (!inRect ? 3 : edge ? 2 : 1));
        }
    }
}

int main(int, char** argv) {
    checkAttrBlock();
    probingForBorder = true;
    fastForwardKey = false;
    fastForwardMode = false;
    syntheticPressedKeys = 1 << FUNC_KEY_FAST_FORWARD;
    mgr_updateVBlank();
    if (!fastForwardKey || fastForwardMode || buttonsPressed != 0xff)
        return 1;
    syntheticPressedKeys = 0;
    syntheticJustPressedKeys = 1 << FUNC_KEY_FAST_FORWARD_TOGGLE;
    mgr_updateVBlank();
    if (fastForwardKey || !fastForwardMode || buttonsPressed != 0xff)
        return 2;
    syntheticJustPressedKeys = 1 << FUNC_KEY_MENU;
    mgr_updateVBlank();
    if (syntheticMenuOpens != 1 || fastForwardKey || fastForwardMode ||
            buttonsPressed != 0xff)
        return 3;
    probingForBorder = false;
    const std::string rom = std::string(argv[0]) + ".manual.gb";
    writeFixture(rom.c_str(), 0x10000, true, true);
    mgr_init();
    assert(mgr_loadRom(rom.c_str()));
    autoSavingEnabled = false;
    syntheticJustPressedKeys = 1 << FUNC_KEY_SAVE;
    failFlush = true;
    mgr_updateVBlank();
    assert(syntheticMenuOpens == 2 && mgr_isPaused() && gameboy->isRomLoaded());
    failFlush = false;
    mgr_unpause();
    mgr_updateVBlank();
    assert(syntheticMenuOpens == 2 && !mgr_isPaused());
    mgr_exit();
    return 0;
}
