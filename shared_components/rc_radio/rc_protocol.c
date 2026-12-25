#include "rc_protocol.h"

bool rc_motion(uint8_t command)
{
    return command >= CMD_FORWARD && command <= CMD_RIGHT;
}

static bool valid(const rc_frame_t *f)
{
    if (!f->session || f->steering) return false;
    if (f->type == RC_PING || f->type == RC_PONG || f->type == RC_AUDIO_DONE) {
        return f->source == SOURCE_SYSTEM && !f->command && !f->speed &&
            !f->duration_ms && !f->flags;
    }
    if (f->type == RC_STATUS || f->type == RC_COMMAND_ACK) {
        return f->source == SOURCE_SYSTEM && f->command == CMD_STOP &&
            !f->speed && !f->duration_ms && !(f->flags & ~(unsigned)RC_STATUS_FLAGS);
    }
    if (f->type != RC_COMMAND || f->command > CMD_AUDIO_LISTENING ||
        f->source > SOURCE_SYSTEM || (f->flags &&
        (f->flags != RC_WANT_ACK || f->source != SOURCE_MANUAL || f->command > CMD_RIGHT))) return false;
    if (rc_motion(f->command)) {
        return f->speed && f->duration_ms &&
            ((f->source == SOURCE_MANUAL && f->duration_ms <= RC_LINK_MS) ||
             (f->source == SOURCE_VOICE && f->duration_ms <= RC_VOICE_MS));
    }
    if (f->speed || f->duration_ms) return false;
    switch (f->command) {
    case CMD_HEARTBEAT:
    case CMD_AUDIO_LISTENING: return f->source == SOURCE_SYSTEM;
    case CMD_SPEED_UP:
    case CMD_SPEED_DOWN: return f->source == SOURCE_VOICE;
    default: return true;
    }
}

static void put32(uint8_t *out, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) out[i] = value >> (8 * i);
}

static uint32_t get32(const uint8_t *in)
{
    uint32_t result = 0;
    for (unsigned i = 0; i < 4; ++i) result |= (uint32_t)in[i] << (8 * i);
    return result;
}

bool rc_encode(const rc_frame_t *f, uint8_t out[RC_FRAME_SIZE])
{
    if (!valid(f)) return false;
    out[0] = 'R';
    out[1] = 2;
    out[2] = f->type;
    out[3] = f->command;
    out[4] = f->source;
    out[5] = f->speed;
    out[6] = (uint8_t)f->steering;
    out[7] = f->flags;
    out[8] = f->duration_ms;
    out[9] = f->duration_ms >> 8;
    put32(out + 10, f->session);
    put32(out + 14, f->sequence);
    return true;
}

bool rc_decode(const uint8_t *in, size_t size, rc_frame_t *out)
{
    if (size != RC_FRAME_SIZE || in[0] != 'R' || in[1] != 2 || in[6]) return false;
    rc_frame_t f = {
        .type = in[2], .command = in[3], .source = in[4], .speed = in[5],
        .flags = in[7], .duration_ms = in[8] | ((uint16_t)in[9] << 8),
        .session = get32(in + 10), .sequence = get32(in + 14)
    };
    if (!valid(&f)) return false;
    *out = f;
    return true;
}

bool rc_sequence_after(uint32_t next, uint32_t last)
{
    uint32_t distance = next - last;
    return distance != 0 && distance < UINT32_C(0x80000000);
}
