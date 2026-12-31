#ifndef STILLHERE_GFX_H
#define STILLHERE_GFX_H

#include <stdint.h>

#include "detect.h"
#include "stillhere.h"

#define SCREEN_W 240
#define SCREEN_H 240

typedef struct {
    uint16_t px[SCREEN_H][SCREEN_W]; /* RGB565 */
} screen_t;

void gfx_draw_status(screen_t *screen, const room_state_t *state);

void gfx_draw_heatmap(screen_t *screen, const frame_t *frame, const detection_t *people,
                      const room_state_t *state);

#endif
