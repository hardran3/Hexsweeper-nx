// The shake, the ring and the dots of a lost run.
//
// The web counts every step in animation frames at about 60 Hz, and every length
// in CSS pixels: 14 px of shake that keeps 88% of itself a frame, dots at
// 1.5-6 px a frame that fall 0.06 px a frame and lose 1.5% of their sideways
// speed, and a ring that loses 0.016 of its life a frame (END_FX, sphere.js:1247
// and tickEndFx at :3462). Here they are per second and scaled to the screen, so
// the same motion reads at 720p and at 1080p.

#include <math.h>

#include "fx.h"

#define FRAMES_PER_SECOND  60.0
#define FX_SHAKE0          14.0    // startLoseFx, sphere.js:3362
#define FX_SHAKE_DECAY     0.88    // END_SHAKE_DECAY, sphere.js:63
#define FX_SHAKE_FLOOR     0.2     // below this the web keeps still
#define FX_GRAVITY         (0.06 * FRAMES_PER_SECOND * FRAMES_PER_SECOND)
#define FX_DRAG            0.985   // of the sideways speed, a frame
#define FX_RING_DECAY      0.016   // of the ring's life, a frame
#define FX_BURST_SPEED     1.5     // px a frame, plus up to 4.5 (spawnBurstParticles)
#define FX_BURST_SPEED_VAR 4.5
#define FX_BURST_LIFT      0.8     // px a frame, upward on first spawn
#define FX_BURST_DECAY     0.012   // of the life, a frame, plus up to 0.018
#define FX_BURST_DECAY_VAR 0.018
#define FX_BURST_RADIUS    1.5     // px, plus up to 3.2
#define FX_BURST_RADIUS_VAR 3.2

static double fxRandom(Fx *fx)
{
    fx->rng = fx->rng * 1664525u + 1013904223u;
    return (double)((fx->rng >> 8) & 0xffffffu) / (double)0x1000000;
}

void fxReset(Fx *fx)
{
    if (!fx)
        return;
    fx->scale = 1.0;
    fx->shake = 0.0;
    fx->offsetX = 0.0;
    fx->offsetY = 0.0;
    fx->ringCount = 0;
    fx->particleCount = 0;
    if (fx->rng == 0u)
        fx->rng = 20261214u;
}

// spawnBurstParticles, sphere.js:3334: a circle of dots, a little lift, and a
// colour each from the palette in turn.
static void spawnDots(Fx *fx, double x, double y, int count,
    const Rgba *palette, int paletteCount)
{
    double s = fx->scale;
    int i;

    for (i = 0; i < count; i++) {
        FxParticle *p;
        double angle, speed;

        if (fx->particleCount >= FX_PARTICLE_CAP)
            break;
        p = &fx->particles[fx->particleCount++];
        angle = fxRandom(fx) * 6.283185307179586;
        speed = (FX_BURST_SPEED + fxRandom(fx) * FX_BURST_SPEED_VAR)
            * FRAMES_PER_SECOND * s;
        p->x = x;
        p->y = y;
        p->vx = cos(angle) * speed;
        p->vy = sin(angle) * speed - FX_BURST_LIFT * FRAMES_PER_SECOND * s;
        p->life = 1.0;
        p->decay = (FX_BURST_DECAY + fxRandom(fx) * FX_BURST_DECAY_VAR)
            * FRAMES_PER_SECOND;
        p->r = (FX_BURST_RADIUS + fxRandom(fx) * FX_BURST_RADIUS_VAR) * s;
        p->colour = palette[i % paletteCount];
    }
}

void fxLoseBurst(Fx *fx, double x, double y, double ringSpeed, double scale,
    const WebTheme *theme)
{
    // The web's palette: burst, mine, mine edge, and one warm dot
    // (startLoseFx, sphere.js:3396).
    Rgba palette[4];
    FxRing *ring;

    fxReset(fx);
    fx->scale = scale;
    fx->shake = FX_SHAKE0 * scale;

    palette[0] = theme->mineBurst;
    palette[1] = theme->mine;
    palette[2] = theme->mineEdge;
    palette[3].r = 254.0f / 255.0f;
    palette[3].g = 243.0f / 255.0f;
    palette[3].b = 199.0f / 255.0f;
    palette[3].a = 1.0f;

    if (fx->ringCount < FX_RING_CAP) {
        ring = &fx->rings[fx->ringCount++];
        ring->x = x;
        ring->y = y;
        ring->r = 0.0;
        ring->life = 1.0;
        ring->speed = ringSpeed;
    }

    spawnDots(fx, x, y, 48, palette, 4);
}

void fxMinePuff(Fx *fx, double x, double y, const WebTheme *theme)
{
    Rgba palette[2];

    // The web leaves room for a whole puff or none at all (:3485).
    if (fx->particleCount > FX_PARTICLE_CAP - 6)
        return;
    palette[0] = theme->mineBurst;
    palette[1] = theme->mine;
    spawnDots(fx, x, y, 6, palette, 2);
}

void fxAdvance(Fx *fx, double dt)
{
    double frame, drag;
    int i, kept;

    if (!fx || dt <= 0.0)
        return;

    frame = dt * FRAMES_PER_SECOND;
    drag = pow(FX_DRAG, frame);

    if (fx->shake > FX_SHAKE_FLOOR)
        fx->shake *= pow(FX_SHAKE_DECAY, frame);
    if (fx->shake <= FX_SHAKE_FLOOR)
        fx->shake = 0.0;

    // Position first, then gravity and drag, as tickEndFx does (:3487).
    kept = 0;
    for (i = 0; i < fx->particleCount; i++) {
        FxParticle *p = &fx->particles[i];

        p->x += p->vx * dt;
        p->y += p->vy * dt;
        p->vy += FX_GRAVITY * fx->scale * dt;
        p->vx *= drag;
        p->life -= p->decay * dt;
        if (p->life > 0.0)
            fx->particles[kept++] = *p;
    }
    fx->particleCount = kept;

    kept = 0;
    for (i = 0; i < fx->ringCount; i++) {
        FxRing *ring = &fx->rings[i];

        ring->r += ring->speed * dt;
        ring->life -= FX_RING_DECAY * FRAMES_PER_SECOND * dt;
        if (ring->life > 0.0)
            fx->rings[kept++] = *ring;
    }
    fx->ringCount = kept;

    // The web picks a fresh shake offset each frame the view is still moving
    // (draw, sphere.js:5841).
    if (fx->shake > FX_SHAKE_FLOOR) {
        fx->offsetX = (fxRandom(fx) - 0.5) * fx->shake;
        fx->offsetY = (fxRandom(fx) - 0.5) * fx->shake;
    } else {
        fx->offsetX = 0.0;
        fx->offsetY = 0.0;
    }
}
