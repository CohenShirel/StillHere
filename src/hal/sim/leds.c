/* Simulated LEDs for the PC: prints the colour whenever it changes. */
#include "leds.h"

#include <stdio.h>

int leds_open(void)
{
    return 0;
}

int leds_set(led_color_t color)
{
    static const char *const names[] = {
        [LED_RED] = "RED",
        [LED_YELLOW] = "YELLOW",
        [LED_GREEN] = "GREEN",
    };

    static int shown = -1;

    if ((int)color != shown) {
        printf("led: %s\n", names[color]);
        fflush(stdout);
        shown = (int)color;
    }
    return 0;
}

void leds_close(void)
{
}
