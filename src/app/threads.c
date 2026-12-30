/* The four worker threads and the data they share. */
#include "threads.h"

#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "calib.h"
#include "camera.h"
#include "detect.h"
#include "display.h"
#include "gfx.h"
#include "input.h"
#include "leds.h"
#include "log.h"
#include "state.h"

#define EVENT_QUEUE_SIZE 8
/* main checks each second that every thread moved, so no single wait exceeds 500 ms. */
#define WAKE_MS          250
#define INPUT_TIMEOUT_MS 500
#define FRAME_TIMEOUT_MS 500
#define RETRY_MS         1000
#define RETRY_SLICE_MS   250
#define CAMERA_DEAD_MS   3000 /* then SENSOR ERROR */

/* Published as one set, so the boxes match their frame. */
typedef struct {
    room_state_t state;
    bool heatmap;
    frame_t frame;
    detection_t people;
} view_t;

/* Read and written only with the lock held. */
static struct {
    pthread_mutex_t lock;
    pthread_cond_t work;   /* wakes the decision thread */
    pthread_cond_t redraw; /* wakes the display thread */
    frame_t frame;
    bool frame_is_new;
    bool camera_lost_power;
    uint64_t last_frame_ms;
    event_t events[EVENT_QUEUE_SIZE];
    int event_count;
    view_t view;
    bool view_is_new;
} shared;

/* Used by the decision thread only, so it needs no lock. */
static struct {
    state_t state;
    background_t background;
    bool has_background;
    calib_t calib;
    count_filter_t filter;
    bool pir_active;
    view_t view;
} decision;

typedef struct {
    bool new_frame;
    bool camera_lost_power;
    uint64_t last_frame_ms;
    event_t events[EVENT_QUEUE_SIZE];
    int event_count;
} work_t;

static pthread_t threads[THREAD_COUNT];
static int started;
static const char *camera_path;
static const char *calib_path;
static atomic_bool stop_requested;
static atomic_uint progress[THREAD_COUNT];

static uint64_t now_ms(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

static struct timespec time_after_ms(long ms)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    ts.tv_nsec += ms * 1000000L;
    ts.tv_sec += ts.tv_nsec / 1000000000L;
    ts.tv_nsec %= 1000000000L;
    return ts;
}

static void sleep_ms(long ms)
{
    struct timespec ts = {.tv_sec = ms / 1000, .tv_nsec = (ms % 1000) * 1000000L};

    nanosleep(&ts, NULL);
}

static void publish_frame(const frame_t *frame, bool lost_power)
{
    pthread_mutex_lock(&shared.lock);
    shared.frame = *frame;
    shared.frame_is_new = true;
    if (lost_power)
        shared.camera_lost_power = true;
    shared.last_frame_ms = now_ms();
    pthread_cond_signal(&shared.work);
    pthread_mutex_unlock(&shared.lock);
}

/* Short slices, so the progress counter keeps moving. */
static void wait_before_retry(void)
{
    for (int waited_ms = 0; waited_ms < RETRY_MS; waited_ms += RETRY_SLICE_MS) {
        if (atomic_load(&stop_requested))
            return;
        sleep_ms(RETRY_SLICE_MS);
        atomic_fetch_add(&progress[THREAD_CAMERA], 1);
    }
}

static void *camera_thread(void *arg)
{
    static frame_t frame;
    bool is_open = false;
    bool lost_power = false;

    (void)arg;
    while (!atomic_load(&stop_requested)) {
        atomic_fetch_add(&progress[THREAD_CAMERA], 1);
        if (!is_open) {
            is_open = (camera_open(camera_path, &lost_power) == 0);
            if (!is_open)
                wait_before_retry();
        } else if (camera_read_frame(&frame, FRAME_TIMEOUT_MS) == 0) {
            publish_frame(&frame, lost_power);
            lost_power = false;
        } else {
            /* It may have lost power, so it is set up from the start. */
            camera_close();
            is_open = false;
        }
    }
    camera_close();
    return NULL;
}

static void publish_event(event_t event)
{
    pthread_mutex_lock(&shared.lock);
    /* A full queue means a stuck decision thread, which main detects. */
    if (shared.event_count < EVENT_QUEUE_SIZE)
        shared.events[shared.event_count++] = event;
    pthread_cond_signal(&shared.work);
    pthread_mutex_unlock(&shared.lock);
}

static void *input_thread(void *arg)
{
    (void)arg;
    while (!atomic_load(&stop_requested)) {
        event_t event;
        int rc = input_wait_event(&event, INPUT_TIMEOUT_MS);

        atomic_fetch_add(&progress[THREAD_INPUT], 1);
        if (rc == 1) {
            publish_event(event);
        } else if (rc < 0) {
            fprintf(stderr, "input: %s\n", strerror(-rc));
            sleep_ms(INPUT_TIMEOUT_MS);
        }
    }
    return NULL;
}

/* Wakes at least every WAKE_MS: the 30 s hold must end without any event. */
static void take_work(work_t *work)
{
    struct timespec deadline = time_after_ms(WAKE_MS);
    int rc = 0;

    pthread_mutex_lock(&shared.lock);
    while (!shared.frame_is_new && shared.event_count == 0 && rc == 0)
        rc = pthread_cond_timedwait(&shared.work, &shared.lock, &deadline);
    work->new_frame = shared.frame_is_new;
    if (work->new_frame)
        decision.view.frame = shared.frame;
    shared.frame_is_new = false;
    work->camera_lost_power = shared.camera_lost_power;
    shared.camera_lost_power = false;
    work->last_frame_ms = shared.last_frame_ms;
    work->event_count = shared.event_count;
    memcpy(work->events, shared.events, sizeof work->events);
    shared.event_count = 0;
    pthread_mutex_unlock(&shared.lock);
}

static void apply_event(event_t event, state_inputs_t *in)
{
    switch (event) {
    case EVENT_KEY1:
        in->key1_pressed = true;
        break;
    case EVENT_KEY2:
        decision.view.heatmap = !decision.view.heatmap;
        break;
    case EVENT_PIR_ON:
        decision.pir_active = true;
        /* Even if the PIR went low again before we looked. */
        in->pir_active = true;
        break;
    case EVENT_PIR_OFF:
        decision.pir_active = false;
        break;
    }
}

/* On failure the new background still works until power-off. */
static void save_background(void)
{
    int rc = calib_save(calib_path, &decision.background);

    if (rc < 0)
        fprintf(stderr, "calib: cannot save %s: %s\n", calib_path, strerror(-rc));
}

/* No file is the normal first start. */
static void load_background(void)
{
    int rc = calib_load(calib_path, &decision.background);

    decision.has_background = (rc == 0);
    if (rc < 0 && rc != -ENOENT)
        fprintf(stderr, "calib: cannot use %s: %s\n", calib_path, strerror(-rc));
}

static void process_frame(state_inputs_t *in)
{
    const frame_t *frame = &decision.view.frame;

    decision.view.people.count = 0;
    if (!state_wants_background(&decision.state)) {
        /* Not learning now, so a half-learned background is dropped. */
        calib_start(&decision.calib);
        if (decision.has_background) {
            detect_people(frame, &decision.background, &decision.view.people);
            detect_stable_count(&decision.filter, decision.view.people.count);
        }
    } else if (calib_add_frame(&decision.calib, frame, &decision.background)) {
        decision.has_background = true;
        decision.filter = (count_filter_t){0};
        in->background_learned = true;
        save_background();
    }
}

static void publish_view(void)
{
    pthread_mutex_lock(&shared.lock);
    shared.view = decision.view;
    shared.view_is_new = true;
    pthread_cond_signal(&shared.redraw);
    pthread_mutex_unlock(&shared.lock);
}

static void *decision_thread(void *arg)
{
    (void)arg;
    while (!atomic_load(&stop_requested)) {
        room_mode_t mode_before = decision.state.shown.mode;
        state_inputs_t in = {0};
        work_t work;
        uint64_t now;

        atomic_fetch_add(&progress[THREAD_DECISION], 1);
        take_work(&work);
        now = now_ms();
        for (int i = 0; i < work.event_count; i++)
            apply_event(work.events[i], &in);
        if (work.new_frame)
            process_frame(&in);
        in.camera_ok = (now - work.last_frame_ms < CAMERA_DEAD_MS);
        in.camera_lost_power = work.camera_lost_power;
        in.has_background = decision.has_background;
        in.people = decision.filter.stable;
        in.pir_active = in.pir_active || decision.pir_active;
        state_step(&decision.state, &in, now);
        decision.view.state = decision.state.shown;
        publish_view();
        /* A dead camera sends no frames, but its mode change is logged too. */
        if (work.new_frame || decision.state.shown.mode != mode_before)
            log_frame(now, decision.view.frame.seq, decision.view.people.count, in.pir_active,
                      &decision.state.shown);
    }
    return NULL;
}

static bool take_view(view_t *view)
{
    struct timespec deadline = time_after_ms(WAKE_MS);
    bool is_new;
    int rc = 0;

    pthread_mutex_lock(&shared.lock);
    while (!shared.view_is_new && rc == 0)
        rc = pthread_cond_timedwait(&shared.redraw, &shared.lock, &deadline);
    is_new = shared.view_is_new;
    if (is_new)
        *view = shared.view;
    shared.view_is_new = false;
    pthread_mutex_unlock(&shared.lock);
    return is_new;
}

static bool same_picture(const view_t *a, const view_t *b)
{
    if (a->heatmap != b->heatmap || a->state.mode != b->state.mode ||
        a->state.people != b->state.people || a->state.countdown_s != b->state.countdown_s)
        return false;
    /* The status screen does not show the frame, so a new frame is no new picture there. */
    if (!a->heatmap)
        return true;
    return a->frame.seq == b->frame.seq;
}

/* Runs without the lock: SPI takes tens of ms. */
static void show_view(const view_t *view)
{
    static screen_t screen; /* 115 KB, kept off the stack */
    int rc;

    if (view->heatmap)
        gfx_draw_heatmap(&screen, &view->frame, &view->people, &view->state);
    else
        gfx_draw_status(&screen, &view->state);
    rc = display_show(&screen);
    if (rc < 0)
        fprintf(stderr, "display: %s\n", strerror(-rc));
    rc = leds_set(state_led(view->state.mode));
    if (rc < 0)
        fprintf(stderr, "leds: %s\n", strerror(-rc));
}

static void *display_thread(void *arg)
{
    static view_t view, shown;
    bool anything_shown = false;

    (void)arg;
    while (!atomic_load(&stop_requested)) {
        atomic_fetch_add(&progress[THREAD_DISPLAY], 1);
        if (!take_view(&view))
            continue;
        if (anything_shown && same_picture(&view, &shown))
            continue;
        show_view(&view);
        shown = view;
        anything_shown = true;
    }
    return NULL;
}

static int open_hardware(void)
{
    int rc = display_open();

    if (rc == 0)
        rc = leds_open();
    if (rc == 0)
        rc = input_open();
    if (rc < 0)
        fprintf(stderr, "threads: cannot open the screen, the LEDs or the input: %s\n",
                strerror(-rc));
    return rc;
}

static int init_shared(void)
{
    pthread_condattr_t attr;
    int rc = pthread_condattr_init(&attr);

    if (rc != 0)
        return -rc;
    /* The default is the wall clock, which can jump. */
    rc = pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
    if (rc == 0)
        rc = pthread_cond_init(&shared.work, &attr);
    if (rc == 0)
        rc = pthread_cond_init(&shared.redraw, &attr);
    if (rc == 0)
        rc = pthread_mutex_init(&shared.lock, NULL);
    pthread_condattr_destroy(&attr);
    /* Counted from now, so the camera has 3 s to deliver its first frame. */
    shared.last_frame_ms = now_ms();
    return -rc;
}

int threads_start(const char *camera, const char *calib, uint64_t warmup_left_ms)
{
    static void *(*const bodies[THREAD_COUNT])(void *) = {
        [THREAD_CAMERA] = camera_thread,
        [THREAD_INPUT] = input_thread,
        [THREAD_DECISION] = decision_thread,
        [THREAD_DISPLAY] = display_thread,
    };
    int rc = open_hardware();

    if (rc == 0)
        rc = init_shared();
    if (rc < 0)
        return rc;
    camera_path = camera;
    calib_path = calib;
    load_background();
    state_init(&decision.state, now_ms(), warmup_left_ms);
    for (started = 0; started < THREAD_COUNT; started++) {
        rc = pthread_create(&threads[started], NULL, bodies[started], NULL);
        if (rc != 0) {
            threads_stop();
            return -rc;
        }
    }
    return 0;
}

void threads_progress(unsigned counts[THREAD_COUNT])
{
    for (int i = 0; i < THREAD_COUNT; i++)
        counts[i] = atomic_load(&progress[i]);
}

void threads_stop(void)
{
    atomic_store(&stop_requested, true);
    for (int i = 0; i < started; i++)
        pthread_join(threads[i], NULL);
    started = 0;
    input_close();
    leds_close();
    display_close();
}
