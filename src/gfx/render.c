/* Draws the two screens of the device into a screen_t. */
#include "gfx.h"

#include <stdio.h>
#include <string.h>

#include "font.h"
#include "state.h"

#define RGB565(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))

#define COLOR_BLACK  RGB565(0, 0, 0)
#define COLOR_WHITE  RGB565(255, 255, 255)
#define COLOR_RED    RGB565(200, 0, 0)
#define COLOR_YELLOW RGB565(255, 210, 0)
#define COLOR_GREEN  RGB565(0, 150, 0)

/* The heat map colours cover a fixed range, so a colour always means the same temperature
 * and the picture does not flicker when the hottest pixel changes. */
#define MAP_COLD_C 18.0f
#define MAP_HOT_C  34.0f

/* Each camera pixel becomes a 7x7 square: 32 x 7 = 224 wide, 24 x 7 = 168 high. */
#define MAP_SCALE 7
#define MAP_LEFT  ((SCREEN_W - FRAME_COLS * MAP_SCALE) / 2)
#define MAP_TOP   0
#define BOX_THICK 2

#define TEXT_SCALE   3
#define NUMBER_SCALE 12
#define NUMBER_Y     40
#define WORD_Y       170
#define LINE_SCALE   2
#define LINE_Y       196 /* middle of the strip under the heat map */
#define LINE_MAX     16  /* "CALIBRATING 10" and the end of string, with room to spare */

static void fill_rect(screen_t *screen, int x, int y, int w, int h, uint16_t color)
{
    for (int row = y; row < y + h; row++) {
        for (int col = x; col < x + w; col++) {
            if (row >= 0 && row < SCREEN_H && col >= 0 && col < SCREEN_W)
                screen->px[row][col] = color;
        }
    }
}

static void draw_box(screen_t *screen, int x, int y, int w, int h, uint16_t color)
{
    fill_rect(screen, x, y, w, BOX_THICK, color);
    fill_rect(screen, x, y + h - BOX_THICK, w, BOX_THICK, color);
    fill_rect(screen, x, y, BOX_THICK, h, color);
    fill_rect(screen, x + w - BOX_THICK, y, BOX_THICK, h, color);
}

static void draw_char(screen_t *screen, int x, int y, char c, int scale, uint16_t color)
{
    const uint8_t *rows = font_glyph(c);

    for (int row = 0; row < FONT_H; row++) {
        for (int col = 0; col < FONT_W; col++) {
            if ((rows[row] & (1u << (FONT_W - 1 - col))) != 0)
                fill_rect(screen, x + col * scale, y + row * scale, scale, scale, color);
        }
    }
}

/* Draws text centred on the screen, with its top edge at y. */
static void draw_text(screen_t *screen, int y, const char *text, int scale, uint16_t color)
{
    int width = (int)strlen(text) * FONT_CELL_W * scale;
    int x = (SCREEN_W - width) / 2;

    for (const char *c = text; *c != '\0'; c++) {
        draw_char(screen, x, y, *c, scale, color);
        x += FONT_CELL_W * scale;
    }
}

static const char *mode_text(const room_state_t *state)
{
    switch (state->mode) {
    case MODE_WARMING_UP:
        return "WARMING UP";
    case MODE_PRESS_KEY1:
        return "PRESS KEY1";
    case MODE_CALIBRATING:
        return "CALIBRATING";
    case MODE_EMPTY:
        return "EMPTY";
    case MODE_MOTION:
        return "MOTION";
    case MODE_PEOPLE:
        return state->people == 1 ? "PERSON" : "PEOPLE";
    case MODE_SENSOR_ERROR:
        return "SENSOR ERROR";
    }
    return "";
}

/* The number that goes with the text: the people count, or the calibration countdown. */
static const char *mode_number(const room_state_t *state)
{
    static const char *const digits[] = {"", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10"};

    if (state->mode == MODE_PEOPLE)
        return state->people >= PEOPLE_MANY ? "3+" : digits[state->people];
    if (state->mode == MODE_CALIBRATING)
        return digits[state->countdown_s];
    return "";
}

static uint16_t led_to_color(led_color_t led)
{
    switch (led) {
    case LED_RED:
        return COLOR_RED;
    case LED_YELLOW:
        return COLOR_YELLOW;
    case LED_GREEN:
        return COLOR_GREEN;
    }
    return COLOR_BLACK;
}

void gfx_draw_status(screen_t *screen, const room_state_t *state)
{
    led_color_t led = state_led(state->mode);
    /* White text is hard to read on yellow. */
    uint16_t ink = led == LED_YELLOW ? COLOR_BLACK : COLOR_WHITE;
    const char *number = mode_number(state);

    fill_rect(screen, 0, 0, SCREEN_W, SCREEN_H, led_to_color(led));
    if (number[0] == '\0') {
        draw_text(screen, (SCREEN_H - FONT_CELL_H * TEXT_SCALE) / 2, mode_text(state), TEXT_SCALE,
                  ink);
        return;
    }
    draw_text(screen, NUMBER_Y, number, NUMBER_SCALE, ink);
    /* "3+" already says it all (PDR slide 3 shows it without a word). */
    if (state->mode != MODE_PEOPLE || state->people < PEOPLE_MANY)
        draw_text(screen, WORD_Y, mode_text(state), TEXT_SCALE, ink);
}

/* Blue for cold, green in the middle, red for hot. */
static uint16_t temp_to_color(float temp_c)
{
    float level = (temp_c - MAP_COLD_C) / (MAP_HOT_C - MAP_COLD_C);
    int red, green, blue;

    if (level < 0.0f)
        level = 0.0f;
    if (level > 1.0f)
        level = 1.0f;
    red = (int)(level * 255.0f);
    blue = 255 - red;
    /* Twice the smaller one, so green peaks at 254 in the middle and never passes 255. */
    green = 2 * (red < blue ? red : blue);
    return RGB565(red, green, blue);
}

static void draw_map(screen_t *screen, const frame_t *frame)
{
    for (int row = 0; row < FRAME_ROWS; row++) {
        for (int col = 0; col < FRAME_COLS; col++) {
            fill_rect(screen, MAP_LEFT + col * MAP_SCALE, MAP_TOP + row * MAP_SCALE, MAP_SCALE,
                      MAP_SCALE, temp_to_color(frame->t[row][col]));
        }
    }
}

/* The state in one line, as in the PDR table: "2 PEOPLE", "3+", "CALIBRATING 7", "EMPTY". */
static void state_line(const room_state_t *state, char *line, size_t size)
{
    const char *number = mode_number(state);

    if (state->mode == MODE_PEOPLE && state->people >= PEOPLE_MANY)
        snprintf(line, size, "%s", number);
    else if (state->mode == MODE_PEOPLE)
        snprintf(line, size, "%s %s", number, mode_text(state));
    else if (number[0] != '\0')
        snprintf(line, size, "%s %s", mode_text(state), number);
    else
        snprintf(line, size, "%s", mode_text(state));
}

void gfx_draw_heatmap(screen_t *screen, const frame_t *frame, const detection_t *people,
                      const room_state_t *state)
{
    char line[LINE_MAX];

    fill_rect(screen, 0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
    draw_map(screen, frame);
    for (int i = 0; i < people->count; i++) {
        const blob_t *b = &people->blobs[i];

        draw_box(screen, MAP_LEFT + b->left * MAP_SCALE, MAP_TOP + b->top * MAP_SCALE,
                 (b->right - b->left + 1) * MAP_SCALE, (b->bottom - b->top + 1) * MAP_SCALE,
                 COLOR_WHITE);
    }
    state_line(state, line, sizeof line);
    draw_text(screen, LINE_Y, line, LINE_SCALE, COLOR_WHITE);
}
