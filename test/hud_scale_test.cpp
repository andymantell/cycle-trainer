// The riding HUD's one scale: every part sizes from hudK(), and the
// stage profile shrinks about the middle of the screen. No window needed.
#include <cmath>
#include <cstdio>

#include "hud.h"

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)
static bool near(float a, float b, float tol = 0.01f) { return std::fabs(a - b) <= tol; }

int main() {
  // About two thirds of the first layout, as asked for.
  CHECK(kHudScale > 0.6f && kHudScale < 0.72f);
  CHECK(near(hudK(1080), kHudScale));
  CHECK(near(hudK(2160), 2 * kHudScale));
  CHECK(near(hudK(720), kHudScale * 720 / 1080));

  // The smallest HUD words (the zone chip's 20) stay at least 13 px tall on
  // the Dell's 1080p screen; the F1 panel's 22 likewise.
  CHECK(20 * hudK(1080) >= 13);
  CHECK(22 * hudK(1080) >= 14);

  // The profile: centred, as wide as before times the scale, sitting on the
  // bottom edge's margin like before.
  Rectangle pr = hudProfileRect(1920, 1080);
  CHECK(near(pr.x + pr.width / 2, 960));
  CHECK(near(pr.width, 1920 * 0.64f * kHudScale));
  CHECK(near(pr.height, 118 * kHudScale));
  CHECK(pr.y + pr.height < 1080 && pr.y > 1080 / 2);

  if (failures) std::printf("%d failures\n", failures);
  else std::printf("hud scale ok\n");
  return failures ? 1 : 0;
}
