#ifndef REMOTE_COMMANDS_H
#define REMOTE_COMMANDS_H
#include "rc_protocol.h"

enum { RC_VOICE_DEFAULT_SPEED = 204, RC_VOICE_TURN_MS = 2000 };

bool remote_parse(const char *line, car_command_t *command);
bool remote_submit_voice(car_command_t command);
unsigned remote_audio_done_count(void);
rc_frame_t remote_joystick(unsigned x, unsigned y, bool left, bool right);
bool remote_voice(car_command_t command, bool *voice_mode, uint8_t *voice_speed, rc_frame_t *frame);
#endif
