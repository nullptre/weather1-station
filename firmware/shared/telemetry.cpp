#include "telemetry.h"

#include <math.h>

// SAADC configuration for the VDD reading. The internal 0.6 V reference with
// gain 1/6 gives a 3.6 V full-scale range (0.6 / (1/6)), which is the only gain
// setting that fits a 3.3 V rail without clipping. At 12 bits that is
// 3600/4096 = 0.879 mV per count. firmware/tx/convert.cpp scales the pack
// divider's counts the same way; change both together.
static const uint32_t ADC_FULL_SCALE_MV = 3600;
static const uint32_t ADC_COUNTS        = 4096;  // 12-bit

// Rail statistics since boot.
static uint16_t vdd_min_mv = 0xFFFF;
static uint16_t vdd_max_mv = 0;

// Die temperature at the last SAADC offset calibration. Nordic specifies the
// SAADC's offset as valid over a limited temperature span and recommends
// re-running the calibration after roughly 10 degrees of drift, which matters
// for a device that lives outdoors between -20 and +40 C.
static float adc_cal_temp_c = 0.0f;
static const float ADC_RECAL_DELTA_C = 10.0f;

// Read the nRF52840's own die temperature, in degrees C, from the TEMP
// peripheral. Resolution is 0.25 C and absolute accuracy is only about +/- 5 C,
// so this is not a weather measurement -- the SHT45 does that. It is useful as
// a housekeeping signal: it tells you how hot the electronics themselves run,
// and it is the input the ADC recalibration decision above needs.
//
// The core's readCPUTemperature() starts a conversion, waits ~36 us for it and
// then issues TASKS_STOP so the peripheral is left off (cores/nRF5/wiring.c:159).
float readDieTemperatureC() {
    return readCPUTemperature();
}

// Read the 3V3 rail, in millivolts.
//
// Caveat, and it is the important one for this board: the 3V3 pin is fed by a
// buck converter, so this reads the *regulated* rail, not the battery. A buck
// holds its output flat while its input falls, which means this number stays
// pinned near 3300 mV for most of the battery's life and then falls off a cliff
// once the pack can no longer sustain the regulator. It is therefore a
// rail-health and end-of-life detector, not a fuel gauge -- useful (a sagging
// or collapsing rail is exactly what kills an outdoor node), but it will not
// tell you "60 % remaining". A real state-of-charge reading needs the voltage
// *before* the regulator, which needs a divider on one of A0..A5 and so falls
// outside the on-board-only constraint. The transmitters have one, on D1, read
// by firmware/experiments-tx/src/pack.cpp.
//
// (The XIAO does have an on-board divider on P0.31, readable as
// analogRead(PIN_VBAT), but it sits on the BAT pad's charger node, which this
// design does not use -- power comes in on 3V3. It also costs ~2 uA of standing
// current whenever VBAT_ENABLE is driven LOW, which is why the variant's
// initVariant() leaves it HIGH (variant.cpp:60) and why this firmware does not
// touch it.)
uint16_t readVddMillivolts() {
    // Re-run the offset calibration if the die has drifted far enough since the
    // last one. This is cheap and rare, and it happens before the sample so the
    // reading below already benefits from it.
    const float t = readDieTemperatureC();
    if (fabsf(t - adc_cal_temp_c) >= ADC_RECAL_DELTA_C) {
        analogCalibrateOffset();
        adc_cal_temp_c = t;
    }

    const uint32_t counts = analogReadVDD();
    const uint16_t mv = (uint16_t)((counts * ADC_FULL_SCALE_MV) / ADC_COUNTS);

    if (mv < vdd_min_mv) vdd_min_mv = mv;
    if (mv > vdd_max_mv) vdd_max_mv = mv;
    return mv;
}

uint16_t vddMinMillivolts() { return vdd_min_mv; }
uint16_t vddMaxMillivolts() { return vdd_max_mv; }

// Is the board powered over USB? NRF_POWER->USBREGSTATUS bit 0 (VBUSDETECT) is
// set whenever 5 V is present on the USB connector. Worth printing next to any
// power figure, because on USB the readings are not representative: the USB
// peripheral stays powered and the host's per-millisecond start-of-frame
// packets keep waking the CPU, costing a few mA that swamp everything else.
bool usbPowered() {
    return (NRF_POWER->USBREGSTATUS & POWER_USBREGSTATUS_VBUSDETECT_Msk) != 0;
}

// Why the chip last reset. The core latches POWER->RESETREAS in init() before
// clearing it and hands it over via readResetReason() (cores/nRF5/wiring.c:37,72),
// so it must be read from there rather than from the register, which is already
// zero by the time setup() runs.
//
// For a battery device the valuable case is the empty one: RESETREAS reads 0
// after a power-on reset *or a brownout reset*, so an unexplained reset with no
// bits set, on a board nobody touched, means the supply dipped below the
// nRF52840's ~1.7 V floor. Paired with the minimum rail voltage that is a
// decent battery-is-dying diagnosis.
const char* resetReasonText(uint32_t reas) {
    if (reas == 0)                                    return "power-on or brownout";
    if (reas & POWER_RESETREAS_RESETPIN_Msk)          return "reset pin";
    if (reas & POWER_RESETREAS_DOG_Msk)               return "watchdog";
    if (reas & POWER_RESETREAS_SREQ_Msk)              return "software request";
    if (reas & POWER_RESETREAS_LOCKUP_Msk)            return "CPU lockup";
    if (reas & POWER_RESETREAS_OFF_Msk)               return "wake from System OFF (GPIO)";
    if (reas & POWER_RESETREAS_VBUS_Msk)              return "wake from System OFF (USB)";
    if (reas & POWER_RESETREAS_DIF_Msk)               return "debug interface";
    return "other";
}

void telemetryBegin() {
    // 12 bits and the 0.6 V internal reference with gain 1/6, i.e. a 3.6 V
    // full-scale range. 16x oversampling averages 16 hardware conversions into
    // one result, which cuts the noise by ~4x; the SAADC does the burst itself,
    // so it costs microseconds rather than code.
    analogReadResolution(12);
    analogReference(AR_INTERNAL);  // 0.6 V ref, gain 1/6 -> 0..3.6 V
    analogOversampling(16);

    // Prime, then calibrate. The core's analogCalibrateOffset() enables the
    // SAADC and triggers TASKS_CALIBRATEOFFSET without writing CH[0].CONFIG
    // (wiring_analog_nRF52.c:287), so the calibration runs against whatever
    // channel configuration was left in the registers. Taking one throwaway
    // reading first is what puts the gain and reference chosen above there.
    (void)analogReadVDD();
    analogCalibrateOffset();
    adc_cal_temp_c = readDieTemperatureC();

    const uint32_t reas = readResetReason();
    Serial.printf("Reset reason: 0x%08lX (%s)\n",
                  (unsigned long)reas, resetReasonText(reas));
    Serial.printf("Boot telemetry: VDD %u mV, die %.2f C, USB %s\n",
                  readVddMillivolts(), readDieTemperatureC(),
                  usbPowered() ? "yes" : "no");
    if (usbPowered()) {
        Serial.println("NOTE: on USB power the rail and sleep behaviour are not "
                       "representative; run from battery to measure.");
    }
}

void telemetryReport(uint32_t cycle) {
    const uint16_t mv = readVddMillivolts();
    const float    t  = readDieTemperatureC();

    Serial.printf("cycle %lu: VDD %u mV (min %u, max %u), die %.2f C, USB %s\n",
                  (unsigned long)cycle, mv, vdd_min_mv, vdd_max_mv,
                  t, usbPowered() ? "yes" : "no");
}

// --- The rail voltage, blinked out on the LED --------------------------------
//
// Debug builds only. The LED costs far more current than anything else in this
// module (see the note at the end of the file), so it is compiled out entirely
// rather than merely left uncalled — at CFG_DEBUG=0 the constants, the helper
// and the function below do not exist, and neither does the call in main.cpp.
#if CFG_DEBUG

// Band edges in millivolts, highest first. The blink count is the number of
// bands at or below the one the reading falls into, so the top band gets the
// full five and a reading under the last edge gets none.
static const uint16_t VDD_BAND_MV[] = {3000, 2500, 2000, 1500, 1000};
static const uint8_t  VDD_BAND_COUNT = sizeof(VDD_BAND_MV) / sizeof(VDD_BAND_MV[0]);

// Slow enough to count by eye without dragging the cycle out. The gap before
// the blue terminator is longer than the gap between red blinks so the two
// parts of the sequence do not run together.
static const uint32_t BLINK_ON_MS   = 120;
static const uint32_t BLINK_OFF_MS  = 200;
static const uint32_t BLINK_GAP_MS  = 500;
static const uint32_t BLINK_BLUE_MS = 350;

// The three channels share a common anode on 3V3, so a pin pulled LOW lights
// its channel. digitalWrite() rather than analogWrite() for the same reason as
// in main.cpp: analogWrite() leaves the PWM peripheral running, which holds the
// 16 MHz clock on and would stop the chip ever reaching a low-power state.
static void ledChannel(uint32_t pin, bool on) {
    digitalWrite(pin, on ? LOW : HIGH);
}

// The LED pins are already outputs by the time anything calls this: the board's
// initVariant() configures all three before setup() runs, and setup() sets them
// again explicitly.
void telemetryVisualizeLed() {
    const uint16_t mv = readVddMillivolts();

    uint8_t blinks = 0;
    for (uint8_t i = 0; i < VDD_BAND_COUNT; i++) {
        if (mv > VDD_BAND_MV[i]) {
            blinks = VDD_BAND_COUNT - i;
            break;
        }
    }

    Serial.printf("VDD %u mV -> %u red blink%s\n",
                  mv, blinks, blinks == 1 ? "" : "s");

    // Start from dark. Callers light the LED for their own reasons — a red
    // blink over a lit green channel reads as yellow and miscounts.
    ledChannel(LED_RED,   false);
    ledChannel(LED_GREEN, false);
    ledChannel(LED_BLUE,  false);
    delay(BLINK_GAP_MS);

    for (uint8_t i = 0; i < blinks; i++) {
        ledChannel(LED_RED, true);
        delay(BLINK_ON_MS);
        ledChannel(LED_RED, false);
        delay(BLINK_OFF_MS);
    }

    delay(BLINK_GAP_MS);
    ledChannel(LED_BLUE, true);
    delay(BLINK_BLUE_MS);
    ledChannel(LED_BLUE, false);
}

#endif  // CFG_DEBUG

// In practice only the top two bands are reachable. The rail is regulated, so
// a healthy board reads ~3300 mV and blinks five; anything the buck can still
// hold up stays above 2.5 V. Below ~1.7 V the nRF52840's own brownout detector
// resets the chip, so the one- and two-blink cases cannot be observed on this
// hardware at all — they are there to make the scale complete rather than
// because the board can show them. The interesting reading is four blinks: the
// regulator has started to lose the rail, which is the end-of-life signal
// described at readVddMillivolts().

// Cost against the ~10 uA idle target: nothing that matters. One VDD reading is
// a 16x burst at ~1.2 mA lasting well under 100 us, one temperature reading is
// ~36 us at a similar current, and both peripherals are disabled again before
// the function returns. Once per cycle that averages out to single-digit
// nanoamps — four orders of magnitude below the budget. The only way this
// becomes expensive is leaving the SAADC enabled, which costs ~1 mA
// continuously; the core's analogRead path disables it every time
// (wiring_analog_nRF52.c:226), so that only happens if someone drives
// NRF_SAADC directly.
//
// telemetryVisualizeLed() is the exception, and by a wide margin, which is why
// it is the one thing here behind #if CFG_DEBUG. A full five-blink sequence
// lights the LED for 950 ms; on an 11 s cycle that is ~9 % duty, and an LED on
// this board draws on the order of a milliamp, so it averages somewhere around
// 100 uA — ten times the whole idle budget, and four orders of magnitude more
// than the readings it is displaying. (The per-LED current is a guess from the
// board's series resistors, not a measurement — it does not need to be better
// than that to make the point.)
//
// Note that CFG_DEBUG=1 is currently set for every build in platformio.ini, so
// this is compiled in today. A measurement run needs that flag turned off, and
// turning it off also stops the core opening the USB serial port — which is
// what you want anyway, since the numbers only mean anything off USB.
//
// One further metric deliberately not implemented here: POWER->POFCON, the
// power-fail comparator, which raises an interrupt when the supply falls
// through a threshold selectable between 1.7 and 3.0 V. It costs no measurable
// current and would give an asynchronous brownout warning instead of the
// once-per-cycle polling above — worth adding when there is something useful to
// do with the warning, such as parking the radio and writing a last reading to
// flash. It shares POWER_CLOCK_IRQn with the core and the SoftDevice, so it
// needs to be hooked up carefully rather than dropped in.
