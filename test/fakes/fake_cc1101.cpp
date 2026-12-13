#include <string.h>

#include "fakes.h"

FakeRadio fake_radio;

bool cc1101Present() {
    return fake_radio.present;
}

Cc1101SendResult cc1101Send(const uint8_t *payload, uint8_t len) {
    fake_log += 'S';
    fake_radio.sends++;
    fake_radio.sent_at = scheduleNow();
    fake_radio.len = len <= sizeof(fake_radio.payload) ? len : sizeof(fake_radio.payload);
    memcpy(fake_radio.payload, payload, fake_radio.len);
    fakeClockAdvance(fake_radio.duration);
    return fake_radio.result;
}
