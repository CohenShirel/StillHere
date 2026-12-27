/* Calibration: the background is the average of several frames of the empty room. */
#include "calib.h"

#include <string.h>

void calib_start(calib_t *calib)
{
    memset(calib, 0, sizeof *calib);
}

bool calib_add_frame(calib_t *calib, const frame_t *frame, background_t *out)
{
    for (int row = 0; row < FRAME_ROWS; row++) {
        for (int col = 0; col < FRAME_COLS; col++)
            calib->sum[row][col] += frame->t[row][col];
    }
    calib->frames++;
    if (calib->frames < CALIB_FRAMES)
        return false;
    for (int row = 0; row < FRAME_ROWS; row++) {
        for (int col = 0; col < FRAME_COLS; col++)
            out->t[row][col] = calib->sum[row][col] / (float)CALIB_FRAMES;
    }
    calib_start(calib);
    return true;
}
