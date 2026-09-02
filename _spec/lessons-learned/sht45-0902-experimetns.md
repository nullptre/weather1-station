  Weather station starting
  Sleep experiment: LED on 1000 ms, one sensor reading, one radio packet, then asleep 10000 ms
  Sense IMU + mic: supply rails GROUNDED (P1.08, P1.10 driven LOW)
  Reset reason: 0x00000004 (software request)
  Boot telemetry: VDD 3316 mV, die 25.75 C, USB yes
  NOTE: on USB power the rail and sleep behaviour are not representative; run from battery to measure.
  QSPI flash: JEDEC ID 0x856015, 2097152 bytes
  CC1101: PARTNUM 0x00, VERSION 0x14, 47 config registers verified
  CC1101: 433.92 MHz GFSK, 38.4 kBaud, PATABLE[0] 0x84, now in SLEEP
  SHT45: serial 0x0B4CCE50 at 0x44, VIN on the permanent 3V3 rail (no D3 rail switch on this unit)

  BSP Library : 1.1.1
  Bootloader  : s140 7.3.0
  Serial No   : 44398E721EBA603A

  cycle 1: awake, LED on
  cycle 1: flash awake, JEDEC 856015, read 8 B @ 0x1F689E: FF FF FF FF FF FF FF FF
  cycle 1: SHT45 26.39 C, 48.84 %RH (raw 686F/7051, 9766 us)
  cycle 1: CC1101 sent 10 B, startup 1954 us, air 2929 us, MARCSTATE 0x01, radio in SLEEP: 4B F1 C7 38 7B AC 0B 56 42 4A
  VDD 3302 mV -> 5 red blinks
  cycle 1: LED off, flash in deep power-down, sleeping 10000 ms
  cycle 1: woke up after 10000 ms
  cycle 1: VDD 3299 mV (min 3299, max 3316), die 25.75 C, USB yes
  cycle 2: awake, LED on
  cycle 2: flash awake, JEDEC 856015, read 8 B @ 0x195F51: FF FF FF FF FF FF FF FF
  cycle 2: SHT45 26.24 C, 49.19 %RH (raw 6837/7108, 9766 us)
  cycle 2: CC1101 sent 20 B, startup 1953 us, air 4883 us, MARCSTATE 0x01, radio in SLEEP: 93 17 BD AE 19 E2 43 13 DC DC CC 09 8F 52 BA 11 46 B5 24 96
  VDD 3301 mV -> 5 red blinks
  cycle 2: LED off, flash in deep power-down, sleeping 10000 ms
  cycle 2: woke up after 10000 ms
  cycle 2: VDD 3298 mV (min 3298, max 3316), die 25.75 C, USB yes
  cycle 3: awake, LED on
  cycle 3: flash awake, JEDEC 856015, read 8 B @ 0x1C6F76: FF FF FF FF FF FF FF FF
  cycle 3: SHT45 26.11 C, 49.56 %RH (raw 6806/71CB, 9766 us)
  cycle 3: CC1101 sent 12 B, startup 1953 us, air 3907 us, MARCSTATE 0x01, radio in SLEEP: 1B 8C E9 33 70 E2 43 34 34 D6 EA E3
  VDD 3302 mV -> 5 red blinks
  cycle 3: LED off, flash in deep power-down, sleeping 10000 ms
  cycle 3: woke up after 10000 ms
  cycle 3: VDD 3302 mV (min 3298, max 3316), die 25.75 C, USB yes
----------------

USB disconnected
Vin= 3.3V (debug mode => LEDs enabled)
- SHT45 has green led that is ALWAYS ON

active -- 1.3mA
idle -- 0.182mA

