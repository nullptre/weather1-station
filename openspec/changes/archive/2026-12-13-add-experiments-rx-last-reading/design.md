# Design

## Context

`cc1101ReceiveWindow()` (`firmware/shared/cc1101.cpp`) already ends its window as soon as
a packet has been read out, and it prints one raw line per window. It polls GDO0 with the
CPU awake for the whole window. `loop()` runs as a FreeRTOS task at priority 1 and the USB
device task at priority 3, with preemption on (`cores/nRF5/main.cpp:88`,
`Adafruit_TinyUSB_nrf.cpp:85`, `FreeRTOSConfig.h:50` in the framework package). A poll
lasting tens of seconds therefore leaves the serial port working.

`packetDecode()` is in `firmware/shared/`, so the `experiments-rx` build already links it.
The panel takes up to 13 lines of 42 characters (`epaper.h`), and today's text scene uses
12. The longest version-1 packet is `PACKET_MAX_LEN` = 14 bytes, and 14 × " XX" is exactly
42 characters.

The transmitters' interval is `CYCLE_INTERVAL_S` in `firmware/shared/interval.h`: 30 s on
the bench now, 300 s in service.

Nothing here is reasoning about the system. The listening schedule exists only for this
experiment, so its why lives in the sketch's header comment, like the rest of
`experiments-rx`'s, and nothing goes into `_spec/`.

## Goals / Non-Goals

**Goals:**
- Once the receiver has heard a transmitter on 30 s, it hears every later packet, and it
  sleeps between windows.
- Every packet line on the panel describes the same packet: the last one that passed the CRC
  check and decoded.

**Non-Goals:**
- No change to the radio driver, the panel driver or the packet codec, and no new shared
  module.
- No model of the transmitter's clock. Arrival tracking belongs to `firmware/rx`
  (`_spec/arrival-tracking.md`).
- No host test (`_spec/hardware-architecture.md` §21, "Host Tests Check the Logic, the
  Bench Checks the Hardware").

## Decisions

**A cycle listens for up to 25 s, ends on the first packet, then sleeps 10 s.** Ending on
the packet is the driver's own behavior, so the sketch only passes the longer window. After
a packet at t = 0, the receiver sleeps 10 s, flashes green for 0.3 s, and listens from
about 10.3 s to 35.3 s. The next packet, at 30 s, falls inside that window:

```
 t (s)   RX                                   TX
 -----   ----------------------------------   ---------
   0     packet heard, window ends            packet n
   0     (panel refresh, ~2 s, if due)
         sleep 10 s
  10.3   green 0.3 s, then listen up to 25 s
  30     packet heard, window ends            packet n+1
         ... the same again, every 30 s
```

- **Before the first packet.** One 25 s window in every ~35 s cycle finds the transmitter
  within two cycles.
- **After a lost packet.** The window closes empty at ~35 s. The next one opens at ~45.6 s
  and hears the packet at 60 s, so one loss costs one packet.
- **The counters show the lock.** Once the receiver has locked on, `heard` keeps pace with
  `windows` on the panel. If it falls behind, packets are being missed.
- *Alternative: 10 s listening, 10 s sleep.* Rejected: the window after the sleep closes at
  ~20.3 s, before the next packet. The receiver then locks onto every other packet.
- *Alternative: listen without sleeping.* Rejected: the user wants the sleep kept.
- *Alternative: predict each arrival and open a short window.* Rejected for this change:
  that is the production receiver's job (`_spec/arrival-tracking.md`).

**The schedule is checked against the interval at compile time.** A `static_assert` on
`CYCLE_INTERVAL_S` requires that the sleep be shorter than the interval and that sleep plus
window be longer. At 30 s, 10 < 30 < 35 holds. At 300 s, the same numbers would hear packets
by chance rather than by design, so the build stops and the numbers have to be chosen again.
This is the fail-fast form of `.claude/rules/single-source-of-truth.md`: the window depends
on a value that `interval.h` owns.

**The panel refresh stays where it is: after the window, before the sleep.** The radio is
asleep then anyway, so the ~2 s refresh cannot cost a packet. It only moves the next window
2 s later, which the 30 s gap absorbs.

**The last reading is the last packet that passed the CRC check and decoded.** It is kept in
the sketch's existing `stats` struct: the decoded `Packet`, the cycle it arrived in, its
length, RSSI and LQI, and its first `PACKET_MAX_LEN` bytes.
- **CRC failure:** only the CRC-failure count goes up (`radio-packet`, "Framing and
  integrity"). The packet is never decoded.
- **CRC passes but `packetDecode()` rejects it:** this is reported on serial and changes
  nothing on the panel. With one version-1 transmitter it is not expected, so it gets no
  counter.
- *Alternative: show the last packet heard, whatever its CRC.* Rejected: the panel would
  mix one packet's radio figures with another packet's values.

**The text scene is the agreed 12-line layout:**

```
RX EXPERIMENT                cycle 412
windows 412    heard 410    CRC bad 0
noise floor -104 dBm
last reading in cycle 411
unit 0    packet 286    reset software
 24.82 C     24.84 %RH     pack 4044 mV
 14 B    RSSI -48 dBm    LQI 2
 01 00 1E 01 00 00 03 07 B2 09 B4 09 CC 0F
rail 3.321 V          die 26.0 C
vdd min 3290       max 3330 mV
up 2 h 17 m 4 s
USB connected
```

- **Formats.** Hundredths print with their sign, as the transmitter's log does (−0.05 °C).
- **Missing values.** A value the mask leaves out reads "no SHT45" for temperature and
  humidity together, or "no pack".
- **Reset reason names.** These come from a `switch` over the `PACKET_RESET_*` constants in
  `main.cpp`, so `packet.h` stays the only place the codes are defined.
- **Before the first reading.** Lines 4–8 say no reading has arrived yet and describe the
  listening schedule.
- **Unchanged.** The four-scene cycle (text on white, blank, text on black, blank) stays as
  it is.

**Serial gets one decoded line per heard packet**, printed after the driver's raw line. For
example:
`cycle 12: unit 0, packet 286, reset software, 24.82 C, 24.84 %RH, pack 4044 mV`.
A failed CRC check, or a packet the codec rejects, gets a line that says so instead. Serial
shows every packet, and the panel only every 3 minutes.

**The LED flashes green for 300 ms at the start of each loop, and that is all it does in
the loop.**
- **Removed:** the green while awake, `blinkTwice()` with its constants, the 1 s
  `AWAKE_MS` delay, and the `CFG_DEBUG` call to `telemetryVisualizeLed()`. Together they
  added about 4–5 s to every cycle.
- **Kept:** the blue during `setup()`. It runs once, before the first cycle.
- **Deleted from shared code:** `telemetryVisualizeLed()`, its band and blink constants,
  its `ledChannel()` helper, its declaration and header paragraph in `telemetry.h`, and the
  two closing paragraphs about it in `telemetry.cpp`. Nothing else calls it, and git keeps
  it. The "red blinks" lines in `_spec/lessons-learned/` logs stay: they record past runs.

**The sketch's header comment and its closing note on capture probability are rewritten**
for the new cycle. The comments about the scenes, sleep and power stay.

## Risks / Trade-offs

- [The transmitters move to 300 s] → The `static_assert` stops the `experiments-rx` build.
  New numbers are chosen then. The `tx` build is unaffected.
- [Up to 25 s of CPU polling with the radio in RX] → The serial port keeps working (see
  Context). The receiver draws tens of milliamps for about two-thirds of the time, which
  makes this a firmware for the bench on USB. Idle current is still measurable during the
  10 s sleep, on battery.
- [The panel's reading is up to ~3 minutes old] → "last reading in cycle N" against the
  header's cycle number shows its age.
- [A second transmitter] → Out of scope: one transmitter is assumed. A second unit's packet
  that arrives during the 10 s sleep after the first unit's packet would be lost.

## Migration Plan

`pio run -e experiments-rx` and `pio run -e tx` build on the Mac, and `pio test -e native`
still passes. Then the user uploads `experiments-rx` and runs the bench tasks; the board is
only ever uploaded or reset by the user. Rollback means reverting the change's commits.
Nothing persists on the device.
