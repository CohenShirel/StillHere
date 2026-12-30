/* People detection on one thermal frame: background subtraction, threshold, blobs. */
#ifndef STILLHERE_DETECT_H
#define STILLHERE_DETECT_H

#include "stillhere.h"

#define DETECT_MAX_BLOBS 8

/* A group of touching warm pixels. The box is inclusive on all sides. */
typedef struct {
    int top, left, bottom, right;
    int size;     /* number of pixels */
    float peak_c; /* the hottest pixel, in °C above the empty room */
} blob_t;

typedef struct {
    int count; /* blobs big enough to be a person, at most DETECT_MAX_BLOBS */
    blob_t blobs[DETECT_MAX_BLOBS];
} detection_t;

/* Fills *out with the people-sized warm blobs of frame, compared with the empty room. */
void detect_people(const frame_t *frame, const background_t *background, detection_t *out);

/* The count on the screen changes only after the same new count came in several frames in
 * a row, so one noisy frame does not make the number flicker. */
typedef struct {
    int stable;    /* the count to show */
    int candidate; /* a different count that is being confirmed */
    int repeats;   /* how many frames in a row gave the candidate */
} count_filter_t;

/* Feeds the count of one new frame. Returns the count to show. Start from a zeroed filter. */
int detect_stable_count(count_filter_t *filter, int count);

#endif
