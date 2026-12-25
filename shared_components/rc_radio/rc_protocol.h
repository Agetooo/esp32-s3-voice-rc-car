#ifndef RC_PROTOCOL_H
#define RC_PROTOCOL_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    CMD_STOP, CMD_FORWARD, CMD_BACKWARD, CMD_LEFT, CMD_RIGHT, CMD_SPEED_UP,
    CMD_SPEED_DOWN, CMD_MANUAL_MODE, CMD_VOICE_MODE, CMD_EMERGENCY_STOP, CMD_HEARTBEAT,
    CMD_AUDIO_LISTENING
} car_command_t;

typedef enum { SOURCE_MANUAL, SOURCE_VOICE, SOURCE_SYSTEM } rc_source_t;
typedef enum { RC_COMMAND = 1, RC_STATUS, RC_PING, RC_PONG, RC_COMMAND_ACK, RC_AUDIO_DONE } rc_type_t;
enum { RC_WANT_ACK = 1 };
enum {
    RC_ACK = 1, RC_BLOCKED = 2, RC_ESTOP = 4, RC_MOVING = 8, RC_VOICE = 16,
    RC_BLOCKED_FRONT = 32, RC_BLOCKED_REAR = 64, RC_STATUS_FLAGS = 127
};
enum { RC_FRAME_SIZE = 18, RC_LINK_MS = 300, RC_VOICE_MS = 5000 };

typedef struct {
    uint32_t session;
    uint32_t sequence;
    uint16_t duration_ms;
    uint8_t type;
    uint8_t command;
    uint8_t source;
    uint8_t speed;
    int8_t steering;
    uint8_t flags;
} rc_frame_t;

bool rc_encode(const rc_frame_t *frame, uint8_t bytes[RC_FRAME_SIZE]);
bool rc_decode(const uint8_t *bytes, size_t size, rc_frame_t *frame);
bool rc_sequence_after(uint32_t next, uint32_t last);
bool rc_motion(uint8_t command);
#endif
