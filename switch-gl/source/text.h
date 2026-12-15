#ifndef TEXT_H
#define TEXT_H

#include <GLES3/gl3.h>

// The glyphs, drawn once into a texture at start: the ten digits, the mine mark,
// the Switch buttons, and the letters for the control hints. The web game draws
// its counts with the canvas font; this builds the same marks from font files in
// the app's romfs, so one texture holds all of them.
//
// textInit() needs a GL context and romfs, so call it after both exist.

int textInit(void);
void textShutdown(void);

// The texture, or 0 when there is no font.
GLuint textTexture(void);

// The cell of each glyph.
//
// 0-9          the digits '0' to '9', from Bitstream Vera Sans Bold
// 10           the mine mark, the web's "\u2739" (TWELVE POINTED BLACK STAR),
//              from DejaVu Sans Bold
// 11-19        the Switch buttons A, B, X, Y, +, -, L, ZL, ZR, from Kenney's
//              Input Prompts pack (CC0), Nintendo Switch font
// 20-45, 46-71 the letters A to Z, then a to z
// 72-75        the colon, the exclamation mark, the full stop, the per cent sign
// 76-77        the Switch d-pad, left and right, for the start menu
// 78           the star of the mine rate, the web's "\u2605" (BLACK STAR),
//              from DejaVu Sans Bold
// 79-104       the title's letters a to z, from AlphaShapes Hexagons, which
//              draws each letter inside a hexagon and has no capitals
#define TEXT_BURST      10
#define TEXT_BTN_A      11
#define TEXT_BTN_B      12
#define TEXT_BTN_X      13
#define TEXT_BTN_Y      14
#define TEXT_BTN_PLUS   15
#define TEXT_BTN_MINUS  16
#define TEXT_BTN_L      17
#define TEXT_BTN_ZL     18
#define TEXT_BTN_ZR     19
#define TEXT_LETTER_A   20
#define TEXT_LETTER_a   46
#define TEXT_PUNCT_COLON 72
#define TEXT_PUNCT_BANG  73
#define TEXT_PUNCT_STOP  74
#define TEXT_PUNCT_PERCENT 75
#define TEXT_DPAD_LEFT  76
#define TEXT_DPAD_RIGHT 77
#define TEXT_STAR       78
#define TEXT_DISPLAY_a  79
#define TEXT_CELLS      105

// One glyph: its width in texture pixels, the height of every cell, and its
// rectangle in texture coordinates (0..1, v down).
int textGlyph(int index, int *w, int *h,
    float *u0, float *v0, float *u1, float *v1);

#endif
