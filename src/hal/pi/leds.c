/* The traffic light, through libgpiod v1. */
#include "leds.h"

#include <errno.h>
#include <gpiod.h>
#include <stdio.h>

#include "pins.h"

#define LED_COUNT 3

static struct gpiod_chip *chip;
static struct gpiod_line_bulk lines;

int leds_open(void)
{
    /* In the order of led_color_t. */
    static unsigned int pins[LED_COUNT] = {PIN_LED_RED, PIN_LED_YELLOW, PIN_LED_GREEN};
    static const int all_off[LED_COUNT] = {0, 0, 0};

    chip = gpiod_chip_open_by_label(GPIO_CHIP_LABEL);
    if (chip == NULL) {
        fprintf(stderr, "leds: no GPIO chip called %s\n", GPIO_CHIP_LABEL);
        return -ENODEV;
    }
    if (gpiod_chip_get_lines(chip, pins, LED_COUNT, &lines) < 0 ||
        gpiod_line_request_bulk_output(&lines, GPIO_CONSUMER, all_off) < 0) {
        fprintf(stderr, "leds: cannot take the LED lines\n");
        leds_close();
        return -EIO;
    }
    return 0;
}

/* One call, so two LEDs are never on together. */
int leds_set(led_color_t color)
{
    int values[LED_COUNT] = {color == LED_RED, color == LED_YELLOW, color == LED_GREEN};

    if (gpiod_line_set_value_bulk(&lines, values) < 0)
        return -EIO;
    return 0;
}

void leds_close(void)
{
    static const int all_off[LED_COUNT] = {0, 0, 0};

    if (chip == NULL)
        return;
    (void)gpiod_line_set_value_bulk(&lines, all_off);
    gpiod_chip_close(chip);
    chip = NULL;
}
