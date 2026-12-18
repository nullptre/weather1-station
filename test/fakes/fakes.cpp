#include "fakes.h"

std::string fake_log;

void fakesReset() {
    fakeClockReset();
    fakeScheduleReset();
    fake_log.clear();
    fake_radio  = FakeRadio();
    fake_sensor = FakeSensor();
    fake_pack   = FakePack();
    fake_display = FakeDisplay();
    fake_led     = FakeLed();
}
