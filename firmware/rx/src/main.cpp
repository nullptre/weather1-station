#include <Arduino.h>
#include <Adafruit_TinyUSB.h>

void setup() {
    Serial.begin(115200);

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
