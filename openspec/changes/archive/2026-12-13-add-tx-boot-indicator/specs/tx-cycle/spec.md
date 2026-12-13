# Spec Delta

## MODIFIED Requirements

### Requirement: The log follows the transmission
The transmitter SHALL write each cycle's log to the USB serial port only after that cycle's transmission has completed, and SHALL keep its LED dark once its boot indication has ended.
Reasoning: `_spec/hardware-architecture.md` §19 — "The Cycle in Firmware"

#### Scenario: A serial monitor is attached
- **WHEN** a USB serial monitor is attached
- **THEN** each cycle's log appears after its packet has gone out, with the cycle's readings, the transmit outcome and any overrun

#### Scenario: Running on battery
- **WHEN** the transmitter runs its cycles on its pack
- **THEN** its LED stays dark

## ADDED Requirements

### Requirement: The LED reports boot and pack condition at boot
At the end of every boot, before the first packet, the transmitter SHALL flash its LED green for 300 ms, keep it dark for 500 ms, and then flash it blue for 300 ms if the pack reads at least 3200 mV, or red six times for 150 ms each, 150 ms apart, if it reads lower.
Reasoning: `_spec/hardware-architecture.md` §19 — "The Cycle in Firmware"; `_spec/transmitter-wiring.md` — "Pack Voltage Sense"

#### Scenario: A good pack
- **WHEN** the transmitter boots on a pack reading 4300 mV
- **THEN** its LED flashes green for 300 ms, stays dark for 500 ms and flashes blue for 300 ms, with no red flash
- **AND** the first packet is transmitted after the indication has ended

#### Scenario: A low pack
- **WHEN** the transmitter boots on a pack reading 3100 mV
- **THEN** its LED flashes green for 300 ms, stays dark for 500 ms and flashes red six times for 150 ms each, with no blue flash

#### Scenario: No pack reading
- **WHEN** the pack reads below 1000 mV at boot, as it does on USB with no pack connected or on a board with no divider
- **THEN** the LED shows the low-pack indication

#### Scenario: A freshly connected pack
- **WHEN** a pack that reads 4300 mV once settled is connected to an unpowered transmitter
- **THEN** the LED flashes blue, not red
