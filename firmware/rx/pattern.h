#ifndef PATTERN_H
#define PATTERN_H

#include <stdint.h>

// The receiver's background: a Truchet tiling in 1 px lines, drawn afresh at
// every refresh from a 32-bit seed. Why, and why any shape in it joins up:
// _spec/receiver-display.md, "The Background Pattern". The requirements are the
// `rx-display` capability in OpenSpec.
//
// Pure: the seed decides everything, through a generator that runs the same on
// the host and on the board, so the host tests check the pattern's rules.

// The joining shape's family, one per refresh, with equal odds.
enum PatternFamily : uint8_t {
    PATTERN_JAGGED,        // a jagged line through 1 to 3 random points
    PATTERN_SUPERELLIPSE,  // a superellipse quarter, exponent 0.6 to 3
    PATTERN_BEZIER,        // a cubic Bezier curve with two random handles
};

// The most points a shape has: a curve's 24 segments.
static const uint8_t PATTERN_MAX_POINTS = 25;

struct PatternPoint {
    uint8_t x, y;
};

// One refresh's pattern.
struct PatternStyle {
    uint8_t       cell;  // the cells' side in px: even, 18 to 36
    PatternFamily family;
    // The shape in the top-left corner's frame, from (cell / 2, 0) on the top
    // edge to (0, cell / 2) on the left. Every point between is at most
    // 0.92 * cell / 2 on both axes, inside the corner's quarter and clear of
    // the centre. Each cell mirrors it into two opposite corners.
    uint8_t       points;
    PatternPoint  shape[PATTERN_MAX_POINTS];
    uint8_t       offset_x;  // the grid starts this far left of the panel
    uint8_t       offset_y;  // and this far above it
    uint32_t      state;     // the generator, for each cell's choice of corners
};

typedef void (*PatternLine)(int16_t x0, int16_t y0, int16_t x1, int16_t y1);

PatternStyle patternStyle(uint32_t seed);

// Hands every segment of the pattern over a width x height panel to `line`.
// The cells along the edges reach past the panel, so a segment's ends can lie
// off it; `line` clips.
void patternDraw(const PatternStyle &style, int16_t width, int16_t height, PatternLine line);

#endif  // PATTERN_H
