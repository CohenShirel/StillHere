/* Thermal camera. One implementation per target, chosen at link time:
 * src/hal/pi/camera.c (MLX90640 over I2C) or src/hal/sim/camera.c (PC). */
#ifndef STILLHERE_CAMERA_H
#define STILLHERE_CAMERA_H

#include "stillhere.h"

/* path is the I2C bus on the Pi (NULL: "/dev/i2c-1"). On the PC it is a recording to
 * replay, or NULL for generated frames. Returns 0 or a negative errno. */
int camera_open(const char *path);

/* Blocks until a new frame is ready or timeout_ms passes.
 * Returns 0 and fills *out with °C, or -ETIMEDOUT / -EIO. */
int camera_read_frame(frame_t *out, int timeout_ms);

/* Safe to call even if camera_open() failed. */
void camera_close(void);

#endif
