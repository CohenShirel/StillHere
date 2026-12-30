#ifndef STILLHERE_CAMERA_H
#define STILLHERE_CAMERA_H

#include "stillhere.h"

/* path: the I2C bus on the Pi, a recording on the PC. NULL is the default. */
int camera_open(const char *path);

/* Returns 0 and fills *out, or -ETIMEDOUT / -EIO. */
int camera_read_frame(frame_t *out, int timeout_ms);

void camera_close(void);

#endif
