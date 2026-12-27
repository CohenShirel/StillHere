/* The state machine: one step function that turns sensor readings and the time into a mode. */
#include "state.h"

#include <string.h>

void state_init(state_t *st, uint64_t now_ms, uint64_t warmup_left_ms)
{
    memset(st, 0, sizeof *st);
    st->shown.mode = MODE_WARMING_UP;
    st->warm_until_ms = now_ms + warmup_left_ms;
}

static void show(state_t *st, room_mode_t mode)
{
    st->shown.mode = mode;
    st->shown.people = 0;
    st->shown.countdown_s = 0;
}

static void start_calibration(state_t *st, uint64_t now_ms)
{
    show(st, MODE_CALIBRATING);
    st->calib_start_ms = now_ms;
    st->shown.countdown_s = STATE_COUNTDOWN_MS / 1000;
}

/* EMPTY, MOTION and PEOPLE. The camera's count wins; the PIR alone means MOTION (FR-05);
 * with both quiet the last indication stays until the hold time has passed (FR-06, FR-07).
 * Any detection moves last_detect_ms, which is all that "restarts the timer" means (FR-08).
 * The warm-up and the calibration also end here, so EMPTY is never shown over a detection. */
static void step_detecting(state_t *st, const state_inputs_t *in, uint64_t now_ms)
{
    if (in->key1_pressed) {
        start_calibration(st, now_ms);
    } else if (in->people > 0) {
        show(st, MODE_PEOPLE);
        st->shown.people = in->people < PEOPLE_MANY ? in->people : PEOPLE_MANY;
        st->last_detect_ms = now_ms;
    } else if (in->pir_active) {
        show(st, MODE_MOTION);
        st->last_detect_ms = now_ms;
    } else if (st->shown.mode != MODE_EMPTY && now_ms - st->last_detect_ms >= STATE_HOLD_MS) {
        show(st, MODE_EMPTY);
    }
}

static void step_warming_up(state_t *st, const state_inputs_t *in, uint64_t now_ms)
{
    if (now_ms < st->warm_until_ms)
        return;
    if (!in->has_background) {
        show(st, MODE_PRESS_KEY1);
        return;
    }
    show(st, MODE_EMPTY);
    step_detecting(st, in, now_ms);
}

static void step_calibrating(state_t *st, const state_inputs_t *in, uint64_t now_ms)
{
    uint64_t elapsed_ms = now_ms - st->calib_start_ms;

    if (in->key1_pressed) {
        start_calibration(st, now_ms);
    } else if (in->background_learned) {
        show(st, MODE_EMPTY);
        step_detecting(st, in, now_ms);
    } else if (elapsed_ms >= STATE_COUNTDOWN_MS) {
        st->shown.countdown_s = 0;
    } else {
        /* Rounded up, so the screen shows 10 for the whole first second and never 0 early. */
        st->shown.countdown_s = (int)((STATE_COUNTDOWN_MS - elapsed_ms + 999) / 1000);
    }
}

void state_step(state_t *st, const state_inputs_t *in, uint64_t now_ms)
{
    if (!in->camera_ok) {
        show(st, MODE_SENSOR_ERROR);
        return;
    }
    switch (st->shown.mode) {
    case MODE_SENSOR_ERROR:
        /* The camera may have lost power, so the full warm-up starts again from now. */
        st->warm_until_ms = now_ms + STATE_WARMUP_MS;
        show(st, MODE_WARMING_UP);
        break;
    case MODE_WARMING_UP:
        step_warming_up(st, in, now_ms);
        break;
    case MODE_PRESS_KEY1:
        if (in->key1_pressed)
            start_calibration(st, now_ms);
        break;
    case MODE_CALIBRATING:
        step_calibrating(st, in, now_ms);
        break;
    case MODE_EMPTY:
    case MODE_MOTION:
    case MODE_PEOPLE:
        step_detecting(st, in, now_ms);
        break;
    }
}

bool state_wants_background(const state_t *st)
{
    return st->shown.mode == MODE_CALIBRATING && st->shown.countdown_s == 0;
}

led_color_t state_led(room_mode_t mode)
{
    switch (mode) {
    case MODE_EMPTY:
        return LED_YELLOW;
    case MODE_MOTION:
    case MODE_PEOPLE:
        return LED_GREEN;
    case MODE_WARMING_UP:
    case MODE_PRESS_KEY1:
    case MODE_CALIBRATING:
    case MODE_SENSOR_ERROR:
        return LED_RED;
    }
    return LED_RED;
}
