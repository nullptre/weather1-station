# rx-display Specification

## Purpose

What the receiver's e-paper panel shows and when it refreshes: the one transmitter whose
reading is drawn large and how it is chosen, its temperature drawn above its humidity at
twice the humidity's size; every temperature shown with its sign; the diagnostics table, a
column per unit beside the humidity, boxed for a transmitter the receiver is not tracking,
and the link counters at the bottom of the panel; the refresh rules that keep the panel
alive and out of the radio's way; and the background: a random pattern drawn afresh at
every refresh, with each piece of text on a blank box, in a polarity that alternates from
one refresh to the next. Its reasoning is in `_spec/receiver-display.md` and
`_spec/hardware-architecture.md` §11, §12 and §20.

## Requirements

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

### Requirement: The column of a unit not tracked is boxed
At every refresh, the table column of each built transmitter the receiver is not tracking SHALL be drawn in the opposite polarity to the rest of the table: its header and its five values, in a box that reaches 2 px past the column's 6 characters on either side. Not tracking means that a search for the unit is running or due, or that it waits out its backoff after a failed search. Every other column SHALL be drawn as before.
Reasoning: `_spec/receiver-display.md` — "Showing a Search"

#### Scenario: A lost unit
- **WHEN** at a refresh TX0 is waiting out its backoff after a failed search, and the panel shows black on white
- **THEN** TX0's column is drawn white on black in its box
- **AND** it still shows TX0's last values and its age

#### Scenario: Two windows missed
- **WHEN** at a refresh TX0 has missed two windows in a row and no search for it has started
- **THEN** TX0's column is not boxed

#### Scenario: Never heard since boot
- **WHEN** the boot search ended without hearing TX1
- **THEN** at the next refresh TX1's column is boxed and shows `--` throughout

#### Scenario: The polarity flips
- **WHEN** a refresh shows white on black and TX0 is not tracked
- **THEN** TX0's column is drawn black on white in its box

#### Scenario: Found again
- **WHEN** a search finds TX0 before the next refresh
- **THEN** at that refresh TX0's column is not boxed

#### Scenario: Both transmitters lost
- **WHEN** at a refresh neither TX0 nor TX1 is tracked
- **THEN** both columns are boxed, and neither box covers a label, the receiver's column or a character of the other transmitter's column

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
The panel SHALL be refreshed once per refresh period, which is 300 s whatever the cycle interval. It SHALL never be refreshed sooner than 180 s after the previous refresh or after boot.
Reasoning: `_spec/hardware-architecture.md` §11 — "Mandatory Panel-Handling Rules"; `_spec/receiver-display.md` — "When the Panel Refreshes"

#### Scenario: Nothing heard all day
- **WHEN** no transmitter is heard for 24 hours
- **THEN** the panel is still refreshed once per refresh period

#### Scenario: The bench interval
- **WHEN** the cycle interval is 30 s
- **THEN** the panel is refreshed every 300 s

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
