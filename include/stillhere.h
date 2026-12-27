/* Types shared by all StillHere modules. */
#ifndef STILLHERE_H
#define STILLHERE_H

#include <stdint.h>

/* MLX90640 resolution: 32 x 24 pixels. */
#define FRAME_ROWS 24
#define FRAME_COLS 32

/* One thermal frame. A struct and not a bare array, so a frame can be copied with '='. */
typedef struct {
    float t[FRAME_ROWS][FRAME_COLS]; /* °C, t[0] is the top row of the image */
    uint32_t seq;                    /* frame number, counts from 0 after camera_open() */
    uint64_t t_ms;                   /* when the frame was read, ms of CLOCK_MONOTONIC */
} frame_t;

#endif
