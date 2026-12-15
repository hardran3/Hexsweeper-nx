#ifndef WEBCOLORS_H
#define WEBCOLORS_H

// The colours of the web game, taken from src-repo/sphere/sphere.js, NOT from
// switch-poc/game/main.lua. The POC made its own approximations; this port keeps
// the web values exactly.
//
// Theme: monoTheme(spec) at sphere.js:79. Six themes at sphere.js:157-190.
// The web opens on the system theme: Light, or Dark when the system is dark
// (systemThemeId, sphere.js:1085). DEFAULT_THEME is Light (sphere.js:568).
//
// Every value below is a CSS hex string in the web source. The line number is
// in the comment after it.

typedef struct {
    float r, g, b, a;
} Rgba;

typedef struct {
    // Field and shell
    Rgba accent;          // text on the field (the HUD numbers)
    Rgba bg;              // field
    Rgba bgGlow;
    Rgba covered;         // a closed tile
    Rgba coveredHi;       // its highlight
    Rgba coveredEdge;     // its outline
    Rgba coveredShadow;   // its contact shadow
    Rgba pentagon;
    Rgba pentagonEdge;

    // Wells: cleared, numbered and marked tiles drop into the opposite of the shell
    Rgba well;            // revealed / tierNumbered / tierEmpty
    Rgba revealedEdge;
    Rgba valleyGroove;
    Rgba valleyGrooveDeep;

    // Flags
    Rgba flagFill;
    Rgba flagIcon;
    Rgba flagEdge;

    // Mines
    Rgba mine;
    Rgba mineCore;
    Rgba mineEdge;
    Rgba mineBurst;

    // Cursor
    Rgba hoverRing;
    Rgba activeRing;

    // Digits 1..6 (index 0 is unused)
    Rgba text[7];
    Rgba label;
    Rgba labelStroke;
    Rgba revealFlash;
    Rgba revealGlow;

    // Back faces, seen through the rim
    Rgba backface;
    Rgba backfaceEdge;
    Rgba core;

    // The wall of a well, where it faces the viewer and where it turns away
    // (skirtFillFor, sphere.js:5325). The web picks a pair by the well's
    // lightness; a theme names its own pair, which the two web palettes fill
    // with the web's own greys.
    Rgba skirtFacing;
    Rgba skirtAway;
} WebTheme;

/*
 * Light (sphere.js:157): white shell on a white field.
 *
 *   accent        #000000
 *   bg            #ffffff   covered       #ffffff   coveredHi     #ffffff
 *   coveredEdge   #000000   coveredShadow #cccccc   pentagon      #ffffff
 *   pentagonEdge  #000000
 *   well          #000000   revealedEdge  #6a6a6a   valleyGroove  #8a8a8a
 *   valleyGrooveDeep #3a3a3a
 *   flagFill      #ff0000   flagIcon      #ffffff   flagEdge      #ff0000
 *   mine          #000000   mineCore      #ffffff   mineEdge      #000000
 *   mineBurst     #000000
 *   hoverRing     #000000   activeRing    #222222
 *   text 1..6     #ffffff #eeeeee #dddddd #cccccc #bbbbbb #aaaaaa
 *   label         #ffffff   labelStroke   #000000
 *   revealFlash   #ffffff   revealGlow    #888888
 *   backface      #ffffff   backfaceEdge  #cccccc   core          #ffffff
 */

/*
 * Dark (sphere.js:172): black shell on a black field.
 *
 *   accent        #ffffff
 *   bg            #000000   covered       #000000   coveredHi     #000000
 *   coveredEdge   #ffffff   coveredShadow #000000   pentagon      #000000
 *   pentagonEdge  #ffffff
 *   well          #ffffff   revealedEdge  #999999   valleyGroove  #777777
 *   valleyGrooveDeep #cccccc
 *   flagFill      #ff0000   flagIcon      #ffffff   flagEdge      #ff0000
 *   mine          #ffffff   mineCore      #000000   mineEdge      #cccccc
 *   mineBurst     #000000
 *   hoverRing     #ffffff   activeRing    #dddddd
 *   text 1..6     #000000 #222222 #444444 #666666 #888888 #aaaaaa
 *   label         #000000   labelStroke   #ffffff
 *   revealFlash   #000000   revealGlow    #666666
 *   backface      #000000   backfaceEdge  #333333   core          #000000
 */

/*
 * Shading, both of them (all in sphere.js):
 *
 * shadeByNormal(base, normalZ, amt = 0.35), line 4352
 *     t = clamp((normalZ + 0.15) * 0.55, 0, 1)
 *     colour = mix(base, #ffffff, t * amt)
 *   That is the light on a covered tile: a tile that faces the viewer is
 *   lightened by up to 35%. On the Light theme the base is already white, so
 *   nothing shows; on the Dark theme this is what makes a black shell read as
 *   3D, and it is the main thing the LÖVE POC could not do.
 *
 * skirtFillFor(nw), line 5325   (nw = how much the cliff faces the viewer)
 *     white well (Light theme): mix(#dddddd, #777777, 1 - nw)
 *     black well (Dark theme):  mix(#2a2a2a, #c8c8c8, 1 - nw)
 *   nw comes from the edge midpoint against the face centre, line 5505:
 *     nw = clamp((-vx / len - vy / len) * 0.5 + 0.5, 0, 1)
 *
 * Heights are already ported from sphere.js:855: mark +0.010, covered 0,
 * numbered -0.018, clear -0.034, in ball-radius units.
 */

/*
 * Terra, Mars, Luna, Sol and Cyber are this port's own themes, not the web's.
 * Terra and Mars take the web's Earth values where they fit (the blue wells
 * #0a0e18, the cyan accent #6ec8ff, the red mine flag) and new values for the
 * rest. Luna is greyscale: a light grey moon on a dark grey field, with no colour
 * at all. Sol is the sun, in orange and yellow. Cyber is black with green and a
 * bright lime highlight.
 */

// The palettes, built from the values above, then the port's own five.
WebTheme webThemeLight(void);
WebTheme webThemeDark(void);
WebTheme webThemeTerra(void);
WebTheme webThemeMars(void);
WebTheme webThemeLuna(void);
WebTheme webThemeSol(void);
WebTheme webThemeCyber(void);

#endif
