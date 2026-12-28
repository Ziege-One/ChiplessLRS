/* Servo PWM outputs for ELRSHOP. Included by elrs_follow.h.
 *
 * Channels 1 to 6 come out on GPIO1 to GPIO6, the pins D0 to D5 of the Seeed Studio XIAO
 * ESP32S3. See servo_pulses.h. */
#define SERVO_PINS 1, 2, 3, 4, 5, 6
#include "servo_pulses.h"

/* ---- The output interface described in elrs_follow.h ------------------- */

#define OUTPUT_ERROR "ERR servo\n"

static bool output_begin(void) {
    return servo_begin();
}
static void output_packet(uint16_t channel[ELRS_CHANNELS], const uint8_t data[8], uint8_t nonce, bool hybrid) {
    elrs_channels(data, nonce, hybrid, channel);
    servo_packet(channel);
}
static void output_poll(void) {} /* a timer applies the failsafe */
static void output_end(void) {
    servo_end();
}
