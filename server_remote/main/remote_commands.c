#include "remote_commands.h"
#include <string.h>

bool remote_parse(const char *line, car_command_t *command)
{
    static const struct { const char *text; car_command_t command; } words[] = {
        {"voice forward", CMD_FORWARD}, {"voice backward", CMD_BACKWARD},
        {"voice left", CMD_LEFT}, {"voice right", CMD_RIGHT}, {"voice stop", CMD_STOP},
        {"voice speed_up", CMD_SPEED_UP}, {"voice slow_down", CMD_SPEED_DOWN},
        {"mode manual", CMD_MANUAL_MODE}, {"mode voice", CMD_VOICE_MODE}
    };
    for (unsigned i = 0; i < sizeof(words) / sizeof(words[0]); ++i) {
        if (!strcmp(line, words[i].text)) {
            *command = words[i].command;
            return true;
        }
    }
    return false;
}

rc_frame_t remote_joystick(unsigned x, unsigned y, bool left, bool right)
{
    rc_frame_t sample = {.type = RC_COMMAND, .source = SOURCE_MANUAL};
    if (x > 100 || y > 100) return sample;
    if (left != right) {
        sample.command = left ? CMD_LEFT : CMD_RIGHT;
        sample.speed = 255;
    } else if (!left && x > y + 2) {
        sample.command = CMD_FORWARD;
        sample.speed = 255 * (x - y) / (100 - y);
    } else if (!left && y > x + 2) {
        sample.command = CMD_BACKWARD;
        sample.speed = 255 * (y - x) / (100 - x);
    }
    if (sample.speed) sample.duration_ms = RC_LINK_MS;
    return sample;
}

bool remote_voice(car_command_t command, bool *voice_mode, uint8_t *voice_speed, rc_frame_t *frame)
{
    *frame = (rc_frame_t){.type = RC_COMMAND, .source = SOURCE_VOICE, .command = command};
    if (command == CMD_AUDIO_LISTENING) {
        frame->source = SOURCE_SYSTEM;
        return true;
    }
    if (command == CMD_MANUAL_MODE || command == CMD_VOICE_MODE) {
        *voice_mode = command == CMD_VOICE_MODE;
    } else if (command == CMD_STOP) {
        return true;
    } else if (!*voice_mode) {
        return false;
    } else if (rc_motion(command)) {
        frame->speed = *voice_speed;
        frame->duration_ms = (command == CMD_LEFT || command == CMD_RIGHT)
            ? RC_VOICE_TURN_MS : RC_VOICE_MS;
    } else if (command == CMD_SPEED_UP || command == CMD_SPEED_DOWN) {
        int speed = *voice_speed + (command == CMD_SPEED_UP ? 16 : -16);
        *voice_speed = speed > UINT8_MAX ? UINT8_MAX : speed < 16 ? 16 : speed;
    } else {
        return false;
    }
    return true;
}
