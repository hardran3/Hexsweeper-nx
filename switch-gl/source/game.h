#ifndef GAME_H
#define GAME_H

#include "board.h"

// The rules of the game, with no drawing and no input in them. They are a port
// of switch-poc/game/main.lua (placeMines, floodFrom, revealTile, chordAt,
// markTile, checkWin), which was itself checked against the web game.

typedef enum {
    GAME_PLAY,
    GAME_BOOM,
    GAME_WON
} GameState;

typedef struct {
    unsigned char mine;
    unsigned char revealed;
    unsigned char flagged;
    unsigned char count;      // mines around this tile

    // The reveal wave: this tile grows 0.86 to 1.0 once its turn comes, and
    // flashes for a moment after (sphere.js:3567, :5790).
    double anim;              // 0 to 1
    double dueAt;             // when the growth may start, in game clock
    double pulseAt;           // when the flash starts, in game clock
} Cell;

typedef struct {
    const Board *board;
    Cell *cells;
    int count;

    int mineLimit;            // how many mines to place (the menu value)
    int minesPlaced;
    int mineCount;
    int safeTotal;

    GameState state;
    int detonator;            // the tile that ended the run, or -1
    unsigned seed;
    double clock;             // seconds since the board started
    double elapsed;           // seconds since the first tile opened
} Game;

// Wire a board to the rules. `mines` is the planned mine count.
void gameInit(Game *game, const Board *board, int mines, unsigned seed);
void gameFree(Game *game);

// Clear the board for a new run. The board geometry is kept.
void gameReset(Game *game);

// Move the reveal wave on by `dt` seconds. Call once a frame.
void gameAdvance(Game *game, double dt);

// A button: opens a closed tile, or chords an open number. Returns 1 if the
// board changed.
int gamePress(Game *game, int index);

// X button: marks or unmarks a closed tile.
int gameMark(Game *game, int index);

// The mine list, for a traced game. Read from a trace file so both sides place
// the same mines without needing the same random generator.
void gameSetMines(Game *game, const int *mines, int n);

const char *gameStateName(GameState state);

#endif
