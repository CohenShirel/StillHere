/* Drawing into a 240x240 RGB565 buffer in memory. No hardware: the display HAL shows it. */
#ifndef STILLHERE_GFX_H
#define STILLHERE_GFX_H

#include <stdint.h>

#include "detect.h"
#include "stillhere.h"

#define SCREEN_W 240
#define SCREEN_H 240

typedef struct {
    uint16_t px[SCREEN_H][SCREEN_W]; /* RGB565, px[0][0] is the top-left corner */
} screen_t;

/* The status screen: the state as large text on a background of the LED colour. */
void gfx_draw_status(screen_t *screen, const room_state_t *state);

/* The heat map screen: the frame, a box around every blob, and the state in one line. */
void gfx_draw_heatmap(screen_t *screen, const frame_t *frame, const detection_t *people,
                      const room_state_t *state);

#endif
