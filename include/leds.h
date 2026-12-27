/* The three-colour LED. src/hal/pi/leds.c (libgpiod) or src/hal/sim/leds.c (prints). */
#ifndef STILLHERE_LEDS_H
#define STILLHERE_LEDS_H

#include "stillhere.h"

/* Returns 0 or a negative errno. */
int leds_open(void);

/* Turns on exactly one colour. Returns 0 or -EIO. */
int leds_set(led_color_t color);

void leds_close(void);

#endif
