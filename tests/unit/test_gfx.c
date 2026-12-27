/* The drawing engine: checks a few pixels of each screen. */
#include "gfx.h"

#include <string.h>

#include "unity.h"

#define WHITE         0xFFFFu
#define RED_BITS(p)   ((p) >> 11)
#define GREEN_BITS(p) (((p) >> 5) & 0x3Fu)
#define BLUE_BITS(p)  ((p) & 0x1Fu)

/* Where the heat map puts camera pixel (row, col): 7x7 squares, 8 pixels from the left edge. */
#define MAP_X(col) (8 + (col) * 7)
#define MAP_Y(row) ((row) * 7)

static screen_t screen;

void setUp(void)
{
    memset(&screen, 0, sizeof screen);
}

void tearDown(void)
{
}

static uint16_t status_corner(room_mode_t mode)
{
    room_state_t state = {.mode = mode};

    gfx_draw_status(&screen, &state);
    return screen.px[0][0];
}

/* FR-09 on the screen: the background of the status screen follows the LED colour. */
static void test_status_background_has_three_colours(void)
{
    uint16_t red = status_corner(MODE_SENSOR_ERROR);
    uint16_t yellow = status_corner(MODE_EMPTY);
    uint16_t green = status_corner(MODE_PEOPLE);

    TEST_ASSERT_NOT_EQUAL(red, yellow);
    TEST_ASSERT_NOT_EQUAL(yellow, green);
    TEST_ASSERT_NOT_EQUAL(green, red);
    TEST_ASSERT_EQUAL_HEX16(red, status_corner(MODE_WARMING_UP));
    TEST_ASSERT_EQUAL_HEX16(green, status_corner(MODE_MOTION));
}

static void test_status_screen_has_text(void)
{
    uint16_t background = status_corner(MODE_EMPTY);
    int ink_pixels = 0;

    for (int row = 0; row < SCREEN_H; row++) {
        for (int col = 0; col < SCREEN_W; col++) {
            if (screen.px[row][col] != background)
                ink_pixels++;
        }
    }
    TEST_ASSERT_GREATER_THAN(0, ink_pixels);
}

static void test_hot_pixel_is_redder_than_cold_pixel(void)
{
    static frame_t frame;
    detection_t nobody = {0};
    room_state_t state = {.mode = MODE_EMPTY};
    uint16_t cold, hot;

    for (int row = 0; row < FRAME_ROWS; row++) {
        for (int col = 0; col < FRAME_COLS; col++)
            frame.t[row][col] = 20.0f;
    }
    frame.t[5][9] = 34.0f;
    gfx_draw_heatmap(&screen, &frame, &nobody, &state);
    cold = screen.px[MAP_Y(0)][MAP_X(0)];
    hot = screen.px[MAP_Y(5)][MAP_X(9)];
    TEST_ASSERT_GREATER_THAN(RED_BITS(cold), RED_BITS(hot));
    TEST_ASSERT_LESS_THAN(BLUE_BITS(cold), BLUE_BITS(hot));
}

/* Exactly the middle of the colour range once overflowed the green bits into red. */
static void test_middle_of_the_range_is_green(void)
{
    static frame_t frame;
    detection_t nobody = {0};
    room_state_t state = {.mode = MODE_EMPTY};
    uint16_t middle;

    for (int row = 0; row < FRAME_ROWS; row++) {
        for (int col = 0; col < FRAME_COLS; col++)
            frame.t[row][col] = 26.0f;
    }
    gfx_draw_heatmap(&screen, &frame, &nobody, &state);
    middle = screen.px[MAP_Y(3)][MAP_X(3)];
    TEST_ASSERT_GREATER_THAN(2 * RED_BITS(middle), GREEN_BITS(middle));
}

/* FR-04: a box is drawn around every blob. */
static void test_box_is_drawn_around_a_blob(void)
{
    static frame_t frame;
    detection_t one = {.count = 1, .blobs = {{.top = 2, .left = 3, .bottom = 5, .right = 6}}};
    room_state_t state = {.mode = MODE_PEOPLE, .people = 1};

    gfx_draw_heatmap(&screen, &frame, &one, &state);
    TEST_ASSERT_EQUAL_HEX16(WHITE, screen.px[MAP_Y(2)][MAP_X(3)]);
    TEST_ASSERT_EQUAL_HEX16(WHITE, screen.px[MAP_Y(6) - 1][MAP_X(7) - 1]);
    TEST_ASSERT_NOT_EQUAL(WHITE, screen.px[MAP_Y(4)][MAP_X(5)]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_status_background_has_three_colours);
    RUN_TEST(test_status_screen_has_text);
    RUN_TEST(test_hot_pixel_is_redder_than_cold_pixel);
    RUN_TEST(test_middle_of_the_range_is_green);
    RUN_TEST(test_box_is_drawn_around_a_blob);
    return UNITY_END();
}
