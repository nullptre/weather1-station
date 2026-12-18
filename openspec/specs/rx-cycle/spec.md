# rx-cycle Specification

## Purpose

What the receiver does from boot onward: which packets it accepts, how it finds and
follows each built transmitter on a predicted window, how a listen begins and ends, how it
backs off from a unit it cannot find, the red LED's flashes through a search, its log, its
watchdog and the low-power state it keeps between wakes. Its reasoning is in
`_spec/arrival-tracking.md`, `_spec/hardware-architecture.md` §11, §12, §16.3 and §20,
`_spec/receiver-display.md`, `_spec/receiver-wiring.md` and
`_spec/lessons-learned/time-is-counted-in-ticks.md`.

## Requirements

### Requirement: Accepted packets
The receiver SHALL accept a packet only when it passes the radio's CRC check, decodes as a packet version it knows, and names a unit whose row in the unit table is marked built. It SHALL discard every other packet, and a discarded packet SHALL change no unit's state.
Reasoning: `_spec/hardware-architecture.md` §20 — "Why the Packet Has This Shape"

#### Scenario: A packet fails the CRC
- **WHEN** a packet arrives whose CRC check fails
- **THEN** it is discarded and counted as a CRC failure
- **AND** no unit's state changes

#### Scenario: A packet of an unknown version
- **WHEN** a packet passes the CRC but carries a version the codec does not know
- **THEN** it is discarded and no unit's state changes

#### Scenario: A unit ID with no row, or a row not built
- **WHEN** a packet passes the CRC and decodes, but names a unit ID with no row in the unit table, or the row of a unit marked not built
- **THEN** it is discarded and no unit's state changes

### Requirement: Packets are credited to the unit they name
Every accepted packet SHALL update the unit named in it, whatever listen it arrived in, and SHALL update no other unit.
Reasoning: `_spec/arrival-tracking.md` — "Staggered Intervals Keep Units Apart"

#### Scenario: One unit's packet in another unit's window
- **WHEN** unit 0's packet is accepted during a window opened for unit 1
- **THEN** unit 0 is re-anchored on that arrival
- **AND** unit 1 is unchanged and its window stays open

#### Scenario: A tracked unit's packet during a search
- **WHEN** a tracked unit's packet is accepted during a search for another unit
- **THEN** the tracked unit is re-anchored on that arrival and the search continues

### Requirement: Arrival time is the sync word's tick
The receiver SHALL take a packet's arrival time as the RTC tick at which its sync word was detected.
Reasoning: `_spec/arrival-tracking.md` — "Model the Clock, Don't Discipline It"; `_spec/arrival-tracking.md` — "The First Tracker"

#### Scenario: Work after the packet
- **WHEN** reading the packet out, measuring the noise floor or writing the log takes longer than usual
- **THEN** the packet's arrival time is unchanged

### Requirement: A search at boot
After boot the receiver SHALL listen continuously until it has heard every built unit, or until one interval of the slowest built unit plus twice the guard has passed.
Reasoning: `_spec/arrival-tracking.md` — "Acquisition"

#### Scenario: Every built unit is alive
- **WHEN** the receiver boots and every built unit is transmitting
- **THEN** the search ends as soon as the last built unit is heard
- **AND** every built unit is tracked from its arrival

#### Scenario: A built unit is silent
- **WHEN** the receiver boots and one built unit never transmits
- **THEN** the search runs its full length
- **AND** the units heard are tracked and the silent one backs off

### Requirement: A predicted window per tracked unit
For a unit last heard at arrival A, with k of its packets missed since, the receiver SHALL listen from P − (k+1) × guard to P + (k+1) × guard, where P = A + (k+1) × interval. The interval SHALL be the unit's nominal interval from the unit table, and the guard SHALL be 100 ms.
Reasoning: `_spec/arrival-tracking.md` — "The First Tracker"

#### Scenario: The next packet is heard
- **WHEN** a tracked unit's packet is accepted in its window
- **THEN** the unit's next window is centred one interval after this arrival, with a half-width of one guard

#### Scenario: One packet is missed
- **WHEN** a tracked unit's window ends without its packet
- **THEN** its next window is centred two intervals after its last arrival, with a half-width of two guards

### Requirement: A listen ends at its end or when its units are heard
A listen SHALL end only when its end time is reached or when every unit it waits for has been heard. A discarded packet, or an accepted packet from a unit the listen does not wait for, SHALL NOT end it.
Reasoning: `_spec/arrival-tracking.md` — "When a Listen Ends"

#### Scenario: A stray packet early in a window
- **WHEN** a packet that fails the CRC arrives early in a unit's window, and that unit's packet arrives later in the same window
- **THEN** the window stays open after the stray packet and the unit's packet is accepted

#### Scenario: Nothing arrives
- **WHEN** a unit's window reaches its end without that unit's packet
- **THEN** the listen ends and the unit's missed count increases by one

### Requirement: Overlapping listens merge
When two listens overlap, the receiver SHALL listen continuously from the earlier start to the later end, waiting for the units of both.
Reasoning: `_spec/arrival-tracking.md` — "When a Listen Ends"

#### Scenario: Two units cross
- **WHEN** unit 1's window opens before unit 0's window has ended, and both packets arrive within their windows
- **THEN** both packets are accepted and both units are re-anchored

#### Scenario: A window inside a search
- **WHEN** a tracked unit's window falls within a search for another unit
- **THEN** the radio listens throughout and the tracked unit's packet is accepted

### Requirement: A unit that misses three windows is searched
After a unit's third window in a row ends without its packet, the receiver SHALL search for it: listen continuously until it is heard or until one of its intervals plus twice the guard has passed.
Reasoning: `_spec/arrival-tracking.md` — "Missing, Searching, Backing Off"

#### Scenario: A transmitter reboots
- **WHEN** a tracked unit reboots, so its packets move to a new phase and its next three windows end empty
- **THEN** the receiver searches for it, hears it, and tracks it from that arrival

#### Scenario: Two windows missed, then heard
- **WHEN** a unit misses two windows and its packet is accepted in the third
- **THEN** no search is started and its missed count returns to zero

### Requirement: A failed search backs off
A unit that a search did not find SHALL be searched again 1 h after that search ended, then 4 h after the next failed search, then every 6 h until it is heard. Hearing it in any listen SHALL return it to tracking and clear its backoff.
Reasoning: `_spec/arrival-tracking.md` — "Acquisition"; `_spec/arrival-tracking.md` — "Missing, Searching, Backing Off"

#### Scenario: A transmitter stays dead
- **WHEN** a unit is not found by its search and stays silent
- **THEN** it is searched again 1 h later, 4 h after that, and every 6 h after that

#### Scenario: A lost unit is heard in another listen
- **WHEN** a unit waiting out its backoff is heard during another unit's window or search
- **THEN** it is tracked from that arrival and its backoff is cleared

### Requirement: The red LED flashes through a search
While a listen that searches for a unit runs, the red LED SHALL be lit for 50 ms every 2 s, counted from the listen's start, and SHALL be off when the listen ends, however it ends. Lighting it SHALL NOT pause the radio's listening. A listen that searches for no unit SHALL leave the red LED off.
Reasoning: `_spec/receiver-display.md` — "Showing a Search"

#### Scenario: A search runs its full length
- **WHEN** a search for a silent unit runs for one of its intervals plus two guards
- **THEN** the red LED is lit for 50 ms at the search's start and every 2 s after it
- **AND** it is off when the search ends

#### Scenario: The boot search
- **WHEN** the receiver boots
- **THEN** the red LED flashes through the boot search

#### Scenario: The unit is heard while the LED is lit
- **WHEN** the searched unit's packet is accepted while the red LED is lit
- **THEN** the listen ends and the red LED is off

#### Scenario: A packet during a flash
- **WHEN** a packet's sync word arrives while the red LED is lit
- **THEN** the packet is received and its arrival time is its sync word's tick

#### Scenario: A window with no search
- **WHEN** a tracked unit's window opens and closes, and no search falls within it
- **THEN** the red LED stays off

### Requirement: Time is counted in ticks
The receiver SHALL compute every instant it schedules from RTC tick counts by unsigned difference, and SHALL wait for an absolute tick rather than for a duration, so that its schedule holds across the 32-bit tick wrap and does not move with the work done before a wait.
Reasoning: `_spec/lessons-learned/time-is-counted-in-ticks.md` — "The tick count wraps every 48.5 days, and `millis()` jumps"

#### Scenario: The tick count wraps between two arrivals
- **WHEN** the tick count wraps between a unit's arrival and its next window
- **THEN** the window opens one interval after the arrival, less the guard, as it does without the wrap

#### Scenario: A refresh before a window
- **WHEN** a panel refresh runs between two windows
- **THEN** the next window opens at its predicted tick

### Requirement: A transmitter's reboot is logged
When an accepted packet carries a sequence number lower than the last one heard from its unit, the receiver SHALL log that the unit rebooted, with the reset reason the packet carries.
Reasoning: `_spec/hardware-architecture.md` §20 — "Why the Packet Has This Shape"

#### Scenario: Sequence number drops
- **WHEN** a unit last heard at sequence number 4021 is next heard at sequence number 0
- **THEN** the log reports that unit's reboot and the packet's reset reason

### Requirement: Every arrival is logged with its residual
The receiver SHALL log one line per accepted packet with its unit, sequence number, values and RSSI. When the packet landed in its own unit's predicted window, the line SHALL also give the residual: the arrival tick minus the predicted tick. Every window that ends without its unit's packet, and every search, SHALL be logged too.
Reasoning: `_spec/arrival-tracking.md` — "Sizing the Window"; `_spec/arrival-tracking.md` — "The First Tracker"

#### Scenario: A packet in its window
- **WHEN** a unit's packet is accepted 7 ticks after its predicted tick
- **THEN** its log line gives a residual of +7 ticks

#### Scenario: A search ends
- **WHEN** a search ends
- **THEN** the log names the units it found, the units it did not, and when each unit not found will be searched next

### Requirement: The log follows the listen
The receiver SHALL write a listen's log only after the listen has ended.
Reasoning: `_spec/arrival-tracking.md` — "When a Listen Ends"

#### Scenario: A serial monitor is attached
- **WHEN** a USB serial monitor is attached and reading the log
- **THEN** every window opens at its predicted tick, as it does without the monitor

### Requirement: A watchdog that runs through sleep
The receiver SHALL run a watchdog that keeps counting while the CPU sleeps, pauses only while a debugger halts the CPU, and times out after two refresh periods. It SHALL be fed on every wake and after every listen.
Reasoning: `_spec/hardware-architecture.md` §12 — "GPIO Budget"; `_spec/receiver-display.md` — "When the Panel Refreshes"

#### Scenario: The firmware hangs
- **WHEN** the firmware stops making progress
- **THEN** the receiver resets within two refresh periods and its next boot log gives the reset reason as the watchdog

#### Scenario: A full search followed by a refresh
- **WHEN** a search runs its full length and a refresh follows it
- **THEN** the watchdog does not reset the receiver

### Requirement: Low-power state between wakes
Between listens and refreshes the receiver SHALL leave the radio in SLEEP, the flash in deep power-down, the IMU and microphone rails grounded, and the panel asleep with RST held low and CS high. It SHALL never start an I²C bus.
Reasoning: `_spec/hardware-architecture.md` §16.3 — "Receiver Power Budget"; `_spec/hardware-architecture.md` §11 — "Permanent Rail, Parked Panel"; `_spec/receiver-wiring.md` — "Gotchas"

#### Scenario: Asleep between windows on the pack
- **WHEN** the receiver runs on its pack with USB disconnected and sleeps between windows
- **THEN** the current it draws, less the regulator's own quiescent current, is within the idle figure of `_spec/hardware-architecture.md` §16.3
