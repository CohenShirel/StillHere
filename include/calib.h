/* Calibration: learning what the empty room looks like, and keeping it across power cuts. */
#ifndef STILLHERE_CALIB_H
#define STILLHERE_CALIB_H

#include <stdbool.h>

#include "stillhere.h"

/* Measured: the noise of one pixel is 0.56 °C. The average of 32 frames brings it down to
 * about 0.1 °C (0.56 / sqrt(32)), and takes about 4 seconds. */
#define CALIB_FRAMES 32

typedef struct {
    float sum[FRAME_ROWS][FRAME_COLS];
    int frames;
} calib_t;

/* Starts a new average. */
void calib_start(calib_t *calib);

/* Adds one frame of the empty room. Returns true when CALIB_FRAMES frames were added and
 * *out holds their average. Until then *out is not touched. */
bool calib_add_frame(calib_t *calib, const frame_t *frame, background_t *out);

/* Writes the background to a file. A power cut at any moment leaves either the old file or
 * the complete new one, never half a file. Returns 0 or a negative errno. */
int calib_save(const char *path, const background_t *background);

/* Reads a saved background. Returns 0, -ENOENT if there is no file, or -EINVAL if the file
 * is not a complete, undamaged calibration (*out is not touched then). */
int calib_load(const char *path, background_t *out);

#endif
