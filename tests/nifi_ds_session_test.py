"""Exercise the DS NiFi state machine with scripted buttons and a fake radio."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
ds = (root / "platform/ds/arm9/source/nifi.cpp").read_text(encoding="utf8")
menu = (root / "platform/common/menu.cpp").read_text(encoding="utf8")
source = r"""
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>
#include "nifi_protocol.h"
using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using Packet = std::vector<u8>;
"""
session = (root / "platform/common/include/nifi.h").read_text(encoding="utf8").replace("#pragma once", "")
session += r"""
enum { MAX_FILENAME_LEN=768, KEY_A=1, KEY_B=2, MENU_KEY_A=1, MENU_KEY_B=2,
       MENU_KEY_UP=4, MENU_KEY_DOWN=8, INIT_ONLY=1, WIFI_LOCAL_ONLY=2,
       CONSOLE_COLOR_WHITE=0, CONSOLE_COLOR_LIGHT_YELLOW=1 };
bool mapped = true;
volatile int REG_IME = 1;
bool hyperSound = true;
struct SharedData { bool hyperSound; } shared, *sharedData = &shared;
bool menuOn, fastForwardKey, fastForwardMode;
bool isMenuOn() { return menuOn; }
void displayMenu() { assert(!menuOn); menuOn = true; }
void forceReleaseKey(int) {}
bool autoSavingEnabled, simulatePeer;
int handshakes, resets, imports, receipts;
void receiveSave();
struct RomFile {
    RomFile(const char* = nullptr, bool = false) {}
    u32 id = 1;
    u32 getContentId() { return id; }
    const char* getFilename() { return id == 1 ? "demo.gb" : "other.gb"; }
    const char* getRomTitle() { return id == 1 ? "demo" : "other"; }
    void halfMemoryMode() { mapped = false; }
};
struct Gameboy {
    u8 gbRegs{}, wram[1]{}, vram[1]{}, highram[1]{}, controllers[2]{};
    void mute() {} void unmute() {}
    Gameboy* getSoundEngine() { return this; }
    RomFile rom;
    RomFile* getRomFile() { return &rom; }
    bool unloadRom() { return true; } void setRomFile(RomFile*) {}
    void mapMemory() { mapped = true; }
    int loadSave(int) { return 0; } void init() {}
    size_t getLinkSaveDataSize() { return 1; }
    bool writable = true;
    u8 ram{}, saved{};
    bool gameboySyncAutosave() {
        assert(autoSavingEnabled);
        if (writable) saved = ram;
        return writable;
    }
    int saveGame() {
        assert(!autoSavingEnabled);
        if (writable) saved = ram;
        return writable ? 0 : 1;
    }
    bool exportLinkSaveData(u8* p, size_t) { *p = ram; return simulatePeer; }
    bool importLinkSaveData(u8* p, size_t) { ++imports; ram = *p; return true; }
} primary, secondary, peer, *gameboy = &primary, *gb2;
int mgr_frameCounter;
Gameboy* mgr_primaryGb() { return &primary; }
u8 buttonsPressed;
bool paused, available = true;
bool mgr_isPaused() { return paused; }
void mgr_pause() { paused = true; } void mgr_unpause() { paused = false; }
void closeMenuAndUpdateScreens() { menuOn = false; mgr_unpause(); }
void mgr_reset() { ++resets; mgr_frameCounter = 0; } void mgr_setInternalClockGb(Gameboy*) {}
bool mgr_save(bool pendingOnly) {
    assert(autoSavingEnabled == pendingOnly);
    Gameboy* slots[] = {gameboy, gb2};
    for (auto slot : slots)
        if (slot && (pendingOnly ? !slot->gameboySyncAutosave() : slot->saveGame()))
            return false;
    return true;
}
bool handlerAttached, failStop;
extern u8* nifiOtherInputDest;
bool mgr_stopGb2(bool saveMain = false) {
    if (gb2 == &peer || gameboy == &peer) {
        assert(!handlerAttached && !nifiOtherInputDest);
        if (failStop) return false;
        // Wireless slot -1 has no save file.
        assert(!saveMain);
    } else if (saveMain) {
        if (!mgr_save(autoSavingEnabled)) return false;
    } else if (gb2) {
        auto second = gameboy == &secondary ? gameboy : gb2;
        if (autoSavingEnabled ? !second->gameboySyncAutosave() : second->saveGame())
            return false;
    }
    gameboy = &primary;
    gb2 = nullptr;
    return true;
}
bool mgr_startGb2(int slot) {
    assert(!gb2 && (slot == -1 || slot == 2));
    gb2 = slot == -1 ? &peer : &secondary;
    return true;
}
const char* message;
void printMenuMessage(const char* text) { message = text; }
bool file_exists(const char*) { return true; }
bool Wifi_InitDefault(int) { return available; }
void Wifi_RawSetPacketHandler(void(*handler)(int,int)) { handlerAttached = handler != nullptr; }
void Wifi_SetPromiscuousMode(int) {} void Wifi_SetChannel(int) {}
void Wifi_EnableWifi() {} void Wifi_DisableWifi() {} bool Wifi_Deinit() { return true; }
extern volatile u16 acknowledgedSequence;
static int attempts;
static bool retry;
static u16 expectedAck;
int Wifi_RawTxFrame(size_t, int, u16*);
u8 incoming[32 + nifi::HEADER_SIZE + nifi::MAX_PACKET_PAYLOAD];
Packet beacon, lateRequest;
void receive(const Packet& packet);
void Wifi_RxRawReadPacket(int, int len, u16* p) { memcpy(p, incoming, len); }
void printLog(const char*, ...) {} void iprintfColored(int, const char*, ...) {}
void clearConsole() {} void consoleClear() {}
const char* tr(const char* key) { return key; }
void swiWaitForVBlank() { if (simulatePeer && resets && !imports) receiveSave(); }
extern volatile bool foundHost, foundClient;
extern u32 linkedRomId;
const int* keys;
int step, key;
void inputUpdateVBlank() {
    assert(step < 4);
    key = keys[step++];
    if (key == 16 || key == 17) { foundHost = true; linkedRomId = key - 15; }
    if (key == 32) { foundClient = true; linkedRomId = 1; }
    if (key == 64) {
        receive(beacon);
        if (!lateRequest.empty()) receive(lateRequest);
    }
    if (simulatePeer && (key == 16 || key == 32)) receiveSave();
}
int mapMenuKey(int k) { return k; }
bool keyJustPressed(int k) { return key == k; }
bool keyPressedAutoRepeat(int k) { return (key & k) != 0; }
"""
session += ds[ds.index("void nifiLinkTypeMenu();"):]
session += "\n#define NIFI\n"
for signature in ("void localLinkFunc(", "static bool canEndLocalLink(", "void endLocalLinkFunc("):
    start = menu.index(signature)
    session += menu[start:menu.index("\n}", start) + 2] + "\n"
assert '{"End Local Link", endLocalLinkFunc,' in menu
session += r"""
Packet tx[NIFI_CMD_STATE_HASH + 1];
int Wifi_RawTxFrame(size_t len, int, u16* data) {
    if (simulatePeer) {
        nifi::PacketView packet;
        assert(nifi::decodePacket((u8*)data, len, &packet) == nifi::DECODE_OK);
        assert(packet.header.command <= NIFI_CMD_STATE_HASH);
        tx[packet.header.command].assign((u8*)data, (u8*)data + len);
        if (packet.header.command == NIFI_CMD_HOST || packet.header.command == NIFI_CMD_CLIENT) {
            u8 link;
            u32 id;
            char filename[MAX_FILENAME_LEN], title[20];
            assert(nifi::decodeIdentity(packet.payload, packet.header.payloadSize, &link,
                &id, filename, sizeof(filename), title, sizeof(title)));
            assert(id == 1 && packet.header.romId == 1);
            assert(!strcmp(filename, "demo.gb") && !strcmp(title, "demo"));
        }
        if (packet.header.command == NIFI_CMD_CLIENT) ++handshakes;
        if (packet.header.command == NIFI_CMD_ACKNOWLEDGE) ++receipts;
        if (packet.header.flags & nifi::FLAG_ACK_REQUIRED)
            acknowledgedSequence = packet.header.sequence;
    }
    if (retry) {
        if (++attempts == 1) return 1;
        acknowledgedSequence = expectedAck;
    }
    return 0;
}

void receive(const Packet& packet) {
    assert(!packet.empty() && packet.size() <= sizeof(incoming) - 32);
    memcpy(incoming + 32, packet.data(), packet.size());
    packetHandler(0, 32 + packet.size());
}

void receiveSave() {
    nifi::PacketHeader h{};
    h.command = NIFI_CMD_TRANSFER_SRAM;
    h.flags = nifi::FLAG_ACK_REQUIRED;
    h.hostId = hostId;
    h.payloadSize = h.fragmentCount = h.totalSize = 1;
    u8 value = 99;
    size_t size = nifi::encodePacket(incoming + 32, sizeof(incoming) - 32, h, &value);
    assert(size);
    packetHandler(0, 32 + size);
}
"""
# Separate DS globals and callbacks, with the same production codec on both sides.
source += "namespace host {\n" + session + "\n}\n" + session
source += r"""

void checkRecovery(int type) {
    simulatePeer = host::simulatePeer = true;
    host::nifiLinkType = type;
    const int advertise[] = {32}, cancel[] = {64, KEY_B}, join[] = {64, KEY_A};
    Packet previous, delayed, oldRequest;
    for (int round = 0; round < 3; ++round) {
        host::step = host::imports = host::resets = 0;
        host::keys = advertise;
        host::nifiHostMenu();
        beacon = host::tx[NIFI_CMD_HOST];
        tx[NIFI_CMD_INPUT].clear();
        step = imports = resets = 0;
        keys = cancel;
        nifiClientMenu();
        assert(!handlerAttached && !nifiIsLinked());
        assert(tx[NIFI_CMD_INPUT].empty()); // No reply to the previous session's request.
        step = 0;
        keys = join;
        nifiClientMenu();
        assert(isClient && host::isHost && hostId == host::hostId && tx[NIFI_CMD_INPUT].empty());
        assert(nifiInputDest == &primary.controllers[type == LINK_SGB ? 1 : 0]);
        assert(host::nifiOtherInputDest == (type == LINK_SGB ?
                    &host::primary.controllers[1] : &host::peer.controllers[0]));
        if (!previous.empty()) receive(previous);

        for (int f = 0; f <= 76; ++f) {
            mgr_frameCounter = host::mgr_frameCounter = f;
            host::buttonsPressed = f + round;
            buttonsPressed = 200 - f;
            host::nifiUpdateInput();
            if (f == 76) {
                // Four client packets went missing, including the lag history.
                assert(host::paused);
                lateRequest = host::tx[NIFI_CMD_INPUT_REQUEST];
                receive(lateRequest);
                host::receive(tx[NIFI_CMD_INPUT]);
                host::nifiUpdateInput();
            }
            assert(!host::paused);
            if (f == 0) previous = host::tx[NIFI_CMD_INPUT];
            if (f == 8) {
                // Lose this input and its first request. No new sample while paused.
                delayed = host::tx[NIFI_CMD_INPUT];
                for (int poll = 1; poll <= 10; ++poll) {
                    tx[NIFI_CMD_INPUT_REQUEST].clear();
                    nifiUpdateInput();
                    assert(paused);
                    assert(!tx[NIFI_CMD_INPUT_REQUEST].empty() == (poll == 1 || poll == 10));
                    buttonsPressed = 0;
                }
                oldRequest = tx[NIFI_CMD_INPUT_REQUEST];
                host::receive(oldRequest);
                assert(host::tx[NIFI_CMD_INPUT].size() == nifi::HEADER_SIZE + 6);
            }
            receive(host::tx[NIFI_CMD_INPUT]);
            if (f == 72) {
                receive(delayed);
                receive(delayed);
                host::tx[NIFI_CMD_INPUT].clear();
                host::receive(oldRequest);
                assert(host::tx[NIFI_CMD_INPUT].empty()); // Frame 8 has been evicted.
            }
            nifiUpdateInput();
            assert(REG_IME == 1 && host::REG_IME == 1);
            assert(!paused && *nifiOtherInputDest == f + round);
            assert(*nifiInputDest == (f < 4 ? 0xff : 200 - (f - 4)));
            assert(*nifiOtherInputDest == *host::nifiInputDest);
            assert(*nifiInputDest == *host::nifiOtherInputDest);
            if (f < 72 || f == 76) host::receive(tx[NIFI_CMD_INPUT]);
        }
        // The host already has its menu open; the client has not opened it.
        host::menuOn = true;
        fastForwardKey = fastForwardMode = true;
        shared.hyperSound = false;
        mgr_frameCounter = host::mgr_frameCounter = 81;
        if (type == LINK_CABLE && round == 1) {
            gameboy = &peer;
            gb2 = &primary;
        }
        failStop = type == LINK_CABLE && round == 2;
        for (int poll = 1; poll < 120; ++poll) {
            nifiUpdateInput();
            host::nifiUpdateInput();
            assert(handlerAttached && host::handlerAttached && paused && host::paused);
        }
        nifiUpdateInput();
        host::nifiUpdateInput();
        assert(!host::gb2 && gb2 == (failStop ? &peer : nullptr));
        assert(gameboy == &primary && primary.controllers[0] == buttonsPressed);
        assert(!handlerAttached && !host::handlerAttached && !nifiIsLinked() && !host::nifiIsLinked());
        assert(menuOn && host::menuOn && paused && host::paused);
        assert(!fastForwardKey && !fastForwardMode && shared.hyperSound);
        assert(!strcmp(host::message, "Connection lost."));
        assert(!strcmp(message, failStop ? "SRAM save failed. Retry link." : "Connection lost."));
        if (type == LINK_SGB)
            assert(primary.controllers[1] == 0xff && host::primary.controllers[1] == 0xff);
        if (failStop) {
            failStop = false;
            assert(mgr_stopGb2());
        }
        menuOn = host::menuOn = paused = host::paused = false;
    }
}

void checkSaveGate(bool client, int type, bool failPrimary, bool localLink = true) {
    simulatePeer = true;
    const int join[] = {16, KEY_A}, host[] = {32};
    keys = client ? join : host;
    nifiLinkType = type;
    gameboy = localLink ? &secondary : &primary; // Local Link after Swap Focus.
    gb2 = localLink ? &primary : nullptr;
    primary.ram = 11;
    secondary.ram = 22;
    secondary.rom.id = 2; // A previous wireless peer may have used a different ROM.
    primary.saved = secondary.saved = 0;
    Gameboy* failing = failPrimary ? &primary : &secondary;
    failing->writable = false;
    step = handshakes = resets = imports = receipts = 0;
    if (client) nifiClientMenu(); else nifiHostMenu();
    assert(!handshakes && !resets && !imports && !receipts);
    assert(!nifiInitialized && !nifiIsLinked());
    assert(gameboy == (localLink ? &secondary : &primary));
    assert(gb2 == (localLink ? &primary : nullptr));
    assert(primary.ram == 11 && secondary.ram == 22);

    failing->writable = true;
    step = 0;
    if (client) nifiClientMenu(); else nifiHostMenu();
    assert(nifiIsLinked() && resets == 1 && handshakes == int(client));
    assert(gameboy == &primary && secondary.saved == (localLink ? 22 : 0));
    assert(gb2 == (type == LINK_CABLE ? &peer : nullptr));
    if (client && type == LINK_SGB)
        assert(primary.saved == 11 && primary.ram == 99);
    else
        assert(primary.ram == 11);
    const int expected = client || type == LINK_CABLE;
    assert(imports == expected && receipts == expected);
    receiveSave(); // Replays after startup cannot replace live RAM.
    assert(imports == expected && receipts == 2 * expected);
    assert(handlerAttached && nifiOtherInputDest);
    assert(!canEndLocalLink());
    endLocalLinkFunc(0);
    assert(handlerAttached && nifiIsLinked() && nifiOtherInputDest);
    localLinkFunc(0);
    assert(!receivedSram && !nifiInitialized && !handlerAttached && !nifiOtherInputDest);
    assert(gameboy == &primary && gb2 == &secondary);
    secondary.writable = false;
    localLinkFunc(0);
    assert(!strcmp(message, "SRAM save failed. Retry link."));
    assert(gameboy == &primary && gb2 == &secondary && secondary.ram == 22);
    secondary.writable = true;
    localLinkFunc(0);
    assert(!strcmp(message, "Local link started.") && secondary.saved == 22);
    if (client) {
        gameboy = &secondary;
        gb2 = &primary;
    }
    menuOn = true;
    const int before = resets;
    primary.writable = secondary.writable = false;
    secondary.ram = 23;
    assert(canEndLocalLink());
    endLocalLinkFunc(0);
    assert(menuOn && paused && canEndLocalLink() && secondary.saved == 22);
    assert(gameboy == (client ? &secondary : &primary));
    assert(!strcmp(message, "P2 save failed. Try again."));
    secondary.writable = true;
    endLocalLinkFunc(0);
    assert(!menuOn && !paused && !gb2 && gameboy == &primary);
    assert(secondary.saved == 23 && resets == before && !canEndLocalLink());
    primary.writable = true;
}

int main(int argc, char** argv) {
    if (argv[1][0] == 'l') {
        checkRecovery(LINK_CABLE);
        checkRecovery(LINK_SGB);
        return 0;
    }
    if (argv[1][0] == 's') {
        const int wrongGame[] = {17, KEY_A};
        keys = wrongGame;
        simulatePeer = true;
        nifiLinkType = LINK_SGB;
        nifiClientMenu();
        assert(!handshakes && !resets && !imports && !nifiIsLinked());
        for (int mode = 0; mode < 2; ++mode) {
            autoSavingEnabled = mode;
            checkSaveGate(true, LINK_SGB, true, false);
            checkSaveGate(true, LINK_SGB, true);
            for (int type = LINK_CABLE; type <= LINK_SGB; ++type) {
                checkSaveGate(true, type, false);
                checkSaveGate(false, type, false);
            }
        }
        return 0;
    }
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
        const int wrongGame[] = {17, KEY_A};
        keys = wrongGame;
        simulatePeer = true;
        // A different ROM with an unexpected identity must not leave
        // the primary CPU mapped to the old, freed ROM cache.
        nifiClientMenu();
        assert(handshakes == 1 && resets == 1 && mapped && !gb2 && !nifiInitialized);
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
    failures = [case for case in ("menus", "client", "host", "remap", "ack", "save", "loss")
                if subprocess.run([str(exe), case], timeout=5).returncode]
    if failures:
        raise SystemExit(f"NiFi session checks failed: {failures}")
    print("PASS: DS NiFi cancellation, sampling, save guards/retry, local handoff, ROM remap and ACK retry")
    print("PASS: paired DS NiFi cable/SGB loss, ring wrap, timeout, menu return and reconnect isolation")
