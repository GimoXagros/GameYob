"""Pass ARM9 NR50/NR51 writes through the ARM7 command handler into mock DS registers."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
ds = root / 'platform/ds'
arm7 = (ds / 'arm7/source/sound.c').read_text(encoding='utf8')
arm9 = (ds / 'arm9/source/dssoundengine.cpp').read_text(encoding='utf8')
source = r'''
#include <cassert>
#include <cstdint>
using u8 = uint8_t;
using s16 = int16_t;
using u32 = uintptr_t; // the ARM7 casts sample addresses to u32
#include "common.h"
SharedData data;
volatile SharedData *sharedData = &data, *sharedPtr = &data;
uint32_t control[16], timers[16], lengths[16], repeats[16];
uintptr_t sources[16];
int REG_SOUNDCNT = 0x8000;
#define SCHANNEL_CR(i) control[i]
#define SCHANNEL_TIMER(i) timers[i]
#define SCHANNEL_LENGTH(i) lengths[i]
#define SCHANNEL_REPEAT_POINT(i) repeats[i]
#define SCHANNEL_SOURCE(i) sources[i]
#define SCHANNEL_ENABLE (1u<<31)
#define SOUND_REPEAT (1u<<27)
#define SOUND_ONE_SHOT (2u<<27)
#define SOUND_FORMAT_16BIT (1u<<29)
#define SOUND_PAN(p) ((p)<<16)
#define SOUND_VOL(v) (v)
#define SOUND_FREQ(f) (f)
#define ALIGN(n) alignas(n)
#define timerStart(...) ((void)0)
#define timerStop(...) ((void)0)
''' + arm7[arm7.index('#define SOUND_RESOLUTION'):arm7.index('void installGameboySoundFIFO')] + r'''

// Deliver messages synchronously; FIFO latency and playback are device checks.
struct SoundEngine {
    void synchronizeSound() { gameboySoundCommandHandler(data.message, nullptr); }
    void sendStartMessage(int);
    void sendUpdateMessage(int);
    void sendGlobalVolumeMessage();
    void refreshSoundPan(int);
    void write(int ioReg, u8 val) {
        switch (ioReg) {
''' + arm9[arm9.index('        case 0x24:'):arm9.index('        case 0x26:')] + r'''
        }
    }
} engine;
''' + arm9[arm9.index('void SoundEngine::sendStartMessage'):arm9.index('void SoundEngine::refreshSoundVolume')] + r'''

void check(int c, int volume, int pan) {
    const int output[] = {8,9,0,14};
    const uint32_t reg = control[output[c]];
    assert(reg & SCHANNEL_ENABLE);
    assert((reg & 0x007f007f) == uint32_t((pan<<16) | volume));
    assert(reg == (schannelCR[c] | SCHANNEL_ENABLE));
}

int main() {
    data.chanOn = 15;
    for (int c=0; c<4; ++c) {
        data.chanEnabled[c] = true;
        data.chanRealVol[c] = 12;
        engine.sendStartMessage(c);
    }
    // NR51: left, right, both, neither. Change only NR50 between checks.
    engine.write(0x24, 0x70);
    engine.write(0x25, 0x56);
    assert(REG_SOUNDCNT == 0x807f);
    check(0,24,0); check(1,3,127); check(2,27,14); check(3,0,64);
    engine.write(0x24, 0x07);
    check(0,3,0); check(1,24,127); check(2,27,113); check(3,0,64);
    engine.write(0x24, 0x31);
    assert(REG_SOUNDCNT == 0x8040);
    check(0,24,0); check(1,12,127); check(2,36,42); check(3,0,64);
    engine.write(0x25, 0xa9);
    check(0,12,127); check(1,24,0); check(2,0,64); check(3,36,42);
    engine.write(0x25, 0xff);
    engine.write(0x24, 0); // minimum gain, not mute
    assert(REG_SOUNDCNT == 0x8010);
    for (int c=0; c<4; ++c) check(c,48,64);
    gameboySoundCommandHandler(gbSoundCommand(GBSND_MUTE_COMMAND, 0), nullptr);
    for (int c=0; c<4; ++c) assert(!(control[channels[c]] & 127));
    gameboySoundCommandHandler(gbSoundCommand(GBSND_UNMUTE_COMMAND, 0), nullptr);
    for (int c=0; c<4; ++c) check(c,48,64);
    engine.write(0x25, 0);
    for (int c=0; c<4; ++c) check(c,0,64);
    assert(!(control[1] & 127)); // no background tone with all outputs off
    data.chanOn &= ~1;
    data.chanEnabled[1] = false;
    engine.write(0x25, 0xdb);
    check(0,0,64); check(1,0,64); check(2,24,0); check(3,48,64);
}
'''
with tempfile.TemporaryDirectory(prefix='gameyob-sound-') as tmp:
    exe = Path(tmp) / ('sound.exe' if os.name == 'nt' else 'sound')
    subprocess.run([os.environ.get('CXX', 'g++'), '-std=c++11', '-Wall', '-Wextra',
                    '-Werror', '-Wno-unused-parameter', '-Iplatform/ds/include',
                    '-Iplatform/ds/arm7/include', '-x', 'c++', '-', '-o', str(exe)],
                   input=source, text=True, cwd=root, check=True)
    subprocess.run([str(exe)], check=True)
print('DS ARM9/ARM7 NR50, NR51, mute and unmute routing: PASS')
