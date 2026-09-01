Weather station starting
Sleep experiment: LED on 1000 ms, one radio packet, then asleep 10000 ms
Sense IMU + mic: supply rails GROUNDED (P1.08, P1.10 driven LOW)
Reset reason: 0x00000004 (software request)
Boot telemetry: VDD 3324 mV, die 26.50 C, USB yes
NOTE: on USB power the rail and sleep behaviour are not representative; run from battery to measure.
QSPI flash: JEDEC ID 0x856015, 2097152 bytes
CC1101: PARTNUM 0x00, VERSION 0x14, 47 config registers verified
CC1101: 433.92 MHz GFSK, 38.4 kBaud, PATABLE[0] 0x84, now in SLEEP

BSP Library : 1.1.1
Bootloader  : s140 7.3.0
Serial No   : 44398E721EBA603A

cycle 1: awake, LED on
cycle 1: flash awake, JEDEC 856015, read 8 B @ 0x109276: FF FF FF FF FF FF FF FF
cycle 1: CC1101 sent 16 B, startup 1953 us, air 3906 us, MARCSTATE 0x01, radio in SLEEP: 24 9C 4E B6 0C BF 7C 79 01 45 AAA2 77 6A A0 12
VDD 3309 mV -> 5 red blinks
cycle 1: LED off, flash in deep power-down, sleeping 10000 ms
cycle 1: woke up after 10000 ms
cycle 1: VDD 3326 mV (min 3309, max 3326), die 26.25 C, USB yes
cycle 2: awake, LED on
cycle 2: flash awake, JEDEC 856015, read 8 B @ 0x0E30FB: FF FF FF FF FF FF FF FF
cycle 2: CC1101 sent 12 B, startup 2930 us, air 2929 us, MARCSTATE 0x01, radio in SLEEP: DB 79 1D 5F C9 07 ED 89 1E 93 0457
VDD 3309 mV -> 5 red blinks
cycle 2: LED off, flash in deep power-down, sleeping 10000 ms
cycle 2: woke up after 10000 ms
cycle 2: VDD 3324 mV (min 3309, max 3326), die 26.00 C, USB yes
cycle 3: awake, LED on
cycle 3: flash awake, JEDEC 856015, read 8 B @ 0x09B9C7: FF FF FF FF FF FF FF FF
cycle 3: CC1101 sent 22 B, startup 2930 us, air 4883 us, MARCSTATE 0x01, radio in SLEEP: 46 EB A0 04 A7 DD 7F 48 94 E4 3B48 87 07 08 7C 28 CC CD EE 25 A3
VDD 3306 mV -> 5 red blinks
cycle 3: LED off, flash in deep power-down, sleeping 10000 ms
cycle 3: woke up after 10000 ms
cycle 3: VDD 3326 mV (min 3306, max 3326), die 26.25 C, USB yes
cycle 4: awake, LED on
cycle 4: flash awake, JEDEC 856015, read 8 B @ 0x06376F: FF FF FF FF FF FF FF FF
cycle 4: CC1101 sent 8 B, startup 2929 us, air 1953 us, MARCSTATE 0x01, radio in SLEEP: 57 04 DA 7D 93 A2 B1 3D
VDD 3307 mV -> 5 red blinks
cycle 4: LED off, flash in deep power-down, sleeping 10000 ms

----------------

USB disconnected
Vin= 3.3V (debug mode => LEDs enabled)

active -- 1.2mA
idle -- 4.3uA

