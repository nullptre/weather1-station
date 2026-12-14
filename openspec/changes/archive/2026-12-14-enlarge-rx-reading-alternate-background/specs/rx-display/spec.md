## ADDED Requirements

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
