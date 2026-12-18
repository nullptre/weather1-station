#include <Arduino.h>

#include "led.h"

// Active LOW. digitalWrite() rather than analogWrite(), which would leave the
// PWM peripheral running
// (_spec/lessons-learned/power-budget-and-onboard-telemetry.md §2).
void ledSet(bool red, bool green, bool blue) {
    digitalWrite(LED_RED, red ? LOW : HIGH);
    digitalWrite(LED_GREEN, green ? LOW : HIGH);
    digitalWrite(LED_BLUE, blue ? LOW : HIGH);
}
