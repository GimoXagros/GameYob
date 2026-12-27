#include "printerIcon.h"
#include "inputhelper.h"
#include <string.h>
#include <dirent.h>
#include <unistd.h>
#include <nds.h>
#include <stdio.h>
#include <math.h>
#include "gbs.h"
#include "gbgfx.h"
#include "gb_render_rules.h"
#include "mmu.h"
#include "gameboy.h"
#include "gbmanager.h"
#include "console.h"
#include "menu.h"
#include "filechooser.h"
#include "inputhelper.h"
#include "common.h"
#include "soundengine.h"
#include "error.h"
#include "vblank_task_queue.h"
#include "video_frame_trace.h"
#include "hblank_anomaly_trace.h"
#include "gbgfx_stage.h"
#include "gbgfx_stage_service.h"

#if defined(GAMEYOB_STAGE_VIDEO_ACTIVE) && !defined(GAMEYOB_STAGE_VIDEO_EXPERIMENT)
#error "Active staged video requires the experimental renderer build"
#endif


#define BACKDROP_COLOUR RGB15(0,0,0)

const int map_base[] = {1, 2};
const int color0_map_base[] = {3, 4};
const int overlay_map_base[] = {5, 6};
const int off_map_base = 7;
const int border_map_base = 8;

const int OFF_MAP_PALETTE_INDEX = 15*16+1;

u16* const map[2] = {BG_MAP_RAM(map_base[0]), BG_MAP_RAM(map_base[1])};
u16* const color0Map[2] = {BG_MAP_RAM(color0_map_base[0]), BG_MAP_RAM(color0_map_base[1])};
u16* const overlayMap[2] = {BG_MAP_RAM(overlay_map_base[0]), BG_MAP_RAM(overlay_map_base[1])};
u16* const offMap = BG_MAP_RAM(off_map_base);
u16* const borderMap = BG_MAP_RAM(border_map_base);

static GbTileTargets liveGbTileTargets() {
    GbTileTargets result = { BG_GFX + 0x8000, BG_GFX + 0xc000,
                             BG_GFX + 0x10000, BG_GFX + 0x14000,
                             SPRITE_GFX };
    return result;
}

static GbMapTargets liveGbMapTargets() {
    GbMapTargets result = { { map[0], map[1] },
                            { color0Map[0], color0Map[1] },
                            { overlayMap[0], overlayMap[1] } };
    return result;
}

const int firstGbSprite = 128-40;

const int spr_priority = 2;
const int spr_priority_low = 3;

const int win_color0_priority = 3;
const int win_priority = 2;

const int bg_color0_priority = 3;
const int bg_priority = 2;

const int bg_overlay_priority = 1;
const int win_overlay_priority = 1;

const int bg_all_priority = 2;
const int win_all_priority = 2;

const int screenOffsX = 48;
const int screenOffsY = 24;

bool probingForBorder = false;

// Settings callbacks may run before initGFX has mapped VRAM.
bool gbGraphicsDisabled=true;

// If the game is using the GBC's priority bit for tiles, the corresponding 
// variable is set. This helps with layer management.
int usingTilePriority[2];


bool didVblank=false;
// Frame counter. Incremented each vblank.
volatile int dsFrameCounter=0;

bool changedTile[2][0x180];
int changedTileQueueLength=0;
u16 changedTileQueue[0x300];

bool changedTileInFrame[2][0x180];
int changedTileInFrameQueueLength=0;
u16 changedTileInFrameQueue[0x300];

bool changedMap[2][0x400];
int changedMapQueueLength[2];
u16 changedMapQueue[2][0x400];

int winPosY=0;

bool lineModified;
bool mapsModified;
bool bgPalettesModified;
bool sprPalettesModified;
bool spritesModified;


// Whether to wait for vblank if emulation is running behind schedule
int interruptWaitMode=0;

int scaleMode;
int scaleFilter=1;
int scalePan=2;
u8 gfxMask;

volatile int loadedBorderType; // This is read from hblank
bool sgbBorderLoaded;

int SCALE_BGX, SCALE_BGY;

bool lastScreenDisabled;
bool screenDisabled;


void drawSprites(u8* data, int tallSprites);
void drawTile(int tile, int bank);
void updateTiles();
void updateTileMaps();
void updateTileMap(int map, int i);
void updateBgPalette(int paletteid, u8* data, u8 dmgPal);
void updateBgPalette_GBC(int paletteid, u8* data);
void updateSprPalette(int paletteid, u8* data, u8 dmgPal);

bool lineCompleted[144];
typedef struct {
    u8 bgPaletteData[0x40] ALIGN(4);
    u8 sprPaletteData[0x40] ALIGN(4);
    bool modified;
    bool mapsModified;
    u8 hofs;
    u8 vofs;
    u8 winX;
    u8 winY;
    u8 winPosY;
    u8 winOn;
    u16 bgColor0Cnt;
    u16 bgCnt;
    u16 bgOverlayCnt;
    u16 bgAllCnt;
    u16 winColor0Cnt;   // Contains color 0 only
    u16 winCnt;         // Contains colors 1-3
    u16 winOverlayCnt;  // Contains colors 1-3, only for 'priority' tiles
    u16 winAllCnt;      // Contains colors 0-3. Used when available layers are limited.
    u8 bgMap,winMap;
    bool spritesOn;
    bool tileSigned;
    u8 bgPal;
    u8 sprPal[2];
    bool bgPalettesModified;
    bool sprPalettesModified;
    bool spritesModified;
    u8 spriteData[0xa0];
    int tallSprites;
} ScanlineStruct;

#ifdef GAMEYOB_STAGE_VIDEO_ACTIVE
ScanlineStruct scanlineBuffers[3][144];
#else
ScanlineStruct scanlineBuffers[2][144];
#endif
static GbFrameSlots frameSlots;
static_assert(sizeof(scanlineBuffers[0]) + sizeof(GbStagedAssets) <=
              150 * 1024, "Video staging exceeds the 150 KiB RAM budget");

#ifdef GAMEYOB_STAGE_VIDEO_EXPERIMENT
static GbStagedAssets stagedAssets __attribute__((aligned(32)));
static bool stageCalibrationEligible = false;
static unsigned stageAdmittedBoundLines = 0;
#ifdef GAMEYOB_STAGE_VIDEO_ACTIVE
static bool stagedRendererActive = false;
static unsigned stagedDirty = 0;
static uint8_t stageFaultCode = GB_STAGE_FAULT_NONE;
static uint32_t stageStagedEntries = 0;
static uint32_t stagePresentedFrames = 0;
static uint32_t stageDeferredForCallbacks = 0;
static uint32_t stageLastEarlyPollHostFrame = 0;
static uint32_t stageEarlyPollSerial = 0;
static uint32_t stageReadySinceHostFrame = 0;
static bool stageEarlyPollSeen = false;
static uint16_t stageLastCopyEndVcount = 0;
static bool readyScreenDisabled = false;
static uint32_t readyGuestFrame = 0;
static u8 readySgbMap[18 * 20];
static u8 displaySgbMap[18 * 20];
static int readyTilePriority[2];
static int displayTilePriority[2];

static void stageCompletedVideoFrame();
#endif
#endif

static int visibleTilePriority(int mapIndex) {
#ifdef GAMEYOB_STAGE_VIDEO_ACTIVE
    if (stagedRendererActive)
        return displayTilePriority[mapIndex];
#endif
    return usingTilePriority[mapIndex];
}

static int visibleSgbPalette(int index) {
#ifdef GAMEYOB_STAGE_VIDEO_ACTIVE
    if (stagedRendererActive)
        return displaySgbMap[index] & 3;
#endif
    return gameboy->sgbMap[index] & 3;
}

ScanlineStruct *drawingState = scanlineBuffers[0];
ScanlineStruct *renderingState = scanlineBuffers[1];

#ifdef GAMEYOB_VIDEO_TRACE
static VideoFrameTraceRing<256> videoTrace;
static uint32_t publishedGuestFrame = 0;

static void traceVideoEvent(VideoFrameEventType type, unsigned line) {
    // Take the source fields and append one entry as a single brief snapshot.
    const int previousIme = REG_IME;
    REG_IME = 0;
    __asm__ volatile("" ::: "memory");
    VideoFrameEvent event = {};
    event.hostFrame = dsFrameCounter;
    event.guestFrame = gameboy ? gameboy->gameboyFrameCounter : 0;
    event.publishedFrame = publishedGuestFrame;
    event.captureControl = REG_DISPCAPCNT;
    event.displayControlMain = REG_DISPCNT;
    event.displayControlSub = REG_DISPCNT_SUB;
    event.physicalLine = line;
    event.type = type;
    event.drawingBuffer = drawingState == scanlineBuffers[0] ? 0 :
                          drawingState == scanlineBuffers[1] ? 1 : 2;
    event.renderingBuffer = renderingState == scanlineBuffers[0] ? 0 :
                            renderingState == scanlineBuffers[1] ? 1 : 2;
    event.vramC = VRAM_C_CR;
    event.vramD = VRAM_D_CR;
    event.transferReady = sharedData->scaleTransferReady;
    event.scalingMode = scaleMode;
    event.filterMode = scaleFilter;
    event.fastForward = fastForwardMode || fastForwardKey;
    event.gbMode = gameboy ? gameboy->gbMode : 0;
    event.sgbMode = gameboy && gameboy->sgbMode;
    event.gfxMask = gfxMask;
    event.tileQueueLength = changedTileQueueLength + changedTileInFrameQueueLength;
    event.mapQueueLength = changedMapQueueLength[0] + changedMapQueueLength[1];

    // The producer runs in both foreground and display IRQ context. There is
    // no allocation or I/O here, and the interrupt exclusion is short.
    videoTrace.record(event);
    __asm__ volatile("" ::: "memory");
    REG_IME = previousIme;
}

unsigned readVideoFrameTrace(VideoFrameEvent* output, unsigned capacity) {
    if (!output)
        return 0;
    unsigned count = 0;
    while (count < capacity) {
        const int previousIme = REG_IME;
        REG_IME = 0;
        __asm__ volatile("" ::: "memory");
        const bool available = videoTrace.pop(&output[count]);
        __asm__ volatile("" ::: "memory");
        REG_IME = previousIme;
        if (!available)
            break;
        ++count;
    }
    return count;
}

uint32_t videoFrameTraceOverwritten() {
    const int previousIme = REG_IME;
    REG_IME = 0;
    __asm__ volatile("" ::: "memory");
    const uint32_t count = videoTrace.overwritten();
    __asm__ volatile("" ::: "memory");
    REG_IME = previousIme;
    return count;
}

void freezeVideoFrameTrace() {
    const int previousIme = REG_IME;
    REG_IME = 0;
    __asm__ volatile("" ::: "memory");
    videoTrace.freeze();
    __asm__ volatile("" ::: "memory");
    REG_IME = previousIme;
}

void resumeVideoFrameTrace() {
    const int previousIme = REG_IME;
    REG_IME = 0;
    __asm__ volatile("" ::: "memory");
    videoTrace.resume();
    __asm__ volatile("" ::: "memory");
    REG_IME = previousIme;
}
#define TRACE_VIDEO(type, line) traceVideoEvent((type), (line))
#else
#define TRACE_VIDEO(type, line) ((void)0)
#endif

typedef struct
{
    u16 attr0;
    u16 attr1;
    u16 attr2;
    u16 affine_data;
} spriteEntry;

#define sprites ((spriteEntry*)OAM)

#define BG_CNT(x) (*((vu16*)0x4000008+(x)))
#define BG_HOFS(x) (*((vu16*)0x4000010+(x)*2))
#define BG_VOFS(x) (*((vu16*)0x4000012+(x)*2))

#ifdef GAMEYOB_HBLANK_ANOMALY_TRACE
static HBlankAnomalyRing<64> hblankAnomalies;
static uint32_t hblankPublishedGuestFrame = 0;
static bool hblankPreviousLineRetried = false;

unsigned readHBlankAnomalyTrace(HBlankAnomalyEvent* output,
                                unsigned capacity) {
    if (!output)
        return 0;
    unsigned count = 0;
    while (count < capacity) {
        const int previousIme = REG_IME;
        REG_IME = 0;
        __asm__ volatile("" ::: "memory");
        const bool available = hblankAnomalies.pop(&output[count]);
        __asm__ volatile("" ::: "memory");
        REG_IME = previousIme;
        if (!available)
            break;
        ++count;
    }
    return count;
}

uint32_t hblankAnomalyTraceOverwritten() {
    const int previousIme = REG_IME;
    REG_IME = 0;
    __asm__ volatile("" ::: "memory");
    const uint32_t count = hblankAnomalies.overwritten();
    __asm__ volatile("" ::: "memory");
    REG_IME = previousIme;
    return count;
}

void freezeHBlankAnomalyTrace() {
    const int previousIme = REG_IME;
    REG_IME = 0;
    __asm__ volatile("" ::: "memory");
    hblankAnomalies.freeze();
    __asm__ volatile("" ::: "memory");
    REG_IME = previousIme;
}

void resumeHBlankAnomalyTrace() {
    const int previousIme = REG_IME;
    REG_IME = 0;
    __asm__ volatile("" ::: "memory");
    hblankAnomalies.resume();
    __asm__ volatile("" ::: "memory");
    REG_IME = previousIme;
}

void clearHBlankAnomalyTrace() {
    const int previousIme = REG_IME;
    REG_IME = 0;
    __asm__ volatile("" ::: "memory");
    hblankAnomalies.clear();
    __asm__ volatile("" ::: "memory");
    REG_IME = previousIme;
}

static void recordHBlankAnomaly(unsigned entryVcount, unsigned exitVcount,
                                unsigned dispstat, unsigned requestedLine,
                                uint8_t flags) {
    HBlankAnomalyEvent event = {};
    event.hostFrame = dsFrameCounter;
    event.guestFrame = gameboy ? gameboy->gameboyFrameCounter : 0;
    event.publishedGuestFrame = hblankPublishedGuestFrame;
    event.entryVcount = entryVcount;
    event.exitVcount = exitVcount;
    event.requestedPhysicalLine = requestedLine;
    event.guestLine = (int)requestedLine - screenOffsY;
    event.dispstat = dispstat;
    event.bg0cnt = REG_BG0CNT;
    event.winIn = WIN_IN;
    event.bgPalette0 = BG_PALETTE[0];
    event.spritePalette0 = SPRITE_PALETTE[0];
    event.firstGuestObjAttr0 = sprites[firstGbSprite].attr0;
    event.flags = flags;
    event.drawingBuffer = frameSlots.displayed();
    event.screenDisabled = screenDisabled;
    event.fastForward = fastForwardMode || fastForwardKey;
    if (event.guestLine >= 0 && event.guestLine < 144) {
        const ScanlineStruct& state = drawingState[event.guestLine];
        event.modified = state.modified;
        event.mapsModified = state.mapsModified;
        event.bgPalettesModified = state.bgPalettesModified;
        event.sprPalettesModified = state.sprPalettesModified;
        event.spritesModified = state.spritesModified;
    }
    hblankAnomalies.record(event);
}
#endif

// The graphics are drawn with the DS's native hardware.
// Games tend to modify the graphics in the middle of being drawn.
// These changes are recorded and applied during DS hblank.

void drawLine(int gbLine);

void drawLine(int gbLine) {
    if (gbGraphicsDisabled || hblankDisabled)
        return;

    ScanlineStruct *state = &drawingState[gbLine];

    if (screenDisabled) {
        REG_DISPCNT &= ~DISPLAY_SPR_ACTIVE;
        REG_BG0CNT = BG_MAP_BASE(off_map_base);
        if (loadedBorderType)
            WIN_IN |= 7<<8;
        else
            WIN_IN |= 15<<8;
        return;
    }
    if (state->mapsModified) {
        if (state->spritesOn)
            REG_DISPCNT |= DISPLAY_SPR_ACTIVE;
        else
            REG_DISPCNT &= ~DISPLAY_SPR_ACTIVE;

        const bool dmg = gameboy->gbMode == GB;
        const bool useWin = state->winOn && !windowDisabled;
        int layer = 0;
        int bgLayers,winLayers;
        if (useWin) {
            if (state->winX > 7) {
                if (dmg || loadedBorderType == BORDER_NONE) {
                    winLayers = 2;
                    bgLayers = 2;
                }
                else {
                    if (visibleTilePriority(state->bgMap)) {
                        winLayers = 1;
                        bgLayers = 2;
                    }
                    else if (visibleTilePriority(state->winMap)) {
                        winLayers = 2;
                        bgLayers = 1;
                    }
                    else {
                        winLayers = 1;
                        bgLayers = 2;
                    }
                }
            }
            else {
                winLayers = 3;
                bgLayers = 0;
            }
        }
        else {
            winLayers = 0;
            bgLayers = 3;
            if (!dmg) {
                WIN0_X0 = screenOffsX+160;
                WIN0_Y0 = screenOffsY;
            }
        }
        if (!dmg)
            WIN_IN |= 15<<8;

        if (winLayers != 0) {
            int whofs = -(state->winX-7)-screenOffsX;
            int wvofs = -(gbLine-state->winPosY)-screenOffsY;
            if (dmg) {
                // In GB mode, BG and Window share the backdrop color.
                // So they don't need their own dedicated layers.
                BG_CNT(layer) = state->winCnt;
                BG_HOFS(layer) = whofs;
                BG_VOFS(layer++) = wvofs;
            }
            else if (winLayers == 1) {
                BG_CNT(layer) = state->winAllCnt;
                BG_HOFS(layer) = whofs;
                BG_VOFS(layer++) = wvofs;
            }
            else if (winLayers == 2) {
                if (visibleTilePriority(state->winMap)) {
                    // Apply tile priority bit.
                    BG_CNT(layer) = state->winAllCnt;
                    BG_HOFS(layer) = whofs;
                    BG_VOFS(layer++) = wvofs;
                    BG_CNT(layer) = state->winOverlayCnt;
                    BG_HOFS(layer) = whofs;
                    BG_VOFS(layer++) = wvofs;
                }
                else {
                    // Apply sprite priority bit.
                    BG_CNT(layer) = state->winColor0Cnt;
                    BG_HOFS(layer) = whofs;
                    BG_VOFS(layer++) = wvofs;
                    BG_CNT(layer) = state->winCnt;
                    BG_HOFS(layer) = whofs;
                    BG_VOFS(layer++) = wvofs;
                }
            }
            else { // winLayers == 3
                // Apply both tile and sprite priority bits.
                BG_CNT(layer) = state->winColor0Cnt;
                BG_HOFS(layer) = whofs;
                BG_VOFS(layer++) = wvofs;
                BG_CNT(layer) = state->winCnt;
                BG_HOFS(layer) = whofs;
                BG_VOFS(layer++) = wvofs;
                BG_CNT(layer) = state->winOverlayCnt;
                BG_HOFS(layer) = whofs;
                BG_VOFS(layer++) = wvofs;
            }

            if (!dmg) {
                if (state->winX <= 7)
                    WIN0_X0 = screenOffsX;
                else
                    WIN0_X0 = state->winX-7+screenOffsX;
                WIN_IN &= ~15;
                for (int i=0; i<layer; i++) {
                    WIN_IN &= ~(1<<(8+i));
                    WIN_IN |= 1<<i;
                }
            }
        }
        if (bgLayers != 0) {
            int hofs = state->hofs-screenOffsX;
            int vofs = state->vofs-screenOffsY;
            if (dmg) {
                BG_CNT(layer) = state->bgCnt;
                BG_HOFS(layer) = hofs;
                BG_VOFS(layer++) = vofs;
            }
            else {
                if (bgLayers >= 3) {
                    BG_CNT(layer) = state->bgColor0Cnt;
                    BG_HOFS(layer) = hofs;
                    BG_VOFS(layer++) = vofs;
                    BG_CNT(layer) = state->bgCnt;
                    BG_HOFS(layer) = hofs;
                    BG_VOFS(layer++) = vofs;
                    BG_CNT(layer) = state->bgOverlayCnt;
                    BG_HOFS(layer) = hofs;
                    BG_VOFS(layer++) = vofs;
                }
                else if (bgLayers == 2) { // not enough for both priority bits.
                    if (visibleTilePriority(state->bgMap)) {
                        // Apply tile priority bit.
                        BG_CNT(layer) = state->bgAllCnt;
                        BG_HOFS(layer) = hofs;
                        BG_VOFS(layer++) = vofs;
                        BG_CNT(layer) = state->bgOverlayCnt;
                        BG_HOFS(layer) = hofs;
                        BG_VOFS(layer++) = vofs;
                    }
                    else {
                        // Apply sprite priority bit.
                        BG_CNT(layer) = state->bgColor0Cnt;
                        BG_HOFS(layer) = hofs;
                        BG_VOFS(layer++) = vofs;
                        BG_CNT(layer) = state->bgCnt;
                        BG_HOFS(layer) = hofs;
                        BG_VOFS(layer++) = vofs;
                    }
                }
                else { // bgLayers == 1
                    BG_CNT(layer) = state->bgAllCnt;
                    BG_HOFS(layer) = hofs;
                    BG_VOFS(layer++) = vofs;
                }
            }
        }
        if (dmg) {
            // This layer provides the backdrop for both BG and Window.
            BG_CNT(layer) = state->winColor0Cnt;
            BG_HOFS(layer) = 0;
            BG_VOFS(layer) = 0;

            // DMG/SGB: a full-width window replaces BG0's source. Keep both
            // DS windows on BG0 + color zero (BG1), even across a late IRQ.
            // Only a horizontal split needs BG0/BG1 with BG2 as color zero.
            const bool split = useWin && state->winX > 7;
            WIN0_X0 = split ? screenOffsX + state->winX - 7 : screenOffsX + 160;
            WIN_IN = (WIN_IN & ~0x0f0f) | (split ? 0x0605 : 0x0303);
        }
        else {
            while (layer < 4) {
                WIN_IN &= ~((1<<layer)<<8);
                WIN_IN &= ~(1<<layer++);
            }
        }
    }

    if (state->bgPalettesModified) {
        if (gameboy->gbMode == CGB) {
            for (int i=0; i<8; i++)
                updateBgPalette_GBC(i, state->bgPaletteData);
        }
        else {
            for (int i=0; i<4; i++) {
                updateBgPalette(i, state->bgPaletteData, state->bgPal);
            }
        }
    }
    if (state->sprPalettesModified) {
        if (gameboy->gbMode == GB) {
            for (int i=0; i<4; i++) {
                updateSprPalette(i, state->sprPaletteData, state->sprPal[0]);
                updateSprPalette(i+4, state->sprPaletteData, state->sprPal[1]);
            }
        }
        else {
            for (int i=0; i<8; i++) {
                updateSprPalette(i, state->sprPaletteData, 0);
            }
        }
    }

    if (state->spritesModified)
        drawSprites(state->spriteData, state->tallSprites);
}

void doHBlank(int line);

void doHBlank(int line) {
    if (line >= 192)
        return;
#ifdef GAMEYOB_VIDEO_TRACE
#ifndef GAMEYOB_VIDEO_PUBLICATION_ONLY
    if (line >= screenOffsY && line < screenOffsY + 144 &&
            ((line - screenOffsY) & 7) == 0)
        TRACE_VIDEO(VIDEO_HOST_LINE, line);
#endif
#endif
    if ((isFileChooserOn() || isMenuOn()) && line%8 == 0) {
        // Change the backdrop color for a certain row.
        // This is used in the file selection menu.
        if (line/8 == consoleSelectedRow)
            setBackdropColorSub(RGB15(0,0,31));
        else
            setBackdropColorSub(RGB15(0,0,0));
    }

    int gbLine = line-screenOffsY;

    if (gbLine >= 144 || gbLine <= 0)
        return;

    if (drawingState[gbLine-1].modified && !lineCompleted[gbLine-1]) {
#ifdef GAMEYOB_HBLANK_ANOMALY_TRACE
        hblankPreviousLineRetried = true;
#endif
        drawLine(gbLine-1);
    }

    if (!drawingState[gbLine].modified)
        return;

    lineCompleted[gbLine] = true;

    drawLine(gbLine);
}

void hblankHandler();

void hblankHandler()
{
#ifdef GAMEYOB_HBLANK_ANOMALY_TRACE
    const unsigned entryVcount = REG_VCOUNT;
    const unsigned dispstat = REG_DISPSTAT;
    int line = entryVcount + 1;
    if ((dispstat & 3) != 2)
        line--;
    hblankPreviousLineRetried = false;
    doHBlank(line);
    if (line >= screenOffsY && line <= screenOffsY + 144) {
        const unsigned exitVcount = REG_VCOUNT;
        const uint8_t flags = hblankAnomalyFlags(
            entryVcount, exitVcount, dispstat, hblankPreviousLineRetried);
        if (flags)
            recordHBlankAnomaly(entryVcount, exitVcount, dispstat, line,
                                flags);
    }
#else
    int line = REG_VCOUNT+1;
    if ((REG_DISPSTAT&3) != 2)
        line--;
    doHBlank(line);
#endif
}

static VBlankTaskQueue<64> vblankTasks;
static volatile bool vblankTaskOverflow = false;
#ifdef GAMEYOB_STAGE_VIDEO_EXPERIMENT
static volatile bool videoCommitInProgress = false;
#endif

void doAtVBlank(void (*func)(void)) {
    // A foreground enqueue may be interrupted by VBlank. This short section
    // protects only the queue metadata, never a callback or VRAM transfer.
    const int previousIme = REG_IME;
    REG_IME = 0;
    __asm__ volatile("" ::: "memory");
    if (!vblankTasks.enqueue(func))
        vblankTaskOverflow = true;
    __asm__ volatile("" ::: "memory");
    REG_IME = previousIme;
}


// Triggered on line 235, middle of vblank
void vcountHandler() {
    // These vram banks may have been allocated to arm7 for scaling stuff.
    vramSetBankC(VRAM_C_SUB_BG);
    if (sharedData->scalingOn)
        vramSetBankD(VRAM_D_LCD);
#ifndef GAMEYOB_VIDEO_PUBLICATION_ONLY
    TRACE_VIDEO(VIDEO_VRAM_DISPLAY, 235);
#endif

    // Do hblank stuff for the very top line (physical line 0)
    doHBlank(0);
    if (gbGraphicsDisabled)
        return;
    // Draw the first gameboy line early (physical line 24)
    if (drawingState[0].modified)
        drawLine(0);
    lineCompleted[0] = true;
}


bool filterFlip=false;
void vblankHandler()
{
    if (sharedData->scalingOn) {
        // Leave the DMA copying for arm7.
        //dmaCopyWordsAsynch(0, (u16*)0x06860000+24*256, (u16*)0x06200000, 144*256*2);
        vramSetBankD(VRAM_D_ARM7_0x06000000);
        vramSetBankC(VRAM_C_ARM7_0x06020000);
        sharedData->scaleTransferReady = true;

        // Capture the main display into vram bank D
        REG_DISPCAPCNT = 15 | 3<<16 | 0<<18 | 3<<20 | 0<<29 | 1<<31;
    }
    didVblank = true;
    dsFrameCounter = dsFrameCounter + 1;
    TRACE_VIDEO(VIDEO_HOST_VBLANK, 192);
#ifndef GAMEYOB_VIDEO_PUBLICATION_ONLY
    if (sharedData->scalingOn)
        TRACE_VIDEO(VIDEO_VRAM_ARM7, 192);
#endif

    memset(lineCompleted, 0, sizeof(lineCompleted));
    if (scaleFilter == 1) {
        if (filterFlip) {
            REG_BG2X_SUB = SCALE_BGX - (1<<5);
            REG_BG2Y_SUB = SCALE_BGY - (1<<5);
            REG_BG3X_SUB = SCALE_BGX + (1<<5);
            REG_BG3Y_SUB = SCALE_BGY + (1<<5);
        }
        else {
            REG_BG2X_SUB = SCALE_BGX - (1<<5);
            REG_BG2Y_SUB = SCALE_BGY + (1<<5);
            REG_BG3X_SUB = SCALE_BGX + (1<<5);
            REG_BG3Y_SUB = SCALE_BGY - (1<<5);
        }
        filterFlip = !filterFlip;
    }

#ifdef GAMEYOB_STAGE_VIDEO_EXPERIMENT
    if (!videoCommitInProgress) {
#endif
        const VBlankTaskQueue<64>::Batch tasks = vblankTasks.beginDrain();
        for (unsigned i=0; i<tasks.count; i++) {
            tasks.tasks[i]();
        }
#ifdef GAMEYOB_STAGE_VIDEO_EXPERIMENT
    }
#endif
}

// This just sets up the background
void loadSGBBorder() {
    loadedBorderType = BORDER_SGB;
    videoBgDisable(3);
    WIN_OUT = 1<<3;
    REG_DISPCNT &= ~7; // Mode 0
    REG_BG3CNT = BG_MAP_BASE(border_map_base) | BG_TILE_BASE(12);
    REG_BG3HOFS = 0;
    REG_BG3VOFS = -(screenOffsY-40);
    videoBgEnable(3);
}


void initGFX()
{
    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankB(VRAM_B_MAIN_BG);
    vramSetBankE(VRAM_E_MAIN_SPRITE);

    REG_DISPSTAT &= 0xFF;
    REG_DISPSTAT |= 235<<8;     // Set line 235 for vcount

    gbGraphicsDisabled = true;

    irqEnable(IRQ_VCOUNT);
    irqEnable(IRQ_HBLANK);
    irqEnable(IRQ_VBLANK);
    irqSet(IRQ_VCOUNT, &vcountHandler);
    irqSet(IRQ_HBLANK, &hblankHandler);
    irqSet(IRQ_VBLANK, &vblankHandler);

    if (gbsMode) {
        gbGraphicsDisabled = true;
        return;
    }

    // Tile for "color0 maps", which contain only the gameboy's color 0.
    for (int i=0; i<16; i++) {
        BG_GFX[i] = 1 | (1<<4) | (1<<8) | (1<<12);
    }

    // Initialize the "off map", for when the gameboy screen is disabled.
    // Uses the "color0 map" tile because, why not.
    for (int i=0; i<32*32; i++) {
        offMap[i] = 15<<12;
    }
    // Off map palette
    BG_PALETTE[OFF_MAP_PALETTE_INDEX] = RGB15(31,31,31);

    for (int i=0; i<128; i++)
        sprites[i].attr0 = ATTR0_DISABLED;

    gbGraphicsDisabled = true;
    swiWaitForVBlank();

    WIN_IN = (1<<4) | (1<<12) | 1;
    WIN_OUT = 1<<3;
    WIN1_X0 = screenOffsX;
    WIN1_X1 = screenOffsX+160;
    WIN1_Y0 = screenOffsY;
    WIN1_Y1 = screenOffsY+144;
    WIN0_X0 = screenOffsX;
    WIN0_Y0 = screenOffsY;
    WIN0_X1 = screenOffsX+160;
    WIN0_Y1 = screenOffsY+144;

    int mode = (loadedBorderType == BORDER_CUSTOM ? MODE_3_2D : MODE_0_2D);
    videoSetMode(mode | DISPLAY_BG0_ACTIVE | DISPLAY_BG1_ACTIVE | DISPLAY_BG2_ACTIVE | DISPLAY_BG3_ACTIVE |
            DISPLAY_WIN0_ON | DISPLAY_WIN1_ON | DISPLAY_SPR_1D);
    if (sharedData->scalingOn)
        REG_DISPCNT &= ~(3<<16); // Main display is disabled when scaling is on

    for (int i=0; i<144; i++) {
        scanlineBuffers[0][i].modified = false;
        scanlineBuffers[1][i].modified = false;
#ifdef GAMEYOB_STAGE_VIDEO_ACTIVE
        scanlineBuffers[2][i].modified = false;
#endif
    }
    gbGraphicsDisabled = false;

    checkBorder();
    refreshGFX();
}

void refreshGFX() {
#ifdef GAMEYOB_HBLANK_ANOMALY_TRACE
    hblankPublishedGuestFrame = gameboy ? gameboy->gameboyFrameCounter : 0;
#endif
#ifdef GAMEYOB_STAGE_VIDEO_ACTIVE
    stagedRendererActive = false;
    stagedDirty = 0;
    frameSlots = GbFrameSlots();
    drawingState = scanlineBuffers[frameSlots.displayed()];
    renderingState = scanlineBuffers[frameSlots.producer()];
#endif
    for (int i=0; i<0x180; i++) {
        drawTile(i, 0);
        drawTile(i, 1);
    }
    for (int i=0; i<0x400; i++) {
        updateTileMap(0, i);
        updateTileMap(1, i);
    }
    changedMapQueueLength[0] = 0;
    changedMapQueueLength[1] = 0;
    changedTileQueueLength = 0;
    changedTileInFrameQueueLength = 0;
    memset(changedTile, 0, sizeof(changedTile));
    memset(changedTileInFrame, 0, sizeof(changedTileInFrame));

    lastScreenDisabled = !(gameboy->ioRam[0x40] & 0x80);
    screenDisabled = lastScreenDisabled;
    winPosY = -1;

    gfxMask = 0;

    usingTilePriority[0] = 0;
    usingTilePriority[1] = 0;
    for (int i=0x1800; i<0x1c00; i++) {
        if (gameboy->vram[1][i] & 0x80)
            usingTilePriority[0]++;
    }
    for (int i=0x1c00; i<0x2000; i++) {
        if (gameboy->vram[1][i] & 0x80)
            usingTilePriority[1]++;
    }
}

void clearGFX() {
    gbGraphicsDisabled = true;
    for (int i=0; i<(loadedBorderType?3:4); i++)
        videoBgDisable(i);
    REG_DISPCNT &= ~DISPLAY_SPR_ACTIVE;

    // Blacken the screen.
    if (loadedBorderType) {
        // Make it white if there's a border loaded.
        // I could use the backdrop, but that messes with SGB borders.
        BG_PALETTE[OFF_MAP_PALETTE_INDEX] = RGB15(31,31,31);
    }
    else {
        // Otherwise make it black.
        BG_PALETTE[OFF_MAP_PALETTE_INDEX] = RGB15(0,0,0);
    }
    BG_CNT(0) = BG_MAP_BASE(off_map_base) | 3;
    videoBgEnable(0);
}

void resetSgbBorder() {
    sgbBorderLoaded = false;
    gfxMask = 0;

    // BG3 is dedicated to SGB/custom borders in the unscaled DS renderer.
    // Disable it before clearing its SGB resources so a previous cartridge's
    // map cannot remain visible while the next ROM is being read from SD.
    if (loadedBorderType == BORDER_SGB) {
        loadedBorderType = BORDER_NONE;
        videoBgDisable(3);
        WIN_OUT = 0;
        REG_DISPCNT &= ~7;
        BG_PALETTE[0] = BACKDROP_COLOUR;
    }

    memset(borderMap, 0, 32 * 32 * sizeof(*borderMap));
    memset(BG_GFX + 0x18000, 0, 256 * 32);
    memset(BG_PALETTE + 8 * 16, 0, 4 * 16 * sizeof(u16));

    // Re-evaluate custom-border settings after removing only the
    // cartridge-owned SGB border.
    checkBorder();
}

// SGB palettes can't quite be perfect because SGB doesn't (necessarily) align 
// palettes with tiles. Mostly problematic with scrolling around status bars.  
// Bars on the bottom are favored by this code.
static void refreshSgbPaletteTo(const GbMapTargets& targets,
                                const ScanlineStruct* source) {
    int winMap=0,bgMap=0;
    bool winJustDisabled = false;
    bool winOn=0;
    int hofs=0,vofs=0,winX=0,winY=0;

    for (int y=0; y<18; y++) {
        winJustDisabled = false;
        for (int yPix=y*8-7; yPix<=y*8; yPix++) {
            if (yPix >= 0 && source[yPix].modified && source[yPix].mapsModified) {
                if (!winJustDisabled)
                    winJustDisabled = winOn && (!source[yPix].winOn);
                winOn = source[yPix].winOn;
                winX = source[yPix].winX;
                winY = source[yPix].winY;
                hofs = source[yPix].hofs;
                vofs = source[yPix].vofs;
                winMap = source[yPix].winMap;
                bgMap = source[yPix].bgMap;
            }
        }
        for (int x=0; x<20; x++) {
            int palette = gameboy->sgbMap[y*20+x]&3;

            // BACKGROUND
            int yLoop = (y == 0 || winJustDisabled ? 2 : 1); // Give vertical tile -1 tile 0's palette as it's scrolling in
            int xLoop = (x == 19 ? 2 : 1); // Give horizontal tile 20 tile 19's palette, as it's scrolling in
            while (yLoop-- > 0) {
                for (int j=0; j<xLoop; j++) {
                    int realx = (((x+j)*8+hofs)&0xff)/8;
                    int realy = (((y-yLoop)*8+vofs+7)&0xff)/8;
                    int i = realy*32+realx;
                    remapSgbMapPalette(targets.normal[bgMap], i, palette);
                }
            }

            // WINDOW
            if (winOn) {
                yLoop = (y == 17 ? 2 : 1); // Give vertical tile 19 tile 18's palette as it's scrolling in
                xLoop = (x == 19 ? 2 : 1); // x is treated the same as the background

                while (yLoop-- > 0) {
                    for (int j=0; j<xLoop; j++) {
                        int realx = ((x+j)*8-(winX-7))/8;
                        int realy = ((y+yLoop)*8-winY)/8;

                        if (realx >= 0 && realy >= 0 && realx < 32 && realy < 32) {
                            int i = realy*32+realx;
                            remapSgbMapPalette(targets.normal[winMap], i, palette);
                        }
                    }
                }
            }
        }
    }
}

void refreshSgbPalette() {
    refreshSgbPaletteTo(liveGbMapTargets(), drawingState);
}

void displayIcon(int iconid) {
    const u16* gfx;
    const u16* pal;
    int len = printerIconTilesLen; // Should always be the same

    switch(iconid) {
        case ICON_NULL:
            sprites[0].attr0 = ATTR0_DISABLED;
            return;
        case ICON_PRINTER:
            gfx = printerIconTiles;
            pal = printerIconPal;
            break;
        default:
            return;
    }

    dmaCopy(gfx, SPRITE_GFX+0x200*16, len);
    dmaCopy(pal, SPRITE_PALETTE+15*16, 16*2);

    sprites[0].attr0 = screenOffsY;
    sprites[0].attr1 = (screenOffsX + 160-32) | ATTR1_SIZE_32;
    sprites[0].attr2 = 0x200 | ATTR2_PALETTE(15);
}


void selectBorder() {
    muteSND();

    if (borderChooserState.directory == "/") {
        char dest[MAX_FILENAME_LEN];
        strncpy(dest, borderPath, sizeof(dest) - 1);
        dest[sizeof(dest) - 1] = '\0';
        char* slash = strrchr(dest, '/');
        if (slash) {
            setFileChooserMatchFile(slash + 1);
            slash[1] = '\0';
            borderChooserState.directory = dest;
        }
    }
    loadFileChooserState(&borderChooserState);

    const char* extensions[] = {"bmp"};
    char* filename = startFileChooser(extensions, 1, false, true);
    if (filename != NULL) {
        char cwd[MAX_FILENAME_LEN];
        fs_getcwd(cwd, sizeof(cwd));
        const size_t length = strlen(cwd);
        const bool addSlash = length && cwd[length - 1] != '/';
        if (length && length + addSlash + strlen(filename) < sizeof(borderPath)) {
            memcpy(borderPath, cwd, length);
            if (addSlash)
                borderPath[length] = '/';
            strcpy(borderPath + length + addSlash, filename);
            borderPathExists = true; // A previous missing file is not this selection.
            loadedBorderType = BORDER_NONE; // Force reload
            checkBorder();
        }
        free(filename);
    }

    saveFileChooserState(&borderChooserState);
    loadFileChooserState(&romChooserState);

    unmuteSND();
}


int loadBorder(const char* filename) {
    if (!borderPathExists)
        return 1;

    FILE* file = fopen(filename, "rb");
    if (file == NULL) {
        printLog("Error opening border.\n");
        borderPathExists = false;
        return 1;
    }

    // Read the bitmap offset from the file header, not the DIB header size.
    // Refuse truncated data before displaying any part of the border.
    u8 header[54];
    if (fread(header, 1, sizeof(header), file) != sizeof(header) ||
            header[0] != 'B' || header[1] != 'M') {
        fclose(file);
        return 1;
    }
    auto field = [&header](int pos) {
        u32 value;
        memcpy(&value, header + pos, sizeof(value));
        return value;
    };
    const u32 pixelStart = field(10);
    if (pixelStart < sizeof(header) || pixelStart > 0x7fffffff ||
            field(14) < 40 || field(14) > pixelStart - 14 ||
            field(18) != 256 || field(22) != 192 ||
            field(26) != (16u << 16 | 1u) ||
            (field(30) != 0 && field(30) != 3)) {
        fclose(file);
        return 1;
    }
    unsigned greenShift = 0; // BI_RGB is RGB555; BI_BITFIELDS can also be RGB565.
    if (field(30) == 3) {
        u32 masks[3];
        if (pixelStart < 66 || fread(masks, sizeof(masks), 1, file) != 1 ||
                masks[2] != 0x001f ||
                !((masks[0] == 0x7c00 && masks[1] == 0x03e0) ||
                  (masks[0] == 0xf800 && masks[1] == 0x07e0))) {
            fclose(file);
            return 1;
        }
        greenShift = masks[1] == 0x07e0;
    }
    if (fseek(file, pixelStart, SEEK_SET) != 0) {
        fclose(file);
        return 1;
    }
    vramSetBankD(VRAM_D_MAIN_BG_0x06040000);
    for (int y = 191; y >= 0; --y) {
        u16 buffer[256];
        if (fread(buffer, sizeof(u16), 256, file) != 256) {
            fclose(file);
            return 1;
        }
        for (int x = 0; x < 256; ++x) {
            if (y >= 24 && y < 168 && x >= 48 && x < 208)
                continue;
            const u16 val = buffer[x];
            const u16 rg = val >> greenShift;
            BG_GFX[0x20000 + y * 256 + x] = ((rg >> 10) & 31) |
                (rg & (31 << 5)) | ((val & 31) << 10) | BIT(15);
        }
    }

    fclose(file);

    return 0;
}

void checkBorder() {
    if (gbGraphicsDisabled)
        return;

    int lastBorderType = loadedBorderType;
    int nextBorderType = BORDER_NONE;

    if (sgbBorderLoaded && sgbBordersEnabled) {
        nextBorderType = BORDER_SGB;
    }

    if (customBordersEnabled && scaleMode == 0 && nextBorderType == BORDER_NONE) {
        nextBorderType = BORDER_CUSTOM;
    }

end:
    /*
       if (loadedBorderType == nextBorderType)
       return;
       */
    loadedBorderType = nextBorderType;

    if (nextBorderType == BORDER_NONE) {
        videoBgDisable(3);
        WIN_OUT = 0;
        REG_DISPCNT &= ~7; // Mode 0
        BG_PALETTE[0] = BACKDROP_COLOUR; // Reset backdrop (SGB borders use the backdrop)
    }
    else {
        WIN_OUT = 1<<3;
        if (nextBorderType == BORDER_SGB) {
            loadSGBBorder();
        }
        else if (nextBorderType == BORDER_CUSTOM) {
            if (lastBorderType != BORDER_CUSTOM) { // Don't reload if it's already loaded
                videoBgDisable(3);
                // Set up background
                REG_DISPCNT &= ~7;
                REG_DISPCNT |= 3; // Mode 3
                REG_BG3CNT = BG_MAP_BASE(16) | BG_BMP16_256x256;
                REG_BG3X = 0;
                REG_BG3Y = 0;
                REG_BG3PA = 1<<8;
                REG_BG3PB = 0;
                REG_BG3PC = 0;
                REG_BG3PD = 1<<8;
                if (loadBorder(borderPath) == 1) {
                    nextBorderType = BORDER_NONE;
                    goto end;
                }
                videoBgEnable(3);
            }
        }
    }
}
// Affine step per screen pixel for the fixed zoom levels, in 8.8 fixed point
// (256/zoom, rounded). 0 for the other scale modes.
static int fixedZoomStep(int mode) {
    switch (mode) {
        case SCALE_1_1: return 233;
        case SCALE_1_2: return 213;
        case SCALE_1_3: return 197;
        case SCALE_1_4: return 183;
        case SCALE_1_5: return 171;
        case SCALE_1_6: return 160;
        default:        return 0;
    }
}

// Screen pixels covered by `size` Game Boy pixels at this step. Samples are
// taken in the middle of each screen pixel, and the scale filter moves them by
// up to 1/8 pixel (1<<5), so the last one must still land inside the picture.
static int zoomedSize(int size, int step) {
    return ((size<<8) - step/2 - (1<<5) - 1)/step + 1;
}

void refreshScaleMode() {
    int BG2PA,BG2PB,BG2PC,BG2PD;

    // VBlank stage 2: border selection and FAT I/O belong to updateScreens.
    if (scaleMode == 0) {
        return;
    }

    videoSetModeSub(MODE_5_2D);
    videoBgDisableSub(0);
    videoBgDisableSub(1);
    bgInitSub(2, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    // The menu highlight may have left the sub backdrop blue.
    setBackdropColorSub(BACKDROP_COLOUR);

    switch(scaleMode) {
        case SCALE_1_1:
        case SCALE_1_2:
        case SCALE_1_3:
        case SCALE_1_4:
        case SCALE_1_5:
        case SCALE_1_6:
            {
                const int step = fixedZoomStep(scaleMode);
                BG2PA = step;
                BG2PB = 0;
                BG2PC = 0;
                BG2PD = step;

                // Size and position of the zoomed picture on the screen.
                const int width = zoomedSize(160, step);
                const int height = zoomedSize(144, step);
                const int left = (256-width)/2;
                int top, bottom;

                // Start half a step in, so the first sample minus the
                // filter's 1/8 pixel is still inside the picture.
                SCALE_BGX = (screenOffsX<<8) - left*step + step/2;
                if (height <= 192) {
                    // x1.1..x1.3: the whole picture fits, centre it.
                    top = (192-height)/2;
                    bottom = top+height;
                    SCALE_BGY = -top*step + step/2;
                }
                else {
                    // x1.4..x1.6: Vertical Pan picks which rows are shown.
                    const int pan = scalePan < 0 ? 0 :
                        scalePan >= SCALE_PAN_STEPS ? SCALE_PAN_STEPS-1 : scalePan;
                    const int hiddenRows = (144<<8) - 192*step;
                    top = 0;
                    bottom = 192;
                    SCALE_BGY = step/2 + hiddenRows*pan/(SCALE_PAN_STEPS-1);
                }

                // Bank C holds only the 144 Game Boy rows, so the rows above
                // and below the picture would show unrelated VRAM. A window
                // limits the bitmaps (and the filter blend) to the picture.
                if (left > 0 || top > 0) {
                    REG_WIN0H_SUB = left<<8 | (left+width);
                    REG_WIN0V_SUB = top<<8 | bottom;
                    REG_WININ_SUB = BIT(2) | BIT(3) | BIT(5);
                    REG_WINOUT_SUB = 0;
                    REG_DISPCNT_SUB |= DISPLAY_WIN0_ON;
                }
                break;
            }
        case SCALE_ASPECT:
            {
                const double scaleFactor = (double)191/144 + 0.125/144;
                BG2PA = (1<<8)/scaleFactor;
                BG2PB = 0;
                BG2PC = 0;
                BG2PD = (1<<8)/scaleFactor;
                int x = (256-160*scaleFactor)/2;
                SCALE_BGX = (1<<8)*(screenOffsX-x/scaleFactor+0.5);
                SCALE_BGY = 1<<7; // 0.5
                break;
            }
        case SCALE_FULL:
            {
                const double scaleFactorX = (double)255/160;
                const double scaleFactorY = (double)191/144 + 0.125/144;
                BG2PA = (1<<8)/(scaleFactorX);
                BG2PB = 0;
                BG2PC = 0;
                BG2PD = (1<<8)/(scaleFactorY);
                SCALE_BGX = (1<<8)*(screenOffsX-(256-160*scaleFactorX)/2/(scaleFactorX) + 0.5);
                SCALE_BGY = 1<<7; // 0.5
            }
            break;
        default:
            return;
    }

    REG_BLDCNT_SUB = 1<<2 | 1<<11 | 1<<6;
    REG_BLDALPHA_SUB = 8 | 8<<8;

    REG_BG2X_SUB = SCALE_BGX;
    REG_BG2Y_SUB = SCALE_BGY;
    REG_BG2PA_SUB = BG2PA;
    REG_BG2PB_SUB = BG2PB;
    REG_BG2PC_SUB = BG2PC;
    REG_BG2PD_SUB = BG2PD;

    if (scaleFilter == 1) {
        REG_BG3X_SUB = SCALE_BGX;
        REG_BG3Y_SUB = SCALE_BGY;
    }
    else {
        REG_BG3X_SUB = SCALE_BGX;
        REG_BG3Y_SUB = SCALE_BGY;
    }
    REG_BG3PA_SUB = BG2PA;
    REG_BG3PB_SUB = BG2PB;
    REG_BG3PC_SUB = BG2PC;
    REG_BG3PD_SUB = BG2PD;
}

void setSgbMask(int mask) {
    gfxMask = mask;
    printLog("Mask %d\n", gfxMask);
    if (gfxMask == 0) {
        if (loadedBorderType != BORDER_NONE) {
            videoBgEnable(3);
            BG_PALETTE[0] = gameboy->bgPaletteData[0] | gameboy->bgPaletteData[1]<<8;
        }
        winPosY = -1;
    }
}

void setSgbTiles(u8* src, u8 flags) {
    if (gfxMask != 0 && loadedBorderType != BORDER_NONE) {
        videoBgDisable(3);
        BG_PALETTE[0] = BACKDROP_COLOUR;
    }
    int index=0,srcIndex=0;
    if (flags&1)
        index += 0x80*16;
    for (int i=0; i<128; i++) {
        for (int y=0; y<8; y++) {
            int b1=src[srcIndex];
            int b2=src[srcIndex+1]<<1;
            int b3=src[srcIndex+16]<<2;
            int b4=src[srcIndex+17]<<3;
            srcIndex += 2;
            int bb0=0, bb1=0;
            int shift=12;
            for (int x=0; x<4; x++) {
                int colorid = b1&1;
                b1 >>= 1;
                colorid |= b2&2;
                b2 >>= 1;
                colorid |= b3&4;
                b3 >>= 1;
                colorid |= b4&8;
                b4 >>= 1;

                bb1 |= (colorid<<shift);
                shift -= 4;
            }
            shift = 12;
            for (int x=0; x<4; x++) {
                int colorid = b1&1;
                b1 >>= 1;
                colorid |= b2&2;
                b2 >>= 1;
                colorid |= b3&4;
                b3 >>= 1;
                colorid |= b4&8;
                b4 >>= 1;

                bb0 |= (colorid<<shift);
                shift -= 4;
            }
            BG_GFX[0x18000+index++] = bb0;
            BG_GFX[0x18000+index++] = bb1;
        }
        srcIndex += 16;
    }
}

void setSgbMap(u8* src) {
    for (int i=0; i<32*32; i++) {
        // sgbData is a byte buffer inside Gameboy and is not guaranteed to be
        // halfword aligned. ARM9 LDRH and DMA reads from a misaligned source
        // can data-abort on hardware (and corrupt the border on permissive
        // emulators), so decode the little-endian values explicitly.
        u16 val = src[i * 2] | ((u16)src[i * 2 + 1] << 8);
        int tile = val&0xff;
        int paletteid = ((val>>10)&3)+8;
        int flipX = (val>>14)&1;
        int flipY = (val>>15)&1;
        borderMap[i] = tile | (paletteid<<12) | (flipX<<10) | (flipY<<11);
    }

    for (int i=0; i<0x40; i++) {
        const int offset = 0x800 + i * 2;
        BG_PALETTE[8*16+i] =
            src[offset] | ((u16)src[offset + 1] << 8);
    }

    sgbBorderLoaded = true;
    if (sgbBordersEnabled) {
        loadSGBBorder();

        BG_PALETTE[0] = gameboy->bgPaletteData[0] | gameboy->bgPaletteData[1]<<8;
        if (probingForBorder) {
            probingForBorder = false;
            gameboy->resetGameboy();
        }
    }
}

static void updateTileMapTo(const GbMapTargets& targets, int m, int i) {
    changedMap[m][i] = false;
    int mapAddr = (m ? 0x1c00+i : 0x1800+i);
    convertGbMapEntry(targets, m, i,
                      gameboy->vram[0][mapAddr],
                      gameboy->vram[1][mapAddr], gameboy->gbMode == CGB);
}

static void updateTileMapsTo(const GbMapTargets& targets) {
    for (int m=0; m<2; m++) {
        while (changedMapQueueLength[m] != 0) {
            int tile = changedMapQueue[m][--changedMapQueueLength[m]];
            updateTileMapTo(targets, m, tile);
        }
    }
}

void updateTileMaps() {
    updateTileMapsTo(liveGbMapTargets());
}

void updateTileMap(int m, int i) {
    updateTileMapTo(liveGbMapTargets(), m, i);
}

void drawTile(int tileNum, int bank) {
    convertGbTile(liveGbTileTargets(), tileNum, bank,
                  &gameboy->vram[bank][tileNum << 4]);
}

// Currently not actually used
void copyTile(u8 *src,u16 *dest) {
    for (int y=0; y<8; y++) {
        dest[y*2] = 0;
        dest[y*2+1] = 0;
        int index = y*2;
        for (int x=0; x<8; x++) {
            int colorid;
            colorid = !!(src[index] & (0x80>>x));
            colorid |= !!(src[index+1] & (0x80>>x))<<1;
            int orValue = (colorid<<((x%4)*4));
            dest[y*2+x/4] |= orValue;
        }
    }
}

void drawScreen()
{
    TRACE_VIDEO(VIDEO_GUEST_COMPLETE, REG_VCOUNT);
    // Overflow is exceptional: do not silently lose a display transition.
    // Report from foreground code, never from the VBlank interrupt.
    if (vblankTaskOverflow)
        fatalerr("VBlank display task queue overflow");

    if (probingForBorder)
        return;

    if (!(fastForwardMode || fastForwardKey)) {
        const bool mustWait = interruptWaitMode == 1 || !didVblank;
        if (mustWait) {
#ifdef GAMEYOB_STAGE_VIDEO_ACTIVE
            if (gbStageNeedsForegroundWait(
                    stagedRendererActive, frameSlots.hasReady(),
                    !gbGraphicsDisabled && !gfxMask && !isMenuOn() &&
                    !isFileChooserOn(),
                    stageFaultCode == GB_STAGE_FAULT_NONE)) {
                // A blocking VBlank wait after releasing FF can miss the
                // only safe foreground publication interval. Keep normal
                // host pacing, but service line 168 first. Guest cycles do
                // not advance during this wait, just as with the old SWI.
                const uint32_t pollSerial = stageEarlyPollSerial;
                uint32_t serviceFrame = dsFrameCounter;
                while (gbStageAwaitSafePoll(
                           pollSerial, stageEarlyPollSerial,
                           stageFaultCode == GB_STAGE_FAULT_NONE)) {
                    const unsigned line = REG_VCOUNT;
                    if (line >= 168 && line <= 170) {
                        serviceFrame = dsFrameCounter;
                        servicePendingVideoFrameCommit();
                    }
                }
                if (stageFaultCode == GB_STAGE_FAULT_NONE &&
                        gbStageAwaitHostVBlank(serviceFrame, dsFrameCounter))
                    swiWaitForVBlank();
            } else
#endif
                swiWaitForVBlank();
        }
    }
    didVblank = false;

    sharedData->frameFlip_Gameboy = !sharedData->frameFlip_Gameboy;
    if (REG_VCOUNT == 192)
        sharedData->frameFlip_DS = sharedData->frameFlip_Gameboy;

#ifdef GAMEYOB_STAGE_VIDEO_ACTIVE
    const bool paused = mgr_isPaused();
    const bool suspended = gbStageDisplaySuspended(
        paused, isMenuOn(), isFileChooserOn(), gfxMask, gbGraphicsDisabled);
    gbStageRebaseReadyAge(dsFrameCounter, suspended,
                          frameSlots.hasReady(), &stageReadySinceHostFrame);
    // A paused manager calls drawScreen again without producing a guest
    // frame. Keep the last complete ready generation and its staged assets.
    if (stagedRendererActive && paused)
        return;
#endif
    if (gfxMask)
        return;

#ifdef GAMEYOB_STAGE_VIDEO_ACTIVE
    if (stagedRendererActive && stageFaultCode != GB_STAGE_FAULT_NONE)
        return;
    const bool recentEarlyPoll = stageEarlyPollSeen &&
        (uint32_t)(dsFrameCounter - stageLastEarlyPollHostFrame) <= 2;
    if (stagedRendererActive ||
            ((fastForwardMode || fastForwardKey) &&
             stageCalibrationEligible && recentEarlyPoll &&
             stageFaultCode == GB_STAGE_FAULT_NONE)) {
        stageCompletedVideoFrame();
        servicePendingVideoFrameCommit();
        return;
    }
#endif

    // In a trace build, publish the pointer and its generation atomically for
    // the HBlank observer. The release build retains its original fast path.
#if defined(GAMEYOB_VIDEO_TRACE) || defined(GAMEYOB_HBLANK_ANOMALY_TRACE)
    const int previousIme = REG_IME;
    REG_IME = 0;
    __asm__ volatile("" ::: "memory");
#endif
    frameSlots.publishImmediately();
    drawingState = scanlineBuffers[frameSlots.displayed()];
    renderingState = scanlineBuffers[frameSlots.producer()];
#ifdef GAMEYOB_VIDEO_TRACE
    publishedGuestFrame = gameboy->gameboyFrameCounter;
#endif
#ifdef GAMEYOB_HBLANK_ANOMALY_TRACE
    hblankPublishedGuestFrame = gameboy->gameboyFrameCounter;
#endif
#if defined(GAMEYOB_VIDEO_TRACE) || defined(GAMEYOB_HBLANK_ANOMALY_TRACE)
    __asm__ volatile("" ::: "memory");
    REG_IME = previousIme;
#endif
    TRACE_VIDEO(VIDEO_PUBLISH, REG_VCOUNT);

    screenDisabled = lastScreenDisabled;
    if (!(gameboy->ioRam[0x40] & 0x80))
        screenDisabled = true;
    lastScreenDisabled = !(gameboy->ioRam[0x40] & 0x80);

    winPosY = -1;

    updateTiles();
    updateTileMaps();
    if (gameboy->sgbMode)
        refreshSgbPalette();
    TRACE_VIDEO(VIDEO_UPLOAD_END, REG_VCOUNT);
}

void drawSprites(u8* data, int tall) {
    for (int i=0; i<40; i++) {
        int spriteIndex = i + firstGbSprite;
        int spriteNum = i*4;
        if (data[spriteNum] == 0)
            sprites[spriteIndex].attr0 = ATTR0_DISABLED;
        else
        {
            int y = data[spriteNum]-16;
            if (y == -16) {
                sprites[spriteIndex].attr0 = 0;
            }
            else {
                int tileNum = data[spriteNum+2];
                if (tall)
                    tileNum &= ~1;
                int x = data[spriteNum+1]-8;
                int bank = 0;
                int flipX = !!(data[spriteNum+3] & 0x20);
                int flipY = !!(data[spriteNum+3] & 0x40);
                int priority = !!(data[spriteNum+3] & 0x80);
                int paletteid;

                if (gameboy->gbMode == CGB)
                {
                    bank = !!(data[spriteNum+3]&0x8);
                    paletteid = data[spriteNum+3] & 0x7;
                }
                else
                {
                    if (gameboy->sgbMode) {
                        // Sprites are colored the same as the background. A bit 
                        // of compromise is needed, since they don't line up perfectly.
                        int yPos, xPos;
                        xPos = (x < 0 ? 0 : x/8);
                        if (tall) {
                            if ((y >= 144-15 && !drawingState[143].spritesOn) || (y < 144-15 && !drawingState[y+15].spritesOn))
                                yPos = y/8; // Take the color at the top
                            else if ((y < 0 && !drawingState[0].spritesOn) || !drawingState[y].spritesOn)
                                yPos = (y+15)/8; // Take the color at the bottom
                            else
                                yPos = (y < -7 ? 0 : (y+7)/8); // Take the color around the middle
                        }
                        else {
                            if (y > -8 && ((y >= 144-8 && !drawingState[143].spritesOn) || (y < 144-8 && !drawingState[y+8].spritesOn)))
                                yPos = y/8; // Take the color at the top
                            else if ((y < 0 && !drawingState[0].spritesOn) || !drawingState[y].spritesOn)
                                yPos = (y+7)/8; // Take the color at the bottom
                            else
                                yPos = (y < -3 ? 0 : (y+3)/8); // Take the color around the middle
                        }
                        if (yPos < 0)
                            yPos = 0;
                        else if (yPos >= 18)
                            yPos = 17;
                        int sgbPalette = visibleSgbPalette(yPos*20 + xPos);
                        paletteid = sgbPalette+(!!(data[spriteNum+3] & 0x10))*4;
                    }
                    else
                        paletteid = ((data[spriteNum+3] & 0x10) ? 5 : 0);
                }

                int priorityVal = (priority ? spr_priority_low : spr_priority);
                sprites[spriteIndex].attr0 = (y+screenOffsY) | (tall<<15);
                sprites[spriteIndex].attr1 = ((x&0x1ff)+screenOffsX) | (flipX<<12) | (flipY<<13);
                sprites[spriteIndex].attr2 = (tileNum+(bank*0x100)) | (priorityVal<<10) | (paletteid<<12);
            }
        }
    }
}

void drawScanline(int scanline);

int winX;
// Called after mode 2
void drawScanline(int scanline)
{
    // This japanese game, "Fushigi no Dungeon - Fuurai no Shiren..." expects 
    // writes to winX during mode 3 to take effect next scanline - at least, 
    // when winX is changed from >=167 to <167 or vice versa. Maybe this should 
    // be investigated further.
    if (winX != gameboy->ioRam[0x4b]) {
        winX = gameboy->ioRam[0x4b];
        lineModified = true;
        mapsModified = true;
    }
}

void drawScanline_P2(int scanline);

// Called after mode 3
void drawScanline_P2(int scanline) {
    if (hblankDisabled)
        return;
    winPosY = gb_render::nextWindowLine(winPosY, winPosY == -2,
            gameboy->ioRam[0x44], gameboy->ioRam[0x4a], winX,
            (gameboy->ioRam[0x40] & 0x20) != 0);

    ScanlineStruct* state = &renderingState[scanline];

    // Always set this, since it's checked in the drawSprites function
    state->spritesOn = gameboy->ioRam[0x40] & 0x2;

    if (scanline == 0) {
        lineModified = true;
        bgPalettesModified = true;
        sprPalettesModified = true;
        spritesModified = true;
        mapsModified = true;
    }
    else if (scanline == gameboy->ioRam[0x4a]) { // First line of the window
        lineModified = true;
        mapsModified = true;
    }
    else if (!lineModified) {
        state->modified = false;
        return;
    }

    state->modified = true;

    state->spritesModified = spritesModified;
    if (spritesModified) {
        memcpy(state->spriteData, gameboy->hram, 0xa0);
        state->tallSprites = !!(gameboy->ioRam[0x40]&4);
        spritesModified = false;
    }

    state->mapsModified = mapsModified;
    if (mapsModified) {
        mapsModified = false;

        int tileSigned,winMap,bgMap;
        if (gameboy->ioRam[0x40] & 0x10)
            tileSigned = 0;
        else
            tileSigned = 1;
        if (gameboy->ioRam[0x40] & 0x40)
            winMap = 1;
        else
            winMap = 0;
        if (gameboy->ioRam[0x40] & 0x8)
            bgMap = 1;
        else
            bgMap = 0;

        state->bgMap = bgMap;
        state->winMap = winMap;

        if (gameboy->gbMode != CGB && !(gameboy->ioRam[0x40] & 1)) {
            state->winColor0Cnt = BG_MAP_BASE(off_map_base) | 3;
            state->winCnt = BG_MAP_BASE(off_map_base) | 3;
            state->winOverlayCnt = BG_MAP_BASE(off_map_base) | 3;
            state->bgColor0Cnt = BG_MAP_BASE(off_map_base) | 3;
            state->bgCnt = BG_MAP_BASE(off_map_base) | 3;
            state->bgOverlayCnt = BG_MAP_BASE(off_map_base) | 3;
        }
        else {
            bool priorityOn = gameboy->gbMode == CGB && gameboy->ioRam[0x40] & 1;

            int winMapBase = map_base[winMap];
            int bgMapBase = map_base[bgMap];

            state->tileSigned = tileSigned;

            int tileBase = (tileSigned ? 6 : 4);

            state->winColor0Cnt = (BG_MAP_BASE(color0_map_base[winMap]) | BG_TILE_BASE(0) | win_color0_priority);
            state->winCnt = (BG_MAP_BASE(winMapBase) | BG_TILE_BASE(tileBase) | win_priority);
            state->bgColor0Cnt = (BG_MAP_BASE(color0_map_base[bgMap]) | BG_TILE_BASE(0) | bg_color0_priority);
            state->bgCnt = (BG_MAP_BASE(bgMapBase) | BG_TILE_BASE(tileBase) | bg_priority);

            state->winAllCnt = (BG_MAP_BASE(winMapBase) | BG_TILE_BASE(tileBase+4) | win_all_priority);
            state->bgAllCnt = (BG_MAP_BASE(bgMapBase) | BG_TILE_BASE(tileBase+4) | bg_all_priority);

            if (priorityOn) {
                state->winOverlayCnt = (BG_MAP_BASE(overlay_map_base[winMap]) | BG_TILE_BASE(tileBase) | win_overlay_priority);
                state->bgOverlayCnt = (BG_MAP_BASE(overlay_map_base[bgMap]) | BG_TILE_BASE(tileBase) | bg_overlay_priority);
            }
            else if (gameboy->gbMode == CGB) {
                // LCDC.0 clear: even low-priority OBJ must win. Use filled
                // tiles so the color-zero plane cannot hide colors 1-3 on a tie.
                state->winAllCnt |= spr_priority_low;
                state->bgAllCnt |= spr_priority_low;
                state->winColor0Cnt = state->winCnt = state->winOverlayCnt = state->winAllCnt;
                state->bgColor0Cnt = state->bgCnt = state->bgOverlayCnt = state->bgAllCnt;
            }
            else {
                // Give these layers the same priority as the regular layers.
                state->winOverlayCnt = (BG_MAP_BASE(overlay_map_base[winMap]) | BG_TILE_BASE(tileBase) | win_priority);
                state->bgOverlayCnt = (BG_MAP_BASE(overlay_map_base[bgMap]) | BG_TILE_BASE(tileBase) | bg_priority);
            }
        }

        bool winOn = (gameboy->ioRam[0x40] & 0x20) && winX < 167 && gameboy->ioRam[0x4a] < 144 && gameboy->ioRam[0x4a] <= scanline;
        state->winOn = winOn;
        state->hofs = gameboy->ioRam[0x43];
        state->vofs = gameboy->ioRam[0x42];
        state->winX = winX;
        state->winPosY = winPosY;
        state->winY = gameboy->ioRam[0x4a];
    }

    state->bgPalettesModified = bgPalettesModified;
    if (bgPalettesModified) {
        bgPalettesModified = false;
        state->bgPal = gameboy->ioRam[0x47];

        memcpy(state->bgPaletteData, gameboy->bgPaletteData,
               sizeof(state->bgPaletteData));
    }

    state->sprPalettesModified = sprPalettesModified;
    if (sprPalettesModified) {
        sprPalettesModified = false;
        state->sprPal[0] = gameboy->ioRam[0x48];
        state->sprPal[1] = gameboy->ioRam[0x49];
        for (int i=0; i<0x40; i++) {
            state->sprPaletteData[i] = gameboy->sprPaletteData[i];
        }
    }

    lineModified = false;
}

void writeVram(u16 addr, u8 val);

void writeVram(u16 addr, u8 val) {
    u8 old = gameboy->vram[gameboy->vramBank][addr];
    if (old == val)
        return;

    if (addr < 0x1800) {
        int tileNum = addr/16;
        int scanline = gameboy->ioRam[0x44];
        if (scanline >= 128 && scanline < 144) {
            if (!changedTileInFrame[gameboy->vramBank][tileNum]) {
                changedTileInFrame[gameboy->vramBank][tileNum] = true;
                changedTileInFrameQueue[changedTileInFrameQueueLength++] = tileNum|(gameboy->vramBank<<9);
            }
        }
        else {
            if (!changedTile[gameboy->vramBank][tileNum]) {
                changedTile[gameboy->vramBank][tileNum] = true;
                changedTileQueue[changedTileQueueLength++] = tileNum|(gameboy->vramBank<<9);
            }
        }
    }
    else {
        int map = (addr-0x1800)/0x400;
        int tile = addr&0x3ff;
        if (gameboy->vramBank == 1) {
            if ((val&0x80) && !(old&0x80))
                usingTilePriority[map]++;
            else if (!(val&0x80) && (old&0x80))
                usingTilePriority[map]--;
        }
        if (!changedMap[map][tile]) {
            changedMap[map][tile] = true;
            changedMapQueue[map][changedMapQueueLength[map]++] = tile;
        }
    }
}

void writeVram16(u16 dest, u16 src);
void writeVram16(u16 dest, u16 src) {
    bool writingToMapFlags = (gameboy->vramBank == 1 && dest >= 0x1800);
    bool changed=false;
    u8* page = gameboy->memory[src>>12];
    int offset = src&0xfff;

    for (int i=0; i<16; i++) {
        u8 val = page[offset++];
        if (gameboy->vram[gameboy->vramBank][dest] != val) {
            changed = true;
            if (writingToMapFlags) {
                u8 old = gameboy->vram[gameboy->vramBank][dest];
                int map = (dest-0x1800)/0x400;
                if ((val&0x80) && !(old&0x80))
                    usingTilePriority[map]++;
                else if (!(val&0x80) && (old&0x80))
                    usingTilePriority[map]--;
            }
        }
        dest++;
    }
    if (!changed)
        return;
    dest -= 16;

    if (dest < 0x1800) {
        int tileNum = dest/16;
        if (gameboy->ioRam[0x44] < 144) {
            if (!changedTileInFrame[gameboy->vramBank][tileNum]) {
                changedTileInFrame[gameboy->vramBank][tileNum] = true;
                changedTileInFrameQueue[changedTileInFrameQueueLength++] = tileNum|(gameboy->vramBank<<9);
            }
        }
        else {
            if (!changedTile[gameboy->vramBank][tileNum]) {
                changedTile[gameboy->vramBank][tileNum] = true;
                changedTileQueue[changedTileQueueLength++] = tileNum|(gameboy->vramBank<<9);
            }
        }
    }
    else {
        int map = (dest-0x1800)/0x400;
        for (int i=0; i<16; i++) {
            int tile = (dest+i)&0x3ff;
            if (!changedMap[map][tile]) {
                changedMap[map][tile] = true;
                changedMapQueue[map][changedMapQueueLength[map]++] = tile;
            }
        }
    }
}


static void updateTilesTo(const GbTileTargets& targets) {
    while (changedTileQueueLength > 0) {
        int val = changedTileQueue[--changedTileQueueLength];
        int bank = val>>9,tile=val&0x1ff;
        convertGbTile(targets, tile, bank,
                      &gameboy->vram[bank][tile << 4]);
        changedTile[bank][tile] = false;
    }
    // copy "changedTileInFrame" to "changedTile", where they'll be applied next 
    // frame.
    while (changedTileInFrameQueueLength > 0) {
        int val = changedTileInFrameQueue[--changedTileInFrameQueueLength];
        int bank = val>>9, tile = val&0x1ff;
        changedTileInFrame[bank][tile] = false;
        changedTile[bank][tile] = true;
        changedTileQueue[changedTileQueueLength++] = val;
    }
}

void updateTiles() {
    updateTilesTo(liveGbTileTargets());
}

#ifdef GAMEYOB_STAGE_VIDEO_EXPERIMENT
static void copyLiveAssetsToStage() {
    const GbTileTargets liveTiles = liveGbTileTargets();
    const GbMapTargets liveMaps = liveGbMapTargets();
    const GbTileTargets ramTiles = stagedAssets.tileTargets();
    const GbMapTargets ramMaps = stagedAssets.mapTargets();
    memcpy(ramTiles.unsignedTiles, liveTiles.unsignedTiles, 0x4000);
    memcpy(ramTiles.signedTiles, liveTiles.signedTiles, 0x4000);
    memcpy(ramTiles.unsignedFilledTiles, liveTiles.unsignedFilledTiles, 0x4000);
    memcpy(ramTiles.signedFilledTiles, liveTiles.signedFilledTiles, 0x4000);
    memcpy(ramTiles.objTiles, liveTiles.objTiles, 0x4000);
    for (int m = 0; m < 2; m++) {
        memcpy(ramMaps.normal[m], liveMaps.normal[m], 0x800);
        memcpy(ramMaps.color0[m], liveMaps.color0[m], 0x800);
        memcpy(ramMaps.overlay[m], liveMaps.overlay[m], 0x800);
    }
#ifdef GAMEYOB_STAGE_VIDEO_ACTIVE
    memcpy(displaySgbMap, gameboy->sgbMap, sizeof(displaySgbMap));
    displayTilePriority[0] = usingTilePriority[0];
    displayTilePriority[1] = usingTilePriority[1];
#endif
}

#ifdef GAMEYOB_STAGE_VIDEO_ACTIVE
static void stageCompletedVideoFrame() {
    if (!stagedRendererActive) {
        copyLiveAssetsToStage();
        stagedRendererActive = true;
        stageStagedEntries++;
        stagedDirty = 0;
    }
    // A foreground hook that never reaches the safe host interval must not
    // leave a permanently stale picture while the guest continues running.
    // This is a recoverable experimental fault, not a transfer safety bound.
    if (frameSlots.hasReady() &&
            gbStageReadyStale(dsFrameCounter, stageReadySinceHostFrame)) {
        stageFaultCode = GB_STAGE_FAULT_NO_COMMIT_OPPORTUNITY;
        return;
    }

    for (int i = 0; i < changedTileQueueLength; i++) {
        const int tile = changedTileQueue[i] & 0x1ff;
        stagedDirty |= gbStageTileDirtyMask(tile);
    }
    for (int m = 0; m < 2; m++) {
        if (changedMapQueueLength[m])
            stagedDirty |= gbStageMapDirtyMask(m);
    }

    updateTilesTo(stagedAssets.tileTargets());
    updateTileMapsTo(stagedAssets.mapTargets());
    if (gameboy->sgbMode) {
        refreshSgbPaletteTo(stagedAssets.mapTargets(), renderingState);
        stagedDirty |= gbStageSgbDirtyMask();
    }

    readyScreenDisabled = lastScreenDisabled ||
                          !(gameboy->ioRam[0x40] & 0x80);
    lastScreenDisabled = !(gameboy->ioRam[0x40] & 0x80);
    readyGuestFrame = gameboy->gameboyFrameCounter;
    memcpy(readySgbMap, gameboy->sgbMap, sizeof(readySgbMap));
    readyTilePriority[0] = usingTilePriority[0];
    readyTilePriority[1] = usingTilePriority[1];
    winPosY = -1;

    const bool hadReady = frameSlots.hasReady();
    gbStageCompleteLatestFrame(frameSlots, scanlineBuffers);
    if (!hadReady)
        stageReadySinceHostFrame = dsFrameCounter;
    renderingState = scanlineBuffers[frameSlots.producer()];
}
#endif

struct GbStageDmaOps {
    bool busy() const { return dmaBusy(3) != 0; }
    void flush(const void* source, unsigned bytes) const {
        DC_FlushRange(source, bytes);
    }
    void copy(const void* source, void* destination, unsigned bytes) const {
        dmaCopyWords(3, source, destination, bytes);
    }
};

static bool copyStagedAssetsToLive(unsigned dirtyMask) {
    const GbTileTargets liveTiles = liveGbTileTargets();
    const GbMapTargets liveMaps = liveGbMapTargets();
    const GbTileTargets ramTiles = stagedAssets.tileTargets();
    const GbMapTargets ramMaps = stagedAssets.mapTargets();
    GbStageDmaOps ops;
    return gbStageTransferDirtyAssets(dirtyMask, ramTiles, ramMaps,
                                       liveTiles, liveMaps, ops);
}

bool measureGbStageFullCopyAtLine(unsigned startLine,
                                  GbStageCopyMeasurement* output) {
    if (!output || !gameboy || !gbGraphicsDisabled ||
            (startLine != 168 && startLine != 192))
        return false;
#ifdef GAMEYOB_STAGE_VIDEO_ACTIVE
    if (stagedRendererActive)
        return false;
#endif
    copyLiveAssetsToStage();
    swiWaitForVBlank();
    if (startLine == 168) {
        while (REG_VCOUNT != 168) {}
    }
    const int previousIme = REG_IME;
    REG_IME = 0;
    __asm__ volatile("" ::: "memory");
    if (vblankTasks.hasPending() || videoCommitInProgress || dmaBusy(3)) {
        REG_IME = previousIme;
        return false;
    }
    videoCommitInProgress = true;
    output->startHostFrame = dsFrameCounter;
    output->startVcount = REG_VCOUNT;
    __asm__ volatile("" ::: "memory");
    REG_IME = previousIme;
    const bool transferCompleted = copyStagedAssetsToLive(STAGE_ALL);
    const int restoreIme = REG_IME;
    REG_IME = 0;
    __asm__ volatile("" ::: "memory");
    output->endHostFrame = dsFrameCounter;
    output->endVcount = REG_VCOUNT;
    videoCommitInProgress = false;
    __asm__ volatile("" ::: "memory");
    REG_IME = restoreIme;
    if (!transferCompleted)
        return false;
    output->bytesCopied = gbStageDirtyBytes(STAGE_ALL);
    return true;
}

bool measureGbStageFullCopy(GbStageCopyMeasurement* output) {
    return measureGbStageFullCopyAtLine(192, output);
}

bool calibrateGbStagedVideo(GbStageCalibration* output) {
    if (!output)
        return false;
    if (!gameboy || !gbGraphicsDisabled)
        return false;
#ifdef GAMEYOB_STAGE_VIDEO_ACTIVE
    if (stagedRendererActive || stageFaultCode != GB_STAGE_FAULT_NONE)
        return false;
#endif
    memset(output, 0, sizeof(*output));
    stageCalibrationEligible = false;
    stageAdmittedBoundLines = 0;
    for (unsigned trial = 0; trial < GB_STAGE_CALIBRATION_TRIALS; trial++) {
        if (!measureGbStageFullCopyAtLine(168, &output->trials[trial]))
            return false;
        output->completedTrials++;
        const GbStageCopyMeasurement& sample = output->trials[trial];
        const unsigned elapsed = gbStageElapsedLines(
            sample.startHostFrame, sample.startVcount,
            sample.endHostFrame, sample.endVcount);
        if (elapsed > output->maxObservedLines)
            output->maxObservedLines = elapsed;
    }
    // This 16-line cushion is intentionally conservative relative to the
    // observed complete transfer, but remains an experimental, not absolute,
    // bound. A failed budget leaves the original renderer in use.
    const unsigned admitted = output->maxObservedLines + 16;
    if (admitted <= 64 && mayCommitGbStagedFrame(168, admitted)) {
        output->admittedBoundLines = admitted;
        output->eligible = 1;
        stageAdmittedBoundLines = admitted;
        stageCalibrationEligible = true;
    }
    return true;
}

GbStageRuntimeStatus getGbStageRuntimeStatus() {
    GbStageRuntimeStatus result = {};
    result.calibrationEligible = stageCalibrationEligible;
    result.copyBackend = GB_STAGE_COPY_DMA3_WORDS;
#ifdef GAMEYOB_STAGE_VIDEO_ACTIVE
    result.stagedEntries = stageStagedEntries;
    result.presentedFrames = stagePresentedFrames;
    result.deferredForCallbacks = stageDeferredForCallbacks;
    result.lastEarlyPollHostFrame = stageLastEarlyPollHostFrame;
    result.lastCopyEndVcount = stageLastCopyEndVcount;
    result.faultCode = stageFaultCode;
#endif
    return result;
}

void servicePendingVideoFrameCommit() {
#ifndef GAMEYOB_STAGE_VIDEO_ACTIVE
    return;
#else
    const unsigned line = REG_VCOUNT;
    if (line >= 168 && line <= 170) {
        stageLastEarlyPollHostFrame = dsFrameCounter;
        stageEarlyPollSeen = true;
        stageEarlyPollSerial++;
    }
    if (stageFaultCode != GB_STAGE_FAULT_NONE)
        return;
    const bool suspended = gbStageDisplaySuspended(
        mgr_isPaused(), isMenuOn(), isFileChooserOn(), gfxMask,
        gbGraphicsDisabled);
    gbStageRebaseReadyAge(dsFrameCounter, suspended,
                          frameSlots.hasReady(), &stageReadySinceHostFrame);
    if (suspended)
        return;
    if (!stagedRendererActive || !frameSlots.hasReady() ||
            !stageCalibrationEligible)
        return;
    if (!mayCommitGbStagedFrame(line, stageAdmittedBoundLines))
        return;

    const int previousIme = REG_IME;
    REG_IME = 0;
    __asm__ volatile("" ::: "memory");
    const unsigned reservedLine = REG_VCOUNT;
    if (!mayCommitGbStagedFrame(reservedLine, stageAdmittedBoundLines)) {
        REG_IME = previousIme;
        return;
    }
    if (vblankTasks.hasPending() || videoCommitInProgress ||
            (stagedDirty && dmaBusy(3))) {
        stageDeferredForCallbacks++;
        REG_IME = previousIme;
        return;
    }
    const uint32_t startHostFrame = dsFrameCounter;
    videoCommitInProgress = true;
    __asm__ volatile("" ::: "memory");
    REG_IME = previousIme;

    const bool transferCompleted = copyStagedAssetsToLive(stagedDirty);
    const int restoreIme = REG_IME;
    REG_IME = 0;
    __asm__ volatile("" ::: "memory");
    const uint32_t endHostFrame = dsFrameCounter;
    const unsigned endLine = REG_VCOUNT;
    videoCommitInProgress = false;
    __asm__ volatile("" ::: "memory");
    REG_IME = restoreIme;
    stageLastCopyEndVcount = endLine;

    if (!transferCompleted) {
        stageFaultCode = GB_STAGE_FAULT_DMA_CONFLICT;
        return;
    }

    const unsigned elapsed = gbStageElapsedLines(startHostFrame, reservedLine,
                                                  endHostFrame, endLine);
    if (elapsed > stageAdmittedBoundLines || !gbStageMayPublish(endLine)) {
        // Single-bank VRAM cannot roll back a partial host frame here. Stop
        // future staged publication and report a recoverable fault through
        // foreground integration. Reset/reload rebuilds ordinary VRAM;
        // staging remains disabled until an app restart.
        stageFaultCode = GB_STAGE_FAULT_DEADLINE;
        return;
    }

    const int publishIme = REG_IME;
    REG_IME = 0;
    __asm__ volatile("" ::: "memory");
    const unsigned publishLine = REG_VCOUNT;
    const uint32_t publishHostFrame = dsFrameCounter;
    if (!gbStageMayPublish(publishLine) ||
            gbStageElapsedLines(startHostFrame, reservedLine,
                                publishHostFrame, publishLine) >
                stageAdmittedBoundLines) {
        stageFaultCode = GB_STAGE_FAULT_DEADLINE;
        REG_IME = publishIme;
        return;
    }
    memcpy(displaySgbMap, readySgbMap, sizeof(displaySgbMap));
    displayTilePriority[0] = readyTilePriority[0];
    displayTilePriority[1] = readyTilePriority[1];
    frameSlots.commitReady();
    drawingState = scanlineBuffers[frameSlots.displayed()];
    screenDisabled = readyScreenDisabled;
#ifdef GAMEYOB_VIDEO_TRACE
    publishedGuestFrame = readyGuestFrame;
#endif
#ifdef GAMEYOB_HBLANK_ANOMALY_TRACE
    hblankPublishedGuestFrame = readyGuestFrame;
#endif
    const unsigned finalLine = REG_VCOUNT;
    const uint32_t finalHostFrame = dsFrameCounter;
    if (!gbStageMayPublish(finalLine) ||
            gbStageElapsedLines(startHostFrame, reservedLine,
                                finalHostFrame, finalLine) >
                stageAdmittedBoundLines)
        stageFaultCode = GB_STAGE_FAULT_DEADLINE;
    __asm__ volatile("" ::: "memory");
    REG_IME = publishIme;
    if (stageFaultCode != GB_STAGE_FAULT_NONE)
        return;
    stagedDirty = 0;
    stagePresentedFrames++;
    TRACE_VIDEO(VIDEO_UPLOAD_END, endLine);
    TRACE_VIDEO(VIDEO_PUBLISH, REG_VCOUNT);
#endif
}
#else
void servicePendingVideoFrameCommit() {}
bool measureGbStageFullCopy(GbStageCopyMeasurement*) { return false; }
bool measureGbStageFullCopyAtLine(unsigned, GbStageCopyMeasurement*) {
    return false;
}
bool calibrateGbStagedVideo(GbStageCalibration*) { return false; }
GbStageRuntimeStatus getGbStageRuntimeStatus() {
    GbStageRuntimeStatus result = {};
    return result;
}
#endif

void updateBgPalette(int paletteid, u8* data, u8 dmgPal) {
    for (int i=0; i<4; i++) {
        int id = (dmgPal>>(i*2))&3;

        BG_PALETTE[((paletteid)*16)+i+1] = data[(paletteid*8)+(id*2)] | data[(paletteid*8)+(id*2)+1]<<8;
    }
}

void updateBgPalette_GBC(int paletteid, u8* data) {
    u16* dest = BG_PALETTE+paletteid*16+1;
    u16* src = ((u16*)data)+paletteid*4;
    for (int i=0; i<4; i++)
        *(dest++) = *(src++);
}
void updateSprPalette(int paletteid, u8* data, u8 dmgPal) {
    int src = paletteid;
    if (gameboy->gbMode == GB && paletteid >= 4) // SGB stuff
        src -= 4;
    for (int i=0; i<4; i++) {
        int id;
        if (gameboy->gbMode == GB)
            id = (dmgPal>>(i*2))&3;
        else
            id = i;

        SPRITE_PALETTE[((paletteid)*16)+i] = data[(src*8)+(id*2)] | data[(src*8)+(id*2)+1]<<8;
    }
}

void handleVideoRegister(u8 ioReg, u8 val) {
    switch(ioReg) {
        case 0x40:    // LCDC
            if ((val & 0x7B) != (gameboy->ioRam[0x40] & 0x7B)) {
                lineModified = true;
                mapsModified = true;
            }
            if ((val&4) != (gameboy->ioRam[0x40]&4)) {
                lineModified = true;
                spritesModified = true;
            }
            return;
        case 0x46:				// DMA
            {
                lineModified = true;
                spritesModified = true;

                //printLog("dma write %d\n", gameboy->ioRam[0x44]);
                return;
            }
        case 0x42:
        case 0x43:
            if (val != gameboy->ioRam[ioReg]) {
                lineModified = true;
                mapsModified = true;
            }
            break;
        case 0x4B: // winX
            if (val != gameboy->ioRam[ioReg]) {
            }
            break;
        case 0x4A: // winY
            if (gameboy->ioRam[0x44] >= 144 || val > gameboy->ioRam[0x44])
                winPosY = -1;
            else {
                // Signal that winPosY must be reset according to winY
                winPosY = -2;
            }
            lineModified = true;
            mapsModified = true;
            break;
        case 0x47:				// BG Palette (GB classic only)
            if (gameboy->gbMode == GB && gameboy->ioRam[0x47] != val) {
                lineModified = true;
                bgPalettesModified = true;
            }
            return;
        case 0x48:				// Spr Palette (GB classic only)
            if (gameboy->gbMode == GB && gameboy->ioRam[0x48] != val) {
                lineModified = true;
                sprPalettesModified = true;
            }
            return;
        case 0x49:				// Spr Palette (GB classic only)
            if (gameboy->gbMode == GB && gameboy->ioRam[0x49] != val) {
                lineModified = true;
                sprPalettesModified = true;
            }
            return;
        case 0x69:				// BG Palette Data (GBC only)
            {
                int index = gameboy->ioRam[0x68] & 0x3F;
                if (gameboy->bgPaletteData[index] != val) {
                    lineModified = true;
                    bgPalettesModified = true;
                }
                return;
            }
        case 0x6B:				// Sprite Palette Data (GBC only)
            {
                int index = gameboy->ioRam[0x6A] & 0x3F;
                if (gameboy->sprPaletteData[index] != val) {
                    lineModified = true;
                    sprPalettesModified = true;
                }
                return;
            }
        default:
            return;
    }
}

void writeHram(u16 addr, u8 val) {
    lineModified = true;
    spritesModified = true;
}
