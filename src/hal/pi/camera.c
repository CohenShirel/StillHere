/* MLX90640 thermal camera over I2C: waits for the sensor, reads both subpages, converts to °C. */
#include "camera.h"

#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#include "MLX90640_I2C_Driver.h"
#include "mlx_i2c.h"

#define MLX_ADDR 0x33 /* factory default I2C address */

/* Control register bits 9:7 = 0b101: a new subpage every 62.5 ms, a full image every 125 ms.
 * Measured: 8 Hz gives 3.92 images per second, below the 4 that NFR-04 asks for. */
#define DEFAULT_BUS      "/dev/i2c-1"
#define MLX_REFRESH_16HZ 0x05
#define MLX_CHESS_MODE   1

#define EMISSIVITY 0.95f /* skin and most indoor surfaces */
/* Reflected temperature = sensor temperature - 8 °C: the Melexis value for a sensor in open air. */
#define TA_SHIFT_C 8.0f

/* Measurement range of the camera (datasheet, first page). Anything outside is a corrupted read. */
#define TEMP_MIN_C (-40.0f)
#define TEMP_MAX_C 300.0f

#define POLL_SLEEP_MS 5

#define SUBPAGES_PER_IMAGE 2
/* After power-on the camera still measures at its default 2 Hz, and the new rate starts only
 * after the subpage in progress (datasheet 12.2.1): up to 500 ms, then 63 ms for the second.
 * Kept well under the supervisor's 3 s of patience, because the camera thread's progress
 * counter stands still during this wait. */
#define FIRST_IMAGE_TIMEOUT_MS 1000

#define PIXELS (FRAME_ROWS * FRAME_COLS)

static paramsMLX90640 params;
static uint16_t raw_words[834]; /* 832 data words + control register + subpage number */
static float temps_c[PIXELS];
static uint32_t next_seq;

static uint64_t now_ms(void)
{
    struct timespec ts;

    /* Cannot fail for CLOCK_MONOTONIC with a valid pointer (clock_gettime(2)). */
    (void)clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

static void sleep_ms(long ms)
{
    struct timespec ts = {.tv_sec = 0, .tv_nsec = ms * 1000000L};

    /* A signal only makes this one sleep shorter; the caller checks its deadline anyway. */
    (void)nanosleep(&ts, NULL);
}

/* The per-device calibration constants live in the camera's EEPROM. Read once, never written. */
static int load_calibration(void)
{
    static uint16_t eeprom[MLX90640_EEPROM_DUMP_NUM];
    int rc = MLX90640_DumpEE(MLX_ADDR, eeprom);

    if (rc == MLX90640_NO_ERROR)
        rc = MLX90640_ExtractParameters(eeprom, &params);
    if (rc != MLX90640_NO_ERROR) {
        fprintf(stderr, "camera: reading calibration data failed (melexis error %d)\n", rc);
        return -EIO;
    }
    return 0;
}

/* The refresh rate is read back because a write that got lost would only show up later,
 * as frames arriving at the wrong rate. */
static int configure(void)
{
    if (MLX90640_SetChessMode(MLX_ADDR) != MLX90640_NO_ERROR ||
        MLX90640_SetRefreshRate(MLX_ADDR, MLX_REFRESH_16HZ) != MLX90640_NO_ERROR ||
        MLX90640_GetRefreshRate(MLX_ADDR) != MLX_REFRESH_16HZ) {
        fprintf(stderr, "camera: setting chess mode and 16 Hz failed\n");
        return -EIO;
    }
    return 0;
}

/* The library's own wait loop has no timeout and no sleep, so the waiting is done here and
 * the library is called only once the new-data bit is set. */
static int wait_new_data(uint64_t deadline_ms)
{
    uint16_t status;

    for (;;) {
        if (MLX90640_I2CRead(MLX_ADDR, MLX90640_STATUS_REG, 1, &status) != MLX90640_NO_ERROR)
            return -EIO;
        if (MLX90640_GET_DATA_READY(status) != 0)
            return 0;
        if (now_ms() >= deadline_ms)
            return -ETIMEDOUT;
        sleep_ms(POLL_SLEEP_MS);
    }
}

static int clear_new_data(void)
{
    if (MLX90640_I2CWrite(MLX_ADDR, MLX90640_STATUS_REG, MLX90640_INIT_STATUS_VALUE) !=
        MLX90640_NO_ERROR)
        return -EIO;
    return 0;
}

/* The first image after a refresh-rate change is corrupted (measured: -91 °C and NaN).
 * The new-data flag is cleared first, so what we skip is measured at the new rate and is not
 * an old subpage that was already waiting. */
static int skip_first_image(void)
{
    uint64_t deadline_ms = now_ms() + FIRST_IMAGE_TIMEOUT_MS;
    int rc = clear_new_data();

    for (int i = 0; i < SUBPAGES_PER_IMAGE && rc == 0; i++) {
        rc = wait_new_data(deadline_ms);
        if (rc == 0)
            rc = clear_new_data();
    }
    if (rc < 0)
        fprintf(stderr, "camera: no first image after setting the refresh rate\n");
    return rc;
}

int camera_open(const char *path)
{
    int rc = mlx_i2c_open(path != NULL ? path : DEFAULT_BUS);

    if (rc < 0)
        return rc;
    rc = load_calibration();
    if (rc == 0)
        rc = configure();
    if (rc == 0)
        rc = skip_first_image();
    if (rc < 0)
        mlx_i2c_close();
    next_seq = 0;
    return rc;
}

/* Reads the subpage that is ready and updates its half of temps_c (chess pattern).
 * Returns the subpage number, 0 or 1, or -EIO. */
static int read_subpage(void)
{
    int subpage = MLX90640_GetFrameData(MLX_ADDR, raw_words);
    float sensor_c;

    if (subpage < 0) {
        fprintf(stderr, "camera: frame read failed (melexis error %d)\n", subpage);
        return -EIO;
    }
    sensor_c = MLX90640_GetTa(raw_words, &params);
    MLX90640_CalculateTo(raw_words, &params, EMISSIVITY, sensor_c - TA_SHIFT_C, temps_c);
    MLX90640_BadPixelsCorrection(params.brokenPixels, temps_c, MLX_CHESS_MODE, &params);
    MLX90640_BadPixelsCorrection(params.outlierPixels, temps_c, MLX_CHESS_MODE, &params);
    return subpage;
}

/* I2C has no checksum: a loose wire reads as 0xFFFF words, which come out as absurd
 * temperatures or NaN. Such a frame is dropped instead of being counted as people. */
static int copy_checked(frame_t *out)
{
    for (int i = 0; i < PIXELS; i++) {
        float t = temps_c[i];

        if (!isfinite(t) || t < TEMP_MIN_C || t > TEMP_MAX_C) {
            fprintf(stderr, "camera: pixel %d out of range (%.1f), frame dropped\n", i, (double)t);
            return -EIO;
        }
        out->t[i / FRAME_COLS][i % FRAME_COLS] = t;
    }
    return 0;
}

int camera_read_frame(frame_t *out, int timeout_ms)
{
    uint64_t deadline_ms = now_ms() + (uint64_t)timeout_ms;
    unsigned seen = 0; /* bit 0: subpage 0 arrived, bit 1: subpage 1 arrived */

    /* A full image needs both subpages. If we were late and missed one, the same subpage
     * arrives twice in a row, so we track which ones came instead of just reading two. */
    while (seen != 0x3u) {
        int rc = wait_new_data(deadline_ms);

        if (rc == 0)
            rc = read_subpage();
        if (rc < 0)
            return rc;
        seen |= 1u << rc;
    }
    out->seq = next_seq++;
    out->t_ms = now_ms();
    return copy_checked(out);
}

void camera_close(void)
{
    mlx_i2c_close();
}
