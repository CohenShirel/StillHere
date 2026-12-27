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

/* The empty room as the camera saw it at calibration. */
typedef struct {
    float t[FRAME_ROWS][FRAME_COLS]; /* °C */
} background_t;

/* What the screen and the LEDs show (PDR slide 3). There is no "hold" mode: while both
 * sensors are quiet the last indication simply stays for 30 s. */
typedef enum {
    MODE_WARMING_UP,
    MODE_PRESS_KEY1,
    MODE_CALIBRATING,
    MODE_EMPTY,
    MODE_MOTION,
    MODE_PEOPLE,
    MODE_SENSOR_ERROR,
} room_mode_t;

#define PEOPLE_MANY 4 /* four or more blobs, shown as "3+" (FR-02) */

typedef struct {
    room_mode_t mode;
    int people;      /* MODE_PEOPLE only: 1, 2, 3 or PEOPLE_MANY */
    int countdown_s; /* MODE_CALIBRATING only: 10..1, then 0 while the background is learned */
} room_state_t;

typedef enum {
    EVENT_KEY1,
    EVENT_KEY2,
    EVENT_PIR_ON,
    EVENT_PIR_OFF,
} event_t;

typedef enum {
    LED_RED,
    LED_YELLOW,
    LED_GREEN,
} led_color_t;

#endif
