#include <stdio.h>
#include <string.h>
#include <unity.h>

#include <vector>

#include "pattern.h"

// The rx-display pattern scenarios: the joining shape's rules and families over
// many seeds, that one seed always draws one pattern, that the tiling covers
// the panel, and that its lines join across cells.

static const uint32_t SEEDS      = 10000;
static const uint32_t JOIN_SEEDS = 1000;

// The panel: epaper.h's EPAPER_WIDTH and EPAPER_HEIGHT, restated because
// epaper.h includes Arduino.h.
static const int16_t WIDTH  = 400;
static const int16_t HEIGHT = 300;

struct Segment {
    int16_t x0, y0, x1, y1;
};

static std::vector<Segment> segments;

static void record(int16_t x0, int16_t y0, int16_t x1, int16_t y1) {
    segments.push_back({x0, y0, x1, y1});
}

static void drawSeed(uint32_t seed) {
    segments.clear();
    patternDraw(patternStyle(seed), WIDTH, HEIGHT, record);
}

static char message[32];
static const char *forSeed(uint32_t seed) {
    snprintf(message, sizeof(message), "seed %lu", (unsigned long)seed);
    return message;
}

void setUp() {}
void tearDown() {}

// --- The joining shape ----------------------------------------------------------

static void test_every_shape_joins_its_midpoints_inside_its_quarter() {
    for (uint32_t seed = 0; seed < SEEDS; seed++) {
        const PatternStyle st = patternStyle(seed);
        const uint8_t      h  = st.cell / 2;
        const uint8_t      n  = st.points;
        if (st.family == PATTERN_JAGGED) {
            TEST_ASSERT_TRUE_MESSAGE(n >= 3 && n <= 5, forSeed(seed));
        } else {
            TEST_ASSERT_EQUAL_UINT8_MESSAGE(PATTERN_MAX_POINTS, n, forSeed(seed));
        }
        TEST_ASSERT_TRUE_MESSAGE(st.shape[0].x == h && st.shape[0].y == 0, forSeed(seed));
        TEST_ASSERT_TRUE_MESSAGE(st.shape[n - 1].x == 0 && st.shape[n - 1].y == h, forSeed(seed));
        for (uint8_t i = 1; i < n - 1; i++) {
            TEST_ASSERT_TRUE_MESSAGE(st.shape[i].x <= 0.92f * h, forSeed(seed));
            TEST_ASSERT_TRUE_MESSAGE(st.shape[i].y <= 0.92f * h, forSeed(seed));
        }
    }
}

static void test_cell_sizes_are_even_and_every_family_occurs() {
    uint32_t count[3] = {};
    for (uint32_t seed = 0; seed < SEEDS; seed++) {
        const PatternStyle st = patternStyle(seed);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(0, st.cell % 2, forSeed(seed));
        TEST_ASSERT_TRUE_MESSAGE(st.cell >= 18 && st.cell <= 36, forSeed(seed));
        count[st.family]++;
    }
    for (uint8_t f = 0; f < 3; f++) {
        TEST_ASSERT_TRUE(count[f] >= SEEDS * 25 / 100);
        TEST_ASSERT_TRUE(count[f] <= SEEDS * 42 / 100);
    }
}

// --- The tiling -----------------------------------------------------------------

static bool sameSegments(const std::vector<Segment> &a, const std::vector<Segment> &b) {
    return a.size() == b.size() && memcmp(a.data(), b.data(), a.size() * sizeof(Segment)) == 0;
}

static void test_a_seed_always_draws_the_same_pattern() {
    drawSeed(1);
    const std::vector<Segment> first = segments;
    drawSeed(1);
    TEST_ASSERT_TRUE(sameSegments(first, segments));
    drawSeed(2);
    TEST_ASSERT_FALSE(sameSegments(first, segments));
}

static int16_t minX, maxX, minY, maxY;

static void extent(int16_t x0, int16_t y0, int16_t x1, int16_t y1) {
    const int16_t xs[] = {x0, x1}, ys[] = {y0, y1};
    for (uint8_t i = 0; i < 2; i++) {
        minX = xs[i] < minX ? xs[i] : minX;
        maxX = xs[i] > maxX ? xs[i] : maxX;
        minY = ys[i] < minY ? ys[i] : minY;
        maxY = ys[i] > maxY ? ys[i] : maxY;
    }
}

static void test_the_pattern_reaches_every_edge_of_the_panel() {
    for (uint32_t seed = 0; seed < SEEDS; seed++) {
        minX = minY = INT16_MAX;
        maxX = maxY = INT16_MIN;
        patternDraw(patternStyle(seed), WIDTH, HEIGHT, extent);
        TEST_ASSERT_TRUE_MESSAGE(minX <= 0 && maxX >= WIDTH - 1, forSeed(seed));
        TEST_ASSERT_TRUE_MESSAGE(minY <= 0 && maxY >= HEIGHT - 1, forSeed(seed));
    }
}

// On the midpoint of a cell's edge, in the grid the style places.
static bool onEdgeMidpoint(const PatternStyle &st, int16_t x, int16_t y) {
    const int16_t gx = (x + st.offset_x) % st.cell;
    const int16_t gy = (y + st.offset_y) % st.cell;
    const int16_t h  = st.cell / 2;
    return (gx == 0 && gy == h) || (gx == h && gy == 0);
}

// Split into polylines wherever a segment does not start where the last ended:
// every polyline then starts and ends on an edge midpoint, where the
// neighbouring cell's line starts too.
static void test_the_lines_join_across_cells() {
    for (uint32_t seed = 0; seed < JOIN_SEEDS; seed++) {
        const PatternStyle st = patternStyle(seed);
        drawSeed(seed);
        size_t start = 0;
        for (size_t i = 1; i <= segments.size(); i++) {
            if (i < segments.size() && segments[i].x0 == segments[i - 1].x1 &&
                segments[i].y0 == segments[i - 1].y1) {
                continue;
            }
            TEST_ASSERT_TRUE_MESSAGE(onEdgeMidpoint(st, segments[start].x0, segments[start].y0),
                                     forSeed(seed));
            TEST_ASSERT_TRUE_MESSAGE(onEdgeMidpoint(st, segments[i - 1].x1, segments[i - 1].y1),
                                     forSeed(seed));
            start = i;
        }
    }
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_every_shape_joins_its_midpoints_inside_its_quarter);
    RUN_TEST(test_cell_sizes_are_even_and_every_family_occurs);
    RUN_TEST(test_a_seed_always_draws_the_same_pattern);
    RUN_TEST(test_the_pattern_reaches_every_edge_of_the_panel);
    RUN_TEST(test_the_lines_join_across_cells);
    return UNITY_END();
}
