#ifndef TELEMETRY_H
#define TELEMETRY_H
#include "rc_protocol.h"

/* One-way MQTT telemetry. Nothing here blocks the caller or controls the car. */

/* Call before rc_radio_start(): the Wi-Fi network interface must exist before the radio starts. */
void telemetry_prepare(void);
/* Call after rc_radio_start(). */
void telemetry_start(void);

/* Call these from the dispatcher task only. */
void telemetry_command(const rc_frame_t *frame);
void telemetry_car_status(uint8_t flags);
void telemetry_car_lost(void);
#endif
