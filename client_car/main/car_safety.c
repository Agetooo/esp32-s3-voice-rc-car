#include "car_safety.h"

enum { MAX_SPEED = UINT8_MAX, SPEED_STEP = 16 };

static void stop(car_safety_t *car)
{
    car->direction = CMD_STOP;
    car->speed = 0;
    car->expires_ms = 0;
}

void car_safety_init(car_safety_t *car, uint32_t session)
{
    *car = (car_safety_t){.session = session, .neutral_required = true};
}

bool car_link_expired(const car_safety_t *car, uint64_t now)
{
    return car->have_sequence && now - car->last_rx_ms >= RC_LINK_MS;
}

void car_new_session(car_safety_t *car, uint32_t session)
{
    bool blocked = car->blocked;
    bool estop = car->estop;
    car_safety_init(car, session);
    car->blocked = blocked;
    car->estop = estop;
}

void car_set_obstacle(car_safety_t *car, bool blocked)
{
    car->blocked = blocked;
    if (blocked) {
        stop(car);
        car->neutral_required = true;
    }
}

void car_emergency_stop(car_safety_t *car)
{
    car->estop = true;
    stop(car);
    car->neutral_required = true;
}

bool car_reset_stop(car_safety_t *car)
{
    if (!car->estop || car->blocked) return false;
    car->estop = false;
    car->voice = false;
    car->neutral_required = true;
    return true;
}

void car_tick(car_safety_t *car, uint64_t now)
{
    if (car_link_expired(car, now)) {
        stop(car);
        car->neutral_required = true;
    } else if (car->direction != CMD_STOP && now >= car->expires_ms) {
        stop(car);
        if (!car->voice) car->neutral_required = true;
    }
}

bool car_receive(car_safety_t *car, const rc_frame_t *f, uint64_t received, uint64_t now)
{
    car_tick(car, now);
    if (f->type != RC_COMMAND || f->session != car->session ||
        received > now || now - received >= RC_LINK_MS ||
        (car->have_sequence && (car_link_expired(car, now) ||
         !rc_sequence_after(f->sequence, car->last_sequence)))) return false;
    if (rc_motion(f->command) && now - received >= f->duration_ms) return false;

    car->have_sequence = true;
    car->last_sequence = f->sequence;
    car->last_rx_ms = received;

    if (f->command == CMD_EMERGENCY_STOP) {
        car_emergency_stop(car);
    } else if (f->command == CMD_STOP) {
        if (f->source != SOURCE_MANUAL || !car->voice || (f->flags & RC_WANT_ACK)) stop(car);
        if (f->source == SOURCE_MANUAL && !car->estop && !car->blocked) {
            car->neutral_required = false;
        }
    } else if (!car->estop && !car->blocked) {
        if (f->command == CMD_MANUAL_MODE || f->command == CMD_VOICE_MODE) {
            stop(car);
            car->voice = f->command == CMD_VOICE_MODE;
        } else if (rc_motion(f->command)) {
            if (!car->neutral_required && (f->source == SOURCE_MANUAL || car->voice)) {
                car->voice = f->source == SOURCE_VOICE;
                car->direction = f->command;
                car->speed = f->speed;
                car->expires_ms = received + f->duration_ms;
            }
        } else if (car->voice && car->direction != CMD_STOP && f->command == CMD_SPEED_UP) {
            int speed = car->speed + SPEED_STEP;
            car->speed = speed > MAX_SPEED ? MAX_SPEED : speed;
        } else if (car->voice && car->direction != CMD_STOP && f->command == CMD_SPEED_DOWN) {
            int speed = car->speed - SPEED_STEP;
            car->speed = speed < 1 ? 1 : speed;
        }
    }
    return true;
}

rc_frame_t car_status(const car_safety_t *car)
{
    uint8_t flags = (car->have_sequence ? RC_ACK : 0) |
        (car->blocked ? RC_BLOCKED : 0) | (car->estop ? RC_ESTOP : 0) |
        (car->direction != CMD_STOP ? RC_MOVING : 0) | (car->voice ? RC_VOICE : 0);
    return (rc_frame_t){.type = RC_STATUS, .source = SOURCE_SYSTEM,
                        .session = car->session, .sequence = car->last_sequence, .flags = flags};
}
