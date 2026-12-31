/* Detection on made-up frames: a 20 °C room with warm rectangles for people. */
#include "detect.h"

#include "unity.h"

#define ROOM_C   20.0f
#define PERSON_C 28.0f

static background_t background;
static frame_t frame;
static detection_t found;

static void fill(float temp_c)
{
    for (int row = 0; row < FRAME_ROWS; row++) {
        for (int col = 0; col < FRAME_COLS; col++)
            frame.t[row][col] = temp_c;
    }
}

static void put_rect(int top, int left, int rows, int cols, float temp_c)
{
    for (int row = top; row < top + rows; row++) {
        for (int col = left; col < left + cols; col++)
            frame.t[row][col] = temp_c;
    }
}

void setUp(void)
{
    fill(ROOM_C);
    for (int row = 0; row < FRAME_ROWS; row++) {
        for (int col = 0; col < FRAME_COLS; col++)
            background.t[row][col] = ROOM_C;
    }
}

void tearDown(void)
{
}

static int count_people(void)
{
    detect_people(&frame, &background, &found);
    return found.count;
}

static void test_empty_room_has_nobody(void)
{
    TEST_ASSERT_EQUAL(0, count_people());
}

static void test_one_person_with_its_box(void)
{
    put_rect(5, 10, 6, 3, PERSON_C);
    TEST_ASSERT_EQUAL(1, count_people());
    TEST_ASSERT_EQUAL(5, found.blobs[0].top);
    TEST_ASSERT_EQUAL(10, found.blobs[0].left);
    TEST_ASSERT_EQUAL(10, found.blobs[0].bottom);
    TEST_ASSERT_EQUAL(12, found.blobs[0].right);
    TEST_ASSERT_EQUAL(18, found.blobs[0].size);
}

/* FR-11, FR-12, FR-02: separate people are counted one by one. */
static void test_two_three_and_four_people(void)
{
    put_rect(5, 2, 6, 3, PERSON_C);
    put_rect(5, 9, 6, 3, PERSON_C);
    TEST_ASSERT_EQUAL(2, count_people());
    put_rect(5, 16, 6, 3, PERSON_C);
    TEST_ASSERT_EQUAL(3, count_people());
    put_rect(5, 23, 6, 3, PERSON_C);
    TEST_ASSERT_EQUAL(4, count_people());
}

static void test_blob_smaller_than_a_person_is_ignored(void)
{
    put_rect(3, 3, 1, 5, PERSON_C);
    TEST_ASSERT_EQUAL(0, count_people());
    put_rect(3, 3, 1, 6, PERSON_C);
    TEST_ASSERT_EQUAL(1, count_people());
}

static void test_pixels_touching_diagonally_are_one_blob(void)
{
    put_rect(2, 2, 2, 2, PERSON_C);
    put_rect(4, 4, 2, 2, PERSON_C);
    TEST_ASSERT_EQUAL(1, count_people());
    TEST_ASSERT_EQUAL(8, found.blobs[0].size);
}

/* The last pixel of a row and the first pixel of the next row are not neighbours. */
static void test_blobs_at_opposite_edges_are_two_people(void)
{
    put_rect(5, FRAME_COLS - 3, 6, 3, PERSON_C);
    put_rect(11, 0, 6, 3, PERSON_C);
    TEST_ASSERT_EQUAL(2, count_people());
    TEST_ASSERT_EQUAL(FRAME_COLS - 1, found.blobs[0].right);
    TEST_ASSERT_EQUAL(0, found.blobs[1].left);
}

/* Only pixels more than 2 °C above the room belong to a person's blob. */
static void test_warmth_below_the_threshold_is_not_in_the_blob(void)
{
    put_rect(4, 9, 8, 5, ROOM_C + 1.5f);
    TEST_ASSERT_EQUAL(0, count_people());
    put_rect(5, 10, 6, 3, PERSON_C);
    TEST_ASSERT_EQUAL(1, count_people());
    TEST_ASSERT_EQUAL(18, found.blobs[0].size);
}

/* FR-07: a chair that is still lukewarm after someone left must not keep the room occupied. */
static void test_a_lukewarm_chair_is_not_a_person(void)
{
    put_rect(5, 10, 6, 3, ROOM_C + 3.5f);
    TEST_ASSERT_EQUAL(0, count_people());
    put_rect(5, 20, 6, 3, PERSON_C);
    TEST_ASSERT_EQUAL(1, count_people());
    TEST_ASSERT_EQUAL(20, found.blobs[0].left);
}

/* Clothes are cooler than the face: one hot pixel is enough for the whole blob. */
static void test_one_hot_pixel_makes_the_blob_a_person(void)
{
    put_rect(5, 10, 6, 3, ROOM_C + 2.5f);
    TEST_ASSERT_EQUAL(0, count_people());
    put_rect(5, 11, 1, 1, ROOM_C + 4.5f);
    TEST_ASSERT_EQUAL(1, count_people());
    TEST_ASSERT_EQUAL(18, found.blobs[0].size);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 4.5f, found.blobs[0].peak_c);
}

/* The whole room warmed by 3 °C since calibration: still nobody, and a person still counts. */
static void test_room_drift_is_not_a_person(void)
{
    fill(ROOM_C + 3.0f);
    TEST_ASSERT_EQUAL(0, count_people());
    put_rect(5, 10, 6, 3, PERSON_C + 3.0f);
    TEST_ASSERT_EQUAL(1, count_people());
}

static void test_a_colder_spot_is_not_a_person(void)
{
    put_rect(5, 10, 6, 3, ROOM_C - 6.0f);
    TEST_ASSERT_EQUAL(0, count_people());
}

static void test_more_blobs_than_the_list_holds(void)
{
    for (int i = 0; i < DETECT_MAX_BLOBS + 2; i++)
        put_rect(2 * (i % 2) * 5, 3 * i, 6, 2, PERSON_C);
    TEST_ASSERT_EQUAL(DETECT_MAX_BLOBS, count_people());
}

static void test_count_changes_after_four_frames_in_a_row(void)
{
    count_filter_t filter = {0};

    TEST_ASSERT_EQUAL(0, detect_stable_count(&filter, 1));
    TEST_ASSERT_EQUAL(0, detect_stable_count(&filter, 1));
    TEST_ASSERT_EQUAL(0, detect_stable_count(&filter, 1));
    TEST_ASSERT_EQUAL(1, detect_stable_count(&filter, 1));
}

static void test_one_odd_frame_does_not_change_the_count(void)
{
    count_filter_t filter = {.stable = 1};

    TEST_ASSERT_EQUAL(1, detect_stable_count(&filter, 2));
    TEST_ASSERT_EQUAL(1, detect_stable_count(&filter, 1));
    TEST_ASSERT_EQUAL(1, detect_stable_count(&filter, 2));
    TEST_ASSERT_EQUAL(1, detect_stable_count(&filter, 2));
    TEST_ASSERT_EQUAL(1, detect_stable_count(&filter, 2));
    TEST_ASSERT_EQUAL(1, detect_stable_count(&filter, 1));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_empty_room_has_nobody);
    RUN_TEST(test_one_person_with_its_box);
    RUN_TEST(test_two_three_and_four_people);
    RUN_TEST(test_blob_smaller_than_a_person_is_ignored);
    RUN_TEST(test_pixels_touching_diagonally_are_one_blob);
    RUN_TEST(test_blobs_at_opposite_edges_are_two_people);
    RUN_TEST(test_warmth_below_the_threshold_is_not_in_the_blob);
    RUN_TEST(test_a_lukewarm_chair_is_not_a_person);
    RUN_TEST(test_one_hot_pixel_makes_the_blob_a_person);
    RUN_TEST(test_room_drift_is_not_a_person);
    RUN_TEST(test_a_colder_spot_is_not_a_person);
    RUN_TEST(test_more_blobs_than_the_list_holds);
    RUN_TEST(test_count_changes_after_four_frames_in_a_row);
    RUN_TEST(test_one_odd_frame_does_not_change_the_count);
    return UNITY_END();
}
