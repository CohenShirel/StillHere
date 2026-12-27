/* Pin map of the Pi side, as BCM GPIO numbers. Private to src/hal/pi. */
#ifndef STILLHERE_PINS_H
#define STILLHERE_PINS_H

/* The 40-pin header of the Pi 5 belongs to the RP1 chip. Its gpiochip number differs
 * between kernel versions, so it is opened by label. */
#define GPIO_CHIP_LABEL "pinctrl-rp1"
#define GPIO_CONSUMER   "stillhere"

/* Outputs. None of them is a HAT button pin (5, 6, 13, 16, 19, 20, 21, 26): a pressed
 * button would short a driven pin to ground. */
#define PIN_LCD_DC     25 /* low: command byte, high: data bytes */
#define PIN_LCD_RESET  27 /* active low */
#define PIN_LCD_LIGHT  24 /* backlight */
#define PIN_LED_RED    22
#define PIN_LED_YELLOW 23
#define PIN_LED_GREEN  18

/* Inputs come through gpio-keys (config.txt), so here they are key codes, not pins. */
#define KEYCODE_KEY1 148 /* KEY_PROG1, GPIO21 */
#define KEYCODE_KEY2 149 /* KEY_PROG2, GPIO20 */
#define KEYCODE_PIR  202 /* KEY_PROG3, GPIO17 */

#endif
