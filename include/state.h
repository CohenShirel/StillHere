/* The state machine: decides what the device shows from what the sensors report. */
#ifndef STILLHERE_STATE_H
#define STILLHERE_STATE_H

#include <stdbool.h>
#include <stdint.h>

#include "stillhere.h"

#define STATE_HOLD_MS      30000  /* both sensors quiet this long before EMPTY (NFR-06) */
#define STATE_COUNTDOWN_MS 10000  /* from KEY1 until the background is learned (NFR-05) */
#define STATE_WARMUP_MS    300000 /* about 5 minutes (PDR slide 4) */

/* A snapshot of the sensors, taken by the caller before every step. */
typedef struct {
    bool camera_ok;          /* false once no valid frame arrived for 3 s */
    bool has_background;     /* a calibration is loaded */
    int people;              /* stable count from the camera, 0 if nobody */
    bool pir_active;         /* the PIR output is high */
    bool key1_pressed;       /* KEY1 was pressed since the previous step */
    bool background_learned; /* a new calibration was finished since the previous step */
} state_inputs_t;

typedef struct {
    room_state_t shown;
    uint64_t warm_until_ms;  /* MODE_WARMING_UP ends here */
    uint64_t calib_start_ms; /* when KEY1 started the countdown */
    uint64_t last_detect_ms; /* last time the camera or the PIR detected someone */
} state_t;

/* warmup_left_ms: how much of the warm-up is still ahead (0 if the board has been up long
 * enough). All times are milliseconds of one monotonic clock, passed in by the caller. */
void state_init(state_t *st, uint64_t now_ms, uint64_t warmup_left_ms);

/* One step: looks at the inputs and the time, updates st->shown. Call it on every new frame,
 * on every input event, and at least a few times per second. */
void state_step(state_t *st, const state_inputs_t *in, uint64_t now_ms);

/* True while the caller should be averaging frames into a new background. */
bool state_wants_background(const state_t *st);

/* LED colour for a mode (PDR slide 3). */
led_color_t state_led(room_mode_t mode);

#endif
