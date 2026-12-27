/* The 240x240 ST7789 screen of the LCD HAT: pixels over spidev, three control lines over
 * libgpiod. */
#include "display.h"

#include <errno.h>
#include <fcntl.h>
#include <gpiod.h>
#include <linux/spi/spidev.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include "pins.h"

#define SPI_PATH     "/dev/spidev0.0"
#define SPI_SPEED_HZ 16000000u /* a full screen takes about 58 ms */
#define SPI_CHUNK    4096u     /* spidev refuses a longer write (its default bufsiz) */

/* ST7789 commands (datasheet, section 9.1). */
#define CMD_SLEEP_OUT    0x11
#define CMD_INVERT_ON    0x21
#define CMD_DISPLAY_ON   0x29
#define CMD_COLUMNS      0x2A
#define CMD_ROWS         0x2B
#define CMD_WRITE_PIXELS 0x2C
#define CMD_ORIENTATION  0x36
#define CMD_PIXEL_FORMAT 0x3A

#define PIXEL_FORMAT_RGB565 0x55
/* Row/column exchange and mirroring bits. This value is the one the HAT's vendor uses for
 * the HAT standing with the keys on the right. */
#define ORIENTATION_HAT 0x70

#define RESET_PULSE_MS 10
#define WAKE_UP_MS     120 /* the datasheet's wait after reset and after sleep-out */

static int spi_fd = -1;
static struct gpiod_chip *chip;
static struct gpiod_line *dc_line, *reset_line, *light_line;

static void sleep_ms(long ms)
{
    struct timespec ts = {.tv_sec = ms / 1000, .tv_nsec = (ms % 1000) * 1000000L};

    nanosleep(&ts, NULL);
}

static int send_bytes(bool is_data, const uint8_t *bytes, size_t len)
{
    if (gpiod_line_set_value(dc_line, is_data) < 0)
        return -EIO;
    while (len > 0) {
        size_t chunk = len < SPI_CHUNK ? len : SPI_CHUNK;

        if (write(spi_fd, bytes, chunk) != (ssize_t)chunk)
            return -EIO;
        bytes += chunk;
        len -= chunk;
    }
    return 0;
}

static int command(uint8_t cmd, const uint8_t *args, size_t len)
{
    int rc = send_bytes(false, &cmd, 1);

    if (rc == 0 && len > 0)
        rc = send_bytes(true, args, len);
    return rc;
}

static int open_spi(void)
{
    uint8_t mode = SPI_MODE_0;
    uint8_t bits = 8;
    uint32_t speed = SPI_SPEED_HZ;

    spi_fd = open(SPI_PATH, O_WRONLY);
    if (spi_fd < 0)
        return -errno;
    if (ioctl(spi_fd, SPI_IOC_WR_MODE, &mode) < 0 ||
        ioctl(spi_fd, SPI_IOC_WR_BITS_PER_WORD, &bits) < 0 ||
        ioctl(spi_fd, SPI_IOC_WR_MAX_SPEED_HZ, &speed) < 0)
        return -EIO;
    return 0;
}

static struct gpiod_line *take_output(unsigned int pin, int value)
{
    struct gpiod_line *line = gpiod_chip_get_line(chip, pin);

    if (line != NULL && gpiod_line_request_output(line, GPIO_CONSUMER, value) < 0)
        return NULL;
    return line;
}

static int open_lines(void)
{
    chip = gpiod_chip_open_by_label(GPIO_CHIP_LABEL);
    if (chip == NULL)
        return -ENODEV;
    dc_line = take_output(PIN_LCD_DC, 0);
    reset_line = take_output(PIN_LCD_RESET, 1);
    light_line = take_output(PIN_LCD_LIGHT, 0);
    if (dc_line == NULL || reset_line == NULL || light_line == NULL)
        return -EIO;
    return 0;
}

/* The shortest sequence that brings the panel up; power and gamma stay at their defaults. */
static int init_panel(void)
{
    static const uint8_t format = PIXEL_FORMAT_RGB565;
    static const uint8_t orientation = ORIENTATION_HAT;
    int rc = gpiod_line_set_value(reset_line, 0) < 0 ? -EIO : 0;

    sleep_ms(RESET_PULSE_MS);
    if (rc == 0 && gpiod_line_set_value(reset_line, 1) < 0)
        rc = -EIO;
    sleep_ms(WAKE_UP_MS);
    if (rc == 0)
        rc = command(CMD_SLEEP_OUT, NULL, 0);
    sleep_ms(WAKE_UP_MS);
    if (rc == 0)
        rc = command(CMD_PIXEL_FORMAT, &format, 1);
    if (rc == 0)
        rc = command(CMD_ORIENTATION, &orientation, 1);
    /* This panel type (IPS) shows inverted colours without it. */
    if (rc == 0)
        rc = command(CMD_INVERT_ON, NULL, 0);
    if (rc == 0)
        rc = command(CMD_DISPLAY_ON, NULL, 0);
    if (rc == 0 && gpiod_line_set_value(light_line, 1) < 0)
        rc = -EIO;
    return rc;
}

int display_open(void)
{
    int rc = open_spi();

    if (rc == 0)
        rc = open_lines();
    if (rc == 0)
        rc = init_panel();
    if (rc < 0) {
        fprintf(stderr, "display: cannot start the screen: %s\n", strerror(-rc));
        display_close();
    }
    return rc;
}

int display_show(const screen_t *screen)
{
    /* First and last column (or row), each as two bytes: 0 .. 239. */
    static const uint8_t whole[4] = {0, 0, 0, SCREEN_W - 1};
    static uint8_t bytes[SCREEN_H * SCREEN_W * 2];
    uint8_t *next = bytes;
    int rc;

    /* The panel takes the high byte of every pixel first; the Pi keeps the low byte first. */
    for (int row = 0; row < SCREEN_H; row++) {
        for (int col = 0; col < SCREEN_W; col++) {
            *next++ = (uint8_t)(screen->px[row][col] >> 8);
            *next++ = (uint8_t)(screen->px[row][col] & 0xFFu);
        }
    }
    rc = command(CMD_COLUMNS, whole, sizeof whole);
    if (rc == 0)
        rc = command(CMD_ROWS, whole, sizeof whole);
    if (rc == 0)
        rc = command(CMD_WRITE_PIXELS, NULL, 0);
    if (rc == 0)
        rc = send_bytes(true, bytes, sizeof bytes);
    return rc;
}

/* A dark screen says "not running"; a frozen last picture would look like a live state. */
void display_close(void)
{
    if (light_line != NULL)
        (void)gpiod_line_set_value(light_line, 0);
    if (chip != NULL)
        gpiod_chip_close(chip); /* also releases the lines */
    chip = NULL;
    dc_line = reset_line = light_line = NULL;
    if (spi_fd >= 0)
        close(spi_fd);
    spi_fd = -1;
}
