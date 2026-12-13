#include "cycle.h"

#include "convert.h"
#include "pack.h"
#include "unit_config.h"

static uint8_t  boot_reset_reason = PACKET_RESET_POWER_ON;
static uint32_t sequence          = 0;

void cycleBegin(uint8_t reset_reason) {
    boot_reset_reason = reset_reason;
    sequence          = 0;
}

CycleReport cycleRun() {
    CycleReport report = {};
    report.deadline = scheduleWaitDeadline();

    // The number advances whether or not this packet goes out, so a gap at the
    // receiver counts every lost packet.
    Packet &packet      = report.packet;
    packet.unit_id      = UNIT_CONFIG.unit_id;
    packet.sequence     = sequence++;
    packet.reset_reason = boot_reset_reason;

    // Only a sensor found at boot is measured, and a failed reading drops its
    // values, never the packet.
    if (sht45Present()) {
        report.sensor_measured = true;
        uint16_t t_word = 0, rh_word = 0;
        report.sensor = sht45Measure(&t_word, &rh_word, &report.sensor_attempts);
        if (report.sensor == SHT45_RESULT_OK) {
            packet.temperature = convertSht45Temperature(t_word);
            packet.humidity    = convertSht45Humidity(rh_word);
            packet.mask |= PACKET_HAS_TEMPERATURE | PACKET_HAS_HUMIDITY;
        }
    }

    report.pack_mv = packReadMillivolts();
    if (report.pack_mv >= PACK_ABSENT_BELOW_MV) {
        packet.pack_mv = report.pack_mv;
        packet.mask |= PACKET_HAS_PACK_VOLTAGE;
    }

    uint8_t buf[PACKET_MAX_LEN];
    const size_t len = packetEncode(&packet, buf, sizeof(buf));
    report.measure_ticks = scheduleNow() - report.deadline;

    // At D(n) + OFFSET however long the measurement took, or at once if it ran
    // past that, with the next deadline untouched either way.
    report.overrun = scheduleWaitTransmit(report.deadline);
    report.sent_at = scheduleNow();

    report.radio = cc1101Present() ? cc1101Send(buf, (uint8_t)len)
                                   : CC1101_SEND_NO_RADIO;

    // After the radio is back in SLEEP and whatever the send returned, so a
    // dead radio does not turn into a reset every two intervals.
    watchdogFeed();
    return report;
}
