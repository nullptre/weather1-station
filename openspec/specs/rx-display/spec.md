# rx-display Specification

## Purpose

What the receiver's e-paper panel shows and when it refreshes: the one transmitter whose
reading is drawn large, how it is chosen and how large it is drawn, the diagnostics table
and link counters at the bottom of the panel, the refresh rules that keep the panel alive
and out of the radio's way, and the background: a random pattern drawn afresh at every
refresh, with each piece of text on a blank box, in a polarity that alternates from one
refresh to the next. Its reasoning is in `_spec/receiver-display.md` and
`_spec/hardware-architecture.md` §11, §12 and §20.

## Requirements

### Requirement: The coldest recent transmitter is shown large
At every refresh the panel SHALL show large the temperature and humidity of one transmitter, the candidate with the lowest temperature. A candidate is a built unit heard within the last two of its intervals whose last packet carried both temperature and humidity. A tie SHALL go to the lower unit ID.
Reasoning: `_spec/receiver-display.md` — "The Large Reading — the Coldest Transmitter"

#### Scenario: Two candidates
- **WHEN** unit 0 last read 12.4 °C and 61 %RH, unit 1 last read 9.8 °C and 70 %RH, and both are candidates
- **THEN** the large row shows 9.8 °C and 70 %, both from unit 1

#### Scenario: The colder unit has gone quiet
- **WHEN** the unit with the lower last temperature was last heard more than two of its intervals ago
- **THEN** it is not a candidate and the other unit is shown large

#### Scenario: A packet without the SHT45 values
- **WHEN** a unit's last packet left out temperature or humidity
- **THEN** that unit is not a candidate

#### Scenario: The choice changes between refreshes
- **WHEN** at the next refresh the other candidate reads the lower temperature
- **THEN** the large row shows that unit's temperature and humidity

#### Scenario: Equal temperatures
- **WHEN** both candidates read the same temperature
- **THEN** the unit with the lower ID is shown large

### Requirement: No candidate shows placeholders
When no transmitter is a candidate, the large row SHALL show `--.-` for the temperature and `--` for the humidity, and SHALL NOT show a value from an earlier packet.
Reasoning: `_spec/receiver-display.md` — "The Large Reading — the Coldest Transmitter"

#### Scenario: Every transmitter is silent
- **WHEN** no built unit has been heard within the last two of its intervals
- **THEN** the large row shows `--.-` and `--`

### Requirement: Resolution of the large reading
The temperature SHALL be shown to 0.1 °C, rounded half away from zero, with no minus sign on a value that rounds to zero. The humidity SHALL be clamped to 0–100 %RH and shown as a whole percent, rounded half away from zero.
Reasoning: `_spec/receiver-display.md` — "Resolution"; `_spec/hardware-architecture.md` §20 — "Why the Packet Has This Shape"

#### Scenario: Temperatures
- **WHEN** the temperature is 24.85 °C, −0.05 °C or −0.04 °C
- **THEN** it reads 24.9, −0.1 or 0.0

#### Scenario: Humidity beyond the range
- **WHEN** the humidity is 119.00 %RH or −6.00 %RH
- **THEN** it reads 100 or 0

#### Scenario: Humidity rounding
- **WHEN** the humidity is 56.50 %RH
- **THEN** it reads 57

### Requirement: The large reading is one row of large digits
The large reading SHALL show the temperature and the humidity side by side on one row, each value right-aligned in its field and followed by its unit. The digits SHALL be the largest that let `-45.0°C` and `100%` fit together between the panel's margins, with a clear gap between them. The units SHALL be about half the digits' height, their tops level with the digits' tops.
Reasoning: `_spec/receiver-display.md` — "How Large the Reading Is"

#### Scenario: The widest reading
- **WHEN** the large reading is −45.0 °C and 100 %
- **THEN** both values and both units are on one row inside the margins, with a clear gap between `°C` and `100`

#### Scenario: The units hold still
- **WHEN** the temperature goes from 9.8 to −12.3 and the humidity from 100 to 7
- **THEN** `°C` and `%` stay where they were

#### Scenario: Smaller units
- **WHEN** any reading is shown
- **THEN** `°C` and `%` are about half as tall as the digits, and their tops are level with the digits' tops

### Requirement: A table row per built transmitter
Below the large row the panel SHALL show a table with one row per built transmitter, labelled by its unit ID. Each row gives the pack voltage, RSSI and sequence number of the unit's last packet, the time since it was last heard, and its last temperature. The row of the transmitter shown large SHALL be marked. A value the unit has not sent SHALL show as `--`.
Reasoning: `_spec/receiver-display.md` — "The Diagnostics Table"

#### Scenario: A unit never heard
- **WHEN** a built unit has not been heard since boot
- **THEN** every value in its row shows `--`

#### Scenario: Pack voltage left out
- **WHEN** a unit's last packet left out the pack voltage
- **THEN** its row's voltage shows `--` and its other values are shown

#### Scenario: The marked row
- **WHEN** unit 1 is shown large
- **THEN** unit 1's row is marked and no other row is

### Requirement: A table row for the receiver
The table SHALL end with a receiver row giving, under the same column labels as the transmitter rows, the receiver's 3.3 V rail voltage, the last noise floor it measured, its uptime, and whether it is running on USB or on its battery.
Reasoning: `_spec/receiver-display.md` — "The Diagnostics Table"

#### Scenario: On USB
- **WHEN** USB power is present
- **THEN** the receiver row says USB and gives the rail voltage under the same label as the transmitters' pack voltage

#### Scenario: On the battery
- **WHEN** USB power is absent
- **THEN** the receiver row says BAT

### Requirement: Uptime survives the tick wrap
The uptime SHALL keep increasing across the 32-bit tick wrap.
Reasoning: `_spec/lessons-learned/time-is-counted-in-ticks.md` — "The tick count wraps every 48.5 days, and `millis()` jumps"

#### Scenario: Fifty days up
- **WHEN** the receiver has run for 50 days without a reset
- **THEN** its uptime reads 50 days

### Requirement: Link counters
Below the table the panel SHALL show three counts since boot: packets accepted, predicted windows that ended without their unit's packet, and packets that failed the CRC.
Reasoning: `_spec/receiver-display.md` — "The Diagnostics Table"

#### Scenario: A missed window
- **WHEN** a unit's window ends without its packet
- **THEN** the missed count shown at the next refresh is one higher

### Requirement: One refresh per refresh period
The panel SHALL be refreshed once per refresh period, which is the cycle interval or 180 s, whichever is longer. It SHALL never be refreshed sooner than 180 s after the previous refresh or after boot.
Reasoning: `_spec/hardware-architecture.md` §11 — "Mandatory Panel-Handling Rules"; `_spec/receiver-display.md` — "When the Panel Refreshes"

#### Scenario: Nothing heard all day
- **WHEN** no transmitter is heard for 24 hours
- **THEN** the panel is still refreshed once per refresh period

#### Scenario: The bench interval
- **WHEN** the cycle interval is 30 s
- **THEN** the panel is refreshed every 180 s

### Requirement: A refresh waits for a gap
A refresh SHALL start only when no listen is due to begin within the next 5 s, and never while a search is running. A refresh that cannot start SHALL wait for the next such gap.
Reasoning: `_spec/receiver-display.md` — "When the Panel Refreshes"

#### Scenario: A window is about to open
- **WHEN** a refresh falls due 2 s before a unit's window opens
- **THEN** the window runs first and the refresh starts after it ends

#### Scenario: A search is running
- **WHEN** a refresh falls due while a search is running
- **THEN** the refresh starts after the search ends

### Requirement: The panel sleeps after every refresh
The panel SHALL be put into deep sleep and parked with RST low and CS high at the end of every refresh, including a refresh that failed or timed out.
Reasoning: `_spec/hardware-architecture.md` §11 — "Mandatory Panel-Handling Rules"

#### Scenario: A refresh times out
- **WHEN** the panel's BUSY line never falls during a refresh
- **THEN** the refresh is abandoned and the panel is still put to sleep and parked

### Requirement: The background alternates
Each refresh the panel takes SHALL show the opposite polarity to the one before: black on white, then white on black, margins included. A refresh that is declined or fails SHALL NOT change the polarity the next refresh shows. The first refresh after boot SHALL be black on white.
Reasoning: `_spec/receiver-display.md` — "The Background Alternates"

#### Scenario: Two refreshes in a row
- **WHEN** a refresh shows black on white and the next refresh succeeds
- **THEN** the next refresh shows white on black, the whole panel flipped

#### Scenario: A refresh fails
- **WHEN** a refresh that was to show white on black times out
- **THEN** the next refresh shows white on black

#### Scenario: After boot
- **WHEN** the panel is refreshed for the first time after boot
- **THEN** it shows black on white

### Requirement: The diagnostics sit at the bottom
The link counters SHALL be the panel's last line, their ink ending as far above the bottom edge as the side margins are wide. The table SHALL sit directly above them, with no blank line kept for a unit that is not built. Between the large reading and the table the panel SHALL show only the background pattern.
Reasoning: `_spec/receiver-display.md` — "The Diagnostics Table"

#### Scenario: Two transmitters built
- **WHEN** units 0 and 1 are built and the Indoor unit is not
- **THEN** the table shows its header, two transmitter rows and the receiver row directly above the counters, and only the background pattern shows between the large reading and the table

#### Scenario: Another unit is built
- **WHEN** a third unit is marked built
- **THEN** the table gains its row and grows upward by one line, the counters stay where they were, and the table's box stays clear of the reading's boxes

### Requirement: The table is packed against the right margin
Each table column SHALL be as wide as the widest value it can show, with one space before it: 4 characters for the voltage and the dBm value, 8 for the packet number and the uptime, 5 for the age and the temperature. The table's lines SHALL share one left edge, placed so that a marked row at those widths ends at the right margin.
Reasoning: `_spec/receiver-display.md` — "The Diagnostics Table"

#### Scenario: The widest rows
- **WHEN** both transmitters show 7.20 V, −138 dBm, packet 99999999 and −45.0 °C, TX0 is shown large, heard 0 s ago, and TX1 was heard 999 days ago
- **THEN** the rows read `TX0 7.20 -138 99999999   0 s -45.0 <`, ending at the right margin, and `TX1 7.20 -138 99999999 999 d -45.0`

#### Scenario: A typical row
- **WHEN** a marked transmitter row shows 4.09 V, −62 dBm, packet 1117, age `1 s` and −1.4 °C
- **THEN** each value is right-aligned under its column's label and the row's label starts at the table's left edge

#### Scenario: A value wider than its column
- **WHEN** one row's packet number has ten digits
- **THEN** it takes the space before it, the values after it shift right by one character, and no other row moves

### Requirement: The counters line is right-aligned
The counters line SHALL end at the right margin. Its three counts SHALL be unpadded, with two spaces between one count and the next label. The line SHALL fit between the margins up to 9 999 999 packets accepted, 99 999 windows missed and 99 999 packets that failed the CRC.
Reasoning: `_spec/receiver-display.md` — "The Diagnostics Table"

#### Scenario: Today's counts
- **WHEN** 2880 packets were accepted, 3 windows missed and none failed the CRC
- **THEN** the line reads `heard 2880  missed 3  CRC bad 0` and ends at the right margin

#### Scenario: The counts at their caps
- **WHEN** 9 999 999 packets were accepted, 99 999 windows missed and 99 999 packets failed the CRC
- **THEN** the line reads `heard 9999999  missed 99999  CRC bad 99999` and spans exactly from the left margin to the right

### Requirement: A random pattern fills the background
Every refresh SHALL first cover the whole panel, edge to edge, with a Truchet tiling in 1 px lines: square cells of one size, each joining its edge midpoints in two pairs around two opposite corners, with one joining shape used in every cell. The cell size, the shape and the grid's offset SHALL be drawn at random for each refresh, and so SHALL each cell's choice of corners.
Reasoning: `_spec/receiver-display.md` — "The Background Pattern"

#### Scenario: Two refreshes in a row
- **WHEN** one refresh follows another
- **THEN** the two show different patterns

#### Scenario: The lines join up
- **WHEN** any refresh is drawn
- **THEN** every line that reaches a cell's edge continues into the neighbouring cell at the same pixel

#### Scenario: An inverted refresh
- **WHEN** a refresh shows white on black
- **THEN** the pattern is drawn white on black with the rest of the panel

### Requirement: The joining shape
Each refresh's joining shape SHALL be, with equal odds, a jagged line through 1 to 3 random points, a superellipse quarter with a random exponent from 0.6 to 3, or a cubic Bezier curve with two random handle lengths. The cell size SHALL be from 18 to 36 px. The shape SHALL start and end at the two edge midpoints around its corner and stay inside that corner's quarter of the cell, clear of the cell's centre.
Reasoning: `_spec/receiver-display.md` — "The Background Pattern"

#### Scenario: Any seed
- **WHEN** the shape is drawn from any seed
- **THEN** it starts at one edge midpoint, ends at the other, and every point between lies inside its quarter and clear of the cell's centre

#### Scenario: Every family occurs
- **WHEN** shapes are drawn from many seeds
- **THEN** jagged, superellipse and Bezier shapes all occur, and every cell size lies from 18 to 36 px

### Requirement: Text sits on blank boxes
Each reading value with its unit, the table and the counters line SHALL each sit on a rectangle cleared to the background that reaches 4 px past its text on every side, with no frame. A reading value's box SHALL start at its first character, so its field's blank leading cells show the pattern.
Reasoning: `_spec/receiver-display.md` — "The Background Pattern"

#### Scenario: Nothing behind the text
- **WHEN** any refresh is drawn
- **THEN** no pattern pixel lies inside any box

#### Scenario: A short reading
- **WHEN** the temperature is −1.4 °C
- **THEN** its box starts at the minus sign, and the pattern shows in the blank cell to its left
