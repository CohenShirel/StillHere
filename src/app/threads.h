#ifndef STILLHERE_THREADS_H
#define STILLHERE_THREADS_H

#include <stdint.h>

enum {
    THREAD_CAMERA,
    THREAD_INPUT,
    THREAD_DECISION,
    THREAD_DISPLAY,
    THREAD_COUNT,
};

int threads_start(const char *camera_path, const char *calib_path, uint64_t warmup_left_ms);

/* A counter that stands still means a stuck thread. */
void threads_progress(unsigned counts[THREAD_COUNT]);

void threads_stop(void);

#endif
