// The rules. A port of switch-poc/game/main.lua line for line, so the POC can
// be used as the oracle: the same press on the same board must give the same
// result, tile for tile. tools/trace.sh checks that.

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"

// The reveal wave, the web's own numbers (sphere.js:46-49). Each step away from
// the press waits 28 ms, and the wait stops growing at 880 ms. A tile closes 18%
// of its remaining growth in one 60 fps frame.
#define REVEAL_STEP_MS 28.0
#define REVEAL_CAP_MS  880.0
#define REVEAL_LERP    0.18

// The loss wave, the POC's numbers (main.lua BOOM_STEP and BOOM_CAP): a mine a
// step farther from the one you hit waits 42 ms more, up to 1.20 s.
#define BOOM_STEP_MS   42.0
#define BOOM_CAP_MS    1200.0

// A small generator for the mine shuffle. Any order is fine for a real game;
// the trace test does not use it, because both sides read the same mine list.
static unsigned g_rng = 1u;

static unsigned nextRandom(void)
{
    g_rng = g_rng * 1103515245u + 12345u;
    return (g_rng >> 16) & 0x7fffu;
}

const char *gameStateName(GameState state)
{
    switch (state) {
    case GAME_BOOM:
        return "boom";
    case GAME_WON:
        return "won";
    default:
        return "play";
    }
}

void gameInit(Game *game, const Board *board, int mines, unsigned seed)
{
    memset(game, 0, sizeof(*game));
    game->board = board;
    game->count = board->count;
    game->cells = calloc((size_t)(board->count > 0 ? board->count : 1), sizeof(Cell));
    game->mineLimit = mines;
    game->seed = seed;
    gameReset(game);
}

void gameFree(Game *game)
{
    free(game->cells);
    game->cells = NULL;
    game->count = 0;
}

void gameReset(Game *game)
{
    int i;
    if (!game->cells)
        return;
    for (i = 0; i < game->count; i++) {
        game->cells[i].mine = 0;
        game->cells[i].revealed = 0;
        game->cells[i].flagged = 0;
        game->cells[i].count = 0;
        game->cells[i].anim = 1.0;
        game->cells[i].dueAt = 0.0;
        game->cells[i].pulseAt = 0.0;
    }
    game->clock = 0.0;
    game->elapsed = 0.0;
    game->minesPlaced = 0;
    game->mineCount = 0;
    game->state = GAME_PLAY;
    game->detonator = -1;
    game->safeTotal = game->count;
    g_rng = game->seed ? game->seed : 1u;
}

// Say when this tile may start to grow, `steps` tiles away from the press.
static void scheduleReveal(Game *game, int index, int steps)
{
    Cell *cell = &game->cells[index];
    double delay = steps * REVEAL_STEP_MS;

    if (delay > REVEAL_CAP_MS)
        delay = REVEAL_CAP_MS;
    cell->dueAt = game->clock + delay / 1000.0;
    cell->pulseAt = cell->dueAt;
    cell->anim = 0.0;
}

void gameAdvance(Game *game, double dt)
{
    double grow;
    int i;

    if (!game->cells)
        return;
    game->clock += dt;

    // The timer starts on the first tile and stops when the run ends, as the
    // web's startTimer and stopTimer do (sphere.js:2769, :2782).
    if (game->state == GAME_PLAY && game->minesPlaced)
        game->elapsed += dt;

    // A 60 fps frame closes 18% of the gap; at any other rate the same time
    // closes the same share.
    grow = 1.0 - pow(1.0 - REVEAL_LERP, dt * 60.0);
    for (i = 0; i < game->count; i++) {
        Cell *cell = &game->cells[i];
        if (!cell->revealed || cell->anim >= 1.0)
            continue;
        if (game->clock < cell->dueAt)
            continue;
        cell->anim += (1.0 - cell->anim) * grow;
        if (cell->anim > 0.995)
            cell->anim = 1.0;
    }
}

// How many mines touch each tile.
static void computeCounts(Game *game)
{
    int i, k;
    for (i = 0; i < game->count; i++) {
        int n = 0;
        const Tile *tile = &game->board->tiles[i];
        for (k = 0; k < tile->ncount; k++) {
            if (game->cells[tile->neighbours[k]].mine)
                n++;
        }
        game->cells[i].count = (unsigned char)n;
    }
}

// The first tile you open is safe: no mine on it, and none around it.
static void placeMines(Game *game, int safeIndex)
{
    const Tile *tile = &game->board->tiles[safeIndex];
    unsigned char *forbidden = calloc((size_t)game->count, 1);
    int *candidates = malloc((size_t)game->count * sizeof(int));
    int n = 0, i, k, count;

    forbidden[safeIndex] = 1;
    for (k = 0; k < tile->ncount; k++)
        forbidden[tile->neighbours[k]] = 1;
    for (i = 0; i < game->count; i++) {
        if (!forbidden[i])
            candidates[n++] = i;
    }

    // Fisher-Yates, as the POC shuffles.
    for (i = n - 1; i > 0; i--) {
        int j = (int)(nextRandom() % (unsigned)(i + 1));
        int tmp = candidates[i];
        candidates[i] = candidates[j];
        candidates[j] = tmp;
    }

    count = game->mineLimit;
    if (count > n)
        count = n;
    if (count < 1)
        count = 1;
    for (i = 0; i < count; i++)
        game->cells[candidates[i]].mine = 1;

    game->mineCount = count;
    game->minesPlaced = 1;
    game->safeTotal = game->count - count;
    computeCounts(game);

    free(forbidden);
    free(candidates);
}

void gameSetMines(Game *game, const int *mines, int n)
{
    int i;
    gameReset(game);
    for (i = 0; i < n; i++) {
        if (mines[i] >= 0 && mines[i] < game->count)
            game->cells[mines[i]].mine = 1;
    }
    game->mineCount = n;
    game->minesPlaced = 1;
    game->safeTotal = game->count - n;
    computeCounts(game);
}

// Open every safe neighbour, and keep going from tiles with no mine around.
// Each step carries its distance from the press, so the wave can follow it.
static int floodFrom(Game *game, int startIndex)
{
    int *queue = malloc((size_t)game->count * 2 * sizeof(int));
    int *steps = malloc((size_t)game->count * 2 * sizeof(int));
    unsigned char *visited = calloc((size_t)game->count, 1);
    int head = 0, tail = 0, opened = 0;

    queue[tail] = startIndex;
    steps[tail] = 0;
    tail++;
    visited[startIndex] = 1;

    while (head < tail) {
        int index = queue[head];
        int distance = steps[head];
        const Tile *tile = &game->board->tiles[index];
        int k;
        head++;
        for (k = 0; k < tile->ncount; k++) {
            int n = tile->neighbours[k];
            Cell *other;
            if (visited[n])
                continue;
            visited[n] = 1;
            other = &game->cells[n];
            if (other->revealed || other->flagged || other->mine)
                continue;
            other->revealed = 1;
            scheduleReveal(game, n, distance + 1);
            opened++;
            if (other->count == 0) {
                queue[tail] = n;
                steps[tail] = distance + 1;
                tail++;
            }
        }
    }

    free(steps);

    free(visited);
    free(queue);
    return opened;
}

// Every mine is marked when the board is won, as the web game does.
static void checkWin(Game *game)
{
    int i;
    for (i = 0; i < game->count; i++) {
        if (!game->cells[i].mine && !game->cells[i].revealed)
            return;
    }
    game->state = GAME_WON;
    for (i = 0; i < game->count; i++) {
        if (game->cells[i].mine)
            game->cells[i].flagged = 1;
    }
}

// How many steps each tile is from the detonator, along the ball.
static void stepsFrom(Game *game, int start, int *steps)
{
    int *queue = malloc((size_t)game->count * sizeof(int));
    int head = 0, tail = 0, i;

    for (i = 0; i < game->count; i++)
        steps[i] = -1;
    steps[start] = 0;
    queue[tail++] = start;

    while (head < tail) {
        int index = queue[head++];
        const Tile *tile = &game->board->tiles[index];
        int k;
        for (k = 0; k < tile->ncount; k++) {
            int n = tile->neighbours[k];
            if (steps[n] >= 0)
                continue;
            steps[n] = steps[index] + 1;
            queue[tail++] = n;
        }
    }
    free(queue);
}

// The run ends: every mine that is still closed opens, in a wave that starts at
// the mine you hit and runs out over the ball (main.lua boom()).
static void boom(Game *game, int detonator)
{
    int *steps = malloc((size_t)game->count * sizeof(int));
    int i;

    game->state = GAME_BOOM;
    game->detonator = detonator;
    if (!steps)
        return;

    stepsFrom(game, detonator, steps);
    for (i = 0; i < game->count; i++) {
        Cell *cell = &game->cells[i];
        double delay;

        if (!cell->mine || cell->revealed)
            continue;
        cell->revealed = 1;
        // A mine with no path keeps the longest wait, as the POC does.
        delay = steps[i] >= 0 ? steps[i] * BOOM_STEP_MS : BOOM_CAP_MS;
        if (delay > BOOM_CAP_MS)
            delay = BOOM_CAP_MS;
        cell->dueAt = game->clock + delay / 1000.0;
        cell->pulseAt = cell->dueAt;
        cell->anim = 0.0;
    }
    free(steps);
}

static int revealTile(Game *game, int index)
{
    Cell *tile = &game->cells[index];

    if (game->state != GAME_PLAY || tile->revealed || tile->flagged)
        return 0;

    if (!game->minesPlaced)
        placeMines(game, index);

    tile->revealed = 1;
    scheduleReveal(game, index, 0);

    if (tile->mine) {
        boom(game, index);
        return 1;
    }

    if (tile->count == 0)
        floodFrom(game, index);
    checkWin(game);
    return 1;
}

// A press on an open number whose marks match the number opens the closed
// neighbours. A wrong mark can explode, as in the web game.
static int chordAt(Game *game, int index)
{
    Cell *tile = &game->cells[index];
    const Tile *geo;
    int flagged = 0, targets = 0, detonated = -1, k;

    if (game->state != GAME_PLAY || !tile->revealed)
        return 0;
    if (tile->mine || tile->count == 0)
        return 0;

    geo = &game->board->tiles[index];
    for (k = 0; k < geo->ncount; k++) {
        Cell *other = &game->cells[geo->neighbours[k]];
        if (other->flagged)
            flagged++;
        else if (!other->revealed)
            targets++;
    }

    if (flagged != (int)tile->count || targets == 0)
        return 0;

    for (k = 0; k < geo->ncount; k++) {
        int n = geo->neighbours[k];
        Cell *other = &game->cells[n];
        if (other->revealed || other->flagged)
            continue;
        other->revealed = 1;
        scheduleReveal(game, n, 1);
        if (other->mine) {
            if (detonated < 0)
                detonated = n;
        } else if (other->count == 0) {
            floodFrom(game, n);
        }
    }

    if (detonated >= 0) {
        boom(game, detonated);
        return 1;
    }
    checkWin(game);
    return 1;
}

int gamePress(Game *game, int index)
{
    if (index < 0 || index >= game->count)
        return 0;
    if (game->cells[index].revealed)
        return chordAt(game, index);
    return revealTile(game, index);
}

int gameMark(Game *game, int index)
{
    if (index < 0 || index >= game->count)
        return 0;
    if (game->state != GAME_PLAY || game->cells[index].revealed)
        return 0;
    game->cells[index].flagged = (unsigned char)!game->cells[index].flagged;
    return 1;
}
