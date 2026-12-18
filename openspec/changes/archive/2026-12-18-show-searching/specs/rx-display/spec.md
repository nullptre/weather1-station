# Spec Delta

## ADDED Requirements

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
