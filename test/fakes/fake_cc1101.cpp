#include <string.h>

#include <algorithm>

#include "fakes.h"

FakeRadio fake_radio;

bool cc1101Present() {
    return fake_radio.present;
}

Cc1101SendResult cc1101Send(const uint8_t *payload, uint8_t len) {
    fake_log += 'S';
    fake_radio.sends++;
    fake_radio.sent_at = clockNow();
    fake_radio.len = len <= sizeof(fake_radio.payload) ? len : sizeof(fake_radio.payload);
    memcpy(fake_radio.payload, payload, fake_radio.len);
    fakeClockAdvance(fake_radio.duration);
    return fake_radio.result;
}

static bool before(Ticks a, Ticks b) {
    return (int32_t)(a - b) < 0;
}

void fakeAirBytes(Ticks sync_tick, const uint8_t *bytes, uint8_t len, bool crc_ok,
                  int16_t rssi_dbm) {
    FakeAirPacket p = {};
    p.sync_tick = sync_tick;
    p.len       = len <= sizeof(p.bytes) ? len : sizeof(p.bytes);
    memcpy(p.bytes, bytes, p.len);
    p.crc_ok   = crc_ok;
    p.rssi_dbm = rssi_dbm;

    // Kept in sync-tick order, so a test can script the units in any order.
    auto &air = fake_radio.air;
    auto at   = std::upper_bound(air.begin() + fake_radio.next_air, air.end(), p,
                                 [](const FakeAirPacket &a, const FakeAirPacket &b) {
                                     return before(a.sync_tick, b.sync_tick);
                                 });
    air.insert(at, p);
}

void fakeAirPacket(Ticks sync_tick, const Packet &packet, int16_t rssi_dbm, bool crc_ok) {
    uint8_t buf[PACKET_MAX_LEN];
    const size_t len = packetEncode(&packet, buf, sizeof(buf));
    fakeAirBytes(sync_tick, buf, (uint8_t)len, crc_ok, rssi_dbm);
}

// Move the clock to `target`. With `waiting`, call it once per tick on the way,
// from now up to but not at `target`, as the driver's wait for the sync word
// does at the tick's grain; without it, jump.
static void waitUntil(Ticks target, void (*waiting)(Ticks now)) {
    if (waiting == nullptr) {
        clockSleepUntil(target);
        return;
    }
    while (before(clockNow(), target)) {
        waiting(clockNow());
        fakeClockAdvance(1);
    }
}

bool cc1101ReceiveWindow(Ticks until, Cc1101Rx *out, void (*waiting)(Ticks now)) {
    memset(out, 0, sizeof(*out));
    if (!fake_radio.present || !fake_radio.wakes) {
        return false;
    }
    fake_radio.windows++;
    const Ticks start = clockNow();

    auto &air = fake_radio.air;
    while (fake_radio.next_air < air.size() &&
           before(air[fake_radio.next_air].sync_tick, start)) {
        fake_radio.lost++;
        fake_radio.next_air++;
    }

    if (fake_radio.next_air < air.size() &&
        before(air[fake_radio.next_air].sync_tick, until)) {
        const FakeAirPacket &p = air[fake_radio.next_air++];
        waitUntil(p.sync_tick, waiting);
        out->sync      = true;
        out->sync_tick = p.sync_tick;
        out->ended     = true;
        out->packet    = true;
        out->crc_ok    = p.crc_ok;
        out->length    = p.len;
        memcpy(out->payload, p.bytes, p.len);
        out->rssi_dbm = p.rssi_dbm;
        out->lqi      = 50;
        fakeClockAdvance(fake_radio.air_ticks + fake_radio.readout_ticks);
    } else {
        waitUntil(until, waiting);
    }

    out->noise_dbm   = fake_radio.noise_dbm;
    out->noise_valid = true;
    out->asleep      = true;
    out->listened_ms = (uint32_t)((uint64_t)(Ticks)(clockNow() - start) * 1000 /
                                  TICKS_PER_SECOND);
    return true;
}

void cc1101PrintRx(uint32_t, const Cc1101Rx &) {}
