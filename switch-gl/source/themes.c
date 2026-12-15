// The seven themes, in the order the menu cycles them: the web's Dark and Light,
// then this port's Terra, Mars, Luna, Sol and Cyber.
//
// A theme is a palette and a sky. The sky keeps the same three layers of stars,
// two clouds and one shooting star; only its colours and brightness change, so a
// theme costs no new drawing code and no new draw call.

#include "themes.h"

#define THEME_COUNT 7

static const char *kIds[THEME_COUNT] = { "dark", "light", "terra", "mars",
    "luna", "sol", "cyber" };
static const char *kNames[THEME_COUNT] = { "Dark", "Light", "Terra", "Mars",
    "Luna", "Sol", "Cyber" };

// Dark is the sky the port shipped with: white stars on black. Light turns them
// into dark dust, because white would not show on a white field. Terra adds a
// blue atmosphere and pale cloud. Mars is dust: fewer, warmer stars and a rust
// halo.
static const SkyStyle kSky[THEME_COUNT] = {
    {
        { 1.00f, 1.00f, 1.00f, 1.0f }, 1.00f,
        { 0xaa / 255.0f, 0xaa / 255.0f, 0xaa / 255.0f, 0.045f },
        { 1.00f, 1.00f, 1.00f, 0.026f },
        { 1.00f, 1.00f, 1.00f, 1.0f },
        { 0.00f, 0.00f, 0.00f, 0.000f },
    },
    {
        { 0x40 / 255.0f, 0x40 / 255.0f, 0x40 / 255.0f, 1.0f }, 0.45f,
        { 0xb4 / 255.0f, 0xb4 / 255.0f, 0xb4 / 255.0f, 0.050f },
        { 0x80 / 255.0f, 0x80 / 255.0f, 0x80 / 255.0f, 0.030f },
        { 0x40 / 255.0f, 0x40 / 255.0f, 0x40 / 255.0f, 1.0f },
        { 0.00f, 0.00f, 0.00f, 0.000f },
    },
    {
        { 0.86f, 0.92f, 1.00f, 1.0f }, 0.95f,
        { 0.18f, 0.42f, 0.55f, 0.070f },
        { 1.00f, 1.00f, 1.00f, 0.030f },
        { 0.75f, 0.90f, 1.00f, 1.0f },
        { 0.10f, 0.28f, 0.40f, 0.300f },
    },
    {
        { 1.00f, 0.85f, 0.72f, 1.0f }, 0.80f,
        { 0.62f, 0.34f, 0.22f, 0.080f },
        { 0.85f, 0.60f, 0.45f, 0.040f },
        { 1.00f, 0.72f, 0.50f, 1.0f },
        { 0.45f, 0.18f, 0.10f, 0.280f },
    },
    {
        { 0.88f, 0.90f, 0.92f, 1.0f }, 0.90f,
        { 0.54f, 0.56f, 0.58f, 0.050f },
        { 0.85f, 0.86f, 0.88f, 0.030f },
        { 0.91f, 0.92f, 0.93f, 1.0f },
        { 0.29f, 0.31f, 0.33f, 0.220f },
    },
    {
        { 1.00f, 0.93f, 0.75f, 1.0f }, 0.95f,
        { 0.72f, 0.42f, 0.13f, 0.070f },
        { 1.00f, 0.82f, 0.40f, 0.040f },
        { 1.00f, 0.88f, 0.54f, 1.0f },
        { 0.55f, 0.28f, 0.05f, 0.350f },
    },
    {
        { 0.72f, 1.00f, 0.85f, 1.0f }, 0.90f,
        { 0.00f, 0.55f, 0.35f, 0.060f },
        { 0.71f, 1.00f, 0.36f, 0.040f },
        { 0.71f, 1.00f, 0.36f, 1.0f },
        { 0.00f, 0.45f, 0.28f, 0.250f },
    },
};

int themeCount(void)
{
    return THEME_COUNT;
}

Theme themeGet(int index)
{
    Theme t;

    if (index < 0 || index >= THEME_COUNT)
        index = 0;
    t.id = kIds[index];
    t.name = kNames[index];
    t.sky = kSky[index];
    switch (index) {
    case 1:
        t.colors = webThemeLight();
        break;
    case 2:
        t.colors = webThemeTerra();
        break;
    case 3:
        t.colors = webThemeMars();
        break;
    case 4:
        t.colors = webThemeLuna();
        break;
    case 5:
        t.colors = webThemeSol();
        break;
    case 6:
        t.colors = webThemeCyber();
        break;
    default:
        t.colors = webThemeDark();
        break;
    }
    return t;
}
