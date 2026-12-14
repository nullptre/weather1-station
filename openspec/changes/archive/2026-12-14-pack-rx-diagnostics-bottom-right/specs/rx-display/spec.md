## ADDED Requirements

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
