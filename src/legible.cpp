#include "legible.h"

#include <algorithm>
#include <cmath>

namespace legible {

namespace {
constexpr float kFull = 150;     // under the title and subtitle
constexpr float kFullTo = 215;   // just below the subtitle
}  // namespace

float bandAlpha(float y) {
  if (y <= kFullTo) return kFull;
  if (y >= kBandEnd) return 0;
  float t = (y - kFullTo) / (kBandEnd - kFullTo);
  float s = t * t * (3 - 2 * t);  // smoothstep, so no hard edge
  return kFull * (1 - s);
}

Color over(Color u, Color t) {
  float a = float(t.a) / 255;
  auto mix = [a](unsigned char x, unsigned char y) {
    return (unsigned char)std::lround(float(x) * (1 - a) + float(y) * a);
  };
  return {mix(u.r, t.r), mix(u.g, t.g), mix(u.b, t.b), 255};
}

float luminance(Color c) {
  auto lin = [](unsigned char v) {
    float s = float(v) / 255;
    return s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f);
  };
  return 0.2126f * lin(c.r) + 0.7152f * lin(c.g) + 0.0722f * lin(c.b);
}

float contrast(Color a, Color b) {
  float la = luminance(a), lb = luminance(b);
  return (std::max(la, lb) + 0.05f) / (std::min(la, lb) + 0.05f);
}

}  // namespace legible
