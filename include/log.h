#ifndef STILLHERE_LOG_H
#define STILLHERE_LOG_H

#include <stdbool.h>
#include <stdint.h>

#include "stillhere.h"

int log_open(const char *path);

/* One writer only (the decision thread), so there is no lock. */
void log_frame(uint64_t now_ms, uint32_t frame_seq, int blobs, bool pir_active,
               const room_state_t *shown);

void log_close(void);

#endif
