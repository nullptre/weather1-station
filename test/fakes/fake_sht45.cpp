#include "fakes.h"

FakeSensor fake_sensor;

bool sht45Present() {
    return fake_sensor.present;
}

Sht45Result sht45Measure(uint16_t *t_word, uint16_t *rh_word, uint8_t *attempts) {
    fake_log += 'M';
    fake_sensor.measures++;
    fakeClockAdvance(fake_sensor.duration);
    *attempts = fake_sensor.attempts;
    if (fake_sensor.result == SHT45_RESULT_OK) {
        *t_word  = fake_sensor.t_word;
        *rh_word = fake_sensor.rh_word;
    }
    return fake_sensor.result;
}
