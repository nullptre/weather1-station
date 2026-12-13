# radio-packet Specification

## Purpose

The packet every transmitter sends and the receiver decodes: its layout, its
units, its versioning, and how it grows when a unit gains a sensor. Its
reasoning is in `_spec/hardware-architecture.md` §20, "Why the Packet Has This
Shape".

## Requirements

### Requirement: Header layout
Every packet SHALL begin with an 8-byte header: byte 0 the version (1 for this layout), byte 1 the unit ID, bytes 2–5 the sequence number, byte 6 the flags and byte 7 the presence mask. Multi-byte fields SHALL be little-endian.
Reasoning: `_spec/hardware-architecture.md` §20 — "Why the Packet Has This Shape"

#### Scenario: A packet with no values
- **WHEN** a transmitter with no sensor and no divider encodes packet number 258 after a power-on reset
- **THEN** the packet is the 8 bytes `01 00 02 01 00 00 00 00`

### Requirement: Values in physical units
Measured values SHALL be fixed-point integers in physical units: temperature as a signed 16-bit count of 0.01 °C, relative humidity as a signed 16-bit count of 0.01 %RH that is never clamped, and pack voltage as an unsigned 16-bit count of millivolts.
Reasoning: `_spec/hardware-architecture.md` §20 — "Why the Packet Has This Shape"

#### Scenario: A temperature below zero
- **WHEN** the temperature is −12.34 °C
- **THEN** the temperature field carries −1234

#### Scenario: Humidity above 100 %RH
- **WHEN** the sensor's conversion yields 101.50 %RH
- **THEN** the humidity field carries 10150, not 10000

#### Scenario: A pack voltage
- **WHEN** the pack voltage is 4321 mV
- **THEN** the pack voltage field carries 4321

### Requirement: Presence mask and value order
Bit 0 of the presence mask SHALL mark temperature, bit 1 humidity and bit 2 pack voltage. A set bit SHALL mean the packet carries a valid value for that quantity, and the values SHALL follow the header in ascending bit order.
Reasoning: `_spec/hardware-architecture.md` §20 — "Why the Packet Has This Shape"

#### Scenario: Only the pack voltage
- **WHEN** a packet carries only the pack voltage
- **THEN** its mask is `0x04` and exactly 2 value bytes follow the header

#### Scenario: All three values
- **WHEN** a packet carries temperature, humidity and pack voltage
- **THEN** its mask is `0x07` and the values follow in that order, 6 bytes in all

### Requirement: Growth by new mask bits
A new quantity SHALL take the next unused mask bit without changing the version. The version SHALL change only when an existing field changes meaning.
Reasoning: `_spec/hardware-architecture.md` §20 — "Why the Packet Has This Shape"

#### Scenario: A decoder meets a newer quantity
- **WHEN** a decoder that knows bits 0–2 receives a version-1 packet with bit 3 also set
- **THEN** it decodes the values for bits 0–2 and ignores bit 3 and every byte after those values

### Requirement: Malformed packets are rejected
A decoder SHALL reject a packet whose version it does not know, and a packet too short for the header and the values its mask declares.
Reasoning: `_spec/hardware-architecture.md` §20 — "Why the Packet Has This Shape"

#### Scenario: An unknown version
- **WHEN** a decoder for version 1 receives a packet whose version byte is 2
- **THEN** it rejects the packet

#### Scenario: A truncated packet
- **WHEN** a packet's mask declares three values but only 4 value bytes follow the header
- **THEN** the decoder rejects the packet

### Requirement: Sequence number
The sequence number SHALL be 0 in the first packet after a boot and SHALL increase by one every cycle, including cycles whose transmission failed, so that it decreases only when the transmitter reboots and a gap counts every lost packet.
Reasoning: `_spec/hardware-architecture.md` §20 — "Why the Packet Has This Shape"

#### Scenario: The first packet after boot
- **WHEN** a transmitter sends its first packet after booting
- **THEN** that packet's sequence number is 0

#### Scenario: A transmission fails
- **WHEN** the packet numbered 7 fails to go out
- **THEN** the next packet is numbered 8, and the receiver sees a gap of one

#### Scenario: A reboot
- **WHEN** a transmitter that last sent packet 4000 reboots
- **THEN** its next packet is numbered 0

### Requirement: Reset reason in the flags
Bits 0–2 of the flags byte SHALL carry the reason for the transmitter's last reset: 0 power-on or brownout, 1 reset pin, 2 watchdog, 3 software request (including every firmware upload), 4 CPU lockup, 7 any other. The other flag bits SHALL be 0.
Reasoning: `_spec/hardware-architecture.md` §20 — "Why the Packet Has This Shape"

#### Scenario: After a watchdog reset
- **WHEN** the watchdog has reset the transmitter
- **THEN** every packet until the next reset carries reset reason 2

#### Scenario: After a power-on
- **WHEN** the transmitter was powered on or browned out
- **THEN** every packet until the next reset carries reset reason 0

### Requirement: Framing and integrity
Packets SHALL be sent in the CC1101's variable-length mode with its hardware CRC-16 enabled, on TI's default sync word, and SHALL carry no checksum of their own. A receiver SHALL discard a packet that fails the CRC.
Reasoning: `_spec/hardware-architecture.md` §20 — "Why the Packet Has This Shape"

#### Scenario: A corrupted packet
- **WHEN** a packet is corrupted on the air
- **THEN** the radio's CRC check fails and the packet is discarded before it is decoded

### Requirement: Encoding round-trips
Decoding an encoded packet SHALL reproduce every field it carries: version, unit ID, sequence number, flags, mask and each value present.

#### Scenario: Every mask combination
- **WHEN** a packet is encoded for each of the eight combinations of bits 0–2, with extreme values in each field
- **THEN** decoding it yields exactly the fields that were encoded
