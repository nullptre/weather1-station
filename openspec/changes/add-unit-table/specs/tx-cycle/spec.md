# Spec Delta

## ADDED Requirements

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

## REMOVED Requirements

### Requirement: One unit configuration
**Reason**: Unit identity is settled. Transmitters no longer all send unit ID 0 on the shared interval; each takes its configuration from its own row of the unit table.
**Migration**: Replaced by "Unit configuration from the unit table", with "A unit index with no row fails the build" and "The boot log names the unit" beside it. Reflash each transmitter once, with its own unit index.
