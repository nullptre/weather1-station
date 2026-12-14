# Spec Delta

## MODIFIED Requirements

### Requirement: One refresh per refresh period
The panel SHALL be refreshed once per refresh period, which is 300 s whatever the cycle interval. It SHALL never be refreshed sooner than 180 s after the previous refresh or after boot.
Reasoning: `_spec/hardware-architecture.md` §11 — "Mandatory Panel-Handling Rules"; `_spec/receiver-display.md` — "When the Panel Refreshes"

#### Scenario: Nothing heard all day
- **WHEN** no transmitter is heard for 24 hours
- **THEN** the panel is still refreshed once per refresh period

#### Scenario: The bench interval
- **WHEN** the cycle interval is 30 s
- **THEN** the panel is refreshed every 300 s
