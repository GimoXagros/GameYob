#ifdef DS
#include "common.h"
#endif
#ifdef _3DS
#include <3ds.h>
#endif

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include "error.h"
#include "gbprinter.h"
#include "gameboy.h"
#include "state_validation.h"
#include "gbgfx.h"
#include "soundengine.h"
#include "timer.h"
#include "main.h"
#include "inputhelper.h"
#include "nifi.h"
#include "console.h"
#include "cheats.h"
#include "gbs.h"
#include "romfile.h"
#include "menu.h"
#include "io.h"
#include "gbmanager.h"
#if defined(DS) && defined(GAMEYOB_STAGE_VIDEO_ACTIVE)
#include "../ds/arm9/source/gbgfx_stage_service.h"
#endif

const int MAX_WAIT_CYCLES=1000000;

Gameboy::Gameboy() : hram(highram+0xe00), ioRam(highram+0xf00) {
    saveFile=NULL;
    autosaveClock = CLOCK_CLEAN;
    // The manager owns the pairing across resets and secondary ROM changes.
    linkedGameboy = NULL;

    romFile = NULL;
    sgbHost = NULL;

    biosOn = false;

    // private
    resettingGameboy = false;
    framesSinceAutosaveStarted=0;
    // loadSave can return before reaching its successful-file setup. Keep
    // autosave bookkeeping defined even for a first-ROM read failure.
    fatBytesPerSector = 512;
    numSaveWrites = 0;
    memset(dirtySectors, 0, sizeof(dirtySectors));

    externRam = NULL;
    saveModified = false;
    autosaveStarted = false;

    memset(&gbClock, 0, sizeof(gbClock));
    gbClock.last = getTime();
    rtcLatchState = 0;
    rtcLatched = false;
    borderProbeRam = NULL;
    borderProbeRamBytes = 0;
    borderProbeActive = false;

    cheatEngine = new CheatEngine(this);
    soundEngine = new SoundEngine(this);
}

Gameboy::~Gameboy() {
    if (!unloadRom()) {
        // Destructors cannot offer a retry. Interactive callers preflight first.
        printLog("Save failed during final cartridge destruction.\n");
        releaseCartridge();
    }

    delete cheatEngine;
    delete soundEngine;
}

bool Gameboy::beginBorderProbe() {
    if (borderProbeActive)
        return true;
#ifdef BORDER_PROBE_TEST
    extern bool borderProbeForceAllocFailure;
    if (borderProbeForceAllocFailure)
        return false;
#endif

    const int bytes = getNumSramBanks() * 0x2000;
    if (bytes < 0 || bytes > MAX_SRAM_SIZE || (bytes && !externRam))
        return false;
    u8* copy = bytes ? (u8*)malloc(bytes) : NULL;
    if (bytes && !copy)
        return false;
    if (bytes)
        memcpy(copy, externRam, bytes);

    borderProbeRam = copy;
    borderProbeRamBytes = bytes;
    borderProbeClock = gbClock;
    borderProbeRtcLatchState = rtcLatchState;
    borderProbeRtcLatched = rtcLatched;
    borderProbeSaveModified = saveModified;
    borderProbeAutosaveStarted = autosaveStarted;
    borderProbeAutosaveFrames = framesSinceAutosaveStarted;
    borderProbeSaveWrites = numSaveWrites;
    memcpy(borderProbeDirtySectors, dirtySectors, sizeof(dirtySectors));
    borderProbeActive = true;
    return true;
}

void Gameboy::endBorderProbe() {
    if (!borderProbeActive)
        return;
    if (borderProbeRamBytes && externRam)
        memcpy(externRam, borderProbeRam, borderProbeRamBytes);
    gbClock = borderProbeClock;
    rtcLatchState = borderProbeRtcLatchState;
    rtcLatched = borderProbeRtcLatched;
    saveModified = borderProbeSaveModified;
    autosaveStarted = borderProbeAutosaveStarted;
    framesSinceAutosaveStarted = borderProbeAutosaveFrames;
    numSaveWrites = borderProbeSaveWrites;
    memcpy(dirtySectors, borderProbeDirtySectors, sizeof(dirtySectors));
    free(borderProbeRam);
    borderProbeRam = NULL;
    borderProbeRamBytes = 0;
    borderProbeActive = false;
}

void Gameboy::init()
{
    enableSleepMode();

    // PCT_TRN, timeout and cancellation all converge here before the real
    // boot. Restore the loaded save, never the probe's transient writes.
    if (borderProbeActive && (!probingForBorder || !sgbBordersEnabled)) {
        probingForBorder = false;
        endBorderProbe();
    }

    if (gbsMode) {
        resultantGBMode = 1; // GBC
        probingForBorder = false;
    }
    else {
        switch(gbcModeOption) {
            case 0: // GB
                initGBMode();
                break;
            case 1: // GBC if needed
                if (romFile->getCgbFlag() == 0xC0)
                    initGBCMode();
                else
                    initGBMode();
                break;
            case 2: // GBC
                if (romFile->getCgbFlag() == 0x80 || romFile->getCgbFlag() == 0xC0)
                    initGBCMode();
                else
                    initGBMode();
                break;
        }

        bool sgbEnhanced = romFile->getOldLicensee() == 0x33 && romFile->getSgbFlag() == 0x03;
        if (sgbEnhanced && resultantGBMode != 2 && probingForBorder) {
            resultantGBMode = 2;
            if (!beginBorderProbe()) {
                // No spare memory is safer than probing against a real save.
                probingForBorder = false;
                sgbBorderLoaded = false;
                if ((gbcModeOption == 1 &&
                         romFile->getCgbFlag() == 0xC0) ||
                        (gbcModeOption == 2 &&
                         (romFile->getCgbFlag() == 0x80 ||
                          romFile->getCgbFlag() == 0xC0)))
                    initGBCMode();
                else
                    initGBMode();
                printLog("SGB border probe skipped: save isolation unavailable.\n");
            }
        }
        else {
            probingForBorder = false;
        }
    } // !gbsMode

    // Mode selection can itself turn a temporary SGB-border probe into a
    // real SGB boot (for example, Prefer SGB or GBC Off followed by Reset).
    // Restore the loaded save before initializing that real execution, not
    // only when the probe flag was already clear on entry.
    if (borderProbeActive && !probingForBorder)
        endBorderProbe();

    // A real boot ROM normally establishes register values itself. Start its
    // emulated entry from deterministic zeroes; these are not post-BIOS values.
    memset(&gbRegs, 0, sizeof(gbRegs));
    gbRegs.sp.w = 0xFFFE;
    ime = 0;
    halt = 0;

    memset(controllers, 0xff, sizeof(controllers));
    doubleSpeed = 0;

    sgbMode = false;

    // Decide the boot entry before selecting PC. initMMU maps memory using
    // this same decision; otherwise a previous ROM's biosOn selects the PC.
    biosOn = biosExists && !probingForBorder && !gbsMode &&
        (biosEnabled == 2 || (biosEnabled == 1 && resultantGBMode == 0));

    if (biosOn)
    {
        gbRegs.pc.w = 0;
        gbMode = CGB;
    }
    else
    {
        gbRegs.pc.w = 0x100;
        initGameboyMode();
    }

    emuRet = 0;

    scanlineCounter = 456*(doubleSpeed?2:1);
    phaseCounter = 456*153;
    dividerCounter = 256;
    timerCounter = 0;
    serialCounter = 0;

    timerPeriod = timerPeriods[0];

    cyclesToEvent = 0;
    cyclesSinceVBlank = 0;
    extraCycles = 0;
    soundCycles = 0;
    cyclesToExecute = 0;
    cycleToSerialTransfer = -1;
    cycleCount = 0;

    interruptTriggered = 0;
    gameboyFrameCounter = 0;

    resettingGameboy = false;

    initSND();
    initMMU();

    sgbPacketLength=0;
    sgbPacketsTransferred = 0;
    sgbPacketBit = -1;
    sgbCommand = 0;
    sgbNumControllers=1;
    sgbSelectedController=0;
    sgbButtonsChecked = 0;
    sgbAttractionDisabled = 0;
    sgbTestSpeed = 0;
    sgbIconDisable = 0;
    sgbDataAddress = 0;
    sgbDataLength = 0;
    sgbHostProgramCounter = 0;
    sgbHostNmiHandler = 0;
    sgbObjMode = 0;
    sgbPalettePriority = 0;

    memset(sgbPacket, 0, sizeof(sgbPacket));
    memset(sgbMap, 0, sizeof(sgbMap));
    memset(sgbSoundState, 0, sizeof(sgbSoundState));
    memset(sgbData, 0, sizeof(sgbData));
    memset(sgbObjPalettes, 0, sizeof(sgbObjPalettes));
    memset(&sgbCmdData, 0, sizeof(sgbCmdData));

    if (sgbMode) {
        if (!sgbHost)
            sgbHost = new SgbHost();
        else
            sgbHost->reset();
    }
    else if (sgbHost) {
        delete sgbHost;
        sgbHost = NULL;
    }

    initGFXPalette();

    initGbPrinter();

    if (this == mgr_primaryGb() && !gbsMode && !probingForBorder &&
            !nifiIsLinked() && checkStateExists(-1)) {
        loadState(-1);
    }

    if (gbsMode)
        gbsInit();

    if (isMainGameboy())
        refreshGFX();
}

void Gameboy::initGBMode() {
    if (sgbModeOption != 0 && romFile->getOldLicensee() == 0x33 && romFile->getSgbFlag() == 0x03)
        resultantGBMode = 2;
    else {
        resultantGBMode = 0;
    }
}
void Gameboy::initGBCMode() {
    if (sgbModeOption == 2 && romFile->getOldLicensee() == 0x33 && romFile->getSgbFlag() == 0x03)
        resultantGBMode = 2;
    else {
        resultantGBMode = 1;
    }
}

void Gameboy::initSND() {

    // Sound stuff
    for (int i=0x27; i<=0x2f; i++)
        ioRam[i] = 0xff;

    ioRam[0x26] = 0xf0;

    ioRam[0x10] = 0x80;
    ioRam[0x11] = 0xBF;
    ioRam[0x12] = 0xF3;
    ioRam[0x14] = 0xBF;
    ioRam[0x16] = 0x3F;
    ioRam[0x17] = 0x00;
    ioRam[0x19] = 0xbf;
    ioRam[0x1a] = 0x7f;
    ioRam[0x1b] = 0xff;
    ioRam[0x1c] = 0x9f;
    ioRam[0x1e] = 0xbf;
    ioRam[0x20] = 0xff;
    ioRam[0x21] = 0x00;
    ioRam[0x22] = 0x00;
    ioRam[0x23] = 0xbf;
    ioRam[0x24] = 0x77;
    ioRam[0x25] = 0xf3;

    // Initial values for the waveform are different depending on the model.
    // These values are the defaults for the GBC.
    for (int i=0; i<0x10; i+=2)
        ioRam[0x30+i] = 0;
    for (int i=1; i<0x10; i+=2)
        ioRam[0x30+i] = 0xff;

    soundEngine->cyclesToSoundEvent = 0;

    soundEngine->init();
}

// Called either from startup, or when the BIOS writes to FF50.
void Gameboy::initGameboyMode() {
    gbRegs.af.b.l = 0xB0;
    gbRegs.bc.w = 0x0013;
    gbRegs.de.w = 0x00D8;
    gbRegs.hl.w = 0x014D;
    switch(resultantGBMode) {
        case 0: // GB
            gbRegs.af.b.h = 0x01;
            gbMode = GB;
            if (romFile->getCgbFlag() == 0x80 || romFile->getCgbFlag() == 0xC0)
                // Init the palette in case the bios overwrote it, since it 
                // assumed it was starting in GBC mode.
                initGFXPalette();
            break;
        case 1: // GBC
            // Pan Docs, CPU registers at cartridge entry: AGB increments B,
            // clearing Z; neither color boot uses the DMG C, DE or HL.
            gbRegs.af.w = gbaModeOption ? 0x1100 : 0x1180;
            gbRegs.bc.w = gbaModeOption ? 0x0100 : 0x0000;
            gbRegs.de.w = 0xFF56;
            gbRegs.hl.w = 0x000D;
            gbMode = CGB;
            break;
        case 2: // SGB
            sgbMode = true;
            gbRegs.af.b.h = 0x01;
            gbMode = GB;
            break;
    }

    if (sgbMode && !sgbHost)
        sgbHost = new SgbHost();
    else if (!sgbMode && sgbHost) {
        delete sgbHost;
        sgbHost = NULL;
    }

    memcpy(&g_gbRegs, &gbRegs, sizeof(Registers));
}


void Gameboy::checkInput() {
    if (!(ioRam[0x00] & 0x10)) {
        if ((controllers[0] & 0xf0) != 0xf0)
            requestInterrupt(INT_JOYPAD);
    }
    else if (!(ioRam[0x00] & 0x20)) {
        if ((controllers[0] & 0x0f) != 0x0f)
            requestInterrupt(INT_JOYPAD);
    }
}

// This is called 60 times per gameboy second, even if the lcd is off.
void Gameboy::updateVBlank() {
    cyclesSinceVBlank = 0;

    gameboy->getSoundEngine()->soundUpdateVBlank();
    if (sgbMode && sgbHost)
        sgbHost->runFrame();

    if (!gbsMode) {
        if (resettingGameboy) {
            init();
            resettingGameboy = false;
        }

        if (probingForBorder) {
            if (!sgbBordersEnabled) {
                probingForBorder = false;
                sgbBorderLoaded = false;
                init();
                return;
            }
            gameboyFrameCounter++;
            if (gameboyFrameCounter >= 450) {
                // Give up on finding a sgb border.
                probingForBorder = false;
                sgbBorderLoaded = false;
                init();
            }
            return;
        }

        updateAutosave();

        if (cheatEngine->areCheatsEnabled())
            cheatEngine->applyGSCheats();

        updateGbPrinter();
    }

    gameboyFrameCounter++;
}

// This function can be called from weird contexts, so just set a flag to deal 
// with it later.
void Gameboy::resetGameboy() {
    resettingGameboy = true;
}

int Gameboy::runEmul()
{
    emuRet = 0;
    memcpy(&g_gbRegs, &gbRegs, sizeof(Registers));

    cyclesToEvent = 0;

    for (;;)
    {
        cyclesToEvent -= extraCycles;
        int cycles;
        if (halt)
            cycles = cyclesToEvent;
        else
            cycles = runOpcode(cyclesToEvent);

        bool opTriggeredInterrupt = cyclesToExecute == -1;

        cycles += extraCycles;

        cyclesToEvent = MAX_WAIT_CYCLES;
        extraCycles=0;

        cyclesSinceVBlank += cycles;
        cycleCount += cycles>>doubleSpeed;

        // For external clock
        if (cycleToSerialTransfer != -1) {
            if (cycleCount < cycleToSerialTransfer)
                setEventCycles(cycleToSerialTransfer - cycleCount);
            else {
                cycleToSerialTransfer = -1;

                if ((ioRam[0x02] & 0x81) == 0x80) {
                    u8 tmp = ioRam[0x01];
                    ioRam[0x01] = linkedGameboy->ioRam[0x01];
                    linkedGameboy->ioRam[0x01] = tmp;
                    emuRet |= RET_LINK;
                    // Execution will be passed back to the other gameboy (the 
                    // internal clock gameboy).
                }
                else
                    linkedGameboy->ioRam[0x01] = 0xff;
                if (ioRam[0x02] & 0x80) {
                    requestInterrupt(INT_SERIAL);
                    ioRam[0x02] &= ~0x80;
                }

                linkedGameboy->ioRam[0x02] &= ~0x80;
            }
        }
        // For internal clock
        if (serialCounter > 0) {
            serialCounter -= cycles;
            if (serialCounter <= 0) {
                serialCounter = 0;
                if (linkedGameboy != NULL) {
                    if (linkedGameboy->cycleCount >= cycleCount) {
                        ioRam[0x01] = 0xff;
                        ioRam[0x02] &= ~0x80;
                    }
                    else {
                        linkedGameboy->cycleToSerialTransfer = cycleCount;
                        emuRet |= RET_LINK;
                    }

#ifdef LINK_DEBUG
                    if (isMainGameboy())
                        printLog("Main: sent packet\n");
                    else
                        printLog("Other: sent packet\n");
#endif
                    // Execution will stop here, and this gameboy's SB will be 
                    // updated when the other gameboy runs to the appropriate 
                    // cycle.
                }
                else if (printerEnabled) {
                    ioRam[0x01] = sendGbPrinterByte(ioRam[0x01]);
                }
                else
                    ioRam[0x01] = 0xff;
                // Only the standalone printer/disconnected transfer is
                // complete here. Linked peers clear SC at their handshake.
                if (linkedGameboy == NULL)
                    ioRam[0x02] &= ~0x80;
                requestInterrupt(INT_SERIAL);
            }
            else
                setEventCycles(serialCounter);
        }
        if (mgr_areBothUsingExternalClock()) {
            if (linkedGameboy->cycleCount+SERIAL_CYCLES <= cycleCount)
                emuRet |= RET_LINK;
            else
                setEventCycles(linkedGameboy->cycleCount+SERIAL_CYCLES - cycleCount);
        }
        // External clock gameboy shouldn't get ahead of the internal clock
        else if (mgr_isExternalClockGb(this)) {
            if (linkedGameboy->cycleCount <= cycleCount)
                emuRet |= RET_LINK;
            else
                setEventCycles(linkedGameboy->cycleCount - cycleCount);
        }

        updateTimers(cycles);

        soundCycles += cycles>>doubleSpeed;
        if (soundCycles >= soundEngine->cyclesToSoundEvent) {
            soundEngine->cyclesToSoundEvent = 10000;
            soundEngine->updateSound(soundCycles);
            soundCycles = 0;
        }
        setEventCycles(soundEngine->cyclesToSoundEvent);

        emuRet |= updateLCD(cycles);
#if defined(DS) && defined(GAMEYOB_STAGE_VIDEO_ACTIVE)
        // Foreground event cadence also reaches the host-safe window during FF.
        servicePendingVideoFrameCommit();
#endif

        //interruptTriggered = ioRam[0x0F] & ioRam[0xFF];
        if (interruptTriggered) {
            /* Hack to fix Robocop 2 and LEGO Racers, possibly others. 
             * Interrupts can occur in the middle of an opcode. The result of 
             * this is that said opcode can read the resulting state - most 
             * importantly, it can read LY=144 before the vblank interrupt takes 
             * over. This is a decent approximation of that effect.
             * This has been known to break Megaman V boss intros, that's fixed 
             * by the "opTriggeredInterrupt" stuff.
             */
            if (!halt && !opTriggeredInterrupt)
                extraCycles += runOpcode(4);

            if (interruptTriggered)
                extraCycles += handleInterrupts(interruptTriggered);
            interruptTriggered = ioRam[0x0F] & ioRam[0xFF];
        }

        if (emuRet) {
            memcpy(&gbRegs, &g_gbRegs, sizeof(Registers));
            return emuRet;
        }
    }
}

void Gameboy::initGFXPalette() {
    memset(bgPaletteData, 0xff, sizeof(bgPaletteData));
    memset(sprPaletteData, 0xff, sizeof(sprPaletteData));
    if (gbMode == GB) {
        sprPaletteData[0] = 0xff;
        sprPaletteData[1] = 0xff;
        sprPaletteData[2] = 0x15|((0x15&7)<<5);
        sprPaletteData[3] = (0x15>>3)|(0x15<<2);
        sprPaletteData[4] = 0xa|((0xa&7)<<5);
        sprPaletteData[5] = (0xa>>3)|(0xa<<2);
        sprPaletteData[6] = 0;
        sprPaletteData[7] = 0;
        sprPaletteData[8] = 0xff;
        sprPaletteData[9] = 0xff;
        sprPaletteData[10] = 0x15|((0x15&7)<<5);
        sprPaletteData[11] = (0x15>>3)|(0x15<<2);
        sprPaletteData[12] = 0xa|((0xa&7)<<5);
        sprPaletteData[13] = (0xa>>3)|(0xa<<2);
        sprPaletteData[14] = 0;
        sprPaletteData[15] = 0;
        bgPaletteData[0] = 0xff;
        bgPaletteData[1] = 0xff;
        bgPaletteData[2] = 0x15|((0x15&7)<<5);
        bgPaletteData[3] = (0x15>>3)|(0x15<<2);
        bgPaletteData[4] = 0xa|((0xa&7)<<5);
        bgPaletteData[5] = (0xa>>3)|(0xa<<2);
        bgPaletteData[6] = 0;
        bgPaletteData[7] = 0;
    }
}

bool Gameboy::isMainGameboy() {
    return this == gameboy;
}

void Gameboy::checkLYC() {
    if (ioRam[0x44] == ioRam[0x45])
    {
        ioRam[0x41] |= 4;
        if (ioRam[0x41]&0x40)
            requestInterrupt(INT_LCD);
    }
    else
        ioRam[0x41] &= ~4;
}

inline int Gameboy::updateLCD(int cycles)
{
    if (!(ioRam[0x40] & 0x80))		// If LCD is off
    {
        scanlineCounter = 456*(doubleSpeed?2:1);
        ioRam[0x44] = 0;
        ioRam[0x41] &= 0xF8;
        // Normally timing is synchronized with gameboy's vblank. If the screen 
        // is off, this code kicks in. The "phaseCounter" is a counter until the 
        // ds should check for input and whatnot.
        phaseCounter -= cycles;
        if (phaseCounter <= 0) {
            phaseCounter += CYCLES_PER_FRAME<<doubleSpeed;
            // Though not technically vblank, this is a good time to check for 
            // input and whatnot.
            updateVBlank();
            return RET_VBLANK;
        }
        return 0;
    }

    scanlineCounter -= cycles;

    if (scanlineCounter > 0) {
        setEventCycles(scanlineCounter);
        return 0;
    }

    switch(ioRam[0x41]&3)
    {
        case 2:
            {
                ioRam[0x41]++; // Set mode 3
                scanlineCounter += 172<<doubleSpeed;
                if (isMainGameboy())
                    drawScanline(ioRam[0x44]);
            }
            break;
        case 3:
            {
                ioRam[0x41] &= ~3; // Set mode 0

                if (ioRam[0x41]&0x8)
                    requestInterrupt(INT_LCD);

                scanlineCounter += 204<<doubleSpeed;

                if (isMainGameboy())
                    drawScanline_P2(ioRam[0x44]);
                if (updateHBlankDMA()) {
                    extraCycles += 8<<doubleSpeed;
                }
            }
            break;
        case 0:
            {
                // fall through to next case
            }
        case 1:
            if (ioRam[0x44] == 0 && (ioRam[0x41]&3) == 1) { // End of vblank
                ioRam[0x41]++; // Set mode 2
                scanlineCounter += 80<<doubleSpeed;
            }
            else {
                ioRam[0x44]++;

                if (ioRam[0x44] < 144 || ioRam[0x44] >= 153) { // Not in vblank
                    if (ioRam[0x41]&0x20)
                    {
                        requestInterrupt(INT_LCD);
                    }

                    if (ioRam[0x44] >= 153)
                    {
                        // Don't change the mode. Scanline 0 is twice as 
                        // long as normal - half of it identifies as being 
                        // in the vblank period.
                        ioRam[0x44] = 0;
                        scanlineCounter += 456<<doubleSpeed;
                    }
                    else { // End of hblank
                        ioRam[0x41] &= ~3;
                        ioRam[0x41] |= 2; // Set mode 2
                        if (ioRam[0x41]&0x20)
                            requestInterrupt(INT_LCD);
                        scanlineCounter += 80<<doubleSpeed;
                    }
                }

                checkLYC();

                if (ioRam[0x44] >= 144) { // In vblank
                    scanlineCounter += 456<<doubleSpeed;

                    if (ioRam[0x44] == 144) // Beginning of vblank
                    {
                        ioRam[0x41] &= ~3;
                        ioRam[0x41] |= 1;   // Set mode 1

                        requestInterrupt(INT_VBLANK);
                        if (ioRam[0x41]&0x10)
                            requestInterrupt(INT_LCD);

                        updateVBlank();
                        setEventCycles(scanlineCounter);
                        return RET_VBLANK;
                    }
                }
            }

            break;
    }

    setEventCycles(scanlineCounter);
    return 0;
}

inline void Gameboy::updateTimers(int cycles)
{
    if (ioRam[0x07] & 0x4) // Timers enabled
    {
        timerCounter -= cycles;
        while (timerCounter <= 0)
        {
            int clocksAdded = (-timerCounter)/timerPeriod+1;
            timerCounter += timerPeriod*clocksAdded;
            int sum = ioRam[0x05]+clocksAdded;
            if (sum > 0xff) {
                requestInterrupt(INT_TIMER);
                ioRam[0x05] = ioRam[0x06];
            }
            else
                ioRam[0x05] = (u8)sum;
        }
        // Set cycles until the timer will trigger an interrupt.
        // Reads from [0xff05] may be inaccurate.
        // However Castlevania and Alone in the Dark are extremely slow 
        // if this is updated each time [0xff05] is changed.
        setEventCycles(timerCounter+timerPeriod*(255-ioRam[0x05]));
    }
    dividerCounter -= cycles;
    if (dividerCounter <= 0) {
        int divsAdded = -dividerCounter/256+1;
        dividerCounter += divsAdded*256;
        ioRam[0x04] += divsAdded;
    }
    //setEventCycles(dividerCounter);
}


void Gameboy::requestInterrupt(int id)
{
    ioRam[0x0F] |= id;
    interruptTriggered = (ioRam[0x0F] & ioRam[0xFF]);
    if (interruptTriggered)
        cyclesToExecute = -1;
}

void Gameboy::setDoubleSpeed(int val) {
    if (val == 0) {
        if (doubleSpeed)
            scanlineCounter >>= 1;
        doubleSpeed = 0;
        ioRam[0x4D] &= ~0x80;
    }
    else {
        if (!doubleSpeed)
            scanlineCounter <<= 1;
        doubleSpeed = 1;
        ioRam[0x4D] |= 0x80;
    }
}

void Gameboy::setRomFile(RomFile* r) {
    romFile = r;
    cheatEngine->setRomFile(r);

    /*
    if (isMainGameboy()) {
        // Load cheats
        if (gbsMode)
            cheatEngine->loadCheats("");
        else {
            char nameBuf[256];
            sprintf(nameBuf, "%s.cht", romFile->getBasename());
            cheatEngine->loadCheats(nameBuf);
        }
    }
    */
}

bool Gameboy::unloadRom() {
    endBorderProbe();
    if (!gameboySyncAutosave())
        return false;
    releaseCartridge();
    return true;
}

void Gameboy::releaseCartridge() {
    cheatEngine->unloadCheats();
    if (saveFile != NULL)
        file_close(saveFile);
    saveFile = NULL;
    if (externRam != NULL)
        free(externRam);
    externRam = NULL;
    saveModified = false;
    autosaveStarted = false;
    framesSinceAutosaveStarted = 0;
    numSaveWrites = 0;
    memset(dirtySectors, 0, sizeof(dirtySectors));
    romFile = NULL;
    delete sgbHost;
    sgbHost = NULL;
    cheatEngine->setRomFile(NULL);
}

const char *mbcNames[] = {"ROM","MBC1","MBC2","MBC3","MMM01","MBC5","MBC7","HUC1","HUC3","POCKET_CAM","UNKNOWN"};

void Gameboy::printRomInfo() {
    clearConsole();
    printf("ROM Title: \"%s\"\n", romFile->getRomTitle());
    printf("Cartridge type: %.2x (%s)\n", romFile->getMapper(), mbcNames[romFile->getMBC()]);
    printf("ROM Size: %.2x (%d banks)\n", romFile->getRomSizeCode(), romFile->getNumRomBanks());
    printf("RAM Size: %.2x (%d banks)\n", romFile->getRamSize(), getNumSramBanks());
    printf("CGB flag: %02X  Active: %s\n", romFile->getCgbFlag(),
           sgbMode ? "SGB" : gbMode == CGB ? "GBC" : "GB");
    printf("Detect GBA setting: %s\n", gbaModeOption ? "On" : "Off");
    printf("BIOS found: %s  PC: %04X\n", biosExists ? "Yes" : "No", gbRegs.pc.w);
}

bool Gameboy::isRomLoaded() {
    return romFile != NULL;
}

#ifdef C_IO_FUNCTIONS
static bool unusedSavePath(const char* path) {
    struct stat info;
    return stat(path, &info) != 0 && errno == ENOENT;
}
#endif

int Gameboy::loadSave(int saveId)
{
    if (borderProbeActive)
        return 1;
    autosaveClock = CLOCK_CLEAN;
    if (saveFile != NULL) {
        file_close(saveFile);
        saveFile = NULL;
    }

    if (externRam != NULL)
        free(externRam);
    externRam = NULL;

    const int ramSize = getNumSramBanks()*0x2000;
    const bool hasClock = getLinkSaveDataSize() > (size_t)ramSize;
    if (ramSize == 0 && !hasClock)
        return 0;

    if (ramSize > 0) {
        externRam = (u8*)malloc(ramSize);
        if (!externRam)
            return 1;
        memset(externRam, 0, ramSize);
    }

    memset(&gbClock, 0, sizeof(gbClock));
    gbClock.last = getTime();

    if (gbsMode || saveId == -1) {
        saveFile = NULL;
        return 0;
    }

    char suffix[16] = ".sav";
    if (saveId != 1)
        snprintf(suffix, sizeof(suffix), ".sa%d", saveId);
    char legacySavename[MAX_FILENAME_LEN];
    const int legacyLength = snprintf(legacySavename, sizeof(legacySavename),
        "%s%s", romFile->getBasename(), suffix);
    const int length = snprintf(savename, sizeof(savename),
        "%s%s", romFile->getStorageBasename(), suffix);
    if (legacyLength < 0 || legacyLength >= (int)sizeof(legacySavename) ||
            length < 0 || length >= (int)sizeof(savename))
        return 1;

    // Prefer an existing traditional same-name save. New files use the
    // writable FAT-safe basename captured while opening the ROM.
    saveFile = file_open(legacySavename, "r+b");
    if (!saveFile && strcmp(legacySavename, savename) != 0) {
#ifdef C_IO_FUNCTIONS
        if (!unusedSavePath(legacySavename))
            return 1;
#endif
        saveFile = file_open(savename, "r+b");
    }

    int neededFileSize = ramSize;
    if (hasClock)
        neededFileSize += sizeof(ClockStruct);

    if (!saveFile) {
#ifdef C_IO_FUNCTIONS
        // Picolibc ignores fopen's 'x' flag. Never truncate on creation.
        if (!unusedSavePath(savename))
            return 1;
        FileHandle* created = file_open(savename, "ab");
        if (!created)
            return 1;
        if (file_getSize(created) != 0) {
            file_close(created);
            return 1;
        }
        // An erased 93LC56 EEPROM reads as all ones, not zero-filled SRAM.
        if (romFile->getMBC() == MBC7 && ramSize >= 256)
            memset(externRam, 0xff, 256);
        if (ramSize)
            file_write(externRam, 1, ramSize, created);
        if (hasClock)
            file_write(&gbClock, 1, sizeof(gbClock), created);
        if (!file_close(created))
            return 1;
        saveFile = file_open(savename, "r+b");
        if (!saveFile || file_getSize(saveFile) != neededFileSize) {
            file_close(saveFile);
            saveFile = NULL;
            return 1;
        }
#else
        // The 3DS backend creates missing files during the original open.
        return 1;
#endif
    }

    const int fileSize = file_getSize(saveFile);
    const bool storedClockAvailable = hasClock &&
        fileSize >= ramSize + (int)sizeof(ClockStruct);

    file_seek(saveFile, 0, SEEK_SET);
    if (fileSize < 0 || file_tell(saveFile) != 0) {
        file_close(saveFile);
        saveFile = NULL;
        return 1;
    }
    const int storedRam = fileSize < ramSize ? fileSize : ramSize;
    if (storedRam > 0)
        file_read(externRam, 1, storedRam, saveFile);
    if (file_tell(saveFile) != storedRam) {
        file_close(saveFile);
        saveFile = NULL;
        return 1;
    }

    if (storedClockAvailable) {
        file_read(&gbClock, 1, sizeof(gbClock), saveFile);
        if (file_tell(saveFile) != ramSize + (int)sizeof(gbClock)) {
            file_close(saveFile);
            saveFile = NULL;
            return 1;
        }
        const time_t now = getTime();
        if (gbClock.last <= 0 || gbClock.last > now)
            gbClock.last = now;
    }

    // Retry partial MBC7 creation without replacing the existing EEPROM prefix.
    if (romFile->getMBC() == MBC7 && ramSize >= 256 && storedRam < 256) {
        memset(externRam + storedRam, 0xff, 256 - storedRam);
        file_seek(saveFile, storedRam, SEEK_SET);
        file_write(externRam + storedRam, 1, 256 - storedRam, saveFile);
#ifdef C_IO_FUNCTIONS
        if (!file_flush(saveFile)) {
            file_close(saveFile);
            saveFile = NULL;
            return 1;
        }
#endif
    }
    // Extend legacy files only after their existing SRAM has been read safely.
    if (fileSize < neededFileSize) {
        file_setSize(saveFile, neededFileSize);
        if (file_getSize(saveFile) < neededFileSize) {
            file_close(saveFile);
            saveFile = NULL;
            return 1;
        }
    }

    // Autosave tracks logical 512-byte chunks. It intentionally doesn't cache
    // physical FAT sectors: BlocksDS may move clusters while a file is open.
    fatBytesPerSector = 512;
    file_seek(saveFile, 0, SEEK_SET);
    if (file_tell(saveFile) != 0) {
        file_close(saveFile);
        saveFile = NULL;
        return 1;
    }

    return 0;
}

int Gameboy::saveGame()
{
    if (borderProbeActive)
        return 1;
    if (saveFile == NULL)
        return 0;

    if (romFile->getMBC() == MBC3 || romFile->getMBC() == HUC3)
        updateClockFromHost();

    file_seek(saveFile, 0, SEEK_SET);

    const int ramSize = getNumSramBanks()*0x2000;
    if (ramSize > 0)
        file_write(externRam, 1, ramSize, saveFile);

    switch (romFile->getMBC()) {
        case MBC3:
        case HUC3:
            file_write(&gbClock, 1, sizeof(gbClock), saveFile);
            break;
    }

    if (flushSave())
        return 0;
    // A restored state can replace all SRAM without setting any dirty bits.
    if (autoSavingEnabled) {
        memset(dirtySectors, 1, sizeof(dirtySectors));
        saveModified = true;
        if (romFile->getMBC() == MBC3 || romFile->getMBC() == HUC3)
            autosaveClock = CLOCK_RETRY;
    }
    return 1;
}

bool Gameboy::flushSave() {
#ifdef C_IO_FUNCTIONS
    if (!file_flush(saveFile)) {
        if (autosaveClock == CLOCK_WRITTEN)
            autosaveClock = CLOCK_RETRY;
        return false;
    }
#else
    file_flush(saveFile);
#endif
    autosaveClock = CLOCK_CLEAN;
    memset(dirtySectors, 0, sizeof(dirtySectors));
    saveModified = false;
    framesSinceAutosaveStarted = 0;
    autosaveStarted = false;
    return true;
}

size_t Gameboy::getLinkSaveDataSize()
{
    size_t size = getNumSramBanks()*0x2000;
    if (!size && romFile->getMapper() == 0x11)
        return 0; // Plain MBC3 has neither a timer nor RAM.
    if (romFile->getMBC() == MBC3 || romFile->getMBC() == HUC3)
        size += sizeof(ClockStruct);
    return size;
}

bool Gameboy::exportLinkSaveData(u8* output, size_t outputSize)
{
    if (borderProbeActive)
        return false;
    if (!output || outputSize != getLinkSaveDataSize())
        return false;

    const size_t ramSize = getNumSramBanks()*0x2000;
    if (ramSize)
        memcpy(output, externRam, ramSize);
    if (outputSize > ramSize) {
        updateClockFromHost();
        memcpy(output + ramSize, &gbClock, sizeof(gbClock));
    }
    return true;
}

bool Gameboy::importLinkSaveData(const u8* input, size_t inputSize)
{
    // Packet callbacks cannot flush local data. Reject an early transfer
    // rather than overwriting the RAM behind a pending local autosave.
    if (borderProbeActive || (saveFile && (saveModified || autosaveStarted)))
        return false;
    if (!input || inputSize != getLinkSaveDataSize())
        return false;

    const size_t ramSize = getNumSramBanks()*0x2000;
    if (ramSize)
        memcpy(externRam, input, ramSize);
    if (inputSize > ramSize) {
        memcpy(&gbClock, input + ramSize, sizeof(gbClock));
        const time_t now = getTime();
        if (gbClock.last <= 0 || gbClock.last > now)
            gbClock.last = now;
        rtcLatchState = 0;
        rtcLatched = false;
    }
    return true;
}

bool Gameboy::gameboySyncAutosave() {
    if (borderProbeActive)
        return true;
    // Unload and disabling autosave can happen before the next VBlank
    // promotes the first write to an active autosave.
    if ((!autosaveStarted && !saveModified) || saveFile == NULL)
        return true;

    int totalSectors = 0;

    int startSector = -1;
    int numSectors = 0;
    // Coalesce adjacent dirty logical chunks. This retains the low-write-count
    // autosave behaviour without bypassing the filesystem cache.
    for (int i=0; i<getNumSramBanks()*0x2000/fatBytesPerSector; i++) {
        if (dirtySectors[i]) {
            if (startSector == -1) {
                startSector = i;
                numSectors = 1;
            }
            else
                numSectors++;
            totalSectors++;
        }
        else if (startSector != -1) {
            writeSaveFileSectors(startSector, numSectors);
            startSector = -1;
            numSectors = 0;
        }
    }

    if (startSector != -1)
        writeSaveFileSectors(startSector, numSectors);

    // MBC3 writes its clock before the sector sync. Replay it only on error.
    if (autosaveClock == CLOCK_RETRY) {
        file_seek(saveFile, getNumSramBanks()*0x2000, SEEK_SET);
        file_write(&gbClock, 1, sizeof(gbClock), saveFile);
    }
    if (!flushSave())
        return false;
    printLog("SAVE %d sectors\n", totalSectors);
    return true;
}

void Gameboy::updateAutosave() {
    if (autosaveStarted)
        framesSinceAutosaveStarted++;

    if (framesSinceAutosaveStarted >= 120 ||     // Executes when sram is written to for 120 consecutive frames, or
        (!saveModified)) { // when a full frame has passed since sram was last written to.
        gameboySyncAutosave();
    }
    if (saveModified && autoSavingEnabled) {
        autosaveStarted = true;
        saveModified = false;
    }
}




const int STATE_VERSION = 8;

struct StateStruct {
    // version
    // bg/sprite PaletteData
    // vram
    // wram
    // hram
    // sram
    Registers regs;
    int halt, ime;
    bool doubleSpeed, biosOn;
    int gbMode;
    int romBank, ramBank, wramBank, vramBank;
    int memoryModel;
    ClockStruct clock;
    int scanlineCounter, timerCounter, phaseCounter, dividerCounter;
    // v2
    int serialCounter;
    // v3
    bool ramEnabled;
    // MBC-specific stuff
    // v4
    //  bool sgbMode;
    //  If sgbMode == true:
    //   int sgbPacketLength;
    //   int sgbPacketsTransferred;
    //   int sgbPacketBit;
    //   u8 sgbCommand;
    //   u8 gfxMask;
    //   u8[20*18] sgbMap;
};

#ifdef C_IO_FUNCTIONS
static bool installState(const char* temporary, const char* path, const char* backup) {
    struct stat info;
    if (stat(path, &info) != 0)
        return errno == ENOENT && rename(temporary, path) == 0;
    if (!S_ISREG(info.st_mode))
        return false;
#if defined(DS) || defined(_WIN32)
    // FAT and Windows don't replace an existing destination with rename().
    if (!unusedSavePath(backup) || rename(path, backup) != 0)
        return false;
    if (rename(temporary, path) != 0) {
        if (rename(backup, path) != 0)
            printLog("Previous state retained at %s\n", backup);
        return false;
    }
    if (remove(backup) != 0)
        printLog("Previous state retained at %s\n", backup);
    return true;
#else
    (void)backup;
    return rename(temporary, path) == 0;
#endif
}
#endif

bool Gameboy::saveState(int stateNum) {
    if (!isRomLoaded() || borderProbeActive || stateNum < -1 || stateNum > 9)
        return false;

    FileHandle* outFile;
    StateStruct state;
    char statename[MAX_FILENAME_LEN];

    const int length = snprintf(statename, sizeof(statename), "%s.ys%c",
        romFile->getStorageBasename(), stateNum == -1 ? 's' : '0' + stateNum);
    if (length < 4 || length >= (int)sizeof(statename)) {
        printMenuMessage("State path too long.");
        return false;
    }
#ifdef C_IO_FUNCTIONS
    // Keep 8.3 sidecars valid. Never reuse files left by an interrupted save.
    char temporary[MAX_FILENAME_LEN], backup[MAX_FILENAME_LEN];
    strcpy(temporary, statename);
    strcpy(backup, statename);
    temporary[length - 2] = 't';
    backup[length - 2] = 'b';
    if (!unusedSavePath(temporary) || !unusedSavePath(backup)) {
        printMenuMessage("Check .yt* and .yb* files.");
        return false;
    }
    outFile = file_open(temporary, "wb");
#else
    outFile = file_open(statename, "wb");
#endif

    if (outFile == 0) {
        printMenuMessage("Error opening file for writing.");
        return false;
    }

    state.regs = gbRegs;
    state.halt = halt;
    state.ime = ime;
    state.doubleSpeed = doubleSpeed;
    state.biosOn = biosOn;
    state.gbMode = gbMode;
    state.romBank = romBank;
    state.ramBank = currentRamBank;
    state.wramBank = wramBank;
    state.vramBank = vramBank;
    state.memoryModel = memoryModel;
    if (romFile->getMBC() == MBC3 || romFile->getMBC() == HUC3)
        updateClockFromHost();
    state.clock = gbClock;
    state.scanlineCounter = scanlineCounter;
    state.timerCounter = timerCounter;
    state.phaseCounter = phaseCounter;
    state.dividerCounter = dividerCounter;
    state.serialCounter = serialCounter;
    state.ramEnabled = ramEnabled;

    file_write(&STATE_VERSION, sizeof(int), 1, outFile);
    file_write((char*)bgPaletteData, 1, sizeof(bgPaletteData), outFile);
    file_write((char*)sprPaletteData, 1, sizeof(sprPaletteData), outFile);
    file_write((char*)vram, 1, sizeof(vram), outFile);
    file_write((char*)wram, 1, sizeof(wram), outFile);
    file_write((char*)hram, 1, 0x200, outFile);
    file_write((char*)externRam, 1, 0x2000*getNumSramBanks(), outFile);

    file_write((char*)&state, 1, sizeof(StateStruct), outFile);

    switch (romFile->getMBC()) {
        case MMM01:
            file_write(&mmm01.mapped, 1, sizeof(bool), outFile);
            file_write(&mmm01.ramEnabled, 1, sizeof(bool), outFile);
            file_write(&mmm01.multiplex, 1, sizeof(bool), outFile);
            file_write(&mmm01.modeLocked, 1, sizeof(bool), outFile);
            file_write(&mmm01.romBank, 1, sizeof(u8), outFile);
            file_write(&mmm01.ramBank, 1, sizeof(u8), outFile);
            file_write(&mmm01.romMask, 1, sizeof(u8), outFile);
            file_write(&mmm01.ramMask, 1, sizeof(u8), outFile);
            file_write(&mmm01.mode, 1, sizeof(u8), outFile);
            break;
        case HUC3:
            file_write(&HuC3Mode,  1, sizeof(u8), outFile);
            file_write(&HuC3Value, 1, sizeof(u8), outFile);
            file_write(&HuC3Shift, 1, sizeof(u8), outFile);
            break;
        case HUC1:
            file_write(&huc1IrMode, 1, sizeof(bool), outFile);
            file_write(&huc1IrOutput, 1, sizeof(u8), outFile);
            break;
        case MBC7: {
            u8 eepromState[10];
            mbc7Eeprom.save(eepromState, sizeof(eepromState));
            file_write(&mbc7RamEnabled2, 1, sizeof(bool), outFile);
            file_write(&mbc7LatchReady, 1, sizeof(bool), outFile);
            file_write(&mbc7LatchedX, 1, sizeof(u16), outFile);
            file_write(&mbc7LatchedY, 1, sizeof(u16), outFile);
            file_write(eepromState, 1, sizeof(eepromState), outFile);
            break;
        }
    }

    file_write(&sgbMode, 1, sizeof(bool), outFile);
    if (sgbMode) {
        file_write(&sgbPacketLength, 1, sizeof(int), outFile);
        file_write(&sgbPacketsTransferred, 1, sizeof(int), outFile);
        file_write(&sgbPacketBit, 1, sizeof(int), outFile);
        file_write(&sgbCommand, 1, sizeof(u8), outFile);
        file_write(&gfxMask, 1, sizeof(u8), outFile);
        file_write(sgbMap, 1, sizeof(sgbMap), outFile);
        file_write(sgbSoundState, 1, sizeof(sgbSoundState), outFile);
        file_write(&sgbAttractionDisabled, 1, sizeof(sgbAttractionDisabled), outFile);
        file_write(&sgbTestSpeed, 1, sizeof(sgbTestSpeed), outFile);
        file_write(&sgbIconDisable, 1, sizeof(sgbIconDisable), outFile);
        file_write(&sgbDataAddress, 1, sizeof(sgbDataAddress), outFile);
        file_write(&sgbDataLength, 1, sizeof(sgbDataLength), outFile);
        file_write(sgbData, 1, sizeof(sgbData), outFile);
        file_write(&sgbHostProgramCounter, 1, sizeof(sgbHostProgramCounter), outFile);
        file_write(&sgbHostNmiHandler, 1, sizeof(sgbHostNmiHandler), outFile);
        file_write(&sgbObjMode, 1, sizeof(sgbObjMode), outFile);
        file_write(sgbObjPalettes, 1, sizeof(sgbObjPalettes), outFile);
        file_write(&sgbPalettePriority, 1, sizeof(sgbPalettePriority), outFile);
        bool hostPresent = sgbHost != NULL;
        file_write(&hostPresent, 1, sizeof(hostPresent), outFile);
        if (hostPresent)
            sgbHost->saveState(outFile);
    }

#ifdef C_IO_FUNCTIONS
    const bool flushed = file_flush(outFile);
    if (!file_close(outFile) || !flushed || !installState(temporary, statename, backup)) {
        remove(temporary);
        printMenuMessage("Error writing file.");
        return false;
    }
#else
    file_close(outFile);
#endif
    return true;
}

int Gameboy::loadState(int stateNum) {
    if (!isRomLoaded() || borderProbeActive)
        return 1;

    FileHandle *inFile;
    StateStruct state;
    char statename[MAX_FILENAME_LEN];
    char legacyStatename[MAX_FILENAME_LEN];
    int version = 0;

    memset(&state, 0, sizeof(StateStruct));

    if (stateNum == -1) {
        snprintf(statename, sizeof(statename), "%s.yss",
                 romFile->getStorageBasename());
        snprintf(legacyStatename, sizeof(legacyStatename), "%s.yss",
                 romFile->getBasename());
    }
    else {
        snprintf(statename, sizeof(statename), "%s.ys%d",
                 romFile->getStorageBasename(), stateNum);
        snprintf(legacyStatename, sizeof(legacyStatename), "%s.ys%d",
                 romFile->getBasename(), stateNum);
    }
    inFile = file_open(statename, "rb");
    if (inFile == 0 && strcmp(statename, legacyStatename) != 0) {
        strncpy(statename, legacyStatename, sizeof(statename) - 1);
        statename[sizeof(statename) - 1] = '\0';
        inFile = file_open(statename, "rb");
    }

    if (inFile == 0) {
        printMenuMessage("State doesn't exist.");
        return 1;
    }

    const int stateFileSize = file_getSize(inFile);
    if (!statePayloadFits(stateFileSize, 0, sizeof(version))) {
        printMenuMessage("State is incompatible.");
        file_close(inFile);
        return 1;
    }
    file_read(&version, sizeof(int), 1, inFile);

    if (!stateVersionSupported(version, STATE_VERSION)) {
        printMenuMessage("State is incompatible.");
        file_close(inFile);
        return 1;
    }

    // Inspect the fixed payload before changing the running game's RAM.
    const size_t ramOffset = sizeof(version) + sizeof(bgPaletteData) +
        sizeof(sprPaletteData) + sizeof(vram) + sizeof(wram) + 0x200;
    const bool legacyRam = version <= 4 && romFile->getRamSize() == 0x04;
    // Only late v4 (67c3af8) wrote four banks instead of sixteen. Its entire
    // tail fits in one bank. Check the exact length including SGB below.
    const bool shortV4 = version == 4 && legacyRam && getNumSramBanks() == 16 &&
        (size_t)stateFileSize < ramOffset + 5 * 0x2000;
    const size_t stateRamBytes = 0x2000u * (shortV4 ? 4 : getNumSramBanks());
    const size_t stateOffset = ramOffset + stateRamBytes;
    // Old versions stored shorter StateStruct tails. Select their exact size
    // so the following mapper/SGB data remains aligned.
    const size_t statePrefixBytes = offsetof(StateStruct, memoryModel);
    if (!statePayloadFits(stateFileSize, stateOffset, statePrefixBytes)) {
        printMenuMessage("State is incompatible.");
        file_close(inFile);
        return 1;
    }
    file_seek(inFile, (int)stateOffset, SEEK_SET);
    file_read(&state, 1, statePrefixBytes, inFile);
    if (file_tell(inFile) != (int)(stateOffset + statePrefixBytes) ||
            !stateMemoryBanksValid(state.wramBank, state.vramBank) ||
            // v4 mapped WRAM bank 0 to 1. Reject a zero-filled cut of bank 5.
            (shortV4 && state.wramBank == 0)) {
        printMenuMessage("State is incompatible.");
        file_close(inFile);
        return 1;
    }
    const size_t stateBytes = stateStructBytesForVersion(version,
        offsetof(StateStruct, serialCounter), offsetof(StateStruct, ramEnabled),
        sizeof(StateStruct));
    size_t mapperBytes = 0;
    if (version >= 3) {
        switch (romFile->getMBC()) {
            case MMM01: mapperBytes = version >= 6 ? 9 : 0; break;
            case MBC3: mapperBytes = version == 3 ? 1 : 0; break;
            case HUC3: mapperBytes = 3; break;
            case HUC1: mapperBytes = version >= 8 ? 2 : 0; break;
            case MBC7: mapperBytes = version >= 8 ? 16 : 0; break;
            default: break;
        }
    }
    size_t tailOffset = stateOffset + stateBytes + mapperBytes;
    bool storedSgbMode = false;
    bool hostPresent = false;
    if (version >= 4) {
        if (!statePayloadFits(stateFileSize, tailOffset, sizeof(bool))) {
            printMenuMessage("State is incompatible.");
            file_close(inFile);
            return 1;
        }
        u8 rawBool = 0;
        file_seek(inFile, (int)tailOffset, SEEK_SET);
        file_read(&rawBool, 1, 1, inFile);
        if (file_tell(inFile) != (int)(tailOffset + 1) ||
                !stateBoolByteValid(rawBool)) {
            printMenuMessage("State is incompatible.");
            file_close(inFile);
            return 1;
        }
        storedSgbMode = rawBool != 0;
        if (storedSgbMode) {
            int packetFields[3] = {0, 0, 0};
            u8 commandAndMask[2] = {0, 0};
            file_seek(inFile, (int)(tailOffset + sizeof(bool)), SEEK_SET);
            file_read(packetFields, 1, sizeof(packetFields), inFile);
            file_read(commandAndMask, 1, sizeof(commandAndMask), inFile);
            if (file_tell(inFile) !=
                    (int)(tailOffset + sizeof(bool) + sizeof(packetFields) + 2) ||
                    !stateSgbScalarsValid(packetFields[0], packetFields[1],
                        packetFields[2], commandAndMask[0], commandAndMask[1],
                        0)) {
                printMenuMessage("State is incompatible.");
                file_close(inFile);
                return 1;
            }
        }
        if (storedSgbMode && version >= 7) {
            const size_t legacySgbBytes = 3 * sizeof(int) + 2 + sizeof(sgbMap);
            const size_t beforeHost = sizeof(sgbSoundState) +
                sizeof(sgbAttractionDisabled) + sizeof(sgbTestSpeed) +
                sizeof(sgbIconDisable) + sizeof(sgbDataAddress) +
                sizeof(sgbDataLength) + sizeof(sgbData) +
                sizeof(sgbHostProgramCounter) + sizeof(sgbHostNmiHandler) +
                sizeof(sgbObjMode) + sizeof(sgbObjPalettes) +
                sizeof(sgbPalettePriority);
            const size_t hostFlagOffset = tailOffset + sizeof(bool) +
                legacySgbBytes + beforeHost;
            if (!statePayloadFits(stateFileSize, hostFlagOffset, 1)) {
                printMenuMessage("State is incompatible.");
                file_close(inFile);
                return 1;
            }
            file_seek(inFile, (int)hostFlagOffset, SEEK_SET);
            file_read(&rawBool, 1, 1, inFile);
            if (file_tell(inFile) != (int)(hostFlagOffset + 1) ||
                    !stateBoolByteValid(rawBool)) {
                printMenuMessage("State is incompatible.");
                file_close(inFile);
                return 1;
            }
            hostPresent = rawBool != 0;
            const size_t dataLengthOffset = tailOffset + sizeof(bool) +
                legacySgbBytes + sizeof(sgbSoundState) +
                sizeof(sgbAttractionDisabled) + sizeof(sgbTestSpeed) +
                sizeof(sgbIconDisable) + sizeof(sgbDataAddress);
            u8 storedDataLength = 0;
            file_seek(inFile, (int)dataLengthOffset, SEEK_SET);
            file_read(&storedDataLength, 1, 1, inFile);
            if (file_tell(inFile) != (int)(dataLengthOffset + 1) ||
                    !stateSgbScalarsValid(0, 0, -1, 0, 0,
                        storedDataLength)) {
                printMenuMessage("State is incompatible.");
                file_close(inFile);
                return 1;
            }
            if (hostPresent) {
                uint32_t hostHeader[2] = {0, 0};
                const size_t hostOffset = hostFlagOffset + sizeof(bool);
                file_seek(inFile, (int)hostOffset, SEEK_SET);
                file_read(hostHeader, 1, sizeof(hostHeader), inFile);
                const size_t available = (size_t)stateFileSize - hostOffset;
                if (file_tell(inFile) != (int)(hostOffset + sizeof(hostHeader)) ||
                        !stateSgbHostHeaderValid(hostHeader[0], hostHeader[1],
                            available, SgbHost::serializedStateSize())) {
                    printMenuMessage("State is incompatible.");
                    file_close(inFile);
                    return 1;
                }
            }
        }
    }
    const size_t legacySgbBytes = 3 * sizeof(int) + 2 + sizeof(sgbMap);
    const size_t extendedSgbBytes = sizeof(sgbSoundState) +
        sizeof(sgbAttractionDisabled) + sizeof(sgbTestSpeed) +
        sizeof(sgbIconDisable) + sizeof(sgbDataAddress) +
        sizeof(sgbDataLength) + sizeof(sgbData) +
        sizeof(sgbHostProgramCounter) + sizeof(sgbHostNmiHandler) +
        sizeof(sgbObjMode) + sizeof(sgbObjPalettes) +
        sizeof(sgbPalettePriority) + sizeof(bool);
    size_t expectedStateSize = 0;
    if (!stateExpectedPayloadSize((size_t)stateFileSize, version, stateOffset,
            stateBytes, mapperBytes, storedSgbMode, legacySgbBytes,
            extendedSgbBytes, hostPresent, SgbHost::serializedStateSize(),
            &expectedStateSize) ||
            (legacyRam && expectedStateSize != (size_t)stateFileSize)) {
        printMenuMessage("State is incompatible.");
        file_close(inFile);
        return 1;
    }
    file_seek(inFile, sizeof(version), SEEK_SET);

    file_read((char*)bgPaletteData, 1, sizeof(bgPaletteData), inFile);
    file_read((char*)sprPaletteData, 1, sizeof(sprPaletteData), inFile);
    file_read((char*)vram, 1, sizeof(vram), inFile);
    file_read((char*)wram, 1, sizeof(wram), inFile);
    file_read((char*)hram, 1, 0x200, inFile);

    file_read((char*)externRam, 1, stateRamBytes, inFile);

    file_read((char*)&state, 1, stateBytes, inFile);

    /* MBC-specific values have been introduced in v3 */
    if (version >= 3) {
        switch (romFile->getMBC()) {
            case MMM01:
                if (version >= 6) {
                    file_read(&mmm01.mapped, 1, sizeof(bool), inFile);
                    file_read(&mmm01.ramEnabled, 1, sizeof(bool), inFile);
                    file_read(&mmm01.multiplex, 1, sizeof(bool), inFile);
                    file_read(&mmm01.modeLocked, 1, sizeof(bool), inFile);
                    file_read(&mmm01.romBank, 1, sizeof(u8), inFile);
                    file_read(&mmm01.ramBank, 1, sizeof(u8), inFile);
                    file_read(&mmm01.romMask, 1, sizeof(u8), inFile);
                    file_read(&mmm01.ramMask, 1, sizeof(u8), inFile);
                    file_read(&mmm01.mode, 1, sizeof(u8), inFile);
                }
                else {
                    mmm01.reset();
                }
                break;
            case MBC3:
                if (version == 3) {
                    u8 rtcReg;
                    file_read(&rtcReg, 1, sizeof(u8), inFile);
                    // v3 stored the selected RTC register separately (-1 for SRAM).
                    if (rtcReg >= 0x08 && rtcReg <= 0x0c)
                        state.ramBank = rtcReg;
                }
                break;
            case HUC3:
                file_read(&HuC3Mode,  1, sizeof(u8), inFile);
                file_read(&HuC3Value, 1, sizeof(u8), inFile);
                file_read(&HuC3Shift, 1, sizeof(u8), inFile);
                break;
            case HUC1:
                if (version >= 8) {
                    file_read(&huc1IrMode, 1, sizeof(bool), inFile);
                    file_read(&huc1IrOutput, 1, sizeof(u8), inFile);
                }
                break;
            case MBC7:
                if (version >= 8) {
                    u8 eepromState[10];
                    file_read(&mbc7RamEnabled2, 1, sizeof(bool), inFile);
                    file_read(&mbc7LatchReady, 1, sizeof(bool), inFile);
                    file_read(&mbc7LatchedX, 1, sizeof(u16), inFile);
                    file_read(&mbc7LatchedY, 1, sizeof(u16), inFile);
                    file_read(eepromState, 1, sizeof(eepromState), inFile);
                    if (!mbc7Eeprom.load(eepromState, sizeof(eepromState)))
                        mbc7Eeprom.reset();
                }
                break;
        }
    }

    if (version >= 4) {
        file_read(&sgbMode, 1, sizeof(bool), inFile);
        if (sgbMode) {
            file_read(&sgbPacketLength, 1, sizeof(int), inFile);
            file_read(&sgbPacketsTransferred, 1, sizeof(int), inFile);
            file_read(&sgbPacketBit, 1, sizeof(int), inFile);
            file_read(&sgbCommand, 1, sizeof(u8), inFile);
            file_read(&gfxMask, 1, sizeof(u8), inFile);
            file_read(sgbMap, 1, sizeof(sgbMap), inFile);
            if (version >= 7) {
                file_read(sgbSoundState, 1, sizeof(sgbSoundState), inFile);
                file_read(&sgbAttractionDisabled, 1, sizeof(sgbAttractionDisabled), inFile);
                file_read(&sgbTestSpeed, 1, sizeof(sgbTestSpeed), inFile);
                file_read(&sgbIconDisable, 1, sizeof(sgbIconDisable), inFile);
                file_read(&sgbDataAddress, 1, sizeof(sgbDataAddress), inFile);
                file_read(&sgbDataLength, 1, sizeof(sgbDataLength), inFile);
                file_read(sgbData, 1, sizeof(sgbData), inFile);
                file_read(&sgbHostProgramCounter, 1, sizeof(sgbHostProgramCounter), inFile);
                file_read(&sgbHostNmiHandler, 1, sizeof(sgbHostNmiHandler), inFile);
                file_read(&sgbObjMode, 1, sizeof(sgbObjMode), inFile);
                file_read(sgbObjPalettes, 1, sizeof(sgbObjPalettes), inFile);
                file_read(&sgbPalettePriority, 1, sizeof(sgbPalettePriority), inFile);
                bool hostPresent = false;
                file_read(&hostPresent, 1, sizeof(hostPresent), inFile);
                delete sgbHost;
                sgbHost = hostPresent ? new SgbHost() : NULL;
                if (sgbHost && !sgbHost->loadState(inFile)) {
                    delete sgbHost;
                    sgbHost = NULL;
                    sgbMode = false;
                }
            }
            else {
                delete sgbHost;
                sgbHost = new SgbHost();
            }
        }
    }
    else
        sgbMode = false;

    if (!sgbMode) {
        delete sgbHost;
        sgbHost = NULL;
    }


    file_close(inFile);
    if (stateNum == -1) {
        fs_deleteFile(statename);
    }

    gbRegs = state.regs;
    halt = state.halt;
    ime = state.ime;
    doubleSpeed = state.doubleSpeed;
    biosOn = state.biosOn;
    if (!biosExists)
        biosOn = false;
    gbMode = state.gbMode;
    romBank = state.romBank;
    currentRamBank = state.ramBank;
    wramBank = state.wramBank;
    vramBank = state.vramBank;
    memoryModel = state.memoryModel;
    gbClock = state.clock;
    rtcLatchState = 0;
    rtcLatched = false;
    if (gbClock.last <= 0 || gbClock.last > getTime())
        gbClock.last = getTime();
    scanlineCounter = state.scanlineCounter;
    timerCounter = state.timerCounter;
    phaseCounter = state.phaseCounter;
    dividerCounter = state.dividerCounter;
    serialCounter = state.serialCounter;
    ramEnabled = state.ramEnabled;
    if (romFile->getMBC() == MMM01 && version >= 6)
        ramEnabled = mmm01.ramEnabled;
    if (version < 3)
        ramEnabled = true;

    timerPeriod = timerPeriods[ioRam[0x07]&0x3];
    cyclesToEvent = 1;

    mapMemory();
    setDoubleSpeed(doubleSpeed);


    if (autoSavingEnabled && stateNum != -1 && saveGame() != 0)
        printLog("State loaded; SRAM sync pending retry.\n");

    refreshGFX();
    soundEngine->refresh();

    return 0;
}

void Gameboy::deleteState(int stateNum) {
    if (!isRomLoaded() || borderProbeActive)
        return;

    if (!checkStateExists(stateNum))
        return;

    char statename[MAX_FILENAME_LEN];

    if (stateNum == -1)
        snprintf(statename, sizeof(statename), "%s.yss",
                 romFile->getStorageBasename());
    else
        snprintf(statename, sizeof(statename), "%s.ys%d",
                 romFile->getStorageBasename(), stateNum);
    fs_deleteFile(statename);

    if (strcmp(romFile->getStorageBasename(), romFile->getBasename()) != 0) {
        if (stateNum == -1)
            snprintf(statename, sizeof(statename), "%s.yss",
                     romFile->getBasename());
        else
            snprintf(statename, sizeof(statename), "%s.ys%d",
                     romFile->getBasename(), stateNum);
        fs_deleteFile(statename);
    }
}

bool Gameboy::checkStateExists(int stateNum) {
    if (!isRomLoaded())
        return false;

    char statename[MAX_FILENAME_LEN];

    if (stateNum == -1)
        snprintf(statename, sizeof(statename), "%s.yss",
                 romFile->getStorageBasename());
    else
        snprintf(statename, sizeof(statename), "%s.ys%d",
                 romFile->getStorageBasename(), stateNum);
    if (file_exists(statename))
        return true;
    if (strcmp(romFile->getStorageBasename(), romFile->getBasename()) == 0)
        return false;
    if (stateNum == -1)
        snprintf(statename, sizeof(statename), "%s.yss",
                 romFile->getBasename());
    else
        snprintf(statename, sizeof(statename), "%s.ys%d",
                 romFile->getBasename(), stateNum);
    return file_exists(statename);
    /*
    file = fopen(statename, "r");

    if (file == 0) {
        return false;
    }
    fclose(file);
    return true;
    */
}
