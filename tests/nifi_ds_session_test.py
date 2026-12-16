"""Exercise the DS NiFi state machine with scripted buttons and a fake radio."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
ds = (root / "platform/ds/arm9/source/nifi.cpp").read_text(encoding="utf8")
source = r"""
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include "nifi_protocol.h"
using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
#include "nifi.h"
enum { MAX_FILENAME_LEN=768, KEY_A=1, KEY_B=2, MENU_KEY_A=1, MENU_KEY_B=2,
       MENU_KEY_UP=4, MENU_KEY_DOWN=8, INIT_ONLY=1, WIFI_LOCAL_ONLY=2,
       CONSOLE_COLOR_WHITE=0, CONSOLE_COLOR_LIGHT_YELLOW=1 };
bool mapped = true;
struct RomFile {
    RomFile(const char* = nullptr, bool = false) {}
    u32 getContentId() { return 1; }
    const char* getFilename() { return "demo.gb"; }
    const char* getRomTitle() { return "demo"; }
    void halfMemoryMode() { mapped = false; }
};
struct Gameboy {
    u8 gbRegs{}, wram[1]{}, vram[1]{}, highram[1]{}, controllers[2]{};
    void mute() {} void unmute() {}
    Gameboy* getSoundEngine() { return this; }
    RomFile* getRomFile() { static RomFile r; return &r; }
    void unloadRom() {} void setRomFile(RomFile*) {}
    void mapMemory() { mapped = true; }
    int loadSave(int) { return 0; } void init() {}
    size_t getLinkSaveDataSize() { return 1; }
    void gameboySyncAutosave() {}
    bool exportLinkSaveData(u8*, size_t) { return false; }
    bool importLinkSaveData(u8*, size_t) { return false; }
} primary, secondary, *gameboy = &primary, *gb2;
int mgr_frameCounter;
u8 buttonsPressed;
bool paused, available = true;
bool mgr_isPaused() { return paused; }
void mgr_pause() { paused = true; } void mgr_unpause() { paused = false; }
void mgr_reset() {} void mgr_setInternalClockGb(Gameboy*) {}
void mgr_stopGb2() { gb2 = nullptr; }
bool mgr_startGb2(int) { gb2 = &secondary; return true; }
bool file_exists(const char*) { return true; }
bool Wifi_InitDefault(int) { return available; }
void Wifi_RawSetPacketHandler(void(*)(int,int)) {}
void Wifi_SetPromiscuousMode(int) {} void Wifi_SetChannel(int) {}
void Wifi_EnableWifi() {} void Wifi_DisableWifi() {} bool Wifi_Deinit() { return true; }
extern volatile u16 acknowledgedSequence;
static int attempts;
static bool retry;
static u16 expectedAck;
int Wifi_RawTxFrame(size_t, int, u16*) {
    if (retry) {
        if (++attempts == 1) return 1;
        acknowledgedSequence = expectedAck;
    }
    return 0;
}
void Wifi_RxRawReadPacket(int, int, u16*) {}
void printLog(const char*, ...) {} void iprintfColored(int, const char*, ...) {}
void clearConsole() {} void consoleClear() {}
void swiWaitForVBlank() {}
extern volatile bool foundHost, foundClient;
extern u32 linkedRomId;
const int* keys;
int step, key;
void inputUpdateVBlank() {
    assert(step < 4);
    key = keys[step++];
    if (key == 16) foundHost = true;
    if (key == 32) { foundClient = true; linkedRomId = 1; }
}
int mapMenuKey(int k) { return k; }
bool keyJustPressed(int k) { return key == k; }
bool keyPressedAutoRepeat(int k) { return (key & k) != 0; }
"""
source += ds[ds.index("void nifiLinkTypeMenu();"):]
source += r"""
int main(int argc, char** argv) {
    if (argv[1][0] == 'a') {
        nifiInitialized = nifiEnabled = retry = true;
        const u16 sequences[] = {0xffff, 42};
        for (u16 seq : sequences) {
            attempts = 0;
            nextSequence = expectedAck = seq;
            const int result = nifiSendPacket(NIFI_CMD_CLIENT, nullptr, 0, true);
            assert(attempts == 2 && result == 0);
        }
        return 0;
    }
    if (argv[1][0] == 'r') {
        nifiLinkType = LINK_CABLE;
        linkedRomId = 2;
        // A different ROM with an unexpected identity must not leave
        // the primary CPU mapped to the old, freed ROM cache.
        assert(loadOtherRom() != 0 && mapped);
        return 0;
    }
    if (argv[1][0] == 'm') {
        const int scenarios[][4] = {
            {KEY_A, KEY_B},                    // back from host type selection
            {KEY_A, KEY_A, KEY_B},             // radio unavailable
            {MENU_KEY_DOWN, KEY_A, 16, KEY_B}, // cancel discovered host
            {KEY_A, KEY_A, KEY_B},             // cancel host search
            {KEY_A, KEY_A, 32},                // cable SRAM export fails
        };
        for (auto& sequence : scenarios) {
            available = sequence != scenarios[1];
            keys = sequence;
            step = 0;
            nifiInterLinkMenu();
            assert(!nifiIsLinked() && !nifiInitialized && !gb2);
            buttonsPressed = 0xa5;
            nifiUpdateInput();
            assert(primary.controllers[0] == 0xa5 && !paused);
        }
        return 0;
    }
    isClient = argv[1][0] == 'c';
    isHost = !isClient;
    nifiLinkType = LINK_SGB;
    receivedSram = true;
    if (!isClient) {
        assert(nifiStartLink() != 0);
        return 0;
    }
    assert(nifiStartLink() == 0);
    for (int f = 0; f <= 4; ++f) {
        mgr_frameCounter = f;
        receivedInputReady[f] = f != 4;
        receivedInputFrame[f] = f;
        buttonsPressed = 0xfe - f;
        nifiUpdateInput();
    }
    assert(paused && primary.controllers[1] == 0xfe);
    receivedInputReady[4] = true;
    buttonsPressed = 0;
    nifiUpdateInput();
    assert(!paused && primary.controllers[1] == 0xfe && sentInput[8] == 0xfa);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / ("session.exe" if os.name == "nt" else "session")
    subprocess.run([os.environ.get("CXX", "g++"), "-std=c++17", "-Iplatform/common/include",
                    "platform/common/nifi_protocol.cpp", "-x", "c++", "-", "-o", str(exe)],
                   input=source, text=True, check=True, cwd=root)
    failures = [case for case in ("menus", "client", "host", "remap", "ack")
                if subprocess.run([str(exe), case], timeout=5).returncode]
    if failures:
        raise SystemExit(f"NiFi session checks failed: {failures}")
    print("PASS: DS NiFi cancellation, retry sampling, SRAM failure, ROM remap and ACK retry")
