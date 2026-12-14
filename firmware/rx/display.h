#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdint.h>

#include "scene.h"

// The receiver's panel, as its step refreshes it. The board links display.cpp
// behind this header, over the e-paper driver; the host tests link a fake
// (_spec/hardware-architecture.md §21). No Arduino types here for that reason.

// The panel's minimum interval between refreshes, in seconds: epaper.h's
// EPAPER_MIN_REFRESH_MS, passed on so the receiver never restates it.
uint32_t displayMinRefreshS();

// Add the receiver's own rail voltage and USB state to `input`, compose the
// scene, draw it and show it. The panel is asleep and parked afterwards on
// every path. Returns false if the panel was absent, declined, or timed out.
// Each refresh the panel takes shows the opposite polarity to the one before,
// black on white first; one that returns false does not change it.
bool displayShow(const SceneInput &input);

#endif  // DISPLAY_H
