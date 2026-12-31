/* MLX90640 over I2C. Two subpages make one image. */
#include "camera.h"

#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#include "MLX90640_I2C_Driver.h"
#include "mlx_i2c.h"

#define MLX_ADDR 0x33

#define DEFAULT_BUS "/dev/i2c-1"

/* 16 Hz is a full image every 125 ms. 8 Hz gave 3.92 images/s, below NFR-04. */
#define MLX_REFRESH_16HZ 0x05
#define MLX_CHESS_MODE   1

#define EMISSIVITY 0.95f /* skin */
/* The Melexis value for a sensor in open air. */
#define TA_SHIFT_C 8.0f

/* The datasheet range. Anything outside is a corrupted read. */
#define TEMP_MIN_C (-40.0f)
#define TEMP_MAX_C 300.0f

#define POLL_SLEEP_MS 5

#define SUBPAGES_PER_IMAGE 2
/* The first image is still measured at 2 Hz. The wait stays below the supervisor's 3 s. */
#define FIRST_IMAGE_TIMEOUT_MS 1000

#define PIXELS (FRAME_ROWS * FRAME_COLS)

static paramsMLX90640 params;
static uint16_t raw_words[834]; /* 832 data words, control register, subpage number */
static float temps_c[PIXELS];
static uint32_t next_seq;

static uint64_t now_ms(void)
{
    struct timespec ts;

    (void)clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

static void sleep_ms(long ms)
{
    struct timespec ts = {.tv_sec = 0, .tv_nsec = ms * 1000000L};

    /* A signal may cut it short; the caller checks its deadline. */
    (void)nanosleep(&ts, NULL);
}

/* The factory calibration: read from the EEPROM at every open, never written. */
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

/* After power-on the camera is back at 2 Hz, so 16 Hz means it stayed on. */
static int check_power(bool *lost_power)
{
    int rate = MLX90640_GetRefreshRate(MLX_ADDR);

    if (rate < 0)
        return -EIO;
    if (rate != MLX_REFRESH_16HZ)
        *lost_power = true;
    return 0;
}

/* Read back, because a lost write would go unnoticed. */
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

/* The library's own wait has no timeout, so the new-data bit is polled here. */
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

/* The first image after a rate change is corrupted (measured: -91 °C and NaN). */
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

int camera_open(const char *path, bool *lost_power)
{
    int rc = mlx_i2c_open(path != NULL ? path : DEFAULT_BUS);

    if (rc < 0)
        return rc;
    rc = check_power(lost_power);
    if (rc == 0)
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

/* I2C has no checksum: a loose wire gives absurd temperatures or NaN. */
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
    unsigned seen = 0;

    /* The same subpage can arrive twice, so track which ones came. */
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
