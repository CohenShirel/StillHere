/* Simulated camera for the PC: a recording replayed from a file, or a generated empty room. */
#include "camera.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* While a file with this name exists in the current directory, the camera "is unplugged".
 * It lets the SENSOR ERROR path run on the PC; on the Pi the camera is never hot-plugged. */
#define UNPLUG_FILE "sim_camera_off"

#define GENERATED_ROOM_C    22.0f
#define GENERATED_PERIOD_MS 128 /* the real camera gives about 7.8 images per second */
#define MAX_GAP_MS          1000

/* Recording file: this header, then for every frame seq, t_ms and the temperatures. */
struct rec_header {
    char magic[4]; /* "SHRC" */
    uint16_t version, rows, cols, reserved;
};

static FILE *recording; /* NULL: generated frames */
static uint32_t next_seq;
static uint64_t prev_rec_ms; /* recorded time of the previous frame, 0 before the first */

static uint64_t now_ms(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

static void sleep_ms(uint64_t ms)
{
    struct timespec ts = {.tv_sec = (time_t)(ms / 1000u), .tv_nsec = (long)(ms % 1000u) * 1000000L};

    nanosleep(&ts, NULL);
}

static int check_header(void)
{
    struct rec_header h;

    if (fread(&h, sizeof h, 1, recording) != 1 || memcmp(h.magic, "SHRC", 4) != 0 ||
        h.version != 1 || h.rows != FRAME_ROWS || h.cols != FRAME_COLS)
        return -EINVAL;
    return 0;
}

int camera_open(const char *path)
{
    next_seq = 0;
    prev_rec_ms = 0;
    if (access(UNPLUG_FILE, F_OK) == 0)
        return -EIO;
    if (path == NULL)
        return 0;
    recording = fopen(path, "rb");
    if (recording == NULL)
        return -errno;
    if (check_header() < 0) {
        fprintf(stderr, "camera: %s is not a StillHere recording\n", path);
        camera_close();
        return -EINVAL;
    }
    return 0;
}

static void generate_frame(frame_t *out)
{
    for (int row = 0; row < FRAME_ROWS; row++) {
        for (int col = 0; col < FRAME_COLS; col++)
            out->t[row][col] = GENERATED_ROOM_C;
    }
    sleep_ms(GENERATED_PERIOD_MS);
}

/* Reads the next recorded frame and waits as long as the real camera took to produce it.
 * At the end of the file the recording starts again. */
static int replay_frame(frame_t *out)
{
    uint32_t seq;
    uint64_t rec_ms;

    if (fread(&seq, sizeof seq, 1, recording) != 1) {
        if (fseek(recording, (long)sizeof(struct rec_header), SEEK_SET) != 0 ||
            fread(&seq, sizeof seq, 1, recording) != 1)
            return -EIO;
        prev_rec_ms = 0;
    }
    if (fread(&rec_ms, sizeof rec_ms, 1, recording) != 1 ||
        fread(out->t, sizeof out->t, 1, recording) != 1)
        return -EIO;
    if (prev_rec_ms != 0 && rec_ms > prev_rec_ms && rec_ms - prev_rec_ms < MAX_GAP_MS)
        sleep_ms(rec_ms - prev_rec_ms);
    else
        sleep_ms(GENERATED_PERIOD_MS);
    prev_rec_ms = rec_ms;
    return 0;
}

int camera_read_frame(frame_t *out, int timeout_ms)
{
    int rc = 0;

    if (access(UNPLUG_FILE, F_OK) == 0) {
        sleep_ms((uint64_t)timeout_ms);
        return -ETIMEDOUT;
    }
    if (recording == NULL)
        generate_frame(out);
    else
        rc = replay_frame(out);
    if (rc < 0)
        return rc;
    out->seq = next_seq++;
    out->t_ms = now_ms();
    return 0;
}

void camera_close(void)
{
    if (recording != NULL) {
        fclose(recording);
        recording = NULL;
    }
}
