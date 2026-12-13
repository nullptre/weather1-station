# Proposal

## Why

A transmitter now runs on the bench and sends a packet every 30 s, but the only way to see
what it sends is a serial monitor on the transmitter itself. That view is gone the moment it
runs on its pack. `experiments-rx` opens one 100 ms window per ~13 s cycle. Against a
free-running 30 s transmitter, that catches about one packet an hour, and it shows only the
first 8 raw bytes of what it catches. A receiver that hears every packet and shows the last
reading decoded gives the first end-to-end view of the link.

## What Changes

- Each cycle flashes the LED green once for 300 ms, listens for up to 25 s and stops as soon
  as a packet arrives, then sleeps 10 s. The flash checks stay as they are. With the
  transmitter on 30 s, the sleep after a packet ends well before the next one, and the next
  window reaches past it, so every packet is heard and the receiver still sleeps between
  them.
- A packet that passes the radio's CRC check is decoded with the shared codec and kept as
  the last reading. A packet that fails the CRC check is counted, and is never shown as a
  reading.
- The panel's text scene shows the last reading decoded: unit, packet number, reset reason,
  temperature, humidity and pack voltage. Below it come the packet's length, RSSI and LQI,
  and then the whole packet in hex. The CRC failure count moves onto the windows/heard line.
  A value the packet leaves out reads "no SHT45" or "no pack". The four-scene refresh cycle
  is unchanged.
- The serial log gets one decoded line per heard packet, beside the radio driver's raw line.
- The other LED uses in the loop go: the green while awake, the two green blinks on a
  packet, the 1 s awake delay and the rail-voltage blink. `telemetryVisualizeLed()` is
  deleted, since nothing else calls it. The blue LED during boot stays.
- The window and sleep durations are checked at compile time against the shared cycle
  interval. A change of interval then stops this build, instead of silently costing
  packets.

Out of scope: predicted arrival windows (the production receiver, `firmware/rx`), counting
missed packets, measuring the transmitter's period or jitter, and any change to the radio
driver, the panel driver or the packet format.

## Capabilities

### New Capabilities

None. `experiments-rx` is a bench experiment, not a capability of the system, so this
change sets `skip_specs: true`.

### Modified Capabilities

None. The receiver follows `radio-packet` as it stands: it discards a packet that fails the
CRC check and decodes the rest with the shared codec.

## Impact

- `firmware/experiments-rx/src/main.cpp`: the cycle, the last reading, the panel scene, the
  serial line, and the header and closing comments, which describe the 100 ms window.
- `firmware/shared/telemetry.h` and `telemetry.cpp`: `telemetryVisualizeLed()`, its
  constants and the notes that describe it are removed. The `tx` build never calls it.
- No change to `firmware/shared/cc1101.*`, `epaper.*` or `packet.*`.
- Current: once it has found the transmitter, the receiver listens about 20 s of every
  30 s, with the radio in RX and the CPU polling. This is a firmware for the bench on USB.
  The sleep between windows keeps today's idle state.
- No host tests: the change lives in the experiment's sketch, which the native environment
  does not build (`_spec/hardware-architecture.md` §21, "Host Tests Check the Logic, the
  Bench Checks the Hardware").
