#ifndef FX_H
#define FX_H

#include "webcolors.h"

// The end of a lost run, as the web draws it (END_FX, sphere.js:1247): the view
// shakes for a moment, one ring grows out of the detonator, and a burst of dots
// falls away. All of it lives in screen pixels.

#define FX_RING_CAP 4
#define FX_PARTICLE_CAP 180

typedef struct {
    double x, y;
    double r;
    double life;      // 1 down to 0
    double speed;     // pixels a second
} FxRing;

typedef struct {
    double x, y;
    double vx, vy;    // pixels a second
    double life;      // 1 down to 0
    double decay;     // life a second
    double r;         // pixels at full life
    Rgba colour;
} FxParticle;

typedef struct {
    double scale;    // the screen against 720p, so 1080p dots look the same
    double shake;    // pixels at the centre of the view
    double offsetX, offsetY;   // this frame's shake, in pixels
    FxRing rings[FX_RING_CAP];
    int ringCount;
    FxParticle particles[FX_PARTICLE_CAP];
    int particleCount;
    unsigned rng;
} Fx;

void fxReset(Fx *fx);

// The detonator: the shake, one ring, and 48 dots (startLoseFx, sphere.js:3354).
void fxLoseBurst(Fx *fx, double x, double y, double ringSpeed, double scale,
    const WebTheme *theme);

// Six dots when one more mine opens (tickEndFx sphere.js:3485).
void fxMinePuff(Fx *fx, double x, double y, const WebTheme *theme);

void fxAdvance(Fx *fx, double dt);

#endif
