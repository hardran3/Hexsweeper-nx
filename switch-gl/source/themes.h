#ifndef THEMES_H
#define THEMES_H

#include "webcolors.h"

// A theme: the ball's colours and the sky behind it. The seven themes are the
// web's Dark and Light, then this port's own Terra, Mars, Luna, Sol and Cyber.
//
// The sky of a theme changes colour and density, not shape: the same three
// layers, the same clouds, the same shooting star.

typedef struct {
    Rgba star;          // the colour of every star
    float starAlpha;    // scales each star's own alpha, 0 to 1
    Rgba cloudFar;      // the big cloud, on the far layer
    Rgba cloudNear;     // the small cloud, on the middle layer
    Rgba shoot;         // the shooting star
    Rgba glow;          // a soft halo behind the ball; alpha 0 draws none
} SkyStyle;

typedef struct {
    const char *id;     // "dark", saved on the card
    const char *name;   // "Dark", shown in the menu
    WebTheme colors;
    SkyStyle sky;
} Theme;

int themeCount(void);

// The theme at `index`, or the first one when the index is out of range.
Theme themeGet(int index);

#endif
