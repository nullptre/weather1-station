#include "fakes.h"
#include "pack.h"

FakePack fake_pack;

uint16_t packReadMillivolts() {
    fake_log += 'P';
    fakeClockAdvance(fake_pack.duration);
    return fake_pack.mv;
}
