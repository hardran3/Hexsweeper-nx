// The glyph strip: the ten digits, the mine mark, the Switch buttons, and the
// letters of the control hints.
//
// The web draws each count with the canvas font at 700 weight, and a mine with
// the glyph "\u2739" TWELVE POINTED BLACK STAR:
//
//   ctx.font = `${weight} ${size}px IBM Plex Sans, system-ui, sans-serif`
//   label: "\u2739"                                       (sphere.js:5560, :5767)
//
// IBM Plex is not on the console, so the digits use Bitstream Vera Sans Bold
// from romfs/font.ttf. It is the humanist sans that LÖVE's own default font
// comes from, and the POC used that font. Vera has no \u2739, so the star comes
// from DejaVu Sans Bold in romfs/font-burst.ttf, which does.
//
// The Switch buttons come from Kenney's Input Prompts pack (CC0), the Nintendo
// Switch font, which puts each button at U+E000 and up. Every glyph sits in one
// atlas, so the board and the hints still need one texture.
//
// The title has its own face: AlphaShapes Hexagons by Fonts & Things (freeware,
// personal and commercial), from romfs/alphashapes-hexagons.ttf. It draws each
// letter inside a hexagon, and it has no capitals, so the title takes its letters
// from the lower case cells.
//
// All four fonts put the ink of a glyph at about y = 27 of a 56 pixel surface,
// so laying every glyph at the top of its cell keeps baselines together.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>

#include "text.h"

#define FONT_PATH   "romfs:/font.ttf"
#define BURST_PATH  "romfs:/font-burst.ttf"
#define SWITCH_PATH "romfs:/kenney-switch.ttf"
#define TITLE_PATH  "romfs:/alphashapes-hexagons.ttf"
#define ATLAS_PX    64     // point size of every glyph in the texture
#define COLS        24     // cells in a row of the atlas
#define ROWS        ((TEXT_CELLS + COLS - 1) / COLS)
#define PADDING     2

#define FONT_DIGIT  0
#define FONT_MARK   1
#define FONT_BUTTON 2
#define FONT_COUNT  4
#define FONT_TITLE  3

static GLuint g_tex = 0;
static int g_atlasW = 0, g_atlasH = 0;
static int g_cellW = 0, g_cellH = 0;
static int g_x[TEXT_CELLS];
static int g_w[TEXT_CELLS];
static unsigned g_cp[TEXT_CELLS];
static int g_font[TEXT_CELLS];

static void utf8(unsigned cp, char out[5])
{
    if (cp < 0x80) {
        out[0] = (char)cp;
        out[1] = 0;
    } else if (cp < 0x800) {
        out[0] = (char)(0xc0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3f));
        out[2] = 0;
    } else {
        out[0] = (char)(0xe0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3f));
        out[2] = (char)(0x80 | (cp & 0x3f));
        out[3] = 0;
    }
}

// Which glyph sits in which cell (text.h gives the cell numbers).
static void fillTable(void)
{
    // The Nintendo Switch glyphs of the Kenney font, from its own map file.
    static const unsigned buttons[9] = {
        0xE004,   // A
        0xE006,   // B
        0xE018,   // X
        0xE01A,   // Y
        0xE00E,   // plus
        0xE00C,   // minus
        0xE010,   // L
        0xE01C,   // ZL
        0xE01E,   // ZR
    };
    int i;

    for (i = 0; i < TEXT_CELLS; i++) {
        g_font[i] = FONT_DIGIT;
        g_cp[i] = ' ';
    }
    for (i = 0; i < 10; i++)
        g_cp[i] = (unsigned)('0' + i);
    g_font[TEXT_BURST] = FONT_MARK;
    g_cp[TEXT_BURST] = 0x2739;
    for (i = 0; i < 9; i++) {
        g_font[TEXT_BTN_A + i] = FONT_BUTTON;
        g_cp[TEXT_BTN_A + i] = buttons[i];
    }
    for (i = 0; i < 26; i++) {
        g_cp[TEXT_LETTER_A + i] = (unsigned)('A' + i);
        g_cp[TEXT_LETTER_a + i] = (unsigned)('a' + i);
    }
    g_cp[TEXT_PUNCT_COLON] = ':';
    g_cp[TEXT_PUNCT_BANG] = '!';
    g_cp[TEXT_PUNCT_STOP] = '.';
    g_cp[TEXT_PUNCT_PERCENT] = '%';
    g_font[TEXT_DPAD_LEFT] = FONT_BUTTON;
    g_cp[TEXT_DPAD_LEFT] = 0xE038;
    g_font[TEXT_DPAD_RIGHT] = FONT_BUTTON;
    g_cp[TEXT_DPAD_RIGHT] = 0xE03B;
    g_font[TEXT_STAR] = FONT_MARK;
    g_cp[TEXT_STAR] = 0x2605;
    for (i = 0; i < 26; i++) {
        g_font[TEXT_DISPLAY_a + i] = FONT_TITLE;
        g_cp[TEXT_DISPLAY_a + i] = (unsigned)('a' + i);
    }
}

// Draw one glyph into its cell. Returns its width, or 0.
static int blitGlyph(SDL_Surface *atlas, TTF_Font *font, unsigned cp, int cell)
{
    char label[5];
    SDL_Color white = { 255, 255, 255, 255 };
    SDL_Surface *glyph;
    SDL_Rect dest;

    utf8(cp, label);
    glyph = TTF_RenderUTF8_Blended(font, label, white);
    if (!glyph)
        return 0;
    dest.x = (cell % COLS) * g_cellW + (g_cellW - glyph->w) / 2;
    dest.y = (cell / COLS) * g_cellH;
    dest.w = glyph->w;
    dest.h = glyph->h;
    SDL_BlitSurface(glyph, NULL, atlas, &dest);
    g_x[cell] = dest.x;
    g_w[cell] = glyph->w;
    SDL_FreeSurface(glyph);
    return dest.w;
}

int textInit(void)
{
    TTF_Font *fonts[FONT_COUNT];
    SDL_Surface *atlas;
    int i, widest = 0, tallest = 0, w = 0, h = 0;

    if (g_tex)
        return 0;
    if (TTF_Init() != 0) {
        printf("textInit: TTF_Init failed: %s\n", TTF_GetError());
        return -1;
    }

    fonts[FONT_DIGIT] = TTF_OpenFont(FONT_PATH, ATLAS_PX);
    fonts[FONT_MARK] = TTF_OpenFont(BURST_PATH, ATLAS_PX);
    fonts[FONT_BUTTON] = TTF_OpenFont(SWITCH_PATH, ATLAS_PX);
    fonts[FONT_TITLE] = TTF_OpenFont(TITLE_PATH, ATLAS_PX);
    if (!fonts[FONT_DIGIT]) {
        printf("textInit: cannot open %s: %s\n", FONT_PATH, TTF_GetError());
        return -1;
    }
    if (!fonts[FONT_MARK])
        printf("textInit: no mine mark font: %s\n", TTF_GetError());
    if (!fonts[FONT_BUTTON])
        printf("textInit: no Switch glyph font: %s\n", TTF_GetError());
    if (!fonts[FONT_TITLE])
        printf("textInit: no title font: %s\n", TTF_GetError());

    fillTable();

    // Without its own font the title keeps the UI face rather than losing its
    // letters.
    if (!fonts[FONT_TITLE]) {
        for (i = 0; i < 26; i++)
            g_font[TEXT_DISPLAY_a + i] = FONT_DIGIT;
    }

    // The widest glyph sets the cell, and the tallest font its height.
    for (i = 0; i < TEXT_CELLS; i++) {
        char label[5];
        TTF_Font *font = fonts[g_font[i]];

        if (!font)
            continue;
        utf8(g_cp[i], label);
        if (TTF_SizeUTF8(font, label, &w, &h) == 0 && w > widest)
            widest = w;
    }
    for (i = 0; i < FONT_COUNT; i++) {
        if (fonts[i] && TTF_FontHeight(fonts[i]) > tallest)
            tallest = TTF_FontHeight(fonts[i]);
    }
    if (widest < 1 || tallest < 1) {
        for (i = 0; i < FONT_COUNT; i++)
            if (fonts[i])
                TTF_CloseFont(fonts[i]);
        printf("textInit: the fonts gave no size\n");
        return -1;
    }

    g_cellW = widest + PADDING * 2;
    g_cellH = tallest;
    atlas = SDL_CreateRGBSurfaceWithFormat(0, g_cellW * COLS, g_cellH * ROWS, 32,
        SDL_PIXELFORMAT_RGBA32);
    if (!atlas) {
        for (i = 0; i < FONT_COUNT; i++)
            if (fonts[i])
                TTF_CloseFont(fonts[i]);
        printf("textInit: cannot make the atlas: %s\n", SDL_GetError());
        return -1;
    }
    SDL_FillRect(atlas, NULL, SDL_MapRGBA(atlas->format, 0, 0, 0, 0));

    for (i = 0; i < TEXT_CELLS; i++) {
        if (!fonts[g_font[i]])
            continue;
        blitGlyph(atlas, fonts[g_font[i]], g_cp[i], i);
    }

    for (i = 0; i < FONT_COUNT; i++)
        if (fonts[i])
            TTF_CloseFont(fonts[i]);

    g_atlasW = atlas->w;
    g_atlasH = atlas->h;

    // The digits are drawn smaller than the glyphs in the texture: a large tile
    // takes them at about 40 px against the 64 here, a small one at 12. Without
    // a mip chain a bilinear read that squeezes 64 px into 12 loses the thin
    // strokes, which is what made a zoomed board hard to read. The whole chain
    // costs nothing at run time (three lines of the POC use four made fonts for
    // the same reason, main.lua:1251).
    glGenTextures(1, &g_tex);
    glBindTexture(GL_TEXTURE_2D, g_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, g_atlasW, g_atlasH, 0, GL_RGBA,
        GL_UNSIGNED_BYTE, atlas->pixels);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);

    SDL_FreeSurface(atlas);
    printf("textInit: %d glyphs, cells %dx%d, atlas %dx%d, mine mark %d px\n",
        TEXT_CELLS, g_cellW, g_cellH, g_atlasW, g_atlasH, g_w[TEXT_BURST]);
    return 0;
}

void textShutdown(void)
{
    if (g_tex) {
        glDeleteTextures(1, &g_tex);
        g_tex = 0;
    }
}

GLuint textTexture(void)
{
    return g_tex;
}

int textGlyph(int index, int *w, int *h,
    float *u0, float *v0, float *u1, float *v1)
{
    if (!g_tex || index < 0 || index >= TEXT_CELLS)
        return -1;
    if (g_w[index] < 1)
        return -1;

    *w = g_w[index];
    *h = g_cellH;
    *u0 = (float)g_x[index] / (float)g_atlasW;
    *u1 = (float)(g_x[index] + g_w[index]) / (float)g_atlasW;
    *v0 = (float)((index / COLS) * g_cellH) / (float)g_atlasH;
    *v1 = (float)(((index / COLS) + 1) * g_cellH) / (float)g_atlasH;
    return 0;
}
