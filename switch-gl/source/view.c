#include <math.h>

#include "view.h"

double vecDot(Vec a, Vec b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec vecCross(Vec a, Vec b)
{
    Vec out;
    out.x = a.y * b.z - a.z * b.y;
    out.y = a.z * b.x - a.x * b.z;
    out.z = a.x * b.y - a.y * b.x;
    return out;
}

Vec vecNorm(Vec v)
{
    double len = sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    if (len == 0.0)
        len = 1.0;
    v.x /= len;
    v.y /= len;
    v.z /= len;
    return v;
}

// Rodrigues.
Vec vecRotate(Vec axis, double angle, Vec v)
{
    double c = cos(angle), s = sin(angle);
    double k = axis.x * v.x + axis.y * v.y + axis.z * v.z;
    Vec cr = vecCross(axis, v);
    Vec out;
    out.x = v.x * c + cr.x * s + axis.x * k * (1 - c);
    out.y = v.y * c + cr.y * s + axis.y * k * (1 - c);
    out.z = v.z * c + cr.z * s + axis.z * k * (1 - c);
    return out;
}

void cameraLook(Camera *cam, Vec forward)
{
    Vec worldUp;
    cam->forward = vecNorm(forward);
    worldUp.x = 0;
    worldUp.y = 1;
    worldUp.z = 0;
    if (fabs(cam->forward.x * worldUp.x + cam->forward.y * worldUp.y +
            cam->forward.z * worldUp.z) > 0.98) {
        worldUp.x = 0;
        worldUp.y = 0;
        worldUp.z = 1;
    }
    cam->right = vecNorm(vecCross(worldUp, cam->forward));
    cam->up = vecNorm(vecCross(cam->forward, cam->right));
}

void cameraSquare(Camera *cam)
{
    cam->forward = vecNorm(cam->forward);
    cam->up = vecNorm(vecCross(cam->forward, cam->right));
    cam->right = vecNorm(vecCross(cam->up, cam->forward));
}

void renderProject(const Camera *cam, Vec p, double *outX, double *outY)
{
    double x = p.x * cam->right.x + p.y * cam->right.y + p.z * cam->right.z;
    double y = p.x * cam->up.x + p.y * cam->up.y + p.z * cam->up.z;
    double z = p.x * cam->forward.x + p.y * cam->forward.y + p.z * cam->forward.z;
    // The web's camera: a perspective from CAMERA_FOV radii out, so the horizon
    // is where the line of sight grazes the ball, at z = 1 / 2.8 (projectRotated,
    // sphere.js:2351). The old size change with depth put the horizon at z = 0
    // and drew faces the web never shows.
    double depth = CAMERA_FOV / (CAMERA_FOV - z);
    if (outX)
        *outX = cam->cx + x * cam->r * depth;
    if (outY)
        *outY = cam->cy - y * cam->r * depth;
}

double polygonScale(double apothem, double offset)
{
    if (apothem <= 0.0)
        return 1.0;
    return (apothem + offset) / apothem;
}

Rgba shadeByNormal(Rgba base, double normalZ)
{
    double t = (normalZ + 0.15) * 0.55;
    Rgba out;
    if (t < 0.0)
        t = 0.0;
    if (t > 1.0)
        t = 1.0;
    t *= 0.35;
    out.r = (float)(base.r + (1.0 - base.r) * t);
    out.g = (float)(base.g + (1.0 - base.g) * t);
    out.b = (float)(base.b + (1.0 - base.b) * t);
    out.a = base.a;
    return out;
}
