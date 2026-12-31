#ifndef STILLHERE_LEDS_H
#define STILLHERE_LEDS_H

#include "stillhere.h"

int leds_open(void);

int leds_set(led_color_t color);

void leds_close(void);

#endif
