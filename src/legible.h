// Keeping menu words readable over the live ride behind the menus (the
// title ride, title_ride.h): white snow, a bright beach, pale dunes or a
// dark neon street. Two cheap things, both 2D and drawn once a frame: a
// soft dark band down from the top of the screen behind each menu's title
// and subtitle, and a dark halo round words drawn straight on the scene.
// No GL here, so the numbers can be checked without a window.
#pragma once
#include "raylib.h"

namespace legible {

// The band's colour; its opacity varies down the screen (bandAlpha).
inline constexpr Color kBand{12, 18, 28, 255};
// The halo round words on the scene.
inline constexpr Color kHalo{10, 16, 24, 150};

// The pill behind words in the middle of the screen (Hud::textOnPill),
// like the ride screen's blurb.
inline constexpr Color kPill{30, 36, 48, 175};
// The band's opacity, 0-255, at height y on a 1080-high screen (scale y
// by 1080 / screen height first). Full under the title and subtitle, then
// fading out above the first panels so the scene still shows below.
float bandAlpha(float y1080);
// Where the band ends, on a 1080-high screen.
inline constexpr float kBandEnd = 340;

// `top` drawn over `under` with top's alpha (sRGB, as raylib blends).
Color over(Color under, Color top);
// WCAG relative luminance (0 black, 1 white) and contrast ratio (1 to 21).
float luminance(Color c);
float contrast(Color a, Color b);

}  // namespace legible
