#ifndef STILLHERE_CAMERA_H
#define STILLHERE_CAMERA_H

#include <stdbool.h>

#include "stillhere.h"

/* path: the I2C bus on the Pi, a recording on the PC. NULL is the default.
 * Sets *lost_power to true if the camera was off, and never to false. */
int camera_open(const char *path, bool *lost_power);

/* Returns 0 and fills *out, or -ETIMEDOUT / -EIO. */
int camera_read_frame(frame_t *out, int timeout_ms);

void camera_close(void);

#endif
