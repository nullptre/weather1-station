#include "packet.h"

// Bits 0-2 of the flags byte; the rest stay 0.
static const uint8_t FLAGS_RESET_REASON = 0x07;

// Every field goes through these one byte at a time, so the layout on the air
// is little-endian whatever the byte order and alignment of the machine doing
// the encoding — the board and the host tests write the same bytes.
static void putU16(uint8_t *p, uint16_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static uint16_t getU16(const uint8_t *p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}

static void putU32(uint8_t *p, uint32_t value) {
    putU16(p, (uint16_t)value);
    putU16(p + 2, (uint16_t)(value >> 16));
}

static uint32_t getU32(const uint8_t *p) {
    return (uint32_t)getU16(p) | ((uint32_t)getU16(p + 2) << 16);
}

// The header and one 2-byte value per known bit set in mask.
static size_t packetLength(uint8_t mask) {
    size_t len = PACKET_HEADER_LEN;
    if (mask & PACKET_HAS_TEMPERATURE)  len += 2;
    if (mask & PACKET_HAS_HUMIDITY)     len += 2;
    if (mask & PACKET_HAS_PACK_VOLTAGE) len += 2;
    return len;
}

size_t packetEncode(const Packet *packet, uint8_t *buf, size_t cap) {
    const uint8_t mask = (uint8_t)(packet->mask & PACKET_KNOWN_MASK);
    const size_t  len  = packetLength(mask);
    if (cap < len) {
        return 0;
    }

    buf[0] = PACKET_VERSION;
    buf[1] = packet->unit_id;
    putU32(&buf[2], packet->sequence);
    buf[6] = (uint8_t)(packet->reset_reason & FLAGS_RESET_REASON);
    buf[7] = mask;

    // Ascending bit order. The signed values go out as their two's-complement
    // bit patterns.
    uint8_t *value = &buf[PACKET_HEADER_LEN];
    if (mask & PACKET_HAS_TEMPERATURE) {
        putU16(value, (uint16_t)packet->temperature);
        value += 2;
    }
    if (mask & PACKET_HAS_HUMIDITY) {
        putU16(value, (uint16_t)packet->humidity);
        value += 2;
    }
    if (mask & PACKET_HAS_PACK_VOLTAGE) {
        putU16(value, packet->pack_mv);
    }
    return len;
}

bool packetDecode(const uint8_t *buf, size_t len, Packet *packet) {
    if (len < PACKET_HEADER_LEN || buf[0] != PACKET_VERSION) {
        return false;
    }

    // Higher bits belong to quantities a later firmware added. Their values
    // come after the known ones, so dropping the bits here is all it takes to
    // skip them along with any other trailing bytes.
    const uint8_t mask = (uint8_t)(buf[7] & PACKET_KNOWN_MASK);
    if (len < packetLength(mask)) {
        return false;
    }

    // Built aside and copied out only once the packet is accepted, with the
    // values the mask leaves out at 0.
    Packet decoded = {};
    decoded.unit_id      = buf[1];
    decoded.sequence     = getU32(&buf[2]);
    decoded.reset_reason = (uint8_t)(buf[6] & FLAGS_RESET_REASON);
    decoded.mask         = mask;

    const uint8_t *value = &buf[PACKET_HEADER_LEN];
    if (mask & PACKET_HAS_TEMPERATURE) {
        decoded.temperature = (int16_t)getU16(value);
        value += 2;
    }
    if (mask & PACKET_HAS_HUMIDITY) {
        decoded.humidity = (int16_t)getU16(value);
        value += 2;
    }
    if (mask & PACKET_HAS_PACK_VOLTAGE) {
        decoded.pack_mv = getU16(value);
    }

    *packet = decoded;
    return true;
}
