// The shapes particular biomes add to the land, each a height in metres at
// a point: terrain.cpp adds them to the block and to the land beyond it,
// so they run on across the seam.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "noise.h"
#include "raylib.h"

// Sand dunes. The wind blows from the west-south-west, and the crests run
// across it in long wavering lines: a long gentle back up the windward
// side, a short steep slip face down the lee, the next dune starting from
// its foot. Their size comes and goes over a few hundred metres, from low
// ripples to big dunes.
inline float duneHeight(float x, float z, uint32_t seed) {
  const float wx = 0.92f, wz = 0.39f;
  float along = x * wx + z * wz, across = -x * wz + z * wx;
  along += 60 * fbm(x * 0.0035f, z * 0.0035f, seed + 71, 2) + 12 * noise2(across / 70, along / 400, seed + 72);
  float size = std::clamp(0.55f + 0.9f * fbm(x * 0.0017f, z * 0.0017f, seed + 73, 2), 0.0f, 1.0f);
  float f = along / 96;
  f -= std::floor(f);
  const float crest = 0.7f;
  float profile = f < crest ? 0.5f - 0.5f * std::cos(3.14159265f * f / crest)  // up the windward side
                            : std::pow(1 - (f - crest) / (1 - crest), 1.2f);  // down the slip face
  return profile * (3.5f + 11.5f * size);
}

// A fjord's far shore: a reach of water whose width wanders, then the
// land comes straight up out of it into mountains that run on to the
// horizon. d is the distance out from the block's edge; the height is
// above the sea bed.
inline float fjordWall(float x, float z, float d, uint32_t seed) {
  float width = 230 + 300 * std::clamp(0.5f + 0.9f * fbm(x * 0.0011f, z * 0.0011f, seed + 81, 2), 0.0f, 1.0f);
  if (d <= width) return 0;
  float top = 330 + 560 * ridged(x * 0.0013f, z * 0.0013f, seed + 83, 4);
  // Out of the water like a wall, easing off towards the tops; shoulders and gullies on the way up.
  float up = smoothstep(width, width + 380 + 0.5f * top, d);
  float rough = 1 + 0.22f * fbm(x * 0.006f, z * 0.006f, seed + 85, 3);
  return 36 + up * top * rough;
}

// A volcano: a cone that steepens towards the top, a crater in it, gullies
// run down its flanks by the rain. r 0: there isn't one.
struct Cone {
  float x = 0, z = 0, r = 0, h = 0;  // centre, radius at the foot, height of the rim above the foot
  float foot = 0;                    // the height it stands on
  uint32_t seed = 0;

  // 0 at the foot .. 1 at the centre; < 0 outside.
  float in(float px, float pz) const { return r <= 0 ? -1.0f : 1 - std::hypot(px - x, pz - z) / r; }
  static constexpr float kCrater = 0.86f;  // `in` at the crater's rim
  // Metres above the foot.
  float height(float px, float pz) const {
    float t = in(px, pz);
    if (t <= 0) return 0;
    float a = std::atan2(pz - z, px - x);
    // Gullies: deeper down the middle of the flanks, none at the foot or the rim.
    float gully = 0.5f + 0.5f * std::sin(a * 9 + 2.5f * noise2(a * 1.3f, t * 2, seed + 81));
    float up = std::min(t, kCrater) / kCrater;
    float y = h * std::pow(up, 1.55f) * (1 - 0.1f * gully * std::sin(3.14159265f * up));
    if (t > kCrater) y -= 0.3f * h * smoothstep(kCrater, kCrater + 0.07f, t);  // down into the crater
    return y;
  }
  // The land's colour on the cone: what grows gives way to bare black
  // lava, streaked with rust, and molten rock glows in the crater and in a
  // few channels running down from the rim.
  Color colour(Color under, float px, float pz, float fine) const {
    float t = in(px, pz);
    if (t <= 0) return under;
    auto mixc = [](Color a, Color b, float f) {
      f = std::clamp(f, 0.0f, 1.0f);
      return Color{(unsigned char)(a.r + (b.r - a.r) * f), (unsigned char)(a.g + (b.g - a.g) * f),
                   (unsigned char)(a.b + (b.b - a.b) * f), 255};
    };
    float a = std::atan2(pz - z, px - x);
    const Color lava{50, 47, 52, 255}, rust{92, 60, 50, 255}, glow{255, 118, 30, 255}, hot{255, 208, 90, 255};
    float bare = smoothstep(0.3f, 0.52f, t + 0.1f * noise2(px * 0.02f, pz * 0.02f, seed + 83));
    Color c = mixc(under, mixc(lava, rust, 0.22f * fine + 0.25f * noise2(a * 4, t * 5, seed + 85)), bare);
    if (t > kCrater + 0.05f) return mixc(glow, hot, fine * 0.7f + smoothstep(kCrater + 0.07f, 1.0f, t) * 0.4f);
    // Lava running down: three or four narrow tongues, fading out below.
    float tongue = std::sin(a * 2 + 1.7f * noise2(t * 3, 0.5f, seed + 87) + float(seed % 7));
    if (t > 0.45f && std::fabs(tongue) < 0.05f + 0.05f * (t - 0.45f)) c = mixc(c, glow, smoothstep(0.45f, 0.62f, t) * (0.75f + 0.25f * fine));
    return c;
  }
};

// The patchwork of fields (biomes with `fields`): a grid turned to the
// land, 46 m by 34 m. Which crop the field at a point grows, as an index
// into terrain.cpp's field colours (0 wheat, 1 green, 2 plough, 3
// sunflowers, 4 lavender, 5 stubble), or -1 where there's no field; edge
// is how far the point is from the field's middle (0.5 at its boundary).
// Where `lavender`, most land is fields, and half of them lavender.
inline int fieldAt(float x, float z, uint32_t seed, bool lavender, float* edge = nullptr) {
  float fu = x * 0.8f + z * 0.6f, fv = -x * 0.6f + z * 0.8f;
  int cu = int(std::floor(fu / 46)), cv = int(std::floor(fv / 34));
  if (edge) *edge = std::max(std::fabs(fu / 46 - cu - 0.5f), std::fabs(fv / 34 - cv - 0.5f));
  if (hash01(cu, cv, seed + 41) <= (lavender ? 0.22f : 0.45f)) return -1;
  float pick = hash01(cu, cv, seed + 43);
  if (lavender) return pick < 0.5f ? 4 : pick < 0.68f ? 1 : pick < 0.84f ? 0 : pick < 0.93f ? 3 : 2;
  // Mostly wheat, grass and plough; some sunflowers, a little lavender.
  return pick < 0.3f ? 0 : pick < 0.55f ? 1 : pick < 0.75f ? 2 : pick < 0.88f ? 5 : pick < 0.96f ? 3 : 4;
}
