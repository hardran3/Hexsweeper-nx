// The two web palettes. Every value is a hex number from monoTheme() in
// src-repo/sphere/sphere.js; the comments in webcolors.h name the lines.

#include "webcolors.h"

static Rgba hex(unsigned rgb)
{
    Rgba c;
    c.r = (float)((rgb >> 16) & 0xff) / 255.0f;
    c.g = (float)((rgb >> 8) & 0xff) / 255.0f;
    c.b = (float)(rgb & 0xff) / 255.0f;
    c.a = 1.0f;
    return c;
}

// Light (sphere.js:157): white shell on a white field, black wells.
WebTheme webThemeLight(void)
{
    WebTheme t;
    t.accent = hex(0x000000);
    t.bg = hex(0xffffff);
    t.bgGlow = hex(0xffffff);
    t.covered = hex(0xffffff);
    t.coveredHi = hex(0xffffff);
    t.coveredEdge = hex(0x000000);
    t.coveredShadow = hex(0xcccccc);
    t.pentagon = hex(0xffffff);
    t.pentagonEdge = hex(0x000000);
    t.well = hex(0x000000);
    t.revealedEdge = hex(0x6a6a6a);
    t.valleyGroove = hex(0x8a8a8a);
    t.valleyGrooveDeep = hex(0x3a3a3a);
    t.flagFill = hex(0xff0000);
    t.flagIcon = hex(0xffffff);
    t.flagEdge = hex(0xff0000);
    t.mine = hex(0x000000);
    t.mineCore = hex(0xffffff);
    t.mineEdge = hex(0x000000);
    t.mineBurst = hex(0x000000);
    t.hoverRing = hex(0x000000);
    t.activeRing = hex(0x222222);
    t.text[0] = hex(0x000000);
    t.text[1] = hex(0xffffff);
    t.text[2] = hex(0xeeeeee);
    t.text[3] = hex(0xdddddd);
    t.text[4] = hex(0xcccccc);
    t.text[5] = hex(0xbbbbbb);
    t.text[6] = hex(0xaaaaaa);
    t.label = hex(0xffffff);
    t.labelStroke = hex(0x000000);
    t.revealFlash = hex(0xffffff);
    t.revealGlow = hex(0x888888);
    t.backface = hex(0xffffff);
    t.backfaceEdge = hex(0xcccccc);
    t.core = hex(0xffffff);
    t.skirtFacing = hex(0x2a2a2a);
    t.skirtAway = hex(0xc8c8c8);
    return t;
}

// Dark (sphere.js:172): black shell on a black field, white wells.
WebTheme webThemeDark(void)
{
    WebTheme t;
    t.accent = hex(0xffffff);
    t.bg = hex(0x000000);
    t.bgGlow = hex(0x000000);
    t.covered = hex(0x000000);
    t.coveredHi = hex(0x000000);
    t.coveredEdge = hex(0xffffff);
    t.coveredShadow = hex(0x000000);
    t.pentagon = hex(0x000000);
    t.pentagonEdge = hex(0xffffff);
    t.well = hex(0xffffff);
    t.revealedEdge = hex(0x999999);
    t.valleyGroove = hex(0x777777);
    t.valleyGrooveDeep = hex(0xcccccc);
    t.flagFill = hex(0xff0000);
    t.flagIcon = hex(0xffffff);
    t.flagEdge = hex(0xff0000);
    t.mine = hex(0xffffff);
    t.mineCore = hex(0x000000);
    t.mineEdge = hex(0xcccccc);
    t.mineBurst = hex(0x000000);
    t.hoverRing = hex(0xffffff);
    t.activeRing = hex(0xdddddd);
    t.text[0] = hex(0x000000);
    t.text[1] = hex(0x000000);
    t.text[2] = hex(0x222222);
    t.text[3] = hex(0x444444);
    t.text[4] = hex(0x666666);
    t.text[5] = hex(0x888888);
    t.text[6] = hex(0xaaaaaa);
    t.label = hex(0x000000);
    t.labelStroke = hex(0xffffff);
    t.revealFlash = hex(0x000000);
    t.revealGlow = hex(0x666666);
    t.backface = hex(0x000000);
    t.backfaceEdge = hex(0x333333);
    t.core = hex(0x000000);
    t.skirtFacing = hex(0xdddddd);
    t.skirtAway = hex(0x777777);
    return t;
}

// Terra: blue sea wells, moss green land, pale edges (snow and cloud) and a
// light blue accent. The well and burn values follow the web's Earth theme.
WebTheme webThemeTerra(void)
{
    WebTheme t;
    t.accent = hex(0xcfe6ff);
    t.bg = hex(0x071824);
    t.bgGlow = hex(0x0d2436);
    t.covered = hex(0x46603c);
    t.coveredHi = hex(0x6c8a58);
    t.coveredEdge = hex(0xb7c9a8);
    t.coveredShadow = hex(0x04101a);
    t.pentagon = hex(0x46603c);
    t.pentagonEdge = hex(0xb7c9a8);
    t.well = hex(0x0b2b3d);
    t.revealedEdge = hex(0x2f6b86);
    t.valleyGroove = hex(0x1d4a63);
    t.valleyGrooveDeep = hex(0x0a2333);
    // A mark that reads as a cloud: pure white, with the sea's dark blue in the
    // icon so the mark still shows.
    t.flagFill = hex(0xffffff);
    t.flagIcon = hex(0x0b2b3d);
    t.flagEdge = hex(0xffffff);
    t.mine = hex(0xe8eef8);
    t.mineCore = hex(0x0a0e18);
    t.mineEdge = hex(0x8fa4b8);
    t.mineBurst = hex(0xcfe6ff);
    t.hoverRing = hex(0xe8f4ff);
    t.activeRing = hex(0x9fd8ff);
    t.text[0] = hex(0x000000);
    t.text[1] = hex(0xd8e8ff);
    t.text[2] = hex(0xa8d4ff);
    t.text[3] = hex(0x7ec8a8);
    t.text[4] = hex(0xf0c070);
    t.text[5] = hex(0xf09060);
    t.text[6] = hex(0xf07080);
    t.label = hex(0xeef4ff);
    t.labelStroke = hex(0x0b2b3d);   // the well's own colour
    t.revealFlash = hex(0xffffff);
    t.revealGlow = hex(0x6ec8ff);
    t.backface = hex(0x051019);
    t.backfaceEdge = hex(0x12283a);
    t.core = hex(0x02080f);
    t.skirtFacing = hex(0x1f4a63);
    t.skirtAway = hex(0x071a26);
    return t;
}

// Mars: rust land, a dusty plum field, bone edges and warm light text, with the
// web's red mine flag.
WebTheme webThemeMars(void)
{
    WebTheme t;
    t.accent = hex(0xffd6b8);
    t.bg = hex(0x1a0f0c);
    t.bgGlow = hex(0x2a1611);
    t.covered = hex(0x8a4a32);
    t.coveredHi = hex(0xb06a4a);
    t.coveredEdge = hex(0xe0b48c);
    t.coveredShadow = hex(0x120a08);
    t.pentagon = hex(0x8a4a32);
    t.pentagonEdge = hex(0xe0b48c);
    t.well = hex(0x2a1510);
    t.revealedEdge = hex(0xb07050);
    t.valleyGroove = hex(0x7a4a34);
    t.valleyGrooveDeep = hex(0x3a1d14);
    // Red on rust was too close to read, so the marker is pale bone with a dark
    // icon.
    t.flagFill = hex(0xffe6cc);
    t.flagIcon = hex(0x2a1510);
    t.flagEdge = hex(0xffe6cc);
    t.mine = hex(0xffd9b0);
    t.mineCore = hex(0x1a0f0c);
    t.mineEdge = hex(0xd08a60);
    t.mineBurst = hex(0xffaa66);
    t.hoverRing = hex(0xffe2c4);
    t.activeRing = hex(0xffb27a);
    t.text[0] = hex(0x000000);
    t.text[1] = hex(0xffe6cc);
    t.text[2] = hex(0xffcfa0);
    t.text[3] = hex(0xffb27a);
    t.text[4] = hex(0xf0925a);
    t.text[5] = hex(0xe0704a);
    t.text[6] = hex(0xd96a48);
    t.label = hex(0xffe6cc);
    t.labelStroke = hex(0x2a1510);   // the well's own colour
    t.revealFlash = hex(0xffd9b0);
    t.revealGlow = hex(0xff8a50);
    t.backface = hex(0x140b09);
    t.backfaceEdge = hex(0x3a2018);
    t.core = hex(0x0d0705);
    t.skirtFacing = hex(0x4a2418);
    t.skirtAway = hex(0x2a140e);
    return t;
}

// Luna: greyscale, a light grey moon on a dark grey field. Rock covers, dark
// craters, silver text, and no colour anywhere: the marker, the mine and the
// cursor are greys too, so the whole board reads in one tone.
WebTheme webThemeLuna(void)
{
    WebTheme t;
    t.accent = hex(0xe8eaec);
    t.bg = hex(0x0d0e10);
    t.bgGlow = hex(0x16181c);
    t.covered = hex(0xc4c8cc);
    t.coveredHi = hex(0xdcdfe2);
    t.coveredEdge = hex(0xf0f2f4);
    t.coveredShadow = hex(0x0a0b0d);
    t.pentagon = hex(0xc4c8cc);
    t.pentagonEdge = hex(0xf0f2f4);
    t.well = hex(0x3c4046);
    t.revealedEdge = hex(0x9aa0a6);
    t.valleyGroove = hex(0x6c7278);
    t.valleyGrooveDeep = hex(0x2a2d31);
    // The marker is white, as asked, with a dark rim so it shows on the pale rock.
    // The cursor ring is dark for the same reason: a white ring on light grey
    // rock did not read.
    t.flagFill = hex(0xffffff);
    t.flagIcon = hex(0x14161a);
    t.flagEdge = hex(0x14161a);
    t.mine = hex(0xf0f2f4);
    t.mineCore = hex(0x14161a);
    t.mineEdge = hex(0xb0b4b8);
    t.mineBurst = hex(0xd8dcdf);
    t.hoverRing = hex(0x14161a);
    t.activeRing = hex(0x2a2d31);
    t.text[0] = hex(0x000000);
    t.text[1] = hex(0xf0f2f4);
    t.text[2] = hex(0xd8dcdf);
    t.text[3] = hex(0xc8ccd0);
    t.text[4] = hex(0xc0c4c8);
    t.text[5] = hex(0xb8bcc0);
    t.text[6] = hex(0xb0b4b8);
    t.label = hex(0x14161a);
    t.labelStroke = hex(0x3c4046);   // the well's own colour
    t.revealFlash = hex(0xffffff);
    t.revealGlow = hex(0x9aa0a6);
    t.backface = hex(0x0a0b0d);
    t.backfaceEdge = hex(0x2a2d31);
    t.core = hex(0x060708);
    t.skirtFacing = hex(0x6a6e74);
    t.skirtAway = hex(0x2a2d31);
    return t;
}

// Sol: the sun. Orange land on a near black brown field, yellow edges, and pale
// warm light in the wells.
WebTheme webThemeSol(void)
{
    WebTheme t;
    t.accent = hex(0xffd166);
    t.bg = hex(0x140a02);
    t.bgGlow = hex(0x2a1403);
    t.covered = hex(0xd97b1e);
    t.coveredHi = hex(0xf0a24a);
    t.coveredEdge = hex(0xffd166);
    t.coveredShadow = hex(0x1a0c02);
    t.pentagon = hex(0xd97b1e);
    t.pentagonEdge = hex(0xffd166);
    // The cleared floor is bright yellow, so the digits go dark brown to stay
    // readable on it, and the pit walls are darker than the floor.
    t.well = hex(0xffd166);
    t.revealedEdge = hex(0xa86a10);
    t.valleyGroove = hex(0xc98a3a);
    t.valleyGrooveDeep = hex(0x8a5a14);
    t.flagFill = hex(0xffffff);
    t.flagIcon = hex(0x2a1204);
    t.flagEdge = hex(0x2a1204);      // a dark rim, so the white mark shows on orange
    t.mine = hex(0xfffbe8);
    t.mineCore = hex(0x3a1a06);
    t.mineEdge = hex(0x2a1204);      // a dark rim, so an open mine stands out
    t.mineBurst = hex(0xffb347);
    t.hoverRing = hex(0x2a1204);
    t.activeRing = hex(0xa86a10);
    t.text[0] = hex(0x000000);
    t.text[1] = hex(0x2a1204);
    t.text[2] = hex(0x3a1a06);
    t.text[3] = hex(0x4a2408);
    t.text[4] = hex(0x5c2e0a);
    t.text[5] = hex(0x6e3a0c);
    t.text[6] = hex(0x80460e);
    t.label = hex(0x2a1204);
    t.labelStroke = hex(0xffd166);   // the well's own colour
    t.revealFlash = hex(0xfff4c8);
    t.revealGlow = hex(0xffb347);
    t.backface = hex(0x120802);
    t.backfaceEdge = hex(0x3a1c06);
    t.core = hex(0x0a0402);
    t.skirtFacing = hex(0xa86a10);
    t.skirtAway = hex(0xe8c070);
    return t;
}

// Cyber: black green land drawn in neon lines, with bright green on the moves
// that matter and lime on the marks.
WebTheme webThemeCyber(void)
{
    WebTheme t;
    t.accent = hex(0x00ff9c);
    t.bg = hex(0x05070a);
    t.bgGlow = hex(0x071410);
    t.covered = hex(0x0c2418);
    t.coveredHi = hex(0x14402a);
    t.coveredEdge = hex(0x00ff9c);
    t.coveredShadow = hex(0x020403);
    t.pentagon = hex(0x0c2418);
    t.pentagonEdge = hex(0x00ff9c);
    t.well = hex(0x04120c);
    t.revealedEdge = hex(0x00b86a);
    t.valleyGroove = hex(0x0a3d24);
    t.valleyGrooveDeep = hex(0x021008);
    t.flagFill = hex(0x00ff9c);
    t.flagIcon = hex(0x04120c);
    t.flagEdge = hex(0xb6ff5c);
    t.mine = hex(0xb6ff5c);
    t.mineCore = hex(0x04120c);
    t.mineEdge = hex(0x04120c);      // a dark rim on the lime mine tile
    t.mineBurst = hex(0x00ff9c);
    t.hoverRing = hex(0xb6ff5c);
    t.activeRing = hex(0x00ff9c);
    t.text[0] = hex(0x000000);
    t.text[1] = hex(0xd6ffe9);
    t.text[2] = hex(0x9dffcf);
    t.text[3] = hex(0x6affa8);
    t.text[4] = hex(0x00ff9c);
    t.text[5] = hex(0x00d47f);
    t.text[6] = hex(0x00a862);
    t.label = hex(0x04120c);
    t.labelStroke = hex(0x04120c);
    t.revealFlash = hex(0xb6ff5c);
    t.revealGlow = hex(0x00ff9c);
    t.backface = hex(0x030806);
    t.backfaceEdge = hex(0x0a3d24);
    t.core = hex(0x020403);
    t.skirtFacing = hex(0x0a3d24);
    t.skirtAway = hex(0x021008);
    return t;
}
