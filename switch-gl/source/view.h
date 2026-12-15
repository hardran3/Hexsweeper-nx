#ifndef VIEW_H
#define VIEW_H

#include "board.h"
#include "webcolors.h"

// The camera and the projection, with no GL in them, so the maths can be
// checked on a desktop against the POC.

typedef struct {
    Vec right, up, forward;
    double r;         // board radius on the screen, in pixels
    double cx, cy;    // screen centre
} Camera;

double vecDot(Vec a, Vec b);
Vec vecCross(Vec a, Vec b);
Vec vecNorm(Vec v);
Vec vecRotate(Vec axis, double angle, Vec v);

// Build the axes from a forward vector, as makeBasis() does in the POC.
void cameraLook(Camera *cam, Vec forward);

// Keep the three axes square after a turn.
void cameraSquare(Camera *cam);

// The web's camera distance, in ball radii: sphere.js CAMERA_FOV = 2.8.
#define CAMERA_FOV 2.8

// 3D point to screen point, as projectRotated() does in the web game: a real
// perspective from CAMERA_FOV radii out.
void renderProject(const Camera *cam, Vec p, double *outX, double *outY);

// The web's shadeByNormal(base, normalZ, 0.35).
Rgba shadeByNormal(Rgba base, double normalZ);

// Scale about the centre that moves every edge of a convex polygon by `offset`
// pixels, negative to shrink. Used to centre a stroke of a known width on the
// boundary.
double polygonScale(double apothem, double offset);

#endif
