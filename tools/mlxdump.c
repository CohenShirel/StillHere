/* Bring-up tool for the Pi: shows the thermal image as text, measures timing, records frames.
 *
 *   mlxdump [-s seconds] [-o file] [-q] [-t]
 *     -s  how long to run (default 30)
 *     -o  record every frame to this file (refuses to overwrite)
 *     -q  no picture, one line per frame
 *     -t  time the I2C read of one subpage (832 words) and exit
 *
 * Recording format, little endian:
 *   header  "SHRC", uint16 version, uint16 rows, uint16 cols, uint16 reserved
 *   frame   uint32 seq, uint64 t_ms, rows*cols float (°C), repeated until end of file
 */
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "MLX90640_I2C_Driver.h"
#include "camera.h"

#define I2C_BUS          "/dev/i2c-1"
#define MLX_ADDR         0x33
#define FRAME_TIMEOUT_MS 1000
#define DEFAULT_RUN_S    30
#define TIMING_READS     20
#define REC_MAGIC        "SHRC"
#define REC_VERSION      1

static volatile sig_atomic_t stop_requested;

static void on_sigint(int sig)
{
    (void)sig;
    stop_requested = 1;
}

static uint64_t now_us(void)
{
    struct timespec ts;

    (void)clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
}

/* How long the bus needs for one subpage. If it fits well inside 62.5 ms, 16 Hz is possible. */
static int time_bus_reads(void)
{
    static uint16_t words[MLX90640_EEPROM_DUMP_NUM];
    uint64_t min_us = UINT64_MAX, max_us = 0, sum_us = 0;

    for (int i = 0; i < TIMING_READS; i++) {
        uint64_t start_us = now_us();
        uint64_t took_us;

        if (MLX90640_I2CRead(MLX_ADDR, MLX90640_PIXEL_DATA_START_ADDRESS, MLX90640_EEPROM_DUMP_NUM,
                             words) != MLX90640_NO_ERROR) {
            fprintf(stderr, "mlxdump: bus read failed: %s\n", strerror(errno));
            return -EIO;
        }
        took_us = now_us() - start_us;
        sum_us += took_us;
        if (took_us < min_us)
            min_us = took_us;
        if (took_us > max_us)
            max_us = took_us;
    }
    printf("832-word read, %d times: min %.1f  avg %.1f  max %.1f ms\n", TIMING_READS,
           (double)min_us / 1000.0, (double)sum_us / TIMING_READS / 1000.0,
           (double)max_us / 1000.0);
    return 0;
}

static FILE *record_open(const char *path)
{
    uint16_t fields[4] = {REC_VERSION, FRAME_ROWS, FRAME_COLS, 0};
    FILE *rec = fopen(path, "wbx"); /* x: fail if the file exists, so a trial is never lost */

    if (rec == NULL) {
        fprintf(stderr, "mlxdump: %s: %s\n", path, strerror(errno));
        return NULL;
    }
    if (fwrite(REC_MAGIC, 1, 4, rec) != 4 || fwrite(fields, sizeof fields, 1, rec) != 1) {
        fprintf(stderr, "mlxdump: writing the header failed\n");
        fclose(rec);
        return NULL;
    }
    return rec;
}

static int record_frame(FILE *rec, const frame_t *f)
{
    if (fwrite(&f->seq, sizeof f->seq, 1, rec) != 1 ||
        fwrite(&f->t_ms, sizeof f->t_ms, 1, rec) != 1 || fwrite(f->t, sizeof f->t, 1, rec) != 1) {
        fprintf(stderr, "mlxdump: writing a frame failed\n");
        return -EIO;
    }
    return 0;
}

/* Data must be on the card before we say "saved": the next step may be pulling the power. */
static int record_close(FILE *rec)
{
    int failed = fflush(rec) != 0 || fsync(fileno(rec)) != 0;

    if (fclose(rec) != 0 || failed) {
        fprintf(stderr, "mlxdump: saving the recording failed\n");
        return -EIO;
    }
    return 0;
}

/* One step of the ramp per 1 °C above the coldest pixel. Two characters per pixel, because
 * a terminal character is about twice as tall as it is wide. */
static void print_picture(const frame_t *f, float min_c)
{
    static const char ramp[] = " .:-=+*#%@";
    const int top = (int)sizeof ramp - 2;

    printf("\033[H");
    for (int row = 0; row < FRAME_ROWS; row++) {
        for (int col = 0; col < FRAME_COLS; col++) {
            int level = (int)(f->t[row][col] - min_c);
            char ch = ramp[level > top ? top : level];

            putchar(ch);
            putchar(ch);
        }
        putchar('\n');
    }
}

static void show_frame(const frame_t *f, uint64_t gap_ms, int quiet)
{
    float min_c = f->t[0][0], max_c = f->t[0][0];

    for (int row = 0; row < FRAME_ROWS; row++) {
        for (int col = 0; col < FRAME_COLS; col++) {
            if (f->t[row][col] < min_c)
                min_c = f->t[row][col];
            if (f->t[row][col] > max_c)
                max_c = f->t[row][col];
        }
    }
    if (!quiet)
        print_picture(f, min_c);
    printf("frame %4u  min %5.1f  max %5.1f  centre %5.1f °C  gap %3u ms\n", (unsigned)f->seq,
           (double)min_c, (double)max_c, (double)f->t[FRAME_ROWS / 2][FRAME_COLS / 2],
           (unsigned)gap_ms);
}

static int run(int seconds, FILE *rec, int quiet)
{
    frame_t f;
    uint64_t start_us = now_us(), last_ms = 0;
    unsigned frames = 0, errors = 0;
    double elapsed_s;

    while (!stop_requested && now_us() - start_us < (uint64_t)seconds * 1000000u) {
        int rc = camera_read_frame(&f, FRAME_TIMEOUT_MS);

        if (rc < 0) {
            fprintf(stderr, "mlxdump: read: %s\n", strerror(-rc));
            errors++;
            sleep(1);
            continue;
        }
        show_frame(&f, frames > 0 ? f.t_ms - last_ms : 0, quiet);
        last_ms = f.t_ms;
        frames++;
        if (rec != NULL && record_frame(rec, &f) < 0)
            return -EIO;
    }
    elapsed_s = (double)(now_us() - start_us) / 1e6;
    printf("%u frames in %.1f s = %.2f per second, %u failed reads\n", frames, elapsed_s,
           frames / elapsed_s, errors);
    return 0;
}

static int usage(void)
{
    fprintf(stderr, "usage: mlxdump [-s seconds] [-o file] [-q] [-t]\n");
    return EXIT_FAILURE;
}

int main(int argc, char **argv)
{
    int seconds = DEFAULT_RUN_S, quiet = 0, timing_only = 0, opt, rc;
    const char *rec_path = NULL;
    FILE *rec = NULL;

    while ((opt = getopt(argc, argv, "s:o:qt")) != -1) {
        if (opt == 's')
            seconds = atoi(optarg);
        else if (opt == 'o')
            rec_path = optarg;
        else if (opt == 'q')
            quiet = 1;
        else if (opt == 't')
            timing_only = 1;
        else
            return usage();
    }
    if (seconds <= 0)
        return usage();
    signal(SIGINT, on_sigint);
    if (camera_open(I2C_BUS) < 0)
        return EXIT_FAILURE;
    if (timing_only) {
        rc = time_bus_reads();
    } else if (rec_path != NULL && (rec = record_open(rec_path)) == NULL) {
        rc = -EIO;
    } else {
        if (!quiet)
            printf("\033[2J");
        rc = run(seconds, rec, quiet);
    }
    if (rec != NULL && record_close(rec) < 0)
        rc = -EIO;
    camera_close();
    return rc == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
