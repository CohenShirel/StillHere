#ifndef STILLHERE_INPUT_H
#define STILLHERE_INPUT_H

#include "stillhere.h"

int input_open(void);

/* Returns 1 and fills *out, 0 on timeout, or a negative errno. */
int input_wait_event(event_t *out, int timeout_ms);

void input_close(void);

#endif
