#ifndef CAR_SAFETY_H
#define CAR_SAFETY_H
#include "rc_protocol.h"

typedef struct {
    uint32_t session;
    uint32_t last_sequence;
    uint64_t last_rx_ms;
    uint64_t expires_ms;
    uint8_t direction;
    uint8_t speed;
    bool have_sequence;
    bool neutral_required;
    bool voice;
    bool blocked;
    bool blocked_front;
    bool blocked_rear;
    bool estop;
} car_safety_t;

void car_safety_init(car_safety_t *car, uint32_t session);
bool car_link_expired(const car_safety_t *car, uint64_t now);
void car_new_session(car_safety_t *car, uint32_t session);
void car_set_obstacle(car_safety_t *car, bool blocked);
void car_set_obstacles(car_safety_t *car, bool front, bool rear);
void car_emergency_stop(car_safety_t *car);
bool car_reset_stop(car_safety_t *car);
void car_tick(car_safety_t *car, uint64_t now);
bool car_receive(car_safety_t *car, const rc_frame_t *frame, uint64_t received_ms, uint64_t now);
rc_frame_t car_status(const car_safety_t *car);
#endif
