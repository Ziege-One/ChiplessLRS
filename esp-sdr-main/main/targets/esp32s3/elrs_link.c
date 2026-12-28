/* See elrs_link.h. Follows FHSS.cpp and OTA.cpp of ExpressLRS 4.1.0. */
#include "elrs_link.h"

#include <string.h>

#define UPLINK_RESTART 14 /* part number with which the transmitter starts over */
#define UPLINK_PATIENCE 4
#define DOWNLINK_AGAIN 127 /* the same towards the transmitter */
#define DOWNLINK_TRIES 20
#define PART_BYTES 5
#define CHANNELS 80
#define OTA_VERSION 4
#define CRC_POLY 0x2e57
#define KIND_SYNC 2

void elrs_hop_sequence(const uint8_t uid[4], uint8_t sequence[ELRS_HOPS]) {
    uint32_t seed = ((uint32_t)uid[0] << 24 | (uint32_t)uid[1] << 16 | (uint32_t)uid[2] << 8 | uid[3]) ^ OTA_VERSION;
    for (uint8_t *block = sequence; block < sequence + ELRS_HOPS; block += CHANNELS) {
        for (unsigned i = 0; i < CHANNELS; i++) block[i] = (uint8_t)i;
        block[0] = ELRS_SYNC_CHANNEL;
        block[ELRS_SYNC_CHANNEL] = 0;
        for (unsigned i = 1; i < CHANNELS; i++) {
            seed = (214013u * seed + 2531011u) & 0x7fffffffu;
            unsigned j = (seed >> 16) % (CHANNELS - 1) + 1;
            uint8_t t = block[i];
            block[i] = block[j];
            block[j] = t;
        }
    }
}

/* The CRC covers the packet type without the CRC bits above it. */
static unsigned crc14(const uint8_t data[8], const uint8_t uid[4], uint8_t nonce) {
    const unsigned kind = data[0] & 3;
    unsigned crc = ((unsigned)(uid[2] ^ OTA_VERSION) << 8 | uid[3]) ^ (kind == KIND_SYNC ? 0u : nonce);
    for (unsigned i = 0; i < 7; i++) {
        crc ^= (i ? data[i] : kind) << 6;
        for (unsigned b = 0; b < 8; b++) crc = crc & 0x2000 ? crc << 1 ^ CRC_POLY : crc << 1;
        crc &= 0x3fff;
    }
    return crc;
}
static unsigned sent_crc(const uint8_t data[8]) {
    return (unsigned)(data[0] >> 2) << 8 | data[7];
}

bool elrs_check(const uint8_t data[8], const uint8_t uid[4], uint8_t nonce) {
    return crc14(data, uid, nonce) == sent_crc(data);
}

int elrs_find_nonce(const uint8_t data[8], const uint8_t uid[4]) {
    if ((data[0] & 3) == KIND_SYNC) return -1;
    /* The CRC is linear, so the difference that the nonce makes can be shifted back out. */
    unsigned difference = crc14(data, uid, 0) ^ sent_crc(data);
    for (unsigned i = 0; i < 7 * 8; i++)
        difference = difference & 1 ? (difference ^ CRC_POLY) >> 1 | 0x2000 : difference >> 1;
    return difference < 256 ? (int)difference : -1;
}

/* Sync packet: hop index, nonce, packet rate, settings, UID bytes 4 and 5. */
bool elrs_sync_matches(const uint8_t data[8], const uint8_t uid[4]) {
    return data[5] == uid[2] && !((data[6] ^ uid[3]) & 0xc0);
}
void elrs_sync_settings(const uint8_t data[8], unsigned *denominator, bool *hybrid) {
    const unsigned ratio = data[4] >> 1 & 7; /* 0 off, 1 is 1:128, 7 is 1:2 */
    *denominator = ratio ? 1u << (8 - ratio) : 1;
    *hybrid = data[4] & 1;
}

unsigned elrs_uplink(elrs_uplink_t *u, const uint8_t data[8]) {
    const unsigned part = data[1] & 127;
    if (part == UPLINK_RESTART) {
        u->parts = 0;
        if (u->restarting && !u->told) return 0;
        u->restarting = true;
        u->told = 0;
        u->confirm = !u->confirm;
        return 0;
    }
    u->restarting = false;
    unsigned at = u->parts, length = 0;
    if (!part && at) { /* the last one */
        length = (at + 1) * PART_BYTES;
        u->parts = 0;
    } else if (part && part == at + 1)
        u->parts++;
    else if (part == 1 && at > 1) { /* a new message in place of an unfinished one */
        at = 0;
        u->parts = 1;
    } else if (part == 1 && at == 1 && u->told >= UPLINK_PATIENCE)
        at = 0; /* it waits for the other value, as it can when only this receiver was restarted */
    else
        return 0;
    memcpy(u->message + at * PART_BYTES, data + 2, PART_BYTES);
    u->told = 0;
    u->confirm = !u->confirm;
    return length;
}

bool elrs_downlink_put(elrs_downlink_t *d, const uint8_t *message, unsigned length) {
    if (d->state != DOWNLINK_IDLE || length <= PART_BYTES || length > sizeof(d->message)) return false;
    memcpy(d->message, message, length);
    d->length = (uint8_t)length;
    d->offset = d->tries = 0;
    d->part = 1;
    d->state = DOWNLINK_WAITING;
    return true;
}

void elrs_downlink_heard(elrs_downlink_t *d, const uint8_t data[8]) {
    const bool bit = data[6] >> 6 & 1;
    if (d->state == DOWNLINK_SENDING) {
        if (bit != d->expected) return;
        d->offset += PART_BYTES;
        d->part++;
        d->tries = 0;
        d->state = d->offset < d->length ? DOWNLINK_WAITING : DOWNLINK_IDLE;
    } else if (d->state == DOWNLINK_RESTART && bit == d->expected)
        d->state = DOWNLINK_IDLE;
    if (d->state != DOWNLINK_RESTART) d->expected = !bit;
}

void elrs_downlink_part(elrs_downlink_t *d, uint8_t data[8], const uint8_t uid[4], uint8_t nonce, bool confirm) {
    if (d->state == DOWNLINK_WAITING) d->state = DOWNLINK_SENDING;
    if (d->state == DOWNLINK_SENDING && d->tries++ >= DOWNLINK_TRIES) d->state = DOWNLINK_RESTART;
    memset(data, 0, 8);
    data[0] = 1; /* data */
    if (d->state == DOWNLINK_RESTART)
        data[1] = DOWNLINK_AGAIN;
    else {
        const unsigned left = d->length - d->offset;
        data[1] = left > PART_BYTES ? d->part : 0;
        memcpy(data + 2, d->message + d->offset, left > PART_BYTES ? PART_BYTES : left);
    }
    if (confirm) data[1] |= 128;
    const unsigned crc = crc14(data, uid, nonce);
    data[0] |= (uint8_t)(crc >> 8 << 2);
    data[7] = (uint8_t)crc;
}

void elrs_link_stats(uint8_t data[8], const uint8_t uid[4], uint8_t nonce, unsigned quality, unsigned weakness_dbm,
                     int snr_db, bool confirm) {
    data[0] = 0; /* link statistics */
    data[1] = confirm ? 128 : 0; /* no telemetry data with them */
    data[2] = data[3] = (uint8_t)(weakness_dbm & 127);
    data[3] |= 128; /* the model matches */
    data[4] = (uint8_t)(quality & 127);
    data[5] = (uint8_t)(int8_t)(snr_db * 4);
    data[6] = 0;
    const unsigned crc = crc14(data, uid, nonce);
    data[0] |= (uint8_t)(crc >> 8 << 2);
    data[7] = (uint8_t)crc;
}

/* The rounding of crsf_protocol.h, by way of the CRSF scale: 172 to 1811 is 988 to 2012 us. */
static unsigned scale(unsigned x, unsigned in_min, unsigned in_max, unsigned out_min, unsigned out_max) {
    return ((x - in_min) * (out_max - out_min) * 2 / (in_max - in_min) + out_min * 2 + 1) / 2;
}
static uint16_t crsf_us(unsigned crsf) {
    return (uint16_t)scale(crsf, 172, 1811, 988, 2012);
}
static unsigned steps_crsf(unsigned value, unsigned top) {
    return value * (1792 - 191) / top + 191;
}

void elrs_channels_crsf(const uint8_t data[8], uint8_t nonce, bool hybrid, uint16_t crsf[ELRS_CHANNELS]) {
    const uint64_t bits = data[1] | data[2] << 8 | (uint64_t)data[3] << 16 | (uint64_t)data[4] << 24 |
                          (uint64_t)data[5] << 32;
    for (unsigned i = 0; i < 4; i++) crsf[i] = (uint16_t)(scale((unsigned)(bits >> 10 * i) & 1023, 0, 1023, 172, 1811));
    crsf[4] = (uint16_t)(data[6] >> 7 ? 1792 : 191);
    if (hybrid) {
        const unsigned index = data[6] >> 3 & 7, value = data[6] & 7;
        if (index >= 6)
            crsf[11] = (uint16_t)(steps_crsf(data[6] & 15, 15));
        else
            crsf[5 + index] = (uint16_t)(!value ? 191 : value == 5 ? 1792 : value > 5 ? 992 : value * 240 + 391);
    } else {
        const unsigned index = ((nonce & 7) + (nonce >> 3 & 1)) % 8;
        /* Six bits, the seventh acknowledges telemetry. Index 7 is the transmitter's power. */
        if (index < 7) crsf[5 + index] = (uint16_t)(steps_crsf(data[6] & 63, 63));
    }
}

void elrs_channels(const uint8_t data[8], uint8_t nonce, bool hybrid, uint16_t us[ELRS_CHANNELS]) {
    uint16_t crsf[ELRS_CHANNELS] = {0};
    elrs_channels_crsf(data, nonce, hybrid, crsf);
    for (unsigned i = 0; i < ELRS_CHANNELS; i++)
        if (crsf[i]) us[i] = crsf_us(crsf[i]);
}
