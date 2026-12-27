/* KEY1, KEY2 and the PIR. src/hal/pi/input.c (gpio-keys) or src/hal/sim/input.c (keyboard). */
#ifndef STILLHERE_INPUT_H
#define STILLHERE_INPUT_H

#include "stillhere.h"

/* Returns 0 or a negative errno. */
int input_open(void);

/* Waits up to timeout_ms for one event. Returns 1 and fills *out, 0 on timeout,
 * or a negative errno. A PIR that is already high at start-up is reported as EVENT_PIR_ON. */
int input_wait_event(event_t *out, int timeout_ms);

void input_close(void);

#endif
