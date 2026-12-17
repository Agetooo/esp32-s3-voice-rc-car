#undef NDEBUG
#include <assert.h>
#include "car_safety.h"
#include "remote_commands.h"

static bool send(car_safety_t *car, rc_frame_t frame, uint32_t sequence, uint64_t time)
{
    uint8_t wire[RC_FRAME_SIZE];
    rc_frame_t decoded;
    frame.sequence = sequence;
    frame.session = 42;
    assert(rc_encode(&frame, wire));
    assert(rc_decode(wire, sizeof(wire), &decoded));
    return car_receive(car, &decoded, time, time);
}

static rc_frame_t voice(const char *line, bool *mode, uint8_t *speed)
{
    car_command_t id;
    rc_frame_t frame;
    assert(remote_parse(line, &id));
    assert(remote_voice(id, mode, speed, &frame));
    return frame;
}

int main(void)
{
    car_safety_t car;
    car_safety_init(&car, 42);
    bool mode = false;
    uint8_t speed = RC_VOICE_DEFAULT_SPEED;
    car_command_t invalid;
    assert(!remote_parse("voice forward trailing", &invalid));
    assert(!remote_parse("unknown", &invalid));

    rc_frame_t neutral = remote_joystick(50, 50, false, false);
    rc_frame_t stick = remote_joystick(70, 50, false, false);
    assert(stick.command == CMD_FORWARD && stick.speed == 102);
    assert(send(&car, neutral, 0, 0));
    assert(send(&car, voice("mode voice", &mode, &speed), 1, 20));
    assert(send(&car, voice("voice forward", &mode, &speed), 2, 40));
    assert(car.direction == CMD_FORWARD && car.voice && car.speed == 204);
    assert(send(&car, voice("voice speed_up", &mode, &speed), 3, 60));
    assert(car.speed == 220 && car.expires_ms == 5040);
    unsigned sequence = 4;
    for (uint64_t now = 200; now <= 5000; now += 200) {
        rc_frame_t heartbeat = {.type = RC_COMMAND, .source = SOURCE_SYSTEM,
                                .command = CMD_HEARTBEAT};
        assert(send(&car, heartbeat, sequence++, now));
    }
    car_tick(&car, 5039);
    assert(car.direction == CMD_FORWARD);
    car_tick(&car, 5040);
    assert(car.have_sequence && car.direction == CMD_STOP);
    assert(send(&car, voice("voice left", &mode, &speed), sequence++, 5060));
    rc_frame_t explicit_stop = neutral;
    explicit_stop.flags = RC_WANT_ACK;
    assert(send(&car, explicit_stop, sequence++, 5070) && !car.speed);
    assert(send(&car, voice("voice left", &mode, &speed), sequence++, 5080));
    assert(send(&car, stick, sequence++, 5090));
    assert(!car.voice && car.direction == CMD_FORWARD);
    rc_frame_t estop = {.type = RC_COMMAND, .source = SOURCE_SYSTEM,
                        .command = CMD_EMERGENCY_STOP};
    assert(send(&car, estop, sequence++, 5100) && car.estop && !car.speed);
    assert(send(&car, neutral, sequence++, 5120) && car.neutral_required);
    assert(send(&car, stick, sequence, 5140) && !car.speed);
    uint8_t wire[RC_FRAME_SIZE];
    rc_frame_t status = car_status(&car), decoded;
    assert(rc_encode(&status, wire) && rc_decode(wire, sizeof(wire), &decoded));
    assert(decoded.sequence == sequence && decoded.flags == (RC_ACK | RC_ESTOP));
    return 0;
}
