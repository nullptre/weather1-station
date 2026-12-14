## ADDED Requirements

### Requirement: The diagnostics sit at the bottom
The link counters SHALL be the panel's last line, their ink ending as far above the bottom edge as the side margins are wide. The table SHALL sit directly above them, with no blank line kept for a unit that is not built. The space between the rule under the large reading and the table's header SHALL be left empty.
Reasoning: `_spec/receiver-display.md` — "The Diagnostics Table"

#### Scenario: Two transmitters built
- **WHEN** units 0 and 1 are built and the Indoor unit is not
- **THEN** the table shows its header, two transmitter rows and the receiver row directly above the counters, and nothing is drawn between the rule and the header

#### Scenario: Another unit is built
- **WHEN** a third unit is marked built
- **THEN** the table gains its row and grows upward by one line, the counters stay where they were, and the table stays clear of the rule

### Requirement: The table is packed against the right margin
Each table column SHALL be as wide as the widest value it can show, with one space before it: 4 characters for the voltage and the dBm value, 8 for the packet number and the uptime, 5 for the age and the temperature. The table's lines SHALL share one left edge, placed so that a marked row at those widths ends at the right margin.
Reasoning: `_spec/receiver-display.md` — "The Diagnostics Table"

#### Scenario: The widest row
- **WHEN** a marked transmitter row shows 7.20 V, −138 dBm, packet 99999999, age `999 d` and −45.0 °C
- **THEN** the row reads `TX0 7.20 -138 99999999 999 d -45.0 <` and ends at the right margin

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
