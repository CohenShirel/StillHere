/* Finds the people in a frame: what is warmer than the empty room, grouped into blobs. */
#include "detect.h"

#include <stdbool.h>

#define PIXELS (FRAME_ROWS * FRAME_COLS)

/* 3.6 times the noise of one pixel (0.56 °C). */
#define THRESHOLD_C 2.0f

/* Lukewarm chairs peaked at 2.2 to 4.5 °C, most below 4; people at 4 m at 5.0 or more. */
#define MIN_PEAK_C 4.0f

/* Noise made blobs of 2 pixels at most (once 6); a person at 4 m covers about 35. */
#define MIN_BLOB_PIXELS 6

/* About half a second at 7.8 images a second. */
#define STABLE_FRAMES 4

/* Not qsort(): it calls malloc for an array this size. */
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

/* The median difference is how much the whole room drifted since calibration. */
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

/* Clears the pixel, so it is taken only once. */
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

/* Diagonal neighbours count too: a distant person is thin. */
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
