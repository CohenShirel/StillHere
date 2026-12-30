#ifndef STILLHERE_H
#define STILLHERE_H

#include <stdint.h>

#define FRAME_ROWS 24
#define FRAME_COLS 32

typedef struct {
    float t[FRAME_ROWS][FRAME_COLS]; /* °C, t[0] is the top row */
    uint32_t seq;
    uint64_t t_ms; /* CLOCK_MONOTONIC */
} frame_t;

typedef struct {
    float t[FRAME_ROWS][FRAME_COLS];
} background_t;

/* There is no "hold" mode: the last indication simply stays for 30 s. */
typedef enum {
    MODE_WARMING_UP,
    MODE_PRESS_KEY1,
    MODE_CALIBRATING,
    MODE_EMPTY,
    MODE_MOTION,
    MODE_PEOPLE,
    MODE_SENSOR_ERROR,
} room_mode_t;

#define PEOPLE_MANY 4 /* shown as "3+" */

typedef struct {
    room_mode_t mode;
    int people;
    int countdown_s; /* 10..1, then 0 while learning */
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
