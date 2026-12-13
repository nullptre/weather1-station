# Tasks

The user runs the bench tasks: they flash or reset the boards, then paste the serial output
back or report what the panel and LED did. Nothing here uploads to a board on its own.

## 1. The cycle and the LED

- [x] 1.1 In `firmware/experiments-rx/src/main.cpp`, give `loop()` the cycle described in
  design.md. Cover:
  - a 300 ms green flash at the start of each loop
  - a 25 s receive window and a 10 s sleep
  - a `static_assert` that the sleep is shorter than `CYCLE_INTERVAL_S` and that sleep plus
    window is longer
  - removal of the awake green, `blinkTwice()` and its constants, `AWAKE_MS`, and the
    `telemetryVisualizeLed()` call

  Leave the blue during `setup()` as it is. Rewrite the header comment and the closing
  capture-probability note for the new cycle.

  Verify:
  - `pio run -e experiments-rx` builds.
  - Temporarily setting `CYCLE_INTERVAL_S` to 300 fails that build with the assert's
    message. Restore it, and `git diff firmware/shared/interval.h` is empty.
  - `grep -n -e "100 ms" -e "1 percent" -e "11.5 s" -e "blink" firmware/experiments-rx/src/main.cpp`
    finds nothing that describes the old cycle.
- [x] 1.2 Delete `telemetryVisualizeLed()` from `firmware/shared/telemetry.cpp` and
  `telemetry.h`: its band and blink constants, its `ledChannel()` helper, its `#if
  CFG_DEBUG` blocks, the header paragraph that describes it, and the two closing paragraphs
  in `telemetry.cpp` about its cost and `CFG_DEBUG`. Keep the POFCON paragraph.

  Verify:
  - `grep -rn telemetryVisualizeLed firmware` returns nothing.
  - `pio run -e experiments-rx` and `pio run -e tx` build.
  - `pio test -e native` passes.

## 2. The last reading

- [x] 2.1 In `main.cpp`, keep the last reading as design.md defines it: the last packet that
  passed the CRC check and decoded with `packetDecode()`. Store its decoded `Packet`, its
  cycle, its length, RSSI and LQI, and its first `PACKET_MAX_LEN` bytes. Also:
  - count CRC failures
  - print one decoded serial line per heard packet, after the driver's raw line
  - for a failed CRC check, or a packet the codec rejects, print a line that says so and
    leave the last reading unchanged

  Verify `pio run -e experiments-rx` builds.
- [x] 2.2 Compose the text scene in the 12-line layout from design.md:
  - the decoded unit, packet number and reset reason, with names from a `switch` over
    `PACKET_RESET_*`
  - temperature and humidity in signed hundredths, or "no SHT45"
  - pack voltage, or "no pack"
  - the length, RSSI and LQI line
  - the whole packet in hex
  - the CRC-failure count on the windows/heard line
  - a "no reading yet" text that describes the listening schedule

  Verify:
  - `pio run -e experiments-rx` builds.
  - Count each line at its widest realistic values: counters to 6 digits, −40.00 °C,
    100.00 %RH, 14 bytes of hex. Every line fits in 42 characters.

## 3. Bench verification

- [x] 3.1 Bench, transmitter running on its 30 s interval, receiver on USB: upload
  `experiments-rx` and paste the boot log and about 3 minutes of serial output. Verify:
  - each cycle starts with one green flash, and the LED does nothing else in the loop
  - after the first heard packet, every window ends with a packet after about 19.7 s
    (about 17.7 s in a cycle that followed a panel refresh)
  - the decoded packet numbers are consecutive
  - each decoded line agrees with the raw hex on the driver's line above it
- [x] 3.2 Bench, same setup: after the first refresh that carries text, report or photograph
  the panel. Verify:
  - its lines match design.md's layout and none is cut off
  - the reading matches the serial line for the cycle the panel names
- [x] 3.3 Bench, same setup: reset the transmitter with its button, then again by uploading
  `tx`, and paste the receiver's serial output around each reset. Verify:
  - the receiver hears the transmitter again within two cycles each time, though not
    necessarily its packet 0
  - the reset reason reads pin after the button and software after the upload
  - every packet after that is heard
- [x] 3.4 Add the run as a measurement log in `_spec/lessons-learned/`: conditions at the
  top and numbers at the bottom, including RSSI, LQI and CRC failures over the run. Index it
  under "Measurement Logs" in `_spec/lessons-learned/README.md`. Verify the README links the
  new file by its exact name.

## Workflow follow-up

- Archive the change once the bench tasks pass. It carries no spec delta (`skip_specs:
  true`).
- Merge `add-experiments-rx-last-reading` into `move-to-openspec`, as the earlier changes
  were.
