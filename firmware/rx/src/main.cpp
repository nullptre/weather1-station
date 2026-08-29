#include <Arduino.h>
#include <Adafruit_TinyUSB.h>

// The XIAO nRF52840's "LED_BUILTIN" is one of three separate LEDs (red, green,
// blue) behind a single lens, so a color is just a mix of the three
// brightnesses. They share a common anode on 3V3, i.e. they are active LOW:
// pulling a pin low lights that channel, hence the `255 - value` below.
// analogWrite() drives the pins with hardware PWM at 8-bit resolution by
// default, and also takes care of configuring them as outputs.
static void setColor(uint8_t r, uint8_t g, uint8_t b) {
    analogWrite(LED_RED,   255 - r);
    analogWrite(LED_GREEN, 255 - g);
    analogWrite(LED_BLUE,  255 - b);
}

void setup() {
    // Boot indicator: green while setup() runs. This is the earliest the sketch
    // gets control (the core has already initialised the clocks, USB, etc.), so
    // it covers everything below — most visibly the USB CDC wait. Keep it as
    // the first statement so any code added later to setup() stays covered.
    setColor(0, 255, 0);

    // Not needed here: we build with CFG_DEBUG=1 (see platformio.ini), and at
    // that level the core already runs `if(!Serial) Serial.begin(115200);`
    // before calling setup() (cores/nRF5/main.cpp:57), so the USB CDC
    // interface is registered for us.
    // Use #if CFG_DEBUG to disable debugging code. Exception: Serial.println() is
    // safe to use in any case because it already has a guard when the serial is turned off:
    // println() → Print::print() → write() → isValid() is false → returns 0. Same guard in read() (returns -1), peek() (-1), flush() (returns), availableForWrite() (0), available() (0), operator bool() (false).

    // USB CDC: wait (briefly) for the host to open the port, otherwise the
    // first messages are printed before the monitor attaches and are lost.
    // Bounded so the board still runs standalone on battery.
    while (!Serial && millis() < 5000) {
        delay(10);
    }

    // random() is a deterministic pseudo-random sequence: without a seed every
    // reset produces the same colors. A0 (= D0) is left unconnected, so its
    // floating ADC reading is noisy enough to vary the sequence per boot.
    randomSeed(analogRead(A0));

    Serial.println("Weather station starting");

    setColor(0, 0, 0);  // boot done, LED off
}

void loop() {
    uint8_t r = min(random(5) * 64, 255);  // random(n) returns 0..n-1
    uint8_t g = min(random(5) * 64, 255);
    uint8_t b = min(random(5) * 64, 255);

    setColor(r, g, b);
    Serial.printf("LED ON  r=%u g=%u b=%u\n", r, g, b);
    delay(1000);

    setColor(0, 0, 0);
    Serial.println("LED OFF");
    delay(1000);
}
