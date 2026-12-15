// Hexsweeper GL: the board, the look, and now the rules.
//
// One vertex buffer, one draw call (render.c). Colours come from the web game
// (webcolors.h). The rules are in game.c and were checked against the LÖVE POC
// press by press (tools/trace.sh).
//
// Controls: left stick or d-pad moves the cursor, A opens or chords the tile,
// X marks it, Y starts a new sphere, Minus hides the readout and the hints,
// Plus opens the start menu (and leaves the game from the menu), right stick
// turns the board, ZL and ZR zoom it.

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include <switch.h>
#include <SDL2/SDL.h>
#include <GLES3/gl3.h>

#include "board.h"
#include "fx.h"
#include "game.h"
#include "render.h"
#include "text.h"
#include "webcolors.h"

//------------------------------------------------------------------------------
// Log
//------------------------------------------------------------------------------

#define LOG_DIR  "sdmc:/switch/hexsweeper-gl"
#define LOG_FILE LOG_DIR "/error.log"
#define DUMP_MARKER LOG_DIR "/dump-boards"
#define THEME_FILE LOG_DIR "/theme.txt"

static FILE *g_log = NULL;

static void logOpen(void)
{
    mkdir(LOG_DIR, 0777);
    g_log = fopen(LOG_FILE, "a");
}

static void logLine(const char *fmt, ...)
{
    va_list ap;
    if (!g_log)
        return;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
}

static void logClose(void)
{
    if (!g_log)
        return;
    fclose(g_log);
    g_log = NULL;
}

static int fileExists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

// The theme the player last chose, kept in a one line file. A missing file, or a
// name no theme has, opens on the first theme.
static int themeLoad(void)
{
    char line[32];
    FILE *in;
    int i, found = 0;

    in = fopen(THEME_FILE, "r");
    if (!in)
        return 0;
    if (!fgets(line, sizeof line, in)) {
        fclose(in);
        return 0;
    }
    fclose(in);
    for (i = 0; i < themeCount(); i++) {
        const Theme t = themeGet(i);
        size_t len = strlen(t.id);

        if (strncmp(line, t.id, len) == 0 &&
            (line[len] == '\n' || line[len] == '\r' || line[len] == 0)) {
            found = i;
            break;
        }
    }
    return found;
}

static void themeSave(int index)
{
    FILE *out = fopen(THEME_FILE, "w");

    if (!out)
        return;
    fprintf(out, "%s\n", themeGet(index).id);
    fclose(out);
}

//------------------------------------------------------------------------------
// The board sizes of the web game (sphere.js CONFIG).
//------------------------------------------------------------------------------

static const int SUBS[5] = { 4, 6, 10, 12, 15 };
static const char *SIZE_NAMES[5] = { "X-Small", "Small", "Medium", "Large",
    "X-Large" };

// The menu sets the mine rate in four steps, one to four stars. The web's rate is
// 17 per cent of the tiles (sphere.js CONFIG), so the menu opens on the step
// nearest to it.
static const int MINE_PERCENTS[4] = { 10, 15, 20, 25 };
#define MENU_LEVEL_DEFAULT 1    // 15 per cent

static int clampInt(int v, int lo, int hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static int mineMax(int tiles)
{
    int max = tiles - 9;
    return max < 1 ? 1 : max;
}

// The mine count of one menu step, rounded, within the board's limits.
static int levelMines(int tiles, int level)
{
    return clampInt((int)((double)tiles * (double)MINE_PERCENTS[level] / 100.0
        + 0.5), 1, mineMax(tiles));
}

// The menu step nearest to the rate the open run plays, so + -> menu shows the
// step that run came from.
static int levelForRate(int mines, int tiles)
{
    int level = 0, best = 0, i;

    if (tiles <= 0)
        return MENU_LEVEL_DEFAULT;
    for (i = 0; i < 4; i++) {
        int diff = MINE_PERCENTS[i] * tiles - mines * 100;

        if (diff < 0)
            diff = -diff;
        if (i == 0 || diff < best) {
            best = diff;
            level = i;
        }
    }
    return level;
}

static void dumpBoards(void)
{
    int i;
    for (i = 0; i < 5; i++) {
        Board board;
        char path[128];
        Uint32 t0, t1;
        int ok;

        t0 = SDL_GetTicks();
        ok = boardBuild(&board, SUBS[i]);
        t1 = SDL_GetTicks();
        if (ok != 0) {
            logLine("Board %d: build failed.", SUBS[i]);
            continue;
        }
        snprintf(path, sizeof(path), LOG_DIR "/tiles-%d.txt", SUBS[i]);
        ok = boardDump(&board, SUBS[i], path);
        logLine("Board %d: %d tiles, build %u ms, dump %s.",
            SUBS[i], board.count, (unsigned)(t1 - t0),
            ok == 0 ? "written" : "FAILED");
        boardFree(&board);
    }
}

//------------------------------------------------------------------------------
// View and state
//------------------------------------------------------------------------------

#define ORBIT_SPEED 2.2   // radians a second with the right stick at the edge
// ZL and ZR zoom the ball while held. The web takes its zoom from 0.55 to 2.25
// of its base scale (ZOOM_MIN, ZOOM_MAX, sphere.js:840); these run 0.60 to 2.20
// of the view the board opens with, at about 1.2 e-folds a second.
#define ZOOM_RATE 1.2
#define ZOOM_MIN  0.60
#define ZOOM_MAX  2.20
// The turn to the cursor is a spring, not a fixed-time tween. A tween restarts
// from a stop at every step, so a held stick jerks once per tile. A spring keeps
// the speed it has when the next step arrives, so a walk is one smooth turn.
// K and C are a critically damped pair: C = 2 * sqrt(K), settling in about
// a quarter of a second.
#define TURN_K   625.0    // pull toward the cursor, per second squared
#define TURN_C    50.0    // damping
#define TURN_MAX   4.0    // rad/s, so a long turn from free look cannot spin
#define STICK_DEAD  0.20
#define REPEAT_DELAY 300  // ms a held stick waits before it repeats
#define REPEAT_RATE  110  // ms between repeats

// devkitPro's SDL2 joystick does not use the SDL_CONTROLLER_BUTTON_* numbers.
// Its own order (SDL_sysjoystick.c, Switch):
//   0 A, 1 B, 2 X, 3 Y, 4 L-stick, 5 R-stick, 6 L, 7 R, 8 ZL, 9 ZR,
//   10 Plus, 11 Minus, 12 left, 13 up, 14 right, 15 down,
//   16..19 left stick directions, 20..23 right stick directions.
#define SWITCH_BTN_A     0
#define SWITCH_BTN_X     2
#define SWITCH_BTN_Y     3
#define SWITCH_BTN_PLUS  10
#define SWITCH_BTN_MINUS 11
#define SWITCH_BTN_ZL    8
#define SWITCH_BTN_ZR    9
#define SWITCH_BTN_LEFT  12
#define SWITCH_BTN_UP    13
#define SWITCH_BTN_RIGHT 14
#define SWITCH_BTN_DOWN  15

typedef struct {
    Camera cam;
    int sizeIndex;
    Board board;
    Game rules;
    int cursor;
    int follow;          // 1: the board turns to hold the cursor in the centre
    int stickHeld;
    Uint32 nextMove;   // ms, for the stick repeat

    double turnV;      // rad/s, the speed of the turn to the cursor
    double zoom;       // 1 is the view the board opens with
    int zlHeld, zrHeld;
    Theme theme;              // the palette and the sky of the chosen theme
    int themeIndex;
    Uint32 buildMs;
    Uint32 verts;

    Fx fx;                    // the shake, the ring and the dots of a lost run
    unsigned char *puffed;    // mines that have thrown their dots
    int boomFx;               // the detonator's burst is already away

    int menu;                 // 1: the start menu is up, no run going
    int menuRow;              // 0 = board size, 1 = mine count
    int menuLevel;            // 0 to 3, the mine rate the menu will start with
    int hud;                  // 1: the time, the mines left and the hints show
} App;

// Where the ball sits on the screen. Handheld is 1280x720, docked 1920x1080, so
// this runs again when the size changes.
static void layoutCamera(App *app, int screenW, int screenH)
{
    if (app->zoom <= 0.0)
        app->zoom = 1.0;
    app->cam.r = fmin(screenW, screenH) * 0.40 * app->zoom;
    app->cam.cx = screenW * 0.5;
    app->cam.cy = screenH * 0.56;
}

// Build the ball of one size, and keep it when that size is already built. This
// is the slow part, about a quarter of a second on X-Large, so it runs only when
// the size really changes.
static void buildBoard(App *app, int sizeIndex, int screenW, int screenH)
{
    Uint32 t0, t1;

    if (app->board.tiles && app->sizeIndex == sizeIndex)
        return;
    // The run, if one is open, points at the board that goes.
    if (app->rules.cells)
        gameFree(&app->rules);
    if (app->board.tiles)
        boardFree(&app->board);

    t0 = SDL_GetTicks();
    boardBuild(&app->board, SUBS[sizeIndex]);
    t1 = SDL_GetTicks();
    app->buildMs = t1 - t0;
    app->sizeIndex = sizeIndex;

    // The dots of a lost run belonged to the old board, and so did its burst.
    free(app->puffed);
    app->puffed = calloc((size_t)app->board.count, 1);
    fxReset(&app->fx);
    app->boomFx = 0;

    // Front on the first tile, as the POC opens.
    cameraLook(&app->cam, app->board.tiles[0].centre);
    layoutCamera(app, screenW, screenH);

    logLine("Board %s: %d tiles, build %u ms.", SIZE_NAMES[sizeIndex],
        app->board.count, (unsigned)app->buildMs);
}

// Start a run on the board that is built, with the menu's mine step, 0 to 3. The
// ball stays as it is, so a start costs no build.
static void startRun(App *app, int level, int screenW, int screenH)
{
    int mines = levelMines(app->board.count, level);

    if (app->rules.cells)
        gameFree(&app->rules);
    gameInit(&app->rules, &app->board, mines, (unsigned)(SDL_GetTicks() | 1u));
    app->cursor = 0;
    app->follow = 1;
    app->stickHeld = 0;
    app->nextMove = 0;
    app->turnV = 0.0;
    if (app->puffed)
        memset(app->puffed, 0, (size_t)app->board.count);
    fxReset(&app->fx);
    app->boomFx = 0;

    // Front on the first tile, as the POC opens.
    cameraLook(&app->cam, app->board.tiles[0].centre);
    layoutCamera(app, screenW, screenH);

    logLine("Run: %s, %d tiles, %d mines.", SIZE_NAMES[app->sizeIndex],
        app->board.count, mines);
}

// The axis and angle that take the current front to `target`, or 0 if the front
// already points at it. turnFromView() in main.lua.
static int turnFromView(const App *app, Vec target, Vec *axis, double *angle)
{
    double d = vecDot(app->cam.forward, target);
    double len;

    if (d > 1.0)
        d = 1.0;
    if (d < -1.0)
        d = -1.0;
    if (d > 0.99995)
        return 0;

    *axis = vecCross(app->cam.forward, target);
    len = sqrt(vecDot(*axis, *axis));
    if (len < 1e-9)
        return 0;
    axis->x /= len;
    axis->y /= len;
    axis->z /= len;
    *angle = acos(d);
    return 1;
}

// The frame the board has when the turn is done. The stick choice uses this, so
// a press means the same direction whatever the turn has reached. settledBasis()
// in main.lua.
static void settledBasis(const App *app, Vec target, Vec *right, Vec *up)
{
    Vec axis;
    double angle;

    *right = app->cam.right;
    *up = app->cam.up;
    if (!turnFromView(app, target, &axis, &angle))
        return;
    *right = vecRotate(axis, angle, app->cam.right);
    *up = vecRotate(axis, angle, app->cam.up);
}

static void moveCursor(App *app, double dx, double dy);

// The start menu: up and down pick a row, left and right change the value. A new
// size takes the menu's mine step, as the POC's menu does. The theme row wraps
// around, and the choice is saved.
static void menuStep(App *app, int dx, int dy, int screenW, int screenH)
{
    if (dy != 0)
        app->menuRow = clampInt(app->menuRow + (dy > 0 ? 1 : -1), 0, 2);

    if (dx == 0)
        return;
    if (app->menuRow == 0) {
        int index = app->sizeIndex + (dx > 0 ? 1 : -1);

        if (index < 0 || index > 4 || index == app->sizeIndex)
            return;
        // The ball behind the words is the board that will be played.
        buildBoard(app, index, screenW, screenH);
        logLine("Menu: %s, %d tiles, %d mines.", SIZE_NAMES[index],
            app->board.count, levelMines(app->board.count, app->menuLevel));
        return;
    }
    if (app->menuRow == 1) {
        app->menuLevel = clampInt(app->menuLevel + (dx > 0 ? 1 : -1), 0, 3);
        logLine("Menu: %d per cent, %d mines of %d.",
            MINE_PERCENTS[app->menuLevel],
            levelMines(app->board.count, app->menuLevel), app->board.count);
        return;
    }

    // The theme wraps, and it takes effect on the next frame: the board does not
    // change, so there is nothing to build.
    app->themeIndex = (app->themeIndex + (dx > 0 ? 1 : -1) + themeCount())
        % themeCount();
    app->theme = themeGet(app->themeIndex);
    themeSave(app->themeIndex);
    logLine("Menu: theme %s.", app->theme.name);
}

// The stick and the D-pad walk the board in a game and the rows in the menu.
static void menuOrCursor(App *app, double dx, double dy, int screenW,
    int screenH)
{
    if (!app->menu) {
        moveCursor(app, dx, dy);
        return;
    }
    menuStep(app, dx > 0.0 ? 1 : (dx < 0.0 ? -1 : 0),
        dy > 0.0 ? 1 : (dy < 0.0 ? -1 : 0), screenW, screenH);
}

// Move the cursor to the neighbour that lies closest to the pressed screen
// direction, in the frame the board will settle into. Down is positive y, as the
// stick reports it.
static void moveCursor(App *app, double dx, double dy)
{
    const Tile *tile;
    Vec aimForward, aimRight, aimUp;
    double best = 0.20;
    int bestIndex = -1, k;

    if (!app->board.tiles || app->cursor < 0 || app->cursor >= app->board.count)
        return;
    tile = &app->board.tiles[app->cursor];

    // A press takes the camera back from the right stick, whatever happens next:
    // a press after a look must always bring the board under the cursor again.
    app->follow = 1;
    aimForward = tile->centre;
    settledBasis(app, aimForward, &aimRight, &aimUp);

    for (k = 0; k < tile->ncount; k++) {
        int n = tile->neighbours[k];
        Vec other = app->board.tiles[n].centre;
        double sx, sy, len, score;

        // Tiles on the far side of the ball are out of sight, so skip them.
        if (vecDot(other, aimForward) <= 0.0)
            continue;
        sx = vecDot(other, aimRight);
        sy = -vecDot(other, aimUp);
        len = sqrt(sx * sx + sy * sy);
        if (len < 0.001)
            continue;
        score = (dx * sx + dy * sy) / len;
        if (score > best) {
            best = score;
            bestIndex = n;
        }
    }

    if (bestIndex >= 0)
        app->cursor = bestIndex;
}

// Turn the board so the cursor tile comes to the centre. The spring runs every
// frame, so the camera also comes back on its own after the board was turned by
// hand, and a held stick walks without a stop between tiles.
static void updateTurn(App *app, double dt)
{
    Vec target, axis;
    double angle, accel, step;

    if (!app->follow || app->menu) {
        app->turnV = 0.0;
        return;
    }
    if (!app->board.tiles || app->cursor < 0 || app->cursor >= app->board.count)
        return;

    target = app->board.tiles[app->cursor].centre;
    if (!turnFromView(app, target, &axis, &angle)) {
        app->turnV = 0.0;
        return;
    }

    // Spring toward the cursor, then take the step along the axis.
    accel = TURN_K * angle - TURN_C * app->turnV;
    app->turnV += accel * dt;
    if (app->turnV < 0.0)
        app->turnV = 0.0;
    if (app->turnV > TURN_MAX)
        app->turnV = TURN_MAX;

    step = app->turnV * dt;
    if (step > angle)
        step = angle;          // never turn past the cursor

    app->cam.forward = vecRotate(axis, step, app->cam.forward);
    app->cam.right = vecRotate(axis, step, app->cam.right);
    app->cam.up = vecRotate(axis, step, app->cam.up);
    cameraSquare(&app->cam);
}

// A fresh run on the same board size: new mines, cleared marks, no effects left
// over. The web's requestReset (sphere.js:1778) does the same.
static void newRun(App *app)
{
    app->follow = 1;
    app->rules.seed = (unsigned)(SDL_GetTicks() | 1u);
    gameReset(&app->rules);
    if (app->puffed)
        memset(app->puffed, 0, (size_t)app->rules.count);
    fxReset(&app->fx);
    app->boomFx = 0;
}

// The start menu comes back over the ball that is being played, with the size
// and the mine count of that run already in the rows.
static void openMenu(App *app, int screenW, int screenH)
{
    app->menu = 1;
    app->menuRow = 0;
    app->menuLevel = levelForRate(app->rules.mineLimit, app->rules.count);
    app->stickHeld = 0;
    app->nextMove = 0;
    app->turnV = 0.0;
    // The menu shows the ball at the view the board opens with.
    app->zoom = 1.0;
    layoutCamera(app, screenW, screenH);
    logLine("Menu: %s, %d per cent.", SIZE_NAMES[app->sizeIndex],
        MINE_PERCENTS[app->menuLevel]);
}

// The detonator: the view shakes, one ring grows out of it, and 48 dots fall// away (startLoseFx, sphere.js:3354). The ring runs at the web's speed: 0.018 of
// the ball's radius a frame, but never less than 2.8 px (:3401).
static void startBoomFx(App *app, int screenH)
{
    double x = 0.0, y = 0.0, speed, scale;
    int d = app->rules.detonator;

    scale = (double)screenH / 720.0;
    app->boomFx = 1;
    if (d < 0 || d >= app->board.count) {
        fxLoseBurst(&app->fx, app->cam.cx, app->cam.cy, 0.0, scale,
            &app->theme.colors);
        return;
    }
    renderProject(&app->cam, app->board.tiles[d].centre, &x, &y);
    speed = 0.018 * app->cam.r * 60.0;
    if (speed < 2.8 * scale * 60.0)
        speed = 2.8 * scale * 60.0;
    fxLoseBurst(&app->fx, x, y, speed, scale, &app->theme.colors);
}

// Six dots from each mine as the wave opens it, and none from the far side of
// the ball (tickEndFx, sphere.js:3485).
static void spawnMineDots(App *app)
{
    int i;

    if (!app->puffed)
        return;
    for (i = 0; i < app->rules.count; i++) {
        const Cell *cell = &app->rules.cells[i];
        double x, y, z;

        if (!cell->mine || cell->anim <= 0.0 || app->puffed[i])
            continue;
        app->puffed[i] = 1;
        z = vecDot(app->board.tiles[i].centre, app->cam.forward);
        if (z <= 0.0)
            continue;
        renderProject(&app->cam, app->board.tiles[i].centre, &x, &y);
        fxMinePuff(&app->fx, x, y, &app->theme.colors);
    }
}

int main(int argc, char *argv[])
{
    SDL_Window *window = NULL;
    SDL_GLContext gl = NULL;
    SDL_Event event;
    SDL_Joystick *pad = NULL;
    App app;
    RenderStats stats;
    int running = 1;
    int drawW = 1280, drawH = 720;
    Uint32 fpsT0, frames = 0;
    Uint32 lastTicks;

    memset(&app, 0, sizeof(app));
    memset(&stats, 0, sizeof(stats));

    logOpen();
    logLine("");
    logLine("Hexsweeper GL. Run started.");

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK) < 0) {
        logLine("SDL_Init failed: %s", SDL_GetError());
        logClose();
        return 1;
    }
    logLine("SDL %d.%d.%d, video driver %s.",
        SDL_MAJOR_VERSION, SDL_MINOR_VERSION, SDL_PATCHLEVEL,
        SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "none");

    if (fileExists(DUMP_MARKER)) {
        logLine("Dump marker found. Building the boards.");
        dumpBoards();
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    // A 1.75 px line without smoothing breaks into dots. The web is antialiased
    // by the canvas. Try 4 samples, then 2, then none.
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 4);

    // Docked is 1920x1080, handheld 1280x720. Take the size the console reports
    // instead of asking for 720p and staying there.
    {
        SDL_DisplayMode mode;
        if (SDL_GetDesktopDisplayMode(0, &mode) == 0 && mode.w > 0 && mode.h > 0) {
            logLine("Display: %dx%d at %d Hz.", mode.w, mode.h, mode.refresh_rate);
        } else {
            mode.w = 1280;
            mode.h = 720;
            logLine("Display size unknown. Using 1280x720.");
        }
        static const int samples[3] = { 4, 2, 0 };
        int s;
        for (s = 0; s < 3; s++) {
            SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, samples[s] > 0 ? 1 : 0);
            SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, samples[s]);
            window = SDL_CreateWindow("Hexsweeper GL", SDL_WINDOWPOS_CENTERED,
                SDL_WINDOWPOS_CENTERED, mode.w, mode.h, SDL_WINDOW_OPENGL);
            if (window)
                break;
            logLine("No window with %dx smoothing (%s).", samples[s],
                SDL_GetError());
        }
    }
    if (!window) {
        logLine("SDL_CreateWindow failed: %s", SDL_GetError());
        SDL_Quit();
        logClose();
        return 1;
    }

    gl = SDL_GL_CreateContext(window);
    if (!gl) {
        logLine("SDL_GL_CreateContext failed: %s", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        logClose();
        return 1;
    }
    SDL_GL_SetSwapInterval(1);
    SDL_GL_GetDrawableSize(window, &drawW, &drawH);
    glViewport(0, 0, drawW, drawH);
    {
        GLint samples = 0;
        glGetIntegerv(GL_SAMPLES, &samples);
        // GL ES has no switch for this: a buffer with samples is smoothed.
        logLine("Smoothing: %d samples.", (int)samples);
    }

    logLine("GL_VERSION %s", (const char *)glGetString(GL_VERSION));
    logLine("Drawable %dx%d.", drawW, drawH);

    if (renderInit() != 0) {
        logLine("Renderer failed. Stop.");
        SDL_GL_DeleteContext(gl);
        SDL_DestroyWindow(window);
        SDL_Quit();
        logClose();
        return 1;
    }
    logLine("Renderer ready: one buffer, one draw call for the board.");

    // The digits come from romfs:/font.ttf inside the .nro.
    if (romfsInit() != 0)
        logLine("romfs failed. No font: counts stay hidden.");
    else if (textInit() != 0)
        logLine("Digits: no font. Counts stay hidden.");
    else
        logLine("Digits ready.");

    if (SDL_NumJoysticks() > 0) {
        pad = SDL_JoystickOpen(0);
        if (pad) {
            logLine("Pad: %s, %d axes, %d buttons.", SDL_JoystickName(pad),
                SDL_JoystickNumAxes(pad), SDL_JoystickNumButtons(pad));
        }
    }

    // Start on L: big enough to show the detail, small enough to read, with the
    // theme the player chose last, or Dark on a first start.
    app.themeIndex = themeLoad();
    app.theme = themeGet(app.themeIndex);
    buildBoard(&app, 3, drawW, drawH);
    // The start menu comes up first, with the default step, over the ball.
    app.menu = 1;
    app.menuRow = 0;
    app.menuLevel = MENU_LEVEL_DEFAULT;
    app.hud = 1;

    fpsT0 = SDL_GetTicks();
    lastTicks = fpsT0;

    while (running) {
        Uint32 now = SDL_GetTicks();
        double dt = (double)(now - lastTicks) / 1000.0;
        double rx = 0.0, ry = 0.0;

        if (dt > 0.05)
            dt = 0.05;
        lastTicks = now;

        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                running = 0;
            } else if (event.type == SDL_JOYBUTTONDOWN) {
                int b = event.jbutton.button;
                // 16..23 are stick directions, which come with the axes too.
                if (b >= 16 && b <= 23)
                    continue;
                // The zoom buttons hold, so they are read with the sticks below.
                if (b == SWITCH_BTN_ZL) {
                    app.zlHeld = 1;
                    continue;
                }
                if (b == SWITCH_BTN_ZR) {
                    app.zrHeld = 1;
                    continue;
                }
                logLine("Button %d pressed at tile %d.", b, app.cursor);
                if (b == SWITCH_BTN_PLUS) {
                    // In a game, + goes back to the menu. In the menu, it leaves.
                    if (app.menu)
                        running = 0;
                    else
                        openMenu(&app, drawW, drawH);
                } else if (b == SWITCH_BTN_Y) {
                    // Y starts a new sphere. The menu sets the size and the mines.
                    if (!app.menu) {
                        newRun(&app);
                        logLine("New sphere, %d mines.", app.rules.mineLimit);
                    }
                } else if (b == SWITCH_BTN_MINUS) {
                    // - hides the time, the mines left and the hints.
                    app.hud = !app.hud;
                    logLine("Readout and hints %s.",
                        app.hud ? "shown" : "hidden");
                } else if (b == SWITCH_BTN_A) {
                    // A finished board starts a new run on the next press, as the
                    // web's tap does (sphere.js:6614).
                    if (app.menu) {
                        // The menu already built the ball, so this is quick.
                        buildBoard(&app, app.sizeIndex, drawW, drawH);
                        startRun(&app, app.menuLevel, drawW, drawH);
                        app.menu = 0;
                        app.menuRow = 0;
                    } else if (app.rules.state != GAME_PLAY) {
                        newRun(&app);
                        logLine("New sphere after the run, %d mines.",
                            app.rules.mineLimit);
                    } else if (gamePress(&app.rules, app.cursor)) {
                        int i, open = 0, marks = 0;
                        for (i = 0; i < app.rules.count; i++) {
                            if (app.rules.cells[i].revealed)
                                open++;
                            if (app.rules.cells[i].flagged)
                                marks++;
                        }
                        logLine("Tile %d: %s, %d open of %d safe, %d marks, %d mines.",
                            app.cursor, gameStateName(app.rules.state), open,
                            app.rules.safeTotal, marks, app.rules.mineCount);
                    }
                } else if (b == SWITCH_BTN_X) {
                    gameMark(&app.rules, app.cursor);
                } else if (b == SWITCH_BTN_LEFT) {
                    menuOrCursor(&app, -1.0, 0.0, drawW, drawH);
                } else if (b == SWITCH_BTN_RIGHT) {
                    menuOrCursor(&app, 1.0, 0.0, drawW, drawH);
                } else if (b == SWITCH_BTN_UP) {
                    menuOrCursor(&app, 0.0, -1.0, drawW, drawH);
                } else if (b == SWITCH_BTN_DOWN) {
                    menuOrCursor(&app, 0.0, 1.0, drawW, drawH);
                }
            } else if (event.type == SDL_JOYBUTTONUP) {
                int b = event.jbutton.button;
                if (b == SWITCH_BTN_ZL)
                    app.zlHeld = 0;
                else if (b == SWITCH_BTN_ZR)
                    app.zrHeld = 0;
            } else if (event.type == SDL_WINDOWEVENT &&
                event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                // Docked or undocked while running: take the new size.
                SDL_GL_GetDrawableSize(window, &drawW, &drawH);
                glViewport(0, 0, drawW, drawH);
                layoutCamera(&app, drawW, drawH);
                logLine("Size changed to %dx%d.", drawW, drawH);
            } else if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE) {
                running = 0;
            }
        }

        {
            double lx = 0.0, ly = 0.0;

            if (pad) {
                // Switch: 0 leftx, 1 lefty, 2 rightx, 3 righty.
                lx = SDL_JoystickGetAxis(pad, 0) / 32767.0;
                ly = SDL_JoystickGetAxis(pad, 1) / 32767.0;
                rx = SDL_JoystickGetAxis(pad, 2) / 32767.0;
                ry = SDL_JoystickGetAxis(pad, 3) / 32767.0;
                if (fabs(lx) < STICK_DEAD)
                    lx = 0.0;
                if (fabs(ly) < STICK_DEAD)
                    ly = 0.0;
                if (fabs(rx) < STICK_DEAD)
                    rx = 0.0;
                if (fabs(ry) < STICK_DEAD)
                    ry = 0.0;
            }

            // The right stick turns the board by hand, and takes over from the
            // automatic turn. It stays in control until the cursor is moved.
            if (rx != 0.0 || ry != 0.0) {
                double yaw = -rx * ORBIT_SPEED * dt;
                double pitch = ry * ORBIT_SPEED * dt;

                app.cam.forward = vecRotate(app.cam.up, yaw, app.cam.forward);
                app.cam.right = vecRotate(app.cam.up, yaw, app.cam.right);
                app.cam.forward = vecRotate(app.cam.right, pitch, app.cam.forward);
                app.cam.up = vecRotate(app.cam.right, pitch, app.cam.up);
                cameraSquare(&app.cam);
                app.follow = 0;
            }

            // One tile a press: the first at once, then after a wait and at a
            // steady rate, as main.lua does with REPEAT_DELAY and REPEAT_RATE.
            if (lx == 0.0 && ly == 0.0) {
                app.stickHeld = 0;
            } else if (!app.stickHeld) {
                menuOrCursor(&app, lx, ly, drawW, drawH);
                app.stickHeld = 1;
                app.nextMove = now + REPEAT_DELAY;
            } else if ((Sint32)(now - app.nextMove) >= 0) {
                menuOrCursor(&app, lx, ly, drawW, drawH);
                app.nextMove = now + REPEAT_RATE;
            }
        }

        // ZL and ZR zoom the ball while they are held.
        if (app.zlHeld || app.zrHeld) {
            double step = exp(ZOOM_RATE * dt);

            if (app.zrHeld)
                app.zoom *= step;
            if (app.zlHeld)
                app.zoom /= step;
            if (app.zoom < ZOOM_MIN)
                app.zoom = ZOOM_MIN;
            if (app.zoom > ZOOM_MAX)
                app.zoom = ZOOM_MAX;
            layoutCamera(&app, drawW, drawH);
        }

        // Hold the cursor in the centre of the screen; the ball turns under it.
        updateTurn(&app, dt);

        // The reveal wave: tiles grow in, a step at a time, from the press.
        gameAdvance(&app.rules, dt);

        // A lost run: the burst on the frame the boom starts, then a puff from
        // every mine as the wave reaches it.
        if (app.rules.state == GAME_BOOM) {
            if (!app.boomFx)
                startBoomFx(&app, drawH);
            else
                spawnMineDots(&app);
        }
        fxAdvance(&app.fx, dt);

        if (app.menu) {
            // The menu turns the ball slowly, as the web's ambient spin does
            // (AMBIENT_SPIN_RAD_PER_MS, sphere.js).
            Menu menu;
            double yaw = 0.045 * dt;

            app.cam.forward = vecRotate(app.cam.up, yaw, app.cam.forward);
            app.cam.right = vecRotate(app.cam.up, yaw, app.cam.right);
            cameraSquare(&app.cam);

            menu.sizeName = SIZE_NAMES[app.sizeIndex];
            menu.stars = app.menuLevel + 1;
            menu.themeName = app.theme.name;
            menu.row = app.menuRow;
            renderBoard(&app.board, &app.cam, &app.theme.colors, &app.theme.sky,
                NULL, NULL, &menu, -1, 0, app.hud, dt, drawW, drawH, &stats);
        } else {
            renderBoard(&app.board, &app.cam, &app.theme.colors, &app.theme.sky,
                &app.rules, &app.fx, NULL, app.cursor, app.follow, app.hud, dt,
                drawW, drawH, &stats);
        }
        SDL_GL_SwapWindow(window);
        app.verts = (Uint32)stats.vertices;

        frames++;
        if (SDL_GetTicks() - fpsT0 >= 1000) {
            Uint32 ms = SDL_GetTicks() - fpsT0;
            logLine("%u fps, %.1f ms, %d tiles, %d vertices, %d draw call(s).",
                (unsigned)frames, (double)ms / (double)frames,
                stats.tiles, stats.vertices, stats.drawCalls);
            frames = 0;
            fpsT0 = SDL_GetTicks();
        }
    }

    if (pad)
        SDL_JoystickClose(pad);
    free(app.puffed);
    textShutdown();
    renderShutdown();
    gameFree(&app.rules);
    boardFree(&app.board);
    logLine("Stop. glGetError 0x%04x.", (unsigned)glGetError());
    SDL_GL_DeleteContext(gl);
    SDL_DestroyWindow(window);
    SDL_Quit();
    logClose();
    return 0;
}
