/* The background of the empty room, kept in a file across power cuts. */
#include "calib.h"

#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define CALIB_MAGIC   "SHCB"
#define CALIB_VERSION 1u
#define PATH_MAX_LEN  256

/* Only 4-byte fields, so there is no padding. */
struct calib_file {
    char magic[4];
    uint32_t version;
    float t[FRAME_ROWS][FRAME_COLS];
    uint32_t checksum; /* of all the bytes before it */
};

void calib_start(calib_t *calib)
{
    memset(calib, 0, sizeof *calib);
}

bool calib_add_frame(calib_t *calib, const frame_t *frame, background_t *out)
{
    for (int row = 0; row < FRAME_ROWS; row++) {
        for (int col = 0; col < FRAME_COLS; col++)
            calib->sum[row][col] += frame->t[row][col];
    }
    calib->frames++;
    if (calib->frames < CALIB_FRAMES)
        return false;
    for (int row = 0; row < FRAME_ROWS; row++) {
        for (int col = 0; col < FRAME_COLS; col++)
            out->t[row][col] = calib->sum[row][col] / (float)CALIB_FRAMES;
    }
    calib_start(calib);
    return true;
}

/* A plain sum catches changed bytes; a file of zeros passes it and fails on the magic. */
static uint32_t checksum(const struct calib_file *file)
{
    const uint8_t *bytes = (const uint8_t *)file;
    uint32_t sum = 0;

    for (size_t i = 0; i < offsetof(struct calib_file, checksum); i++)
        sum += bytes[i];
    return sum;
}

static int write_synced(const char *path, const struct calib_file *file)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    int rc = 0;

    if (fd < 0)
        return -errno;
    if (write(fd, file, sizeof *file) != (ssize_t)sizeof *file || fsync(fd) != 0)
        rc = -EIO;
    if (close(fd) != 0)
        rc = -EIO;
    return rc;
}

/* rename() changes the directory, so it must reach the disk too. */
static int sync_dir_of(const char *path)
{
    char dir[PATH_MAX_LEN];
    char *slash;
    int fd, rc;

    snprintf(dir, sizeof dir, "%s", path);
    slash = strrchr(dir, '/');
    if (slash != NULL)
        *slash = '\0';
    fd = open(slash != NULL ? dir : ".", O_RDONLY | O_DIRECTORY);
    if (fd < 0)
        return -errno;
    rc = fsync(fd) != 0 ? -EIO : 0;
    close(fd);
    return rc;
}

/* Temporary file, fsync, rename: a power cut leaves the old file or the new one. */
int calib_save(const char *path, const background_t *background)
{
    struct calib_file file = {.version = CALIB_VERSION};
    char tmp_path[PATH_MAX_LEN];
    int rc;

    /* Copied, not initialised: "SHCB" has a fifth byte, the zero at its end. */
    memcpy(file.magic, CALIB_MAGIC, sizeof file.magic);
    if (snprintf(tmp_path, sizeof tmp_path, "%s.tmp", path) >= (int)sizeof tmp_path)
        return -ENAMETOOLONG;
    memcpy(file.t, background->t, sizeof file.t);
    file.checksum = checksum(&file);
    rc = write_synced(tmp_path, &file);
    if (rc < 0)
        return rc;
    if (rename(tmp_path, path) != 0)
        return -errno;
    return sync_dir_of(path);
}

int calib_load(const char *path, background_t *out)
{
    struct calib_file file;
    int fd = open(path, O_RDONLY);
    ssize_t len;

    if (fd < 0)
        return -errno;
    len = read(fd, &file, sizeof file);
    close(fd);
    if (len != (ssize_t)sizeof file || memcmp(file.magic, CALIB_MAGIC, sizeof file.magic) != 0 ||
        file.version != CALIB_VERSION || file.checksum != checksum(&file))
        return -EINVAL;
    memcpy(out->t, file.t, sizeof out->t);
    return 0;
}
