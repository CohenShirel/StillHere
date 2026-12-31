/* Calibration: the average of CALIB_FRAMES frames, and the file that keeps it. */
#include "calib.h"

#include <errno.h>
#include <stdio.h>
#include <unistd.h>

#include "unity.h"

/* The tests run from the top of the repository, where build/ always exists. */
#define TEST_FILE "build/test_calib.bin"
#define TEST_TMP  TEST_FILE ".tmp"
#define FILE_SIZE (4 + 4 + FRAME_ROWS * FRAME_COLS * 4 + 4)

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
    remove(TEST_FILE);
    remove(TEST_TMP);
}

static void fill_background(background_t *bg, float temp_c)
{
    for (int row = 0; row < FRAME_ROWS; row++) {
        for (int col = 0; col < FRAME_COLS; col++)
            bg->t[row][col] = temp_c + (float)col * 0.1f;
    }
}

/* Rewrites the test file with its first len bytes only, after changing one byte. */
static void damage_file(long len, long flip_at)
{
    unsigned char bytes[FILE_SIZE];
    FILE *f = fopen(TEST_FILE, "rb");

    TEST_ASSERT_NOT_NULL(f);
    TEST_ASSERT_GREATER_OR_EQUAL(len, (long)fread(bytes, 1, sizeof bytes, f));
    fclose(f);
    if (flip_at >= 0)
        bytes[flip_at] ^= 0x01;
    f = fopen(TEST_FILE, "wb");
    TEST_ASSERT_NOT_NULL(f);
    TEST_ASSERT_EQUAL(len, (long)fwrite(bytes, 1, (size_t)len, f));
    fclose(f);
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

static void test_saved_background_loads_back(void)
{
    background_t saved, loaded;

    fill_background(&saved, 21.0f);
    TEST_ASSERT_EQUAL(0, calib_save(TEST_FILE, &saved));
    TEST_ASSERT_EQUAL(0, calib_load(TEST_FILE, &loaded));
    TEST_ASSERT_EQUAL_FLOAT_ARRAY(&saved.t[0][0], &loaded.t[0][0], FRAME_ROWS * FRAME_COLS);
    TEST_ASSERT_NOT_EQUAL(0, access(TEST_TMP, F_OK));
}

static void test_no_file_is_reported_as_missing(void)
{
    background_t loaded;

    TEST_ASSERT_EQUAL(-ENOENT, calib_load(TEST_FILE, &loaded));
}

static void test_file_cut_short_is_refused(void)
{
    background_t saved, loaded = {.t = {{-5.0f}}};

    fill_background(&saved, 21.0f);
    TEST_ASSERT_EQUAL(0, calib_save(TEST_FILE, &saved));
    damage_file(FILE_SIZE / 2, -1);
    TEST_ASSERT_EQUAL(-EINVAL, calib_load(TEST_FILE, &loaded));
    TEST_ASSERT_EQUAL_FLOAT(-5.0f, loaded.t[0][0]);
    damage_file(0, -1);
    TEST_ASSERT_EQUAL(-EINVAL, calib_load(TEST_FILE, &loaded));
}

static void test_one_changed_bit_is_refused(void)
{
    background_t saved, loaded;

    fill_background(&saved, 21.0f);
    TEST_ASSERT_EQUAL(0, calib_save(TEST_FILE, &saved));
    damage_file(FILE_SIZE, 1000);
    TEST_ASSERT_EQUAL(-EINVAL, calib_load(TEST_FILE, &loaded));
}

/* The checksum of a file of zeros is zero as well: the magic and the version refuse it. */
static void test_file_of_zeros_is_refused(void)
{
    static const unsigned char zeros[FILE_SIZE] = {0};
    background_t loaded;
    FILE *f = fopen(TEST_FILE, "wb");

    TEST_ASSERT_NOT_NULL(f);
    TEST_ASSERT_EQUAL(FILE_SIZE, (long)fwrite(zeros, 1, sizeof zeros, f));
    fclose(f);
    TEST_ASSERT_EQUAL(-EINVAL, calib_load(TEST_FILE, &loaded));
}

/* A power cut during a save leaves a half-written .tmp file and the old file untouched. */
static void test_power_cut_during_save_keeps_the_old_file(void)
{
    background_t old_bg, new_bg, loaded;
    FILE *half;

    fill_background(&old_bg, 21.0f);
    fill_background(&new_bg, 25.0f);
    TEST_ASSERT_EQUAL(0, calib_save(TEST_FILE, &old_bg));
    half = fopen(TEST_TMP, "wb");
    TEST_ASSERT_NOT_NULL(half);
    fwrite(&new_bg, 1, 100, half);
    fclose(half);
    TEST_ASSERT_EQUAL(0, calib_load(TEST_FILE, &loaded));
    TEST_ASSERT_EQUAL_FLOAT(old_bg.t[0][5], loaded.t[0][5]);
    TEST_ASSERT_EQUAL(0, calib_save(TEST_FILE, &new_bg));
    TEST_ASSERT_EQUAL(0, calib_load(TEST_FILE, &loaded));
    TEST_ASSERT_EQUAL_FLOAT(new_bg.t[0][5], loaded.t[0][5]);
}

static void test_save_to_a_missing_directory_fails(void)
{
    background_t saved;

    fill_background(&saved, 21.0f);
    TEST_ASSERT_EQUAL(-ENOENT, calib_save("build/no_such_dir/calib.bin", &saved));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_not_done_before_the_last_frame);
    RUN_TEST(test_background_is_the_average);
    RUN_TEST(test_a_new_start_forgets_old_frames);
    RUN_TEST(test_saved_background_loads_back);
    RUN_TEST(test_no_file_is_reported_as_missing);
    RUN_TEST(test_file_cut_short_is_refused);
    RUN_TEST(test_one_changed_bit_is_refused);
    RUN_TEST(test_file_of_zeros_is_refused);
    RUN_TEST(test_power_cut_during_save_keeps_the_old_file);
    RUN_TEST(test_save_to_a_missing_directory_fails);
    return UNITY_END();
}
