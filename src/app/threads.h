/* The four worker threads of the app, and what main needs to start, watch and stop them. */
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

/* Opens the screen, the LEDs and the input, and starts the threads. camera_path goes to
 * camera_open() as it is; warmup_left_ms goes to state_init(). Returns 0 or a negative errno. */
int threads_start(const char *camera_path, uint64_t warmup_left_ms);

/* Copies every thread's progress counter. Each thread adds one on every round of its loop,
 * also when it has nothing to do, so a counter that stands still means a stuck thread. */
void threads_progress(unsigned counts[THREAD_COUNT]);

/* Asks the threads to stop, waits for them and closes the hardware. */
void threads_stop(void);

#endif
