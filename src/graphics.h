// Render quality: Low, Medium and High presets, kept for the whole install
// (not per rider, since it is about the machine) in
// ~/.config/cycle-trainer/graphics.json. Medium is what the game has always
// drawn, tuned for the Dell (Intel HD 4000); Low is for when that struggles,
// High for a faster machine.
#pragma once
#include <string>

enum class Quality { Low, Medium, High };
constexpr int kQualityCount = 3;

// What a preset changes. Medium's are the game's own constants.
struct GraphicsPreset {
  int shadowMap = 2048;           // shadow map size in texels
  float renderScale = 1;          // the 3D picture's resolution, of the screen's
  float lodScale = 1;             // how far out full detail is drawn, of kLodDistance / lodDistanceFor
  float streamScale = 1;          // how far round the rider full detail is kept on the GPU, of kStreamIn/Out
  float roadSceneryReach = 2500;  // from the road, scenery is drawn this far (kRoadSceneryReach)
  float roadFogEnd = 3200;        // and the haze has everything by here (roadDepth)
  float farShadowDistance = 1600;  // scenery further off casts no shadow (kFarShadowDistance)
  float treeDensity = 1;          // trees (and on Low, ground cover) of the usual; from the next stage built
};

GraphicsPreset presetFor(Quality q);
const char* qualityName(Quality q);  // "Low", "Medium", "High"
// "low", "medium" or "high" (any case); false for anything else.
bool parseQuality(const std::string& s, Quality& out);

// Medium if there's no file or it can't be read.
Quality loadGraphicsSettings(const std::string& dir);
bool saveGraphicsSettings(const std::string& dir, Quality q);
