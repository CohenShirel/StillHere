/* The 240x240 screen. src/hal/pi/display_st7789.c (SPI) or src/hal/sim/display_ppm.c (file). */
#ifndef STILLHERE_DISPLAY_H
#define STILLHERE_DISPLAY_H

#include "gfx.h"

/* Returns 0 or a negative errno. */
int display_open(void);

/* Shows the whole screen. Blocks for the transfer (tens of ms on SPI). Returns 0 or -EIO. */
int display_show(const screen_t *screen);

void display_close(void);

#endif
