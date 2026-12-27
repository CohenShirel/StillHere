/* Simulated camera for the PC: generated frames, or a recording replayed from a file. */
#include "camera.h"

#include <errno.h>

int camera_open(const char *path)
{
    (void)path;
    return -ENOSYS;
}

int camera_read_frame(frame_t *out, int timeout_ms)
{
    (void)out;
    (void)timeout_ms;
    return -ENOSYS;
}

void camera_close(void)
{
}
