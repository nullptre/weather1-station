#include "pattern.h"

#include <math.h>

static const uint8_t CURVE_SEGMENTS = PATTERN_MAX_POINTS - 1;
static const float   QUARTER_TURN   = 1.5707964f;

// murmur3's finaliser. xorshift's first outputs from nearby seeds are
// correlated, and the host tests feed sequential seeds.
static uint32_t fmix32(uint32_t h) {
    h ^= h >> 16;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    h *= 0xc2b2ae35u;
    h ^= h >> 16;
    return h;
}

// xorshift32: the same sequence on the host and on the board, which rand() is
// not.
static uint32_t next(uint32_t &s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

// A float from lo up to hi.
static float between(uint32_t &s, float lo, float hi) {
    return lo + (hi - lo) * (float)(next(s) >> 8) * (1.0f / 16777216.0f);
}

// Appends a point between the shape's two ends, rounded and held at most
// `limit` on both axes.
static void addPoint(PatternStyle &st, float x, float y, uint8_t limit) {
    PatternPoint &p = st.shape[st.points++];
    p.x             = (uint8_t)(x + 0.5f);
    p.y             = (uint8_t)(y + 0.5f);
    if (p.x > limit) {
        p.x = limit;
    }
    if (p.y > limit) {
        p.y = limit;
    }
}

PatternStyle patternStyle(uint32_t seed) {
    PatternStyle st;
    uint32_t     s = fmix32(seed);
    if (s == 0) {
        s = 1;  // xorshift never leaves zero
    }

    // Even, so the midpoint every corner aims at is a whole pixel.
    st.cell   = (uint8_t)(18 + 2 * (next(s) % 10));
    st.family = (PatternFamily)(next(s) % 3);

    const uint8_t h     = st.cell / 2;
    const uint8_t limit = (uint8_t)(h * 92 / 100);
    const float   hf    = h;

    st.points             = 0;
    st.shape[st.points++] = {h, 0};
    switch (st.family) {
        case PATTERN_JAGGED: {
            // Points at angles from the corner, sorted, so the line runs from
            // the top edge round to the left.
            const uint8_t count = 1 + next(s) % 3;
            float         angle[3];
            for (uint8_t i = 0; i < count; i++) {
                angle[i] = between(s, 0.15f, 1.42f);
                for (uint8_t j = i; j > 0 && angle[j - 1] > angle[j]; j--) {
                    const float t = angle[j];
                    angle[j]      = angle[j - 1];
                    angle[j - 1]  = t;
                }
            }
            for (uint8_t i = 0; i < count; i++) {
                const float r = between(s, 0.35f, 1.15f) * hf;
                addPoint(st, r * cosf(angle[i]), r * sinf(angle[i]), limit);
            }
            break;
        }
        case PATTERN_SUPERELLIPSE: {
            // |x|^p + |y|^p = h^p; log-uniform p makes stars (p < 1) about a
            // third of the time.
            const float p = 0.6f * powf(5.0f, between(s, 0.0f, 1.0f));
            for (uint8_t i = 1; i < CURVE_SEGMENTS; i++) {
                const float t = QUARTER_TURN * i / CURVE_SEGMENTS;
                addPoint(st, hf * powf(cosf(t), 2.0f / p), hf * powf(sinf(t), 2.0f / p), limit);
            }
            break;
        }
        case PATTERN_BEZIER: {
            // Handles at (h, c1 h) and (c2 h, h), so the curve leaves both
            // midpoints at right angles to their edges.
            const float c1 = between(s, 0.15f, 0.9f);
            const float c2 = between(s, 0.15f, 0.9f);
            for (uint8_t i = 1; i < CURVE_SEGMENTS; i++) {
                const float t = (float)i / CURVE_SEGMENTS;
                const float u = 1.0f - t;
                addPoint(st, hf * (u * u * u + 3 * u * u * t + 3 * u * t * t * c2),
                         hf * (3 * u * u * t * c1 + 3 * u * t * t + t * t * t), limit);
            }
            break;
        }
    }
    st.shape[st.points++] = {0, h};

    st.offset_x = (uint8_t)(next(s) % st.cell);
    st.offset_y = (uint8_t)(next(s) % st.cell);
    st.state    = s;
    return st;
}

// The shape mirrored into the corner at (ox, oy), its axes pointing sx and sy.
static void drawCorner(const PatternStyle &st, int16_t ox, int16_t oy, int8_t sx, int8_t sy,
                       PatternLine line) {
    for (uint8_t i = 1; i < st.points; i++) {
        line(ox + sx * st.shape[i - 1].x, oy + sy * st.shape[i - 1].y,
             ox + sx * st.shape[i].x, oy + sy * st.shape[i].y);
    }
}

void patternDraw(const PatternStyle &st, int16_t width, int16_t height, PatternLine line) {
    uint32_t      s = st.state;
    const int16_t c = st.cell;
    for (int16_t y = -st.offset_y; y < height; y += c) {
        for (int16_t x = -st.offset_x; x < width; x += c) {
            if (next(s) >> 31) {
                drawCorner(st, x + c, y, -1, 1, line);  // top-right
                drawCorner(st, x, y + c, 1, -1, line);  // bottom-left
            } else {
                drawCorner(st, x, y, 1, 1, line);           // top-left
                drawCorner(st, x + c, y + c, -1, -1, line);  // bottom-right
            }
        }
    }
}
