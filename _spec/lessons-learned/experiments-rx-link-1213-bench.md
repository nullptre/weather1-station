First end-to-end run of the link, 2026-12-13: `firmware/experiments-rx`,
listening up to 25 s per cycle and sleeping 10 s, decodes what the built
outdoor transmitter sends under `firmware/tx`. Evidence for the note on when
packets are heard, at the end of `firmware/experiments-rx/src/main.cpp`.

Transmitter on its pack, cycle interval 30 s (a bench setting; 300 s in
service), 0 dBm. Receiver on USB, CFG_DEBUG=1. The boards about 1 m apart.
The transmitter's reset button was pressed between packets 43 and 0.

Serial log, receiver:

```text
Weather station receiver starting
Receive experiment: up to 25000 ms window per cycle, closed by a packet, 10000 ms asleep
Sense IMU + mic: supply rails GROUNDED (P1.08, P1.10 driven LOW)
Reset reason: 0x00000004 (software request)
Boot telemetry: VDD 3324 mV, die 26.00 C, USB yes
NOTE: on USB power the rail and sleep behaviour are not representative; run from battery to measure.
QSPI flash: JEDEC ID 0x856015, 2097152 bytes
CC1101: PARTNUM 0x00, VERSION 0x14, 47 config registers verified
CC1101: 433.92 MHz GFSK, 38.4 kBaud, PATABLE[0] 0x84, now in SLEEP
e-paper: BUSY after RST yes, after SWRESET yes, cleared yes
e-paper: BUSY D0, RST D1, CS D3, DC D5
e-paper: SSD1683 400x300 answered, asleep and parked; first refresh in 179 s

BSP Library : 1.1.1
Bootloader  : s140 7.3.0
Serial No   : 5A814F2377299731

cycle 1: awake
cycle 1: flash awake, JEDEC 856015, read 8 B @ 0x120A3D: FF FF FF FF FF FF FF FF
cycle 1: CC1101 listened 530 ms, heard 14 B, CRC ok, RSSI -20 dBm, LQI 49, noise -106 dBm, MARCSTATE 0x01, radio in SLEEP 01 00 20 00 00 00 00 07 25 0A 8F 0A BE 0F
cycle 1: unit 0, packet 32, reset power-on, 25.97 C, 27.03 %RH, pack 4030 mV
cycle 1: flash in deep power-down, sleeping 10000 ms (panel refresh in 178 s)
cycle 1: woke up after 10000 ms
cycle 1: VDD 3318 mV (min 3318, max 3324), die 25.50 C, USB yes
cycle 2: awake
cycle 2: flash awake, JEDEC 856015, read 8 B @ 0x119CF7: FF FF FF FF FF FF FF FF
cycle 2: CC1101 listened 19693 ms, heard 14 B, CRC ok, RSSI -21 dBm, LQI 49, noise -109 dBm, MARCSTATE 0x01, radio in SLEEP 01 00 21 00 00 00 00 07 24 0A 78 0A BC 0F
cycle 2: unit 0, packet 33, reset power-on, 25.96 C, 26.80 %RH, pack 4028 mV
cycle 2: flash in deep power-down, sleeping 10000 ms (panel refresh in 148 s)
cycle 2: woke up after 10000 ms
cycle 2: VDD 3320 mV (min 3318, max 3324), die 25.50 C, USB yes
cycle 3: awake
cycle 3: flash awake, JEDEC 856015, read 8 B @ 0x16092E: FF FF FF FF FF FF FF FF
cycle 3: CC1101 listened 19693 ms, heard 14 B, CRC ok, RSSI -22 dBm, LQI 50, noise -104 dBm, MARCSTATE 0x01, radio in SLEEP 01 00 22 00 00 00 00 07 21 0A 71 0A BC 0F
cycle 3: unit 0, packet 34, reset power-on, 25.93 C, 26.73 %RH, pack 4028 mV
cycle 3: flash in deep power-down, sleeping 10000 ms (panel refresh in 118 s)
cycle 3: woke up after 10000 ms
cycle 3: VDD 3326 mV (min 3318, max 3326), die 25.75 C, USB yes
cycle 4: awake
cycle 4: flash awake, JEDEC 856015, read 8 B @ 0x0342E9: FF FF FF FF FF FF FF FF
cycle 4: CC1101 listened 19692 ms, heard 14 B, CRC ok, RSSI -21 dBm, LQI 50, noise -103 dBm, MARCSTATE 0x01, radio in SLEEP 01 00 23 00 00 00 00 07 22 0A 60 0A BE 0F
cycle 4: unit 0, packet 35, reset power-on, 25.94 C, 26.56 %RH, pack 4030 mV
cycle 4: flash in deep power-down, sleeping 10000 ms (panel refresh in 88 s)
cycle 4: woke up after 10000 ms
cycle 4: VDD 3320 mV (min 3318, max 3326), die 25.75 C, USB yes
cycle 5: awake
cycle 5: flash awake, JEDEC 856015, read 8 B @ 0x10671C: FF FF FF FF FF FF FF FF
cycle 5: CC1101 listened 19692 ms, heard 14 B, CRC ok, RSSI -21 dBm, LQI 50, noise -106 dBm, MARCSTATE 0x01, radio in SLEEP 01 00 24 00 00 00 00 07 1D 0A 66 0A BE 0F
cycle 5: unit 0, packet 36, reset power-on, 25.89 C, 26.62 %RH, pack 4030 mV
cycle 5: flash in deep power-down, sleeping 10000 ms (panel refresh in 58 s)
cycle 5: woke up after 10000 ms
cycle 5: VDD 3325 mV (min 3318, max 3326), die 25.75 C, USB yes
cycle 6: awake
cycle 6: flash awake, JEDEC 856015, read 8 B @ 0x1D65EC: FF FF FF FF FF FF FF FF
cycle 6: CC1101 listened 19693 ms, heard 14 B, CRC ok, RSSI -21 dBm, LQI 49, noise -103 dBm, MARCSTATE 0x01, radio in SLEEP 01 00 25 00 00 00 00 07 1E 0A 64 0A BC 0F
cycle 6: unit 0, packet 37, reset power-on, 25.90 C, 26.60 %RH, pack 4028 mV
cycle 6: flash in deep power-down, sleeping 10000 ms (panel refresh in 28 s)
cycle 6: woke up after 10000 ms
cycle 6: VDD 3316 mV (min 3316, max 3326), die 25.75 C, USB yes
cycle 7: awake
cycle 7: flash awake, JEDEC 856015, read 8 B @ 0x0B8618: FF FF FF FF FF FF FF FF
cycle 7: CC1101 listened 19693 ms, heard 14 B, CRC ok, RSSI -21 dBm, LQI 50, noise -102 dBm, MARCSTATE 0x01, radio in SLEEP 01 00 26 00 00 00 00 07 1B 0A 6C 0A C2 0F
cycle 7: unit 0, packet 38, reset power-on, 25.87 C, 26.68 %RH, pack 4034 mV
e-paper: update took 1593 ms
e-paper: refreshed 12 lines in 1867 ms, panel asleep and parked
cycle 7: flash in deep power-down, sleeping 10000 ms (panel refresh in 180 s)
cycle 7: woke up after 10000 ms
cycle 7: VDD 3322 mV (min 3316, max 3326), die 26.00 C, USB yes
cycle 8: awake
cycle 8: flash awake, JEDEC 856015, read 8 B @ 0x096DE0: FF FF FF FF FF FF FF FF
cycle 8: CC1101 listened 17819 ms, heard 14 B, CRC ok, RSSI -19 dBm, LQI 49, noise -103 dBm, MARCSTATE 0x01, radio in SLEEP 01 00 27 00 00 00 00 07 1B 0A 99 0A BE 0F
cycle 8: unit 0, packet 39, reset power-on, 25.87 C, 27.13 %RH, pack 4030 mV
cycle 8: flash in deep power-down, sleeping 10000 ms (panel refresh in 151 s)
cycle 8: woke up after 10000 ms
cycle 8: VDD 3323 mV (min 3316, max 3326), die 26.00 C, USB yes
cycle 9: awake
cycle 9: flash awake, JEDEC 856015, read 8 B @ 0x095348: FF FF FF FF FF FF FF FF
cycle 9: CC1101 listened 19692 ms, heard 14 B, CRC ok, RSSI -21 dBm, LQI 50, noise -104 dBm, MARCSTATE 0x01, radio in SLEEP 01 00 28 00 00 00 00 07 1C 0A 72 0A C0 0F
cycle 9: unit 0, packet 40, reset power-on, 25.88 C, 26.74 %RH, pack 4032 mV
cycle 9: flash in deep power-down, sleeping 10000 ms (panel refresh in 121 s)
cycle 9: woke up after 10000 ms
cycle 9: VDD 3324 mV (min 3316, max 3326), die 25.75 C, USB yes
cycle 10: awake
cycle 10: flash awake, JEDEC 856015, read 8 B @ 0x0371A7: FF FF FF FF FF FF FF FF
cycle 10: CC1101 listened 19693 ms, heard 14 B, CRC ok, RSSI -21 dBm, LQI 50, noise -105 dBm, MARCSTATE 0x01, radio in SLEEP 01 00 29 00 00 00 00 07 1C 0A 67 0A BE 0F
cycle 10: unit 0, packet 41, reset power-on, 25.88 C, 26.63 %RH, pack 4030 mV
cycle 10: flash in deep power-down, sleeping 10000 ms (panel refresh in 91 s)
cycle 10: woke up after 10000 ms
cycle 10: VDD 3318 mV (min 3316, max 3326), die 26.00 C, USB yes
cycle 11: awake
cycle 11: flash awake, JEDEC 856015, read 8 B @ 0x0DBA2F: FF FF FF FF FF FF FF FF
cycle 11: CC1101 listened 19693 ms, heard 14 B, CRC ok, RSSI -20 dBm, LQI 49, noise -104 dBm, MARCSTATE 0x01, radio in SLEEP 01 00 2A 00 00 00 00 07 1C 0A 61 0A BC 0F
cycle 11: unit 0, packet 42, reset power-on, 25.88 C, 26.57 %RH, pack 4028 mV
cycle 11: flash in deep power-down, sleeping 10000 ms (panel refresh in 61 s)
cycle 11: woke up after 10000 ms
cycle 11: VDD 3324 mV (min 3316, max 3326), die 26.00 C, USB yes
cycle 12: awake
cycle 12: flash awake, JEDEC 856015, read 8 B @ 0x17E157: FF FF FF FF FF FF FF FF
cycle 12: CC1101 listened 19693 ms, heard 14 B, CRC ok, RSSI -23 dBm, LQI 49, noise -103 dBm, MARCSTATE 0x01, radio in SLEEP 01 00 2B 00 00 00 00 07 21 0A 90 0A C0 0F
cycle 12: unit 0, packet 43, reset power-on, 25.93 C, 27.04 %RH, pack 4032 mV
cycle 12: flash in deep power-down, sleeping 10000 ms (panel refresh in 31 s)
cycle 12: woke up after 10000 ms
cycle 12: VDD 3323 mV (min 3316, max 3326), die 26.00 C, USB yes
cycle 13: awake
cycle 13: flash awake, JEDEC 856015, read 8 B @ 0x03C153: FF FF FF FF FF FF FF FF
cycle 13: CC1101 listened 25000 ms, nothing, noise -105 dBm, MARCSTATE 0x0D, radio in SLEEP
e-paper: update took 1593 ms
e-paper: refreshed 0 lines in 1867 ms, panel asleep and parked
cycle 13: flash in deep power-down, sleeping 10000 ms (panel refresh in 180 s)
cycle 13: woke up after 10000 ms
cycle 13: VDD 3319 mV (min 3316, max 3326), die 26.00 C, USB yes
cycle 14: awake
cycle 14: flash awake, JEDEC 856015, read 8 B @ 0x04C529: FF FF FF FF FF FF FF FF
cycle 14: CC1101 listened 22705 ms, heard 14 B, CRC ok, RSSI -22 dBm, LQI 50, noise -106 dBm, MARCSTATE 0x01, radio in SLEEP 01 00 02 00 00 00 01 07 1F 0A 7D 0A BC 0F
cycle 14: unit 0, packet 2, reset pin, 25.91 C, 26.85 %RH, pack 4028 mV
cycle 14: flash in deep power-down, sleeping 10000 ms (panel refresh in 146 s)
cycle 14: woke up after 10000 ms
cycle 14: VDD 3315 mV (min 3315, max 3326), die 26.00 C, USB yes
cycle 15: awake
cycle 15: flash awake, JEDEC 856015, read 8 B @ 0x03615C: FF FF FF FF FF FF FF FF
cycle 15: CC1101 listened 19692 ms, heard 14 B, CRC ok, RSSI -27 dBm, LQI 50, noise -95 dBm, MARCSTATE 0x01, radio in SLEEP 01 00 03 00 00 00 01 07 24 0A 84 0B C0 0F
cycle 15: unit 0, packet 3, reset pin, 25.96 C, 29.48 %RH, pack 4032 mV
cycle 15: flash in deep power-down, sleeping 10000 ms (panel refresh in 116 s)
cycle 15: woke up after 10000 ms
cycle 15: VDD 3328 mV (min 3315, max 3328), die 26.00 C, USB yes
cycle 16: awake
cycle 16: flash awake, JEDEC 856015, read 8 B @ 0x017291: FF FF FF FF FF FF FF FF
cycle 16: CC1101 listened 19691 ms, heard 14 B, CRC ok, RSSI -22 dBm, LQI 50, noise -93 dBm, MARCSTATE 0x01, radio in SLEEP 01 00 04 00 00 00 01 07 23 0A 97 0A BE 0F
cycle 16: unit 0, packet 4, reset pin, 25.95 C, 27.11 %RH, pack 4030 mV
cycle 16: flash in deep power-down, sleeping 10000 ms (panel refresh in 86 s)
cycle 16: woke up after 10000 ms
cycle 16: VDD 3324 mV (min 3315, max 3328), die 26.00 C, USB yes
```

Each cycle opened with one green flash, and the LED did nothing else. The
first refresh with text, after cycle 7, looked correct on the panel: noise
floor, temperature, humidity, pack voltage.

----------------

The button reset:

- Cycle 13's window closed empty after 25 000 ms. Cycle 14's heard packet 2
  after 22 705 ms, reset reason pin, and packets 3 and 4 followed in the next
  two cycles.
- Packets 0 and 1 were lost. From a window's end to the next window's start
  takes 10 307 ms (30 000 - 19 693), or 12 181 ms with a panel refresh
  between (30 000 - 17 819). Cycle 13's window therefore opened 10.31 s after
  packet 43 and closed at 35.31 s, and cycle 14's opened at 47.49 s and heard
  packet 2 at 70.19 s. With the transmitter's packets exactly 30 s apart, as
  its own log shows (`tx-firmware-1213-bench.md`), packet 0 went out at about
  10.19 s, 0.11 s before cycle 13's window opened, and packet 1 at about
  40.19 s, in the refresh and sleep after that empty window.

A second reset, by uploading `tx`, was checked by eye only: its packets read
reset reason software. No serial was kept.

----------------

windows -- 16, heard 15, CRC failures 0
decoded lines -- all 15 match the raw bytes on the driver's line above them
first window after boot -- 530 ms
window after a packet -- 19 691-19 693 ms; 17 819 ms after a panel refresh
panel refresh -- 1 867 ms (update 1 593 ms)
RSSI -- -19 to -27 dBm
LQI -- 49 to 50
noise floor -- -102 to -109 dBm; -95 and -93 dBm in cycles 15 and 16
