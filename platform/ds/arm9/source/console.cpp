#include <nds.h>
#include <nds/arm9/rumble.h>
#include "gbprinter.h"
#include "console.h"
#include "menu.h"
#include "inputhelper.h"
#include "filechooser.h"
#include "soundengine.h"
#include "main.h"
#include "gameboy.h"
#include "nifi.h"
#include "cheats.h"
#include "gbgfx.h"
#include "gbs.h"
#include "common.h"
#include "text.h"
#include "vblank_task_queue.h"


const int screenTileWidth = 32;
const int backlights[] = {PM_BACKLIGHT_TOP, PM_BACKLIGHT_BOTTOM};

volatile int consoleSelectedRow = -1;



bool isConsoleOn() {
    return consoleInitialized;
}


void clearConsole() {
    consoleClear();
    textResetGlyphCache();
}

const PrintConsole* getDefaultConsole() {
    return consoleGetDefault();
}

int consoleGetWidth() {
    return 32;
}
int consoleGetHeight() {
    return 24;
}

void consoleFlush() {
    fflush(stdout);
}

void printLog(const char *format, ...) {
    /*
    if (isMenuOn() || sharedData->scalingOn)
        return;
        */
    va_list args;
    va_start(args, format);

    if (consoleDebugOutput)
        vprintf(format, args);

    va_end(args);
}


// updateScreens helper functions

void enableConsoleBacklight2() {
    if (sharedData->scalingOn || singleScreenMode || isTouchUiScreenRoutingEnabled() ||
            !(fpsOutput || timeOutput || consoleDebugOutput || isMenuOn() || isFileChooserOn()))
        return;
    powerOn(backlights[!gameScreen]);
}
void enableConsoleBacklight() {
    // For some reason, waiting 2 frames helps eliminate a white flash.
    doAtVBlank(enableConsoleBacklight2);
}

// 2 frames delay
void setupScaledScreens2() {
    if (!sharedData->scalingOn)
        return;
    REG_DISPCNT &= ~(3<<16); // Disable main display
    REG_DISPCNT_SUB |= 1<<16; // Enable sub display
    if (gameScreen == 0)
        lcdMainOnBottom();
    else
        lcdMainOnTop();
    powerOn(backlights[gameScreen]);

    refreshScaleMode();
}

// 1 frame delay
void setupScaledScreens1() {
    if (!sharedData->scalingOn)
        return;
    powerOff(backlights[!gameScreen]);

    if (!singleScreenMode) {
        // Disable sub screen for 1 frame
        REG_DISPCNT_SUB &= ~(3<<16);
    }

    // By next vblank, the scaled image will be ready.
    doAtVBlank(setupScaledScreens2);
}

void setupUnscaledScreens() {
    if (!consoleInitialized) {
        // consoleDemoInit() sets up libnds' own console, not our menuConsole.
        // Rebind both text buffers whenever scaling has borrowed VRAM C.
        videoSetModeSub(MODE_0_2D);
        vramSetBankC(VRAM_C_SUB_BG);
        setBrightness(2, 0);
        consoleInit(menuConsole, 0, BgType_Text4bpp, BgSize_T_256x256,
                    22, 3, false, true);
        setPrintConsole(menuConsole);
        BG_PALETTE_SUB[8*16 - 1] = RGB15(17,17,17);
        consoleInitialized = true;
    }

    // The game uses the main engine and the text UI uses the sub engine.
    // Temporarily place main on top so the sub engine is always on the physical
    // touch screen. The persisted Game Screen option is never modified.
    if (isTouchUiScreenRoutingEnabled()) {
        lcdMainOnTop();
        REG_DISPCNT &= ~(3<<16);
        REG_DISPCNT |= 1<<16;
        REG_DISPCNT_SUB &= ~(3<<16);
        REG_DISPCNT_SUB |= 1<<16;
        if (singleScreenMode) {
            powerOff(PM_BACKLIGHT_TOP);
            powerOn(PM_BACKLIGHT_BOTTOM);
        }
        else {
            powerOn(PM_BACKLIGHT_TOP);
            powerOn(PM_BACKLIGHT_BOTTOM);
        }
        return;
    }

    if (gameScreen == 0) {
        if (singleScreenMode && (isMenuOn() || isFileChooserOn()))
            lcdMainOnBottom();
        else
            lcdMainOnTop();
    }
    else {
        if (singleScreenMode && (isMenuOn() || isFileChooserOn()))
            lcdMainOnTop();
        else
            lcdMainOnBottom();
    }

    if (singleScreenMode) {
        powerOn(backlights[gameScreen]);
        powerOff(backlights[!gameScreen]);
        if (isMenuOn() || isFileChooserOn()) {
            REG_DISPCNT &= ~(3<<16);
            REG_DISPCNT_SUB |= 1<<16;
        }
        else {
            REG_DISPCNT_SUB &= ~(3<<16);
            REG_DISPCNT |= 1<<16;
        }
    }
    else {
        REG_DISPCNT &= ~(3<<16);
        REG_DISPCNT |= 1<<16; // Enable main display

        int screensToSet[2];

        screensToSet[gameScreen] = true;

        if (!(fpsOutput || timeOutput || consoleDebugOutput || isMenuOn() || isFileChooserOn())) {
            screensToSet[!gameScreen] = false;
            REG_DISPCNT_SUB &= ~(3<<16); // Disable sub display
        }
        else {
            screensToSet[!gameScreen] = true;
            REG_DISPCNT_SUB &= ~(3<<16);
            REG_DISPCNT_SUB |= 1<<16; // Enable sub display
        }

        for (int i=0; i<2; i++) {
            if (screensToSet[i]) {
                if (i == !gameScreen)
                    doAtVBlank(enableConsoleBacklight);
                else
                    powerOn(backlights[i]);
            }
            else
                powerOff(backlights[i]);
        }
    }
}

void updateScreens(bool waitToFinish) {
    // Defaults/config are applied before the DS display IRQs are installed.
    if (!isFileChooserOn() && (!gameboy || !gameboy->isRomLoaded()))
        return;

    if (!gbsMode && !isMenuOn() && !isFileChooserOn() && scaleMode != 0) {
        checkBorder();
        // Manage screens with scaling enabled:
        sharedData->scalingOn = 1;

        // The VRAM used for the console will be overwritten, so...
        consoleInitialized = false;


        doAtVBlank(setupScaledScreens1);

        if (waitToFinish) {
            swiWaitForVBlank();
            swiWaitForVBlank();
        }
    }
    else {
        // Manage screens normally
        sharedData->scalingOn = 0;

        // Let ARM7 finish the previous capture before reclaiming bank C.
        // Console initialization must run on the caller's stack, not in IRQ.
        swiWaitForVBlank();
        setupUnscaledScreens();
    }
}


// Console helper functions

PrintConsole* printConsole;

void setPrintConsole(PrintConsole* console) {
    printConsole = console;
    consoleSelect(console);
}

PrintConsole* getPrintConsole() {
    return printConsole;
}

void consoleSetPosColor(int x, int y, int color) {
    u16* map = BG_MAP_RAM_SUB(22);
    map[y*32+x] &= ~TILE_PALETTE(15);
    map[y*32+x] |= TILE_PALETTE(color);
}

void consoleSetLineColor(int line, int color) {
    u16* map = BG_MAP_RAM_SUB(22);
    for (int i=0; i<32; i++) {
        map[line*32+i] &= ~TILE_PALETTE(15);
        map[line*32+i] |= TILE_PALETTE(color);
    }
}

void iprintfColored(int palette, const char *format, ...) {
    va_list args;
    va_start(args, format);

    char s[512];
    vsnprintf(s, sizeof(s), format, args);
    s[sizeof(s)-1] = '\0';
    va_end(args);
    textPrintColored(palette, s);
}


int checkRumble() {
    // DSi/TWL mode has no accessible Slot-2 rumble device.
    return !isDSiMode() && isRumbleInserted() ? 1 : 0;
}

int checkCamera() {
    if (isDSiMode()) {
        return 2;
    }
    return 0;
}

// Misc stuff

void disableSleepMode() {
    if (sharedData->enableSleepMode) {
        sharedData->enableSleepMode = false;
        fifoSendValue32(FIFO_PM, PM_REQ_SLEEP_DISABLE);
    }
}

void enableSleepMode() {
    if (!sharedData->enableSleepMode) {
        sharedData->enableSleepMode = true;
        fifoSendValue32(FIFO_PM, PM_REQ_SLEEP_ENABLE);
    }
}
