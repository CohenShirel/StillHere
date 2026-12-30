#ifndef STILLHERE_PINS_H
#define STILLHERE_PINS_H

/* By label, because the chip number changes between kernels. */
#define GPIO_CHIP_LABEL "pinctrl-rp1"
#define GPIO_CONSUMER   "stillhere"

/* Never a HAT button pin: a pressed button would short the output. */
#define PIN_LCD_DC     25 /* low: command, high: data */
#define PIN_LCD_RESET  27 /* active low */
#define PIN_LCD_LIGHT  24
#define PIN_LED_RED    22
#define PIN_LED_YELLOW 23
#define PIN_LED_GREEN  18

/* Key codes from config.txt, not pins. */
#define KEYCODE_KEY1 148 /* GPIO21 */
#define KEYCODE_KEY2 149 /* GPIO20 */
#define KEYCODE_PIR  202 /* GPIO17 */

#endif
