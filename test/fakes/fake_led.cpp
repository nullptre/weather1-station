#include "fakes.h"

// The same contract as firmware/rx/led.cpp: every call is recorded with the
// clock's tick, so a test can tell when each colour was lit and for how long.

FakeLed fake_led;

void ledSet(bool red, bool green, bool blue) {
    fake_led.calls.push_back({clockNow(), red, green, blue});
}
