/* People detection: frame minus the empty room, minus the room's drift, threshold, blobs. */
#include "detect.h"

#include <stdbool.h>

#define PIXELS (FRAME_ROWS * FRAME_COLS)

/* Measured on the recordings of 23.12: the noise of one pixel is 0.56 °C, so 2.0 is 3.6 times
 * the noise. A sitting person was 8-10 °C above the background; 1.5 gave false counts. */
#define THRESHOLD_C 2.0f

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

static void find_warm(const frame_t *frame, const background_t *background,
                      bool warm[FRAME_ROWS][FRAME_COLS])
{
    float diff[PIXELS];
    float drift;

    for (int i = 0; i < PIXELS; i++) {
        int row = i / FRAME_COLS, col = i % FRAME_COLS;

        diff[i] = frame->t[row][col] - background->t[row][col];
    }
    drift = median(diff);
    for (int i = 0; i < PIXELS; i++)
        warm[i / FRAME_COLS][i % FRAME_COLS] = diff[i] - drift > THRESHOLD_C;
}

static void add_pixel(blob_t *blob, int row, int col)
{
    blob->size++;
    if (row < blob->top)
        blob->top = row;
    if (row > blob->bottom)
        blob->bottom = row;
    if (col < blob->left)
        blob->left = col;
    if (col > blob->right)
        blob->right = col;
}

/* Collects the warm pixels that touch (row, col), also diagonally: a person far away is
 * thin, and a diagonal neck must not split them in two. Every pixel is cleared when it is
 * put on the list, so it is listed once and the list can never hold more than PIXELS. */
static void grow_blob(bool warm[FRAME_ROWS][FRAME_COLS], int row, int col, blob_t *blob)
{
    int todo[PIXELS];
    int n = 0;

    *blob = (blob_t){.top = row, .left = col, .bottom = row, .right = col};
    warm[row][col] = false;
    todo[n++] = row * FRAME_COLS + col;
    while (n > 0) {
        int pos = todo[--n];
        int r = pos / FRAME_COLS, c = pos % FRAME_COLS;

        add_pixel(blob, r, c);
        for (int nr = r - 1; nr <= r + 1; nr++) {
            for (int nc = c - 1; nc <= c + 1; nc++) {
                if (nr < 0 || nr >= FRAME_ROWS || nc < 0 || nc >= FRAME_COLS || !warm[nr][nc])
                    continue;
                warm[nr][nc] = false;
                todo[n++] = nr * FRAME_COLS + nc;
            }
        }
    }
}

void detect_people(const frame_t *frame, const background_t *background, detection_t *out)
{
    bool warm[FRAME_ROWS][FRAME_COLS];

    find_warm(frame, background, warm);
    out->count = 0;
    for (int row = 0; row < FRAME_ROWS; row++) {
        for (int col = 0; col < FRAME_COLS; col++) {
            blob_t blob;

            if (!warm[row][col])
                continue;
            grow_blob(warm, row, col, &blob);
            if (blob.size >= MIN_BLOB_PIXELS && out->count < DETECT_MAX_BLOBS)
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
