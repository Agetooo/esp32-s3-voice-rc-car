#undef NDEBUG
#include <assert.h>
#include <string.h>
#include "car_safety.h"

static rc_frame_t command(uint32_t session, uint32_t seq, uint8_t command_id)
{
    return (rc_frame_t){.type = RC_COMMAND, .command = command_id,
                        .session = session, .sequence = seq};
}

int main(void)
{
    uint8_t bytes[RC_FRAME_SIZE];
    rc_frame_t parsed;
    rc_frame_t frame = command(0x12345678, UINT32_MAX, CMD_FORWARD);
    frame.speed = 250;
    frame.duration_ms = 300;
    assert(rc_encode(&frame, bytes));
    const uint8_t expected[] = {'R', 2, 1, 1, 0, 250, 0, 0, 44, 1,
                                0x78, 0x56, 0x34, 0x12, 255, 255, 255, 255};
    assert(!memcmp(bytes, expected, sizeof(bytes)));
    assert(rc_decode(bytes, sizeof(bytes), &parsed));
    assert(parsed.session == frame.session && parsed.sequence == frame.sequence);
    assert(!rc_decode(bytes, sizeof(bytes) - 1, &parsed));
    bytes[1] = 1;
    assert(!rc_decode(bytes, sizeof(bytes), &parsed));
    bytes[1] = 2;
    bytes[4] = SOURCE_SYSTEM;
    assert(!rc_decode(bytes, sizeof(bytes), &parsed));
    frame.duration_ms = 301;
    assert(!rc_encode(&frame, bytes));
    assert(rc_sequence_after(0, UINT32_MAX));
    assert(!rc_sequence_after(UINT32_MAX, 0));

    car_safety_t car;
    car_safety_init(&car, 1);
    assert(car.neutral_required && !car.speed);
    frame = command(1, UINT32_MAX, CMD_STOP);
    assert(car_receive(&car, &frame, 1, 1));
    frame = command(1, 0, CMD_FORWARD);
    frame.speed = 255;
    frame.duration_ms = 300;
    assert(car_receive(&car, &frame, 2, 2));
    assert(car.direction == CMD_FORWARD && car.speed == UINT8_MAX);
    assert(!car_receive(&car, &frame, 3, 3));
    frame.sequence = UINT32_MAX;
    assert(!car_receive(&car, &frame, 4, 4));
    frame.sequence = 1;
    assert(!car_receive(&car, &frame, 6, 306));
    assert(car_link_expired(&car, 306) && !car.speed);
    car_new_session(&car, 2);
    assert(!car_receive(&car, &frame, 307, 307));
    frame.session = 2;
    assert(car_receive(&car, &frame, 307, 307) && !car.speed);
    frame = command(2, 2, CMD_STOP);
    assert(car_receive(&car, &frame, 309, 309));
    car_set_obstacle(&car, true);
    frame = command(2, 3, CMD_FORWARD);
    frame.speed = 200;
    frame.duration_ms = 300;
    assert(car_receive(&car, &frame, 310, 310) && !car.speed);
    car_emergency_stop(&car);
    assert(!car_reset_stop(&car));
    car_set_obstacle(&car, false);
    assert(car_reset_stop(&car));
    assert(car.neutral_required && !car.speed);

    // Directional ultrasonic safety: front blocks forward/turns, allows backward;
    // rear blocks backward, allows forward.
    frame = command(2, 4, CMD_STOP);
    assert(car_receive(&car, &frame, 320, 320) && !car.neutral_required);
    car_set_obstacles(&car, true, false);
    assert(car.blocked && (car_status(&car).flags & RC_BLOCKED));
    assert((car_status(&car).flags & RC_BLOCKED_FRONT) && !(car_status(&car).flags & RC_BLOCKED_REAR));
    rc_frame_t status = car_status(&car), received;
    uint8_t status_bytes[RC_FRAME_SIZE];
    assert(rc_encode(&status, status_bytes) &&
           rc_decode(status_bytes, sizeof(status_bytes), &received) && received.flags == status.flags);
    frame = command(2, 5, CMD_FORWARD);
    frame.speed = 200;
    frame.duration_ms = 300;
    assert(car_receive(&car, &frame, 325, 325) && car.direction == CMD_STOP && !car.speed);
    frame = command(2, 6, CMD_LEFT);
    frame.speed = 200;
    frame.duration_ms = 300;
    assert(car_receive(&car, &frame, 330, 330) && car.direction == CMD_STOP && !car.speed);
    frame = command(2, 7, CMD_BACKWARD);
    frame.speed = 180;
    frame.duration_ms = 300;
    assert(car_receive(&car, &frame, 335, 335) && car.direction == CMD_BACKWARD && car.speed == 180);
    car_set_obstacles(&car, false, true);
    assert((car_status(&car).flags & RC_BLOCKED_REAR) && !(car_status(&car).flags & RC_BLOCKED_FRONT));
    assert(car.direction == CMD_STOP && !car.speed);
    frame = command(2, 8, CMD_BACKWARD);
    frame.speed = 180;
    frame.duration_ms = 300;
    assert(car_receive(&car, &frame, 340, 340) && car.direction == CMD_STOP && !car.speed);
    frame = command(2, 9, CMD_FORWARD);
    frame.speed = 180;
    frame.duration_ms = 300;
    assert(car_receive(&car, &frame, 345, 345) && car.direction == CMD_FORWARD && car.speed == 180);
    car_set_obstacles(&car, false, false);
    assert(!car.blocked && !(car_status(&car).flags & RC_BLOCKED));
    return 0;
}
