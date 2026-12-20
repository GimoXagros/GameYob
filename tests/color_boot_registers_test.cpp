// Synthetic color cartridge and boot ROM; production CPU, MMU and mode selection.
#define main lifecycle_harness_main
#include "romfile_bios_lifecycle_test.cpp"
#undef main

static bool checkBoot(Gameboy& gb, bool bios, bool color, bool agb) {
    biosEnabled = bios ? 2 : 0;
    gbcModeOption = color ? 2 : 0;
    gbaModeOption = agb;
    gb.init();
    g_gbRegs = gb.gbRegs; // runEmul entry
    if (bios) {
        if (!gb.biosOn || g_gbRegs.pc.w != 0) return false;
        gb.writeIO(0x50, 0);
        if (!gb.biosOn || gb.runOpcode(16) != 16 || g_gbRegs.pc.w != 0xfb)
            return false;
        if (gb.runOpcode(28) != 24) return false; // Remap before the next fetch.
    }
    const Registers& r = g_gbRegs;
    if (gb.biosOn || gb.memory[0] != gb.getRomFile()->romSlot0 ||
            gb.gbMode != (color ? CGB : GB) || r.pc.w != 0x100 || r.sp.w != 0xfffe ||
            r.af.w != (color ? (agb ? 0x1100 : 0x1180) : 0x01b0) ||
            r.bc.w != (color ? (agb ? 0x0100 : 0x0000) : 0x0013) ||
            r.de.w != (color ? 0xff56 : 0x00d8) || r.hl.w != (color ? 0x000d : 0x014d)) {
        fprintf(stderr, "bios=%d color=%d agb=%d PC=%04x AF=%04x BC=%04x DE=%04x HL=%04x\n",
            bios, color, agb, r.pc.w, r.af.w, r.bc.w, r.de.w, r.hl.w);
        return false;
    }
    g_gbRegs.bc.w = 0x5678;
    gb.writeIO(0x50, 1);
    return g_gbRegs.bc.w == 0x5678; // Cannot reinitialize from a cartridge write.
}

int main(int, char** argv) {
    const std::string path = std::string(argv[0]) + ".color.gb";
    writeFixture(path.c_str(), 0x8000, true, true);
    RomFile rom(path.c_str());
    // JP $00FB; SCF; LD A,$11; LDH [$50],A. Force a non-default cached F.
    const u8 entry[] = {0xc3, 0xfb, 0x00};
    const u8 handoff[] = {0x37, 0x3e, 0x11, 0xe0, 0x50};
    memcpy(rom.bios, entry, sizeof(entry));
    memcpy(rom.bios + 0xfb, handoff, sizeof(handoff));
    biosExists = true;
    mgr_init();
    gameboy->setRomFile(&rom);
    bool ok = true;
    for (bool bios : {false, true})
        for (bool color : {false, true})
            for (bool agb : {false, true})
                ok &= checkBoot(*gameboy, bios, color, agb);
    gameboy->unloadRom();
    mgr_exit();
    if (!ok) return 1;
    puts("PASS: CGB, AGB and forced GB registers at direct and BIOS entry");
    return 0;
}
