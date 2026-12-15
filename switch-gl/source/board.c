// The board port. This is a line-for-line port of two functions in
// switch-poc/game/main.lua: subdivide() and buildDual(). The order of the tiles,
// the rounding of the point keys and the angle sort are the same on purpose, so
// a tile index means the same tile on both sides. A dump test checks that.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board.h"

#define PHI 1.618033988749895

// The 12 corners and 20 faces of an icosahedron. The same numbers as the web
// game. Faces are 0-based here, 1-based in Lua.
static const double ICO_V[12][3] = {
    { -1, PHI, 0 }, { 1, PHI, 0 }, { -1, -PHI, 0 }, { 1, -PHI, 0 },
    { 0, -1, PHI }, { 0, 1, PHI }, { 0, -1, -PHI }, { 0, 1, -PHI },
    { PHI, 0, -1 }, { PHI, 0, 1 }, { -PHI, 0, -1 }, { -PHI, 0, 1 },
};

static const int ICO_F[20][3] = {
    { 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 }, { 0, 10, 11 },
    { 1, 5, 9 }, { 5, 11, 4 }, { 11, 10, 2 }, { 10, 7, 6 }, { 7, 1, 8 },
    { 3, 9, 4 }, { 3, 4, 2 }, { 3, 2, 6 }, { 3, 6, 8 }, { 3, 8, 9 },
    { 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 }, { 8, 6, 7 }, { 9, 8, 1 },
};

//------------------------------------------------------------------------------
// Small vector helpers
//------------------------------------------------------------------------------

static Vec v3(double x, double y, double z)
{
    Vec v;
    v.x = x;
    v.y = y;
    v.z = z;
    return v;
}

static Vec vsub(Vec a, Vec b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }

static double vdot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

static Vec vcross(Vec a, Vec b)
{
    return v3(a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x);
}

// Same as normalize(v, radius) in the POC.
static Vec vnorm(Vec v, double radius)
{
    double len = sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    double s;
    if (len == 0.0)
        len = 1.0;
    s = radius / len;
    return v3(v.x * s, v.y * s, v.z * s);
}

//------------------------------------------------------------------------------
// Point keys. A tiny negative value must not print as "-0.00000", or one corner
// splits into two and the tile count is wrong. Same rounding as the POC.
//------------------------------------------------------------------------------

static void keyPart(double x, char *out, size_t n)
{
    double rounded = floor(x * 100000.0 + 0.5) / 100000.0;
    if (rounded == 0.0)
        snprintf(out, n, "0.00000");
    else
        snprintf(out, n, "%.5f", rounded);
}

static void vkey(Vec v, char *out, size_t n)
{
    char a[32], b[32], c[32];
    keyPart(v.x, a, sizeof(a));
    keyPart(v.y, b, sizeof(b));
    keyPart(v.z, c, sizeof(c));
    snprintf(out, n, "%s,%s,%s", a, b, c);
}

//------------------------------------------------------------------------------
// A string to int map, open addressing. Enough for about 30,000 points.
//------------------------------------------------------------------------------

#define KEY_LEN 96

typedef struct {
    char key[KEY_LEN];
    int value;
    int used;
} Slot;

typedef struct {
    Slot *slots;
    size_t cap;
    size_t count;
} Map;

static unsigned long fnv1a(const char *s)
{
    unsigned long h = 2166136261u;
    while (*s) {
        h ^= (unsigned char)*s++;
        h *= 16777619u;
        h &= 0xffffffffu;
    }
    return h;
}

static void mapInit(Map *m, size_t cap)
{
    m->slots = calloc(cap, sizeof(Slot));
    m->cap = cap;
    m->count = 0;
}

static void mapFree(Map *m)
{
    free(m->slots);
    m->slots = NULL;
    m->cap = m->count = 0;
}

// Returns -1 when the key is not there.
static int mapGet(const Map *m, const char *key)
{
    size_t i = fnv1a(key) % m->cap;
    while (m->slots[i].used) {
        if (strcmp(m->slots[i].key, key) == 0)
            return m->slots[i].value;
        i = (i + 1) % m->cap;
    }
    return -1;
}

static void mapPutRaw(Map *m, const char *key, int value);

static void mapGrow(Map *m)
{
    Slot *old = m->slots;
    size_t oldCap = m->cap;
    size_t i;
    mapInit(m, oldCap * 2);
    for (i = 0; i < oldCap; i++) {
        if (old[i].used)
            mapPutRaw(m, old[i].key, old[i].value);
    }
    free(old);
}

static void mapPutRaw(Map *m, const char *key, int value)
{
    size_t i = fnv1a(key) % m->cap;
    while (m->slots[i].used) {
        if (strcmp(m->slots[i].key, key) == 0) {
            m->slots[i].value = value;
            return;
        }
        i = (i + 1) % m->cap;
    }
    snprintf(m->slots[i].key, KEY_LEN, "%s", key);
    m->slots[i].value = value;
    m->slots[i].used = 1;
    m->count++;
}

static void mapPut(Map *m, const char *key, int value)
{
    if ((m->count + 1) * 10 >= m->cap * 7)
        mapGrow(m);
    mapPutRaw(m, key, value);
}

//------------------------------------------------------------------------------
// subdivide(), from main.lua line 207
//------------------------------------------------------------------------------

typedef struct {
    Vec *v;
    int count;
    int cap;
} VecList;

static void vecPush(VecList *l, Vec v)
{
    if (l->count == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 256;
        l->v = realloc(l->v, (size_t)l->cap * sizeof(Vec));
    }
    l->v[l->count++] = v;
}

typedef struct {
    int (*f)[3];
    int count;
    int cap;
} FaceList;

static void facePush(FaceList *l, int a, int b, int c)
{
    if (l->count == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 256;
        l->f = realloc(l->f, (size_t)l->cap * 3 * sizeof(int));
    }
    l->f[l->count][0] = a;
    l->f[l->count][1] = b;
    l->f[l->count][2] = c;
    l->count++;
}

static int subdivide(int subdivisions, VecList *outV, FaceList *outF)
{
    Vec base[12];
    int i, f;

    for (i = 0; i < 12; i++)
        base[i] = vnorm(v3(ICO_V[i][0], ICO_V[i][1], ICO_V[i][2]), 1.0);

    if (subdivisions == 0) {
        for (i = 0; i < 12; i++)
            vecPush(outV, base[i]);
        for (f = 0; f < 20; f++)
            facePush(outF, ICO_F[f][0], ICO_F[f][1], ICO_F[f][2]);
        return 0;
    }

    {
        Map seen;
        int *rows;
        int stride = subdivisions + 1;

        mapInit(&seen, 4096);
        rows = malloc((size_t)stride * (size_t)stride * sizeof(int));
        if (!rows) {
            mapFree(&seen);
            return -1;
        }

        for (f = 0; f < 20; f++) {
            Vec a = base[ICO_F[f][0]];
            Vec b = base[ICO_F[f][1]];
            Vec c = base[ICO_F[f][2]];
            int ii, jj;

            for (ii = 0; ii <= subdivisions; ii++) {
                for (jj = 0; jj <= subdivisions - ii; jj++) {
                    double u = (double)ii / (double)subdivisions;
                    double w2 = (double)jj / (double)subdivisions;
                    double w = 1.0 - u - w2;
                    Vec p = v3(a.x * w + b.x * u + c.x * w2,
                        a.y * w + b.y * u + c.y * w2,
                        a.z * w + b.z * u + c.z * w2);
                    Vec projected = vnorm(p, 1.0);
                    char key[KEY_LEN];
                    int found;

                    vkey(projected, key, sizeof(key));
                    found = mapGet(&seen, key);
                    if (found < 0) {
                        vecPush(outV, projected);
                        found = outV->count - 1;
                        mapPut(&seen, key, found);
                    }
                    rows[ii * stride + jj] = found;
                }
            }

            for (ii = 0; ii < subdivisions; ii++) {
                for (jj = 0; jj < subdivisions - ii; jj++) {
                    facePush(outF,
                        rows[ii * stride + jj],
                        rows[(ii + 1) * stride + jj],
                        rows[ii * stride + jj + 1]);
                    if (jj < subdivisions - ii - 1) {
                        facePush(outF,
                            rows[(ii + 1) * stride + jj],
                            rows[(ii + 1) * stride + jj + 1],
                            rows[ii * stride + jj + 1]);
                    }
                }
            }
        }

        free(rows);
        mapFree(&seen);
    }

    return 0;
}

//------------------------------------------------------------------------------
// buildDual(), from main.lua line 269
//------------------------------------------------------------------------------

typedef struct {
    double angle;
    int index;
} AngleEntry;

static int angleCompare(const void *pa, const void *pb)
{
    const AngleEntry *a = pa;
    const AngleEntry *b = pb;
    if (a->angle < b->angle)
        return -1;
    if (a->angle > b->angle)
        return 1;
    // The POC sort is not stable either. Break a tie by face index so the
    // result is the same on every run.
    return (a->index > b->index) - (a->index < b->index);
}

static int intCompare(const void *pa, const void *pb)
{
    int a = *(const int *)pa;
    int b = *(const int *)pb;
    return (a > b) - (a < b);
}

// The key of one boundary edge: its two ends, smaller first.
static void edgeKey(const Tile *tile, int k, char *key, size_t size)
{
    char k1[KEY_LEN], k2[KEY_LEN], tmp[KEY_LEN];
    int j = (k + 1) % tile->edges;

    vkey(tile->boundary[k], k1, sizeof(k1));
    vkey(tile->boundary[j], k2, sizeof(k2));
    if (strcmp(k1, k2) > 0) {
        memcpy(tmp, k1, sizeof(tmp));
        memcpy(k1, k2, sizeof(k2));
        memcpy(k2, tmp, sizeof(tmp));
    }
    snprintf(key, size, "%s|%s", k1, k2);
}

static void tileAddNeighbour(Tile *t, int index)
{
    int next = t->ncount + 1;
    int *grown;
    if (next <= 0)
        return;
    grown = realloc(t->neighbours, (size_t)next * sizeof(int));
    if (!grown)
        return;
    t->neighbours = grown;
    t->neighbours[t->ncount++] = index;
}

int boardBuild(Board *board, int subdivisions)
{
    VecList vertices = { 0 };
    FaceList faces = { 0 };
    Vec *centres = NULL;
    int *ringStart = NULL;
    int *ringCount = NULL;
    int *ringFill = NULL;
    int *ringStore = NULL;
    Map edgeMap;
    int *edgeA = NULL;
    int *edgeB = NULL;
    int edgeCount = 0;
    int edgeCap = 0;
    int i, f, k;

    board->count = 0;
    board->tiles = NULL;

    if (subdivide(subdivisions, &vertices, &faces) != 0)
        return -1;

    // One centre for each face of the subdivided ball.
    centres = malloc((size_t)faces.count * sizeof(Vec));
    for (f = 0; f < faces.count; f++) {
        Vec a = vertices.v[faces.f[f][0]];
        Vec b = vertices.v[faces.f[f][1]];
        Vec c = vertices.v[faces.f[f][2]];
        Vec mid = v3((a.x + b.x + c.x) / 3.0,
            (a.y + b.y + c.y) / 3.0,
            (a.z + b.z + c.z) / 3.0);
        centres[f] = vnorm(mid, 1.0);
    }

    // Which faces touch each vertex. Counted first, then stored flat.
    ringCount = calloc((size_t)vertices.count, sizeof(int));
    ringStart = malloc((size_t)(vertices.count + 1) * sizeof(int));
    for (f = 0; f < faces.count; f++) {
        for (i = 0; i < 3; i++)
            ringCount[faces.f[f][i]]++;
    }
    ringStart[0] = 0;
    for (i = 0; i < vertices.count; i++)
        ringStart[i + 1] = ringStart[i] + ringCount[i];
    ringFill = malloc((size_t)(vertices.count + 1) * sizeof(int));
    memcpy(ringFill, ringStart, (size_t)(vertices.count + 1) * sizeof(int));
    ringStore = malloc((size_t)ringStart[vertices.count] * sizeof(int));
    for (f = 0; f < faces.count; f++) {
        for (i = 0; i < 3; i++) {
            int vi = faces.f[f][i];
            ringStore[ringFill[vi]++] = f;
        }
    }

    board->tiles = calloc((size_t)vertices.count, sizeof(Tile));

    for (i = 0; i < vertices.count; i++) {
        int count = ringCount[i];
        Tile *tile;
        Vec vertex, normal, right, forward;
        AngleEntry *entries;
        int k;

        if (count == 0)
            continue;

        vertex = vertices.v[i];
        normal = vnorm(vertex, 1.0);

        // A flat frame on the surface, to sort the ring by angle.
        right = v3(1, 0, 0);
        if (fabs(vdot(normal, right)) > 0.9)
            right = v3(0, 1, 0);
        forward = vnorm(vcross(normal, right), 1.0);
        right = vnorm(vcross(forward, normal), 1.0);

        entries = malloc((size_t)count * sizeof(AngleEntry));
        for (k = 0; k < count; k++) {
            int fi = ringStore[ringStart[i] + k];
            Vec c = centres[fi];
            Vec d = vsub(c, vertex);
            entries[k].angle = atan2(vdot(d, forward), vdot(d, right));
            entries[k].index = fi;
        }
        qsort(entries, (size_t)count, sizeof(AngleEntry), angleCompare);

        if (count < 3) {
            // A vertex with fewer than three faces is not a tile.
            free(entries);
            continue;
        }

        tile = &board->tiles[board->count++];
        tile->centre = vnorm(vertex, 1.0);
        tile->edges = count;
        tile->boundary = malloc((size_t)count * sizeof(Vec));
        if (!tile->boundary) {
            free(entries);
            continue;
        }
        // Which tile lies across each boundary edge. The skirt of a dug tile
        // needs this: a wall is drawn only toward a tile that is not as deep.
        tile->edgeNeighbours = malloc((size_t)count * sizeof(int));
        if (!tile->edgeNeighbours) {
            free(tile->boundary);
            free(entries);
            board->count--;
            continue;
        }
        for (k = 0; k < count; k++)
            tile->edgeNeighbours[k] = -1;
        for (k = 0; k < count; k++)
            tile->boundary[k] = centres[entries[k].index];
        free(entries);
    }

    // Two tiles are neighbours when they share a boundary edge.
    mapInit(&edgeMap, 8192);
    for (i = 0; i < board->count; i++) {
        Tile *tile = &board->tiles[i];
        for (k = 0; k < tile->edges; k++) {
            char key[2 * KEY_LEN + 2];
            int slot;

            edgeKey(tile, k, key, sizeof(key));
            slot = mapGet(&edgeMap, key);
            if (slot < 0) {
                if (edgeCount == edgeCap) {
                    edgeCap = edgeCap ? edgeCap * 2 : 1024;
                    edgeA = realloc(edgeA, (size_t)edgeCap * sizeof(int));
                    edgeB = realloc(edgeB, (size_t)edgeCap * sizeof(int));
                }
                slot = edgeCount++;
                edgeA[slot] = i;
                edgeB[slot] = -1;
                mapPut(&edgeMap, key, slot);
            } else if (edgeB[slot] < 0 && edgeA[slot] != i) {
                edgeB[slot] = i;
                tileAddNeighbour(&board->tiles[edgeA[slot]], i);
                tileAddNeighbour(&board->tiles[i], edgeA[slot]);
            }
        }
    }
    // Fill in which tile is across each boundary edge.
    for (i = 0; i < board->count; i++) {
        Tile *tile = &board->tiles[i];
        int e;
        for (e = 0; e < tile->edges; e++) {
            char key[2 * KEY_LEN + 2];
            int slot;
            edgeKey(tile, e, key, sizeof(key));
            slot = mapGet(&edgeMap, key);
            if (slot >= 0 && edgeB[slot] >= 0)
                tile->edgeNeighbours[e] =
                    (edgeA[slot] == i) ? edgeB[slot] : edgeA[slot];
        }
    }
    mapFree(&edgeMap);

    for (i = 0; i < board->count; i++) {
        Tile *tile = &board->tiles[i];
        if (tile->ncount > 1)
            qsort(tile->neighbours, (size_t)tile->ncount, sizeof(int), intCompare);
    }

    free(edgeA);
    free(edgeB);
    free(centres);
    free(ringStart);
    free(ringCount);
    free(ringFill);
    free(ringStore);
    free(vertices.v);
    free(faces.f);
    return 0;
}

void boardFree(Board *board)
{
    int i;
    if (!board->tiles)
        return;
    for (i = 0; i < board->count; i++) {
        free(board->tiles[i].boundary);
        free(board->tiles[i].neighbours);
        free(board->tiles[i].edgeNeighbours);
    }
    free(board->tiles);
    board->tiles = NULL;
    board->count = 0;
}

int boardDump(const Board *board, int subdivisions, const char *path)
{
    FILE *out = fopen(path, "w");
    int i, k;

    if (!out)
        return -1;

    fprintf(out, "# hexsweeper tiles dump v1\n");
    fprintf(out, "board %d tiles %d\n", subdivisions, board->count);
    for (i = 0; i < board->count; i++) {
        const Tile *t = &board->tiles[i];
        fprintf(out, "tile %d edges %d centre %.9f %.9f %.9f nb",
            i, t->edges, t->centre.x, t->centre.y, t->centre.z);
        for (k = 0; k < t->ncount; k++)
            fprintf(out, " %d", t->neighbours[k]);
        fprintf(out, " pts");
        for (k = 0; k < t->edges; k++)
            fprintf(out, " %.9f %.9f %.9f",
                t->boundary[k].x, t->boundary[k].y, t->boundary[k].z);
        fprintf(out, "\n");
    }
    fclose(out);
    return 0;
}
