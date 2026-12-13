First bench run of the production transmitter firmware (`firmware/tx`), on
a built outdoor unit, 2026-12-13. Evidence for the idle figure in
`../hardware-architecture.md` §16.4 and for the transmit offset in
`firmware/tx/schedule.h`.

Serial log, USB attached, cycle interval 30 s (a bench setting; 300 s in
service):

```text
Weather station transmitter starting
Sense IMU + mic: supply rails GROUNDED (P1.08, P1.10 driven LOW)
Reset reason: 0x00000004 (software request)
Boot telemetry: VDD 3321 mV, die 26.00 C, USB yes
NOTE: on USB power the rail and sleep behaviour are not representative; run from battery to measure.
Boot telemetry: pack 4042 mV (D1 2021 mV)
QSPI flash: JEDEC ID 0x856015, 2097152 bytes
QSPI flash: in deep power-down until the next boot
CC1101: PARTNUM 0x00, VERSION 0x14, 47 config registers verified
CC1101: 433.92 MHz GFSK, 38.4 kBaud, PATABLE[0] 0x84, now in SLEEP
SHT45: serial 0x0B4CCE50 at 0x44, VIN switched from D3, rail off between readings
Unit 0, every 30 s, reset reason 3 in its packets, sent 64 ticks after each deadline; watchdog started, first packet now

BSP Library : 1.1.1
Bootloader  : s140 7.3.0
Serial No   : C27214D70ED455A2

packet 0: 24.82 C, 24.84 %RH, pack 4044 mV; measured in 22 ticks, sent at tick 684 (deadline +64); sent, radio in SLEEP; 01 00 00 00 00 00 03 07 B2 09 B4 09 CC 0F
packet 1: 24.82 C, 24.73 %RH, pack 4046 mV; measured in 22 ticks, sent at tick 31404 (deadline +64); sent, radio in SLEEP; 01 00 01 00 00 00 03 07 B2 09 A9 09 CE 0F
packet 2: 24.82 C, 24.40 %RH, pack 4042 mV; measured in 22 ticks, sent at tick 62124 (deadline +64); sent, radio in SLEEP; 01 00 02 00 00 00 03 07 B2 09 88 09 CA 0F
packet 3: 24.76 C, 24.51 %RH, pack 4048 mV; measured in 22 ticks, sent at tick 92844 (deadline +64); sent, radio in SLEEP; 01 00 03 00 00 00 03 07 AC 09 93 09 D0 0F
```

The readings matched the room.

----------------

USB disconnected, meter in the pack lead — so the figure includes the
TPS63900 3.3 V buck-boost and the pack divider, which a meter in the 3V3
feed would not see. 3-cell pack at 4.04 V. CFG_DEBUG=1, 0 dBm. SHT45 behind
the D3 rail switch.

- Boot does not wait for a serial port: the SHT45 module's LED first flashes
  within a second of connecting the pack.
- The SHT45 module's LED stays dark between cycles and flashes once per
  reading.

idle -- 5.1uA (at the pack)
active -- 1-4mA on the display; the wake is too brief for the meter to resolve
measurement, deadline to packet ready -- 22 ticks (21.5 ms), every cycle

----------------

Watchdog, interval 30 s, so a 60 s timeout. USB attached.

- A temporary hang after packet 2, asleep in `delay()`, so the watchdog had
  to count while the CPU slept: the board reset itself 50-60 s after the
  hang, twice in a row. Each next boot logged
  `Reset reason: 0x00000002 (watchdog)` and its packets carried flags `02`.
- An upload started while the board was hung with the watchdog counting:
  "Device programmed". The new firmware booted with
  `Reset reason: 0x00000004 (software request)`, found `NRF_WDT->RUNSTATUS`
  already set before it started the watchdog itself, and fed it in time:
  packets 0 and 1 followed with no further reset.
