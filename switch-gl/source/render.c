// One vertex buffer, one draw call.
//
// Every tile is projected on the CPU with the web's own perspective camera, then
// written as triangles: a fan for the fill, then one rectangle for each edge of
// the boundary. Those rectangles are the stroke: the web's 1.75 px (2 px on a
// pentagon), centred on the shared edge.
//
// The driver on this console refuses multisampling, so the stroke smooths
// itself: each stroke vertex carries its distance from the line's centre line,
// and the fragment shader fades the last half pixel. That is what a canvas
// stroke does, and it keeps a thin line continuous instead of breaking into
// dots.
//
// The rectangles run past both ends of their edge by half the stroke width, so
// two edges at a corner overlap and no notch can open there. No widening and no
// corner dots are needed.

#include <GLES3/gl3.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fx.h"
#include "render.h"
#include "text.h"

// The web's heights in ball radii (sphere.js:855): a mark stands proud, a
// covered tile is flush, a numbered clear sits lower and an empty one lowest.
// There is no gain: the face is moved in 3D and the perspective shows the step
// (liftProjected, sphere.js:2443).
#define TIER_FLAGGED   0.010
#define TIER_COVERED   0.0
#define TIER_NUMBERED (-0.018)
#define TIER_EMPTY    (-0.034)

// And the hover lift on top of whatever tier the tile is on (sphere.js:847).
#define HOVER_LIFT     0.022

// A newly opened tile grows from 0.86 of its face, and flashes for 240 ms
// (sphere.js:5820, :6060 and the flash at :5790).
#define REVEAL_POP_MIN 0.86
#define REVEAL_FLASH   0.240

// The cursor ring: a band from 1.10 to 1.24 of the face, clear of the tile's own
// edge, with a dark band 1.5 px wider on each side under it and a slow breath of
// its alpha, so it shows on a white well as well as on the black shell.
#define CURSOR_INNER   1.10
#define CURSOR_OUTER   1.24
#define CURSOR_HALO    1.5     // pixels of dark band past the white one
#define CURSOR_BREATH  1.6     // seconds for one breath

// The web's recessed groove is drawn at 1.25 whatever the tile edge is
// (drawList, sphere.js:6044).
#define EDGE_GROOVE 1.25

// The web's stroke widths, per state (tileColors, sphere.js:5678-5814):
//   covered hex 1.75, covered pentagon 2, flagged 2, revealed mine 2,
//   revealed other 1.2.
#define EDGE_HEX 1.75
#define EDGE_PENT 2.0
#define EDGE_FLAG 2.0
#define EDGE_MINE 2.0
#define EDGE_WELL 1.2

// How much of the stroke fades out at its side, in pixels. The quads grow by
// this much on each side so the fade has room, exactly like a canvas stroke.
#define FEATHER 0.5

#define NO_EDGE 9999.0
#define MAX_EDGES 6

typedef struct {
    double z;
    int index;
} DepthOrder;

static int depthCompare(const void *pa, const void *pb)
{
    const DepthOrder *a = pa;
    const DepthOrder *b = pb;
    if (a->z < b->z)
        return -1;
    if (a->z > b->z)
        return 1;
    return (a->index > b->index) - (a->index < b->index);
}

// A tile's height, from its state, as the web's tileHeight() and the POC's
// tileLift() read it.
static double heightOf(const Game *game, int index)
{
    const Cell *cell;
    if (!game || index < 0 || index >= game->count)
        return TIER_COVERED;
    cell = &game->cells[index];
    if (cell->flagged && !cell->revealed)
        return TIER_FLAGGED;
    if (!cell->revealed)
        return TIER_COVERED;
    if (cell->mine || cell->count > 0)
        return TIER_NUMBERED;
    return TIER_EMPTY;
}

// Four buckets, one per tier, with the web's 0.002 of slack (heightBucket,
// sphere.js:5271). Two tiles on the same tier are in the same bucket, so they
// share one floor and rounding cannot open a wall between them.
static int heightBucket(double h)
{
    if (h >= TIER_FLAGGED - 0.002)
        return 0;
    if (h >= TIER_COVERED - 0.002)
        return 1;
    if (h >= TIER_NUMBERED - 0.002)
        return 2;
    return 3;
}

static Rgba mixColour(Rgba a, Rgba b, double t)
{
    Rgba out;
    if (t < 0.0)
        t = 0.0;
    if (t > 1.0)
        t = 1.0;
    out.r = a.r + (b.r - a.r) * t;
    out.g = a.g + (b.g - a.g) * t;
    out.b = a.b + (b.b - a.b) * t;
    out.a = a.a + (b.a - a.a) * t;
    return out;
}

// The wall of a well, as skirtFillFor() mixes it (sphere.js:5325): the theme's
// facing colour at the front, its away colour at the back. nw is how much the
// wall faces the viewer, 0 to 1. The two web themes carry the web's own greys.
static Rgba skirtColour(Rgba facing, Rgba away, double nw)
{
    return mixColour(facing, away, 1.0 - nw);
}

static GLuint g_program;
static GLuint g_vbo;
static GLuint g_vao;
static GLint g_uScreen;
static GLint g_uFeather;
static float *g_verts;
static size_t g_cap;
static size_t g_used;

static const char *VERT_SRC =
    "#version 300 es\n"
    "layout(location = 0) in vec2 aPos;\n"
    "layout(location = 1) in vec4 aColor;\n"
    "layout(location = 2) in float aEdge;\n"
    "layout(location = 3) in float aHalf;\n"
    "layout(location = 4) in vec2 aUV;\n"
    "layout(location = 5) in float aTex;\n"
    "uniform vec2 uScreen;\n"
    "out vec4 vColor;\n"
    "out float vEdge;\n"
    "out float vHalf;\n"
    "out vec2 vUV;\n"
    "out float vTex;\n"
    "void main(void)\n"
    "{\n"
    "    vec2 n = aPos / uScreen * 2.0 - 1.0;\n"
    "    gl_Position = vec4(n.x, -n.y, 0.0, 1.0);\n"
    "    vColor = aColor;\n"
    "    vEdge = aEdge;\n"
    "    vHalf = aHalf;\n"
    "    vUV = aUV;\n"
    "    vTex = aTex;\n"
    "}\n";

static const char *FRAG_SRC =
    "#version 300 es\n"
    "precision mediump float;\n"
    "in vec4 vColor;\n"
    "in float vEdge;\n"
    "in float vHalf;\n"
    "in vec2 vUV;\n"
    "in float vTex;\n"
    "uniform float uFeather;\n"
    "uniform sampler2D uFont;\n"
    "out vec4 oColor;\n"
    "void main(void)\n"
    "{\n"
    "    float a = 1.0;\n"
    "    if (vTex > 0.5) {\n"
    "        // A digit: the texture holds white glyphs on nothing.\n"
    "        a = texture(uFont, vUV).a;\n"
    "    } else if (vHalf > 0.0) {\n"
    "        // vEdge: distance from the line's centre line, in pixels.\n"
    "        // vHalf: half the stroke width. Full colour inside half - uFeather,\n"
    "        // then a straight fade over the last uFeather pixels, as a canvas.\n"
    "        a = clamp(vHalf + uFeather - abs(vEdge), 0.0, 1.0);\n"
    "    }\n"
    "    oColor = vec4(vColor.rgb, vColor.a * a);\n"
    "}\n";

static GLuint compile(GLenum type, const char *src, const char *name)
{
    GLuint shader = glCreateShader(type);
    GLint ok = 0;
    glShaderSource(shader, 1, &src, NULL);
    glCompileShader(shader);
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char info[1024];
        GLsizei len = 0;
        glGetShaderInfoLog(shader, (GLsizei)sizeof(info), &len, info);
        fprintf(stderr, "Shader %s failed: %s\n", name, info);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

int renderInit(void)
{
    GLuint vs = compile(GL_VERTEX_SHADER, VERT_SRC, "board.vert");
    GLuint fs = compile(GL_FRAGMENT_SHADER, FRAG_SRC, "board.frag");
    GLint ok = 0;

    if (!vs || !fs)
        return -1;

    g_program = glCreateProgram();
    glAttachShader(g_program, vs);
    glAttachShader(g_program, fs);
    glLinkProgram(g_program);
    glGetProgramiv(g_program, GL_LINK_STATUS, &ok);
    glDeleteShader(vs);
    glDeleteShader(fs);
    if (!ok) {
        char info[1024];
        GLsizei len = 0;
        glGetProgramInfoLog(g_program, (GLsizei)sizeof(info), &len, info);
        fprintf(stderr, "Program link failed: %s\n", info);
        return -1;
    }

    g_uScreen = glGetUniformLocation(g_program, "uScreen");
    g_uFeather = glGetUniformLocation(g_program, "uFeather");
    glUseProgram(g_program);
    glUniform1i(glGetUniformLocation(g_program, "uFont"), 0);

    glGenVertexArrays(1, &g_vao);
    glBindVertexArray(g_vao);
    glGenBuffers(1, &g_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 11 * sizeof(float), (void *)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 11 * sizeof(float),
        (void *)(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 11 * sizeof(float),
        (void *)(6 * sizeof(float)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, 11 * sizeof(float),
        (void *)(7 * sizeof(float)));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, 11 * sizeof(float),
        (void *)(8 * sizeof(float)));
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, 11 * sizeof(float),
        (void *)(10 * sizeof(float)));

    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    return 0;
}

void renderShutdown(void)
{
    free(g_verts);
    g_verts = NULL;
    g_cap = 0;
    glDeleteBuffers(1, &g_vbo);
    glDeleteVertexArrays(1, &g_vao);
    glDeleteProgram(g_program);
}

static void pushVertexFull(double x, double y, Rgba c, double edge,
    double halfWidth, double u, double v2, double tex)
{
    float *v;
    if (g_used + 1 > g_cap) {
        size_t want = g_cap ? g_cap * 2 : 65536;
        float *grown = realloc(g_verts, want * 11 * sizeof(float));
        if (!grown)
            return;
        g_verts = grown;
        g_cap = want;
    }
    v = &g_verts[g_used * 11];
    v[0] = (float)x;
    v[1] = (float)y;
    v[2] = c.r;
    v[3] = c.g;
    v[4] = c.b;
    v[5] = c.a;
    v[6] = (float)edge;
    v[7] = (float)halfWidth;
    v[8] = (float)u;
    v[9] = (float)v2;
    v[10] = (float)tex;
    g_used++;
}

static void pushVertex(double x, double y, Rgba c, double edge, double halfWidth)
{
    pushVertexFull(x, y, c, edge, halfWidth, 0.0, 0.0, 0.0);
}

// One copy of a glyph, sized w by h, centred on (cx, cy) plus a small offset.
static void pushGlyphQuad(double cx, double cy, double w, double h, Rgba colour,
    float u0, float v0, float u1, float v1)
{
    pushVertexFull(cx - w * 0.5, cy - h * 0.5, colour, NO_EDGE, 0.0, u0, v0, 1.0);
    pushVertexFull(cx + w * 0.5, cy - h * 0.5, colour, NO_EDGE, 0.0, u1, v0, 1.0);
    pushVertexFull(cx + w * 0.5, cy + h * 0.5, colour, NO_EDGE, 0.0, u1, v1, 1.0);
    pushVertexFull(cx - w * 0.5, cy - h * 0.5, colour, NO_EDGE, 0.0, u0, v0, 1.0);
    pushVertexFull(cx + w * 0.5, cy + h * 0.5, colour, NO_EDGE, 0.0, u1, v1, 1.0);
    pushVertexFull(cx - w * 0.5, cy + h * 0.5, colour, NO_EDGE, 0.0, u0, v1, 1.0);
}

// A digit, upright on the screen, centred on the tile. The web's labelFontSize
// is 0.42 * sqrt(tile area), clamped 9..18 CSS pixels (sphere.js:5529); the same
// size here, scaled to this screen's height. The web also strokes every count in
// labelStroke at max(2, size * 0.18) px before it fills it (drawLabelUpright,
// sphere.js:5558), and strokes the mine mark in mineCore (:5767). That outline
// is drawn here as eight copies of the glyph round a small circle, so the board
// still leaves in one draw call.
// One glyph at a given height in pixels, with `outline` behind it when that
// colour has any alpha.
static void pushGlyph(double cx, double cy, int digit, Rgba colour, Rgba outline,
    double size)
{
    int gw, gh, k;
    float u0, v0, u1, v1;
    double w, lineWidth, ring;

    if (textGlyph(digit, &gw, &gh, &u0, &v0, &u1, &v1) != 0)
        return;

    w = size * (double)gw / (double)gh;

    if (outline.a > 0.0f) {
        // The stroke sits centred on the glyph, so the outline reaches half its
        // width past the edge in every direction.
        lineWidth = size * 0.18;
        if (lineWidth < 2.0)
            lineWidth = 2.0;
        ring = lineWidth * 0.5;
        for (k = 0; k < 8; k++) {
            double angle = (double)k * 0.7853981633974483;
            pushGlyphQuad(cx + cos(angle) * ring, cy + sin(angle) * ring, w, size,
                outline, u0, v0, u1, v1);
        }
    }

    pushGlyphQuad(cx, cy, w, size, colour, u0, v0, u1, v1);
}

static void pushDigit(double cx, double cy, int digit, Rgba colour, Rgba outline,
    int screenH, double tileRadius)
{
    double size, floor, cap;

    // The digit keeps its share of the tile at every zoom, as the POC's
    // drawNumber does (main.lua:1255, want = extent * 0.62). The web's own rule
    // is 0.42 * sqrt(area), clamped to 9..18 CSS pixels (sphere.js:5529), but
    // that clamp cannot work here: those are CSS pixels on a phone, drawn two or
    // three device pixels wide, while this screen is one device pixel per pixel.
    // An absolute 18 px digit therefore stops growing at 1.4x zoom and falls to a
    // sixth of the tile at 2.2x. So the size follows the face, and only a floor
    // and a share of the face bound it.
    size = 0.60 * sqrt(3.14159265358979 * tileRadius * tileRadius);
    floor = 9.0 * (double)screenH / 720.0;
    if (size < floor)
        size = floor;
    cap = 1.24 * tileRadius;   // 62 per cent of the face across
    if (size > cap)
        size = cap;

    pushGlyph(cx, cy, digit, colour, outline, size);
}

// The HUD, from the web's top readout (index.html:856, updateUI sphere.js:2795):
// a stopwatch and the time as minutes and seconds, then a mine and the mines
// still to find. Both icons are the web's own, from quiet-chrome.js ICONS.clock
// and ICONS.mine, drawn here from their 24-unit box because this port has no
// icon font. The timer is on top.
#define HUD_HEIGHT   0.030   // of the short edge of the screen
#define HUD_MARGIN   0.045   // from the top left corner
#define HUD_LINE     1.55    // from the top line, of the digit height
#define HUD_ADVANCE  0.62    // of the digit height, tabular figures
#define HUD_ICON     1.25    // the icon box, of the digit height
#define HUD_ICON_GAP 0.30    // between an icon and its number

static void pushRingOutline(double cx, double cy, double radius, double width,
    Rgba colour);
static void pushDot(double cx, double cy, double radius, Rgba colour);

// A straight line: the web's 2 px stroke, fading at both sides like every other
// stroke here, with ends that reach half a stroke past the point.
static void pushLine(double x0, double y0, double x1, double y1, double width,
    Rgba c)
{
    double dx = x1 - x0, dy = y1 - y0;
    double len = sqrt(dx * dx + dy * dy);
    double ux, uy, nx, ny, half, reach;

    if (len < 0.0001)
        return;
    ux = dx / len;
    uy = dy / len;
    half = width * 0.5;
    reach = half + FEATHER;
    nx = -uy * reach;
    ny = ux * reach;
    x0 -= ux * reach;
    y0 -= uy * reach;
    x1 += ux * reach;
    y1 += uy * reach;

    pushVertexFull(x0 + nx, y0 + ny, c, reach, half, 0, 0, 0);
    pushVertexFull(x1 + nx, y1 + ny, c, reach, half, 0, 0, 0);
    pushVertexFull(x1 - nx, y1 - ny, c, -reach, half, 0, 0, 0);
    pushVertexFull(x0 + nx, y0 + ny, c, reach, half, 0, 0, 0);
    pushVertexFull(x1 - nx, y1 - ny, c, -reach, half, 0, 0, 0);
    pushVertexFull(x0 - nx, y0 - ny, c, -reach, half, 0, 0, 0);
}

static int digitCount(int value)
{
    int n = 1;

    while (value >= 10) {
        value /= 10;
        n++;
    }
    return n;
}

// A number of at least `width` digits, padded with zeros on the left as the
// web's padStart does. Returns the x the next mark starts at.
static double pushNumber(double x, double y, double size, int value, int width,
    Rgba colour)
{
    Rgba none;
    int digits, i;
    double advance = size * HUD_ADVANCE;

    none.r = none.g = none.b = none.a = 0.0f;
    if (value < 0)
        value = 0;
    digits = digitCount(value);
    if (width > digits)
        digits = width;
    for (i = 0; i < digits; i++) {
        int place = digits - 1 - i;
        int divisor = 1, d;

        for (d = 0; d < place; d++)
            divisor *= 10;
        d = (value / divisor) % 10;
        pushGlyph(x + advance * 0.5, y, d, colour, none, size);
        x += advance;
    }
    return x;
}

// The colon of the time, as two round dots on the digit's middle line.
static double pushColon(double x, double y, double size, Rgba colour)
{
    double advance = size * HUD_ADVANCE;
    double r = size * 0.085;

    if (r < 0.8)
        r = 0.8;
    pushDot(x + advance * 0.5, y - size * 0.19, r, colour);
    pushDot(x + advance * 0.5, y + size * 0.19, r, colour);
    return x + advance;
}

// One icon, from the web's 24 by 24 box (quiet-chrome.js ICONS), `box` pixels
// tall and centred on (cx, cy).
static void pushHudIcon(double cx, double cy, double box, int bomb, Rgba colour)
{
    double unit = box / 24.0;
    double ox = cx - 12.0 * unit;
    double oy = cy - 12.0 * unit;
    double w = 2.0 * unit;

    if (w < 1.1)
        w = 1.1;

    if (bomb) {
        // ICONS.mine: a filled ball, and eight short rays around it.
        pushDot(ox + 12.0 * unit, oy + 13.0 * unit, 6.0 * unit, colour);
        pushLine(ox + 12.0 * unit, oy + 3.0 * unit, ox + 12.0 * unit, oy + 6.0 * unit, w, colour);
        pushLine(ox + 12.0 * unit, oy + 20.0 * unit, ox + 12.0 * unit, oy + 21.0 * unit, w, colour);
        pushLine(ox + 3.0 * unit, oy + 13.0 * unit, ox + 6.0 * unit, oy + 13.0 * unit, w, colour);
        pushLine(ox + 18.0 * unit, oy + 13.0 * unit, ox + 21.0 * unit, oy + 13.0 * unit, w, colour);
        pushLine(ox + 6.2 * unit, oy + 7.2 * unit, ox + 8.2 * unit, oy + 9.2 * unit, w, colour);
        pushLine(ox + 15.8 * unit, oy + 7.2 * unit, ox + 13.8 * unit, oy + 9.2 * unit, w, colour);
        pushLine(ox + 6.2 * unit, oy + 18.8 * unit, ox + 8.2 * unit, oy + 16.8 * unit, w, colour);
        pushLine(ox + 15.8 * unit, oy + 18.8 * unit, ox + 13.8 * unit, oy + 16.8 * unit, w, colour);
    } else {
        // ICONS.clock: the rim, the two hands, and the stem on top.
        pushRingOutline(ox + 12.0 * unit, oy + 13.0 * unit, 8.0 * unit, w, colour);
        pushLine(ox + 12.0 * unit, oy + 9.0 * unit, ox + 12.0 * unit, oy + 13.0 * unit, w, colour);
        pushLine(ox + 12.0 * unit, oy + 13.0 * unit, ox + 14.5 * unit, oy + 15.0 * unit, w, colour);
        pushLine(ox + 9.0 * unit, oy + 3.0 * unit, ox + 15.0 * unit, oy + 3.0 * unit, w, colour);
    }
}

// The faces of the atlas. FACE_UI draws the counts, the hints and the banner;
// FACE_TITLE draws the menu's title as letters inside hexagons.
#define FACE_UI     0
#define FACE_TITLE  1

// The cell of a letter in one face, or -1 for anything else. The title's face has
// no capitals, so both cases take its lower case cells.
static int glyphForChar(int face, char c)
{
    if (face == FACE_TITLE) {
        if (c >= 'A' && c <= 'Z')
            return TEXT_DISPLAY_a + (c - 'A');
        if (c >= 'a' && c <= 'z')
            return TEXT_DISPLAY_a + (c - 'a');
        return -1;
    }
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'Z')
        return TEXT_LETTER_A + (c - 'A');
    if (c >= 'a' && c <= 'z')
        return TEXT_LETTER_a + (c - 'a');
    if (c == ':')
        return TEXT_PUNCT_COLON;
    if (c == '!')
        return TEXT_PUNCT_BANG;
    if (c == '.')
        return TEXT_PUNCT_STOP;
    return -1;
}

// A line of text from the left, centred on `y`, sized to the digit height.
// Returns the x after the last glyph.
static double pushText(int face, double x, double y, double size,
    const char *text, Rgba colour)
{
    Rgba none;

    none.r = none.g = none.b = none.a = 0.0f;
    while (*text) {
        int index = glyphForChar(face, *text++);
        int gw, gh;
        float u0, v0, u1, v1;
        double w;

        if (index < 0) {
            x += size * 0.30;
            continue;
        }
        if (textGlyph(index, &gw, &gh, &u0, &v0, &u1, &v1) != 0)
            continue;
        w = size * (double)gw / (double)gh;
        pushGlyph(x + w * 0.5, y, index, colour, none, size);
        x += w + size * 0.10;
    }
    return x;
}

// The width of a line at `size`, so it can be centred.
static double textWidth(int face, double size, const char *text)
{
    double total = 0.0;

    while (*text) {
        int index = glyphForChar(face, *text++);
        int gw, gh;
        float u0, v0, u1, v1;

        if (index < 0) {
            total += size * 0.30;
            continue;
        }
        if (textGlyph(index, &gw, &gh, &u0, &v0, &u1, &v1) != 0)
            continue;
        total += size * (double)gw / (double)gh + size * 0.10;
    }
    return total;
}

// The width of one glyph at `size`, or 0 when it has none.
static double glyphWidth(int index, double size)
{
    int gw, gh;
    float u0, v0, u1, v1;

    if (textGlyph(index, &gw, &gh, &u0, &v0, &u1, &v1) != 0)
        return 0.0;
    return size * (double)gw / (double)gh;
}

static void pushTextCentered(int face, double cx, double y, double size,
    const char *text, Rgba colour)
{
    pushText(face, cx - textWidth(face, size, text) * 0.5, y, size, text, colour);
}

// A filled rectangle, for the banner's card.
static void pushRect(double x0, double y0, double x1, double y1, Rgba c)
{
    pushVertex(x0, y0, c, NO_EDGE, 0.0);
    pushVertex(x1, y0, c, NO_EDGE, 0.0);
    pushVertex(x1, y1, c, NO_EDGE, 0.0);
    pushVertex(x0, y0, c, NO_EDGE, 0.0);
    pushVertex(x1, y1, c, NO_EDGE, 0.0);
    pushVertex(x0, y1, c, NO_EDGE, 0.0);
}

// The end of a run, as the web's banner shows it (index.html:143): a dark card
// with the message, the time and the mines, and the way to start again. The web
// starts a new sphere when the finished board is tapped (sphere.js:6614); A does
// that here.
#define BANNER_MSG    0.038   // of the short edge of the screen
#define BANNER_META   0.030
#define BANNER_GAP    0.026
#define BANNER_PAD    0.042
#define BANNER_BOTTOM 0.090   // of the screen height, from the bottom
#define BANNER_LINE   1.35    // of the line's own size

static void drawBanner(const Game *game, const WebTheme *theme, int screenW,
    int screenH)
{
    double shortEdge = screenW < screenH ? (double)screenW : (double)screenH;
    double msg = BANNER_MSG * shortEdge;
    double meta = BANNER_META * shortEdge;
    double gap = BANNER_GAP * shortEdge;
    double pad = BANNER_PAD * shortEdge;
    double edge = (double)screenH / 720.0;
    const char *message, *again = "Press A for a new sphere";
    char detail[64];
    double width, cx, bottom, top, yMsg, yMeta, yAgain;
    Rgba ink, sub, panel, border;
    int seconds, minutes;

    if (!game || game->state == GAME_PLAY)
        return;

    message = (game->state == GAME_WON) ? "Cleared the sphere!" : "Mine detonated.";
    seconds = (int)game->elapsed;
    if (seconds < 0)
        seconds = 0;
    minutes = seconds / 60;
    snprintf(detail, sizeof detail, "%d:%02d  %d mines", minutes, seconds % 60,
        game->mineCount);

    width = textWidth(FACE_UI, msg, message);
    if (textWidth(FACE_UI, meta, detail) > width)
        width = textWidth(FACE_UI, meta, detail);
    if (textWidth(FACE_UI, meta, again) > width)
        width = textWidth(FACE_UI, meta, again);
    width += pad * 2.0;

    cx = (double)screenW * 0.5;
    bottom = (double)screenH - (double)screenH * BANNER_BOTTOM;
    yAgain = bottom - pad - meta * 0.5;
    yMeta = yAgain - (meta * BANNER_LINE + gap);
    yMsg = yMeta - (msg * 0.5 * BANNER_LINE + meta * 0.5 * BANNER_LINE + gap);
    top = yMsg - msg * BANNER_LINE * 0.5 - pad;

    ink = theme->accent;
    sub = theme->accent;
    sub.a = 0.62f;
    panel = theme->bg;
    border = mixColour(theme->bg, theme->accent, 0.16);

    pushRect(cx - width * 0.5, top, cx + width * 0.5, bottom, panel);
    pushLine(cx - width * 0.5, top, cx + width * 0.5, top, edge, border);
    pushLine(cx - width * 0.5, bottom, cx + width * 0.5, bottom, edge, border);
    pushLine(cx - width * 0.5, top, cx - width * 0.5, bottom, edge, border);
    pushLine(cx + width * 0.5, top, cx + width * 0.5, bottom, edge, border);

    pushTextCentered(FACE_UI, cx, yMsg, msg, message, ink);
    pushTextCentered(FACE_UI, cx, yMeta, meta, detail, sub);
    pushTextCentered(FACE_UI, cx, yAgain, meta, again, sub);
}

// The Switch button glyphs, above the hints and the menu. The button glyphs are
// Kenney's (CC0, Nintendo Switch font); only the upper part of their cell is
// ink, so the glyph is drawn taller than the text beside it.
#define HINT_ROW   1.50   // from row to row, of the digit height
#define HINT_ICON  1.55   // the button glyph's box, of the digit height
#define HINT_INK   0.21   // where the button's ink starts, of its box

// The start menu, over the turning ball: the title, the board size, the mine
// rate, the theme and the way to begin. It takes the POC's menu (main.lua,
// drawMenu), the web's palette and this port's themes. The size row reads as a
// name, the mine row as one to four stars, and the theme row as its name, so
// every row is short and reads at a glance.
#define MENU_TITLE 0.072   // of the short edge of the screen
#define MENU_TEXT  0.034

static void drawMenuOverlay(const Menu *menu, const WebTheme *theme,
    int screenW, int screenH)
{
    double shortEdge = screenW < screenH ? (double)screenW : (double)screenH;
    double title = MENU_TITLE * shortEdge;
    double text = MENU_TEXT * shortEdge;
    double box = text * HINT_ICON;
    double starSize = text * 0.95;
    double starGap = text * 0.14;
    double starW = glyphWidth(TEXT_STAR, starSize);
    double cx = (double)screenW * 0.5;
    double yTitle = (double)screenH * 0.17;
    double ySub = yTitle + title * 1.10;
    double y0 = (double)screenH * 0.40;
    double y1 = y0 + text * 1.95;
    double y2 = y1 + text * 1.95;
    double yGo = (double)screenH - (double)screenH * 0.10;
    const char *go = "Start";
    Rgba ink = theme->accent;
    Rgba dim = theme->accent;
    Rgba none, veil, bar;
    double w0, w1, w2, w, y, goW, goX, x;
    int k;

    dim.a = 0.60f;
    none.r = none.g = none.b = none.a = 0.0f;
    veil = theme->bg;
    veil.a = 0.55f;   // the ball stays readable, but well behind the words
    bar = mixColour(theme->bg, theme->accent, 0.12);

    w0 = textWidth(FACE_UI, text, menu->sizeName);
    w1 = (double)menu->stars * (starW + starGap) - starGap;
    w2 = textWidth(FACE_UI, text, menu->themeName);

    pushRect(0.0, 0.0, (double)screenW, (double)screenH, veil);

    pushTextCentered(FACE_TITLE, cx, yTitle, title, "Hexsweeper", ink);
    pushTextCentered(FACE_UI, cx, ySub, text, "Choose a board, then press A", dim);

    // The bar and the arrows sit on the row the stick is on.
    w = (menu->row == 0) ? w0 : (menu->row == 1) ? w1 : w2;
    y = y0 + (double)menu->row * text * 1.95;
    pushRect(cx - w * 0.5 - text * 0.95, y - text * 0.85,
        cx + w * 0.5 + text * 0.95, y + text * 0.85, bar);
    pushGlyph(cx - w * 0.5 - text * 1.40, y, TEXT_DPAD_LEFT, ink, none, box);
    pushGlyph(cx + w * 0.5 + text * 1.40, y, TEXT_DPAD_RIGHT, ink, none, box);

    // The size, the mine rate as one to four stars, then the theme.
    pushTextCentered(FACE_UI, cx, y0, text, menu->sizeName,
        menu->row == 0 ? ink : dim);
    x = cx - w1 * 0.5;
    for (k = 0; k < menu->stars; k++) {
        pushGlyph(x + starW * 0.5, y1, TEXT_STAR, menu->row == 1 ? ink : dim, none,
            starSize);
        x += starW + starGap;
    }
    pushTextCentered(FACE_UI, cx, y2, text, menu->themeName,
        menu->row == 2 ? ink : dim);

    goW = textWidth(FACE_UI, text, go);
    goX = cx - (box + text * 0.35 + goW) * 0.5;
    pushGlyph(goX + box * HINT_INK, yGo, TEXT_BTN_A, ink, none, box);
    pushText(FACE_UI, goX + box + text * 0.35, yGo, text, go, ink);
}

// The control hints, bottom left: the Switch button and what it does. The
// button glyphs are Kenney's (CC0, Nintendo Switch font); only the upper part of
// their cell is ink, so the glyph is drawn taller than the text beside it.

static const struct {
    int glyph;
    const char *label;
} kHints[] = {
    { TEXT_BTN_A, "Open" },
    { TEXT_BTN_X, "Mark" },
    { TEXT_BTN_Y, "Reset" },
    { TEXT_BTN_MINUS, "Hide" },
    { TEXT_BTN_PLUS, "Menu" },
    { TEXT_BTN_ZL, "Zoom out" },
    { TEXT_BTN_ZR, "Zoom in" },
};

static void drawHints(const WebTheme *theme, int screenW, int screenH)
{
    double shortEdge = screenW < screenH ? (double)screenW : (double)screenH;
    double size = HUD_HEIGHT * shortEdge;
    double box = size * HINT_ICON;
    double margin = HUD_MARGIN * shortEdge;
    double step = size * HINT_ROW;
    double bottom = (double)screenH - margin - step * 0.5;
    int count = (int)(sizeof(kHints) / sizeof(kHints[0]));
    Rgba label = theme->accent;
    Rgba none;
    int i;

    none.r = none.g = none.b = none.a = 0.0f;
    label.a = 0.80f;
    for (i = 0; i < count; i++) {
        double y = bottom - (double)(count - 1 - i) * step;

        pushGlyph(margin + box * HINT_INK, y, kHints[i].glyph, theme->accent, none,
            box);
        pushText(FACE_UI, margin + box * (HINT_INK * 2.0) + size * 0.35, y, size,
            kHints[i].label, label);
    }
}

static void drawHud(const Game *game, const WebTheme *theme, int screenW,
    int screenH)
{
    double shortEdge = screenW < screenH ? (double)screenW : (double)screenH;
    double size = HUD_HEIGHT * shortEdge;
    double box = size * HUD_ICON;
    double margin = HUD_MARGIN * shortEdge;
    double y = margin + size * 0.5;
    double textX = margin + box + size * HUD_ICON_GAP;
    double cursor;
    int minesLeft, seconds, i;

    if (!game)
        return;

    // The mines left are the mines less the marks, and never below zero
    // (updateUI, sphere.js:2799).
    minesLeft = game->mineCount;
    for (i = 0; i < game->count; i++)
        if (game->cells[i].flagged)
            minesLeft--;
    if (minesLeft < 0)
        minesLeft = 0;

    // The time: a stopwatch, then minutes and seconds as formatTime writes them
    // (sphere.js:2788), but always with the minutes.
    seconds = (int)game->elapsed;
    if (seconds < 0)
        seconds = 0;
    pushHudIcon(margin + box * 0.5, y, box, 0, theme->accent);
    cursor = pushNumber(textX, y, size, seconds / 60, 1, theme->accent);
    cursor = pushColon(cursor, y, size, theme->accent);
    pushNumber(cursor, y, size, seconds % 60, 2, theme->accent);

    // The mines left: a mine, then the count.
    y += size * HUD_LINE;
    pushHudIcon(margin + box * 0.5, y, box, 1, theme->accent);
    pushNumber(textX, y, size, minesLeft, 2, theme->accent);
}

// The ring of a lost run: one circle of the web's 3.2 px, faded on both sides
// like every stroke here (drawEndFxOverlay, sphere.js:3544).
#define FX_SEGMENTS 64
#define FX_RING_WIDTH 3.2

static void pushRingOutline(double cx, double cy, double radius, double width,
    Rgba colour)
{
    double half = width * 0.5;
    double reach = half + FEATHER;
    double outer = radius + reach;
    double inner = radius - reach;
    int k;

    if (inner < 0.0)
        inner = 0.0;
    for (k = 0; k < FX_SEGMENTS; k++) {
        double a0 = (double)k * 6.283185307179586 / (double)FX_SEGMENTS;
        double a1 = (double)(k + 1) * 6.283185307179586 / (double)FX_SEGMENTS;
        double c0 = cos(a0), s0 = sin(a0), c1 = cos(a1), s1 = sin(a1);

        pushVertexFull(cx + c0 * outer, cy + s0 * outer, colour, reach, half, 0, 0, 0);
        pushVertexFull(cx + c1 * outer, cy + s1 * outer, colour, reach, half, 0, 0, 0);
        pushVertexFull(cx + c1 * inner, cy + s1 * inner, colour, -reach, half, 0, 0, 0);
        pushVertexFull(cx + c0 * outer, cy + s0 * outer, colour, reach, half, 0, 0, 0);
        pushVertexFull(cx + c1 * inner, cy + s1 * inner, colour, -reach, half, 0, 0, 0);
        pushVertexFull(cx + c0 * inner, cy + s0 * inner, colour, -reach, half, 0, 0, 0);
    }
}

// A dot of the burst. Its rim fades to nothing, so a 2 px dot stays round
// instead of stepping (the canvas arc it stands for is smoothed).
static void pushDot(double cx, double cy, double radius, Rgba colour)
{
    double rim = radius + FEATHER;
    int k;

    if (radius <= 0.0)
        return;
    for (k = 0; k < 10; k++) {
        double a0 = (double)k * 6.283185307179586 / 10.0;
        double a1 = (double)(k + 1) * 6.283185307179586 / 10.0;

        pushVertexFull(cx, cy, colour, 0.0, radius, 0, 0, 0);
        pushVertexFull(cx + cos(a0) * rim, cy + sin(a0) * rim, colour, rim, radius, 0, 0, 0);
        pushVertexFull(cx + cos(a1) * rim, cy + sin(a1) * rim, colour, rim, radius, 0, 0, 0);
    }
}

// One band of the cursor ring: the tile's shape scaled about the ring centre,
// between `inner` and `outer` of the face, grown by `grow` pixels on both sides
// and drawn at `alpha`. Two bands make the ring: one dark, to carry it over a
// white well, and the white one on top.
static void pushCursorBand(const Tile *tile, double fcx, double fcy,
    const double *ix, const double *iy, double ax, double ay, double inner,
    double outer, double grow, Rgba colour, double alpha)
{
    Rgba c = colour;
    int k;

    c.a = (float)alpha;
    for (k = 0; k < tile->edges; k++) {
        int j = (k + 1) % tile->edges;
        double pts[4][2];
        int p;

        pts[0][0] = ax + (ix[k] - fcx) * inner;
        pts[0][1] = ay + (iy[k] - fcy) * inner;
        pts[1][0] = ax + (ix[j] - fcx) * inner;
        pts[1][1] = ay + (iy[j] - fcy) * inner;
        pts[2][0] = ax + (ix[j] - fcx) * outer;
        pts[2][1] = ay + (iy[j] - fcy) * outer;
        pts[3][0] = ax + (ix[k] - fcx) * outer;
        pts[3][1] = ay + (iy[k] - fcy) * outer;

        // The grown part runs outward from the ring's own centre, so the halo
        // keeps the same width on every edge.
        if (grow != 0.0) {
            for (p = 0; p < 4; p++) {
                double dx = pts[p][0] - ax;
                double dy = pts[p][1] - ay;
                double len = sqrt(dx * dx + dy * dy);

                if (len > 0.0001) {
                    pts[p][0] += dx / len * grow;
                    pts[p][1] += dy / len * grow;
                }
            }
        }

        pushVertex(pts[0][0], pts[0][1], c, NO_EDGE, 0.0);
        pushVertex(pts[1][0], pts[1][1], c, NO_EDGE, 0.0);
        pushVertex(pts[2][0], pts[2][1], c, NO_EDGE, 0.0);
        pushVertex(pts[0][0], pts[0][1], c, NO_EDGE, 0.0);
        pushVertex(pts[2][0], pts[2][1], c, NO_EDGE, 0.0);
        pushVertex(pts[3][0], pts[3][1], c, NO_EDGE, 0.0);
    }
}

// The ring and the dots, over the board, in the order the web paints them
// (drawEndFxOverlay, sphere.js:3544).
static void drawEndFx(const Fx *fx, const WebTheme *theme)
{
    int i;

    for (i = 0; i < fx->ringCount; i++) {
        const FxRing *ring = &fx->rings[i];
        Rgba c = mixColour(theme->mineBurst, theme->mine, 1.0 - ring->life);

        c.a = (float)(ring->life * 0.55);
        pushRingOutline(ring->x + fx->offsetX, ring->y + fx->offsetY, ring->r,
            FX_RING_WIDTH * fx->scale, c);
    }
    for (i = 0; i < fx->particleCount; i++) {
        const FxParticle *p = &fx->particles[i];
        Rgba c = p->colour;

        c.a = (float)p->life;
        pushDot(p->x + fx->offsetX, p->y + fx->offsetY, p->r * p->life, c);
    }
}

//------------------------------------------------------------------------------
// The sky
//------------------------------------------------------------------------------

// The web's field is black and the web has no stars. This sky is new. It keeps
// to the Dark theme's own values: white to grey dots (#ffffff to #aaaaaa,
// webcolors.h), which fade as they dim. Three layers give the depth: the far
// ones are dust, the middle ones are points and the near ones are bright stars
// with a small cross. The sky also drifts slowly, the stars twinkle, two soft
// clouds sit behind them, and a shooting star crosses now and then.
//
// Every star goes into the same buffer as the board, before the tiles, so the
// frame stays one draw call.
#define SKY_LAYERS      3
#define SKY_STARS_MAX   150
#define SKY_SEGMENTS    32      // steps around a soft disc
#define SKY_SHOOT_LIFE  0.55    // seconds a shooting star lasts
#define SKY_SHOOT_FIRST 6.0     // the first leaves after 6 to 12 s
#define SKY_SHOOT_STEPS 10      // steps of its tail, each thinner than the last

// The sky has to move with the ball's turn. The motion it follows is the ball's
// own surface where the cursor is: the point in the middle of the screen. One
// frame of rotation moves that point by the angle of the turn, times the ball's
// radius on the screen, along the screen. Each layer takes a share of that
// motion, so a turn about any axis reads right, and a turn over a pole cannot
// make the sky jump.
//
// `flow` is that share, `drift` is the slow tide in pixels a second at 720p, and
// the size and the alpha tell the depths apart.
typedef struct {
    double flow;
    double drift;
    double sizeMin, sizeMax;    // radius, of the short edge
    double alphaMin, alphaMax;
    int count;
    int crossEvery;             // 0: no cross on this layer
} SkyLayer;

static const SkyLayer kSky[SKY_LAYERS] = {
    { 0.10, 1.0, 0.0009, 0.0014, 0.30, 0.72, 140, 0 },
    { 0.18, 1.8, 0.0013, 0.0020, 0.42, 0.86,  95, 0 },
    { 0.28, 2.6, 0.0017, 0.0028, 0.55, 1.00,  55, 5 },
};

typedef struct {
    double x, y;     // 0 to 1 of the screen
    double size;     // radius, of the short edge
    double alpha;
    double phase;    // twinkle offset, radians
    double rate;     // twinkle speed, radians a second
} Star;

// One layer: its settings, its stars, and how far it has slid, in pixels.
typedef struct {
    const SkyLayer *cfg;
    Star stars[SKY_STARS_MAX];
    double offX, offY;
} Sky;

static Sky g_sky[SKY_LAYERS];
static int g_skyReady;          // the lists are made and the first turn is taken
static double g_skyTime;
static Vec g_skyFwd;            // the front of the camera last frame
static double g_shootAt, g_shootFrom, g_shootX, g_shootY, g_shootVX, g_shootVY;
static unsigned g_rand = 0x5eed1u;

static double randUnit(void)
{
    g_rand = g_rand * 1103515245u + 12345u;
    return (double)((g_rand >> 8) & 0xffffffu) / 16777216.0;
}

static void makeStar(Star *s, const SkyLayer *cfg)
{
    s->x = randUnit();
    s->y = randUnit();
    s->size = cfg->sizeMin + randUnit() * (cfg->sizeMax - cfg->sizeMin);
    s->alpha = cfg->alphaMin + randUnit() * (cfg->alphaMax - cfg->alphaMin);
    s->phase = randUnit() * 6.283185307179586;
    s->rate = 0.9 + randUnit() * 1.8;   // one breath in 3.5 to 7 s
}

// The layers and their star lists are made once, from a fixed seed, so the sky is
// the same each run.
static void skyInit(void)
{
    int i, l;

    if (g_skyReady)
        return;
    for (l = 0; l < SKY_LAYERS; l++) {
        Sky *sky = &g_sky[l];

        sky->cfg = &kSky[l];
        for (i = 0; i < sky->cfg->count; i++)
            makeStar(&sky->stars[i], sky->cfg);
    }
    g_skyTime = 0.0;
    g_shootFrom = -1.0;
    g_shootAt = SKY_SHOOT_FIRST + randUnit() * 6.0;
}

// The turn the camera made since the last frame, as the motion of the ball's
// surface in the middle of the screen. Each layer takes its share of it, and its
// own drift, and keeps the total in pixels.
static void skyTrack(const Camera *cam, double dt, double scale)
{
    Vec axis, flow;
    double len, angle, sx = 0.0, sy = 0.0;
    int l;

    g_skyTime += dt;
    if (!g_skyReady) {
        g_skyFwd = cam->forward;
        g_skyReady = 1;
        return;
    }

    // The axis and the angle of this frame's turn of the view.
    axis = vecCross(g_skyFwd, cam->forward);
    len = sqrt(vecDot(axis, axis));
    if (len > 1e-9) {
        angle = atan2(len, vecDot(g_skyFwd, cam->forward));
        axis.x /= len;
        axis.y /= len;
        axis.z /= len;
        // A point at the front of the ball moves along this direction.
        flow = vecCross(axis, cam->forward);
        sx = vecDot(flow, cam->right) * angle;
        sy = -vecDot(flow, cam->up) * angle;
    }

    // sx and sy come out the way the eye reads the turn (checked on the
    // console), so the sky takes them as they are.
    for (l = 0; l < SKY_LAYERS; l++) {
        const SkyLayer *cfg = g_sky[l].cfg;

        g_sky[l].offX += sx * cfg->flow * cam->r + cfg->drift * scale * dt;
        g_sky[l].offY += sy * cfg->flow * cam->r;
    }
    g_skyFwd = cam->forward;
}

static double skyWrap(double v, double span)
{
    v = fmod(v, span);
    return v < 0.0 ? v + span : v;
}

// A soft round wash: the alpha runs from the centre to nothing at the rim, so
// the edge never shows.
static void pushSoftDisc(double cx, double cy, double radius, Rgba colour)
{
    Rgba rim = colour;
    int k;

    rim.a = 0.0f;
    if (radius <= 0.0)
        return;
    for (k = 0; k < SKY_SEGMENTS; k++) {
        double a0 = (double)k * 6.283185307179586 / (double)SKY_SEGMENTS;
        double a1 = (double)(k + 1) * 6.283185307179586 / (double)SKY_SEGMENTS;

        pushVertexFull(cx, cy, colour, NO_EDGE, 0.0, 0, 0, 0);
        pushVertexFull(cx + cos(a0) * radius, cy + sin(a0) * radius, rim,
            NO_EDGE, 0.0, 0, 0, 0);
        pushVertexFull(cx + cos(a1) * radius, cy + sin(a1) * radius, rim,
            NO_EDGE, 0.0, 0, 0, 0);
    }
}

// A soft cloud at its place in the sky. It takes the flat black out of the
// middle and gives the stars something to move against. One sits on the far
// layer and one on the middle layer, so they also read apart from each other.
static void drawCloud(const Sky *sky, double x0, double y0, double radius,
    Rgba colour, double screenW, double screenH)
{
    double x = skyWrap(x0 * screenW + sky->offX, screenW);
    double y = skyWrap(y0 * screenH + sky->offY, screenH);
    double r = radius * screenW;
    int i, j;

    for (j = 0; j < 2; j++) {
        for (i = 0; i < 2; i++) {
            double px2 = x + (double)i * screenW;
            double py2 = y + (double)j * screenH;

            if (px2 + r < 0.0 || px2 - r > screenW || py2 + r < 0.0 ||
                py2 - r > screenH)
                continue;
            pushSoftDisc(px2, py2, r, colour);
        }
    }
}

// One layer of stars at its place in the sky. A star that crosses an edge is
// drawn again on the other side, so none is ever lost as the sky turns.
static void drawStarLayer(const Sky *sky, Rgba star, double alphaScale,
    double screenW, double screenH, double shortEdge)
{
    int count = sky->cfg->count;
    int crossEvery = sky->cfg->crossEvery;
    int i, dx, dy;

    for (i = 0; i < count; i++) {
        const Star *s = &sky->stars[i];
        double alpha = s->alpha * alphaScale
            * (0.75 + 0.25 * sin(g_skyTime * s->rate + s->phase));
        double r = s->size * shortEdge;
        double x = skyWrap(s->x * screenW + sky->offX, screenW);
        double y = skyWrap(s->y * screenH + sky->offY, screenH);
        double pad = r * 3.5 + 2.0;
        Rgba c;

        c = star;
        c.a = (float)alpha;
        for (dy = 0; dy < 2; dy++) {
            for (dx = 0; dx < 2; dx++) {
                double px2 = x + (double)dx * screenW;
                double py2 = y + (double)dy * screenH;

                if (px2 + pad < 0.0 || px2 - pad > screenW ||
                    py2 + pad < 0.0 || py2 - pad > screenH)
                    continue;
                pushDot(px2, py2, r, c);
                if (crossEvery > 0 && i % crossEvery == 0) {
                    Rgba arm = c;
                    double len = r * 3.0;

                    arm.a = (float)(alpha * 0.45);
                    pushLine(px2 - len, py2, px2 + len, py2, 0.8, arm);
                    pushLine(px2, py2 - len, px2, py2 + len, 0.8, arm);
                }
            }
        }
    }
}

// A shooting star now and then, on the near layer. It fades in and out, and its
// tail thins to nothing. One that would cross an edge is left out, so no streak
// is cut in two.
static void drawShootingStar(const Sky *sky, Rgba ink, double screenW,
    double screenH, double shortEdge)
{
    Rgba head = ink;
    double age, fade, headX, headY, dirX, dirY, len, tailLen, tailX, tailY;
    int k;

    if (g_shootFrom < 0.0) {
        if (g_skyTime >= g_shootAt) {
            g_shootFrom = g_skyTime;
            g_shootX = randUnit();
            g_shootY = randUnit() * 0.6;
            g_shootVX = 0.55 + randUnit() * 0.35;
            g_shootVY = 0.22 + randUnit() * 0.22;
        }
        return;
    }
    age = g_skyTime - g_shootFrom;
    if (age > SKY_SHOOT_LIFE) {
        g_shootFrom = -1.0;
        g_shootAt = g_skyTime + 9.0 + randUnit() * 9.0;
        return;
    }

    headX = skyWrap((g_shootX + g_shootVX * age) * screenW + sky->offX, screenW);
    headY = skyWrap((g_shootY + g_shootVY * age) * screenH + sky->offY, screenH);
    tailLen = 0.10 * screenW;
    dirX = g_shootVX * screenW;
    dirY = g_shootVY * screenH;
    len = sqrt(dirX * dirX + dirY * dirY);
    if (len < 0.0001)
        return;
    dirX /= len;
    dirY /= len;
    tailX = headX - dirX * tailLen;
    tailY = headY - dirY * tailLen;
    if (tailX < 0.0 || tailX > screenW || tailY < 0.0 || tailY > screenH)
        return;

    fade = sin(3.14159265358979 * age / SKY_SHOOT_LIFE);
    for (k = 0; k < SKY_SHOOT_STEPS; k++) {
        double t0 = (double)k / SKY_SHOOT_STEPS;
        double t1 = (double)(k + 1) / SKY_SHOOT_STEPS;
        Rgba c = ink;

        c.a = (float)(fade * 0.75 * (1.0 - t1));
        pushLine(tailX + (headX - tailX) * t0, tailY + (headY - tailY) * t0,
            tailX + (headX - tailX) * t1, tailY + (headY - tailY) * t1,
            1.2 * (1.0 - t1) + 0.3, c);
    }
    head.a = (float)(fade * 0.95);
    pushDot(headX, headY, 1.6 * shortEdge / 720.0, head);
}

// The whole sky, behind everything.
static void drawSky(const Camera *cam, double dt, const SkyStyle *sky,
    int screenW, int screenH)
{
    double shortEdge = screenW < screenH ? (double)screenW : (double)screenH;
    double scale = shortEdge / 720.0;   // the drift is sized at 720p
    int l;

    skyInit();
    skyTrack(cam, dt, scale);

    // The halo sits behind the ball, so only its rim shows around the ball.
    if (sky->glow.a > 0.0f)
        pushSoftDisc(cam->cx, cam->cy, cam->r * 1.9, sky->glow);

    drawCloud(&g_sky[0], 0.26, 0.30, 0.42, sky->cloudFar, screenW, screenH);
    drawCloud(&g_sky[1], 0.76, 0.68, 0.28, sky->cloudNear, screenW, screenH);

    // Far to near, so a near star covers a far one where they meet.
    for (l = 0; l < SKY_LAYERS; l++)
        drawStarLayer(&g_sky[l], sky->star, sky->starAlpha, screenW, screenH,
            shortEdge);

    drawShootingStar(&g_sky[SKY_LAYERS - 1], sky->shoot, screenW, screenH,
        shortEdge);
}

void renderBoard(const Board *board, const Camera *cam, const WebTheme *theme,
    const SkyStyle *sky, const Game *game, const Fx *fx, const Menu *menu,
    int cursor, int follow, int hud, double dt, int screenW, int screenH,
    RenderStats *stats)
{
    static double px[MAX_EDGES], py[MAX_EDGES];
    static double ix[MAX_EDGES], iy[MAX_EDGES];
    static DepthOrder *order = NULL;
    static int orderCap = 0;
    Camera shaken;
    int i, k, n;

    // The shake of a lost run moves the whole view, as the web translates the
    // canvas (draw, sphere.js:5851). The ring and the dots take the same offset
    // by hand, below.
    shaken = *cam;
    if (fx) {
        shaken.cx += fx->offsetX;
        shaken.cy += fx->offsetY;
    }
    cam = &shaken;

    g_used = 0;
    stats->vertices = 0;
    stats->tiles = 0;
    stats->drawCalls = 0;

    glClearColor(theme->bg.r, theme->bg.g, theme->bg.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    // The sky goes down first, so every tile and every word sits on it.
    drawSky(cam, dt, sky, screenW, screenH);

    glUseProgram(g_program);
    glUniform2f(g_uScreen, (float)screenW, (float)screenH);
    glUniform1f(g_uFeather, (float)FEATHER);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, textTexture());
    glBindVertexArray(g_vao);

    // Back to front, the same order the web paints in.
    if (board->count > orderCap) {
        DepthOrder *grown = realloc(order, (size_t)board->count * sizeof(DepthOrder));
        if (!grown)
            return;
        order = grown;
        orderCap = board->count;
    }
    n = 0;
    for (i = 0; i < board->count; i++) {
        double z = vecDot(board->tiles[i].centre, cam->forward);
        if (z <= -0.12)
            continue;
        order[n].z = z;
        order[n].index = i;
        n++;
    }
    qsort(order, (size_t)n, sizeof(DepthOrder), depthCompare);

    for (i = 0; i < n; i++) {
        const Tile *tile = &board->tiles[order[i].index];
        double mx, my, minX, minY, maxX, maxY;
        double strokeW, half, radius, zCentre = order[i].z;
        double height, fcx, fcy, pop, flash;
        int visualReady;
        Rgba fill, stroke;
        int isFlag, isMine, recessed;

        if (tile->edges > MAX_EDGES)
            continue;

        renderProject(cam, tile->centre, &mx, &my);

        minX = maxX = mx;
        minY = maxY = my;
        for (k = 0; k < tile->edges; k++) {
            double sx, sy;
            renderProject(cam, tile->boundary[k], &sx, &sy);
            px[k] = sx;
            py[k] = sy;
            if (sx < minX)
                minX = sx;
            if (sx > maxX)
                maxX = sx;
            if (sy < minY)
                minY = sy;
            if (sy > maxY)
                maxY = sy;
        }

        if (maxX < 0 || minX > screenW || maxY < 0 || minY > screenH)
            continue;

        // The face of the tile, in 3D: every point moved along the tile's own
        // normal by the height, then projected again (liftProjected,
        // sphere.js:2443). A dug face is a real pit: its wall is nothing at the
        // middle of the ball and widens toward the rim, which a 2D shrink cannot
        // show.
        flash = 0.0;

        // A tile that is opened but still waiting for the wave looks closed and
        // stays at shell height, exactly as the web keeps it so a flood does not
        // pop (sphere.js:5996). Without this the whole flood appears at once and
        // the wave has nothing to show.
        visualReady = 1;
        if (game && order[i].index < game->count) {
            const Cell *cell = &game->cells[order[i].index];
            if (cell->revealed && game->clock < cell->dueAt && cell->anim < 0.98)
                visualReady = 0;
        }

        height = visualReady ? heightOf(game, order[i].index) : TIER_COVERED;
        // The tile under the cursor rises out of the shell, on any tier.
        if (game && order[i].index == cursor)
            height += HOVER_LIFT;
        recessed = height < -1e-6;
        {
            Vec fc;
            fc.x = tile->centre.x * (1.0 + height);
            fc.y = tile->centre.y * (1.0 + height);
            fc.z = tile->centre.z * (1.0 + height);
            renderProject(cam, fc, &fcx, &fcy);
            for (k = 0; k < tile->edges; k++) {
                Vec fb;
                fb.x = tile->boundary[k].x + tile->centre.x * height;
                fb.y = tile->boundary[k].y + tile->centre.y * height;
                fb.z = tile->boundary[k].z + tile->centre.z * height;
                renderProject(cam, fb, &ix[k], &iy[k]);
            }
        }

        // The web drops every face behind the rim: a folded polygon winds the
        // other way (facesViewer, sphere.js:2488), and its average depth must be
        // above -0.05.
        {
            double twiceArea = 0.0;
            double sumZ = zCentre;
            for (k = 0; k < tile->edges; k++) {
                int j = (k + 1) % tile->edges;
                twiceArea += px[k] * py[j] - px[j] * py[k];
                sumZ += vecDot(tile->boundary[k], cam->forward);
            }
            if (twiceArea >= 0.0 || sumZ / (double)(tile->edges + 1) <= -0.05)
                continue;
        }

        // The states, exactly as tileColors() gives them (sphere.js:5678):
        //
        //   marked     fill T.flagFill   stroke T.flagEdge, 2 px, no glyph
        //              "Flags: pure fill only, no glyph (color is enough)."
        //   open mine  fill T.mine       stroke T.mineEdge, 2 px, glyph "\u2739"
        //   open other fill T.well       stroke T.revealedEdge, 1.2 px
        //   covered    fill T.covered    stroke T.coveredEdge, 1.75 / 2 px
        isFlag = 0;
        isMine = 0;
        if (game && order[i].index < game->count) {
            const Cell *cell = &game->cells[order[i].index];
            if (cell->revealed && !visualReady) {
                fill = theme->covered;
                stroke = theme->coveredEdge;
            } else if (cell->revealed) {
                if (cell->mine) {
                    fill = theme->mine;
                    stroke = theme->mineEdge;
                    isMine = 1;
                } else {
                    fill = theme->well;
                    stroke = theme->revealedEdge;
                }
            } else if (cell->flagged) {
                fill = theme->flagFill;
                stroke = theme->flagEdge;
                isFlag = 1;
            } else {
                fill = theme->covered;
                stroke = theme->coveredEdge;
                // A closed tile under the cursor is nudged toward its edge ink,
                // so the hover reads on pure black as well as pure white
                // (draw, sphere.js:6176).
                if (order[i].index == cursor)
                    fill = mixColour(fill, theme->coveredEdge, 0.14);
            }

            // The reveal flash: a short mix toward the flash and the glow, as
            // the web does on a freshly opened face (sphere.js:5790). The
            // amount is kept, and applied to the face, the groove and the wall
            // together below, so the whole pit greys at once and not only its
            // floor.
            if (cell->revealed && visualReady && !cell->mine) {
                double age = game->clock - cell->pulseAt;
                if (age >= 0.0 && age < REVEAL_FLASH)
                    flash = 1.0 - age / REVEAL_FLASH;
            }
        } else {
            fill = theme->covered;
            stroke = theme->coveredEdge;
        }

        if (isFlag)
            strokeW = EDGE_FLAG;
        else if (isMine)
            strokeW = EDGE_MINE;
        else if (recessed)
            strokeW = EDGE_GROOVE;
        else
            strokeW = (tile->edges == 5) ? EDGE_PENT : EDGE_HEX;

        // A dug tile's groove rides the inset face in the valley colour.
        if (recessed)
            stroke = theme->valleyGroove;

        // The flash, applied now that the face and the groove are both known.
        if (flash > 0.0) {
            fill = mixColour(fill, theme->revealFlash, flash * 0.5);
            fill = mixColour(fill, theme->revealGlow, flash * 0.22);
            stroke = mixColour(stroke, theme->revealFlash, flash * 0.5);
            stroke = mixColour(stroke, theme->revealGlow, flash * 0.22);
        }
        half = strokeW * 0.5;

        // The reveal pop: a tile grows in from 86% of its face as the wave
        // reaches it (popProjected, sphere.js:5820; the factor at :6060). The
        // wall keeps the full face, so the pit is dug before the floor appears.
        pop = 1.0;
        if (game && order[i].index < game->count) {
            const Cell *cell = &game->cells[order[i].index];
            if (cell->revealed && visualReady && cell->anim < 0.995)
                pop = REVEAL_POP_MIN + cell->anim * (1.0 - REVEAL_POP_MIN);
        }
        if (pop < 1.0) {
            for (k = 0; k < tile->edges; k++) {
                ix[k] = fcx + (ix[k] - fcx) * pop;
                iy[k] = fcy + (iy[k] - fcy) * pop;
            }
        }

        radius = 0.0;
        for (k = 0; k < tile->edges; k++)
            radius += sqrt((ix[k] - fcx) * (ix[k] - fcx) + (iy[k] - fcy) * (iy[k] - fcy));
        radius /= (double)tile->edges;

        // The wall of a pit, on the edges whose neighbour is not as deep, so two
        // cleared tiles keep one flat floor between them. A raised tile gets a
        // wall on every edge (drawExtrusionSkirt, sphere.js:6172).
        if ((recessed || height > 1e-6) && game) {
            int raised = height > 1e-6;
            for (k = 0; k < tile->edges; k++) {
                int j = (k + 1) % tile->edges;
                int n = tile->edgeNeighbours ? tile->edgeNeighbours[k] : -1;
                double qx, qy, len, nw, nh;
                Rgba wall;

                if (!game)
                    continue;
                if (!raised) {
                    if (n < 0)
                        continue;
                    nh = heightOf(game, n);
                    // A wall only toward a neighbour on a higher tier: the same
                    // bucket or a deeper one stays open (skipNeighbor,
                    // sphere.js:5361 with :6031).
                    if (heightBucket(nh) >= heightBucket(height))
                        continue;
                }

                qx = (px[k] + px[j] + ix[k] + ix[j]) * 0.25 - fcx;
                qy = (py[k] + py[j] + iy[k] + iy[j]) * 0.25 - fcy;
                len = sqrt(qx * qx + qy * qy);
                if (len < 1e-6)
                    continue;
                nw = (-qx / len - qy / len) * 0.5 + 0.5;
                // The skirt shades off the theme's well colour, not the tile's
                // own fill (skirtFillFor, sphere.js:5325). It takes the same
                // flash as the face, so the wall greys with the pit.
                wall = skirtColour(theme->skirtFacing, theme->skirtAway, nw);
                if (flash > 0.0) {
                    wall = mixColour(wall, theme->revealFlash, flash * 0.5);
                    wall = mixColour(wall, theme->revealGlow, flash * 0.22);
                }

                pushVertex(px[k], py[k], wall, NO_EDGE, 0.0);
                pushVertex(px[j], py[j], wall, NO_EDGE, 0.0);
                pushVertex(ix[j], iy[j], wall, NO_EDGE, 0.0);
                pushVertex(px[k], py[k], wall, NO_EDGE, 0.0);
                pushVertex(ix[j], iy[j], wall, NO_EDGE, 0.0);
                pushVertex(ix[k], iy[k], wall, NO_EDGE, 0.0);
            }
        }

        // The fill first, so the stroke sits on top of it. It fans from the
        // sunken centre, so the face is one flat shape at its new depth.
        for (k = 0; k < tile->edges; k++) {
            int j = (k + 1) % tile->edges;
            pushVertex(fcx, fcy, fill, NO_EDGE, 0.0);
            pushVertex(ix[k], iy[k], fill, NO_EDGE, 0.0);
            pushVertex(ix[j], iy[j], fill, NO_EDGE, 0.0);
        }

        // One rectangle for each edge, running half a stroke past both ends so
        // the corners join, and antialiased by the fragment shader.
        for (k = 0; k < tile->edges; k++) {
            int j = (k + 1) % tile->edges;
            double ex = ix[j] - ix[k];
            double ey = iy[j] - iy[k];
            double len = sqrt(ex * ex + ey * ey);
            double ux, uy, nx, ny, midx, midy;
            double ax, ay, bx, by, extent;

            if (len < 1e-6)
                continue;
            ux = ex / len;
            uy = ey / len;
            nx = uy;
            ny = -ux;
            midx = 0.5 * (ix[k] + ix[j]) - fcx;
            midy = 0.5 * (iy[k] + iy[j]) - fcy;
            if (nx * midx + ny * midy < 0.0) {
                nx = -nx;
                ny = -ny;
            }
            // Half a stroke plus the fade on each side, and past both ends by
            // the same, so the corners of two edges overlap.
            extent = half + FEATHER;
            ax = ix[k] - ux * extent;
            ay = iy[k] - uy * extent;
            bx = ix[j] + ux * extent;
            by = iy[j] + uy * extent;

            pushVertex(ax + nx * extent, ay + ny * extent, stroke,
                extent, half);
            pushVertex(bx + nx * extent, by + ny * extent, stroke,
                extent, half);
            pushVertex(bx - nx * extent, by - ny * extent, stroke,
                -extent, half);
            pushVertex(ax + nx * extent, ay + ny * extent, stroke,
                extent, half);
            pushVertex(bx - nx * extent, by - ny * extent, stroke,
                -extent, half);
            pushVertex(ax - nx * extent, ay - ny * extent, stroke,
                -extent, half);
        }

        // The mark on an open tile: the count, or the mine star. Both are
        // screen-upright glyphs at the tile's middle, as paintCountMark() draws
        // them (sphere.js:5472, labels at :5747 and :5767).
        if (game && order[i].index < game->count && textTexture()) {
            const Cell *cell = &game->cells[order[i].index];
            // The star on an open mine is red, in the board's own red for a
            // mine (flagFill, #ff0000), instead of the web's black mineBurst.
            if (cell->revealed && visualReady && cell->mine)
                pushDigit(fcx, fcy, TEXT_BURST, theme->flagFill, theme->flagFill,
                    screenH, radius);
            else if (cell->revealed && visualReady && cell->count > 0)
                pushDigit(fcx, fcy, (int)cell->count, theme->text[cell->count],
                    theme->labelStroke, screenH, radius);
        }

        // The cursor: a ring outside the tile, in the web's hover colour, over a
        // dark band that carries it across a white well as well as the black
        // shell, and breathing slowly so the eye finds it again. While the board
        // follows, the ring holds the screen centre and the tile turns under it.
        if (game && order[i].index == cursor) {
            // The ring follows the tile's face, which is raised under the
            // cursor, not the shell footprint.
            double ax = follow ? cam->cx : fcx;
            double ay = follow ? cam->cy : fcy;
            double breathe = 0.5 - 0.5 * cos(game->clock * 6.283185307179586 / CURSOR_BREATH);
            double halo = CURSOR_HALO * (double)screenH / 720.0;

            pushCursorBand(tile, fcx, fcy, ix, iy, ax, ay, CURSOR_INNER,
                CURSOR_OUTER, halo, theme->covered, 0.85);
            pushCursorBand(tile, fcx, fcy, ix, iy, ax, ay, CURSOR_INNER,
                CURSOR_OUTER, 0.0, theme->hoverRing, 0.70 + 0.30 * breathe);
        }

        stats->tiles++;
    }

    if (fx)
        drawEndFx(fx, theme);

    // The HUD sits on the window and takes no part in the shake, as the web's
    // DOM readout does.
    if (menu) {
        drawMenuOverlay(menu, theme, screenW, screenH);
    } else {
        // Minus takes the readout and the hints away for a clear view of the
        // ball. The end banner stays, because it says how the run went.
        if (hud) {
            drawHud(game, theme, screenW, screenH);
            drawHints(theme, screenW, screenH);
        }
        drawBanner(game, theme, screenW, screenH);
    }

    if (g_used > 0) {
        glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(g_used * 11 * sizeof(float)),
            g_verts, GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei)g_used);
        stats->drawCalls = 1;
    }

    stats->vertices = (int)g_used;
}
