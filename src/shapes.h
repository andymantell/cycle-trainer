// The shapes particular biomes add to the land, each a height in metres at
// a point: terrain.cpp adds them to the block and to the land beyond it,
// so they run on across the seam.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "noise.h"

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
