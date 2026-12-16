"""Compile the DS map writer with observable registers, without the DS SDK."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
gfx = (root / 'platform/ds/arm9/source/gbgfx.cpp').read_text(encoding='utf8')
start = gfx.index('    if (state->mapsModified) {', gfx.index('void drawLine(int gbLine) {'))
maps = gfx[start:gfx.index('    if (state->bgPalettesModified)', start)]
source = r'''
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
enum { GB, CGB, BORDER_NONE=0, DISPLAY_SPR_ACTIVE=4096,
       screenOffsX=48, screenOffsY=24 };
struct Game { int gbMode; } gb, *gameboy = &gb;
struct State {
    bool mapsModified=true, spritesOn=false, winOn=true;
    int winX=7, winPosY=3, hofs=13, vofs=29;
    int bgCnt=1, winCnt=2, winColor0Cnt=3;
    int winMap, bgMap, winAllCnt, winOverlayCnt, bgOverlayCnt, bgColor0Cnt, bgAllCnt;
} s;
bool windowDisabled;
int loadedBorderType, REG_DISPCNT, WIN0_X0, WIN0_Y0;
int cnt[4], hofs[4], vofs[4];
#define BG_CNT(x) cnt[x]
#define BG_HOFS(x) ::hofs[x]
#define BG_VOFS(x) ::vofs[x]
bool visibleTilePriority(int) {return false;}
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
void draw(int gbLine) {
    State* state = &s;
''' + maps + r'''
}
int main() {
    for (int ly : {80,128}) for (loadedBorderType=0; loadedBorderType<3; ++loadedBorderType) {
        WIN_IN.value = 0x1313;
        WIN_IN.full = true;
        WIN0_X0 = 208;
        windowDisabled = false;
        for (int on : {1,0,1,0}) {
            s.winOn = on; s.winX = 7;
            draw(ly);
            assert(cnt[0] == (on ? 2 : 1));
            assert(WIN0_X0 == 208);
        }
        WIN_IN.full = false;
        for (int wx=0; wx<256; ++wx) for (int disabled=0; disabled<2; ++disabled) {
            s.winOn = wx < 167; s.winX = wx;
            windowDisabled = disabled;
            WIN_IN.value = 0x3f3f;
            WIN_IN.writes = 0;
            draw(ly);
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
}
'''
with tempfile.TemporaryDirectory(prefix='gameyob-window-') as tmp:
    cpp = Path(tmp) / 'window.cpp'
    exe = Path(tmp) / ('window.exe' if os.name == 'nt' else 'window')
    cpp.write_text(source, encoding='utf8')
    subprocess.run([os.environ.get('CXX', 'g++'), '-std=c++11', '-Wall', '-Wextra',
                    '-Werror', str(cpp), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print('DS full-width transition and split-window coverage: PASS')
