/* The built-in bitmap font. Private to src/gfx. */
#ifndef STILLHERE_FONT_H
#define STILLHERE_FONT_H

#include <stdint.h>

#define FONT_W 5
#define FONT_H 7
/* A character cell is one pixel wider and taller than the glyph, for spacing. */
#define FONT_CELL_W 6
#define FONT_CELL_H 8

/* Returns the FONT_H rows of a character; bit 4 of each row is its leftmost pixel.
 * Characters the font does not have (space, lower case) are blank. */
const uint8_t *font_glyph(char c);

#endif
