#ifndef RENDER_H
#define RENDER_H

#include "board.h"
#include "fx.h"
#include "game.h"
#include "themes.h"
#include "view.h"
#include "webcolors.h"

typedef struct {
    int vertices;    // vertices written this frame
    int tiles;       // tiles that faced the viewer and were on screen
    int drawCalls;
} RenderStats;

int renderInit(void);
void renderShutdown(void);

// Project the board and draw it: one vertex buffer, one draw call. `game` gives
// each tile its state (open, marked, mine), and `cursor` gets a ring. With
// `follow` on, the ring holds the screen centre and the ball turns under it;
// with it off, the ring sits on the tile. `fx` carries the shake, the ring and
// the dots of a lost run; it may be NULL.
//
// `menu` selects the start menu: the ball is drawn closed and dimmed, and the
// title and the three setting rows go over it in place of the HUD, the hints and
// the end banner. It is NULL in a game. `hud` hides the time, the mine count and
// the control hints when it is 0; the end banner stays. `dt` is the length of the
// frame in seconds, which the starfield needs to drift and twinkle. `sky` holds
// the theme's sky colours.
typedef struct {
    const char *sizeName;   // X-Small to X-Large
    int stars;              // 1 to 4, the mine rate of the menu
    const char *themeName;  // Dark, Light, Terra or Mars
    int row;                // 0 = board size, 1 = mine rate, 2 = theme
} Menu;

void renderBoard(const Board *board, const Camera *cam, const WebTheme *theme,
    const SkyStyle *sky, const Game *game, const Fx *fx, const Menu *menu,
    int cursor, int follow, int hud, double dt, int screenW, int screenH,
    RenderStats *stats);

#endif
