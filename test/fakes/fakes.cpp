#include "fakes.h"

void fakesReset() {
    fakeScheduleReset();
    fake_radio  = FakeRadio();
    fake_sensor = FakeSensor();
    fake_pack   = FakePack();
}
