"""Compile the DS map writer with observable registers, without the DS SDK."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
gfx = (root / 'platform/ds/arm9/source/gbgfx.cpp').read_text(encoding='utf8')
start = gfx.index('    if (state->mapsModified) {', gfx.index('void drawLine(int gbLine) {'))
maps = gfx[start:gfx.index('    if (state->bgPalettesModified)', start)]


def section(begin, end):
    start = gfx.index(begin)
    return gfx[start:gfx.index(end, start)]


source = r'''
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include "gb_render_rules.h"
using u8 = uint8_t;
using u16 = uint16_t;
#define ALIGN(n) alignas(n)
#define BG_MAP_BASE(n) ((n)<<8)
#define BG_TILE_BASE(n) ((n)<<2)
enum { GB, CGB, BORDER_NONE=0, DISPLAY_SPR_ACTIVE=4096, ATTR0_DISABLED=512 };
struct Game {
    int gbMode; bool sgbMode;
    u8 ioRam[256], hram[256], bgPaletteData[64], sprPaletteData[64];
} gb, *gameboy = &gb;
''' + section('const int map_base[]', 'const int border_map_base') + section(
    'const int firstGbSprite', 'bool probingForBorder') + section(
    'bool lineCompleted[144]', '#ifdef') + r'''
ScanlineStruct renderingState[144], *drawingState = renderingState;
struct Obj { u16 attr0, attr1, attr2; } sprites[128];
int visibleSgbPalette(int) { return 0; }
int winPosY = -1;
bool lineModified, mapsModified, spritesModified, bgPalettesModified, sprPalettesModified, hblankDisabled;
''' + section('void drawSprites(u8* data, int tall) {', 'void writeVram(') + r'''
bool windowDisabled;
int loadedBorderType, REG_DISPCNT, WIN0_X0, WIN0_Y0;
int cnt[4], hofs[4], vofs[4];
#define BG_CNT(x) cnt[x]
#define BG_HOFS(x) ::hofs[x]
#define BG_VOFS(x) ::vofs[x]
bool priorityMap[2];
bool visibleTilePriority(int map) {return priorityMap[map];}
struct Mask {
    int value, writes;
    bool full;
    operator int() const {return value;}
    void operator=(int v) {
        ++writes;
        value = v;
        // A full-width swap must keep content visible under either
        // horizontal boundary, even if the hardware samples mid-update.
        if (full && (v & 0x0101) != 0x0101) {
            fprintf(stderr, "Lost BG0 at WIN_IN write %d: %04x\n", writes, v);
            exit(1);
        }
    }
    void operator|=(int v) {*this = value | v;}
    void operator&=(int v) {*this = value & v;}
} WIN_IN;
void draw(int gbLine, ScanlineStruct* state) {
''' + maps + r'''
}
void testCgbScanlines() {
    gb.gbMode = CGB;
    loadedBorderType = BORDER_NONE;
    windowDisabled = false;
    WIN_IN.value = 0x1010;
    gb.ioRam[0x40] = 0xf3; // Window map 1, BG map 0, OBJ and priority enabled
    gb.ioRam[0x4b] = 167;
    gb.hram[0] = 16;
    gb.hram[1] = 84; // x=76..83
    gb.hram[3] = 0x80; // OBJ behind BG
    priorityMap[1] = true;
    const int wx[] = {167, 87, 7, 166, 167, 0, 88};
    const int rows[] = {-1, 0, 1, 2, 2, 3};
    for (int ly=0; ly<6; ++ly) {
        gb.ioRam[0x44] = ly;
        drawScanline(ly);
        gb.ioRam[0x4b] = wx[ly+1]; // write during mode 3
        drawScanline_P2(ly);
        auto& state = renderingState[ly];
        assert(state.modified && state.mapsModified && state.winX == wx[ly]);
        assert(state.winOn == (wx[ly] < 167) && winPosY == rows[ly]);
        draw(ly, &state);
        assert(REG_DISPCNT & DISPLAY_SPR_ACTIVE);
        assert(WIN0_X0 == (wx[ly] < 7 ? 48 : 48 + wx[ly] - 7));
        if (state.winOn) assert(vofs[0] + ly + 24 == rows[ly]);
    }

    // DS OBJ wins ties. Compare the foremost opaque map at both edges of
    // a split, and across full BG/window lines, against the emitted OAM.
    for (bool behind : {true,false}) for (int wxNow : {167, 7, 87}) for (int enabled : {1,0,1}) {
        gb.hram[3] = behind ? 0x80 : 0;
        gb.ioRam[0x40] = 0xf2 | enabled;
        gb.ioRam[0x44] = 0;
        gb.ioRam[0x4b] = wxNow;
        winPosY = -1;
        drawScanline(0);
        drawScanline_P2(0);
        auto& state = renderingState[0];
        draw(0, &state);
        drawSprites(state.spriteData, state.tallSprites);
        const int obj = (sprites[firstGbSprite].attr2 >> 10) & 3;
        for (int x : {79,80}) {
            const bool win = x+7 >= wxNow;
            const int mask = (WIN_IN.value >> (x+48 >= WIN0_X0 ? 0 : 8)) & 15;
            int front = 4, map = -1, tile = -1;
            for (int i=0; i<4; ++i) if ((mask & (1<<i)) && (cnt[i]&3) < front) {
                if ((cnt[i] >> 8) == overlay_map_base[0]) continue; // no priority tile
                front = cnt[i]&3;
                map = cnt[i] >> 8;
                tile = (cnt[i] >> 2) & 15;
            }
            assert(map == (win && enabled ? overlay_map_base[1] : map_base[win]));
            if ((obj <= front) != gb_render::cgbSpriteWins(enabled, win, 2, behind)) {
                fprintf(stderr, "WX=%d x=%d LCDC.0=%d OBJ=%d BG=%d\n",
                        wxNow, x, enabled, obj, front);
                exit(1);
            }
            if (!enabled) assert(tile == 8); // filled tiles, including color zero
        }
    }
}
int main() {
    ScanlineStruct s{};
    s.mapsModified = true;
    s.winPosY = 3; s.hofs = 13; s.vofs = 29;
    s.bgCnt = 1; s.winCnt = 2; s.winColor0Cnt = 3;
    for (int ly : {80,128}) for (loadedBorderType=0; loadedBorderType<3; ++loadedBorderType) {
        WIN_IN.value = 0x1313;
        WIN_IN.full = true;
        WIN0_X0 = 208;
        windowDisabled = false;
        for (int on : {1,0,1,0}) {
            s.winOn = on; s.winX = 7;
            draw(ly, &s);
            assert(cnt[0] == (on ? 2 : 1));
            assert(WIN0_X0 == 208);
        }
        WIN_IN.full = false;
        for (int wx=0; wx<256; ++wx) for (int disabled=0; disabled<2; ++disabled) {
            s.winOn = wx < 167; s.winX = wx;
            windowDisabled = disabled;
            WIN_IN.value = 0x3f3f;
            WIN_IN.writes = 0;
            draw(ly, &s);
            assert(WIN_IN.writes <= 1 && (WIN_IN.value & 0xf0f0) == 0x3030);
            for (int x=0; x<160; ++x) {
                const bool win = !disabled && wx <= x+7;
                const int mask = (WIN_IN.value >> (x+48 >= WIN0_X0 ? 0 : 8)) & 15;
                int seen = 0;
                for (int i=0;i<4;++i) if (mask & (1<<i)) {
                    if (cnt[i] == 3) {seen |= 1; continue;}
                    assert(cnt[i] == (win ? 2 : 1));
                    assert(hofs[i] + x + 48 == (win ? x+7-wx : x+13));
                    assert(vofs[i] + ly + 24 == (win ? 3 : ly+29));
                    seen |= 2;
                }
                assert(seen == 3);
            }
        }
    }
    testCgbScanlines();
}
'''
with tempfile.TemporaryDirectory(prefix='gameyob-window-') as tmp:
    cpp = Path(tmp) / 'window.cpp'
    exe = Path(tmp) / ('window.exe' if os.name == 'nt' else 'window')
    cpp.write_text(source, encoding='utf8')
    subprocess.run([os.environ.get('CXX', 'g++'), '-std=c++11', '-Wall', '-Wextra',
                    '-Werror', '-Wno-unused-parameter', '-Iplatform/common/include',
                    'platform/common/gb_render_rules.cpp', str(cpp), '-o', str(exe)],
                   check=True, cwd=root)
    subprocess.run([str(exe)], check=True)
print('DS window transitions, mode-3 WX writes and CGB priority: PASS')
