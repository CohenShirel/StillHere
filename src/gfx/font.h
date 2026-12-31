#ifndef STILLHERE_FONT_H
#define STILLHERE_FONT_H

#include <stdint.h>

#define FONT_W 5
#define FONT_H 7
/* The glyph and one pixel of spacing. */
#define FONT_CELL_W 6
#define FONT_CELL_H 8

const uint8_t *font_glyph(char c);

#endif
