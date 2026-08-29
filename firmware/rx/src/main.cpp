#include <Arduino.h>
#include <Adafruit_TinyUSB.h>

void setup() {
    Serial.begin(115200);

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
