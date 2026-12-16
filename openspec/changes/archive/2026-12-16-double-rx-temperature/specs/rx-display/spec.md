# Spec Delta

## ADDED Requirements

### Requirement: The temperature is twice the humidity's size
The large reading SHALL show the temperature above the humidity, both starting at the left margin. The temperature's digits SHALL be twice as tall and twice as wide as the humidity's, and its round digits SHALL start as far below the top edge as the side margins are wide. Each value SHALL be right-aligned in its field and followed by its unit, the unit's top level with the digits' tops.
Reasoning: `_spec/receiver-display.md` — "How Large the Reading Is"

#### Scenario: Twice the size
- **WHEN** any reading is shown
- **THEN** the temperature's digits are twice as tall and twice as wide as the humidity's, and the humidity is below the temperature

#### Scenario: The widest temperature
- **WHEN** the temperature is −45.0 °C
- **THEN** the temperature and its `°C` lie on the panel, on one row

#### Scenario: The units hold still
- **WHEN** the temperature goes from +9.8 to −12.3 and the humidity from 100 to 7
- **THEN** `°C` and `%` stay where they were

### Requirement: The temperature's unit is a quarter of its digits
The temperature's `°C` SHALL be about a quarter of its digits' height. It SHALL reach into the right margin and keep its ink on the panel. The humidity's `%` SHALL be about half its digits' height.
Reasoning: `_spec/receiver-display.md` — "How Large the Reading Is"

#### Scenario: The units' sizes
- **WHEN** any reading is shown
- **THEN** `°C` is about a quarter as tall as the temperature's digits, `%` is about half as tall as the humidity's, and the top of each is level with its digits' tops

#### Scenario: Past the right margin
- **WHEN** any reading is shown
- **THEN** `°C` reaches into the right margin and none of its ink is cut off at the panel's edge

### Requirement: Every temperature carries its sign
Every temperature the panel shows, in the large reading and in the table, SHALL start with `+` when it rounds above zero and `−` when it rounds below. A temperature that rounds to zero SHALL show no sign. In the large reading the minus SHALL be as wide as the plus and level with its bar.
Reasoning: `_spec/receiver-display.md` — "Resolution"

#### Scenario: Signs
- **WHEN** the temperature is 24.85 °C, 0.05 °C, −0.05 °C, 0.04 °C or −0.04 °C
- **THEN** it reads +24.9, +0.1, −0.1, 0.0 or 0.0

#### Scenario: The table agrees with the large reading
- **WHEN** the unit shown large last read 12.34 °C
- **THEN** the large reading shows `+12.3`, and so does that unit's column in the table

#### Scenario: The minus in the large reading
- **WHEN** the large reading shows −8.4 °C
- **THEN** its minus is as wide as a plus and level with the plus's bar

### Requirement: A table column per built transmitter
Beside the humidity the panel SHALL show a table with one column per built transmitter, headed by its unit ID, and one row each, labelled `V`, `dBm`, `pkt`, `age` and `°C`, for the pack voltage, RSSI and sequence number of the unit's last packet, the time since it was last heard, and its last temperature. The column of the transmitter shown large SHALL be marked. A value the unit has not sent SHALL show as `--`.
Reasoning: `_spec/receiver-display.md` — "The Diagnostics Table"

#### Scenario: A unit never heard
- **WHEN** a built unit has not been heard since boot
- **THEN** every value in its column shows `--`

#### Scenario: Pack voltage left out
- **WHEN** a unit's last packet left out the pack voltage
- **THEN** its column's voltage shows `--` and its other values are shown

#### Scenario: The marked column
- **WHEN** unit 1 is shown large
- **THEN** unit 1's column is headed `<TX1` and no other column is marked

### Requirement: A table column for the receiver
The table SHALL end with a receiver column, headed `RX`, that gives in the transmitters' rows the receiver's 3.3 V rail voltage under `V`, the last noise floor it measured under `dBm`, its uptime under `pkt`, and USB or BAT under `age`. Its `°C` row SHALL be blank. The uptime SHALL read hours and minutes below a day, days and hours below 100 days, and whole days after.
Reasoning: `_spec/receiver-display.md` — "The Diagnostics Table"

#### Scenario: On USB
- **WHEN** USB power is present
- **THEN** the receiver's column says USB and gives the rail voltage in the row of the transmitters' pack voltage

#### Scenario: On the battery
- **WHEN** USB power is absent
- **THEN** the receiver's column says BAT

#### Scenario: The uptime
- **WHEN** the receiver has run for 5 h 7 min, for 12 days 5 h, or for 150 days
- **THEN** its uptime reads `5h07m`, `12d05h` or `150d`

## MODIFIED Requirements

### Requirement: The coldest recent transmitter is shown large
At every refresh the panel SHALL show large the temperature and humidity of one transmitter, the candidate with the lowest temperature. A candidate is a built unit heard within the last two of its intervals whose last packet carried both temperature and humidity. A tie SHALL go to the lower unit ID.
Reasoning: `_spec/receiver-display.md` — "The Large Reading — the Coldest Transmitter"

#### Scenario: Two candidates
- **WHEN** unit 0 last read 12.4 °C and 61 %RH, unit 1 last read 9.8 °C and 70 %RH, and both are candidates
- **THEN** the large reading shows 9.8 °C and 70 %, both from unit 1

#### Scenario: The colder unit has gone quiet
- **WHEN** the unit with the lower last temperature was last heard more than two of its intervals ago
- **THEN** it is not a candidate and the other unit is shown large

#### Scenario: A packet without the SHT45 values
- **WHEN** a unit's last packet left out temperature or humidity
- **THEN** that unit is not a candidate

#### Scenario: The choice changes between refreshes
- **WHEN** at the next refresh the other candidate reads the lower temperature
- **THEN** the large reading shows that unit's temperature and humidity

#### Scenario: Equal temperatures
- **WHEN** both candidates read the same temperature
- **THEN** the unit with the lower ID is shown large

### Requirement: No candidate shows placeholders
When no transmitter is a candidate, the large reading SHALL show `--.-` for the temperature and `--` for the humidity, and SHALL NOT show a value from an earlier packet.
Reasoning: `_spec/receiver-display.md` — "The Large Reading — the Coldest Transmitter"

#### Scenario: Every transmitter is silent
- **WHEN** no built unit has been heard within the last two of its intervals
- **THEN** the large reading shows `--.-` and `--`

### Requirement: Resolution of the large reading
The temperature SHALL be shown to 0.1 °C, rounded half away from zero. The humidity SHALL be clamped to 0–100 %RH and shown as a whole percent, rounded half away from zero.
Reasoning: `_spec/receiver-display.md` — "Resolution"; `_spec/hardware-architecture.md` §20 — "Why the Packet Has This Shape"

#### Scenario: Temperatures
- **WHEN** the temperature is 24.85 °C, −0.05 °C or −0.04 °C
- **THEN** it reads +24.9, −0.1 or 0.0

#### Scenario: Humidity beyond the range
- **WHEN** the humidity is 119.00 %RH or −6.00 %RH
- **THEN** it reads 100 or 0

#### Scenario: Humidity rounding
- **WHEN** the humidity is 56.50 %RH
- **THEN** it reads 57

### Requirement: The diagnostics sit at the bottom
The link counters SHALL be the panel's last line, their ink ending as far above the bottom edge as the side margins are wide. The table SHALL sit directly above them, beside the humidity, its header level with the humidity's top. Only the background pattern SHALL show between their boxes and the temperature's. The layout SHALL hold at most two built transmitters, and a third SHALL fail the receiver's build.
Reasoning: `_spec/receiver-display.md` — "The Diagnostics Table"

#### Scenario: Two transmitters built
- **WHEN** units 0 and 1 are built and the Indoor unit is not
- **THEN** the table shows its header and five rows, with columns for TX0, TX1 and RX, directly above the counters and beside the humidity, and only the background pattern shows between the boxes of the temperature, the humidity and the table

#### Scenario: Another unit is built
- **WHEN** a third unit is marked built
- **THEN** the `rx` firmware does not build, rather than draw the table into the humidity

### Requirement: The table is packed against the right margin
The label column SHALL be 3 characters wide. Each unit's column SHALL be 6 characters with one space before it, as wide as the widest of its values: `-138` dBm, packet 999999, an uptime of `99d23h`, an age of `999 d`, a temperature of `+130.0` and the header `<TX0`. The table's lines SHALL share one left edge, placed so that the table ends at the right margin.
Reasoning: `_spec/receiver-display.md` — "The Diagnostics Table"

#### Scenario: The widest rows
- **WHEN** both transmitters show 7.20 V, −138 dBm and packet 999999, TX0 is shown large at −45.0 °C and was heard 0 s ago, TX1 last read +130.0 °C and was heard 999 days ago, and the receiver shows 3.30 V, −138 dBm, `99d23h` and USB
- **THEN** the table's lines read `      <TX0    TX1     RX`, `V     7.20   7.20   3.30`, `dBm   -138   -138   -138`, `pkt 999999 999999 99d23h`, `age    0 s  999 d    USB` and `°C   -45.0 +130.0`, and the full lines end at the right margin

#### Scenario: A typical row
- **WHEN** TX0 is shown large with 4.09 V, −62 dBm, packet 1117, age `1 s` and +12.3 °C
- **THEN** each value in its rows is right-aligned under its unit's ID, and each row's label starts at the table's left edge

#### Scenario: A value wider than its column
- **WHEN** TX0's packet number has eight digits
- **THEN** it takes the space before it, the values after it in its line shift right by one character, and no other line moves

## REMOVED Requirements

### Requirement: The large reading is one row of large digits
**Reason**: The temperature is drawn at twice the humidity's size, above it. "The temperature is twice the humidity's size" and "The temperature's unit is a quarter of its digits" replace this requirement.
**Migration**: None. The receiver draws the new layout at its first refresh after it is reflashed.

### Requirement: A table row per built transmitter
**Reason**: The table turns vertical. "A table column per built transmitter" replaces this requirement.
**Migration**: None.

### Requirement: A table row for the receiver
**Reason**: The table turns vertical. "A table column for the receiver" replaces this requirement.
**Migration**: None.
