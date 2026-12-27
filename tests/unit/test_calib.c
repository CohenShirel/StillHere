/* Calibration: the background is the average of CALIB_FRAMES frames. */
#include "calib.h"

#include "unity.h"

static calib_t calib;
static frame_t frame;
static background_t background;

static void fill(float temp_c)
{
    for (int row = 0; row < FRAME_ROWS; row++) {
        for (int col = 0; col < FRAME_COLS; col++)
            frame.t[row][col] = temp_c;
    }
}

void setUp(void)
{
    calib_start(&calib);
    background.t[0][0] = -1.0f;
}

void tearDown(void)
{
}

static void test_not_done_before_the_last_frame(void)
{
    fill(20.0f);
    for (int i = 0; i < CALIB_FRAMES - 1; i++)
        TEST_ASSERT_FALSE(calib_add_frame(&calib, &frame, &background));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, background.t[0][0]);
    TEST_ASSERT_TRUE(calib_add_frame(&calib, &frame, &background));
}

static void test_background_is_the_average(void)
{
    for (int i = 0; i < CALIB_FRAMES; i++) {
        fill(i % 2 == 0 ? 20.0f : 22.0f);
        frame.t[3][4] = 30.0f;
        calib_add_frame(&calib, &frame, &background);
    }
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 21.0f, background.t[0][0]);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 21.0f, background.t[FRAME_ROWS - 1][FRAME_COLS - 1]);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 30.0f, background.t[3][4]);
}

static void test_a_new_start_forgets_old_frames(void)
{
    fill(50.0f);
    calib_add_frame(&calib, &frame, &background);
    calib_start(&calib);
    fill(20.0f);
    for (int i = 0; i < CALIB_FRAMES - 1; i++)
        TEST_ASSERT_FALSE(calib_add_frame(&calib, &frame, &background));
    TEST_ASSERT_TRUE(calib_add_frame(&calib, &frame, &background));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 20.0f, background.t[0][0]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_not_done_before_the_last_frame);
    RUN_TEST(test_background_is_the_average);
    RUN_TEST(test_a_new_start_forgets_old_frames);
    return UNITY_END();
}
