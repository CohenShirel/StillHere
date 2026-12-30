/* The state machine, driven with made-up inputs and a made-up clock: no hardware, no waiting. */
#include "state.h"

#include "unity.h"

static state_t st;
static state_inputs_t in;

void setUp(void)
{
    in = (state_inputs_t){.camera_ok = true, .has_background = true};
    state_init(&st, 0, 0);
}

void tearDown(void)
{
}

static room_mode_t step_at(uint64_t now_ms)
{
    state_step(&st, &in, now_ms);
    return st.shown.mode;
}

/* One step with these sensor readings, then the room is quiet again. */
static void detect_at(uint64_t now_ms, int people, bool pir_active)
{
    in.people = people;
    in.pir_active = pir_active;
    state_step(&st, &in, now_ms);
    in.people = 0;
    in.pir_active = false;
}

static void press_key1_at(uint64_t now_ms)
{
    in.key1_pressed = true;
    state_step(&st, &in, now_ms);
    in.key1_pressed = false;
}

static void test_starts_in_warming_up_until_the_time_passes(void)
{
    state_init(&st, 1000, 5000);
    TEST_ASSERT_EQUAL(MODE_WARMING_UP, st.shown.mode);
    TEST_ASSERT_EQUAL(MODE_WARMING_UP, step_at(5999));
    TEST_ASSERT_EQUAL(MODE_EMPTY, step_at(6000));
}

static void test_no_saved_calibration_asks_for_key1(void)
{
    in.has_background = false;
    TEST_ASSERT_EQUAL(MODE_PRESS_KEY1, step_at(0));
}

/* EMPTY is only for a quiet room, so the end of the warm-up goes straight to what is seen. */
static void test_warm_up_ending_with_a_person_shows_the_count(void)
{
    state_init(&st, 0, 5000);
    in.people = 1;
    in.pir_active = true;
    TEST_ASSERT_EQUAL(MODE_WARMING_UP, step_at(4999));
    TEST_ASSERT_EQUAL(MODE_PEOPLE, step_at(5000));
    TEST_ASSERT_EQUAL(1, st.shown.people);
}

static void test_warm_up_without_a_calibration_asks_for_key1(void)
{
    state_init(&st, 0, 5000);
    in.has_background = false;
    in.pir_active = true;
    TEST_ASSERT_EQUAL(MODE_PRESS_KEY1, step_at(5000));
}

/* FR-01 on the first boot: there is no calibration yet and KEY1 starts one. */
static void test_key1_on_the_press_key1_screen_starts_calibration(void)
{
    in.has_background = false;
    step_at(0);
    press_key1_at(1000);
    TEST_ASSERT_EQUAL(MODE_CALIBRATING, st.shown.mode);
    TEST_ASSERT_EQUAL(10, st.shown.countdown_s);
}

static void test_key1_is_ignored_while_warming_up(void)
{
    state_init(&st, 0, 5000);
    press_key1_at(100);
    TEST_ASSERT_EQUAL(MODE_WARMING_UP, st.shown.mode);
}

static void test_key1_starts_a_10_second_countdown(void)
{
    step_at(0);
    press_key1_at(1000);
    TEST_ASSERT_EQUAL(MODE_CALIBRATING, st.shown.mode);
    TEST_ASSERT_EQUAL(10, st.shown.countdown_s);
    step_at(4500);
    TEST_ASSERT_EQUAL(7, st.shown.countdown_s);
    step_at(10999);
    TEST_ASSERT_EQUAL(1, st.shown.countdown_s);
    TEST_ASSERT_FALSE(state_wants_background(&st));
}

/* NFR-05: the background is learned 10 s after KEY1, not before. */
static void test_background_is_wanted_after_the_countdown(void)
{
    step_at(0);
    press_key1_at(1000);
    step_at(11000);
    TEST_ASSERT_EQUAL(MODE_CALIBRATING, st.shown.mode);
    TEST_ASSERT_EQUAL(0, st.shown.countdown_s);
    TEST_ASSERT_TRUE(state_wants_background(&st));
}

static void test_key1_during_calibration_restarts_the_countdown(void)
{
    step_at(0);
    press_key1_at(1000);
    step_at(6000);
    press_key1_at(7000);
    TEST_ASSERT_EQUAL(10, st.shown.countdown_s);
    step_at(16999);
    TEST_ASSERT_FALSE(state_wants_background(&st));
}

static void test_key1_while_learning_restarts_the_countdown(void)
{
    step_at(0);
    press_key1_at(1000);
    step_at(11000);
    TEST_ASSERT_TRUE(state_wants_background(&st));
    press_key1_at(12000);
    TEST_ASSERT_EQUAL(10, st.shown.countdown_s);
    TEST_ASSERT_FALSE(state_wants_background(&st));
}

static void test_learned_background_ends_calibration_in_empty(void)
{
    step_at(0);
    press_key1_at(1000);
    step_at(11000);
    in.background_learned = true;
    TEST_ASSERT_EQUAL(MODE_EMPTY, step_at(15000));
}

/* Whoever pressed KEY1 may still be moving when the background is ready. */
static void test_calibration_ending_with_pir_active_shows_motion(void)
{
    step_at(0);
    press_key1_at(1000);
    step_at(11000);
    in.background_learned = true;
    in.pir_active = true;
    TEST_ASSERT_EQUAL(MODE_MOTION, step_at(15000));
}

static void test_camera_count_is_shown(void)
{
    step_at(0);
    detect_at(100, 2, false);
    TEST_ASSERT_EQUAL(MODE_PEOPLE, st.shown.mode);
    TEST_ASSERT_EQUAL(2, st.shown.people);
}

/* FR-02: three is still a number; four or more are shown as "3+". */
static void test_more_than_three_is_many(void)
{
    step_at(0);
    detect_at(100, 3, false);
    TEST_ASSERT_EQUAL(3, st.shown.people);
    detect_at(200, 4, false);
    TEST_ASSERT_EQUAL(PEOPLE_MANY, st.shown.people);
    detect_at(300, 6, false);
    TEST_ASSERT_EQUAL(PEOPLE_MANY, st.shown.people);
}

/* FR-05: only the PIR detected, so MOTION without a number. */
static void test_pir_alone_shows_motion(void)
{
    step_at(0);
    detect_at(100, 0, true);
    TEST_ASSERT_EQUAL(MODE_MOTION, st.shown.mode);
}

/* Only the camera counts, so its number wins when both sensors detect. */
static void test_person_seen_by_both_sensors_shows_the_count(void)
{
    step_at(0);
    detect_at(100, 1, true);
    TEST_ASSERT_EQUAL(MODE_PEOPLE, st.shown.mode);
    TEST_ASSERT_EQUAL(1, st.shown.people);
}

static void test_count_gone_but_pir_active_shows_motion(void)
{
    step_at(0);
    detect_at(100, 2, false);
    detect_at(200, 0, true);
    TEST_ASSERT_EQUAL(MODE_MOTION, st.shown.mode);
}

static void test_a_lower_count_is_shown_at_once(void)
{
    step_at(0);
    detect_at(100, 2, false);
    detect_at(200, 1, false);
    TEST_ASSERT_EQUAL(1, st.shown.people);
}

/* FR-06, FR-07, NFR-06: the last indication stays for 30 s of quiet, then EMPTY. */
static void test_last_count_is_held_for_30_seconds(void)
{
    step_at(0);
    detect_at(1000, 2, false);
    TEST_ASSERT_EQUAL(MODE_PEOPLE, step_at(1000 + STATE_HOLD_MS - 1));
    TEST_ASSERT_EQUAL(2, st.shown.people);
    TEST_ASSERT_EQUAL(MODE_EMPTY, step_at(1000 + STATE_HOLD_MS));
}

static void test_motion_is_held_for_30_seconds(void)
{
    step_at(0);
    detect_at(1000, 0, true);
    TEST_ASSERT_EQUAL(MODE_MOTION, step_at(1000 + STATE_HOLD_MS - 1));
    TEST_ASSERT_EQUAL(MODE_EMPTY, step_at(1000 + STATE_HOLD_MS));
}

/* FR-08, "second 29": a camera detection just before the hold ends restarts the 30 s. */
static void test_camera_detection_at_second_29_restarts_the_hold(void)
{
    step_at(0);
    detect_at(0, 1, false);
    detect_at(29000, 1, false);
    TEST_ASSERT_EQUAL(MODE_PEOPLE, step_at(58999));
    TEST_ASSERT_EQUAL(MODE_EMPTY, step_at(59000));
}

/* FR-08 with the other sensor: the PIR at second 29 also restarts the 30 s. */
static void test_pir_detection_at_second_29_restarts_the_hold(void)
{
    step_at(0);
    detect_at(0, 1, false);
    detect_at(29000, 0, true);
    TEST_ASSERT_EQUAL(MODE_MOTION, step_at(58999));
    TEST_ASSERT_EQUAL(MODE_EMPTY, step_at(59000));
}

/* FR-10: a person sitting still is seen by the camera alone, and the room is never EMPTY. */
static void test_person_sitting_still_is_never_empty(void)
{
    step_at(0);
    in.people = 1;
    for (uint64_t now_ms = 250; now_ms <= 120000; now_ms += 250)
        TEST_ASSERT_EQUAL(MODE_PEOPLE, step_at(now_ms));
}

static void test_empty_room_stays_empty(void)
{
    step_at(0);
    TEST_ASSERT_EQUAL(MODE_EMPTY, step_at(600000));
}

static void test_key1_while_detecting_starts_a_new_calibration(void)
{
    step_at(0);
    detect_at(100, 1, false);
    press_key1_at(200);
    TEST_ASSERT_EQUAL(MODE_CALIBRATING, st.shown.mode);
}

static void test_camera_failure_shows_sensor_error_from_any_mode(void)
{
    step_at(0);
    detect_at(100, 2, false);
    in.camera_ok = false;
    TEST_ASSERT_EQUAL(MODE_SENSOR_ERROR, step_at(200));
    press_key1_at(300);
    TEST_ASSERT_EQUAL(MODE_SENSOR_ERROR, st.shown.mode);
}

/* The half-learned background is dropped: the camera comes back to the saved one. */
static void test_camera_failure_while_learning_ends_the_calibration(void)
{
    step_at(0);
    press_key1_at(1000);
    step_at(11000);
    in.camera_ok = false;
    TEST_ASSERT_EQUAL(MODE_SENSOR_ERROR, step_at(12000));
    TEST_ASSERT_FALSE(state_wants_background(&st));
    in.camera_ok = true;
    TEST_ASSERT_EQUAL(MODE_EMPTY, step_at(20000));
    TEST_ASSERT_FALSE(state_wants_background(&st));
}

static void test_camera_back_after_losing_power_warms_up_again(void)
{
    step_at(0);
    in.camera_ok = false;
    step_at(1000);
    in.camera_ok = true;
    in.camera_lost_power = true;
    TEST_ASSERT_EQUAL(MODE_WARMING_UP, step_at(5000));
    in.camera_lost_power = false;
    TEST_ASSERT_EQUAL(MODE_WARMING_UP, step_at(5000 + STATE_WARMUP_MS - 1));
    TEST_ASSERT_EQUAL(MODE_EMPTY, step_at(5000 + STATE_WARMUP_MS));
}

static void test_camera_back_with_power_kept_skips_the_warm_up(void)
{
    step_at(0);
    in.camera_ok = false;
    step_at(1000);
    in.camera_ok = true;
    TEST_ASSERT_EQUAL(MODE_EMPTY, step_at(5000));
}

static void test_camera_back_during_the_warm_up_finishes_it(void)
{
    state_init(&st, 0, 60000);
    in.camera_ok = false;
    step_at(10000);
    in.camera_ok = true;
    TEST_ASSERT_EQUAL(MODE_WARMING_UP, step_at(20000));
    TEST_ASSERT_EQUAL(MODE_EMPTY, step_at(60000));
}

static void test_camera_back_without_a_calibration_asks_for_key1(void)
{
    in.has_background = false;
    step_at(0);
    in.camera_ok = false;
    step_at(1000);
    in.camera_ok = true;
    TEST_ASSERT_EQUAL(MODE_PRESS_KEY1, step_at(5000));
}

/* PDR slide 3: the LED colour of every mode. */
static void test_led_colours(void)
{
    TEST_ASSERT_EQUAL(LED_RED, state_led(MODE_WARMING_UP));
    TEST_ASSERT_EQUAL(LED_RED, state_led(MODE_PRESS_KEY1));
    TEST_ASSERT_EQUAL(LED_RED, state_led(MODE_CALIBRATING));
    TEST_ASSERT_EQUAL(LED_YELLOW, state_led(MODE_EMPTY));
    TEST_ASSERT_EQUAL(LED_GREEN, state_led(MODE_MOTION));
    TEST_ASSERT_EQUAL(LED_GREEN, state_led(MODE_PEOPLE));
    TEST_ASSERT_EQUAL(LED_RED, state_led(MODE_SENSOR_ERROR));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_starts_in_warming_up_until_the_time_passes);
    RUN_TEST(test_no_saved_calibration_asks_for_key1);
    RUN_TEST(test_warm_up_ending_with_a_person_shows_the_count);
    RUN_TEST(test_warm_up_without_a_calibration_asks_for_key1);
    RUN_TEST(test_key1_on_the_press_key1_screen_starts_calibration);
    RUN_TEST(test_key1_is_ignored_while_warming_up);
    RUN_TEST(test_key1_starts_a_10_second_countdown);
    RUN_TEST(test_background_is_wanted_after_the_countdown);
    RUN_TEST(test_key1_during_calibration_restarts_the_countdown);
    RUN_TEST(test_key1_while_learning_restarts_the_countdown);
    RUN_TEST(test_learned_background_ends_calibration_in_empty);
    RUN_TEST(test_calibration_ending_with_pir_active_shows_motion);
    RUN_TEST(test_camera_count_is_shown);
    RUN_TEST(test_more_than_three_is_many);
    RUN_TEST(test_pir_alone_shows_motion);
    RUN_TEST(test_person_seen_by_both_sensors_shows_the_count);
    RUN_TEST(test_count_gone_but_pir_active_shows_motion);
    RUN_TEST(test_a_lower_count_is_shown_at_once);
    RUN_TEST(test_last_count_is_held_for_30_seconds);
    RUN_TEST(test_motion_is_held_for_30_seconds);
    RUN_TEST(test_camera_detection_at_second_29_restarts_the_hold);
    RUN_TEST(test_pir_detection_at_second_29_restarts_the_hold);
    RUN_TEST(test_person_sitting_still_is_never_empty);
    RUN_TEST(test_empty_room_stays_empty);
    RUN_TEST(test_key1_while_detecting_starts_a_new_calibration);
    RUN_TEST(test_camera_failure_shows_sensor_error_from_any_mode);
    RUN_TEST(test_camera_failure_while_learning_ends_the_calibration);
    RUN_TEST(test_camera_back_after_losing_power_warms_up_again);
    RUN_TEST(test_camera_back_with_power_kept_skips_the_warm_up);
    RUN_TEST(test_camera_back_during_the_warm_up_finishes_it);
    RUN_TEST(test_camera_back_without_a_calibration_asks_for_key1);
    RUN_TEST(test_led_colours);
    return UNITY_END();
}
