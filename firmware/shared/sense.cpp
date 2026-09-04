#include "sense.h"

// Each chip's supply comes straight off a GPIO pin — there is no load switch in
// between. Zephyr's board definition for this same hardware spells the topology
// out (zephyr/boards/seeed/xiao_ble/xiao_ble_nrf52840_sense.dts):
//
//   lsm6ds3tr-c-en        { enable-gpios = <&gpio1 8  (NRF_GPIO_DRIVE_S0H1 | GPIO_ACTIVE_HIGH)>;
//                           startup-delay-us = <3000>; };
//   msm261d3526hicpm-c-en { enable-gpios = <&gpio1 10 (NRF_GPIO_DRIVE_S0H1 | GPIO_ACTIVE_HIGH)>; };
//
// Two things follow. ACTIVE_HIGH means LOW is off. And the high-drive "1" side
// (S0H1 = standard drive for 0, high drive for 1) is only needed because the pin
// has to source the chip's entire supply current — which confirms the pin *is*
// the rail, not an enable input into a switch. The core's own PDM driver agrees
// on the polarity: PDM::begin() drives the pin HIGH
// (libraries/PDM/src/PDM.cpp:132) and PDM::end() drives it LOW (:165).
//
// The board's initVariant() configures the LEDs, VBAT_ENABLE, the charge-current
// pin and QSPI CS, but never touches these two
// (variants/Seeed_XIAO_nRF52840_Sense/variant.cpp:58). They therefore keep the
// nRF52840's GPIO reset state — input, input buffer disconnected, no pull — so
// both supply rails are left floating and each chip sits on an undriven rail in
// an undefined state. Driving the pins LOW ties those rails to ground, which is
// the only state in which the chips are unambiguously off and drawing nothing.
//
// If the IMU is ever wanted: drive the pin HIGH and wait ~3 ms before talking to
// it (the startup-delay-us above). Arduino's pinMode(OUTPUT) selects standard
// drive rather than the S0H1 Zephyr uses, which is worth remembering if the
// rail turns out not to come up cleanly.
//
// --- NOT YET VERIFIED: grounding the rail could cost current, not save it ----
//
// This is the one way this whole module could backfire, and it has not been
// checked against the XIAO schematic. Read this before trusting any measurement.
//
// The IMU hangs off the internal Wire1 bus — P0.07 (SDA), P0.27 (SCL) — and an
// I2C bus needs pull-up resistors somewhere. Where their top end is tied decides
// whether grounding the supply rail is free:
//
//   - Pull-ups tied to the switched 6D_PWR net — the normal way to build a
//     power-gated I2C sensor. They lose their supply along with the chip, so
//     nothing flows anywhere and this is free, as intended.
//
//   - Pull-ups tied to permanent 3V3 — then grounding the rail opens a DC path
//     that did NOT exist while it floated:
//
//         3V3 -> pull-up -> IMU SDA/SCL pin -> its internal ESD clamp diode
//             -> the IMU VDD net -> our GPIO, now holding that net at 0 V
//
//     With typical 4.7k-10k pull-ups that is roughly 250-550 uA per line, and
//     both lines idle high, so call it 0.5-1 mA. That would not merely cancel
//     the saving, it would dwarf the entire ~10 uA idle budget by two orders of
//     magnitude — the same size of mistake as leaving QSPI enabled.
//
// Seeed almost certainly did the first one; the second would be a design error
// on a board marketed on its standby current. But "almost certainly" is not a
// measurement, and the downside is big enough to be worth ten minutes with a
// meter.
//
// HOW TO TEST — needs a meter in series with the supply, running on battery
// with USB unplugged (see the measurement note at the end of main.cpp; on USB
// the numbers are meaningless):
//
//   1. Build as-is, measure the sleep current.  -> rails GROUNDED
//   2. Rebuild with -DSENSE_CHIPS_POWER_OFF=0,
//      measure again.                           -> rails FLOATING
//   3. Compare. The boot log prints which mode the running build is in, so a
//      saved log always says which number is which.
//
//        step 1 LOWER  -> expected. Pull-ups are on the switched net. Done.
//        step 1 HIGHER -> the pull-ups are on permanent 3V3 and grounding the
//                         rails is costing current rather than saving it.
//
// If it comes out the wrong way, the fix is NOT to go back to floating —
// floating is its own undefined state, and in that topology the pull-ups
// parasitically power the IMU through those same ESD diodes anyway, just at a
// degraded voltage. The option to measure instead is driving the rail HIGH: the
// IMU is then properly powered and sits in its register default, which is
// power-down, while the pull-ups see roughly equal voltage on both ends and
// stop conducting into the diodes. A few uA of a properly powered, idle chip
// can easily beat a milliamp of diode current. Decide that with the meter.
//
// Set to 0 to build the step-2 comparison case above.
#ifndef SENSE_CHIPS_POWER_OFF
#define SENSE_CHIPS_POWER_OFF 1
#endif

void senseChipsPowerOff() {
#if SENSE_CHIPS_POWER_OFF
    pinMode(PIN_LSM6DS3TR_C_POWER, OUTPUT);
    digitalWrite(PIN_LSM6DS3TR_C_POWER, LOW);  // LSM6DS3TR-C IMU (P1.08)

    pinMode(PIN_PDM_PWR, OUTPUT);
    digitalWrite(PIN_PDM_PWR, LOW);            // PDM microphone  (P1.10)
#endif
}

void senseChipsReport() {
#if SENSE_CHIPS_POWER_OFF
    Serial.println("Sense IMU + mic: supply rails GROUNDED (P1.08, P1.10 driven LOW)");
#else
    Serial.println("Sense IMU + mic: supply rails FLOATING "
                   "(SENSE_CHIPS_POWER_OFF=0, pull-up comparison build)");
#endif
}
