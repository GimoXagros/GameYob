#define _CRT_SECURE_NO_WARNINGS
#define GBPRINTER_TEST
#include "../platform/common/gbprinter.cpp"
#include <cassert>
#include <cstdarg>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

static int icon = ICON_NULL;
static char lastLog[512];
void displayIcon(int value) { icon = value; }
void printLog(const char* format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(lastLog, sizeof(lastLog), format, args);
    va_end(args);
}

static unsigned le32(const std::vector<u8>& data, size_t offset) {
    return data.at(offset) | (unsigned(data.at(offset + 1)) << 8) |
           (unsigned(data.at(offset + 2)) << 16) |
           (unsigned(data.at(offset + 3)) << 24);
}
static std::vector<u8> bytes(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    assert(file.good());
    return std::vector<u8>((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
}
static u8 sendPacket(u8 cmd, const std::vector<u8>& data = {},
                     u8 compressed = 0, bool validChecksum = true) {
    assert(data.size() < 65536);
    unsigned check = cmd + compressed + (data.size() & 255) + (data.size() >> 8);
    assert(sendGbPrinterByte(0x88) == 0);
    assert(sendGbPrinterByte(0x33) == 0);
    sendGbPrinterByte(cmd);
    sendGbPrinterByte(compressed);
    sendGbPrinterByte(static_cast<u8>(data.size()));
    sendGbPrinterByte(static_cast<u8>(data.size() >> 8));
    for (u8 b : data) { sendGbPrinterByte(b); check += b; }
    check = (check + (validChecksum ? 0 : 1)) & 0xffff;
    sendGbPrinterByte(static_cast<u8>(check));
    sendGbPrinterByte(static_cast<u8>(check >> 8));
    assert(sendGbPrinterByte(0) == 0x81);
    return sendGbPrinterByte(0);
}
static void finishPrint(int frames = 120) {
    updateGbPrinter();
    assert(sendPacket(0x0f) == 0x06);
    for (int i = 0; i < frames; ++i) updateGbPrinter();
    assert(icon == ICON_NULL);
    assert(sendPacket(0x0f) == 0x04);
}

static void printAn6jStrips(u8 exposure = 0x3f) {
    for (int count : {8, 1}) {
        assert(sendPacket(1) == 0);
        assert(sendPacket(0x0f) == 0);
        const u8 fill = count == 8 ? 0xff : 0x00;
        // Five RLE runs of 128 bytes make one 160x16 DATA packet.
        const std::vector<u8> row = {0xfe, fill, 0xfe, fill, 0xfe, fill,
                                     0xfe, fill, 0xfe, fill};
        for (int i = 0; i < count; ++i)
            assert(sendPacket(4, row, 1) == (i ? 0x08 : 0));
        assert(sendPacket(0x0f) == 0x08);
        assert(sendPacket(4) == 0x08);
        // AN6J retries the strip instead of printing if Full is missing.
        assert(sendPacket(0x0f) == 0x0c);
        assert(sendPacket(0x0f) == 0x0c);
        const u8 margin = count == 8 ? 0x10 : 0x13;
        assert(sendPacket(2, {1, margin, 0, exposure}) == 0x08);
        finishPrint(count * 16);
    }
    assert(sendPacket(1) == 0 && sendPacket(0x0f) == 0);
}

static void checkAn6jStrips(const std::filesystem::path& dir) {
    const std::string base = (dir / "strips").string();
    printerTestRomTitle = "TOPNARIKIRIAN6J";
    printerSetTestBasename(base.c_str());
    initGbPrinter();
    printAn6jStrips();
    const auto first = bytes(dir / "strips-0.bmp");
    assert(first[54] == 255 && first[58] == 170 && first[62] == 85 && first[66] == 0);
    assert(!std::filesystem::exists(dir / "strips-1.bmp"));
    assert(int32_t(le32(first, 22)) == -144 && first.size() == 70 + 80 * 144);
    assert(le32(first, 2) == first.size() && le32(first, 34) == 80 * 144);
    assert(first[70] == 0x33 && first[70 + 80 * 128 - 1] == 0x33);
    assert(first[70 + 80 * 128] == 0 && first.back() == 0);

    // 125% and 75% use the same zero palette as 100%, but different exposure bytes.
    printAn6jStrips(0x7f);
    const auto dark = bytes(dir / "strips-1.bmp");
    assert(dark.size() == first.size() && dark[70] == 0x33 && dark.back() == 0);
    assert(dark[54] == 255 && dark[58] == 149 && dark[62] == 42 && dark[66] == 0);
    printAn6jStrips(0);
    const auto light = bytes(dir / "strips-2.bmp");
    assert(light.size() == first.size() && light[70] == 0x33 && light.back() == 0);
    assert(light[54] == 255 && light[58] == 191 && light[62] == 127 && light[66] == 64);
    assert(!std::filesystem::exists(dir / "strips-3.bmp"));

    // Direct launch: the FAT fallback loses the directory, and cwd is the launcher.
    namespace fs = std::filesystem;
    const auto roms = dir / "ROMs" / "GB(C)";
    const auto cwd = fs::current_path();
    assert(fs::create_directories(roms));
    fs::current_path(dir);
    const std::string path = roms.generic_string() + "/게임.gbc";
    printerSetTestBasename("11D94C20", path.c_str());
    initGbPrinter();
    printAn6jStrips();
    initGbPrinter();
    printAn6jStrips();
    fs::current_path(cwd);
    assert(!fs::exists(dir / "11D94C20-0.bmp"));
    assert(bytes(roms / "11D94C20-0.bmp") == first);
    assert(bytes(roms / "11D94C20-1.bmp") == first);
    assert(!fs::exists(roms / "11D94C20-2.bmp"));
    makeOutputPathStable("11D94C20", "fat:/ROMs/GB(C)/게임.gbc");
    assert(std::string(outputBase) == "fat:/ROMs/GB(C)/11D94C20");
    makeOutputPathStable("fat:/ROMs/game", "fat:/ROMs/game.gbc");
    assert(std::string(outputBase) == "fat:/ROMs/game");
    makeOutputPathStable("11D94C20", ("/" + std::string(MAX_FILENAME_LEN, 'a') + "/game.gbc").c_str());
    assert(!outputBase[0]);

    // Switching games must restore the explicit white map and normal page boundaries.
    printerTestRomTitle = "OTHER";
    printerSetTestBasename(base.c_str());
    initGbPrinter();
    printAn6jStrips(0x7f);
    const auto blank = bytes(dir / "strips-3.bmp");
    assert(blank.size() == 70 + 80 * 128 && blank[70] == 0 && blank[58] == 170);
    assert(bytes(dir / "strips-4.bmp").size() == 70 + 80 * 16);
}

static void checkContinuation(const std::filesystem::path& dir) {
    namespace fs = std::filesystem;
    const std::string base = (dir / "page").string();
    printerSetTestBasename(base.c_str());
    initGbPrinter();
    auto strip = [](u8 margin, u8 colors) {
        assert(sendPacket(1) == 0);
        sendPacket(4, std::vector<u8>(640, 0xff));
        sendPacket(4);
        assert(sendPacket(2, {1, margin, colors, 0x40}) == 0x08);
    };
    strip(0x10, 0xe4);
    finishPrint();
    const auto path = dir / "page-0.bmp";
    const auto prior = bytes(path);
    for (int failure : {1, 2, 3}) {
        printerTestFailure = failure;
        strip(0, 0x1b);
        updateGbPrinter();
        assert(sendPacket(0x0f) == 0x48 && bytes(path) == prior);
        assert(!fs::exists(path.string() + ".tmp") && !fs::exists(path.string() + ".bak"));
    }
    printerTestFailure = 0;
    sendPacket(2, {1, 0, 0x1b, 0x40});
    finishPrint();
    strip(3, 0xe4);
    finishPrint();
    const auto page = bytes(path);
    assert(page.size() == 70 + 48 * 80 && page[70] == 0x33);
    assert(page[70 + 80 * 16] == 0 && page.back() == 0x33);
    strip(0x13, 0xe4);
    finishPrint();
    assert(bytes(path) == page && bytes(dir / "page-1.bmp") == prior);
    strip(0x10, 0xe4);
    finishPrint();
    initGbPrinter();
    strip(3, 0xe4);
    finishPrint();
    assert(bytes(dir / "page-2.bmp") == prior && bytes(dir / "page-3.bmp") == prior);
    strip(0x10, 0xe4);
    finishPrint();
    for (int i = 0; i < 601; ++i) updateGbPrinter();
    strip(3, 0xe4);
    finishPrint();
    assert(bytes(dir / "page-4.bmp") == prior && bytes(dir / "page-5.bmp") == prior);
    strip(0x10, 0xe4);
    finishPrint();
    const auto replaced = dir / "page-6.bmp";
    std::ofstream(replaced, std::ios::binary) << "user file";
    strip(3, 0xe4);
    updateGbPrinter();
    assert(sendPacket(0x0f) == 0x48 && fs::file_size(replaced) == 9);
    assert(!fs::exists(replaced.string() + ".tmp"));
    initGbPrinter();
    strip(0x13, 0); // An explicit white map with normal exposure remains white.
    finishPrint();
    const auto white = bytes(dir / "page-7.bmp");
    assert(white[70] == 0 && white[54] == 255);
    // A different 128-line print must not absorb AN6J's separate footer pattern.
    sendPacket(1);
    for (int i = 0; i < 8; ++i) sendPacket(4, std::vector<u8>(640, 0xff));
    sendPacket(4);
    sendPacket(2, {1, 0x10, 0xe4, 0x40});
    finishPrint(128);
    sendPacket(1);
    sendPacket(4, std::vector<u8>(640, 0xff));
    sendPacket(4);
    sendPacket(2, {1, 0x13, 0, 0x3f});
    finishPrint();
    assert(fs::exists(dir / "page-9.bmp"));
}

int main() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() /
        ("gameyob-printer-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(fs::create_directory(dir));
    checkAn6jStrips(dir);
    checkContinuation(dir);
    const std::string base = (dir / "synthetic").string();
    printerSetTestBasename(base.c_str());
    initGbPrinter();
    assert(sendPacket(1) == 0);
    assert(sendPacket(0x0f) == 0);
    std::vector<u8> tile(16, 0);
    for (int i = 0; i < 16; i += 2) tile[i] = 0xff; // color index 1.
    // The checksum flag belongs to this packet, not the following retry.
    assert(sendPacket(4, tile, 0, false) == CHECKSUM_ERROR);
    assert(imageSize == 0 && (status & CHECKSUM_ERROR));
    assert(sendPacket(4, tile) == 0);
    assert(imageSize == 16 && (status & READY));
    sendPacket(4, std::vector<u8>(16, 0)); // Split DATA, same sheet.
    assert(imageSize == 32);
    unsigned retained = imageSize;
    assert(sendPacket(4, std::vector<u8>(16, 0xff), 0, false) ==
           (READY | CHECKSUM_ERROR));
    assert(imageSize == retained && image[0] == 0xff);
    assert(sendPacket(2, {1, 0x13, 0xe4, 0x40}, 0, false) & READY);
    assert(printCounter == 0 && imageSize == retained);
    // A truncated RLE run and an oversized packet cannot alter prior DATA.
    sendPacket(4, {0x82}, 1);
    assert((status & PACKET_ERROR) && imageSize == retained);
    sendPacket(4, {0x7f, 0x12}, 1);
    assert((status & PACKET_ERROR) && imageSize == retained);
    sendPacket(4, {0xff}, 1); // Missing repeated byte is invalid.
    assert((status & PACKET_ERROR) && imageSize == retained);
    sendPacket(4, {0xff, 0x12}, 1); // Manual: 0xFF repeats 129 bytes.
    assert(imageSize == retained + 129);
    retained = imageSize;
    sendPacket(4, std::vector<u8>(641, 0));
    assert((status & PACKET_ERROR) && imageSize == retained);
    sendPacket(4);
    sendPacket(2, {2, 0, 0xe4, 0x40});
    assert((status & PACKET_ERROR) && printCounter == 0);
    sendPacket(4); // Empty DATA required before PRINT.
    assert(sendPacket(0x0f) == 0x0c);
    sendPacket(2, {1, 0x13, 0xe4, 0x40}, 1); // Compression is DATA-only.
    assert((status & PACKET_ERROR) && !printCounter);
    sendPacket(2, {1, 0x13, 0xe4, 0x40});
    const fs::path first = dir / "synthetic-0.bmp";
    printerTestFailure = 1;
    updateGbPrinter();
    assert(!fs::exists(first) && imageSize == retained && (status & READY));
    assert(std::string(lastLog).find("write/flush") != std::string::npos);
    // Failed host writes must end guest polling with ER2, not READY forever.
    assert(sendPacket(0x0f) == 0x48);
    assert(sendPacket(0x0f) == 0x48);
    sendPacket(2, {1, 0x13, 0xe4, 0x40});
    printerTestFailure = 2;
    updateGbPrinter();
    assert(!fs::exists(first) && imageSize == retained);
    assert(sendPacket(0x0f) == 0x48);
    sendPacket(2, {1, 0x13, 0xe4, 0x40});
    printerTestFailure = 3;
    updateGbPrinter();
    assert(!fs::exists(first) && imageSize == retained);
    assert(sendPacket(0x0f) == 0x48 && icon == ICON_NULL);
    printerTestFailure = 0;
    sendPacket(2, {1, 0x13, 0xe4, 0x40});
    assert(sendPacket(1) == READY); // Accepted job waiting for its first VBlank.
    updateGbPrinter();
    assert(sendPacket(1) == (PRINTING | IMAGE_FULL)); // INIT ignored while busy.
    finishPrint();
    assert(sendPacket(1) == 0); // New connection must not see stale completion.
    const auto bmp = bytes(first); // Independent BMP layout/pixel assertions.
    assert(bmp.size() == 70 + 160 * 16 / 2);
    assert(bmp[0] == 'B' && bmp[1] == 'M');
    assert(le32(bmp, 2) == bmp.size() && le32(bmp, 10) == 70);
    assert(le32(bmp, 18) == 160 && int32_t(le32(bmp, 22)) == -16);
    assert(bmp[28] == 4 && le32(bmp, 34) == 1280);
    assert(bmp[70] == 0x11 && bmp[71] == 0x11); // First tile row.
    assert(bmp[78] == 0 && bmp[70 + 80 * 8] == 0);
    assert(bmp[54] == 255 && bmp[58] == 170);
    // Existing output survives a later failed job. RLE literal then repeat.
    sendPacket(4, {0x00, 0xff, 0x80, 0x00}, 1);
    assert(imageSize == 3);
    sendPacket(4);
    sendPacket(2, {1, 0, 0xe4, 0x40});
    printerTestFailure = 2;
    updateGbPrinter();
    assert(bytes(first) == bmp && !fs::exists(dir / "synthetic-1.bmp"));
    printerTestFailure = 0;
    sendPacket(2, {1, 0, 0xe4, 0x40});
    finishPrint();
    assert(fs::exists(dir / "synthetic-1.bmp"));
    // ROM switch/reset owns a new basename and discards the old pending job.
    sendPacket(4, tile);
    const std::string secondBase = (dir / "next-rom").string();
    printerSetTestBasename(secondBase.c_str());
    initGbPrinter();
    assert(imageSize == 0);
    sendPacket(4, tile);
    sendPacket(4);
    sendPacket(2, {1, 0, 0xe4, 0x40});
    finishPrint();
    assert(fs::exists(dir / "next-rom-0.bmp"));
    assert(!fs::exists(dir / "synthetic-2.bmp"));
    // A missing output directory is distinct from a malformed packet.
    const std::string badBase = (dir / "missing" / "broken").string();
    printerSetTestBasename(badBase.c_str());
    initGbPrinter();
    sendPacket(4, tile);
    assert(sendPacket(1, {}, 0, false) == (READY | CHECKSUM_ERROR));
    assert(imageSize == 16);
    assert(sendPacket(1) == 0 && imageSize == 0);
    sendPacket(4, tile);
    sendPacket(4);
    sendPacket(2, {1, 0, 0xe4, 0x40});
    updateGbPrinter();
    assert(imageSize == 16 && !fs::exists(dir / "missing"));
    assert(std::string(lastLog).find("open failed") != std::string::npos);
    assert(sendPacket(0x0f) == 0x48);
    // Incomplete packets time out without accepting partial image bytes.
    sendGbPrinterByte(0x88);
    sendGbPrinterByte(0x33);
    sendGbPrinterByte(4);
    for (int i = 0; i < 6; ++i) updateGbPrinter();
    assert(phase == 0 && imageSize == 16);
    // Captured relative output directory survives a later cwd change.
    const fs::path originalCwd = fs::current_path();
    fs::current_path(dir);
    printerSetTestBasename("relative");
    initGbPrinter();
    fs::current_path(originalCwd);
    sendPacket(4, tile);
    sendPacket(4);
    sendPacket(2, {1, 0, 0xe4, 0x40});
    finishPrint();
    assert(fs::exists(dir / "relative-0.bmp"));
    // Encoded packet size and expanded printer RAM capacity are independent.
    initGbPrinter();
    std::vector<u8> sixRepeats;
    for (int i = 0; i < 6; ++i) {
        sixRepeats.push_back(0xff);
        sixRepeats.push_back(0x12);
    }
    sendPacket(4, sixRepeats, 1);
    assert(imageSize == 774 && image[0] == 0x12 && image[773] == 0x12);
    sendPacket(4, {0x80, 0x42, 0xff}, 1); // Valid prefix, truncated tail.
    assert((status & PACKET_ERROR) && imageSize == 774 &&
           image[774] == 0 && image[0] == 0x12);
    std::vector<u8> fillRemaining;
    for (int i = 0; i < 56; ++i) {
        fillRemaining.push_back(0xff);
        fillRemaining.push_back(0x34);
    }
    fillRemaining.push_back(0x80); // 56*129 + 2 = 7,226 bytes.
    fillRemaining.push_back(0x56);
    sendPacket(4, fillRemaining, 1);
    assert(imageSize == MAX_IMAGE && image[773] == 0x12 &&
           image[774] == 0x34 && image[MAX_IMAGE - 1] == 0x56);
    sendPacket(4, {0x80, 0x99}, 1); // 2 expanded bytes over capacity.
    assert((status & PACKET_ERROR) && imageSize == MAX_IMAGE &&
           image[0] == 0x12 && image[MAX_IMAGE - 1] == 0x56);
    sendPacket(4, {0xff}, 1); // Truncated stream cannot alter full image.
    assert((status & PACKET_ERROR) && imageSize == MAX_IMAGE &&
           image[0] == 0x12 && image[MAX_IMAGE - 1] == 0x56);
    std::cout << "gbprinter_test PASS synthetic output: " << dir.string() << "\n";
}
