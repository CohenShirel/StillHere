#ifndef STILLHERE_DETECT_H
#define STILLHERE_DETECT_H

#include "stillhere.h"

#define DETECT_MAX_BLOBS 8

typedef struct {
    int top, left, bottom, right;
    int size;
    float peak_c; /* °C above the empty room */
} blob_t;

typedef struct {
    int count;
    blob_t blobs[DETECT_MAX_BLOBS];
} detection_t;

void detect_people(const frame_t *frame, const background_t *background, detection_t *out);

/* The shown count changes only after several equal frames, so it does not flicker. */
typedef struct {
    int stable;
    int candidate;
    int repeats;
} count_filter_t;

int detect_stable_count(count_filter_t *filter, int count);

#endif
