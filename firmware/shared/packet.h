#ifndef PACKET_H
#define PACKET_H

#include <stddef.h>
#include <stdint.h>

// The packet every transmitter sends and the receiver decodes, layout version
// 1. The layout is the `radio-packet` capability in OpenSpec; why it has this
// shape is _spec/hardware-architecture.md §20, "Why the Packet Has This Shape".
//
//   byte 0      version
//   byte 1      unit ID
//   bytes 2-5   sequence number, little-endian
//   byte 6      flags: bits 0-2 the reset reason, the rest 0
//   byte 7      presence mask
//   then one value per set mask bit, in ascending bit order, little-endian
//
// The CC1101 adds the length byte and the CRC-16 on the air; neither is part
// of what this module encodes.
//
// Pure: fixed-width types only and no Arduino, so the board and the host tests
// run the same code.

static const uint8_t PACKET_VERSION    = 1;
static const size_t  PACKET_HEADER_LEN = 8;

// Presence mask bits. A set bit means the packet carries a valid value for
// that quantity; each value is 2 bytes.
static const uint8_t PACKET_HAS_TEMPERATURE  = 1u << 0;  // int16, 0.01 °C
static const uint8_t PACKET_HAS_HUMIDITY     = 1u << 1;  // int16, 0.01 %RH
static const uint8_t PACKET_HAS_PACK_VOLTAGE = 1u << 2;  // uint16, mV
static const uint8_t PACKET_KNOWN_MASK       = 0x07;

// The longest packet this version encodes: the header and every value.
static const size_t PACKET_MAX_LEN = PACKET_HEADER_LEN + 3 * 2;

// Reset reasons, as bits 0-2 of the flags byte carry them.
static const uint8_t PACKET_RESET_POWER_ON = 0;  // power-on or brownout
static const uint8_t PACKET_RESET_PIN      = 1;
static const uint8_t PACKET_RESET_WATCHDOG = 2;
static const uint8_t PACKET_RESET_SOFTWARE = 3;  // includes every firmware upload
static const uint8_t PACKET_RESET_LOCKUP   = 4;  // CPU lockup
static const uint8_t PACKET_RESET_OTHER    = 7;

struct Packet {
    uint8_t  unit_id;
    uint32_t sequence;
    uint8_t  reset_reason;  // PACKET_RESET_*
    uint8_t  mask;          // PACKET_HAS_* bits; says which of the values below are valid
    int16_t  temperature;   // 0.01 °C
    int16_t  humidity;      // 0.01 %RH, never clamped
    uint16_t pack_mv;       // millivolts
};

// Write *packet into buf as a version-1 packet. Only the mask bits this
// version knows are written, each with its value. Returns the number of bytes
// written, or 0 if cap is too small for them.
size_t packetEncode(const Packet *packet, uint8_t *buf, size_t cap);

// Read a packet from buf. Returns false if its version is not
// PACKET_VERSION, or if len is too short for the header and the values its
// known mask bits declare. Mask bits this version does not know, and any bytes
// after the known values, are ignored: *packet's mask holds only the known
// bits.
bool packetDecode(const uint8_t *buf, size_t len, Packet *packet);

#endif  // PACKET_H
