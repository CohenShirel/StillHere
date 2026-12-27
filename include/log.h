/* The per-frame log for the acceptance tests: a CSV file, one line for every frame. */
#ifndef STILLHERE_LOG_H
#define STILLHERE_LOG_H

#include <stdbool.h>
#include <stdint.h>

#include "stillhere.h"

/* Opens the file for appending and writes the column names if it is new.
 * Returns 0 or a negative errno. Without a call to log_open() nothing is logged. */
int log_open(const char *path);

/* Writes one line: the time, the frame number, the blobs found in this frame, the PIR
 * level and what the screen shows. Stops writing when the file reaches its size limit.
 * There is one writer, the decision thread, so the log needs no lock. */
void log_frame(uint64_t now_ms, uint32_t frame_seq, int blobs, bool pir_active,
               const room_state_t *shown);

void log_close(void);

#endif
