# tx-cycle Specification

## Purpose

What a transmitter does from boot onward: when it wakes, measures and
transmits, what it does when a part is missing or fails, and the low-power
state it keeps between cycles. Its reasoning is in
`_spec/hardware-architecture.md` §8, §16.4 and §19–§20,
`_spec/arrival-tracking.md` and `_spec/transmitter-wiring.md`.

## Requirements

### Requirement: Absolute wake deadlines
The transmitter SHALL wake on absolute deadlines D(n) = D(0) + n × interval, counted in RTC ticks from the end of boot, so that the work a cycle does never changes the period.
Reasoning: `_spec/hardware-architecture.md` §19 — "The Cycle in Firmware"; `_spec/lessons-learned/time-is-counted-in-ticks.md` — "The tick count wraps every 48.5 days, and `millis()` jumps"

#### Scenario: A cycle's work takes longer than usual
- **WHEN** one cycle's measurement takes longer than the previous cycle's
- **THEN** the next deadline is still exactly one interval after the previous deadline

#### Scenario: The tick count wraps between two deadlines
- **WHEN** the 32-bit tick count wraps between deadline D(n) and deadline D(n+1)
- **THEN** D(n+1) still falls exactly one interval after D(n)

### Requirement: Transmission at a fixed offset after the deadline
The transmitter SHALL start each cycle's transmission at a fixed offset after that cycle's deadline, once the packet's measurements are complete, however long they took. The offset SHALL exceed the longest measurement path.
Reasoning: `_spec/arrival-tracking.md` — "Sizing the Window"

#### Scenario: A slow measurement
- **WHEN** a measurement takes longer than usual but finishes within the offset
- **THEN** the transmission starts at the deadline plus the offset

#### Scenario: A serial monitor is attached
- **WHEN** a USB serial monitor is attached and reading the log
- **THEN** the transmission starts at the deadline plus the offset, the same instant as without it

#### Scenario: The measurement overruns the offset
- **WHEN** a cycle's measurement is still running at the deadline plus the offset
- **THEN** the packet is transmitted as soon as it is ready
- **AND** that cycle's log reports the overrun
- **AND** the next deadline is unchanged

#### Scenario: The first packet after boot
- **WHEN** the transmitter finishes booting
- **THEN** its first packet is transmitted one offset after the end of boot, without waiting a full interval

### Requirement: Every cycle transmits while the radio is present
The transmitter SHALL transmit one packet every cycle while its radio is present. A sensor that is absent or fails SHALL only remove its values from that packet, never the packet itself.
Reasoning: `_spec/hardware-architecture.md` §19 — "The Cycle in Firmware"

#### Scenario: No sensor was found at boot
- **WHEN** no SHT45 answered at boot
- **THEN** every packet leaves out temperature and humidity and is still transmitted on schedule

#### Scenario: The sensor fails in one cycle
- **WHEN** the SHT45 does not answer, or its data fails the checksum, in one cycle
- **THEN** that cycle's packet leaves out temperature and humidity and is still transmitted on schedule

#### Scenario: No radio was found at boot
- **WHEN** no radio answered at boot
- **THEN** no transmission is attempted
- **AND** the schedule continues and the watchdog is still fed every cycle

### Requirement: Sensors are found once, at boot
The transmitter SHALL probe for its sensors once, at boot, and SHALL measure only the sensors it found then, never waiting on one that is absent.
Reasoning: `_spec/hardware-architecture.md` §8 — "Sensors Are Detected, Not Configured"

#### Scenario: No sensor is connected
- **WHEN** the transmitter boots with no sensor connected
- **THEN** boot completes without waiting on the sensor and the first packet is transmitted on schedule

#### Scenario: A sensor is connected after boot
- **WHEN** a sensor is connected while the transmitter is running
- **THEN** it is not measured until the transmitter next boots

### Requirement: Pack voltage where a divider is fitted
The transmitter SHALL put its pack voltage in a packet when the reading is at least 1000 mV, and SHALL leave it out when the reading is lower, which is what a board without the divider reads.
Reasoning: `_spec/hardware-architecture.md` §20 — "Why the Packet Has This Shape"

#### Scenario: A divider is fitted
- **WHEN** the pack reads 4300 mV through the divider
- **THEN** the packet carries a pack voltage of 4300 mV

#### Scenario: No divider is fitted
- **WHEN** the pack voltage reads below 1000 mV
- **THEN** the packet carries no pack voltage

### Requirement: The sensor rail is powered only to measure
The transmitter SHALL power the sensor module only while measuring it, and SHALL hold the I²C lines low whenever the module is unpowered.
Reasoning: `_spec/transmitter-wiring.md` — "The Sensor Rail Switch", "Gotchas"

#### Scenario: After a measurement, successful or not
- **WHEN** a cycle's measurement ends, whether or not the sensor answered
- **THEN** the sensor rail is off and SDA and SCL are driven low until the next measurement

### Requirement: Low-power state between cycles
Between cycles the transmitter SHALL leave the radio in SLEEP, the flash in deep power-down, the sensor rail off, the IMU and microphone rails grounded, and its SPI, I²C and ADC peripherals disabled — on every path, failures included. The flash SHALL be woken only at boot.
Reasoning: `_spec/hardware-architecture.md` §16.4 — "Transmitter Power Budget"; `_spec/lessons-learned/power-budget-and-onboard-telemetry.md`

#### Scenario: A transmission fails
- **WHEN** the radio does not complete a transmission
- **THEN** the radio is in SLEEP before the MCU sleeps

#### Scenario: Idle on battery
- **WHEN** the transmitter runs on its pack with USB disconnected, between two cycles
- **THEN** the current drawn from the pack, less the regulator's own quiescent current, is within the ~5 µA idle budget of `_spec/hardware-architecture.md` §16.4

### Requirement: A watchdog that runs through sleep
The transmitter SHALL run a watchdog that keeps counting while the CPU sleeps, pauses only while a debugger halts the CPU, and times out after two intervals. It SHALL be fed once per cycle after the radio is back in SLEEP, whether or not the packet went out.
Reasoning: `_spec/hardware-architecture.md` §19 — "The Cycle in Firmware"

#### Scenario: The firmware hangs
- **WHEN** the cycle stops completing, whether the MCU is stuck awake or asleep
- **THEN** the transmitter resets within two intervals and resumes transmitting
- **AND** its packets report a watchdog reset

#### Scenario: The radio is dead
- **WHEN** the radio is absent or every transmission fails
- **THEN** the watchdog is still fed every cycle and does not reset the transmitter

### Requirement: The log follows the transmission
The transmitter SHALL write each cycle's log to the USB serial port only after that cycle's transmission has completed, and SHALL keep its LED dark once its boot indication has ended.
Reasoning: `_spec/hardware-architecture.md` §19 — "The Cycle in Firmware"

#### Scenario: A serial monitor is attached
- **WHEN** a USB serial monitor is attached
- **THEN** each cycle's log appears after its packet has gone out, with the cycle's readings, the transmit outcome and any overrun

#### Scenario: Running on battery
- **WHEN** the transmitter runs its cycles on its pack
- **THEN** its LED stays dark

### Requirement: Unit configuration from the unit table
The transmitter SHALL take its unit ID, interval and output power from its row of the shared unit table, the row chosen by the unit index compiled into its image. Its unit ID SHALL be that index, and its interval the shared cycle interval plus one second per unit ID.
Reasoning: `_spec/hardware-architecture.md` §20 — "How a Transmitter Learns Which Unit It Is"; `_spec/hardware-architecture.md` §19 — "Transmission Intervals"

#### Scenario: The second outdoor unit
- **WHEN** a transmitter built with unit index 1 boots, on the 300 s service cycle interval
- **THEN** its packets carry unit ID 1, are transmitted every 301 s, and go out at the output power in row 1 of the unit table

### Requirement: A unit index with no row fails the build
A transmitter build whose unit index has no row in the unit table SHALL fail, and the failure SHALL name the unit index as the cause.

#### Scenario: An index past the last row
- **WHEN** the unit index is set to 3 while the unit table has three rows
- **THEN** the transmitter build fails, naming the unit index

### Requirement: The boot log names the unit
The transmitter's boot log SHALL give its unit ID and the name its row of the unit table carries.
Reasoning: `_spec/hardware-architecture.md` §20 — "How a Transmitter Learns Which Unit It Is"

#### Scenario: The second outdoor unit boots
- **WHEN** a transmitter built with unit index 1 boots with a USB serial monitor attached
- **THEN** its boot log gives unit ID 1 and the name "Outdoor 2"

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
