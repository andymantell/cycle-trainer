// Menu words over the ride behind the menus: the dark band under each
// title must leave white words readable over the brightest scenes (fresh
// snow, white sand), fade out before the panels, and never cover the
// whole screen. Checked as WCAG contrast, without the halo's help.
#include <cmath>
#include <cstdio>
#include <initializer_list>

#include "legible.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

static Color band(float y) {
  Color c = legible::kBand;
  c.a = (unsigned char)legible::bandAlpha(y);
  return c;
}

int main() {
  using namespace legible;
  const Color white{255, 255, 255, 255}, snow{246, 248, 252, 255}, sand{240, 214, 160, 255},
      blossom{246, 200, 222, 255}, night{24, 22, 48, 255};

  // The contrast sums themselves.
  CHECK(std::fabs(contrast(white, Color{0, 0, 0, 255}) - 21) < 0.01f);
  CHECK(std::fabs(contrast(white, white) - 1) < 0.001f);
  CHECK(over(white, Color{0, 0, 0, 0}).r == 255);
  CHECK(over(white, Color{0, 0, 0, 255}).r == 0);

  // Plain white words on bright scenes: unreadable without the band.
  CHECK(contrast(white, snow) < 1.2f);
  CHECK(contrast(white, sand) < 1.5f);

  // Under the title (84 px tall at y 70) and subtitle (30 px at y 170):
  // the subtitle is small, so it gets the stricter 4.5:1; the title, large
  // text, at least 3:1. Over every bright scene, every row.
  for (Color bg : {white, snow, sand, blossom}) {
    for (float y = 70; y <= 154; y += 2) CHECK(contrast(white, over(bg, band(y))) >= 3);
    for (float y = 170; y <= 206; y += 2) CHECK(contrast(white, over(bg, band(y))) >= 4.5f);
  }
  // A dark scene stays dark and readable.
  CHECK(contrast(white, over(night, band(100))) > 12);

  // The band fades out smoothly and is gone before the screen's middle,
  // so the rider and the scene under the panels still show.
  CHECK(bandAlpha(kBandEnd) == 0);
  CHECK(bandAlpha(540) == 0);
  CHECK(bandAlpha(1080) == 0);
  float last = bandAlpha(0);
  for (float y = 1; y <= kBandEnd; y += 1) {
    float a = bandAlpha(y);
    CHECK(a <= last);           // never darker lower down
    CHECK(last - a < 3.f);      // no hard edge: under 3 alpha steps a pixel
    last = a;
  }
  // Light enough that the scene still shows at the top.
  CHECK(bandAlpha(0) <= 180);

  if (failures) std::printf("%d failures\n", failures);
  else std::printf("legible: all passed\n");
  return failures ? 1 : 0;
}
