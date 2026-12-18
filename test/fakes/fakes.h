#ifndef FAKES_H
#define FAKES_H

#include <stdint.h>

#include <string>
#include <vector>

#include "cc1101.h"
#include "clock.h"
#include "display.h"
#include "led.h"
#include "packet.h"
#include "scene.h"
#include "schedule.h"
#include "sht45.h"

// Hand-written fakes, linked behind the driver headers in the host tests (_spec/hardware-architecture.md §21). Each records what it was
// asked and returns what the test scripted. They share one clock: waits move
// it to their target unless the target has passed, and the other fakes move it
// by the duration a test scripts for them.
//
// They encode what we believe the hardware does; the bench is what checks
// that, and a fake changes whenever the bench contradicts it.

// Every call the cycle makes, one letter each, in order:
//   D  scheduleWaitDeadline()    M  sht45Measure()     P  packReadMillivolts()
//   T  scheduleWaitTransmit()    S  cc1101Send()       F  watchdogFeed()
extern std::string fake_log;

// --- Clock and watchdog (fake_clock.cpp) -------------------------------------

void  fakeClockSet(Ticks now);
void  fakeClockAdvance(Ticks ticks);

struct FakeWatchdog {
    bool     started;
    uint32_t period_s;
    uint32_t feeds;
    Ticks    fed_at;        // the clock at the last feed, or at the start
    Ticks    longest_unfed; // the longest stretch between start or a feed and the next feed
};
extern FakeWatchdog fake_watchdog;

// The transmitter's deadlines (fake_schedule.cpp) run on the same clock.

// --- Radio (fake_cc1101.cpp) -------------------------------------------------

// A packet on the air, as a receive window would hear it.
struct FakeAirPacket {
    Ticks   sync_tick;  // when its sync word arrives
    uint8_t bytes[64];
    uint8_t len;
    bool    crc_ok;
    int16_t rssi_dbm;
};

struct FakeRadio {
    bool             present  = true;
    Cc1101SendResult result   = CC1101_SEND_OK;
    Ticks            duration = 0;  // how long a send takes
    uint32_t         sends    = 0;
    Ticks            sent_at  = 0;  // the clock when the last send started
    uint8_t          payload[64] = {};
    uint8_t          len      = 0;

    // Receiving. A window returns the first packet on the air whose sync word
    // arrives before its end, with the clock moved past the packet's air time
    // and its read-out; with none, it returns at its end. A window given a
    // `waiting` function calls it once per tick until then. A packet whose sync
    // word arrives while no window is open is lost.
    bool                       wakes    = true;  // false: no window opens
    std::vector<FakeAirPacket> air;              // in sync-tick order
    size_t                     next_air = 0;     // the first not yet heard or lost
    Ticks                      air_ticks     = 6;  // sync word to end of packet, ~5.2 ms
    Ticks                      readout_ticks = 6;  // FIFO and noise floor after it
    int16_t                    noise_dbm = -104;
    uint32_t                   windows   = 0;
    uint32_t                   lost      = 0;
};
extern FakeRadio fake_radio;

// Put a packet on the air: `packet` encoded, or raw bytes.
void fakeAirPacket(Ticks sync_tick, const Packet &packet, int16_t rssi_dbm = -40,
                   bool crc_ok = true);
void fakeAirBytes(Ticks sync_tick, const uint8_t *bytes, uint8_t len, bool crc_ok,
                  int16_t rssi_dbm = -40);

// --- SHT45 (fake_sht45.cpp) --------------------------------------------------

struct FakeSensor {
    bool        present  = true;
    Sht45Result result   = SHT45_RESULT_OK;
    uint16_t    t_word   = 0x6666;  // 25.00 °C
    uint16_t    rh_word  = 0x8000;  // 56.50 %RH
    uint8_t     attempts = 1;
    Ticks       duration = 0;       // how long a measurement takes
    uint32_t    measures = 0;
};
extern FakeSensor fake_sensor;

// --- Pack voltage (fake_pack.cpp) --------------------------------------------

struct FakePack {
    uint16_t mv       = 4300;
    Ticks    duration = 0;  // how long a reading takes
};
extern FakePack fake_pack;

// --- Panel (fake_display.cpp) ------------------------------------------------

struct FakeRefresh {
    Ticks      start;
    Ticks      end;
    SceneInput input;
};

struct FakeDisplay {
    bool  result   = true;
    Ticks duration = 1912;  // how long a refresh holds the bus: 1 867 ms on the bench
    std::vector<FakeRefresh> refreshes;
};
extern FakeDisplay fake_display;

// --- LED (fake_led.cpp) --------------------------------------------------------

struct FakeLedCall {
    Ticks tick;  // the clock when it was called
    bool  red;
    bool  green;
    bool  blue;
};

struct FakeLed {
    std::vector<FakeLedCall> calls;  // every ledSet(), in order
};
extern FakeLed fake_led;

// --- All of them ---------------------------------------------------------------

// The clock's and the watchdog's part of fakesReset(), and the deadlines'.
void fakeClockReset();
void fakeScheduleReset();

// Put every fake back to its default: the clock at 0, an empty log, a sensor
// and a radio present and working, a divider fitted, nothing taking any time
// but a refresh and a received packet, and nothing on the air.
void fakesReset();

#endif  // FAKES_H
