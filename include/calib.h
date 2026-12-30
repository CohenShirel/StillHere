#ifndef STILLHERE_CALIB_H
#define STILLHERE_CALIB_H

#include <stdbool.h>

#include "stillhere.h"

/* Averaging 32 frames lowers the noise from 0.56 to about 0.1 °C. */
#define CALIB_FRAMES 32

typedef struct {
    float sum[FRAME_ROWS][FRAME_COLS];
    int frames;
} calib_t;

void calib_start(calib_t *calib);

/* True once *out holds the average of CALIB_FRAMES frames. */
bool calib_add_frame(calib_t *calib, const frame_t *frame, background_t *out);

int calib_save(const char *path, const background_t *background);

/* -ENOENT: no file, -EINVAL: a damaged file. */
int calib_load(const char *path, background_t *out);

#endif
