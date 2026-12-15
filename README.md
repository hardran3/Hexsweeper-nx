# Hexsweeper for Nintendo Switch

A port of the web game Hexsweeper to the Nintendo Switch.

Open a tile with **A**. A mine ends the run. The first tile you open is always
safe. Press **X** to mark a mine. Press **A** on an open number when its marks
match it, and its closed neighbours open.

## What is in this repo

This repo holds the source of the GL port, in `switch-gl/`, to go with a public
release of the app.

| Path | What it is |
| --- | --- |
| `switch-gl/Makefile` | devkitPro build |
| `switch-gl/source/` | The game: board, rules, render, theme, input, log |
| `switch-gl/romfs/` | The fonts that go inside the `.nro`, and their licences |

The web game itself is **not** in this repo. The colours of the web themes are
copied from its source; each one cites its source line in
`switch-gl/source/webcolors.h`.

The themes are Dark, Light, Terra, Mars, Luna, Sol and Cyber. Dark and Light
match the web game. The other five are new for this port. The game saves the
chosen theme on the SD card.

## Build

You need devkitPro. The build runs in the podman image `devkitpro/devkita64`:

```
cd switch-gl
podman run --rm --userns=keep-id -v "$PWD":/app -w /app \
    docker.io/devkitpro/devkita64:latest make
```

This writes `switch-gl/hexsweeper-gl.nro`. Copy it to the SD card as
`sdmc:/switch/hexsweeper-gl/hexsweeper-gl.nro`, then start it from the Homebrew
Menu. Use the **R** button method (hold **R** while you start an installed
game), because the Album applet has less memory.

## Controls

| Input | Action |
| --- | --- |
| Left stick or D-pad | Move the cursor one tile |
| A | Open the tile, or chord an open number. In the menu: start the game |
| X | Mark or clear a tile |
| Y | New board, same size and mines |
| + | Open the start menu. In the menu: quit |
| − | Show or hide the readout and the hints |
| Right stick | Turn the board by hand |
| ZL / ZR | Zoom out / in |

In the start menu, up and down pick a row (board size, mine count, theme),
left and right change it, and **A** starts the game.

## Credits and licences

The fonts in `switch-gl/romfs/` are third-party. Their licence files are next
to them:

| Font | Licence |
| --- | --- |
| `font.ttf` (Bitstream Vera) | `FONT-LICENSE.txt` |
| `font-burst.ttf` (DejaVu Sans Bold) | `FONT-LICENSE-DEJAVU.txt` |
| `kenney-switch.ttf` (Kenney Input Prompts) | `KENNEY-LICENSE.txt` |
| `alphashapes-hexagons.ttf` (AlphaShapes hexagons) | `FONT-LICENSE-ALPHASHAPES.txt` |

The build uses devkitPro, SDL2, SDL2_ttf and Mesa. Hexsweeper itself is the work
of its own authors; this repo holds only the Switch port.
