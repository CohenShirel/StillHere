/* Simulated screen for the PC: every display_show() rewrites one PPM image file. */
#include "display.h"

#include <errno.h>
#include <stdio.h>

#define PPM_PATH     "screen.ppm"
#define PPM_TMP_PATH "screen.ppm.tmp"

int display_open(void)
{
    return 0;
}

/* PPM stores 8 bits per colour; RGB565 has 5, 6 and 5. */
static void to_rgb888(const screen_t *screen, uint8_t *rgb)
{
    for (int row = 0; row < SCREEN_H; row++) {
        for (int col = 0; col < SCREEN_W; col++) {
            uint16_t p = screen->px[row][col];

            *rgb++ = (uint8_t)((p >> 11) << 3);
            *rgb++ = (uint8_t)(((p >> 5) & 0x3Fu) << 2);
            *rgb++ = (uint8_t)((p & 0x1Fu) << 3);
        }
    }
}

int display_show(const screen_t *screen)
{
    static uint8_t rgb[SCREEN_H * SCREEN_W * 3];
    FILE *f = fopen(PPM_TMP_PATH, "wb");
    int failed;

    if (f == NULL)
        return -EIO;
    to_rgb888(screen, rgb);
    failed = fprintf(f, "P6\n%d %d\n255\n", SCREEN_W, SCREEN_H) < 0 ||
             fwrite(rgb, 1, sizeof rgb, f) != sizeof rgb;
    if (fclose(f) != 0 || failed)
        return -EIO;
    /* rename() replaces the file in one step, so a viewer never sees half an image. */
    if (rename(PPM_TMP_PATH, PPM_PATH) != 0)
        return -EIO;
    return 0;
}

void display_close(void)
{
}
