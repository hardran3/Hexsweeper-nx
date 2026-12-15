#ifndef BOARD_H
#define BOARD_H

// The board: the same Goldberg dual of a subdivided icosahedron as the web game
// (src-repo/sphere/sphere.js) and as switch-poc/game/main.lua.
//
// One tile is one vertex of the subdivided icosahedron. Its boundary is the ring
// of the face centres around that vertex, sorted by angle. Two tiles are
// neighbours when they share one boundary edge.

typedef struct {
    double x, y, z;
} Vec;

typedef struct {
    Vec centre;        // unit vector, the tile's middle
    Vec *boundary;     // edges points, in order, unit vectors
    int edges;         // 5 (pentagon) or 6 (hexagon)
    int ncount;        // neighbours
    int *neighbours;   // tile indices, ascending
    int *edgeNeighbours; // one per boundary edge: the tile across it, or -1
} Tile;

typedef struct {
    int count;
    Tile *tiles;
} Board;

// Build the board for a subdivision count (4, 6, 10, 12, 15 in the game).
// Returns 0 on success.
int boardBuild(Board *board, int subdivisions);

void boardFree(Board *board);

// Write the tiles to a text file, one tile on each line. Used to check the port
// against the LÖVE POC: the two dumps must be identical.
int boardDump(const Board *board, int subdivisions, const char *path);

#endif
