#ifndef STILLHERE_STATE_H
#define STILLHERE_STATE_H

#include <stdbool.h>
#include <stdint.h>

#include "stillhere.h"

#define STATE_HOLD_MS      30000  /* NFR-06 */
#define STATE_COUNTDOWN_MS 10000  /* NFR-05 */
#define STATE_WARMUP_MS    300000 /* 5 minutes */

typedef struct {
    bool camera_ok; /* false after 3 s without a valid frame */
    bool camera_lost_power;
    bool has_background;
    int people;
    bool pir_active;
    bool key1_pressed;
    bool background_learned;
} state_inputs_t;

typedef struct {
    room_state_t shown;
    uint64_t warm_until_ms;
    uint64_t calib_start_ms;
    uint64_t last_detect_ms;
} state_t;

/* All times are ms of one monotonic clock, passed in by the caller. */
void state_init(state_t *st, uint64_t now_ms, uint64_t warmup_left_ms);

void state_step(state_t *st, const state_inputs_t *in, uint64_t now_ms);

bool state_wants_background(const state_t *st);

led_color_t state_led(room_mode_t mode);

#endif
