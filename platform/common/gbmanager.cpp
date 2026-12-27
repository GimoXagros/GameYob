#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <new>
#include "gbmanager.h"
#include "inputhelper.h"
#include "gameboy.h"
#include "cheats.h"
#include "nifi.h"
#include "gbs.h"
#include "menu.h"
#include "romfile.h"
#include "filechooser.h"
#include "soundengine.h"
#include "error.h"
#include "timer.h"
#include "io.h"
#include "config.h"

Gameboy* gameboy = NULL;
Gameboy* gb2 = NULL;

// Ordering for purposes of link emulation
Gameboy* gbUno = NULL;
Gameboy* gbDuo = NULL;

Gameboy* hostGb = NULL;
// Swap Focus changes the input target, not the ownership of .sav and .sa2.
static bool focusSwapped;

int mgr_frameCounter;

int autoFireCounterA=0, autoFireCounterB=0;


int fps = 0;

time_t rawTime;
time_t lastRawTime;

bool emulationPaused;

void mgr_init() {
    focusSwapped = false;
    if (gameboy != NULL)
        delete gameboy;
    if (gb2 != NULL)
        delete gb2;

    gameboy = new Gameboy();
    hostGb = gameboy;
    gbUno = gameboy;
    gbDuo = NULL;

    mgr_frameCounter = 0;

    rawTime = 0;
    lastRawTime = rawTime;

    emulationPaused = false;

#ifdef CPU_DEBUG
    startDebugger();
#endif
}

void mgr_reset() {
    if (gameboy)
        gameboy->init();
    if (gb2)
        gb2->init();
    mgr_frameCounter = 0;
}

void mgr_runFrame() {
    if (!gbUno || emulationPaused)
        return;

    int ret1=0;

    if (gbDuo) {
//         printLog("Begin\n");
        while (!((ret1 & RET_VBLANK))) {
            bool swap = false;
            if ((gbUno->ioRam[0x02]&0x81) == 0x80)
                swap = true;

            if (swap) {
                Gameboy* tmp = gbUno;
                gbUno = gbDuo;
                gbDuo = tmp;
            }

            if (gbUno->cycleCount <= gbDuo->cycleCount) {
                if (gbUno == hostGb)
                    ret1 |= gbUno->runEmul();
                else
                    gbUno->runEmul();
            }
            else {
                if (gbDuo == hostGb)
                    ret1 |= gbDuo->runEmul();
                else
                    gbDuo->runEmul();
            }
//             printLog("%d, %d\n", gbUno->cycleCount, gbDuo->cycleCount);
        }
//         printLog("End\n");

        int subtractor;
        if (gbDuo->cycleCount <= gbUno->cycleCount)
            subtractor = gbDuo->cycleCount;
        else
            subtractor = gbUno->cycleCount;
        gbUno->cycleCount -= subtractor;
        gbDuo->cycleCount -= subtractor;
        if (gbUno->cycleToSerialTransfer != -1)
            gbUno->cycleToSerialTransfer -= subtractor;
        if (gbDuo->cycleToSerialTransfer != -1)
            gbDuo->cycleToSerialTransfer -= subtractor;
    }
    else {
        while (!(ret1 & RET_VBLANK)) {
            ret1 |= gbUno->runEmul();
        }

        gbUno->cycleCount = 0;
    }

    if (mgr_areBothUsingExternalClock())
        printLog("Both waiting\n");

    mgr_frameCounter++;
}

Gameboy* mgr_primaryGb() {
    return focusSwapped ? gb2 : gameboy;
}

bool mgr_startGb2(int saveId) {
    if (!gameboy || !gameboy->getRomFile())
        return false;
    if (gb2 && !mgr_stopGb2())
        return false;
    if (gb2 == NULL) {
        gb2 = new (std::nothrow) Gameboy();
        if (!gb2)
            return false;
    }

    gb2->setRomFile(gameboy->getRomFile());
    if (gb2->loadSave(saveId) != 0) {
        mgr_stopGb2();
        return false;
    }
    gb2->init();
    gb2->cycleCount = gameboy->cycleCount;
    gb2->getSoundEngine()->mute();

    gameboy->linkedGameboy = gb2;
    gb2->linkedGameboy = gameboy;

    gbDuo = gb2;
    return true;
}

bool mgr_stopGb2(bool saveMain) {
    if (saveMain && mgr_primaryGb() && mgr_primaryGb()->borderProbeActive)
        return false;
    if (!gb2)
        return !saveMain || mgr_save(autoSavingEnabled);

    Gameboy* second = focusSwapped ? gameboy : gb2;
    second->endBorderProbe();
    if (saveMain) {
        if (!mgr_save(autoSavingEnabled))
            return false;
    } else if (autoSavingEnabled ? !second->gameboySyncAutosave() : second->saveGame() != 0)
        return false;
    if (focusSwapped)
        mgr_swapFocus();

    RomFile* focusedRom = gameboy ? gameboy->getRomFile() : NULL;
    RomFile* secondaryRom = gb2->getRomFile();
    gb2->releaseCartridge();
    if (secondaryRom && secondaryRom != focusedRom)
        delete secondaryRom;
    delete gb2;
    gb2 = NULL;

    if (gameboy) {
        // A scheduled external-clock byte belongs only to the detached peer.
        gameboy->cycleToSerialTransfer = -1;
        gameboy->linkedGameboy = NULL;
    }
    gbUno = gameboy;
    gbDuo = NULL;
    hostGb = gameboy;
    return true;
}

void mgr_swapFocus() {
    if (gb2) {
        focusSwapped = !focusSwapped;
        Gameboy* tmp = gameboy;
        gameboy = gb2;
        gb2 = tmp;

        gb2->getSoundEngine()->mute();
        gameboy->getSoundEngine()->refresh();

        refreshGFX();
    }
}

void mgr_setInternalClockGb(Gameboy* g) {
    gbUno = g;
    hostGb = g;
    if (g == gameboy)
        gbDuo = gb2;
    else
        gbDuo = gameboy;
}

bool mgr_isInternalClockGb(Gameboy* g) {
    return gbDuo && gbUno == g;
}
bool mgr_isExternalClockGb(Gameboy* g) {
    return gbUno && gbDuo == g;
}
bool mgr_areBothUsingExternalClock() {
    return (gbUno->ioRam[0x02] & 0x81) == 0x80 && gbDuo &&
        (gbDuo->ioRam[0x02] & 0x81) == 0x80;
}

void mgr_pause() {
    emulationPaused = true;
}
void mgr_unpause() {
    emulationPaused = false;
}
bool mgr_isPaused() {
    return emulationPaused;
}

bool mgr_loadRom(const char* filename) {
    if (!mgr_unloadRom())
        return false;

    // A previous SGB probe may have been interrupted by choosing another ROM.
    // Never let that transient boot state leak into the next cartridge.
    probingForBorder = false;

    // A cartridge-owned SGB border must never survive into the next ROM.
    // Reset the platform renderer before opening the new cartridge so even a
    // slow SD read cannot leave the previous border visible on screen.
    resetSgbBorder();

    RomFile* romFile = new (std::nothrow) RomFile(filename);
    if (romFile == 0)
        fatalerr("Not enough RAM to load rom");
    gameboy->setRomFile(romFile);

    // A configured BIOS path is absolute and survives file-chooser cwd
    // changes. An empty path preserves the traditional gbc_bios.bin lookup
    // in the current GameYob/ROM directory.
    romFile->loadBios(biosPath[0] ? biosPath : "gbc_bios.bin");

    while (gameboy->loadSave(1) != 0) {
        printLog("Unable to open the ROM save file.\n");
        if (!promptRetrySaveOpen()) {
            mgr_unloadRom();
            return false;
        }
    }

    hostGb = gameboy;

    if (sgbBordersEnabled)
        // Enhanced dual-mode cartridges are briefly booted as SGB so their
        // border can be captured, then reset into the user's preferred mode.
        probingForBorder = true;

    gameboy->init();

    char cheatFilename[MAX_FILENAME_LEN];
    if (gbsMode) {
        gameboy->getCheatEngine()->loadCheats("");
    }
    else {
        const int written = snprintf(cheatFilename, sizeof(cheatFilename),
            "%s.cht", romFile->getBasename());
        if (written >= 0 && written < (int)sizeof(cheatFilename))
            gameboy->getCheatEngine()->loadCheats(cheatFilename);
        if (gameboy->getCheatEngine()->getNumCheats() == 0 &&
                strcmp(romFile->getBasename(),
                       romFile->getStorageBasename()) != 0) {
            const int fallbackWritten = snprintf(cheatFilename,
                sizeof(cheatFilename), "%s.cht",
                romFile->getStorageBasename());
            if (fallbackWritten >= 0 &&
                    fallbackWritten < (int)sizeof(cheatFilename))
                gameboy->getCheatEngine()->loadCheats(cheatFilename);
        }
    }

    if (gbsMode) {
        disableMenuOption("State Slot");
        disableMenuOption("Save State");
        disableMenuOption("Load State");
        disableMenuOption("Delete State");
        disableMenuOption("Suspend");
        disableMenuOption("Exit without saving");
    }
    else {
        enableMenuOption("State Slot");
        enableMenuOption("Save State");
        enableMenuOption("Suspend");
        if (gameboy->checkStateExists(stateNum)) {
            enableMenuOption("Load State");
            enableMenuOption("Delete State");
        }
        else {
            disableMenuOption("Load State");
            disableMenuOption("Delete State");
        }

        if (gameboy->getLinkSaveDataSize() && !autoSavingEnabled)
            enableMenuOption("Exit without saving");
        else
            disableMenuOption("Exit without saving");
    }

    if (biosExists)
        enableMenuOption("GBC Bios");
    else
        disableMenuOption("GBC Bios");
    return true;
}

bool mgr_unloadRom(bool saveHandled) {
    // Commit both players before detaching either one or stopping the radio.
    if (gameboy) gameboy->endBorderProbe();
    if (gb2) gb2->endBorderProbe();
    if (!saveHandled && !mgr_save(autoSavingEnabled))
        return false;
#ifdef NIFI
    // Unregister wireless callbacks before either Gameboy or RomFile can be
    // destroyed, including chooser and application-exit transitions.
    nifiStop();
#endif
#ifdef CPU_DEBUG
    stopDebugger();
#endif

    RomFile* mainRom = gameboy ? gameboy->getRomFile() : NULL;
    if (gb2) {
        RomFile* secondaryRom = gb2->getRomFile();
        gb2->releaseCartridge();
        if (secondaryRom != NULL && secondaryRom != mainRom)
            delete secondaryRom;
        delete gb2;
    }
    if (gameboy && mainRom != NULL) {
        gameboy->releaseCartridge();
        delete mainRom;
    }

    if (gameboy) {
        gameboy->cycleToSerialTransfer = -1;
        gameboy->linkedGameboy = NULL;
    }
    gbUno = gameboy;
    gb2 = NULL;
    gbDuo = NULL;
    hostGb = gameboy;
    focusSwapped = false;
    return true;
}

void mgr_selectRom(bool saveHandled) {
    if (!mgr_unloadRom(saveHandled))
        return;

    for (;;) {
        loadFileChooserState(&romChooserState);
        const char* extraExtensions[] = {"gbs"};
        char* filename = startFileChooser(extraExtensions, 1, true);
        saveFileChooserState(&romChooserState);
        if (!filename)
            fatalerr("Filechooser error");
        // Preserve the exact FAT d_name and chooser working directory on retry.
        const bool loaded = mgr_loadRom(filename);
        free(filename);
        if (loaded) break;
    }

    updateScreens();
    if (!mgr_isPaused())
        unmuteSND();
}

bool mgr_save(bool pendingOnly) {
    bool saved = true;
    Gameboy* players[] = {gameboy, gb2};
    for (Gameboy* player : players) {
        if (!player || player->borderProbeActive)
            continue;
        if (pendingOnly ? !player->gameboySyncAutosave() : player->saveGame() != 0)
            saved = false;
    }
    return saved;
}

void mgr_updateVBlank() {
    drawScreen();

    system_checkPolls();

    inputUpdateVBlank();

    buttonsPressed = 0xff;
    if (isMenuOn())
        updateMenu();
    else {
        // Check some buttons
        buttonsPressed = 0xff;

        // Host controls must remain responsive during the disposable SGB
        // boot. Guest joypad input stays neutral until the real game starts.
        fastForwardKey = keyPressed(mapFuncKey(FUNC_KEY_FAST_FORWARD));
        if (keyJustPressed(mapFuncKey(FUNC_KEY_FAST_FORWARD_TOGGLE)))
            fastForwardMode = !fastForwardMode;
#ifdef DS
        sharedData->hyperSound = (fastForwardKey || fastForwardMode) ?
            false : hyperSound;
#endif
        const bool openMenu = keyJustPressed(mapFuncKey(FUNC_KEY_MENU) | mapFuncKey(FUNC_KEY_MENU_PAUSE)
#if defined(_3DS)
                    | KEY_TOUCH
#endif
                    );
        const bool saveFailed = !openMenu && !probingForBorder && !autoSavingEnabled &&
            keyJustPressed(mapFuncKey(FUNC_KEY_SAVE)) && gameboy->saveGame() != 0;
        if (openMenu || saveFailed) {
            if (saveFailed || singleScreenMode || keyJustPressed(mapFuncKey(FUNC_KEY_MENU_PAUSE)))
                mgr_pause();
            forceReleaseKey(0xffffffff);
            fastForwardKey = false;
            fastForwardMode = false;
#ifdef DS
            sharedData->hyperSound = hyperSound;
#endif
            displayMenu();
            if (saveFailed)
                printMenuMessage("SRAM save failed. Retry save.");
            return;
        }
        if (probingForBorder)
            return;

        if (keyPressed(mapFuncKey(FUNC_KEY_UP))) {
            buttonsPressed &= (0xFF ^ GB_UP);
        }
        if (keyPressed(mapFuncKey(FUNC_KEY_DOWN))) {
            buttonsPressed &= (0xFF ^ GB_DOWN);
        }
        if (keyPressed(mapFuncKey(FUNC_KEY_LEFT))) {
            buttonsPressed &= (0xFF ^ GB_LEFT);
        }
        if (keyPressed(mapFuncKey(FUNC_KEY_RIGHT))) {
            buttonsPressed &= (0xFF ^ GB_RIGHT);
        }
        if (keyPressed(mapFuncKey(FUNC_KEY_A))) {
            buttonsPressed &= (0xFF ^ GB_A);
        }
        if (keyPressed(mapFuncKey(FUNC_KEY_B))) {
            buttonsPressed &= (0xFF ^ GB_B);
        }
        if (keyPressed(mapFuncKey(FUNC_KEY_START))) {
            buttonsPressed &= (0xFF ^ GB_START);
        }
        if (keyPressed(mapFuncKey(FUNC_KEY_SELECT))) {
            buttonsPressed &= (0xFF ^ GB_SELECT);
        }

        if (keyPressed(mapFuncKey(FUNC_KEY_AUTO_A))) {
            if (autoFireCounterA <= 0) {
                buttonsPressed &= (0xFF ^ GB_A);
                autoFireCounterA = 2;
            }
            autoFireCounterA--;
        }
        if (keyPressed(mapFuncKey(FUNC_KEY_AUTO_B))) {
            if (autoFireCounterB <= 0) {
                buttonsPressed &= (0xFF ^ GB_B);
                autoFireCounterB = 2;
            }
            autoFireCounterB--;
        }

#ifndef NIFI
        gameboy->controllers[0] = buttonsPressed;
#endif

        // Native 3DS scaling is intentionally deferred beyond v0.5.5-ko.
        // Keep the shortcut on the DS/DSi renderer where it is validated.
#ifdef DS
        if (keyJustPressed(mapFuncKey(FUNC_KEY_SCALE))) {
            toggleScaleMode();
        }
#endif

        if (keyJustPressed(mapFuncKey(FUNC_KEY_RESET)))
            gameboy->resetGameboy();

        if (gb2 && keyJustPressed(mapFuncKey(FUNC_KEY_SWAPFOCUS)))
            mgr_swapFocus();

        gameboy->checkInput();
        if (gb2)
            gb2->checkInput();

        if (gbsMode)
            gbsCheckInput();
    } // !isMenuOn()

    if (gameboy) {
#ifdef NIFI
        nifiUpdateInput();
#endif
    }

#ifndef DS
    rawTime = getTime();
#endif

#ifndef SDL
    fps++;

    if (isConsoleOn() && !isMenuOn() && !consoleDebugOutput && (rawTime > lastRawTime))
    {
        setPrintConsole(menuConsole);
#ifdef DS
        int line=0;
#endif
        if (fpsOutput) {
            clearConsole();
            printf("FPS: %d\n", fps);
#ifdef DS
            line++;
#endif
        }
        fps = 0;
#ifdef DS
        if (timeOutput) {
            for (; line<23-1; line++)
                printf("\n");
            char *timeString = ctime(&rawTime);
            for (int i=0;; i++) {
                if (timeString[i] == ':') {
                    timeString += i-2;
                    break;
                }
            }
            char s[6];
            memcpy(s, timeString, 5);
            s[5] = '\0';
            int spaces = 31-strlen(s);
            for (int i=0; i<spaces; i++)
                printf(" ");

            printf("%s\n", s);
        }
#endif
        lastRawTime = rawTime;
    }
#endif
}

void mgr_exit(bool saveHandled) {
    if (!mgr_unloadRom(saveHandled))
        return;
    if (gameboy)
        delete gameboy;
    if (gb2)
        delete gb2;

    gameboy = NULL;
    gb2 = NULL;
}
