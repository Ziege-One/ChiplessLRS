/* See crsf.h. Follows SerialCRSF.cpp and crsf_protocol.h of ExpressLRS 4.1.0. */
#include "crsf.h"

#include <string.h>

#define RATE_250HZ  27   /* expresslrs_RFrates_e */
#define RECEIVER    0xec /* address */
#define SENSITIVITY (-108) /* dBm, of ExpressLRS at 250 Hz */

static uint8_t checksum(const uint8_t *data, unsigned n) {
    uint8_t crc = 0;
    while (n--) {
        crc ^= *data++;
        for (unsigned b = 0; b < 8; b++) crc = (uint8_t)(crc & 0x80 ? crc << 1 ^ 0xd5 : crc << 1);
    }
    return crc;
}
/* Address, length, type, the payload that is already there, checksum of the type and payload. */
static void finish(uint8_t *frame, unsigned size, uint8_t type) {
    frame[0] = 0xc8;
    frame[1] = (uint8_t)(size - 2);
    frame[2] = type;
    frame[size - 1] = checksum(frame + 2, size - 3);
}

static const struct { const char *name, *options; uint8_t top, normal; } settings[MENU_SETTINGS] = {
    [MENU_TELEMETRY] = {"Telemetry", "Often;Normal;Rare", 2, 1},
    [MENU_POWER] = {"TLM Power", "Normal;-5 dB;-10 dB", 2, 0},
    [MENU_LED] = {"LED", "Off;On", 1, 1},
    [MENU_LINK_CHANNELS] = {"CH15/16", "Fixed;LQ+RSSI", 1, 1},
    [MENU_PWM] = {"PWM", "Off;On", 1, 0},
};
#define ENTRIES (MENU_SETTINGS + 2) /* numbered from 1, the last two are signal and version */

void crsf_menu_check(crsf_menu_t *m) {
    for (unsigned i = 0; i < MENU_SETTINGS; i++)
        if (m->setting[i] > settings[i].top) m->setting[i] = settings[i].normal;
}

static uint8_t *text(uint8_t *to, const char *from) {
    while ((*to++ = (uint8_t)*from++)) {}
    return to;
}

unsigned crsf_answer(crsf_menu_t *m, uint8_t frame[64], const uint8_t *message, unsigned length, bool *changed) {
    enum { PING = 0x28, DEVICE = 0x29, ENTRY = 0x2b, READ = 0x2c, WRITE = 0x2d };
    enum { SELECTION = 9, FOLDER = 11, INFO = 12 };
    /* Serial number, hardware version, software version, number of entries, their version. */
    static const uint8_t device[14] = {'E', 'L', 'R', 'S', 0, 0, 0, 0, 0, 4, 1, 0, ENTRIES, 0};
    *changed = false;
    const unsigned inner = message[1]; /* type, to, from, payload, checksum */
    if (inner < 4 || inner + 2 > length || checksum(message + 2, inner - 1) != message[inner + 1]) return 0;
    if (message[3] && message[3] != RECEIVER) return 0;
    const uint8_t type = message[2], entry = message[5];
    uint8_t *p = frame + 5;
    frame[3] = message[4];
    frame[4] = RECEIVER;
    if (type == PING) {
        p = text(p, "ChiplessLRS C3");
        memcpy(p, device, sizeof(device));
        p += sizeof(device);
    } else if (type == WRITE && inner >= 6) {
        if (!entry || entry > MENU_SETTINGS || message[6] > settings[entry - 1].top) return 0;
        *changed = m->setting[entry - 1] != message[6];
        m->setting[entry - 1] = message[6];
        return 0; /* the menu reads it again */
    } else if (type == READ && inner >= 6 && entry <= ENTRIES && !message[6]) {
        *p++ = entry;
        *p++ = 0; /* no parts to follow */
        *p++ = 0; /* in the main folder */
        if (!entry) {
            *p++ = FOLDER;
            p = text(p, "HooJ"); /* as in ExpressLRS, not shown */
            for (uint8_t i = 1; i <= ENTRIES; i++) *p++ = i;
            *p++ = 0xff;
        } else if (entry <= MENU_SETTINGS) {
            *p++ = SELECTION;
            p = text(p, settings[entry - 1].name);
            p = text(p, settings[entry - 1].options);
            *p++ = m->setting[entry - 1];
            *p++ = 0;
            *p++ = settings[entry - 1].top;
            *p++ = settings[entry - 1].normal;
            *p++ = 0; /* no unit */
        } else {
            *p++ = INFO;
            p = text(p, entry == ENTRIES ? "Version" : "Signal");
            p = text(p, entry == ENTRIES ? m->version : m->signal);
        }
    } else
        return 0;
    const unsigned size = (unsigned)(p - frame) + 1;
    finish(frame, size, type == PING ? DEVICE : ENTRY);
    return size;
}

/* As CRSFRouter.cpp and RXEndpoint.cpp decide. From type 0x28 on, frames have a destination. */
unsigned crsf_forward(uint8_t *message, unsigned length) {
    enum { HEARTBEAT = 0x0b, ADDRESSED = 0x28, COMMAND = 0x32 };
    const unsigned size = message[1] + 2u;
    const uint8_t type = message[2];
    if (size < (type >= ADDRESSED ? 6 : 4) || size > length || size > 64) return 0;
    if (checksum(message + 2, size - 3) != message[size - 1]) return 0;
    if (type == HEARTBEAT || (type >= ADDRESSED && message[3] == RECEIVER)) return 0;
    if (type == COMMAND && message[0] == RECEIVER) return 0; /* bind or bootloader, never over the air */
    message[0] = 0xc8;
    return size;
}

void crsf_channels_frame(uint8_t frame[CRSF_CHANNELS_FRAME], const uint16_t channel[CRSF_CHANNELS]) {
    memset(frame, 0, CRSF_CHANNELS_FRAME);
    for (unsigned bit = 0; bit < 11 * CRSF_CHANNELS; bit++)
        frame[3 + bit / 8] |= (uint8_t)((channel[bit / 11] >> bit % 11 & 1) << bit % 8);
    finish(frame, CRSF_CHANNELS_FRAME, 0x16);
}

void crsf_link_frame(uint8_t frame[CRSF_LINK_FRAME], int dbm, unsigned quality, int snr_db) {
    memset(frame, 0, CRSF_LINK_FRAME); /* one antenna, transmitter power and downlink unknown */
    frame[3] = (uint8_t)-dbm;
    frame[5] = (uint8_t)quality;
    frame[6] = (uint8_t)(int8_t)snr_db;
    frame[8] = RATE_250HZ;
    finish(frame, CRSF_LINK_FRAME, 0x14);
}

void crsf_link_channels(uint16_t channel[CRSF_CHANNELS], int dbm, unsigned quality) {
    dbm = dbm < SENSITIVITY ? SENSITIVITY : dbm > -50 ? -50 : dbm;
    const unsigned part[2] = {quality * 1023 / 100, (unsigned)(dbm - SENSITIVITY) * 1023 / (unsigned)(-50 - SENSITIVITY)};
    for (unsigned i = 0; i < 2; i++) channel[14 + i] = (uint16_t)((part[i] * (1811 - 172) * 2 / 1023 + 2 * 172 + 1) / 2);
}
