#include "fakes.h"

// The same contract as firmware/rx/display.cpp: one refresh holds the clock for
// its scripted duration, during which the radio hears nothing, and is recorded
// with the snapshot it was given.

FakeDisplay fake_display;

uint32_t displayMinRefreshS() {
    return fake_display.min_refresh_s;
}

bool displayShow(const SceneInput &input) {
    FakeRefresh r = {};
    r.start = clockNow();
    r.input = input;
    fakeClockAdvance(fake_display.duration);
    r.end = clockNow();
    fake_display.refreshes.push_back(r);
    return fake_display.result;
}
