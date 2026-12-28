/* CRSF frames from a receiver to a flight controller. Portable C. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define CRSF_CHANNELS       16
#define CRSF_CHANNELS_FRAME 26
#define CRSF_LINK_FRAME     14
#define CRSF_LOW            191 /* 1000 us */
#define CRSF_MIDDLE         992 /* 1500 us */

/* channel[] is in CRSF units of 11 bits: 172 to 1811 is 988 to 2012 us. */
void crsf_channels_frame(uint8_t frame[CRSF_CHANNELS_FRAME], const uint16_t channel[CRSF_CHANNELS]);
/* Strength in dBm, below zero. */
void crsf_link_frame(uint8_t frame[CRSF_LINK_FRAME], int dbm, unsigned quality, int snr_db);
/* What the ExpressLRS menu shows for this receiver under other devices. */
enum { MENU_TELEMETRY, MENU_POWER, MENU_LED, MENU_LINK_CHANNELS, MENU_SETTINGS };
typedef struct {
    uint8_t setting[MENU_SETTINGS]; /* index of the option */
    bool locked;                    /* refuse changes */
    char signal[20], version[20];   /* to look at only */
} crsf_menu_t;
/* Options that do not exist become the default. */
void crsf_menu_check(crsf_menu_t *m);
/* Carries out a message from the menu. Returns the length of the answer, 0 if there is none.
 * *changed tells whether a setting was changed. */
unsigned crsf_answer(crsf_menu_t *m, uint8_t frame[64], const uint8_t *message, unsigned length, bool *changed);
/* Prepares a message from the transmitter for the serial port: size of its frame, or 0 if it is
 * damaged or not for the devices behind this receiver. */
unsigned crsf_forward(uint8_t *message, unsigned length);
/* Channels 15 and 16 as ExpressLRS receivers fill them: link quality and signal strength. */
void crsf_link_channels(uint16_t channel[CRSF_CHANNELS], int dbm, unsigned quality);
