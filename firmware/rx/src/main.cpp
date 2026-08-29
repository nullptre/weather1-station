#include <Arduino.h>
#include <Adafruit_TinyUSB.h>

void setup() {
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

    pinMode(LED_BUILTIN, OUTPUT);

    Serial.println("Weather station starting");
}

void loop() {
    digitalWrite(LED_BUILTIN, LOW);
    Serial.println("LED ON");
    delay(1000);

    digitalWrite(LED_BUILTIN, HIGH);
    Serial.println("LED OFF");
    delay(1000);
}
