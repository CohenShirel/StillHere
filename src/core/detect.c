/* People detection: frame minus the empty room, minus the room's drift, threshold, blobs. */
#include "detect.h"

#include <stdbool.h>

#define PIXELS (FRAME_ROWS * FRAME_COLS)

/* Measured on the recordings of 23.12: the noise of one pixel is 0.56 °C, so 2.0 is 3.6 times
 * the noise. A sitting person was 8-10 °C above the background; 1.5 gave false counts. */
#define THRESHOLD_C 2.0f

/* A chair someone just left is also warm. On the recordings of 29.12 a lukewarm chair peaked
 * at 2.2-4.5 °C above the room and people at 4 m, whole in the picture, at 5.0 or more.
 * A chair right after a long sit is as hot as a person and still counts. */
#define MIN_PEAK_C 4.0f

/* Noise made blobs of 3 pixels at most; a person at 2.5 m was 70 pixels or more. */
#define MIN_BLOB_PIXELS 6

/* About half a second at 7.8 frames per second. */
#define STABLE_FRAMES 4

/* The middle value. People cover a minority of the pixels, so the median of
 * (frame - background) is how much the whole room warmed or cooled since calibration.
 * A plain insertion sort on a copy: glibc's qsort calls malloc for an array this size,
 * and nothing here may allocate once the app runs. */
static float median(const float *values)
{
    float sorted[PIXELS];

    for (int i = 0; i < PIXELS; i++) {
        int at = i;

        while (at > 0 && sorted[at - 1] > values[i]) {
            sorted[at] = sorted[at - 1];
            at--;
        }
        sorted[at] = values[i];
    }
    return sorted[PIXELS / 2];
}

/* How much warmer each pixel is than in the empty room, without the room's own drift. */
static void subtract_room(const frame_t *frame, const background_t *background,
                          float above[FRAME_ROWS][FRAME_COLS])
{
    float diff[PIXELS];
    float drift;

    for (int i = 0; i < PIXELS; i++) {
        int row = i / FRAME_COLS, col = i % FRAME_COLS;

        diff[i] = frame->t[row][col] - background->t[row][col];
    }
    drift = median(diff);
    for (int i = 0; i < PIXELS; i++)
        above[i / FRAME_COLS][i % FRAME_COLS] = diff[i] - drift;
}

/* Moves one warm pixel into the blob, and clears it so it is never taken twice. */
static void take_pixel(float above[FRAME_ROWS][FRAME_COLS], int row, int col, blob_t *blob)
{
    blob->size++;
    if (above[row][col] > blob->peak_c)
        blob->peak_c = above[row][col];
    if (row < blob->top)
        blob->top = row;
    if (row > blob->bottom)
        blob->bottom = row;
    if (col < blob->left)
        blob->left = col;
    if (col > blob->right)
        blob->right = col;
    above[row][col] = 0.0f;
}

/* Collects the warm pixels that touch (row, col), also diagonally: a person far away is
 * thin, and a diagonal neck must not split them in two. Every pixel is cleared when it is
 * put on the list, so it is listed once and the list can never hold more than PIXELS. */
static void grow_blob(float above[FRAME_ROWS][FRAME_COLS], int row, int col, blob_t *blob)
{
    int todo[PIXELS];
    int n = 0;

    *blob = (blob_t){.top = row, .left = col, .bottom = row, .right = col};
    take_pixel(above, row, col, blob);
    todo[n++] = row * FRAME_COLS + col;
    while (n > 0) {
        int pos = todo[--n];
        int r = pos / FRAME_COLS, c = pos % FRAME_COLS;

        for (int nr = r - 1; nr <= r + 1; nr++) {
            for (int nc = c - 1; nc <= c + 1; nc++) {
                if (nr < 0 || nr >= FRAME_ROWS || nc < 0 || nc >= FRAME_COLS ||
                    above[nr][nc] <= THRESHOLD_C)
                    continue;
                take_pixel(above, nr, nc, blob);
                todo[n++] = nr * FRAME_COLS + nc;
            }
        }
    }
}

static bool is_person(const blob_t *blob)
{
    return blob->size >= MIN_BLOB_PIXELS && blob->peak_c >= MIN_PEAK_C;
}

void detect_people(const frame_t *frame, const background_t *background, detection_t *out)
{
    float above[FRAME_ROWS][FRAME_COLS];

    subtract_room(frame, background, above);
    out->count = 0;
    for (int row = 0; row < FRAME_ROWS; row++) {
        for (int col = 0; col < FRAME_COLS; col++) {
            blob_t blob;

            if (above[row][col] <= THRESHOLD_C)
                continue;
            grow_blob(above, row, col, &blob);
            if (is_person(&blob) && out->count < DETECT_MAX_BLOBS)
                out->blobs[out->count++] = blob;
        }
    }
}

int detect_stable_count(count_filter_t *filter, int count)
{
    if (count == filter->stable) {
        filter->repeats = 0;
        return filter->stable;
    }
    if (count != filter->candidate) {
        filter->candidate = count;
        filter->repeats = 0;
    }
    filter->repeats++;
    if (filter->repeats >= STABLE_FRAMES) {
        filter->stable = count;
        filter->repeats = 0;
    }
    return filter->stable;
}
