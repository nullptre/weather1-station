# Spec Delta

## MODIFIED Requirements

### Requirement: A failed search backs off
A unit that a search did not find SHALL be searched again 1 h after that search ended, then 4 h after the next failed search, then every 6 h until it is heard. Hearing it in any listen SHALL return it to tracking and clear its backoff.
Reasoning: `_spec/arrival-tracking.md` — "Acquisition"; `_spec/arrival-tracking.md` — "Missing, Searching, Backing Off"

#### Scenario: A transmitter stays dead
- **WHEN** a unit is not found by its search and stays silent
- **THEN** it is searched again 1 h later, 4 h after that, and every 6 h after that

#### Scenario: A lost unit is heard in another listen
- **WHEN** a unit waiting out its backoff is heard during another unit's window or search
- **THEN** it is tracked from that arrival and its backoff is cleared

## ADDED Requirements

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
