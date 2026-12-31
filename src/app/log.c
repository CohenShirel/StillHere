/* The per-frame log: one CSV line for every frame. */
#include "log.h"

#include <errno.h>
#include <stdio.h>

/* About 13 hours of log at 7.8 lines a second. The root file system has only 120 MB. */
#define LOG_MAX_BYTES (10L * 1024 * 1024)

static FILE *file;
static long bytes_written;

int log_open(const char *path)
{
    file = fopen(path, "a");
    if (file == NULL)
        return -errno;
    bytes_written = ftell(file);
    if (bytes_written == 0)
        bytes_written = fprintf(file, "uptime_ms,frame,blobs,pir,state,people\n");
    return 0;
}

static const char *mode_name(room_mode_t mode)
{
    switch (mode) {
    case MODE_WARMING_UP:
        return "WARMING_UP";
    case MODE_PRESS_KEY1:
        return "PRESS_KEY1";
    case MODE_CALIBRATING:
        return "CALIBRATING";
    case MODE_EMPTY:
        return "EMPTY";
    case MODE_MOTION:
        return "MOTION";
    case MODE_PEOPLE:
        return "PEOPLE";
    case MODE_SENSOR_ERROR:
        return "SENSOR_ERROR";
    }
    return "?";
}

void log_frame(uint64_t now_ms, uint32_t frame_seq, int blobs, bool pir_active,
               const room_state_t *shown)
{
    int len;

    if (file == NULL)
        return;
    if (bytes_written >= LOG_MAX_BYTES) {
        fprintf(stderr, "log: size limit reached, logging stopped\n");
        log_close();
        return;
    }
    len = fprintf(file, "%llu,%u,%d,%d,%s,%d\n", (unsigned long long)now_ms, frame_seq, blobs,
                  pir_active ? 1 : 0, mode_name(shown->mode), shown->people);
    /* Flushed after every line, so a crash of the app loses nothing. */
    if (len < 0 || fflush(file) != 0) {
        fprintf(stderr, "log: write failed, logging stopped\n");
        log_close();
        return;
    }
    bytes_written += len;
}

void log_close(void)
{
    if (file != NULL)
        fclose(file);
    file = NULL;
}
