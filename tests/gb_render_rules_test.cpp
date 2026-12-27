#include "gb_render_rules.h"

#include <assert.h>

static void testWindowClipping() {
    gb_render::WindowSpan span = gb_render::windowSpan(7, 20, 20, true);
    assert(span.visible && span.screenStart == 0 && span.sourceStart == 0);

    span = gb_render::windowSpan(0, 20, 20, true);
    assert(span.visible && span.screenStart == 0 && span.sourceStart == 7);

    span = gb_render::windowSpan(166, 20, 20, true);
    assert(span.visible && span.screenStart == 159 && span.width == 1);

    assert(!gb_render::windowSpan(167, 20, 20, true).visible);
    assert(!gb_render::windowSpan(7, 144, 144, true).visible);

    // WX changes are evaluated per scanline. Hidden lines do not consume the
    // window's internal Y counter; making WX visible resumes from that line.
    int line = -1;
    line = gb_render::nextWindowLine(line, false, 20, 20, 167, true);
    assert(line == -1);
    line = gb_render::nextWindowLine(line, false, 21, 20, 166, true);
    assert(line == 0);
    line = gb_render::nextWindowLine(line, false, 22, 20, 0, true);
    assert(line == 1);
    assert(gb_render::nextWindowLine(line, false, 23, 20, 7, false) == 1);
    assert(gb_render::nextWindowLine(-2, true, 40, 35, 7, true) == 5);
    assert(gb_render::nextWindowLine(-1, false, 19, 20, 7, true) == -1);
}

static void testSpriteOrder() {
    gb_render::SpriteRef sprites[] = {{0, 20}, {1, 10}, {2, 10}, {3, 30}};
    gb_render::sortSpritesForDrawing(sprites, 4, true);
    assert(sprites[0].index == 3);
    assert(sprites[1].index == 0);
    assert(sprites[2].index == 2);
    assert(sprites[3].index == 1);

    gb_render::sortSpritesForDrawing(sprites, 4, false);
    assert(sprites[0].index == 3);
    assert(sprites[3].index == 0);
}

static void testCgbPriorityCancellation() {
    assert(gb_render::cgbSpriteWins(false, true, 3, true));
    assert(gb_render::cgbSpriteWins(true, true, 0, true));
    assert(!gb_render::cgbSpriteWins(true, true, 2, false));
    assert(!gb_render::cgbSpriteWins(true, false, 2, true));
    assert(gb_render::cgbSpriteWins(true, false, 2, false));
}

static void testWindowCrossesSprite() {
    // An opaque OBJ at x=80 crosses a priority window over an ordinary BG.
    // Each row is the WX sampled for that line, not a dot-accurate PPU model.
    const struct {
        uint8_t wx, color;
        bool behind, priority;
        int windowLine;
        char winner;
    } rows[] = {
        {88, 2, false, true,  0, 'O'}, // window starts one pixel to the right
        {87, 2, false, true,  1, 'W'},
        {87, 0, true,  true,  2, 'O'},
        {167,2, true,  true,  2, 'B'},
        {0,  3, true,  false, 3, 'O'},
        {7,  3, true,  true,  4, 'W'},
    };
    int line = -1, ly = 20;
    for (const auto& row : rows) {
        const auto span = gb_render::windowSpan(row.wx, 20, ly, true);
        const bool win = span.visible && span.screenStart <= 80;
        line = gb_render::nextWindowLine(line, false, ly++, 20, row.wx, true);
        assert(line == row.windowLine);
        const bool obj = gb_render::cgbSpriteWins(row.priority, win, row.color, row.behind);
        assert((obj ? 'O' : win ? 'W' : 'B') == row.winner);
    }
}

int main() {
    testWindowClipping();
    testSpriteOrder();
    testCgbPriorityCancellation();
    testWindowCrossesSprite();
    return 0;
}
