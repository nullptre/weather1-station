  Weather station starting
Sleep experiment: LED on 1000 ms, one sensor reading, one radio packet, then asleep 10000 ms
Sense IMU + mic: supply rails GROUNDED (P1.08, P1.10 driven LOW)
Reset reason: 0x00000004 (software request)
Boot telemetry: VDD 3314 mV, die 24.25 C, USB yes
NOTE: on USB power the rail and sleep behaviour are not representative; run from battery to measure.
QSPI flash: JEDEC ID 0x856015, 2097152 bytes
CC1101: PARTNUM 0x00, VERSION 0x14, 47 config registers verified
CC1101: 433.92 MHz GFSK, 38.4 kBaud, PATABLE[0] 0x84, now in SLEEP
SHT45: serial 0x0B4CCE50 at 0x44, VIN on the permanent 3V3 rail (no D3 rail switch on this unit)

BSP Library : 1.1.1
Bootloader  : s140 7.3.0
Serial No   : 44398E721EBA603A

cycle 1: awake, LED on
cycle 1: flash awake, JEDEC 856015, read 8 B @ 0x13AB16: FF FF FF FF FF FF FF FF
cycle 1: SHT45 24.18 C, 53.22 %RH (raw 6533/7946, 11718 us)
cycle 1: CC1101 sent 20 B, startup 2930 us, air 3906 us, MARCSTATE 0x01, radio in SLEEP: 81 9C A9 17 E0 71 A8 DF 32 C9 41 86 4C EC F6 07 69 0F 69 ED
VDD 3323 mV -> 5 red blinks
cycle 1: LED off, flash in deep power-down, sleeping 10000 ms
cycle 1: woke up after 10000 ms
cycle 1: VDD 3323 mV (min 3314, max 3323), die 24.25 C, USB yes
cycle 2: awake, LED on
cycle 2: flash awake, JEDEC 856015, read 8 B @ 0x0FD5F4: FF FF FF FF FF FF FF FF
cycle 2: SHT45 24.17 C, 53.21 %RH (raw 6531/7940, 11718 us)
cycle 2: CC1101 sent 21 B, startup 2930 us, air 4883 us, MARCSTATE 0x01, radio in SLEEP: 8B 89 26 E0 D3 72 B5 9E 0E 09 A0 3F 7C AA D8 9E 74 7B 17 60 76
VDD 3319 mV -> 5 red blinks
cycle 2: LED off, flash in deep power-down, sleeping 10000 ms

----------------

USB disconnected
Vin= 3.3V (debug mode => LEDs enabled)
- SHT45 has green led that is ALWAYS ON

active -- 1.3mA
idle -- 0.182mA

