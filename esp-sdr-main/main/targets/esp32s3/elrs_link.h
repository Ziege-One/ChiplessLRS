/* ExpressLRS 4.x flight link rules on 2.4 GHz: packet CRC and hop sequence. Portable C. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define ELRS_HOPS         240
#define ELRS_SYNC_CHANNEL 40
#define ELRS_CHANNELS     12

/* uid is bytes 2 to 5 of the binding UID. Channel n is at 2400.4 + n MHz. */
void elrs_hop_sequence(const uint8_t uid[4], uint8_t sequence[ELRS_HOPS]);
/* Is the CRC right? Every packet but a sync packet is keyed with the packet counter (nonce). */
bool elrs_check(const uint8_t data[8], const uint8_t uid[4], uint8_t nonce);
/* The nonce that a packet other than a sync packet is keyed with, -1 if none fits. One in 64
 * foreign packets fits some nonce, so the next packets must confirm it. */
int elrs_find_nonce(const uint8_t data[8], const uint8_t uid[4]);
/* Is this sync packet, with the right CRC, from the transmitter with this UID? The last six bits
 * are not compared, because model match changes them. */
bool elrs_sync_matches(const uint8_t data[8], const uint8_t uid[4]);
/* Telemetry ratio 1:denominator, 1 if off, and switch mode from a sync packet. */
void elrs_sync_settings(const uint8_t data[8], unsigned *denominator, bool *hybrid);
/* Pulse lengths in us from an RC packet, as an ExpressLRS receiver computes them. A packet holds
 * channels 1 to 5 and at most one other, which depends on the nonce in Wide switch mode. The
 * rest of us[] keeps its values. Channel 5 is the arm state that the transmitter reports. */
void elrs_channels(const uint8_t data[8], uint8_t nonce, bool hybrid, uint16_t us[ELRS_CHANNELS]);
/* The same in CRSF units, 172 to 1811. They are never 0. */
void elrs_channels_crsf(const uint8_t data[8], uint8_t nonce, bool hybrid, uint16_t crsf[ELRS_CHANNELS]);
/* The transmitter repeats each part of a message, and sends only half as many stick packets
 * meanwhile, until the receiver confirms it by changing one bit in its telemetry. This keeps that
 * bit, as StubbornReceiver of ExpressLRS does, except that a repeated part does not change it
 * again: this receiver answers less often, so repeats are common. */
typedef struct {
    uint8_t message[70];
    uint8_t parts; /* received of the current message */
    bool confirm;
    bool restarting;
    uint8_t told; /* how often the bit was sent since it last changed */
} elrs_uplink_t;
/* Takes a data packet with the right CRC. When it completes a message this returns its length,
 * rounded up to whole parts, or else 0. */
unsigned elrs_uplink(elrs_uplink_t *u, const uint8_t data[8]);
/* A message to the transmitter, in parts that it confirms in the same way with a bit in every
 * stick packet. Follows StubbornSender of ExpressLRS. Zero is a valid initial state. */
typedef struct {
    uint8_t message[64];
    uint8_t length, offset, part, tries;
    enum { DOWNLINK_IDLE, DOWNLINK_WAITING, DOWNLINK_SENDING, DOWNLINK_RESTART } state;
    bool expected; /* the bit that will confirm the part being sent */
} elrs_downlink_t;
/* Queue a message of 6 to 64 bytes. False if another is still on its way. */
bool elrs_downlink_put(elrs_downlink_t *d, const uint8_t *message, unsigned length);
/* Takes a stick packet with the right CRC. */
void elrs_downlink_heard(elrs_downlink_t *d, const uint8_t data[8]);
/* Makes the telemetry packet with the next part. Until the state is DOWNLINK_IDLE no link
 * statistics may be sent, because the transmitter would take them for the last part. */
void elrs_downlink_part(elrs_downlink_t *d, uint8_t data[8], const uint8_t uid[4], uint8_t nonce, bool confirm);
/* Makes the telemetry packet with link statistics for the slot with this nonce: link quality in
 * percent, signal strength as a positive number of dB below 1 mW, signal to noise ratio, and the
 * bit that confirms data from the transmitter. */
void elrs_link_stats(uint8_t data[8], const uint8_t uid[4], uint8_t nonce, unsigned quality, unsigned weakness_dbm,
                     int snr_db, bool confirm);
