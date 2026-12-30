#ifndef STILLHERE_DISPLAY_H
#define STILLHERE_DISPLAY_H

#include "gfx.h"

int display_open(void);

int display_show(const screen_t *screen);

void display_close(void);

#endif
